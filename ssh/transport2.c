/*
 * Packet protocol layer for the SSH-2 transport protocol (RFC 4253).
 */

#include <assert.h>

#include "putty.h"
#include "kitty/kitty_hostkey_scan.h"   /* KiTTY: host-key scan type restriction */
#include "kitty/kitty_hostkeys00.h"     /* KiTTY: pinned host key types first */
#include "kitty/kitty_text.h"           /* KiTTY: weakcrypto=refuse texts */
#include "kitty/kitty_hkverify.h"       /* KiTTY: stored key verification */
#include "kitty/kitty_algbaseline.h"    /* KiTTY: the algorithm baseline */
#include "kitty/kitty_inifile.h"        /* KiTTY: kitty_store_readonly */
#include "kitty_buildlabel.h"           /* KiTTY: test door (test builds) */
#include "ssh.h"
#include "bpp.h"
#include "ppl.h"
#include "sshcr.h"
#include "server.h"
#include "storage.h"
#include "transport2.h"
#include "mpint.h"

const struct ssh_signkey_with_user_pref_id ssh2_hostkey_algs[] = {
    #define ARRAYENT_HOSTKEY_ALGORITHM(type, alg) { &alg, type },
    HOSTKEY_ALGORITHMS(ARRAYENT_HOSTKEY_ALGORITHM)
};

/* KiTTY: the MAC list comes from the session (CONF_ssh_maclist, see
 * ssh2_write_kexinit_lists). buggymacs stays upstream's fixed list. */
const static ssh2_macalg *const buggymacs[] = {
    &ssh_hmac_sha1_buggy, &ssh_hmac_sha1_96_buggy, &ssh_hmac_md5
};

/* KiTTY: the post-quantum warning's "WARNING:" in red (ssh.h) */
bool ssh_pq_warning_ansi = false;

const static ptrlen ext_info_c = PTRLEN_DECL_LITERAL("ext-info-c");
const static ptrlen ext_info_s = PTRLEN_DECL_LITERAL("ext-info-s");
/*
 * Strict KEX (the Terrapin countermeasure), draft-ietf-sshm-strict-kex-03
 * section 3.1: the standard names "kex-strict-c" / "kex-strict-s" and the
 * pre-standard "-v00@openssh.com" names. Implementations SHOULD offer both
 * forms. Strict KEX is on when both sides offer the standard form or both
 * offer the pre-standard form, never when one side offers only the one and
 * the other side only the other form. We always offer both forms, so any
 * form the peer offers matches one of ours.
 */
const static ptrlen kex_strict_c =
    PTRLEN_DECL_LITERAL("kex-strict-c-v00@openssh.com");
const static ptrlen kex_strict_s =
    PTRLEN_DECL_LITERAL("kex-strict-s-v00@openssh.com");
const static ptrlen kex_strict_c_std = PTRLEN_DECL_LITERAL("kex-strict-c");
const static ptrlen kex_strict_s_std = PTRLEN_DECL_LITERAL("kex-strict-s");

/* Pointer value to store in s->weak_algorithms_consented_to to
 * indicate that the user has accepted the risk of the Terrapin
 * attack */
static const char terrapin_weakness[1];

const static ssh_compression_alg *const compressions[] = {
    &ssh_zlib, &ssh_comp_none
};

static void ssh2_transport_free(PacketProtocolLayer *);
static void ssh2_transport_process_queue(PacketProtocolLayer *);
static bool ssh2_transport_get_specials(
    PacketProtocolLayer *ppl, add_special_fn_t add_special, void *ctx);
static void ssh2_transport_special_cmd(PacketProtocolLayer *ppl,
                                       SessionSpecialCode code, int arg);
static void ssh2_transport_reconfigure(PacketProtocolLayer *ppl, Conf *conf);
static size_t ssh2_transport_queued_data_size(PacketProtocolLayer *ppl);

static void ssh2_transport_set_max_data_size(struct ssh2_transport_state *s,
                                             Conf *conf);
static unsigned long sanitise_rekey_time(int rekey_time, unsigned long def);
static void ssh2_transport_higher_layer_packet_callback(void *context);
static void ssh2_transport_final_output(PacketProtocolLayer *ppl);
static const char *terrapin_vulnerable(
    bool strict_kex, const transport_direction *d);
static bool try_to_avoid_terrapin(const struct ssh2_transport_state *s);

static const PacketProtocolLayerVtable ssh2_transport_vtable = {
    .free = ssh2_transport_free,
    .process_queue = ssh2_transport_process_queue,
    .get_specials = ssh2_transport_get_specials,
    .special_cmd = ssh2_transport_special_cmd,
    .reconfigure = ssh2_transport_reconfigure,
    .queued_data_size = ssh2_transport_queued_data_size,
    .final_output = ssh2_transport_final_output,
    .name = NULL, /* no protocol name for this layer */
};

#ifndef NO_GSSAPI
static void ssh2_transport_gss_update(struct ssh2_transport_state *s,
                                      bool definitely_rekeying);
#endif

static bool ssh2_transport_timer_update(struct ssh2_transport_state *s,
                                        unsigned long rekey_time);
static SeatPromptResult ssh2_transport_confirm_weak_crypto_primitive(
    struct ssh2_transport_state *s, const char *type, const char *name,
    const void *alg, WeakCryptoReason wcr);
static void kitty_weak_split_hint(struct ssh2_transport_state *s,
                                  const char *name);
static bool kitty_weakcrypto_refused(struct ssh2_transport_state *s,
                                     const char *type, const char *name,
                                     WeakCryptoReason wcr);
static bool kitty_refuse_active(void);
static bool kitty_refuse_for(Conf *conf);
static bool kitty_hk_below_line(Conf *conf, int hkid);
static void kitty_weak_line_to_stderr(const char *line);
static bool kitty_refuse_offer_check(struct ssh2_transport_state *s);
static void kitty_verify_candidate(struct ssh2_transport_state *s,
                                   const int *server_hk, int n_server_hk);
static bool kitty_verify_mode(struct ssh2_transport_state *s);
static bool kitty_pin_ask_case(struct ssh2_transport_state *s);
static SeatPromptResult kitty_pin_ask(struct ssh2_transport_state *s);
static bool kitty_verify_target(struct ssh2_transport_state *s,
                                const int *server_hk, int n_server_hk);
static const ssh_keyalg *kitty_hkmig_prompt_newtype(
    struct ssh2_transport_state *s);
static void kitty_mig_next(struct ssh2_transport_state *s);
static bool kitty_mig_holds(struct ssh2_transport_state *s);
/* KiTTY: weakcrypto=refuse - the stored host keys of the types the last
 * first KEXINIT left out (below the "warn below here" entry): their
 * fingerprints, comma-separated, NULL = none. Read by the new-host-key prompt
 * (ssh/common.c). */
char *kitty_refuse_stored_types = NULL;
/* KiTTY: kitty/kitty_hkverify.h */
const struct kitty_hkverify_ui *kitty_hkverify_ui = NULL;
/* KiTTY: the reason a connection ends under [KiTTY] weakcrypto=refuse */
#define KITTY_WEAKCRYPTO_REFUSED \
    "Algorithm below the \"warn below here\" entry refused (weakcrypto=refuse)"

static const char *const kexlist_descr[NKEXLIST] = {
    "key exchange algorithm",
    "host key algorithm",
    "client-to-server cipher",
    "server-to-client cipher",
    "client-to-server MAC",
    "server-to-client MAC",
    "client-to-server compression method",
    "server-to-client compression method"
};

static int weak_algorithm_compare(void *av, void *bv);
static int ca_blob_compare(void *av, void *bv);

PacketProtocolLayer *ssh2_transport_new(
    Conf *conf, const char *host, int port, const char *fullhostname,
    const char *client_greeting, const char *server_greeting,
    struct ssh_connection_shared_gss_state *shgss,
    struct DataTransferStats *stats, PacketProtocolLayer *higher_layer,
    const SshServerConfig *ssc)
{
    struct ssh2_transport_state *s = snew(struct ssh2_transport_state);
    memset(s, 0, sizeof(*s));
    s->ppl.vt = &ssh2_transport_vtable;

    s->conf = conf_copy(conf);
    /* KiTTY: the algorithm baseline of this connection */
    if (!ssc)
        kitty_algbaseline_refresh();
    s->savedhost = dupstr(host);
    s->savedport = port;
    s->fullhostname = dupstr(fullhostname);
    s->shgss = shgss;
    s->client_greeting = dupstr(client_greeting);
    s->server_greeting = dupstr(server_greeting);
    s->stats = stats;
    s->hostkeyblob = strbuf_new();
    s->kitty_bind_hostkey = strbuf_new();   /* KiTTY: session-bind */
    s->kitty_bind_sig = strbuf_new();
    s->host_cas = newtree234(ca_blob_compare);

    pq_in_init(&s->pq_in_higher);
    pq_out_init(&s->pq_out_higher);
    s->pq_out_higher.pqb.ic = &s->ic_pq_out_higher;
    s->ic_pq_out_higher.fn = ssh2_transport_higher_layer_packet_callback;
    s->ic_pq_out_higher.ctx = &s->ppl;

    s->higher_layer = higher_layer;
    s->higher_layer->selfptr = &s->higher_layer;
    ssh_ppl_setup_queues(s->higher_layer, &s->pq_in_higher, &s->pq_out_higher);

#ifndef NO_GSSAPI
    s->gss_cred_expiry = GSS_NO_EXPIRATION;
    s->shgss->srv_name = GSS_C_NO_NAME;
    s->shgss->ctx = NULL;
#endif
    s->thc = ssh_transient_hostkey_cache_new();
    s->gss_kex_used = false;

    s->outgoing_kexinit = strbuf_new();
    s->incoming_kexinit = strbuf_new();
    s->kitty_refuse_dropped = strbuf_new();
    if (ssc) {
        s->ssc = ssc;
        s->client_kexinit = s->incoming_kexinit;
        s->server_kexinit = s->outgoing_kexinit;
        s->cstrans = &s->in;
        s->sctrans = &s->out;
        s->out.mkkey_adjust = 1;
    } else {
        s->client_kexinit = s->outgoing_kexinit;
        s->server_kexinit = s->incoming_kexinit;
        s->cstrans = &s->out;
        s->sctrans = &s->in;
        s->in.mkkey_adjust = 1;
    }

    s->weak_algorithms_consented_to = newtree234(weak_algorithm_compare);

    ssh2_transport_set_max_data_size(s, s->conf);

    return &s->ppl;
}

static void ssh2_transport_free(PacketProtocolLayer *ppl)
{
    struct ssh2_transport_state *s =
        container_of(ppl, struct ssh2_transport_state, ppl);

    /*
     * As our last act before being freed, move any outgoing packets
     * off our higher layer's output queue on to our own output queue.
     * We might be being freed while the SSH connection is still alive
     * (because we're initiating shutdown from our end), in which case
     * we don't want those last few packets to get lost.
     *
     * (If our owner were to have already destroyed our output pq
     * before wanting to free us, then it would have to reset our
     * publicly visible out_pq field to NULL to inhibit this attempt.
     * But that's not how I expect the shutdown sequence to go in
     * practice.)
     */
    if (s->ppl.out_pq)
        pq_concatenate(s->ppl.out_pq, s->ppl.out_pq, &s->pq_out_higher);

    conf_free(s->conf);

    ssh_ppl_free(s->higher_layer);

    pq_in_clear(&s->pq_in_higher);
    pq_out_clear(&s->pq_out_higher);

    sfree(s->savedhost);
    sfree(s->fullhostname);
    for (int i = 0; i < s->kitty_pin_nnew; i++)
        sfree(s->kitty_pin_new[i]);       /* KiTTY: the pin migration */
    sfree(s->client_greeting);
    sfree(s->server_greeting);
    sfree(s->keystr);
    sfree(s->kitty_hk00_keystr);
    strbuf_free(s->hostkeyblob);
    strbuf_free(s->kitty_bind_hostkey);   /* KiTTY */
    strbuf_free(s->kitty_bind_sig);
    {
        host_ca *hca;
        while ( (hca = delpos234(s->host_cas, 0)) )
            host_ca_free(hca);
        freetree234(s->host_cas);
    }
    if (s->hkey && !s->hostkeys) {
        ssh_key_free(s->hkey);
        s->hkey = NULL;
    }
    for (size_t i = 0; i < NKEXLIST; i++)
        sfree(s->kexlists[i].algs);
    if (s->f) mp_free(s->f);
    if (s->p) mp_free(s->p);
    if (s->g) mp_free(s->g);
    if (s->ebuf) strbuf_free(s->ebuf);
    if (s->fbuf) strbuf_free(s->fbuf);
    if (s->kex_shared_secret) strbuf_free(s->kex_shared_secret);
    if (s->dh_ctx)
        dh_cleanup(s->dh_ctx);
    if (s->rsa_kex_key_needs_freeing)
        ssh_rsakex_freekey(s->rsa_kex_key);
    if (s->ecdh_key)
        ecdh_key_free(s->ecdh_key);
    if (s->exhash)
        ssh_hash_free(s->exhash);
    strbuf_free(s->outgoing_kexinit);
    strbuf_free(s->incoming_kexinit);
    strbuf_free(s->kitty_refuse_dropped);
    sfree(s->kitty_gex_name);
    /* KiTTY: an open verification question goes without an answer */
    if (s->kitty_verify_handle && kitty_hkverify_ui &&
        kitty_hkverify_ui->cancel)
        kitty_hkverify_ui->cancel(s->kitty_verify_handle);
    s->kitty_verify_handle = NULL;
    ssh_transient_hostkey_cache_free(s->thc);

    freetree234(s->weak_algorithms_consented_to);

    expire_timer_context(s);
    sfree(s);
}

/*
 * SSH-2 key derivation (RFC 4253 section 7.2).
 */
static void ssh2_mkkey(
    struct ssh2_transport_state *s, strbuf *out,
    strbuf *kex_shared_secret, unsigned char *H, char chr, int keylen)
{
    int hlen = s->kex_alg->hash->hlen;
    int keylen_padded;
    unsigned char *key;
    ssh_hash *h;

    if (keylen == 0)
        return;

    /*
     * Round the requested amount of key material up to a multiple of
     * the length of the hash we're using to make it. This makes life
     * simpler because then we can just write each hash output block
     * straight into the output buffer without fiddling about
     * truncating the last one. Since it's going into a strbuf, and
     * strbufs are always smemclr()ed on free, there's no need to
     * worry about leaving extra potentially-sensitive data in memory
     * that the caller didn't ask for.
     */
    keylen_padded = ((keylen + hlen - 1) / hlen) * hlen;

    strbuf_clear(out);
    key = strbuf_append(out, keylen_padded);

    /* First hlen bytes. */
    h = ssh_hash_new(s->kex_alg->hash);
    if (!(s->ppl.remote_bugs & BUG_SSH2_DERIVEKEY))
        put_datapl(h, ptrlen_from_strbuf(kex_shared_secret));
    put_data(h, H, hlen);
    put_byte(h, chr);
    put_data(h, s->session_id, s->session_id_len);
    ssh_hash_digest(h, key);

    /* Subsequent blocks of hlen bytes. */
    if (keylen_padded > hlen) {
        int offset;

        ssh_hash_reset(h);
        if (!(s->ppl.remote_bugs & BUG_SSH2_DERIVEKEY))
            put_datapl(h, ptrlen_from_strbuf(kex_shared_secret));
        put_data(h, H, hlen);

        for (offset = hlen; offset < keylen_padded; offset += hlen) {
            put_data(h, key + offset - hlen, hlen);
            ssh_hash_digest_nondestructive(h, key + offset);
        }

    }

    ssh_hash_free(h);
}

/*
 * Find a slot in a KEXINIT algorithm list to use for a new algorithm.
 * If the algorithm is already in the list, return a pointer to its
 * entry, otherwise return an entry from the end of the list.
 *
 * 'name' is expected to be a ptrlen which it's safe to keep a copy
 * of.
 */
static struct kexinit_algorithm *ssh2_kexinit_addalg_pl(
    struct kexinit_algorithm_list *list, ptrlen name)
{
    for (size_t i = 0; i < list->nalgs; i++)
        if (ptrlen_eq_ptrlen(list->algs[i].name, name))
            return &list->algs[i];

    sgrowarray(list->algs, list->algsize, list->nalgs);
    struct kexinit_algorithm *entry = &list->algs[list->nalgs++];
    entry->name = name;
    return entry;
}

static struct kexinit_algorithm *ssh2_kexinit_addalg(
    struct kexinit_algorithm_list *list, const char *name)
{
    return ssh2_kexinit_addalg_pl(list, ptrlen_from_asciz(name));
}

bool ssh2_common_filter_queue(PacketProtocolLayer *ppl)
{
    static const char *const ssh2_disconnect_reasons[] = {
        NULL,
        "host not allowed to connect",
        "protocol error",
        "key exchange failed",
        "host authentication failed",
        "MAC error",
        "compression error",
        "service not available",
        "protocol version not supported",
        "host key not verifiable",
        "connection lost",
        "by application",
        "too many connections",
        "auth cancelled by user",
        "no more auth methods available",
        "illegal user name",
    };

    PktIn *pktin;
    ptrlen msg;
    int reason;

    while ((pktin = pq_peek(ppl->in_pq)) != NULL) {
        switch (pktin->type) {
          case SSH2_MSG_DISCONNECT: {
            reason = get_uint32(pktin);
            msg = get_string(pktin);

            char *clean = ssh_remote_text_clean(msg);   /* KiTTY */
            ssh_remote_error(
                ppl->ssh, "Remote side sent disconnect message\n"
                "type %d (%s):\n\"%s\"", reason,
                ((reason > 0 && reason < lenof(ssh2_disconnect_reasons)) ?
                 ssh2_disconnect_reasons[reason] : "unknown"),
                clean);
            sfree(clean);
            /* don't try to pop the queue, because we've been freed! */
            return true;               /* indicate that we've been freed */
          }

          case SSH2_MSG_DEBUG:
            /* XXX maybe we should actually take notice of the return value */
            get_bool(pktin);
            msg = get_string(pktin);
            ppl_logevent("Remote debug message: %.*s", PTRLEN_PRINTF(msg));
            pq_pop(ppl->in_pq);
            break;

          case SSH2_MSG_IGNORE:
            /* Do nothing, because we're ignoring it! Duhh. */
            pq_pop(ppl->in_pq);
            break;

          case SSH2_MSG_EXT_INFO: {
            /*
             * The BPP enforces that these turn up only at legal
             * points in the protocol. In particular, it will not pass
             * an EXT_INFO on to us if it arrives before encryption is
             * enabled (which is when a MITM could inject one
             * maliciously).
             *
             * However, one of the criteria for legality is that a
             * server is permitted to send this message immediately
             * _before_ USERAUTH_SUCCESS. So we may receive this
             * message not yet knowing whether it's legal to have sent
             * it - we won't know until the BPP processes the next
             * packet.
             *
             * But that should be OK, because firstly, an
             * out-of-sequence EXT_INFO that's still within the
             * encrypted session is only a _protocol_ violation, not
             * an attack; secondly, any data we set in response to
             * such an illegal EXT_INFO won't have a chance to affect
             * the session before the BPP aborts it anyway.
             */
            uint32_t nexts = get_uint32(pktin);
            for (uint32_t i = 0; i < nexts && !get_err(pktin); i++) {
                ptrlen extname = get_string(pktin);
                ptrlen extvalue = get_string(pktin);
                if (ptrlen_eq_string(extname, "server-sig-algs")) {
                    /*
                     * Server has sent a list of signature algorithms
                     * it will potentially accept for user
                     * authentication keys. Check in particular
                     * whether the RFC 8332 improved versions of
                     * ssh-rsa are in the list, and set flags in the
                     * BPP if so.
                     *
                     * TODO: another thing we _could_ do here is to
                     * record a full list of the algorithm identifiers
                     * we've seen, whether we understand them
                     * ourselves or not. Then we could use that as a
                     * pre-filter during userauth, to skip keys in the
                     * SSH agent if we already know the server can't
                     * possibly accept them. (Even if the key
                     * algorithm is one that the agent and the server
                     * both understand but we do not.)
                     */
                    ptrlen algname;
                    while (get_commasep_word(&extvalue, &algname)) {
                        if (ptrlen_eq_string(algname, "rsa-sha2-256"))
                            ppl->bpp->ext_info_rsa_sha256_ok = true;
                        if (ptrlen_eq_string(algname, "rsa-sha2-512"))
                            ppl->bpp->ext_info_rsa_sha512_ok = true;
                    }
                } else if (ptrlen_eq_string(extname, "agent-forward") &&
                           ptrlen_eq_string(extvalue, "0")) {
                    /*
                     * KiTTY: RFC 9987, section 7.1. The server
                     * supports agent forwarding under the standard
                     * names. Section 7.2: "agent-req" SHOULD only be
                     * used after this advertisement, so without it the
                     * request keeps the name auth-agent-req@openssh.com
                     * (connection2-client.c). Another version string
                     * is ignored, as OpenSSH 10.6 does.
                     */
                    ppl->bpp->ext_info_agent_forward = true;
                }
            }
            pq_pop(ppl->in_pq);
            break;
          }

          default:
            return false;
        }
    }

    return false;
}

static bool ssh2_transport_filter_queue(struct ssh2_transport_state *s)
{
    PktIn *pktin;

    if (!s->enabled_incoming_crypto) {
        /*
         * Record the fact that we've seen any non-KEXINIT packet at
         * the head of our queue.
         *
         * This enables us to check later that the initial incoming
         * KEXINIT was the very first packet, if scanning the KEXINITs
         * turns out to enable strict-kex mode.
         */
        PktIn *pktin = pq_peek(s->ppl.in_pq);
        if (pktin && pktin->type != SSH2_MSG_KEXINIT)
            s->seen_non_kexinit = true;

        if (s->strict_kex) {
            /*
             * Also, if we're already in strict-KEX mode and haven't
             * turned on crypto yet, don't do any actual filtering.
             * This ensures that extraneous packets _after_ the
             * KEXINIT will go to the main coroutine, which will
             * complain about them.
             */
            return false;
        }
    }

    while (1) {
        if (ssh2_common_filter_queue(&s->ppl))
            return true;
        if ((pktin = pq_peek(s->ppl.in_pq)) == NULL)
            return false;

        /* Pass on packets to the next layer if they're outside
         * the range reserved for the transport protocol. */
        if (pktin->type >= 50) {
            /* ... except that we shouldn't tolerate higher-layer
             * packets coming from the server before we've seen
             * the first NEWKEYS. */
            if (!s->higher_layer_ok) {
                ssh_proto_error(s->ppl.ssh, "Received premature higher-"
                                "layer packet, type %d (%s)", pktin->type,
                                ssh2_pkt_type(s->ppl.bpp->pls->kctx,
                                              s->ppl.bpp->pls->actx,
                                              pktin->type));
                return true;
            }

            pq_pop(s->ppl.in_pq);
            pq_push(&s->pq_in_higher, pktin);
        } else {
            /* Anything else is a transport-layer packet that the main
             * process_queue coroutine should handle. */
            return false;
        }
    }
}

PktIn *ssh2_transport_pop(struct ssh2_transport_state *s)
{
    if (ssh2_transport_filter_queue(s))
        return NULL;   /* we've been freed */
    return pq_pop(s->ppl.in_pq);
}

static void ssh2_write_kexinit_lists(
    BinarySink *pktout,
    struct kexinit_algorithm_list kexlists[NKEXLIST],
    Conf *conf, const SshServerConfig *ssc, int remote_bugs,
    const char *hk_host, int hk_port, const ssh_keyalg *hk_prev,
    ssh_transient_hostkey_cache *thc, tree234 *host_cas,
    ssh_key *const *our_hostkeys, int our_nhostkeys,
    bool first_time, bool can_gssapi_keyex, bool transient_hostkey_mode,
    strbuf *kitty_dropped, bool kitty_hk_only)
{
    int i, j, k;
    bool warn;
    /* KiTTY: klink -scan -t restricts the host key types of the SCANNED
     * host only. A jump host's link (chain depth > 0) offers every type
     * and verifies as for a login. */
    const char *kitty_scan_only =
        conf_get_int(conf, CONF_proxy_chain_depth) ? NULL : kitty_hostkey_scan_only;

    int n_preferred_kex;
    const ssh_kexes *preferred_kex[KEX_MAX + 3]; /* +3 for GSSAPI */
    int n_preferred_hk;
    int preferred_hk[HK_MAX];
    int n_preferred_ciphers;
    const ssh2_ciphers *preferred_ciphers[CIPHER_MAX];
    const ssh_compression_alg *preferred_comp;
    const ssh2_macalg *const *maclist;
    int nmacs;

    struct kexinit_algorithm *alg;

    /*
     * Set up the preferred key exchange. (NULL => warn below here)
     */
    n_preferred_kex = 0;
    if (can_gssapi_keyex) {
        preferred_kex[n_preferred_kex++] = &ssh_gssk5_ecdh_kex;
        preferred_kex[n_preferred_kex++] = &ssh_gssk5_sha2_kex;
        preferred_kex[n_preferred_kex++] = &ssh_gssk5_sha1_kex;
    }
    for (i = 0; i < KEX_MAX; i++) {
        switch (kitty_alglist_get(conf, CONF_ssh_kexlist, i)) {
          case KEX_DHGEX:
            preferred_kex[n_preferred_kex++] =
                &ssh_diffiehellman_gex;
            break;
          case KEX_DHGROUP18:
            preferred_kex[n_preferred_kex++] =
                &ssh_diffiehellman_group18;
            break;
          case KEX_DHGROUP17:
            preferred_kex[n_preferred_kex++] =
                &ssh_diffiehellman_group17;
            break;
          case KEX_DHGROUP16:
            preferred_kex[n_preferred_kex++] =
                &ssh_diffiehellman_group16;
            break;
          case KEX_DHGROUP15:
            preferred_kex[n_preferred_kex++] =
                &ssh_diffiehellman_group15;
            break;
          case KEX_DHGROUP14:
            preferred_kex[n_preferred_kex++] =
                &ssh_diffiehellman_group14;
            break;
          case KEX_DHGROUP1:
            preferred_kex[n_preferred_kex++] =
                &ssh_diffiehellman_group1;
            break;
          case KEX_RSA:
            preferred_kex[n_preferred_kex++] =
                &ssh_rsa_kex;
            break;
          /* KiTTY: the SHA-1 variants split out of the three entries above */
          case KEX_DHGEX_SHA1:
            preferred_kex[n_preferred_kex++] =
                &ssh_diffiehellman_gex_sha1only;
            break;
          case KEX_DHGROUP14_SHA1:
            preferred_kex[n_preferred_kex++] =
                &ssh_diffiehellman_group14_sha1only;
            break;
          case KEX_RSA1024_SHA1:
            preferred_kex[n_preferred_kex++] =
                &ssh_rsa1024_kex;
            break;
          case KEX_ECDH:                 /* KiTTY: Curve448 only */
            preferred_kex[n_preferred_kex++] =
                &ssh_ecdh_kex_curve448;
            break;
          case KEX_ECDH_P384:            /* KiTTY: split out of KEX_ECDH */
            preferred_kex[n_preferred_kex++] =
                &ssh_ecdh_kex_nistp384;
            break;
          case KEX_ECDH_P521:
            preferred_kex[n_preferred_kex++] =
                &ssh_ecdh_kex_nistp521;
            break;
          case KEX_ECDH_CURVE25519:
            preferred_kex[n_preferred_kex++] =
                &ssh_ecdh_kex_curve25519;
            break;
          case KEX_ECDH_P256:
            preferred_kex[n_preferred_kex++] =
                &ssh_ecdh_kex_nistp256;
            break;
          case KEX_NTRU_HYBRID:
            preferred_kex[n_preferred_kex++] =
                &ssh_ntru_hybrid_kex;
            break;
          case KEX_MLKEM_25519_HYBRID:
            preferred_kex[n_preferred_kex++] =
                &ssh_mlkem_curve25519_hybrid_kex;
            break;
          case KEX_MLKEM_NIST_HYBRID:
            preferred_kex[n_preferred_kex++] =
                &ssh_mlkem_nist_hybrid_kex;
            break;
          case KEX_MLKEM1024_NIST_HYBRID:      /* KiTTY */
            preferred_kex[n_preferred_kex++] =
                &ssh_mlkem1024_nist_hybrid_kex;
            break;
          case KEX_WARN:
            /* Flag for later. Don't bother if it's the last in
             * the list. */
            if (i < KEX_MAX - 1) {
                preferred_kex[n_preferred_kex++] = NULL;
            }
            break;
        }
    }

    /*
     * Set up the preferred host key types. These are just the ids
     * in the enum in putty.h, so 'warn below here' is indicated
     * by HK_WARN.
     */
    n_preferred_hk = 0;
    for (i = 0; i < HK_MAX; i++) {
        int id = kitty_alglist_get(conf, CONF_ssh_hklist, i);
        /* As above, don't bother with HK_WARN if it's last in the
         * list */
        if (id != HK_WARN || i < HK_MAX - 1)
            preferred_hk[n_preferred_hk++] = id;
    }

    /*
     * Set up the preferred ciphers. (NULL => warn below here)
     */
    n_preferred_ciphers = 0;
    for (i = 0; i < CIPHER_MAX; i++) {
        switch (kitty_alglist_get(conf, CONF_ssh_cipherlist, i)) {
          case CIPHER_BLOWFISH:
            preferred_ciphers[n_preferred_ciphers++] = &ssh2_blowfish;
            break;
          case CIPHER_DES:
            if (conf_get_bool(conf, CONF_ssh2_des_cbc))
                preferred_ciphers[n_preferred_ciphers++] = &ssh2_des;
            break;
          case CIPHER_3DES:
            preferred_ciphers[n_preferred_ciphers++] = &ssh2_3des;
            break;
          case CIPHER_AES:
            preferred_ciphers[n_preferred_ciphers++] = &ssh2_aes;
            break;
          case CIPHER_AESCBC:   /* KiTTY: split out of CIPHER_AES */
            preferred_ciphers[n_preferred_ciphers++] = &ssh2_aes_cbc;
            break;
          case CIPHER_ARCFOUR:
            preferred_ciphers[n_preferred_ciphers++] = &ssh2_arcfour;
            break;
          case CIPHER_CHACHA20:
            preferred_ciphers[n_preferred_ciphers++] = &ssh2_ccp;
            break;
          case CIPHER_AESGCM:
            preferred_ciphers[n_preferred_ciphers++] = &ssh2_aesgcm;
            break;
          case CIPHER_WARN:
            /* Flag for later. Don't bother if it's the last in
             * the list. */
            if (i < CIPHER_MAX - 1) {
                preferred_ciphers[n_preferred_ciphers++] = NULL;
            }
            break;
        }
    }

    /*
     * Set up preferred compression.
     */
    if (conf_get_bool(conf, CONF_compression))
        preferred_comp = &ssh_zlib;
    else
        preferred_comp = &ssh_comp_none;

    for (i = 0; i < NKEXLIST; i++)
        kexlists[i].nalgs = 0;
    /* List key exchange algorithms. */
    warn = false;
    for (i = 0; i < n_preferred_kex; i++) {
        const ssh_kexes *k = preferred_kex[i];
        if (!k) warn = true;
        else for (j = 0; j < k->nkexes; j++) {
                alg = ssh2_kexinit_addalg(&kexlists[KEXLIST_KEX],
                                          k->list[j]->name);
                alg->u.kex.kex = k->list[j];
                alg->u.kex.warn = warn;
            }
    }
    /* List server host key algorithms. */
    if (our_hostkeys) {
        /*
         * In server mode, we just list the algorithms that match the
         * host keys we actually have.
         */
        for (i = 0; i < our_nhostkeys; i++) {
            const ssh_keyalg *keyalg = ssh_key_alg(our_hostkeys[i]);

            alg = ssh2_kexinit_addalg(&kexlists[KEXLIST_HOSTKEY],
                                      keyalg->ssh_id);
            alg->u.hk.hostkey = keyalg;
            alg->u.hk.hkflags = 0;
            alg->u.hk.warn = false;

            uint32_t supported_flags = ssh_keyalg_supported_flags(keyalg);
            static const uint32_t try_flags[] = {
                SSH_AGENT_RSA_SHA2_256,
                SSH_AGENT_RSA_SHA2_512,
            };
            for (size_t i = 0; i < lenof(try_flags); i++) {
                if (try_flags[i] & ~supported_flags)
                    continue;          /* these flags not supported */

                alg = ssh2_kexinit_addalg(
                    &kexlists[KEXLIST_HOSTKEY],
                    ssh_keyalg_alternate_ssh_id(keyalg, try_flags[i]));

                alg->u.hk.hostkey = keyalg;
                alg->u.hk.hkflags = try_flags[i];
                alg->u.hk.warn = false;
            }
        }
    } else if (first_time) {
        /*
         * In the first key exchange, we list all the algorithms we're
         * prepared to cope with, but (if configured to) we prefer
         * those algorithms for which we have a host key for this
         * host.
         *
         * If the host key algorithm is below the warning
         * threshold, we warn even if we did already have a key
         * for it, on the basis that if the user has just
         * reconfigured that host key type to be warned about,
         * they surely _do_ want to be alerted that a server
         * they're actually connecting to is using it.
         */

        bool accept_certs = false;
        {
            host_ca_enum *handle = enum_host_ca_start();
            if (handle) {
                strbuf *name = strbuf_new();
                while (strbuf_clear(name), enum_host_ca_next(handle, name)) {
                    host_ca *hca = host_ca_load(name->s);
                    if (!hca)
                        continue;

                    if (hca->ca_public_key &&
                        cert_expr_match_str(hca->validity_expression,
                                            hk_host, hk_port)) {
                        accept_certs = true;
                        if (add234(host_cas, hca) != hca)
                            host_ca_free(hca);
                    } else {
                        host_ca_free(hca);
                    }
                }
                enum_host_ca_finish(handle);
                strbuf_free(name);
            }
        }

        /* KiTTY: the types of the session's manual host keys first, in the
         * Host keys order. The negotiation picks the first offered type the
         * server has. A pin of a type offered later refused the login
         * ("Host key not in manually configured list"): the manual list
         * supersedes the store and the CAs (ssh/common.c). */
        if (conf_get_str_nthstrkey(conf, CONF_ssh_manual_hostkeys, 0)) {
            const struct kitty_hk00_store *kst = kitty_hk00_get_store();
            warn = false;
            for (i = 0; kst && kst->pinned && i < n_preferred_hk; i++) {
                if (preferred_hk[i] == HK_WARN)
                    warn = true;
                for (j = 0; j < lenof(ssh2_hostkey_algs); j++) {
                    const struct ssh_signkey_with_user_pref_id *a =
                        &ssh2_hostkey_algs[j];
                    if (a->alg->is_certificate)
                        continue;
                    if (a->id != preferred_hk[i])
                        continue;
                    if (kitty_scan_only &&
                        strcmp(a->alg->cache_id, kitty_scan_only))
                        continue;      /* klink -scan -t, one type */
                    if (!kst->pinned(conf, hk_host, hk_port, a->alg->cache_id))
                        continue;
                    alg = ssh2_kexinit_addalg(&kexlists[KEXLIST_HOSTKEY],
                                              a->alg->ssh_id);
                    alg->u.hk.hostkey = a->alg;
                    alg->u.hk.warn = warn;
                }
            }
        }

        if (accept_certs) {
            /* KiTTY: ssh-dss-cert only when a CA for this host accepts
             * it. Otherwise the server falls back to a plain host key. */
            bool kitty_dsa_certs = false;
            {
                host_ca *dh;
                for (int ci = 0; (dh = index234(host_cas, ci)) != NULL; ci++)
                    if (dh->opts.permit_dsa)
                        kitty_dsa_certs = true;
            }
            /* Add all the certificate algorithms first, in preference order */
            warn = false;
            for (i = 0; i < n_preferred_hk; i++) {
                if (preferred_hk[i] == HK_WARN)
                    warn = true;
                for (j = 0; j < lenof(ssh2_hostkey_algs); j++) {
                    const struct ssh_signkey_with_user_pref_id *a =
                        &ssh2_hostkey_algs[j];
                    if (!a->alg->is_certificate)
                        continue;
                    if (a->id != preferred_hk[i])
                        continue;
                    if (a->alg == &opensshcert_ssh_dsa && !kitty_dsa_certs)
                        continue;      /* KiTTY: see above */
                    if (kitty_scan_only &&
                        strcmp(a->alg->cache_id, kitty_scan_only))
                        continue;      /* KiTTY: klink -scan -t, one type */
                    alg = ssh2_kexinit_addalg(&kexlists[KEXLIST_HOSTKEY],
                                              a->alg->ssh_id);
                    alg->u.hk.hostkey = a->alg;
                    alg->u.hk.warn = warn;
                }
            }
        }

        /* Next, add algorithms we already know a key for (unless
         * configured not to do that) */
        warn = false;
        for (i = 0; i < n_preferred_hk; i++) {
            if (preferred_hk[i] == HK_WARN)
                warn = true;
            for (j = 0; j < lenof(ssh2_hostkey_algs); j++) {
                const struct ssh_signkey_with_user_pref_id *a =
                    &ssh2_hostkey_algs[j];
                if (a->alg->is_certificate && accept_certs)
                    continue;          /* already added this one */
                if (a->id != preferred_hk[i])
                    continue;
                if (kitty_scan_only &&
                    strcmp(a->alg->cache_id, kitty_scan_only))
                    continue;          /* KiTTY: klink -scan -t, one type */
                if (conf_get_bool(conf, CONF_ssh_prefer_known_hostkeys) &&
                    have_ssh_host_key(hk_host, hk_port,
                                      a->alg->cache_id)) {
                    alg = ssh2_kexinit_addalg(&kexlists[KEXLIST_HOSTKEY],
                                              a->alg->ssh_id);
                    alg->u.hk.hostkey = a->alg;
                    alg->u.hk.warn = warn;
                }
            }
        }

        /* And finally, everything else */
        warn = false;
        for (i = 0; i < n_preferred_hk; i++) {
            if (preferred_hk[i] == HK_WARN)
                warn = true;
            for (j = 0; j < lenof(ssh2_hostkey_algs); j++) {
                const struct ssh_signkey_with_user_pref_id *a =
                    &ssh2_hostkey_algs[j];
                if (a->alg->is_certificate)
                    continue;
                if (a->id != preferred_hk[i])
                    continue;
                if (kitty_scan_only &&
                    strcmp(a->alg->cache_id, kitty_scan_only))
                    continue;          /* KiTTY: klink -scan -t, one type */
                alg = ssh2_kexinit_addalg(&kexlists[KEXLIST_HOSTKEY],
                                          a->alg->ssh_id);
                alg->u.hk.hostkey = a->alg;
                alg->u.hk.warn = warn;
            }
        }
#ifndef NO_GSSAPI
    } else if (transient_hostkey_mode) {
        /*
         * If we've previously done a GSSAPI KEX, then we list
         * precisely the algorithms for which a previous GSS key
         * exchange has delivered us a host key, because we expect
         * one of exactly those keys to be used in any subsequent
         * non-GSS-based rekey.
         *
         * An exception is if this is the key exchange we
         * triggered for the purposes of populating that cache -
         * in which case the cache will currently be empty, which
         * isn't helpful!
         */
        warn = false;
        for (i = 0; i < n_preferred_hk; i++) {
            if (preferred_hk[i] == HK_WARN)
                warn = true;
            for (j = 0; j < lenof(ssh2_hostkey_algs); j++) {
                if (ssh2_hostkey_algs[j].id != preferred_hk[i])
                    continue;
                if (ssh_transient_hostkey_cache_has(
                        thc, ssh2_hostkey_algs[j].alg)) {
                    alg = ssh2_kexinit_addalg(&kexlists[KEXLIST_HOSTKEY],
                                              ssh2_hostkey_algs[j].alg->ssh_id);
                    alg->u.hk.hostkey = ssh2_hostkey_algs[j].alg;
                    alg->u.hk.warn = warn;
                }
            }
        }
#endif
    } else {
        /*
         * In subsequent key exchanges, we list only the host key
         * algorithm that was selected in the first key exchange,
         * so that we keep getting the same host key and hence
         * don't have to interrupt the user's session to ask for
         * reverification.
         */
        assert(hk_prev);
        alg = ssh2_kexinit_addalg(&kexlists[KEXLIST_HOSTKEY], hk_prev->ssh_id);
        alg->u.hk.hostkey = hk_prev;
        alg->u.hk.warn = false;
    }
    if (can_gssapi_keyex) {
        alg = ssh2_kexinit_addalg(&kexlists[KEXLIST_HOSTKEY], "null");
        alg->u.hk.hostkey = NULL;
    }
    /* List encryption algorithms (client->server then server->client). */
    for (k = KEXLIST_CSCIPHER; k <= KEXLIST_SCCIPHER; k++) {
        warn = false;
#ifdef FUZZING
        alg = ssh2_kexinit_addalg(&kexlists[K], "none");
        alg->u.cipher.cipher = NULL;
        alg->u.cipher.warn = warn;
#endif /* FUZZING */
        for (i = 0; i < n_preferred_ciphers; i++) {
            const ssh2_ciphers *c = preferred_ciphers[i];
            if (!c) warn = true;
            else for (j = 0; j < c->nciphers; j++) {
                    alg = ssh2_kexinit_addalg(&kexlists[k],
                                              c->list[j]->ssh2_id);
                    alg->u.cipher.cipher = c->list[j];
                    alg->u.cipher.warn = warn;
                }
        }
    }

    /*
     * Be prepared to work around the buggy MAC problem. A server with the
     * HMAC key bug keeps upstream's fixed list (no "warn below here" entry).
     */
    if (remote_bugs & BUG_SSH2_HMAC) {
        maclist = buggymacs;
        nmacs = lenof(buggymacs);

        /* List MAC algorithms (client->server then server->client). */
        for (j = KEXLIST_CSMAC; j <= KEXLIST_SCMAC; j++) {
#ifdef FUZZING
            alg = ssh2_kexinit_addalg(kexlists[j], "none");
            alg->u.mac.mac = NULL;
            alg->u.mac.etm = false;
            alg->u.mac.warn = false;
#endif /* FUZZING */
            for (i = 0; i < nmacs; i++) {
                alg = ssh2_kexinit_addalg(&kexlists[j], maclist[i]->name);
                alg->u.mac.mac = maclist[i];
                alg->u.mac.etm = false;
                alg->u.mac.warn = false;
            }
            for (i = 0; i < nmacs; i++) {
                /* For each MAC, there may also be an ETM version,
                 * which we list second. */
                if (maclist[i]->etm_name) {
                    alg = ssh2_kexinit_addalg(&kexlists[j],
                                              maclist[i]->etm_name);
                    alg->u.mac.mac = maclist[i];
                    alg->u.mac.etm = true;
                    alg->u.mac.warn = false;
                }
            }
        }
    } else {
        /*
         * KiTTY: the session's MAC list (CONF_ssh_maclist) with its "warn
         * below here" entry. Offer order, as OpenSSH has it: the
         * encrypt-then-MAC forms of the entries above the line, then their
         * plain forms, then the same two groups of the entries below the line,
         * marked to warn.
         */
        const ssh2_macalg *prefmacs[MAC_MAX];
        int nprefmacs = 0, nabove = -1;
        for (i = 0; i < MAC_MAX; i++) {
            switch (kitty_alglist_get(conf, CONF_ssh_maclist, i)) {
              case MAC_HMAC_SHA256: prefmacs[nprefmacs++] = &ssh_hmac_sha256; break;
              case MAC_HMAC_SHA512: prefmacs[nprefmacs++] = &ssh_hmac_sha512; break;
              case MAC_HMAC_SHA1:   prefmacs[nprefmacs++] = &ssh_hmac_sha1; break;
              case MAC_HMAC_SHA1_96: prefmacs[nprefmacs++] = &ssh_hmac_sha1_96; break;
              case MAC_HMAC_MD5:    prefmacs[nprefmacs++] = &ssh_hmac_md5; break;
              case MAC_WARN:        if (nabove < 0) nabove = nprefmacs; break;
            }
        }
        if (nabove < 0)
            nabove = nprefmacs;

        for (j = KEXLIST_CSMAC; j <= KEXLIST_SCMAC; j++) {
#ifdef FUZZING
            alg = ssh2_kexinit_addalg(kexlists[j], "none");
            alg->u.mac.mac = NULL;
            alg->u.mac.etm = false;
            alg->u.mac.warn = false;
#endif /* FUZZING */
            for (int below = 0; below <= 1; below++) {
                int from = below ? nabove : 0;
                int to = below ? nprefmacs : nabove;
                for (int etm = 1; etm >= 0; etm--) {
                    for (i = from; i < to; i++) {
                        const char *name = etm ? prefmacs[i]->etm_name
                                               : prefmacs[i]->name;
                        if (!name)
                            continue;
                        alg = ssh2_kexinit_addalg(&kexlists[j], name);
                        alg->u.mac.mac = prefmacs[i];
                        alg->u.mac.etm = etm;
                        alg->u.mac.warn = below;
                    }
                }
            }
        }
    }

    /* List client->server compression algorithms,
     * then server->client compression algorithms. (We use the
     * same set twice.) */
    for (j = KEXLIST_CSCOMP; j <= KEXLIST_SCCOMP; j++) {
        assert(lenof(compressions) > 1);
        /* Prefer non-delayed versions */
        alg = ssh2_kexinit_addalg(&kexlists[j], preferred_comp->name);
        alg->u.comp.comp = preferred_comp;
        alg->u.comp.delayed = false;
        if (preferred_comp->delayed_name) {
            alg = ssh2_kexinit_addalg(&kexlists[j],
                                      preferred_comp->delayed_name);
            alg->u.comp.comp = preferred_comp;
            alg->u.comp.delayed = true;
        }
        for (i = 0; i < lenof(compressions); i++) {
            const ssh_compression_alg *c = compressions[i];
            alg = ssh2_kexinit_addalg(&kexlists[j], c->name);
            alg->u.comp.comp = c;
            alg->u.comp.delayed = false;
            if (c->delayed_name) {
                alg = ssh2_kexinit_addalg(&kexlists[j], c->delayed_name);
                alg->u.comp.comp = c;
                alg->u.comp.delayed = true;
            }
        }
    }

    /*
     * KiTTY: [KiTTY] weakcrypto=refuse - entries below the "warn below here"
     * entry are not offered (kex, host key, cipher, MAC). The negotiation then
     * picks a common entry above the line or ends with "Couldn't agree". A
     * stored host key of a type left out: kitty_refuse_stored_types, for the
     * new-host-key prompt (ssh/common.c). klink -scan: not filtered, it
     * fetches a key and does not log in.
     */
    if (!our_hostkeys && first_time && !kitty_hk_only) {
        sfree(kitty_refuse_stored_types);
        kitty_refuse_stored_types = NULL;
    }
    if (!our_hostkeys && kitty_refuse_for(conf)) {
        static const int klists[] = {
            KEXLIST_KEX, KEXLIST_HOSTKEY, KEXLIST_CSCIPHER,
            KEXLIST_SCCIPHER, KEXLIST_CSMAC, KEXLIST_SCMAC };
        strbuf *stored = strbuf_new();
        for (size_t li = 0; li < lenof(klists); li++) {
            struct kexinit_algorithm_list *l = &kexlists[klists[li]];
            size_t out = 0;
            if (kitty_hk_only && klists[li] == KEXLIST_HOSTKEY)
                continue;          /* the verification rekey: set below */
            for (size_t ai = 0; ai < l->nalgs; ai++) {
                struct kexinit_algorithm *a = &l->algs[ai];
                bool below;
                switch (klists[li]) {
                  case KEXLIST_KEX:
                    below = a->u.kex.warn; break;
                  case KEXLIST_HOSTKEY:
                    below = a->u.hk.hostkey && a->u.hk.warn; break;
                  case KEXLIST_CSCIPHER: case KEXLIST_SCCIPHER:
                    below = a->u.cipher.warn; break;
                  default:
                    below = a->u.mac.warn; break;
                }
                if (!below) {
                    l->algs[out++] = *a;
                    continue;
                }
                /* the server-to-client lists repeat the client-to-server
                 * ones: logged once */
                if (kitty_dropped && klists[li] != KEXLIST_SCCIPHER &&
                    klists[li] != KEXLIST_SCMAC)
                    add_to_commasep_pl(kitty_dropped, a->name);
            }
            l->nalgs = out;
        }
        /* stored types with no entry left in the offer (rsa: three names,
         * one stored key) */
        if (first_time) {
            for (j = 0; j < lenof(ssh2_hostkey_algs); j++) {
                const ssh_keyalg *ka = ssh2_hostkey_algs[j].alg;
                bool offered = false, seen = false;
                if (ka->is_certificate)
                    continue;
                for (k = 0; k < j; k++)
                    if (!ssh2_hostkey_algs[k].alg->is_certificate &&
                        !strcmp(ssh2_hostkey_algs[k].alg->cache_id,
                                ka->cache_id))
                        seen = true;
                if (seen)
                    continue;
                for (size_t ai = 0; ai < kexlists[KEXLIST_HOSTKEY].nalgs; ai++) {
                    const ssh_keyalg *oa =
                        kexlists[KEXLIST_HOSTKEY].algs[ai].u.hk.hostkey;
                    if (oa && !strcmp(oa->cache_id, ka->cache_id))
                        offered = true;
                }
                if (!offered && have_ssh_host_key(hk_host, hk_port,
                                                  ka->cache_id)) {
                    /* the stored key's fingerprint, else its type */
                    const struct kitty_hk00_store *kst =
                        kitty_hk00_get_store();
                    char *fp = kst && kst->fingerprint ?
                        kst->fingerprint(hk_host, hk_port, ka->cache_id, 1) :
                        NULL;
                    if (stored->len)
                        put_datapl(stored, PTRLEN_LITERAL(", "));
                    if (fp) {
                        char *named = kitty_hostkey_fp_named(fp);
                        put_dataz(stored, named);
                        sfree(named);
                    } else
                        put_dataz(stored,
                                  kitty_hostkey_type_name(ka->cache_id));
                    sfree(fp);
                }
            }
            sfree(kitty_refuse_stored_types);
            kitty_refuse_stored_types = stored->len ?
                dupstr(stored->s) : NULL;
        }
        strbuf_free(stored);
    }

    /*
     * KiTTY: the migration connection's first key exchange
     * (kitty/kitty_hkverify.h): as host key types only the stored types
     * below the "warn below here" entry, in the session's host key order,
     * every algorithm of each (rsa: three names), no warning for them. The key
     * exchange, cipher and MAC lists stay as above. A session with pins (the
     * pin migration): the pinned types below the line instead.
     */
    if (kitty_hk_only) {
        struct kexinit_algorithm_list *l = &kexlists[KEXLIST_HOSTKEY];
        const struct kitty_hk00_store *kitty_kst = kitty_hk00_get_store();
        bool kitty_pins =
            conf_get_str_nthstrkey(conf, CONF_ssh_manual_hostkeys, 0) != NULL;
        size_t out = 0;
        bool below = false;
        for (size_t ai = 0; ai < l->nalgs; ai++)
            if (!l->algs[ai].u.hk.hostkey)
                l->algs[out++] = l->algs[ai];     /* not a key type */
        l->nalgs = out;
        for (k = 0; k < HK_MAX; k++) {
            int id = kitty_alglist_get(conf, CONF_ssh_hklist, k);
            if (id == HK_WARN) {
                below = true;
                continue;
            }
            if (!below)
                continue;
            for (j = 0; j < lenof(ssh2_hostkey_algs); j++) {
                const ssh_keyalg *ka = ssh2_hostkey_algs[j].alg;
                bool dup = false;
                if (ssh2_hostkey_algs[j].id != id || ka->is_certificate)
                    continue;
                if (kitty_pins ? !(kitty_kst && kitty_kst->pinned &&
                                   kitty_kst->pinned(conf, hk_host, hk_port,
                                                     ka->cache_id)) :
                    !have_ssh_host_key(hk_host, hk_port, ka->cache_id))
                    continue;
                for (size_t ai = 0; ai < l->nalgs; ai++)
                    if (l->algs[ai].u.hk.hostkey == ka)
                        dup = true;
                if (dup)
                    continue;
                alg = ssh2_kexinit_addalg(l, ka->ssh_id);
                alg->u.hk.hostkey = ka;
                alg->u.hk.warn = false;
            }
        }
    }

    /*
     * Finally, format the lists into text and write them into the
     * outgoing KEXINIT packet.
     */
    for (i = 0; i < NKEXLIST; i++) {
        strbuf *list = strbuf_new();
        if (ssc && ssc->kex_override[i].ptr) {
            put_datapl(list, ssc->kex_override[i]);
        } else {
            for (j = 0; j < kexlists[i].nalgs; j++)
                add_to_commasep_pl(list, kexlists[i].algs[j].name);
        }
        if (i == KEXLIST_KEX && first_time) {
            /* both strict-KEX forms (see kex_strict_c above) */
            if (our_hostkeys) {        /* we're the server */
                add_to_commasep_pl(list, ext_info_s);
                add_to_commasep_pl(list, kex_strict_s_std);
                add_to_commasep_pl(list, kex_strict_s);
            } else {                   /* we're the client */
                add_to_commasep_pl(list, ext_info_c);
                add_to_commasep_pl(list, kex_strict_c_std);
                add_to_commasep_pl(list, kex_strict_c);
            }
        }
        put_stringsb(pktout, list);
    }
    /* List client->server languages. Empty list. */
    put_stringz(pktout, "");
    /* List server->client languages. Empty list. */
    put_stringz(pktout, "");
}

struct server_hostkeys {
    int *indices;
    size_t n, size;
};

static bool kexinit_keyword_found(ptrlen list, ptrlen keyword)
{
    for (ptrlen word; get_commasep_word(&list, &word) ;)
        if (ptrlen_eq_ptrlen(word, keyword))
            return true;
    return false;
}

typedef struct ScanKexinitsResult {
    bool success;

    /* only if success is false */
    enum {
        SKR_INCOMPLETE,
        SKR_UNKNOWN_ID,
        SKR_NO_AGREEMENT,
    } error;

    const char *kind; /* what kind of thing did we fail to sort out? */
    ptrlen desc;      /* and what was it? or what was the available list? */
} ScanKexinitsResult;

static ScanKexinitsResult ssh2_scan_kexinits(
    ptrlen client_kexinit, ptrlen server_kexinit, bool we_are_server,
    struct kexinit_algorithm_list kexlists[NKEXLIST],
    const ssh_kex **kex_alg, const ssh_keyalg **hostkey_alg,
    transport_direction *cs, transport_direction *sc,
    bool *warn_kex, bool *warn_hk, bool *warn_cscipher, bool *warn_sccipher,
    bool *ignore_guess_cs_packet, bool *ignore_guess_sc_packet,
    struct server_hostkeys *server_hostkeys, unsigned *hkflags,
    bool *can_send_ext_info, bool first_time, bool *strict_kex)
{
    BinarySource client[1], server[1];
    int i;
    bool guess_correct;
    ptrlen clists[NKEXLIST], slists[NKEXLIST];
    const struct kexinit_algorithm *selected[NKEXLIST];

    BinarySource_BARE_INIT_PL(client, client_kexinit);
    BinarySource_BARE_INIT_PL(server, server_kexinit);

    /* Skip packet type bytes and random cookies. */
    get_data(client, 1 + 16);
    get_data(server, 1 + 16);

    guess_correct = true;

    /* Find the matching string in each list, and map it to its
     * kexinit_algorithm structure. */
    for (i = 0; i < NKEXLIST; i++) {
        ptrlen clist, slist, cword, sword, found;
        bool cfirst, sfirst;
        int j;

        clists[i] = get_string(client);
        slists[i] = get_string(server);
        if (get_err(client) || get_err(server)) {
            ScanKexinitsResult skr = {
                .success = false, .error = SKR_INCOMPLETE,
            };
            return skr;
        }

        for (cfirst = true, clist = clists[i];
             get_commasep_word(&clist, &cword); cfirst = false)
            for (sfirst = true, slist = slists[i];
                 get_commasep_word(&slist, &sword); sfirst = false)
                if (ptrlen_eq_ptrlen(cword, sword)) {
                    found = cword;
                    goto found_match;
                }

        /* No matching string found in the two lists. Delay reporting
         * a fatal error until below, because sometimes it turns out
         * not to be fatal. */
        selected[i] = NULL;

        /*
         * However, even if a failure to agree on any algorithm at all
         * is not completely fatal (e.g. because it's the MAC
         * negotiation for a cipher that comes with a built-in MAC),
         * it still invalidates the guessed key exchange packet. (RFC
         * 4253 section 7, not contradicted by OpenSSH's
         * PROTOCOL.chacha20poly1305 or as far as I can see by their
         * code.)
         */
        guess_correct = false;

        continue;

      found_match:

        selected[i] = NULL;
        for (j = 0; j < kexlists[i].nalgs; j++) {
            if (ptrlen_eq_ptrlen(found, kexlists[i].algs[j].name)) {
                selected[i] = &kexlists[i].algs[j];
                break;
            }
        }
        if (!selected[i]) {
            /*
             * In the client, this should never happen! But in the
             * server, where we allow manual override on the command
             * line of the exact KEXINIT strings, it can happen
             * because the command line contained a typo. So we
             * produce a reasonably useful message instead of an
             * assertion failure.
             */
            ScanKexinitsResult skr = {
                .success = false, .error = SKR_UNKNOWN_ID,
                .kind = kexlist_descr[i], .desc = found,
            };
            return skr;
        }

        /*
         * If the kex or host key algorithm is not the first one in
         * both sides' lists, that means the guessed key exchange
         * packet (if any) is officially wrong.
         */
        if ((i == KEXLIST_KEX || i == KEXLIST_HOSTKEY) && !(cfirst && sfirst))
            guess_correct = false;
    }

    /*
     * Skip language strings in both KEXINITs, and read the flags
     * saying whether a guessed KEX packet follows.
     */
    get_string(client);
    get_string(client);
    get_string(server);
    get_string(server);
    if (ignore_guess_cs_packet)
        *ignore_guess_cs_packet = get_bool(client) && !guess_correct;
    if (ignore_guess_sc_packet)
        *ignore_guess_sc_packet = get_bool(server) && !guess_correct;

    /*
     * Now transcribe the selected algorithm set into the output data.
     */
    for (i = 0; i < NKEXLIST; i++) {
        const struct kexinit_algorithm *alg;

        /*
         * If we've already selected a cipher which requires a
         * particular MAC, then just select that. This is the case in
         * which it's not a fatal error if the actual MAC string lists
         * didn't include any matching error.
         */
        if (i == KEXLIST_CSMAC && cs->cipher &&
            cs->cipher->required_mac) {
            cs->mac = cs->cipher->required_mac;
            cs->etm_mode = !!(cs->mac->etm_name);
            continue;
        }
        if (i == KEXLIST_SCMAC && sc->cipher &&
            sc->cipher->required_mac) {
            sc->mac = sc->cipher->required_mac;
            sc->etm_mode = !!(sc->mac->etm_name);
            continue;
        }

        alg = selected[i];
        if (!alg) {
            /*
             * Otherwise, any match failure _is_ a fatal error.
             */
            ScanKexinitsResult skr = {
                .success = false, .error = SKR_NO_AGREEMENT,
                .kind = kexlist_descr[i], .desc = slists[i],
            };
            return skr;
        }

        switch (i) {
          case KEXLIST_KEX:
            *kex_alg = alg->u.kex.kex;
            *warn_kex = alg->u.kex.warn;
            break;

          case KEXLIST_HOSTKEY:
            /*
             * Fail if we ended up agreeing the "null" host key type
             * for any KEX method other than GSS KEX.
             */
            if (alg->u.hk.hostkey == NULL &&
                (*kex_alg)->main_type != KEXTYPE_GSS) {
                ScanKexinitsResult skr = {
                    .success = false, .error = SKR_NO_AGREEMENT,
                    .kind = kexlist_descr[i], .desc = slists[i],
                };
                return skr;
            }

            *hostkey_alg = alg->u.hk.hostkey;
            *hkflags = alg->u.hk.hkflags;
            *warn_hk = alg->u.hk.warn;
            break;

          case KEXLIST_CSCIPHER:
            cs->cipher = alg->u.cipher.cipher;
            *warn_cscipher = alg->u.cipher.warn;
            break;

          case KEXLIST_SCCIPHER:
            sc->cipher = alg->u.cipher.cipher;
            *warn_sccipher = alg->u.cipher.warn;
            break;

          case KEXLIST_CSMAC:
            cs->mac = alg->u.mac.mac;
            cs->etm_mode = alg->u.mac.etm;
            cs->mac_warn = alg->u.mac.warn;
            break;

          case KEXLIST_SCMAC:
            sc->mac = alg->u.mac.mac;
            sc->etm_mode = alg->u.mac.etm;
            sc->mac_warn = alg->u.mac.warn;
            break;

          case KEXLIST_CSCOMP:
            cs->comp = alg->u.comp.comp;
            cs->comp_delayed = alg->u.comp.delayed;
            break;

          case KEXLIST_SCCOMP:
            sc->comp = alg->u.comp.comp;
            sc->comp_delayed = alg->u.comp.delayed;
            break;

          default:
            unreachable("Bad list index in scan_kexinits");
        }
    }

    /*
     * Check whether the other side advertised support for EXT_INFO.
     */
    if (kexinit_keyword_found(
            we_are_server ? clists[KEXLIST_KEX] : slists[KEXLIST_KEX],
            we_are_server ? ext_info_c : ext_info_s))
        *can_send_ext_info = true;

    /*
     * Check whether the other side advertised support for kex-strict,
     * in its first KEXINIT only (draft-ietf-sshm-strict-kex-03 section
     * 3.1: the names MUST be ignored in later ones). Either form counts:
     * we offered both, so the peer's form always has a match on our side.
     */
    if (first_time) {
        ptrlen peer = we_are_server ? clists[KEXLIST_KEX] : slists[KEXLIST_KEX];
        if (kexinit_keyword_found(
                peer, we_are_server ? kex_strict_c_std : kex_strict_s_std) ||
            kexinit_keyword_found(
                peer, we_are_server ? kex_strict_c : kex_strict_s))
            *strict_kex = true;
    }

    if (server_hostkeys) {
        /*
         * Finally, make an auxiliary pass over the server's host key
         * list to find all the host key algorithms offered by the
         * server which we know about at all, whether we selected each
         * one or not. We return these as a list of indices into the
         * constant ssh2_hostkey_algs[] array.
         */
        ptrlen list = slists[KEXLIST_HOSTKEY];
        for (ptrlen word; get_commasep_word(&list, &word) ;) {
            for (i = 0; i < lenof(ssh2_hostkey_algs); i++)
                if (ptrlen_eq_string(word, ssh2_hostkey_algs[i].alg->ssh_id)) {
                    sgrowarray(server_hostkeys->indices, server_hostkeys->size,
                               server_hostkeys->n);
                    server_hostkeys->indices[server_hostkeys->n++] = i;
                    break;
                }
        }
    }

    ScanKexinitsResult skr = { .success = true };
    return skr;
}

static void ssh2_report_scan_kexinits_error(Ssh *ssh, ScanKexinitsResult skr)
{
    assert(!skr.success);

    switch (skr.error) {
      case SKR_INCOMPLETE:
        /* Report a better error than the spurious "Couldn't
         * agree" that we'd generate if we pressed on regardless
         * and treated the empty get_string() result as genuine */
        ssh_proto_error(ssh, "KEXINIT packet was incomplete");
        break;
      case SKR_UNKNOWN_ID:
        ssh_sw_abort(ssh, "Selected %s \"%.*s\" does not correspond to "
                     "any supported algorithm",
                     skr.kind, PTRLEN_PRINTF(skr.desc));
        break;
      case SKR_NO_AGREEMENT:
        ssh_sw_abort(ssh, "Couldn't agree a %s (available: %.*s)",
                     skr.kind, PTRLEN_PRINTF(skr.desc));
        break;
      default:
        unreachable("bad ScanKexinitsResult");
    }
}

static inline bool delay_outgoing_kexinit(struct ssh2_transport_state *s)
{
    if (!(s->ppl.remote_bugs & BUG_REQUIRES_FILTERED_KEXINIT))
        return false;   /* bug flag not enabled => no need to delay */
    if (s->incoming_kexinit->len)
        return false; /* already got a remote KEXINIT we can filter against */
    return true;
}

static void filter_outgoing_kexinit(struct ssh2_transport_state *s)
{
    strbuf *pktout = strbuf_new();
    BinarySource osrc[1], isrc[1];
    BinarySource_BARE_INIT(
        osrc, s->outgoing_kexinit->u, s->outgoing_kexinit->len);
    BinarySource_BARE_INIT(
        isrc, s->incoming_kexinit->u, s->incoming_kexinit->len);

    /* Skip the packet type bytes from both packets */
    get_byte(osrc);
    get_byte(isrc);

    /* Copy our cookie into the real output packet; skip their cookie */
    put_datapl(pktout, get_data(osrc, 16));
    get_data(isrc, 16);

    /*
     * Now we expect NKEXLIST+2 name-lists. We write into the outgoing
     * packet a subset of our intended outgoing one, containing only
     * names mentioned in the incoming out.
     *
     * NKEXLIST+2 because for this purpose we treat the 'languages'
     * lists the same as the rest. In the rest of this code base we
     * ignore those.
     */
    strbuf *out = strbuf_new();
    for (size_t i = 0; i < NKEXLIST+2; i++) {
        strbuf_clear(out);
        ptrlen olist = get_string(osrc), ilist = get_string(isrc);
        for (ptrlen oword; get_commasep_word(&olist, &oword) ;) {
            ptrlen searchword = oword;
            ptrlen ilist_copy = ilist;

            /*
             * Special case: the kex_strict keywords are
             * asymmetrically named, so if we're contemplating
             * including one of them in our filtered KEXINIT, we
             * should search the other side's KEXINIT for the _other_
             * one, not the same one.
             */
            if (i == KEXLIST_KEX) {
                if (ptrlen_eq_ptrlen(oword, kex_strict_c))
                    searchword = kex_strict_s;
                else if (ptrlen_eq_ptrlen(oword, kex_strict_s))
                    searchword = kex_strict_c;
                else if (ptrlen_eq_ptrlen(oword, kex_strict_c_std))
                    searchword = kex_strict_s_std;
                else if (ptrlen_eq_ptrlen(oword, kex_strict_s_std))
                    searchword = kex_strict_c_std;
            }

            bool add = false;
            for (ptrlen iword; get_commasep_word(&ilist_copy, &iword) ;) {
                if (ptrlen_eq_ptrlen(searchword, iword)) {
                    /* Found this word in the incoming list. */
                    add = true;
                    break;
                }
            }

            if (i == KEXLIST_KEX && ptrlen_eq_string(oword, "ext-info-c")) {
                /* Special case: this will _never_ match anything from the
                 * server, and we need it to enable SHA-2 based RSA.
                 *
                 * If this ever turns out to confuse any server all by
                 * itself then I suppose we'll need an even more
                 * draconian bug flag to exclude that too. (Obv, such
                 * a server wouldn't be able to speak SHA-2 RSA
                 * anyway.) */
                add = true;
            }

            if (add)
                add_to_commasep_pl(out, oword);
        }
        put_stringpl(pktout, ptrlen_from_strbuf(out));
    }
    strbuf_free(out);

    /*
     * Finally, copy the remaining parts of our intended KEXINIT.
     */
    put_bool(pktout, get_bool(osrc));  /* first-kex-packet-follows */
    put_uint32(pktout, get_uint32(osrc)); /* reserved word */

    /*
     * Dump this data into s->outgoing_kexinit in place of what we had
     * there before. We need to remember the KEXINIT we _really_ sent,
     * not the one we'd have liked to send, since the host key
     * signature will be validated against the former.
     */
    strbuf_shrink_to(s->outgoing_kexinit, 1); /* keep the type byte */
    put_datapl(s->outgoing_kexinit, ptrlen_from_strbuf(pktout));
    strbuf_free(pktout);
}

void ssh2transport_finalise_exhash(struct ssh2_transport_state *s)
{
    put_datapl(s->exhash, ptrlen_from_strbuf(s->kex_shared_secret));
    assert(ssh_hash_alg(s->exhash)->hlen <= sizeof(s->exchange_hash));
    ssh_hash_final(s->exhash, s->exchange_hash);
    s->exhash = NULL;

#if 0
    debug("Exchange hash is:\n");
    dmemdump(s->exchange_hash, s->kex_alg->hash->hlen);
#endif
}

static void ssh2_transport_process_queue(PacketProtocolLayer *ppl)
{
    struct ssh2_transport_state *s =
        container_of(ppl, struct ssh2_transport_state, ppl);
    PktIn *pktin;
    PktOut *pktout;

    /* Filter centrally handled messages off the front of the queue on
     * every entry to this coroutine, no matter where we're resuming
     * from, even if we're _not_ looping on pq_pop. That way we can
     * still proactively handle those messages even if we're waiting
     * for a user response. */
    if (ssh2_transport_filter_queue(s))
        return;   /* we've been freed */

    crBegin(s->crState);

    s->in.cipher = s->out.cipher = NULL;
    s->in.mac = s->out.mac = NULL;
    s->in.comp = s->out.comp = NULL;

    s->got_session_id = false;
    s->need_gss_transient_hostkey = false;
    s->warned_about_no_gss_transient_hostkey = false;

  begin_key_exchange:

#ifndef NO_GSSAPI
    if (s->need_gss_transient_hostkey) {
        /*
         * This flag indicates a special case in which we must not do
         * GSS key exchange even if we could. (See comments below,
         * where the flag was set on the previous key exchange.)
         */
        s->can_gssapi_keyex = false;
    } else if (conf_get_bool(s->conf, CONF_try_gssapi_kex)) {
        /*
         * We always check if we have GSS creds before we come up with
         * the kex algorithm list, otherwise future rekeys will fail
         * when creds expire. To make this so, this code section must
         * follow the begin_key_exchange label above, otherwise this
         * section would execute just once per-connection.
         *
         * Update GSS state unless the reason we're here is that a
         * timer just checked the GSS state and decided that we should
         * rekey to update delegated credentials. In that case, the
         * state is "fresh".
         */
        if (s->rekey_class != RK_GSS_UPDATE)
            ssh2_transport_gss_update(s, true);

        /* Do GSSAPI KEX when capable */
        s->can_gssapi_keyex = s->gss_status & GSS_KEX_CAPABLE;

        /*
         * But not when failure is likely. [ GSS implementations may
         * attempt (and fail) to use a ticket that is almost expired
         * when retrieved from the ccache that actually expires by the
         * time the server receives it. ]
         *
         * Note: The first time always try KEXGSS if we can, failures
         * will be very rare, and disabling the initial GSS KEX is
         * worse. Some day GSS libraries will ignore cached tickets
         * whose lifetime is critically short, and will instead use
         * fresh ones.
         */
        if (!s->got_session_id && (s->gss_status & GSS_CTXT_MAYFAIL) != 0)
            s->can_gssapi_keyex = false;
#ifdef KITTY_TEST_BUILD_LABEL
        /* test door: GSSAPI kex counted usable without a Kerberos ticket,
         * for the hostile-server legs ("null" host key type, GSSAPI group
         * exchange). The test guests have no Kerberos. */
        if (getenv("KITTY_TEST_GSSKEX_CAPABLE"))
            s->can_gssapi_keyex = true;
#endif
        s->gss_delegate = conf_get_bool(s->conf, CONF_gssapifwd);
    } else {
        s->can_gssapi_keyex = false;
    }
#endif

    s->ppl.bpp->pls->kctx = SSH2_PKTCTX_NOKEX;

    /* KiTTY: kitty.exe, the pin migration case (kitty/kitty_hkverify.h):
     * the "Migrate pinned host key" message box before the first key
     * exchange, weakcrypto=refuse and prompt. Yes: the session restarts
     * as the migration connection. No: the connection goes on as before
     * (refuse: it ends with the pinned type's line). */
    if (!s->got_session_id && !s->ssc && kitty_pin_ask_case(s)) {
        s->spr = kitty_pin_ask(s);
        crMaybeWaitUntilV(s->spr.kind != SPRK_INCOMPLETE);
        if (s->spr.kind == SPRK_OK &&
            kitty_hkverify_ui->restart(s->ppl.seat)) {
            /* the restart closes this connection: wait for it */
            ppl_logevent("%s", KT_HKMIG_RESTART);
            s->kitty_verify_state = KHKV_ST_RESTART;
            crMaybeWaitUntilV(s->kitty_verify_state != KHKV_ST_RESTART);
        }
    }

    /*
     * Construct our KEXINIT packet, in a strbuf so we can refer to it
     * later.
     */
    strbuf_clear(s->outgoing_kexinit);
    put_byte(s->outgoing_kexinit, SSH2_MSG_KEXINIT);
    random_read(strbuf_append(s->outgoing_kexinit, 16), 16);
    strbuf_clear(s->kitty_refuse_dropped);
    /* KiTTY: a host key migration connection (kitty/kitty_hkverify.h)? */
    if (!s->got_session_id && !s->ssc && kitty_verify_mode(s))
        return; /* we just called a fatal error function */
    ssh2_write_kexinit_lists(
        BinarySink_UPCAST(s->outgoing_kexinit), s->kexlists,
        s->conf, s->ssc, s->ppl.remote_bugs,
        s->savedhost, s->savedport, s->hostkey_alg, s->thc, s->host_cas,
        s->hostkeys, s->nhostkeys,
        !s->got_session_id, s->can_gssapi_keyex,
        s->gss_kex_used && !s->need_gss_transient_hostkey,
        s->kitty_refuse_dropped,
        !s->got_session_id && s->kitty_verify_state == KHKV_ST_FIRST);
    if (s->kitty_refuse_dropped->len && !s->got_session_id)
        ppl_logevent("Not offered, below \"warn below here\" "
                     "(weakcrypto=refuse): %s", s->kitty_refuse_dropped->s);
    if (!s->got_session_id && kitty_refuse_stored_types)
        ppl_logevent(KT_WEAKCRYPTO_STORED_NOT_OFFERED,
                     kitty_refuse_stored_types);
    /* KiTTY: weakcrypto=refuse left a list empty, or every pinned host key
     * type out: the connection ends before the KEXINIT is sent */
    if (!s->got_session_id && !s->ssc && kitty_refuse_offer_check(s))
        return; /* we just called a fatal error function */
    /* First KEX packet does _not_ follow, because we're not that brave. */
    put_bool(s->outgoing_kexinit, false);
    put_uint32(s->outgoing_kexinit, 0);             /* reserved */

    /*
     * Send our KEXINIT, most of the time.
     *
     * An exception: in BUG_REQUIRES_FILTERED_KEXINIT mode, we have to
     * have seen at least one KEXINIT from the server first, so that
     * we can filter our own KEXINIT down to contain only algorithms
     * the server mentioned.
     *
     * But we only need to do this on the _first_ key exchange, when
     * we've never seen a KEXINIT from the server before. In rekeys,
     * we still have the server's previous KEXINIT lying around, so we
     * can filter based on that.
     *
     * (And a good thing too, since the way you _initiate_ a rekey is
     * by sending your KEXINIT, so we'd have no way to prod the server
     * into sending its first!)
     */
    s->kexinit_delayed = delay_outgoing_kexinit(s);
    if (!s->kexinit_delayed) {
        if (s->ppl.remote_bugs & BUG_REQUIRES_FILTERED_KEXINIT) {
            /* Filter based on the KEXINIT from the previous exchange */
            filter_outgoing_kexinit(s);
        }

        pktout = ssh_bpp_new_pktout(s->ppl.bpp, SSH2_MSG_KEXINIT);
        put_data(pktout, s->outgoing_kexinit->u + 1,
                 s->outgoing_kexinit->len - 1); /* omit type byte */
        pq_push(s->ppl.out_pq, pktout);
    }

    /*
     * Flag that KEX is in progress.
     */
    s->kex_in_progress = true;

    /*
     * Wait for the other side's KEXINIT, and save it.
     */
    crMaybeWaitUntilV((pktin = ssh2_transport_pop(s)) != NULL);
    if (pktin->type != SSH2_MSG_KEXINIT) {
        ssh_proto_error(s->ppl.ssh, "Received unexpected packet when "
                        "expecting KEXINIT, type %d (%s)", pktin->type,
                        ssh2_pkt_type(s->ppl.bpp->pls->kctx,
                                      s->ppl.bpp->pls->actx, pktin->type));
        return;
    }
    strbuf_clear(s->incoming_kexinit);
    put_byte(s->incoming_kexinit, SSH2_MSG_KEXINIT);
    put_data(s->incoming_kexinit, get_ptr(pktin), get_avail(pktin));

    /*
     * If we've delayed sending our KEXINIT so as to filter it down to
     * only things the server won't choke on, send ours now.
     */
    if (s->kexinit_delayed) {
        filter_outgoing_kexinit(s);
        pktout = ssh_bpp_new_pktout(s->ppl.bpp, SSH2_MSG_KEXINIT);
        put_data(pktout, s->outgoing_kexinit->u + 1,
                 s->outgoing_kexinit->len - 1); /* omit type byte */
        pq_push(s->ppl.out_pq, pktout);
    }

    /*
     * Work through the two KEXINIT packets in parallel to find the
     * selected algorithm identifiers.
     */
    {
        struct server_hostkeys hks = { NULL, 0, 0 };

        ScanKexinitsResult skr = ssh2_scan_kexinits(
                ptrlen_from_strbuf(s->client_kexinit),
                ptrlen_from_strbuf(s->server_kexinit), s->ssc != NULL,
                s->kexlists, &s->kex_alg, &s->hostkey_alg, s->cstrans,
                s->sctrans, &s->warn_kex, &s->warn_hk, &s->warn_cscipher,
                &s->warn_sccipher, NULL, &s->ignorepkt, &hks,
                &s->hkflags, &s->can_send_ext_info, !s->got_session_id,
                &s->strict_kex);

        if (!skr.success) {
            sfree(hks.indices);
            /* KiTTY: a migration connection, the server has none of the
             * stored types (kitty/kitty_hkverify.h) */
            if (skr.error == SKR_NO_AGREEMENT &&
                s->kitty_verify_state == KHKV_ST_FIRST &&
                !strcmp(skr.kind, "host key algorithm")) {
                ppl_logevent("%s", KT_HKMIG_NOT_POSSIBLE);
                kitty_weak_line_to_stderr(KT_HKMIG_NOT_POSSIBLE);
            /* KiTTY: weakcrypto=refuse left entries out: the cause line,
             * also on standard error (klink, kscp, ksftp). The fatal
             * message that follows lists the server's algorithms. */
            } else if (skr.error == SKR_NO_AGREEMENT &&
                       s->kitty_refuse_dropped->len) {
                char *line = dupprintf(
                    "Refused: no common %s above \"warn below here\" "
                    "(weakcrypto=refuse). Not offered: %s", skr.kind,
                    s->kitty_refuse_dropped->s);
                ppl_logevent("%s", line);
                kitty_weak_line_to_stderr(line);
                sfree(line);
            }
            ssh2_report_scan_kexinits_error(s->ppl.ssh, skr);
            return; /* we just called a fatal error function */
        }

        /*
         * If we've just turned on strict kex mode, say so, and
         * retrospectively fault any pre-KEXINIT extraneous packets.
         */
        if (!s->got_session_id && s->strict_kex) {
            ppl_logevent("Enabling strict key exchange semantics");
            if (s->seen_non_kexinit) {
                ssh_proto_error(s->ppl.ssh, "Received a packet before KEXINIT "
                                "in strict-kex mode");
                sfree(hks.indices);
                return;
            }
        }

        /*
         * In addition to deciding which host key we're actually going
         * to use, we should make a list of the host keys offered by
         * the server which we _don't_ have cached. These will be
         * offered as cross-certification options by ssh_get_specials.
         *
         * We also count the key we're currently using for KEX as one
         * we've already got, because by the time this menu becomes
         * visible, it will be.
         */
        s->n_uncert_hostkeys = 0;

        for (int i = 0; i < hks.n; i++) {
            int j = hks.indices[i];
            if (ssh2_hostkey_algs[j].alg != s->hostkey_alg &&
                ssh2_hostkey_algs[j].alg->cache_id &&
                !have_ssh_host_key(s->savedhost, s->savedport,
                                   ssh2_hostkey_algs[j].alg->cache_id)) {
                s->uncert_hostkeys[s->n_uncert_hostkeys++] = j;
            }
        }

        /* KiTTY: weakcrypto=refuse - a stored type the server lists, left
         * out of the offer: the candidate for the verification of a new
         * host key (kitty/kitty_hkverify.h) */
        if (!s->got_session_id && !s->ssc) {
            if (s->kitty_verify_state == KHKV_ST_FIRST) {
                /* a migration connection: the type to store after the
                 * login. None: the connection ends here. */
                if (!kitty_verify_target(s, hks.indices, hks.n)) {
                    sfree(hks.indices);
                    return; /* we just called a fatal error function */
                }
            } else {
                kitty_verify_candidate(s, hks.indices, hks.n);
            }
        }

        sfree(hks.indices);
    }

    if (s->warn_kex) {
        s->spr = ssh2_transport_confirm_weak_crypto_primitive(
            s, "key-exchange algorithm", s->kex_alg->name, s->kex_alg,
            WCR_BELOW_THRESHOLD);
        crMaybeWaitUntilV(s->spr.kind != SPRK_INCOMPLETE);
        if (spr_is_abort(s->spr)) {
            ssh_spr_close(s->ppl.ssh, s->spr, "kex warning");
            return;
        }
    } else if (!s->got_session_id &&
               (!strcmp(s->kex_alg->name, "diffie-hellman-group14-sha256") ||
                !strcmp(s->kex_alg->name, "rsa2048-sha256"))) {
        /* KiTTY: above the line in a list the user changed (the default
         * has both below it since 0.85.1.24): no confirmation, one line */
        ppl_logevent("Key exchange %s: above the \"warn below here\" entry "
                     "in this session, below it in the KiTTY++ default list",
                     s->kex_alg->name);
    }

    if (s->warn_hk) {
        int j, k;
        const char **betteralgs = NULL;
        size_t nbetter = 0, bettersize = 0;

        /*
         * Change warning box wording depending on why we chose a
         * warning-level host key algorithm. If it's because
         * that's all we have *cached*, list the host keys we
         * could usefully cross-certify. Otherwise, use the same
         * standard wording as any other weak crypto primitive.
         */
        for (j = 0; j < s->n_uncert_hostkeys; j++) {
            const struct ssh_signkey_with_user_pref_id *hktype =
                &ssh2_hostkey_algs[s->uncert_hostkeys[j]];
            bool better = false;
            for (k = 0; k < HK_MAX; k++) {
                int id = kitty_alglist_get(s->conf, CONF_ssh_hklist, k);
                if (id == HK_WARN) {
                    break;
                } else if (id == hktype->id) {
                    better = true;
                    break;
                }
            }
            if (better) {
                sgrowarray(betteralgs, bettersize, nbetter);
                betteralgs[nbetter++] = hktype->alg->ssh_id;
            }
        }
        if (betteralgs) {
            /* Use the special warning prompt that lets us provide
             * a list of better algorithms */
            kitty_weak_split_hint(s, s->hostkey_alg->ssh_id);
            if (kitty_weakcrypto_refused(s, "host key type",
                                         s->hostkey_alg->ssh_id,
                                         WCR_BELOW_THRESHOLD)) {
                s->spr = SPR_SW_ABORT(KITTY_WEAKCRYPTO_REFUSED);
            } else {
                /* KiTTY: weakcrypto=prompt, kitty.exe - the host key
                 * migration case: the "Migrate host key" message box
                 * first, Yes restarts the session as a migration
                 * connection. No: the confirmation as before
                 * (kitty/kitty_hkverify.h). */
                const ssh_keyalg *kitty_new = kitty_hkmig_prompt_newtype(s);
                sfree(betteralgs);
                if (kitty_new) {
                    s->spr = ssh2_transport_kitty_hkmig_ask(
                        s, kitty_new->ssh_id, NULL);
                    crMaybeWaitUntilV(s->spr.kind != SPRK_INCOMPLETE);
                    if (s->spr.kind == SPRK_OK &&
                        kitty_hkverify_ui->restart(s->ppl.seat)) {
                        /* the restart closes this connection: wait */
                        ppl_logevent("%s", KT_HKMIG_RESTART);
                        s->kitty_verify_state = KHKV_ST_RESTART;
                        crMaybeWaitUntilV(s->kitty_verify_state !=
                                          KHKV_ST_RESTART);
                    }
                }
                /* the list again: the locals did not survive the wait */
                betteralgs = NULL;
                nbetter = bettersize = 0;
                for (j = 0; j < s->n_uncert_hostkeys; j++) {
                    const struct ssh_signkey_with_user_pref_id *hktype =
                        &ssh2_hostkey_algs[s->uncert_hostkeys[j]];
                    for (k = 0; k < HK_MAX; k++) {
                        int id = kitty_alglist_get(s->conf, CONF_ssh_hklist, k);
                        if (id == HK_WARN)
                            break;
                        if (id == hktype->id) {
                            sgrowarray(betteralgs, bettersize, nbetter);
                            betteralgs[nbetter++] = hktype->alg->ssh_id;
                            break;
                        }
                    }
                }
                sgrowarray(betteralgs, bettersize, nbetter);
                betteralgs[nbetter] = NULL;
                s->spr = confirm_weak_cached_hostkey(
                    ppl_get_iseat(&s->ppl), s->hostkey_alg->ssh_id,
                    betteralgs, ssh2_transport_dialog_callback, s);
            }
            sfree(betteralgs);
        } else {
            /* If none exist, use the more general 'weak crypto'
             * warning prompt */
            s->spr = ssh2_transport_confirm_weak_crypto_primitive(
                s, "host key type", s->hostkey_alg->ssh_id,
                s->hostkey_alg, WCR_BELOW_THRESHOLD);
        }
        crMaybeWaitUntilV(s->spr.kind != SPRK_INCOMPLETE);
        if (spr_is_abort(s->spr)) {
            ssh_spr_close(s->ppl.ssh, s->spr, "host key warning");
            return;
        }
    }

    if (s->warn_cscipher) {
        s->spr = ssh2_transport_confirm_weak_crypto_primitive(
            s, "client-to-server cipher", s->out.cipher->ssh2_id,
            s->out.cipher, WCR_BELOW_THRESHOLD);
        crMaybeWaitUntilV(s->spr.kind != SPRK_INCOMPLETE);
        if (spr_is_abort(s->spr)) {
            ssh_spr_close(s->ppl.ssh, s->spr, "cipher warning");
            return;
        }
    }

    if (s->warn_sccipher) {
        s->spr = ssh2_transport_confirm_weak_crypto_primitive(
            s, "server-to-client cipher", s->in.cipher->ssh2_id,
            s->in.cipher, WCR_BELOW_THRESHOLD);
        crMaybeWaitUntilV(s->spr.kind != SPRK_INCOMPLETE);
        if (spr_is_abort(s->spr)) {
            ssh_spr_close(s->ppl.ssh, s->spr, "cipher warning");
            return;
        }
    }

    /*
     * KiTTY: a MAC below the MAC list's "warn below here" entry, in a
     * direction whose cipher uses it (AES-GCM and ChaCha20-Poly1305 bring
     * their own MAC and ignore the negotiated one). The same confirmation as
     * for a cipher, once per MAC and connection.
     */
    if (s->cstrans->mac_warn && s->cstrans->mac &&
        !s->cstrans->cipher->required_mac) {
        s->spr = ssh2_transport_confirm_weak_crypto_primitive(
            s, "client-to-server MAC",
            s->cstrans->etm_mode ? s->cstrans->mac->etm_name
                                 : s->cstrans->mac->name,
            s->cstrans->mac, WCR_BELOW_THRESHOLD);
        crMaybeWaitUntilV(s->spr.kind != SPRK_INCOMPLETE);
        if (spr_is_abort(s->spr)) {
            ssh_spr_close(s->ppl.ssh, s->spr, "MAC warning");
            return;
        }
    }

    if (s->sctrans->mac_warn && s->sctrans->mac &&
        !s->sctrans->cipher->required_mac) {
        s->spr = ssh2_transport_confirm_weak_crypto_primitive(
            s, "server-to-client MAC",
            s->sctrans->etm_mode ? s->sctrans->mac->etm_name
                                 : s->sctrans->mac->name,
            s->sctrans->mac, WCR_BELOW_THRESHOLD);
        crMaybeWaitUntilV(s->spr.kind != SPRK_INCOMPLETE);
        if (spr_is_abort(s->spr)) {
            ssh_spr_close(s->ppl.ssh, s->spr, "MAC warning");
            return;
        }
    }

    {
        s->terrapin.csvuln = terrapin_vulnerable(s->strict_kex, s->cstrans);
        s->terrapin.scvuln = terrapin_vulnerable(s->strict_kex, s->sctrans);
        s->terrapin.wcr = WCR_TERRAPIN;

        if (s->terrapin.csvuln || s->terrapin.scvuln) {
            ppl_logevent("SSH connection is vulnerable to 'Terrapin' attack "
                         "(CVE-2023-48795)");
            if (try_to_avoid_terrapin(s))
                s->terrapin.wcr = WCR_TERRAPIN_AVOIDABLE;
        }

        if (s->terrapin.csvuln) {
            s->spr = ssh2_transport_confirm_weak_crypto_primitive(
                s, "client-to-server cipher", s->terrapin.csvuln,
                terrapin_weakness, s->terrapin.wcr);
            crMaybeWaitUntilV(s->spr.kind != SPRK_INCOMPLETE);
            if (spr_is_abort(s->spr)) {
                ssh_spr_close(s->ppl.ssh, s->spr, "vulnerability warning");
                return;
            }
        }

        if (s->terrapin.scvuln) {
            s->spr = ssh2_transport_confirm_weak_crypto_primitive(
                s, "server-to-client cipher", s->terrapin.scvuln,
                terrapin_weakness, s->terrapin.wcr);
            crMaybeWaitUntilV(s->spr.kind != SPRK_INCOMPLETE);
            if (spr_is_abort(s->spr)) {
                ssh_spr_close(s->ppl.ssh, s->spr, "vulnerability warning");
                return;
            }
        }

        if (s->terrapin.csvuln || s->terrapin.scvuln) {
            ppl_logevent("Continuing despite 'Terrapin' vulnerability, "
                         "at user request");
        }
    }

    /*
     * Post-quantum advisory. If the negotiated key exchange is not one
     * of our post-quantum-secure hybrids, the session is exposed to
     * "harvest now, decrypt later" attacks: an adversary who records
     * the traffic today could decrypt it once a large quantum computer
     * exists. Print an informational warning at the start of the
     * session (matching the behaviour of modern OpenSSH), unless the
     * user has switched it off in Connection/SSH/Kex. Only on the first
     * key exchange (got_session_id is still false here, set below once
     * the first exchange completes), never on a rekey.
     */
    if (!s->got_session_id &&
        conf_get_bool(s->conf, CONF_ssh_warn_pre_quantum) &&
        !ssh_kex_is_post_quantum(s->kex_alg)) {
        /* KiTTY: the three lines of OpenSSH 10.1+ (openssh.com/pq.html).
         * "WARNING:" in red only where a terminal shows it (kitty.exe sets
         * ssh_pq_warning_ansi): klink/kscp/ksftp write plain text, which a
         * redirected standard error keeps as it is. */
        ppl_printf("** %sWARNING:%s connection is not using a post-quantum "
                   "key exchange algorithm.\r\n"
                   "** This session may be vulnerable to \"store now, "
                   "decrypt later\" attacks.\r\n"
                   "** The server may need to be upgraded. See "
                   "https://openssh.com/pq.html\r\n",
                   ssh_pq_warning_ansi ? "\x1b[1;31m" : "",
                   ssh_pq_warning_ansi ? "\x1b[0m" : "");
        ppl_logevent("Key exchange '%s' is not post-quantum secure: the "
                     "session may be vulnerable to \"store now, decrypt "
                     "later\" attacks", s->kex_alg->name);
    }
    /*
     * KiTTY: a rekey that falls back from a post-quantum key exchange to a
     * classical one: one line, as OpenSSH 10.6's kex_check_warn_weak_crypto
     * (kex.c) logs it, once per connection. The Terminal Window's Event Log
     * only (a notable line, kitty_evclass.c), never the terminal: the
     * session's screen is in use by then.
     */
    if (ssh_kex_is_post_quantum(s->kex_alg)) {
        s->pq_kex_negotiated = true;
    } else if (s->got_session_id && s->pq_kex_negotiated &&
               !s->pq_rekey_warned &&
               conf_get_bool(s->conf, CONF_ssh_warn_pre_quantum)) {
        ppl_logevent("WARNING: rekeyed connection is not using a "
                     "post-quantum key exchange algorithm: \"%s\"",
                     s->kex_alg->name);
        s->pq_rekey_warned = true;
    }

    /*
     * If the other side has sent an initial key exchange packet that
     * we must treat as a wrong guess, wait for it, and discard it.
     */
    if (s->ignorepkt)
        crMaybeWaitUntilV((pktin = ssh2_transport_pop(s)) != NULL);

    /*
     * Actually perform the key exchange.
     */
    s->exhash = ssh_hash_new(s->kex_alg->hash);
    if (s->kex_shared_secret)
        strbuf_free(s->kex_shared_secret);
    s->kex_shared_secret = strbuf_new_nm();
    put_stringz(s->exhash, s->client_greeting);
    put_stringz(s->exhash, s->server_greeting);
    put_string(s->exhash, s->client_kexinit->u, s->client_kexinit->len);
    put_string(s->exhash, s->server_kexinit->u, s->server_kexinit->len);
    s->crStateKex = 0;
    while (1) {
        bool aborted = false;
        ssh2kex_coroutine(s, &aborted);
        if (aborted)
            return;    /* disaster: our entire state has been freed */
        if (!s->crStateKex)
            break;     /* kex phase has terminated normally */
        crReturnV;
    }

    /*
     * The exchange hash from the very first key exchange is also
     * the session id, used in session key construction and
     * authentication.
     */
    if (!s->got_session_id) {
        assert(sizeof(s->exchange_hash) <= sizeof(s->session_id));
        memcpy(s->session_id, s->exchange_hash, sizeof(s->exchange_hash));
        s->session_id_len = s->kex_alg->hash->hlen;
        assert(s->session_id_len <= sizeof(s->session_id));
        s->got_session_id = true;
    }

    /*
     * Send SSH2_MSG_NEWKEYS.
     */
    pktout = ssh_bpp_new_pktout(s->ppl.bpp, SSH2_MSG_NEWKEYS);
    pq_push(s->ppl.out_pq, pktout);
    /* Start counting down the outgoing-data limit for these cipher keys. */
    dts_reset(&s->stats->out, s->max_data_size);

    /*
     * Force the BPP to synchronously marshal all packets up to and
     * including that NEWKEYS into wire format, before we switch over
     * to new crypto.
     */
    ssh_bpp_handle_output(s->ppl.bpp);

    /*
     * We've sent outgoing NEWKEYS, so create and initialise outgoing
     * session keys.
     */
    {
        strbuf *cipher_key = strbuf_new_nm();
        strbuf *cipher_iv = strbuf_new_nm();
        strbuf *mac_key = strbuf_new_nm();

        if (s->out.cipher) {
            ssh2_mkkey(s, cipher_iv, s->kex_shared_secret, s->exchange_hash,
                       'A' + s->out.mkkey_adjust, s->out.cipher->blksize);
            ssh2_mkkey(s, cipher_key, s->kex_shared_secret, s->exchange_hash,
                       'C' + s->out.mkkey_adjust,
                       s->out.cipher->padded_keybytes);
        }
        if (s->out.mac) {
            ssh2_mkkey(s, mac_key, s->kex_shared_secret, s->exchange_hash,
                       'E' + s->out.mkkey_adjust, s->out.mac->keylen);
        }

        ssh2_bpp_new_outgoing_crypto(
            s->ppl.bpp,
            s->out.cipher, cipher_key->u, cipher_iv->u,
            s->out.mac, s->out.etm_mode, mac_key->u,
            s->out.comp, s->out.comp_delayed,
            s->strict_kex);
        s->enabled_outgoing_crypto = true;

        strbuf_free(cipher_key);
        strbuf_free(cipher_iv);
        strbuf_free(mac_key);
    }

    /*
     * If that was our first key exchange, this is the moment to send
     * our EXT_INFO, if we're sending one.
     */
    if (!s->post_newkeys_ext_info) {
        s->post_newkeys_ext_info = true; /* never do this again */
        if (s->can_send_ext_info) {
            strbuf *extinfo = strbuf_new();
            uint32_t n_exts = 0;

            if (s->ssc) {
                /* Server->client EXT_INFO lists our supported user
                 * key algorithms. */
                n_exts++;
                put_stringz(extinfo, "server-sig-algs");
                strbuf *list = strbuf_new();
                for (size_t i = 0; i < n_keyalgs; i++)
                    add_to_commasep(list, all_keyalgs[i]->ssh_id);
                put_stringsb(extinfo, list);
            } else {
                /* Client->server EXT_INFO is currently not sent, but here's
                 * where we should put things in it if we ever want to. */
            }

            /* Only send EXT_INFO if it's non-empty */
            if (n_exts) {
                pktout = ssh_bpp_new_pktout(s->ppl.bpp, SSH2_MSG_EXT_INFO);
                put_uint32(pktout, n_exts);
                put_datapl(pktout, ptrlen_from_strbuf(extinfo));
                pq_push(s->ppl.out_pq, pktout);
            }

            strbuf_free(extinfo);
        }
    }

    /*
     * Now our end of the key exchange is complete, we can send all
     * our queued higher-layer packets. Transfer the whole of the next
     * layer's outgoing queue on to our own.
     *
     * KiTTY: not while a further rekey of a migration connection is due
     * (kitty/kitty_hkverify.h): the first channel waits for the last.
     */
    if (!kitty_mig_holds(s)) {
        pq_concatenate(s->ppl.out_pq, s->ppl.out_pq, &s->pq_out_higher);
        ssh_sendbuffer_changed(s->ppl.ssh);
    }

    /*
     * Expect SSH2_MSG_NEWKEYS from server.
     */
    crMaybeWaitUntilV((pktin = ssh2_transport_pop(s)) != NULL);
    if (pktin->type != SSH2_MSG_NEWKEYS) {
        ssh_proto_error(s->ppl.ssh, "Received unexpected packet when "
                        "expecting SSH_MSG_NEWKEYS, type %d (%s)",
                        pktin->type,
                        ssh2_pkt_type(s->ppl.bpp->pls->kctx,
                                      s->ppl.bpp->pls->actx,
                                      pktin->type));
        return;
    }
    /* Start counting down the incoming-data limit for these cipher keys. */
    dts_reset(&s->stats->in, s->max_data_size);

    /*
     * We've seen incoming NEWKEYS, so create and initialise
     * incoming session keys.
     */
    {
        strbuf *cipher_key = strbuf_new_nm();
        strbuf *cipher_iv = strbuf_new_nm();
        strbuf *mac_key = strbuf_new_nm();

        if (s->in.cipher) {
            ssh2_mkkey(s, cipher_iv, s->kex_shared_secret, s->exchange_hash,
                       'A' + s->in.mkkey_adjust, s->in.cipher->blksize);
            ssh2_mkkey(s, cipher_key, s->kex_shared_secret, s->exchange_hash,
                       'C' + s->in.mkkey_adjust,
                       s->in.cipher->padded_keybytes);
        }
        if (s->in.mac) {
            ssh2_mkkey(s, mac_key, s->kex_shared_secret, s->exchange_hash,
                       'E' + s->in.mkkey_adjust, s->in.mac->keylen);
        }

        ssh2_bpp_new_incoming_crypto(
            s->ppl.bpp,
            s->in.cipher, cipher_key->u, cipher_iv->u,
            s->in.mac, s->in.etm_mode, mac_key->u,
            s->in.comp, s->in.comp_delayed,
            s->strict_kex);
        s->enabled_incoming_crypto = true;

        strbuf_free(cipher_key);
        strbuf_free(cipher_iv);
        strbuf_free(mac_key);
    }

    /*
     * Free shared secret.
     */
    strbuf_free(s->kex_shared_secret);
    s->kex_shared_secret = NULL;

    /*
     * Update the specials menu to list the remaining uncertified host
     * keys.
     */
    seat_update_specials_menu(s->ppl.seat);

    /*
     * Key exchange is over. Loop straight back round if we have a
     * deferred rekey reason.
     */
    if (s->deferred_rekey_reason) {
        ppl_logevent("%s", s->deferred_rekey_reason);
        pktin = NULL;
        s->deferred_rekey_reason = NULL;
        goto begin_key_exchange;
    }

    /*
     * Otherwise, schedule a timer for our next rekey.
     */
    s->kex_in_progress = false;
    s->last_rekey = GETTICKCOUNT();
    (void) ssh2_transport_timer_update(s, 0);

    /*
     * Now we're encrypting. Get the next-layer protocol started if it
     * hasn't already, and then sit here waiting for reasons to go
     * back to the start and do a repeat key exchange. One of those
     * reasons is that we receive KEXINIT from the other end; the
     * other is if we find rekey_reason is non-NULL, i.e. we've
     * decided to initiate a rekey ourselves for some reason.
     */
    if (!s->higher_layer_ok) {
        if (!s->hostkeys) {
            /* We're the client, so send SERVICE_REQUEST. */
            pktout = ssh_bpp_new_pktout(s->ppl.bpp, SSH2_MSG_SERVICE_REQUEST);
            put_stringz(pktout, s->higher_layer->vt->name);
            pq_push(s->ppl.out_pq, pktout);
            crMaybeWaitUntilV((pktin = ssh2_transport_pop(s)) != NULL);
            if (pktin->type != SSH2_MSG_SERVICE_ACCEPT) {
                ssh_sw_abort(s->ppl.ssh, "Server refused request to start "
                             "'%s' protocol", s->higher_layer->vt->name);
                return;
            }
        } else {
            ptrlen service_name;

            /* We're the server, so expect SERVICE_REQUEST. */
            crMaybeWaitUntilV((pktin = ssh2_transport_pop(s)) != NULL);
            if (pktin->type != SSH2_MSG_SERVICE_REQUEST) {
                ssh_proto_error(s->ppl.ssh, "Received unexpected packet when "
                                "expecting SERVICE_REQUEST, type %d (%s)",
                                pktin->type,
                                ssh2_pkt_type(s->ppl.bpp->pls->kctx,
                                              s->ppl.bpp->pls->actx,
                                              pktin->type));
                return;
            }
            service_name = get_string(pktin);
            if (!ptrlen_eq_string(service_name, s->higher_layer->vt->name)) {
                ssh_proto_error(s->ppl.ssh, "Client requested service "
                                "'%.*s' when we only support '%s'",
                                PTRLEN_PRINTF(service_name),
                                s->higher_layer->vt->name);
                return;
            }

            pktout = ssh_bpp_new_pktout(s->ppl.bpp, SSH2_MSG_SERVICE_ACCEPT);
            put_stringz(pktout, s->higher_layer->vt->name);
            pq_push(s->ppl.out_pq, pktout);
        }

        s->higher_layer_ok = true;
        queue_idempotent_callback(&s->higher_layer->ic_process_queue);
    }

    s->rekey_class = RK_NONE;
    /* KiTTY: a migration connection's next rekey is due: come back at
     * once, without waiting for a packet (kitty/kitty_hkverify.h) */
    if (s->kitty_mig_authed && kitty_mig_holds(s))
        queue_idempotent_callback(&s->ppl.ic_process_queue);
    do {
        crReturnV;

        /* Pass through outgoing packets from the higher layer. KiTTY: not
         * after the login of a migration connection: the first channel
         * waits for the rekeys that check the further stored keys and
         * store the new host key (kitty/kitty_hkverify.h). The last of
         * them sends them after its NEWKEYS. */
        if (!kitty_mig_holds(s)) {
            pq_concatenate(s->ppl.out_pq, s->ppl.out_pq, &s->pq_out_higher);
            ssh_sendbuffer_changed(s->ppl.ssh);
        }

        /* Wait for either a KEXINIT, or something setting
         * s->rekey_class. This call to ssh2_transport_pop also has
         * the side effect of transferring incoming packets _to_ the
         * higher layer (via filter_queue). */
        if ((pktin = ssh2_transport_pop(s)) != NULL) {
            if (pktin->type != SSH2_MSG_KEXINIT) {
                ssh_proto_error(s->ppl.ssh, "Received unexpected transport-"
                                "layer packet outside a key exchange, "
                                "type %d (%s)", pktin->type,
                                ssh2_pkt_type(s->ppl.bpp->pls->kctx,
                                              s->ppl.bpp->pls->actx,
                                              pktin->type));
                return;
            }
            pq_push_front(s->ppl.in_pq, pktin);
            ppl_logevent("Remote side initiated key re-exchange");
            s->rekey_class = RK_SERVER;
        }

        if (s->rekey_class == RK_POST_USERAUTH) {
            /*
             * userauth has seen a USERAUTH_SUCCESS. This may be the
             * moment to do an immediate rekey with different
             * parameters. But it may not; so here we turn that rekey
             * class into either RK_NONE or RK_NORMAL.
             *
             * Currently the only reason for this is if we've done a
             * GSS key exchange and don't have anything in our
             * transient hostkey cache, in which case we should make
             * an attempt to populate the cache now.
             */
            if (s->kitty_verify_state == KHKV_ST_CHECK ||
                s->kitty_verify_state == KHKV_ST_XCERT) {
                /* KiTTY: the migration connection (kitty_hkverify.h):
                 * the checks of the further stored keys, then the new
                 * host key type, cross-certified and stored */
                s->kitty_mig_authed = true;
                kitty_mig_next(s);
            } else if (s->need_gss_transient_hostkey) {
                s->rekey_reason = "populating transient host key cache";
                s->rekey_class = RK_NORMAL;
            } else {
                /* No need to rekey at this time. */
                s->rekey_class = RK_NONE;
            }
        }

        /* KiTTY: a migration connection after a rekey of it: the next
         * one (kitty/kitty_hkverify.h) */
        if (s->rekey_class == RK_NONE && s->kitty_mig_authed &&
            kitty_mig_holds(s))
            kitty_mig_next(s);

        if (!s->rekey_class) {
            /* If we don't yet have any other reason to rekey, check
             * if we've hit our data limit in either direction. */
            if (s->stats->in.expired) {
                s->rekey_reason = "too much data received";
                s->rekey_class = RK_NORMAL;
            } else if (s->stats->out.expired) {
                s->rekey_reason = "too much data sent";
                s->rekey_class = RK_NORMAL;
            }
        }

        if (s->rekey_class != RK_NONE && s->rekey_class != RK_SERVER) {
            /*
             * Special case: if the server bug is set that doesn't
             * allow rekeying, we give a different log message and
             * continue waiting. (If such a server _initiates_ a
             * rekey, we process it anyway!)
             */
            if ((s->ppl.remote_bugs & BUG_SSH2_REKEY)) {
                ppl_logevent("Remote bug prevents key re-exchange (%s)",
                             s->rekey_reason);
                /* Reset the counters, so that at least this message doesn't
                 * hit the event log _too_ often. */
                dts_reset(&s->stats->in, s->max_data_size);
                dts_reset(&s->stats->out, s->max_data_size);
                (void) ssh2_transport_timer_update(s, 0);
                s->rekey_class = RK_NONE;
            } else {
                ppl_logevent("Initiating key re-exchange (%s)",
                             s->rekey_reason);
            }
        }
    } while (s->rekey_class == RK_NONE);

    /* Once we exit the above loop, we really are rekeying. */
    goto begin_key_exchange;

    crFinishV;
}

static void ssh2_transport_higher_layer_packet_callback(void *context)
{
    PacketProtocolLayer *ppl = (PacketProtocolLayer *)context;
    ssh_ppl_process_queue(ppl);
}

static void ssh2_transport_timer(void *ctx, unsigned long now)
{
    struct ssh2_transport_state *s = (struct ssh2_transport_state *)ctx;
    unsigned long mins;
    unsigned long ticks;

    if (s->kex_in_progress || now != s->next_rekey)
        return;

    mins = sanitise_rekey_time(conf_get_int(s->conf, CONF_ssh_rekey_time), 60);
    if (mins == 0)
        return;

    /* Rekey if enough time has elapsed */
    ticks = mins * 60 * TICKSPERSEC;
    if (now - s->last_rekey > ticks - 30*TICKSPERSEC) {
        s->rekey_reason = "timeout";
        s->rekey_class = RK_NORMAL;
        queue_idempotent_callback(&s->ppl.ic_process_queue);
        return;
    }

#ifndef NO_GSSAPI
    /*
     * Rekey now if we have a new cred or context expires this cycle,
     * but not if this is unsafe.
     */
    if (conf_get_int(s->conf, CONF_gssapirekey)) {
        ssh2_transport_gss_update(s, false);
        if ((s->gss_status & GSS_KEX_CAPABLE) != 0 &&
            (s->gss_status & GSS_CTXT_MAYFAIL) == 0 &&
            (s->gss_status & (GSS_CRED_UPDATED|GSS_CTXT_EXPIRES)) != 0) {
            s->rekey_reason = "GSS credentials updated";
            s->rekey_class = RK_GSS_UPDATE;
            queue_idempotent_callback(&s->ppl.ic_process_queue);
            return;
        }
    }
#endif

    /* Try again later. */
    (void) ssh2_transport_timer_update(s, 0);
}

/*
 * The rekey_time is zero except when re-configuring.
 *
 * We either schedule the next timer and return false, or return true
 * to run the callback now, which will call us again to re-schedule on
 * completion.
 */
static bool ssh2_transport_timer_update(struct ssh2_transport_state *s,
                                        unsigned long rekey_time)
{
    unsigned long mins;
    unsigned long ticks;

    mins = sanitise_rekey_time(conf_get_int(s->conf, CONF_ssh_rekey_time), 60);
    ticks = mins * 60 * TICKSPERSEC;

    /* Handle change from previous setting */
    if (rekey_time != 0 && rekey_time != mins) {
        unsigned long next;
        unsigned long now = GETTICKCOUNT();

        mins = rekey_time;
        ticks = mins * 60 * TICKSPERSEC;
        next = s->last_rekey + ticks;

        /* If overdue, caller will rekey synchronously now */
        if (now - s->last_rekey > ticks)
            return true;
        ticks = next - now;
    }

#ifndef NO_GSSAPI
    if (s->gss_kex_used) {
        /*
         * If we've used GSSAPI key exchange, then we should
         * periodically check whether we need to do another one to
         * pass new credentials to the server.
         */
        unsigned long gssmins;

        /* Check cascade conditions more frequently if configured */
        gssmins = sanitise_rekey_time(
            conf_get_int(s->conf, CONF_gssapirekey), GSS_DEF_REKEY_MINS);
        if (gssmins > 0) {
            if (gssmins < mins)
                ticks = (mins = gssmins) * 60 * TICKSPERSEC;

            if ((s->gss_status & GSS_KEX_CAPABLE) != 0) {
                /*
                 * Run next timer even sooner if it would otherwise be
                 * too close to the context expiration time
                 */
                if ((s->gss_status & GSS_CTXT_EXPIRES) == 0 &&
                    s->gss_ctxt_lifetime - mins * 60 < 2 * MIN_CTXT_LIFETIME)
                    ticks -= 2 * MIN_CTXT_LIFETIME * TICKSPERSEC;
            }
        }
    }
#endif

    /* Schedule the next timer */
    s->next_rekey = schedule_timer(ticks, ssh2_transport_timer, s);
    return false;
}

void ssh2_transport_dialog_callback(void *vctx, SeatPromptResult spr)
{
    struct ssh2_transport_state *s = (struct ssh2_transport_state *)vctx;
    s->spr = spr;
    ssh_ppl_process_queue(&s->ppl);
}

#ifndef NO_GSSAPI
/*
 * This is called at the beginning of each SSH rekey to determine
 * whether we are GSS capable, and if we did GSS key exchange, and are
 * delegating credentials, it is also called periodically to determine
 * whether we should rekey in order to delegate (more) fresh
 * credentials. This is called "credential cascading".
 *
 * On Windows, with SSPI, we may not get the credential expiration, as
 * Windows automatically renews from cached passwords, so the
 * credential effectively never expires. Since we still want to
 * cascade when the local TGT is updated, we use the expiration of a
 * newly obtained context as a proxy for the expiration of the TGT.
 */
static void ssh2_transport_gss_update(struct ssh2_transport_state *s,
                                      bool definitely_rekeying)
{
    PacketProtocolLayer *ppl = &s->ppl; /* for ppl_logevent */
    int gss_stat;
    time_t gss_cred_expiry;
    unsigned long mins;
    Ssh_gss_buf gss_sndtok;
    Ssh_gss_buf gss_rcvtok;
    Ssh_gss_ctx gss_ctx;

    s->gss_status = 0;

    /*
     * Nothing to do if no GSSAPI libraries are configured or GSSAPI
     * auth is not enabled.
     */
    if (s->shgss->libs->nlibraries == 0)
        return;
    if (!conf_get_bool(s->conf, CONF_try_gssapi_auth) &&
        !conf_get_bool(s->conf, CONF_try_gssapi_kex))
        return;

    /* Import server name and cache it */
    if (s->shgss->srv_name == GSS_C_NO_NAME) {
        gss_stat = s->shgss->lib->import_name(
            s->shgss->lib, s->fullhostname, &s->shgss->srv_name);
        if (gss_stat != SSH_GSS_OK) {
            if (gss_stat == SSH_GSS_BAD_HOST_NAME)
                ppl_logevent("GSSAPI import name failed - Bad service name;"
                             " won't use GSS key exchange");
            else
                ppl_logevent("GSSAPI import name failed;"
                             " won't use GSS key exchange");
            return;
        }
    }

    /*
     * Do we (still) have credentials? Capture the credential
     * expiration when available
     */
    gss_stat = s->shgss->lib->acquire_cred(
        s->shgss->lib, &gss_ctx, &gss_cred_expiry);
    if (gss_stat != SSH_GSS_OK)
        return;

    SSH_GSS_CLEAR_BUF(&gss_sndtok);
    SSH_GSS_CLEAR_BUF(&gss_rcvtok);

    /*
     * When acquire_cred yields no useful expiration, get a proxy for
     * the cred expiration from the context expiration.
     */
    gss_stat = s->shgss->lib->init_sec_context(
        s->shgss->lib, &gss_ctx, s->shgss->srv_name,
        0 /* don't delegate */, &gss_rcvtok, &gss_sndtok,
        (gss_cred_expiry == GSS_NO_EXPIRATION ? &gss_cred_expiry : NULL),
        &s->gss_ctxt_lifetime);

    /* This context was for testing only. */
    if (gss_ctx)
        s->shgss->lib->release_cred(s->shgss->lib, &gss_ctx);

    if (gss_stat != SSH_GSS_OK &&
        gss_stat != SSH_GSS_S_CONTINUE_NEEDED) {
        /*
         * No point in verbosely interrupting the user to tell them we
         * couldn't get GSS credentials, if this was only a check
         * between key exchanges to see if fresh ones were available.
         * When we do do a rekey, this message (if displayed) will
         * appear among the standard rekey blurb, but when we're not,
         * it shouldn't pop up all the time regardless.
         */
        if (definitely_rekeying)
            ppl_logevent("No GSSAPI security context available");

        return;
    }

    if (gss_sndtok.length)
        s->shgss->lib->free_tok(s->shgss->lib, &gss_sndtok);

    s->gss_status |= GSS_KEX_CAPABLE;

    /*
     * When rekeying to cascade, avoid doing this too close to the
     * context expiration time, since the key exchange might fail.
     */
    if (s->gss_ctxt_lifetime < MIN_CTXT_LIFETIME)
        s->gss_status |= GSS_CTXT_MAYFAIL;

    /*
     * If we're not delegating credentials, rekeying is not used to
     * refresh them. We must avoid setting GSS_CRED_UPDATED or
     * GSS_CTXT_EXPIRES when credential delegation is disabled.
     */
    if (!conf_get_bool(s->conf, CONF_gssapifwd))
        return;

    if (s->gss_cred_expiry != GSS_NO_EXPIRATION &&
        difftime(gss_cred_expiry, s->gss_cred_expiry) > 0)
        s->gss_status |= GSS_CRED_UPDATED;

    mins = sanitise_rekey_time(
        conf_get_int(s->conf, CONF_gssapirekey), GSS_DEF_REKEY_MINS);
    if (mins > 0 && s->gss_ctxt_lifetime <= mins * 60)
        s->gss_status |= GSS_CTXT_EXPIRES;
}
#endif /* NO_GSSAPI */

ptrlen ssh2_transport_get_session_id(PacketProtocolLayer *ppl)
{
    struct ssh2_transport_state *s;

    assert(ppl->vt == &ssh2_transport_vtable);
    s = container_of(ppl, struct ssh2_transport_state, ppl);

    assert(s->got_session_id);
    return make_ptrlen(s->session_id, s->session_id_len);
}

/* KiTTY: what the host key update (kitty/kitty_hostkeys00.h) needs from the
 * first key exchange: how its host key was accepted (the return value,
 * KHK00_BY_*), its store type and text, the host and port it is stored
 * under, and the session id. */
int ssh2_transport_kitty_hk00(PacketProtocolLayer *ppl, const char **type,
                              const char **keystr, const char **host,
                              int *port, ptrlen *session_id)
{
    struct ssh2_transport_state *s;

    assert(ppl->vt == &ssh2_transport_vtable);
    s = container_of(ppl, struct ssh2_transport_state, ppl);

    *type = s->kitty_hk00_type;
    *keystr = s->kitty_hk00_keystr;
    *host = s->savedhost;
    *port = s->savedport;
    *session_id = s->got_session_id ?
        make_ptrlen(s->session_id, s->session_id_len) : make_ptrlen("", 0);
    return s->got_session_id ? s->kitty_hk00_how : 0;
}

/* KiTTY: session-bind@openssh.com (kitty/kitty_agentbind_ssh.c): the
 * first key exchange's host key, the session id and the server's
 * signature over it. False before the first key exchange and after a
 * GSSAPI one. */
bool ssh2_transport_kitty_bind_data(PacketProtocolLayer *ppl,
                                    ptrlen *hostkey, ptrlen *sid,
                                    ptrlen *sig)
{
    struct ssh2_transport_state *s;

    assert(ppl->vt == &ssh2_transport_vtable);
    s = container_of(ppl, struct ssh2_transport_state, ppl);

    if (!s->got_session_id || !s->kitty_bind_hostkey->len ||
        !s->kitty_bind_sig->len)
        return false;
    *hostkey = ptrlen_from_strbuf(s->kitty_bind_hostkey);
    *sid = make_ptrlen(s->session_id, s->session_id_len);
    *sig = ptrlen_from_strbuf(s->kitty_bind_sig);
    return true;
}

void ssh2_transport_notify_auth_done(PacketProtocolLayer *ppl)
{
    struct ssh2_transport_state *s;

    assert(ppl->vt == &ssh2_transport_vtable);
    s = container_of(ppl, struct ssh2_transport_state, ppl);

    s->rekey_reason = NULL;            /* will be filled in later */
    s->rekey_class = RK_POST_USERAUTH;
    /* KiTTY: a migration connection (kitty/kitty_hkverify.h): its check
     * rekeys are due from the login on. Set here, not in the rekey loop: a
     * key exchange the server starts at the login replaces
     * RK_POST_USERAUTH, the check rekeys then follow it. */
    if (s->kitty_verify_state == KHKV_ST_CHECK ||
        s->kitty_verify_state == KHKV_ST_XCERT)
        s->kitty_mig_authed = true;
    queue_idempotent_callback(&s->ppl.ic_process_queue);
}

static bool ssh2_transport_get_specials(
    PacketProtocolLayer *ppl, add_special_fn_t add_special, void *ctx)
{
    struct ssh2_transport_state *s =
        container_of(ppl, struct ssh2_transport_state, ppl);
    bool need_separator = false;
    bool toret = false;

    if (ssh_ppl_get_specials(s->higher_layer, add_special, ctx)) {
        need_separator = true;
        toret = true;
    }

    /*
     * Don't bother offering rekey-based specials if we've decided the
     * remote won't cope with it, since we wouldn't bother sending it
     * if asked anyway.
     */
    if (!(s->ppl.remote_bugs & BUG_SSH2_REKEY)) {
        if (need_separator) {
            add_special(ctx, NULL, SS_SEP, 0);
            need_separator = false;
        }

        add_special(ctx, "Repeat key exchange", SS_REKEY, 0);
        toret = true;

        /* KiTTY: weakcrypto=refuse - no type below the "warn below
         * here" entry. No type left: no submenu. */
        bool kitty_refuse = kitty_refuse_for(s->conf);
        int n_offer = 0;
        for (int i = 0; i < s->n_uncert_hostkeys; i++)
            if (!kitty_refuse || !kitty_hk_below_line(
                    s->conf, ssh2_hostkey_algs[s->uncert_hostkeys[i]].id))
                n_offer++;

        if (n_offer) {
            int i;

            add_special(ctx, NULL, SS_SEP, 0);
            add_special(ctx, "Cache new host key type", SS_SUBMENU, 0);
            for (i = 0; i < s->n_uncert_hostkeys; i++) {
                const ssh_keyalg *alg =
                    ssh2_hostkey_algs[s->uncert_hostkeys[i]].alg;

                if (kitty_refuse && kitty_hk_below_line(
                        s->conf, ssh2_hostkey_algs[s->uncert_hostkeys[i]].id))
                    continue;
                add_special(ctx, alg->ssh_id, SS_XCERT, s->uncert_hostkeys[i]);
            }
            add_special(ctx, NULL, SS_EXITMENU, 0);
        }
    }

    return toret;
}

static void ssh2_transport_special_cmd(PacketProtocolLayer *ppl,
                                       SessionSpecialCode code, int arg)
{
    struct ssh2_transport_state *s =
        container_of(ppl, struct ssh2_transport_state, ppl);

    if (code == SS_REKEY) {
        if (!s->kex_in_progress) {
            s->rekey_reason = "at user request";
            s->rekey_class = RK_NORMAL;
            queue_idempotent_callback(&s->ppl.ic_process_queue);
        }
    } else if (code == SS_XCERT) {
        if (kitty_refuse_for(s->conf) &&
            kitty_hk_below_line(s->conf, ssh2_hostkey_algs[arg].id)) {
            ppl_logevent("Refused: host key type %s is below the \"warn "
                         "below here\" entry (weakcrypto=refuse)",
                         ssh2_hostkey_algs[arg].alg->ssh_id);
        } else if (!s->kex_in_progress) {
            s->cross_certifying = s->hostkey_alg = ssh2_hostkey_algs[arg].alg;
            s->rekey_reason = "cross-certifying new host key";
            s->rekey_class = RK_NORMAL;
            queue_idempotent_callback(&s->ppl.ic_process_queue);
        }
    } else {
        /* Send everything else to the next layer up. This includes
         * SS_PING/SS_NOP, which we _could_ handle here - but it's
         * better to put them in the connection layer, so they'll
         * still work in bare connection mode. */
        ssh_ppl_special_cmd(s->higher_layer, code, arg);
    }
}

/* Safely convert rekey_time to unsigned long minutes */
static unsigned long sanitise_rekey_time(int rekey_time, unsigned long def)
{
    if (rekey_time < 0 || rekey_time > MAX_TICK_MINS)
        rekey_time = def;
    return (unsigned long)rekey_time;
}

static void ssh2_transport_set_max_data_size(struct ssh2_transport_state *s, Conf *conf)
{
    s->max_data_size = parse_blocksize(
        conf_get_str(conf, CONF_ssh_rekey_data));
}

static void ssh2_transport_reconfigure(PacketProtocolLayer *ppl, Conf *conf)
{
    struct ssh2_transport_state *s;
    const char *rekey_reason = NULL;
    bool rekey_mandatory = false;
    unsigned long old_max_data_size, rekey_time;
    int i;

    assert(ppl->vt == &ssh2_transport_vtable);
    s = container_of(ppl, struct ssh2_transport_state, ppl);

    rekey_time = sanitise_rekey_time(
        conf_get_int(conf, CONF_ssh_rekey_time), 60);
    if (ssh2_transport_timer_update(s, rekey_time))
        rekey_reason = "timeout shortened";

    old_max_data_size = s->max_data_size;
    ssh2_transport_set_max_data_size(s, conf);
    if (old_max_data_size != s->max_data_size &&
        s->max_data_size != 0) {
        if (s->max_data_size < old_max_data_size) {
            unsigned long diff = old_max_data_size - s->max_data_size;

            dts_consume(&s->stats->out, diff);
            dts_consume(&s->stats->in, diff);
            if (s->stats->out.expired || s->stats->in.expired)
                rekey_reason = "data limit lowered";
        } else {
            unsigned long diff = s->max_data_size - old_max_data_size;
            if (s->stats->out.running)
                s->stats->out.remaining += diff;
            if (s->stats->in.running)
                s->stats->in.remaining += diff;
        }
    }

    if (conf_get_bool(s->conf, CONF_compression) !=
        conf_get_bool(conf, CONF_compression)) {
        rekey_reason = "compression setting changed";
        rekey_mandatory = true;
    }

    for (i = 0; i < CIPHER_MAX; i++)
        if (kitty_alglist_get(s->conf, CONF_ssh_cipherlist, i) !=
            kitty_alglist_get(conf, CONF_ssh_cipherlist, i)) {
            rekey_reason = "cipher settings changed";
            rekey_mandatory = true;
        }
    /* KiTTY: the MAC list, as the cipher list */
    for (i = 0; i < MAC_MAX; i++)
        if (kitty_alglist_get(s->conf, CONF_ssh_maclist, i) !=
            kitty_alglist_get(conf, CONF_ssh_maclist, i)) {
            rekey_reason = "MAC settings changed";
            rekey_mandatory = true;
        }
    if (conf_get_bool(s->conf, CONF_ssh2_des_cbc) !=
        conf_get_bool(conf, CONF_ssh2_des_cbc)) {
        rekey_reason = "cipher settings changed";
        rekey_mandatory = true;
    }
    /*
     * KiTTY++: a changed key exchange list takes effect at once, as a
     * changed cipher list does. Upstream PuTTY waits for the next rekey
     * (time, data or the server), so a list applied in Change Settings
     * appeared to do nothing for up to an hour.
     */
    for (i = 0; i < KEX_MAX; i++)
        if (kitty_alglist_get(s->conf, CONF_ssh_kexlist, i) !=
            kitty_alglist_get(conf, CONF_ssh_kexlist, i)) {
            rekey_reason = "key exchange settings changed";
            rekey_mandatory = true;
        }

    conf_free(s->conf);
    s->conf = conf_copy(conf);

    if (rekey_reason) {
        if (!s->kex_in_progress && !ssh2_bpp_rekey_inadvisable(s->ppl.bpp)) {
            s->rekey_reason = rekey_reason;
            s->rekey_class = RK_NORMAL;
            queue_idempotent_callback(&s->ppl.ic_process_queue);
        } else if (rekey_mandatory) {
            s->deferred_rekey_reason = rekey_reason;
        }
    }

    /* Also pass the configuration along to our higher layer */
    ssh_ppl_reconfigure(s->higher_layer, conf);
}

/*
 * KiTTY: Change Settings under [KiTTY] weakcrypto=refuse. A changed Kex,
 * Cipher or MAC list starts a key exchange at once (above). When the new
 * lists leave no common algorithm above the "warn below here" entry with the
 * server's last KEXINIT, that key exchange ends the session. Returns the kind
 * of list with no common entry ("key exchange algorithm", ...), dupstr'd, or
 * NULL: no conflict, no list changed, refuse off, no key exchange yet.
 */
char *ssh2_transport_kitty_refuse_conflict(PacketProtocolLayer *ppl,
                                           Conf *conf)
{
    struct ssh2_transport_state *s;
    bool changed = false;
    char *ret = NULL;
    int i;

    if (ppl->vt != &ssh2_transport_vtable)
        return NULL;
    s = container_of(ppl, struct ssh2_transport_state, ppl);
    if (s->ssc || !kitty_refuse_for(s->conf) || !s->got_session_id ||
        !s->hostkey_alg || !s->server_kexinit || !s->server_kexinit->len)
        return NULL;
    for (i = 0; i < KEX_MAX; i++)
        if (kitty_alglist_get(s->conf, CONF_ssh_kexlist, i) !=
            kitty_alglist_get(conf, CONF_ssh_kexlist, i))
            changed = true;
    for (i = 0; i < CIPHER_MAX; i++)
        if (kitty_alglist_get(s->conf, CONF_ssh_cipherlist, i) !=
            kitty_alglist_get(conf, CONF_ssh_cipherlist, i))
            changed = true;
    for (i = 0; i < MAC_MAX; i++)
        if (kitty_alglist_get(s->conf, CONF_ssh_maclist, i) !=
            kitty_alglist_get(conf, CONF_ssh_maclist, i))
            changed = true;
    if (!changed)
        return NULL;

    strbuf *alt = strbuf_new();
    struct kexinit_algorithm_list alt_kexlists[NKEXLIST];
    memset(alt_kexlists, 0, sizeof(alt_kexlists));
    put_byte(alt, SSH2_MSG_KEXINIT);
    put_padding(alt, 16, 'x');
    ssh2_write_kexinit_lists(
        BinarySink_UPCAST(alt), alt_kexlists, conf, s->ssc,
        s->ppl.remote_bugs, s->savedhost, s->savedport, s->hostkey_alg,
        s->thc, s->host_cas, s->hostkeys, s->nhostkeys, false,
        s->can_gssapi_keyex,
        s->gss_kex_used && !s->need_gss_transient_hostkey, NULL, false);
    put_bool(alt, false);
    put_uint32(alt, 0);

    transport_direction cstrans, sctrans;
    bool warn_kex, warn_hk, warn_cscipher, warn_sccipher;
    bool can_send_ext_info = false, strict_kex = false;
    unsigned hkflags;
    const ssh_kex *kex_alg;
    const ssh_keyalg *hostkey_alg;
    ScanKexinitsResult skr = ssh2_scan_kexinits(
        ptrlen_from_strbuf(alt), ptrlen_from_strbuf(s->server_kexinit),
        false, alt_kexlists, &kex_alg, &hostkey_alg, &cstrans, &sctrans,
        &warn_kex, &warn_hk, &warn_cscipher, &warn_sccipher, NULL, NULL,
        NULL, &hkflags, &can_send_ext_info, false, &strict_kex);
    if (!skr.success && skr.error == SKR_NO_AGREEMENT)
        ret = dupstr(skr.kind);

    for (size_t li = 0; li < NKEXLIST; li++)
        sfree(alt_kexlists[li].algs);
    strbuf_free(alt);
    return ret;
}

static int weak_algorithm_compare(void *av, void *bv)
{
    uintptr_t a = (uintptr_t)av, b = (uintptr_t)bv;
    return a < b ? -1 : a > b ? +1 : 0;
}

static int ca_blob_compare(void *av, void *bv)
{
    host_ca *a = (host_ca *)av, *b = (host_ca *)bv;
    strbuf *apk = a->ca_public_key, *bpk = b->ca_public_key;
    /* Ordering by public key is arbitrary here, so do whatever is easiest */
    if (apk->len < bpk->len)
        return -1;
    if (apk->len > bpk->len)
        return +1;
    return memcmp(apk->u, bpk->u, apk->len);
}

/*
 * Wrapper on confirm_weak_crypto_primitive(), which uses the
 * tree234 s->weak_algorithms_consented_to to ensure we ask at most
 * once about any given crypto primitive.
 */
static SeatPromptResult ssh2_transport_confirm_weak_crypto_primitive(
    struct ssh2_transport_state *s, const char *type, const char *name,
    const void *alg, WeakCryptoReason wcr)
{
    if (find234(s->weak_algorithms_consented_to, (void *)alg, NULL))
        return SPR_OK;
    add234(s->weak_algorithms_consented_to, (void *)alg);

    if (wcr == WCR_BELOW_THRESHOLD)
        kitty_weak_split_hint(s, name);
    if (kitty_weakcrypto_refused(s, type, name, wcr))
        return SPR_SW_ABORT(KITTY_WEAKCRYPTO_REFUSED);

    return confirm_weak_crypto_primitive(
        ppl_get_iseat(&s->ppl), type, name, ssh2_transport_dialog_callback,
        s, wcr);
}

/*
 * KiTTY: 0.85.1.24 split the SHA-1 and CBC algorithms out of five list
 * entries and put the new entries below the "warn below here" entry, in saved
 * sessions too. A server that offers only such an algorithm connected silently
 * before and prompts now. One line shows the entry that moves it back above
 * the line: in the Event Log (notable, kitty_evclass.c) and, in klink, kscp
 * and ksftp, on standard error before the prompt or the -batch refusal.
 */
bool ssh_weak_split_hint_to_stderr = true;

/* klink, kscp and ksftp: the line straight to standard error, flushed. The
 * seat's output queue is not used: the fatal error that follows a refusal
 * ends the process before that queue is written out (measured: of two lines
 * queued just before the end, the second was lost). */
static void kitty_weak_line_to_stderr(const char *line)
{
    if (!ssh_weak_split_hint_to_stderr)
        return;
    fprintf(stderr, "%s\n", line);
    fflush(stderr);
}

/*
 * KiTTY: [KiTTY] weakcrypto=refuse (also a Group Policy). Where KiTTY++
 * would prompt for an algorithm below the "warn below here" entry, or for the
 * Terrapin vulnerability, the connection ends instead. One line gives the
 * reason: in the Event Log and, in klink, kscp and ksftp, on standard error.
 */
bool (*ssh_weakcrypto_refuse_hook)(void) = NULL;

static bool kitty_refuse_active(void)
{
    return ssh_weakcrypto_refuse_hook && ssh_weakcrypto_refuse_hook();
}

/* weakcrypto=refuse and SSH-1 (ssh.h): every SSH-1 algorithm is below the
 * "warn below here" entry (CRC-32 integrity, RSA1 host keys, 3DES,
 * Blowfish, DES), so the connection ends at the server's first packet,
 * before host key check and login. */
char *kitty_weakcrypto_ssh1_refusal(Conf *conf)
{
    if (!kitty_refuse_for(conf))
        return NULL;
    char *line = dupstr("Refused: SSH protocol version 1 "
                        "(weakcrypto=refuse)");
    kitty_weak_line_to_stderr(line);
    return line;
}

/* A host key type below the "warn below here" entry of the session's
 * Host keys list (the effective list, kitty_algbaseline.h) */
static bool kitty_hk_below_line(Conf *conf, int hkid)
{
    for (int i = 0; i < HK_MAX; i++) {
        int id = kitty_alglist_get(conf, CONF_ssh_hklist, i);
        if (id == HK_WARN)
            return true;
        if (id == hkid)
            return false;
    }
    return true;
}

/* An RSA CA key: the SHA-2 entry. SHA-1 signatures: the CA's own switch
 * permit_rsa_sha1 (crypto/openssh-certs.c). */
bool kitty_ca_key_refused(Conf *conf, ptrlen ca_blob, const char **name)
{
    const ssh_keyalg *alg = pubkey_blob_to_alg(ca_blob);
    if (!alg || !kitty_refuse_for(conf))
        return false;
    if (alg == &ssh_rsa)
        alg = &ssh_rsa_sha512;
    for (size_t j = 0; j < lenof(ssh2_hostkey_algs); j++) {
        if (ssh2_hostkey_algs[j].alg != alg)
            continue;
        if (!kitty_hk_below_line(conf, ssh2_hostkey_algs[j].id))
            return false;
        *name = alg->ssh_id;
        return true;
    }
    return false;
}

/* [KiTTY] hostkeymigration (ssh.h): on unless the hook answers false */
bool (*ssh_hostkey_migration_hook)(void) = NULL;

static bool kitty_hkmig_enabled(void)
{
    return !ssh_hostkey_migration_hook || ssh_hostkey_migration_hook();
}

/* A connection where the host key migration can apply: not klink -scan's
 * target, no manual host keys (the pin decides), the setting on */
static bool kitty_hkmig_for(Conf *conf)
{
    if (kitty_hostkey_scan_only &&
        !conf_get_int(conf, CONF_proxy_chain_depth))
        return false;
    return !conf_get_str_nthstrkey(conf, CONF_ssh_manual_hostkeys, 0) &&
           kitty_hkmig_enabled();
}

/* weakcrypto=refuse for this connection. klink -scan (the target, not a
 * jump host of it): never, a scan fetches a key and does not log in. */
static bool kitty_refuse_for(Conf *conf)
{
    if (kitty_hostkey_scan_only &&
        !conf_get_int(conf, CONF_proxy_chain_depth))
        return false;
    return kitty_refuse_active();
}

/*
 * KiTTY: the pin migration (kitty/kitty_hkverify.h). A pin is a full key
 * (its blob in base64) or a fingerprint (SHA256 or MD5, as ssh/common.c
 * compares them).
 */
static bool kitty_pin_is_fingerprint(const char *pin)
{
    return strstartswith(pin, "SHA256:") ||
           (strlen(pin) == 16*3 - 1 && pin[2] == ':');
}

/* A key's public blob in base64: the form of a full key pin. Caller
 * frees. */
static char *kitty_key_base64(ssh_key *key)
{
    strbuf *blob = strbuf_new();
    char *out;
    int atoms;
    ssh_key_public_blob(key, BinarySink_UPCAST(blob));
    atoms = (blob->len + 2) / 3;
    out = snewn(atoms * 4 + 1, char);
    for (int i = 0; i < atoms; i++)
        base64_encode_atom(blob->u + 3*i, blob->len - 3*i, out + 4*i);
    out[atoms * 4] = '\0';
    strbuf_free(blob);
    return out;
}

/* A pin's key type: the first algorithm of it in ssh2_hostkey_algs (as
 * the name kitty_stored_types uses). NULL: unknown (a fingerprint without a
 * stored key). */
static const ssh_keyalg *kitty_pin_alg(const char *pin, const char *host,
                                       int port)
{
    const struct kitty_hk00_store *kst = kitty_hk00_get_store();
    if (!kst || !kst->pin_is)
        return NULL;
    for (int j = 0; j < lenof(ssh2_hostkey_algs); j++) {
        const ssh_keyalg *a = ssh2_hostkey_algs[j].alg;
        if (!a->is_certificate && kst->pin_is(pin, host, port, a->cache_id))
            return a;
    }
    return NULL;
}

/* The pin migration case: one pin of known type or more, every one of a
 * weak type (kitty_hktype_weak). A pin above the line: no migration. */
static bool kitty_pin_case(Conf *conf, const char *host, int port)
{
    const char *pin;
    int weak = 0, strong = 0;
    for (int i = 0; (pin = conf_get_str_nthstrkey(
                         conf, CONF_ssh_manual_hostkeys, i)) != NULL; i++) {
        const ssh_keyalg *a = kitty_pin_alg(pin, host, port);
        if (!a)
            continue;                   /* unknown type: no effect */
        if (kitty_hktype_weak(conf, a->cache_id))
            weak++;
        else
            strong++;
    }
    return weak && !strong;
}

/* The pinned key types of a weak type: each type once, not a
 * certificate. Calls fn for each (as kitty_stored_types). */
static void kitty_pinned_types(Conf *conf, const char *host, int port,
                               void (*fn)(void *ctx, const ssh_keyalg *a),
                               void *ctx)
{
    const struct kitty_hk00_store *kst = kitty_hk00_get_store();
    if (!kst || !kst->pinned)
        return;
    for (int j = 0; j < lenof(ssh2_hostkey_algs); j++) {
        const ssh_keyalg *a = ssh2_hostkey_algs[j].alg;
        bool seen = false;
        if (a->is_certificate || !kitty_hktype_weak(conf, a->cache_id) ||
            !kst->pinned(conf, host, port, a->cache_id))
            continue;
        for (int k = 0; k < j; k++)
            if (!ssh2_hostkey_algs[k].alg->is_certificate &&
                !strcmp(ssh2_hostkey_algs[k].alg->cache_id, a->cache_id))
                seen = true;
        if (!seen)
            fn(ctx, a);
    }
}

/* kitty_pinned_types: the hint line per pinned weak type, in the Event
 * Log. more: also appended to it, NULL: also on standard error. */
struct kitty_pinhint_ctx {
    struct ssh2_transport_state *s;
    strbuf *more;
};
static void kitty_pinhint_fn(void *vctx, const ssh_keyalg *a)
{
    struct kitty_pinhint_ctx *c = (struct kitty_pinhint_ctx *)vctx;
    PacketProtocolLayer *ppl = &c->s->ppl; /* for ppl_logevent */
    char *line = dupprintf(KT_HKMIG_PIN_HINT,
                           kitty_hostkey_type_name(a->cache_id));
    ppl_logevent("%s", line);
    if (c->more)
        put_fmt(c->more, "\n%s", line);
    else
        kitty_weak_line_to_stderr(line);
    sfree(line);
}

/* The saved session the connection's pins come from: CONF_sessionname,
 * its session file read again, its pins equal to the connection's (pins
 * from -hostkey make them differ). NULL: none, the hint line only. */
static const char *kitty_pin_session(Conf *conf)
{
    const struct kitty_hk00_store *kst = kitty_hk00_get_store();
    const char *name = conf_get_str(conf, CONF_sessionname), *k;
    Conf *saved;
    bool same;

    if (!name || !*name || !strcmp(name, "Default Settings") || !kst ||
        !kst->session_load || !kst->session_save)
        return NULL;
    saved = conf_new();
    same = kst->session_load(name, saved);
    for (int i = 0; same && (k = conf_get_str_nthstrkey(
                                 conf, CONF_ssh_manual_hostkeys, i)); i++)
        if (!conf_get_str_str_opt(saved, CONF_ssh_manual_hostkeys, k))
            same = false;
    for (int i = 0; same && (k = conf_get_str_nthstrkey(
                                 saved, CONF_ssh_manual_hostkeys, i)); i++)
        if (!conf_get_str_str_opt(conf, CONF_ssh_manual_hostkeys, k))
            same = false;
    conf_free(saved);
    return same ? name : NULL;
}

/* The pins of a weak type, "<type> <fingerprint>" per line (the
 * "Migrate pinned host key" message box). Caller frees. */
static char *kitty_pin_list(Conf *conf, const char *host, int port)
{
    strbuf *out = strbuf_new();
    const char *pin;
    for (int i = 0; (pin = conf_get_str_nthstrkey(
                         conf, CONF_ssh_manual_hostkeys, i)) != NULL; i++) {
        const ssh_keyalg *a = kitty_pin_alg(pin, host, port);
        char *fp;
        if (!a || !kitty_hktype_weak(conf, a->cache_id))
            continue;
        if (kitty_pin_is_fingerprint(pin)) {
            fp = dupprintf("%s %s", kitty_hostkey_type_name(a->cache_id), pin);
        } else {
            strbuf *blob = base64_decode_sb(ptrlen_from_asciz(pin));
            char *raw = ssh2_fingerprint_blob(ptrlen_from_strbuf(blob),
                                              SSH_FPTYPE_DEFAULT);
            fp = kitty_hostkey_fp_named(raw);
            sfree(raw);
            strbuf_free(blob);
        }
        if (out->len)
            put_byte(out, '\n');
        put_dataz(out, fp);
        sfree(fp);
    }
    return strbuf_to_str(out);
}

/* kitty.exe, the first key exchange not begun: the "Migrate pinned host
 * key" message box is due. Not in a migration connection, not without a
 * UI that restarts (the console tools: the option), not for -hostkey pins
 * or a session without a saved file. */
static bool kitty_pin_ask_case(struct ssh2_transport_state *s)
{
    return !conf_get_bool(s->conf, CONF_ssh_migrate_hostkey) &&
           !(kitty_hostkey_scan_only &&
             !conf_get_int(s->conf, CONF_proxy_chain_depth)) &&
           conf_get_str_nthstrkey(s->conf, CONF_ssh_manual_hostkeys, 0) &&
           kitty_hkverify_ui && kitty_hkverify_ui->ask &&
           kitty_hkverify_ui->restart && kitty_hkmig_enabled() &&
           !(s->ppl.remote_bugs & BUG_SSH2_REKEY) &&
           kitty_pin_case(s->conf, s->savedhost, s->savedport) &&
           kitty_pin_session(s->conf);
}

/* The "Migrate pinned host key" question (kitty_hkverify_ui) */
static SeatPromptResult kitty_pin_ask(struct ssh2_transport_state *s)
{
    struct kitty_hkverify_question q;
    char *pins = kitty_pin_list(s->conf, s->savedhost, s->savedport);
    void *handle = NULL;
    int ans;

    memset(&q, 0, sizeof(q));
    q.host = s->savedhost;
    q.port = s->savedport;
    q.stored = pins;
    q.session = conf_get_str(s->conf, CONF_sessionname);
    q.pinned = true;
    ans = kitty_hkverify_ui->ask(s->ppl.seat, &q,
                                 ssh2_transport_kitty_verify_answer, s,
                                 &handle);
    sfree(pins);
    if (ans == KHKV_ANS_PENDING) {
        s->kitty_verify_handle = handle;
        return SPR_INCOMPLETE;
    }
    return ans == KHKV_ANS_YES ? SPR_OK : SPR_USER_ABORT;
}

/* The server's key equal to one of the session's pins (transport2.h) */
bool ssh2_transport_kitty_pin_match(struct ssh2_transport_state *s,
                                    ssh_key *key)
{
    char **fps = ssh2_all_fingerprints(key);
    bool ok = false;
    for (size_t i = 0; i < SSH_N_FPTYPES && !ok; i++) {
        const char *fp = fps[i], *p;
        if (!fp)
            continue;
        p = strrchr(fp, ' ');
        fp = p ? p + 1 : fp;
        ok = conf_get_str_str_opt(s->conf, CONF_ssh_manual_hostkeys,
                                  fp) != NULL;
    }
    ssh2_free_all_fingerprints(fps);
    if (!ok) {
        char *b64 = kitty_key_base64(key);
        ok = conf_get_str_str_opt(s->conf, CONF_ssh_manual_hostkeys,
                                  b64) != NULL;
        sfree(b64);
    }
    return ok;
}

/* A rekey of the pin migration: its new key kept (transport2.h) */
void ssh2_transport_kitty_pin_collect(struct ssh2_transport_state *s,
                                      ssh_key *key)
{
    if (s->kitty_pin_nnew < HK_MAX)
        s->kitty_pin_new[s->kitty_pin_nnew++] = kitty_key_base64(key);
}

/* The pin migration done, every key matched: the saved session written,
 * read again from its file (not the connection's Conf: the command line's
 * settings stay out). Every pin of a weak type removed (also of a type the
 * server no longer lists), every new key pinned as a full key, pins of
 * unknown type kept. Written as Save writes it (save_settings: Session
 * Lockdown, "Save only non-default settings"). The host key store is not
 * touched. readonly=yes: not written. */
static void kitty_pin_write(struct ssh2_transport_state *s)
{
    PacketProtocolLayer *ppl = &s->ppl; /* for ppl_logevent */
    const struct kitty_hk00_store *kst = kitty_hk00_get_store();
    const char *name = conf_get_str(s->conf, CONF_sessionname);
    Conf *saved = conf_new();
    char **drop = NULL;
    const char **droptype = NULL;
    size_t ndrop = 0, dropsize = 0, typesize = 0;
    char *err = NULL, *line;
    const char *pin;
    bool written;

    if (kitty_store_readonly()) {
        err = dupstr(kitty_store_ro_reason());
    } else if (!kst || !kst->session_load || !kst->session_save ||
               !kst->session_load(name, saved)) {
        err = dupstr(KT_HKMIG_PIN_GONE);
    } else {
        for (int i = 0; (pin = conf_get_str_nthstrkey(
                             saved, CONF_ssh_manual_hostkeys, i)) != NULL;
             i++) {
            const ssh_keyalg *a = kitty_pin_alg(pin, s->savedhost,
                                                s->savedport);
            if (!a || !kitty_hktype_weak(s->conf, a->cache_id))
                continue;
            sgrowarray(drop, dropsize, ndrop);
            sgrowarray(droptype, typesize, ndrop);
            drop[ndrop] = dupstr(pin);
            droptype[ndrop++] = kitty_hostkey_type_name(a->cache_id);
        }
        for (size_t i = 0; i < ndrop; i++)
            conf_del_str_str(saved, CONF_ssh_manual_hostkeys, drop[i]);
        for (int i = 0; i < s->kitty_pin_nnew; i++)
            conf_set_str_str(saved, CONF_ssh_manual_hostkeys,
                             s->kitty_pin_new[i], "");
        err = kst->session_save(name, saved);
    }
    written = !err;
    if (err) {
        line = dupprintf(KT_HKMIG_PIN_NOT_SAVED, name, err);
        sfree(err);
    } else {
        for (size_t i = 0; i < ndrop; i++) {
            char *rm = dupprintf(KT_HKMIG_PIN_REMOVED, droptype[i]);
            ppl_logevent("%s", rm);
            kitty_weak_line_to_stderr(rm);
            sfree(rm);
        }
        line = dupprintf(KT_HKMIG_PIN_SAVED, name);
    }
    ppl_logevent("%s", line);
    kitty_weak_line_to_stderr(line);
    sfree(line);
    if (written && kitty_hkverify_ui && kitty_hkverify_ui->pins_saved)
        kitty_hkverify_ui->pins_saved(s->ppl.seat, name);
    for (size_t i = 0; i < ndrop; i++)
        sfree(drop[i]);
    sfree(drop);
    sfree(droptype);
    conf_free(saved);
}

/*
 * KiTTY: weakcrypto=refuse, the first KEXINIT built. A list with no entry
 * above the "warn below here" entry (kex, host key, cipher, MAC), or a session
 * whose manual host keys are all of types below the line: the connection ends
 * before the KEXINIT is sent. An empty list is not sent (OpenSSH has no empty
 * list either). A pin is never overridden. true: ended.
 */
static bool kitty_refuse_offer_check(struct ssh2_transport_state *s)
{
    static const struct { int list; const char *kind; } lists[] = {
        { KEXLIST_KEX, "key exchange algorithm" },
        { KEXLIST_HOSTKEY, "host key algorithm" },
        { KEXLIST_CSCIPHER, "cipher" },
        { KEXLIST_CSMAC, "MAC" },
    };
    PacketProtocolLayer *ppl = &s->ppl; /* for ppl_logevent */
    const struct kitty_hk00_store *kst = kitty_hk00_get_store();
    char *line = NULL;
    bool pinned = false;

    if (!kitty_refuse_for(s->conf))
        return false;
    for (size_t li = 0; li < lenof(lists) && !line; li++) {
        const struct kexinit_algorithm_list *l = &s->kexlists[lists[li].list];
        size_t n = 0;
        for (size_t ai = 0; ai < l->nalgs; ai++)
            if (lists[li].list != KEXLIST_HOSTKEY ||
                l->algs[ai].u.hk.hostkey)
                n++;
        if (lists[li].list == KEXLIST_HOSTKEY && s->can_gssapi_keyex)
            n++;           /* GSSAPI key exchange needs no host key */
        if (!n)
            line = dupprintf(KT_WEAKCRYPTO_NONE_ABOVE, lists[li].kind);
    }
    if (!line && kst && kst->pinned &&
        conf_get_str_nthstrkey(s->conf, CONF_ssh_manual_hostkeys, 0)) {
        const char *dropped = NULL;
        bool offered = false;
        const struct kexinit_algorithm_list *l = &s->kexlists[KEXLIST_HOSTKEY];
        for (size_t j = 0; j < lenof(ssh2_hostkey_algs); j++) {
            const ssh_keyalg *a = ssh2_hostkey_algs[j].alg;
            bool in = false;
            if (a->is_certificate ||
                !kst->pinned(s->conf, s->savedhost, s->savedport,
                             a->cache_id))
                continue;
            for (size_t ai = 0; ai < l->nalgs; ai++)
                if (l->algs[ai].u.hk.hostkey &&
                    !strcmp(l->algs[ai].u.hk.hostkey->cache_id, a->cache_id))
                    in = true;
            if (in)
                offered = true;
            else if (!dropped)
                dropped = kitty_hostkey_type_name(a->cache_id);
        }
        if (!offered && dropped) {
            line = dupprintf(KT_WEAKCRYPTO_PINNED_BELOW, dropped);
            pinned = true;
        }
    }
    if (!line)
        return false;
    ppl_logevent("%s", line);
    if (pinned) {
        /* KiTTY: the pin migration's line after the end message
         * (kitty/kitty_hkverify.h): the option (klink, kscp, ksftp), or
         * the hint line per pinned type (-hostkey pins, no saved session,
         * hostkeymigration=no). Also in the fatal message. */
        strbuf *more = strbuf_new();
        const char *name = kitty_hkmig_enabled() &&
            kitty_pin_case(s->conf, s->savedhost, s->savedport) ?
            kitty_pin_session(s->conf) : NULL;
        if (name) {
            if (!kitty_hkverify_ui || !kitty_hkverify_ui->restart) {
                char *opt = dupprintf(KT_HKMIG_PIN_OPTION, name);
                ppl_logevent("%s", opt);
                put_fmt(more, "\n%s", opt);
                sfree(opt);
            }
        } else {
            struct kitty_pinhint_ctx c = { s, more };
            kitty_pinned_types(s->conf, s->savedhost, s->savedport,
                               kitty_pinhint_fn, &c);
        }
        if (more->len) {
            char *all = dupprintf("%s%s", line, more->s);
            sfree(line);
            line = all;
        }
        strbuf_free(more);
    }
    ssh_sw_abort(s->ppl.ssh, "%s", line);
    sfree(line);
    return true;
}

/*
 * KiTTY: host key migration (kitty/kitty_hkverify.h). A stored key type is
 * weak when no algorithm of it is above the "warn below here" entry of the
 * session's host key list: one stored RSA key serves rsa (above the line by
 * default) and rsa-sha1 (below it), so it is not weak by default.
 */
bool kitty_hktype_weak(Conf *conf, const char *cache_id)
{
    for (int k = 0; k < HK_MAX; k++) {
        int id = kitty_alglist_get(conf, CONF_ssh_hklist, k);
        if (id == HK_WARN)
            return true;
        for (int j = 0; j < lenof(ssh2_hostkey_algs); j++) {
            const ssh_keyalg *a = ssh2_hostkey_algs[j].alg;
            if (ssh2_hostkey_algs[j].id == id && !a->is_certificate &&
                !strcmp(a->cache_id, cache_id))
                return false;
        }
    }
    return true;
}

/* The key types stored for host and port: each type once (rsa: three
 * algorithms, one cache_id), not a certificate. Calls fn for each. */
static void kitty_stored_types(const char *host, int port,
                               void (*fn)(void *ctx, const ssh_keyalg *a),
                               void *ctx)
{
    for (int j = 0; j < lenof(ssh2_hostkey_algs); j++) {
        const ssh_keyalg *a = ssh2_hostkey_algs[j].alg;
        bool seen = false;
        if (a->is_certificate || !have_ssh_host_key(host, port, a->cache_id))
            continue;
        for (int k = 0; k < j; k++)
            if (!ssh2_hostkey_algs[k].alg->is_certificate &&
                !strcmp(ssh2_hostkey_algs[k].alg->cache_id, a->cache_id))
                seen = true;
        if (!seen)
            fn(ctx, a);
    }
}

/* kitty_stored_types: the type names, comma-separated, into a strbuf */
static void kitty_typenames_fn(void *vctx, const ssh_keyalg *a)
{
    strbuf *out = (strbuf *)vctx;
    if (out->len)
        put_datapl(out, PTRLEN_LITERAL(", "));
    put_dataz(out, kitty_hostkey_type_name(a->cache_id));
}

struct kitty_allweak_ctx { Conf *conf; int weak, strong; };
static void kitty_allweak_fn(void *vctx, const ssh_keyalg *a)
{
    struct kitty_allweak_ctx *c = (struct kitty_allweak_ctx *)vctx;
    if (kitty_hktype_weak(c->conf, a->cache_id))
        c->weak++;
    else
        c->strong++;
}

/* Keys stored for this host, every one of a weak type: the case of the
 * host key migration */
bool kitty_hkmig_all_weak(Conf *conf, const char *host, int port)
{
    struct kitty_allweak_ctx c = { conf, 0, 0 };
    kitty_stored_types(host, port, kitty_allweak_fn, &c);
    return c.weak && !c.strong;
}

struct kitty_weaklist_ctx { const char *host; int port; strbuf *out; };
static void kitty_weaklist_fn(void *vctx, const ssh_keyalg *a)
{
    struct kitty_weaklist_ctx *c = (struct kitty_weaklist_ctx *)vctx;
    const struct kitty_hk00_store *kst = kitty_hk00_get_store();
    int n = kst && kst->count ? kst->count(c->host, c->port, a->cache_id) : 1;
    for (int i = 1; i <= (n > 0 ? n : 1); i++) {
        char *fp = kst && kst->fingerprint ?
            kst->fingerprint(c->host, c->port, a->cache_id, i) : NULL;
        if (c->out->len)
            put_byte(c->out, '\n');
        if (fp) {
            char *named = kitty_hostkey_fp_named(fp);
            put_dataz(c->out, named);
            sfree(named);
        } else
            put_dataz(c->out, kitty_hostkey_type_name(a->cache_id));
        sfree(fp);
    }
}

/* The stored keys of host and port, one fingerprint per line (the
 * "Migrate host key" message box, the console notice). Caller frees. */
char *kitty_hkmig_stored_list(const char *host, int port)
{
    struct kitty_weaklist_ctx c = { host, port, strbuf_new() };
    kitty_stored_types(host, port, kitty_weaklist_fn, &c);
    return strbuf_to_str(c.out);
}

/*
 * KiTTY: first key exchange, the server's host key list read
 * (kitty/kitty_hkverify.h). weakcrypto=refuse: the candidate for the
 * "Migrate host key" question is a type the server lists, of a key stored
 * for this host, whose type the offer left out (below the "warn below here"
 * entry). The first in the session's host key order. None for a session with
 * manual host keys (the pin decides) or with hostkeymigration=no.
 */
static void kitty_verify_candidate(struct ssh2_transport_state *s,
                                   const int *server_hk, int n_server_hk)
{
    const struct kexinit_algorithm_list *l = &s->kexlists[KEXLIST_HOSTKEY];

    s->kitty_verify_alg = NULL;
    if (!kitty_refuse_for(s->conf) || !kitty_hkmig_for(s->conf) ||
        !kitty_hkmig_all_weak(s->conf, s->savedhost, s->savedport))
        return;
    for (int k = 0; k < HK_MAX; k++) {
        int id = kitty_alglist_get(s->conf, CONF_ssh_hklist, k);
        if (id == HK_WARN)
            continue;
        for (int j = 0; j < lenof(ssh2_hostkey_algs); j++) {
            const ssh_keyalg *a = ssh2_hostkey_algs[j].alg;
            bool listed = false, offered = false;
            if (ssh2_hostkey_algs[j].id != id || a->is_certificate)
                continue;
            for (int i = 0; i < n_server_hk; i++)
                if (server_hk[i] == j)
                    listed = true;
            if (!listed)
                continue;
            for (size_t ai = 0; ai < l->nalgs; ai++)
                if (l->algs[ai].u.hk.hostkey &&
                    !strcmp(l->algs[ai].u.hk.hostkey->cache_id, a->cache_id))
                    offered = true;
            if (offered || !have_ssh_host_key(s->savedhost, s->savedport,
                                              a->cache_id))
                continue;
            s->kitty_verify_alg = a;
            return;
        }
    }
}

/* The migration question answered (kitty_hkverify_ui done) */
void ssh2_transport_kitty_verify_answer(void *vctx, int answer)
{
    struct ssh2_transport_state *s = (struct ssh2_transport_state *)vctx;
    s->kitty_verify_handle = NULL;
    s->spr = answer == KHKV_ANS_YES ? SPR_OK : SPR_USER_ABORT;
    ssh_ppl_process_queue(&s->ppl);
}

/* The "Migrate host key" question (transport2.h) */
SeatPromptResult ssh2_transport_kitty_hkmig_ask(
    struct ssh2_transport_state *s, const char *newtype, const char *newfp)
{
    struct kitty_hkverify_question q;
    char *stored, *named = NULL;
    void *handle = NULL;
    int ans;

    if (!kitty_hkverify_ui || !kitty_hkverify_ui->ask)
        return SPR_USER_ABORT;
    stored = kitty_hkmig_stored_list(s->savedhost, s->savedport);
    if (newfp)
        named = kitty_hostkey_fp_named(newfp);
    memset(&q, 0, sizeof(q));
    q.host = s->savedhost;
    q.port = s->savedport;
    q.newtype = kitty_hostkey_type_name(newtype);
    q.newfp = named;
    q.stored = stored;
    ans = kitty_hkverify_ui->ask(s->ppl.seat, &q,
                                 ssh2_transport_kitty_verify_answer, s,
                                 &handle);
    sfree(stored);
    sfree(named);
    if (ans == KHKV_ANS_PENDING) {
        s->kitty_verify_handle = handle;
        return SPR_INCOMPLETE;
    }
    return ans == KHKV_ANS_YES ? SPR_OK : SPR_USER_ABORT;
}

/*
 * weakcrypto=prompt, kitty.exe (kitty/kitty_hkverify.h): the first key
 * exchange chose a stored host key type below the "warn below here" entry, the
 * server lists types above it that are not stored (uncert_hostkeys). The type
 * the migration would store: the first of them in the session's host key
 * order. NULL: no migration case (manual host keys, hostkeymigration=no, a
 * stored key of a type above the line, no UI that restarts).
 */
static const ssh_keyalg *kitty_hkmig_prompt_newtype(
    struct ssh2_transport_state *s)
{
    if (s->got_session_id || s->ssc || kitty_refuse_for(s->conf) ||
        !kitty_hkmig_for(s->conf) || !kitty_hkverify_ui ||
        !kitty_hkverify_ui->ask || !kitty_hkverify_ui->restart ||
        (s->ppl.remote_bugs & BUG_SSH2_REKEY) ||
        !kitty_hkmig_all_weak(s->conf, s->savedhost, s->savedport))
        return NULL;
    for (int k = 0; k < HK_MAX; k++) {
        int id = kitty_alglist_get(s->conf, CONF_ssh_hklist, k);
        if (id == HK_WARN)
            break;
        for (int j = 0; j < s->n_uncert_hostkeys; j++) {
            const struct ssh_signkey_with_user_pref_id *hk =
                &ssh2_hostkey_algs[s->uncert_hostkeys[j]];
            if (hk->id == id && !hk->alg->is_certificate)
                return hk->alg;
        }
    }
    return NULL;
}

/*
 * A migration connection (kitty/kitty_hkverify.h): before the first key
 * exchange's KEXINIT. The case: -migrate-hostkey (or kitty.exe's Yes), no
 * manual host keys, keys stored for this host, all of weak types. Then
 * state FIRST, kitty_verify_alg = the first stored type in the session's
 * host key order. weakcrypto=prompt or refuse alike. hostkeymigration=no
 * with the option: the connection ends. true: ended (a fatal error).
 * A session with pins: the pin migration (kitty_mig_pinned), the pinned
 * weak types instead of the stored ones.
 */
static bool kitty_verify_mode(struct ssh2_transport_state *s)
{
    PacketProtocolLayer *ppl = &s->ppl; /* for ppl_logevent */
    const ssh_keyalg *first = NULL;
    bool below = false;
    char *line;

    s->kitty_verify_state = KHKV_ST_NONE;
    s->kitty_verify_alg = s->kitty_verify_newalg = NULL;
    s->kitty_mig_n = s->kitty_mig_ci = 0;
    s->kitty_mig_nn = s->kitty_mig_ni = 0;
    s->kitty_mig_authed = false;
    s->kitty_mig_pinned = false;
    if (!conf_get_bool(s->conf, CONF_ssh_migrate_hostkey) ||
        (kitty_hostkey_scan_only &&
         !conf_get_int(s->conf, CONF_proxy_chain_depth)))
        return false;
    if (!kitty_hkmig_enabled()) {
        ppl_logevent("%s", KT_HKMIG_DISABLED);
        ssh_sw_abort(s->ppl.ssh, "%s", KT_HKMIG_DISABLED);
        return true;
    }
    if (conf_get_str_nthstrkey(s->conf, CONF_ssh_manual_hostkeys, 0)) {
        /* the pin migration: the pinned weak types, compared with the
         * pins. A pin above the line: none. -hostkey pins or no saved
         * session: the hint line (refuse: after the end message). */
        const struct kitty_hk00_store *kst = kitty_hk00_get_store();
        if (!kst || !kst->pinned ||
            !kitty_pin_case(s->conf, s->savedhost, s->savedport))
            return false;
        if (!kitty_pin_session(s->conf)) {
            if (!kitty_refuse_for(s->conf)) {
                struct kitty_pinhint_ctx c = { s, NULL };
                kitty_pinned_types(s->conf, s->savedhost, s->savedport,
                                   kitty_pinhint_fn, &c);
            }
            return false;
        }
        for (int k = 0; k < HK_MAX && !first; k++) {
            int id = kitty_alglist_get(s->conf, CONF_ssh_hklist, k);
            if (id == HK_WARN) {
                below = true;
                continue;
            }
            for (int j = 0; j < lenof(ssh2_hostkey_algs) && below; j++) {
                const ssh_keyalg *a = ssh2_hostkey_algs[j].alg;
                if (ssh2_hostkey_algs[j].id != id || a->is_certificate ||
                    !kst->pinned(s->conf, s->savedhost, s->savedport,
                                 a->cache_id))
                    continue;
                first = a;
                break;
            }
        }
        if (!first)
            return false;
        s->kitty_mig_pinned = true;
        s->kitty_verify_state = KHKV_ST_FIRST;
        s->kitty_verify_alg = first;
        {
            strbuf *types = strbuf_new();
            kitty_pinned_types(s->conf, s->savedhost, s->savedport,
                               kitty_typenames_fn, types);
            line = dupprintf(KT_HKMIG_PIN_START, types->s);
            strbuf_free(types);
        }
        ppl_logevent("%s", line);
        kitty_weak_line_to_stderr(line);
        sfree(line);
        return false;
    }
    if (!kitty_hkmig_for(s->conf) ||
        !kitty_hkmig_all_weak(s->conf, s->savedhost, s->savedport))
        return false;
    for (int k = 0; k < HK_MAX && !first; k++) {
        int id = kitty_alglist_get(s->conf, CONF_ssh_hklist, k);
        if (id == HK_WARN) {
            below = true;
            continue;
        }
        for (int j = 0; j < lenof(ssh2_hostkey_algs) && below; j++) {
            const ssh_keyalg *a = ssh2_hostkey_algs[j].alg;
            if (ssh2_hostkey_algs[j].id != id || a->is_certificate ||
                !have_ssh_host_key(s->savedhost, s->savedport, a->cache_id))
                continue;
            first = a;
            break;
        }
    }
    if (!first)
        return false;
    s->kitty_verify_state = KHKV_ST_FIRST;
    s->kitty_verify_alg = first;
    {
        strbuf *types = strbuf_new();
        kitty_stored_types(s->savedhost, s->savedport, kitty_typenames_fn,
                           types);
        line = dupprintf(KT_HKMIG_START, types->s);
        strbuf_free(types);
    }
    ppl_logevent("%s", line);
    kitty_weak_line_to_stderr(line);
    sfree(line);
    return false;
}

/* The server lists host key algorithm j (an index into ssh2_hostkey_algs) */
static bool kitty_hk_listed(const int *server_hk, int n_server_hk, int j)
{
    for (int i = 0; i < n_server_hk; i++)
        if (server_hk[i] == j)
            return true;
    return false;
}

/* kitty_stored_types: the further stored types to check (kitty_mig_check),
 * an algorithm the server lists for each, the session's order first */
struct kitty_migcheck_ctx {
    struct ssh2_transport_state *s;
    const int *server_hk;
    int n_server_hk;
};
static void kitty_migcheck_fn(void *vctx, const ssh_keyalg *a)
{
    struct kitty_migcheck_ctx *c = (struct kitty_migcheck_ctx *)vctx;
    struct ssh2_transport_state *s = c->s;
    const ssh_keyalg *pick = NULL;

    if (!strcmp(a->cache_id, s->hostkey_alg->cache_id) ||
        s->kitty_mig_n >= HK_MAX)
        return;                         /* the first key exchange's type */
    for (int k = 0; k < HK_MAX && !pick; k++) {
        int id = kitty_alglist_get(s->conf, CONF_ssh_hklist, k);
        for (int j = 0; j < lenof(ssh2_hostkey_algs) && !pick; j++)
            if (ssh2_hostkey_algs[j].id == id &&
                !ssh2_hostkey_algs[j].alg->is_certificate &&
                !strcmp(ssh2_hostkey_algs[j].alg->cache_id, a->cache_id) &&
                kitty_hk_listed(c->server_hk, c->n_server_hk, j))
                pick = ssh2_hostkey_algs[j].alg;
    }
    for (int j = 0; j < lenof(ssh2_hostkey_algs) && !pick; j++)
        if (!ssh2_hostkey_algs[j].alg->is_certificate &&
            !strcmp(ssh2_hostkey_algs[j].alg->cache_id, a->cache_id) &&
            kitty_hk_listed(c->server_hk, c->n_server_hk, j))
            pick = ssh2_hostkey_algs[j].alg;
    if (pick)                    /* not listed: not checked, removed later */
        s->kitty_mig_check[s->kitty_mig_n++] = pick;
}

/*
 * A migration connection, the server's KEXINIT read: the types the rekeys
 * after the login store. Every key type above the "warn below here" entry of
 * the session's host key list, not a certificate, listed by the server, not
 * stored: one algorithm each (the first of the key type in the session's
 * order: the RSA algorithms share one key), in the session's order. None, or a
 * server that cannot rekey: the connection ends before the user authentication
 * (false). Also the further stored types to check.
 */
static bool kitty_verify_target(struct ssh2_transport_state *s,
                                const int *server_hk, int n_server_hk)
{
    PacketProtocolLayer *ppl = &s->ppl; /* for ppl_logevent */
    char *line;

    s->kitty_verify_alg = s->hostkey_alg;   /* the stored type in use */
    s->kitty_verify_newalg = NULL;
    s->kitty_mig_nn = s->kitty_mig_ni = 0;
    s->kitty_mig_found = true;
    if (!(s->ppl.remote_bugs & BUG_SSH2_REKEY)) {
        for (int k = 0; k < HK_MAX && s->kitty_mig_nn < HK_MAX; k++) {
            int id = kitty_alglist_get(s->conf, CONF_ssh_hklist, k);
            if (id == HK_WARN)
                break;
            for (int j = 0; j < lenof(ssh2_hostkey_algs); j++) {
                const ssh_keyalg *a = ssh2_hostkey_algs[j].alg;
                bool dup = false;
                /* the pin migration: every type above the line the
                 * server lists, stored or not (the store is not used) */
                if (ssh2_hostkey_algs[j].id != id || a->is_certificate ||
                    !kitty_hk_listed(server_hk, n_server_hk, j) ||
                    (!s->kitty_mig_pinned &&
                     have_ssh_host_key(s->savedhost, s->savedport,
                                       a->cache_id)))
                    continue;
                for (int m = 0; m < s->kitty_mig_nn; m++)
                    if (!strcmp(s->kitty_mig_new[m]->cache_id, a->cache_id))
                        dup = true;
                if (!dup)
                    s->kitty_mig_new[s->kitty_mig_nn++] = a;
                break;
            }
        }
        if (s->kitty_mig_nn)
            s->kitty_verify_newalg = s->kitty_mig_new[0];
    }
    if (s->kitty_verify_newalg) {
        struct kitty_migcheck_ctx c = { s, server_hk, n_server_hk };
        s->kitty_mig_n = s->kitty_mig_ci = 0;
        if (s->kitty_mig_pinned)
            kitty_pinned_types(s->conf, s->savedhost, s->savedport,
                               kitty_migcheck_fn, &c);
        else
            kitty_stored_types(s->savedhost, s->savedport,
                               kitty_migcheck_fn, &c);
        return true;
    }
    line = dupstr(KT_HKMIG_NO_NEW);
    ppl_logevent("%s", line);
    ssh_sw_abort(s->ppl.ssh, "%s", line);
    sfree(line);
    return false;
}

/*
 * A migration connection, the login done (RK_POST_USERAUTH) or a rekey of
 * it done: the next rekey. CHECK: the next further stored type, with that
 * type as the only host key type. kex2-client.c compares the key with the
 * store. XCERT: the new type due (kitty_mig_new), cross-certified and stored.
 */
static void kitty_mig_next(struct ssh2_transport_state *s)
{
    if (s->kitty_verify_state == KHKV_ST_CHECK &&
        s->kitty_mig_ci >= s->kitty_mig_n)
        s->kitty_verify_state = KHKV_ST_XCERT;
    if (s->kitty_verify_state == KHKV_ST_CHECK) {
        const ssh_keyalg *a = s->kitty_mig_check[s->kitty_mig_ci];
        s->cross_certifying = NULL;
        s->hostkey_alg = a;
        snprintf(s->kitty_mig_reason, sizeof(s->kitty_mig_reason),
                 "checking the %s %s key, host key migration",
                 s->kitty_mig_pinned ? "pinned" : "stored", a->ssh_id);
        s->rekey_reason = s->kitty_mig_reason;
        s->rekey_class = RK_NORMAL;
    } else if (s->kitty_verify_state == KHKV_ST_XCERT) {
        s->cross_certifying = s->hostkey_alg = s->kitty_verify_newalg;
        s->rekey_reason = "cross-certifying new host key, "
            "host key migration";
        s->rekey_class = RK_NORMAL;
    }
}

/* The migration's rekeys are due or running: the higher layer's packets
 * (the first channel) wait */
static bool kitty_mig_holds(struct ssh2_transport_state *s)
{
    return (s->kitty_verify_state == KHKV_ST_CHECK ||
            s->kitty_verify_state == KHKV_ST_XCERT) &&
           (s->kitty_mig_authed || s->rekey_class == RK_POST_USERAUTH);
}

/* A check rekey's host key (transport2.h) */
bool ssh2_transport_kitty_mig_checked(struct ssh2_transport_state *s,
                                      ssh_key *hkey, const char *keystr)
{
    if (ssh_key_alg(hkey)->is_certificate ||
        (s->kitty_mig_pinned ? !ssh2_transport_kitty_pin_match(s, hkey) :
         check_stored_host_key(s->savedhost, s->savedport,
                               ssh_key_cache_id(hkey), keystr) != 0))
        return false;
    s->kitty_mig_ci++;
    if (s->kitty_mig_ci >= s->kitty_mig_n)
        s->kitty_verify_state = KHKV_ST_XCERT;
    return true;
}

/* kitty_stored_types: every key of a weak type removed (the new key is
 * stored and of a type above the line, so it is not among them) */
struct kitty_migrm_ctx {
    struct ssh2_transport_state *s;
};
static void kitty_migrm_fn(void *vctx, const ssh_keyalg *a)
{
    struct kitty_migrm_ctx *c = (struct kitty_migrm_ctx *)vctx;
    struct ssh2_transport_state *s = c->s;
    PacketProtocolLayer *ppl = &s->ppl; /* for ppl_logevent */
    const struct kitty_hk00_store *kst = kitty_hk00_get_store();
    int n;

    if (!kitty_hktype_weak(s->conf, a->cache_id) || !kst || !kst->count ||
        !kst->remove)
        return;
    n = kst->count(s->savedhost, s->savedport, a->cache_id);
    for (int i = n; i >= 1; i--) {
        if (kst->remove(s->savedhost, s->savedport, a->cache_id, i)) {
            char *line = dupprintf(KT_HKMIG_REMOVED,
                                   kitty_hostkey_type_name(a->cache_id));
            ppl_logevent("%s", line);
            kitty_weak_line_to_stderr(line);
            sfree(line);
        }
    }
}

/* A migration connection, a rekey that stores a new key done
 * (kex2-client.c, the cross-certification): the new key stored, or not
 * under readonly=yes (then the migration ends there). Its line, also on
 * standard error. A further new type: its rekey next (kitty_mig_next).
 * The last one done and every new key found in the store again: every key
 * of a weak type of the host removed. Later rekeys check the last new key
 * as any rekey. */
void ssh2_transport_kitty_verify_stored(struct ssh2_transport_state *s,
                                        bool stored, const char *keystr)
{
    PacketProtocolLayer *ppl = &s->ppl; /* for ppl_logevent */
    char *line;

    s->kitty_verify_state = KHKV_ST_NONE;
    s->cross_certifying = NULL;
    if (s->kitty_mig_pinned) {
        /* the pin migration: the key kept for the session, nothing
         * stored. The last rekey done: the saved session written. */
        line = dupprintf(KT_HKMIG_PIN_OK,
                         kitty_hostkey_type_name(
                             s->kitty_verify_newalg->cache_id),
                         s->kitty_verify_alg ? kitty_hostkey_type_name(
                             s->kitty_verify_alg->cache_id) : "?");
        ppl_logevent("%s", line);
        kitty_weak_line_to_stderr(line);
        sfree(line);
        if (++s->kitty_mig_ni < s->kitty_mig_nn) {
            s->kitty_verify_newalg = s->kitty_mig_new[s->kitty_mig_ni];
            s->kitty_verify_state = KHKV_ST_XCERT;
            return;
        }
        kitty_pin_write(s);
        return;
    }
    if (!stored)
        return;
    line = dupprintf(KT_HKMIG_OK,
                     kitty_hostkey_type_name(s->kitty_verify_newalg->cache_id),
                     s->kitty_verify_alg ? kitty_hostkey_type_name(
                         s->kitty_verify_alg->cache_id) : "?");
    ppl_logevent("%s", line);
    kitty_weak_line_to_stderr(line);
    sfree(line);
    if (!keystr || check_stored_host_key(s->savedhost, s->savedport,
                                         s->kitty_verify_newalg->cache_id,
                                         keystr) != 0)
        s->kitty_mig_found = false;
    if (++s->kitty_mig_ni < s->kitty_mig_nn) {
        s->kitty_verify_newalg = s->kitty_mig_new[s->kitty_mig_ni];
        s->kitty_verify_state = KHKV_ST_XCERT;
        return;
    }
    if (s->kitty_mig_found) {
        struct kitty_migrm_ctx c = { s };
        kitty_stored_types(s->savedhost, s->savedport, kitty_migrm_fn, &c);
    }
}

static bool kitty_weakcrypto_refused(struct ssh2_transport_state *s,
                                     const char *type, const char *name,
                                     WeakCryptoReason wcr)
{
    PacketProtocolLayer *ppl = &s->ppl; /* for ppl_logevent */
    if (!kitty_refuse_for(s->conf))
        return false;
    char *line = (wcr == WCR_BELOW_THRESHOLD) ?
        dupprintf("Refused: the first %s supported by the server is %s, "
                  "below the \"warn below here\" entry (weakcrypto=refuse)",
                  type, name ? name : "?") :
        dupprintf("Refused: the %s %s is open to the Terrapin attack "
                  "(weakcrypto=refuse)", type, name ? name : "?");
    ppl_logevent("%s", line);
    kitty_weak_line_to_stderr(line);
    sfree(line);
    return true;
}

/* KiTTY: id below the "warn below here" entry of the session's effective
 * key exchange list */
static bool kitty_kex_below_warn(Conf *conf, int id)
{
    for (int i = 0; i < KEX_MAX; i++) {
        int v = kitty_alglist_get(conf, CONF_ssh_kexlist, i);
        if (v == id)
            return false;
        if (v == KEX_WARN)
            return true;
    }
    return false;
}

SeatPromptResult ssh2_transport_kitty_gex_size(
    struct ssh2_transport_state *s, int bits)
{
    /* the consent per class: one confirmation per connection */
    static const char gex_below_3072[1], gex_below_2048[1];
    PacketProtocolLayer *ppl = &s->ppl; /* for ppl_logevent */
    bool small = bits < 2048;
    int id = small ? KEX_DHGROUP1 : KEX_DHGROUP14;
    const char *entry = small ? "Diffie-Hellman group 1 (1024-bit)" :
        "Diffie-Hellman group 14 (2048-bit, SHA-256)";
    if (bits >= 3072 || s->warn_kex || !kitty_kex_below_warn(s->conf, id))
        return SPR_OK;
    ppl_logevent("Diffie-Hellman group exchange: %d-bit group from the "
                 "server, below the \"warn below here\" entry as \"%s\"",
                 bits, entry);
    sfree(s->kitty_gex_name);
    s->kitty_gex_name = dupprintf("%s with a %d-bit group",
                                  s->kex_alg->name, bits);
    return ssh2_transport_confirm_weak_crypto_primitive(
        s, "key-exchange algorithm", s->kitty_gex_name,
        small ? (const void *)gex_below_2048 : (const void *)gex_below_3072,
        WCR_BELOW_THRESHOLD);
}

static void kitty_weak_split_hint(struct ssh2_transport_state *s,
                                  const char *name)
{
    static const struct {
        const char *wire, *entry, *panel;
    } splits[] = {
        { "diffie-hellman-group-exchange-sha1",
          "Diffie-Hellman group exchange (SHA-1)", "Kex" },
        { "diffie-hellman-group14-sha1",
          "Diffie-Hellman group 14 (2048-bit, SHA-1)", "Kex" },
        { "rsa1024-sha1",
          "RSA-based key exchange (1024-bit, SHA-1)", "Kex" },
        { "ssh-rsa", "RSA (SHA-1, ssh-rsa)", "Host keys" },
        { "ssh-rsa-cert-v01@openssh.com", "RSA (SHA-1, ssh-rsa)", "Host keys" },
        { "aes256-cbc", "AES-CBC (SSH-2 only)", "Cipher" },
        { "rijndael-cbc@lysator.liu.se", "AES-CBC (SSH-2 only)", "Cipher" },
        { "aes192-cbc", "AES-CBC (SSH-2 only)", "Cipher" },
        { "aes128-cbc", "AES-CBC (SSH-2 only)", "Cipher" },
    };
    PacketProtocolLayer *ppl = &s->ppl; /* for ppl_logevent */
    if (!name)
        return;
    for (size_t i = 0; i < lenof(splits); i++) {
        if (strcmp(name, splits[i].wire))
            continue;
        char *line = dupprintf(
            "'%s' is below the \"warn below here\" entry since "
            "KiTTY++ 0.85.1.24: entry \"%s\" on the %s panel",
            name, splits[i].entry, splits[i].panel);
        ppl_logevent("%s", line);
        kitty_weak_line_to_stderr(line);
        sfree(line);
        return;
    }
}

static size_t ssh2_transport_queued_data_size(PacketProtocolLayer *ppl)
{
    struct ssh2_transport_state *s =
        container_of(ppl, struct ssh2_transport_state, ppl);

    return (ssh_ppl_default_queued_data_size(ppl) +
            ssh_ppl_queued_data_size(s->higher_layer));
}

static void ssh2_transport_final_output(PacketProtocolLayer *ppl)
{
    struct ssh2_transport_state *s =
        container_of(ppl, struct ssh2_transport_state, ppl);

    ssh_ppl_final_output(s->higher_layer);
}

/* Check the settings for a transport direction to see if they're
 * vulnerable to the Terrapin attack, aka CVE-2023-48795. If so,
 * return a string describing the vulnerable thing. */
static const char *terrapin_vulnerable(
    bool strict_kex, const transport_direction *d)
{
    /*
     * Strict kex mode eliminates the vulnerability. (That's what it's
     * for.)
     */
    if (strict_kex)
        return NULL;

    /*
     * ChaCha20-Poly1305 is vulnerable and perfectly exploitable.
     */
    if (d->cipher == &ssh2_chacha20_poly1305)
        return "ChaCha20-Poly1305";

    /*
     * CBC-mode ciphers with OpenSSH's ETM modification are vulnerable
     * and probabilistically exploitable.
     */
    if (d->etm_mode && (d->cipher->flags & SSH_CIPHER_IS_CBC))
        return "a CBC-mode cipher in OpenSSH ETM mode";

    return NULL;
}

/*
 * Called when we've detected that at least one transport direction
 * has the Terrapin vulnerability.
 *
 * Before we report it, try to replay what would have happened if the
 * user had reconfigured their cipher settings to demote
 * ChaCha20+Poly1305 to below the warning threshold. If that would
 * have avoided the vulnerability, we should say so in the dialog box.
 *
 * This is basically the only change in PuTTY's configuration that has
 * a chance of avoiding the problem. Terrapin affects the modified
 * binary packet protocol used with ChaCha20+Poly1305, and also
 * CBC-mode ciphers in ETM mode. But PuTTY unconditionally offers the
 * ETM mode of each MAC _after_ the non-ETM mode. So the latter case
 * can only come up if the server has been configured to _only_ permit
 * the ETM modes of those MACs, which means there's nothing we can do
 * anyway.
 *
 * (KiTTY: the MAC list offers the ETM forms first, as OpenSSH does. A CBC
 * cipher sits below the cipher list's "warn below here" entry, so the CBC case
 * needs a CBC cipher accepted at its own confirmation first. Demoting ChaCha20
 * stays the one change tried here.)
 */
static bool try_to_avoid_terrapin(const struct ssh2_transport_state *s)
{
    bool avoidable = false;

    strbuf *alt_client_kexinit = strbuf_new();
    Conf *alt_conf = conf_copy(s->conf);
    struct kexinit_algorithm_list alt_kexlists[NKEXLIST];
    memset(alt_kexlists, 0, sizeof(alt_kexlists));
    /* KiTTY: the effective cipher list (kitty_algbaseline.h) written into
     * the copy, so the demotion below moves entries of the list in use */
    {
        int eff[CIPHER_MAX];
        for (int i = 0; i < CIPHER_MAX; i++)
            eff[i] = kitty_alglist_get(alt_conf, CONF_ssh_cipherlist, i);
        for (int i = 0; i < CIPHER_MAX; i++)
            conf_set_int_int(alt_conf, CONF_ssh_cipherlist, i, eff[i]);
    }

    /*
     * We only bother doing this if we're the client, because Uppity
     * can't present a dialog box anyway.
     */
    if (s->ssc)
        goto out;

    /*
     * Demote CIPHER_CHACHA20 to just below CIPHER_WARN, if it was
     * previously above it. If not, don't do anything - we don't want
     * to _promote_ it.
     */
    int ccp_pos_now = -1, ccp_pos_wanted = -1;
    for (int i = 0; i < CIPHER_MAX; i++) {
        switch (conf_get_int_int(alt_conf, CONF_ssh_cipherlist, i)) {
          case CIPHER_CHACHA20:
            ccp_pos_now = i;
            break;
          case CIPHER_WARN:
            ccp_pos_wanted = i;
            break;
        }
    }
    if (ccp_pos_now < 0 || ccp_pos_wanted < 0)
        goto out; /* shouldn't ever happen: didn't find the two entries */
    if (ccp_pos_now >= ccp_pos_wanted)
        goto out; /* ChaCha20 is already demoted and it didn't help */
    while (ccp_pos_now < ccp_pos_wanted) {
        int cnext = conf_get_int_int(alt_conf, CONF_ssh_cipherlist,
                                     ccp_pos_now + 1);
        conf_set_int_int(alt_conf, CONF_ssh_cipherlist,
                         ccp_pos_now, cnext);
        ccp_pos_now++;
    }
    conf_set_int_int(alt_conf, CONF_ssh_cipherlist,
                     ccp_pos_now, CIPHER_CHACHA20);

    /*
     * Make the outgoing KEXINIT we would have made using this
     * configuration.
     */
    put_byte(alt_client_kexinit, SSH2_MSG_KEXINIT);
    put_padding(alt_client_kexinit, 16, 'x'); /* fake random padding */
    ssh2_write_kexinit_lists(
        BinarySink_UPCAST(alt_client_kexinit), alt_kexlists, alt_conf,
        s->ssc, s->ppl.remote_bugs, s->savedhost, s->savedport, s->hostkey_alg,
        s->thc, s->host_cas, s->hostkeys, s->nhostkeys, !s->got_session_id,
        s->can_gssapi_keyex,
        s->gss_kex_used && !s->need_gss_transient_hostkey, NULL, false);
    put_bool(alt_client_kexinit, false); /* guess packet follows */
    put_uint32(alt_client_kexinit, 0);   /* reserved */

    /*
     * Re-analyse the incoming KEXINIT with respect to this one, to
     * see what we'd have decided on.
     */
    transport_direction cstrans, sctrans;
    bool warn_kex, warn_hk, warn_cscipher, warn_sccipher;
    bool can_send_ext_info = false, strict_kex = false;
    unsigned hkflags;
    const ssh_kex *kex_alg;
    const ssh_keyalg *hostkey_alg;

    ScanKexinitsResult skr = ssh2_scan_kexinits(
        ptrlen_from_strbuf(alt_client_kexinit),
        ptrlen_from_strbuf(s->server_kexinit),
        s->ssc != NULL, alt_kexlists, &kex_alg, &hostkey_alg,
        &cstrans, &sctrans,
        &warn_kex, &warn_hk, &warn_cscipher, &warn_sccipher, NULL, NULL, NULL,
        &hkflags, &can_send_ext_info, !s->got_session_id, &strict_kex);
    if (!skr.success) /* something else would have gone wrong */
        goto out;

    /*
     * Reject this as an alternative solution if any of the warn flags
     * has got worse, or if there's still anything
     * Terrapin-vulnerable.
     */
    if (warn_kex > s->warn_kex)
        goto out;
    if (warn_hk > s->warn_hk)
        goto out;
    if (warn_cscipher > s->warn_cscipher)
        goto out;
    if (warn_sccipher > s->warn_sccipher)
        goto out;
    if (terrapin_vulnerable(strict_kex, &cstrans))
        goto out;
    if (terrapin_vulnerable(strict_kex, &sctrans))
        goto out;

    /*
     * Success! The vulnerability could have been avoided by this Conf
     * tweak, and we should tell the user so.
     */
    avoidable = true;

  out:

    for (size_t i = 0; i < NKEXLIST; i++)
        sfree(alt_kexlists[i].algs);
    strbuf_free(alt_client_kexinit);
    conf_free(alt_conf);

    return avoidable;
}
