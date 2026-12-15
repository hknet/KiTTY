/*
 * kitty_selfstart.c - kitty.exe starting kitty.exe (New Session, Duplicate
 * Session, the launcher, the settings panel, the elevated helpers, Break of a
 * Local session): the file at the program's path must still be the running
 * program file. Most of these starts hand the new process the master-password
 * key. A file put at that path after the start (the running file renamed,
 * another one copied in) must not receive it. See kitty_selfstart.h.
 *
 * Windows XP era on purpose: GetFileInformationByHandle, GetFullPathNameA,
 * GetLongPathNameA.
 */
#include <winsock2.h>   /* before windows.h: putty.h pulls it in further down */
#include <windows.h>
#include <string.h>

#include "putty.h"
#include "kitty_selfstart.h"
#include "kitty_oldwin.h"        /* kitty_module_path_dup */
#include "kitty_renameguard.h"   /* kitty_signature_reading, kitty_guard_event */

static int ks_known;
static DWORD ks_vol, ks_idx_hi, ks_idx_lo;

static int ks_identity(HANDLE h, DWORD *vol, DWORD *hi, DWORD *lo)
{
    BY_HANDLE_FILE_INFORMATION fi;

    if (!GetFileInformationByHandle(h, &fi))
        return 0;
    *vol = fi.dwVolumeSerialNumber;
    *hi = fi.nFileIndexHigh;
    *lo = fi.nFileIndexLow;
    return 1;
}

void kitty_selfstart_init(void)
{
    wchar_t *path = NULL;
    DWORD size = 260, n = 0;
    HANDLE h;

    if (ks_known)
        return;
    for (;;) {
        path = sresize(path, size, wchar_t);
        n = GetModuleFileNameW(NULL, path, size);
        if (!n || n < size - 1 || size >= 32768)
            break;
        size *= 2;
    }
    if (n) {
        h = CreateFileW(path, 0, FILE_SHARE_READ | FILE_SHARE_WRITE |
                        FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
        if (h != INVALID_HANDLE_VALUE) {
            ks_known = ks_identity(h, &ks_vol, &ks_idx_hi, &ks_idx_lo);
            CloseHandle(h);
        }
    }
    sfree(path);
}

/* The program a start runs: `app`, else the first token of `cmdline`. */
static char *ks_program_dup(const char *app, const char *cmdline)
{
    const char *p, *e;

    if (app && *app)
        return dupstr(app);
    if (!cmdline)
        return NULL;
    p = cmdline;
    while (*p == ' ' || *p == '\t')
        p++;
    if (*p == '"') {
        p++;
        e = strchr(p, '"');
        if (!e)
            return NULL;
    } else {
        e = p;
        while (*e && *e != ' ' && *e != '\t')
            e++;
    }
    return dupprintf("%.*s", (int)(e - p), p);
}

/* `path` as a full long path, for the comparison (sfree it). Each call
 * returns the size it needs: a path longer than the first buffer gets one
 * of that size. */
static char *ks_canonical_dup(const char *path)
{
    char *full, *longp;
    DWORD n, m;

    n = GetFullPathNameA(path, 0, NULL, NULL);
    if (!n)
        return dupstr(path);
    full = snewn(n + 1, char);
    m = GetFullPathNameA(path, n + 1, full, NULL);
    if (!m || m > n) {
        sfree(full);
        return dupstr(path);
    }
    n = GetLongPathNameA(full, NULL, 0);
    if (!n)
        return full;
    longp = snewn(n + 1, char);
    m = GetLongPathNameA(full, longp, n + 1);
    if (!m || m > n) {
        sfree(longp);
        return full;
    }
    sfree(full);
    return longp;
}

static int ks_is_own_path(const char *prog)
{
    char *own = kitty_module_path_dup(NULL), *a, *b;
    int same;

    if (!own)
        return 0;
    a = ks_canonical_dup(prog);
    b = ks_canonical_dup(own);
    same = !lstrcmpiA(a, b);
    sfree(a);
    sfree(b);
    sfree(own);
    return same;
}

static int ks_refuse(const char *found)
{
    kitty_guard_event(KG_CHECK_SELFSTART, found);
    SetLastError(ERROR_INVALID_IMAGE_HASH);
    return 0;
}

int kitty_selfstart_check(const char *app, const char *cmdline, HANDLE *hold)
{
    char *prog;
    HANDLE h;
    DWORD vol, hi, lo;

    *hold = INVALID_HANDLE_VALUE;
    if (!ks_known)
        return 1;
    prog = ks_program_dup(app, cmdline);
    if (!prog)
        return 1;
    if (!ks_is_own_path(prog)) {
        sfree(prog);
        return 1;
    }
    /* Read sharing only: while this handle is open the file cannot be
     * renamed, deleted or written. */
    h = CreateFileA(prog, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                    0, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        sfree(prog);
        if (err == ERROR_SHARING_VIOLATION)
            return ks_refuse(KG_SELFSTART_FOUND_INUSE);
        SetLastError(err);
        return 1;             /* no file there: CreateProcess reports it */
    }
    if (ks_identity(h, &vol, &hi, &lo) &&
        vol == ks_vol && hi == ks_idx_hi && lo == ks_idx_lo) {
        sfree(prog);
        *hold = h;
        return 1;
    }
    if (kitty_signature_reading(prog, NULL, 0) == KG_SIG_OURS) {
        sfree(prog);
        *hold = h;
        return 1;
    }
    CloseHandle(h);
    sfree(prog);
    return ks_refuse(KG_SELFSTART_FOUND_OTHER);
}

void kitty_selfstart_release(HANDLE hold)
{
    DWORD err = GetLastError();

    if (hold != INVALID_HANDLE_VALUE && hold != NULL)
        CloseHandle(hold);
    SetLastError(err);
}
