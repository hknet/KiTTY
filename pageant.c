/*
 * pageant.c: cross-platform code to implement Pageant.
 */

#include <stddef.h>
#include <stdlib.h>
#include <assert.h>

#include "putty.h"
#include "mpint.h"
#include "ssh.h"
#include "sshcr.h"
#include "pageant.h"

#ifdef _WINDOWS
#include "cryptoapi.h"
#endif
#ifndef CRYPTPROTECTMEMORY_BLOCK_SIZE
#define CRYPTPROTECTMEMORY_BLOCK_SIZE 16
#endif
/* KiTTY: the shared CryptProtectMemory key-blob wrapper - one copy for the
 * agent core, kageant's satellites, kittygen and kittygen-cli alike. */
#include "kitty/kitty_protkey.h"
/* KiTTY: destination-restricted keys (ssh-add -h) - the constraint, the
 * check and the rule store, kitty/kitty_agentrestrict.c */
#include "kitty/kitty_agentrestrict.h"
/* KiTTY: known_hosts not used (withheld-keys-v01@kapper.net) */
#include "kitty/kitty_knownhosts.h"
#include "kitty/kitty_agentbind.h"
#ifndef CRYPTPROTECTMEMORY_SAME_PROCESS
#define CRYPTPROTECTMEMORY_SAME_PROCESS 0x00
#endif

/*
 * We need this to link with the RSA code, because rsa_ssh1_encrypt()
 * pads its data with random bytes. Since we only use rsa_ssh1_decrypt()
 * and the signing functions, which are deterministic, this should
 * never be called.
 *
 * If it _is_ called, there is a _serious_ problem, because it
 * won't generate true random numbers. So we must scream, panic,
 * and exit immediately if that should happen.
 */
/* KiTTY: a frontend with a TRUE random source (the OS CSPRNG) installs it
 * here. Needed for: the salt of a Hello-protected PPK written by the agent,
 * each ML-DSA signature (hedged, 32 random bytes). Not deterministic,
 * unlike the comment above. Left NULL: the original scream stands. */
void (*kageant_random_hook)(void *buf, size_t size) = NULL;

void random_read(void *buf, size_t size)
{
    if (kageant_random_hook) {
        kageant_random_hook(buf, size);
        return;
    }
    modalfatalbox("Internal error: attempt to use random numbers in Pageant");
}

static bool pageant_local = false;

/*
 * KiTTY: who refused an add?
 *
 * These paths are shared: the agent itself uses them to add its own keys, and
 * a second instance uses them to hand a key to the agent already running. The
 * message said "the already running agent" either way, so kageant refusing one
 * of its own startup keys announced an agent that was not there.
 */
static const char *pageant_refuser(void)
{
    return pageant_local ? "The agent refused to add the key."
                         : "The already running agent refused to add the key.";
}

struct PageantClientDialogId {
    int dummy;
};

typedef struct PageantPrivateKeySort PageantPrivateKeySort;
typedef struct PageantPublicKeySort PageantPublicKeySort;
typedef struct PageantPrivateKey PageantPrivateKey;
typedef struct PageantPublicKey PageantPublicKey;
typedef struct PageantAsyncOp PageantAsyncOp;
typedef struct PageantAsyncOpVtable PageantAsyncOpVtable;
typedef struct PageantClientRequestNode PageantClientRequestNode;
typedef struct PageantKeyRequestNode PageantKeyRequestNode;

struct PageantClientRequestNode {
    PageantClientRequestNode *prev, *next;
};
struct PageantKeyRequestNode {
    PageantKeyRequestNode *prev, *next;
};

/* KiTTY: one verified session-bind@openssh.com on a connection */
typedef struct PageantBinding {
    strbuf *hostkey;            /* the server's host key blob */
    strbuf *sid;                /* the session id the server signed */
    strbuf *sig;                /* the server's signature over sid: passed
                                 * on to a forwarding target with the rest
                                 * (PageantFwdOp binds) */
    bool forwarding;            /* bound for agent forwarding, not a login */
    char *host;                 /* the client's name for the server
                                 * (session-bind-host-v00@kapper.net), NULL
                                 * when it sent none; display only */
    unsigned port;              /* the port sent with it, 0 = none: used
                                 * only for a port condition of a CA
                                 * destination's Valid hosts */
} PageantBinding;

struct PageantClientInfo {
    PageantClient *pc; /* goes to NULL when client is unregistered */
    PageantClientRequestNode head;
    /* KiTTY: the connection's session-binds, in the order bound */
    size_t nbindings;
    PageantBinding bindings[KAGEANT_MAX_BINDINGS];
    /* KiTTY: a session-bind was sent on this connection, accepted or not.
     * A restricted key is refused on a connection whose bind failed
     * (OpenSSH's session_bind_attempted). */
    bool bind_attempted;
    /* KiTTY: a session-bind on this connection failed. Sticky: a later
     * bind that succeeds does not clear it. The bindings recorded before
     * the failure no longer describe the path, so every restricted key is
     * refused on this connection from then on (OpenSSH's
     * session_bind_failed). */
    bool bind_failed;
    /* KiTTY: the agent's own client (pageant_client_op_query with
     * pageant_local): kageant's windows. PuTTY's list-extended and
     * re-encrypt extensions are served to it only (kar_ext_local_only). */
    bool in_process;
    /* KiTTY: kageant_nokey_hook fired for this connection already */
    bool nokey_noticed;
};

struct PageantAsyncOp {
    const PageantAsyncOpVtable *vt;
    PageantClientInfo *info;
    PageantClientRequestNode cr;
    PageantClientRequestId *reqid;
};
struct PageantAsyncOpVtable {
    void (*coroutine)(PageantAsyncOp *pao);
    void (*free)(PageantAsyncOp *pao);
};
static inline void pageant_async_op_coroutine(PageantAsyncOp *pao)
{ pao->vt->coroutine(pao); }
static inline void pageant_async_op_free(PageantAsyncOp *pao)
{
    delete_callbacks_for_context(pao);
    pao->vt->free(pao);
}
static inline void pageant_async_op_unlink(PageantAsyncOp *pao)
{
    pao->cr.prev->next = pao->cr.next;
    pao->cr.next->prev = pao->cr.prev;
}
static inline void pageant_async_op_unlink_and_free(PageantAsyncOp *pao)
{
    pageant_async_op_unlink(pao);
    pageant_async_op_free(pao);
}
static void pageant_async_op_callback(void *vctx)
{
    pageant_async_op_coroutine((PageantAsyncOp *)vctx);
}

/*
 * Master lists of all the keys we have stored, in any form at all.
 *
 * We store private and public keys in separate lists, because
 * multiple public keys can share the same private key (due to one
 * having a certificate and the other not, or having more than one
 * different certificate). And when we decrypt or re-encrypt a private
 * key, we don't really want to faff about doing it multiple times if
 * there's more than one public key it goes with. If someone tries to
 * re-encrypt a key to make their machine safer against unattended
 * access, then it would be embarrassing to find they'd forgotten to
 * re-encrypt the _other_ copy of it; conversely, once you've
 * decrypted a key, it's pointless to make someone type yet another
 * passphrase.
 *
 * (Causing multiple keys to become decrypted in one go isn't a
 * security hole in its own right, because the signatures generated by
 * certified and uncertified keys are identical. So an attacker
 * gaining access to an agent containing one encrypted and one
 * cleartext key with the same private half would still be *able* to
 * generate signatures that went with the encrypted one, even if the
 * agent refused to hand them out in response to the most obvious kind
 * of request.)
 */
struct PageantPrivateKeySort {
    /*
     * Information used by the sorting criterion for the private key
     * tree.
     */
    int ssh_version; /* 1 or 2; primary sort key */
    ptrlen base_pub; /* secondary sort key; never includes a certificate */
};
static int privkey_cmpfn(void *av, void *bv)
{
    PageantPrivateKeySort *a = (PageantPrivateKeySort *)av;
    PageantPrivateKeySort *b = (PageantPrivateKeySort *)bv;

    if (a->ssh_version != b->ssh_version)
        return a->ssh_version < b->ssh_version ? -1 : +1;
    else
        return ptrlen_strcmp(a->base_pub, b->base_pub);
}

struct PageantPublicKeySort {
    /*
     * Information used by the sorting criterion for the public key
     * tree. Begins with the private key sorting criterion, so that
     * all the public keys sharing a private key appear adjacent in
     * the tree. That's a reasonably sensible order to list them in
     * for the user, and more importantly, it makes it easy to
     * discover when we're deleting the last public key that goes with
     * a particular private one, so as to delete that too. Easier than
     * messing about with fragile reference counts.
     */
    PageantPrivateKeySort priv;
    ptrlen full_pub;    /* may match priv.base_pub, or may include a cert */
};
static int pubkey_cmpfn(void *av, void *bv)
{
    PageantPublicKeySort *a = (PageantPublicKeySort *)av;
    PageantPublicKeySort *b = (PageantPublicKeySort *)bv;

    int c = privkey_cmpfn(&a->priv, &b->priv);
    if (c)
        return c;
    else
        return ptrlen_strcmp(a->full_pub, b->full_pub);
}

struct PageantPrivateKey {
    PageantPrivateKeySort sort;
    strbuf *base_pub;              /* the true owner of sort.base_pub */
    union {
        RSAKey *rkey;              /* if sort.priv.ssh_version == 1 */
        ssh_key *skey;             /* if sort.priv.ssh_version == 2 */
    };
    /* KiTTY: the at-rest form of skey - a CryptProtectMemory'd blob,
     * materialised only around a signature. The SHARED implementation in
     * kitty/kitty_protkey.c, the same one kageant's satellites use; the
     * local copy it was extracted from is gone. */
    KittyProtKey *protected_skey;
    strbuf *encrypted_key_file;
    /* encrypted_key_comment stores the comment belonging to the
     * encrypted key file. This is used when presenting deferred
     * decryption prompts, because if the user had encrypted their
     * uncert and cert keys with different passphrases, the passphrase
     * prompt must reliably signal which file they're supposed to be
     * entering the passphrase for. */
    char *encrypted_key_comment;
    bool decryption_prompt_active;
    PageantKeyRequestNode blocked_requests;
    PageantClientDialogId dlgid;
    bool moribund;       /* have we been unlinked from privkeytree? */
    /* KiTTY (hknet/KiTTY#66): an unlock that arrives after the request
     * which opened the prompt has gone away (its connection died) is
     * RESERVED for the process that requested it, for one signature within
     * KAGEANT_UNLOCK_RESERVE_MS - and only for a key re-encrypted right after
     * each use, which would otherwise lock again before that process could
     * come back. Everyone else meanwhile sees it locked and is refused. */
    unsigned long prompt_pid;      /* the requester whose sign opened the prompt */
    bool prompt_reserve;           /* ...and its key re-encrypts after each use */
    unsigned long reserved_pid;    /* 0 = no reservation */
    unsigned long reserved_at;     /* GETTICKCOUNT() when it began */
};
#define KAGEANT_UNLOCK_RESERVE_MS 30000
static bool priv_reserved_for_other(PageantPrivateKey *priv, unsigned long pid);
static tree234 *privkeytree;

struct PageantPublicKey {
    PageantPublicKeySort sort;
    strbuf *base_pub;            /* the true owner of sort.priv.base_pub */
    strbuf *full_pub;            /* the true owner of sort.full_pub */
    char *comment;
    int confirm;       /* KiTTY: confirm-on-use MODE - 0 none, 1 ask,
                        * 2 ask with Windows Hello. NOT a bool: routing it
                        * through anything boolean loses mode 2 silently. */
};
static tree234 *pubkeytree;

/*
 * KiTTY: user-controllable key OFFER order.
 *
 * pubkeytree above is the content-sorted *signing-lookup index* and must NEVER
 * be reordered (sign requests binary-search it by blob). This parallel array
 * holds the same PageantPublicKey* pointers in the order keys are offered to
 * clients and shown in the key-list window. list_keys() (the protocol offer
 * order) walks this list; the UI gets its list through the protocol, so the two
 * can never disagree. Add appends; remove deletes; move-up/down swap neighbours.
 */
static PageantPublicKey **puborder = NULL;
static size_t puborder_n = 0, puborder_size = 0;

static void puborder_append(PageantPublicKey *pub)
{
    sgrowarray(puborder, puborder_size, puborder_n);
    puborder[puborder_n++] = pub;
}
static void puborder_remove(PageantPublicKey *pub)
{
    for (size_t i = 0; i < puborder_n; i++)
        if (puborder[i] == pub) {
            memmove(&puborder[i], &puborder[i + 1],
                    (puborder_n - i - 1) * sizeof(*puborder));
            puborder_n--;
            return;
        }
}

typedef struct PageantSignOp PageantSignOp;
struct PageantSignOp {
    PageantPrivateKey *priv;
    char *comment;                  /* key comment (KiTTY usage confirmation) */
    int confirm;                    /* KiTTY: per-key confirm mode (0/1/2) */
    char *keyfp;                    /* KiTTY: SHA256 fingerprint of the key, for
                                     * kageant_keyuse_hook - the same identity
                                     * the offer order is persisted by */
    unsigned long req_pid;          /* KiTTY: requester pid, captured at op
                                     * CREATION - pageant_external_pid is
                                     * back to 0 by the time the deferred
                                     * coroutine runs. 0 = unknown. */
    strbuf *pubblob;                /* KiTTY: the stored key's public blob, for
                                     * the idle re-encrypt bookkeeping */
    bool signed_ok;                 /* KiTTY: did it actually sign? (coroutine
                                     * state: a local would not survive a yield) */
    size_t nbind;                   /* KiTTY: the connection's session-binds */
    strbuf *bind_hostkey[KAGEANT_MAX_BINDINGS]; /* when the request came */
    bool bind_fwd[KAGEANT_MAX_BINDINGS];
    char *bind_host[KAGEANT_MAX_BINDINGS];
    bool via_kh;                    /* KiTTY: permitted through a known_hosts
                                     * name (KAR_VIA_KNOWN_HOSTS) */
    strbuf *data_to_sign;
    unsigned flags;
    int crLine;
    unsigned char failure_type;

    PageantKeyRequestNode pkr;
    PageantAsyncOp pao;
};

/* Master lock that indicates whether a GUI request is currently in
 * progress */
static bool gui_request_in_progress = false;
static PageantKeyRequestNode requests_blocked_on_gui =
    { &requests_blocked_on_gui, &requests_blocked_on_gui };

static void failure(PageantClient *pc, PageantClientRequestId *reqid,
                    strbuf *sb, unsigned char type, const char *fmt, ...);
/* KiTTY: the reply type a failure() sends, for the client log (an
 * extension's own failure is SSH_AGENT_EXTENSION_FAILURE, RFC 9987 5.8) */
static const char *failure_type_name(unsigned char type)
{
    return type == SSH_AGENT_EXTENSION_FAILURE ?
        "SSH_AGENT_EXTENSION_FAILURE" : "SSH_AGENT_FAILURE";
}
static void fail_requests_for_key(PageantPrivateKey *priv, const char *reason);
static PageantPublicKey *pageant_nth_pubkey(int ssh_version, int i);

static bool pageant_protect_memory(void *data, size_t len)
{
#ifdef _WINDOWS
    return got_crypt() && p_CryptProtectMemory(
        data, (DWORD)len, CRYPTPROTECTMEMORY_SAME_PROCESS);
#else
    return false;
#endif
}

static bool pageant_unprotect_memory(void *data, size_t len)
{
#ifdef _WINDOWS
    return got_crypt() && p_CryptUnprotectMemory(
        data, (DWORD)len, CRYPTPROTECTMEMORY_SAME_PROCESS);
#else
    return false;
#endif
}

static void protect_priv_skey_if_possible(PageantPrivateKey *priv)
{
    if (priv->sort.ssh_version != 2 || !priv->skey || priv->protected_skey)
        return;

    KittyProtKey *psk = kitty_protkey_from_key(priv->skey);
    if (!psk)
        return;                    /* leave legacy cleartext key usable */

    ssh_key_free(priv->skey);
    priv->skey = NULL;
    priv->protected_skey = psk;
}

static void pk_priv_free_private_material(PageantPrivateKey *priv)
{
    if (priv->sort.ssh_version == 1 && priv->rkey) {
        freersakey(priv->rkey);
        sfree(priv->rkey);
        priv->rkey = NULL;
    }
    if (priv->sort.ssh_version == 2 && priv->skey) {
        ssh_key_free(priv->skey);
        priv->skey = NULL;
    }
    /* KiTTY: the protected blob IS private material, so it goes here with the
     * rest of it - and must be NULLed like upstream's fields, because this
     * struct can now outlive its key (0.85: kept alive while a decryption
     * prompt is pending). A stale pointer here would be freed twice. */
    if (priv->protected_skey) {
        kitty_protkey_free(priv->protected_skey);
        priv->protected_skey = NULL;
    }
    if (priv->encrypted_key_file) {
        strbuf_free(priv->encrypted_key_file);
        priv->encrypted_key_file = NULL;
    }
    if (priv->encrypted_key_comment) {
        sfree(priv->encrypted_key_comment);
        priv->encrypted_key_comment = NULL;
    }
    fail_requests_for_key(priv, "key deleted from Pageant while signing "
                          "request was pending");
}

static void pk_priv_free(PageantPrivateKey *priv)
{
    /* Expect no signing operations in progress, and also no active
     * decryption prompt */
    assert(priv->blocked_requests.next == &priv->blocked_requests);
    assert(!priv->decryption_prompt_active);

    if (priv->base_pub)
        strbuf_free(priv->base_pub);
    pk_priv_free_private_material(priv);
    /* KiTTY: wipe the struct itself before releasing it - it has held key
     * pointers and sort/comment metadata. Stays here, on the path that
     * actually destroys the struct, not in the material-only half. */
    smemclr(priv, sizeof(*priv));
    sfree(priv);
}

static void pk_pub_free(PageantPublicKey *pub)
{
    puborder_remove(pub);   /* KiTTY: keep offer-order list in sync (no-op if absent) */
    if (pub->full_pub)
        strbuf_free(pub->full_pub);
    sfree(pub->comment);
    sfree(pub);
}

static strbuf *makeblob1(RSAKey *rkey)
{
    strbuf *blob = strbuf_new();
    rsa_ssh1_public_blob(BinarySink_UPCAST(blob), rkey,
                         RSA_SSH1_EXPONENT_FIRST);
    return blob;
}

static strbuf *makeblob2full(ssh_key *key)
{
    strbuf *blob = strbuf_new();
    ssh_key_public_blob(key, BinarySink_UPCAST(blob));
    return blob;
}

static strbuf *makeblob2base(ssh_key *key)
{
    strbuf *blob = strbuf_new();
    ssh_key_public_blob(ssh_key_base_key(key), BinarySink_UPCAST(blob));
    return blob;
}

static PageantPrivateKey *pub_to_priv(PageantPublicKey *pub)
{
    PageantPrivateKey *priv = find234(privkeytree, &pub->sort.priv, NULL);
    assert(priv && "Public and private trees out of sync!");
    return priv;
}

/*
 * KiTTY: confirm-on-use belongs to the PRIVATE key. The plain key and each
 * of its certificates are identities of their own in the agent, but they
 * sign with the same private key. The mode in force is the strictest one
 * any identity of that private key carries (2 Hello > 1 ask > 0), so a
 * certificate never signs past the confirmation set on the plain key.
 */
static int priv_confirm(PageantPublicKey *pub)
{
    PageantPrivateKey *priv = pub_to_priv(pub);
    int m = pub->confirm;
    for (size_t i = 0; i < puborder_n; i++)
        if (puborder[i] != pub && puborder[i]->confirm > m &&
            pub_to_priv(puborder[i]) == priv)
            m = puborder[i]->confirm;
    return m;
}

/* KiTTY: set the mode on every identity of pub's private key */
static void priv_set_confirm(PageantPublicKey *pub, int mode)
{
    PageantPrivateKey *priv = pub_to_priv(pub);
    pub->confirm = mode;
    for (size_t i = 0; i < puborder_n; i++)
        if (pub_to_priv(puborder[i]) == priv)
            puborder[i]->confirm = mode;
}

static PageantPublicKey *findpubkey1(RSAKey *reqkey)
{
    strbuf *blob = makeblob1(reqkey);
    PageantPublicKeySort sort;
    sort.priv.ssh_version = 1;
    sort.priv.base_pub = ptrlen_from_strbuf(blob);
    sort.full_pub = ptrlen_from_strbuf(blob);
    PageantPublicKey *toret = find234(pubkeytree, &sort, NULL);
    strbuf_free(blob);
    return toret;
}

/*
 * Constructs the base_pub element of a PageantPublicKeySort, starting
 * from full_pub. This may involve allocating a strbuf to store it in,
 * which must survive until after you've finished using the resulting
 * PageantPublicKeySort. Hence, the strbuf (if any) is returned from
 * this function, and if it's non-NULL then the caller must eventually
 * free it.
 */
static strbuf *make_base_pub_2(PageantPublicKeySort *sort)
{
    /* Start with the fallback option of making base_pub equal full_pub */
    sort->priv.base_pub = sort->full_pub;

    /* Now reconstruct a distinct base_pub without a cert, if possible
     * and necessary */
    strbuf *base_pub = NULL;
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, sort->full_pub);
    ptrlen algname = get_string(src);
    const ssh_keyalg *alg = find_pubkey_alg_len(algname);
    if (alg && alg->is_certificate) {
        ssh_key *key = ssh_key_new_pub(alg, sort->full_pub);
        if (key) {
            base_pub = strbuf_new();
            ssh_key_public_blob(ssh_key_base_key(key),
                                BinarySink_UPCAST(base_pub));
            sort->priv.base_pub = ptrlen_from_strbuf(base_pub);
            ssh_key_free(key);
        }
    }

    return base_pub; /* caller must free once they're done with sort */
}

static PageantPublicKey *findpubkey2(ptrlen full_pub)
{
    PageantPublicKeySort sort;
    sort.priv.ssh_version = 2;
    sort.full_pub = full_pub;
    strbuf *base_pub = make_base_pub_2(&sort);
    PageantPublicKey *toret = find234(pubkeytree, &sort, NULL);
    if (base_pub)
        strbuf_free(base_pub);
    return toret;
}

static int find_first_pubkey_for_version(int ssh_version)
{
    PageantPublicKeySort sort;
    sort.priv.ssh_version = ssh_version;
    sort.priv.base_pub = PTRLEN_LITERAL("");
    sort.full_pub = PTRLEN_LITERAL("");
    int pos;
    if (findrelpos234(pubkeytree, &sort, NULL, REL234_GE, &pos))
        return pos;
    return count234(pubkeytree);
}

static int count_keys(int ssh_version)
{
    return (find_first_pubkey_for_version(ssh_version + 1) -
            find_first_pubkey_for_version(ssh_version));
}
int pageant_count_ssh1_keys(void) { return count_keys(1); }
int pageant_count_ssh2_keys(void) { return count_keys(2); }

/*
 * Common code to add a key to the trees. We fill in as many fields
 * here as we can share between SSH versions: the ptrlens in the
 * sorting field, the whole of pub->sort.priv, and the linked list of
 * blocked requests.
 */
static bool pageant_add_key_common(PageantPublicKey *pub,
                                   PageantPrivateKey *priv)
{
    int ssh_version = priv->sort.ssh_version;

    priv->sort.base_pub = ptrlen_from_strbuf(priv->base_pub);

    pub->base_pub = strbuf_dup(priv->sort.base_pub);
    pub->sort.priv.ssh_version = priv->sort.ssh_version;
    pub->sort.priv.base_pub = ptrlen_from_strbuf(pub->base_pub);
    pub->sort.full_pub = ptrlen_from_strbuf(pub->full_pub);
    priv->blocked_requests.next = priv->blocked_requests.prev =
        &priv->blocked_requests;

    protect_priv_skey_if_possible(priv);

    /*
     * Try to add the private key to privkeytree, or combine new parts
     * of it with what's already there.
     */
    /* KiTTY: did this add actually CHANGE an already-present key - supply the
     * cleartext of a deferred key (decrypt in place), or attach an encrypted
     * fallback to a key that was held only in clear (so it can be
     * re-encrypted)? Either is a real, successful operation, not the no-op of
     * re-adding a key that is already there in full. We must tell them apart
     * so the agent replies SUCCESS: the Decrypt and Re-encrypt actions re-add
     * a key on purpose to trigger these merges, and reporting the
     * pubkey-already-present no-op as FAILURE put an "agent refused to add the
     * key" box in front of an operation that had in fact just worked. */
    bool changed_existing = false;

    PageantPrivateKey *priv_in_tree = add234(privkeytree, priv);
    if (priv_in_tree == priv) {
        /* The key wasn't in the tree at all, and we've just added it. */
    } else {
        /* The key was already in the tree, so we'll be freeing priv. */

        if (ssh_version == 2 && priv->skey && !priv_in_tree->skey &&
            !priv_in_tree->protected_skey) {
            /* The key was only stored encrypted, and now we have an
             * unencrypted version to add to the existing record. */
            priv_in_tree->skey = priv->skey;
            priv->skey = NULL;       /* so pk_priv_free won't free it */
            protect_priv_skey_if_possible(priv_in_tree);
            changed_existing = true;
        }

        if (ssh_version == 2 && priv->protected_skey &&
            !priv_in_tree->skey && !priv_in_tree->protected_skey) {
            /* The key was only stored encrypted, and now we have a
             * protected unencrypted version to add to the existing record. */
            priv_in_tree->protected_skey = priv->protected_skey;
            priv->protected_skey = NULL;
            changed_existing = true;
        }

        if (ssh_version == 2 && priv->encrypted_key_file &&
            !priv_in_tree->encrypted_key_file) {
            /* Conversely, the key was only stored in clear, and now
             * we have an encrypted version to add to it. */
            priv_in_tree->encrypted_key_file = priv->encrypted_key_file;
            priv->encrypted_key_file = NULL;
            priv_in_tree->encrypted_key_comment = priv->encrypted_key_comment;
            priv->encrypted_key_comment = NULL;
            changed_existing = true;    /* KiTTY: enables re-encrypt of a
                                         * plainly-loaded key */
        }

        pk_priv_free(priv);
    }

    /*
     * Try to add the public key.
     */
    PageantPublicKey *pub_in_tree = add234(pubkeytree, pub);
    if (pub_in_tree == pub) {
        /* Successfully added a new key. */
        puborder_append(pub);    /* KiTTY: new key joins the end of the offer order */
        /* KiTTY: a certificate added later takes the mode its private
         * key already has (priv_confirm) */
        pub->confirm = priv_confirm(pub);
        return true;
    } else {
        /* This public key was already there. Still a success if we just
         * changed it in place (KiTTY, see above); a plain duplicate is the
         * no-op it always was. */
        pk_pub_free(pub);
        return changed_existing;
    }
}

static bool pageant_add_ssh1_key(RSAKey *rkey)
{
    PageantPublicKey *pub = snew(PageantPublicKey);
    memset(pub, 0, sizeof(PageantPublicKey));
    PageantPrivateKey *priv = snew(PageantPrivateKey);
    memset(priv, 0, sizeof(PageantPrivateKey));

    priv->sort.ssh_version = 1;
    priv->base_pub = makeblob1(rkey);
    pub->full_pub = makeblob1(rkey);

    if (rkey->comment)
        pub->comment = dupstr(rkey->comment);

    priv->rkey = snew(RSAKey);
    duprsakey(priv->rkey, rkey);

    return pageant_add_key_common(pub, priv);
}

static bool pageant_add_ssh2_key(ssh2_userkey *skey)
{
    PageantPublicKey *pub = snew(PageantPublicKey);
    memset(pub, 0, sizeof(PageantPublicKey));
    PageantPrivateKey *priv = snew(PageantPrivateKey);
    memset(priv, 0, sizeof(PageantPrivateKey));

    priv->sort.ssh_version = 2;
    priv->base_pub = makeblob2base(skey->key);
    pub->full_pub = makeblob2full(skey->key);

    if (skey->comment)
        pub->comment = dupstr(skey->comment);

    /* Duplicate the ssh_key to go in priv */
    {
        strbuf *tmp = strbuf_new_nm();
        ssh_key_openssh_blob(skey->key, BinarySink_UPCAST(tmp));
        BinarySource src[1];
        BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(tmp));
        priv->skey = ssh_key_new_priv_openssh(ssh_key_alg(skey->key), src);
        strbuf_free(tmp);
    }

    return pageant_add_key_common(pub, priv);
}

static bool pageant_add_ssh2_key_encrypted(PageantPublicKeySort sort,
                                           const char *comment, ptrlen keyfile)
{
    PageantPublicKey *pub = snew(PageantPublicKey);
    memset(pub, 0, sizeof(PageantPublicKey));
    PageantPrivateKey *priv = snew(PageantPrivateKey);
    memset(priv, 0, sizeof(PageantPrivateKey));

    assert(sort.priv.ssh_version == 2);
    priv->sort.ssh_version = sort.priv.ssh_version;
    priv->base_pub = strbuf_dup(sort.priv.base_pub);
    pub->full_pub = strbuf_dup(sort.full_pub);

    pub->comment = dupstr(comment);

    priv->encrypted_key_file = strbuf_dup_nm(keyfile);
    priv->encrypted_key_comment = dupstr(comment);

    return pageant_add_key_common(pub, priv);
}

static void remove_pubkey_cleanup(PageantPublicKey *pub)
{
    /* Common function called when we've just removed a public key
     * from pubkeytree: we must also check whether that was the last
     * public key sharing a private half, and if so, remove the
     * corresponding private entry too. */

    PageantPublicKeySort pubsearch;
    pubsearch.priv = pub->sort.priv;
    pubsearch.full_pub = PTRLEN_LITERAL("");
    PageantPublicKey *pubfound = findrel234(
        pubkeytree, &pubsearch, NULL, REL234_GE);

    if (pubfound && !privkey_cmpfn(&pub->sort.priv, &pubfound->sort.priv)) {
        /* There's still a public key which has the same sort.priv as
         * the one we've just removed. We're good. */
    } else {
        /* We've just removed the last public key of the family, so
         * delete the private half as well. */
        PageantPrivateKey *priv = del234(privkeytree, &pub->sort.priv);
        assert(priv);
        assert(!privkey_cmpfn(&priv->sort, &pub->sort.priv));
        pk_priv_free_private_material(priv);
        priv->moribund = true;
        if (!priv->decryption_prompt_active)
            pk_priv_free(priv);
    }
}

static PageantPublicKey *del_pubkey_pos(int pos)
{
    PageantPublicKey *deleted = delpos234(pubkeytree, pos);
    remove_pubkey_cleanup(deleted);
    return deleted;
}

static void del_pubkey(PageantPublicKey *to_delete)
{
    PageantPublicKey *deleted = del234(pubkeytree, to_delete);
    remove_pubkey_cleanup(deleted);
}

static void remove_all_keys(int ssh_version)
{
    int start = find_first_pubkey_for_version(ssh_version);
    int end = find_first_pubkey_for_version(ssh_version + 1);
    while (end > start) {
        PageantPublicKey *pub = del_pubkey_pos(--end);
        assert(pub->sort.priv.ssh_version == ssh_version);
        pk_pub_free(pub);
    }
}

/*
 * KiTTY: destination-restricted keys (kitty/kitty_agentrestrict.h). A key
 * with links in the rule store is used only where its rules permit, judged
 * from the session-binds of the connection the request came on. The
 * connection's binds as the check takes them:
 */
static size_t info_binds(PageantClientInfo *info, kar_bind *b)
{
    size_t n = 0;
    for (; info && n < info->nbindings; n++) {
        b[n].hostkey = ptrlen_from_strbuf(info->bindings[n].hostkey);
        b[n].sid = ptrlen_from_strbuf(info->bindings[n].sid);
        b[n].forwarding = info->bindings[n].forwarding;
        b[n].port = info->bindings[n].port;
    }
    return n;
}

/* May this request go ahead for this key? sigdata NULL = listing it or
 * removing it, else the data a SIGN_REQUEST wants signed with keyblob.
 * False with *why (a KAR_WHY_* token) and, when ruletext is given, the
 * key's rules as text (sfree it). A damaged rule file makes every key
 * restricted with no rule: listed on an unbound connection only, never
 * signing. *via (may be NULL): KAR_VIA_* of a permitted signature. */
static bool restrict_allows(PageantClientInfo *info, ptrlen full_pub,
                            const ptrlen *keyblob, const ptrlen *sigdata,
                            const char **why, char **ruletext,
                            unsigned *via)
{
    kar_store *st = kar_store_get();
    kar_bind b[KAGEANT_MAX_BINDINGS];
    kar_rules *r = NULL;
    bool attempted = info && info->bind_attempted;
    size_t nb;
    bool ok;

    *why = NULL;
    if (ruletext)
        *ruletext = NULL;
    if (via)
        *via = 0;
    if (!st->damaged && !st->nlinks)
        return true;                    /* nothing is restricted */
    if (!st->damaged) {
        char *fp = kar_key_fp(full_pub);
        bool restricted = kar_store_restricted(st, fp);
        if (restricted)
            r = kar_store_rules(st, fp);
        sfree(fp);
        if (!restricted)
            return true;
    }
    if (!r)
        r = kar_rules_new();
    nb = kar_usable_binds(info_binds(info, b), info && info->bind_failed);
    if (sigdata && st->damaged) {
        ok = false;
        *why = KAR_WHY_STORE_DAMAGED;
    } else if (sigdata) {
        ok = kar_sign_permitted_ex(r, b, nb, attempted, *keyblob, *sigdata,
                                   why, via);
    } else {
        ok = kar_permitted(r, b, nb, attempted, NULL, why);
    }
    if (!ok && ruletext)
        *ruletext = kar_rules_text(r);
    kar_rules_free(r);
    return ok;
}

/* KiTTY: a key's LIST_EXTENDED_FLAG_* bits, for list-extended (the
 * agent's own window) and key-state-v00@kapper.net (programs) alike */
static uint32_t key_state_flags(PageantPublicKey *pub)
{
    PageantPrivateKey *priv = pub_to_priv(pub);
    uint32_t flags = 0;
    /* KiTTY: a key reserved for another process reads as locked
     * (hknet/KiTTY#66) - only its asker may use it */
    if ((!priv->skey && !priv->protected_skey) ||
        priv_reserved_for_other(priv, pageant_external_pid))
        flags |= LIST_EXTENDED_FLAG_HAS_NO_CLEARTEXT_KEY;
    if (priv->encrypted_key_file)
        flags |= LIST_EXTENDED_FLAG_HAS_ENCRYPTED_KEY_FILE;
    int confirm = priv_confirm(pub);   /* KiTTY: the private key's mode */
    if (confirm)
        flags |= LIST_EXTENDED_FLAG_CONFIRM_ON_USE;   /* KiTTY */
    if (confirm == 2)
        flags |= LIST_EXTENDED_FLAG_CONFIRM_HELLO;    /* KiTTY: mode 2 */
    return flags;
}

static void list_key_emit(BinarySink *bs, PageantPublicKey *pub,
                          int ssh_version, bool extended)
{
    if (ssh_version > 1)
        put_stringpl(bs, pub->sort.full_pub);
    else
        put_datapl(bs, pub->sort.full_pub); /* no header */

    put_stringpl(bs, ptrlen_from_asciz(pub->comment));

    if (extended) {
        assert(ssh_version == 2);  /* extended lists not supported in v1 */

        /*
         * Append to each key entry a string containing extension
         * data. This string begins with a flags word, and may in
         * future contain further data if flag bits are set saying
         * that it does. Hence, it's wrapped in a containing
         * string, so that clients that only partially understand
         * it can still find the parts they do understand.
         */
        strbuf *sb = strbuf_new();

        put_uint32(sb, key_state_flags(pub));

        put_stringsb(bs, sb);
    }
}

/* Does the list for this connection leave the key out? info NULL (the
 * agent's own window) lists every key. The list and the count of
 * withheld-keys-v00@kapper.net both use this. */
static bool list_leaves_out(PageantClientInfo *info, PageantPublicKey *pub,
                            int ssh_version)
{
    const char *why;
    return info && ssh_version == 2 &&
        !restrict_allows(info, pub->sort.full_pub, NULL, NULL, &why, NULL,
                         NULL);
}

/* KiTTY: how many SSH-2 keys the key list of this connection leaves out
 * because of their destination rules */
static unsigned long withheld_count(PageantClientInfo *info)
{
    unsigned long n = 0;
    for (size_t oi = 0; oi < puborder_n; oi++)
        if (puborder[oi]->sort.priv.ssh_version == 2 &&
            list_leaves_out(info, puborder[oi], 2))
            n++;
    return n;
}

/* KiTTY: the known_hosts file found unusable while withheld_count ran
 * (withheld-keys-v01@kapper.net): the first report, passed on to the hook
 * that was set (kageant's record 143). */
static unsigned long withheld_kh_line;
static char *withheld_kh_path;
static void (*withheld_kh_chain)(const char *path, unsigned long line);
static void withheld_kh_seen(const char *path, unsigned long line)
{
    if (!withheld_kh_line) {
        withheld_kh_line = line;
        withheld_kh_path = dupstr(path);
    }
    if (withheld_kh_chain)
        withheld_kh_chain(path, line);
}

/* KiTTY: the group of a listed key on a connection bound for a login
 * (kar_list_group): its rules permit this server by host keys alone, only
 * by a pattern, or it is not restricted. */
static int list_group(PageantClientInfo *info, PageantPublicKey *pub)
{
    kar_store *st = kar_store_get();
    kar_bind b[KAGEANT_MAX_BINDINGS];
    kar_rules *r;
    char *fp;
    int g;

    if (!st->damaged && !st->nlinks)
        return KAR_GROUP_UNRESTRICTED;
    if (st->damaged)
        return KAR_GROUP_NONE;
    fp = kar_key_fp(pub->sort.full_pub);
    r = kar_store_restricted(st, fp) ? kar_store_rules(st, fp) : NULL;
    sfree(fp);
    if (!r)
        return KAR_GROUP_UNRESTRICTED;
    g = kar_list_group(r, b, info_binds(info, b));
    kar_rules_free(r);
    return g;
}

/* info non-NULL: the list an external client gets, without the
 * restricted keys this connection may not use (as OpenSSH:
 * a server never learns of a key that may not go to it). On a connection
 * bound for a login the keys come in three groups, each in the offer
 * order: restricted to this server by its host keys, restricted to it by
 * a pattern only, not restricted. */
static unsigned long list_keys_for(BinarySink *bs, int ssh_version,
                                   bool extended, PageantClientInfo *info)
{
    PageantPublicKey *pub;
    strbuf *entries = strbuf_new();
    unsigned long n = 0;
    bool grouped = info && ssh_version == 2 && info->nbindings &&
        !info->bindings[info->nbindings - 1].forwarding;
    int *group = NULL;
    size_t *order = NULL;

    if (grouped && puborder_n) {
        group = snewn(puborder_n, int);
        order = snewn(puborder_n, size_t);
        for (size_t oi = 0; oi < puborder_n; oi++) {
            pub = puborder[oi];
            group[oi] = (pub->sort.priv.ssh_version != ssh_version ||
                         list_leaves_out(info, pub, ssh_version)) ?
                KAR_GROUP_NONE : list_group(info, pub);
        }
        kar_list_order(group, puborder_n, order);
    }

    /*
     * KiTTY: emit keys in the user-defined OFFER order (puborder), filtered to
     * this SSH version. puborder holds every key in pubkeytree (kept in sync
     * at add/remove), so this is complete. (Upstream walked pubkeytree in
     * content-sorted order via index234.) The count goes first on the wire,
     * so the entries are built before it.
     */
    for (size_t oi = 0; oi < puborder_n; oi++) {
        if (group) {
            if (group[order[oi]] == KAR_GROUP_NONE)
                continue;
            pub = puborder[order[oi]];
        } else {
            pub = puborder[oi];
            if (pub->sort.priv.ssh_version != ssh_version)
                continue;
            if (list_leaves_out(info, pub, ssh_version))
                continue;
        }
        list_key_emit(BinarySink_UPCAST(entries), pub, ssh_version,
                      extended);
        n++;
    }
    sfree(group);
    sfree(order);
    put_uint32(bs, n);
    put_datapl(bs, ptrlen_from_strbuf(entries));
    strbuf_free(entries);
    return n;
}

static void list_keys(BinarySink *bs, int ssh_version, bool extended)
{
    list_keys_for(bs, ssh_version, extended, NULL);
}

/*
 * KiTTY: move the key whose public blob is `pubblob` one slot earlier (dir<0)
 * or later (dir>0) in the offer order, swapping with the nearest neighbour of
 * the same SSH version. Returns true if a swap happened. Only puborder changes;
 * the signing-lookup tree is untouched, so it is safe even mid-connection.
 */
bool pageant_reorder_key(ptrlen pubblob, int dir)
{
    int idx = -1;
    for (size_t i = 0; i < puborder_n; i++)
        if (ptrlen_eq_ptrlen(puborder[i]->sort.full_pub, pubblob)) {
            idx = (int)i; break;
        }
    if (idx < 0 || dir == 0)
        return false;
    int ver = puborder[idx]->sort.priv.ssh_version;
    int step = dir < 0 ? -1 : 1;
    int j = idx + step;
    while (j >= 0 && j < (int)puborder_n &&
           puborder[j]->sort.priv.ssh_version != ver)
        j += step;
    if (j < 0 || j >= (int)puborder_n)
        return false;
    PageantPublicKey *t = puborder[idx];
    puborder[idx] = puborder[j];
    puborder[j] = t;
    return true;
}

/*
 * KiTTY: the key list shows one row per private key - the plain key and
 * each certificate of it are separate identities here. Move every identity
 * of pubblob's private key past all identities of the nearest private key
 * of the same SSH version before it (dir<0) or after it (dir>0). The
 * identities of one private key end up next to each other, in their order.
 * Returns true if anything moved.
 */
bool pageant_reorder_priv(ptrlen pubblob, int dir)
{
    PageantPublicKey *me = NULL;
    PageantPrivateKey **groups, *mine, *t;
    PageantPublicKey **out;
    size_t ng = 0, gi = 0, o = 0;
    int j;
    for (size_t i = 0; i < puborder_n && !me; i++)
        if (ptrlen_eq_ptrlen(puborder[i]->sort.full_pub, pubblob))
            me = puborder[i];
    if (!me || dir == 0)
        return false;
    mine = pub_to_priv(me);
    /* the private keys in the order of their first identity */
    groups = snewn(puborder_n, PageantPrivateKey *);
    for (size_t i = 0; i < puborder_n; i++) {
        PageantPrivateKey *p = pub_to_priv(puborder[i]);
        size_t g;
        for (g = 0; g < ng && groups[g] != p; g++);
        if (g == ng)
            groups[ng++] = p;
        if (p == mine)
            gi = g;
    }
    j = (int)gi + (dir < 0 ? -1 : 1);
    while (j >= 0 && j < (int)ng &&
           groups[j]->sort.ssh_version != mine->sort.ssh_version)
        j += dir < 0 ? -1 : 1;
    if (j < 0 || j >= (int)ng) {
        sfree(groups);
        return false;
    }
    t = groups[gi];
    groups[gi] = groups[j];
    groups[j] = t;
    out = snewn(puborder_n, PageantPublicKey *);
    for (size_t g = 0; g < ng; g++)
        for (size_t i = 0; i < puborder_n; i++)
            if (pub_to_priv(puborder[i]) == groups[g])
                out[o++] = puborder[i];
    memcpy(puborder, out, puborder_n * sizeof(*puborder));
    sfree(out);
    sfree(groups);
    return true;
}

/*
 * KiTTY: return the SHA256 fingerprints of all keys in current offer order
 * (caller frees each string and the array). Used to persist the order.
 */
char **pageant_get_order_fps(int *n)
{
    char **out = snewn(puborder_n ? puborder_n : 1, char *);
    int c = 0;
    for (size_t i = 0; i < puborder_n; i++)
        out[c++] = ssh2_fingerprint_blob(puborder[i]->sort.full_pub,
                                         SSH_FPTYPE_SHA256);
    *n = c;
    return out;
}

/*
 * KiTTY: reorder puborder to match a saved list of SHA256 fingerprints (stable;
 * keys not present in the saved list keep their relative order, at the end).
 */
void pageant_apply_key_order(char **fps, int nfps)
{
    if (puborder_n < 2)
        return;
    int *rank = snewn(puborder_n, int);
    for (size_t i = 0; i < puborder_n; i++) {
        char *fp = ssh2_fingerprint_blob(puborder[i]->sort.full_pub,
                                         SSH_FPTYPE_SHA256);
        int r = nfps;
        for (int k = 0; k < nfps; k++)
            if (!strcmp(fp, fps[k])) { r = k; break; }
        sfree(fp);
        rank[i] = r;
    }
    for (size_t i = 1; i < puborder_n; i++) {   /* stable insertion sort by rank */
        PageantPublicKey *kv = puborder[i];
        int kr = rank[i];
        size_t j = i;
        while (j > 0 && rank[j - 1] > kr) {
            puborder[j] = puborder[j - 1];
            rank[j] = rank[j - 1];
            j--;
        }
        puborder[j] = kv;
        rank[j] = kr;
    }
    sfree(rank);
}

void pageant_make_keylist1(BinarySink *bs) { list_keys(bs, 1, false); }
void pageant_make_keylist2(BinarySink *bs) { list_keys(bs, 2, false); }
void pageant_make_keylist_extended(BinarySink *bs) { list_keys(bs, 2, true); }

void pageant_register_client(PageantClient *pc)
{
    pc->info = snew(PageantClientInfo);
    pc->info->pc = pc;
    pc->info->head.prev = pc->info->head.next = &pc->info->head;
    pc->info->nbindings = 0;
    pc->info->bind_attempted = false;
    pc->info->bind_failed = false;
    pc->info->in_process = false;
    pc->info->nokey_noticed = false;
}

void pageant_unregister_client(PageantClient *pc)
{
    PageantClientInfo *info = pc->info;
    assert(info);
    assert(info->pc == pc);

    while (pc->info->head.next != &pc->info->head) {
        PageantAsyncOp *pao = container_of(pc->info->head.next,
                                           PageantAsyncOp, cr);
        pageant_async_op_unlink_and_free(pao);
    }

    /* KiTTY: the connection's session-binds end with it */
    for (size_t i = 0; i < info->nbindings; i++) {
        strbuf_free(info->bindings[i].hostkey);
        strbuf_free(info->bindings[i].sid);
        strbuf_free(info->bindings[i].sig);
        sfree(info->bindings[i].host);
    }
    sfree(pc->info);
}

/* KiTTY: a connection's session-binds as the hooks take them; NULL when
 * it sent none. */
static const struct kageant_dest *info_dest(PageantClientInfo *info,
                                            struct kageant_dest *d)
{
    if (!info || !info->nbindings)
        return NULL;
    d->n = info->nbindings;
    for (size_t i = 0; i < info->nbindings; i++) {
        d->hostkey[i] = ptrlen_from_strbuf(info->bindings[i].hostkey);
        d->forwarding[i] = info->bindings[i].forwarding;
        d->host[i] = info->bindings[i].host;
    }
    d->via_known_hosts = false;
    return d;
}

static PRINTF_LIKE(5, 6) void failure(
    PageantClient *pc, PageantClientRequestId *reqid, strbuf *sb,
    unsigned char type, const char *fmt, ...)
{
    strbuf_clear(sb);
    put_byte(sb, type);
    if (!pc->suppress_logging || kageant_refused_hook) {
        va_list ap;
        va_start(ap, fmt);
        char *msg = dupvprintf(fmt, ap);
        va_end(ap);
        if (kageant_refused_hook) {     /* KiTTY: the audit log */
            struct kageant_dest d;
            kageant_refused_hook(msg, pageant_external_pid,
                                 info_dest(pc->info, &d));
        }
        if (!pc->suppress_logging)
            pageant_client_log(pc, reqid, "reply: %s (%s)",
                               failure_type_name(type), msg);
        sfree(msg);
    }
}

/* KiTTY: a request refused because of a key's destination rules - the
 * failure reply and its own record (event 104, kageant_restricted_hook),
 * not the generic refusal's. */
void (*kageant_restricted_hook)(const char *fp, const char *comment,
                                const char *result, const char *reason,
                                unsigned long pid,
                                const struct kageant_dest *dest,
                                const char *rule) = NULL;
void (*kageant_rules_changed_hook)(void) = NULL;
char *(*kageant_req_path_hook)(unsigned long pid) = NULL;

static void restricted_refusal(PageantClient *pc,
                               PageantClientRequestId *reqid, strbuf *sb,
                               unsigned char type, const char *fp,
                               const char *comment, const char *result,
                               const char *why, const char *rule)
{
    strbuf_clear(sb);
    put_byte(sb, type);
    pageant_client_log(pc, reqid, "reply: %s (%s: the key's "
                       "destination rules, %s)", failure_type_name(type),
                       result, why);
    if (kageant_restricted_hook) {
        struct kageant_dest d;
        kageant_restricted_hook(fp, comment, result, why,
                                pageant_external_pid,
                                info_dest(pc->info, &d), rule);
    }
}

static void signop_link_to_key(PageantSignOp *so)
{
    assert(!so->pkr.prev);
    assert(!so->pkr.next);

    so->pkr.prev = so->priv->blocked_requests.prev;
    so->pkr.next = &so->priv->blocked_requests;
    so->pkr.prev->next = &so->pkr;
    so->pkr.next->prev = &so->pkr;
}

static void signop_link_to_pending_gui_request(PageantSignOp *so)
{
    assert(!so->pkr.prev);
    assert(!so->pkr.next);

    so->pkr.prev = requests_blocked_on_gui.prev;
    so->pkr.next = &requests_blocked_on_gui;
    so->pkr.prev->next = &so->pkr;
    so->pkr.next->prev = &so->pkr;
}

static void signop_unlink(PageantSignOp *so)
{
    if (so->pkr.next) {
        assert(so->pkr.prev);
        so->pkr.next->prev = so->pkr.prev;
        so->pkr.prev->next = so->pkr.next;
        so->pkr.prev = so->pkr.next = NULL;
    } else {
        assert(!so->pkr.prev);
    }
}

/* KiTTY: the session-binds the request came with, as the hooks take
 * them; NULL when there were none. */
static const struct kageant_dest *signop_dest(PageantSignOp *so,
                                              struct kageant_dest *d)
{
    if (!so->nbind)
        return NULL;
    d->n = so->nbind;
    for (size_t i = 0; i < so->nbind; i++) {
        d->hostkey[i] = ptrlen_from_strbuf(so->bind_hostkey[i]);
        d->forwarding[i] = so->bind_fwd[i];
        d->host[i] = so->bind_host[i];
    }
    d->via_known_hosts = so->via_kh;
    return d;
}

static void signop_free(PageantAsyncOp *pao)
{
    PageantSignOp *so = container_of(pao, PageantSignOp, pao);
    signop_unlink(so);
    for (size_t i = 0; i < so->nbind; i++) {
        strbuf_free(so->bind_hostkey[i]);
        sfree(so->bind_host[i]);
    }
    strbuf_free(so->data_to_sign);
    sfree(so->keyfp);
    if (so->pubblob) strbuf_free(so->pubblob);
    sfree(so->comment);
    sfree(so);
}

static bool request_passphrase(PageantClient *pc, PageantPrivateKey *priv)
{
    if (!priv->decryption_prompt_active) {
        assert(!gui_request_in_progress);

        bool created_dlg = pageant_client_ask_passphrase(
            pc, &priv->dlgid, priv->encrypted_key_comment);

        if (!created_dlg)
            return false;

        gui_request_in_progress = true;
        priv->decryption_prompt_active = true;
    }

    return true;
}

/* KiTTY key-usage confirmation hook (Patrick Cernko's patch). Default NULL
 * means "no confirmation", so other binaries that link this agent core are
 * unaffected; the Windows Pageant GUI installs it at startup. The hook is
 * passed the key comment and returns 0 to REFUSE signing, nonzero to allow. */
int (*kageant_confirm_hook)(const char *comment, int key_confirm,
                           const char *fp,
                           const struct kageant_dest *dest,
                           const struct kageant_holder *holder) = NULL;

/* KiTTY: every refused request, for the audit log (pageant.h). */
void (*kageant_refused_hook)(const char *reason, unsigned long pid,
                             const struct kageant_dest *dest) = NULL;
/* KiTTY: a session-bind recorded (pageant.h). */
void (*kageant_bind_hook)(ptrlen hostkey, bool forwarding,
                          unsigned long pid) = NULL;
/* KiTTY: is a new connection served? (pageant.h) */
bool (*kageant_accept_hook)(unsigned long pid, const void *listener) = NULL;

/* KiTTY: which key is a deferred-decryption prompt about? The frontend gets
 * only the dialog id and a comment; Hello-protected keys need the public
 * blob to find the file (and its .hello sidecar) the key was loaded from. */
ptrlen pageant_dlgid_pubblob(PageantClientDialogId *dlgid)
{
    PageantPrivateKey *priv = container_of(dlgid, PageantPrivateKey, dlgid);
    return ptrlen_from_strbuf(priv->base_pub);
}

/* KiTTY: the outcome of a signing request, for the GUI agent's key list -
 * allowed nonzero when the key signed, zero when the user or a policy refused.
 * Identified by the public blob because that is what a row is keyed on; a
 * comment is not unique and is often empty. NULL everywhere but the GUI. */
/* KiTTY: a key just signed - the idle re-encrypt timer's "last use". */
void (*kageant_keysigned_hook)(ptrlen pubblob) = NULL;
/* KiTTY: does this key re-encrypt right after each use? Then an unlock with
 * no request left waiting is reserved for the asker (hknet/KiTTY#66). NULL
 * (no reservation) everywhere but kageant. */
bool (*kageant_unlock_reserve_hook)(ptrlen pubblob) = NULL;

/* KiTTY: the reservation (see PageantPrivateKey): true when it is live and
 * pid is NOT the process it is for. An expired one is cleared here. */
static bool priv_reserved_for_other(PageantPrivateKey *priv, unsigned long pid)
{
    if (!priv->reserved_pid)
        return false;
    if ((unsigned long)(GETTICKCOUNT() - priv->reserved_at) >=
        KAGEANT_UNLOCK_RESERVE_MS) {
        priv->reserved_pid = 0;
        return false;
    }
    return pid != priv->reserved_pid;
}
void (*kageant_keyuse_hook)(const char *fingerprint, const char *comment,
                            int allowed, unsigned long req_pid,
                            const struct kageant_dest *dest,
                            const struct kageant_holder *holder) = NULL;

/* KiTTY: does this comment carry the per-key confirmation convention?
 * Consulted once at ADD time, turning the convention into a real, sticky
 * per-key flag. NULL outside the GUI agent. */
int (*kageant_comment_confirm_hook)(const char *comment) = NULL;

/* KiTTY: turn the comment convention into the real per-key flag. The
 * ADD_IDENTITY handler does this inline (it has the ssh-add -c constraint to
 * apply as well); every other add path calls this, so that a key added over
 * EXT_ADD_PPK honours the convention too. The flag lives on the PUBLIC entry,
 * so it survives a later on-demand decryption of a deferred key. */
static void kageant_arm_comment_confirm(ptrlen full_pub)
{
    PageantPublicKey *cpub = findpubkey2(full_pub);
    /* The comment seeds mode 1 (click) only, and never LOWERS a mode the
     * user raised to Hello in Key details. */
    if (cpub && cpub->comment && kageant_comment_confirm_hook &&
        kageant_comment_confirm_hook(cpub->comment) && priv_confirm(cpub) < 1)
        priv_set_confirm(cpub, 1);
}

/* KiTTY: external-transport mutation notices - see pageant.h. */
void (*kageant_mutation_notice_hook)(int op, const char *comment,
                                     const char *fp) = NULL;
int (*kageant_ipc_blocked_hook)(int op, const char *fp) = NULL;
int (*kageant_fwd_blocked_hook)(int op, const char *fp) = NULL;
void (*kageant_before_remove_all_hook)(void) = NULL;
int (*kageant_rules_remove_hook)(const char *fp, const char *comment,
                                 const char *rules, unsigned long pid) = NULL;

/* KiTTY: is a connection bound for agent forwarding (any binding)? The
 * rule extensions answer only a program of this computer. */
static bool conn_bound_forwarding(PageantClient *pc)
{
    PageantClientInfo *info = pc ? pc->info : NULL;
    if (!info)
        return false;
    for (size_t i = 0; i < info->nbindings; i++)
        if (info->bindings[i].forwarding)
            return true;
    return false;
}

/* KiTTY: does the rule store's fingerprint fp ("<type> <bits> SHA256:...")
 * end in want ("SHA256:...")? */
static bool fp_has_hash(const char *fp, ptrlen want)
{
    size_t n = strlen(fp);
    if (!want.len || n < want.len)
        return false;
    if (memcmp(fp + n - want.len, want.ptr, want.len))
        return false;
    return n == want.len || fp[n - want.len - 1] == ' ';
}
void (*kageant_decrypt_audit_hook)(const char *fp, const char *comment,
                                   const char *result,
                                   unsigned long pid) = NULL;

/* KiTTY: event 152 for the prompt of this key's first use */
static void kitty_decrypt_record(PageantPrivateKey *priv, const char *result)
{
    char *fp, *comment;
    if (!kageant_decrypt_audit_hook || !priv->base_pub)
        return;
    fp = ssh2_fingerprint_blob(ptrlen_from_strbuf(priv->base_pub),
                               SSH_FPTYPE_SHA256);
    comment = pageant_key_comment_by_blob(ptrlen_from_strbuf(priv->base_pub));
    kageant_decrypt_audit_hook(fp, comment, result, priv->prompt_pid);
    sfree(fp);
    sfree(comment);
}

/* KiTTY: an SSH-1 key's fingerprint as the agent's records carry it - its
 * bits and MD5 hash, without the comment rsa_ssh1_fingerprint appends (the
 * comment is a field of its own). */
static char *kitty_rsa1_record_fp(RSAKey *key)
{
    char *comment = key->comment, *fp;
    key->comment = NULL;
    fp = rsa_ssh1_fingerprint(key);
    key->comment = comment;
    return fp;
}
bool pageant_external_request = false;
unsigned long pageant_external_pid = 0;
bool pageant_external_wmcd = false;
bool (*kageant_requester_is_self_hook)(unsigned long pid) = NULL;

/* KiTTY: is this external mutation refused by the access-control settings?
 * Only external requests are gated - the agent's own UI does not set
 * pageant_external_request. fp names the key for the record, NULL when
 * the request names none or it is not decoded yet. */
static bool kageant_mutation_blocked(int op, const char *fp)
{
    return pageant_external_request && kageant_ipc_blocked_hook &&
        kageant_ipc_blocked_hook(op, fp);
}

/* KiTTY: is this key change or lock refused because the connection is
 * bound for agent forwarding (any of its session-binds with is_forwarding
 * set) and kageant refuses such changes? The program behind a forwarded
 * agent sits on a remote server: it may list and sign, not change the key
 * set or lock the agent. The hook writes the record. */
static bool kageant_fwd_change_refused(PageantClient *pc, int op,
                                       const char *fp)
{
    PageantClientInfo *info = pc ? pc->info : NULL;
    bool fwd = false;
    if (!pageant_external_request || !info || !kageant_fwd_blocked_hook)
        return false;
    for (size_t i = 0; i < info->nbindings; i++)
        if (info->bindings[i].forwarding)
            fwd = true;
    return fwd && kageant_fwd_blocked_hook(op, fp);
}
#define KAGEANT_FWD_REFUSED_TEXT \
    "forwarded: key changes over a forwarded agent are refused by kageant policy"

/*
 * KiTTY: the agent lock - see pageant.h for the three flags and who clears
 * which. A gate, not cryptography: the keys stay in memory as they are, the
 * agent only refuses to offer or use them. The PROGRAM lock's passphrase is
 * kept as a salted SHA-256 in protected memory, never itself.
 */
int (*kageant_ipc_lock_allowed_hook)(void) = NULL;
void (*kageant_lock_event_hook)(int op, int result) = NULL;
void (*kageant_lock_changed_hook)(void) = NULL;
static int pageant_lock_state = 0;
static unsigned char pageant_lock_salt[16];
static unsigned char pageant_lock_hash[32];   /* CryptProtectMemory'd when it can be */
static bool pageant_lock_hash_protected = false;

/* Guessing the PROGRAM lock's passphrase (RFC 9987 section 10: an agent
 * SHOULD take countermeasures). After the n-th wrong passphrase an unlock is
 * refused unchecked for n x 100 ms, at most 10 s - OpenSSH's delay, without
 * blocking the agent's one thread. The tenth wrong passphrase shuts unlocking
 * over IPC: every UNLOCK is refused, the right one too, until the tray's
 * Unlock agent (or a restart) - the RFC's lockout; the keys stay. A right
 * passphrase before that starts the count again. */
#define PAGEANT_UNLOCK_STEP_MS   100
#define PAGEANT_UNLOCK_MAX_MS    10000
#define PAGEANT_UNLOCK_MAX_FAILS 10
static unsigned pageant_unlock_fails = 0;
static unsigned long pageant_unlock_retry_at = 0;
static bool pageant_unlock_shut = false;

static void pageant_lock_hash_of(ptrlen pass, unsigned char out[32])
{
    ssh_hash *h = ssh_hash_new(&ssh_sha256);
    put_data(h, pageant_lock_salt, sizeof(pageant_lock_salt));
    put_datapl(h, pass);
    ssh_hash_final(h, out);
}

int pageant_lock_flags(void)
{
    return pageant_lock_state;
}

void pageant_lock_set(int flag, bool on)
{
    int before = pageant_lock_state;
    if (flag == PAGEANT_LOCK_PROGRAM && on)
        return;                  /* only SSH_AGENTC_LOCK, with its passphrase */
    if (on)
        pageant_lock_state |= flag;
    else
        pageant_lock_state &= ~flag;
    if (flag == PAGEANT_LOCK_PROGRAM && !on) {
        smemclr(pageant_lock_hash, sizeof(pageant_lock_hash));
        smemclr(pageant_lock_salt, sizeof(pageant_lock_salt));
        pageant_lock_hash_protected = false;
        pageant_unlock_fails = 0;
        pageant_unlock_shut = false;
    }
    if (before != pageant_lock_state && kageant_lock_changed_hook)
        kageant_lock_changed_hook();
}

/* SSH_AGENTC_LOCK / SSH_AGENTC_UNLOCK: answer in sb, tell the frontend. */
static void pageant_lock_request(PageantClient *pc, PageantClientRequestId *reqid,
                                 strbuf *sb, bool unlock, BinarySource *msg)
{
    ptrlen pass = get_string(msg);
    unsigned char h[32];
    int result;

    pageant_client_log(pc, reqid, unlock ? "request: SSH_AGENTC_UNLOCK"
                                         : "request: SSH_AGENTC_LOCK");
    if (get_err(msg)) {
        failure(pc, reqid, sb, SSH_AGENT_FAILURE, "unable to decode request");
        return;
    }
    if (pageant_external_request &&
        !(kageant_ipc_lock_allowed_hook && kageant_ipc_lock_allowed_hook())) {
        result = 2;              /* the setting is off - the default */
    } else if (!unlock) {
        if (pageant_lock_state & PAGEANT_LOCK_PROGRAM) {
            result = 1;          /* already locked by a program */
        } else {
            if (kageant_random_hook)
                random_read(pageant_lock_salt, sizeof(pageant_lock_salt));
            else
                memset(pageant_lock_salt, 0, sizeof(pageant_lock_salt));
            pageant_lock_hash_of(pass, pageant_lock_hash);
            pageant_lock_hash_protected =
                pageant_protect_memory(pageant_lock_hash, sizeof(pageant_lock_hash));
            pageant_lock_state |= PAGEANT_LOCK_PROGRAM;
            pageant_unlock_fails = 0;
            if (kageant_lock_changed_hook)
                kageant_lock_changed_hook();
            result = 0;
        }
    } else {
        if (!(pageant_lock_state & PAGEANT_LOCK_PROGRAM)) {
            result = 1;          /* nothing a program locked */
        } else if (pageant_unlock_shut) {
            result = 5;          /* ten wrong: only the tray unlocks now */
        } else if (pageant_unlock_fails &&
                   (long)(GETTICKCOUNT() - pageant_unlock_retry_at) < 0) {
            result = 3;          /* still waiting after a wrong passphrase */
        } else {
            unsigned char stored[32];
            memcpy(stored, pageant_lock_hash, sizeof(stored));
            if (pageant_lock_hash_protected)
                pageant_unprotect_memory(stored, sizeof(stored));
            pageant_lock_hash_of(pass, h);
            result = smemeq(stored, h, sizeof(stored)) ? 0 : 1;
            smemclr(stored, sizeof(stored));
            if (result == 0) {
                pageant_lock_set(PAGEANT_LOCK_PROGRAM, false);
            } else if (++pageant_unlock_fails >= PAGEANT_UNLOCK_MAX_FAILS) {
                pageant_unlock_shut = true;
                result = 4;
            } else {
                unsigned long wait = PAGEANT_UNLOCK_STEP_MS * pageant_unlock_fails;
                if (wait > PAGEANT_UNLOCK_MAX_MS)
                    wait = PAGEANT_UNLOCK_MAX_MS;
                pageant_unlock_retry_at = GETTICKCOUNT() + wait;
            }
        }
    }
    smemclr(h, sizeof(h));

    if (result == 0) {
        put_byte(sb, SSH_AGENT_SUCCESS);
        pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS");
    } else {
        failure(pc, reqid, sb, SSH_AGENT_FAILURE,
                result == 2 ? "client programs may not lock the agent" :
                result == 3 ? "wrong passphrase before: not checked yet" :
                result == 4 ? "wrong passphrase ten times: unlock only from the tray now" :
                result == 5 ? "unlock over IPC shut after ten wrong passphrases" :
                unlock ? "agent not locked by a program, or wrong passphrase" :
                         "agent already locked");
    }
    if (kageant_lock_event_hook)
        kageant_lock_event_hook(unlock ? 1 : 0, result);
}
/* KiTTY: optional "a key was just used" notification hook, set by kageant to show
 * a tray balloon. Fired after a successful signature. NULL outside the GUI agent. */
void (*kageant_notify_hook)(const char *comment,
                            const char *fingerprint,
                            const struct kageant_holder *holder) = NULL;

/*
 * KiTTY: a client just asked which keys we have.
 *
 * kageant uses it to speak up when a key is being held back - the moment the
 * absence actually costs someone something, rather than back when the stick was
 * plugged in and the balloon was missed. It is the ONLY usable trigger: a key
 * that is refused never appears in this list, so no client ever asks to sign
 * with it and there is no sign-time event to hang this on.
 *
 * Fired for EXTERNAL requests only, and rate-limiting is the hook's own problem
 * - every SSH connection asks this, as do scp, git and any scripted plink.
 */
void (*kageant_identities_asked_hook)(unsigned long pid) = NULL;

/*
 * KiTTY: SSH agent per-key constraints (`ssh-add -t` lifetime / `-c` confirm).
 * Stock PuTTY 0.84 reads NONE of these - it accepts the add and silently drops
 * the constraint, so a client is told it got confirm-on-use or a lifetime and
 * did not. We now parse them. A lifetime is honoured through this hook (the
 * frontend arms a timer that removes the key when it expires); constraints we
 * do not yet implement are REFUSED, never silently ignored.
 */
#define SSH_AGENT_CONSTRAIN_LIFETIME   1
#define SSH_AGENT_CONSTRAIN_CONFIRM    2
#define SSH_AGENT_CONSTRAIN_EXTENSION  255
void (*kageant_key_lifetime_hook)(ptrlen pubblob, unsigned seconds) = NULL;

static void signop_coroutine(PageantAsyncOp *pao)
{
    PageantSignOp *so = container_of(pao, PageantSignOp, pao);
    strbuf *response;
    ssh_key *temp_skey = NULL;

    crBegin(so->crLine);

    /* KiTTY (hknet/KiTTY#66): an unlock reserved for another process is not
     * this one's to use; the asker's own one signature uses it up */
    if (priv_reserved_for_other(so->priv, so->req_pid)) {
        response = strbuf_new();
        failure(so->pao.info->pc, so->pao.reqid, response, so->failure_type,
                "key is reserved for the program whose request unlocked it");
        goto respond;
    }
    so->priv->reserved_pid = 0;

    while (!so->priv->skey && !so->priv->protected_skey &&
           gui_request_in_progress) {
        signop_link_to_pending_gui_request(so);
        crReturnV;
        signop_unlink(so);
    }

    if (!so->priv->skey && !so->priv->protected_skey) {
        assert(so->priv->encrypted_key_file);

        /* KiTTY: which process requested it, in case the unlock outlives the request */
        so->priv->prompt_pid = so->req_pid;
        so->priv->prompt_reserve = kageant_unlock_reserve_hook &&
            kageant_unlock_reserve_hook(ptrlen_from_strbuf(so->pubblob));
        if (!request_passphrase(so->pao.info->pc, so->priv)) {
            response = strbuf_new();
            failure(so->pao.info->pc, so->pao.reqid, response,
                    so->failure_type, "on-demand decryption could not "
                    "prompt for a passphrase");
            goto respond;
        }

        signop_link_to_key(so);
        crReturnV;
        signop_unlink(so);
    }

    /* KiTTY: the cleartext can be gone again by now - re-encrypted while
     * this request waited - and signing with nothing is a crash, not a
     * refusal. Say so instead. */
    if (!so->priv->skey && !so->priv->protected_skey) {
        response = strbuf_new();
        failure(so->pao.info->pc, so->pao.reqid, response,
                so->failure_type, "key was re-encrypted before it could sign");
        goto respond;
    }

    ssh_key *sign_key = so->priv->skey;
    if (!sign_key && so->priv->protected_skey) {
        temp_skey = kitty_protkey_to_temp_key(so->priv->protected_skey);
        sign_key = temp_skey;
        if (!sign_key) {
            response = strbuf_new();
            failure(so->pao.info->pc, so->pao.reqid, response,
                    so->failure_type, "protected key could not be unlocked");
            goto respond;
        }
    }

    uint32_t supported_flags = ssh_key_supported_flags(sign_key);
    if (so->flags & ~supported_flags) {
        /*
         * We MUST reject any message containing flags we don't
         * understand.
         */
        response = strbuf_new();
        failure(so->pao.info->pc, so->pao.reqid, response, so->failure_type,
                "unsupported flag bits 0x%08"PRIx32,
                so->flags & ~supported_flags);
        goto respond;
    }

    char *invalid = ssh_key_invalid(sign_key, so->flags);
    if (invalid) {
        response = strbuf_new();
        failure(so->pao.info->pc, so->pao.reqid, response, so->failure_type,
                "key invalid: %s", invalid);
        sfree(invalid);
        goto respond;
    }

    /* KiTTY key-usage confirmation: a key whose comment requests it must be
     * confirmed by the user before each use (Cernko patch). The hook is NULL
     * except in the Pageant GUI, and returns nonzero unless confirmation is
     * required and the user refused. A security key requires its own touch
     * (and PIN): that is the confirmation, no box before it. */
    if (kageant_confirm_hook &&
        !ssh_keyalg_is_sk_based(ssh_key_alg(sign_key))) {
        /*
         * The confirm box is modal and pumps the message loop, so another
         * agent request - including one that deletes this key - can be served
         * while it is up. This request is NOT on the key's blocked_requests
         * list at this point (it was unlinked after the decryption wait), so
         * fail_requests_for_key() will not cancel it, and sign_key may point
         * straight into the tree: a protected key is signed from our own
         * temp_skey copy, but a legacy cleartext one is priv->skey itself,
         * which that delete frees. Remember the key's identity now so we can
         * prove it survived the prompt.
         */
        PageantPrivateKeySort idsort;
        strbuf *idblob = strbuf_dup(ptrlen_from_strbuf(so->priv->base_pub));
        idsort.ssh_version = so->priv->sort.ssh_version;
        idsort.base_pub = ptrlen_from_strbuf(idblob);

        struct kageant_dest cd;
        bool allowed = kageant_confirm_hook(so->comment, so->confirm,
                                            so->keyfp, signop_dest(so, &cd),
                                            NULL);

        /* Pointer comparison ONLY: so->priv may be dangling by now and must
         * not be dereferenced. */
        PageantPrivateKey *still = find234(privkeytree, &idsort, NULL);
        strbuf_free(idblob);

        if (!allowed) {
            response = strbuf_new();
            failure(so->pao.info->pc, so->pao.reqid, response,
                    so->failure_type, "key usage not confirmed by user");
            goto respond;
        }
        if (still != so->priv) {
            response = strbuf_new();
            failure(so->pao.info->pc, so->pao.reqid, response,
                    so->failure_type,
                    "key deleted while confirmation was pending");
            goto respond;
        }
        /* The key survived, but its cleartext may not have (an idle
         * re-encrypt while the box was up): a legacy cleartext key's
         * sign_key was priv->skey itself and is dangling then. Look again. */
        if (!temp_skey) {
            if (!so->priv->skey) {
                response = strbuf_new();
                failure(so->pao.info->pc, so->pao.reqid, response,
                        so->failure_type,
                        "key re-encrypted while confirmation was pending");
                goto respond;
            }
            sign_key = so->priv->skey;
        }
    }

    strbuf *signature = strbuf_new();
    ssh_key_sign(sign_key, ptrlen_from_strbuf(so->data_to_sign),
                 so->flags, BinarySink_UPCAST(signature));

    /* KiTTY: a security key signs on the device, which can be absent, be
     * refused a touch, or time out - an empty signature then, and the
     * reason from the key code. Every other key always signs. */
    if (!signature->len) {
        strbuf_free(signature);
        response = strbuf_new();
        failure(so->pao.info->pc, so->pao.reqid, response, so->failure_type,
                "security key: %s", sk_sign_error());
        goto respond;
    }

    /* KiTTY: a key was just used to authenticate -- let the GUI agent nudge. */
    so->signed_ok = true;
    if (kageant_keysigned_hook && so->pubblob)
        kageant_keysigned_hook(ptrlen_from_strbuf(so->pubblob));
    if (kageant_notify_hook)
        kageant_notify_hook(so->comment, so->keyfp, NULL);

    response = strbuf_new();
    put_byte(response, SSH2_AGENT_SIGN_RESPONSE);
    put_stringsb(response, signature);

  respond:
    /* KiTTY: tell the GUI what happened to this key, whichever way we got
     * here - every failure path lands on this label, and a refusal the user
     * can see is the whole point of the key list's tint. */
    if (kageant_keyuse_hook && so->keyfp) {
        struct kageant_dest ud;
        kageant_keyuse_hook(so->keyfp, so->comment, so->signed_ok,
                            so->req_pid, signop_dest(so, &ud), NULL);
    }
    if (temp_skey)
        ssh_key_free(temp_skey);
    pageant_client_got_response(so->pao.info->pc, so->pao.reqid,
                                ptrlen_from_strbuf(response));
    strbuf_free(response);

    pageant_async_op_unlink_and_free(&so->pao);
    crFinishFreedV;
}

static const PageantAsyncOpVtable signop_vtable = {
    .coroutine = signop_coroutine,
    .free = signop_free,
};

static void fail_requests_for_key(PageantPrivateKey *priv, const char *reason)
{
    while (priv->blocked_requests.next != &priv->blocked_requests) {
        PageantSignOp *so = container_of(priv->blocked_requests.next,
                                         PageantSignOp, pkr);
        signop_unlink(so);
        strbuf *sb = strbuf_new();
        failure(so->pao.info->pc, so->pao.reqid, sb, so->failure_type,
                "%s", reason);
        pageant_client_got_response(so->pao.info->pc, so->pao.reqid,
                                    ptrlen_from_strbuf(sb));
        strbuf_free(sb);
        pageant_async_op_unlink_and_free(&so->pao);
    }
}

static void unblock_requests_for_key(PageantPrivateKey *priv)
{
    for (PageantKeyRequestNode *pkr = priv->blocked_requests.next;
         pkr != &priv->blocked_requests; pkr = pkr->next) {
        PageantSignOp *so = container_of(pkr, PageantSignOp, pkr);
        queue_toplevel_callback(pageant_async_op_callback, &so->pao);
    }
}

static void unblock_pending_gui_requests(void)
{
    for (PageantKeyRequestNode *pkr = requests_blocked_on_gui.next;
         pkr != &requests_blocked_on_gui; pkr = pkr->next) {
        PageantSignOp *so = container_of(pkr, PageantSignOp, pkr);
        queue_toplevel_callback(pageant_async_op_callback, &so->pao);
    }
}

/* KiTTY: the decryption after the prompt in a worker (kageant), the end
 * in ondemand_decrypted. NULL or false: decrypted here. */
bool (*kageant_decrypt_async_hook)(
    ptrlen keyfile, ptrlen passphrase, const char *comment,
    void (*done)(void *ctx, ssh2_userkey *key, const char *error),
    void *ctx) = NULL;
void (*kageant_decrypt_done_hook)(PageantClientDialogId *dlgid) = NULL;
/* KiTTY: the load of a key file added (Add Key, Key List > Decrypt, the
 * startup keys, the command line). NULL: ppk_load_f */
ssh2_userkey *(*kageant_ppk_load_wait_hook)(
    const Filename *filename, const char *passphrase,
    const char **error) = NULL;
void (*kageant_ppk_load_end_hook)(void) = NULL;

static void ondemand_result(PageantPrivateKey *priv, bool tried,
                            ssh2_userkey *skey, const char *error);

static void ondemand_key_free(ssh2_userkey *skey)
{
    if (skey && skey != SSH2_WRONG_PASSPHRASE) {
        ssh_key_free(skey->key);
        sfree(skey->comment);
        sfree(skey);
    }
}

/* KiTTY: the worker's end. Until here both flags stayed set: requests for
 * this key waited (request_passphrase opens no second prompt), a removed
 * key waited as moribund, no other key's prompt opened. */
static void ondemand_decrypted(void *ctx, ssh2_userkey *skey,
                               const char *error)
{
    PageantPrivateKey *priv = (PageantPrivateKey *)ctx;

    assert(gui_request_in_progress);
    gui_request_in_progress = false;
    priv->decryption_prompt_active = false;

    if (priv->moribund) {
        ondemand_key_free(skey);
        if (kageant_decrypt_done_hook)
            kageant_decrypt_done_hook(&priv->dlgid);
        pk_priv_free(priv);
        unblock_pending_gui_requests();
        return;
    }
    /* the key added in the clear meanwhile: the worker's copy unused */
    if (priv->skey || priv->protected_skey) {
        ondemand_key_free(skey);
        ondemand_result(priv, false, NULL, NULL);
    } else {
        ondemand_result(priv, true, skey, error);
    }
    /* after a repeated prompt (wrong passphrase): priv still held */
    if (kageant_decrypt_done_hook)
        kageant_decrypt_done_hook(&priv->dlgid);
}

void pageant_passphrase_request_success(PageantClientDialogId *dlgid,
                                        ptrlen passphrase)
{
    PageantPrivateKey *priv = container_of(dlgid, PageantPrivateKey, dlgid);

    assert(gui_request_in_progress);

    if (!priv->moribund && !priv->skey && !priv->protected_skey &&
        kageant_decrypt_async_hook &&
        kageant_decrypt_async_hook(ptrlen_from_strbuf(priv->encrypted_key_file),
                                   passphrase, priv->encrypted_key_comment,
                                   ondemand_decrypted, priv))
        return;

    gui_request_in_progress = false;
    priv->decryption_prompt_active = false;

    if (priv->moribund) {
        pk_priv_free(priv);
        return;
    }

    /* KiTTY: a key we hold only as a protected blob counts as present, so the
     * prompt result must not try to decrypt it again. */
    if (!priv->skey && !priv->protected_skey) {
        const char *error;

        BinarySource src[1];
        BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(
                                      priv->encrypted_key_file));

        strbuf *ppsb = strbuf_dup_nm(passphrase);
        ssh2_userkey *skey = ppk_load_s(src, ppsb->s, &error);
        strbuf_free(ppsb);
        ondemand_result(priv, true, skey, error);
        return;
    }
    ondemand_result(priv, false, NULL, NULL);
}

/* KiTTY: the result of one decryption (tried) or none (the key present) */
static void ondemand_result(PageantPrivateKey *priv, bool tried,
                            ssh2_userkey *skey, const char *error)
{
    (void)error;
    if (tried) {
        if (!skey) {
            kitty_decrypt_record(priv, "failed");   /* KiTTY: event 152 */
            fail_requests_for_key(priv, "unable to decrypt key");
            return;
        } else if (skey == SSH2_WRONG_PASSPHRASE) {
            kitty_decrypt_record(priv, "failed");   /* KiTTY: event 152 */
            /*
             * Find a PageantClient to use for another attempt at
             * request_passphrase.
             */
            PageantKeyRequestNode *pkr = priv->blocked_requests.next;
            if (pkr == &priv->blocked_requests) {
                /*
                 * Special case: if all the requests have gone away at
                 * this point, we need not bother putting up a request
                 * at all any more.
                 */
                return;
            }

            PageantSignOp *so = container_of(priv->blocked_requests.next,
                                             PageantSignOp, pkr);

            priv->decryption_prompt_active = false;
            if (!request_passphrase(so->pao.info->pc, so->priv)) {
                fail_requests_for_key(priv, "unable to continue creating "
                                      "passphrase prompts");
            }
            return;
        } else {
            priv->skey = skey->key;
            protect_priv_skey_if_possible(priv);
            sfree(skey->comment);
            sfree(skey);
            kitty_decrypt_record(priv, "done");     /* KiTTY: event 152 */
            /* KiTTY (hknet/KiTTY#66): the request that opened the prompt
             * has gone (its connection died) and the key re-encrypts after
             * each use - it would be locked again before the asker could
             * come back for it. Reserve it for that process: one signature,
             * within KAGEANT_UNLOCK_RESERVE_MS. */
            if (priv->blocked_requests.next == &priv->blocked_requests &&
                priv->prompt_reserve && priv->prompt_pid) {
                priv->reserved_pid = priv->prompt_pid;
                priv->reserved_at = GETTICKCOUNT();
            }
            keylist_update();
        }
    }

    unblock_requests_for_key(priv);

    unblock_pending_gui_requests();
}

void pageant_passphrase_request_refused(PageantClientDialogId *dlgid)
{
    PageantPrivateKey *priv = container_of(dlgid, PageantPrivateKey, dlgid);

    assert(gui_request_in_progress);
    gui_request_in_progress = false;
    priv->decryption_prompt_active = false;

    kitty_decrypt_record(priv, "cancelled");         /* KiTTY: event 152 */
    fail_requests_for_key(priv, "user refused to supply passphrase");

    unblock_pending_gui_requests();
}

typedef struct PageantImmOp PageantImmOp;
struct PageantImmOp {
    int crLine;
    strbuf *response;

    PageantAsyncOp pao;
};

static void immop_free(PageantAsyncOp *pao)
{
    PageantImmOp *io = container_of(pao, PageantImmOp, pao);
    if (io->response)
        strbuf_free(io->response);
    sfree(io);
}

static void immop_coroutine(PageantAsyncOp *pao)
{
    PageantImmOp *io = container_of(pao, PageantImmOp, pao);

    crBegin(io->crLine);

    if (0) crReturnV;

    pageant_client_got_response(io->pao.info->pc, io->pao.reqid,
                                ptrlen_from_strbuf(io->response));
    pageant_async_op_unlink_and_free(&io->pao);
    crFinishFreedV;
}

static const PageantAsyncOpVtable immop_vtable = {
    .coroutine = immop_coroutine,
    .free = immop_free,
};

static bool reencrypt_key(PageantPublicKey *pub)
{
    PageantPrivateKey *priv = pub_to_priv(pub);

    if (priv->sort.ssh_version != 2) {
        /*
         * We don't support storing SSH-1 keys in encrypted form at
         * all.
         */
        return false;
    }

    if (!priv->encrypted_key_file) {
        /*
         * We can't re-encrypt a key if it doesn't have an encrypted
         * form. (We could make one up, of course - but with what
         * passphrase that we could expect the user to know later?)
         */
        return false;
    }

    /* KiTTY: a sign request that asked for this key's passphrase is linked
     * to the key until it resumes; taking the cleartext away in between
     * left it signing with nothing (an idle re-encrypt tick landing between
     * the decryption and the resume: a crash). Not now;
     * the caller tries again later. */
    if (priv->blocked_requests.next != &priv->blocked_requests)
        return false;

    /* Only actually free usable decrypted/protected material if it exists.
     * But we return success regardless, so that 'please ensure this key
     * isn't stored decrypted' is idempotent. */
    if (priv->skey) {
        ssh_key_free(priv->skey);
        priv->skey = NULL;
    }
    kitty_protkey_free(priv->protected_skey);
    priv->protected_skey = NULL;

    return true;
}

#define DECL_EXT_ENUM(id, name) id,
enum Extension { KNOWN_EXTENSIONS(DECL_EXT_ENUM) EXT_UNKNOWN };

/*
 * KiTTY: does the server's signature over the session id verify with its
 * host key? NULL when it does, else why not (the refusal's reason). As
 * OpenSSH's agent checks a session-bind, with one rule stricter than it: no
 * SHA-1 signature. An RSA host key's signature must be rsa-sha2-256 or
 * rsa-sha2-512 (ssh-rsa is refused), a DSA host key (ssh-dss, SHA-1 by
 * nature) is refused. A certified host key verifies with its key.
 */
static const char *session_bind_verify(ptrlen hostkey, ptrlen sid,
                                       ptrlen sig)
{
    BinarySource src[1];
    const ssh_keyalg *alg = NULL, *valg;
    ssh_key *key, *base, *rsakey = NULL;
    const char *why = NULL;

    /* an exchange hash: SHA-512 at most (OpenSSH: SSH_DIGEST_MAX_LENGTH) */
    if (sid.len == 0 || sid.len > 64)
        return "session id of a wrong length";
    BinarySource_BARE_INIT_PL(src, hostkey);
    ptrlen keytype = get_string(src);
    if (!get_err(src))
        alg = find_pubkey_alg_len(keytype);
    if (!alg)
        return "host key of an unknown type";
    key = ssh_key_new_pub(alg, hostkey);
    if (!key)
        return "host key does not decode";
    base = ssh_key_base_key(key);
    if (ssh_key_alg(base) == &ssh_dsa) {
        why = "SHA-1 signature (ssh-dss) refused";
        goto out;
    }
    if (ssh_key_alg(base) == &ssh_rsa) {
        BinarySource_BARE_INIT_PL(src, sig);
        ptrlen sigtype = get_string(src);
        if (get_err(src)) {
            why = "signature does not decode";
            goto out;
        }
        valg = ptrlen_eq_string(sigtype, "rsa-sha2-512") ? &ssh_rsa_sha512 :
               ptrlen_eq_string(sigtype, "rsa-sha2-256") ? &ssh_rsa_sha256 :
               NULL;
        if (!valg && ptrlen_eq_string(sigtype, "ssh-rsa")) {
            why = "SHA-1 signature (ssh-rsa) refused";
            goto out;
        }
        if (!valg) {
            why = "RSA signature of an unknown type";
            goto out;
        }
        strbuf *bb = strbuf_new();
        ssh_key_public_blob(base, BinarySink_UPCAST(bb));
        rsakey = ssh_key_new_pub(valg, ptrlen_from_strbuf(bb));
        strbuf_free(bb);
        if (!rsakey) {
            why = "host key does not decode";
            goto out;
        }
    }
    if (!ssh_key_verify(rsakey ? rsakey : key, sig, sid))
        why = "host key signature over the session id does not verify";
  out:
    if (rsakey)
        ssh_key_free(rsakey);
    ssh_key_free(key);
    return why;
}
#define DEF_EXT_NAMES(id, name) PTRLEN_DECL_LITERAL(name),
static const ptrlen extension_names[] = { KNOWN_EXTENSIONS(DEF_EXT_NAMES) };

/* KiTTY: is this extension one the client may not see (PuTTY's
 * list-extended and re-encrypt ones to anything but the agent's own
 * windows, kar_ext_local_only)? */
static bool ext_hidden_from(PageantClient *pc, size_t ext)
{
    return !pc->info->in_process &&
        kar_ext_local_only(extension_names[ext]);
}

void (*kageant_nokey_hook)(const char *reason, unsigned long pid,
                           const struct kageant_dest *dest) = NULL;

/* KiTTY: the SSH-2 key list of an external client went out empty. When
 * the agent holds SSH-2 keys, their destination rules left every one out:
 * kageant_nokey_hook, once per connection, with kar_nokey_reason's token. */
static void nokey_report(PageantClient *pc)
{
    PageantClientInfo *info = pc->info;
    kar_bind b[KAGEANT_MAX_BINDINGS];
    struct kageant_dest d;
    const char *why;

    if (!kageant_nokey_hook || info->in_process || info->nokey_noticed ||
        pageant_count_ssh2_keys() <= 0)
        return;
    why = kar_nokey_reason(kar_store_get()->damaged, b,
                           kar_usable_binds(info_binds(info, b),
                                            info->bind_failed),
                           info->bind_attempted);
    if (!why)
        return;
    info->nokey_noticed = true;
    kageant_nokey_hook(why, pageant_external_pid, info_dest(info, &d));
}

/* ---- KiTTY: forwarding to other agents (pageant.h) ----
 * A forwarded request is an async op of its own. It starts a job, waits for
 * job->done, then answers the client. Everything that shows the requester
 * (records, notices, the refusal hook) reads the pageant_external_* globals,
 * which are back to 0 when the op resumes: fwd_enter() sets them to the
 * values captured at creation for the time of each resumption. */
int (*kageant_fwd_active_hook)(void) = NULL;
void (*kageant_fwd_start_hook)(kageant_fwd_job *job) = NULL;

void kageant_fwd_job_free(kageant_fwd_job *job)
{
    if (!job)
        return;
    if (job->key)
        strbuf_free(job->key);
    if (job->request)
        strbuf_free(job->request);
    if (job->keys)
        strbuf_free(job->keys);
    if (job->reply)
        strbuf_free(job->reply);
    if (job->binds)
        strbuf_free(job->binds);
    sfree(job->keyfp);
    sfree(job->comment);
    sfree(job->holder);
    sfree(job->holder_target);
    sfree(job->holder_program);
    sfree(job);
}

/* A target is set and the front end runs jobs. Checked per request: the
 * target list is the user's to change at any time. */
static bool fwd_active(void)
{
    return kageant_fwd_active_hook && kageant_fwd_start_hook &&
        kageant_fwd_active_hook() > 0;
}

typedef struct PageantFwdOp PageantFwdOp;
struct PageantFwdOp {
    int crLine;
    int type;                       /* the client's request type */
    kageant_fwd_job *job;           /* the last job started, NULL none */
    bool running;                   /* started, its done() not called yet */
    strbuf *key;                    /* SIGN, REMOVE: the key's blob */
    strbuf *request;                /* SIGN: the request as received */
    char *keyfp;                    /* SIGN, REMOVE: SHA-256 fingerprint */
    unsigned long req_pid;          /* captured at creation, as signop */
    bool wmcd;                      /* by window messages */
    size_t nbind;                   /* the connection's session-binds */
    strbuf *bind_hostkey[KAGEANT_MAX_BINDINGS];   /* when the request came */
    bool bind_fwd[KAGEANT_MAX_BINDINGS];
    char *bind_host[KAGEANT_MAX_BINDINGS];
    strbuf *binds;                  /* the same binds as a target gets them
                                     * (kageant_fwd_job), NULL none */
    unsigned char failure_type;
    PageantAsyncOp pao;
};

/* the globals of the request while the op runs a step, then back */
static void fwd_enter(PageantFwdOp *fo)
{
    pageant_external_request = true;
    pageant_external_pid = fo->req_pid;
    pageant_external_wmcd = fo->wmcd;
}
static void fwd_leave(void)
{
    pageant_external_request = false;
    pageant_external_pid = 0;
    pageant_external_wmcd = false;
}

static const struct kageant_dest *fwdop_dest(PageantFwdOp *fo,
                                             struct kageant_dest *d)
{
    if (!fo->nbind)
        return NULL;
    d->n = fo->nbind;
    for (size_t i = 0; i < fo->nbind; i++) {
        d->hostkey[i] = ptrlen_from_strbuf(fo->bind_hostkey[i]);
        d->forwarding[i] = fo->bind_fwd[i];
        d->host[i] = fo->bind_host[i];
    }
    d->via_known_hosts = false;
    return d;
}

/* the agent holding the key, as the last job found it (NULL none) */
static const struct kageant_holder *fwdop_holder(PageantFwdOp *fo,
                                                 struct kageant_holder *h)
{
    if (!fo->job || !fo->job->holder_target)
        return NULL;
    h->target = fo->job->holder_target;
    h->program = fo->job->holder_program;
    return h;
}

static void fwd_job_done(kageant_fwd_job *job)
{
    PageantFwdOp *fo = (PageantFwdOp *)job->op;
    if (!fo) {                      /* the client went away meanwhile */
        kageant_fwd_job_free(job);
        return;
    }
    fo->running = false;
    queue_toplevel_callback(pageant_async_op_callback, &fo->pao);
}

static void fwd_start(PageantFwdOp *fo, int kind)
{
    kageant_fwd_job *job = snew(kageant_fwd_job);
    memset(job, 0, sizeof(*job));
    job->kind = kind;
    job->found = -1;
    job->target = -1;
    job->req_pid = fo->req_pid;
    if (fo->key)
        job->key = strbuf_dup(ptrlen_from_strbuf(fo->key));
    if (fo->keyfp)
        job->keyfp = dupstr(fo->keyfp);
    if (fo->binds)
        job->binds = strbuf_dup(ptrlen_from_strbuf(fo->binds));
    if (kind == KAGEANT_FWD_SIGN) {
        job->request = strbuf_dup(ptrlen_from_strbuf(fo->request));
        job->target = fo->job ? fo->job->found : -1;
    }
    kageant_fwd_job_free(fo->job);
    fo->job = job;
    job->op = fo;
    job->done = fwd_job_done;
    fo->running = true;
    kageant_fwd_start_hook(job);    /* done() always comes later */
}

static void fwdop_free(PageantAsyncOp *pao)
{
    PageantFwdOp *fo = container_of(pao, PageantFwdOp, pao);
    if (fo->job) {
        if (fo->running)
            fo->job->op = NULL;     /* freed by its done() */
        else
            kageant_fwd_job_free(fo->job);
    }
    if (fo->key)
        strbuf_free(fo->key);
    if (fo->request)
        strbuf_free(fo->request);
    sfree(fo->keyfp);
    for (size_t i = 0; i < fo->nbind; i++) {
        strbuf_free(fo->bind_hostkey[i]);
        sfree(fo->bind_host[i]);
    }
    if (fo->binds)
        strbuf_free(fo->binds);
    sfree(fo);
}

/* The key list: kageant's own keys as this connection gets them, then the
 * targets' keys. A key kageant holds is never taken from a target, also
 * when this connection does not get it (withheld by its rules). A target's
 * key passes the destination rules as kageant's own keys do. Read at the
 * answer: the lock or the keys may have changed while the targets
 * answered. */
static strbuf *fwd_list_answer(PageantFwdOp *fo)
{
    PageantClientInfo *info = fo->pao.info;
    strbuf *sb = strbuf_new_nm(), *own = strbuf_new_nm();
    BinarySource src[1];
    unsigned long n, nown;

    put_byte(sb, SSH2_AGENT_IDENTITIES_ANSWER);
    if (pageant_lock_state) {
        put_uint32(sb, 0);
        strbuf_free(own);
        return sb;
    }
    nown = list_keys_for(BinarySink_UPCAST(own), 2, false, info);
    n = nown;
    {
        strbuf *fwd = strbuf_new_nm();
        BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(fo->job->keys));
        for (unsigned i = 0; i < fo->job->nkeys; i++) {
            ptrlen blob = get_string(src), comment = get_string(src);
            const char *why;
            if (get_err(src))
                break;
            if (findpubkey2(blob))
                continue;           /* kageant's own key */
            if (!restrict_allows(info, blob, NULL, NULL, &why, NULL, NULL))
                continue;
            put_stringpl(fwd, blob);
            put_stringpl(fwd, comment);
            n++;
        }
        put_uint32(sb, n);
        put_data(sb, own->s + 4, own->len - 4);   /* after its count */
        put_datapl(sb, ptrlen_from_strbuf(fwd));
        strbuf_free(fwd);
    }
    strbuf_free(own);
    if (n == 0)
        nokey_report(info->pc);
    if (kageant_identities_asked_hook)
        kageant_identities_asked_hook(fo->req_pid);
    return sb;
}

/* A target's SIGN_RESPONSE as a client may receive it: type 14, one
 * string, nothing after it. Anything else becomes SSH_AGENT_FAILURE. */
static bool fwd_sign_reply_ok(strbuf *reply)
{
    BinarySource src[1];
    if (!reply || !reply->len)
        return false;
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(reply));
    if (get_byte(src) != SSH2_AGENT_SIGN_RESPONSE)
        return false;
    get_string(src);
    return !get_err(src) && get_avail(src) == 0;
}

static void fwdop_coroutine(PageantAsyncOp *pao)
{
    PageantFwdOp *fo = container_of(pao, PageantFwdOp, pao);
    PageantClient *pc = fo->pao.info->pc;
    PageantClientRequestId *reqid = fo->pao.reqid;
    strbuf *response = NULL;
    struct kageant_dest cd;
    struct kageant_holder hd;
    bool allowed, ok;

    crBegin(fo->crLine);

    if (fo->type == SSH2_AGENTC_REQUEST_IDENTITIES) {
        fwd_start(fo, KAGEANT_FWD_LIST);
        crReturnV;
        fwd_enter(fo);
        response = fwd_list_answer(fo);
        pageant_client_log(pc, reqid, "reply: SSH2_AGENT_IDENTITIES_ANSWER"
                           " (%u forwarded key(s) offered)", fo->job->nkeys);
        goto respond;
    }

    if (fo->type == SSH2_AGENTC_REMOVE_ALL_IDENTITIES) {
        fwd_start(fo, KAGEANT_FWD_REMOVE_ALL);
        crReturnV;
        fwd_enter(fo);
        response = strbuf_new_nm();
        put_byte(response, SSH_AGENT_SUCCESS);
        pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS");
        goto respond;
    }

    if (fo->type == SSH2_AGENTC_REMOVE_IDENTITY) {
        fwd_start(fo, KAGEANT_FWD_REMOVE);
        crReturnV;
        fwd_enter(fo);
        response = strbuf_new_nm();
        if (fo->job->found < 0) {
            failure(pc, reqid, response, fo->failure_type, "key not found");
        } else if (!fo->job->reply || fo->job->reply->len != 1 ||
                   fo->job->reply->u[0] != SSH_AGENT_SUCCESS) {
            failure(pc, reqid, response, fo->failure_type,
                    "the forwarding target did not remove the key");
        } else {
            if (kageant_mutation_notice_hook)
                kageant_mutation_notice_hook(KAGEANT_MUT_REMOVE,
                                             fo->job->comment, fo->keyfp);
            put_byte(response, SSH_AGENT_SUCCESS);
            pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS"
                               " (removed at %s)", fo->job->holder);
        }
        goto respond;
    }

    /* SSH2_AGENTC_SIGN_REQUEST: the target holding the key, kageant's
     * confirmation, then the signature */
    fwd_start(fo, KAGEANT_FWD_FIND);
    crReturnV;
    fwd_enter(fo);
    response = strbuf_new_nm();
    if (pageant_lock_state) {
        failure(pc, reqid, response, fo->failure_type, "the agent is locked");
        goto respond;
    }
    if (fo->job->found < 0) {
        failure(pc, reqid, response, fo->failure_type, "key not found");
        goto respond;
    }
    if (kageant_confirm_hook) {
        allowed = kageant_confirm_hook(fo->job->comment, 0, fo->keyfp,
                                       fwdop_dest(fo, &cd),
                                       fwdop_holder(fo, &hd));
        if (!allowed) {
            failure(pc, reqid, response, fo->failure_type,
                    "key usage not confirmed by user");
            goto respond;
        }
        if (pageant_lock_state) {   /* locked while the box was up */
            failure(pc, reqid, response, fo->failure_type,
                    "the agent is locked");
            goto respond;
        }
    }
    strbuf_free(response);
    response = NULL;
    fwd_leave();
    fwd_start(fo, KAGEANT_FWD_SIGN);
    crReturnV;
    fwd_enter(fo);
    response = strbuf_new_nm();
    ok = !pageant_lock_state && fwd_sign_reply_ok(fo->job->reply);
    if (ok) {
        put_datapl(response, ptrlen_from_strbuf(fo->job->reply));
        pageant_client_log(pc, reqid, "reply: SSH2_AGENT_SIGN_RESPONSE"
                           " (signed at %s)", fo->job->holder);
        if (kageant_notify_hook)
            kageant_notify_hook(fo->job->comment, fo->keyfp,
                                fwdop_holder(fo, &hd));
    } else {
        failure(pc, reqid, response, fo->failure_type,
                pageant_lock_state ? "the agent is locked" :
                "the forwarding target did not sign");
    }
    if (kageant_keyuse_hook && fo->keyfp)
        kageant_keyuse_hook(fo->keyfp, fo->job->comment, ok, fo->req_pid,
                            fwdop_dest(fo, &cd), fwdop_holder(fo, &hd));

  respond:
    fwd_leave();
    pageant_client_got_response(pc, reqid, ptrlen_from_strbuf(response));
    strbuf_free(response);
    pageant_async_op_unlink_and_free(&fo->pao);
    crFinishFreedV;
}

static const PageantAsyncOpVtable fwdop_vtable = {
    .coroutine = fwdop_coroutine,
    .free = fwdop_free,
};

/* A forwarded request, linked to the connection as signop is. key and
 * request may be NULL (a list, a removal of all keys). */
static PageantAsyncOp *fwdop_new(PageantClient *pc,
                                 PageantClientRequestId *reqid, int type,
                                 ptrlen key, ptrlen request,
                                 unsigned char failure_type)
{
    PageantFwdOp *fo = snew(PageantFwdOp);
    memset(fo, 0, sizeof(*fo));
    fo->pao.vt = &fwdop_vtable;
    fo->pao.info = pc->info;
    fo->pao.cr.prev = pc->info->head.prev;
    fo->pao.cr.next = &pc->info->head;
    fo->pao.cr.prev->next = fo->pao.cr.next->prev = &fo->pao.cr;
    fo->pao.reqid = reqid;
    fo->type = type;
    if (key.len) {
        fo->key = strbuf_dup(key);
        fo->keyfp = ssh2_fingerprint_blob(key, SSH_FPTYPE_SHA256);
    }
    if (request.len)
        fo->request = strbuf_dup(request);
    fo->req_pid = pageant_external_pid;       /* valid NOW, 0 later */
    fo->wmcd = pageant_external_wmcd;
    fo->nbind = pc->info->nbindings;
    for (size_t bi = 0; bi < fo->nbind; bi++) {
        fo->bind_hostkey[bi] =
            strbuf_dup(ptrlen_from_strbuf(pc->info->bindings[bi].hostkey));
        fo->bind_fwd[bi] = pc->info->bindings[bi].forwarding;
        fo->bind_host[bi] = pc->info->bindings[bi].host ?
            dupstr(pc->info->bindings[bi].host) : NULL;
    }
    /* each binding as the client sent it, a session-bind@openssh.com
     * message of its own: a target that enforces destination rules
     * (KeeAgent) checks the request against these, as kageant does.
     * All or none: a chain with a hop left out would let a target's rule
     * pass a request that came through another server. None when a host
     * key is RSA: the server signs the binding with rsa-sha2-256/512,
     * which KeeAgent 0.13.8 checks as ssh-rsa only. Its error path stops
     * the connection (WerFault in KeePass).
     * Unbound, such a target refuses to sign with a key that has
     * destination rules: leaving the bindings out never allows more. */
    bool rsa = false;
    for (size_t bi = 0; bi < fo->nbind; bi++) {
        BinarySource src[1];
        BinarySource_BARE_INIT_PL(
            src, ptrlen_from_strbuf(pc->info->bindings[bi].hostkey));
        if (ptrlen_eq_string(get_string(src), "ssh-rsa"))
            rsa = true;
    }
    if (fo->nbind && !rsa) {
        fo->binds = strbuf_new_nm();
        for (size_t bi = 0; bi < fo->nbind; bi++) {
            PageantBinding *b = &pc->info->bindings[bi];
            strbuf *m = strbuf_new_nm();
            put_byte(m, SSH2_AGENTC_EXTENSION);
            put_stringz(m, "session-bind@openssh.com");
            put_stringpl(m, ptrlen_from_strbuf(b->hostkey));
            put_stringpl(m, ptrlen_from_strbuf(b->sid));
            put_stringpl(m, ptrlen_from_strbuf(b->sig));
            put_bool(m, b->forwarding);
            put_stringpl(fo->binds, ptrlen_from_strbuf(m));
            strbuf_free(m);
        }
    }
    fo->failure_type = failure_type;
    fo->crLine = 0;
    return &fo->pao;
}

static PageantAsyncOp *pageant_make_op(
    PageantClient *pc, PageantClientRequestId *reqid, ptrlen msgpl)
{
    BinarySource msg[1];
    strbuf *sb = strbuf_new_nm();
    unsigned char failure_type = SSH_AGENT_FAILURE;
    int type;

#define fail(...) failure(pc, reqid, sb, failure_type, __VA_ARGS__)

    BinarySource_BARE_INIT_PL(msg, msgpl);

    type = get_byte(msg);
    if (get_err(msg)) {
        fail("message contained no type code");
        goto responded;
    }

    /* KiTTY: a key change or a lock over a connection bound for agent
     * forwarding, refused before anything else looks at it (the lock
     * included) while kageant's setting is on; add-ppk is checked where its
     * extension name is read. */
    {
        int fop = -1;
        char *ffp = NULL;
        switch (type) {
          case SSH1_AGENTC_ADD_RSA_IDENTITY:
          case SSH2_AGENTC_ADD_IDENTITY:
          case SSH2_AGENTC_ADD_ID_CONSTRAINED:
            fop = KAGEANT_MUT_ADD;
            break;
          case SSH1_AGENTC_REMOVE_RSA_IDENTITY:
            fop = KAGEANT_MUT_REMOVE;
            break;
          case SSH2_AGENTC_REMOVE_IDENTITY: {
            /* the key named, for the record (the request is read again
             * below if it goes through) */
            BinarySource peek[1];
            ptrlen pb;
            BinarySource_BARE_INIT_PL(peek, make_ptrlen(
                (const char *)msg->data + msg->pos, msg->len - msg->pos));
            pb = get_string(peek);
            if (!get_err(peek))
                ffp = ssh2_fingerprint_blob(pb, SSH_FPTYPE_SHA256);
            fop = KAGEANT_MUT_REMOVE;
            break;
          }
          case SSH1_AGENTC_REMOVE_ALL_RSA_IDENTITIES:
          case SSH2_AGENTC_REMOVE_ALL_IDENTITIES:
            fop = KAGEANT_MUT_REMOVE_ALL;
            break;
          case SSH_AGENTC_LOCK:
            fop = KAGEANT_MUT_LOCK;
            break;
          case SSH_AGENTC_UNLOCK:
            fop = KAGEANT_MUT_UNLOCK;
            break;
        }
        if (fop >= 0 && kageant_fwd_change_refused(pc, fop, ffp)) {
            sfree(ffp);
            pageant_client_log(pc, reqid, "request: type %d (forwarded)", type);
            fail(KAGEANT_FWD_REFUSED_TEXT);
            goto responded;
        }
        sfree(ffp);
    }

    /* KiTTY: the agent lock (pageant.h). LOCK/UNLOCK are answered whatever
     * the state; while locked, a key list is EMPTY - a client sees "no keys"
     * and falls back cleanly, as with OpenSSH's agent - and everything else
     * is refused. */
    if (type == SSH_AGENTC_LOCK || type == SSH_AGENTC_UNLOCK) {
        pageant_lock_request(pc, reqid, sb, type == SSH_AGENTC_UNLOCK, msg);
        goto responded;
    }
    if (pageant_lock_state) {
        if (type == SSH1_AGENTC_REQUEST_RSA_IDENTITIES) {
            pageant_client_log(pc, reqid, "request: SSH1_AGENTC_REQUEST_RSA_IDENTITIES"
                               " (agent locked: empty list)");
            put_byte(sb, SSH1_AGENT_RSA_IDENTITIES_ANSWER);
            put_uint32(sb, 0);
        } else if (type == SSH2_AGENTC_REQUEST_IDENTITIES) {
            pageant_client_log(pc, reqid, "request: SSH2_AGENTC_REQUEST_IDENTITIES"
                               " (agent locked: empty list)");
            put_byte(sb, SSH2_AGENT_IDENTITIES_ANSWER);
            put_uint32(sb, 0);
        } else {
            pageant_client_log(pc, reqid, "request: type %d (agent locked)", type);
            fail("the agent is locked");
        }
        goto responded;
    }

    switch (type) {
      case SSH1_AGENTC_REQUEST_RSA_IDENTITIES: {
        /*
         * Reply with SSH1_AGENT_RSA_IDENTITIES_ANSWER.
         */
        pageant_client_log(pc, reqid,
                           "request: SSH1_AGENTC_REQUEST_RSA_IDENTITIES");

        put_byte(sb, SSH1_AGENT_RSA_IDENTITIES_ANSWER);
        pageant_make_keylist1(BinarySink_UPCAST(sb));

        pageant_client_log(pc, reqid,
                           "reply: SSH1_AGENT_RSA_IDENTITIES_ANSWER");
        if (!pc->suppress_logging) {
            int i;
            PageantPublicKey *pub;
            for (i = 0; NULL != (pub = pageant_nth_pubkey(1, i)); i++) {
                PageantPrivateKey *priv = pub_to_priv(pub);
                char *fingerprint = rsa_ssh1_fingerprint(priv->rkey);
                pageant_client_log(pc, reqid, "returned key: %s",
                                   fingerprint);
                sfree(fingerprint);
            }
        }
        break;
      }
      case SSH2_AGENTC_REQUEST_IDENTITIES: {
        /*
         * Reply with SSH2_AGENT_IDENTITIES_ANSWER.
         */
        pageant_client_log(pc, reqid,
                           "request: SSH2_AGENTC_REQUEST_IDENTITIES");

        /* KiTTY: with a forwarding target the list waits for the
         * targets' keys (fwdop_coroutine) */
        if (pageant_external_request && fwd_active()) {
            strbuf_free(sb);
            return fwdop_new(pc, reqid, type, make_ptrlen(NULL, 0),
                             make_ptrlen(NULL, 0), failure_type);
        }

        put_byte(sb, SSH2_AGENT_IDENTITIES_ANSWER);
        /* KiTTY: an external client's list leaves out the restricted keys
         * its connection may not use; the agent's own window lists all.
         * An empty list goes to kageant's notice (nokey_report). */
        if (list_keys_for(BinarySink_UPCAST(sb), 2, false,
                          pageant_external_request ? pc->info : NULL) == 0 &&
            pageant_external_request)
            nokey_report(pc);

        /* KiTTY: tell the frontend somebody wanted our keys, so it can point
         * out any it is holding back. External requests only - the agent's own
         * UI listing its keys is not a client that just failed to log in. */
        if (pageant_external_request && kageant_identities_asked_hook)
            kageant_identities_asked_hook(pageant_external_pid);

        pageant_client_log(pc, reqid, "reply: SSH2_AGENT_IDENTITIES_ANSWER");
        if (!pc->suppress_logging) {
            int i;
            PageantPublicKey *pub;
            for (i = 0; NULL != (pub = pageant_nth_pubkey(2, i)); i++) {
                char *fingerprint = ssh2_double_fingerprint_blob(
                    pub->sort.full_pub, SSH_FPTYPE_DEFAULT);
                pageant_client_log(pc, reqid, "returned key: %s %s",
                                   fingerprint, pub->comment);
                sfree(fingerprint);
            }
        }
        break;
      }
      case SSH1_AGENTC_RSA_CHALLENGE: {
        /*
         * Reply with either SSH1_AGENT_RSA_RESPONSE or
         * SSH_AGENT_FAILURE, depending on whether we have that key
         * or not.
         */
        RSAKey reqkey;
        PageantPublicKey *pub;
        PageantPrivateKey *priv;
        mp_int *challenge, *response;
        ptrlen session_id;
        unsigned response_type;
        unsigned char response_md5[16];
        int i;

        pageant_client_log(pc, reqid, "request: SSH1_AGENTC_RSA_CHALLENGE");

        response = NULL;
        memset(&reqkey, 0, sizeof(reqkey));

        get_rsa_ssh1_pub(msg, &reqkey, RSA_SSH1_EXPONENT_FIRST);
        challenge = get_mp_ssh1(msg);
        session_id = get_data(msg, 16);
        response_type = get_uint32(msg);

        if (get_err(msg)) {
            fail("unable to decode request");
            goto challenge1_cleanup;
        }
        if (response_type != 1) {
            fail("response type other than 1 not supported");
            goto challenge1_cleanup;
        }

        if (!pc->suppress_logging) {
            char *fingerprint;
            reqkey.comment = NULL;
            fingerprint = rsa_ssh1_fingerprint(&reqkey);
            pageant_client_log(pc, reqid, "requested key: %s", fingerprint);
            sfree(fingerprint);
        }

        if ((pub = findpubkey1(&reqkey)) == NULL) {
            fail("key not found");
            goto challenge1_cleanup;
        }
        priv = pub_to_priv(pub);

        /* KiTTY: while the rule file cannot be read nothing is known about
         * any key's destinations - every key is refused over the pipe,
         * never used unrestricted (kitty/kitty_agentrestrict.h). An SSH-1
         * key has no rules of its own. */
        if (pageant_external_request && kar_store_get()->damaged) {
            char *dfp = kitty_rsa1_record_fp(priv->rkey);
            restricted_refusal(pc, reqid, sb, SSH_AGENT_FAILURE, dfp,
                               pub->comment, "sign-refused",
                               KAR_WHY_STORE_DAMAGED, NULL);
            sfree(dfp);
            goto challenge1_cleanup;
        }

        /* KiTTY: SSH-1 key use honours the same usage-confirmation as SSH-2
         * signing (see signop_coroutine). Reachable via the global "confirm
         * every use" mode; the per-key flag never attaches to an SSH-1 key. */
        if (kageant_confirm_hook) {
            char *cfp = kitty_rsa1_record_fp(priv->rkey);
            struct kageant_dest cd;
            bool confirmed = kageant_confirm_hook(pub->comment, priv_confirm(pub),
                                                  cfp, info_dest(pc->info, &cd),
                                                  NULL);
            sfree(cfp);
            if (!confirmed) {
                fail("key usage not confirmed by user");
                goto challenge1_cleanup;
            }
        }

        /* The confirm box is modal and pumps the message loop, so another
         * request can be served while it is up - including one that deletes
         * this key. Re-resolve it rather than trusting the old pointers. */
        if ((pub = findpubkey1(&reqkey)) == NULL) {
            fail("key not found");
            goto challenge1_cleanup;
        }
        priv = pub_to_priv(pub);

        response = rsa_ssh1_decrypt(challenge, priv->rkey);

        {
            ssh_hash *h = ssh_hash_new(&ssh_md5);
            for (i = 0; i < 32; i++)
                put_byte(h, mp_get_byte(response, 31 - i));
            put_datapl(h, session_id);
            ssh_hash_final(h, response_md5);
        }

        put_byte(sb, SSH1_AGENT_RSA_RESPONSE);
        put_data(sb, response_md5, 16);

        pageant_client_log(pc, reqid, "reply: SSH1_AGENT_RSA_RESPONSE");

        /* KiTTY: nudge + tint on a successful SSH-1 key use, mirroring the
         * SSH-2 signop path. Tint match is best-effort (SSH-1 fp format). */
        if (kageant_notify_hook || kageant_keyuse_hook) {
            char *fp = kitty_rsa1_record_fp(priv->rkey);
            if (kageant_notify_hook)
                kageant_notify_hook(pub->comment, fp, NULL);
            if (kageant_keyuse_hook && fp) {
                struct kageant_dest ud;
                kageant_keyuse_hook(fp, pub->comment, true,
                                    pageant_external_pid,
                                    info_dest(pc->info, &ud), NULL);
            }
            sfree(fp);
        }

      challenge1_cleanup:
        if (response)
            mp_free(response);
        mp_free(challenge);
        freersakey(&reqkey);
        break;
      }
      case SSH2_AGENTC_SIGN_REQUEST: {
        /*
         * Reply with either SSH2_AGENT_SIGN_RESPONSE or
         * SSH_AGENT_FAILURE, depending on whether we have that key
         * or not.
         */
        PageantPublicKey *pub;
        ptrlen keyblob, sigdata;
        uint32_t flags;

        pageant_client_log(pc, reqid, "request: SSH2_AGENTC_SIGN_REQUEST");

        keyblob = get_string(msg);
        sigdata = get_string(msg);

        if (get_err(msg)) {
            fail("unable to decode request");
            goto responded;
        }

        /*
         * Later versions of the agent protocol added a flags word
         * on the end of the sign request. That hasn't always been
         * there, so we don't complain if we don't find it.
         *
         * get_uint32 will default to returning zero if no data is
         * available.
         */
        bool have_flags = false;
        flags = get_uint32(msg);
        if (!get_err(msg))
            have_flags = true;

        if (!pc->suppress_logging) {
            char *fingerprint = ssh2_double_fingerprint_blob(
                keyblob, SSH_FPTYPE_DEFAULT);
            pageant_client_log(pc, reqid, "requested key: %s", fingerprint);
            sfree(fingerprint);
        }
        if ((pub = findpubkey2(keyblob)) == NULL) {
            /* KiTTY: a key kageant does not hold goes to the forwarding
             * targets, after the destination rules kageant's own keys
             * pass (a key's rules are by its fingerprint) */
            if (pageant_external_request && fwd_active()) {
                const char *fwhy;
                char *frule;
                if (!restrict_allows(pc->info, keyblob, &keyblob, &sigdata,
                                     &fwhy, &frule, NULL)) {
                    char *rfp = kar_key_fp(keyblob);
                    restricted_refusal(pc, reqid, sb, failure_type, rfp,
                                       NULL, "sign-refused", fwhy, frule);
                    sfree(rfp);
                    sfree(frule);
                    goto responded;
                }
                strbuf_free(sb);
                return fwdop_new(pc, reqid, type, keyblob, msgpl,
                                 failure_type);
            }
            fail("key not found");
            goto responded;
        }

        /* KiTTY: a destination-restricted key (ssh-add -h, kageant's rule
         * editor) signs only a login its rules permit on this connection:
         * bound, the data a userauth request for the bound session, the
         * hops matched by its rules (kitty/kitty_agentrestrict.c). */
        unsigned rvia = 0;
        {
            const char *rwhy;
            char *rrule;
            if (!restrict_allows(pc->info, pub->sort.full_pub, &keyblob,
                                 &sigdata, &rwhy, &rrule, &rvia)) {
                char *rfp = kar_key_fp(pub->sort.full_pub);
                restricted_refusal(pc, reqid, sb, failure_type, rfp,
                                   pub->comment, "sign-refused", rwhy,
                                   rrule);
                sfree(rfp);
                sfree(rrule);
                goto responded;
            }
        }

        if (have_flags)
            pageant_client_log(pc, reqid, "signature flags = 0x%08"PRIx32,
                               flags);
        else
            pageant_client_log(pc, reqid, "no signature flags");

        strbuf_free(sb); /* no immediate response */

        PageantSignOp *so = snew(PageantSignOp);
        so->pao.vt = &signop_vtable;
        so->pao.info = pc->info;
        so->pao.cr.prev = pc->info->head.prev;
        so->pao.cr.next = &pc->info->head;
        so->pao.cr.prev->next = so->pao.cr.next->prev = &so->pao.cr;
        so->pao.reqid = reqid;
        so->priv = pub_to_priv(pub);
        so->comment = pub->comment ? dupstr(pub->comment) : NULL;
        so->confirm = priv_confirm(pub);   /* KiTTY: the private key's mode */
        /* The STORED key's blob, not the request's: the key list is built
         * from the stored one, and the two need not be byte-identical -
         * findpubkey2() has just matched them for us. */
        so->keyfp = ssh2_fingerprint_blob(pub->sort.full_pub,
                                          SSH_FPTYPE_SHA256);
        so->pubblob = strbuf_dup(pub->sort.full_pub);
        so->req_pid = pageant_external_pid;   /* valid NOW, 0 later */
        so->signed_ok = false;
        /* KiTTY: the connection's session-binds as they stand now */
        so->nbind = pc->info->nbindings;
        for (size_t bi = 0; bi < so->nbind; bi++) {
            so->bind_hostkey[bi] =
                strbuf_dup(ptrlen_from_strbuf(pc->info->bindings[bi].hostkey));
            so->bind_fwd[bi] = pc->info->bindings[bi].forwarding;
            so->bind_host[bi] = pc->info->bindings[bi].host ?
                dupstr(pc->info->bindings[bi].host) : NULL;
        }
        so->via_kh = (rvia & KAR_VIA_KNOWN_HOSTS) != 0;
        so->pkr.prev = so->pkr.next = NULL;
        so->data_to_sign = strbuf_dup(sigdata);
        so->flags = flags;
        so->failure_type = failure_type;
        so->crLine = 0;
        return &so->pao;
        break;
      }
      case SSH1_AGENTC_ADD_RSA_IDENTITY: {
        /*
         * Add to the list and return SSH_AGENT_SUCCESS, or
         * SSH_AGENT_FAILURE if the key was malformed.
         */
        RSAKey *key;

        pageant_client_log(pc, reqid, "request: SSH1_AGENTC_ADD_RSA_IDENTITY");

        if (kageant_mutation_blocked(KAGEANT_MUT_ADD, NULL)) {
            fail("adding keys over IPC is blocked by kageant policy");
            goto responded;
        }

        key = get_rsa_ssh1_priv_agent(msg);
        key->comment = mkstr(get_string(msg));

        if (get_err(msg)) {
            fail("unable to decode request");
            goto add1_cleanup;
        }

        if (!rsa_verify(key)) {
            fail("key is invalid");
            goto add1_cleanup;
        }

        if (!pc->suppress_logging) {
            char *fingerprint = rsa_ssh1_fingerprint(key);
            pageant_client_log(pc, reqid,
                               "submitted key: %s", fingerprint);
            sfree(fingerprint);
        }

        if (pageant_add_ssh1_key(key)) {
            /* KiTTY: the key set changed over an external transport -
             * reported as an SSH-2 add is */
            if (pageant_external_request && kageant_mutation_notice_hook) {
                char *afp = kitty_rsa1_record_fp(key);
                kageant_mutation_notice_hook(KAGEANT_MUT_ADD, key->comment,
                                             afp);
                sfree(afp);
            }
            keylist_update();
            put_byte(sb, SSH_AGENT_SUCCESS);
            pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS");
            key = NULL;            /* don't free it in cleanup */
        } else {
            fail("key already present");
        }

      add1_cleanup:
        if (key) {
            freersakey(key);
            sfree(key);
        }
        break;
      }
      case SSH2_AGENTC_ADD_ID_CONSTRAINED:
        /* KiTTY: the same request with per-key constraints appended.
         * OpenSSH's ssh-add -t/-c sends THIS type, never a constrained
         * type-17 message; the shared handler parses the trailing
         * constraint bytes either way. */
      case SSH2_AGENTC_ADD_IDENTITY: {
        /*
         * Add to the list and return SSH_AGENT_SUCCESS, or
         * SSH_AGENT_FAILURE if the key was malformed.
         */
        ssh2_userkey *key = NULL;
        ptrlen algpl;
        const ssh_keyalg *alg;
        kar_rules *key_dest = NULL;    /* KiTTY: ssh-add -h */

        pageant_client_log(pc, reqid, "request: SSH2_AGENTC_ADD_IDENTITY");

        if (kageant_mutation_blocked(KAGEANT_MUT_ADD, NULL)) {
            fail("adding keys over IPC is blocked by kageant policy");
            goto add2_cleanup;   /* key is NULL here */
        }

        algpl = get_string(msg);

        key = snew(ssh2_userkey);
        key->key = NULL;
        key->comment = NULL;
        alg = find_pubkey_alg_len(algpl);
        if (!alg) {
            fail("algorithm unknown");
            goto add2_cleanup;
        }
        /* KiTTY: a security key this agent could never sign with (no
         * webauthn.dll: Windows before 10 1903) is refused, not held */
        if (ssh_keyalg_is_sk_based(alg) && !sk_assert_provider) {
            fail("security keys require Windows 10 1903 or later "
                 "(webauthn.dll)");
            goto add2_cleanup;
        }

        key->key = ssh_key_new_priv_openssh(alg, msg);

        if (!key->key) {
            fail("key setup failed");
            goto add2_cleanup;
        }

        key->comment = mkstr(get_string(msg));

        if (get_err(msg)) {
            fail("unable to decode request");
            goto add2_cleanup;
        }

        /* KiTTY: any bytes after the comment are per-key constraints. Parse
         * them - do not leave them unread (that is the accept-and-ignore bug).
         * Lifetime, confirm and destinations are captured here and applied
         * after the key is added; unknown constraints stay refused rather
         * than pretended. */
        unsigned key_lifetime = 0;
        bool key_confirm = false;
        while (get_avail(msg) > 0) {
            unsigned char ctype = get_byte(msg);
            if (ctype == SSH_AGENT_CONSTRAIN_LIFETIME) {
                key_lifetime = get_uint32(msg);
            } else if (ctype == SSH_AGENT_CONSTRAIN_CONFIRM) {
                key_confirm = true;   /* ssh-add -c */
            } else if (ctype == SSH_AGENT_CONSTRAIN_EXTENSION) {
                /* KiTTY: restrict-destination-v00@openssh.com (ssh-add -h),
                 * checked as OpenSSH checks it; every other extension
                 * stays refused. */
                ptrlen ctname = get_string(msg);
                const char *derr = "";
                if (get_err(msg))
                    break;            /* reported below */
                /* KiTTY: sk-provider@openssh.com names the middleware
                 * ssh-add would load ("internal" on Windows): kageant
                 * signs through webauthn.dll whatever it names. Only for
                 * a security key; the value goes to the client log. */
                if (ptrlen_eq_string(ctname, "sk-provider@openssh.com")) {
                    ptrlen prov = get_string(msg);
                    if (get_err(msg))
                        break;        /* reported below */
                    if (!ssh_keyalg_is_sk_based(alg)) {
                        fail("sk-provider constraint on a key that is not a "
                             "security key");
                        goto add2_cleanup;
                    }
                    pageant_client_log(pc, reqid, "sk-provider \"%.*s\" "
                                       "ignored: kageant signs through "
                                       "Windows", PTRLEN_PRINTF(prov));
                    continue;
                }
                if (!ptrlen_eq_string(ctname, KAR_EXT_NAME)) {
                    fail("this key constraint is not supported by kageant");
                    goto add2_cleanup;
                }
                if (key_dest) {
                    fail("restrict-destination given twice");
                    goto add2_cleanup;
                }
                key_dest = kar_parse_constraint(msg, &derr);
                if (!key_dest) {
                    fail("restrict-destination refused: %s", derr);
                    goto add2_cleanup;
                }
            } else {
                fail("this key constraint is not supported by kageant");
                goto add2_cleanup;
            }
        }
        if (get_err(msg)) {
            fail("unable to decode key constraints");
            goto add2_cleanup;
        }
        /* KiTTY: a damaged rule file is never written over from here - the
         * user replaces it in kageant's rule editor */
        if (key_dest && kar_store_get()->damaged) {
            fail("restrict-destination refused: the rule file is damaged");
            goto add2_cleanup;
        }

        /* This packet contains a clear SSH-2 private key. Once decoded into
         * owned key objects, wipe the transport/request copy immediately; do
         * not wait for connection teardown or allocator reuse. */
        smemclr((void *)msgpl.ptr, msgpl.len);

        if (!pc->suppress_logging) {
            char *fingerprint = ssh2_fingerprint(key->key, SSH_FPTYPE_DEFAULT);
            pageant_client_log(pc, reqid, "submitted key: %s %s",
                               fingerprint, key->comment);
            sfree(fingerprint);
        }

        /* KiTTY: a re-add of an already-loaded key with constraints is a
         * constraint UPDATE, not the plain-duplicate no-op: ssh-add -t on
         * a loaded key resets its clock (OpenSSH semantics). Only a
         * constraint-free duplicate keeps the old failure reply. */
        bool k_added = pageant_add_ssh2_key(key);
        bool k_present = k_added;
        if (!k_added && (key_lifetime || key_confirm || key_dest)) {
            strbuf *chk = makeblob2full(key->key);
            k_present = findpubkey2(ptrlen_from_strbuf(chk)) != NULL;
            strbuf_free(chk);
        }
        if (k_present) {
            /* KiTTY: apply the per-key constraints to the key now in the
             * tree, identified by the same blob the delete-by-blob path
             * matches on (full_pub via makeblob2full - correct for
             * certificate keys too). */
            strbuf *pb = makeblob2full(key->key);
            /* Lifetime (ssh-add -t): the frontend arms a timer that removes
             * the key when it expires. Called even with no lifetime: 0
             * CLEARS a stale entry, so a plain re-add of a key that had -t
             * does not inherit it. */
            if (kageant_key_lifetime_hook)
                kageant_key_lifetime_hook(ptrlen_from_strbuf(pb),
                                          key_lifetime);
            /* KiTTY: ssh-add -h - the key's links in the rule store are
             * replaced by these destinations; a re-add without -h keeps
             * them. Filed by fingerprint, so the rules follow
             * the key however it is added later. Before the notice below,
             * whose record carries them. */
            if (key_dest) {
                PageantPublicKey *rpub = findpubkey2(ptrlen_from_strbuf(pb));
                ptrlen rblob = rpub ? rpub->sort.full_pub
                                    : ptrlen_from_strbuf(pb);
                char *rfp = kar_key_fp(rblob);
                /* the rule keeps where it came from - the program
                 * behind the request and the time; its host keys are the
                 * ones that program looked up */
                kar_origin origin;
                origin.kind = KAR_ORIGIN_PROGRAM;
                origin.program = kageant_req_path_hook ?
                    kageant_req_path_hook(pageant_external_pid) : NULL;
                origin.when = (uint64_t)time(NULL);
                kar_store_set_key_rules(
                    kar_store_get(), rfp,
                    rpub && rpub->comment ? rpub->comment : key->comment,
                    rblob, key_dest, &origin);
                kar_origin_free(&origin);
                sfree(rfp);
                if (kageant_rules_changed_hook)
                    kageant_rules_changed_hook();
            }
            /* Confirm-on-use (ssh-add -c), or the comment convention -
             * either sets the real per-key flag. Sticky: a plain re-add
             * does not clear a flag the user set. */
            {
                PageantPublicKey *cpub = findpubkey2(ptrlen_from_strbuf(pb));
                if (cpub && (key_confirm ||
                             (kageant_comment_confirm_hook && cpub->comment &&
                              kageant_comment_confirm_hook(cpub->comment))) &&
                    priv_confirm(cpub) < 1)
                    priv_set_confirm(cpub, 1);   /* raise to click, never lower Hello */
                /* KiTTY: the key set just changed over an external
                 * transport - tell the user (a notice, never a prompt). */
                if (pageant_external_request &&
                    kageant_mutation_notice_hook) {
                    /* the STORED key's blob, as the sign record's fp */
                    char *afp = ssh2_fingerprint_blob(
                        cpub ? cpub->sort.full_pub : ptrlen_from_strbuf(pb),
                        SSH_FPTYPE_SHA256);
                    kageant_mutation_notice_hook(
                        KAGEANT_MUT_ADD,
                        cpub && cpub->comment ? cpub->comment : NULL, afp);
                    sfree(afp);
                }
            }
            strbuf_free(pb);
            keylist_update();
            put_byte(sb, SSH_AGENT_SUCCESS);

            pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS");
        } else {
            fail("key already present");
        }

      add2_cleanup:
        if (key_dest)
            kar_rules_free(key_dest);
        if (key) {
            if (key->key)
                ssh_key_free(key->key);
            if (key->comment) {
                smemclr(key->comment, strlen(key->comment));
                sfree(key->comment);
            }
            smemclr(key, sizeof(*key));
            sfree(key);
        }
        break;
      }
      case SSH1_AGENTC_REMOVE_RSA_IDENTITY: {
        /*
         * Remove from the list and return SSH_AGENT_SUCCESS, or
         * perhaps SSH_AGENT_FAILURE if it wasn't in the list to
         * start with.
         */
        RSAKey reqkey;
        PageantPublicKey *pub;

        pageant_client_log(pc, reqid,
                           "request: SSH1_AGENTC_REMOVE_RSA_IDENTITY");

        memset(&reqkey, 0, sizeof(reqkey));
        get_rsa_ssh1_pub(msg, &reqkey, RSA_SSH1_EXPONENT_FIRST);

        if (get_err(msg)) {
            fail("unable to decode request");
            freersakey(&reqkey);
            goto responded;
        }

        if (!pc->suppress_logging) {
            char *fingerprint;
            reqkey.comment = NULL;
            fingerprint = rsa_ssh1_fingerprint(&reqkey);
            pageant_client_log(pc, reqid, "unwanted key: %s", fingerprint);
            sfree(fingerprint);
        }

        if (pageant_external_request && kageant_ipc_blocked_hook) {
            char *bfp;
            bool blocked;
            reqkey.comment = NULL;
            bfp = rsa_ssh1_fingerprint(&reqkey);
            blocked = kageant_mutation_blocked(KAGEANT_MUT_REMOVE, bfp);
            sfree(bfp);
            if (blocked) {
                freersakey(&reqkey);
                fail("removing keys over IPC is blocked by kageant policy");
                goto responded;
            }
        }
        pub = findpubkey1(&reqkey);
        char *rfp1 = kitty_rsa1_record_fp(&reqkey);   /* KiTTY */
        freersakey(&reqkey);
        if (pub) {
            pageant_client_log(pc, reqid, "found with comment: %s",
                               pub->comment);

            /* KiTTY: reported as an SSH-2 remove is */
            if (pageant_external_request && kageant_mutation_notice_hook)
                kageant_mutation_notice_hook(KAGEANT_MUT_REMOVE, pub->comment,
                                             rfp1);
            del_pubkey(pub);
            pk_pub_free(pub); /* KiTTY: purge puborder BEFORE the list
                               * refresh walks it (assert pageant.c:415) */
            keylist_update();
            put_byte(sb, SSH_AGENT_SUCCESS);

            pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS");
        } else {
            fail("key not found");
        }
        sfree(rfp1);
        break;
      }
      case SSH2_AGENTC_REMOVE_IDENTITY: {
        /*
         * Remove from the list and return SSH_AGENT_SUCCESS, or
         * perhaps SSH_AGENT_FAILURE if it wasn't in the list to
         * start with.
         */
        PageantPublicKey *pub;
        ptrlen blob;

        pageant_client_log(pc, reqid, "request: SSH2_AGENTC_REMOVE_IDENTITY");

        blob = get_string(msg);

        if (get_err(msg)) {
            fail("unable to decode request");
            goto responded;
        }

        if (pageant_external_request && kageant_ipc_blocked_hook) {
            char *bfp = ssh2_fingerprint_blob(blob, SSH_FPTYPE_SHA256);
            bool blocked = kageant_mutation_blocked(KAGEANT_MUT_REMOVE, bfp);
            sfree(bfp);
            if (blocked) {
                fail("removing keys over IPC is blocked by kageant policy");
                goto responded;
            }
        }

        if (!pc->suppress_logging) {
            char *fingerprint = ssh2_double_fingerprint_blob(
                blob, SSH_FPTYPE_DEFAULT);
            pageant_client_log(pc, reqid, "unwanted key: %s", fingerprint);
            sfree(fingerprint);
        }

        pub = findpubkey2(blob);
        if (!pub) {
            /* KiTTY: removed at the forwarding target that holds it, the
             * destination rules and the block settings as for kageant's
             * own keys (checked above and here) */
            if (pageant_external_request && fwd_active()) {
                const char *fwhy;
                char *frule;
                if (!restrict_allows(pc->info, blob, NULL, NULL, &fwhy,
                                     &frule, NULL)) {
                    char *rfp = kar_key_fp(blob);
                    restricted_refusal(pc, reqid, sb, failure_type, rfp,
                                       NULL, "remove-refused", fwhy, frule);
                    sfree(rfp);
                    sfree(frule);
                    goto responded;
                }
                strbuf_free(sb);
                return fwdop_new(pc, reqid, type, blob, make_ptrlen(NULL, 0),
                                 failure_type);
            }
            fail("key not found");
            goto responded;
        }

        /* KiTTY: a restricted key this connection may not use is not
         * removed through it either (OpenSSH's identity_permitted) */
        if (pageant_external_request) {
            const char *rwhy;
            char *rrule;
            if (!restrict_allows(pc->info, pub->sort.full_pub, NULL, NULL,
                                 &rwhy, &rrule, NULL)) {
                char *rfp = kar_key_fp(pub->sort.full_pub);
                restricted_refusal(pc, reqid, sb, failure_type, rfp,
                                   pub->comment, "remove-refused", rwhy,
                                   rrule);
                sfree(rfp);
                sfree(rrule);
                goto responded;
            }
        }

        pageant_client_log(pc, reqid, "found with comment: %s", pub->comment);

        if (pageant_external_request && kageant_mutation_notice_hook) {
            char *rfp = ssh2_fingerprint_blob(pub->sort.full_pub,
                                              SSH_FPTYPE_SHA256);
            kageant_mutation_notice_hook(KAGEANT_MUT_REMOVE, pub->comment,
                                         rfp);
            sfree(rfp);
        }
        del_pubkey(pub);
        pk_pub_free(pub); /* KiTTY: purge puborder BEFORE the list
                           * refresh walks it (assert pageant.c:415) */
        if (kageant_key_lifetime_hook)   /* KiTTY: drop any pending -t */
            kageant_key_lifetime_hook(blob, 0);
        keylist_update();
        put_byte(sb, SSH_AGENT_SUCCESS);

        pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS");
        break;
      }
      case SSH1_AGENTC_REMOVE_ALL_RSA_IDENTITIES: {
        /*
         * Remove all SSH-1 keys. Always returns success.
         */
        pageant_client_log(pc, reqid,
                           "request: SSH1_AGENTC_REMOVE_ALL_RSA_IDENTITIES");

        if (kageant_mutation_blocked(KAGEANT_MUT_REMOVE_ALL, NULL)) {
            fail("removing keys over IPC is blocked by kageant policy");
            goto responded;
        }

        remove_all_keys(1);
        if (pageant_external_request && kageant_mutation_notice_hook)
            kageant_mutation_notice_hook(KAGEANT_MUT_REMOVE_ALL, NULL, NULL);
        keylist_update();

        put_byte(sb, SSH_AGENT_SUCCESS);

        pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS");
        break;
      }
      case SSH2_AGENTC_REMOVE_ALL_IDENTITIES: {
        /*
         * Remove all SSH-2 keys. Always returns success.
         */
        pageant_client_log(pc, reqid,
                           "request: SSH2_AGENTC_REMOVE_ALL_IDENTITIES");

        if (kageant_mutation_blocked(KAGEANT_MUT_REMOVE_ALL, NULL)) {
            fail("removing keys over IPC is blocked by kageant policy");
            goto responded;
        }

        if (pageant_external_request && kageant_before_remove_all_hook)
            kageant_before_remove_all_hook();   /* KiTTY: the notice's hint */
        remove_all_keys(2);
        if (kageant_key_lifetime_hook)   /* KiTTY: drop every pending -t */
            kageant_key_lifetime_hook(make_ptrlen(NULL, 0), 0);
        if (pageant_external_request && kageant_mutation_notice_hook)
            kageant_mutation_notice_hook(KAGEANT_MUT_REMOVE_ALL, NULL, NULL);
        keylist_update();

        /* KiTTY: and at every forwarding target, the answer after them */
        if (pageant_external_request && fwd_active()) {
            strbuf_free(sb);
            return fwdop_new(pc, reqid, type, make_ptrlen(NULL, 0),
                             make_ptrlen(NULL, 0), failure_type);
        }

        put_byte(sb, SSH_AGENT_SUCCESS);

        pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS");
        break;
      }
      case SSH2_AGENTC_EXTENSION: {
        enum Extension exttype = EXT_UNKNOWN;
        ptrlen extname = get_string(msg);
        pageant_client_log(pc, reqid,
                           "request: SSH2_AGENTC_EXTENSION \"%.*s\"",
                           PTRLEN_PRINTF(extname));

        for (size_t i = 0; i < lenof(extension_names); i++)
            if (ptrlen_eq_ptrlen(extname, extension_names[i])) {
                /* KiTTY: to a program over the pipe or WM_COPYDATA,
                 * PuTTY's list-extended, reencrypt and reencrypt-all are
                 * unknown names (kar_ext_local_only): the plain
                 * SSH_AGENT_FAILURE below */
                if (ext_hidden_from(pc, i))
                    break;
                exttype = i;

                /*
                 * For SSH_AGENTC_EXTENSION requests, the message
                 * code SSH_AGENT_FAILURE is reserved for "I don't
                 * recognise this extension name at all". For any
                 * other kind of failure while processing an
                 * extension we _do_ recognise, we must switch to
                 * returning a different failure code, with
                 * semantics "I understood the extension name, but
                 * something else went wrong".
                 */
                failure_type = SSH_AGENT_EXTENSION_FAILURE;
                break;
            }

        switch (exttype) {
          case EXT_UNKNOWN:
            fail("unrecognised extension name '%.*s'",
                 PTRLEN_PRINTF(extname));
            break;

          case EXT_QUERY:
            /* Standard request to list the supported extensions. KiTTY: in
             * RFC 9987's format (5.8.1), as OpenSSH answers it - upstream
             * sends SSH_AGENT_SUCCESS + names, and nothing in this tree
             * reads that reply. */
            put_byte(sb, SSH_AGENT_EXTENSION_RESPONSE);
            put_stringpl(sb, extension_names[EXT_QUERY]);
            for (size_t i = 0; i < lenof(extension_names); i++)
                if (!ext_hidden_from(pc, i))    /* KiTTY */
                    put_stringpl(sb, extension_names[i]);
            pageant_client_log(pc, reqid,
                               "reply: SSH_AGENT_EXTENSION_RESPONSE + names");
            break;

          case EXT_ADD_PPK: {
            ptrlen keyfile = get_string(msg);

            if (get_err(msg)) {
                fail("unable to decode request");
                goto responded;
            }

            /* KiTTY: a forwarded agent adds no key (SSH_AGENT_EXTENSION_
             * FAILURE: the name is known) */
            if (kageant_fwd_change_refused(pc, KAGEANT_MUT_ADD, NULL)) {
                fail(KAGEANT_FWD_REFUSED_TEXT);
                goto responded;
            }

            if (kageant_mutation_blocked(KAGEANT_MUT_ADD, NULL)) {
                fail("adding keys over IPC is blocked by kageant policy");
                goto responded;
            }

            strbuf *base_pub = NULL;
            strbuf *full_pub = NULL;
            BinarySource src[1];
            const char *error;

            full_pub = strbuf_new();
            char *comment;

            BinarySource_BARE_INIT_PL(src, keyfile);
            if (!ppk_loadpub_s(src, NULL, BinarySink_UPCAST(full_pub),
                               &comment, &error)) {
                fail("failed to extract public key blob: %s", error);
                goto add_ppk_cleanup;
            }

            if (!pc->suppress_logging) {
                char *fingerprint = ssh2_double_fingerprint_blob(
                    ptrlen_from_strbuf(full_pub), SSH_FPTYPE_DEFAULT);
                pageant_client_log(pc, reqid, "add-ppk: %s %s",
                                   fingerprint, comment);
                sfree(fingerprint);
            }

            BinarySource_BARE_INIT_PL(src, keyfile);
            bool encrypted = ppk_encrypted_s(src, NULL);

            if (!encrypted) {
                /* If the key isn't encrypted, then we should just
                 * load and add it in the obvious way. */
                BinarySource_BARE_INIT_PL(src, keyfile);
                ssh2_userkey *skey = ppk_load_s(src, NULL, &error);
                if (!skey) {
                    fail("failed to decode private key: %s", error);
                } else {
                    if (pageant_add_ssh2_key(skey)) {
                        /* KiTTY: honour the comment convention here too,
                         * keyed exactly like the ADD_IDENTITY path. */
                        strbuf *cb = makeblob2full(skey->key);
                        kageant_arm_comment_confirm(ptrlen_from_strbuf(cb));
                        /* KiTTY: reported as ADD_IDENTITY's add is */
                        if (pageant_external_request &&
                            kageant_mutation_notice_hook) {
                            char *afp = ssh2_fingerprint_blob(
                                ptrlen_from_strbuf(cb), SSH_FPTYPE_SHA256);
                            kageant_mutation_notice_hook(
                                KAGEANT_MUT_ADD, skey->comment, afp);
                            sfree(afp);
                        }
                        strbuf_free(cb);
                        keylist_update();
                        put_byte(sb, SSH_AGENT_SUCCESS);

                        pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS"
                                           " (loaded unencrypted PPK)");
                    } else {
                        fail("key already present");
                    }
                    if (skey->key)
                        ssh_key_free(skey->key);
                    if (skey->comment)
                        sfree(skey->comment);
                    sfree(skey);
                }
                goto add_ppk_cleanup;
            }

            PageantPublicKeySort sort;
            sort.priv.ssh_version = 2;
            sort.full_pub = ptrlen_from_strbuf(full_pub);
            base_pub = make_base_pub_2(&sort);

            pageant_add_ssh2_key_encrypted(sort, comment, keyfile);
            /* KiTTY: and on the deferred/encrypted add path. */
            kageant_arm_comment_confirm(ptrlen_from_strbuf(full_pub));
            /* KiTTY: reported as ADD_IDENTITY's add is */
            if (pageant_external_request && kageant_mutation_notice_hook) {
                char *afp = ssh2_fingerprint_blob(
                    ptrlen_from_strbuf(full_pub), SSH_FPTYPE_SHA256);
                kageant_mutation_notice_hook(KAGEANT_MUT_ADD, comment, afp);
                sfree(afp);
            }
            keylist_update();
            put_byte(sb, SSH_AGENT_SUCCESS);
            pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS");

          add_ppk_cleanup:
            if (full_pub)
                strbuf_free(full_pub);
            if (base_pub)
                strbuf_free(base_pub);
            sfree(comment);
            break;
          }

          case EXT_REENCRYPT: {
            /*
             * Re-encrypt a single key, in the sense of deleting
             * its unencrypted copy, returning it to the state of
             * only having the encrypted PPK form stored, so that
             * the next attempt to use it will have to re-prompt
             * for the passphrase.
             */
            ptrlen blob = get_string(msg);

            if (get_err(msg)) {
                fail("unable to decode request");
                goto responded;
            }

            if (!pc->suppress_logging) {
                char *fingerprint = ssh2_double_fingerprint_blob(
                    blob, SSH_FPTYPE_DEFAULT);
                pageant_client_log(pc, reqid, "key to re-encrypt: %s",
                                   fingerprint);
                sfree(fingerprint);
            }

            PageantPublicKey *pub = findpubkey2(blob);
            if (!pub) {
                fail("key not found");
                goto responded;
            }

            pageant_client_log(pc, reqid,
                               "found with comment: %s", pub->comment);

            bool reenc_ok = reencrypt_key(pub);
            if (!reenc_ok) {
                fail("this key couldn't be re-encrypted");
                goto responded;
            }

            keylist_update();
            put_byte(sb, SSH_AGENT_SUCCESS);
            pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS");
            break;
          }

          case EXT_REENCRYPT_ALL: {
            /*
             * Re-encrypt all keys that have an encrypted form
             * stored. Usually, returns success, but with a uint32
             * appended indicating how many keys remain
             * unencrypted. The exception is if there is at least
             * one key in the agent and _no_ key was successfully
             * re-encrypted; in that situation we've done nothing,
             * and the client didn't _want_ us to do nothing, so
             * we return failure.
             *
             * (Rationale: the 'failure' message ought to be
             * atomic, that is, you shouldn't return failure
             * having made a state change.)
             */
            unsigned nfailures = 0, nsuccesses = 0;
            PageantPublicKey *pub;

            for (int i = 0; (pub = index234(pubkeytree, i)) != NULL; i++) {
                if (reencrypt_key(pub))
                    nsuccesses++;
                else
                    nfailures++;
            }
            if (nsuccesses == 0 && nfailures > 0) {
                fail("no key could be re-encrypted");
            } else {
                keylist_update();
                put_byte(sb, SSH_AGENT_SUCCESS);
                put_uint32(sb, nfailures);
                pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS "
                                   "(%u keys re-encrypted, %u failures)",
                                   nsuccesses, nfailures);
            }
            break;
          }

          case EXT_SESSION_BIND: {
            /*
             * KiTTY: session-bind@openssh.com (OpenSSH's PROTOCOL.agent):
             * the client names the server it completed key exchange with
             * - its host key, the session id, the server's signature over
             * that id - and whether it binds this connection for agent
             * forwarding. The signature is verified and the binding kept
             * with the connection, as OpenSSH's agent does: a session id
             * once per connection (an identical repeat is a success),
             * nothing after a binding for a login, at most
             * KAGEANT_MAX_BINDINGS. kageant shows and logs the
             * destination, and the destination rules of a restricted key
             * (kitty_agentrestrict.c) decide by these verified host keys:
             * such a key is refused on a connection whose bind failed.
             */
            ptrlen hostkey = get_string(msg);
            ptrlen sid = get_string(msg);
            ptrlen sig = get_string(msg);
            bool forwarding = get_bool(msg);
            PageantClientInfo *info = pc->info;
            const char *why;

            /* KiTTY: never over window messages (WM_COPYDATA). Every such
             * request shares one client, so a binding would apply to the
             * later requests of other programs. Refused before anything is
             * recorded with that client. */
            if (pageant_external_wmcd) {
                fail("session-bind: refused over window messages");
                goto responded;
            }

            /* KiTTY: attempted, whatever comes of it - a restricted key is
             * refused on a connection whose bind failed */
            info->bind_attempted = true;
            /* failed until it succeeds: every "goto responded" below is a
             * failed bind, the two successes put the old value back */
            bool was_failed = info->bind_failed;
            info->bind_failed = true;
            if (get_err(msg)) {
                fail("session-bind: unable to decode request");
                goto responded;
            }
            if (get_avail(msg)) {
                fail("session-bind: trailing data after the request");
                goto responded;
            }
            if ((why = session_bind_verify(hostkey, sid, sig)) != NULL) {
                fail("session-bind: %s", why);
                goto responded;
            }
            /* An identical repeat (same session id, host key and forwarding
             * flag) is answered with success and adds nothing, as
             * OpenSSH's agent does: a client that binds again after a
             * reconnect is no attack. Checked before "already bound for a
             * login", which would refuse it. The same id with another key
             * or flag stays refused below. */
            {
                bool same = false;
                for (size_t i = 0; i < info->nbindings; i++)
                    if (ptrlen_eq_ptrlen(
                            sid, ptrlen_from_strbuf(info->bindings[i].sid)) &&
                        ptrlen_eq_ptrlen(
                            hostkey,
                            ptrlen_from_strbuf(info->bindings[i].hostkey)) &&
                        info->bindings[i].forwarding == forwarding)
                        same = true;
                if (same) {
                    info->bind_failed = was_failed;
                    put_byte(sb, SSH_AGENT_SUCCESS);
                    pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS "
                                       "(a repeat of an identical binding)");
                    break;
                }
            }
            if (info->nbindings &&
                !info->bindings[info->nbindings - 1].forwarding) {
                fail("session-bind: the connection is already bound "
                     "for a login");
                goto responded;
            }
            for (size_t i = 0; i < info->nbindings; i++)
                if (ptrlen_eq_ptrlen(
                        sid, ptrlen_from_strbuf(info->bindings[i].sid))) {
                    fail("session-bind: session id already bound on "
                         "this connection");
                    goto responded;
                }
            if (info->nbindings >= KAGEANT_MAX_BINDINGS) {
                fail("session-bind: more than %d bindings on one "
                     "connection", KAGEANT_MAX_BINDINGS);
                goto responded;
            }

            PageantBinding *b = &info->bindings[info->nbindings++];
            b->hostkey = strbuf_dup(hostkey);
            b->sid = strbuf_dup(sid);
            b->sig = strbuf_dup(sig);
            b->forwarding = forwarding;
            b->host = NULL;
            b->port = 0;
            if (kageant_bind_hook)
                kageant_bind_hook(hostkey, forwarding, pageant_external_pid);

            info->bind_failed = was_failed;
            put_byte(sb, SSH_AGENT_SUCCESS);
            pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS "
                               "(session bound%s)",
                               forwarding ? " for forwarding" : "");
            break;
          }

          case EXT_WITHHELD_KEYS:
          case EXT_WITHHELD_KEYS_V01: {
            /*
             * KiTTY: withheld-keys-v00@kapper.net
             * (docs/PROTOCOL-AGENT-KAPPER.md): how many keys the key list
             * of this connection leaves out because of their destination
             * rules, for the client's note to the user. Only on a
             * connection bound for a login and for nothing else: a binding
             * for forwarding means the asker sits on a remote server,
             * which must not learn of keys for other servers. That answer
             * is SSH_AGENT_EXTENSION_FAILURE (RFC 9987 5.8): the name is
             * known, "query" lists it on every connection anyway. It
             * writes no refusal record: no key use was refused.
             */
            PageantClientInfo *info = pc->info;
            bool fwd = false;
            for (size_t i = 0; i < info->nbindings; i++)
                if (info->bindings[i].forwarding)
                    fwd = true;
            if (get_avail(msg) || !info->nbindings || fwd) {
                strbuf_clear(sb);
                put_byte(sb, SSH_AGENT_EXTENSION_FAILURE);
                pageant_client_log(pc, reqid, "reply: "
                                   "SSH_AGENT_EXTENSION_FAILURE "
                                   "(withheld-keys: %s)",
                                   get_avail(msg) ? "trailing data" :
                                   fwd ? "bound for forwarding" :
                                   "not bound");
                goto responded;
            }
            if (exttype == EXT_WITHHELD_KEYS) {
                unsigned long nw = withheld_count(info);
                put_byte(sb, SSH_AGENT_SUCCESS);
                put_uint32(sb, nw);
                pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS "
                                   "(%lu keys withheld)", nw);
                break;
            }
            /* KiTTY: v01 - the same count, plus whether known_hosts was
             * left unused while the list was made (a NUL byte in it) */
            withheld_kh_line = 0;
            withheld_kh_path = NULL;
            withheld_kh_chain = kkh_damaged_hook;
            kkh_damaged_hook = withheld_kh_seen;
            unsigned long nw1 = withheld_count(info);
            kkh_damaged_hook = withheld_kh_chain;
            withheld_kh_chain = NULL;
            put_byte(sb, SSH_AGENT_SUCCESS);
            put_uint32(sb, nw1);
            put_byte(sb, withheld_kh_line ? KITTY_AGENTBIND_WH_KH_NUL : 0);
            put_uint32(sb, withheld_kh_line);
            put_stringz(sb, withheld_kh_path ? withheld_kh_path : "");
            pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS "
                               "(%lu keys withheld%s)", nw1,
                               withheld_kh_line ? ", known_hosts not used" :
                               "");
            sfree(withheld_kh_path);
            withheld_kh_path = NULL;
            withheld_kh_line = 0;
            break;
          }

          case EXT_SESSION_BIND_HOST: {
            /*
             * KiTTY: session-bind-host-v00@kapper.net
             * (docs/PROTOCOL-AGENT-KAPPER.md): the name the client
             * connected to, sent right after its session-bind. Kept with
             * the last binding as the client's word, shown beside the
             * verified fingerprint. The name decides nothing. The port
             * is used only for a port condition in the Valid hosts of a
             * CA destination (kitty_agentrestrict.h). One name per
             * binding.
             */
            PageantClientInfo *info = pc->info;
            const char *why;
            char *host;
            unsigned port;
            if (!kar_parse_bind_host_port(msg, &host, &port, &why)) {
                fail("session-bind-host: %s", why);
                goto responded;
            }
            if (!info->nbindings) {
                sfree(host);
                fail("session-bind-host: the connection is not bound");
                goto responded;
            }
            if (info->bindings[info->nbindings - 1].host) {
                sfree(host);
                fail("session-bind-host: the binding has a host name "
                     "already");
                goto responded;
            }
            info->bindings[info->nbindings - 1].host = host;
            info->bindings[info->nbindings - 1].port = port;
            put_byte(sb, SSH_AGENT_SUCCESS);
            pageant_client_log(pc, reqid, "reply: SSH_AGENT_SUCCESS "
                               "(host name kept with the binding)");
            break;
          }

          case EXT_KEY_STATE: {
            /*
             * KiTTY: key-state-v00@kapper.net
             * (docs/PROTOCOL-AGENT-KAPPER.md): the LIST_EXTENDED_FLAG_*
             * bits of every SSH-2 key, or of the one key whose public blob
             * follows the name, in RFC 9987's reply format. The keys are
             * those the key list of this connection shows: a key it leaves
             * out has no entry, as a key the agent does not hold has none.
             * kitty.exe's reconnect wait reads its key's state here.
             */
            PageantClientInfo *kinfo =
                pageant_external_request ? pc->info : NULL;
            const char *kwhy;
            ptrlen kblob;
            bool kone;
            strbuf *kents;
            unsigned long nk = 0;

            if (!kar_parse_key_state(msg, &kone, &kblob, &kwhy)) {
                fail("key-state: %s", kwhy);
                goto responded;
            }
            kents = strbuf_new();
            for (size_t oi = 0; oi < puborder_n; oi++) {
                PageantPublicKey *kp = puborder[oi];
                if (kp->sort.priv.ssh_version != 2 ||
                    list_leaves_out(kinfo, kp, 2))
                    continue;
                if (kone && !ptrlen_eq_ptrlen(kp->sort.full_pub, kblob))
                    continue;
                put_stringpl(kents, kp->sort.full_pub);
                put_uint32(kents, key_state_flags(kp));
                nk++;
            }
            put_byte(sb, SSH_AGENT_EXTENSION_RESPONSE);
            put_stringpl(sb, extension_names[EXT_KEY_STATE]);
            put_uint32(sb, nk);
            put_datapl(sb, ptrlen_from_strbuf(kents));
            strbuf_free(kents);
            pageant_client_log(pc, reqid, "reply: "
                               "SSH_AGENT_EXTENSION_RESPONSE (%lu keys)",
                               nk);
            break;
          }

          case EXT_RULES_LIST: {
            /*
             * KiTTY: rules-list-v00@kapper.net (docs/PROTOCOL-AGENT-
             * KAPPER.md, kageant -l): every key of the rule store with its
             * rules as Key details lists them, then every SSH-2 key the
             * agent holds without rules. Refused on a connection bound for
             * forwarding: the rules name the user's servers.
             */
            kar_store *rst = kar_store_get();
            strbuf *rents;
            unsigned long rn = 0;
            if (get_avail(msg)) {
                fail("rules-list: trailing data after the request");
                goto responded;
            }
            if (conn_bound_forwarding(pc)) {
                fail("rules-list: refused on a connection bound for "
                     "forwarding");
                goto responded;
            }
            /* Only kageant's own command line (kageant -l) asks for this.
             * A forwarding client that sends no session-bind (PuTTY,
             * WinSCP, an older KiTTY) looks local, so the forwarding check
             * above misses its remote peer: the requester's program file
             * must be kageant's own, by the pid Windows reports for the
             * pipe. A request by window messages has no such pid. */
            if (pageant_external_request &&
                (pageant_external_wmcd || !kageant_requester_is_self_hook ||
                 !kageant_requester_is_self_hook(pageant_external_pid))) {
                fail("rules-list: only kageant's own command line may list "
                     "the rules");
                goto responded;
            }
            if (rst->damaged) {
                fail("rules-list: the rule file is damaged");
                goto responded;
            }
            rents = strbuf_new();
            for (size_t ri = 0; ri < rst->nkeys; ri++) {
                kar_skey *rk = &rst->keys[ri];
                size_t rcnt = 0;
                char *rlines = kar_store_dest_lines(rst, rk->fp, &rcnt);
                if (!rlines)
                    continue;
                put_stringz(rents, rk->fp);
                put_stringz(rents, rk->comment ? rk->comment : "");
                put_byte(rents, rk->blob && rk->blob->len &&
                         pageant_key_present_by_blob(
                             ptrlen_from_strbuf(rk->blob)) ? 1 : 0);
                put_stringz(rents, rlines);
                sfree(rlines);
                rn++;
            }
            for (size_t oi = 0; oi < puborder_n; oi++) {
                PageantPublicKey *rp = puborder[oi];
                char *rfp2;
                if (rp->sort.priv.ssh_version != 2)
                    continue;
                rfp2 = kar_key_fp(rp->sort.full_pub);
                if (!kar_store_restricted(rst, rfp2)) {
                    put_stringz(rents, rfp2);
                    put_stringz(rents, rp->comment ? rp->comment : "");
                    put_byte(rents, 1);
                    put_stringz(rents, "");
                    rn++;
                }
                sfree(rfp2);
            }
            put_byte(sb, SSH_AGENT_EXTENSION_RESPONSE);
            put_stringpl(sb, extension_names[EXT_RULES_LIST]);
            put_uint32(sb, rn);
            put_datapl(sb, ptrlen_from_strbuf(rents));
            strbuf_free(rents);
            pageant_client_log(pc, reqid, "reply: "
                               "SSH_AGENT_EXTENSION_RESPONSE (%lu keys)", rn);
            break;
          }

          case EXT_RULES_REMOVE: {
            /*
             * KiTTY: rules-remove-v00@kapper.net (kageant -R): every
             * destination rule of one key - given as its public blob or as
             * "SHA256:..." - removed from the rule store, loaded or not,
             * once the person at the desktop confirms it
             * (kageant_rules_remove_hook). The answer: 0 removed, 1 not
             * confirmed, 2 the key has no rules, 3 no such key. Refused on
             * a connection bound for forwarding.
             */
            kar_store *rst = kar_store_get();
            ptrlen kid = get_string(msg);
            char *rfp = NULL, *rcomment = NULL, *rlines;
            size_t rcnt = 0;
            unsigned rres;
            if (get_err(msg) || get_avail(msg)) {
                fail("rules-remove: the request does not decode");
                goto responded;
            }
            if (conn_bound_forwarding(pc)) {
                fail("rules-remove: refused on a connection bound for "
                     "forwarding");
                goto responded;
            }
            if (rst->damaged) {
                fail("rules-remove: the rule file is damaged");
                goto responded;
            }
            if (ptrlen_startswith(kid, PTRLEN_LITERAL("SHA256:"), NULL)) {
                for (size_t ri = 0; ri < rst->nkeys && !rfp; ri++)
                    if (fp_has_hash(rst->keys[ri].fp, kid))
                        rfp = dupstr(rst->keys[ri].fp);
                for (size_t oi = 0; oi < puborder_n && !rfp; oi++) {
                    PageantPublicKey *rp = puborder[oi];
                    char *f2;
                    if (rp->sort.priv.ssh_version != 2)
                        continue;
                    f2 = kar_key_fp(rp->sort.full_pub);
                    if (fp_has_hash(f2, kid))
                        rfp = f2;
                    else
                        sfree(f2);
                }
            } else if (kar_blob_valid(kid)) {
                rfp = kar_key_fp(kid);
            }
            if (!rfp) {
                rres = 3;
            } else if ((rlines = kar_store_dest_lines(rst, rfp, &rcnt))
                       == NULL) {
                rres = 2;
            } else {
                kar_skey *rk = kar_store_key(rst, rfp);
                unsigned long rpid = pageant_external_pid;
                rcomment = dupstr(rk && rk->comment ? rk->comment : "");
                int rok = kageant_rules_remove_hook ?
                    kageant_rules_remove_hook(rfp, rcomment, rlines, rpid) : 0;
                if (rok == 1) {
                    kar_store_unlink_key(rst, rfp);
                    kar_store_tidy(rst);
                    if (kageant_rules_changed_hook)
                        kageant_rules_changed_hook();
                    keylist_update();
                    rres = 0;
                } else {
                    rres = rok == 2 ? 4 : 1;   /* 4: no interactive desktop */
                }
                sfree(rlines);
            }
            put_byte(sb, SSH_AGENT_EXTENSION_RESPONSE);
            put_stringpl(sb, extension_names[EXT_RULES_REMOVE]);
            put_uint32(sb, rres);
            pageant_client_log(pc, reqid, "reply: "
                               "SSH_AGENT_EXTENSION_RESPONSE (rules-remove %u)",
                               rres);
            sfree(rfp);
            sfree(rcomment);
            break;
          }

          case EXT_LIST_EXTENDED: {
            /*
             * Return a key list like SSH2_AGENTC_REQUEST_IDENTITIES,
             * except that each key is annotated with extra
             * information such as whether it's currently encrypted.
             *
             * The return message type is AGENT_SUCCESS with auxiliary
             * data, which is more like other extension messages. I
             * think it would be confusing to reuse IDENTITIES_ANSWER
             * for a reply message with an incompatible format.
             */
            put_byte(sb, SSH_AGENT_SUCCESS);
            /* KiTTY: filtered as REQUEST_IDENTITIES is */
            list_keys_for(BinarySink_UPCAST(sb), 2, true,
                          pageant_external_request ? pc->info : NULL);

            pageant_client_log(pc, reqid,
                               "reply: SSH2_AGENT_SUCCESS + key list");
            if (!pc->suppress_logging) {
                int i;
                PageantPublicKey *pub;
                for (i = 0; NULL != (pub = pageant_nth_pubkey(2, i)); i++) {
                    char *fingerprint = ssh2_double_fingerprint_blob(
                        ptrlen_from_strbuf(pub->full_pub),
                        SSH_FPTYPE_DEFAULT);
                    pageant_client_log(pc, reqid, "returned key: %s %s",
                                       fingerprint, pub->comment);
                    sfree(fingerprint);
                }
            }
            break;
          }
        }
        break;
      }
      default:
        pageant_client_log(pc, reqid, "request: unknown message type %d",
                           type);
        fail("unrecognised message");
        break;
    }

#undef fail

  responded:;

    PageantImmOp *io = snew(PageantImmOp);
    io->pao.vt = &immop_vtable;
    io->pao.info = pc->info;
    io->pao.cr.prev = pc->info->head.prev;
    io->pao.cr.next = &pc->info->head;
    io->pao.cr.prev->next = io->pao.cr.next->prev = &io->pao.cr;
    io->pao.reqid = reqid;
    io->response = sb;
    io->crLine = 0;
    return &io->pao;
}

void pageant_handle_msg(PageantClient *pc, PageantClientRequestId *reqid,
                        ptrlen msgpl)
{
    PageantAsyncOp *pao = pageant_make_op(pc, reqid, msgpl);
    queue_toplevel_callback(pageant_async_op_callback, pao);
}

void pageant_init(void)
{
    pageant_local = true;
    pubkeytree = newtree234(pubkey_cmpfn);
    privkeytree = newtree234(privkey_cmpfn);
}

static PageantPublicKey *pageant_nth_pubkey(int ssh_version, int i)
{
    PageantPublicKey *pub = index234(
        pubkeytree, find_first_pubkey_for_version(ssh_version) + i);
    if (pub && pub->sort.priv.ssh_version == ssh_version)
        return pub;
    else
        return NULL;
}

bool pageant_delete_nth_ssh1_key(int i)
{
    PageantPublicKey *pub = del_pubkey_pos(
        find_first_pubkey_for_version(1) + i);
    if (!pub)
        return false;
    pk_pub_free(pub);
    return true;
}

/*
 * KiTTY: remove one SSH-2 key from THIS agent, identified by its public blob.
 *
 * The in-agent counterpart of pageant_delete_nth_ssh2_key() - same primitives,
 * different way of naming the key. Position is no good when the caller is
 * reacting to a drive disappearing: a client may have added or removed keys
 * since, so index N is no longer the key that was meant.
 *
 * NOT pageant_delete_key(): that is the CLIENT-side call, for a separate
 * process asking an agent to drop a key, and driving it from inside the agent
 * left pubkeytree and privkeytree inconsistent - "Public and private trees out
 * of sync!" on the next lookup. This mirrors what the REMOVE_IDENTITY request
 * handler does instead, which is the path that is known to keep both trees
 * straight.
 */
bool pageant_delete_ssh2_key_by_blob(ptrlen blob)
{
    PageantPublicKey *pub = findpubkey2(blob);
    if (!pub)
        return false;
    del_pubkey(pub);
    pk_pub_free(pub);
    if (kageant_key_lifetime_hook)   /* KiTTY: drop any pending -t */
        kageant_key_lifetime_hook(blob, 0);
    return true;
}

/* KiTTY: the SSH-1 twin of pageant_delete_ssh2_key_by_blob, for kageant's
 * startup-key check: blob is the exponent-first SSH-1 public blob that
 * makeblob1 / rsa1_loadpub_f produce. Same tree handling as the
 * SSH1_AGENTC_REMOVE_RSA_IDENTITY handler. */
bool pageant_delete_ssh1_key_by_blob(ptrlen blob)
{
    RSAKey rkey;
    BinarySource src[1];
    PageantPublicKey *pub;

    memset(&rkey, 0, sizeof(rkey));
    BinarySource_BARE_INIT_PL(src, blob);
    get_rsa_ssh1_pub(src, &rkey, RSA_SSH1_EXPONENT_FIRST);
    if (get_err(src)) {
        freersakey(&rkey);
        return false;
    }
    pub = findpubkey1(&rkey);
    freersakey(&rkey);
    if (!pub)
        return false;
    del_pubkey(pub);
    pk_pub_free(pub);
    return true;
}

char *pageant_key_comment_by_blob(ptrlen blob)
{
    PageantPublicKey *pub = findpubkey2(blob);
    if (!pub) {
        RSAKey rkey;
        BinarySource src[1];
        memset(&rkey, 0, sizeof(rkey));
        BinarySource_BARE_INIT_PL(src, blob);
        get_rsa_ssh1_pub(src, &rkey, RSA_SSH1_EXPONENT_FIRST);
        if (!get_err(src))
            pub = findpubkey1(&rkey);
        freersakey(&rkey);
    }
    return (pub && pub->comment) ? dupstr(pub->comment) : NULL;
}

/* KiTTY: is this SSH-2 key in the agent (the rule editor marks the keys
 * it lists that are not)? */
bool pageant_key_present_by_blob(ptrlen blob)
{
    return findpubkey2(blob) != NULL;
}

/* KiTTY: the per-key confirm-on-use flag (ssh-add -c / details checkbox /
 * comment convention). */
bool pageant_key_decrypted_by_blob(ptrlen blob)
{
    PageantPublicKey *pub = findpubkey2(blob);
    PageantPrivateKey *priv;
    if (!pub)
        return false;
    priv = pub_to_priv(pub);
    return priv->skey || priv->protected_skey;
}

int pageant_get_key_confirm(ptrlen blob)
{
    PageantPublicKey *pub = findpubkey2(blob);
    return pub ? priv_confirm(pub) : 0;
}

bool pageant_set_key_confirm(ptrlen blob, int mode)
{
    PageantPublicKey *pub = findpubkey2(blob);
    if (!pub)
        return false;
    if (mode < 0 || mode > 2)
        mode = 1;
    priv_set_confirm(pub, mode);   /* KiTTY: every identity of the key */
    return true;
}

bool pageant_delete_nth_ssh2_key(int i)
{
    PageantPublicKey *pub = del_pubkey_pos(
        find_first_pubkey_for_version(2) + i);
    if (!pub)
        return false;
    if (kageant_key_lifetime_hook)   /* KiTTY: drop any pending -t */
        kageant_key_lifetime_hook(pub->sort.full_pub, 0);
    pk_pub_free(pub);
    return true;
}

bool pageant_reencrypt_nth_ssh2_key(int i)
{
    PageantPublicKey *pub = index234(
        pubkeytree, find_first_pubkey_for_version(2) + i);
    if (!pub)
        return false;
    return reencrypt_key(pub);
}

/* KiTTY: re-encrypt by public blob, for the same reason as
 * pageant_delete_ssh2_key_by_blob above: the caller's list position and the
 * agent's can differ, and acting on the wrong key is the failure mode. */
bool pageant_reencrypt_ssh2_key_by_blob(ptrlen blob)
{
    PageantPublicKey *pub = findpubkey2(blob);
    if (!pub)
        return false;
    return reencrypt_key(pub);
}

/* KiTTY: is this key's unlock reserved for its asker right now (hknet/KiTTY#66)?
 * The idle re-encrypt leaves it alone until the reservation is used or
 * expires. */
bool pageant_key_reserved_by_blob(ptrlen blob)
{
    PageantPublicKey *pub = findpubkey2(blob);
    if (!pub)
        return false;
    return priv_reserved_for_other(pub_to_priv(pub), 0);   /* 0 is nobody's pid */
}

void pageant_delete_all(void)
{
    remove_all_keys(1);
    remove_all_keys(2);
}

/* KiTTY: every SSH-2 key that is decrypted right now AND could be
 * re-encrypted (has its encrypted file in memory) - the idle re-encrypt
 * timer's population. */
void pageant_foreach_decrypted_reencryptable(void (*fn)(ptrlen, void *),
                                             void *ctx)
{
    PageantPublicKey *pub;
    for (int i = 0; (pub = index234(pubkeytree, i)) != NULL; i++) {
        PageantPrivateKey *priv = pub_to_priv(pub);
        if (priv->sort.ssh_version == 2 && priv->encrypted_key_file &&
            (priv->skey || priv->protected_skey))
            fn(pub->sort.full_pub, ctx);
    }
}

void pageant_reencrypt_all(void)
{
    PageantPublicKey *pub;
    for (int i = 0; (pub = index234(pubkeytree, i)) != NULL; i++)
        reencrypt_key(pub);
}

/* ----------------------------------------------------------------------
 * The agent plug.
 */

/*
 * An extra coroutine macro, specific to this code which is consuming
 * 'const char *data'.
 */
#define crGetChar(c) do                                         \
    {                                                           \
        while (len == 0) {                                      \
            *crLine = __LINE__; return; case __LINE__:;         \
        }                                                       \
        len--;                                                  \
        char *consumed = (char *)data++;                        \
        (c) = (unsigned char)*consumed;                          \
        smemclr(consumed, 1);                                   \
    } while (0)

struct pageant_conn_queued_response {
    struct pageant_conn_queued_response *next, *prev;
    size_t req_index;      /* for indexing requests in log messages */
    strbuf *sb;
    PageantClientRequestId reqid;
};

struct pageant_conn_state {
    Socket *connsock;
    PageantListenerClient *plc;
    unsigned char lenbuf[4];
    /* KiTTY: the message being read, grown by the bytes received (at most
     * AGENT_MAX_MSGLEN), wiped and freed after each message. Was a fixed
     * AGENT_MAX_MSGLEN array per connection: 256 KB each. */
    strbuf *pktbuf;
    unsigned len, got;
    bool real_packet;
    size_t conn_index;     /* for indexing connections in log messages */
    size_t req_index;      /* for indexing requests in log messages */
    unsigned long client_pid;   /* KiTTY: best-effort peer pid (0 unknown) */
    int crLine;            /* for coroutine in pageant_conn_receive */
    /* KiTTY: answers written but not yet sent (sk_write's and the sent
     * callback's count) and requests read but not yet answered (pending:
     * pageant_handle_msg answers from a toplevel callback). Above
     * PAGEANT_CONN_BACKLOG_MAX or PAGEANT_CONN_PENDING_MAX the connection
     * is frozen and the unread rest of the data received is held (wiped
     * when freed) until the client has read enough. Was: every request
     * read and answered, the answers queued without limit (OpenSSH
     * bcb2b254). */
    size_t backlog, pending;
    bool frozen, in_receive;
    strbuf *held;

    struct pageant_conn_queued_response response_queue;

    PageantClient pc;
    Plug plug;
};

/* KiTTY: connections open at once, from every client of every listener.
 * Above the limit a new connection is closed at once, one log line per run
 * of refusals. */
#define PAGEANT_CONN_MAX 4096
/* KiTTY: unsent answers (bytes) and unanswered requests per connection
 * before kageant stops reading it */
#define PAGEANT_CONN_BACKLOG_MAX (256 * 1024)
#define PAGEANT_CONN_PENDING_MAX 32
static size_t pageant_conn_open;
static bool pageant_conn_refusal_logged;

static void pageant_conn_closing(Plug *plug, PlugCloseType type,
                                 const char *error_msg)
{
    struct pageant_conn_state *pc = container_of(
        plug, struct pageant_conn_state, plug);
    if (type != PLUGCLOSE_NORMAL)
        pageant_listener_client_log(pc->plc, "c#%"SIZEu": error: %s",
                                    pc->conn_index, error_msg);
    else
        pageant_listener_client_log(pc->plc, "c#%"SIZEu": connection closed",
                                    pc->conn_index);
    sk_close(pc->connsock);
    if (pc->pktbuf)                    /* KiTTY: a message cut off */
        strbuf_free(pc->pktbuf);
    if (pc->held)                      /* KiTTY: data held while frozen */
        strbuf_free(pc->held);
    pageant_conn_open--;               /* KiTTY */
    pageant_conn_refusal_logged = false;
    pageant_unregister_client(&pc->pc);
    smemclr(pc, sizeof(*pc));
    sfree(pc);
}

static void pageant_conn_receive(
    Plug *plug, int urgent, const char *data, size_t len);

/* KiTTY: a connection above one of its limits */
static bool pageant_conn_over(struct pageant_conn_state *pc)
{
    return pc->backlog > PAGEANT_CONN_BACKLOG_MAX ||
        pc->pending >= PAGEANT_CONN_PENDING_MAX;
}

/* KiTTY: below both limits a frozen connection is read again, the data
 * held first. From the sent callback and from the answer path, never from
 * inside pageant_conn_receive. */
static void pageant_conn_thaw(struct pageant_conn_state *pc)
{
    if (!pc->frozen || pc->in_receive || pageant_conn_over(pc))
        return;
    pc->frozen = false;
    if (pc->held) {
        strbuf *h = pc->held;
        pc->held = NULL;
        pageant_conn_receive(&pc->plug, 0, h->s, h->len);
        strbuf_free(h);
    }
    if (!pc->frozen)
        sk_set_frozen(pc->connsock, false);
}

/* KiTTY: the client has read answers. Inherited, this did nothing
 * ("clients will typically not send many requests"). */
static void pageant_conn_sent(Plug *plug, size_t bufsize)
{
    struct pageant_conn_state *pc = container_of(
        plug, struct pageant_conn_state, plug);

    pc->backlog = bufsize;
    pageant_conn_thaw(pc);
}

static void pageant_conn_log(PageantClient *pc, PageantClientRequestId *reqid,
                             const char *fmt, va_list ap)
{
    struct pageant_conn_state *pcs =
        container_of(pc, struct pageant_conn_state, pc);
    struct pageant_conn_queued_response *qr =
        container_of(reqid, struct pageant_conn_queued_response, reqid);

    char *formatted = dupvprintf(fmt, ap);
    pageant_listener_client_log(pcs->plc, "c#%"SIZEu",r#%"SIZEu": %s",
                                pcs->conn_index, qr->req_index, formatted);
    sfree(formatted);
}

static void pageant_conn_got_response(
    PageantClient *pc, PageantClientRequestId *reqid, ptrlen response)
{
    struct pageant_conn_state *pcs =
        container_of(pc, struct pageant_conn_state, pc);
    struct pageant_conn_queued_response *qr =
        container_of(reqid, struct pageant_conn_queued_response, reqid);

    qr->sb = strbuf_new_nm();
    put_stringpl(qr->sb, response);

    while (pcs->response_queue.next != &pcs->response_queue &&
           pcs->response_queue.next->sb) {
        qr = pcs->response_queue.next;
        pcs->backlog = sk_write(pcs->connsock, qr->sb->u, qr->sb->len);
        pcs->pending--;                /* KiTTY: backpressure */
        qr->next->prev = qr->prev;
        qr->prev->next = qr->next;
        strbuf_free(qr->sb);
        sfree(qr);
    }
    pageant_conn_thaw(pcs);            /* KiTTY */
}

static bool pageant_conn_ask_passphrase(
    PageantClient *pc, PageantClientDialogId *dlgid, const char *comment)
{
    struct pageant_conn_state *pcs =
        container_of(pc, struct pageant_conn_state, pc);
    return pageant_listener_client_ask_passphrase(pcs->plc, dlgid, comment);
}

static const PageantClientVtable pageant_connection_clientvt = {
    .log = pageant_conn_log,
    .got_response = pageant_conn_got_response,
    .ask_passphrase = pageant_conn_ask_passphrase,
};

static void pageant_conn_receive_cr(
    struct pageant_conn_state *pc, const char *data, size_t len)
{
    char c;

    crBegin(pc->crLine);

    while (len > 0) {
        /* KiTTY: too many answers unsent or requests unanswered - hold
         * the rest, stop reading */
        if (pageant_conn_over(pc)) {
            if (!pc->held)
                pc->held = strbuf_new_nm();
            put_data(pc->held, data, len);
            if (!pc->frozen) {
                pc->frozen = true;
                sk_set_frozen(pc->connsock, true);
            }
            crReturnV;
            continue;
        }
        pc->got = 0;
        while (pc->got < 4) {
            crGetChar(c);
            pc->lenbuf[pc->got++] = c;
        }

        pc->len = GET_32BIT_MSB_FIRST(pc->lenbuf);
        pc->got = 0;
        pc->real_packet = (pc->len < AGENT_MAX_MSGLEN-4);

        {
            struct pageant_conn_queued_response *qr =
                snew(struct pageant_conn_queued_response);
            qr->prev = pc->response_queue.prev;
            qr->next = &pc->response_queue;
            qr->prev->next = qr->next->prev = qr;
            qr->sb = NULL;
            qr->req_index = pc->req_index++;
            pc->pending++;             /* KiTTY: backpressure */
        }

        if (!pc->real_packet) {
            /*
             * Send failure immediately, before consuming the packet
             * data. That way we notify the client reasonably early
             * even if the data channel has just started spewing
             * nonsense.
             */
            pageant_client_log(&pc->pc, &pc->response_queue.prev->reqid,
                               "early reply: SSH_AGENT_FAILURE "
                               "(overlong message, length %u)", pc->len);
            if (kageant_refused_hook) {     /* KiTTY: the audit log */
                char *why = dupprintf("overlong message, length %u",
                                      pc->len);
                struct kageant_dest d;
                kageant_refused_hook(why, pc->client_pid,
                                     info_dest(pc->pc.info, &d));
                sfree(why);
            }
            static const unsigned char failure[] = { SSH_AGENT_FAILURE };
            pageant_conn_got_response(&pc->pc, &pc->response_queue.prev->reqid,
                                      make_ptrlen(failure, lenof(failure)));
        }

        if (pc->real_packet)
            pc->pktbuf = strbuf_new_nm();
        while (pc->got < pc->len) {
            crGetChar(c);
            if (pc->real_packet)
                put_byte(pc->pktbuf, c);
            pc->got++;
        }

        if (pc->real_packet) {
            /* KiTTY: the pipe is an external transport (also what the
             * Windows-OpenSSH integration serves) - mark the dispatch so
             * the mutation handlers can notify, and say who is asking. */
            pageant_external_request = true;
            pageant_external_pid = pc->client_pid;
            pageant_handle_msg(&pc->pc, &pc->response_queue.prev->reqid,
                               ptrlen_from_strbuf(pc->pktbuf));
            pageant_external_request = false;
            pageant_external_pid = 0;
            strbuf_free(pc->pktbuf);   /* KiTTY: wiped by strbuf_free */
            pc->pktbuf = NULL;
        }
    }

    crFinishV;
}

static void pageant_conn_receive(
    Plug *plug, int urgent, const char *data, size_t len)
{
    struct pageant_conn_state *pc = container_of(
        plug, struct pageant_conn_state, plug);
    pc->in_receive = true;
    pageant_conn_receive_cr(pc, data, len);
    pc->in_receive = false;
}

struct pageant_listen_state {
    Socket *listensock;
    PageantListenerClient *plc;
    size_t conn_index;     /* for indexing connections in log messages */

    Plug plug;
};

static void pageant_listen_closing(Plug *plug, PlugCloseType type,
                                   const char *error_msg)
{
    struct pageant_listen_state *pl = container_of(
        plug, struct pageant_listen_state, plug);
    if (type != PLUGCLOSE_NORMAL)
        pageant_listener_client_log(pl->plc, "listening socket: error: %s",
                                    error_msg);
    sk_close(pl->listensock);
    pl->listensock = NULL;
}

static const PlugVtable pageant_connection_plugvt = {
    .closing = pageant_conn_closing,
    .receive = pageant_conn_receive,
    .sent = pageant_conn_sent,
    .log = nullplug_log,
};

static int pageant_listen_accepting(Plug *plug,
                                    accept_fn_t constructor, accept_ctx_t ctx)
{
    struct pageant_listen_state *pl = container_of(
        plug, struct pageant_listen_state, plug);
    struct pageant_conn_state *pc;
    const char *err;
    SocketEndpointInfo *peerinfo;

    /* KiTTY: at most PAGEANT_CONN_MAX open at once. Nonzero: the listener
     * closes the new connection. */
    if (pageant_conn_open >= PAGEANT_CONN_MAX) {
        if (!pageant_conn_refusal_logged) {
            pageant_conn_refusal_logged = true;
            pageant_listener_client_log(
                pl->plc, "connection refused: %d connections open (limit). "
                "Further refusals are not logged until one closes.",
                PAGEANT_CONN_MAX);
        }
        return 1;
    }

    pc = snew(struct pageant_conn_state);
    pc->pktbuf = NULL;                 /* KiTTY */
    pc->backlog = pc->pending = 0;     /* KiTTY: backpressure */
    pc->frozen = pc->in_receive = false;
    pc->held = NULL;
    pc->plug.vt = &pageant_connection_plugvt;
    pc->pc.vt = &pageant_connection_clientvt;
    pc->plc = pl->plc;
    pc->response_queue.next = pc->response_queue.prev = &pc->response_queue;
    pc->conn_index = pl->conn_index++;
    pc->req_index = 0;
    pc->crLine = 0;

    pc->connsock = constructor(ctx, &pc->plug);
    if ((err = sk_socket_error(pc->connsock)) != NULL) {
        sk_close(pc->connsock);
        sfree(pc);
        return 1;
    }

    sk_set_frozen(pc->connsock, false);

    peerinfo = sk_peer_info(pc->connsock);
    pc->client_pid = 0;
    if (peerinfo && peerinfo->log_text) {
        /* KiTTY: the Windows named-pipe backend formats the client pid into
         * the log text ("process id %lu") and frees the info right after -
         * keep the pid for the mutation notices. */
        const char *pidtag = strstr(peerinfo->log_text, "process id ");
        if (pidtag)
            pc->client_pid = strtoul(pidtag + 11, NULL, 10);
        pageant_listener_client_log(pl->plc,
                                    "c#%"SIZEu": new connection from %s",
                                    pc->conn_index, peerinfo->log_text);
    } else {
        pageant_listener_client_log(pl->plc, "c#%"SIZEu": new connection",
                                    pc->conn_index);
    }
    sk_free_endpoint_info(peerinfo);

    /* KiTTY: Pipe clients - a program kageant does not serve is closed
     * before it can send a request (pageant.h) */
    if (kageant_accept_hook &&
        !kageant_accept_hook(pc->client_pid, (const void *)pl)) {
        sk_close(pc->connsock);
        sfree(pc);
        return 0;
    }

    pageant_register_client(&pc->pc);
    pageant_conn_open++;               /* KiTTY: down in pageant_conn_closing */

    return 0;
}

static const PlugVtable pageant_listener_plugvt = {
    .closing = pageant_listen_closing,
    .accepting = pageant_listen_accepting,
    .log = nullplug_log,
};

struct pageant_listen_state *pageant_listener_new(
    Plug **plug, PageantListenerClient *plc)
{
    struct pageant_listen_state *pl = snew(struct pageant_listen_state);
    pl->plug.vt = &pageant_listener_plugvt;
    pl->plc = plc;
    pl->listensock = NULL;
    pl->conn_index = 0;
    *plug = &pl->plug;
    return pl;
}

void pageant_listener_got_socket(struct pageant_listen_state *pl, Socket *sock)
{
    pl->listensock = sock;
}

void pageant_listener_free(struct pageant_listen_state *pl)
{
    if (pl->listensock)
        sk_close(pl->listensock);
    sfree(pl);
}

/* ----------------------------------------------------------------------
 * Code to perform agent operations either as a client, or within the
 * same process as the running agent.
 */

static tree234 *passphrases = NULL;

/*
 * KiTTY: the cached passphrases are held ENCRYPTED, and decrypted only for the
 * instant they are handed to a key-loading attempt.
 *
 * They exist so that adding several keys at once asks once. Holding them in the
 * clear for that convenience puts them in our working set, in any crash dump we
 * produce, and in the page file - the same objections that put the private keys
 * themselves behind CryptProtectMemory (kitty/kitty_protkey.c).
 * This uses the same pair of helpers and the same block padding.
 *
 * A cached entry is: [4-byte length][passphrase][padding], the whole thing
 * encrypted. Length first because the padding is not distinguishable from a
 * passphrase that happens to end in NULs.
 *
 * The protection is not absolute - anything that can debug this process can
 * read the plaintext during the window in which it is used - which is why it is
 * paired with a backstop that scrubs the cache outright (kageant's
 * TID_PASSPHRASE_CACHE). Deleting beats encrypting; this covers the interval
 * before the deleting happens.
 */
static unsigned char *pp_protect(const char *pp, size_t *outlen)
{
    size_t len = strlen(pp);
    size_t need = 4 + len;
    size_t padded = ((need + CRYPTPROTECTMEMORY_BLOCK_SIZE - 1) /
                     CRYPTPROTECTMEMORY_BLOCK_SIZE) *
                    CRYPTPROTECTMEMORY_BLOCK_SIZE;
    unsigned char *buf = snewn(padded, unsigned char);
    memset(buf, 0, padded);
    PUT_32BIT_MSB_FIRST(buf, (unsigned long)len);
    memcpy(buf + 4, pp, len);
    if (!pageant_protect_memory(buf, padded)) {
        smemclr(buf, padded);
        sfree(buf);
        return NULL;
    }
    *outlen = padded;
    return buf;
}

/* Decrypt into a fresh string, re-encrypt the stored copy immediately. The
 * caller owns the result and must smemclr+free it. */
static char *pp_unprotect(unsigned char *buf, size_t buflen)
{
    char *out = NULL;
    if (!buf || !pageant_unprotect_memory(buf, buflen))
        return NULL;
    {
        unsigned long len = GET_32BIT_MSB_FIRST(buf);
        if (len <= buflen - 4) {
            out = snewn(len + 1, char);
            memcpy(out, buf + 4, len);
            out[len] = '\0';
        }
    }
    if (!pageant_protect_memory(buf, buflen)) {
        /* Cannot re-protect: do not leave the plaintext lying in the cache. */
        smemclr(buf, buflen);
    }
    return out;
}

/* One cache entry. */
typedef struct CachedPassphrase {
    unsigned char *data;
    size_t len;
} CachedPassphrase;

typedef struct PageantInternalClient {
    strbuf *response;
    bool got_response;
    PageantClient pc;
} PageantInternalClient;

static void internal_client_got_response(
    PageantClient *pc, PageantClientRequestId *reqid, ptrlen response)
{
    PageantInternalClient *pic = container_of(pc, PageantInternalClient, pc);
    strbuf_clear(pic->response);
    put_datapl(pic->response, response);
    pic->got_response = true;
}

static bool internal_client_ask_passphrase(
    PageantClient *pc, PageantClientDialogId *dlgid, const char *comment)
{
    /* No delaying operations are permitted in this mode */
    return false;
}

static const PageantClientVtable internal_clientvt = {
    .log = NULL,
    .got_response = internal_client_got_response,
    .ask_passphrase = internal_client_ask_passphrase,
};

typedef struct PageantClientOp {
    strbuf *buf;
    bool request_made;
    BinarySink_DELEGATE_IMPLEMENTATION;
    BinarySource_IMPLEMENTATION;
} PageantClientOp;

static PageantClientOp *pageant_client_op_new(void)
{
    PageantClientOp *pco = snew(PageantClientOp);
    pco->buf = strbuf_new_for_agent_query();
    pco->request_made = false;
    BinarySink_DELEGATE_INIT(pco, pco->buf);
    BinarySource_INIT(pco, "", 0);
    return pco;
}

static void pageant_client_op_free(PageantClientOp *pco)
{
    if (pco->buf)
        strbuf_free(pco->buf);
    sfree(pco);
}

static unsigned pageant_client_op_query(PageantClientOp *pco)
{
    /* Since we use the same strbuf for the request and the response,
     * check by assertion that we aren't embarrassingly sending a
     * previous response back to the agent */
    assert(!pco->request_made);
    pco->request_made = true;

    if (!pageant_local) {
        void *response_raw;
        int resplen_raw;
        agent_query_synchronous(pco->buf, &response_raw, &resplen_raw);
        strbuf_clear(pco->buf);
        put_data(pco->buf, response_raw, resplen_raw);
        sfree(response_raw);

        /* The data coming back from agent_query_synchronous will have
         * its length field prepended. So we start by parsing it as an
         * SSH-formatted string, and then reinitialise our
         * BinarySource with the interior of that string. */
        BinarySource_INIT_PL(pco, ptrlen_from_strbuf(pco->buf));
        BinarySource_INIT_PL(pco, get_string(pco));
    } else {
        PageantInternalClient pic;
        PageantClientRequestId reqid;

        pic.pc.vt = &internal_clientvt;
        pic.pc.suppress_logging = true;
        pic.response = pco->buf;
        pic.got_response = false;
        pageant_register_client(&pic.pc);
        pic.pc.info->in_process = true;     /* KiTTY: kar_ext_local_only */

        assert(pco->buf->len > 4);
        PageantAsyncOp *pao = pageant_make_op(
            &pic.pc, &reqid, make_ptrlen(pco->buf->s + 4, pco->buf->len - 4));
        while (!pic.got_response)
            pageant_async_op_coroutine(pao);

        pageant_unregister_client(&pic.pc);

        BinarySource_INIT_PL(pco, ptrlen_from_strbuf(pco->buf));
    }

    /* Strip off and directly return the type byte, which every client
     * will need, to save a boilerplate get_byte at each call site */
    unsigned reply_type = get_byte(pco);
    if (get_err(pco))
        reply_type = 256;              /* out-of-range code */
    return reply_type;
}

/*
 * After processing a list of filenames, we want to forget the
 * passphrases.
 */
void pageant_forget_passphrases(void)
{
    if (!passphrases)                  /* in case we never set it up at all */
        return;

    while (count234(passphrases) > 0) {
        CachedPassphrase *cp = index234(passphrases, 0);
        if (cp->data) {
            smemclr(cp->data, cp->len);   /* the ENCRYPTED form, cleared anyway */
            sfree(cp->data);
        }
        delpos234(passphrases, 0);
        smemclr(cp, sizeof(*cp));
        sfree(cp);
    }
}

typedef struct KeyListEntry {
    ptrlen blob, comment;
    uint32_t flags;
} KeyListEntry;
typedef struct KeyList {
    strbuf *raw_data;
    KeyListEntry *keys;
    size_t nkeys;
    bool broken;
} KeyList;

static void keylist_free(KeyList *kl)
{
    sfree(kl->keys);
    strbuf_free(kl->raw_data);
    sfree(kl);
}

static PageantClientOp *pageant_request_keylist_1(void)
{
    PageantClientOp *pco = pageant_client_op_new();
    put_byte(pco, SSH1_AGENTC_REQUEST_RSA_IDENTITIES);
    if (pageant_client_op_query(pco) == SSH1_AGENT_RSA_IDENTITIES_ANSWER)
        return pco;
    pageant_client_op_free(pco);
    return NULL;
}

static PageantClientOp *pageant_request_keylist_2(void)
{
    PageantClientOp *pco = pageant_client_op_new();
    put_byte(pco, SSH2_AGENTC_REQUEST_IDENTITIES);
    if (pageant_client_op_query(pco) == SSH2_AGENT_IDENTITIES_ANSWER)
        return pco;
    pageant_client_op_free(pco);
    return NULL;
}

static PageantClientOp *pageant_request_keylist_extended(void)
{
    PageantClientOp *pco = pageant_client_op_new();
    put_byte(pco, SSH2_AGENTC_EXTENSION);
    put_stringpl(pco, extension_names[EXT_LIST_EXTENDED]);
    if (pageant_client_op_query(pco) == SSH_AGENT_SUCCESS)
        return pco;
    pageant_client_op_free(pco);
    return NULL;
}

static KeyList *pageant_get_keylist(unsigned ssh_version)
{
    PageantClientOp *pco;
    bool list_is_extended = false;

    if (ssh_version == 1) {
        pco = pageant_request_keylist_1();
    } else {
        if ((pco = pageant_request_keylist_extended()) != NULL)
            list_is_extended = true;
        else
            pco = pageant_request_keylist_2();
    }

    if (!pco)
        return NULL;

    KeyList *kl = snew(KeyList);
    kl->nkeys = get_uint32(pco);
    kl->keys = snewn(kl->nkeys, struct KeyListEntry);
    kl->broken = false;

    for (size_t i = 0; i < kl->nkeys && !get_err(pco); i++) {
        if (ssh_version == 1) {
            int bloblen = rsa_ssh1_public_blob_len(
                make_ptrlen(get_ptr(pco), get_avail(pco)));
            if (bloblen < 0) {
                kl->broken = true;
                bloblen = 0;
            }
            kl->keys[i].blob = get_data(pco, bloblen);
        } else {
            kl->keys[i].blob = get_string(pco);
        }
        kl->keys[i].comment = get_string(pco);

        if (list_is_extended) {
            ptrlen key_ext_info = get_string(pco);
            BinarySource src[1];
            BinarySource_BARE_INIT_PL(src, key_ext_info);

            kl->keys[i].flags = get_uint32(src);
        } else {
            kl->keys[i].flags = 0;
        }
    }

    if (get_err(pco))
        kl->broken = true;
    kl->raw_data = pco->buf;
    pco->buf = NULL;
    pageant_client_op_free(pco);
    return kl;
}

/* KiTTY: kageant -h on a second instance (pageant.h pageant_set_add_dest):
 * the constraint bytes appended to the next SSH-2 adds, NULL for none. */
static strbuf *pageant_add_dest = NULL;

void pageant_set_add_dest(const struct kar_rules *r)
{
    if (pageant_add_dest) {
        strbuf_free(pageant_add_dest);
        pageant_add_dest = NULL;
    }
    if (r) {
        pageant_add_dest = strbuf_new();
        put_byte(pageant_add_dest, SSH_AGENT_CONSTRAIN_EXTENSION);
        put_stringz(pageant_add_dest, KAR_EXT_NAME);
        kar_encode_constraint(BinarySink_UPCAST(pageant_add_dest), r);
    }
}

bool pageant_sk_keyfile_pub(const Filename *fn, BinarySink *blob)
{
    strbuf *b = strbuf_new();
    bool ok = key_type(fn) == SSH_KEYTYPE_OPENSSH_NEW &&
        import_openssh_new_pub(fn, BinarySink_UPCAST(b), NULL);

    if (ok) {
        BinarySource src[1];
        const ssh_keyalg *alg;
        BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(b));
        alg = find_pubkey_alg_len(get_string(src));
        ok = alg && ssh_keyalg_is_sk_based(alg);
    }
    if (ok && blob)
        put_datapl(blob, ptrlen_from_strbuf(b));
    strbuf_free(b);
    return ok;
}

bool pageant_keyfile_is_sk(const Filename *fn)
{
    char *algname = NULL;
    strbuf *pub;
    bool sk = false;
    if (pageant_sk_keyfile_pub(fn, NULL))
        return true;
    if (key_type(fn) != SSH_KEYTYPE_SSH2)
        return false;
    pub = strbuf_new();          /* the reader needs a sink */
    if (ppk_loadpub_f(fn, &algname, BinarySink_UPCAST(pub), NULL, NULL) &&
        algname) {
        const ssh_keyalg *alg = find_pubkey_alg(algname);
        sk = alg && ssh_keyalg_is_sk_based(alg);
    }
    sfree(algname);
    strbuf_free(pub);
    return sk;
}

int pageant_add_keyfile(Filename *filename, const char *passphrase,
                        char **retstr, bool add_encrypted)
{
    RSAKey *rkey = NULL;
    ssh2_userkey *skey = NULL;
    bool needs_pass;
    int ret;
    int attempts;
    char *comment;
    const char *this_passphrase;
    char *cached_plain = NULL;   /* KiTTY: decrypted cache entry, this attempt only */
    bool skip_cache_store = false;   /* KiTTY: it came FROM the cache */
    const char *error = NULL;
    int type;

    if (!passphrases) {
        passphrases = newtree234(NULL);
    }

    *retstr = NULL;

    type = key_type(filename);
    /* KiTTY: the OpenSSH key file of a FIDO security key is read here too.
     * It keeps no secret (the device holds it), so there is no encrypted
     * form to hold back: such a file is always added in the clear, its own
     * passphrase still prompted for. Other OpenSSH key files stay refused. */
    bool sk_file = pageant_sk_keyfile_pub(filename, NULL);
    if (sk_file)
        add_encrypted = false;
    if (!sk_file && type != SSH_KEYTYPE_SSH1 && type != SSH_KEYTYPE_SSH2) {
        *retstr = dupprintf("Couldn't load this key (%s)",
                            key_type_to_str(type));
        return PAGEANT_ACTION_FAILURE;
    }

    if (add_encrypted && type == SSH_KEYTYPE_SSH1) {
        *retstr = dupprintf("Can't add SSH-1 keys in encrypted form");
        return PAGEANT_ACTION_FAILURE;
    }

    /* KiTTY: destinations travel with the decrypted SSH-2 key only */
    if (pageant_add_dest && type == SSH_KEYTYPE_SSH1) {
        *retstr = dupstr("Destinations (-h) apply to SSH-2 keys only");
        return PAGEANT_ACTION_FAILURE;
    }
    if (pageant_add_dest && add_encrypted) {
        *retstr = dupstr("Destinations (-h) cannot be sent with a key added "
                         "encrypted (-encrypted) to a running kageant");
        return PAGEANT_ACTION_FAILURE;
    }

    /*
     * See if the key is already loaded (in the primary Pageant,
     * which may or may not be us).
     * KiTTY: not with destinations to send: the add again replaces the
     * key's rules, as ssh-add -h does.
     */
    if (!pageant_add_dest) {
        strbuf *blob = strbuf_new();
        KeyList *kl;

        if (type == SSH_KEYTYPE_SSH1) {
            if (!rsa1_loadpub_f(filename, BinarySink_UPCAST(blob),
                                NULL, &error)) {
                *retstr = dupprintf("Couldn't load private key (%s)", error);
                strbuf_free(blob);
                return PAGEANT_ACTION_FAILURE;
            }
            kl = pageant_get_keylist(1);
        } else if (sk_file) {
            pageant_sk_keyfile_pub(filename, BinarySink_UPCAST(blob));
            kl = pageant_get_keylist(2);
        } else {
            if (!ppk_loadpub_f(filename, NULL, BinarySink_UPCAST(blob),
                               NULL, &error)) {
                *retstr = dupprintf("Couldn't load private key (%s)", error);
                strbuf_free(blob);
                return PAGEANT_ACTION_FAILURE;
            }
            kl = pageant_get_keylist(2);
        }

        if (kl) {
            if (kl->broken) {
                *retstr = dupstr("Received broken key list from agent");
                keylist_free(kl);
                strbuf_free(blob);
                return PAGEANT_ACTION_FAILURE;
            }

            for (size_t i = 0; i < kl->nkeys; i++) {
                /*
                 * If the key already exists in the agent, we're done,
                 * except in the following special cases:
                 *
                 * It's encrypted in the agent, and we're being asked
                 * to add it unencrypted, in which case we still want
                 * to upload the unencrypted version to cause the key
                 * to become decrypted.
                 * (Rationale: if you know in advance you're going to
                 * want it, and don't want to be interrupted at an
                 * unpredictable moment to be asked for the
                 * passphrase.)
                 *
                 * The agent only has cleartext, and we're being asked
                 * to add it encrypted, in which case we'll add the
                 * encrypted form.
                 * (Rationale: if you might want to re-encrypt the key
                 * at some future point, but it happened to have been
                 * initially added in cleartext, perhaps by something
                 * other than Pageant.)
                 */
                if (ptrlen_eq_ptrlen(ptrlen_from_strbuf(blob),
                                     kl->keys[i].blob)) {
                    bool have_unencrypted =
                        !(kl->keys[i].flags &
                          LIST_EXTENDED_FLAG_HAS_NO_CLEARTEXT_KEY);
                    bool have_encrypted =
                        (kl->keys[i].flags &
                         LIST_EXTENDED_FLAG_HAS_ENCRYPTED_KEY_FILE);
                    if ((have_unencrypted && !add_encrypted)
                        || (have_encrypted && add_encrypted)) {
                        /* Key is already present in the desired form;
                         * we can now leave. */
                        keylist_free(kl);
                        strbuf_free(blob);
                        return PAGEANT_ACTION_OK;
                    }
                }
            }

            keylist_free(kl);
        }

        strbuf_free(blob);
    }

    if (add_encrypted) {
        const char *load_error;
        LoadedFile *lf = lf_load_keyfile(filename, &load_error);
        if (!lf) {
            *retstr = dupstr(load_error);
            return PAGEANT_ACTION_FAILURE;
        }

        PageantClientOp *pco = pageant_client_op_new();
        put_byte(pco, SSH2_AGENTC_EXTENSION);
        put_stringpl(pco, extension_names[EXT_ADD_PPK]);
        put_string(pco, lf->data, lf->len);

        lf_free(lf);

        unsigned reply = pageant_client_op_query(pco);
        pageant_client_op_free(pco);

        if (reply != SSH_AGENT_SUCCESS) {
            if (reply == SSH_AGENT_FAILURE) {
                /* The agent didn't understand the protocol extension
                 * at all. */
                *retstr = dupstr("Agent doesn't support adding "
                                 "encrypted keys");
            } else {
                *retstr = dupstr(pageant_refuser());
            }
            return PAGEANT_ACTION_FAILURE;
        }

        return PAGEANT_ACTION_OK;
    }

    error = NULL;
    if (type == SSH_KEYTYPE_SSH1)
        needs_pass = rsa1_encrypted_f(filename, &comment);
    else if (sk_file)   /* KiTTY: the comment is the file's path */
        needs_pass = import_encrypted(filename, type, &comment);
    else
        needs_pass = ppk_encrypted_f(filename, &comment);
    attempts = 0;
    if (type == SSH_KEYTYPE_SSH1)
        rkey = snew(RSAKey);

    /*
     * Loop round repeatedly trying to load the key, until we either
     * succeed, fail for some serious reason, or run out of
     * passphrases to try.
     */
    while (1) {
        if (needs_pass) {

            /*
             * If we've been given a passphrase on input, try using
             * it. Otherwise, try one from our tree234 of previously
             * useful passphrases.
             */
            if (passphrase) {
                this_passphrase = (attempts == 0 ? passphrase : NULL);
            } else {
                /* KiTTY: decrypt one cached passphrase for this attempt only.
                 * cached_plain is scrubbed and freed at the bottom of the loop,
                 * so the clear text exists for one load attempt and no longer. */
                CachedPassphrase *cp = index234(passphrases, attempts);
                if (cached_plain) {
                    smemclr(cached_plain, strlen(cached_plain));
                    sfree(cached_plain);
                    cached_plain = NULL;
                }
                cached_plain = cp ? pp_unprotect(cp->data, cp->len) : NULL;
                this_passphrase = cached_plain;
            }

            if (!this_passphrase) {
                /*
                 * Run out of passphrases to try.
                 */
                *retstr = comment;
                sfree(rkey);
                /* KiTTY: the notice of a wrong cached passphrase ends here,
                 * before the passphrase prompt */
                if (kageant_ppk_load_end_hook)
                    kageant_ppk_load_end_hook();
                return PAGEANT_ACTION_NEED_PP;
            }
        } else
            this_passphrase = "";

        if (type == SSH_KEYTYPE_SSH1)
            ret = rsa1_load_f(filename, rkey, this_passphrase, &error);
        else if (sk_file) {
            /* KiTTY: import_ssh2 has no wrong-passphrase result: a wrong
             * passphrase fails the file's check value. The prompt repeats
             * as for a PPK. The private part must be a security key too,
             * as its public half promised. */
            skey = import_ssh2(filename, type, (char *)this_passphrase,
                               &error);
            if (skey && !ssh_keyalg_is_sk_based(ssh_key_alg(skey->key))) {
                sfree(skey->comment);
                ssh_key_free(skey->key);
                sfree(skey);
                skey = NULL;
                error = key_type_to_str(type);
            }
            if (skey)
                ret = 1;
            else if (needs_pass && error &&
                     !strcmp(error, "decryption check failed"))
                ret = -1;
            else
                ret = 0;
        } else {
            /* KiTTY: kageant decrypts in a worker, agent requests served
             * meanwhile (kitty/kitty_kageant_decrypt.c) */
            skey = kageant_ppk_load_wait_hook ?
                kageant_ppk_load_wait_hook(filename, this_passphrase, &error) :
                ppk_load_f(filename, this_passphrase, &error);
            if (skey == SSH2_WRONG_PASSPHRASE)
                ret = -1;
            else if (!skey)
                ret = 0;
            else
                ret = 1;
        }

        /* KiTTY: the attempt is over, so the decrypted cache entry has done its
         * job. Scrubbed HERE, immediately after the only use, rather than at
         * the exits below - there are several of them, and one forgotten return
         * would leave a passphrase in the clear for the life of the process.
         * this_passphrase must not be read past this point; the store below
         * uses it only when the caller supplied the passphrase, and that copy
         * is the caller's, not ours. */
        if (cached_plain) {
            bool was_cached = (this_passphrase == cached_plain);
            smemclr(cached_plain, strlen(cached_plain));
            sfree(cached_plain);
            cached_plain = NULL;
            if (was_cached && ret == 1) {
                /* Loaded with a passphrase we already had cached: it is in the
                 * cache already, so there is nothing to add and nothing that
                 * needs the clear text again. */
                skip_cache_store = true;
            }
        }

        if (ret == 0) {
            /*
             * Failed to load the key file, for some reason other than
             * a bad passphrase.
             */
            *retstr = dupstr(error);
            sfree(rkey);
            if (comment)
                sfree(comment);
            return PAGEANT_ACTION_FAILURE;
        } else if (ret == 1) {
            /*
             * Successfully loaded the key file.
             */
            break;
        } else {
            /*
             * Passphrase wasn't right; go round again.
             */
            attempts++;
        }
    }

    /*
     * If we get here, we've successfully loaded the key into
     * rkey/skey, but not yet added it to the agent.
     */

    /*
     * If the key was successfully decrypted, save the passphrase for
     * use with other keys we try to load.
     */
    /* KiTTY: stored encrypted. The tree is unsorted (newtree234(NULL)), so
     * entries are compared by address and a duplicate passphrase simply becomes
     * a second entry - as it did before, since the same was true of the plain
     * strings. */
    if (!skip_cache_store && this_passphrase && *this_passphrase) {
        size_t plen = 0;
        unsigned char *prot = pp_protect(this_passphrase, &plen);
        if (prot) {
            CachedPassphrase *cp = snew(CachedPassphrase);
            cp->data = prot;
            cp->len = plen;
            if (addpos234(passphrases, cp, 0) != cp) {
                smemclr(cp->data, cp->len);
                sfree(cp->data);
                sfree(cp);
            }
        }
    }

    if (comment)
        sfree(comment);

    if (type == SSH_KEYTYPE_SSH1) {
        PageantClientOp *pco = pageant_client_op_new();
        put_byte(pco, SSH1_AGENTC_ADD_RSA_IDENTITY);
        rsa_ssh1_private_blob_agent(BinarySink_UPCAST(pco), rkey);
        put_stringz(pco, rkey->comment);
        unsigned reply = pageant_client_op_query(pco);
        pageant_client_op_free(pco);

        freersakey(rkey);
        sfree(rkey);

        if (reply != SSH_AGENT_SUCCESS) {
            *retstr = dupstr(pageant_refuser());
            return PAGEANT_ACTION_FAILURE;
        }
    } else {
        PageantClientOp *pco = pageant_client_op_new();
        /* KiTTY: with -h's destinations the constrained form, as ssh-add -h */
        put_byte(pco, pageant_add_dest ? SSH2_AGENTC_ADD_ID_CONSTRAINED
                                       : SSH2_AGENTC_ADD_IDENTITY);
        put_stringz(pco, ssh_key_ssh_id(skey->key));
        ssh_key_openssh_blob(skey->key, BinarySink_UPCAST(pco));
        put_stringz(pco, skey->comment);
        if (pageant_add_dest)
            put_datapl(pco, ptrlen_from_strbuf(pageant_add_dest));
        unsigned reply = pageant_client_op_query(pco);
        pageant_client_op_free(pco);

        sfree(skey->comment);
        ssh_key_free(skey->key);
        sfree(skey);

        if (reply != SSH_AGENT_SUCCESS) {
            *retstr = dupstr(pageant_refuser());
            return PAGEANT_ACTION_FAILURE;
        }
    }
    return PAGEANT_ACTION_OK;
}

int pageant_enum_keys(pageant_key_enum_fn_t callback, void *callback_ctx,
                      char **retstr)
{
    KeyList *kl1 = NULL, *kl2 = NULL;
    struct pageant_pubkey cbkey;
    int toret = PAGEANT_ACTION_FAILURE;

    kl1 = pageant_get_keylist(1);
    if (kl1 && kl1->broken) {
        *retstr = dupstr("Received broken SSH-1 key list from agent");
        goto out;
    }

    kl2 = pageant_get_keylist(2);
    if (kl2 && kl2->broken) {
        *retstr = dupstr("Received broken SSH-2 key list from agent");
        goto out;
    }

    if (kl1) {
        for (size_t i = 0; i < kl1->nkeys; i++) {
            cbkey.blob = strbuf_dup(kl1->keys[i].blob);
            cbkey.comment = mkstr(kl1->keys[i].comment);
            cbkey.ssh_version = 1;

            /* Decode public blob into a key in order to fingerprint it */
            RSAKey rkey;
            memset(&rkey, 0, sizeof(rkey));
            {
                BinarySource src[1];
                BinarySource_BARE_INIT_PL(src, kl1->keys[i].blob);
                get_rsa_ssh1_pub(src, &rkey, RSA_SSH1_EXPONENT_FIRST);
                if (get_err(src)) {
                    *retstr = dupstr(
                        "Received an invalid SSH-1 key from agent");
                    goto out;
                }
            }
            char **fingerprints = rsa_ssh1_fake_all_fingerprints(&rkey);
            freersakey(&rkey);

            callback(callback_ctx, fingerprints, cbkey.comment,
                     kl1->keys[i].flags, &cbkey);

            strbuf_free(cbkey.blob);
            sfree(cbkey.comment);
            ssh2_free_all_fingerprints(fingerprints);
        }
    }

    if (kl2) {
        for (size_t i = 0; i < kl2->nkeys; i++) {
            cbkey.blob = strbuf_dup(kl2->keys[i].blob);
            cbkey.comment = mkstr(kl2->keys[i].comment);
            cbkey.ssh_version = 2;

            char **fingerprints =
                ssh2_all_fingerprints_for_blob(kl2->keys[i].blob);

            callback(callback_ctx, fingerprints, cbkey.comment,
                     kl2->keys[i].flags, &cbkey);

            ssh2_free_all_fingerprints(fingerprints);
            sfree(cbkey.comment);
            strbuf_free(cbkey.blob);
        }
    }

    *retstr = NULL;
    toret = PAGEANT_ACTION_OK;
  out:
    if (kl1)
        keylist_free(kl1);
    if (kl2)
        keylist_free(kl2);
    return toret;
}

strbuf *pageant_kapper_ext_query(const char *name, ptrlen data,
                                 unsigned *reply_type)
{
    PageantClientOp *pco = pageant_client_op_new();
    strbuf *out = NULL;
    unsigned reply;
    put_byte(pco, SSH2_AGENTC_EXTENSION);
    put_stringz(pco, name);
    put_datapl(pco, data);
    reply = pageant_client_op_query(pco);
    *reply_type = reply;
    if (reply == SSH_AGENT_EXTENSION_RESPONSE) {
        ptrlen rname = get_string(pco);
        if (!get_err(pco) && ptrlen_eq_string(rname, name)) {
            ptrlen rest = get_data(pco, get_avail(pco));
            out = strbuf_new();
            put_datapl(out, rest);
        }
    }
    pageant_client_op_free(pco);
    return out;
}

int pageant_delete_key(struct pageant_pubkey *key, char **retstr)
{
    PageantClientOp *pco = pageant_client_op_new();

    if (key->ssh_version == 1) {
        put_byte(pco, SSH1_AGENTC_REMOVE_RSA_IDENTITY);
        put_data(pco, key->blob->s, key->blob->len);
    } else {
        put_byte(pco, SSH2_AGENTC_REMOVE_IDENTITY);
        put_string(pco, key->blob->s, key->blob->len);
    }

    unsigned reply = pageant_client_op_query(pco);
    pageant_client_op_free(pco);

    if (reply != SSH_AGENT_SUCCESS) {
        *retstr = dupstr("Agent failed to delete key");
        return PAGEANT_ACTION_FAILURE;
    } else {
        *retstr = NULL;
        return PAGEANT_ACTION_OK;
    }
}

int pageant_delete_all_keys(char **retstr)
{
    PageantClientOp *pco;
    unsigned reply;

    pco = pageant_client_op_new();
    put_byte(pco, SSH2_AGENTC_REMOVE_ALL_IDENTITIES);
    reply = pageant_client_op_query(pco);
    pageant_client_op_free(pco);
    if (reply != SSH_AGENT_SUCCESS) {
        *retstr = dupstr("Agent failed to delete SSH-2 keys");
        return PAGEANT_ACTION_FAILURE;
    }

    pco = pageant_client_op_new();
    put_byte(pco, SSH1_AGENTC_REMOVE_ALL_RSA_IDENTITIES);
    reply = pageant_client_op_query(pco);
    pageant_client_op_free(pco);
    if (reply != SSH_AGENT_SUCCESS) {
        *retstr = dupstr("Agent failed to delete SSH-1 keys");
        return PAGEANT_ACTION_FAILURE;
    }

    *retstr = NULL;
    return PAGEANT_ACTION_OK;
}

int pageant_reencrypt_key(struct pageant_pubkey *key, char **retstr)
{
    PageantClientOp *pco = pageant_client_op_new();

    if (key->ssh_version == 1) {
        *retstr = dupstr("Can't re-encrypt an SSH-1 key");
        pageant_client_op_free(pco);
        return PAGEANT_ACTION_FAILURE;
    } else {
        put_byte(pco, SSH2_AGENTC_EXTENSION);
        put_stringpl(pco, extension_names[EXT_REENCRYPT]);
        put_string(pco, key->blob->s, key->blob->len);
    }

    unsigned reply = pageant_client_op_query(pco);
    pageant_client_op_free(pco);

    if (reply != SSH_AGENT_SUCCESS) {
        if (reply == SSH_AGENT_FAILURE) {
            /* The agent didn't understand the protocol extension at all. */
            *retstr = dupstr("Agent doesn't support encrypted keys");
        } else {
            *retstr = dupstr("Agent failed to re-encrypt key");
        }
        return PAGEANT_ACTION_FAILURE;
    } else {
        *retstr = NULL;
        return PAGEANT_ACTION_OK;
    }
}

int pageant_reencrypt_all_keys(char **retstr)
{
    PageantClientOp *pco = pageant_client_op_new();
    put_byte(pco, SSH2_AGENTC_EXTENSION);
    put_stringpl(pco, extension_names[EXT_REENCRYPT_ALL]);
    unsigned reply = pageant_client_op_query(pco);
    uint32_t failures = get_uint32(pco);
    pageant_client_op_free(pco);
    if (reply != SSH_AGENT_SUCCESS) {
        if (reply == SSH_AGENT_FAILURE) {
            /* The agent didn't understand the protocol extension at all. */
            *retstr = dupstr("Agent doesn't support encrypted keys");
        } else {
            *retstr = dupstr("Agent failed to re-encrypt any keys");
        }
        return PAGEANT_ACTION_FAILURE;
    } else if (failures == 1) {
        /* special case for English grammar */
        *retstr = dupstr("1 key remains unencrypted");
        return PAGEANT_ACTION_WARNING;
    } else if (failures > 0) {
        *retstr = dupprintf("%"PRIu32" keys remain unencrypted", failures);
        return PAGEANT_ACTION_WARNING;
    } else {
        *retstr = NULL;
        return PAGEANT_ACTION_OK;
    }
}

int pageant_sign(struct pageant_pubkey *key, ptrlen message, strbuf *out,
                 uint32_t flags, char **retstr)
{
    PageantClientOp *pco = pageant_client_op_new();
    put_byte(pco, SSH2_AGENTC_SIGN_REQUEST);
    put_string(pco, key->blob->s, key->blob->len);
    put_stringpl(pco, message);
    put_uint32(pco, flags);
    unsigned reply = pageant_client_op_query(pco);
    ptrlen signature = get_string(pco);

    if (reply == SSH2_AGENT_SIGN_RESPONSE && !get_err(pco)) {
        *retstr = NULL;
        put_datapl(out, signature);
        pageant_client_op_free(pco);
        return PAGEANT_ACTION_OK;
    } else {
        *retstr = dupstr("Agent failed to create signature");
        pageant_client_op_free(pco);
        return PAGEANT_ACTION_FAILURE;
    }
}

struct pageant_pubkey *pageant_pubkey_copy(struct pageant_pubkey *orig)
{
    struct pageant_pubkey *copy = snew(struct pageant_pubkey);
    copy->blob = strbuf_new();
    put_data(copy->blob, orig->blob->s, orig->blob->len);
    copy->comment = orig->comment ? dupstr(orig->comment) : NULL;
    copy->ssh_version = orig->ssh_version;
    return copy;
}

void pageant_pubkey_free(struct pageant_pubkey *key)
{
    sfree(key->comment);
    strbuf_free(key->blob);
    sfree(key);
}
