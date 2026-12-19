/*
 * kitty_pageant.h: interface between windows/pageant.c (upstream PuTTY's
 * Windows Pageant, kept textually close to upstream) and kitty_pageant.c
 * (the fork's kageant additions: Windows OpenSSH client integration,
 * load-keys-on-startup, key-use notify/confirm prompts, persistent key
 * offer order).
 *
 * Windows-only (HWND/FILE/Filename in prototypes); include after putty.h.
 */
#ifndef KITTY_PAGEANT_H
#define KITTY_PAGEANT_H

/* HKCU ...\Run autostart value name (also shown in the tray info box). */
#define KAGEANT_RUN_NAME    "KiTTY-kageant"

/* Message the notice window posts to the tray window when a kageant notice is
 * clicked; the tray handler opens View Keys. kageant already uses WM_APP +5
 * (WM_NETEVENT), +6 (WM_SYSTRAY), +7 (WM_SYSTRAY2) and +8 (WM_DONE_WITH_SOCKET),
 * so +9. This header is included after putty.h (see the file banner), so
 * windows.h - and WM_APP - are in scope. */
#define KAGEANT_WM_NOTICE_CLICK (WM_APP + 9)

/* ---- registry-backed tray toggles (HKCU, consolidated KiTTY hive) ---- */
int kageant_startup_get(void);
void kageant_noload_set(void);    /* -noload: clean-slate run */
int  kageant_noload(void);
/* The STORED setting (get) versus whether the mechanism runs THIS RUN
 * (active). Display and edit use the getter; behaviour uses active. */
int  kageant_startup_active(void);
int kageant_startup_set(int on);
int kageant_notify_get(void);          /* default on */
int kageant_notice_seconds(int fallback);  /* [Agent] noticetimeout */
/* test builds with KITTY_TEST_NOTICE_TRACE=<file>: a notice's title and text
 * appended there for a harness (nothing in a release build) */
void kageant_trace_notice(const char *title, const char *text);
/* the on-demand decryption in a worker (kitty_kageant_decrypt.c) */
void kageant_decrypt_install(HWND tray);
bool kageant_decrypt_busy(void);       /* a decryption in the worker */
void kageant_decrypt_install_load(void);   /* a key file added only */
bool kageant_decrypt_loading(void);   /* a key file added: decryption */
int kageant_notify_set(int on);
int kageant_confirm_get(void);         /* default off */
int kageant_confirm_set(int on);
/* [Agent] askconfirmation modes (classic three-state) */
#define KAGEANT_CONFIRM_NO    0        /* never, even per-key comment opt-ins */
#define KAGEANT_CONFIRM_YES   1        /* prompt for every key use */
#define KAGEANT_CONFIRM_AUTO  2        /* only keys whose comment requests it */
int kageant_confirm_mode(void);
int kageant_confirm_set_mode(int mode);   /* key-list radios: yes/auto/no */
const char *kageant_ini_status(void);  /* ini path when authoritative, else NULL */
/* string settings following the same store precedence as the toggles
 * (key-list window geometry + column widths live here): the value whole,
 * NULL when absent or empty (sfree it) */
char *kageant_setting_str_dup(const char *inikey, const char *regname);
int kageant_setting_str_set(const char *inikey, const char *regname,
                            const char *value);
/* one box with the first [Agent] setting not stored since the last one */
void kageant_setting_failure_box(HWND parent);
/* record a failed write of `key` (the first one wins) for that box; passes ok on */
int kageant_set_note(int ok, const char *key);
int kitty_inifile_registry_authoritative(void);  /* kitty_inifile.c */
int kitty_inifile_read(const char *section, const char *key,
                        char *value, int len);        /* kitty_inifile.c */

/* ---- Windows OpenSSH client integration ---- */

/* ---- load-keys-on-startup + persistent key offer order ---- */
void kageant_track_keypath(const char *path, int encrypted);
int  kageant_startup_loading(void);                 /* a startup load is running */
/* Passphrase cache: 0 = do not cache; capped at KAGEANT_TTL_MAX (5 min - the
 * cache only spans a batch add, so it need not live longer). */
#define KAGEANT_TTL_MAX 300
/*
 * The defaults for every NUMBER the settings dialog can hold. They are here
 * rather than written out again beside each getter because the dialog needs
 * them too: an empty box stores the default, so the value has to be nameable
 * from outside this module. Two copies of "60" that mean the same thing is
 * how one of them ends up changed alone.
 */
#define KAGEANT_TTL_DEFAULT          60
#define KAGEANT_NOTICESECS_DEFAULT   0     /* 0 = each notice's own timing */
#define KAGEANT_AGENTLOG_KB_DEFAULT  5120
#define KAGEANT_AGENTLOG_KEEP_DEFAULT 3
#define KAGEANT_AGENTLOG_DAYS_DEFAULT 90
int  kageant_passphrase_ttl(void);                  /* seconds; 0 = no backstop */
int  kageant_quiet_missing(void);                   /* [Agent] quietmissingkeys */
int  kageant_arrival_notice_get(void);              /* [Agent] messageonkeyarrival */
/* [Agent] retrykeys is THREE-valued: 0 = never retry, 1 = retry from the
 * stored drive+path, 2 = also try the stored path (minus its drive) on a
 * drive that just arrived. Ini spellings: no / yes / ignoredriveletter. */
#define KAGEANT_RETRY_ANYDRIVE 2
int  kageant_retry_keys(void);                      /* [Agent] retrykeys */
int  kageant_unload_on_remove(void);                /* [Agent] unloadonremove */
/* Setters for the [Agent] options above: to the store in charge
 * (kageant_setting_write - the registry in registry mode, kitty.ini
 * otherwise). 0 when the write failed. */
int  kageant_quiet_missing_set(int on);
int  kageant_arrival_notice_set(int on);
/* [Agent] helloconfirm: gate every confirmation behind a Windows Hello
 * presence check (a per-key mode 2 does the same for one key). Boolean. */
int  kageant_hello_get(void);
int  kageant_hello_set(int on);
/* the audit log: [Agent] auditlog on/off (default on) + rotation numbers;
 * kageant_audit_setup() resolves the path and (re)configures the sink -
 * call at startup and after a settings change. */
int  kageant_audit_get(void);
int  kageant_audit_set(int on);
void kageant_audit_setup(void);
/* the numeric knobs and the path override, for the settings dialog */
int  kageant_audit_maxkb_get(void);
int  kageant_audit_keep_get(void);
int  kageant_audit_expire_get(void);
char *kageant_audit_pathsetting_dup(void);   /* NULL: not set (sfree it) */
/* Where the log goes when no path is configured - so the settings dialog can
 * show it instead of leaving an empty box. `create` makes the directory; the
 * dialog passes 0, because opening a dialog must not create directories.
 * NULL when there is no such place (sfree it). */
char *kageant_audit_default_path_dup(int create);
/* write the whole set to the store in charge and re-arm the sink;
 * path NULL/"" clears the override back to the default location */
void kageant_audit_cfg_set(const char *path, int maxkb, int keep,
                           int expiredays);
/* [Agent] agentlogsink: where the records go, KITTY_AUDIT_SINK_* or-ed.
 * _get is the sink in force (an explicit value, else both when the
 * KiTTY++_Agent event log exists, else the file); _explicit is the stored
 * value or -1 when there is none; _set stores one and re-arms the sink. */
int  kageant_audit_sink_get(void);
int  kageant_audit_sink_explicit(void);
int  kageant_audit_sink_set(int sinks);
/* 1 when the KiTTY++_Agent event log is registered on this machine */
int  kageant_audit_eventlog_exists(void);
/* Event Viewer on a custom view of the agent's events */
void kageant_eventviewer_open(HWND owner);
int  kageant_retry_keys_set(int mode);              /* 0/1/KAGEANT_RETRY_ANYDRIVE */
int  kageant_unload_on_remove_set(int on);
int  kageant_passphrase_ttl_set(int seconds);
int  kageant_hello_ttl(void);      /* Hello KEK cache seconds; default 60 */
int  kageant_hello_ttl_set(int seconds);

/* Re-encrypt idle keys.
 * Mode: 0 off (a key's own value still applies), 1 default for keys without
 * their own value, 2 enforced for every key. Seconds: KAGEANT_AUTOENC_USE
 * (1) = right after each use, else 30 s .. 7 d. A per-key value of -1 means
 * "agent default", 0 = off for this key. */
#define KAGEANT_AUTOENC_USE 1
#define KAGEANT_AUTOENC_MIN 30
#define KAGEANT_AUTOENC_MAX (7 * 86400)
int  kageant_autoenc_mode(void);
int  kageant_autoenc_mode_set(int mode);
int  kageant_autoenc_seconds(void);
int  kageant_autoenc_seconds_set(int seconds);
/* "10m", "2 h", "1d", "immediately" or "use", "off", bare seconds -> value (-1 = no parse). */
int  kageant_autoenc_parse(const char *text);
/* value -> "immediately" / "off" / "10 m" / "2 h" / "45 s" (buf >= 24) - for display. */
void kageant_autoenc_format(int seconds, char *buf, size_t len);
void kageant_idle_note_use(ptrlen pubblob);            /* a signature happened */
int  kageant_idle_get_key(ptrlen pubblob);             /* own value or -1 */
void kageant_idle_set_key(ptrlen pubblob, int value);  /* -1 = agent default */
int  kageant_idle_effective(ptrlen pubblob);           /* resolved seconds, 0 = none */
/* The time left until a decrypted key re-encrypts: 1 with the seconds set,
 * 2 for "immediately" (after its next use), 0 when it is encrypted or has
 * no idle time. */
int  kageant_idle_remaining(ptrlen pubblob, unsigned *remaining_seconds);
int  kageant_idle_tick(void);                          /* re-encrypt due keys; count */
void kageant_idle_install(void);                       /* hook the agent core */
/* The colour theme is application-wide, not the agent's own: kitty_theme_pref.h
 * declares it, and kittygen and kitty read the same setting. */
/* Which page of the settings dialog was showing when it was last closed, so
 * it reopens where it was left. Transient WINDOW STATE, not a configuration
 * option: it lives in the registry only and deliberately has no kitty.ini
 * spelling, the same rule the window geometry follows. */
int  kageant_settings_tab_get(void);
int  kageant_settings_tab_set(int page);
void kageant_note_pending(const char *path, int encrypted, int slot);
void kageant_forget_loaded_by_blob(ptrlen blob);   /* removed in View Keys */
char *kageant_paths_of_blob(ptrlen blob);  /* every file it came from; free it */
char *kageant_file_of_blob(ptrlen blob);   /* first tracked path, for re-loading;
                                            * malloc'd or NULL */
/* KiTTY: Hello-protected keys - the startup list's side (kitty_pageant.c) */
int kageant_startup_replace_path(const char *oldpath, const char *newpath,
                                 int encrypted);   /* -1 = keep the mode */
int kageant_startup_forget_path(const char *path);
int kageant_keypath_encrypted(const char *path);   /* 1/0, -1 untracked */
char *kageant_hello_file_of_blob(ptrlen blob);     /* first file WITH a sidecar */
char *kageant_paths_of_blob_annotated(ptrlen blob);/* details' Loaded-from text */
/* How a key file is protected on disk: the key list's Protection column.
 * Ordered from strong to weak: a key with several files takes the weakest. */
enum {
    KAGEANT_PROT_NOFILE,       /* no file tracked, or not readable */
    KAGEANT_PROT_SK_HELLO,     /* FIDO security key, file with Windows Hello
                                * (a .hello file beside it) */
    KAGEANT_PROT_SK_PASS,      /* FIDO security key, file with a passphrase */
    KAGEANT_PROT_SK,           /* FIDO security key: the private key stays on
                                * the device */
    KAGEANT_PROT_HELLO,        /* Windows Hello (a .hello file beside it) */
    KAGEANT_PROT_PASSPHRASE,   /* encrypted with a passphrase */
    KAGEANT_PROT_NONE          /* not encrypted */
};
int kageant_file_protection(const char *path);
int kageant_blob_protection(ptrlen blob);
/* pending (not-loaded) startup entries, for the key list window */
int kageant_pending_count(void);
int kageant_pending_get(int i, const char **path, int *encrypted,
                        const char **fp, int *failed);
/* refused because the file at that path is not the key we recorded */
int kageant_pending_mismatch(int i);
int kageant_mismatch_count(void);
/* refused as "unverified": the file is there, no fingerprint is on record */
int kageant_pending_unverified(int i);
int kageant_unverified_count(void);
/* the file "Accept this key" loads for that entry (copy it), NULL if none */
const char *kageant_pending_accept_file(const char *path);
/* fingerprint of the file at that path right now, or NULL; free it */
char *kageant_fp_of_file(const char *path);
/* The same file's key as the agent's records name it (type, bits and the
 * SHA256 hash; an SSH-1 key's bits and MD5 hash), or NULL. Free it. */
char *kageant_record_fp_of_file(const char *path);
/* The same for a public blob the agent holds (SSH-2, or the SSH-1
 * exponent-first blob). Free it. */
char *kageant_record_fp_of_blob(ptrlen blob);
/* One record of a change kageant itself made to the agent's keys: ev =
 * "add", "remove", "remove-all", "reencrypt" or "reencrypt-all"; blob names
 * the key (its fp and comment are looked up; empty for the -all kinds);
 * reason = gui, cmdline, lifetime, device-removal, idle. */
void kageant_audit_keyset(const char *ev, ptrlen blob, const char *result,
                          const char *reason);
/* Event 152 (kitty_kageant_audit.c); installed as kageant_decrypt_audit_hook
 * with trigger first-use. */
void kageant_audit_decrypt(const char *fp, const char *comment,
                           const char *result, const char *trigger,
                           unsigned long pid);
void kageant_do_decrypt_audit(const char *fp, const char *comment,
                              const char *result, unsigned long pid);
/* the user accepted a changed or unverified key in the key list: load it and
 * adopt its fingerprint. The ONLY path that ever adopts one - see the comment
 * there. */
int kageant_accept_pending_key(const char *path);
/* the user browsed a not-loaded (absent/unparseable, never mismatch or
 * unverified) entry to
 * a file: load it, keep slot + confirm marker, rewrite the path in place.
 * 1 = done, 0 = the file holds a different key (refused), -1 = would not load */
int kageant_locate_pending_key(const char *oldpath, const char *newpath);
/* report a load pass: keys newly refused as a mismatch, and keys newly
 * refused as "unverified" (no fingerprint on record to check the file by).
 * A notice, never a prompt. */
void kageant_note_verify_problem(int mismatch_new, int nofp_new);
/* startup keys back on a drive (automatic pass): one notice unless
 * [Agent] messageonkeyarrival=no. drive "E:\", or NULL for several/a share */
void kageant_note_key_arrival(int loaded, const char *drive);
/* answer a "Retry unavailable keys": one notice whatever happened, "nothing" included */
void kageant_note_retry_result(int loaded, int refused, int absent,
                               int broken, int unverified);
void kageant_drop_pending(const char *path);   /* memory + stored list */
/* per-key load mode: 1 = deferred (,encrypted), 0 = decrypt at load
 * (,plain), -1 = key not tracked */
int kageant_startup_mode_get(const char *path);
void kageant_startup_mode_set(const char *path, int encrypted);
/* On device arrival. arrived_mask is DEV_BROADCAST_VOLUME's dbcv_unitmask
 * (bit 0 = A:), giving the letter(s) that just appeared; 0 when the arrival
 * did not name a volume, in which case only the stored paths are probed. */
void kageant_retry_pending_keys(unsigned long arrived_mask);
void kageant_retry_pending_keys_now(void);          /* key list, "Retry unavailable keys" */
void kageant_media_gone(void);                      /* on device removal */
/* ssh-add -t key lifetimes: the agent core calls kageant_key_set_lifetime via
 * kageant_key_lifetime_hook when a key is added with a lifetime; a frontend
 * timer calls kageant_expire_due_keys() (returns how many it removed).
 * seconds == 0 clears a pending lifetime (key removed, or re-added without
 * -t); a NULL blob clears them all (remove-all). The _get/_count accessors
 * feed the key list's Lifetime column and the details dialog. */
extern void (*kageant_key_lifetime_hook)(ptrlen pubblob, unsigned seconds);
void kageant_key_set_lifetime(ptrlen pubblob, unsigned seconds);
int  kageant_expire_due_keys(void);
/* The heartbeat runs only while there is something for it to do (a pending
 * lifetime, a key on the idle list, or the idle policy on). The frontend
 * calls kageant_tick_wanted() after every tick and disarms the timer when
 * it returns 0; it installs kageant_tick_arm_hook so the agent side can
 * request the timer back when one of those becomes true again. */
int  kageant_tick_wanted(void);
extern void (*kageant_tick_arm_hook)(void);
int  kageant_key_lifetime_get(ptrlen pubblob, unsigned *set_seconds,
                              unsigned *remaining_seconds);
int  kageant_lifetime_count(void);
void kageant_forget_startup_key(const char *path);  /* drop one stored entry */
void kageant_notify_startup_missing(void);
void kageant_warn_unprotected_memory(void);  /* once: CryptProtectMemory dead */
int kageant_save_startup_keys(void);   /* 1 written, 0 a write failed (GetLastError) */
void kageant_load_startup_keys(void);
int kageant_set_run_entry(int on);     /* HKCU ...\Run autostart entry; 1 done, 0 not (GetLastError) */
int kageant_set_autostart(int on);     /* Startup shortcut (portable) or Run key; 1 done, 0 not */
int kageant_autostart_active(void);    /* is our autostart artifact actually present? */
char *kageant_autostart_conflict(void);  /* another agent registered? (sfree) */
void kageant_save_key_order(void);
void kageant_apply_saved_order(void);
int kageant_nloaded(void);             /* key paths tracked this session */

/* ---- key-use confirm/notify (installed as agent-core hook pointers) ---- */
struct kageant_dest;   /* pageant.h: a connection's session-binds */
struct kageant_holder; /* pageant.h: the agent holding a forwarded key */
int kageant_do_confirm(const char *comment, int key_confirm, const char *fp,
                       const struct kageant_dest *dest,
                       const struct kageant_holder *holder);
void kageant_do_mutation_notice(int op, const char *comment, const char *fp);
int  kageant_ipc_blocked(int op, const char *fp);   /* IPC access-control policy */
void kageant_confirm_resume(void);  /* lift the confirm-suppress latch */
int  kageant_confirm_suppressed(void);  /* is the latch engaged? */
void kageant_lockdown_retire(void);  /* lockdownmode -> both blocks, once */
int  kageant_blockadd_get(void);
int  kageant_blockadd_set(int on);
int  kageant_blockremove_get(void);
int  kageant_blockremove_set(int on);
int  kageant_allowipclock_get(void);    /* ssh-add -x / -X allowed (default no) */
int  kageant_allowipclock_set(int on);
int  kageant_readknownhosts_get(void);  /* OpenSSH's known_hosts read (default no) */
int  kageant_readknownhosts_set(int on);
/* key changes and the lock refused over a forwarded agent (default yes) */
int  kageant_blockforwarded_get(void);
int  kageant_blockforwarded_set(int on);
/* Destination rules kept or applied - the hints of the add and removal
 * notices (kitty_pageant.c). The key named by its comment, else its
 * fingerprint; each NULL when the key has no rules in the rule store.
 *   _apply_hint: "Destination rules stored for <key> apply: <the first 3
 *     destinations, +N>."
 *   _kept_hint: "The destination rules of <key> stay stored ..."
 *   _kept_add / _held: count keys with rules about to be removed (one key;
 *     every key the agent holds), _kept_take: the text for them ("<n>
 *     removed keys keep ..." for several), the count reset.
 *   _hint_notice: a notice of its own (the Key List's Add Key, Remove,
 *     Remove All), under "Notify on key use". */
char *kageant_rules_apply_hint(const char *fp, const char *comment);
char *kageant_rules_kept_hint(const char *fp, const char *comment);
void kageant_rules_kept_add(const char *fp, const char *comment);
void kageant_rules_kept_held(void);
char *kageant_rules_kept_take(void);
void kageant_rules_hint_notice(const char *title, const char *text);
/* kageant_fwd_blocked_hook (pageant.h): the setting, and the record */
int  kageant_fwd_blocked(int op, const char *fp);
/* requests by window messages (WM_COPYDATA) accepted (default no) */
int  kageant_allowwmcopydata_get(void);
int  kageant_allowwmcopydata_set(int on);
/* no Pageant window: another program (KeeAgent) takes it (default no) */
int  kageant_leavewindow_get(void);
int  kageant_leavewindow_set(int on);
/* the target entry for the "Pageant" window of another program */
#define KAGEANT_FWD_WINDOW "window"
/* Forwarding to other agents (kitty_agentfwd.c). The targets, in order:
 * [Agent] forwardtargetN in kitty.ini, else the REG_MULTI_SZ
 * ForwardTargets, each \\.\pipe\<name> or KAGEANT_FWD_WINDOW (the
 * "Pageant" window of another program). *out gets an array of n strings
 * (sfree each and the array). Returns n. */
int  kageant_fwd_targets_get(char ***out);
/* 1 while a policy sets the list (the Forwarding page greys its buttons) */
int  kageant_fwd_targets_policy(void);
int  kageant_fwd_targets_set(char *const *targets, int n);
/* "Targets: any program holding the pipe" (KS_FORWARDHOLDERS any), else
 * trusted agents only, the default. A policy, else the machine key, never
 * the user's store. src: KS_SOURCE_* (may be NULL). */
int  kageant_fwd_any_get(int *src);
/* the key list wait per target, 1-30 s (default 2), then the sign wait,
 * 5-300 s (default 60) */
int  kageant_fwd_listwait_get(void);
int  kageant_fwd_listwait_set(int seconds);
int  kageant_fwd_signwait_get(void);
int  kageant_fwd_signwait_set(int seconds);
/* "Pipe clients": 1 KiTTY++ programs and trusted programs only (role
 * "client" of kitty_trustedagents.h), 0 every program, the default. src:
 * KS_SOURCE_* of the value (may be NULL). Never written here: only the
 * elevated kageant -pipeclients writes the machine key. */
int  kageant_pipeclients_get(int *src);
/* a click on the pipe-client notice: the settings on the Clients page */
#define KAGEANT_WM_NOTICE_CLIENTS (WM_APP + 18)
/* an elevated -pipeclients or -trustclient ended (wParam: its exit code,
 * lParam: which, KAGEANT_ELEV_*) */
#define KAGEANT_WM_ELEV_DONE (WM_APP + 19)
/* the forwarding-target notice was clicked: the Forwarding page */
#define KAGEANT_WM_NOTICE_FORWARD (WM_APP + 20)
/* the Forwarding page's holder probe ended (lParam: its result, the
 * page frees it) */
#define KAGEANT_WM_FWD_PROBED (WM_APP + 21)
int  kageant_opensshpipe_get(void);   /* [Agent] opensshpipe */
int  kageant_opensshpipe_set(int on);
char *kageant_extrapipe_dup(void);   /* [Agent] extrapipe, NULL/"" = none */
int  kageant_extrapipe_set(const char *name);
int  kageant_extrapipe_valid(const char *name);
int  kageant_pipename_valid(const char *name);   /* forwarding targets */
int  kageant_setsshauthsock_get(void);   /* [Agent] setsshauthsock */
int  kageant_setsshauthsock_set(int on);
char *kageant_sshauthsock_value_dup(void);   /* [Agent] sshauthsockvalue */
int  kageant_sshauthsock_value_set(const char *v);
int  kageant_opensshservice_start_get(void);   /* [Agent] opensshservicestart: 2, 3 or 0 */
int  kageant_opensshservice_start_set(int start);
/* a click on the OpenSSH pipe notice: the service box */
#define KAGEANT_WM_NOTICE_OSSH (WM_APP + 16)
/* the elevated service commands ended (wParam: their exit code) */
#define KAGEANT_WM_OSSH_DONE (WM_APP + 17)
/* A WM_COPYDATA request (its sender cannot be identified): 1 serve it, 0 refuse
 * it (the setting is off, the default: a refused-request record, reason
 * window-messages). A notice once per run, under the key-use notice
 * setting; its click opens the settings on the Security page
 * (KAGEANT_WM_NOTICE_SECURITY). */
int  kageant_wmcopydata_request(void);
#define KAGEANT_WM_NOTICE_SECURITY (WM_APP + 15)
/* the full path of the program behind a request (pid), NULL when not
 * known; sfree it (kitty_kageant_audit.c, kageant_req_path_hook) */
char *kageant_req_path_dup(unsigned long pid);
/* Action when Windows is locked: 0 no action, 1 lock, 2 re-encrypt */
int  kageant_winlock_mode(void);
int  kageant_winlock_mode_set(int mode);
/* one agent-log line (kitty_kageant_audit.c; also in kitty_pageant_int.h) */
void kageant_audit_use(const char *ev, const char *fp, const char *comment,
                       const char *result, const char *reason, unsigned long pid);
/* the same with a session-bind's destination: dest and fwd as
 * kageant_dest_fields (kitty_kageant_dest.h) makes them, NULL = absent */
void kageant_audit_use_dest(const char *ev, const char *fp,
                            const char *comment, const char *result,
                            const char *reason, unsigned long pid,
                            const char *dest, const char *fwd);
struct kageant_holder;
void kageant_audit_use_holder(const char *ev, const char *fp,
                              const char *comment, const char *result,
                              const char *reason, unsigned long pid,
                              const char *dest, const char *fwd,
                              const struct kageant_holder *holder);
/* kageant_refused_hook (pageant.h): a refused request in the audit log */
void kageant_audit_refused(const char *reason, unsigned long pid,
                           const struct kageant_dest *dest);
/* kageant_bind_hook (pageant.h): a session-bind accepted */
void kageant_audit_bind(ptrlen hostkey, bool forwarding, unsigned long pid);
/* kageant_restricted_hook (pageant.h): event 104 */
void kageant_audit_restricted(const char *fp, const char *comment,
                              const char *result, const char *reason,
                              unsigned long pid, const struct kageant_dest *d,
                              const char *rule);
/* event 110, a key added, with the key's destination rules */
void kageant_audit_add(const char *fp, const char *comment,
                       const char *reason, unsigned long pid,
                       const char *path);
/* event 116: the rule editor's OK changed this key's rules (the store in
 * force is the new one) */
void kageant_audit_rules(const char *fp, const char *comment);
void kageant_audit_rules_ex(const char *fp, const char *comment,
                            const char *result, const char *reason,
                            unsigned long pid, const char *rules_now);
/* kageant_rules_remove_hook (pageant.h): kageant -R's confirmation */
int kageant_rules_remove_confirm(const char *fp, const char *comment,
                                 const char *rules, unsigned long pid);
/* kageant_requester_is_self_hook (pageant.h): pid runs from kageant's own
 * program file (rules-list: kageant -l only) */
bool kageant_requester_is_self(unsigned long pid);
/* the agent lock's frontend half (kitty_pageant.c) */
int  kageant_ipc_lock_allowed(void);
void kageant_do_lock_event(int op, int result);
void kageant_winlock_session(int locked);   /* the Windows session locked / unlocked */
int  kageant_notice_timeout_get(void);   /* raw seconds, 0 = default */
int  kageant_notice_timeout_set(int seconds);
int kageant_comment_wants_confirm(const char *comment);
void kageant_do_notify(const char *comment, const char *fingerprint,
                       const struct kageant_holder *holder);
/* the hook pointers themselves live in the agent core (../pageant.c) */
extern int (*kageant_confirm_hook)(const char *comment, int key_confirm,
                                  const char *fp,
                                  const struct kageant_dest *dest,
                                  const struct kageant_holder *holder);
extern void (*kageant_random_hook)(void *buf, size_t size);
/* the public blob behind a deferred-decryption prompt (agent core) */
struct PageantClientDialogId;
ptrlen pageant_dlgid_pubblob(struct PageantClientDialogId *dlgid);
extern int (*kageant_comment_confirm_hook)(const char *comment);
extern void (*kageant_notify_hook)(const char *comment,
                                   const char *fingerprint,
                                   const struct kageant_holder *holder);
/* KiTTY: outcome of a signing request, for the key list's tint. */
extern void (*kageant_keyuse_hook)(const char *fingerprint,
                                   const char *comment, int allowed,
                                   unsigned long req_pid,
                                   const struct kageant_dest *dest,
                                   const struct kageant_holder *holder);
/* KiTTY: an external client requested the identity list. Used to speak up about
 * keys being held back, at the moment their absence costs something. */
extern void (*kageant_identities_asked_hook)(unsigned long pid);
void kageant_do_identities_asked(unsigned long pid);
/* kageant_nokey_hook (pageant.h): a program's SSH-2 key list was empty,
 * every key left out by its destination rules - event 104 and a notice */
void kageant_do_nokey(const char *reason, unsigned long pid,
                      const struct kageant_dest *dest);

/* ---- provided by windows/pageant.c for kitty_pageant.c ---- */
HWND kageant_traywindow(void);         /* tray window, for balloon popups */
int  kageant_keylist_open(void);       /* the key list is on screen */
void win_add_keyfile(Filename *filename, bool encrypted);
/* the tray tooltip carries the always-true state, so "why did my login stop
 * working?" has an answer hours later; re-composed when that state changes */
void kageant_refresh_tray_tip(void);


/* KiTTY: the two notice accents, shared with the key list's key-use tint so
 * one palette covers both. Amber warns, blue informs. */
#ifndef KAGEANT_NOTICE_WARN
#define KAGEANT_NOTICE_WARN RGB(190, 110, 0)
#define KAGEANT_NOTICE_INFO RGB(40, 70, 170)
/* the key list: a row whose key file is protected with Windows Hello */
#define KAGEANT_HELLO_TINT      RGB(0xdd, 0xea, 0xfb)
#define KAGEANT_HELLO_TINT_DARK RGB(0x1b, 0x2f, 0x4a)
/* red: a certificate servers refuse (expired, not yet valid) */
#define KAGEANT_NOTICE_ERR  RGB(175, 30, 30)
#endif

/* KiTTY: key-use tint. kageant_note_keyuse() is the kageant_keyuse_hook;
 * the key list calls kageant_flash_get() while painting a row and
 * kageant_flash_any() to decide whether it still needs its repaint timer.
 * kageant_keylist_flash_changed() lives in windows/pageant.c. */
int kageant_flash_get(const char *fingerprint, int *allowed);
int kageant_flash_any(void);
void kageant_note_keyuse(const char *fingerprint, const char *comment,
                         int allowed, unsigned long req_pid,
                         const struct kageant_dest *dest,
                         const struct kageant_holder *holder);
void kageant_keylist_flash_changed(void);
/* windows/pageant.c: an open Key List queries the forwarding targets again
 * (a forwarded signature, a changed target list) */
void kageant_keylist_fwd_refresh(void);

#endif /* KITTY_PAGEANT_H */
