/*
 * storage.c: Windows-specific implementation of the interface
 * defined in storage.h.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <limits.h>
#include <assert.h>
#include "putty.h"
#include "storage.h"
#include "../kitty/kitty_defs.h"   /* KITTY_DEFAULT_SESSION (dependency-free) */
#include "../kitty/kitty_storage.h"  /* the KiTTY half of this file (registry root, portable store, at-rest crypto) */
#include "../kitty/kitty_secretstore.h"
#include "../kitty/kitty_text.h"     /* KT_SESSION_LOCKED_FMT */
#include "../kitty/kitty_pwmem.h"    /* passwords wrapped in memory: unwrap before protecting at rest */
#include "../kitty/kitty_text.h"     /* KT_SP_SAVE_CLASH: the folder store's save clash */
#include "../kitty/kitty_inifile.h"  /* kitty_store_readonly: readonly=yes */
#include "../kitty/kitty_winerr.h"   /* kitty_win_reason: a failed session save */
#include "../kitty/kitty_winevent.h" /* kitty_wev_suite: its Event Log record */
#include "../kitty/kitty_b64.h"      /* ksec_b64_encode: the login script's protected form */
#include "../kitty/kitty_atomicfile.h"  /* kitty_write_file_whole: the Jumplist */
#include "../kitty/kitty_store_acl.h"   /* owner-only rights for what the store creates */
#include "../kitty/kitty_rsa_oldkey.h"   /* a malformed old RSA host key value */

#include <shlobj.h>
#ifndef CSIDL_APPDATA
#define CSIDL_APPDATA 0x001a
#endif
#ifndef CSIDL_LOCAL_APPDATA
#define CSIDL_LOCAL_APPDATA 0x001c
#endif

/*
 * KiTTY: the runtime registry root and the portable file backend live in
 * kitty/kitty_storage.c, the at-rest credential crypto in
 * kitty/kitty_secretstore.c (both split out of this file to shrink its
 * divergence from upstream). The macros below
 * repoint upstream's registry-path identifiers at that file's runtime
 * accessors, so the function bodies in this file stay textually unchanged.
 */
#define reg_base_buf     (kitty_registry_base())
#define puttystr         (kitty_reg_sessions())
#define host_ca_key      (kitty_reg_hostcas())
#define reg_hostkeys_buf (kitty_reg_hostkeys())
#define reg_jumplist_key (kitty_reg_jumplist())
#define g_sess_dir       (kitty_session_dir())
static const char *const reg_jumplist_value = "Recent sessions";


static bool tried_shgetfolderpath = false;
static HMODULE shell32_module = NULL;
DECL_WINDOWS_FUNCTION(static, HRESULT, SHGetFolderPathA,
                      (HWND, int, HANDLE, DWORD, LPSTR));


struct settings_w {
    HKEY sesskey;
    int is_file;
    char *fpath;
    struct ksf_item *items;
    int secret_done;  /* KiTTY: bit per secret slot this save wrote itself */
    int whole;        /* KiTTY: a settings save of the session as a whole */
    char *legacy;     /* KiTTY: older file of this session, removed once saved */
    int raw_secrets;  /* KiTTY: .ktx export - passwords are the caller's (no protection here) */
    /* KiTTY: save only non-default settings - Default Settings' stored
     * values (defs: folder store, defkey: registry) */
    int nd;
    struct ksf_item *defs;
    HKEY defkey;
    char *sessname;   /* KiTTY: registry - the session, for a refused save's report */
};

settings_w *open_settings_w(const char *sessionname, char **errmsg)
{
    *errmsg = NULL;

    /* KiTTY: readonly=yes - no session is written. NULL with no message:
     * an automatic save stays silent, a caller that shows a refusal checks
     * kitty_store_readonly() (kitty_inifile.h). */
    if (kitty_store_readonly())
        return NULL;

    if (!sessionname || !*sessionname)
        sessionname = KITTY_DEFAULT_SESSION;

    if (store_is_file()) {
        settings_w *handle = snew(settings_w);
        handle->raw_secrets = 0;
        handle->sesskey = NULL;
        handle->is_file = 1;
        handle->items = NULL;
        handle->secret_done = 0;
        handle->whole = 0;
        handle->nd = 0;
        handle->defs = NULL;
        handle->defkey = NULL;
        handle->sessname = NULL;
        /* KiTTY (hknet/KiTTY#55, #56): the session is written to its path
         * with the suffix; an older file of it (no suffix, or the flat
         * pre-path name) is carried over and removed once the save is done.
         * When BOTH exist they are two sessions sharing one name, and the
         * save is refused rather than overwrite one of them. */
        handle->fpath = ksf_session_target_path(sessionname);
        handle->legacy = ksf_session_legacy_path(sessionname);
        /* KiTTY (hknet/KiTTY#59): neither the file under today's name nor an
         * older layout, but one of another escape the list shows as this
         * session (old KiTTY's "Web%20Servers\srv%20(web).ktx"): saved IN
         * PLACE, under its own name. */
        if (!handle->legacy) {
            DWORD ta = GetFileAttributesA(handle->fpath);
            if (ta == INVALID_FILE_ATTRIBUTES) {
                char *inplace = ksf_session_inplace_path(sessionname);
                if (inplace) {
                    sfree(handle->fpath);
                    handle->fpath = inplace;
                    handle->items = ksf_load(handle->fpath);
                    handle->sessname = dupstr(sessionname);
                    return handle;
                }
            }
        }
        if (handle->legacy) {
            DWORD a = GetFileAttributesA(handle->fpath);
            if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY)) {
                const char *rel = handle->fpath + strlen(g_sess_dir);
                while (*rel == '\\')
                    rel++;
                *errmsg = dupprintf(KT_SP_SAVE_CLASH, rel);
                sfree(handle->fpath);
                sfree(handle->legacy);
                sfree(handle);
                return NULL;
            }
        }
        /* KiTTY: a folder where the file goes, or a session file where one of
         * its folders goes (no suffix: "Linux" the session and "Linux" the
         * folder are one name on disk). Refused with a reason - the write
         * would otherwise fail without a word. */
        {
            char *blk = ksf_path_blocker(sessionname);
            if (blk) {
                *errmsg = dupprintf(KT_SP_PATH_BLOCKED, blk);
                sfree(blk);
                sfree(handle->fpath);
                sfree(handle->legacy);
                sfree(handle);
                return NULL;
            }
        }
        /* Pre-load any existing file so a save overwrites/adds in place and never
         * drops keys it didn't rewrite (matches the registry open-then-overwrite
         * semantics; the full conf is normally rewritten on each save anyway). */
        handle->items = ksf_load(handle->legacy ? handle->legacy : handle->fpath);
        handle->sessname = dupstr(sessionname);
        return handle;
    }

    strbuf *sb = strbuf_new();
    escape_registry_key(sessionname, sb);

    HKEY sesskey = create_regkey(HKEY_CURRENT_USER, puttystr, sb->s);
    if (!sesskey) {
        *errmsg = dupprintf("Unable to create registry key\n"
                            "HKEY_CURRENT_USER\\%s\\%s", puttystr, sb->s);
        strbuf_free(sb);
        return NULL;
    }
    strbuf_free(sb);

    settings_w *handle = snew(settings_w);
    handle->raw_secrets = 0;
    handle->sesskey = sesskey;
    handle->is_file = 0;
    handle->fpath = NULL;
    handle->items = NULL;
    handle->secret_done = 0;
    handle->whole = 0;
    handle->legacy = NULL;
    handle->nd = 0;
    handle->defs = NULL;
    handle->defkey = NULL;
    handle->sessname = dupstr(sessionname);
    return handle;
}


/* Backend dispatch: store a string value either in the file-mode item list or
 * the registry. Sits below the credential-crypto hooks, so both backends get
 * the same at-rest encryption. */
static void ksf_or_reg_put(settings_w *handle, const char *key, const char *value)
{
    if (handle->is_file)
        ksf_list_set(&handle->items, key, value ? value : "");
    else
        put_reg_sz(handle->sesskey, key, value);
}

/* KiTTY: save only non-default settings. Folder and SessionLockdown belong
 * to the session, not to its settings; HostName and Protocol mark a file
 * as a session (ksp_file_is_session): written as always. So is the login
 * script, held in its stored form: a save stores it protected
 * (kitty_protect_stored_secrets), never as a default left out. */
static int kitty_nd_exempt(const char *key)
{
    return !strcmp(key, "Folder") || !strcmp(key, "SessionLockdown") ||
        !strcmp(key, "HostName") || !strcmp(key, "Protocol") ||
        !strcmp(key, "ScriptfileContent");
}

/* The write of key under handle->nd: 1 done here, 0 written as always. The
 * default is Default Settings' stored value; a key it lacks has none. The
 * folder store keeps every line (ksf_list_set_nondefault); the registry has
 * no comments: a value set back to the default is deleted, a default never
 * written. only_default: a value other than the default is left to the
 * caller. */
static int kitty_nd_put(settings_w *handle, const char *key, const char *value,
                        int is_int, int ival, int only_default)
{
    if (!handle->nd || kitty_nd_exempt(key))
        return 0;
    if (handle->is_file) {
        const char *def = ksf_list_get(handle->defs, key);
        if (!def || (only_default && strcmp(value, def)))
            return 0;
        ksf_list_set_nondefault(&handle->items, key, value, def);
        return 1;
    }
    if (is_int) {
        DWORD d, cur;
        if (!get_reg_dword(handle->defkey, key, &d))
            return 0;
        if (get_reg_dword(handle->sesskey, key, &cur) && (int)cur == ival)
            return 1;                   /* unchanged */
        if ((int)d != ival)
            return 0;
    } else {
        char *d = get_reg_sz(handle->defkey, key), *cur;
        int same, isdef;
        if (!d)
            return 0;
        cur = get_reg_sz(handle->sesskey, key);
        same = cur && !strcmp(cur, value);
        isdef = !strcmp(value, d);
        sfree(d);
        sfree(cur);
        if (same)
            return 1;
        if (!isdef)
            return 0;
    }
    RegDeleteValueA(handle->sesskey, key);
    return 1;
}

/* The session a refused protection is reported for: its file, relative to
 * the session folder, or its name in the registry. */
static const char *kitty_save_where(settings_w *handle)
{
    const char *rel = handle->fpath ? handle->fpath
                    : handle->sessname ? handle->sessname : "";
    size_t dl = strlen(g_sess_dir);
    if (dl && !_strnicmp(rel, g_sess_dir, dl))
        rel += dl;
    while (*rel == '\\')
        rel++;
    return rel;
}

void write_setting_s(settings_w *handle, const char *key, const char *value)
{
    if (!handle)
        return;
    int slot = kitty_secret_slot(key);
    if (slot >= 0 && handle->raw_secrets)
        return;                        /* the .ktx writer sets them itself */
    if (slot >= 0) {
        handle->secret_done |= 1 << slot;   /* close_settings_w leaves it */
        /* KiTTY: what the caller hands over is the wrapped in-memory form
         * (kitty_pwmem.c). Unwrap it here - this is the one place every writer
         * to the store passes through - so the at-rest protection below sees
         * the plaintext it expects. An unwrapped buffer exists only for the
         * length of this call. */
        char plain[KITTY_PW_MAX + 1];
        plain[0] = '\0';
        if (kitty_pw_is_wrapped(value)) {
            /* An unreadable blob unwraps to "", and the never-wipe guard
             * below then keeps whatever is already stored - the same answer
             * it gives for a value that failed to decrypt on load. */
            kitty_pw_unwrap_str(value, plain, sizeof(plain));
            value = plain;
        }
        /* Never-wipe: a blob that failed to decrypt this session leaves the
         * in-memory value ""; re-persist the original verbatim instead of
         * clobbering it. Otherwise encrypt the plaintext at rest. */
        const char *keep = (value && value[0]) ? NULL : ksec_orig_get(slot);
        if (keep) {
            ksf_or_reg_put(handle, key, keep);
        } else {
            /* Save only non-default settings: an empty password is the
             * default where Default Settings stores an empty one. */
            if (handle->nd && !(value && value[0]) &&
                kitty_nd_put(handle, key, "", 0, 0, 1)) {
                smemclr(plain, sizeof(plain));
                return;
            }
            /* The same password as the one stored, in the form this save
             * would write: the stored value stays as it is. Wrapping it again
             * draws a fresh salt, and the line would change on every save. */
            if (value && value[0]) {
                char *stored = handle->is_file
                    ? dupstr(ksf_list_get(handle->items, key))
                    : get_reg_sz(handle->sesskey, key);
                int keeps = ksec_stored_keeps(stored, value, handle->is_file);
                if (keeps)
                    ksf_or_reg_put(handle, key, stored);
                if (stored) { smemclr(stored, strlen(stored)); sfree(stored); }
                if (keeps) {
                    smemclr(plain, sizeof(plain));
                    return;
                }
            }
            int locked = 0;
            char *blob = handle->is_file
                ? ksec_protect_portable_kept(value ? value : "", &locked)
                : ksec_protect_registry_kept(value ? value : "", &locked);
            if (locked) {
                /* KiTTY: the wrap was refused - the master password is
                 * locked (cancelled, wrong, not set up) or DPAPI failed:
                 * what is stored stays - the pre-loaded line or registry
                 * value, or nothing for a key that had none - never DPAPI
                 * or the plaintext in its place, and the user learns it.
                 * A classic file's password keeps its line as read
                 * (ksf_convert_legacy_password), never the decoded one. */
                ksec_report_locked_save(KSEC_KEPT_SESSION,
                                        kitty_save_where(handle));
                smemclr(plain, sizeof(plain));
                return;
            }
            ksf_or_reg_put(handle, key, blob ? blob : "");
            if (blob) { smemclr(blob, strlen(blob)); free(blob); }
        }
        smemclr(plain, sizeof(plain));
        return;
    }
    if (!kitty_nd_put(handle, key, value ? value : "", 0, 0, 0))
        ksf_or_reg_put(handle, key, value);
}

void write_setting_i(settings_w *handle, const char *key, int value)
{
    char buf[32];
    if (!handle)
        return;
    sprintf(buf, "%d", value);
    if (kitty_nd_put(handle, key, buf, 1, value, 0))
        return;
    if (handle->is_file)
        ksf_list_set(&handle->items, key, buf);
    else
        put_reg_dword(handle->sesskey, key, value);
}

/* KiTTY: settings that have been RENAMED or replaced. The new name is written
 * by the ordinary save; the old one is removed there, so a session stops
 * carrying both. Where `now` names a setting AND the value still means the same
 * thing, the old name is READ as a fallback (kitty_setting_legacy_name below) -
 * that is what makes the removal safe: a session written by an older KiTTY, or
 * by classic KiTTY, keeps its value, and migrates the moment it is saved.
 *
 * A replacement whose value does NOT mean the same thing has `migrates` false:
 * the old key is still dropped on save, but nothing reads it, and the session
 * importer names it as a value it could not carry over.
 *
 * Retiring is deliberately NOT done while LOADING a session: a read path that
 * writes fails on read-only media or a locked-down hive, and would fire for
 * "Default Settings" and for plink/pscp merely loading a session in passing. */
const struct kitty_retired_key kitty_retired_keys[] = {
    /* A rename only: it pins a position, it saves none. An out-of-reach or
     * unset coordinate is already handled where the pin is applied
     * (kitty_apply_window_pos: a pin needs x >= 0 and y >= 0, and is clamped
     * onto the nearest monitor), so carrying the flag across cannot put a
     * window where its owner cannot get at it. */
    { "SaveWindowPos", "SetWindowPos", true },
    /* A REPLACEMENT, not a rename. The old BOOL meant "warn before syncing",
     * so its default of false meant "sync silently", and honouring it would
     * quietly switch remote clipboard writes on for every session imported
     * from classic KiTTY - see conf.h. */
    { "OSC52WarnBeforeClipboardSync", "OSC52Clipboard", false,
      "off there meant hosts could write to your clipboard without asking" },
    /* Whether KiTTY looks for a new release is a property of the installation,
     * not of a connection, so it is [KiTTY] checkupdate in kitty.ini now. There
     * is nothing sensible to migrate FROM: each session carried its own answer
     * and the first session opened won. */
    { "CheckUpdateStartup", "kitty.ini [KiTTY] checkupdate", false,
      "it belongs to the installation now, not to a session" },
    /* Classic KiTTY's name for the RuTTY script file; the value means the
     * same, so it is read under the old name and migrates on save. The .ktx
     * loader had this fallback by hand; the folder import showed the ordinary
     * loader lacked it. */
    { "ScriptFileName", "Scriptfile", true },
    /* Classic wrote this first in every session file as a "this is a session"
     * marker (value 1). It is not a setting; nothing reads it here, and an
     * empty `now` tells the importers not to report it either. */
    { "Present", "", false, "a marker classic KiTTY wrote into every session file, not a setting" },
    /* TuTTY's single switch for the window's caption buttons. Not ported as
     * such: the Window buttons group on Window > Behaviour has one option per
     * button instead, and the old value's meaning cannot be mapped onto them
     * one to one. */
    { "DisableBottomButtons", "Window buttons (Window > Behaviour)", false,
      "replaced by the four Window-buttons options, which it does not map onto" },
    /* Classic KiTTY's SECOND free-text field per session, written by the
     * send-text box's Shift+F2 / Shift+F3 and shown in a modal box when the
     * session opened. There is one note field now, the Comment, so the value
     * still means what it meant: it is read under the old name and dropped
     * here on the next save. The carry-over is richer than a rename - an
     * existing Comment keeps its text and the note is appended after a blank
     * line, and the Comment panel's "Notify the user at login" is switched on
     * so the note is still shown - so the merge itself lives in
     * kitty_merge_legacy_note() (kitty/kitty_storage.c); `migrates` here gets
     * the value across when a session has no Comment at all, and tells the
     * session importers that nothing was lost. */
    { "Notes", "Comment", true },
};

const struct kitty_retired_key *kitty_retired_key_table(size_t *n)
{
    *n = lenof(kitty_retired_keys);
    return kitty_retired_keys;
}

/* The name a setting used to have, if reading it under that name still means
 * what it means now; NULL otherwise. */
static const char *kitty_setting_legacy_name(const char *key)
{
    size_t i;
    for (i = 0; i < lenof(kitty_retired_keys); i++)
        if (kitty_retired_keys[i].migrates &&
            !strcmp(kitty_retired_keys[i].now, key))
            return kitty_retired_keys[i].was;
    return NULL;
}

static void kitty_retire_renamed_keys(settings_w *handle)
{
    size_t i;
    for (i = 0; i < lenof(kitty_retired_keys); i++) {
        if (handle->is_file)
            ksf_list_del(&handle->items, kitty_retired_keys[i].was);
        else if (handle->sesskey)
            RegDeleteValueA(handle->sesskey, kitty_retired_keys[i].was);
    }
}

/*
 * KiTTY: a settings save of a session as a whole (save_settings: the box's
 * Save, save on exit, /save, the imports - kitty_settings_w_whole) stores
 * its three at-rest-protected settings - Password, ProxyPassword and the
 * login script (ScriptfileContent) - in KiTTY++'s protected form, also
 * those it did not change: a session from classic KiTTY keeps no classic
 * form past its first such save (the password bcrypt-encoded, the proxy
 * password in clear, the login script scrambled with the built-in key),
 * with "save only non-default settings" on as well. A write of a few values
 * only (a folder move, the Session Lockdown switch, window positions, tags)
 * leaves them as stored: no master password is needed for it. A refused
 * protection (the master password locked, DPAPI failing) keeps the stored
 * value and is reported (ksec_report_locked_save).
 *
 * PortablePasswordProtection=legacy is clear text on purpose: there such a
 * save writes the classic obfuscated forms in clear instead - the Password
 * decoded on load as plain text, the login script as this mode stores a
 * script (PLAIN: and base64, its lines being NUL-separated). The
 * ProxyPassword is clear already.
 *
 * The login script's classic form needs the built-in key and the store's
 * cryptsalt, which kitty.exe holds: it hands over the decoder
 * (kitty_set_script_classic_decoder). Without one (the console tools) a
 * classic script stays as stored.
 */
static unsigned char *(*g_script_classic)(const char *stored, int *len) = NULL;
void kitty_set_script_classic_decoder(
    unsigned char *(*fn)(const char *stored, int *len))
{
    g_script_classic = fn;
}

/* The stored value of key in this save, as it would be written (sfree it);
 * NULL = none. */
static char *kitty_stored_dup(settings_w *handle, const char *key)
{
    if (handle->is_file) {
        const char *v = ksf_list_get(handle->items, key);
        return v ? dupstr(v) : NULL;
    }
    return handle->sesskey ? get_reg_sz(handle->sesskey, key) : NULL;
}

void kitty_settings_w_whole(settings_w *handle)
{
    if (handle)
        handle->whole = 1;
}

/* A login script in classic KiTTY's form (not a path), as base64 of its
 * NUL-separated lines (sfree it); NULL = not that form, or no decoder. */
static char *kitty_script_classic_b64(const char *stored)
{
    char *b64 = NULL;
    int n = 0;
    unsigned char *raw;
    if (!stored || !stored[0] || !ksec_stored_is_legacy(stored) ||
        !strncmp(stored, KITTY_SECRET_PLAIN_MARK,
                 strlen(KITTY_SECRET_PLAIN_MARK)) ||
        !g_script_classic ||
        GetFileAttributesA(stored) != INVALID_FILE_ATTRIBUTES)
        return NULL;
    raw = g_script_classic(stored, &n);
    if (raw && n > 0) {
        char *e = ksec_b64_encode(raw, n);
        if (e) {
            b64 = dupstr(e);
            smemclr(e, strlen(e));
            free(e);
        }
    }
    if (raw) { smemclr(raw, n > 0 ? (size_t)n : 0); sfree(raw); }
    return b64;
}

/* PortablePasswordProtection=legacy: the classic obfuscated forms in clear */
static void kitty_clear_stored_secrets(settings_w *handle)
{
    char *stored, *b64;
    ksf_list_rewrite_decoded(handle->items, "Password");
    stored = kitty_stored_dup(handle, "ScriptfileContent");
    b64 = kitty_script_classic_b64(stored);
    if (b64) {
        char *plain = dupcat(KITTY_SECRET_PLAIN_MARK, b64);
        ksf_or_reg_put(handle, "ScriptfileContent", plain);
        smemclr(plain, strlen(plain));
        sfree(plain);
        smemclr(b64, strlen(b64));
        sfree(b64);
    }
    if (stored) { smemclr(stored, strlen(stored)); sfree(stored); }
}

static void kitty_protect_stored_secrets(settings_w *handle)
{
    static const char *const keys[2] = { "Password", "ProxyPassword" };
    char *stored;
    int slot;
    if (handle->raw_secrets || !handle->whole)
        return;
    if (handle->is_file && kitty_portable_password_legacy()) {
        kitty_clear_stored_secrets(handle);
        return;
    }
    for (slot = 0; slot < 2; slot++) {
        char *pt = NULL, *blob;
        int locked = 0;
        if (handle->secret_done & (1 << slot))
            continue;
        stored = kitty_stored_dup(handle, keys[slot]);
        if (stored && stored[0] && ksec_stored_is_legacy(stored)) {
            /* the registry: classic KiTTY's form of a Password (a classic
             * file's is decoded on load, ksf_load) */
            if (!handle->is_file && slot == 0 && !kitty_root_is_putty())
                pt = ksec_legacy_decrypt(stored, handle->sesskey);
            if (!pt) {
                const char *v = kitty_secret_strip_plain(stored);
                size_t n = strlen(v) + 1;
                if ((pt = malloc(n)) != NULL)
                    memcpy(pt, v, n);
            }
            if (slot == 0)
                pt = ksec_to_utf8(pt);   /* as the read hands it on */
            blob = !pt ? NULL : handle->is_file
                ? ksec_protect_portable_kept(pt, &locked)
                : ksec_protect_registry_kept(pt, &locked);
            if (locked)
                ksec_report_locked_save(KSEC_KEPT_SESSION,
                                        kitty_save_where(handle));
            else if (blob && blob[0])
                ksf_or_reg_put(handle, keys[slot], blob);
            if (blob) { smemclr(blob, strlen(blob)); free(blob); }
            if (pt) { smemclr(pt, strlen(pt)); free(pt); }
        }
        if (stored) { smemclr(stored, strlen(stored)); sfree(stored); }
    }

    stored = kitty_stored_dup(handle, "ScriptfileContent");
    if (stored && stored[0]) {
        size_t pl = strlen(KITTY_SECRET_PLAIN_MARK);
        char *b64 = NULL;
        if (!strncmp(stored, KITTY_SECRET_PLAIN_MARK, pl))
            b64 = dupstr(stored + pl);           /* stored as it is, base64 */
        else
            b64 = kitty_script_classic_b64(stored);   /* the built-in key's */
        if (b64) {
            int locked = 0;
            char *wrapped = kitty_secret_wrap_current_backend_kept(b64, &locked);
            if (locked)
                ksec_report_locked_save(KSEC_KEPT_SCRIPT,
                                        handle->sessname ? handle->sessname : "");
            else if (wrapped && wrapped[0] && kitty_secret_is_marked(wrapped))
                ksf_or_reg_put(handle, "ScriptfileContent", wrapped);
            if (wrapped) { smemclr(wrapped, strlen(wrapped)); free(wrapped); }
            smemclr(b64, strlen(b64));
            sfree(b64);
        }
    }
    if (stored) { smemclr(stored, strlen(stored)); sfree(stored); }
}

/*
 * KiTTY: a session save to the folder store that fails is reported, never
 * lost without a word. A file another program holds - an editor, a virus
 * scanner, a sync client - refuses the write for a moment, so a sharing,
 * lock or mapped-file refusal is tried again every 100 ms for about a
 * second. A save that still fails, or fails for another reason, goes to the
 * front end's report (kitty.exe: a box, or the prompt of a scripted run -
 * kitty_set_session_save_failed_report; none in the console tools) and to
 * the Event Log (903, always written).
 */
static void (*g_save_failed_report)(const char *msg) = NULL;
void kitty_set_session_save_failed_report(void (*fn)(const char *msg))
{
    g_save_failed_report = fn;
}

#define KSF_SAVE_RETRY_MS   1000
#define KSF_SAVE_RETRY_STEP 100

/* A file another program holds: a sharing or lock violation, or - when the
 * whole-file replace (kitty_write_file_whole) moves onto a file held open
 * without delete sharing - access denied. A denial that lasts (a
 * write-protected folder) costs the one second of tries before the report. */
static bool ksf_save_transient(DWORD err)
{
    return err == ERROR_SHARING_VIOLATION || err == ERROR_LOCK_VIOLATION ||
        err == ERROR_USER_MAPPED_FILE || err == ERROR_ACCESS_DENIED;
}

static void kitty_session_save_failed(const char *sess, const char *path,
                                      DWORD err)
{
    char *why = dupstr(kitty_win_reason(err));
    /* a session file is replaced whole (kitty_write_file_whole) */
    char *msg = dupprintf(KT_SESSION_SAVE_FAILED_FMT, sess, path, why,
                          kitty_write_hint(err, 1));
    const char *vals[3];
    vals[0] = sess;
    vals[1] = path;
    vals[2] = why;
    kitty_wev_suite(KITTY_EV_SESSION_SAVE_FAILED, EVENTLOG_WARNING_TYPE,
                    "session path reason", vals, 3);
    if (g_save_failed_report)
        g_save_failed_report(msg);
    sfree(msg);
    sfree(why);
}

/* The session file written, retried and reported as above. true = written
 * whole. */
static bool kitty_session_file_save(settings_w *handle)
{
    DWORD start = GetTickCount(), err;
    for (;;) {
        if (ksf_save(handle->fpath, handle->items))
            return true;
        err = GetLastError();
        if (kitty_store_readonly())
            return false;               /* refused on purpose: no report */
        if (!ksf_save_transient(err) ||
            GetTickCount() - start >= KSF_SAVE_RETRY_MS)
            break;
        Sleep(KSF_SAVE_RETRY_STEP);
    }
    kitty_session_save_failed(handle->sessname ? handle->sessname : "",
                              handle->fpath, err);
    return false;
}

void close_settings_w(settings_w *handle)
{
    if (!handle)
        return;
    /* A session was written - the store differs from the last backup. */
    kitty_store_mark_dirty();
    kitty_protect_stored_secrets(handle);
    kitty_retire_renamed_keys(handle);
    if (handle->is_file) {
        if (handle->fpath) {
            bool saved;
            DWORD a;
            ksf_make_parent_dirs(handle->fpath);   /* KiTTY: the folder path */
            saved = kitty_session_file_save(handle);
            /* KiTTY: the session now lives at its path with the suffix; the
             * older file goes, and so does its folder if that left it empty -
             * but only once the new file is written whole and is a file. */
            a = GetFileAttributesA(handle->fpath);
            if (handle->legacy && saved && a != INVALID_FILE_ATTRIBUTES &&
                !(a & FILE_ATTRIBUTE_DIRECTORY)) {
                DeleteFileA(handle->legacy);
                ksf_prune_empty_dirs(handle->legacy);
            }
            sfree(handle->fpath);
        }
        sfree(handle->legacy);
        ksf_list_free(handle->items);
    } else {
        close_regkey(handle->sesskey);
    }
    sfree(handle->sessname);
    ksf_list_free(handle->defs);
    if (handle->defkey)
        close_regkey(handle->defkey);
    sfree(handle);
}

/* KSEC_HIVE_*: kitty_storage.h, so the importer names the same hives. */
struct settings_r {
    HKEY sesskey;
    int src_hive;
    int is_file;
    struct ksf_item *items;
    int raw_secrets;  /* KiTTY: .ktx read - passwords come back as stored */
    settings_r *defaults;  /* KiTTY (#61): Default Settings, for what this one leaves out */
};

/*
 * KiTTY (hknet/KiTTY#61): kitty.ini [KiTTY] inheritdefaultsettings=yes - a
 * session that leaves a setting out takes it from Default Settings (the
 * top-level one) instead of the built-in default. Every key, passwords and
 * commands included: a user who turns it on may keep a user name and a
 * password there on purpose, so that stub session files are enough; the
 * panel warns about exactly that when it is ticked. kitty.exe sets it from
 * kitty.ini at start and from the panel, klink/kscp/ksftp from the resolver.
 */
static int g_inherit_defaults = 0;
void kitty_set_inherit_default_settings(int on) { g_inherit_defaults = on ? 1 : 0; }
int kitty_inherit_default_settings(void) { return g_inherit_defaults; }

static settings_r *open_settings_r_own(const char *sessionname);

/* A session of the store, with Default Settings behind it when the switch is
 * on - not for Default Settings itself (asked for by name or as NULL). */
settings_r *open_settings_r(const char *sessionname)
{
    settings_r *h = open_settings_r_own(sessionname);
    if (sessionname && *sessionname)    /* NULL / "" is Default Settings itself */
        kitty_settings_r_inherit(h, sessionname);
    return h;
}

/* hknet/KiTTY#61, Session Lockdown: the session's OWN SessionLockdown - never
 * inherited from Default Settings, or one lock there would lock every stub -
 * and Default Settings itself is never locked (every new session is made
 * from it). */
int kitty_session_locked(const char *sessionname)
{
    settings_r *h;
    int on;
    if (!sessionname || !*sessionname || !strcmp(sessionname, KITTY_DEFAULT_SESSION))
        return 0;
    h = open_settings_r_own(sessionname);
    if (!h)
        return 0;
    on = read_setting_i(h, "SessionLockdown", 0) != 0;
    close_settings_r(h);
    return on;
}

/* The switch alone into the stored session: unlocking must not need a Save,
 * which the lock refuses. 1 written. */
int kitty_session_set_lockdown(const char *sessionname, int on)
{
    char *errmsg = NULL;
    settings_w *w;
    if (!sessionname || !*sessionname || !strcmp(sessionname, KITTY_DEFAULT_SESSION))
        return 0;
    w = open_settings_w(sessionname, &errmsg);
    if (!w) {
        sfree(errmsg);
        return 0;
    }
    write_setting_i(w, "SessionLockdown", on ? 1 : 0);
    close_settings_w(w);
    return 1;
}

/* One value of a stored session written, the rest left as stored: the
 * "always" answers of a running window (OSC 52 "Always deny for this host",
 * far2l "Always allow") are writes of one value, never a settings save of
 * the session as a whole - its protected settings stay as stored and need
 * no master password. A locked session (Session Lockdown) is refused, as
 * save_settings refuses it; so is Default Settings. sval NULL: ival is
 * written as a number. 1 written. */
int kitty_session_write_value(const char *sessionname, const char *key,
                              const char *sval, int ival)
{
    char *errmsg = NULL;
    settings_w *w;
    if (!sessionname || !*sessionname || !key ||
        !strcmp(sessionname, KITTY_DEFAULT_SESSION) ||
        kitty_session_locked(sessionname))
        return 0;
    w = open_settings_w(sessionname, &errmsg);
    if (!w) {
        sfree(errmsg);
        return 0;
    }
    if (sval)
        write_setting_s(w, key, sval);
    else
        write_setting_i(w, key, ival);
    close_settings_w(w);
    return 1;
}

/* save_settings' refusal for a locked session, NULL when it is not locked.
 * snewn'd. */
char *kitty_session_locked_msg(const char *sessionname)
{
    return kitty_session_locked(sessionname)
        ? dupprintf(KT_SESSION_LOCKED_FMT, sessionname) : NULL;
}

/* Default Settings behind a handle when the switch is on: a stored session's
 * (sessionname, never Default Settings itself), or one made elsewhere - a
 * .ktx file's (sessionname NULL). */
void kitty_settings_r_inherit(settings_r *handle, const char *sessionname)
{
    if (!handle || !g_inherit_defaults || handle->defaults)
        return;
    if (sessionname && !strcmp(sessionname, KITTY_DEFAULT_SESSION))
        return;
    handle->defaults = open_settings_r_own(KITTY_DEFAULT_SESSION);
}

/*
 * KiTTY: kitty.ini [KiTTY] saveonlynondefaultsettings=yes - with Inherit
 * Default Settings on, a session save writes only what differs from Default
 * Settings (kitty_nd_put); Default Settings itself, and the .ktx writer, are
 * always written whole. Without Inherit a key left out reads as the built-in
 * default, so the switch is in force only with it.
 */
static int g_save_nondefault = 0;
void kitty_set_save_only_nondefault(int on) { g_save_nondefault = on ? 1 : 0; }
int kitty_save_only_nondefault(void) { return g_save_nondefault; }

/* The rule on a write handle, defsession's stored values as the defaults.
 * No such session: nothing to compare with, written whole. */
void kitty_settings_w_nondefault(settings_w *handle, const char *defsession)
{
    if (!handle || handle->nd || handle->raw_secrets || !defsession)
        return;
    if (handle->is_file) {
        char *p = ksf_session_find(defsession);
        handle->defs = p ? ksf_load(p) : NULL;
        sfree(p);
        handle->nd = handle->defs != NULL;
    } else if (handle->sesskey) {
        strbuf *sb = strbuf_new();
        escape_registry_key(defsession, sb);
        handle->defkey = open_regkey_ro(HKEY_CURRENT_USER, puttystr, sb->s);
        strbuf_free(sb);
        handle->nd = handle->defkey != NULL;
    }
}

/* save_settings: the rule when both switches are on, never for Default
 * Settings. */
void kitty_settings_w_save_rules(settings_w *handle, const char *section)
{
    if (!g_save_nondefault || !g_inherit_defaults || !section || !*section ||
        !strcmp(section, KITTY_DEFAULT_SESSION))
        return;
    kitty_settings_w_nondefault(handle, KITTY_DEFAULT_SESSION);
}

/* "Comment out defaults" leaves the passwords too: stored protected, they
 * cannot be compared. */
static int kitty_cod_skip(const char *key)
{
    return kitty_nd_exempt(key) || kitty_secret_slot(key) >= 0;
}

static BYTE *kitty_reg_value_get(HKEY k, const char *name, DWORD *type,
                                 DWORD *size)
{
    BYTE *d;
    if (RegQueryValueExA(k, name, NULL, type, NULL, size) != ERROR_SUCCESS)
        return NULL;
    d = snewn(*size + 1, BYTE);
    if (RegQueryValueExA(k, name, NULL, type, d, size) != ERROR_SUCCESS) {
        sfree(d);
        return NULL;
    }
    return d;
}

/* One registry session: each value equal to defkey's (type and data) is
 * deleted, or with dry only counted. The values deleted (counted), or -1
 * when one could not be deleted. */
static int kitty_reg_defaults_pass(HKEY k, HKEY defkey, bool dry)
{
    char name[16384];
    char **names = NULL;
    size_t n = 0, alloc = 0, i;
    int done = 0, bad = 0;
    DWORD idx;
    if (kitty_store_readonly())
        return 0;                       /* readonly=yes: nothing deleted */
    for (idx = 0; ; idx++) {
        DWORD nl = sizeof(name), t1, t2, s1, s2;
        BYTE *a, *b;
        if (RegEnumValueA(k, idx, name, &nl, NULL, NULL, NULL, NULL) != ERROR_SUCCESS)
            break;
        if (!name[0] || kitty_cod_skip(name))
            continue;
        a = kitty_reg_value_get(k, name, &t1, &s1);
        b = a ? kitty_reg_value_get(defkey, name, &t2, &s2) : NULL;
        if (b && t1 == t2 && s1 == s2 && !memcmp(a, b, s1)) {
            sgrowarray(names, alloc, n);
            names[n++] = dupstr(name);
        }
        sfree(a);
        sfree(b);
    }
    for (i = 0; i < n; i++) {
        if (dry || RegDeleteValueA(k, names[i]) == ERROR_SUCCESS)
            done++;
        else
            bad = 1;
        sfree(names[i]);
    }
    sfree(names);
    return bad ? -1 : done;
}

int kitty_reg_delete_defaults(HKEY k, HKEY defkey)
{
    return kitty_reg_defaults_pass(k, defkey, false);
}

/* Every session of the store but defsession, once: a folder-store line
 * equal to Default Settings becomes "# <line>", a registry value equal to it
 * is deleted. A locked session is left (Session Lockdown). Returns the
 * sessions changed, *nfailed those that could not be written. With dry
 * nothing is written: the sessions that would change are counted. */
static int kitty_store_defaults_pass(const char *defsession, int *nfailed,
                                     bool dry)
{
    int changed = 0, failed = 0;
    if (kitty_store_readonly()) {       /* readonly=yes: no session changed */
        if (nfailed)
            *nfailed = 0;
        return 0;
    }
    if (!defsession || !*defsession)
        defsession = KITTY_DEFAULT_SESSION;
    if (store_is_file()) {
        char *dp = ksf_session_find(defsession);
        struct ksf_item *defs = dp ? ksf_load(dp) : NULL;
        sfree(dp);
        if (defs) {
            settings_e *e = enum_settings_start();
            strbuf *sb = strbuf_new();
            while (enum_settings_next(e, sb)) {
                char *path = NULL;
                struct ksf_item *items = NULL;
                if (strcmp(sb->s, defsession) && !kitty_session_locked(sb->s) &&
                    (path = ksf_session_find(sb->s)) != NULL &&
                    (items = ksf_load(path)) != NULL &&
                    ksf_list_comment_defaults(items, defs, kitty_cod_skip) > 0) {
                    if (dry || ksf_save(path, items))
                        changed++;
                    else
                        failed++;
                }
                ksf_list_free(items);
                sfree(path);
                strbuf_clear(sb);
            }
            strbuf_free(sb);
            enum_settings_finish(e);
            ksf_list_free(defs);
        }
    } else {
        HKEY root = open_regkey_ro(HKEY_CURRENT_USER, puttystr);
        strbuf *esc = strbuf_new();
        HKEY defkey;
        escape_registry_key(defsession, esc);
        defkey = root ? open_regkey_ro(root, esc->s) : NULL;
        if (defkey) {
            char *name;
            int idx;
            for (idx = 0; (name = enum_regkey(root, idx)) != NULL; idx++) {
                strbuf *un = strbuf_new();
                HKEY k;
                unescape_registry_key(name, un);
                if (strcmp(un->s, defsession) && !kitty_session_locked(un->s) &&
                    (k = dry ? open_regkey_ro(root, name) :
                               open_regkey_rw(root, name)) != NULL) {
                    int r = kitty_reg_defaults_pass(k, defkey, dry);
                    if (r > 0)
                        changed++;
                    else if (r < 0)
                        failed++;
                    close_regkey(k);
                }
                strbuf_free(un);
                sfree(name);
            }
            close_regkey(defkey);
        }
        strbuf_free(esc);
        if (root)
            close_regkey(root);
    }
    if (changed && !dry)
        kitty_store_mark_dirty();
    if (nfailed)
        *nfailed = failed;
    return changed;
}

int kitty_store_comment_out_defaults(const char *defsession, int *nfailed)
{
    return kitty_store_defaults_pass(defsession, nfailed, false);
}

int kitty_store_count_defaults(const char *defsession)
{
    return kitty_store_defaults_pass(defsession, NULL, true);
}

static settings_r *open_settings_r_own(const char *sessionname)
{
    if (!sessionname || !*sessionname)
        sessionname = KITTY_DEFAULT_SESSION;

    if (store_is_file()) {
        char *path = ksf_session_find(sessionname);   /* KiTTY: path, suffix, legacy */
        if (!path) return NULL;
        settings_r *handle = snew(settings_r);
        handle->raw_secrets = 0;
        handle->defaults = NULL;
        handle->sesskey = NULL;
        handle->src_hive = KSEC_HIVE_PRIMARY;
        handle->is_file = 1;
        handle->items = ksf_load(path);
        sfree(path);
        return handle;
    }

    strbuf *sb = strbuf_new();
    escape_registry_key(sessionname, sb);
    int src = KSEC_HIVE_PRIMARY;
    HKEY sesskey = open_regkey_ro(HKEY_CURRENT_USER, puttystr, sb->s);
    if (!sesskey && !kitty_root_is_putty() && kitty_get_show_foreign_sessions()) {
        /* KiTTY: fall back to the old KiTTY hive, then stock PuTTY's, so older and
         * PuTTY sessions stay loadable (precedence: our base > old KiTTY > PuTTY).
         *
         * ONLY while the old stores are shown: a name the saved-session list
         * hides is not found by -load, @name, the launcher or the console tools
         * either, so one switch has one meaning. The importer opens a hive by
         * name through kitty_open_settings_r_hive() and is not affected. */
        sesskey = open_regkey_ro(HKEY_CURRENT_USER, OLD_KITTY_HIVE_SESSIONS, sb->s);
        if (sesskey) {
            src = KSEC_HIVE_OLDKITTY;
        } else {
            sesskey = open_regkey_ro(HKEY_CURRENT_USER, PUTTY_HIVE_SESSIONS, sb->s);
            if (sesskey) src = KSEC_HIVE_PUTTY;
        }
    }
    strbuf_free(sb);

    if (!sesskey)
        return NULL;

    settings_r *handle = snew(settings_r);
    handle->raw_secrets = 0;
    handle->defaults = NULL;
    handle->sesskey = sesskey;
    handle->src_hive = src;
    handle->is_file = 0;
    handle->items = NULL;
    return handle;
}


/*
 * KiTTY: open a session from ONE named hive, bypassing the precedence chain.
 *
 * open_settings_r() answers "which session does this name mean", and for the
 * session importer that is the wrong question twice over: a foreign session
 * shadowed by a same-named session of our own is exactly the case the importer
 * has to handle, and the src_hive it records is what makes an old-KiTTY
 * password decrypt on the way in.
 */
settings_r *kitty_open_settings_r_hive(const char *sessionname, int hive)
{
    const char *path;
    if (!sessionname || !*sessionname || store_is_file())
        return NULL;
    if (hive == KSEC_HIVE_OLDKITTY)
        path = OLD_KITTY_HIVE_SESSIONS;
    else if (hive == KSEC_HIVE_PUTTY)
        path = PUTTY_HIVE_SESSIONS;
    else
        return NULL;

    strbuf *sb = strbuf_new();
    escape_registry_key(sessionname, sb);
    HKEY sesskey = open_regkey_ro(HKEY_CURRENT_USER, path, sb->s);
    strbuf_free(sb);
    if (!sesskey)
        return NULL;

    settings_r *handle = snew(settings_r);
    handle->raw_secrets = 0;
    handle->defaults = NULL;
    handle->sesskey = sesskey;
    handle->src_hive = hive;
    handle->is_file = 0;
    handle->items = NULL;
    return handle;
}

settings_r *kitty_open_settings_r_items(struct ksf_item *items)
{
    if (!items)
        return NULL;
    settings_r *handle = snew(settings_r);
    handle->raw_secrets = 0;
    handle->defaults = NULL;
    handle->sesskey = NULL;
    handle->src_hive = KSEC_HIVE_PRIMARY;
    handle->is_file = 1;
    handle->items = items;             /* owned from here; freed on close */
    return handle;
}

settings_r *kitty_open_settings_r_file(const char *path)
{
    struct ksf_item *items;
    if (!path || !*path)
        return NULL;
    items = ksf_load(path);
    if (!items)
        return NULL;
    settings_r *handle = snew(settings_r);
    handle->raw_secrets = 0;
    handle->defaults = NULL;
    handle->sesskey = NULL;
    handle->src_hive = KSEC_HIVE_PRIMARY;
    handle->is_file = 1;
    handle->items = items;
    return handle;
}

/* KiTTY: a .ktx file read through the ordinary loader. Its passwords come
 * back as the file holds them - the .ktx reader decodes them itself
 * (kitty_secret_decode_imported) - and never reach the never-wipe guard,
 * which belongs to sessions of this store. */
void kitty_settings_r_raw_secrets(settings_r *handle)
{
    if (handle)
        handle->raw_secrets = 1;
}

/* KiTTY: a write handle over a list in memory - the .ktx export runs the
 * ordinary save_open_settings into it and writes the file itself. Nothing is
 * written to the store, and passwords are left out (the export wraps them in
 * the bundle's envelope). Collect the list with kitty_settings_w_take_items,
 * never close_settings_w. */
settings_w *kitty_open_settings_w_items(void)
{
    settings_w *handle = snew(settings_w);
    handle->sesskey = NULL;
    handle->is_file = 1;
    handle->fpath = NULL;
    handle->items = NULL;
    handle->secret_done = 0;
    handle->whole = 0;
    handle->legacy = NULL;
    handle->raw_secrets = 1;
    handle->nd = 0;
    handle->defs = NULL;
    handle->defkey = NULL;
    handle->sessname = NULL;
    return handle;
}

struct ksf_item *kitty_settings_w_take_items(settings_w *handle)
{
    struct ksf_item *items;
    if (!handle)
        return NULL;
    items = handle->items;
    sfree(handle->fpath);
    sfree(handle->legacy);
    sfree(handle->sessname);
    sfree(handle);
    return items;
}

char *read_setting_s(settings_r *handle, const char *key)
{
    kitty_read_watch_note(key);
    if (!handle)
        return NULL;
    char *raw;
    if (handle->is_file) {
        const char *v = ksf_list_get(handle->items, key);
        raw = v ? dupstr(v) : NULL;
    } else {
        raw = get_reg_sz(handle->sesskey, key);
    }
    if (!raw) {
        /* Not there under the name it has now: a session written before the
         * rename still has it under the old one. */
        const char *was = kitty_setting_legacy_name(key);
        if (was) {
            kitty_read_watch_note(was);
            if (handle->is_file) {
                const char *v = ksf_list_get(handle->items, was);
                raw = v ? dupstr(v) : NULL;
            } else {
                raw = get_reg_sz(handle->sesskey, was);
            }
        }
    }
    if (!raw && handle->defaults)
        return read_setting_s(handle->defaults, key);   /* #61: Default Settings' */
    int slot = kitty_secret_slot(key);
    if (slot >= 0 && raw && !handle->raw_secrets) {
        char *pt = NULL;
        /* Old-KiTTY hive "Password" (slot 0): always legacy-encrypted there (we
         * never wrote to that hive). Decrypt it; the next Save re-stores it
         * DPAPI-encrypted in our own hive. ProxyPassword was never encrypted, and
         * the PuTTY/primary hives only hold our cleartext or DPAPI blobs. */
        if (handle->src_hive == KSEC_HIVE_OLDKITTY && slot == 0 &&
            strncmp(raw, KITTY_SECRET_DPAPI_MARK, strlen(KITTY_SECRET_DPAPI_MARK)) != 0)
            pt = ksec_legacy_decrypt(raw, handle->sesskey);   /* malloc or NULL */
        /* Our own hive: a Password classic KiTTY stored, copied in with every
         * other value of its hive at the first start (MigrateOldKittyHive).
         * An unmarked value in the classic form - its five-character header
         * (ksec_has_legacy_header) and a clean decode - is decoded; any other
         * value passes through below. The next save stores it DPAPI1-wrapped.
         * Not under KiClassName=PuTTY: nothing is copied into PuTTY's hive. */
        else if (handle->src_hive == KSEC_HIVE_PRIMARY && !handle->is_file &&
                 slot == 0 && !kitty_root_is_putty() &&
                 ksec_stored_is_legacy(raw))
            pt = ksec_legacy_decrypt(raw, handle->sesskey);
        int rv_dbg = -99;                     /* -99 = the decrypt path never ran */
        if (!pt) {
            /* DPAPI blob -> plaintext; unmarked value passes through. Record an
             * undecryptable-here blob for the never-wipe guard on next save. */
            int rv = ksec_unprotect(raw, &pt);
            rv_dbg = rv;
            ksec_after_load(slot, raw, rv);
        }
        /* Migrate the auto-login password to UTF-8 (slot 0) so a legacy ANSI value
         * works at the UTF-8 prompt without re-entry; re-saved UTF-8 thereafter. */
        if (slot == 0) pt = ksec_to_utf8(pt);
        if (slot == 0)
            /* rv matters: declen=0 against an MPW2 raw value means the unwrap
             * handed back an EMPTY string instead of failing, so the session
             * authenticates with a blank password and says nothing. That is
             * exactly how the SAVEABLE -masterpwfile defect presented. */
            /* the KIND of the stored value only: its first characters are
             * the password itself for an old unmarked value */
            kitty_pwdebug("LOAD pw: mode=%d filemode=%d stored=%s declen=%d rv=%d",
                          kitty_storage_mode(), handle->is_file,
                          !raw ? "none" :
                          kitty_secret_is_mpw(raw) == 2 ? "MPW2" :
                          kitty_secret_is_mpw(raw) == 1 ? "MPW1" :
                          kitty_secret_is_marked(raw) ? "marked" : "unmarked",
                          pt ? (int)strlen(pt) : -1, rv_dbg);
        sfree(raw);
        char *ret = dupstr(pt ? pt : "");
        if (pt) { smemclr(pt, strlen(pt)); free(pt); }
        return ret;
    }
    return raw;
}

int read_setting_i(settings_r *handle, const char *key, int defvalue)
{
    kitty_read_watch_note(key);
    if (!handle)
        return defvalue;
    /* Missing under the current name, the old one is tried: see
     * kitty_retired_keys. */
    const char *was = kitty_setting_legacy_name(key);
    if (handle->is_file) {
        const char *v = ksf_list_get(handle->items, key);
        if (!v && was) {
            kitty_read_watch_note(was);
            v = ksf_list_get(handle->items, was);
        }
        if (v)
            return atoi(v);
        return handle->defaults ? read_setting_i(handle->defaults, key, defvalue) : defvalue;
    }
    DWORD val;
    if (get_reg_dword(handle->sesskey, key, &val))
        return val;
    if (was) {
        kitty_read_watch_note(was);
        if (get_reg_dword(handle->sesskey, was, &val))
            return val;
    }
    return handle->defaults ? read_setting_i(handle->defaults, key, defvalue) : defvalue;
}

FontSpec *read_setting_fontspec(settings_r *handle, const char *name)
{
    char *settingname;
    char *fontname;
    FontSpec *ret;
    int isbold, height, charset;

    fontname = read_setting_s(handle, name);
    if (!fontname)
        return NULL;

    settingname = dupcat(name, "IsBold");
    isbold = read_setting_i(handle, settingname, -1);
    sfree(settingname);
    if (isbold == -1) {
        sfree(fontname);
        return NULL;
    }

    settingname = dupcat(name, "CharSet");
    charset = read_setting_i(handle, settingname, -1);
    sfree(settingname);
    if (charset == -1) {
        sfree(fontname);
        return NULL;
    }

    settingname = dupcat(name, "Height");
    height = read_setting_i(handle, settingname, INT_MIN);
    sfree(settingname);
    if (height == INT_MIN) {
        sfree(fontname);
        return NULL;
    }

    ret = fontspec_new(fontname, isbold, height, charset);
    sfree(fontname);
    return ret;
}

void write_setting_fontspec(settings_w *handle,
                            const char *name, FontSpec *font)
{
    char *settingname;

    write_setting_s(handle, name, font->name);
    settingname = dupcat(name, "IsBold");
    write_setting_i(handle, settingname, font->isbold);
    sfree(settingname);
    settingname = dupcat(name, "CharSet");
    write_setting_i(handle, settingname, font->charset);
    sfree(settingname);
    settingname = dupcat(name, "Height");
    write_setting_i(handle, settingname, font->height);
    sfree(settingname);
}

Filename *read_setting_filename(settings_r *handle, const char *name)
{
    char *tmp = read_setting_s(handle, name);
    if (tmp) {
        Filename *ret = filename_from_str(tmp);
        sfree(tmp);
        return ret;
    } else
        return NULL;
}

void write_setting_filename(settings_w *handle,
                            const char *name, Filename *result)
{
    /*
     * When saving a session involving a Filename, we use the 'cpath'
     * member of the Filename structure, because otherwise we break
     * backwards compatibility with existing saved sessions.
     *
     * This means that 'exotic' filenames - those including Unicode
     * characters outside the host system's CP_ACP default code page -
     * cannot be represented faithfully, and saving and reloading a
     * Conf including one will break it.
     *
     * This can't be fixed without breaking backwards compatibility,
     * and if we're going to break compatibility then we should break
     * it good and hard (the Nanny Ogg principle), and devise a
     * completely fresh storage representation that fixes as many
     * other legacy problems as possible at the same time.
     */
    write_setting_s(handle, name, result->cpath); /* FIXME */
}

void close_settings_r(settings_r *handle)
{
    if (handle) {
        if (handle->defaults)
            close_settings_r(handle->defaults);
        if (handle->is_file)
            ksf_list_free(handle->items);
        else
            close_regkey(handle->sesskey);
        sfree(handle);
    }
}

/* KiTTY: did this read handle come from the store this KiTTY writes to (its
 * own hive, or a portable file), rather than a read-only fallback hive (old
 * 9bis KiTTY, stock PuTTY)? A write aimed at a name that only exists in a
 * fallback hive would land in the own hive as a new session - see
 * kitty_winpos_session_set. */
int kitty_settings_r_is_own(settings_r *handle)
{
    return handle && handle->src_hive == KSEC_HIVE_PRIMARY;
}

/* KiTTY: whether a delete also reaches the old KiTTY and PuTTY hives - the
 * registry store with the old sessions shown. del_settings and the question
 * before it (kitty_delete_reaches_old_copy) both go by this. */
static bool kitty_delete_reaches_old_hives(void)
{
    return !store_is_file() && !kitty_root_is_putty() &&
           kitty_get_show_foreign_sessions();
}

/* KiTTY: true when deleting this session also deletes a copy of it under
 * OLD_KITTY_HIVE_SESSIONS or PUTTY_HIVE_SESSIONS. */
bool kitty_delete_reaches_old_copy(const char *sessionname)
{
    static const char *const hives[] = {
        OLD_KITTY_HIVE_SESSIONS, PUTTY_HIVE_SESSIONS
    };
    bool found = false;
    size_t i;
    if (!sessionname || !kitty_delete_reaches_old_hives())
        return false;
    strbuf *sb = strbuf_new();
    escape_registry_key(sessionname, sb);
    for (i = 0; i < lenof(hives) && !found; i++) {
        HKEY k = open_regkey_ro(HKEY_CURRENT_USER, hives[i], sb->s);
        if (k) { found = true; close_regkey(k); }
    }
    strbuf_free(sb);
    return found;
}

void del_settings(const char *sessionname)
{
    if (kitty_store_readonly())
        return;                         /* KiTTY: readonly=yes, nothing deleted */
    kitty_store_mark_dirty();
    if (store_is_file()) {
        char *path = ksf_session_find(sessionname);
        if (path) {
            DeleteFileA(path);
            ksf_prune_empty_dirs(path);   /* KiTTY: an emptied folder goes too */
            sfree(path);
        }
        remove_session_from_jumplist(sessionname);
        return;
    }

    strbuf *sb = strbuf_new();
    escape_registry_key(sessionname, sb);

    /* Delete from the primary hive AND (KiTTY) the read-only fallback hives that
     * enum_settings_start lists from, so a session that only exists in an
     * imported/older hive can actually be removed instead of reappearing in the
     * list after a "delete". Mirrors the enumeration's hive set. */
    HKEY rkey = open_regkey_rw(HKEY_CURRENT_USER, puttystr);
    if (rkey) { del_regkey(rkey, sb->s); close_regkey(rkey); }
    /* Only reach the fallback hives when the user has opted to show them (so a
     * stock-PuTTY session is never deleted unless it's deliberately visible). */
    if (kitty_delete_reaches_old_hives()) {
        HKEY ok = open_regkey_rw(HKEY_CURRENT_USER, OLD_KITTY_HIVE_SESSIONS);
        if (ok) { del_regkey(ok, sb->s); close_regkey(ok); }
        HKEY pk = open_regkey_rw(HKEY_CURRENT_USER, PUTTY_HIVE_SESSIONS);
        if (pk) { del_regkey(pk, sb->s); close_regkey(pk); }
    }

    strbuf_free(sb);

    remove_session_from_jumplist(sessionname);
}

struct settings_e {
    char **names;       /* merged, deduped, still-escaped key names */
    int count;
    int i;
    int is_file;        /* names are plain (already-unmunged) session names */
};

settings_e *enum_settings_start(void)
{
    settings_e *e = snew(settings_e);
    e->names = NULL;
    e->count = 0;
    e->i = 0;
    e->is_file = 0;

    if (store_is_file()) {
        /* KiTTY (hknet/KiTTY#55, #56): the whole folder tree, as path names;
         * dot-files and files that are not sessions are left out. */
        e->is_file = 1;
        e->names = ksf_enum_sessions(&e->count);
        return e;
    }

    /* KiTTY: enumerate the active hive first, then PuTTY's hive (deduped), so
     * KiTTY sessions and (for convenience) PuTTY sessions both show up. */
    const char *hives[3];
    int nhives = 1;
    hives[0] = puttystr;
    if (!kitty_root_is_putty() && kitty_get_show_foreign_sessions()) {
        hives[nhives++] = OLD_KITTY_HIVE_SESSIONS;
        hives[nhives++] = PUTTY_HIVE_SESSIONS;
    }

    int alloc = 0;
    for (int h = 0; h < nhives; h++) {
        HKEY key = open_regkey_ro(HKEY_CURRENT_USER, hives[h]);
        if (!key)
            continue;
        char *name;
        int idx = 0;
        while ((name = enum_regkey(key, idx)) != NULL) {
            idx++;
            bool dup = false;
            for (int j = 0; j < e->count; j++)
                if (!strcmp(e->names[j], name)) { dup = true; break; }
            if (dup) { sfree(name); continue; }
            if (e->count >= alloc) {
                alloc = alloc ? alloc * 2 : 16;
                e->names = sresize(e->names, alloc, char *);
            }
            e->names[e->count++] = name;   /* take ownership */
        }
        close_regkey(key);
    }
    return e;
}

bool enum_settings_next(settings_e *e, strbuf *sb)
{
    if (e->i >= e->count)
        return false;
    if (e->is_file)
        put_dataz(sb, e->names[e->i]);       /* already a plain session name */
    else
        unescape_registry_key(e->names[e->i], sb);
    e->i++;
    return true;
}

void enum_settings_finish(settings_e *e)
{
    for (int j = 0; j < e->count; j++)
        sfree(e->names[j]);
    sfree(e->names);
    sfree(e);
}

static void hostkey_regname(strbuf *sb, const char *hostname,
                            int port, const char *keytype)
{
    put_fmt(sb, "%s@%d:", keytype, port);
    escape_registry_key(hostname, sb);
}

/*
 * KiTTY: more than one key of a type per host and port (kitty_storage.h,
 * "host keys: more than one key of a type"). Key 1 keeps upstream's name, so
 * older readers see it and nothing else. Key n from 2 on carries "#n" after
 * the type. The numbers have no gaps (deleting moves the later keys up), so a
 * reader stops at the first number that is absent.
 */
void kitty_hostkey_slot_name(strbuf *sb, const char *host, int port,
                             const char *keytype, int n)
{
    if (n <= 1)
        put_fmt(sb, "%s@%d:", keytype, port);
    else
        put_fmt(sb, "%s#%d@%d:", keytype, n, port);
    escape_registry_key(host, sb);
}

/* One value of the host key store by its full name, NULL when absent. */
static char *hostkey_value_read(HKEY rkey, const char *name)
{
    if (store_is_file())
        return portable_read_text_file("SshHostKeys", name);
    return rkey ? get_reg_sz(rkey, name) : NULL;
}

static bool hostkey_value_write(HKEY rkey, const char *name, const char *v)
{
    if (store_is_file())
        return portable_write_text_file("SshHostKeys", name, v) == 1;
    return rkey && put_reg_sz(rkey, name, v);
}

static bool hostkey_value_delete(HKEY rkey, const char *name)
{
    if (store_is_file()) {
        char *path = portable_item_path("SshHostKeys", name);
        bool done = path && DeleteFileA(path);
        sfree(path);
        return done;
    }
    return rkey && RegDeleteValueA(rkey, name) == ERROR_SUCCESS;
}

/* The store's key for writing (NULL in a folder store, or when it cannot be
 * opened - the writers above then do nothing in registry mode). */
static HKEY hostkey_open_rw(void)
{
    return store_is_file() ? NULL : create_regkey(HKEY_CURRENT_USER,
                                                   reg_hostkeys_buf);
}

char *kitty_hostkey_slot_read(const char *host, int port, const char *keytype,
                              int n, const char *suffix)
{
    strbuf *name = strbuf_new();
    HKEY rkey = NULL;
    char *v;
    kitty_hostkey_slot_name(name, host, port, keytype, n);
    put_dataz(name, suffix ? suffix : "");
    if (!store_is_file())
        rkey = open_regkey_ro(HKEY_CURRENT_USER, reg_hostkeys_buf);
    v = hostkey_value_read(rkey, name->s);
    if (rkey)
        close_regkey(rkey);
    strbuf_free(name);
    return v;
}

int kitty_hostkey_slot_count(const char *host, int port, const char *keytype)
{
    HKEY rkey = NULL;
    int n = 0;
    if (!store_is_file()) {
        rkey = open_regkey_ro(HKEY_CURRENT_USER, reg_hostkeys_buf);
        if (!rkey)
            return 0;
    }
    while (n < KITTY_HOSTKEY_SLOTS) {
        strbuf *name = strbuf_new();
        char *v;
        kitty_hostkey_slot_name(name, host, port, keytype, n + 1);
        v = hostkey_value_read(rkey, name->s);
        strbuf_free(name);
        if (!v)
            break;
        sfree(v);
        n++;
    }
    if (rkey)
        close_regkey(rkey);
    return n;
}

/* The local time as the stamps hold it. */
static void hostkey_stamp_now(char *stamp, size_t size)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    snprintf(stamp, size, "%04d-%02d-%02dT%02d:%02d:%02d",
             st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
}

/* Write key n and its stamps through an open key (registry) or the folder
 * store. */
static void hostkey_slot_put(HKEY rkey, const char *host, int port,
                             const char *keytype, int n, const char *key)
{
    strbuf *name = strbuf_new();
    char stamp[32], *nfirst, *nwhen, *had;
    hostkey_stamp_now(stamp, sizeof(stamp));
    kitty_hostkey_slot_name(name, host, port, keytype, n);
    nfirst = dupcat(name->s, ":first");
    nwhen = dupcat(name->s, ":when");
    hostkey_value_write(rkey, name->s, key);
    had = hostkey_value_read(rkey, nfirst);
    if (!had)
        hostkey_value_write(rkey, nfirst, stamp);
    sfree(had);
    hostkey_value_write(rkey, nwhen, stamp);
    sfree(nfirst); sfree(nwhen);
    strbuf_free(name);
}

void kitty_hostkey_slot_write(const char *host, int port, const char *keytype,
                              int n, const char *key)
{
    HKEY rkey;
    if (kitty_store_readonly() || n < 1 || n > KITTY_HOSTKEY_SLOTS)
        return;
    kitty_store_mark_dirty();
    rkey = hostkey_open_rw();
    if (!store_is_file() && !rkey)
        return;
    hostkey_slot_put(rkey, host, port, keytype, n, key);
    if (rkey)
        close_regkey(rkey);
}

bool kitty_hostkey_value_put(const char *name, const char *value)
{
    HKEY rkey;
    bool ok;
    if (kitty_store_readonly())
        return false;
    kitty_store_mark_dirty();
    rkey = hostkey_open_rw();
    if (!store_is_file() && !rkey)
        return false;
    ok = hostkey_value_write(rkey, name, value);
    if (rkey)
        close_regkey(rkey);
    return ok;
}

/* Key n and its two stamps: delete them (to == 0), or move them to key
 * `to`. Returns whether the key itself was there. */
static bool hostkey_slot_take(HKEY rkey, const char *host, int port,
                              const char *keytype, int n, int to)
{
    static const char *const suffix[] = { "", ":first", ":when" };
    bool had_key = false;
    for (size_t i = 0; i < lenof(suffix); i++) {
        strbuf *from = strbuf_new();
        char *v;
        kitty_hostkey_slot_name(from, host, port, keytype, n);
        put_dataz(from, suffix[i]);
        v = to ? hostkey_value_read(rkey, from->s) : NULL;
        if (v) {
            strbuf *dst = strbuf_new();
            kitty_hostkey_slot_name(dst, host, port, keytype, to);
            put_dataz(dst, suffix[i]);
            hostkey_value_write(rkey, dst->s, v);
            strbuf_free(dst);
            sfree(v);
        } else if (to) {
            /* nothing to move: the target must not keep an old stamp */
            strbuf *dst = strbuf_new();
            kitty_hostkey_slot_name(dst, host, port, keytype, to);
            put_dataz(dst, suffix[i]);
            hostkey_value_delete(rkey, dst->s);
            strbuf_free(dst);
        }
        if (hostkey_value_delete(rkey, from->s) && i == 0)
            had_key = true;
        strbuf_free(from);
    }
    return had_key;
}

bool kitty_hostkey_slot_delete(const char *host, int port, const char *keytype,
                               int n)
{
    HKEY rkey;
    int count;
    bool done;
    if (kitty_store_readonly() || n < 1)
        return false;
    count = kitty_hostkey_slot_count(host, port, keytype);
    if (n > count)
        return false;
    kitty_store_mark_dirty();
    rkey = hostkey_open_rw();
    if (!store_is_file() && !rkey)
        return false;
    done = hostkey_slot_take(rkey, host, port, keytype, n, 0);
    for (int k = n + 1; k <= count; k++)          /* close the gap */
        hostkey_slot_take(rkey, host, port, keytype, k, k - 1);
    if (rkey)
        close_regkey(rkey);
    return done;
}

bool kitty_hostkey_type_delete(const char *host, int port, const char *keytype)
{
    HKEY rkey;
    bool done = false;
    if (kitty_store_readonly())
        return false;
    kitty_store_mark_dirty();
    rkey = hostkey_open_rw();
    if (!store_is_file() && !rkey)
        return false;
    /* every number, not only up to the first gap: nothing of the type stays */
    for (int k = 1; k <= KITTY_HOSTKEY_SLOTS; k++)
        if (hostkey_slot_take(rkey, host, port, keytype, k, 0))
            done = true;
    if (rkey)
        close_regkey(rkey);
    return done;
}

int check_stored_host_key(const char *hostname, int port,
                          const char *keytype, const char *key)
{
    /*
     * Read a saved key in from the registry and see what it says.
     */
    strbuf *regname = strbuf_new();
    hostkey_regname(regname, hostname, port, keytype);

    if (store_is_file()) {
        char *otherstr = portable_read_text_file("SshHostKeys", regname->s);
        int exists = (otherstr != NULL);
        int compare = exists ? strcmp(otherstr, key) : -1;
        sfree(otherstr);
        strbuf_free(regname);
        /* KiTTY: keys 2.. of the type (hostkeyspertype) */
        for (int n = 2; compare && n <= KITTY_HOSTKEY_SLOTS; n++) {
            char *nth = kitty_hostkey_slot_read(hostname, port, keytype, n, "");
            if (!nth)
                break;
            exists = 1;
            compare = strcmp(nth, key);
            sfree(nth);
        }
        if (!exists)
            return 1;                  /* key does not exist in portable store */
        else if (compare)
            return 2;                  /* key is different in portable store */
        else
            return 0;                  /* key matched OK in portable store */
    }

    HKEY rkey = open_regkey_ro(HKEY_CURRENT_USER,
                               reg_hostkeys_buf);
    if (!rkey) {
        strbuf_free(regname);
        return 1;                      /* key does not exist in registry */
    }

    char *otherstr = get_reg_sz(rkey, regname->s);
    if (!otherstr && !strcmp(keytype, "rsa")) {
        /*
         * Key didn't exist. If the key type is RSA, we'll try
         * another trick, which is to look up the _old_ key format
         * under just the hostname and translate that.
         */
        char *justhost = regname->s + 1 + strcspn(regname->s, ":");
        char *oldstyle = get_reg_sz(rkey, justhost);

        /* KiTTY: a group of 0 digits or of a count not a multiple of 4
         * made the loop below read outside the value */
        if (oldstyle && kitty_rsa_oldkey_ok(oldstyle)) {
            /*
             * The old format is two old-style bignums separated by
             * a slash. An old-style bignum is made of groups of
             * four hex digits: digits are ordered in sensible
             * (most to least significant) order within each group,
             * but groups are ordered in silly (least to most)
             * order within the bignum. The new format is two
             * ordinary C-format hex numbers (0xABCDEFG...XYZ, with
             * A nonzero except in the special case 0x0, which
             * doesn't appear anyway in RSA keys) separated by a
             * comma. All hex digits are lowercase in both formats.
             */
            strbuf *new = strbuf_new();
            const char *q = oldstyle;
            int i, j;

            for (i = 0; i < 2; i++) {
                int ndigits, nwords;
                put_datapl(new, PTRLEN_LITERAL("0x"));
                ndigits = strcspn(q, "/");      /* find / or end of string */
                nwords = ndigits / 4;
                /* now trim ndigits to remove leading zeros */
                while (q[(ndigits - 1) ^ 3] == '0' && ndigits > 1)
                    ndigits--;
                /* now move digits over to new string */
                for (j = ndigits; j-- > 0 ;)
                    put_byte(new, q[j ^ 3]);
                q += nwords * 4;
                if (*q) {
                    q++;                 /* eat the slash */
                    put_byte(new, ',');  /* add a comma */
                }
            }

            /*
             * Now _if_ this key matches, we'll enter it in the new
             * format. If not, we'll assume something odd went
             * wrong, and hyper-cautiously do nothing.
             */
            if (!strcmp(new->s, key)) {
                if (!kitty_store_readonly())   /* KiTTY: readonly=yes */
                    put_reg_sz(rkey, regname->s, new->s);
                otherstr = strbuf_to_str(new);
            } else {
                strbuf_free(new);
            }
        }

        sfree(oldstyle);
    }

    int exists = (otherstr != NULL);
    int compare = exists ? strcmp(otherstr, key) : -1;

    /* KiTTY: keys 2.. of the type (hostkeyspertype). The old-format trick
     * above is for key 1 alone. */
    for (int n = 2; compare && n <= KITTY_HOSTKEY_SLOTS; n++) {
        strbuf *nthname = strbuf_new();
        char *nth;
        kitty_hostkey_slot_name(nthname, hostname, port, keytype, n);
        nth = get_reg_sz(rkey, nthname->s);
        strbuf_free(nthname);
        if (!nth)
            break;
        exists = 1;
        compare = strcmp(nth, key);
        sfree(nth);
    }

    close_regkey(rkey);

    sfree(otherstr);
    strbuf_free(regname);

    if (!exists)
        return 1;                      /* key does not exist in registry */
    else if (compare)
        return 2;                      /* key is different in registry */
    else
        return 0;                      /* key matched OK in registry */
}

bool have_ssh_host_key(const char *hostname, int port,
                       const char *keytype)
{
    /*
     * If we have a host key, check_stored_host_key will return 0 or 2.
     * If we don't have one, it'll return 1.
     */
    return check_stored_host_key(hostname, port, keytype, "") != 1;
}

void store_host_key(Seat *seat, const char *hostname, int port,
                    const char *keytype, const char *key)
{
    /* KiTTY: readonly=yes - the key is not stored; it holds for this
     * connection only (the caller's verification already accepted it). */
    if (kitty_store_readonly())
        return;
    /* The trust store changed - worth a backup. */
    kitty_store_mark_dirty();

    /* KiTTY: two stamps beside the key, for the Host keys leaf and klink:
     * "<name>:first" written once, "<name>:when" on every write - so a row
     * reads "known since X, key last written Y". Information for the human;
     * nothing decides on them. ISO local time. The key is key 1 of its type
     * (the value upstream reads). Keys 2.. of the type (hostkeyspertype) are
     * deleted with their stamps: accepting a key - a new one, or a changed
     * one that matched none of them - replaces every stored key of its type. */
    HKEY rkey = hostkey_open_rw();
    if (!store_is_file() && !rkey)
        return;                        /* key does not exist in registry */
    hostkey_slot_put(rkey, hostname, port, keytype, 1, key);
    for (int n = 2; n <= KITTY_HOSTKEY_SLOTS; n++)
        hostkey_slot_take(rkey, hostname, port, keytype, n, 0);
    if (rkey)
        close_regkey(rkey);
}

struct host_ca_enum {
    HKEY key;
    int i;
    int is_file;
    char **names;
    int count;
};

host_ca_enum *enum_host_ca_start(void)
{
    host_ca_enum *e;
    HKEY key;

    if (store_is_file()) {
        char *dir = portable_subdir_path("SshHostCAs");
        char *pattern;
        WIN32_FIND_DATAA fd;
        HANDLE h;
        e = snew(host_ca_enum);
        e->key = NULL; e->i = 0; e->is_file = 1; e->names = NULL; e->count = 0;
        if (!dir) return e;
        pattern = dupprintf("%s\\*", dir);   /* whole: too long fails here */
        h = FindFirstFileA(pattern, &fd);
        sfree(pattern);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                    char *u = ksf_unmunge(fd.cFileName);
                    e->names = sresize(e->names, e->count + 1, char *);
                    e->names[e->count++] = u;
                }
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
        sfree(dir);
        return e;
    }

    if (!(key = open_regkey_ro(HKEY_CURRENT_USER, host_ca_key)))
        return NULL;

    e = snew(host_ca_enum);
    e->key = key;
    e->i = 0;
    e->is_file = 0;
    e->names = NULL;
    e->count = 0;

    return e;
}

bool enum_host_ca_next(host_ca_enum *e, strbuf *sb)
{
    if (e->is_file) {
        if (e->i >= e->count)
            return false;
        put_dataz(sb, e->names[e->i++]);
        return true;
    }

    char *regbuf = enum_regkey(e->key, e->i);
    if (!regbuf)
        return false;

    unescape_registry_key(regbuf, sb);
    sfree(regbuf);
    e->i++;
    return true;
}

void enum_host_ca_finish(host_ca_enum *e)
{
    if (e->is_file) {
        int i;
        for (i = 0; i < e->count; i++)
            sfree(e->names[i]);
        sfree(e->names);
    } else {
        close_regkey(e->key);
    }
    sfree(e);
}

host_ca *host_ca_load(const char *name)
{
    strbuf *sb;
    const char *s;
    HKEY rkey = NULL;
    struct ksf_item *items = NULL;
    char *fpath = NULL;

    if (store_is_file()) {
        fpath = portable_item_path("SshHostCAs", name);
        if (!fpath) return NULL;
        items = ksf_load(fpath);
        sfree(fpath);
        if (!items) return NULL;
    } else {
        sb = strbuf_new();
        escape_registry_key(name, sb);
        rkey = open_regkey_ro(HKEY_CURRENT_USER, host_ca_key, sb->s);
        strbuf_free(sb);

        if (!rkey)
            return NULL;
    }

    host_ca *hca = host_ca_new();
    hca->name = dupstr(name);

    DWORD val;

    if ((s = store_is_file() ? ksf_list_get(items, "PublicKey") : get_reg_sz(rkey, "PublicKey")) != NULL)
        hca->ca_public_key = base64_decode_sb(ptrlen_from_asciz(s));

    if ((s = store_is_file() ? ksf_list_get(items, "Validity") : get_reg_sz(rkey, "Validity")) != NULL) {
        hca->validity_expression = strbuf_to_str(
            percent_decode_sb(ptrlen_from_asciz(s)));
    } else if (!store_is_file() && (sb = get_reg_multi_sz(rkey, "MatchHosts")) != NULL) {
        BinarySource src[1];
        BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(sb));
        CertExprBuilder *eb = cert_expr_builder_new();

        const char *wc;
        while (wc = get_asciz(src), !get_err(src))
            cert_expr_builder_add(eb, wc);

        hca->validity_expression = cert_expr_expression(eb);
        cert_expr_builder_free(eb);
    }

    if (store_is_file()) {
        s = ksf_list_get(items, "PermitRSASHA1"); if (s) hca->opts.permit_rsa_sha1 = atoi(s);
        s = ksf_list_get(items, "PermitRSASHA256"); if (s) hca->opts.permit_rsa_sha256 = atoi(s);
        s = ksf_list_get(items, "PermitRSASHA512"); if (s) hca->opts.permit_rsa_sha512 = atoi(s);
        s = ksf_list_get(items, "PermitNameless"); if (s) hca->opts.permit_nameless = atoi(s);
        s = ksf_list_get(items, "PermitDSA"); if (s) hca->opts.permit_dsa = atoi(s);
        ksf_list_free(items);
    } else {
        if (get_reg_dword(rkey, "PermitRSASHA1", &val))
            hca->opts.permit_rsa_sha1 = val;
        if (get_reg_dword(rkey, "PermitRSASHA256", &val))
            hca->opts.permit_rsa_sha256 = val;
        if (get_reg_dword(rkey, "PermitRSASHA512", &val))
            hca->opts.permit_rsa_sha512 = val;
        /* KiTTY: certificates without names (absent = refused) */
        if (get_reg_dword(rkey, "PermitNameless", &val))
            hca->opts.permit_nameless = val;
        /* KiTTY: DSA host certificates (absent = refused) */
        if (get_reg_dword(rkey, "PermitDSA", &val))
            hca->opts.permit_dsa = val;

        close_regkey(rkey);
    }
    return hca;
}

char *host_ca_save(host_ca *hca)
{
    if (!*hca->name)
        return dupstr("CA record must have a name");
    if (kitty_store_readonly())
        return NULL;                    /* KiTTY: readonly=yes, not stored */

    if (store_is_file()) {
        char *dir = portable_subdir_path("SshHostCAs");
        char *path = portable_item_path("SshHostCAs", hca->name);
        struct ksf_item *items = NULL;
        char tmp[32];
        if (!dir || !path) { sfree(dir); sfree(path); return dupstr("Unable to build portable host CA path"); }
        kitty_store_acl_mkdir(dir);
        strbuf *base64_pubkey = base64_encode_sb(ptrlen_from_strbuf(hca->ca_public_key), 0);
        ksf_list_set(&items, "PublicKey", base64_pubkey->s);
        strbuf_free(base64_pubkey);
        strbuf *validity = percent_encode_sb(ptrlen_from_asciz(hca->validity_expression), NULL);
        ksf_list_set(&items, "Validity", validity->s);
        strbuf_free(validity);
        sprintf(tmp, "%u", (unsigned)hca->opts.permit_rsa_sha1); ksf_list_set(&items, "PermitRSASHA1", tmp);
        sprintf(tmp, "%u", (unsigned)hca->opts.permit_rsa_sha256); ksf_list_set(&items, "PermitRSASHA256", tmp);
        sprintf(tmp, "%u", (unsigned)hca->opts.permit_rsa_sha512); ksf_list_set(&items, "PermitRSASHA512", tmp);
        sprintf(tmp, "%u", (unsigned)hca->opts.permit_nameless); ksf_list_set(&items, "PermitNameless", tmp);
        sprintf(tmp, "%u", (unsigned)hca->opts.permit_dsa); ksf_list_set(&items, "PermitDSA", tmp);
        ksf_save(path, items);
        ksf_list_free(items);
        sfree(dir); sfree(path);
        return NULL;
    }

    strbuf *sb = strbuf_new();
    escape_registry_key(hca->name, sb);
    HKEY rkey = create_regkey(HKEY_CURRENT_USER, host_ca_key, sb->s);
    if (!rkey) {
        char *err = dupprintf("Unable to create registry key\n"
                              "HKEY_CURRENT_USER\\%s\\%s", host_ca_key, sb->s);
        strbuf_free(sb);
        return err;
    }
    strbuf_free(sb);

    strbuf *base64_pubkey = base64_encode_sb(
        ptrlen_from_strbuf(hca->ca_public_key), 0);
    put_reg_sz(rkey, "PublicKey", base64_pubkey->s);
    strbuf_free(base64_pubkey);

    strbuf *validity = percent_encode_sb(
        ptrlen_from_asciz(hca->validity_expression), NULL);
    put_reg_sz(rkey, "Validity", validity->s);
    strbuf_free(validity);

    put_reg_dword(rkey, "PermitRSASHA1", hca->opts.permit_rsa_sha1);
    put_reg_dword(rkey, "PermitRSASHA256", hca->opts.permit_rsa_sha256);
    put_reg_dword(rkey, "PermitRSASHA512", hca->opts.permit_rsa_sha512);
    put_reg_dword(rkey, "PermitNameless", hca->opts.permit_nameless);   /* KiTTY */
    put_reg_dword(rkey, "PermitDSA", hca->opts.permit_dsa);             /* KiTTY */

    close_regkey(rkey);
    return NULL;
}

char *host_ca_delete(const char *name)
{
    if (kitty_store_readonly())
        return NULL;                    /* KiTTY: readonly=yes, not deleted */
    if (store_is_file()) {
        char *path = portable_item_path("SshHostCAs", name);
        if (path) { DeleteFileA(path); sfree(path); }
        return NULL;
    }

    HKEY rkey = open_regkey_rw(HKEY_CURRENT_USER, host_ca_key);
    if (!rkey)
        return NULL;

    strbuf *sb = strbuf_new();
    escape_registry_key(name, sb);
    del_regkey(rkey, sb->s);
    strbuf_free(sb);

    return NULL;
}

/*
 * Open (or delete) the random seed file.
 */
enum { DEL, OPEN_R, OPEN_W };
static bool try_random_seed(char const *path, int action, HANDLE *ret)
{
    if (action == DEL) {
        if (!DeleteFile(path) && GetLastError() != ERROR_FILE_NOT_FOUND) {
            nonfatal("Unable to delete '%s': %s", path,
                     win_strerror(GetLastError()));
        }
        *ret = INVALID_HANDLE_VALUE;
        return false;                  /* so we'll do the next ones too */
    }

    *ret = CreateFile(path,
                      action == OPEN_W ? GENERIC_WRITE : GENERIC_READ,
                      action == OPEN_W ? 0 : (FILE_SHARE_READ |
                                              FILE_SHARE_WRITE),
                      NULL,
                      action == OPEN_W ? CREATE_ALWAYS : OPEN_EXISTING,
                      action == OPEN_W ? FILE_ATTRIBUTE_NORMAL : 0,
                      NULL);

    return (*ret != INVALID_HANDLE_VALUE);
}

static bool try_random_seed_and_free(char *path, int action, HANDLE *hout)
{
    bool retd = try_random_seed(path, action, hout);
    sfree(path);
    return retd;
}

/*
 * KiTTY: the seed file is KITTY.RND. Was PUTTY.RND: in registry mode the
 * same file as an installed PuTTY's (read and overwritten by both, deleted
 * by kitty.exe -cleanup). PUTTY.RND of a folder store is ours: renamed to
 * KITTY.RND on the first read. PUTTY.RND outside a folder store is read
 * once as extra entropy while no KITTY.RND exists (read_random_seed), never
 * written or deleted.
 */
#define KITTY_SEED_NAME "KITTY.RND"
#define KITTY_SEED_OLD_NAME "PUTTY.RND"

/* legacy: the old name outside a folder store, read only - no folder
 * store, no RandSeedFile (that path is the user's, tried under any name) */
static HANDLE access_random_seed_named(int action, const char *name,
                                       bool legacy)
{
    HANDLE rethandle;

    if (!legacy && store_is_file()) {
        char *root = portable_root_dir();
        if (root) {
            char *path = dupprintf("%s\\%s", root, name);
            char *old = dupprintf("%s\\%s", root, KITTY_SEED_OLD_NAME);
            bool ro = kitty_store_readonly();
            bool ok;
            /* KiTTY: the seed file is the folder store's - under readonly=yes
             * read only (write_random_seed, cleanup_all stop first) */
            if (!ro)
                kitty_make_folder_tree(root, 1);   /* with its parents: a console
                                                    * tool may run before kitty.exe
                                                    * made the store */
            sfree(root);
            /* KiTTY: PUTTY.RND of an older version: renamed to KITTY.RND on
             * the first read. readonly=yes: read under its old name. */
            if (action == OPEN_R &&
                GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES &&
                GetFileAttributesA(old) != INVALID_FILE_ATTRIBUTES) {
                if (ro) {
                    sfree(path);
                    path = dupstr(old);
                } else {
                    MoveFileA(old, path);
                }
            }
            /* KiTTY: -cleanup deletes the old name too: it is the store's */
            if (action == DEL)
                try_random_seed(old, DEL, &rethandle);
            sfree(old);
            /* KiTTY: a new seed file gets the store's rights */
            if (action == OPEN_W && !ro)
                kitty_store_acl_new_file(path);
            ok = try_random_seed_and_free(path, action, &rethandle);
            if (ok)
                return rethandle;
            if (action != DEL)
                return INVALID_HANDLE_VALUE;
        }
    }

    /*
     * Iterate over a selection of possible random seed paths until
     * we find one that works.
     *
     * We do this iteration separately for reading and writing,
     * meaning that we will automatically migrate random seed files
     * if a better location becomes available (by reading from the
     * best location in which we actually find one, and then
     * writing to the best location in which we can _create_ one).
     */

    /*
     * First, try the location specified by the user in the
     * Registry, if any.
     */
    if (!legacy) {
        HKEY rkey = open_regkey_ro(HKEY_CURRENT_USER, reg_base_buf);
        if (rkey) {
            char *regpath = get_reg_sz(rkey, "RandSeedFile");
            close_regkey(rkey);
            if (regpath) {
                bool success = try_random_seed(regpath, action, &rethandle);
                sfree(regpath);
                if (success)
                    return rethandle;
            }
        }
    }

    /*
     * Next, try the user's local Application Data directory,
     * followed by their non-local one. This is found using the
     * SHGetFolderPath function, which won't be present on all
     * versions of Windows.
     */
    if (!tried_shgetfolderpath) {
        /* This is likely only to bear fruit on systems with IE5+
         * installed, or WinMe/2K+. There is some faffing with
         * SHFOLDER.DLL we could do to try to find an equivalent
         * on older versions of Windows if we cared enough.
         * However, the invocation below requires IE5+ anyway,
         * so stuff that. */
        shell32_module = load_system32_dll("shell32.dll");
        GET_WINDOWS_FUNCTION(shell32_module, SHGetFolderPathA);
        tried_shgetfolderpath = true;
    }
    if (p_SHGetFolderPathA) {
        char profile[MAX_PATH + 1];
        if (SUCCEEDED(p_SHGetFolderPathA(NULL, CSIDL_LOCAL_APPDATA,
                                         NULL, SHGFP_TYPE_CURRENT, profile)) &&
            try_random_seed_and_free(dupcat(profile, "\\", name),
                                     action, &rethandle))
            return rethandle;

        if (SUCCEEDED(p_SHGetFolderPathA(NULL, CSIDL_APPDATA,
                                         NULL, SHGFP_TYPE_CURRENT, profile)) &&
            try_random_seed_and_free(dupcat(profile, "\\", name),
                                     action, &rethandle))
            return rethandle;
    }

    /*
     * Failing that, try %HOMEDRIVE%%HOMEPATH% as a guess at the
     * user's home directory.
     */
    {
        char drv[MAX_PATH], path[MAX_PATH];

        DWORD drvlen = GetEnvironmentVariable("HOMEDRIVE", drv, sizeof(drv));
        DWORD pathlen = GetEnvironmentVariable("HOMEPATH", path, sizeof(path));

        /* We permit %HOMEDRIVE% to expand to an empty string, but if
         * %HOMEPATH% does that, we abort the attempt. Same if either
         * variable overflows its buffer. */
        if (drvlen == 0)
            drv[0] = '\0';

        if (drvlen < lenof(drv) && pathlen < lenof(path) && pathlen > 0 &&
            try_random_seed_and_free(
                dupcat(drv, path, "\\", name), action, &rethandle))
            return rethandle;
    }

    /*
     * And finally, fall back to C:\WINDOWS.
     */
    {
        char windir[MAX_PATH];
        DWORD len = GetWindowsDirectory(windir, sizeof(windir));
        if (len < lenof(windir) &&
            try_random_seed_and_free(
                dupcat(windir, "\\", name), action, &rethandle))
            return rethandle;
    }

    /*
     * If even that failed, give up.
     */
    return INVALID_HANDLE_VALUE;
}

static HANDLE access_random_seed(int action)
{
    return access_random_seed_named(action, KITTY_SEED_NAME, false);
}

void read_random_seed(noise_consumer_t consumer)
{
    HANDLE seedf = access_random_seed(OPEN_R);

    /* KiTTY: registry mode without KITTY.RND: PUTTY.RND read as extra
     * entropy, never written or deleted (KITTY_SEED_OLD_NAME above) */
    if (seedf == INVALID_HANDLE_VALUE && !store_is_file())
        seedf = access_random_seed_named(OPEN_R, KITTY_SEED_OLD_NAME, true);

    if (seedf != INVALID_HANDLE_VALUE) {
        while (1) {
            char buf[1024];
            DWORD len;

            if (ReadFile(seedf, buf, sizeof(buf), &len, NULL) && len)
                consumer(buf, len);
            else
                break;
        }
        CloseHandle(seedf);
    }
}

void write_random_seed(void *data, int len)
{
    /* KiTTY: the folder store's KITTY.RND is not rewritten under
     * readonly=yes; in registry mode the seed lives outside the store
     * (%LOCALAPPDATA%) and is written as ever */
    if (store_is_file() && kitty_store_readonly())
        return;
    HANDLE seedf = access_random_seed(OPEN_W);

    if (seedf != INVALID_HANDLE_VALUE) {
        DWORD lenwritten;

        WriteFile(seedf, data, len, &lenwritten, NULL);
        CloseHandle(seedf);
    }
}

/*
 * Internal function supporting the jump list registry code. All the
 * functions to add, remove and read the list have substantially
 * similar content, so this is a generalisation of all of them which
 * transforms the list in the registry by prepending 'add' (if
 * non-null), removing 'rem' from what's left (if non-null), and
 * returning the resulting concatenated list of strings in 'out' (if
 * non-null).
 */
static int transform_jumplist_registry(
    const char *add, const char *rem, char **out)
{
    /* KiTTY: readonly=yes - the stored list is read, never changed (and
     * the registry key never created); the caller rebuilds the Windows
     * jump list from it as after a write */
    int ro = kitty_store_readonly();
    if (ro)
        add = rem = NULL;
    if (store_is_file()) {
        char *root = portable_root_dir();
        char *path = root ? dupprintf("%s\\Jumplist", root) : NULL;
        strbuf *oldlist = strbuf_new();
        FILE *fp;
        put_data(oldlist, "\0\0", 2);
        if (path && (fp = fopen(path, "rb")) != NULL) {
            char line[1024];
            oldlist->len = 0;
            while (fgets(line, sizeof(line), fp)) {
                size_t l = strlen(line);
                char *u;
                while (l && (line[l-1] == '\n' || line[l-1] == '\r')) line[--l] = '\0';
                u = ksf_unmunge(line);
                put_asciz(oldlist, u);
                sfree(u);
            }
            put_byte(oldlist, '\0');
            fclose(fp);
        }
        bool write_failure = false;
        if (add || rem) {
            BinarySource src[1];
            BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(oldlist));
            strbuf *newlist = strbuf_new();
            if (add) put_asciz(newlist, add);
            while (true) {
                const char *olditem = get_asciz(src);
                if (get_err(src)) break;
                if (!rem || strcmp(olditem, rem) != 0) {
                    settings_r *psettings_tmp = open_settings_r(olditem);
                    if (psettings_tmp != NULL) {
                        close_settings_r(psettings_tmp);
                        put_asciz(newlist, olditem);
                    }
                }
            }
            if (path && root) {
                /* KiTTY: replaced whole or not at all (kitty_write_file_whole) */
                strbuf *out = strbuf_new();
                BinarySource outsrc[1];
                CreateDirectoryA(root, NULL);
                kitty_store_acl_new_file(path);   /* a new Jumplist: the store's rights */
                BinarySource_BARE_INIT_PL(outsrc, ptrlen_from_strbuf(newlist));
                while (true) {
                    const char *item = get_asciz(outsrc);
                    if (get_err(outsrc)) break;
                    char *m = ksf_munge(item);
                    put_fmt(out, "%s\n", m);
                    sfree(m);
                }
                write_failure = !kitty_write_file_whole(path, out->s, out->len);
                strbuf_free(out);
            } else write_failure = true;
            strbuf_free(oldlist);
            oldlist = newlist;
        }
        sfree(path); sfree(root);
        if (out && !write_failure)
            *out = strbuf_to_str(oldlist);
        else
            strbuf_free(oldlist);
        return write_failure ? JUMPLISTREG_ERROR_VALUEWRITE_FAILURE : JUMPLISTREG_OK;
    }

    HKEY rkey = ro ? open_regkey_ro(HKEY_CURRENT_USER, reg_jumplist_key)
                   : create_regkey(HKEY_CURRENT_USER, reg_jumplist_key);
    if (!rkey)
        return JUMPLISTREG_ERROR_KEYOPENCREATE_FAILURE;

    /* Get current list of saved sessions in the registry. */
    strbuf *oldlist = get_reg_multi_sz(rkey, reg_jumplist_value);
    if (!oldlist) {
        /* Start again with the empty list. */
        oldlist = strbuf_new();
        put_data(oldlist, "\0\0", 2);
    }

    /*
     * Modify the list, if we're modifying.
     */
    bool write_failure = false;
    if (add || rem) {
        BinarySource src[1];
        BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(oldlist));
        strbuf *newlist = strbuf_new();

        /* First add the new item to the beginning of the list. */
        if (add)
            put_asciz(newlist, add);

        /* Now add the existing list, taking care to leave out the removed
         * item, if it was already in the existing list. */
        while (true) {
            const char *olditem = get_asciz(src);
            if (get_err(src))
                break;

            if (!rem || strcmp(olditem, rem) != 0) {
                /* Check if this is a valid session, otherwise don't add. */
                settings_r *psettings_tmp = open_settings_r(olditem);
                if (psettings_tmp != NULL) {
                    close_settings_r(psettings_tmp);
                    put_asciz(newlist, olditem);
                }
            }
        }

        /* Save the new list to the registry. */
        write_failure = !put_reg_multi_sz(rkey, reg_jumplist_value, newlist);

        strbuf_free(oldlist);
        oldlist = newlist;
    }

    close_regkey(rkey);

    if (out && !write_failure)
        *out = strbuf_to_str(oldlist);
    else
        strbuf_free(oldlist);

    if (write_failure)
        return JUMPLISTREG_ERROR_VALUEWRITE_FAILURE;
    else
        return JUMPLISTREG_OK;
}

/* Adds a new entry to the jumplist entries in the registry. */
int add_to_jumplist_registry(const char *item)
{
    return transform_jumplist_registry(item, item, NULL);
}

/* Removes an item from the jumplist entries in the registry. */
int remove_from_jumplist_registry(const char *item)
{
    return transform_jumplist_registry(NULL, item, NULL);
}

/* Returns the jumplist entries from the registry. Caller must free
 * the returned pointer. */
char *get_jumplist_registry_entries (void)
{
    char *list_value;

    if (transform_jumplist_registry(NULL,NULL,&list_value) != JUMPLISTREG_OK) {
        list_value = snewn(2, char);
        *list_value = '\0';
        *(list_value + 1) = '\0';
    }
    return list_value;
}

/*
 * Recursively delete a registry key and everything under it.
 */
static void registry_recursive_remove(HKEY key)
{
    char *name;

    DWORD i = 0;
    while ((name = enum_regkey(key, i)) != NULL) {
        HKEY subkey = open_regkey_rw(key, name);
        if (subkey) {
            registry_recursive_remove(subkey);
            close_regkey(subkey);
        }
        del_regkey(key, name);
        sfree(name);
    }
}

void cleanup_all(void)
{
    /* KiTTY: readonly=yes - the store is not wiped (-cleanup refused) */
    if (kitty_store_readonly())
        return;

    /* ------------------------------------------------------------
     * Wipe out the random seed file, in all of its possible
     * locations.
     */
    access_random_seed(DEL);

    /* ------------------------------------------------------------
     * Ask Windows to delete any jump list information associated
     * with this installation of PuTTY.
     */
    clear_jumplist();

    /* KiTTY: a folder store - its files deleted, the registry not written */
    if (store_is_file()) {
        kitty_folder_store_cleanup();
        return;
    }

    /* ------------------------------------------------------------
     * Destroy all registry information associated with PuTTY.
     */

    /*
     * Open the main PuTTY registry key and remove everything in it.
     */
    HKEY key = open_regkey_rw(HKEY_CURRENT_USER, reg_base_buf);
    if (key) {
        registry_recursive_remove(key);
        close_regkey(key);
    }
    /*
     * KiTTY: remove the main key in use (KiClassName selects it), then its
     * parent when it has no other children. Never a fixed key: that is the
     * key of another copy.
     */
    {
        char *path = dupstr(reg_base_buf);
        char *child = strrchr(path, '\\');
        if (child) {
            *child++ = '\0';
            if ((key = open_regkey_rw(HKEY_CURRENT_USER, path)) != NULL) {
                char *name;
                del_regkey(key, child);
                name = enum_regkey(key, 0);
                close_regkey(key);
                if (name) {
                    sfree(name);
                } else {
                    char *pchild = strrchr(path, '\\');
                    if (pchild) {
                        *pchild++ = '\0';
                        if ((key = open_regkey_rw(HKEY_CURRENT_USER,
                                                  path)) != NULL) {
                            del_regkey(key, pchild);
                            close_regkey(key);
                        }
                    }
                }
            }
        }
        sfree(path);
    }
    /*
     * Now we're done.
     */
}
