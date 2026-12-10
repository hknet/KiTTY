/*
 * kitty_hkverify.h: host key migration from stored keys below the "warn below
 * here" entry.
 *
 * Case: the store holds keys of this host only of weak types (no algorithm
 * of the key type above the "warn below here" entry). weakcrypto=refuse leaves
 * those types out of the offer, so the server presents a key of another type,
 * unknown to the store. weakcrypto=prompt: the server presents the stored weak
 * key, the weak cached host key confirmation follows.
 *
 * The migration connection (ssh/transport2.c, ssh/kex2-client.c), the
 * order of the "Cache new host key type" special command and of OpenSSH's
 * host key update:
 *  1. First key exchange: only the stored weak types offered as host key
 *     types (kex, cipher and MAC lists as always). The server's key
 *     checked against the store: equal, or the connection ends (nothing
 *     stored, nothing removed).
 *  2. The server lists no unstored host key type above the line: the
 *     connection ends before the user authentication.
 *  3. User authentication, protected by the stored key.
 *  4. Before the first channel: one key exchange per further stored weak
 *     type the server lists, its key compared with the store (CHECK).
 *     Not equal: the connection ends, nothing stored, nothing removed.
 *  5. One key exchange per unstored key type above the line the server
 *     lists (session host key order), each type the only host key type.
 *     Each key is stored. readonly=yes: the first stores nothing, the
 *     migration ends there.
 *  6. Every new key found in the store: every stored key of a weak type of
 *     the host removed, also of types the server no longer lists. Not
 *     under readonly=yes. The host key update after login does not run in
 *     this connection.
 *
 * Started by -migrate-hostkey (klink, kscp, ksftp. CONF_ssh_migrate_hostkey,
 * set in memory by kitty.exe for one restart). [KiTTY] hostkeymigration=no:
 * no question, no notice, the option ends the connection. In a normal
 * connection: weakcrypto=refuse, a new key and a stored type on the
 * server's list: kitty.exe shows the "Migrate host key" message box (Yes:
 * the session restarts as a migration connection), the console tools show
 * the option. weakcrypto=prompt: kitty.exe shows the message box before
 * the weak cached host key confirmation (No: that confirmation), the
 * console tools show the confirmation only.
 *
 * Pinned host keys (the session's manual host keys, Connection > SSH >
 * Host keys): the pin migration. A pin's type: a full key's own type, a
 * fingerprint of a stored key that key's type, else unknown. The case:
 * one pin of known type or more, every one below the "warn below here" entry.
 * Only for the pins of a saved session (the session file read again, its pins
 * equal to the connection's: no -hostkey pins), hostkeymigration=yes.
 * Otherwise the hint line only. The steps as above, compared with the pins,
 * not with the store: first key exchange with the pinned weak types only,
 * login, one key exchange per further pinned weak type the server lists, one
 * key exchange per key type above the line the server lists (none: the
 * connection ends before the login). Nothing stored. All match: the saved
 * session written (every new key pinned as a full key, every pin of a weak
 * type removed, pins of unknown type kept), the host key store unchanged.
 * kitty.exe: the "Migrate pinned host key" message box before the first key
 * exchange (refuse and prompt), Yes restarts the session as the migration
 * connection, the running session's pins updated after the write (pins_saved).
 *
 * No Windows or PuTTY headers: the SSH layer and the programs' UIs share it.
 */
#ifndef KITTY_HKVERIFY_H
#define KITTY_HKVERIFY_H

#include <stdbool.h>

struct Seat;

/* The question's facts. Fingerprints in the form "Ed25519 255
 * SHA256:...": the key type's name (kitty_hostkey_type_name). */
struct kitty_hkverify_question {
    const char *host;
    int port;
    const char *newtype;   /* the server's key type ("Ed25519") */
    const char *newfp;     /* NULL: not known yet */
    const char *stored;    /* the stored keys, one fingerprint per line
                            * ("RSA 3072 SHA256:...").
                            * pinned: the pins of weak types, "<type>
                            * <fingerprint>" per line */
    const char *session;   /* pinned: the saved session's name */
    bool pinned;           /* the "Migrate pinned host key" message box */
};

/* The answers. PENDING: the answer comes later through done(ctx, answer),
 * once, unless cancel(handle) came first. */
#define KHKV_ANS_UNANSWERED (-1)   /* nobody can answer: the host key question */
#define KHKV_ANS_NO         0
#define KHKV_ANS_YES        1
#define KHKV_ANS_PENDING    2

struct kitty_hkverify_ui {
    int (*ask)(struct Seat *seat, const struct kitty_hkverify_question *q,
               void (*done)(void *ctx, int answer), void *ctx, void **handle);
    /* the connection is gone: done() is never called for this question */
    void (*cancel)(void *handle);
    /* Yes: restart the session as a migration connection. true: the
     * restart is on its way (this connection is closed by it). NULL or
     * false: no restart, the host key question follows. */
    bool (*restart)(struct Seat *seat);
    /* the pin migration wrote the saved session: the running session takes
     * the session's pins. NULL: nothing to update (console tools). */
    void (*pins_saved)(struct Seat *seat, const char *session);
};

/* ssh/transport2.c. NULL (no UI installed): no question, the host key
 * question as before. */
extern const struct kitty_hkverify_ui *kitty_hkverify_ui;

#endif
