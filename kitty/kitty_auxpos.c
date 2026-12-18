/*
 * kitty_auxpos.c - self-contained (Win32 only) position and size memory and
 * DPI/multi-monitor-safe placement for the suite's own windows (About boxes,
 * the configuration window, Organize sessions, kageant's key list and agent
 * log, ...), shared across kitty, kageant, kittygen and the rest of the
 * suite. See kitty_auxpos.h for the contract.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kitty_auxpos.h"
#include "kitty_inifile.h"   /* kitty_store_readonly: readonly=yes */
#include "kitty_globalsettings.h"   /* the store's reads and writes */

#define KITTY_AUXPOS_REGKEY  "Software\\kapper.net\\KiTTY\\AuxWinPos"
#include "kitty_buildlabel.h"   /* KITTY_TEST_BUILD_LABEL: the test door */
#include "kitty_testdoor_settings.h"
#define KITTY_AUXPOS_SECTION "AuxWinPos"   /* the file store's section */

static int kitty_auxpos_persist = 1;       /* 0 => place only, nothing stored */
/* Both held in full (malloc): the file beside the exe, set => this file,
 * not the registry; the registry key, NULL = KITTY_AUXPOS_REGKEY. */
static char *kitty_auxpos_file = NULL;
static char *kitty_auxpos_regkey_set = NULL;
#define kitty_auxpos_regkey \
    (kitty_auxpos_regkey_set ? kitty_auxpos_regkey_set : KITTY_AUXPOS_REGKEY)
void kitty_auxpos_set_persist(int on) { kitty_auxpos_persist = on ? 1 : 0; }

/* a, b and c joined, in memory of its own (free it); NULL = no memory */
static char *kitty_auxpos_join3(const char *a, const char *b, const char *c)
{
    size_t la = strlen(a), lb = strlen(b), lc = strlen(c);
    char *s = malloc(la + lb + lc + 1);
    if (!s) return NULL;
    memcpy(s, a, la);
    memcpy(s + la, b, lb);
    memcpy(s + la + lb, c, lc + 1);
    return s;
}

/* The hive in use (kitty.exe's KiClassName=PuTTY moves it): AuxWinPos under
 * it, so nothing is written to a hive this copy does not use. */
void kitty_auxpos_set_regbase(const char *base)
{
    char *k;
    if (base && base[0] &&
        (k = kitty_auxpos_join3(base, "\\", KITTY_AUXPOS_SECTION)) != NULL) {
        free(kitty_auxpos_regkey_set);
        kitty_auxpos_regkey_set = k;
    }
}

/* The exe's path in full: the buffer grows until GetModuleFileName's answer
 * fits. A path too long for Windows' file calls then makes the profile
 * reads and writes fail - never a file under a shorter name. */
void kitty_auxpos_set_file_beside_exe(void)
{
    DWORD size = MAX_PATH, n;
    char *exe = NULL, *slash;
    free(kitty_auxpos_file);
    kitty_auxpos_file = NULL;
    for (;;) {
        char *t = realloc(exe, size);
        if (!t) { n = 0; break; }
        exe = t;
        n = GetModuleFileNameA(NULL, exe, size);
        if (n == 0 || n < size) break;
        if (size >= 32768) { n = 0; break; }
        size *= 2;
    }
    if (n == 0 || !exe || !(slash = strrchr(exe, '\\'))) {
        free(exe);
        kitty_auxpos_persist = 0;          /* nowhere to keep it: place only */
        return;
    }
    slash[1] = '\0';
    kitty_auxpos_file = kitty_auxpos_join3(exe, KITTY_AUXPOS_FILE, "");
    free(exe);
    kitty_auxpos_persist = kitty_auxpos_file != NULL;
}

/* Order-independent FNV-1a over each monitor's rcMonitor, summed - so a docked
 * multi-monitor layout and a single screen produce distinct, stable keys. */
static unsigned long kitty_auxpos_topo_sum;
static BOOL CALLBACK kitty_auxpos_mon_cb(HMONITOR mon, HDC dc, LPRECT r, LPARAM lp)
{
    MONITORINFO mi; mi.cbSize = sizeof(mi);
    if (GetMonitorInfo(mon, &mi)) {
        unsigned long h = 2166136261UL;
        const unsigned char *p = (const unsigned char*)&mi.rcMonitor;
        size_t i;
        for (i = 0; i < sizeof(mi.rcMonitor); i++) { h ^= p[i]; h *= 16777619UL; }
        kitty_auxpos_topo_sum += h;
    }
    (void)dc; (void)r; (void)lp;
    return TRUE;
}
static unsigned long kitty_auxpos_topo(void)
{
    kitty_auxpos_topo_sum = 0;
    EnumDisplayMonitors(NULL, NULL, kitty_auxpos_mon_cb, 0);
    return kitty_auxpos_topo_sum;
}
static void kitty_auxpos_valname(char *out, int n, const char *key)
{
    snprintf(out, n, "%s_%08lx", key, kitty_auxpos_topo());
}

/* The display scale (system DPI; 1.0 = 96): sizes are kept in logical pixels
 * so a window fits a scaled and an unscaled display alike. */
static double kitty_auxpos_scale(void)
{
    HDC dc = GetDC(NULL);
    double s = 1.0;
    if (dc) {
        int dpi = GetDeviceCaps(dc, LOGPIXELSX);
        if (dpi > 0) s = dpi / 96.0;
        ReleaseDC(NULL, dc);
    }
    return s;
}

/* ---- the store: "x,y" or "x,y,w,h" (w,h logical), registry or file ---- */

/* 1 = position read (*w,*h 0 when none stored), 0 = no entry */
static int kitty_auxpos_read(const char *key, int *x, int *y, int *w, int *h)
{
    char vn[160], buf[96];
    *w = *h = 0;
    if (!kitty_auxpos_persist) return 0;
    kitty_auxpos_valname(vn, sizeof(vn), key);
    buf[0] = '\0';
    if (kitty_auxpos_file) {
        /* kitty_windowpos.ini beside the exe (kitty_globalsettings.c) */
        char *v = kitty_settings_file_read_dup(kitty_auxpos_file,
                                               KITTY_AUXPOS_SECTION, vn);
        if (v) {
            snprintf(buf, sizeof(buf), "%s", v);
            free(v);
        }
    } else {
        DWORD type = 0, sz = 0;
        char *v = kitty_settings_reg_value_dup_at(kitty_auxpos_regkey, vn,
                                                  &type, &sz);
        if (!v)
            return 0;
        if (type == REG_BINARY && sz == sizeof(POINT)) {
            /* written by an earlier version: the top-left only */
            POINT pt;
            memcpy(&pt, v, sizeof(pt));
            free(v);
            *x = pt.x; *y = pt.y;
            return 1;
        }
        /* a value too long for the buffer counted as none, as before */
        if (type != REG_SZ || strlen(v) >= sizeof(buf)) {
            free(v);
            return 0;
        }
        strcpy(buf, v);
        free(v);
    }
    if (!buf[0]) return 0;
    {
        int n = sscanf(buf, "%d,%d,%d,%d", x, y, w, h);
        if (n < 2) return 0;
        if (n < 4 || *w <= 0 || *h <= 0) *w = *h = 0;
    }
    return 1;
}

static void kitty_auxpos_write(const char *key, int x, int y, int w, int h)
{
    char vn[160], val[96];
    if (!kitty_auxpos_persist) return;
    /* readonly=yes: placed as remembered, nothing stored (the hive and the
     * kitty_windowpos.ini of a portable copy alike) */
    if (kitty_store_readonly()) return;
    kitty_auxpos_valname(vn, sizeof(vn), key);
    if (w > 0 && h > 0) snprintf(val, sizeof(val), "%d,%d,%d,%d", x, y, w, h);
    else snprintf(val, sizeof(val), "%d,%d", x, y);
    if (kitty_auxpos_file)
        kitty_settings_file_write(kitty_auxpos_file, KITTY_AUXPOS_SECTION, vn, val);
    else
        kitty_settings_reg_set_at(kitty_auxpos_regkey, vn, REG_SZ, val,
                                  (DWORD)strlen(val) + 1);
}

#define KITTY_AUXPOS_STATE_SECTION "WinState"

int kitty_auxpos_state_get(const char *name, int *val)
{
    char *v;
    if (!kitty_auxpos_file) return 0;
    v = kitty_settings_file_read_dup(kitty_auxpos_file,
                                     KITTY_AUXPOS_STATE_SECTION, name);
    if (!v) return 0;
    *val = atoi(v);
    free(v);
    return 1;
}

int kitty_auxpos_state_set(const char *name, int val)
{
    char buf[16];
    if (!kitty_auxpos_file) return 0;
    /* readonly=yes: nothing stored, as for a place */
    if (kitty_store_readonly()) return 1;
    snprintf(buf, sizeof(buf), "%d", val);
    return kitty_settings_file_write(kitty_auxpos_file,
                                     KITTY_AUXPOS_STATE_SECTION, name, buf);
}

/* ---- placement ---- */

/* Move dlg so its top-left is (x,y) and, with w,h > 0, give it that size -
 * the size capped to and the whole window kept inside the work area of the
 * nearest monitor (never behind the taskbar / off-screen). */
static void kitty_auxpos_place_rect(HWND dlg, int x, int y, int w, int h)
{
    RECT rd, want; MONITORINFO mi; HMONITOR mon;
    UINT flags = SWP_NOZORDER | SWP_NOACTIVATE;
    GetWindowRect(dlg, &rd);
    if (w <= 0 || h <= 0) {
        w = rd.right - rd.left; h = rd.bottom - rd.top;
        flags |= SWP_NOSIZE;
    }
    SetRect(&want, x, y, x + w, y + h);
    mon = MonitorFromRect(&want, MONITOR_DEFAULTTONEAREST);
    mi.cbSize = sizeof(mi);
    if (GetMonitorInfo(mon, &mi)) {
        RECT wk = mi.rcWork;
        if (!(flags & SWP_NOSIZE)) {
            if (w > wk.right - wk.left) w = wk.right - wk.left;
            if (h > wk.bottom - wk.top) h = wk.bottom - wk.top;
        }
        if (x > wk.right  - w) x = wk.right  - w;
        if (y > wk.bottom - h) y = wk.bottom - h;
        if (x < wk.left) x = wk.left;
        if (y < wk.top)  y = wk.top;
    }
    SetWindowPos(dlg, NULL, x, y, w, h, flags);
}

int kitty_auxpos_restore(HWND dlg, const char *key, int sized, int minw, int minh)
{
    int x, y, w, h;
    if (!kitty_auxpos_read(key, &x, &y, &w, &h)) return 0;
    if (sized && w > 0 && h > 0) {
        double s = kitty_auxpos_scale();
        w = (int)(w * s + 0.5);
        h = (int)(h * s + 0.5);
        if (w < minw) w = minw;
        if (h < minh) h = minh;
    } else {
        w = h = 0;                         /* the window keeps its own size */
    }
    kitty_auxpos_place_rect(dlg, x, y, w, h);
    return 1;
}

/* Resolve the anchor's window rect (falls back to the foreground/desktop). */
static void kitty_auxpos_anchor_rect(HWND anchor, RECT *out)
{
    if (anchor && IsWindow(anchor) && !IsIconic(anchor)) { GetWindowRect(anchor, out); return; }
    { HWND fg = GetForegroundWindow();
      if (fg && IsWindow(fg)) { GetWindowRect(fg, out); return; } }
    GetWindowRect(GetDesktopWindow(), out);
}

void kitty_auxpos_centre(HWND dlg, HWND anchor)
{
    RECT rd, ra;
    int dw, dh;
    if (!anchor || !IsWindow(anchor) || !IsWindowVisible(anchor) || IsIconic(anchor))
        anchor = GetDesktopWindow();
    if (!GetWindowRect(dlg, &rd) || !GetWindowRect(anchor, &ra))
        return;
    dw = rd.right - rd.left; dh = rd.bottom - rd.top;
    kitty_auxpos_place_rect(dlg, ra.left + ((ra.right - ra.left) - dw) / 2,
                            ra.top + ((ra.bottom - ra.top) - dh) / 2, 0, 0);
}

void kitty_auxpos_apply(HWND dlg, const char *key, HWND anchor, int near_tray)
{
    RECT rd, ra; MONITORINFO mi; HMONITOR mon; int dw, dh, x, y;

    /* 1) A remembered position for this monitor topology wins. */
    if (kitty_auxpos_restore(dlg, key, 0, 0, 0))
        return;

    /* 2) First-open placement. */
    GetWindowRect(dlg, &rd);
    dw = rd.right - rd.left; dh = rd.bottom - rd.top;
    kitty_auxpos_anchor_rect(anchor, &ra);
    mon = MonitorFromRect(&ra, MONITOR_DEFAULTTONEAREST);
    mi.cbSize = sizeof(mi); GetMonitorInfo(mon, &mi);

    if (near_tray) {
        /* Around the corner from the notification area: the bottom-right of the
         * work area OF THE MONITOR THAT HOSTS THE TASKBAR (so it lands by the tray
         * even on a multi-monitor setup), inset by a small margin. */
        HWND tray = FindWindowA("Shell_TrayWnd", NULL);
        HMONITOR tmon = tray ? MonitorFromWindow(tray, MONITOR_DEFAULTTOPRIMARY)
                             : MonitorFromRect(&ra, MONITOR_DEFAULTTOPRIMARY);
        MONITORINFO tmi; tmi.cbSize = sizeof(tmi);
        GetMonitorInfo(tmon, &tmi);
        int margin = 16;
        x = tmi.rcWork.right  - dw - margin;
        y = tmi.rcWork.bottom - dh - margin;
    } else {
        /* Centre over the anchor window. */
        x = ra.left + ((ra.right - ra.left) - dw) / 2;
        y = ra.top  + ((ra.bottom - ra.top) - dh) / 2;
    }
    kitty_auxpos_place_rect(dlg, x, y, 0, 0);
}

void kitty_auxpos_save(HWND dlg, const char *key)
{
    kitty_auxpos_save_less(dlg, key, 0);
}

void kitty_auxpos_save_less(HWND dlg, const char *key, int less_w)
{
    RECT rc;
    double s;
    if (!kitty_auxpos_persist) return;
    if (!GetWindowRect(dlg, &rc)) return;
    if (IsIconic(dlg) || IsZoomed(dlg)) return;
    if (less_w > 0 && rc.right - less_w > rc.left)
        rc.right -= less_w;
    s = kitty_auxpos_scale();
    kitty_auxpos_write(key, rc.left, rc.top,
                       (int)((rc.right - rc.left) / s + 0.5),
                       (int)((rc.bottom - rc.top) / s + 0.5));
}

int kitty_auxpos_seed(const char *key, int x, int y, int w, int h)
{
    int ox, oy, ow, oh;
    double s;
    if (!kitty_auxpos_persist) return 0;
    if (kitty_auxpos_read(key, &ox, &oy, &ow, &oh)) return 0;   /* has one */
    s = kitty_auxpos_scale();
    kitty_auxpos_write(key, x, y,
                       w > 0 ? (int)(w / s + 0.5) : 0,
                       h > 0 ? (int)(h / s + 0.5) : 0);
    return 1;
}

/* Test builds only (kitty_testdoor_settings.c): key's value name in this
 * monitor layout (name 1), or what the store's reader parses for key as
 * "x,y,w,h", "<none>" for no entry (name 0). malloc'd. */
char *kitty_testdoor_auxpos_dup(const char *key, int name)
{
#ifdef KITTY_TEST_BUILD_LABEL
    char *buf = malloc(200);
    int x = 0, y = 0, w = 0, h = 0;
    if (!buf)
        return NULL;
    if (name)
        kitty_auxpos_valname(buf, 200, key);
    else if (kitty_auxpos_read(key, &x, &y, &w, &h))
        snprintf(buf, 200, "%d,%d,%d,%d", x, y, w, h);
    else
        snprintf(buf, 200, "<none>");
    return buf;
#else
    (void)key;
    (void)name;
    return NULL;
#endif
}
