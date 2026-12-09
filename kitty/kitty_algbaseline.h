/*
 * kitty_algbaseline.h: the algorithm baseline (Application > Security >
 * Algorithm baseline, [KiTTY] cryptobaseline and baselinecipher,
 * baselinemac, baselinekex, baselinehostkey).
 *
 * With cryptobaseline=yes an algorithm below the baseline's warning line
 * counts as below the warning line in every session: it is shown below
 * the session's warning line and cannot move above it. The order above
 * the line stays the session's. The saved session keeps its own list
 * (Conf holds the raw list): every reader of a session's Cipher, MAC, Key
 * exchange or Host key list takes the effective list from here
 * (kitty_alglist_get). That is the one "below the warning line" decision:
 * the offer filter, the host key migration, the host key update, the
 * pinned-key and empty-list checks, Change Settings, klink -scan, the
 * session lists of the configuration window, jump hosts.
 *
 * No Windows headers: the SSH layer of every program links it (sshcommon).
 */
#ifndef KITTY_ALGBASELINE_H
#define KITTY_ALGBASELINE_H

#include <stdbool.h>

struct conf_tag;

/* The baseline's lists, read by the program (kitty_win.c, the console
 * tools): false = cryptobaseline off. Else `out` holds the list of `key`
 * (CONF_ssh_cipherlist, CONF_ssh_maclist, CONF_ssh_kexlist,
 * CONF_ssh_hklist), `n` entries, its warning line included. NULL: off. */
extern bool (*kitty_algbaseline_hook)(int key, int *out, int n);

/* Read the baseline again through the hook: at the start of each SSH
 * connection (ssh2_transport_new) and when the configuration window opens
 * outside a session (setup_config_box). A running connection keeps the
 * baseline of its start: its key exchanges, Change Settings' check and the
 * session lists of a configuration window opened in the session. */
void kitty_algbaseline_refresh(void);
/* cryptobaseline=yes at the last refresh */
bool kitty_algbaseline_on(void);

/* Entry i of a session's list `key` as every user of the list takes it:
 * the raw list, or with cryptobaseline=yes the entries below the
 * baseline's warning line moved below the session's warning line (the
 * session's order kept on both sides). */
int kitty_alglist_get(struct conf_tag *conf, int key, int i);
/* id of list `key` is below the warning line by the baseline only (the
 * session's own list has it above) */
bool kitty_alglist_forced(struct conf_tag *conf, int key, int id);

/* settings.c: a list in the session file's words (Cipher, MAC, KEX,
 * HostKey) into `out`, every entry once, the warning line included. NULL
 * or "": KiTTY++'s default list. */
void kitty_alglist_parse(int key, const char *text, int *out);
/* `list` in the session file's words (sfree it) */
char *kitty_alglist_format(int key, const int *list);

#endif
