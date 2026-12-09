/*
 * kitty_hkverify.h: host key migration from stored keys below the warning
 * line.
 *
 * Case: the store holds keys of this host only of weak types (no algorithm
 * of the key type above the warning line). weakcrypto=refuse leaves those
 * types out of the offer, so the server presents a key of another type,
 * unknown to the store.
 *
 * The migration connection (ssh/transport2.c, ssh/kex2-client.c), the
 * order of the "Cache new host key type" special command and of OpenSSH's
 * host key update:
 *  1. First key exchange: only the stored weak types offered as host key
 *     types (kex, cipher and MAC lists filtered as always). The server's
 *     key checked against the store: equal, or the connection ends
 *     (nothing stored, nothing removed).
 *  2. The server lists no unstored host key type above the line: the
 *     connection ends before the user authentication.
 *  3. User authentication, protected by the stored key.
 *  4. Before the first channel: a key exchange with the first such type
 *     (session host key order) as the only host key type. Its key is
 *     stored.
 *
 * Started by -migrate-hostkey (klink, kscp, ksftp. CONF_ssh_migrate_hostkey,
 * set in memory by kitty.exe for one restart). In a normal connection with
 * a new key and a stored type on the server's list: kitty.exe shows the
 * "Migrate host key" message box (Yes: the session restarts as a migration
 * connection), the console tools show the option.
 *
 * No Windows or PuTTY headers: the SSH layer and the programs' UIs share it.
 */
#ifndef KITTY_HKVERIFY_H
#define KITTY_HKVERIFY_H

#include <stdbool.h>

struct Seat;

/* The question's facts. Fingerprints in the form "ssh-ed25519 255
 * SHA256:...". */
struct kitty_hkverify_question {
    const char *host;
    int port;
    const char *newtype;   /* the server's key type (ssh_id) */
    const char *newfp;     /* NULL: not known yet */
    const char *stored;    /* the stored keys, one fingerprint per line */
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
};

/* ssh/transport2.c. NULL (no UI installed): no question, the host key
 * question as before. */
extern const struct kitty_hkverify_ui *kitty_hkverify_ui;

#endif
