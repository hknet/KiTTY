/*
 * kitty_userpath.c: the System panel's "Add this KiTTY++ folder to the user
 * PATH" checkbox. The user's PATH lives in HKCU\Environment\Path; the exe's
 * folder is appended or removed there and running shells are notified
 * (WM_SETTINGCHANGE "Environment"), which is what a newly opened shell
 * reads. Nothing is stored anywhere else: the checkbox shows the state of
 * that value, so a folder that moved shows as unchecked from its new place.
 * The machine PATH (the system MSI's entry) is read only: the folder on it
 * needs no user entry.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>   /* before windows.h: putty.h pulls it in further down */
#include <windows.h>
#include "putty.h"
#include "kitty_oldwin.h"   /* the program's folder read whole */
#include "kitty_userpath.h"
#include "kitty_winkeys.h"   /* Windows' own keys */

bool kitty_userpath_contains_exe_dir(void);
bool kitty_userpath_on_machine_path(void);
bool kitty_userpath_set_exe_dir(bool on, char **err);

/* The program's folder whole (sfree it); "" when it cannot be read - a cut
 * one was another folder, and that went into the user's PATH. */
static char *exe_dir(void)
{
    char *d = kitty_module_dir_dup(NULL);
    return d ? d : dupstr("");
}

/* Trailing backslashes off, for the comparison. */
static void trim_dir(char *s)
{
    size_t n = strlen(s);
    while (n > 3 && s[n - 1] == '\\')
        s[--n] = '\0';
}

/* The raw (unexpanded) user PATH and its registry type; "" when unset. */
static char *read_user_path(DWORD *type)
{
    DWORD t = REG_EXPAND_SZ;
    char *v = kitty_winkey_str_dup(HKEY_CURRENT_USER, "Environment", "Path", 0, &t);
    char *value = dupstr(v ? v : "");
    *type = v ? t : REG_EXPAND_SZ;
    free(v);
    return value;
}

/* Does one PATH entry name the exe's folder? */
static bool entry_is_dir(const char *entry, size_t len, const char *dir)
{
    char *e = snewn(len + 1, char);
    bool same;
    memcpy(e, entry, len); e[len] = '\0';
    while (*e == ' ') memmove(e, e + 1, strlen(e));
    trim_dir(e);
    same = !stricmp(e, dir);
    sfree(e);
    return same;
}

/* Does the PATH value `path` hold the exe's folder? */
static bool path_has_exe_dir(const char *path)
{
    char *dir = exe_dir();
    const char *p;
    bool found = false;
    trim_dir(dir);
    for (p = path; dir[0] && *p; ) {
        const char *semi = strchr(p, ';');
        size_t len = semi ? (size_t)(semi - p) : strlen(p);
        if (len && entry_is_dir(p, len, dir)) { found = true; break; }
        p += len + (semi ? 1 : 0);
    }
    sfree(dir);
    return found;
}

bool kitty_userpath_contains_exe_dir(void)
{
    DWORD type;
    char *path = read_user_path(&type);
    bool found = path_has_exe_dir(path);
    sfree(path);
    return found;
}

/* The machine PATH, its %variables% expanded: an entry such as
 * %ProgramFiles%\KiTTY counts as the folder. */
bool kitty_userpath_on_machine_path(void)
{
    DWORD t = REG_EXPAND_SZ, n;
    char *v = kitty_winkey_str_dup(HKEY_LOCAL_MACHINE,
        "SYSTEM\\CurrentControlSet\\Control\\Session Manager\\Environment",
        "Path", 0, &t);
    char *x;
    bool found;
    if (!v) return false;
    n = ExpandEnvironmentStringsA(v, NULL, 0);
    x = n ? snewn(n, char) : NULL;
    if (x && ExpandEnvironmentStringsA(v, x, n) == n) {
        found = path_has_exe_dir(x);
    } else {
        found = path_has_exe_dir(v);
    }
    sfree(x);
    free(v);
    return found;
}

bool kitty_userpath_set_exe_dir(bool on, char **err)
{
    char *dir;
    DWORD type;
    char *path, *p;
    strbuf *out;
    LONG rc;

    *err = NULL;
    dir = exe_dir();
    trim_dir(dir);
    if (!dir[0]) { sfree(dir); *err = dupstr("the program's own folder could not be determined"); return false; }
    path = read_user_path(&type);
    out = strbuf_new();
    for (p = path; *p; ) {
        char *semi = strchr(p, ';');
        size_t len = semi ? (size_t)(semi - p) : strlen(p);
        if (len && !entry_is_dir(p, len, dir)) {    /* keep everything but us */
            if (out->len) put_byte(out, ';');
            put_data(out, p, len);
        }
        p += len + (semi ? 1 : 0);
    }
    if (on) {
        if (out->len) put_byte(out, ';');
        put_dataz(out, dir);
    }
    sfree(path);
    sfree(dir);
    if (type != REG_SZ && type != REG_EXPAND_SZ)
        type = REG_EXPAND_SZ;
    rc = kitty_winkey_set(HKEY_CURRENT_USER, "Environment", "Path", 0, type,
                          out->s, (DWORD)out->len + 1) ? ERROR_SUCCESS
                                                        : (LONG)GetLastError();
    strbuf_free(out);
    if (rc != ERROR_SUCCESS) {
        *err = dupprintf("HKEY_CURRENT_USER\\Environment\\Path could not be written (error %ld)", rc);
        return false;
    }
    /* Notify the shells and Explorer; a hung window must not hold us. */
    SendMessageTimeoutA(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)"Environment",
                        SMTO_ABORTIFHUNG, 2000, NULL);
    return true;
}
