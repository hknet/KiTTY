/*
 * kitty_storemove.c - Application > Migration > KiTTY++ Storage
 *
 * Two actions that move a whole store between the registry and a folder:
 *
 *   kitty_make_portable_copy   the store in use -> a folder the user picks:
 *                              kitty.exe and its companions, a kitty.ini with
 *                              every global and savemode=dir, sessions, named
 *                              proxies, host keys. The store in use is left
 *                              untouched.
 *   kitty_take_folder_store    a folder store -> the store in use: sessions,
 *                              named proxies, host keys and the globals of
 *                              its kitty.ini. The folder is left as it is.
 *
 * Sessions and proxies travel through the export bundle machinery
 * (kitty_exportbundle.c). A bundle file is written by the same save_open_settings
 * as a folder-store session file, so on the way out the bundle is written
 * straight into <folder>\Sessions and its files lose the bundle extension;
 * wrapped with the copy's master password they ARE the copy's session files,
 * unlockable by the salt+verifier minted here (or DPAPI when the user chose
 * "this PC only"). On the way in the folder's files are staged as a bundle in
 * a temporary folder, the store's master password opens them, and the store
 * in use re-protects them.
 *
 * The no-UI cores also serve the -portablecopy / -takefolder command-line
 * switches (windows/putty.c), which is how the harness drives them.
 */
#include <winsock2.h>   /* before windows.h: putty.h pulls it in further down */
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "putty.h"
#include "kitty_globalsettings.h"   /* the hive through the settings module */
#include "kitty.h"
#include "kitty_atomicfile.h"   /* kitty_write_file_whole: whole or not at all */
#include "kitty_params.h"
#include "kitty_win.h"
#include "kitty_winutil.h"
#include "kitty_storage.h"
#include "kitty_inifile.h"   /* kitty_store_readonly: readonly=yes */
#include "kitty_secretstore.h"
#include "kitty_storemove.h"
#include "kitty_mpw.h"
#include "kitty_b64.h"
#include "kitty_proxy.h"
#include "kitty_text.h"     /* the words the boxes show */
#include "kitty_inikeys.h"  /* KI_*: the kitty.ini key names */
#include "kitty_bridge.h"
#include "kitty_exportbundle.h"
#include "kitty_sessionpath.h"   /* session paths and file names (hknet/KiTTY#55) */
#include "kitty_sessorder.h"   /* the manual order travels with the sessions */
#include "kitty_migrate.h"       /* kitty_store_suffix_of */
#include "kitty_tools.h"         /* str_rtrim */
#include "kitty_oldwin.h"        /* paths and values read whole */
#include "kitty_store_acl.h"     /* the new store's folders: owner-only rights */

#define KSM_INI       "kitty.ini"
/* the bundle extension follows the store's fileextension setting */
#define KSM_BUNDLE_EXT (FileExtension[0] ? FileExtension : ".ktx")

/* Keys that describe WHERE a store lives, never what is in it: they are
 * generated for the copy (savemode=dir) or belong to the store in use. */
static int ksm_layout_key(const char *name)
{
    static const char *const skip[] = {
        KI_SAVEMODE, KI_CONFIGDIR, KI_BROWSEDIRECTORY, KI_KICLASSNAME, KI_SAV,
        KI_CONF, KI_READONLY, KI_PORTABLEPASSWORDPROTECTION,
        /* the folder store's master password hash: its own state holds
         * the value (Security\\MasterPwTarget) */
        KI_MASTERPASSWORDMEMORY, KI_MASTERPASSWORDTIME,
        /* KiTTY (hknet/KiTTY#56): where this store keeps its sessions and
         * host keys - a copy keeps its own beside its kitty.ini */
        KI_SESSIONS, KI_SSHHOSTKEYS, NULL
    };
    int i;
    for (i = 0; skip[i]; i++)
        if (!_stricmp(name, skip[i])) return 1;
    return 0;
}

/* The kitty.ini sections besides [KiTTY]. [ConfigBox] and [Launcher] are
 * param sections: read with ReadParameterN, written with WriteParameter (the
 * hive in registry mode). The others live in the file only, whatever the
 * save mode. */
static const char *const ksm_param_sections[] = {
    KI_SECTION_CONFIGBOX, KI_SECTION_LAUNCHER, KI_SECTION_PRINT,
    KI_SECTION_FONTFALLBACK, NULL
};
static const char *const ksm_file_sections[] = {
    KI_SECTION_SHORTCUTS, KI_SECTION_AGENT, NULL
};

/* [KiTTY] keys read from kitty.ini only, whatever the save mode
 * (tools/check-store-pairs.py lists them). Through WriteParameter a move
 * into registry mode put them in the hive, where nothing reads them. They
 * stay in the kitty.ini they come from. */
static int ksm_file_only_key(const char *name)
{
    static const char *const keys[] = {
        KI_FILEEXTENSION, KI_FILEEXTENSIONAPPLIED, KI_HOSTKEYEXTENSION,
        KI_HOSTKEYEXTENSIONAPPLIED, KI_SESSIONSUFFIX, KI_KEYSUFFIX,
        KI_PUTTYCONFMIGRATED, KI_RESTRICTACL, NULL
    };
    int i;
    for (i = 0; keys[i]; i++)
        if (!_stricmp(name, keys[i])) return 1;
    return 0;
}

/* The folder as the message boxes show it: in full. The folder dialog
 * returns the 8.3 short form of a path longer than MAX_PATH. The copy and
 * the take keep using that form. sfree the result. */
static char *ksm_shown_dir(const char *dir)
{
    char *full = (dir && *dir) ? kitty_long_path_dup(dir) : NULL;
    return full ? full : dupstr(dir ? dir : "");
}

static void ksm_wipe(char **p)
{
    if (*p) { smemclr(*p, strlen(*p)); free(*p); *p = NULL; }
}

static int ksm_dir_exists(const char *path)
{
    DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

static int ksm_file_exists(const char *path)
{
    DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

static void ksm_trim_slashes(char *dir)
{
    while (strlen(dir) > 3 && dir[strlen(dir) - 1] == '\\')
        dir[strlen(dir) - 1] = '\0';
}

/* Writability is PROBED with a real file, never judged by the path: a
 * per-user install under Program Files is writable, a synced folder with a
 * deny ACL is not, and only the file system knows which is which. */
static int ksm_probe_writable(const char *dir)
{
    char *path = dupprintf("%s\\kitty-write-probe-%lu.tmp", dir,
                           (unsigned long)GetCurrentProcessId());
    HANDLE h = CreateFileA(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE,
                           NULL);
    sfree(path);
    if (h == INVALID_HANDLE_VALUE) return 0;
    CloseHandle(h);
    return 1;
}

/* One text value as a store file: value + newline, the format
 * portable_write_text_file uses for the store in use. */
static int ksm_write_text(const char *dir, const char *name, const char *val)
{
    char *m = ksf_munge(name);
    char *path = dupprintf("%s\\%s", dir, m);
    char *body = dupcat(val ? val : "", "\n");
    int ok = kitty_write_file_whole(path, body, strlen(body));   /* whole or not at all */
    smemclr(body, strlen(body));
    sfree(body);
    sfree(path);
    sfree(m);
    return ok;
}

static char *ksm_read_text(const char *path)          /* snewn'd or NULL */
{
    FILE *fp = fopen(path, "rb");
    long len;
    char *buf;
    if (!fp) return NULL;
    if (fseek(fp, 0, SEEK_END) || (len = ftell(fp)) < 0 ||
        fseek(fp, 0, SEEK_SET)) { fclose(fp); return NULL; }
    buf = snewn(len + 1, char);
    if (fread(buf, 1, len, fp) != (size_t)len) { sfree(buf); buf = NULL; }
    else {
        while (len > 0 && (buf[len-1] == '\n' || buf[len-1] == '\r')) len--;
        buf[len] = '\0';
    }
    fclose(fp);
    return buf;
}

/* Every plain file of a folder, through a callback. */
typedef void (*ksm_file_fn)(const char *dir, const char *name, void *ctx);
static void ksm_each_file(const char *dir, ksm_file_fn fn, void *ctx)
{
    char *pat = dupprintf("%s\\*", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            fn(dir, fd.cFileName, ctx);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    sfree(pat);
}

static void ksm_delete_file_cb(const char *dir, const char *name, void *ctx)
{
    char *p = dupprintf("%s\\%s", dir, name);
    (void)ctx;
    DeleteFileA(p);
    sfree(p);
}

/* KiTTY (hknet/KiTTY#56): a folder store's own description of where it keeps
 * things - its kitty.ini [KiTTY] key, else its putty.conf (classic KiTTY's),
 * else `dflt` beside it. A relative path is taken from the store's folder.
 * snewn'd. */
static char *ksm_source_value(const char *dir, const char *inikey,
                              const char *confkey)
{
    char *ini = dupprintf("%s\\" KSM_INI, dir), *v = NULL;
    /* both read whole: a value cut at 519 bytes, or the tail of a long
     * putty.conf line read as a line of its own, named another folder */
    if (ksm_file_exists(ini))
        v = kitty_profile_string_dup(INIT_SECTION, inikey, NULL, ini);
    sfree(ini);
    if (!v) {
        char *pc = dupprintf("%s\\putty.conf", dir);
        char *text = ksm_read_text(pc), *line, *next;
        size_t kl = strlen(confkey);
        for (line = text; line && *line && !v; line = next) {
            next = strchr(line, '\n');
            if (next) *next++ = '\0';
            else next = line + strlen(line);
            if (!_strnicmp(line, confkey, kl) && line[kl] == '=') {
                v = dupstr(line + kl + 1);
                str_rtrim(v, " \n\r\t");
                if (!v[0]) { sfree(v); v = NULL; }
            }
        }
        sfree(text);
        sfree(pc);
    }
    return v;                           /* NULL: the store does not state it */
}

static char *ksm_source_path(const char *dir, const char *inikey,
                             const char *confkey, const char *dflt)
{
    char *v = ksm_source_value(dir, inikey, confkey);
    if (!v)
        return dupprintf("%s\\%s", dir, dflt);
    str_rtrim(v, " \t\\");
    if (v[0] == '\\' || (v[0] && v[1] == ':')) {
        if (strlen(v) == 2 && v[1] == ':') {   /* "C:" means drive C:'s root */
            char *r = dupcat(v, "\\");
            sfree(v);
            return r;
        }
        return v;
    }
    {
        char *r = dupprintf("%s\\%s", dir, v);
        sfree(v);
        return r;
    }
}

/* ---- host keys ------------------------------------------------------- */

/* Registry hive in use -> <dst>\SshHostKeys\<munged name>. */
static int ksm_hostkeys_to_dir(const char *dst, int *fail)
{
    HKEY k;
    char *dir = dupprintf("%s\\SshHostKeys", dst);
    int n = 0;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, kitty_reg_hostkeys(), 0,
                      KEY_READ, &k) == ERROR_SUCCESS) {
        DWORD i = 0;
        kitty_store_acl_mkdir(dir);
        for (;;) {
            char name[16384];
            DWORD nlen = sizeof(name), type, vlen = 0;
            LONG r = RegEnumValueA(k, i, name, &nlen, NULL, &type, NULL, &vlen);
            if (r == ERROR_NO_MORE_ITEMS) break;
            i++;
            if (r != ERROR_SUCCESS || type != REG_SZ) continue;
            {
                char *val = snewn(vlen + 1, char);
                DWORD vl2 = vlen;
                if (RegQueryValueExA(k, name, NULL, NULL, (BYTE *)val, &vl2)
                        == ERROR_SUCCESS) {
                    val[vl2] = '\0';
                    if (ksm_write_text(dir, name, val)) n++; else (*fail)++;
                } else (*fail)++;
                sfree(val);
            }
        }
        RegCloseKey(k);
    }
    sfree(dir);
    return n;
}

/* Folder store in use: <root>\SshHostKeys\ files copied as they are. */
static void ksm_copy_file_cb(const char *dir, const char *name, void *ctx)
{
    struct { const char *to; int *n; int *fail; } *c = ctx;
    char *a = dupprintf("%s\\%s", dir, name);
    char *b = dupprintf("%s\\%s", c->to, name);
    if (CopyFileA(a, b, FALSE)) (*c->n)++; else (*c->fail)++;
    sfree(a);
    sfree(b);
}
static int ksm_copy_dir_files(const char *from, const char *to, int *fail)
{
    struct { const char *to; int *n; int *fail; } c;
    int n = 0;
    c.to = to; c.n = &n; c.fail = fail;
    if (ksm_dir_exists(from)) {
        CreateDirectoryA(to, NULL);
        ksm_each_file(from, ksm_copy_file_cb, &c);
    }
    return n;
}

/* <src>\SshHostKeys\* -> the store in use: registry values or folder-store
 * files (kitty_hostkey_value_put). */
static int ksm_hostkeys_from_dir(const char *src, int *fail)
{
    /* KiTTY (hknet/KiTTY#56): the folder the store records for them,
     * and the ending its host-key file names carry. */
    char *dir = ksm_source_path(src, KI_SSHHOSTKEYS, "SshHostKeys", "SshHostKeys");
    /* hostkeyextension (old KiTTY's key, a dot put in front if missing),
     * else 0.85.1.13's keysuffix, else putty.conf's keysuffix= */
    char *keysuf = ksm_source_value(src, KI_HOSTKEYEXTENSION, "\001");
    if (keysuf) {
        char dotted[64];
        snprintf(dotted, sizeof(dotted), "%s", keysuf);
        kitty_ext_dot(dotted, sizeof(dotted));
        sfree(keysuf);
        keysuf = dupstr(dotted);
    } else
        keysuf = ksm_source_value(src, KI_KEYSUFFIX, "keysuffix");
    char *pat = dupprintf("%s\\*", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    int n = 0;
    if (h != INVALID_HANDLE_VALUE) {
        do {
            char *path, *val, *name;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            path = dupprintf("%s\\%s", dir, fd.cFileName);
            val = ksm_read_text(path);
            sfree(path);
            if (!val) { (*fail)++; continue; }
            {
                char *fname = dupstr(fd.cFileName);
                ksp_strip_suffix(fname, keysuf ? keysuf : "");
                name = ksf_unmunge(fname);
                sfree(fname);
            }
            if (kitty_hostkey_value_put(name, val)) n++;
            else (*fail)++;
            sfree(name);
            sfree(val);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    sfree(keysuf);
    sfree(pat);
    sfree(dir);
    return n;
}

/* ---- globals --------------------------------------------------------- */

/* Every "key=value" pair of one section of an ini file, through a callback
 * (the settings module reads the section whole). */
typedef void (*ksm_pair_fn)(const char *key, const char *val, void *ctx);
static void ksm_walk_section(const char *ini, const char *section,
                             ksm_pair_fn fn, void *ctx)
{
    kitty_settings_file_section_walk(ini, section, fn, ctx);
}

struct ksm_ini_copy {
    const char *dst, *section;
    int *n, *fail, skip_layout, only_missing;
};
static void ksm_copy_pair(const char *key, const char *val, void *vctx)
{
    struct ksm_ini_copy *c = (struct ksm_ini_copy *)vctx;
    char have[4];
    if (c->skip_layout && ksm_layout_key(key)) return;
    if (c->only_missing &&
        kitty_settings_file_get(c->dst, c->section, key, have, sizeof(have)) > 0)
        return;                                 /* the registry value won */
    /* store-pairs: write file Shortcuts * - ksm_globals_from_ini: a file-only section into the kitty.ini in use */
    /* store-pairs: write file Agent * - ksm_globals_from_ini: a file-only section into the kitty.ini in use */
    if (kitty_settings_file_write(c->dst, c->section, key, val) == 1) (*c->n)++;
    else (*c->fail)++;
}

/* Every registry setting of [ConfigBox] and [Launcher]. The hive is flat
 * (WriteParameter drops the section): a copy into a kitty.ini looks up a hive
 * value's section here, [KiTTY] when it is not listed.
 * tools/check-store-pairs.py fails the build when this list and the
 * [ConfigBox] / [Launcher] keys the code keeps in the registry differ. */
static const struct { const char *section, *key; } ksm_section_keys[] = {
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_ANIMATE },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_APPLICATIONPANEL },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_CATEGORYEXPAND },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_COLLAPSED },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_CONFIRMDELETE },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_DBLCLICK },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_DEFAULTSETTINGS },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_FILTER },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_FIXEDSIZEWINDOW },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_FOLDERNAVIGATION },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_HEIGHT },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_LOADLASTSESSION },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_NOEXIT },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_PROXYSELECTION },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_QUICKSERIALSPEED },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_RLOGIN },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_SUPDUP },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_SWITCHPAINT },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_WINDOWHEIGHT },
    { KI_SECTION_CONFIGBOX, KI_CONFIGBOX_WINDOWWIDTH },
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_ALREADYRUNCHECK },
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_CLASSNAME },
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_DBLCLICK },
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_EXITWITHWORKPLACE },
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_GLOBALHOTKEY },
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_NOTICESECONDS },
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_RELOAD },
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_TRAYQUICKSERIAL },
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_UNHIDEAFTER },
};
static const char *ksm_section_of(const char *name)
{
    size_t i;
    for (i = 0; i < lenof(ksm_section_keys); i++)
        if (!_stricmp(ksm_section_keys[i].key, name))
            return ksm_section_keys[i].section;
    return INIT_SECTION;
}

/* One value of a sectioned section's own registry subkey ([Print],
 * [FontFallback]: kitty_settings_section_subkey) into that section of the
 * copy's kitty.ini (ksm_globals_to_ini). */
struct ksm_sub_copy { const char *dst, *section, *path; int *n, *fail; };
static int ksm_sub_copy_one(const char *name, void *ctx)
{
    struct ksm_sub_copy *c = (struct ksm_sub_copy *)ctx;
    DWORD type = 0, len = 0;
    char *val = kitty_settings_reg_stored_dup_at(c->path, name, &type, &len);
    if (!val) { (*c->fail)++; return 1; }
    if (type == REG_SZ) {
        if (kitty_settings_file_write(c->dst, c->section, name, val) == 1)
            (*c->n)++;
        else
            (*c->fail)++;
    }
    free(val);
    return 1;
}

/* Registry hive in use + kitty.ini in use -> <dst ini>. The registry wins
 * where both hold a key, as it does for the running copy (ReadParameterN).
 * In folder mode the store in use IS a kitty.ini, so its [KiTTY] section is
 * copied as a whole. */
/* One value of the hive's base key into kitty.ini's sections (ksm_globals_to_ini):
 * strings only, the window layout's keys left out. */
struct ksm_reg_copy { const char *dst; int *n; int *fail; };
static int ksm_reg_copy_one(const char *name, void *ctx)
{
    struct ksm_reg_copy *c = (struct ksm_reg_copy *)ctx;
    DWORD type = 0, len = 0;
    char *val = kitty_settings_reg_stored_dup_at(kitty_registry_base(), name,
                                                 &type, &len);
    if (!val) { (*c->fail)++; return 1; }
    if (type == REG_SZ && !ksm_layout_key(name)) {
        if (kitty_settings_file_write(c->dst, ksm_section_of(name), name, val) == 1)
            (*c->n)++;
        else
            (*c->fail)++;
    }
    free(val);
    return 1;
}

static int ksm_globals_to_ini(const char *dst, int *fail)
{
    int n = 0, i;
    const char *cur = GetKittyIniFile();
    struct ksm_ini_copy c = { dst, INIT_SECTION, &n, fail, 1, 0 };
    if (GetIniFileFlag() != SAVEMODE_DIR) {
        /* every value of the hive's base key through the settings module,
         * each whole */
        struct ksm_reg_copy rc = { dst, &n, fail };
        kitty_settings_reg_names_at(kitty_registry_base(), ksm_reg_copy_one, &rc);
        /* the sectioned sections' subkeys, each into its section */
        for (i = 0; ksm_param_sections[i]; i++) {
            const char *sub = kitty_settings_section_subkey(ksm_param_sections[i]);
            struct ksm_sub_copy sc = { dst, sub, NULL, &n, fail };
            char *path;
            if (!sub)
                continue;
            path = dupprintf("%s\\%s", kitty_registry_base(), sub);
            sc.path = path;
            /* store-pairs: read param Print * - ksm_globals_to_ini: the section's registry subkey into the copy */
            /* store-pairs: read param FontFallback * - ksm_globals_to_ini: the section's registry subkey into the copy */
            kitty_settings_reg_names_at(path, ksm_sub_copy_one, &sc);
            sfree(path);
        }
        c.only_missing = 1;
    }
    if (cur && cur[0] && ksm_file_exists(cur)) {
        int reg = c.only_missing;
        ksm_walk_section(cur, INIT_SECTION, ksm_copy_pair, &c);
        c.skip_layout = 0;
        /* [ConfigBox] and [Launcher] as the file has them, where the hive
         * held none (the hive's went to their section above, ksm_section_of) */
        for (i = 0; ksm_param_sections[i]; i++) {
            c.section = ksm_param_sections[i];
            c.only_missing = reg;
            ksm_walk_section(cur, c.section, ksm_copy_pair, &c);
        }
        c.only_missing = 0;
        for (i = 0; ksm_file_sections[i]; i++) {
            c.section = ksm_file_sections[i];
            ksm_walk_section(cur, c.section, ksm_copy_pair, &c);
        }
    }
    return n;
}

struct ksm_param_copy { const char *section; int *n; int *fail; };
static void ksm_param_pair(const char *key, const char *val, void *vctx)
{
    struct ksm_param_copy *c = (struct ksm_param_copy *)vctx;
    char *v;
    if (!strcmp(c->section, INIT_SECTION) &&
        (ksm_layout_key(key) || ksm_file_only_key(key))) return;
    /* [Launcher] dblclick and noticeseconds of a store from 0.85.1.19-beta
     * or older: their names now (kitty_startup.c LauncherKeysRename). Under
     * the old names they were one hive value with [ConfigBox] dblclick and
     * [KiTTY] noticeseconds. */
    /* kitty.ini only (an administrator's lock, KITTY-INI.md): a take does
     * not carry it into the registry */
    if (!stricmp(c->section, KI_SECTION_CONFIGBOX) &&
        !stricmp(key, KI_CONFIGBOX_APPLICATIONSETTINGS)) return;
    if (!stricmp(c->section, KI_SECTION_LAUNCHER)) {
        if (!stricmp(key, "dblclick")) key = KI_LAUNCHER_DBLCLICK;
        else if (!stricmp(key, "noticeseconds")) key = KI_LAUNCHER_NOTICESECONDS;
    }
    v = dupstr(val);                    /* whole: it was cut at 8 KB */
    /* store-pairs: write param KiTTY *
     *   !KI_SAVEMODE !KI_CONFIGDIR !KI_BROWSEDIRECTORY !KI_KICLASSNAME !KI_SAV
     *   !KI_CONF !KI_READONLY !KI_PORTABLEPASSWORDPROTECTION !KI_SESSIONS
     *   !KI_MASTERPASSWORDMEMORY !KI_MASTERPASSWORDTIME
     *   !KI_SSHHOSTKEYS !KI_FILEEXTENSION !KI_FILEEXTENSIONAPPLIED
     *   !KI_HOSTKEYEXTENSION !KI_HOSTKEYEXTENSIONAPPLIED !KI_SESSIONSUFFIX
     *   !KI_KEYSUFFIX !KI_PUTTYCONFMIGRATED !KI_RESTRICTACL
     *   - a store move into the store in use: every [KiTTY] key of the source
     *   but the layout keys (ksm_layout_key) and the file-only keys
     *   (ksm_file_only_key) */
    /* store-pairs: write param ConfigBox * !KI_CONFIGBOX_APPLICATIONSETTINGS - a store move into the store in use (ksm_param_sections). applicationsettings is kitty.ini only */
    /* store-pairs: write param Launcher * !dblclick !noticeseconds - a store move into the store in use (ksm_param_sections). The old names are written under the new ones */
    /* store-pairs: write param Print * - a store move into the store in use (ksm_param_sections): the section's own registry subkey */
    /* store-pairs: write param FontFallback * - a store move into the store in use (ksm_param_sections): the section's own registry subkey */
    if (WriteParameter(c->section, key, v)) (*c->n)++;
    else (*c->fail)++;
    sfree(v);
}

/* <src ini> -> the store in use: [KiTTY], [ConfigBox] and [Launcher] via
 * WriteParameter (the hive in registry mode), the file-only sections into
 * the kitty.ini in use. */
static int ksm_globals_from_ini(const char *src, int *fail)
{
    int n = 0, i;
    /* conf=no: nothing goes into the kitty.ini in use */
    const char *cur = kitty_inifile_noconf_blocks() ? NULL : GetKittyIniFile();
    struct ksm_param_copy pc = { INIT_SECTION, &n, fail };
    struct ksm_ini_copy fc = { cur, NULL, &n, fail, 0, 0 };
    ksm_walk_section(src, INIT_SECTION, ksm_param_pair, &pc);
    /* restrictacl is kitty.ini only (read before the store is open): a set
     * one goes into the kitty.ini in use, never over a value there */
    if (cur && cur[0]) {
        char *ra = kitty_read_ini_dup(src, INIT_SECTION, KI_RESTRICTACL);
        char *have = kitty_read_ini_dup(cur, INIT_SECTION, KI_RESTRICTACL);
        if (ra && ra[0] && !have) {
            if (kitty_settings_file_write(cur, INIT_SECTION, KI_RESTRICTACL, ra) == 1) n++;
            else (*fail)++;
        }
        sfree(ra);
        sfree(have);
    }
    for (i = 0; ksm_param_sections[i]; i++) {
        pc.section = ksm_param_sections[i];
        ksm_walk_section(src, pc.section, ksm_param_pair, &pc);
    }
    if (cur && cur[0]) {
        for (i = 0; ksm_file_sections[i]; i++) {
            fc.section = ksm_file_sections[i];
            ksm_walk_section(src, fc.section, ksm_copy_pair, &fc);
        }
    }
    return n;
}

/* ---- program files --------------------------------------------------- */

static const char *const ksm_companions[] = {
    "kageant.exe", "kittygen.exe", "kittygen-cli.exe", "klink.exe",
    "kscp.exe", "ksftp.exe", "kitty.chm", NULL
};

static void ksm_own_kscp_check(const char *ini, const char *exe, char *val);

/* The kscp path of the copy: a path to the companion the copy brings
 * along (kscp.exe of the program folder this kitty.exe runs from) is
 * removed - none means "beside kitty.exe", the copy's own kscp. Kept, it
 * started the source's kscp, from a folder the copy may never see again
 * (C:\Program Files\... of an installed KiTTY++). A kscp kept anywhere
 * else stays as it is, and so do the WinSCP, FileZilla and ZModem paths:
 * WinSCP and FileZilla are searched for a run when their file is missing,
 * and nothing could guess where rz/sz live. */
static void ksm_own_kscp_path(const char *ini)
{
    char *exe, *val;
    /* both whole: compared, never cut */
    if ((exe = kitty_module_dir_dup(NULL)) == NULL) return;
    if ((val = kitty_profile_string_dup(INIT_SECTION, KI_PSCPPATH, NULL, ini)) == NULL) {
        sfree(exe);
        return;
    }
    ksm_own_kscp_check(ini, exe, val);
    sfree(val);
    sfree(exe);
}

/* ksm_own_kscp_path's test on the program folder and the stored value
 * (both whole; val is changed in place). */
static void ksm_own_kscp_check(const char *ini, const char *exe, char *val)
{
    char *bs, *v, *e;
    int i;
    v = val;
    if (*v == '"') {                     /* a quoted path */
        v++;
        e = strchr(v, '"');
        if (e) *e = '\0';
    }
    for (e = v; *e; e++)
        if (*e == '/') *e = '\\';
    bs = strrchr(v, '\\');
    if (!bs) return;
    *bs = '\0';
    if (_stricmp(v, exe)) return;
    for (i = 0; ksm_companions[i]; i++)
        if (!_stricmp(bs + 1, ksm_companions[i])) {
            kitty_settings_file_del(ini, INIT_SECTION, KI_PSCPPATH);
            return;
        }
}

static int ksm_copy_programs(const char *dst, int *fail)
{
    const char *const *companions = ksm_companions;
    char *exe, *bs;
    int n = 0, i;
    /* whole: a cut path copied another program, from another folder */
    if ((exe = kitty_module_path_dup(NULL)) == NULL) { (*fail)++; return 0; }
    bs = strrchr(exe, '\\');
    if (!bs) { sfree(exe); (*fail)++; return 0; }
    {
        char *to = dupprintf("%s\\%s", dst, bs + 1);
        if (CopyFileA(exe, to, FALSE)) n++; else (*fail)++;
        sfree(to);
    }
    *bs = '\0';
    for (i = 0; companions[i]; i++) {
        char *from = dupprintf("%s\\%s", exe, companions[i]);
        char *to = dupprintf("%s\\%s", dst, companions[i]);
        if (ksm_file_exists(from)) {
            if (CopyFileA(from, to, FALSE)) n++; else (*fail)++;
        }
        sfree(from);
        sfree(to);
    }
    sfree(exe);
    return n;
}

/* ---- bundle <-> folder-store layout ---------------------------------- */

/* The bundle just written into <dir>\Sessions: strip the bundle extension so
 * each file is a session of the copy, and lift Proxies\ one level up, where
 * the folder store keeps them. */
/* Create the directories of `rel` (a file path below `base`), mkdir -p. */
static void ksm_make_dirs(const char *base, const char *rel)
{
    char *p = dupprintf("%s\\%s", base, rel), *q;
    for (q = p + strlen(base) + 1; (q = strchr(q, '\\')) != NULL; q++) {
        *q = '\0';
        CreateDirectoryA(p, NULL);
        *q = '\\';
    }
    sfree(p);
}

/* KiTTY (hknet/KiTTY#55): a bundle file carries the session's whole
 * identity, folder path included ("Linux%5Cweb%5Csrv01.ktx"); in the copy it
 * becomes the folder store's own layout, Sessions\Linux\web\srv01 - every
 * component escaped, the session file suffix in force appended. A file that
 * cannot be put there counts as a failure (ctx: the int failure count). */
static void ksm_strip_ext_cb(const char *dir, const char *name, void *ctx)
{
    size_t l = strlen(name), e = strlen(KSM_BUNDLE_EXT);
    int *fail = (int *)ctx;
    if (l > e && !_stricmp(name + l - e, KSM_BUNDLE_EXT)) {
        char *stem = dupprintf("%.*s", (int)(l - e), name);
        char *ident = ksf_unmunge(stem);
        char *rel = ksp_path_to_relfile(ident, kitty_session_suffix());
        char *a = dupprintf("%s\\%s", dir, name);
        char *b = dupprintf("%s\\%s", dir, rel[0] ? rel : stem);
        ksm_make_dirs(dir, rel[0] ? rel : stem);
        if (!MoveFileExA(a, b, MOVEFILE_REPLACE_EXISTING) && fail)
            (*fail)++;
        sfree(a);
        sfree(b);
        sfree(rel);
        sfree(ident);
        sfree(stem);
    }
}
/* ctx: where to and the failure count - a proxy that did not move used to
 * show only as a lower number in the box */
struct ksm_move_ctx {
    const char *to;
    int *fail;
};
static void ksm_move_file_cb(const char *dir, const char *name, void *ctx)
{
    struct ksm_move_ctx *mc = (struct ksm_move_ctx *)ctx;
    char *a = dupprintf("%s\\%s", dir, name);
    char *b = dupprintf("%s\\%s", mc->to, name);
    if (!MoveFileExA(a, b, MOVEFILE_REPLACE_EXISTING) && mc->fail)
        (*mc->fail)++;
    sfree(a);
    sfree(b);
}
static void ksm_bundle_to_store_layout(const char *dir, int *fail)
{
    char *sess = dupprintf("%s\\Sessions", dir);
    char *from = dupprintf("%s\\Sessions\\Proxies", dir);
    char *to = dupprintf("%s\\Proxies", dir);
    ksm_each_file(sess, ksm_strip_ext_cb, fail);
    if (ksm_dir_exists(from)) {
        struct ksm_move_ctx mc;
        mc.to = to;
        mc.fail = fail;
        kitty_store_acl_mkdir(to);
        ksm_each_file(from, ksm_move_file_cb, &mc);
        RemoveDirectoryA(from);
    }
    sfree(to);
    sfree(from);
    sfree(sess);
}

/* The reverse: stage the folder store as a bundle in a temporary folder -
 * sessions with the bundle extension, proxies beneath them. */
/* KiTTY (hknet/KiTTY#55, #56): the folder store's whole tree, not its top
 * level only. A file below Sessions\Linux\web is the session
 * Linux\web\<name>, the store's own suffix taken off; it is staged as one
 * flat bundle file carrying that identity. Dot-files and dot-folders (a Git
 * checkout's), junctions, and files that are not sessions are left out, as
 * the folder store's own listing leaves them out. Two files that give the
 * same session (`srv01` and `srv01.ktx` with the suffix .ktx) stage the
 * first one found; each further one is left out and listed in `dups` (one
 * relative path per line), counted in *ndup. */
#define KSM_STAGE_MAXDEPTH 24
struct ksm_stage_ctx {
    const char *stage, *suffix;
    strbuf *dups;               /* NULL = not wanted */
    int ndup;
    int nfail;                  /* could not be staged: not taken */
};
static void ksm_stage_walk(const char *dir, const char *rel, int depth,
                           struct ksm_stage_ctx *sc)
{
    char *pat = dupprintf("%s\\*", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    sfree(pat);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        char *full, *r;
        if (fd.cFileName[0] == '.')
            continue;
        if ((fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
            (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            continue;
        full = dupprintf("%s\\%s", dir, fd.cFileName);
        r = rel[0] ? dupprintf("%s\\%s", rel, fd.cFileName) : dupstr(fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            if (depth < KSM_STAGE_MAXDEPTH)
                ksm_stage_walk(full, r, depth + 1, sc);
        } else if (ksp_file_is_session(full)) {
            char *ident = ksp_import_name(r, sc->suffix);
            char *m = ksp_component_munge(ident);
            char *b = dupprintf("%s\\%s%s", sc->stage, m, KSM_BUNDLE_EXT);
            if (!CopyFileA(full, b, TRUE)) {
                if (GetLastError() == ERROR_FILE_EXISTS) {
                    sc->ndup++;
                    if (sc->dups) {
                        if (sc->dups->len)
                            put_byte(sc->dups, '\n');
                        put_dataz(sc->dups, r);
                    }
                } else {
                    /* it used to drop out without a count */
                    sc->nfail++;
                }
            }
            sfree(b);
            sfree(m);
            sfree(ident);
        }
        sfree(r);
        sfree(full);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}
/* snewn'd or NULL. dups / ndup: see ksm_stage_walk; NULL = not wanted.
 * *nfail: sessions and proxies that could not be staged; NULL = not wanted. */
static char *ksm_stage_folder_store(const char *dir, strbuf *dups, int *ndup,
                                    int *nfail)
{
    char *tmp;
    char *stage, *sess, *prox, *sprox;
    int nf = 0;
    if (ndup) *ndup = 0;
    /* %TEMP% whole: a TEMP too long for the old buffer left it unfilled,
     * and whatever it held became the folder emptied below */
    if ((tmp = kitty_temp_path_dup()) == NULL) return NULL;
    ksm_trim_slashes(tmp);
    stage = dupprintf("%s\\kitty-take-%lu", tmp,
                      (unsigned long)GetCurrentProcessId());
    sfree(tmp);
    sprox = dupprintf("%s\\Proxies", stage);
    if (!CreateDirectoryA(stage, NULL) &&
        GetLastError() != ERROR_ALREADY_EXISTS) {
        sfree(sprox); sfree(stage); return NULL;
    }
    /* empty, so that a file already there is never taken for a second one
     * of the same session */
    ksm_each_file(stage, ksm_delete_file_cb, NULL);
    /* KiTTY (hknet/KiTTY#56): where that store records its sessions. */
    sess = ksm_source_path(dir, KI_SESSIONS, "Sessions", "Sessions");
    prox = dupprintf("%s\\Proxies", dir);
    if (ksm_dir_exists(sess)) {
        struct ksm_stage_ctx sc;
        char *suffix = kitty_store_suffix_of(dir);
        sc.stage = stage;
        sc.suffix = suffix;
        sc.dups = dups;
        sc.ndup = 0;
        sc.nfail = 0;
        ksm_stage_walk(sess, "", 0, &sc);
        if (ndup) *ndup = sc.ndup;
        nf += sc.nfail;
        sfree(suffix);
    }
    if (ksm_dir_exists(prox))
        ksm_copy_dir_files(prox, sprox, &nf);
    if (nfail) *nfail = nf;
    sfree(prox);
    sfree(sess);
    sfree(sprox);
    return stage;
}
static void ksm_unstage(char *stage)
{
    char *sprox;
    if (!stage) return;
    sprox = dupprintf("%s\\Proxies", stage);
    ksm_each_file(sprox, ksm_delete_file_cb, NULL);
    RemoveDirectoryA(sprox);
    ksm_each_file(stage, ksm_delete_file_cb, NULL);
    RemoveDirectoryA(stage);
    sfree(sprox);
    sfree(stage);
}

/* KDF + verifier for the copy, so that it unlocks with the password its
 * sessions were wrapped with - and prompts for it only from then on. The
 * KDF is the one the export wrote the copy's passwords with (bkdf), so they
 * open with the store key. A copy without passwords gets a new one. The
 * verifier is self-contained (it holds the KDF). MasterPwSalt holds the
 * tag again. */
static int ksm_mint_master_state(const char *dir, const char *pass,
                                 const kmpw_kdf *bkdf,
                                 const unsigned char *bkey)
{
    unsigned char key[KITTY_MPW_DERIVED_LEN];
    kmpw_kdf kdf;
    char *sec = dupprintf("%s\\Security", dir);
    char *sb, *vb = NULL, *m1;
    int ok = 0;
    unsigned tms = KMPW_NEW_MS;        /* the bundle's time per unlock */
    kitty_store_acl_mkdir(sec);
    if (bkdf) {
        kdf = *bkdf;
        memcpy(key, bkey, sizeof(key));
    } else {
        /* a new store: the master password setting */
        unsigned mem;
        kitty_mpw_new_store_cost(&mem, &tms);
        if (!kitty_mpw_new_kdf(pass, mem, tms, &kdf, key)) {
            sfree(sec);
            return 0;
        }
    }
    sb = kmpw_kdf_to_b64(&kdf);
    m1 = kitty_mpw_protect(kitty_mpw_verify_token(), key);
    if (m1) {
        vb = kmpw_value_compose2(m1, &kdf);
        smemclr(m1, strlen(m1));
        sfree(m1);
    }
    if (sb && vb)
        ok = ksm_write_text(sec, "MasterPwVerifier", vb) &&
             ksm_write_text(sec, "MasterPwSalt", sb);
    if (ok) {
        /* the value the copy was set to: a move compares to it */
        char t[32];
        snprintf(t, sizeof(t), "%u,%u", kdf.mem, tms);
        ok = ksm_write_text(sec, "MasterPwTarget", t);
    }
    if (sb) free(sb);
    if (vb) free(vb);
    smemclr(key, sizeof(key));
    smemclr(&kdf, sizeof(kdf));
    sfree(sec);
    return ok;
}

/* ---- the cores ------------------------------------------------------- */

int kitty_portable_copy_core(const char *dir, const char *pw, int dpapi,
                             struct ksm_result *r, char **msgp)
{
    char *sessdir = dupprintf("%s\\Sessions", dir);
    char *ini = dupprintf("%s\\" KSM_INI, dir);
    char *skips = NULL, *shown;
    /* the KDF and key the copy's passwords were wrapped with */
    kmpw_kdf bkdf;
    unsigned char bkey[KITTY_MPW_DERIVED_LEN];
    int have_bkey = 0;
    /* the summary grows as it needs: it holds the folder and the lists of
     * what was left out, and a fixed 2048 bytes cut it */
    strbuf *msg = strbuf_new();
    memset(r, 0, sizeof(*r));
    *msgp = NULL;

    /* KiTTY (hknet/KiTTY#55): a session file where another session needs a
     * folder (`foo` and `foo\bar`, no suffix) cannot be laid out; refuse
     * before anything is written rather than copy half the sessions. */
    {
        struct sesslist sl;
        char *blk;
        get_sesslist(&sl, true);
        blk = ksp_layout_blocker(sl.sessions, sl.nsessions, kitty_session_suffix());
        get_sesslist(&sl, false);
        if (blk) {
            char *why = dupprintf(KT_SP_PATH_BLOCKED, blk);
            char *shown = ksm_shown_dir(dir);
            put_fmt(msg, KT_STOREMOVE_COPY_BLOCKED, shown, why);
            sfree(shown);
            sfree(why);
            sfree(blk);
            sfree(sessdir);
            sfree(ini);
            *msgp = strbuf_to_str(msg);
            return ++r->fail;
        }
    }

    /* the copy's folder: created with its parents (-portablecopy takes a
     * path that may not exist yet). Not there: nothing written. */
    if (!kitty_make_folder_tree(dir, 1)) {
        char *why = dupprintf(KT_STOREMOVE_COPY_NO_FOLDER_FMT,
                              win_strerror(GetLastError()));
        char *shown = ksm_shown_dir(dir);
        put_fmt(msg, KT_STOREMOVE_COPY_BLOCKED, shown, why);
        sfree(shown);
        sfree(why);
        sfree(sessdir);
        sfree(ini);
        *msgp = strbuf_to_str(msg);
        return ++r->fail;
    }

    /* sessions + named proxies, re-protected for the copy */
    kitty_store_acl_mkdir(sessdir);
    if (dpapi) kitty_set_bundle_dpapi_only(1);
    else kitty_set_bundle_passphrase(pw);
    kitty_set_bundle_store_form(1);   /* the copy's own store lines */
    r->sessions = kitty_export_all_to_dir(sessdir, &r->fail);
    /* a password left out (its wrap failed) counts as an item not written,
     * and the summary lists it */
    r->fail += kitty_bundle_wrap_failed();
    skips = kitty_bundle_wrap_report();
    have_bkey = !dpapi && ksec_bundle_wrap_key(&bkdf, bkey);
    kitty_clear_bundle_context();
    ksm_bundle_to_store_layout(dir, &r->fail);
    /* the manual order of every folder, as .kittyorder files of the copy */
    {
        struct ksp_order_store from, to;
        ksp_order_store_current(&from);
        memset(&to, 0, sizeof(to));
        to.folder_store = 1;
        to.dir = dupstr(sessdir);
        r->fail += ksp_order_copy_all(&from, &to);
        ksp_order_store_free(&to);
        ksp_order_store_free(&from);
    }
    {
        char *prox = dupprintf("%s\\Proxies", dir);
        struct { int n; } c = { 0 };
        WIN32_FIND_DATAA fd;
        char *pat = dupprintf("%s\\*", prox);
        HANDLE h = FindFirstFileA(pat, &fd);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) c.n++;
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
        r->proxies = c.n;
        sfree(pat);
        sfree(prox);
    }

    /* host keys: registry values, or the folder store's files */
    if (GetIniFileFlag() != SAVEMODE_DIR) {
        r->hostkeys = ksm_hostkeys_to_dir(dir, &r->fail);
    } else {
        char *root = portable_root_dir();
        if (root) {
            /* KiTTY (hknet/KiTTY#56): the host-key folder in force, which
             * kitty.ini sshhostkeys= may have moved away from the root. */
            char *from = kitty_hostkey_dir()[0] ? dupstr(kitty_hostkey_dir())
                                                : dupprintf("%s\\SshHostKeys", root);
            char *to = dupprintf("%s\\SshHostKeys", dir);
            if (ksm_dir_exists(from))
                kitty_store_acl_mkdir(to);   /* the copy's own folder */
            r->hostkeys = ksm_copy_dir_files(from, to, &r->fail);
            sfree(to);
            sfree(from);
            sfree(root);
        }
    }

    /* the copy's own master-password state */
    if (!dpapi && !ksm_mint_master_state(dir, pw, have_bkey ? &bkdf : NULL,
                                         bkey))
        r->fail++;
    smemclr(bkey, sizeof(bkey));
    smemclr(&bkdf, sizeof(bkdf));

    /* kitty.ini: every global, then the layout of the copy */
    kitty_store_acl_new_file(ini);   /* a new kitty.ini: the store's rights */
    r->settings = ksm_globals_to_ini(ini, &r->fail);
    ksm_own_kscp_path(ini);
    /* without savemode=dir the copy is not a folder store: counted, so
     * the box does not report a copy that will not work as done */
    if (kitty_settings_file_write(ini, INIT_SECTION, KI_SAVEMODE, "dir") != 1)
        r->fail++;
    if (kitty_settings_file_write(ini, INIT_SECTION, KI_PORTABLEPASSWORDPROTECTION,
                                  dpapi ? "dpapi" : "master") != 1)
        r->fail++;

    r->programs = ksm_copy_programs(dir, &r->fail);

    shown = ksm_shown_dir(dir);
    put_fmt(msg,
             KT_STOREMOVE_COPY_DONE,
             shown, r->sessions, r->sessions == 1 ? "" : "s",
             r->proxies, r->proxies == 1 ? "y" : "ies",
             r->hostkeys, r->hostkeys == 1 ? "" : "s",
             r->settings, r->settings == 1 ? "" : "s",
             r->programs, r->programs == 1 ? "" : "s");
    sfree(shown);
    if (!dpapi)
        put_dataz(msg, KT_STOREMOVE_COPY_MPW);
    else
        put_dataz(msg, KT_STOREMOVE_COPY_DPAPI);
    {   /* a policy key's savemode other than dir holds on this computer,
         * the copy's savemode=dir notwithstanding */
        char *pm = kitty_settings_policy_text_dup(KI_SAVEMODE);
        if (pm && (!stricmp(pm, "registry") || !stricmp(pm, "file")))
            put_fmt(msg, KT_STOREMOVE_COPY_POLICY_MODE,
                    !stricmp(pm, "file") ? "file" : "registry");
        free(pm);
    }
    if (r->fail > 0)
        put_fmt(msg, KT_STOREMOVE_COPY_FAILED,
                 r->fail, r->fail == 1 ? "" : "s");
    if (skips) {
        put_dataz(msg, skips);
        sfree(skips);
    }
    /* the named proxies not loadable, counted in r->fail */
    if ((skips = kitty_export_proxies_skipped_report()) != NULL) {
        put_dataz(msg, skips);
        sfree(skips);
    }
    sfree(sessdir);
    sfree(ini);
    *msgp = strbuf_to_str(msg);
    return r->fail;
}

int kitty_take_folder_needs_password(const char *dir)
{
    char *stage = ksm_stage_folder_store(dir, NULL, NULL, NULL);
    int need = stage ? kitty_bundle_needs_password(stage) : 0;
    ksm_unstage(stage);
    return need;
}

int kitty_take_folder_core(const char *dir, const char *pw, int overwrite,
                           struct ksm_result *r, char **msgp)
{
    char *ini, *shown;
    char *stage;
    strbuf *dups, *msg;
    int ndup = 0, nstagefail = 0;
    memset(r, 0, sizeof(*r));
    *msgp = NULL;
    /* readonly=yes: nothing is taken into the store - KITTY_RO_REFUSED,
     * msg left NULL; -takefolder refuses before it comes here, and the
     * panel's Take button is greyed */
    if (kitty_store_readonly())
        return KITTY_RO_REFUSED;
    ini = dupprintf("%s\\" KSM_INI, dir);
    dups = strbuf_new();

    stage = ksm_stage_folder_store(dir, dups, &ndup, &nstagefail);
    if (!stage) {
        *msgp = dupstr(KT_STOREMOVE_NO_TEMP);
        strbuf_free(dups);
        sfree(ini);
        return ++r->fail;
    }
    /* Import direction: the password OPENS the files, the store in use
     * re-protects what it saves - the pattern of every other importer. */
    if (pw) {
        kitty_set_bundle_import(1);
        kitty_set_bundle_passphrase(pw);
    }
    r->sessions = kitty_import_dir(stage, &r->fail, &r->proxies,
                                   &r->skipped, overwrite);
    if (r->sessions < 0) {                 /* the staged copy unreadable */
        r->sessions = 0;
        r->fail++;
    }
    kitty_clear_bundle_context();
    ksm_unstage(stage);
    /* the manual order of that store, merged: a place already stored here
     * is never overwritten */
    {
        struct ksp_order_store from, to;
        memset(&from, 0, sizeof(from));
        from.folder_store = 1;
        from.dir = ksm_source_path(dir, KI_SESSIONS, "Sessions", "Sessions");
        ksp_order_store_current(&to);
        if (from.dir && ksm_dir_exists(from.dir))
            r->fail += ksp_order_copy_all(&from, &to);
        ksp_order_store_free(&to);
        ksp_order_store_free(&from);
    }
    /* a session file left out because another file gives the same session
     * is not taken: it counts as such and is reported below */
    r->fail += ndup + nstagefail;

    r->hostkeys = ksm_hostkeys_from_dir(dir, &r->fail);
    if (ksm_file_exists(ini)) r->settings = ksm_globals_from_ini(ini, &r->fail);

    msg = strbuf_new();
    shown = ksm_shown_dir(dir);
    put_fmt(msg,
             KT_STOREMOVE_TAKEN,
             shown, r->sessions, r->sessions == 1 ? "" : "s",
             r->proxies, r->proxies == 1 ? "y" : "ies",
             r->hostkeys, r->hostkeys == 1 ? "" : "s",
             r->settings, r->settings == 1 ? "" : "s");
    sfree(shown);
    if (r->skipped > 0)
        put_fmt(msg, KT_STOREMOVE_TAKEN_KEPT, r->skipped);
    if (r->fail > 0)
        put_fmt(msg, KT_STOREMOVE_TAKEN_FAILED,
                 r->fail, r->fail == 1 ? "" : "s");
    if (ndup > 0)
        put_fmt(msg, KT_STOREMOVE_TAKEN_DUPS, dups->s);
    strbuf_free(dups);
    put_dataz(msg, KT_STOREMOVE_TAKEN_REPROTECTED);
    sfree(ini);
    *msgp = strbuf_to_str(msg);
    return r->fail;
}

/* ---- the two buttons ------------------------------------------------- */

void kitty_make_portable_copy(HWND hwnd)
{
    char *dir, *shown;
    char *sessdir, *ini, *pw = NULL, *msg;
    int dpapi = 0;
    struct ksm_result r;

    /* the picked folder whole: the picker wrote up to 4096 bytes into a
     * buffer of MAX_PATH */
    if ((dir = kitty_pick_dir_dup(hwnd, NULL, NULL)) == NULL) return;
    ksm_trim_slashes(dir);

    shown = ksm_shown_dir(dir);
    if (!ksm_probe_writable(dir)) {
        msg = dupprintf(KT_STOREMOVE_NOT_WRITABLE, shown);
        MessageBoxA(hwnd, msg, KT_STOREMOVE_TITLE_OUT, MB_OK | MB_ICONWARNING);
        sfree(msg);
        sfree(shown);
        sfree(dir);
        return;
    }
    sessdir = dupprintf("%s\\Sessions", dir);
    ini = dupprintf("%s\\" KSM_INI, dir);
    if (ksm_dir_exists(sessdir) || ksm_file_exists(ini)) {
        int a;
        msg = dupprintf(KT_STOREMOVE_ALREADY_STORE_Q, shown);
        a = MessageBoxA(hwnd, msg, KT_STOREMOVE_TITLE_OUT,
                        MB_YESNO | MB_ICONQUESTION);
        sfree(msg);
        if (a != IDYES) {
            sfree(sessdir); sfree(ini); sfree(shown); sfree(dir); return;
        }
    }
    sfree(sessdir);
    sfree(ini);
    sfree(shown);
    if (!kitty_ask_store_password(hwnd, &pw, &dpapi)) { sfree(dir); return; }

    kitty_mpw_user_action_begin();   /* prompts again after a cancel */
    kitty_portable_copy_core(dir, pw, dpapi, &r, &msg);
    kitty_mpw_user_action_end();
    ksm_wipe(&pw);
    MessageBoxA(hwnd, msg ? msg : "", KT_STOREMOVE_TITLE_OUT,
                MB_OK | (r.fail ? MB_ICONWARNING : MB_ICONINFORMATION));
    sfree(msg);
    sfree(dir);
}

void kitty_take_folder_store(HWND hwnd)
{
    char *dir;
    char *sessdir, *ini, *stage, *pw = NULL, *msg;
    int overwrite;
    struct ksm_result r;

    if (kitty_store_readonly()) {
        /* readonly=yes: the panel's button is greyed; refused as -takefolder is */
        char *m = dupprintf(KT_STORE_RO_NOT_SAVED, kitty_store_ro_reason());
        MessageBoxA(hwnd, m, KT_STOREMOVE_TITLE_IN, MB_OK | MB_ICONWARNING);
        sfree(m);
        return;
    }
    /* the picked folder whole (see kitty_make_portable_copy) */
    if ((dir = kitty_pick_dir_dup(hwnd, NULL, NULL)) == NULL) return;
    ksm_trim_slashes(dir);

    sessdir = ksm_source_path(dir, KI_SESSIONS, "Sessions", "Sessions");
    ini = dupprintf("%s\\" KSM_INI, dir);
    if (!ksm_dir_exists(sessdir) && !ksm_file_exists(ini)) {
        char *shown = ksm_shown_dir(dir);
        msg = dupprintf(KT_STOREMOVE_NO_STORE_PREFIX KSM_INI ".", shown);
        sfree(shown);
        MessageBoxA(hwnd, msg, KT_STOREMOVE_TITLE_IN, MB_OK | MB_ICONWARNING);
        sfree(msg);
        sfree(sessdir); sfree(ini); sfree(dir); return;
    }
    sfree(sessdir);
    sfree(ini);
    {
        int a = MessageBoxA(hwnd,
            KT_STOREMOVE_TAKE_Q,
            KT_STOREMOVE_TITLE_IN, MB_YESNOCANCEL | MB_ICONQUESTION);
        if (a == IDCANCEL) { sfree(dir); return; }
        overwrite = (a == IDYES);
    }

    /* The folder's master password, prompted for once - the bundle unlock
     * scans the staged copy, which is the shape it knows. */
    stage = ksm_stage_folder_store(dir, NULL, NULL, NULL);
    if (!stage) {
        /* no temporary folder: reported as -takefolder reports it */
        MessageBoxA(hwnd, KT_STOREMOVE_NO_TEMP, KT_STOREMOVE_TITLE_IN,
                    MB_OK | MB_ICONWARNING);
        sfree(dir);
        return;
    }
    if (!kitty_unlock_import_bundle(hwnd, stage, &pw)) {
        ksm_unstage(stage);
        sfree(dir);
        return;
    }
    ksm_unstage(stage);

    kitty_take_folder_core(dir, pw, overwrite, &r, &msg);
    ksm_wipe(&pw);
    MessageBoxA(hwnd, msg ? msg : "", KT_STOREMOVE_TITLE_IN,
                MB_OK | (r.fail ? MB_ICONWARNING : MB_ICONINFORMATION));
    sfree(msg);
    sfree(dir);
}
