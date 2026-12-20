/*
 * pageant.h: header for pageant.c.
 */

#include <stdarg.h>

/*
 * Upper limit on length of any agent message. Used as a basic sanity
 * check on messages' length fields, and used by the Windows Pageant
 * client IPC to decide how large a file mapping to allocate.
 */
#define AGENT_MAX_MSGLEN  262144

typedef struct PageantClientVtable PageantClientVtable;
typedef struct PageantClient PageantClient;
typedef struct PageantClientInfo PageantClientInfo;
typedef struct PageantClientRequestId PageantClientRequestId;
typedef struct PageantClientDialogId PageantClientDialogId;
struct PageantClient {
    const struct PageantClientVtable *vt;
    PageantClientInfo *info;    /* used by the central Pageant code */

    /* Setting this flag prevents the 'log' vtable entry from ever
     * being called, so that it's safe to make it NULL. This also
     * allows optimisations in the core code (it can avoid entire
     * loops that are only used for logging purposes). So you can also
     * set it dynamically if you find out at run time that you're not
     * doing logging. */
    bool suppress_logging;
};
struct PageantClientVtable {
    void (*log)(PageantClient *pc, PageantClientRequestId *reqid,
                const char *fmt, va_list ap);
    void (*got_response)(PageantClient *pc, PageantClientRequestId *reqid,
                         ptrlen response);
    bool (*ask_passphrase)(PageantClient *pc, PageantClientDialogId *dlgid,
                           const char *key_comment);
};

static inline void pageant_client_log_v(
    PageantClient *pc, PageantClientRequestId *reqid,
    const char *fmt, va_list ap)
{
    if (!pc->suppress_logging)
        pc->vt->log(pc, reqid, fmt, ap);
}
static inline PRINTF_LIKE(3, 4) void pageant_client_log(
    PageantClient *pc, PageantClientRequestId *reqid, const char *fmt, ...)
{
    if (!pc->suppress_logging) {
        va_list ap;
        va_start(ap, fmt);
        pc->vt->log(pc, reqid, fmt, ap);
        va_end(ap);
    }
}
static inline void pageant_client_got_response(
    PageantClient *pc, PageantClientRequestId *reqid, ptrlen response)
{ pc->vt->got_response(pc, reqid, response); }
static inline bool pageant_client_ask_passphrase(
    PageantClient *pc, PageantClientDialogId *dlgid, const char *comment)
{ return pc->vt->ask_passphrase(pc, dlgid, comment); }

/* PageantClientRequestId is used to match up responses to the agent
 * requests they refer to. A client may allocate one of these for each
 * call to pageant_handle_request, (probably as a subfield of some
 * larger struct on the client side) and expect the same pointer to be
 * passed back in pageant_client_got_response. */
struct PageantClientRequestId { int unused_; };

/*
 * Initial setup.
 */
void pageant_init(void);

/*
 * Register and unregister PageantClients. This is necessary so that
 * when a PageantClient goes away, any unfinished asynchronous
 * requests can be cleaned up.
 *
 * pageant_register_client will fill in pc->id. The client itself
 * should not touch that field.
 */
void pageant_register_client(PageantClient *pc);
void pageant_unregister_client(PageantClient *pc);

/*
 * The main agent function that answers messages.
 *
 * Expects a message/length pair as input, minus its initial length
 * field but still with its type code on the front.
 *
 * When a response is ready, the got_response method in the
 * PageantClient vtable will be passed it in the form of a ptrlen,
 * again minus its length field.
 */
void pageant_handle_msg(PageantClient *pc, PageantClientRequestId *reqid,
                        ptrlen msg);

/*
 * Send the core Pageant code a response to a passphrase request.
 */
void pageant_passphrase_request_success(PageantClientDialogId *dlgid,
                                        ptrlen passphrase);
void pageant_passphrase_request_refused(PageantClientDialogId *dlgid);

/*
 * Construct a list of public keys, just as the two LIST_IDENTITIES
 * requests would have returned them.
 */
void pageant_make_keylist1(BinarySink *);
void pageant_make_keylist2(BinarySink *);

/*
 * Accessor functions for Pageant's internal key lists, used by GUI
 * Pageant, to count the keys, to delete a key, or to re-encrypt a
 * decrypted-on-demand key (SSH-2 only).
 */
int pageant_count_ssh1_keys(void);
int pageant_count_ssh2_keys(void);
bool pageant_delete_nth_ssh1_key(int i);
bool pageant_delete_nth_ssh2_key(int i);
/* KiTTY: in-agent removal by public blob, for callers that cannot use a list
 * position because the list may have changed under them. NOT the same as
 * pageant_delete_key() below, which is the CLIENT-side call - see pageant.c. */
bool pageant_delete_ssh2_key_by_blob(ptrlen blob);
/* the same for an SSH-1 key (exponent-first SSH-1 public blob) */
bool pageant_delete_ssh1_key_by_blob(ptrlen blob);
/* KiTTY: per-key confirm-on-use MODE - 0 = none, 1 = ask (a click),
 * 2 = ask with a Windows Hello presence check. More than two states, so
 * nothing on the way to or from storage may pass it through a bool. */
int pageant_get_key_confirm(ptrlen blob);
void pageant_foreach_decrypted_reencryptable(void (*fn)(ptrlen, void *),
                                             void *ctx);   /* KiTTY */
bool pageant_set_key_confirm(ptrlen blob, int mode);

/* KiTTY: notice hook for key-set mutations arriving over an EXTERNAL
 * transport (WM_COPYDATA / the named pipe). The transports set
 * pageant_external_request (+ the requester pid) around dispatch; the
 * core mutation handlers fire the hook only while it is up, so the
 * agent's own UI (which uses the same handlers) stays silent. */
enum { KAGEANT_MUT_ADD, KAGEANT_MUT_REMOVE, KAGEANT_MUT_REMOVE_ALL };
/* KiTTY: a key change or a lock over a connection bound for agent
 * forwarding (a session-bind with is_forwarding set): refused while
 * kageant's "Block changes through agent forwarding" is on. op is a
 * KAGEANT_MUT_* value or one of these two; fp as for kageant_ipc_blocked_hook.
 * The hook writes the record (reason forwarded) and answers nonzero to
 * refuse. NULL outside kageant (nothing refused). */
enum { KAGEANT_MUT_LOCK = 10, KAGEANT_MUT_UNLOCK = 11 };
extern int (*kageant_fwd_blocked_hook)(int op, const char *fp);
/* KiTTY: an external SSH2_AGENTC_REMOVE_ALL_IDENTITIES is about to remove
 * every key: kageant notes the keys with destination rules for the
 * removal's notice. NULL outside kageant. */
extern void (*kageant_before_remove_all_hook)(void);
/* KiTTY: rules-remove-v00@kapper.net - may every destination rule of this
 * key go? fp as the rule store files it, the comment, its rules as Key
 * details lists them, the requester. kageant puts up a confirmation for
 * the person at the desktop and records the outcome (event 116). Nonzero
 * = remove. NULL
 * (outside kageant) = never. */
extern int (*kageant_rules_remove_hook)(const char *fp, const char *comment,
                                        const char *rules, unsigned long pid);
/* KiTTY: a kapper.net extension as a client (kageant -l / -R): the
 * request's data after the name, the reply's data after its name when the
 * agent answers SSH_AGENT_EXTENSION_RESPONSE with that name; NULL
 * otherwise (*reply_type the reply's type). strbuf_free it. */
strbuf *pageant_kapper_ext_query(const char *name, ptrlen data,
                                 unsigned *reply_type);
/* KiTTY: IPC access control - is this mutation blocked for an external
 * request? op is one of the KAGEANT_MUT_* values. NULL outside the GUI
 * agent (so a non-GUI build blocks nothing). */
extern int (*kageant_ipc_blocked_hook)(int op, const char *fp);
/* fp: the key's fingerprint as the agent shows it (SHA256 form, type and
 * bits in front; an SSH-1 key's MD5 form), NULL when the request names no
 * single key or the key is not decoded yet. */
extern void (*kageant_mutation_notice_hook)(int op, const char *comment,
                                            const char *fp);
/* KiTTY: a key's comment by its public blob (SSH-2, or the SSH-1
 * exponent-first blob), or NULL. Free it. */
char *pageant_key_comment_by_blob(ptrlen blob);
/* KiTTY: the passphrase prompt a key's first use opened has its answer:
 * result done, failed (a wrong passphrase) or cancelled; pid = the process
 * whose request opened it. NULL outside the GUI agent. */
extern void (*kageant_decrypt_audit_hook)(const char *fp, const char *comment,
                                          const char *result,
                                          unsigned long pid);
/* KiTTY: is this SSH-2 key held decrypted right now? */
bool pageant_key_decrypted_by_blob(ptrlen blob);
/* KiTTY: is this SSH-2 key in the agent at all? */
bool pageant_key_present_by_blob(ptrlen blob);
extern bool pageant_external_request;
extern unsigned long pageant_external_pid;   /* 0 = unknown */
/* KiTTY: the request came by window messages (WM_COPYDATA): its sender
 * cannot be identified, pageant_external_pid is 0 */
extern bool pageant_external_wmcd;
/* KiTTY: does process pid run from kageant's own program file? (rules-list:
 * kageant -l only). NULL outside kageant: the request is refused. */
extern bool (*kageant_requester_is_self_hook)(unsigned long pid);
/*
 * KiTTY: the verified session-bind@openssh.com bindings of the connection
 * a request came on (OpenSSH's PROTOCOL.agent), in the order they were
 * bound: the server's host key blob and whether the client bound it for
 * agent forwarding (a hop) rather than for its own login. The hooks below
 * get NULL for a connection that sent none. Borrowed for the call.
 * At most KAGEANT_MAX_BINDINGS per connection, OpenSSH's limit.
 */
#define KAGEANT_MAX_BINDINGS 16
struct kageant_dest {
    size_t n;
    ptrlen hostkey[KAGEANT_MAX_BINDINGS];
    bool forwarding[KAGEANT_MAX_BINDINGS];
    /* the name the client connected to, as it sent it after the binding
     * (session-bind-host-v00@kapper.net): "host" or "host:port"; NULL when
     * it sent none. The client's word: shown, never used for a decision. */
    const char *host[KAGEANT_MAX_BINDINGS];
    /* a signature a destination rule permitted only through a host name
     * read from OpenSSH's known_hosts (KAR_VIA_KNOWN_HOSTS): the agent log
     * records it */
    bool via_known_hosts;
};
/* KiTTY: the agent holding a forwarded key (kitty/kitty_agentfwd.c): the
 * target as [Agent] forwardtargetN holds it (a pipe path or "window") and
 * the path of the program serving it, NULL when it could not be read. The
 * confirmation, notice and key-use hooks get NULL for kageant's own keys.
 * Borrowed for the call. */
struct kageant_holder {
    const char *target;
    const char *program;
};
/* KiTTY: every refused request - the reason of its SSH_AGENT_FAILURE
 * reply as the core words it - for the agent's audit log, whether or not
 * the client logs; pid = the requester, 0 when not known (a reply after a
 * prompt); dest = the connection's bindings. NULL everywhere but
 * kageant. */
extern void (*kageant_refused_hook)(const char *reason, unsigned long pid,
                                    const struct kageant_dest *dest);
/* KiTTY: a session-bind was verified and recorded for the connection:
 * the host key it binds, its forwarding flag, the requester. NULL
 * everywhere but kageant. */
extern void (*kageant_bind_hook)(ptrlen hostkey, bool forwarding,
                                 unsigned long pid);
/* KiTTY: destination-restricted keys (kitty/kitty_agentrestrict.h). A
 * request refused because of a key's rules: fp as the agent shows it,
 * comment, result sign-refused or remove-refused, reason a KAR_WHY_* token,
 * the requester, the connection's bindings and the key's rules as text
 * (NULL when the rule file could not be read). NULL everywhere but kageant,
 * which writes event 104. */
extern void (*kageant_restricted_hook)(const char *fp, const char *comment,
                                       const char *result, const char *reason,
                                       unsigned long pid,
                                       const struct kageant_dest *dest,
                                       const char *rule);
/* KiTTY: the SSH-2 key list an external client received was EMPTY while
 * the agent holds SSH-2 keys: their destination rules left every one out.
 * Once per connection. reason the KAR_WHY_* token of kar_nokey_reason
 * (kitty/kitty_agentrestrict.h), pid the requester, dest the connection's
 * bindings. NULL everywhere but kageant, which writes event 104 (result
 * no-key-offered) and shows a notice. */
extern void (*kageant_nokey_hook)(const char *reason, unsigned long pid,
                                  const struct kageant_dest *dest);
/* KiTTY: ssh-add -h changed the rule store (kar_store_get()); kageant
 * writes its rule file. */
extern void (*kageant_rules_changed_hook)(void);
/* KiTTY: the path of the program behind a request (pid), for the origin a
 * rule set over the pipe keeps; NULL when not known. sfree it. NULL
 * everywhere but kageant. */
extern char *(*kageant_req_path_hook)(unsigned long pid);
/* KiTTY: a new connection on a listener (its pageant_listen_state), the
 * client's pid (0 when not known): false closes it before any request
 * (kageant's "Pipe clients"). NULL everywhere but kageant. */
extern bool (*kageant_accept_hook)(unsigned long pid, const void *listener);

/*
 * KiTTY: forwarding to other agents (kitty/kitty_agentfwd.c). A request of
 * an external client that kageant cannot answer from its own keys goes to
 * the targets: a key list gets the targets' keys appended, a signature or
 * a removal for a key kageant does not hold goes to the first target that
 * lists it, a removal of all keys goes to every target as well. The core
 * starts a job, the front end runs it off the main thread and calls
 * job->done on the main thread. kageant_fwd_active_hook NULL or 0: no
 * target, every request takes the path it took before.
 */
enum {
    KAGEANT_FWD_LIST,         /* every target's key list */
    KAGEANT_FWD_FIND,         /* the first target listing `key` */
    KAGEANT_FWD_SIGN,         /* `request` to target `target` */
    KAGEANT_FWD_REMOVE,       /* REMOVE_IDENTITY of `key` at the first
                               * target listing it */
    KAGEANT_FWD_REMOVE_ALL,   /* REMOVE_ALL_IDENTITIES to every target */
    KAGEANT_FWD_VIEW,         /* every target's key list for the Key List
                               * (kitty_agentfwd.h, kageant_fwd_view_start) */
};
typedef struct kageant_fwd_job kageant_fwd_job;
struct kageant_fwd_job {
    int kind;                 /* KAGEANT_FWD_* */
    strbuf *key;              /* FIND, REMOVE: the key's public blob */
    strbuf *request;          /* SIGN: the client's SIGN_REQUEST */
    int target;               /* SIGN: the target FIND returned */
    unsigned long req_pid;    /* the requester, 0 when not known */
    strbuf *binds;            /* the client's session-binds, each a
                               * string holding one session-bind@openssh.com
                               * message, sent ahead of the request on a
                               * pipe target's connection. NULL none */
    char *keyfp;              /* FIND, SIGN, REMOVE: the key's SHA-256
                               * fingerprint, for the records */
    /* the front end's answer */
    strbuf *keys;             /* LIST: string blob + string comment per
                               * key, the targets in order, a key listed
                               * by two targets once */
    unsigned nkeys;
    int found;                /* FIND, REMOVE: the target, -1 none */
    char *comment;            /* FIND, REMOVE: the key's comment there */
    char *holder;             /* FIND, SIGN, REMOVE: "<target> (<program>)" */
    char *holder_target;      /* FIND, SIGN, REMOVE: the target */
    char *holder_program;     /* and its program's path, NULL not read */
    void *fe;                 /* VIEW: the front end's own, freed by it */
    strbuf *reply;            /* SIGN, REMOVE: the target's answer, checked
                               * by the front end. NULL = no answer */
    /* the core's */
    void *op;                 /* the waiting request, NULL once it is gone:
                               * done() then only frees the job */
    void (*done)(kageant_fwd_job *job);
};
extern int (*kageant_fwd_active_hook)(void);
extern void (*kageant_fwd_start_hook)(kageant_fwd_job *job);
void kageant_fwd_job_free(kageant_fwd_job *job);

/* KiTTY: kageant -h on a second instance: the destinations the next SSH-2
 * key files added through pageant_add_keyfile carry to the running agent,
 * as restrict-destination-v00@openssh.com (what ssh-add -h sends). NULL
 * clears them. A key already in the agent is sent again (its rules
 * replaced); adding one encrypted (add-ppk has no constraint) or an SSH-1
 * key fails while they are set. */
struct kar_rules;
void pageant_set_add_dest(const struct kar_rules *r);

/* KiTTY: the agent LOCK. While any of the three flags is set the agent keeps
 * its keys but answers an empty key list and refuses every other request but
 * an UNLOCK (OpenSSH's semantics). Each flag has its own owner and is
 * cleared only by it:
 *   PROGRAM - SSH_AGENTC_LOCK over the pipe (ssh-add -x), with a passphrase;
 *             cleared by a matching SSH_AGENTC_UNLOCK or the tray's Unlock
 *   TRAY    - the tray's "Lock agent", no passphrase; the tray's Unlock
 *   WINDOWS - the Windows session locked ("Action when Windows is
 *             locked"), cleared by its unlock
 * The tray's Unlock clears all three: whoever sits at the console could
 * restart the agent anyway, and with the menu open the session is unlocked. */
enum { PAGEANT_LOCK_PROGRAM = 1, PAGEANT_LOCK_TRAY = 2, PAGEANT_LOCK_WINDOWS = 4 };
int pageant_lock_flags(void);                 /* the PAGEANT_LOCK_* bits set */
void pageant_lock_set(int flag, bool on);     /* TRAY / WINDOWS (PROGRAM: off only) */
/* May a program lock/unlock over the pipe at all? ("Allow locking the agent
 * over IPC", default off). NULL = no. */
extern int (*kageant_ipc_lock_allowed_hook)(void);
/* A program's lock request was handled: op 0 = lock, 1 = unlock; result 0 =
 * done, 1 = refused (wrong passphrase, already / not locked), 2 = blocked by
 * the setting, 3 = refused unchecked (the wait after a wrong passphrase),
 * 4 = the tenth wrong passphrase: unlocking over IPC shut until the tray's
 * Unlock, 5 = refused because it is shut. For the agent log and the notice
 * naming the program. */
extern void (*kageant_lock_event_hook)(int op, int result);
/* The lock state changed (any flag): tray tip, tray menu, key list. */
extern void (*kageant_lock_changed_hook)(void);
bool pageant_reencrypt_nth_ssh2_key(int i);
/* KiTTY: in-agent re-encrypt by public blob, same rationale as the delete. */
bool pageant_reencrypt_ssh2_key_by_blob(ptrlen blob);
/* KiTTY (hknet/KiTTY#66): an unlock reserved for the process that requested it -
 * live right now? And whether a key's unlock should be reserved at all (its
 * re-encryption is "right after each use"); set by kageant. */
bool pageant_key_reserved_by_blob(ptrlen blob);
extern bool (*kageant_unlock_reserve_hook)(ptrlen pubblob);
/* KiTTY: the decryption after an on-demand prompt in a worker. true: started,
 * done() arrives later on this thread. And the end of it, after a repeated
 * prompt if any (kageant: Windows Hello once per prompt). */
extern bool (*kageant_decrypt_async_hook)(
    ptrlen keyfile, ptrlen passphrase, const char *comment,
    void (*done)(void *ctx, ssh2_userkey *key, const char *error),
    void *ctx);
extern void (*kageant_decrypt_done_hook)(PageantClientDialogId *dlgid);
/* KiTTY: the load of a key file added, the caller waits (kageant: in a
 * worker, agent requests served meanwhile). The end hook: no further
 * attempt follows (a wrong passphrase kept the notice open) */
extern ssh2_userkey *(*kageant_ppk_load_wait_hook)(
    const Filename *filename, const char *passphrase, const char **error);
extern void (*kageant_ppk_load_end_hook)(void);
void pageant_delete_all(void);
void pageant_reencrypt_all(void);

/*
 * This callback must be provided by the Pageant front end code.
 * pageant_handle_msg calls it to indicate that the message it's just
 * handled has changed the list of keys held by the agent. Front ends
 * which expose that key list through dedicated UI may need to refresh
 * that UI's state in this function; other front ends can leave it
 * empty.
 */
void keylist_update(void);

/*
 * Functions to establish a listening socket speaking the SSH agent
 * protocol. Call pageant_listener_new() to set up a state; then
 * create a socket using the returned Plug; then call
 * pageant_listener_got_socket() to give the listening state its own
 * socket pointer. Also, provide a logging function later if you want
 * to.
 */
typedef struct PageantListenerClientVtable PageantListenerClientVtable;
typedef struct PageantListenerClient PageantListenerClient;
struct PageantListenerClient {
    const PageantListenerClientVtable *vt;
    /* suppress_logging flag works similarly to the one in
     * PageantClient, but it is only read when a new connection comes
     * in. So if you do need to change it in mid-run, expect existing
     * agent connections to still use the old value. */
    bool suppress_logging;
};
struct PageantListenerClientVtable {
    void (*log)(PageantListenerClient *, const char *fmt, va_list ap);
    bool (*ask_passphrase)(PageantListenerClient *pc,
                           PageantClientDialogId *dlgid,
                           const char *key_comment);
};

static inline void pageant_listener_client_log_v(
    PageantListenerClient *plc, const char *fmt, va_list ap)
{
    if (!plc->suppress_logging)
        plc->vt->log(plc, fmt, ap);
}
static inline PRINTF_LIKE(2, 3) void pageant_listener_client_log(
    PageantListenerClient *plc, const char *fmt, ...)
{
    if (!plc->suppress_logging) {
        va_list ap;
        va_start(ap, fmt);
        plc->vt->log(plc, fmt, ap);
        va_end(ap);
    }
}
static inline bool pageant_listener_client_ask_passphrase(
    PageantListenerClient *plc, PageantClientDialogId *dlgid,
    const char *comment)
{ return plc->vt->ask_passphrase(plc, dlgid, comment); }

struct pageant_listen_state;
struct pageant_listen_state *pageant_listener_new(
    Plug **plug, PageantListenerClient *plc);
void pageant_listener_got_socket(struct pageant_listen_state *pl, Socket *);
void pageant_listener_free(struct pageant_listen_state *pl);

/*
 * Functions to perform specific key actions, either as a client of an
 * ssh-agent running elsewhere, or directly on the agent state in this
 * process. (On at least one platform we want to do this in an
 * agnostic way between the two situations.)
 *
 * pageant_add_keyfile() is used to load a private key from a file and
 * add it to the agent. Initially, you should call it with passphrase
 * NULL, and it will check if the key is already in the agent, and
 * whether a passphrase is required. Return values are given in the
 * enum below. On return, *retstr will either be NULL, or a
 * dynamically allocated string containing a key comment or an error
 * message.
 *
 * pageant_add_keyfile() also remembers passphrases with which it's
 * successfully decrypted keys (because if you try to add multiple
 * keys in one go, you might very well have used the same passphrase
 * for keys that have the same trust properties). Call
 * pageant_forget_passphrases() to get rid of them all.
 */
enum {
    PAGEANT_ACTION_OK,       /* success; no further action needed */
    PAGEANT_ACTION_FAILURE,  /* failure; *retstr is error message */
    PAGEANT_ACTION_NEED_PP,  /* need passphrase: *retstr is key comment */
    PAGEANT_ACTION_WARNING,  /* success but with a warning message;
                              * *retstr is warning message */
};
int pageant_add_keyfile(Filename *filename, const char *passphrase,
                        char **retstr, bool add_encrypted);
/* KiTTY: true for a new-format OpenSSH key file of a FIDO security key
 * (ssh-keygen -t ed25519-sk / ecdsa-sk), which pageant_add_keyfile reads
 * too; its public key goes to blob when blob is not NULL. Read without the
 * passphrase. */
bool pageant_sk_keyfile_pub(const Filename *fn, BinarySink *blob);
/* KiTTY: any key file of a security key - that OpenSSH file, or a PPK
 * (kittygen saves one). Read without the passphrase. */
bool pageant_keyfile_is_sk(const Filename *fn);
void pageant_forget_passphrases(void);

struct pageant_pubkey {
    /* Everything needed to identify a public key found by
     * pageant_enum_keys and pass it back to the agent or other code
     * later */
    strbuf *blob;
    char *comment;
    int ssh_version;
};
struct pageant_pubkey *pageant_pubkey_copy(struct pageant_pubkey *key);
void pageant_pubkey_free(struct pageant_pubkey *key);

typedef void (*pageant_key_enum_fn_t)(void *ctx, char **fingerprints,
                                      const char *comment, uint32_t ext_flags,
                                      struct pageant_pubkey *key);
int pageant_enum_keys(pageant_key_enum_fn_t callback, void *callback_ctx,
                      char **retstr);
/* KiTTY: user-controllable key offer order (see pageant.c). Unconditional:
 * the agent core compiles without MOD_PERSO, so these must not be guarded. */
bool pageant_reorder_key(ptrlen pubblob, int dir);   /* dir<0 up, dir>0 down */
/* KiTTY: the same for every identity of pubblob's private key at once */
bool pageant_reorder_priv(ptrlen pubblob, int dir);
char **pageant_get_order_fps(int *n);                /* SHA256 fps in offer order */
void pageant_apply_key_order(char **fps, int nfps);  /* reorder to saved fps */
int pageant_delete_key(struct pageant_pubkey *key, char **retstr);
int pageant_delete_all_keys(char **retstr);
int pageant_reencrypt_key(struct pageant_pubkey *key, char **retstr);
int pageant_reencrypt_all_keys(char **retstr);
int pageant_sign(struct pageant_pubkey *key, ptrlen message, strbuf *out,
                 uint32_t flags, char **retstr);

/*
 * Definitions for agent protocol extensions.
 */
#define PUTTYEXT(base) base "@putty.projects.tartarus.org"

#define KNOWN_EXTENSIONS(X)                             \
    X(EXT_QUERY, "query")                               \
    X(EXT_ADD_PPK, PUTTYEXT("add-ppk"))                 \
    X(EXT_REENCRYPT, PUTTYEXT("reencrypt"))             \
    X(EXT_REENCRYPT_ALL, PUTTYEXT("reencrypt-all"))     \
    X(EXT_LIST_EXTENDED, PUTTYEXT("list-extended"))     \
    X(EXT_SESSION_BIND, "session-bind@openssh.com")     \
    /* KiTTY: kageant's own (docs/PROTOCOL-AGENT-KAPPER.md) */   \
    X(EXT_WITHHELD_KEYS, "withheld-keys-v00@kapper.net")         \
    X(EXT_WITHHELD_KEYS_V01, "withheld-keys-v01@kapper.net")     \
    X(EXT_SESSION_BIND_HOST, "session-bind-host-v00@kapper.net") \
    X(EXT_KEY_STATE, "key-state-v00@kapper.net")                 \
    X(EXT_RULES_LIST, "rules-list-v00@kapper.net")               \
    X(EXT_RULES_REMOVE, "rules-remove-v00@kapper.net")           \
    /* end of list */

/* The flags of list-extended (in-process only, kar_ext_local_only) and of
 * key-state-v00@kapper.net: */
#define LIST_EXTENDED_FLAG_HAS_ENCRYPTED_KEY_FILE    1
#define LIST_EXTENDED_FLAG_HAS_NO_CLEARTEXT_KEY      2
#define LIST_EXTENDED_FLAG_CONFIRM_ON_USE            4  /* KiTTY */
#define LIST_EXTENDED_FLAG_CONFIRM_HELLO             8  /* KiTTY: confirm mode
                                                         * 2 - always set
                                                         * alongside bit 4 */
