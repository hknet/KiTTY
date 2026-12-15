/*
 * kitty_storage.h: interface between windows/storage.c (upstream PuTTY's
 * storage API, kept textually close to upstream) and kitty_storage.c (the
 * fork's store state: runtime registry root, fallback hives, portable file
 * backend). The at-rest credential crypto is declared in kitty_secretstore.h.
 *
 * Windows-only; include after putty.h/windows.h.
 * Returned char* ownership follows the comments in kitty_storage.c.
 */
#ifndef KITTY_STORAGE_H
#define KITTY_STORAGE_H
#include "putty.h"
#include "storage.h"   /* settings_r, settings_w */

/* Read-only fallback hives (precedence: our base > old KiTTY hive > stock
 * PuTTY). Sessions present only in an older hive stay loadable; edits write
 * to our base. */
#define OLD_KITTY_HIVE_SESSIONS "Software\\9bis.com\\KiTTY\\Sessions"
#define PUTTY_HIVE_SESSIONS     "Software\\SimonTatham\\PuTTY\\Sessions"

/* Which of those a session was read from. Recorded on the open handle, because
 * the at-rest format differs per hive: an old-KiTTY password is legacy-encrypted
 * and nothing else is. */
#define KSEC_HIVE_PRIMARY  0   /* our own kapper.net hive (or PuTTY base if KiClassName=PuTTY) */
#define KSEC_HIVE_OLDKITTY 1   /* read-only fallback: old 9bis KiTTY (legacy-encrypted passwords) */
#define KSEC_HIVE_PUTTY    2   /* read-only fallback: stock PuTTY (only our own cleartext can live here) */

/* Marker prefix of a DPAPI-wrapped stored secret (see ksec_protect_*). */
#define KITTY_SECRET_DPAPI_MARK "DPAPI1:"

/* Forget the cached session -> folder answers (kitty_read_session_folder).
 * Call after re-reading the session list from the store or writing a
 * session's Folder value; the cache also expires by itself after 2 s. */
void kitty_session_folder_cache_clear(void);

/* [ConfigBox] confirmdelete: does deleting a session from the config box's
 * list require a confirmation first? 1 unless kitty.ini holds no
 * (kitty_config_session.c). */
int kitty_cfg_confirm_delete(void);

/* Marker prefix of a password deliberately supplied in the CLEAR by an external
 * provisioning script, e.g. Password\PLAIN:hunter2\ in a rolled-out .ktx. It is
 * an input format only: KiTTY recognises it on import and never writes it, and
 * the value is re-protected by the destination backend on the next save. It
 * exists because an unmarked value is not distinguishable from an old-KiTTY
 * encrypted one with certainty (see kitty_secret_decode_imported). */
#define KITTY_SECRET_PLAIN_MARK "PLAIN:"

/* portable-store key=value list node (definition private to kitty_storage.c) */
struct ksf_item;

/* ---- runtime registry root + derived key names ---- */
int kitty_root_is_putty(void);
int kitty_get_show_foreign_sessions(void);  /* fallback hives visible? */
/* deleting this session also deletes its copy in the old KiTTY or PuTTY hive */
bool kitty_delete_reaches_old_copy(const char *sessionname);
void kitty_set_show_foreign_sessions(int on);

/*
 * The one-time notice that "auto" has answered the old-sessions question.
 * Two places show it and neither waits for the other: the box at startup and
 * the line under the saved-session list. Each clears its OWN bit once it has
 * been seen, so whichever comes first does not rob the other.
 */
#define KITTY_FOREIGN_NOTICE_STARTUP 1
#define KITTY_FOREIGN_NOTICE_LIST    2
int kitty_foreign_notice_pending(int bits);
void kitty_foreign_notice_clear(int bits);
/* The one-time Arrange offer of the store in use (hknet/KiTTY#55). */
int kitty_arrange_offer_pending(void);
void kitty_arrange_offer_made(void);
const char *kitty_registry_base(void);   /* base hive, no suffix */
const char *kitty_reg_sessions(void);    /* <base>\Sessions */
const char *kitty_reg_jumplist(void);    /* <base>\Jumplist */
const char *kitty_reg_hostcas(void);     /* <base>\SshHostCAs */
const char *kitty_reg_hostkeys(void);    /* <base>\SshHostKeys */

/* ---- host keys: more than one key of a type (windows/storage.c) ----
 * Up to KITTY_HOSTKEY_SLOTS keys of one type are stored per host and port
 * ([KiTTY] hostkeyspertype, the host key update). Key 1 is the value of old,
 * "<type>@<port>:<host>" - the only one older KiTTY and PuTTY read. Key n
 * from 2 on is "<type>#n@<port>:<host>". Each key has its two stamps beside
 * it (":first", ":when"). The keys of a type are numbered without gaps:
 * deleting one moves the keys after it up one number, stamps included.
 * check_stored_host_key matches any of them. store_host_key writes key 1 and
 * deletes the others (accepting a changed key replaces every stored key of
 * its type). The writers do nothing under readonly=yes. */
#define KITTY_HOSTKEY_SLOTS 32
/* The store name of key n (put_fmt into sb). */
void kitty_hostkey_slot_name(strbuf *sb, const char *host, int port,
                             const char *keytype, int n);
/* Key n's text (suffix "") or one of its stamps (":first", ":when"). NULL
 * when absent. Caller frees. */
char *kitty_hostkey_slot_read(const char *host, int port, const char *keytype,
                              int n, const char *suffix);
/* How many keys of the type are stored (0 = none). */
int kitty_hostkey_slot_count(const char *host, int port, const char *keytype);
/* Write key n with its stamps: ":first" only when the key is new there,
 * ":when" always. */
void kitty_hostkey_slot_write(const char *host, int port, const char *keytype,
                              int n, const char *key);
/* One host-key entry by its store name (a key or its ":first" / ":when"
 * stamp) into the store in use: registry value or folder-store file. false:
 * not written (readonly=yes, the key or file not writable). */
bool kitty_hostkey_value_put(const char *name, const char *value);
/* Delete key n and its stamps. The keys after it move up one number. true
 * when key n was there and is gone. */
bool kitty_hostkey_slot_delete(const char *host, int port, const char *keytype,
                               int n);
/* Delete every key of the type and their stamps. true when one was there. */
bool kitty_hostkey_type_delete(const char *host, int port, const char *keytype);

/* ---- the read watch (session importer) ----
 * While a callback is set, every setting name read from a session is passed to
 * it. Set it around one load and clear it again; it is not re-entrant and is
 * meant for a single-threaded import, not for general instrumentation. */
void kitty_set_read_watch(void (*cb)(const char *key));
void kitty_read_watch_note(const char *key);   /* called by the read path */

/* Open a session from ONE hive, ignoring the precedence chain (windows/storage.c).
 * hive is KSEC_HIVE_OLDKITTY / KSEC_HIVE_PUTTY as kitty_migrate.h re-exports them. */
settings_r *kitty_open_settings_r_hive(const char *sessionname, int hive);
/* 1 when a read handle came from the store this KiTTY writes (own hive or a
 * portable file), 0 when it came from a read-only fallback hive. */
int kitty_settings_r_is_own(settings_r *handle);
/* A read handle over ONE session file at any path - a folder-store import's
 * way in. Both on-disk formats, legacy password conversion included, via
 * ksf_load. NULL if the file cannot be read or parsed. */
settings_r *kitty_open_settings_r_file(const char *path);
/* The same over an already-parsed (and possibly rewritten) list; the list is
 * owned by the handle from then on. */
settings_r *kitty_open_settings_r_items(struct ksf_item *items);
/* The items of a .ktx file, decrypted when it is encrypted; NULL when it
 * cannot be read (kitty_settings_load.c). */
struct ksf_item *ktx_load_items(const char *filename);
/* 1 when the last ktx_load_items failed on the temporary copy of an
 * encrypted file */
int ktx_load_temp_failed(void);
/* The .ktx reader and writer (kitty_settings_load.c, kitty_settings_forced.c):
 * passwords as stored on read, left out on write, nothing to the store. */
void kitty_settings_r_raw_secrets(settings_r *handle);
/* hknet/KiTTY#61: kitty.ini inheritdefaultsettings - a setting a session
 * leaves out comes from Default Settings (windows/storage.c). */
void kitty_set_inherit_default_settings(int on);
int kitty_inherit_default_settings(void);
void kitty_settings_r_inherit(settings_r *handle, const char *sessionname);
/* kitty.ini saveonlynondefaultsettings: with inheritdefaultsettings on, a
 * session save writes only what differs from Default Settings (defsession:
 * the session read as the defaults - Default Settings), and "Comment out
 * defaults" (windows/storage.c). Returns the sessions changed. */
void kitty_set_save_only_nondefault(int on);
int kitty_save_only_nondefault(void);
void kitty_settings_w_nondefault(settings_w *handle, const char *defsession);
void kitty_settings_w_save_rules(settings_w *handle, const char *section);
/* windows/storage.c: the save writes the session's settings as a whole
 * (save_settings): its close stores the protected settings protected */
void kitty_settings_w_whole(settings_w *handle);
int kitty_store_comment_out_defaults(const char *defsession, int *nfailed);
/* The sessions kitty_store_comment_out_defaults would change, nothing written. */
int kitty_store_count_defaults(const char *defsession);
/* Session Lockdown: the session's own switch, and writing it alone. */
int kitty_session_locked(const char *sessionname);
int kitty_session_set_lockdown(const char *sessionname, int on);
/* One value written into a stored session, the rest as stored (the
 * "always" answers); sval NULL = ival as a number. 1 written. */
int kitty_session_write_value(const char *sessionname, const char *key,
                              const char *sval, int ival);
char *kitty_session_locked_msg(const char *sessionname);   /* NULL = not locked */
settings_w *kitty_open_settings_w_items(void);
struct ksf_item *kitty_settings_w_take_items(settings_w *handle);
/* Walk a parsed file's keys, in file order (the import checks which keys the
 * loader never read). */
void ksf_list_foreach(struct ksf_item *h,
                      void (*fn)(const char *key, const char *val, void *ctx),
                      void *ctx);

/*
 * Settings that were renamed or replaced. `was` is dropped from a session the
 * next time it is saved; `now` gives what took its place. When `migrates` is
 * true the value still means the same thing, so reading `now` falls back to
 * `was` and an old session keeps its setting. When it is false the value is
 * deliberately not carried over, and the session importer reports it.
 */
struct kitty_retired_key {
    const char *was;
    const char *now;
    bool migrates;
    const char *why;      /* for a non-migrating key: the one-line reason (may be NULL) */
};
const struct kitty_retired_key *kitty_retired_key_table(size_t *n);

/*
 * Fold a session's legacy "Notes" value into its Comment and switch the
 * Comment panel's "Notify the user at login" on. `note` may be NULL or empty,
 * in which case nothing happens. Idempotent: a Comment that already contains
 * the note is left as it is. Nothing is written to the store - the old value
 * is dropped by the retired-key rule the next time the session is saved.
 */
void kitty_merge_legacy_note(Conf *conf, const char *note);

/* ---- portable file backend (fork-native flat .ini/dir format) ---- */
int store_is_file(void);                 /* portable mode active? */
const char *kitty_session_dir(void);     /* per-session files directory */
int kitty_storage_mode(void);            /* raw g_store_mode (diagnostics) */
char *ksf_munge(const char *in);                  /* snewn'd */
char *ksf_unmunge(const char *in);                /* snewn'd */
char *ksf_list_get(struct ksf_item *h, const char *key);  /* borrowed/NULL */
void ksf_list_set(struct ksf_item **h, const char *key, const char *val);
void ksf_list_del(struct ksf_item **h, const char *key);  /* retire a renamed key */
/* Save only non-default settings: a save against Default Settings' value
 * (def), and "Comment out defaults" over one list (kitty_storage.c). */
void ksf_list_set_nondefault(struct ksf_item **h, const char *key,
                             const char *val, const char *def);
int ksf_list_comment_defaults(struct ksf_item *h, struct ksf_item *defs,
                              int (*skip)(const char *key));
void ksf_list_free(struct ksf_item *h);
void kitty_set_config_dir(const char *dir);
char *portable_proxies_dir(void);   /* <configdir>\Proxies, snewn'd or NULL */
char *portable_config_subdir(const char *subdir);  /* <configdir>\subdir: Proxies, Launcher */
char *ksf_session_path(const char *sessionname);  /* snewn'd or NULL */
/* Session names as folder paths and the session file suffix (hknet/KiTTY#55,
 * #56); see kitty_storage.c. The suffix is set once at startup from kitty.ini
 * [KiTTY] sessionsuffix (folder store only). */
void kitty_set_session_suffix(const char *suffix);
const char *kitty_session_suffix(void);
char *ksf_session_target_path(const char *sessionname);  /* where a save writes */
char *ksf_session_legacy_path(const char *sessionname);  /* older file, or NULL */
char *ksf_session_find(const char *sessionname);  /* file read from, or NULL */
/* A file of another escape (old KiTTY's %20, a hand-written '%', ...) that the
 * list shows under this name, or NULL; read and saved in place (#59). Looked
 * up in the table the last full walk kept, walking again only when it may be
 * stale. */
char *ksf_session_inplace_path(const char *sessionname);
/* The session files no name reaches because another file decodes to the same
 * name (ksp_reach_cmp): the list's red rows, `twin` set. ksp_bad_free. */
struct ksp_bad_file *ksf_enum_twins(int *count);
/* The other files of one session name: paths below the session folder as on
 * disk (*count of them, snewn'd, free each and the array), and in *reached
 * the file the name opens (NULL when there are none). NULL, 0 without any.
 * Lists only the folders on the name's path, never the whole store. */
char **ksf_session_others(const char *sessionname, char **reached, int *count);
void ksf_make_parent_dirs(const char *path);
void ksf_prune_empty_dirs(const char *path);
/* What stands where a session's file or a folder would go (a directory where
 * a session file goes, a file where a folder goes), relative to the session
 * directory, or NULL. snewn'd. */
char *ksf_path_blocker(const char *sessionname);
char *ksf_folder_blocker(const char *folder);
char **ksf_enum_sessions(int *count);           /* identities; caller frees */
/* Only the sessions whose own name (last path component) is `leaf`: the
 * bare-name lookup, without opening the rest of the store. */
char **ksf_enum_sessions_leaf(const char *leaf, int *count);
/* Rename every session file from one suffix to another (see kitty_storage.c);
 * dry_run counts only. Clashes, one relative file name per line. */
int kitty_session_suffix_rename(const char *oldsuf, const char *newsuf,
                                int dry_run, strbuf *clashes);
/* The folder store's host-key folder ("" = SshHostKeys beside Sessions) and
 * the ending on host-key file names; kitty.ini [KiTTY] sshhostkeys and
 * keysuffix, set at startup. portable_*_path("SshHostKeys", ...) honour both. */
void kitty_set_hostkey_dir(const char *dir);
const char *kitty_hostkey_dir(void);
void kitty_set_hostkey_suffix(const char *suffix);
const char *kitty_hostkey_suffix(void);
struct ksf_item *ksf_load(const char *path);      /* parsed list (may be NULL) */
bool ksf_save(const char *path, struct ksf_item *h);   /* true = all written */
int ksf_list_rewrite_decoded(struct ksf_item *h, const char *key);
/* The same; a changed or new line as "key\value\" (the named-proxy files) */
bool ksf_save_classic(const char *path, struct ksf_item *h);
char *portable_root_dir(void);                    /* snewn'd or NULL */
/* -cleanup in a folder store: its saved items deleted. Kept: kitty.ini, the
 * program files, Backups. The registry is not written. */
void kitty_folder_store_cleanup(void);
char *portable_subdir_path(const char *subdir);   /* snewn'd */
char *portable_item_path(const char *subdir, const char *name);
int portable_write_text_file(const char *subdir, const char *name,
                             const char *value);
char *portable_read_text_file(const char *subdir, const char *name);

/* ---- the password diagnostic log (test builds only: kitty_pwdebug.log
 * beside the exe while KITTY_TEST_PWDEBUG is set; lengths, modes and the kind
 * of a stored value, never password characters or a checksum) ---- */
void kitty_pwdebug(const char *fmt, ...);

/* ---- "the configuration store changed" flag ----
 * Set by every path that writes the store (session save/delete, host keys,
 * folders, proxies); consumed by the routine .sav backup so that merely OPENING
 * a session does not write one. Lives here because windows/storage.c is
 * compiled into every variant and already includes this header. */
void kitty_store_mark_dirty(void);
int  kitty_store_take_dirty(void);   /* 1 if dirty; clears the flag */
long kitty_store_generation(void);   /* grows with every write; never reset */

/* ---- exported from kitty/kitty_showforeign_ini.c ---- */
int kitty_showforeign_ini_read(char *value, size_t size);
int kitty_showforeign_may_persist(void);

/* ---- exported from kitty/kitty_storage.c ---- */
/* a remembered string (portable state file or the hive in use); "" removes */
void kitty_state_set_string(const char *key, const char *value);
void kitty_state_set_dword(const char *key, DWORD value);
/* In full (sfree it; NULL = not set). */
char *kitty_state_get_dup(const char *key);
char *kitty_get_last_folder_dup(void);
char *kitty_get_last_session_dup(void);
int kitty_has_foreign_sessions(void);
int kitty_portable_load_state_dword(const char *key, DWORD *value);
int kitty_portable_load_state_string(const char *key, char *buf, int buflen);
int kitty_portable_store_state_dword(const char *key, DWORD value);
int kitty_portable_store_state_string(const char *key, const char *value);
char *kitty_read_session_comment(const char *sessionname);
char *kitty_read_session_folder(const char *sessionname);
char *kitty_read_session_folder_cached(const char *sessionname);
int kitty_session_origin(const char *sessionname);
void kitty_set_last_folder(const char *folder);
void kitty_set_last_session(const char *sessionname);
void kitty_set_registry_root(int use_putty);
void kitty_set_registry_base(const char *base);   /* any hive; tests */
void kitty_set_session_dir(const char *dir);
void kitty_set_storage_mode(int mode);
/* windows/storage.c: where a session save to the folder store that failed
 * after its retries is reported (msg: KT_SESSION_SAVE_FAILED_FMT, filled in);
 * the Event Log record is written there whatever is set. NULL = no report. */
void kitty_set_session_save_failed_report(void (*fn)(const char *msg));
/* windows/storage.c: the login script's classic form (scrambled with the
 * built-in key) decoded for a save that protects it; snewn'd blob of *len
 * bytes, NULL = not decoded. NULL = none: such a script stays as stored. */
void kitty_set_script_classic_decoder(
    unsigned char *(*fn)(const char *stored, int *len));
int kitty_storage_is_portable(void);

#endif /* KITTY_STORAGE_H */
