/*
 * kitty_evclass.c - which terminal Event Log lines are NOTABLE: the one
 * table the Event Log notifier reads. The class of each KiTTY++ line comes
 * from this table, never from the call site, so a line changes class by one
 * table entry. A line not matched here is routine - upstream PuTTY's lines
 * among them.
 *
 * Each pattern is the line's fixed text with '*' for each variable part
 * (kitty_evclass_match). The comment before a group states which event it
 * covers. Lines that answer a click of the user with a notice of their own
 * ("Could not be started", "Open Logfile failed") stay routine: the
 * notifier would only repeat the notice.
 */
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include "kitty_evclass.h"

static const char *const kitty_evclass_notable[] = {
    /* auto-reconnect waits for a locked agent key, gives up, or meets a
     * failure it does not know (KT_RC_LOG_WAIT, _STOP, _REPORT, _KEYGONE) */
    "Reconnect: * - waiting until the agent's key is usable*",
    "Reconnect: * - stopped",
    "Reconnect: this failure is not recognised*",
    /* no instance of the agent's pipe came free within agentpipewait: the
     * agent request failed (KT_WIN_AGENT_PIPE_BUSY_FMT) */
    "SSH agent pipe busy: no answer within * s",
    /* kageant did not use its known_hosts file for the key list of this
     * login: a NUL byte in it (KT_AGENT_MSG_KH_DAMAGED_FMT, kageant's
     * record 143) */
    "kageant: known_hosts not used: NUL byte in line * (*)",
    /* Break of a Local session not sent: the program file at kitty.exe's
     * path changed since the start (KT_CONPTY_BREAK_REFUSED_LOG, event 900).
     * No notice of its own: the badge is the only sign. */
    "Break not sent: the program file changed since the start*",
    /* Copy All to Clipboard refused (window.c): turned off in the session
     * or sent by another program, the first refusal and the summaries. No
     * notice of its own. */
    "Copy All to Clipboard refused*",
    /* a reconnect attempt cannot connect (window.c) */
    "Unable to open connection to*",
    /* the connection drops with auto-reconnect on */
    "Lost connection, trying to reconnect...",
    /* the login script ran out of time: the rutty script starts anyway */
    "Login script (Connection > Login) has not finished; starting *",
    /* a script request refused or failed (rutty) */
    "script not sent: *",
    "script timeout !",
    "script file not found",
    "script file read failed",
    /* session log: rotation off (the name cannot change), time stamp
     * pattern empty. The interval line ("Log rotation: a new log file
     * every *") is routine. */
    "Log rotation off: *",
    "Log timestamp: that strftime pattern produces nothing*",
    /* host keys: accept-new did not apply, the update's proof failed or was
     * refused, a stored key replaced or removed by the server. What
     * readonly=yes keeps out of the store is routine: the store was set
     * read-only. */
    "Host key not stored (accept-new): a key of another type *",
    "Host key not stored (the server's proof failed): *",
    "Host keys not updated (the server refused the proof request): *",
    /* the limit "Keys per type and host" blocks a key the server offers over
     * the verified connection. Declined by the user: routine. */
    "Host keys not updated for * port *: the limit \"Keys per type and host\" (*) blocks the change of the * keys.",
    /* updatehostkeys=ask and the question went without an answer (its
     * notice ran out or was replaced, a hidden kitty.exe, the server closed):
     * nothing changed and nobody decided it */
    "Host key not stored (updatehostkeys=ask, not answered): *",
    "Host key kept (updatehostkeys=ask, not answered): *",
    "Host key replaced (proven by the server): *",
    "Host key removed (no longer offered by the server): *",
    /* Terrapin (CVE-2023-48795): no strict key exchange with ChaCha20 or a
     * CBC cipher in ETM mode (ssh/transport2.c). A rekey that left the
     * post-quantum key exchange (OpenSSH's line) */
    "SSH connection is vulnerable to 'Terrapin' attack (CVE-2023-48795)",
    "WARNING: rekeyed connection is not using a post-quantum key exchange algorithm: *",
    /* an algorithm split out of a list entry in 0.85.1.24 is below the line
     * (ssh/transport2.c): why a server that connected silently now prompts */
    "'*' is below the \"warn below here\" entry since KiTTY++ *: entry \"*\" on the * panel",
    /* group 14 or RSA key exchange used above the line of a changed list,
     * a small group from the server below the line (ssh/transport2.c) */
    "Key exchange *: above the \"warn below here\" entry in this session, below it in the KiTTY++ default list",
    "Diffie-Hellman group exchange: *-bit group from the server, below the \"warn below here\" entry as \"*\"",
    /* [KiTTY] weakcrypto=refuse ended the connection */
    "Refused: * (weakcrypto=refuse)",
    /* the server refused an environment variable */
    "Server refused to set environment variable * - its sshd_config needs *",
    /* the key file does not match its pinned fingerprint */
    "Key file \"*\" REFUSED: fingerprint * is not the recorded *",
    /* a download check blocked, failed, timed out or lost the file */
    "Blocked by Windows policy: *",
    "Windows' check of the download failed: *",
    "Mark of the Web not written (Zone.Identifier): *",
    "The file is gone after Windows' check: *",
    "Windows' check of the download gave no answer within * seconds.",
    /* a transfer tool is missing */
    "kscp was not found. *",
    "WinSCP was not found. *",
    "FileZilla was not found. *",
    /* FileZilla without its temporary site entry: the password not handed
     * over (KT_XFER_FZ_NO_SITE_ENTRY) */
    "Start FileZilla: no temporary site entry could be written.*",
    /* the clipboard command did not start (KT_XFER_RUN_CLIP_TOO_LONG,
     * _FAILED) */
    "Run clipboard command: not started*",
    /* the bell's sound file does not play: the default sound from now on */
    "Bell: the sound file * does not play, the bell uses the default sound*",
    /* an OSC 8 folder link without WinSCP or FileZilla: the path on the
     * clipboard instead */
    "OSC 8 folder link: no program for folders is installed *",
    /* a hyperlink or a clicked URL refused */
    "OSC 8 link not opened: *",
    "Link not opened: *",
    /* workplace proxy mode without its proxy, a named proxy that does not
     * load */
    "workplace proxy mode: proxy \"*\" is not defined - connection NOT proxied",
    "Unable to load proxy definition",
    /* a save kept the stored secret: master password locked or never set
     * up, DPAPI failed */
    "The master password is locked: * was not saved.",
    "No master password was set up: * was not saved.",
    "Windows could not encrypt the * (DPAPI: *): * was not saved.",
    /* the user name of an ssh:// link held a control character: ignored */
    "ssh:// link: user name ignored: *",
    /* a session name twice in the file store: one copy unused */
    "Session \"*\": opened from *; * stands for the same name and is not used",
    /* OSC 5113 file transfers: refused, limited, failed. A refusal by the
     * user is routine: the user did it. */
    "File transfer *: refused, another transfer is active",
    "File transfer *: dropped (command out of order)",
    "File transfer *: expired after * minutes without activity",
    "File transfer: a command over the size limit was ignored",
    "File transfer *: refused \"*\" (*)",
    "File transfer *: path \"*\" refused (*)",
    "File transfer *: * failed (*)",
    "File transfer *: could not read *",
    /* host notifications dropped by the flood rule */
    "Notifications from the host: * dropped (more than one in 2 seconds).",
    /* remote clipboard: payloads dropped, writes and reads refused or
     * limited, a grant withdrawn. An empty write is routine: nothing was
     * there to write. */
    "* was too large and was dropped",
    "* was too large and was dropped; * further payload* also dropped",
    "Remote clipboard write ignored: more than the *",
    "Remote clipboard write ignored: the window does not have focus*",
    "Clipboard read refused (*)",
    "Clipboard read refused (*); * further request* also refused",
    "Clipboard approval withdrawn: *",
    "Clipboard permission withdrawn: *",
    "Clipboard reads refused for the rest of this session; *",
    "Malformed OSC 5522 write request, aborting (EINVAL)",
    "Clipboard write request exceeds the size limit (* MB), aborting (EFBIG)",
    "Clipboard write request has too many MIME types or aliases, aborting (EFBIG)",
    "Clipboard write failed: could not open the clipboard (EIO)",
    "Paste event not sent: clipboard reads set to Deny, pasted as text",
    "far2l clipboard read refused: *",
    /* a folder reported by the host (OSC 7) refused */
    "OSC 7 folder refused: *",
};

bool kitty_evclass_match(const char *p, const char *t)
{
    /* iterative glob: on a mismatch after a '*', the star takes one more
     * character and the rest is tried again - no recursion */
    const char *star = NULL, *mark = NULL;

    if (!p || !t)
        return false;
    while (*t) {
        if (*p == '*') {
            star = ++p;
            mark = t;
        } else if (*p == *t) {
            p++;
            t++;
        } else if (star) {
            p = star;
            t = ++mark;
        } else {
            return false;
        }
    }
    while (*p == '*')
        p++;
    return *p == '\0';
}

/* a port forwarding of the session not opened: the local port in use or
 * not allowed (ssh/portfwd.c), the server refused the remote one
 * (ssh/connection1-client.c, connection2-client.c), a remote one twice */
static const char *const kitty_evclass_portfwd[] = {
    "Local *port * forwarding to * failed: *",
    "Local *port * SOCKS dynamic forwarding failed: *",
    "Remote port forwarding from * refused",
    "Duplicate remote port forwarding to *",
};

bool kitty_evclass_is_portfwd_failure(const char *line)
{
    size_t i;

    if (!line || !*line)
        return false;
    for (i = 0; i < sizeof(kitty_evclass_portfwd) /
                    sizeof(kitty_evclass_portfwd[0]); i++)
        if (kitty_evclass_match(kitty_evclass_portfwd[i], line))
            return true;
    return false;
}

bool kitty_evclass_is_notable(const char *line)
{
    size_t i;

    if (!line || !*line)
        return false;
    if (kitty_evclass_is_portfwd_failure(line))
        return true;
    for (i = 0; i < sizeof(kitty_evclass_notable) /
                    sizeof(kitty_evclass_notable[0]); i++)
        if (kitty_evclass_match(kitty_evclass_notable[i], line))
            return true;
    return false;
}

/* The badge queue (kitty_evclass.h). Every field under the lock. A line
 * logged while a message is on its way joins that message: one message
 * per take, not one per line, the count exact. */
static void evnote_lock(EvNoteQueue *q)
{
    while (InterlockedCompareExchange((LONG volatile *)&q->lock, 1, 0))
        Sleep(0);
}

static void evnote_unlock(EvNoteQueue *q)
{
    InterlockedExchange((LONG volatile *)&q->lock, 0);
}

bool evnote_put(EvNoteQueue *q, const char *line)
{
    size_t n = strlen(line) + 1;
    char *dup = malloc(n), *old;
    bool post;

    if (!dup)
        return false;
    memcpy(dup, line, n);
    evnote_lock(q);
    old = q->latest;
    q->latest = dup;
    q->lines++;
    post = !q->posted;
    q->posted = true;
    evnote_unlock(q);
    free(old);
    return post;
}

void evnote_post_failed(EvNoteQueue *q)
{
    evnote_lock(q);
    q->posted = false;
    evnote_unlock(q);
}

char *evnote_take(EvNoteQueue *q, int *lines)
{
    char *s;

    evnote_lock(q);
    q->posted = false;
    s = q->latest;
    q->latest = NULL;
    *lines = q->lines;
    q->lines = 0;
    evnote_unlock(q);
    return s;
}
