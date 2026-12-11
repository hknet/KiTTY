/*
 * Header connecting the pieces of the SSH-2 transport layer.
 */

#ifndef PUTTY_SSH2TRANSPORT_H
#define PUTTY_SSH2TRANSPORT_H

#ifndef NO_GSSAPI
#include "gssc.h"
#include "gss.h"
#define MIN_CTXT_LIFETIME 5     /* Avoid rekey with short lifetime (seconds) */
#define GSS_KEX_CAPABLE (1<<0)  /* Can do GSS KEX */
#define GSS_CRED_UPDATED (1<<1) /* Cred updated since previous delegation */
#define GSS_CTXT_EXPIRES (1<<2) /* Context expires before next timer */
#define GSS_CTXT_MAYFAIL (1<<3) /* Context may expire during handshake */
#endif

#define DH_MIN_SIZE 1024
#define DH_MAX_SIZE 8192

struct kexinit_algorithm {
    ptrlen name;
    union {
        struct {
            const ssh_kex *kex;
            bool warn;
        } kex;
        struct {
            const ssh_keyalg *hostkey;
            unsigned hkflags;
            bool warn;
        } hk;
        struct {
            const ssh_cipheralg *cipher;
            bool warn;
        } cipher;
        struct {
            const ssh2_macalg *mac;
            bool etm;
            bool warn;   /* KiTTY: below "warn below here" in the MAC list */
        } mac;
        struct {
            const ssh_compression_alg *comp;
            bool delayed;
        } comp;
    } u;
};
struct kexinit_algorithm_list {
    struct kexinit_algorithm *algs;
    size_t nalgs, algsize;
};

#define HOSTKEY_ALGORITHMS(X)                                   \
    X(HK_ED25519, ssh_ecdsa_ed25519)                            \
    X(HK_ED448, ssh_ecdsa_ed448)                                \
    /* KiTTY: P-384 first (NSA CNSA, BSI), then P-521. P-256 */ \
    /* is its own entry, below Ed25519 in a new list */         \
    X(HK_ECDSA, ssh_ecdsa_nistp384)                             \
    X(HK_ECDSA_P521, ssh_ecdsa_nistp521)                           \
    X(HK_ECDSA_P256, ssh_ecdsa_nistp256)                        \
    X(HK_DSA, ssh_dsa)                                          \
    X(HK_RSA, ssh_rsa_sha512)                                   \
    X(HK_RSA_SHA256, ssh_rsa_sha256)                            \
    X(HK_RSA_SHA1, ssh_rsa) /* KiTTY: ssh-rsa, its own entry */ \
    /* KiTTY: the composite ML-DSA host keys */                 \
    X(HK_MLDSA44_ED25519, ssh_mldsa44_ed25519)                  \
    X(HK_MLDSA87_P384, ssh_mldsa87_p384)                        \
    X(HK_MLDSA44_ED25519_OPENSSH, ssh_mldsa44_ed25519_openssh)  \
    X(HK_ED25519, opensshcert_ssh_ecdsa_ed25519)                \
    /* KiTTY: Ed448 certificates - not OpenSSH: the IETF */     \
    /* draft's name first, then the AsyncSSH library's */       \
    /* (crypto/openssh-certs.c) */                              \
    X(HK_ED448, opensshcert_ssh_ecdsa_ed448_ietf)               \
    X(HK_ED448, opensshcert_ssh_ecdsa_ed448)                    \
    X(HK_ECDSA, opensshcert_ssh_ecdsa_nistp384)                 \
    X(HK_ECDSA_P521, opensshcert_ssh_ecdsa_nistp521)               \
    X(HK_ECDSA_P256, opensshcert_ssh_ecdsa_nistp256)            \
    X(HK_DSA, opensshcert_ssh_dsa)                              \
    X(HK_RSA, opensshcert_ssh_rsa_sha512)                       \
    X(HK_RSA_SHA256, opensshcert_ssh_rsa_sha256)                \
    X(HK_RSA_SHA1, opensshcert_ssh_rsa)                         \
    /* KiTTY: the ML-DSA certificates of OpenSSH 10.6 and later */ \
    X(HK_MLDSA44_ED25519, opensshcert_ssh_mldsa44_ed25519)      \
    X(HK_MLDSA87_P384, opensshcert_ssh_mldsa87_p384)            \
    /* and the one of OpenSSH 10.4/10.5 (-cert-v01@openssh.com) */ \
    X(HK_MLDSA44_ED25519_OPENSSH,                               \
      opensshcert_ssh_mldsa44_ed25519_openssh)                  \
    /* end of list */
#define COUNT_HOSTKEY_ALGORITHM(type, alg) +1
#define N_HOSTKEY_ALGORITHMS (0 HOSTKEY_ALGORITHMS(COUNT_HOSTKEY_ALGORITHM))

/* KiTTY: weakcrypto=refuse, a host certificate's CA key type below the
 * "warn below here" entry of the session's Host keys list. *name: the
 * type's name. */
bool kitty_ca_key_refused(Conf *conf, ptrlen ca_blob, const char **name);

struct ssh_signkey_with_user_pref_id {
    const ssh_keyalg *alg;
    int id;
};
extern const struct ssh_signkey_with_user_pref_id
    ssh2_hostkey_algs[N_HOSTKEY_ALGORITHMS];

/*
 * Enumeration of high-level classes of reason why we might need to do
 * a repeat key exchange. A full detailed reason in human-readable
 * string form for the Event Log is also provided, but this enum type
 * is used to discriminate between classes of reason that the code
 * needs to treat differently.
 *
 * RK_NONE == 0 is the value indicating that no rekey is currently
 * needed at all. RK_INITIAL indicates that we haven't even done the
 * _first_ key exchange yet. RK_SERVER indicates that we're rekeying
 * because the server asked for it, not because we decided it
 * ourselves. RK_NORMAL is the usual case. RK_GSS_UPDATE indicates
 * that we're rekeying because we've just got new GSSAPI credentials
 * (hence there's no point in doing a preliminary check for new GSS
 * creds, because we already know the answer); RK_POST_USERAUTH
 * indicates that _if_ we're going to need a post-userauth immediate
 * rekey for any reason, this is the moment to do it.
 *
 * So RK_POST_USERAUTH only tells the transport layer to _consider_
 * rekeying, not to definitely do it. Also, that one enum value is
 * special in that the user-readable reason text is passed in to the
 * transport layer as NULL, whereas fills in the reason text after it
 * decides whether it needs a rekey at all. In the other cases,
 * rekey_reason is passed in to the at the same time as rekey_class.
 */
typedef enum RekeyClass {
    RK_NONE = 0,
    RK_INITIAL,
    RK_SERVER,
    RK_NORMAL,
    RK_POST_USERAUTH,
    RK_GSS_UPDATE
} RekeyClass;

typedef struct transport_direction {
    const ssh_cipheralg *cipher;
    const ssh2_macalg *mac;
    bool etm_mode;
    bool mac_warn;   /* KiTTY: MAC below "warn below here" */
    const ssh_compression_alg *comp;
    bool comp_delayed;
    int mkkey_adjust;
} transport_direction;

struct ssh2_transport_state {
    int crState, crStateKex;

    PacketProtocolLayer *higher_layer;
    PktInQueue pq_in_higher;
    PktOutQueue pq_out_higher;
    IdempotentCallback ic_pq_out_higher;

    Conf *conf;
    char *savedhost;
    int savedport;
    const char *rekey_reason;
    enum RekeyClass rekey_class;

    unsigned long max_data_size;

    const ssh_kex *kex_alg;
    const ssh_keyalg *hostkey_alg;
    unsigned char session_id[MAX_HASH_LEN];
    int session_id_len;
    int dh_min_size, dh_max_size;
    bool dh_got_size_bounds;
    dh_ctx *dh_ctx;
    ssh_hash *exhash;

    struct DataTransferStats *stats;

    const SshServerConfig *ssc;

    char *client_greeting, *server_greeting;

    bool kex_in_progress, kexinit_delayed;
    unsigned long next_rekey, last_rekey;
    const char *deferred_rekey_reason;
    bool higher_layer_ok;

    /*
     * Fully qualified host name, which we need if doing GSSAPI.
     */
    char *fullhostname;

    /* shgss is outside the ifdef on purpose to keep APIs simple. If
     * NO_GSSAPI is not defined, then it's just an opaque structure
     * tag and the pointer will be NULL. */
    struct ssh_connection_shared_gss_state *shgss;
#ifndef NO_GSSAPI
    int gss_status;
    time_t gss_cred_expiry;             /* Re-delegate if newer */
    unsigned long gss_ctxt_lifetime;    /* Re-delegate when short */
#endif
    ssh_transient_hostkey_cache *thc;

    bool gss_kex_used;

    tree234 *host_cas;

    int nbits, pbits;
    bool warn_kex, warn_hk, warn_cscipher, warn_sccipher;
    struct {
        const char *csvuln, *scvuln;
        WeakCryptoReason wcr;
    } terrapin;
    mp_int *p, *g, *e, *f;
    strbuf *ebuf, *fbuf;
    strbuf *kex_shared_secret;
    strbuf *outgoing_kexinit, *incoming_kexinit;
    strbuf *client_kexinit, *server_kexinit; /* aliases to the above */
    int kex_init_value, kex_reply_value;
    transport_direction in, out, *cstrans, *sctrans;
    ptrlen hostkeydata, sigdata;
    strbuf *hostkeyblob; /* used in server to construct host key to
                          * send to client; in client to check in rekeys */
    char *keystr;
    ssh_key *hkey;                     /* actual host key */
    unsigned hkflags;                  /* signing flags, used in server */
    RSAKey *rsa_kex_key;             /* for RSA kex */
    bool rsa_kex_key_needs_freeing;
    ecdh_key *ecdh_key;                     /* for ECDH kex */
    unsigned char exchange_hash[MAX_HASH_LEN];
    bool can_gssapi_keyex;
    bool need_gss_transient_hostkey;
    bool warned_about_no_gss_transient_hostkey;
    bool got_session_id;
    /* KiTTY: a key exchange of this connection was post-quantum, the
     * rekey warning was logged (transport2.c, as OpenSSH's kex.c) */
    bool pq_kex_negotiated, pq_rekey_warned;
    /* KiTTY: the host key update (kitty/kitty_hostkeys00.h) - how the first
     * key exchange's host key was accepted (KHK00_BY_*), its store type and
     * its text in the store's form (the key the update never removes) */
    int kitty_hk00_how;
    const char *kitty_hk00_type;
    char *kitty_hk00_keystr;
    /* KiTTY: session-bind@openssh.com (kitty/kitty_agentbind.h) - the
     * first key exchange's host key and the server's signature over the
     * session id, for the agent connections bound to this session.
     * Empty after a GSSAPI key exchange (no host key signature). */
    strbuf *kitty_bind_hostkey, *kitty_bind_sig;
    bool can_send_ext_info, post_newkeys_ext_info;
    bool strict_kex, enabled_outgoing_crypto, enabled_incoming_crypto;
    bool seen_non_kexinit;
    SeatPromptResult spr;
    bool guessok;
    bool ignorepkt;
    struct kexinit_algorithm_list kexlists[NKEXLIST];
    /* KiTTY: weakcrypto=refuse - the below-line entries left out of the
     * last KEXINIT, comma-separated (cause of a "Couldn't agree") */
    strbuf *kitty_refuse_dropped;
    /* KiTTY: the name of the group exchange in its confirmation, with the
     * size of the server's group (ssh2_transport_kitty_gex_size) */
    char *kitty_gex_name;
    /* KiTTY: host key migration from stored keys of weak types
     * (kitty/kitty_hkverify.h).
     * kitty_verify_alg: a normal connection - the stored type the server
     * lists, the candidate for the question. A migration connection:
     * the stored type the first key exchange used. kitty_verify_newalg: the
     * type the rekey after the login stores. kitty_verify_state:
     * KHKV_ST_*. kitty_verify_handle: an open question
     * (kitty_hkverify_ui).
     * kitty_mig_check: the further stored weak types the server lists, one
     * algorithm each, checked by a rekey after the login. kitty_mig_ci: the
     * next one. kitty_mig_authed: the login is done, the rekeys run.
     * kitty_mig_reason: the rekey reason of a check. kitty_mig_new: the
     * key types above the "warn below here" entry the server lists and the
     * store lacks, one algorithm per key type, each stored by its own rekey
     * (kitty_verify_newalg the one due). kitty_mig_ni: its index.
     * kitty_mig_found: every new key so far found in the store again. */
    const ssh_keyalg *kitty_verify_alg;
    const ssh_keyalg *kitty_verify_newalg;
    int kitty_verify_state;
    void *kitty_verify_handle;
    const ssh_keyalg *kitty_mig_check[HK_MAX];
    int kitty_mig_n, kitty_mig_ci;
    bool kitty_mig_authed;
    char kitty_mig_reason[96];
    const ssh_keyalg *kitty_mig_new[HK_MAX];
    int kitty_mig_nn, kitty_mig_ni;
    bool kitty_mig_found;
    /* KiTTY: the pin migration (kitty/kitty_hkverify.h): compared with the
     * session's pins, not with the store. kitty_pin_new: the new keys of
     * the rekeys after the login (base64 public blobs, the pins the saved
     * session takes), kitty_pin_nnew of them. */
    bool kitty_mig_pinned;
    char *kitty_pin_new[HK_MAX];
    int kitty_pin_nnew;
#ifndef NO_GSSAPI
    Ssh_gss_buf gss_buf;
    Ssh_gss_buf gss_rcvtok, gss_sndtok;
    Ssh_gss_stat gss_stat;
    Ssh_gss_buf mic;
    bool init_token_sent;
    bool complete_rcvd;
    bool gss_delegate;
#endif

    /* List of crypto primitives below the warning threshold that the
     * user has already clicked OK to, so that we don't keep asking
     * about them again during rekeys. This directly stores pointers
     * to the algorithm vtables, compared by pointer value (which is
     * not a determinism hazard, because we're only using it as a
     * set). */
    tree234 *weak_algorithms_consented_to;

    /*
     * List of host key algorithms for which we _don't_ have a stored
     * host key. These are indices into the main hostkey_algs[] array
     */
    int uncert_hostkeys[N_HOSTKEY_ALGORITHMS];
    int n_uncert_hostkeys;

    /*
     * Indicate that the current rekey is intended to finish with a
     * newly cross-certified host key. To double-check that we
     * certified the right one, we set this to point to the host key
     * algorithm we expect it to be.
     */
    const ssh_keyalg *cross_certifying;

    ssh_key *const *hostkeys;
    int nhostkeys;

    PacketProtocolLayer ppl;
};

/* KiTTY: kitty_verify_state. NONE: no migration. FIRST: a migration
 * connection, first key exchange with the stored types only. CHECK: the
 * stored key matched, the rekeys that check the further stored types
 * (kitty_mig_check) due or running. XCERT: every stored key matched, the
 * rekey that stores the new key due or running. RESTART: kitty.exe
 * restarts the session, this connection waits for its end. */
enum { KHKV_ST_NONE = 0, KHKV_ST_FIRST, KHKV_ST_XCERT, KHKV_ST_RESTART,
       KHKV_ST_CHECK };
/* KiTTY: Diffie-Hellman group exchange, the group the server sent: below
 * 3072 bits it counts as the fixed group of its size (2048 bits and more:
 * group 14, else group 1). That entry below the "warn below here" entry:
 * the weak-crypto confirmation, as for a key exchange below the line.
 * SPR_OK: no confirmation needed. */
SeatPromptResult ssh2_transport_kitty_gex_size(
    struct ssh2_transport_state *s, int bits);
/* KiTTY: the migration question answered (ssh/transport2.c) */
void ssh2_transport_kitty_verify_answer(void *vctx, int answer);
/* KiTTY: the "Migrate host key" question (kitty_hkverify_ui): SPR_OK for
 * Yes, SPR_USER_ABORT for No or no one to answer, SPR_INCOMPLETE while
 * the answer is pending. newfp NULL: not known yet. */
SeatPromptResult ssh2_transport_kitty_hkmig_ask(
    struct ssh2_transport_state *s, const char *newtype, const char *newfp);
/* KiTTY: the migration connection's rekey after the login done, the
 * new key stored (or not: readonly=yes). keystr: the new key. */
void ssh2_transport_kitty_verify_stored(struct ssh2_transport_state *s,
                                        bool stored, const char *keystr);
/* KiTTY: a check rekey of the migration connection: the server's key of a
 * further stored type, equal to the stored key (true) or not */
bool ssh2_transport_kitty_mig_checked(struct ssh2_transport_state *s,
                                      ssh_key *hkey, const char *keystr);
/* KiTTY: the pin migration. The server's key equal to one of the
 * session's pins (fingerprint or full key, as ssh/common.c compares). */
bool ssh2_transport_kitty_pin_match(struct ssh2_transport_state *s,
                                    ssh_key *key);
/* KiTTY: the pin migration, a rekey after the login: its new key kept for
 * the saved session, nothing stored */
void ssh2_transport_kitty_pin_collect(struct ssh2_transport_state *s,
                                      ssh_key *key);
/* KiTTY: host key migration (ssh/transport2.c). Stored keys all of weak
 * types (kitty_hktype_weak, ssh.h). Their fingerprints, one per line
 * (caller frees). */
bool kitty_hkmig_all_weak(Conf *conf, const char *host, int port);
char *kitty_hkmig_stored_list(const char *host, int port);

/* Helpers shared between transport and kex */
PktIn *ssh2_transport_pop(struct ssh2_transport_state *s);
void ssh2_transport_dialog_callback(void *, SeatPromptResult);

/* Provided by transport for use in kex */
void ssh2transport_finalise_exhash(struct ssh2_transport_state *s);

/* Provided by kex for use in transport. Must set the 'aborted' flag
 * if it throws a connection-terminating error, so that the caller
 * won't have to check that by looking inside its state parameter
 * which might already have been freed. */
void ssh2kex_coroutine(struct ssh2_transport_state *s, bool *aborted);

#endif /* PUTTY_SSH2TRANSPORT_H */
