/*
 * window.c - the PuTTY(tel)/pterm main program, which runs a PuTTY
 * terminal emulator and backend in a window.
 */

#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <time.h>
#include <limits.h>
#include <assert.h>
#include <wchar.h>

#define COMPILE_MULTIMON_STUBS

#include "putty.h"
#include "../kitty/kitty_hello_keys.h"  /* KiTTY: Hello-protected key files */
#include "ssh.h"
#include "terminal.h"
#include "storage.h"
#include "putty-rc.h"
#include "security-api.h"
#include "win-gui-seat.h"
#include "../kitty/kitty_pwmem.h"   /* KiTTY: in utils, every binary links it */
#include "../kitty/kitty_winevent.h" /* KiTTY: the session in the Windows Event Log (utils) */
#include "../kitty/kitty_win.h"     /* KiTTY: the terminal window glue */
#include "../kitty/kitty_winutil.h"
#include "../kitty/kitty_updater.h"
#include "../kitty/kitty_dlgbox.h"  /* KiTTY: the themed boxes; stubbed for the stock targets */
#include "paint.h"
#include "kitty_perf.h"   /* KiTTY: stage timers, empty unless KITTY_PERF */
#include "tree234.h"

#ifdef NO_MULTIMON
#include <multimon.h>
#endif

#include <imm.h>
#include <commctrl.h>
#include <richedit.h>
#include <mmsystem.h>
#include "../kitty/kitty_oldwin_reg.h"   /* XP: post-XP APIs via oldwin */

/* From MSDN: In the WM_SYSCOMMAND message, the four low-order bits of
 * wParam are used by Windows, and should be masked off, so we shouldn't
 * attempt to store information in them. Hence all these identifiers have
 * the low 4 bits clear. Also, identifiers should < 0xF000. */

#define IDM_SHOWLOG   0x0010
#define IDM_NEWSESS   0x0020
#define IDM_DUPSESS   0x0030
#define IDM_RESTART   0x0040
#define IDM_RECONF    0x0050
#define IDM_CLRSB     0x0060
#define IDM_RESET     0x0070
#define IDM_HELP      0x0140
#define IDM_ABOUT     0x0150
#define IDM_SAVEDSESS 0x0160
#define IDM_COPYALL   0x0170
#define IDM_FULLSCREEN  0x0180
#define IDM_COPY      0x0190
#define IDM_PASTE     0x01A0
#ifdef MOD_PERSO
#include "../kitty/kitty_modkeys.h"   /* KiTTY: xterm modifyOtherKeys */
#include "../kitty/kitty_kittykeys.h" /* KiTTY: kitty keyboard protocol */
#include "../kitty/kitty_text.h"   /* KiTTY: shared captions and menu words */
#include "../kitty/kitty_selfstart.h"   /* kitty.exe starting kitty.exe: the file identity check */
#include "../kitty/kitty_winerr.h"   /* kitty_win_reason: Windows' reason, for the reports */
#include "../kitty/kitty_renameguard.h"   /* KiTTY: refuse a foreign file name */
#include "../kitty/kitty_selfcheck.h"     /* KiTTY: refuse a file changed after release */
#include "../kitty/kitty_pwmem.h"   /* KiTTY: passwords wrapped in memory */
#include "../kitty/kitty_sessionpath.h"   /* KiTTY: @name as a folder path */
#include "../kitty/kitty_sessorder.h"    /* KiTTY: the manual order of the Saved Sessions menu */
#include "../kitty/kitty_serialmenu.h"   /* KiTTY: the Serial submenu, Find speed (hknet/KiTTY#86) */
#ifdef MOD_PERSO
#include "../kitty/kitty.h"
#include "../kitty/kitty_params.h"
#ifdef MOD_RECONNECT
#include "../kitty/kitty_reconnect.h"   /* KiTTY: reconnect by failure condition */
#endif
#include "../kitty/kitty_regbackup.h"
#include "../kitty/kitty_startup.h"
#include "../kitty/kitty_broadcast.h"
#include "kitty_gui.h"
#include "kitty_params.h"   /* kitty_antiidle_report_cut */
#include "../kitty/kitty_bridge.h"
#include "../kitty/kitty_common.h"
#include "../kitty/kitty_url.h"
#include "../kitty/kitty_zmodem.h"
#include "../kitty/kitty_rutty.h"
#include "../kitty/kitty_scriptbridge.h"
#include "../kitty/kitty_osc52.h"
#include "../kitty/kitty_workplace.h"
#include "../kitty/kitty_config.h"
#endif
/*
 * ONE state, two editors. The arming lives in the session's own conf
 * (CONF_kitty_accept_broadcast), so Session > Broadcast and this window's Tools
 * toggle are two views of the SAME value: flip the menu item and Change Settings
 * shows it; press Apply and the menu tick follows.
 *
 * A first attempt kept it in a window property instead. That was a SECOND state
 * the config box could not see, and every awkward question about "what wins on
 * Apply" came from it. Unsaved changes revert when the session is next loaded,
 * which is ordinary conf behaviour and exactly what is wanted.
 */
static int kitty_broadcast_armed( WinGuiSeat *wgs )
{
    return wgs && wgs->conf && conf_get_bool( wgs->conf, CONF_kitty_accept_broadcast );
}
/* The script bridge's arm (kitty_scriptbridge.c), the same shape: one conf
 * value, edited on Session > Scripting and by Tools > Accept script bridge. */
static int kitty_scriptbridge_armed( WinGuiSeat *wgs )
{
    return wgs && wgs->conf && conf_get_bool( wgs->conf, CONF_kitty_accept_scriptbridge );
}
#endif /* MOD_PERSO */
#ifdef MOD_PERSO
/* KiTTY: Copy All to Clipboard sent by another program ([KiTTY]
 * copyallremote, Application > Security, default no). A window message
 * carries no sender, so KiTTY++'s own sources are recognised instead:
 *  - the keyboard shortcuts: kitty_copyall_own (kitty_shortcuts.c);
 *  - the context menu: TrackPopupMenu returns the chosen command;
 *  - the window menu: Copy All highlighted while Windows reports this
 *    thread in menu mode (WM_MENUSELECT, GetGUIThreadInfo), good for the
 *    next command only, which arrives after the menu has closed. A
 *    command while the menu is still open is not the menu's. Any other
 *    message from the queue clears the token.
 * Anything else counts as sent by another program. */
static bool kitty_copyall_from_own = false;
static bool kitty_copyall_menu_token = false;
static bool kitty_copyall_copied = false;
static bool kitty_copyall_remote_allowed(void)
{
    int ReadParameterN(const char *, const char *, char *, size_t);
    char v[16];
    return ReadParameterN(KI_SECTION_KITTY, KI_COPYALLREMOTE, v, sizeof(v)) &&
           !stricmp(v, "yes");
}
/* Copy All from KiTTY++ itself. true: the clipboard holds the text. */
bool kitty_copyall_own(HWND hwnd)
{
    kitty_copyall_from_own = true;
    kitty_copyall_copied = false;
    SendMessage(hwnd, WM_COMMAND, IDM_COPYALL, 0);
    kitty_copyall_from_own = false;
    return kitty_copyall_copied;
}
#endif
/* KiTTY: Copy All to Clipboard. 0 allowed, 1 off by the session
 * (CopyAllEnabled). */
static int copyall_refused(WinGuiSeat *wgs)
{
    return conf_get_bool(wgs->conf, CONF_copyall) ? 0 : 1;
}
#ifdef MOD_PERSO
/* KiTTY: the refused Copy All commands in the Terminal Window's Event Log,
 * per reason (0 the session's CopyAllEnabled, 1 sent by another program).
 * The first refusal: one line. Later ones: counted, one summary line at
 * 10 s, 30 s, 1 min, 5 min, 15 min and 1 h after the first, then every
 * hour (a timer per reason), only for an interval with refusals. An
 * interval without one ends the series: the next refusal is a first one
 * again. */
#define TIMER_COPYALL_LOG 8722   /* + reason: 8722, 8723 */
static const DWORD kitty_copyall_marks[] = {
    10000, 30000, 60000, 300000, 900000, 3600000 };
static struct {
    bool active;
    int step;               /* the next mark */
    unsigned count;         /* refusals since the last line */
} kitty_copyall_log[2];
static DWORD kitty_copyall_mark(int step)
{
    int n = lenof(kitty_copyall_marks);
    return step < n ? kitty_copyall_marks[step]
                    : kitty_copyall_marks[n - 1] + (DWORD)(step - n + 1) * 3600000;
}
static void kitty_copyall_span(char *buf, size_t len, DWORD ms)
{
    if (ms < 60000)
        snprintf(buf, len, "%lu s", (unsigned long)(ms / 1000));
    else if (ms < 3600000)
        snprintf(buf, len, "%lu min", (unsigned long)(ms / 60000));
    else
        snprintf(buf, len, "%lu h", (unsigned long)(ms / 3600000));
}
static void kitty_copyall_refusal(WinGuiSeat *wgs, int reason)
{
    if (kitty_copyall_log[reason].active) {
        kitty_copyall_log[reason].count++;
        return;
    }
    kitty_copyall_log[reason].active = true;
    kitty_copyall_log[reason].step = 0;
    kitty_copyall_log[reason].count = 0;
    logevent(wgs->logctx, reason ? KT_COPYALL_REFUSED_REMOTE_LOG
                                 : KT_COPYALL_REFUSED_SESSION_LOG);
    SetTimer(wgs->term_hwnd, TIMER_COPYALL_LOG + reason,
             kitty_copyall_mark(0), NULL);
}
static void kitty_copyall_log_timer(WinGuiSeat *wgs, int reason)
{
    int step = kitty_copyall_log[reason].step;
    DWORD span = kitty_copyall_mark(step) -
                 (step ? kitty_copyall_mark(step - 1) : 0);
    KillTimer(wgs->term_hwnd, TIMER_COPYALL_LOG + reason);
    if (!kitty_copyall_log[reason].count) {
        kitty_copyall_log[reason].active = false;   /* the series ends */
        return;
    }
    {
        char sp[24];
        unsigned n = kitty_copyall_log[reason].count;
        char *line;
        kitty_copyall_span(sp, sizeof(sp), span);
        line = dupprintf(reason ? KT_COPYALL_REFUSED_REMOTE_REPEAT_FMT
                                : KT_COPYALL_REFUSED_SESSION_REPEAT_FMT,
                         n, n == 1 ? KT_COPYALL_TIME : KT_COPYALL_TIMES, sp);
        logevent(wgs->logctx, line);
        sfree(line);
    }
    kitty_copyall_log[reason].count = 0;
    kitty_copyall_log[reason].step = step + 1;
    SetTimer(wgs->term_hwnd, TIMER_COPYALL_LOG + reason,
             kitty_copyall_mark(step + 1) - kitty_copyall_mark(step), NULL);
}
#endif
#ifdef MOD_PERSO
#ifndef IDM_NEWDUPSESS
#define IDM_NEWDUPSESS  0xB1B0  /* new duplicated session (new window) */
#endif
#endif
#ifdef MOD_RECONNECT
#ifndef IDM_RESTARTSESSION
#define IDM_RESTARTSESSION 0xB110  /* close current session and reconnect */
#endif
#endif
#ifndef IDM_REKEY
#define IDM_REKEY 0xB200  /* [Shortcuts] keyexchange -> SS_REKEY special */
#endif
/* hknet/KiTTY#88 test builds: the repair entries (kitty_test_repair) */
#define IDM_TEST_REPAIR1 0xB300
#define IDM_TEST_REPAIR2 0xB310
#define IDM_TEST_REPAIR3 0xB320
#define IDM_TEST_REPAIR4 0xB330
#define IDM_TEST_REPAIR5 0xB340
#define IDM_TEST_REPAIR6 0xB350
#define IDM_TEST_REPAIR7 0xB360
#define IDM_TEST_REPAIR8 0xB370
#define IDM_TEST_REPAIR9 0xB380
#define IDM_TEST_REPAIR10 0xB390
#define IDM_SPECIALSEP 0x0200

#define IDM_SPECIAL_MIN 0x0400
#define IDM_SPECIAL_MAX 0x0800

#define IDM_SAVED_MIN 0x1000
#define IDM_SAVED_MAX 0x5000
#define MENU_SAVED_STEP 16
/* Maximum number of sessions on saved-session submenu */
#define MENU_SAVED_MAX ((IDM_SAVED_MAX-IDM_SAVED_MIN) / MENU_SAVED_STEP)

#define WM_IGNORE_CLIP (WM_APP + 2)
#define WM_FULLSCR_ON_MAX (WM_APP + 3)
#define WM_GOT_CLIPDATA (WM_APP + 4)

/* Needed for Chinese support and apparently not always defined. */
#ifndef VK_PROCESSKEY
#define VK_PROCESSKEY 0xE5
#endif

/* Mouse wheel support. */
#ifndef WM_MOUSEWHEEL
#define WM_MOUSEWHEEL 0x020A           /* not defined in earlier SDKs */
#endif
#ifndef WM_MOUSEHWHEEL
#define WM_MOUSEHWHEEL 0x020E          /* not defined in earlier SDKs */
#endif
#ifndef WHEEL_DELTA
#define WHEEL_DELTA 120
#endif

/* DPI awareness support */
#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#define WM_DPICHANGED_BEFOREPARENT 0x02E2
#define WM_DPICHANGED_AFTERPARENT 0x02E3
#define WM_GETDPISCALEDSIZE 0x02E4
#endif

/* VK_PACKET, used to send Unicode characters in WM_KEYDOWNs */
#ifndef VK_PACKET
#define VK_PACKET 0xE7
#endif

static Mouse_Button translate_button(WinGuiSeat *wgs, Mouse_Button button);
static void show_mouseptr(WinGuiSeat *wgs, bool show);
#include "../kitty/kitty_notice.h"  /* kitty_notice_show + the notice click
                                     * messages (WM_KITTY_AGENT_UNVERIFIED) */
#ifdef MOD_PERSO
#include "../kitty/kitty_hk00_ui.h" /* the notice of a host key stored */
#endif
#ifdef MOD_PERSO
/* KiTTY: a notice was clicked - put the user in front of the setting, in a
 * NEW window on that configuration panel (the Application tab and the
 * SSH/Auth panel are not built mid-session). A start that fails is
 * reported, the click would otherwise do nothing at all. */
static void kitty_open_cfgpanel_window_args(HWND hwnd, const char *panel,
                                            const char *extra);
static void kitty_open_cfgpanel_window(HWND hwnd, const char *panel)
{
    kitty_open_cfgpanel_window_args(hwnd, panel, NULL);
}

/* The same with more switches after the panel (extra, or NULL). */
static void kitty_open_cfgpanel_window_args(HWND hwnd, const char *panel,
                                            const char *extra)
{
    char exe[MAX_PATH], *cmd;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    DWORD n = GetModuleFileNameA(NULL, exe, sizeof(exe));
    if (!n || n >= sizeof(exe))
        return;
    memset(&si, 0, sizeof(si)); si.cb = sizeof(si);
    memset(&pi, 0, sizeof(pi));
    /* in full: the switches after the panel carry a host name */
    cmd = dupprintf("\"%s\" -cfgpanel \"%s\"%s%s", exe, panel,
                    extra ? " " : "", extra ? extra : "");
    HANDLE hold;
    BOOL ok = kitty_selfstart_check(NULL, cmd, &hold) &&
              CreateProcessA(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL,
                             &si, &pi);
    kitty_selfstart_release(hold);
    if (ok) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    } else {
        /* Reported in the notice window (it never takes the focus) and
         * the Event Log: a modal box here stood in front of the live
         * session and stopped it until it was answered. */
        const char *why = kitty_win_reason(GetLastError());
        char *msg = dupprintf(KT_START_FAILED_FMT, cmd, why);
        debug_logevent(KT_START_FAILED_EVENT_FMT, cmd, why);
        kitty_notice_show(KT_CAP_START_FAILED, msg, RGB(190, 110, 0),
                          GetNoticeSeconds(), NULL, 0);
        sfree(msg);
    }
    sfree(cmd);
}
#endif

static LRESULT CALLBACK WndProc(HWND, UINT, WPARAM, LPARAM);
static int TranslateKey(WinGuiSeat *wgs, UINT message, WPARAM wParam,
                        LPARAM lParam, unsigned char *output);
static void init_palette(WinGuiSeat *wgs);
static void init_fonts(WinGuiSeat *wgs, int, int);
#ifdef MOD_PERSO
static void kitty_font_event(WinGuiSeat *wgs);   /* KiTTY: the font line */
#endif
static void init_dpi_info(WinGuiSeat *wgs);
static void another_font(WinGuiSeat *wgs, int);
static void deinit_fonts(WinGuiSeat *wgs);
static void set_input_locale(WinGuiSeat *wgs, HKL);
static void update_savedsess_menu(WinGuiSeat *wgs);
static void init_winfuncs(void);

static bool is_full_screen(WinGuiSeat *wgs);
static void make_full_screen(WinGuiSeat *wgs);
static void clear_full_screen(WinGuiSeat *wgs);
static void flip_full_screen(WinGuiSeat *wgs);
static void process_clipdata(WinGuiSeat *wgs, HGLOBAL clipdata, bool unicode);
static void setup_clipboards(Terminal *, Conf *);

/* KiTTY: cell <-> pixel in client coordinates, one place for the margin
 * arithmetic. A column's left edge for a given cell
 * width (a double-width line passes twice the font width), a row's top
 * edge, and back: a client pixel to the cell under it, flooring below 0 the
 * way the old TO_CHR_X/Y macros did. */
static inline int col_to_px(const WinGuiSeat *wgs, int col, int cell_w)
{
    return wgs->offset_width + col * cell_w;
}
static inline int row_to_px(const WinGuiSeat *wgs, int row)
{
    return wgs->offset_height + row * wgs->font_height;
}
static inline int px_to_col(const WinGuiSeat *wgs, int x)
{
    return ((x < 0 ? x - wgs->font_width + 1 : x) - wgs->offset_width) /
        wgs->font_width;
}
static inline int px_to_row(const WinGuiSeat *wgs, int y)
{
    return ((y < 0 ? y - wgs->font_height + 1 : y) - wgs->offset_height) /
        wgs->font_height;
}

#ifdef MOD_FAR2L
/*
 * KiTTY far2l key and mouse events (hknet/KiTTY#57).
 *
 * While a far2l client has the extensions active, every key press AND release
 * goes to the host as a far2l event carrying what a Windows console would
 * report: virtual key, scan code, left/right Ctrl and Alt, Shift, the lock
 * states, the character the layout produced, the repeat count. Mouse input
 * goes the same way, but only where the terminal would otherwise report the
 * mouse to the application (the application asked for mouse reporting, and
 * Shift is not overriding it), so local selection and the context menu keep
 * working as before. The encoding is in kitty/kitty_far2l_input.h; this is
 * the half that reads the Win32 messages. Sent straight to the backend, not
 * through the line discipline: an event is not typed text and must not wait
 * in a local line editor.
 *
 * The state below is per process; KiTTY runs one terminal window per process.
 */
#define KITTY_FAR2L_INPUT_IMPL
#include "../kitty/kitty_far2l_input.h"
#include "../kitty/kitty_far2l_image.h"        /* far2l images: the store */
#include "../kitty/kitty_far2l_image_term.h"   /* ...and the terminal's side */
#include "../kitty/kitty_wic.h"                /* ...PNG through WIC */

static struct {
    /* The character each held key produced on its press, reported again with
     * its release, as a Windows console does. Asking the layout again on the
     * release would disturb a dead key's composition. */
    uint32_t down_char[256];
    /* The last mouse event sent, so a move within one cell is not resent. */
    bool have_last;
    int last_x, last_y;
    uint32_t last_buttons;
    /* The last button press, for DOUBLE_CLICK: far2l's client synthesises it
     * for xterm mouse reports but not for events, so the terminal does. */
    uint32_t click_button;
    DWORD click_time;
    int click_x, click_y;
    /* The buttons whose press went to far2l as an event: only their release
     * goes the same way. A press the terminal took (event mode came on during
     * a local drag) is released through the terminal, so its selection ends. */
    uint32_t pressed;
    /* term->far2l_input_gen as last seen: event mode started or ended since,
     * and everything above belongs to the previous run. */
    unsigned gen;
} far2l_in;

/*
 * Keys and the mouse go to far2l as events only once the client armed them
 * with its own 'x' request after the handshake (a bare far2l1 in host output
 * does not), and never while the terminal itself serves a prompt (an SSH
 * username or password asked in the window): the prompt reads the keys.
 */
static bool far2l_events_on(WinGuiSeat *wgs)
{
    Terminal *term = wgs->term;
    if (!term)
        return false;
    if (far2l_in.gen != term->far2l_input_gen) {
        memset(&far2l_in, 0, sizeof(far2l_in));
        far2l_in.gen = term->far2l_input_gen;
    }
    return term->far2l_ext && term->far2l_events_armed &&
           !term->userpass_state && wgs->backend;
}

/*
 * The key events on display: while they are on, the title ends in
 * KT_FAR2L_TITLE_KEYS (wintw_set_title), at once; a notice says when they
 * turned on or off, once the state has held for F2L_KEYS_SETTLE_MS
 * (far2l_keys_note_*, kitty/kitty_far2l_input.h), so a quick on/off shows
 * none. far2l_keys_sync (below, by kitty_far2l_max_cells) re-reads the state
 * after every far2l_input_gen step, the end of the session and a prompt.
 */
static Far2lKeysNote far2l_keys_note;

static void far2l_keys_sync(WinGuiSeat *wgs);
static void far2l_title_refresh(WinGuiSeat *wgs);

/*
 * Input locked by Protect, or by a rolled-up window while the shortcuts are
 * on (the dispatcher swallows its keys then; with them off it does not).
 * KiTTY's own key handling keeps the keys then, far2l events or not: the
 * dispatcher holds the keys that undo the lock and swallows the rest.
 */
static bool far2l_input_locked(void)
{
    return GetProtectFlag() == 1 ||
           (GetShortcutsFlag() && GetWinHeight() != -1);
}

static void far2l_send(WinGuiSeat *wgs, const char *data, size_t len)
{
    if (len && wgs->backend)
        backend_send(wgs->backend, data, len);
}

/* The control key state now, as of the message being handled (GetKeyState,
 * not GetAsyncKeyState: the state must match the queued message, also for
 * input injected with SendInput). */
static uint32_t far2l_ctrl_now(bool enhanced)
{
    Far2lModifiers m;
    m.lctrl = (GetKeyState(VK_LCONTROL) & 0x8000) != 0;
    m.rctrl = (GetKeyState(VK_RCONTROL) & 0x8000) != 0;
    m.lalt = (GetKeyState(VK_LMENU) & 0x8000) != 0;
    m.ralt = (GetKeyState(VK_RMENU) & 0x8000) != 0;
    m.shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    m.numlock = (GetKeyState(VK_NUMLOCK) & 1) != 0;
    m.scrolllock = (GetKeyState(VK_SCROLL) & 1) != 0;
    m.capslock = (GetKeyState(VK_CAPITAL) & 1) != 0;
    return far2l_ctrl_state(&m, enhanced);
}

static void far2l_send_key(WinGuiSeat *wgs, const Far2lKeyEvent *ev)
{
    char out[F2L_EVENT_MAX];
    bool compact = (wgs->term->far2l_features & F2L_FEAT_COMPACT_INPUT) != 0;
    far2l_send(wgs, out, far2l_encode_key(ev, compact, out, sizeof(out)));
}

/*
 * A WM_(SYS)KEYDOWN/UP while far2l events are on. Returns false for the keys
 * that keep the ordinary path: an IME's VK_PROCESSKEY and a VK_PACKET
 * (SendInput's Unicode keys), whose text arrives later as characters and is
 * sent as text, which far2l reads as well.
 */
static bool far2l_key_message(WinGuiSeat *wgs, UINT message, WPARAM wParam,
                              LPARAM lParam)
{
    Far2lKeyEvent ev;
    uint32_t chars[4];
    int nch = 0, i;
    uint16_t vk = (uint16_t)(wParam & 0xFF);
    uint16_t hw_scan = (uint16_t)((HIWORD(lParam)) & 0xFF);

    if (wParam == VK_PROCESSKEY || wParam == VK_PACKET)
        return false;

    ev.down = (message == WM_KEYDOWN || message == WM_SYSKEYDOWN);
    ev.ctrl = far2l_ctrl_now((lParam & (1 << 24)) != 0);
    ev.vk = vk;
    ev.vsc = far2l_key_scan(vk, hw_scan);
    ev.repeat = LOWORD(lParam);

    if (ev.down) {
        /* The character the layout gives for this key in this state: AltGr
         * (which Windows reports as left Ctrl + right Alt) gives its third-
         * level character, Ctrl+letter its control code, a dead key nothing
         * (-1, kept for the next key, which then gives the composed one), a
         * dead key that does not combine two characters. */
        BYTE kb[256];
        WCHAR wbuf[8];
        int r = 0;
        if (GetKeyboardState(kb))
            r = ToUnicodeEx(vk, hw_scan, kb, wbuf, lenof(wbuf), 0,
                            GetKeyboardLayout(0));
        for (i = 0; i < r && nch < (int)lenof(chars); ) {
            int used;
            chars[nch++] = far2l_utf16_next((const uint16_t *)wbuf + i,
                                            r - i, &used);
            i += used;
        }
        far2l_in.down_char[vk] = nch ? chars[nch - 1] : 0;
    } else {
        chars[0] = far2l_in.down_char[vk];
        nch = chars[0] ? 1 : 0;
        far2l_in.down_char[vk] = 0;
    }

    /* All but the last character (a dead key that did not combine) as a
     * press and release of their own, as a Windows console delivers them. */
    for (i = 0; i + 1 < nch; i++) {
        Far2lKeyEvent extra = ev;
        extra.uchar = chars[i];
        extra.repeat = 1;
        extra.down = true;
        far2l_send_key(wgs, &extra);
        extra.down = false;
        far2l_send_key(wgs, &extra);
    }
    ev.uchar = nch ? chars[nch - 1] : 0;
    far2l_send_key(wgs, &ev);

    if (ev.down) {
        term_seen_key_event(wgs->term);
        show_mouseptr(wgs, false);
        if (far2l_key_is_paste_gesture(vk, ev.ctrl))
            term_far2l_paste_gesture(wgs->term);
    }
    return true;
}

/* Mouse events go to far2l exactly where PuTTY would send the application a
 * mouse report (term_mouse's own test), and nowhere else. */
static bool far2l_mouse_wanted(WinGuiSeat *wgs, bool shift)
{
    Terminal *term = wgs->term;
    return far2l_events_on(wgs) && term->xterm_mouse &&
           !term->no_mouse_rep && !(term->mouse_override && shift);
}

static uint32_t far2l_buttons_held(WPARAM mk)
{
    uint32_t b = 0;
    if (mk & MK_LBUTTON)  b |= F2L_BUTTON_LEFT;
    if (mk & MK_RBUTTON)  b |= F2L_BUTTON_RIGHT;
    if (mk & MK_MBUTTON)  b |= F2L_BUTTON_MIDDLE;
    if (mk & 0x0020)      b |= F2L_BUTTON_X1;     /* MK_XBUTTON1 */
    if (mk & 0x0040)      b |= F2L_BUTTON_X2;     /* MK_XBUTTON2 */
    return b;
}

/* A drag can leave the window; the position reported stays on the screen. */
static void far2l_clamp_cell(WinGuiSeat *wgs, int *x, int *y)
{
    if (*x >= wgs->term->cols) *x = wgs->term->cols - 1;
    if (*y >= wgs->term->rows) *y = wgs->term->rows - 1;
    if (*x < 0) *x = 0;
    if (*y < 0) *y = 0;
}

static void far2l_send_mouse(WinGuiSeat *wgs, uint32_t flags,
                             uint32_t buttons, int x, int y)
{
    Far2lMouseEvent ev;
    char out[F2L_EVENT_MAX];
    bool compact = (wgs->term->far2l_features & F2L_FEAT_COMPACT_INPUT) != 0;

    far2l_clamp_cell(wgs, &x, &y);
    ev.flags = flags;
    ev.ctrl = far2l_ctrl_now(false);
    ev.buttons = buttons;
    ev.x = (int16_t)x;
    ev.y = (int16_t)y;
    far2l_send(wgs, out, far2l_encode_mouse(&ev, compact, out, sizeof(out)));

    far2l_in.have_last = true;
    far2l_in.last_x = x;
    far2l_in.last_y = y;
    far2l_in.last_buttons = buttons & 0xFFFF;
}

/* A button went down or up; mk is the button state AFTER the change. False
 * for a release whose press did not go to far2l: the caller hands it to the
 * terminal, which had the press. */
static bool far2l_mouse_button(WinGuiSeat *wgs, Mouse_Button button,
                               bool press, WPARAM mk, int x, int y)
{
    uint32_t flags = 0;
    uint32_t bit = button == MBT_LEFT ? F2L_BUTTON_LEFT :
                   button == MBT_RIGHT ? F2L_BUTTON_RIGHT :
                   F2L_BUTTON_MIDDLE;

    if (!press) {
        if (!(far2l_in.pressed & bit))
            return false;
        far2l_in.pressed &= ~bit;
    } else {
        DWORD now = (DWORD)GetMessageTime();
        far2l_in.pressed |= bit;
        if (far2l_in.click_button == bit &&
            now - far2l_in.click_time <= GetDoubleClickTime() &&
            far2l_in.click_x == x && far2l_in.click_y == y) {
            flags = F2L_DOUBLE_CLICK;
            far2l_in.click_button = 0;   /* a third press starts again */
        } else {
            far2l_in.click_button = bit;
            far2l_in.click_time = now;
            far2l_in.click_x = x;
            far2l_in.click_y = y;
        }
    }
    far2l_send_mouse(wgs, flags, far2l_buttons_held(mk), x, y);
    if (press && button == MBT_MIDDLE)
        term_far2l_paste_gesture(wgs->term);
    return true;
}

static void far2l_mouse_move(WinGuiSeat *wgs, WPARAM mk, int x, int y)
{
    uint32_t buttons = far2l_buttons_held(mk);
    far2l_clamp_cell(wgs, &x, &y);
    if (far2l_in.have_last && far2l_in.last_x == x && far2l_in.last_y == y &&
        far2l_in.last_buttons == buttons)
        return;
    far2l_send_mouse(wgs, F2L_MOUSE_MOVED, buttons, x, y);
}

/* One wheel notch: positive is up (or right). */
static void far2l_mouse_wheel(WinGuiSeat *wgs, bool horizontal, int delta,
                              WPARAM mk, int x, int y)
{
    far2l_send_mouse(wgs, horizontal ? F2L_MOUSE_HWHEELED : F2L_MOUSE_WHEELED,
                     far2l_wheel_buttons(far2l_buttons_held(mk), delta), x, y);
}

/*
 * KiTTY far2l images (kitty/kitty_far2l_image_term.c): the cell size and the
 * terminal's origin in the client area, for the requests; and the overlay,
 * handed to the painter at the end of every frame, over the text, clipped to
 * the terminal area. A session that has ended takes its images with it.
 */
static bool far2l_cell_size(TermWin *tw, int *cw, int *ch, int *ox, int *oy)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    *cw = wgs->font_width;
    *ch = wgs->font_height;
    *ox = wgs->offset_width;
    *oy = wgs->offset_height;
    return wgs->font_width > 0 && wgs->font_height > 0;
}

/* The far2l images as overlay items (kitty_overlay_frame): at most max of
 * them into items, those inside clip; returns the count. */
static int far2l_overlay_items(WinGuiSeat *wgs, KittyOverlayItem *items,
                               int max, const RECT *clip)
{
    Far2lImageStore *st;
    int i, n = 0;

    if (wgs->session_closed)
        kitty_far2l_images_reset(wgs->term);
    st = wgs->term->far2l_images;
    for (i = 0; st && i < st->n && n < max; i++) {
        Far2lImage *img = &st->imgs[i];
        Far2lRect r;
        KittyOverlayItem *it = &items[n];
        if (!far2l_img_rect(img, wgs->font_width, wgs->font_height, &r))
            continue;
        /* a recorded rotate / mirror applied once, here (out of memory:
         * not drawn this frame) */
        if (!far2l_img_settle(img))
            continue;
        it->dst.left = r.x0 + wgs->offset_width;
        it->dst.top = r.y0 + wgs->offset_height;
        it->dst.right = r.x1 + wgs->offset_width;
        it->dst.bottom = r.y1 + wgs->offset_height;
        if (it->dst.right <= clip->left || it->dst.left >= clip->right ||
            it->dst.bottom <= clip->top || it->dst.top >= clip->bottom)
            continue;
        it->bgra = img->px;
        it->w = img->w;
        it->h = img->h;
        it->opaque = img->opaque;
        it->sx = it->sy = 0;           /* the whole image */
        it->sw = img->w;
        it->sh = img->h;
        it->serial = img->serial;
        it->under = false;
        n++;
    }
    return n;
}
#endif /* MOD_FAR2L */

#ifdef MOD_PERSO
#include "../kitty/kitty_gfx.h"                /* kitty graphics: the store */
#include "../kitty/kitty_gfx_term.h"           /* ...and the terminal's side */

/*
 * KiTTY kitty graphics (kitty/kitty_gfx_term.c): the decoders the core
 * takes from its environment. PNG (and JPEG, for iTerm2 images) through
 * WIC, as the far2l images; zlib through the SSH zlib decompressor
 * (ssh/zlib.c), fed in slices and stopped as soon as the output exceeds
 * what the command declared, so a small payload cannot inflate into an
 * unbounded one.
 */
static bool gfx_decode_png(void *ctx, const unsigned char *data, size_t len,
                           unsigned char **px, int *w, int *h)
{
    (void)ctx;
    *px = NULL;
    if (!kitty_wic_available())
        return false;
    return kitty_wic_decode(KITTY_WIC_PNG, data, len, GFX_MAX_SIDE,
                            GFX_MAX_PIXELS, px, w, h);
}

/* JPEG, GIF, TIFF, BMP, WebP and HEIF the same way, for iTerm2 inline
 * images (OSC 1337): each by Windows' own decoder of that format or
 * Microsoft's Store one (kitty_wic.c), never by a codec another program
 * installed. */
static bool gfx_decode_file(void *ctx, int fmt, const unsigned char *data,
                            size_t len, unsigned char **px, int *w, int *h)
{
    int wic = fmt == GFX_FILE_JPEG ? KITTY_WIC_JPG :
              fmt == GFX_FILE_GIF ? KITTY_WIC_GIF :
              fmt == GFX_FILE_TIFF ? KITTY_WIC_TIFF :
              fmt == GFX_FILE_BMP ? KITTY_WIC_BMP :
              fmt == GFX_FILE_WEBP ? KITTY_WIC_WEBP :
              fmt == GFX_FILE_HEIF ? KITTY_WIC_HEIF : 0;
    (void)ctx;
    *px = NULL;
    if (!wic || !kitty_wic_available())
        return false;
    return kitty_wic_decode(wic, data, len, GFX_MAX_SIDE, GFX_MAX_PIXELS,
                            px, w, h);
}

/* An animated GIF for iTerm2 images: every frame, by Windows' own GIF
 * decoder (kitty_wic.c). */
static bool gfx_decode_anim(void *ctx, const unsigned char *data, size_t len,
                            size_t max_bytes, unsigned char ***frames,
                            int **gaps, int *n, int *w, int *h)
{
    (void)ctx;
    if (!kitty_wic_available())
        return false;
    return kitty_wic_decode_gif(data, len, GFX_MAX_SIDE, GFX_MAX_PIXELS,
                                max_bytes, GFX_MAX_FRAMES, frames, gaps, n,
                                w, h);
}

/* The animations wait while the terminal window cannot be seen. */
static bool gfx_paused(void *ctx)
{
    HWND h = GetMainHwnd();
    (void)ctx;
    return !h || IsIconic(h) || !IsWindowVisible(h);
}

static bool gfx_inflate(void *ctx, const unsigned char *in, size_t len,
                        size_t max_out, unsigned char **out, size_t *outlen)
{
    ssh_decompressor *d;
    unsigned char *buf = NULL;
    size_t have = 0, cap = 0, off;
    bool ok = true;
    (void)ctx;
    *out = NULL;
    *outlen = 0;
    /* a complete RFC 1950 stream ends in its Adler-32; the SSH decompressor
     * expects a stream that never ends and would read those four bytes as
     * another block, so they are not fed */
    if (len < 6)
        return false;
    len -= 4;
    d = ssh_decompressor_new(&ssh_zlib);
    for (off = 0; off < len && ok; off += 4096) {
        unsigned char *blk = NULL;
        int blklen = 0;
        size_t n = len - off < 4096 ? len - off : 4096;
        if (!ssh_decompressor_decompress(d, in + off, (int)n, &blk, &blklen)) {
            ok = false;
        } else if (blklen > 0) {
            if (have + (size_t)blklen > max_out) {
                ok = false;
            } else {
                if (have + (size_t)blklen > cap) {
                    unsigned char *nb;
                    size_t ncap = cap ? cap * 2 : 65536;
                    while (ncap < have + (size_t)blklen)
                        ncap *= 2;
                    if (ncap > max_out)
                        ncap = max_out;
                    nb = realloc(buf, ncap);
                    if (!nb)
                        ok = false;
                    else {
                        buf = nb;
                        cap = ncap;
                    }
                }
                if (ok) {
                    memcpy(buf + have, blk, (size_t)blklen);
                    have += (size_t)blklen;
                }
            }
        }
        sfree(blk);
    }
    ssh_decompressor_free(d);
    if (!ok || !buf) {
        free(buf);
        return false;
    }
    *out = buf;
    *outlen = have;
    return true;
}

/*
 * KiTTY: the kitty graphics placements of the view as overlay items, at
 * most max of them into items, those inside clip; returns the count. The
 * core gives each placement in view pixels relative to cell (0,0) with the
 * letterbox offset applied (dx0..dy1) and its source rectangle; here the
 * terminal's origin is added. The painters clip to the text area.
 * under: the placements with z < 0, drawn under the text run by run
 * (kitty_gfx_under_run); else those with z >= 0, drawn over it. deep (may
 * be NULL) gets, per item, whether it stays under cells of a background
 * other than the default too (z below INT32_MIN / 2, as the protocol has it).
 */
static int kitty_gfx_overlay_items(WinGuiSeat *wgs, KittyOverlayItem *items,
                                   int max, const RECT *clip, bool under,
                                   bool *deep)
{
    static GfxVisible vis[KITTY_OVERLAY_FRAME_MAX];
    int i, n = 0, nvis;

    if (max <= 0 || !kitty_gfx_any(wgs->term))
        return 0;
    if (max > KITTY_OVERLAY_FRAME_MAX)
        max = KITTY_OVERLAY_FRAME_MAX;
    nvis = term_gfx_visible(wgs->term, vis, max);
    for (i = 0; i < nvis; i++) {
        const GfxVisible *v = &vis[i];
        KittyOverlayItem *it = &items[n];
        if ((v->z < 0) != under || !v->img || !v->img->px)
            continue;
        if (v->sw <= 0 || v->sh <= 0 || v->dx1 <= v->dx0 || v->dy1 <= v->dy0)
            continue;
        it->dst.left = v->dx0 + wgs->offset_width;
        it->dst.top = v->dy0 + wgs->offset_height;
        it->dst.right = v->dx1 + wgs->offset_width;
        it->dst.bottom = v->dy1 + wgs->offset_height;
        if (it->dst.right <= clip->left || it->dst.left >= clip->right ||
            it->dst.bottom <= clip->top || it->dst.top >= clip->bottom)
            continue;
        it->bgra = v->img->px;
        it->w = v->img->w;
        it->h = v->img->h;
        it->opaque = v->img->opaque;
        it->sx = v->sx;
        it->sy = v->sy;
        it->sw = v->sw;
        it->sh = v->sh;
        it->serial = v->img->serial;
        it->under = under;
        if (deep)
            deep[n] = v->z < -1073741824;
        n++;
    }
    return n;
}

/* The text area, the clip of every picture. */
static void kitty_text_area(WinGuiSeat *wgs, RECT *clip)
{
    clip->left = col_to_px(wgs, 0, wgs->font_width);
    clip->top = row_to_px(wgs, 0);
    clip->right = col_to_px(wgs, wgs->term->cols, wgs->font_width);
    clip->bottom = row_to_px(wgs, wgs->term->rows);
}

/* KiTTY: the pictures under the text in the frame being drawn, built once
 * per frame at its first run and forgotten at its end (kitty_overlay_frame);
 * no pictures cost one test per run. */
static KittyOverlayItem gfx_under[KITTY_OVERLAY_FRAME_MAX];
static bool gfx_under_deep[KITTY_OVERLAY_FRAME_MAX];

static int kitty_gfx_under_list(WinGuiSeat *wgs)
{
    RECT clip;
    if (wgs->gfx_under_ready)
        return wgs->gfx_under_n;
    wgs->gfx_under_ready = true;
    wgs->gfx_under_n = 0;
    if (!wgs->term || wgs->font_width <= 0 || wgs->font_height <= 0 ||
        !kitty_gfx_any(wgs->term))
        return 0;
    kitty_text_area(wgs, &clip);
    wgs->gfx_under_n = kitty_gfx_overlay_items(
        wgs, gfx_under, KITTY_OVERLAY_FRAME_MAX, &clip, true, gfx_under_deep);
    return wgs->gfx_under_n;
}

/* KiTTY: the pictures under the text inside one run's cells, drawn over its
 * background (filled here unless the background image already is) before
 * the glyphs; returns whether any was, and the glyphs are then drawn
 * without erasing. Not under the block cursor, which stays visible; under a
 * cell of a background other than the default only a picture above
 * INT32_MIN / 2, as the protocol has it. */
static bool kitty_gfx_under_run(WinGuiSeat *wgs, const RECT *box,
                                COLORREF bg, bool filled, bool is_cursor)
{
    int i, n;
    bool drew = false;
    bool defbg = bg == wgs->colours[ATTR_DEFBG >> ATTR_BGSHIFT];

    if (is_cursor || box->right <= box->left)
        return false;
    n = kitty_gfx_under_list(wgs);
    for (i = 0; i < n; i++) {
        RECT part;
        if (gfx_under_deep[i] && !defbg)
            continue;
        if (!IntersectRect(&part, &gfx_under[i].dst, box))
            continue;
        if (!drew && !filled)
            kp_fill_rect(wgs->painter, box, bg);
        drew = true;
        kp_under(wgs->painter, &gfx_under[i], &part, bg);
    }
    return drew;
}

/*
 * KiTTY: the overlay of one frame - far2l images, then the kitty graphics
 * placements, in ONE call to the painter (Direct2D takes each call as the
 * whole overlay of the frame), clipped to the text area (never the mark
 * strip). Called at the end of every frame (wintw_free_draw_ctx) and from
 * WM_PAINT before the border fill.
 */
static void kitty_overlay_frame(WinGuiSeat *wgs)
{
    static KittyOverlayItem items[KITTY_OVERLAY_FRAME_MAX];
    RECT clip;
    int n = 0;

    if (!wgs->painter || !wgs->term ||
        wgs->font_width <= 0 || wgs->font_height <= 0)
        return;
    kitty_text_area(wgs, &clip);
#ifdef MOD_FAR2L
    n = far2l_overlay_items(wgs, items, KITTY_OVERLAY_MAX, &clip);
#endif
    n += kitty_gfx_overlay_items(wgs, items + n, KITTY_OVERLAY_FRAME_MAX - n,
                                 &clip, false, NULL);
    /* the pictures under the text go along so the painter keeps their
     * copies (they were drawn by the runs) */
    {
        int i, nu = kitty_gfx_under_list(wgs);
        for (i = 0; i < nu && n < KITTY_OVERLAY_FRAME_MAX; i++)
            items[n++] = gfx_under[i];
    }
    wgs->gfx_under_ready = false;      /* the next frame builds its own */
    kp_overlay(wgs->painter, items, n, &clip,
               wgs->colours[ATTR_DEFBG >> ATTR_BGSHIFT]);
}
#endif /* MOD_PERSO */

/* Window layout information */
static void reset_window(WinGuiSeat *wgs, int reinit);
#ifdef MOD_PERSO
int WINAPI Notepad_WinMain(HINSTANCE, HINSTANCE, LPSTR, int); /* blocnote hidden editor */
#ifdef MOD_LAUNCHER
int WINAPI Launcher_WinMain(HINSTANCE, HINSTANCE, LPSTR, int); /* session launcher window */
#endif
extern char *ScriptFileContent;                /* kitty.c: loaded login-script buffer (NULL = none) */
extern HWND MainHwnd;                          /* kitty.c/bridge: active terminal hwnd for keystroke injection */
static void kitty_save_window_placement(WinGuiSeat *wgs, HWND hwnd);
static void kitty_note_normal_rect(WinGuiSeat *wgs, HWND hwnd);
static void kitty_winprops_remove(HWND hwnd);   /* the launcher's properties (WM_DESTROY) */
static void kitty_winprops_publish(WinGuiSeat *wgs);   /* ...and their values (title, reconfig) */
static void kitty_winprop_closed(HWND hwnd, bool closed); /* the session is over, window open */
static void kitty_window_leaving(HWND hwnd);    /* atoms + launcher notice, once */
static Conf *kitty_winident_conf(WinGuiSeat *wgs, Conf *src); /* %KITTY_*% for the backend */
#ifdef MOD_LAUNCHER
#endif
#define MYWM_NOTIFYICON (WM_USER+3)  /* tray-icon click callback (matches kitty.c) */
extern int force_reconf;   /* kitty_bridge.c: 0 => apply conf silently (no dialog) */
/* KiTTY shortcut/ctrl-tab engine (kitty.c / kitty_common.c) */
int ManageShortcuts(Terminal *term, Conf *conf, HWND hwnd,
                    const int *clips_system, int key_num, int shift_flag,
                    int control_flag, int alt_flag, int altgr_flag, int win_flag);
/* kitty_shortcuts.c: the key bound to a Tools command (0 = none) and
 * "<menu text>\t<key text>" for its menu item. */
/* KiTTY predefined-command shortcuts (User Command menu + Ctrl+Shift+A..Z) */
#ifndef IDM_USERCMD
#define IDM_USERCMD 0x8000
#endif
/* URL hyperlinks (kitty_url.c + kitty.c flag) */
void kitty_sync_transparency_menu(HMENU menu, Conf *conf, UINT id_up,
                                  UINT id_down, UINT id_anchor);
/* Per-session icon (CONF_icone / CONF_iconefile). */
/* Restore the normal icon after a reconnect (undo SetConnBreakIcon). */
/* KiTTY-specific About dialog. */
#ifdef MOD_PORTKNOCKING
/* Port knocking before the connect (kitty/kitty_knock.c). */
#include "../kitty/kitty_knock.h"
#endif
#ifdef MOD_PROXY
/* Proxy selection: overlay a named saved proxy definition before connecting. */
/* Remember the proxy this connection resolved to, for the transfer helpers that
 * only ever see the session Conf (see kitty/kitty.h). NULL = no override. */
#endif
#ifdef MOD_ZMODEM
/* ZModem file transfer (kitty_zmodem.c). Menu-driven receive (rz) / send (sz);
 * receive data is intercepted in win_seat_output, send is pumped from the
 * message loop. No terminal.c edits. */
#endif
#ifdef MOD_BACKGROUNDIMAGE
/* Background image: load the configured image (CONF_bg_image_filename etc.). */
/* KiTTY background slideshow: advance to next image (kitty.c, active-seat conf). */
#define TIMER_SLIDEBG_WIN 8710   /* free across window.c + kitty.c timer ids */
#endif
#ifdef MOD_PERSO
/* KiTTY rutty scripting (kitty_rutty.c). Sends a script file line by line and,
 * in wait-for-prompt mode, waits for a pattern in the incoming host data
 * (waitfor) before each line / aborts on halton. Observe-hooked in
 * win_seat_output; no terminal.c edits. */
void RunSessionWithCurrentSettings(HWND hwnd, Conf *oldconf, const char *host,
                                   const char *user, const char *pass,
                                   const int port, const char *remotepath); /* kitty_bridge.c */
/* KiTTY font fallback (kitty/winfont_fallback.c, ported from upstream PR
 * cyd01/KiTTY#555): characters the primary font lacks are drawn from a
 * configurable list of fallback fonts. kitty.ini [FontFallback]. */
#include "../kitty/winfont_fallback.h"
#endif
/* Auto-command: send a command automatically after login (CONF_autocommand). */
/* KiTTY: set by kitty_proxy_select() (kitty/kitty_bridge.c) when the proxy it
 * just applied came from workplace proxy mode; start_backend records it on the
 * seat, where it stays true for the life of that connection. Declared here
 * rather than by including a KiTTY header, to leave this shared file's includes
 * as they are; every use is inside MOD_PERSO. */
#ifdef MOD_PERSO
/* the first-connect offer (defined with the seat helpers at the end) */
static void kitty_userauth_done(Seat *seat, const char *username);
static void kitty_hostkey_stored(Seat *seat);
extern void (*kitty_hostkey_stored_hook)(Seat *seat);   /* dialog.c */
/* the session log could not be opened: a notice, not a line in the terminal */
static bool kitty_logging_error(Seat *seat, const char *event);
extern bool (*kitty_logging_error_hook)(Seat *seat, const char *event); /* dialog.c */
/* a terminal Event Log line: notable or not, the notice for a notable one */
static bool kitty_evlog_line(const char *line, bool logbox_open);
extern bool (*kitty_eventlog_line_hook)(const char *line, bool logbox_open); /* dialog.c */
struct WinGuiSeat;
static void kitty_evlog_show(struct WinGuiSeat *wgs, const char *line,
                             int lines);
static void kitty_evlog_forget(void);
static void kitty_evlog_click(int slot);
/* "Print dynamic ports in window title": ssh/portfwd.c's hook */
static void kitty_pf_dynamic(unsigned port, bool listening);
/* the notice of a port forwarding not opened: one failure counted */
static void kitty_pf_fail_note(struct WinGuiSeat *wgs, char *line);
extern void kitty_seat_questions_drop(Seat *seat);      /* dialog.c */
extern void kitty_mpw_session_ended(void);              /* kitty_mpw_gui.c */
#include "../kitty/kitty_urlsession.h"   /* GetOfferSessionFlag */
#include "kitty_buildlabel.h"   /* KITTY_TEST_BUILD_LABEL: the offer's trace */
#endif
#include "../kitty/kitty_notes.h"   /* the application notification, shown by the first window */
#include "../kitty/kitty_storage.h" /* the one-time old-sessions notice bits */
#include "../kitty/kitty_theme.h"   /* KiTTY: dark mode for the dialogs */
#include "../kitty/kitty_theme_pref.h"   /* KiTTY: the theme preference, readable before InitWinMain */
#include "../kitty/kitty_inikeys.h"  /* KI_*: the kitty.ini key names */
#include "../kitty/kitty_hostnotify.h"  /* taskbar progress, cleared at session end */
#include "../kitty/kitty_searchbar.h"   /* KiTTY: the scrollback search's bar */
#include "../kitty/kitty_ctx3008.h"     /* OSC 3008: the red frame asks ctx_elevated */
#include "../kitty/kitty_psoverlay.h"   /* the program status overlay follows the window */
#include "../kitty/kitty_ctxcrumb.h"    /* and the OSC 3008 breadcrumb */
#include "../kitty/kitty_evclass.h"     /* notable Event Log lines (the notice) */
/* The notable lines on their way to the Event Log badge: one posted
 * message at a time (kitty_evclass.c evnote_*). */
static EvNoteQueue kitty_evnote_queue;
#include "../kitty/kitty_switchnotice.h" /* and the one-line switch notices */
/* KiTTY: whether to look for a new release at startup - an application
 * setting in kitty.ini, not a per-session one (kitty/kitty_win.c). */
/* Posted by that notice when it is clicked: switch workplace proxy mode off. */
#define WM_KITTY_WORKPLACE_DISARM (WM_APP + 72)
/* A notable Event Log line for the Event Log notice (lParam: the line, a
 * dupstr the receiver frees) - posted, so a line logged on another thread
 * shows on the window's own. */
#define WM_KITTY_EVLOG_NOTE (WM_APP + 77)
/* Posted at a display mode or work area change: the repair [KiTTY]
 * d2ddisplayrepair picks runs once Windows has handled the change
 * (kitty_d2d_display_repair, hknet/KiTTY#88). */
#define WM_KITTY_D2D_DISPLAY_REPAIR (WM_APP + 79)
/* A port forwarding not opened (lParam: its Event Log line, a dupstr the
 * receiver frees): counted for the notice (kitty_pf_fail_note). Posted for
 * the same reason as WM_KITTY_EVLOG_NOTE. */
#define WM_KITTY_PORTFWD_FAIL (WM_APP + 80)
/* Posted by a click on that notice: Change Settings on the Tunnels panel. */
#define WM_KITTY_PORTFWD_SETTINGS (WM_APP + 81)
#define TIMER_AUTOCOMMAND 8702
/* Anti-idle: periodically send a keepalive string (CONF_antiidle). */
#define TIMER_ANTIIDLE 8703
#define TIMER_SCRIPT 8704
#ifdef MOD_PERSO
#define TIMER_EMBEDFILL 8706   /* #554: poll host client rect, keep embedded child filling it */
#define TIMER_SENDTOTRAY 8711  /* free across window.c + kitty.c timer ids */
/* Session > Logging > "Log rotation delay": start a new log file every N
 * seconds (CONF_logtimerotation). Repeating. logfile_rotation_tick() decides whether
 * rotating is actually safe.
 * WARNING: 8712 is TIMER_CLIPACTIVITY (windows/kitty_rc_additions.h) - using it here
 * put this timer behind that branch, which KillTimer()s it, so rotation fired
 * once and never again. When picking an id, grep the headers in windows/ too,
 * not just the .c files and kitty.h (which has its own unused TIMER_LOGROTATION
 * 8707). */
#define TIMER_LOGROTATION 8713
#define TIMER_MODALPUMP   8714   /* KiTTY: pending work during a move or a menu */
/* KiTTY: the pump runs every 10 ms (the shortest WM_TIMER) for up to 12 ms:
 * while data flows it works nearly all the time, as the main loop would */
#define KITTY_MODALPUMP_MS      10
#define KITTY_MODALPUMP_BUDGET  12
#define TIMER_RESIZEREST  8718   /* KiTTY: the frame rested during a drag */
#define RESIZE_REST_MS    150
#endif
#ifdef MOD_LAUNCHER
/* A window the launcher hid has no taskbar button and no tray icon: only that
 * launcher's menu brings it back. The launcher sends its own window with the
 * hide (kitty_launcher.c ManageHideOne); while this window stays hidden, this
 * timer checks every second that the launcher window still exists, and shows
 * this window again once it has been gone for [Launcher] unhideafter seconds
 * (default 3; 0 = never, no watch at all) - a launcher killed or crashed. The
 * process id guards against the handle being reused by another window. */
#define TIMER_LAUNCHERWATCH 8715
#define LAUNCHERWATCH_MS    1000
static HWND launcher_hider = NULL;
static DWORD launcher_hider_pid = 0;
static int launcher_unhide_after = 3;   /* seconds, read at the hide */
static int launcher_gone_for = 0;       /* seconds the launcher has been gone */
static void launcher_watch_set(HWND hwnd, bool was_visible, HWND launcher)
{
    int ReadParameterN(const char *, const char *, char *, size_t);
    char buf[32] = "";
    DWORD pid = 0;
    if (IsWindowVisible(hwnd)) {
        KillTimer(hwnd, TIMER_LAUNCHERWATCH);
        launcher_hider = NULL;
        return;
    }
    if (!was_visible || launcher == NULL || !IsWindow(launcher))
        return;                     /* not hidden by this command */
    launcher_unhide_after = 3;
    if (ReadParameterN(KI_SECTION_LAUNCHER, KI_LAUNCHER_UNHIDEAFTER,
                       buf, sizeof(buf)) && buf[0])
        launcher_unhide_after = atoi(buf);
    if (launcher_unhide_after <= 0) {  /* 0 = never: a new launcher lists it */
        KillTimer(hwnd, TIMER_LAUNCHERWATCH);
        launcher_hider = NULL;
        return;
    }
    GetWindowThreadProcessId(launcher, &pid);
    launcher_hider = launcher;
    launcher_hider_pid = pid;
    launcher_gone_for = 0;
    SetTimer(hwnd, TIMER_LAUNCHERWATCH, LAUNCHERWATCH_MS, NULL);
}
/* Send to tray into the launcher ([KiTTY] traymode, kitty_bridge.c
 * kitty_send_to_tray): the window hides itself the way the launcher's Hide
 * does, and is watched the same way, so it comes back if that launcher dies.
 * Called after the hide - launcher_watch_set ignores a visible window. */
void kitty_launcher_watch_arm(HWND hwnd, HWND launcher)
{
    launcher_watch_set(hwnd, true, launcher);
}
#endif
#ifdef MOD_RECONNECT
#define TIMER_RECONNECT 8705
/* KiTTY (hknet/KiTTY#66): a locked agent key - the agent is polled locally
 * until the key is usable, no server contact meanwhile */
#define TIMER_RECONNECT_WAIT 8717
#endif
#ifdef MOD_PERSO
/* A terminal window has been created in this process. Decides whether
 * [ConfigBox] noexit brings the configuration window back when it closes;
 * see the respawn at the foot of the message loop for why it is this and
 * not "the backend connected". */
static bool kitty_terminal_window_created = false;
#endif
#endif

static void flash_window(WinGuiSeat *wgs, int mode);
static void sys_cursor_update(WinGuiSeat *wgs);
static bool get_fullscreen_rect(WinGuiSeat *wgs, RECT *ss);
static bool get_workingarea_rect(WinGuiSeat *wgs, RECT *ss);

static void conf_cache_data(WinGuiSeat *wgs);

static struct sesslist sesslist;       /* for saved-session menu */

enum MONITOR_DPI_TYPE { MDT_EFFECTIVE_DPI, MDT_ANGULAR_DPI, MDT_RAW_DPI, MDT_DEFAULT };
DECL_WINDOWS_FUNCTION(static, BOOL, GetMonitorInfoA, (HMONITOR, LPMONITORINFO));
DECL_WINDOWS_FUNCTION(static, HMONITOR, MonitorFromPoint, (POINT, DWORD));
DECL_WINDOWS_FUNCTION(static, HMONITOR, MonitorFromWindow, (HWND, DWORD));
DECL_WINDOWS_FUNCTION(static, HRESULT, GetDpiForMonitor, (HMONITOR hmonitor, enum MONITOR_DPI_TYPE dpiType, UINT *dpiX, UINT *dpiY));
DECL_WINDOWS_FUNCTION(static, HRESULT, GetSystemMetricsForDpi, (int nIndex, UINT dpi));
DECL_WINDOWS_FUNCTION(static, HRESULT, AdjustWindowRectExForDpi, (LPRECT lpRect, DWORD dwStyle, BOOL bMenu, DWORD dwExStyle, UINT dpi));
DECL_WINDOWS_FUNCTION(static, UINT, GetDpiForWindow, (HWND hwnd));

static UINT wm_mousewheel = WM_MOUSEWHEEL;

#ifdef MOD_PERSO
/* KiTTY #554: -hwndparent <decimal HWND> embeds the terminal window as a child of
 * a host application's window (mRemoteNG / Remote4Support). Set from the command
 * line (windows/putty.c). When non-NULL the terminal is reparented just AFTER
 * creation (passing the parent to CreateWindow breaks keyboard focus -- per the
 * Remote4Support fork this is modelled on) and top-level-only behaviours are
 * suppressed: saved window-position memory, maximise/fullscreen-on-start,
 * always-on-top and send-to-tray. The host app owns sizing and lifecycle. */
HWND kitty_hwnd_parent = NULL;
static HWND kitty_hwnd_parent_main = NULL;
#define KITTY_EMBEDDED() (kitty_hwnd_parent != NULL)
/* KiTTY renderer=d2dcomp: kitty_win_recreating - the window is being
 * destroyed to be made again for plain Direct2D (WinMain).
 * kitty_comp_fallback_step - the painter's failed step for the Event Log
 * line (0 = no such fallback). */
static bool kitty_win_recreating;
static unsigned long kitty_comp_fallback_step;
/* KiTTY renderer=d2dcomp: the held track pages again (kitty_sb_mouse) */
#define TIMER_SB_REPEAT 8720   /* free across window.c + kitty.c timer ids */
/* #554: the host may embed us WITHOUT -hwndparent by reparenting our window
 * itself (this is what mRemoteNG actually does). So detect embedding at runtime:
 * the effective host is the explicit -hwndparent, else our actual parent window.
 * A normal top-level KiTTY has no parent, so this is NULL and behaviour is
 * unchanged. */
static HWND kitty_embed_host(HWND h)
{
    if (kitty_hwnd_parent) return kitty_hwnd_parent;
    /* mRemoteNG (and the Remote4Support fork) embed by calling SetParent WITHOUT
     * setting WS_CHILD. For such a window GetParent() returns the OWNER (NULL),
     * not the parent -- so it misses the embed. GetAncestor(GA_PARENT) returns
     * the true parent; if that's not the desktop, we're embedded in a host. */
    HWND p = GetAncestor(h, GA_PARENT);
    if (p && p != GetDesktopWindow())
        return p;
    return NULL;
}
#define KITTY_EMBED_HOST(h)  kitty_embed_host(h)
#define KITTY_IS_EMBEDDED(h) (kitty_embed_host(h) != NULL)
#else
#define KITTY_EMBEDDED() 0
#define KITTY_EMBED_HOST(h)  (NULL)
#define KITTY_IS_EMBEDDED(h) 0
#endif

struct WinGuiSeatListNode wgslisthead = {
    .next = &wgslisthead, .prev = &wgslisthead,
};

#define IS_HIGH_VARSEL(wch1, wch2) \
    ((wch1) == 0xDB40 && ((wch2) >= 0xDD00 && (wch2) <= 0xDDEF))
#define IS_LOW_VARSEL(wch) \
    (((wch) >= 0x180B && (wch) <= 0x180D) || /* MONGOLIAN FREE VARIATION SELECTOR */ \
     ((wch) >= 0xFE00 && (wch) <= 0xFE0F)) /* VARIATION SELECTOR 1-16 */

static HDC make_hdc(WinGuiSeat *wgs);
static void free_hdc(WinGuiSeat *wgs, HDC hdc);
static bool wintw_setup_draw_ctx(TermWin *);
static void wintw_draw_text(TermWin *, int x, int y, wchar_t *text, int len,
                            unsigned long attrs, int lattrs, truecolour tc);
static void wintw_draw_cursor(TermWin *, int x, int y, wchar_t *text, int len,
                              unsigned long attrs, int lattrs, truecolour tc);
static void wintw_draw_trust_sigil(TermWin *, int x, int y);
#ifdef MOD_PERSO
static void wintw_draw_fringe(TermWin *, int x, int y, wchar_t *text, int len,
                              unsigned long attrs, int lattrs, truecolour tc,
                              int clip_x0, int clip_x1);
#endif
static int wintw_char_width(TermWin *, int uc);
static void wintw_free_draw_ctx(TermWin *);
static void wintw_set_cursor_pos(TermWin *, int x, int y);
static void wintw_set_raw_mouse_mode(TermWin *, bool enable);
static void wintw_set_raw_mouse_mode_pointer(TermWin *, bool enable);
static void wintw_set_scrollbar(TermWin *, int total, int start, int page);
static void wintw_bell(TermWin *, int mode);
/* Client-area layout helpers (defined by recompute_window_offset), used by
 * the window set-up above them. */
static int strip_width(WinGuiSeat *wgs);

static void set_extra_from_rects(WinGuiSeat *wgs, const RECT *wr,
                                 const RECT *cr);
static void wintw_clip_write(
    TermWin *, int clipboard, wchar_t *text, int *attrs,
    truecolour *colours, int len, bool must_deselect);
static void wintw_clip_request_paste(TermWin *, int clipboard);
static void wintw_refresh(TermWin *);
static void wintw_request_resize(TermWin *, int w, int h);
static void wintw_set_title(TermWin *, const char *title, int codepage);
static void wintw_set_icon_title(TermWin *, const char *icontitle,
                                 int codepage);
static void wintw_set_minimised(TermWin *, bool minimised);
static void wintw_set_maximised(TermWin *, bool maximised);
static void wintw_move(TermWin *, int x, int y);
static void wintw_set_zorder(TermWin *, bool top);
static void wintw_palette_set(TermWin *, unsigned, unsigned, const rgb *);
static void wintw_palette_get_overrides(TermWin *, Terminal *);
#ifdef MOD_PERSO
static bool kitty_ctx_tint_apply(WinGuiSeat *wgs);
static void kitty_ctx_tint_forget(void);
static void kitty_ctx_tint_repaint(WinGuiSeat *wgs);
static void kitty_ctxcrumb_refresh(WinGuiSeat *wgs);
#endif
static void wintw_unthrottle(TermWin *win, size_t bufsize);

static const TermWinVtable windows_termwin_vt = {
    .setup_draw_ctx = wintw_setup_draw_ctx,
    .draw_text = wintw_draw_text,
    .draw_cursor = wintw_draw_cursor,
    .draw_trust_sigil = wintw_draw_trust_sigil,
#ifdef MOD_PERSO
    .draw_fringe = wintw_draw_fringe,
#endif
    .char_width = wintw_char_width,
    .free_draw_ctx = wintw_free_draw_ctx,
    .set_cursor_pos = wintw_set_cursor_pos,
    .set_raw_mouse_mode = wintw_set_raw_mouse_mode,
    .set_raw_mouse_mode_pointer = wintw_set_raw_mouse_mode_pointer,
    .set_scrollbar = wintw_set_scrollbar,
    .bell = wintw_bell,
    .clip_write = wintw_clip_write,
    .clip_request_paste = wintw_clip_request_paste,
    .refresh = wintw_refresh,
    .request_resize = wintw_request_resize,
    .set_title = wintw_set_title,
    .set_icon_title = wintw_set_icon_title,
    .set_minimised = wintw_set_minimised,
    .set_maximised = wintw_set_maximised,
    .move = wintw_move,
    .set_zorder = wintw_set_zorder,
    .palette_set = wintw_palette_set,
    .palette_get_overrides = wintw_palette_get_overrides,
    .unthrottle = wintw_unthrottle,
};

static HICON trust_icon = INVALID_HANDLE_VALUE;

const bool share_can_be_downstream = true;
const bool share_can_be_upstream = true;

static bool is_utf8(WinGuiSeat *wgs)
{
    return wgs->ucsdata.line_codepage == CP_UTF8;
}

static bool win_seat_is_utf8(Seat *seat)
{
    WinGuiSeat *wgs = container_of(seat, WinGuiSeat, seat);
    return is_utf8(wgs);
}

static char *win_seat_get_ttymode(Seat *seat, const char *mode)
{
    WinGuiSeat *wgs = container_of(seat, WinGuiSeat, seat);
    return term_get_ttymode(wgs->term, mode);
}

static StripCtrlChars *win_seat_stripctrl_new(
    Seat *seat, BinarySink *bs_out, SeatInteractionContext sic)
{
    WinGuiSeat *wgs = container_of(seat, WinGuiSeat, seat);
    return stripctrl_new_term(bs_out, false, 0, wgs->term);
}

static size_t win_seat_output(
    Seat *seat, SeatOutputType type, const void *, size_t);
static bool win_seat_eof(Seat *seat);
static SeatPromptResult win_seat_get_userpass_input(Seat *seat, prompts_t *p);
#ifdef MOD_RECONNECT
/* KiTTY auto-reconnect: fired (via the seat vtable) when the main SSH channel
 * opens post-auth. Marks this session as having connected at least once, which
 * gates SSH reconnect. Runs in the kitty target where SetSSHConnected links;
 * no change to the ssh/ library (keeps plink/pscp/psftp unaffected). */
static void win_seat_notify_session_started(Seat *seat)
{
    WinGuiSeat *wgs = container_of(seat, WinGuiSeat, seat);
    SetSSHConnected(1);
#ifdef MOD_RECONNECT
    /* This SSH session has now completed authentication at least once, so a
     * later network drop is a genuine reconnect candidate (an auth failure,
     * which never reaches here, is not). */
    wgs->ever_authenticated = true;
    kitty_reconnect_logged_in();   /* hknet/KiTTY#66: counters and backoff reset */
#endif
    /* KiTTY: SSH session is (re)connected post-auth - restore the normal
     * window icon so a prior SetConnBreakIcon() drop no longer shows. */
    kitty_restore_icon(wgs->term_hwnd, wgs->conf);
#ifdef MOD_PERSO
    /* KiTTY: kick off the async update check once per process, and (once) show a
     * cached "update available" notice here at the clean top of the session.
     * The fetch is async (worker thread refreshing a registry cache); only this
     * synchronous, top-of-session render touches the terminal, so a full-screen
     * TUI is never corrupted by a mid-session injection. */
    /* An application setting now, not a per-session one: see
     * kitty_check_update_enabled() in kitty/kitty_win.c. */
    /*
     * KiTTY: the saved-session list is showing an older KiTTY's or PuTTY's
     * sessions, decided by "auto" on some earlier start. Say so ONCE.
     *
     * Here rather than only in the configuration box, because someone who
     * starts straight into a session - from the launcher, from a shortcut -
     * never looks at that list and would never be told. The bit is cleared as
     * the notice goes up, so the box's own line can still do its half.
     */
    {
        static int foreign_notice_shown = 0;
        if (!foreign_notice_shown &&
            kitty_foreign_notice_pending(KITTY_FOREIGN_NOTICE_STARTUP)) {
            foreign_notice_shown = 1;
            kitty_foreign_notice_clear(KITTY_FOREIGN_NOTICE_STARTUP);
            kitty_notice_show(
                KT_TWIN_OLDSESS_TITLE,
                KT_TWIN_OLDSESS_TEXT,
                RGB(0, 100, 0), GetNoticeSeconds(), wgs->term_hwnd,
                WM_KITTY_FOREIGN_SESSIONS);
        }
    }
    if (kitty_check_update_enabled()) {
        kitty_start_update_check();
        static int update_notice_shown = 0;
        if (!update_notice_shown) {
            char nb[512];
            if (kitty_update_notice(nb, sizeof(nb))) {
                update_notice_shown = 1;
                /* nb is UTF-8; render as Unicode via term_data_wide so it is
                 * encoded into the terminal's current charset (no mojibake). */
                WCHAR wnb[512];
                int wn = MultiByteToWideChar(CP_UTF8, 0, nb, -1, wnb, lenof(wnb));
                if (wn > 1)
                    term_data_wide(wgs->term, wnb, (size_t)(wn - 1)); /* drop NUL */
                else
                    term_data(wgs->term, nb, strlen(nb));             /* fallback */
            }
        }
    }
#endif
}
#endif

static void win_seat_notify_remote_exit(Seat *seat);
static void win_seat_connection_fatal(Seat *seat, const char *msg);
#ifdef MOD_RECONNECT
static void win_seat_notify_session_started(Seat *seat);
#endif
static void win_seat_nonfatal(Seat *seat, const char *msg);
static void win_seat_update_specials_menu(Seat *seat);
#ifdef MOD_PERSO
static void kitty_serial_menu_update_wgs(WinGuiSeat *wgs);
#endif
static void win_seat_set_busy_status(Seat *seat, BusyStatus status);
static void win_seat_set_trust_status(Seat *seat, bool trusted);
static bool win_seat_can_set_trust_status(Seat *seat);
static bool win_seat_get_cursor_position(Seat *seat, int *x, int *y);
static bool win_seat_get_window_pixel_size(Seat *seat, int *x, int *y);

static const SeatVtable win_seat_vt = {
    .output = win_seat_output,
    .eof = win_seat_eof,
    .sent = nullseat_sent,
    .banner = nullseat_banner_to_stderr,
    .get_userpass_input = win_seat_get_userpass_input,
#ifdef MOD_RECONNECT
    .notify_session_started = win_seat_notify_session_started,
#else
    .notify_session_started = nullseat_notify_session_started,
#endif
    .notify_remote_exit = win_seat_notify_remote_exit,
    .notify_remote_disconnect = nullseat_notify_remote_disconnect,
    .connection_fatal = win_seat_connection_fatal,
    .nonfatal = win_seat_nonfatal,
    .update_specials_menu = win_seat_update_specials_menu,
    .get_ttymode = win_seat_get_ttymode,
    .set_busy_status = win_seat_set_busy_status,
    .confirm_ssh_host_key = win_seat_confirm_ssh_host_key,
    .confirm_weak_crypto_primitive = win_seat_confirm_weak_crypto_primitive,
    .confirm_weak_cached_hostkey = win_seat_confirm_weak_cached_hostkey,
    .prompt_descriptions = win_seat_prompt_descriptions,
    .is_utf8 = win_seat_is_utf8,
    .echoedit_update = nullseat_echoedit_update,
    .get_display = nullseat_get_display,
    .get_windowid = nullseat_get_windowid,
    .get_window_pixel_size = win_seat_get_window_pixel_size,
    .stripctrl_new = win_seat_stripctrl_new,
    .set_trust_status = win_seat_set_trust_status,
    .can_set_trust_status = win_seat_can_set_trust_status,
    .has_mixed_input_stream = nullseat_has_mixed_input_stream_yes,
    .verbose = nullseat_verbose_yes,
    .interactive = nullseat_interactive_yes,
    .get_cursor_position = win_seat_get_cursor_position,
};

#ifdef MOD_RECONNECT
static void close_session(void *vctx);   /* defined below; used by reconnect path */

/*
 * KiTTY (hknet/KiTTY#66): reconnect by failure condition.
 *
 * kitty/kitty_reconnect.c keeps what the current attempt reached; the SSH
 * layer reports it through kitty_connstage_hook. Only this window's own Seat
 * counts - a jump host's connection runs on a Seat of its own - and a
 * TempSeat (the host-key phase) stands for the real one.
 */
static WinGuiSeat *kr_wgs;
extern bool kitty_seat_peer_closed(Seat *seat, bool now);   /* dialog.c */

static void kitty_reconnect_stage_hook(Seat *seat, KittyConnStage stage,
                                       ptrlen data)
{
    if (seat && is_tempseat(seat))
        seat = tempseat_get_real(seat);
    if (!kr_wgs || seat != &kr_wgs->seat)
        return;
    if (stage == KCS_PEER_CLOSED) {
        /* the server closed: a host-key question still open ends with it
         * (dialog.c), and a key press may then connect again */
        if (kitty_seat_peer_closed(seat, ptrlen_eq_string(data, "now")))
            kr_wgs->closed_unanswered = true;
        return;
    }
    if (stage == KCS_SSH_GONE) {
        kitty_seat_questions_drop(seat);   /* never call the freed layers */
        return;
    }
    kitty_reconnect_stage(stage, data);
}

static void kitty_reconnect_attempt_start(WinGuiSeat *wgs)
{
    kr_wgs = wgs;
    kitty_connstage_hook = kitty_reconnect_stage_hook;
    kitty_reconnect_attempt_begin();
}

/* The decision after a failed attempt. True: an attempt is scheduled -
 * TIMER_RECONNECT after wgs->kr_delay_ms, or, with *wait set, the agent
 * poll TIMER_RECONNECT_WAIT. False: stop; the caller shows the error. Every
 * decision goes to the Event Log with the error text, on one line. */
static bool kitty_reconnect_failure(WinGuiSeat *wgs, const char *msg,
                                    bool *wait)
{
    KrDecision d;
    char *line, *p, *ev;

    *wait = false;
    if (kitty_reconnect_attempt_logged_in()) {
        /* a session that was in has dropped: reconnect, as always */
        wgs->kr_delay_ms = kitty_reconnect_drop_delay(
            GetReconnectDelay(), GetReconnectMaxDelay(), GetReconnectBackoff());
        return true;
    }
    /* what this session could log in with: the agent only when the session
     * uses it and it holds a key (an empty agent offers nothing); a key file
     * or a certificate file; GSSAPI when the session tries it */
    d = kitty_reconnect_decide(
        msg,
        conf_get_bool(wgs->conf, CONF_tryagent) && kitty_reconnect_agent_keys() > 0,
        !filename_is_null(conf_get_filename(wgs->conf, CONF_keyfile)) ||
        !filename_is_null(conf_get_filename(wgs->conf, CONF_detached_cert)),
        conf_get_bool(wgs->conf, CONF_try_gssapi_auth),
        conf_get_int(wgs->conf, CONF_reconnect_login) != 0,
        GetReconnectDelay(), GetReconnectMaxDelay(), GetReconnectBackoff());
    line = dupstr(msg ? msg : "");
    for (p = line; *p; p++)
        if (*p == '\r' || *p == '\n')
            *p = ' ';
    if (d.wait_unlock) {
        ev = dupprintf(KT_RC_LOG_WAIT, kitty_reconnect_cond_label(d.cond), line);
        *wait = true;
    } else if (d.retry) {
        ev = dupprintf(KT_RC_LOG_RETRY, kitty_reconnect_cond_label(d.cond), line,
                       kitty_reconnect_action_label(d.action), d.attempt,
                       d.delay_ms / 1000);
    } else {
        ev = dupprintf(KT_RC_LOG_STOP, kitty_reconnect_cond_label(d.cond), line);
    }
    lp_eventlog(&wgs->logpolicy, ev);
    if (d.wait_unlock && wgs->term)
        kitty_term_print_inline_error(wgs->term, ev, 0);
    sfree(ev);
    sfree(line);
    if (d.cond == KR_OTHER)
        lp_eventlog(&wgs->logpolicy, KT_RC_LOG_REPORT);
    if (kitty_reconnect_hint(msg))
        lp_eventlog(&wgs->logpolicy, kitty_reconnect_hint(msg));
    wgs->kr_delay_ms = d.delay_ms;
    return d.retry || d.wait_unlock;
}
#endif
#ifdef MOD_PERSO
/*
 * KiTTY: a key file in an old or weakly protected PPK format - a notice and
 * an Event Log line of this window, never a box: the login goes on. Version
 * 1 has no integrity check (PuTTY's modal box for it came in the middle of
 * the SSH login). An encrypted version 2 file derives its key from the
 * passphrase with SHA-1, where version 3 - kittygen's default - uses Argon2.
 * An unencrypted version 2 file has no passphrase to protect: nothing to
 * report. Every key file a login opens comes here (ppk_format_hook,
 * sshpubk.c): the session's own and a jump host's. The session's own is
 * also looked at before each connection, so it is reported even when the
 * connection never gets to the login. Once per file per process: a
 * reconnect or Restart Session repeats nothing. true = handled (sshpubk.c
 * then leaves out the old-format box); false before the window has a seat.
 */
static WinGuiSeat *kf_wgs = NULL;
static bool kitty_ppk_format_hook(const Filename *kf, unsigned ver, bool enc)
{
    static char *seen[16];
    static int nseen = 0;
    WinGuiSeat *wgs = kf_wgs;
    const char *path, *title, *fmt;
    char *text;
    int i;

    if (!wgs)
        return false;
    if (ver == 1) {
        title = KT_KEYFILE_OLD_TITLE;
        fmt = KT_KEYFILE_OLD_FMT;
    } else if (ver == 2 && enc) {
        title = KT_KEYFILE_WEAK_TITLE;
        fmt = KT_KEYFILE_WEAK_FMT;
    } else {
        return true;
    }
    path = filename_to_str(kf);
    for (i = 0; i < nseen; i++)
        if (!strcmp(seen[i], path))
            return true;
    if (nseen < (int)lenof(seen))
        seen[nseen++] = dupstr(path);
    text = dupprintf(fmt, path);
    lp_eventlog(&wgs->logpolicy, text);
    kitty_notice_show(title, text, RGB(190, 110, 0), GetNoticeSeconds(),
                      NULL, 0);
    sfree(text);
    return true;
}

/* The spinner beside "Decrypting the key..." (ssh/userauth2-client.c):
 * in the terminal each frame drawn over the last with a backspace (1). */
extern int (*kitty_decrypt_spinner_hook)(Seat *seat);
static int kitty_win_decrypt_spinner(Seat *seat)
{
    (void)seat;
    return 1;
}

/* Before each connection: the hook armed for this window, and the
 * session's own key file looked at. */
static void kitty_report_keyfile_format(WinGuiSeat *wgs)
{
    Filename *kf = conf_get_filename(wgs->conf, CONF_keyfile);
    unsigned ver = 0;
    bool enc = false;

    kf_wgs = wgs;
    ppk_format_hook = kitty_ppk_format_hook;
    kitty_decrypt_spinner_hook = kitty_win_decrypt_spinner;
    if (kf && !filename_is_null(kf) && ppk_format_f(kf, &ver, &enc))
        kitty_ppk_format_hook(kf, ver, enc);
}
#endif
/* KiTTY: a Local session (PROT_CONPTY): a local program, no network - no
 * reconnect, its own exit and failure lines */
static inline bool kitty_session_is_local(Conf *conf)
{
    return conf_get_int(conf, CONF_protocol) == PROT_CONPTY;
}

#ifdef MOD_PERSO
/*
 * KiTTY: [KiTTY] sessioneventlog=yes - the session's records in the Windows
 * Event Log (kitty_winevent.h, IDs 200-230). The switch is read once per
 * process; with it off every record call returns at once. Each connection
 * (a reconnect too) names its target here.
 */
static void kitty_wev_start(WinGuiSeat *wgs, const struct BackendVtable *vt)
{
    static bool read = false;
    if (!read) {
        char v[16] = "";
        int ReadParameterN(const char *, const char *, char *, size_t);
        read = true;
        kitty_wev_configure(KITTY_EVB_KITTY,
                            ReadParameterN(KI_SECTION_KITTY, KI_SESSIONEVENTLOG,
                                           v, sizeof(v)) && !stricmp(v, "yes"));
    }
    if (!kitty_wev_enabled())
        return;
    kitty_wev_main_seat(&wgs->seat);
    kitty_wev_session_name(conf_get_str(wgs->conf, CONF_sessionname));
    if (vt && vt->protocol == PROT_SERIAL)   /* the line and its speed */
        kitty_wev_target(conf_get_str(wgs->conf, CONF_serline),
                         conf_get_int(wgs->conf, CONF_serspeed), vt->id);
    else if (vt && vt->protocol == PROT_CONPTY) {   /* Local: the program */
        char *prog = conpty_program_name(wgs->conf);
        kitty_wev_target(prog, -1, vt->id);   /* no port: the field stays empty */
        sfree(prog);
    } else
        kitty_wev_target(conf_get_str(wgs->conf, CONF_host),
                         conf_get_int(wgs->conf, CONF_port), vt ? vt->id : "");
}
#else
/* the stock PuTTY build: no records */
static void kitty_wev_start(WinGuiSeat *wgs, const struct BackendVtable *vt)
{
    (void)wgs;
    (void)vt;
}
#endif

static void start_backend_connect(WinGuiSeat *wgs);
static void start_backend_connect_ex(WinGuiSeat *wgs, const char *refusal);

#ifdef MOD_PORTKNOCKING
/* KiTTY: the knock sequence is out - connect now */
static void kitty_knock_done_gui(void *ctx)
{
    WinGuiSeat *wgs = (WinGuiSeat *)ctx;

    wgs->knock = NULL;
    start_backend_connect(wgs);
}

/* KiTTY: a knock through the proxy failed or got no answer, or a UDP knock
 * kept the sequence from going through the proxy - also in the terminal,
 * where a later connection failure is read */
static void kitty_knock_note_gui(void *ctx, const char *line)
{
    WinGuiSeat *wgs = (WinGuiSeat *)ctx;

    if (wgs->term)
        kitty_term_print_inline_error(wgs->term, line, 0);
}
#endif

static void start_backend(WinGuiSeat *wgs)
{
#ifdef MOD_PORTKNOCKING
    /* KiTTY: Restart Session or a reconnect while a sequence runs - the
     * running sequence connects when it is done */
    if (wgs->knock)
        return;
#endif
    wgs->cmdline_get_passwd_state = cmdline_get_passwd_input_state_new;

#ifdef MOD_RECONNECT
    kitty_reconnect_attempt_start(wgs);   /* a new attempt: nothing reached yet */
    wgs->closed_unanswered = false;
    /* any attempt ends a wait for an agent key - Enter or Restart Session
     * during the wait must not leave the poll to start a second one later */
    KillTimer(wgs->term_hwnd, TIMER_RECONNECT_WAIT);
#endif

#ifdef MOD_PORTKNOCKING
    /*
     * KiTTY feature: port knocking. The sequence runs from the event loop,
     * so a pause leaves the window working, along the route the connection
     * is about to take: the proxy override is applied to a throwaway copy
     * here exactly as below. The backend starts from the done callback.
     */
    if (conf_get_str(wgs->conf, CONF_portknockingoptions)[0]) {
        Conf *kc = conf_copy(wgs->conf);
#ifdef MOD_PROXY
        conf_set_int(kc, CONF_proxy_chain_max, GetProxyChainMax());
        kitty_proxy_select(kc);
#endif
        char *refusal = NULL;
        wgs->knock = kitty_knock_start(kc, wgs->logctx,
                                       kitty_knock_done_gui,
                                       kitty_knock_note_gui, wgs, &refusal);
        conf_free(kc);
        if (wgs->knock)
            return;
        if (refusal) {
            /* a sequence that cannot be sent as configured: no connection,
             * the failure shown as a connection's own */
            start_backend_connect_ex(wgs, refusal);
            sfree(refusal);
            return;
        }
    }
#endif
    start_backend_connect(wgs);
}

static void start_backend_connect(WinGuiSeat *wgs)
{
    start_backend_connect_ex(wgs, NULL);
}

/* refusal: KiTTY's port knocking refused the sequence - no connection is
 * tried, the failure takes the path of a connection that failed */
static void start_backend_connect_ex(WinGuiSeat *wgs, const char *refusal)
{
    const struct BackendVtable *vt;
    /* KiTTY: realhost NULL - a refused knock and a backend that fails before
     * naming a host both reach connect_failed, which frees it */
    char *error, *realhost = NULL;
    int i;

    if (refusal) {
        error = dupstr(refusal);
        goto connect_failed;
    }

    vt = backend_vt_from_conf(wgs->conf);
    kitty_wev_start(wgs, vt);   /* KiTTY: event 200 names this target */
#ifdef MOD_PERSO
    /* KiTTY: an antiidle= text too long for its buffer, on the record */
    kitty_antiidle_report_cut(wgs->logctx);
#endif

#ifdef MOD_PROXY
    /*
     * KiTTY feature: apply the selected proxy override for THIS CONNECTION ONLY.
     *
     * WARNING: Applied to a THROWAWAY COPY, never to wgs->conf. It used to be applied
     * to the seat's own conf, and that destroyed user data: the preset's fields
     * were written over the session's own proxy settings, so anything that later
     * saved the session persisted them - and a proxy password that existed only
     * in that session was gone. It also left sessions in a split state, with the
     * stored fields saying one thing and the remembered choice another, so which
     * proxy you got depended on whether you had connected before saving.
     * The rule is that an override may amend the connection and must never
     * rewrite the stored session.
     *
     * Safe because backends copy the Conf they are given (ssh_init does
     * conf_copy), so the connection keeps its own copy after this function
     * returns and the temporary can be freed immediately.
     *
     * Everything else here still reads wgs->conf, which is correct: the session
     * is unchanged, and only the transport is being routed differently.
     */
    /* KiTTY: publish the proxy-chain limit into the Conf. proxy/sshproxy.c enforces
     * it but is built without MOD_PERSO, so it cannot read the kitty.ini value
     * itself; the Conf is the only channel it shares with us. NOT_SAVED, so this
     * never reaches a session file. */
    conf_set_int(wgs->conf, CONF_proxy_chain_max, GetProxyChainMax());

    Conf *connconf = wgs->conf;
    Conf *proxyconf = NULL;
    {
        Conf *tmp = conf_copy(wgs->conf);
        kitty_proxy_select(tmp);
        /* Whether workplace proxy mode routed THIS connection - recorded now,
         * because it stays true of the connection for as long as it lives, and
         * the mode itself can be switched off meanwhile. Every start path comes
         * through here, including auto-reconnect and Restart Session, so a
         * reconnect re-answers the question rather than inheriting the answer. */
        wgs->workplace_proxied = (kitty_workplace_applied != 0);
        if (conf_get_int(tmp, CONF_proxy_type) !=
            conf_get_int(wgs->conf, CONF_proxy_type) ||
            strcmp(conf_get_str(tmp, CONF_proxy_host),
                   conf_get_str(wgs->conf, CONF_proxy_host)) ||
            conf_get_int(tmp, CONF_proxy_port) !=
            conf_get_int(wgs->conf, CONF_proxy_port)) {
            /* an override really is in force - connect through the copy */
            proxyconf = tmp;
            connconf = tmp;
        }
        /* Tell the transfer helpers how this connection is really reaching the
         * host, BEFORE the copy goes: it is freed either here or as soon as
         * backend_init() returns, and they read the session Conf, which by
         * design does not know. Recorded from the resolved copy in both cases,
         * not only when the test above fired: that test asks whether to connect
         * differently, and credentials alone do not change that answer while
         * they do change what WinSCP must be told. When nothing was overridden
         * the copy still holds the session's own settings, so recording it is
         * the same answer either way. Every connect comes through here, so a
         * reconnect re-answers rather than leaving the old answer standing. */
        kitty_proxy_record_connection(tmp);
        if (!proxyconf)
            conf_free(tmp);       /* nothing overridden; keep it simple */
    }
#else
    Conf *connconf = wgs->conf;
#endif

#ifdef MOD_PERSO
    /*
     * KiTTY: (re-)arm the session's login script for the connection about to be
     * made. ReadInitScript self-skips when nothing is stored.
     *
     * Here rather than at session setup, because ManageInitScript CONSUMES entries
     * as they match: once a script has run it is spent, so a session that drops
     * and reconnects would log in the first time and then sit at a login prompt
     * for ever - precisely the case auto-reconnect exists for. Classic KiTTY
     * re-armed it in both of its reconnect paths for this reason.
     *
     * start_backend is the one funnel for initial connect, Restart Session and
     * MOD_RECONNECT auto-reconnect alike (see the MOD_PROXY note above), so one
     * call covers what classic needed three for.
     *
     * Re-reading from the Conf is what makes this work: ManageInitScript mutates
     * only the runtime copy, so CONF_scriptfilecontent still holds the whole
     * script. It is also why the -loginscript command line stays safe - that path
     * writes what it loaded into the Conf, so re-arming reproduces it rather than
     * overwriting it.
     */
    ReadInitScript(NULL);

    /*
     * ...and RESET the SESSION > SCRIPTING (rutty) engine, for the same reason
     * and in the same place. kitty_script_send_file() refuses while a script is
     * still marked as running - and a script interrupted by a drop is exactly
     * that, so without this the next connect would be refused for ever
     * (hknet/KiTTY#36 covered the arming half; this is the reset half).
     * kitty_script_stop() is safe when nothing is running and logs nothing.
     *
     * The script itself is STARTED after backend_init below, not here: the
     * engine can only match output received after it starts, so it has to be
     * observing before the connection's first byte can arrive.
     */
    if (conf_get_int(wgs->conf, CONF_script_mode) == 1) {
        Filename *sf = conf_get_filename(wgs->conf, CONF_scriptfile);
        if (sf && filename_to_str(sf)[0])
            kitty_script_stop();
    }

    /*
     * KiTTY: the window's identity for the far end (cyd01/KiTTY#473). The
     * %KITTY_...% tokens in the environment-variable VALUES and in the SSH
     * remote command are expanded here, once per connection attempt, into a
     * throwaway copy handed to the backend - the same rule as the proxy
     * override above: the stored session keeps the tokens, so Change
     * Settings and Save show and write what was typed, and a reconnect after
     * a rename sends the new name. NULL = nothing to expand.
     */
    Conf *identconf = kitty_winident_conf(wgs, connconf);
    if (identconf)
        connconf = identconf;
#endif

#ifdef MOD_PERSO
    kitty_report_keyfile_format(wgs);
#endif
    seat_set_trust_status(&wgs->seat, true);
    /* connconf == wgs->conf unless a proxy override is in force, in which case it
     * is the throwaway copy carrying it (see the MOD_PROXY note above). Host,
     * port and the TCP options are identical in both - only the proxy differs. */
    error = backend_init(vt, &wgs->seat, &wgs->backend, wgs->logctx, connconf,
                         conf_get_str(wgs->conf, CONF_host),
                         conf_get_int(wgs->conf, CONF_port),
                         &realhost,
                         conf_get_bool(wgs->conf, CONF_tcp_nodelay),
                         conf_get_bool(wgs->conf, CONF_tcp_keepalives));
    /* KiTTY: the host key migration flag of the "Migrate host key" Yes
     * (kitty_hkverify_restart) serves this one connection: the backend has
     * its own copy. A later Restart Session or reconnect shows the message
     * box again. */
    conf_set_bool(wgs->conf, CONF_ssh_migrate_hostkey, false);
    /* KiTTY: event 200 for a serial line - opened here, no socket reports
     * it (a network connection's comes from backend_socket_log) */
    if (!error && vt && vt->protocol == PROT_SERIAL)
        kitty_wev_session_open(&wgs->seat,
                               conf_get_str(wgs->conf, CONF_serline), "");
#ifdef MOD_PERSO
    /* KiTTY: and for a Local session, the program it started */
    if (!error && vt && vt->protocol == PROT_CONPTY) {
        char *prog = conpty_program_name(wgs->conf);
        kitty_wev_session_open(&wgs->seat, prog, "");
        sfree(prog);
    }
#endif
#ifdef MOD_PERSO
    /* The backend has taken its own copy by now. */
    if (identconf) { conf_free(identconf); identconf = NULL; connconf = wgs->conf; }
#endif
#ifdef MOD_PROXY
    /* The backend has taken its own copy by now. */
    if (proxyconf) { conf_free(proxyconf); proxyconf = NULL; connconf = wgs->conf; }
#endif
  connect_failed:
    if (error) {
        char *str = dupprintf("%s Error", kitty_product_name());
        char *msg;
        if (cmdline_tooltype & TOOLTYPE_NONNETWORK) {
            /* Special case for pterm. */
            msg = dupprintf("Unable to open terminal:\n%s", error);
#ifdef MOD_PERSO
        } else if (kitty_session_is_local(wgs->conf)) {
            /* KiTTY: a Local session started no program - no connection,
             * no host */
            char *prog = conpty_program_name(wgs->conf);
            msg = dupprintf(KT_TWIN_LOCAL_START_FAILED_FMT, prog, error);
            sfree(prog);
#endif
        } else {
            msg = dupprintf("Unable to open connection to\n%s\n%s",
                            conf_dest(wgs->conf), error);
        }
        sfree(realhost);
        sfree(error);
#ifdef MOD_RECONNECT
        /* hknet/KiTTY#66: a connect that failed here never reached a login
         * (a name lookup, a refused or timed-out connection) - the condition
         * table decides, with the backoff */
        bool rc_wait = false;
        if (!refusal && GetAutoreconnectFlag() &&
            conf_get_int(wgs->conf, CONF_failure_reconnect)
            && wgs->ever_authenticated &&
            !kitty_session_is_local(wgs->conf) &&   /* no reconnect for Local */
            kitty_reconnect_failure(wgs, msg, &rc_wait)) {
            lp_eventlog(&wgs->logpolicy, msg);
            sfree(str); sfree(msg);
            SetSSHConnected(0);
            SetConnBreakIcon(wgs->term_hwnd);
            wgs->session_closed = true;
#ifdef MOD_PERSO
            kitty_winprop_closed(wgs->term_hwnd, true);   /* the launcher's "(disconnected)" */
#endif
            queue_toplevel_callback(close_session, wgs);
            lp_eventlog(&wgs->logpolicy,
                        KT_TWIN_LOG_CONNECT_FAILED_RECONNECT);
            SetTimer(wgs->term_hwnd,
                     rc_wait ? TIMER_RECONNECT_WAIT : TIMER_RECONNECT,
                     wgs->kr_delay_ms, NULL);
            return;
        }
#endif
#ifdef MOD_PERSO
        /*
         * KiTTY: the one detection workplace proxy mode is worth having.
         * This connection went through the
         * mode's proxy and did not come up - overwhelmingly because the user has
         * left the place where that proxy exists. Ask, at the exact moment it
         * matters, instead of leaving them to work out why nothing connects any
         * more.
         *
         * It replaces the ordinary failure box rather than adding a second one,
         * and it states what happened rather than blaming the proxy: the failure
         * could equally be the far end. Answering No leaves the mode alone.
         * After the question the window stays, as below (Restart Session
         * connects again, without the proxy if Yes switched the mode off);
         * a missing terminal keeps the exit.
         */
        bool wp_asked = false;
        {
            char wp[256];
            if (!refusal && wgs->workplace_proxied &&
                kitty_workplace_query(wp, sizeof(wp))) {
                char *q = dupprintf(
                    KT_TWIN_WORKPLACE_FAILED_Q, msg, wp);
                if (kitty_confirm_box(NULL, KT_CAP_CONNECTION_FAILED, q, NULL))
                    kitty_workplace_request(0, 0);
                sfree(q);
                if (!wgs->term) {
                    sfree(str);
                    sfree(msg);
                    exit(0);
                }
                wp_asked = true;
            }
        }
#endif
#ifdef MOD_PERSO
        /*
         * KiTTY (upstream cyd01/KiTTY #548, the last leftover of it): the
         * INITIAL connect failure - a host that does not resolve, a refused
         * port - used to be the one error that ignored `modalerrors` entirely.
         * Every other error surface honours it; this one always popped a box
         * and then exit(0)'d the process, so a mistyped hostname made the
         * window vanish behind an OK-click.
         *
         * Now it follows the same rule as connection_fatal: inline in the
         * terminal, window LEFT OPEN with the WARNING: titlebar marker, so the reason
         * can be read (and copied) and the user closes when ready. Restart
         * Session is right there for a typo.
         *
         * Where boxes are configured (modalerrors) the box comes first and
         * the window then stays the same way: a failed Restart Session or
         * auto-reconnect no longer closes a window that was open. The box
         * and exit(0) remain when there is no
         * terminal to print into - printing where nothing can be seen is
         * worse than a box.
         */
        if (wgs->term) {
            if (GetModalErrorsFlag() && !wp_asked)
                kitty_info_box(NULL, str, msg, NULL);
            /* Name the window after what we FAILED to reach, before closing the
             * session down: the normal title is set further below, which this
             * path never reaches, so without this a failed window is called
             * plain "KiTTY" and ten of them are indistinguishable. */
            if (kitty_session_is_local(wgs->conf)) {
                /* a Local session: the program it did not start */
                char *prog = conpty_program_name(wgs->conf);
                term_setup_window_titles(wgs->term, prog);
                sfree(prog);
            } else
                term_setup_window_titles(wgs->term,
                                         conf_get_str(wgs->conf, CONF_host));
            kitty_term_print_inline_error(wgs->term, msg, true);
            show_mouseptr(wgs, true);
            wgs->error_close = true; /* WARNING: + "(disconnected)" via close_session */
            queue_toplevel_callback(close_session, wgs);
            sfree(str);
            sfree(msg);
            return;                    /* NOT exit(0): the window stays up */
        }
#endif
        kitty_info_box(NULL, str, msg, NULL);
        sfree(str);
        sfree(msg);
        exit(0);
    }
#ifdef KITTY_TEST_BUILD_LABEL
    /* Test builds only: KITTY_TEST_NONFATAL="<text>" raises a non-fatal
     * error once, after the first start. On Windows only a jump host relays
     * one (proxy/sshproxy.c) and nothing raises one there, so a test of
     * win_seat_nonfatal's box has no other way in. */
    {
        static bool test_nonfatal_done = false;
        char tnf[256];
        DWORD tn = GetEnvironmentVariableA("KITTY_TEST_NONFATAL", tnf,
                                           sizeof(tnf));
        if (!test_nonfatal_done && tn && tn < sizeof(tnf)) {
            test_nonfatal_done = true;
            seat_nonfatal(&wgs->seat, "%s", tnf);
        }
    }
#endif
#ifdef MOD_PERSO
    /*
     * KiTTY: START the Session > Scripting (rutty) script for this connection,
     * now that the backend exists. Directly, not on a timer: the engine only
     * matches output received AFTER it starts, and a script whose first step
     * waits for the login prompt - the default - must be observing before the
     * first byte arrives. No data can flow until this function returns to the
     * message loop, so this point is early enough by construction; the old
     * 1500 ms timer start lost that race to any fast link, and the script died
     * on its own wait timeout without typing a byte.
     *
     * The TIMER_SCRIPT path remains for one case only: a login script
     * (Connection > Data) is pending, and the two engines must not react to
     * each other's output - the timer handler polls until the login script has
     * run out and only then starts this one (see the TIMER_SCRIPT handler).
     */
    wgs->script_deferred = false;
    if (conf_get_int(wgs->conf, CONF_script_mode) == 1) {
        Filename *sf = conf_get_filename(wgs->conf, CONF_scriptfile);
        if (sf && filename_to_str(sf)[0]) {
            if (ScriptFileContent != NULL && ScriptFileContent[0]) {
                /* Defer to the login script. The real start is in
                 * win_seat_output, the moment that script consumes its last
                 * entry - waiting for a TIMER tick there would reopen the
                 * missed-prompt race this block exists to close. The timer is
                 * kept only as the bounded fallback for a login script whose
                 * prompt never arrives. */
                wgs->script_deferred = true;
                wgs->script_defer_ticks = 0;
                SetTimer(wgs->term_hwnd, TIMER_SCRIPT, 1500, NULL);
            } else {
                /* scriptmode=no: refused with an Event Log line there */
                kitty_script_send_file(wgs->conf, wgs->backend, sf,
                                       wgs->logctx, wgs->term_hwnd);
            }
        }
    }

    /*
     * ...and the AUTO-COMMAND (Connection > Data, CONF_autocommand), the
     * third of the three per-connection senders and the one the first #36
     * fix missed: its timer was armed once in WinMain, so the command ran on
     * the first connection of the process and never again - reconnect, and
     * nothing was typed (classic KiTTY re-ran it). Reported on the same
     * issue after 0.85.1.1-beta shipped the other two.
     *
     * The rearm drops any half-consumed copy a dropped connection left
     * behind, so the command always restarts from its first line. The first
     * fire keeps the same establishment delay the WinMain arming used.
     */
    {
        const char *ac = conf_get_str(wgs->conf, CONF_autocommand);
        if (ac && ac[0]) {
            kitty_autocommand_rearm();
            SetTimer(wgs->term_hwnd, TIMER_AUTOCOMMAND,
                     init_delay > 0 ? init_delay : 1500, NULL);
        }
    }
#endif
    term_setup_window_titles(wgs->term, realhost);
    sfree(realhost);

#ifdef MOD_PERSO
    /* KiTTY: the connection has just been made, so paint the window for what it
     * actually is - the workplace-proxy green belongs to a connection, and this
     * is the moment that answer changes. Also covers Restart Session and
     * auto-reconnect, which come through here too and may well answer
     * differently from the connection they replace. */
    kitty_frame_restore_resting();
    /* And if workplace proxy mode ended with nobody being told - the launcher
     * killed, the machine rebooted - say so once, here as well as in the
     * launcher and the config box, because a session started from a shortcut or
     * an ssh:// link may be the first KiTTY of the day. Self-clearing: whichever
     * path gets there first is the only one that shows it. */
    kitty_workplace_show_pending_notice();
#endif

    /*
     * Connect the terminal to the backend for resize purposes.
     */
    term_provide_backend(wgs->term, wgs->backend);

    /*
     * Set up a line discipline.
     */
    wgs->ldisc = ldisc_create(wgs->conf, wgs->term, wgs->backend, &wgs->seat);

    /*
     * Destroy the Restart Session menu item. (This will return
     * failure if it's already absent, as it will be the very first
     * time we call this function. We ignore that, because as long
     * as the menu item ends up not being there, we don't care
     * whether it was us who removed it or not!)
     */
    for (i = 0; i < lenof(wgs->popup_menus); i++) {
        DeleteMenu(wgs->popup_menus[i].menu, IDM_RESTART, MF_BYCOMMAND);
    }

#ifdef MOD_RECONNECT
    /* KiTTY auto-reconnect: mark first-connected (non-SSH here; SSH is marked
     * from notify_session_started) and reset the backoff counter on success. */
    if (conf_get_int(wgs->conf, CONF_protocol) != PROT_SSH) {
        is_backend_first_connected = 1;
        wgs->ever_authenticated = true; /* non-SSH has no auth phase; a connect counts */
        kitty_reconnect_connected();    /* ...but keeps the reconnect backoff (#66) */
        /* Non-SSH (re)connect: restore the normal icon (SSH does this from
         * notify_session_started once auth completes). */
        kitty_restore_icon(wgs->term_hwnd, wgs->conf);
    }
    wgs->last_reconnect = time(NULL);
#endif
    wgs->autopw_tried = false;   /* new connection: allow one auto-password answer */
    wgs->session_closed = false;
#ifdef MOD_PERSO
    kitty_winprop_closed(wgs->term_hwnd, false);   /* the launcher's "(disconnected)" */
    if (wgs->term) {
        term_ctx3008_reset(wgs->term);   /* the host's OSC 3008 contexts */
        term_hostsig_reset(wgs->term);   /* the host names of titles, RemoteHost= */
    }
#endif
    wgs->error_close = false;    /* #548: new connection clears the error titlebar marker */
}

#ifdef MOD_PERSO
/* hknet/KiTTY#22: the session's own title in UTF-8, or NULL if it never set
 * one. Taken from the Terminal rather than from the window, because the window
 * title is what we are about to overwrite - the Terminal's copy still holds the
 * connection's name and is never touched by a close, so no amount of closing
 * and reconnecting can nest markers. UTF-8 because the title may have arrived
 * in any codepage and has to be concatenated with the UTF-8 warning glyph. */
/*
 * KiTTY (classic parity): the four window-button settings.
 *
 * Two halves, because Windows expresses them in two different places. The system
 * menu and the minimise/maximise boxes are WINDOW STYLES, applied here and again
 * whenever the window is reconfigured. "Closable" is not a style at all - there is
 * no WS_ bit for it - so it is done by greying SC_CLOSE on the system menu, which
 * is what also greys the X in the caption and disables Alt+F4.
 *
 * WS_SYSMENU dominates: without it Windows draws no caption button at all, so
 * turning the system menu off hides close, minimise and maximise regardless of
 * what those three are set to.
 */
static LONG kitty_window_button_styles(Conf *conf, LONG style)
{
    if (!conf_get_bool(conf, CONF_window_has_sysmenu))
        style &= ~WS_SYSMENU;
    else
        style |= WS_SYSMENU;
    if (!conf_get_bool(conf, CONF_window_minimizable))
        style &= ~WS_MINIMIZEBOX;
    else
        style |= WS_MINIMIZEBOX;
    if (!conf_get_bool(conf, CONF_window_maximizable))
        style &= ~WS_MAXIMIZEBOX;
    else
        style |= WS_MAXIMIZEBOX;
    return style;
}

/* Grey (or restore) the Close item, which is what disables the X and Alt+F4.
 * MF_GRAYED rather than removing the item: a Close that is visibly unavailable
 * explains itself, where a missing one just looks like a bug. */
static void kitty_apply_close_button(WinGuiSeat *wgs, HWND hwnd)
{
    HMENU sysmenu = GetSystemMenu(hwnd, FALSE);
    if (!sysmenu)
        return;
    EnableMenuItem(sysmenu, SC_CLOSE,
                   MF_BYCOMMAND |
                   (conf_get_bool(wgs->conf, CONF_window_closable)
                    ? MF_ENABLED : (MF_GRAYED | MF_DISABLED)));
}


/*
 * KiTTY: the clipboard markers on the window title, as icons.
 *
 * Two different things, told apart by POSITION and by BRACKETS:
 *
 *   "[]v Session"     - at the FRONT and bare: the host just DID something. Here
 *                       it wrote to your clipboard. Transient; clears itself.
 *   "Session ([]^)"   - at the END and in brackets: a standing PERMISSION is in
 *                       force. Brackets because a configuration is not an event,
 *                       and the two must not be confused at a glance.
 *
 * (Above written in ASCII; the real markers are U+1F4CB CLIPBOARD plus an arrow.)
 * The arrow says which way the data went: UP means it left you for the host, DOWN
 * means the host put something into your clipboard, UP-DOWN means both.
 *
 * Icons rather than the words "(clip read+write)" because the title bar is scarce
 * and shared with the connection name - three glyphs say it where fourteen
 * characters did. A pause sign is appended when a permission is suspended for want
 * of focus.
 *
 * Built as wide characters on purpose. Doing this in kitty_decorate_title() would
 * mean appending UTF-8 to a title that arrived in some other codepage.
 */
static const wchar_t *kitty_clip_icon(int dir, bool paused, bool standing)
{
    /*
     * SOLID SHAPES, not colour, and not thin line art.
     *
     * Two attempts got this wrong before this one, both for the same reason -
     * they were invisible to the person they exist for:
     *
     *  1. The clipboard glyph and a thin arrow. Line art, the same weight as the
     *     title text beside it. A title that changes by one small glyph looks
     *     unchanged.
     *  2. A coloured disc in front of it (U+1F7E0 and friends). Colour emoji do
     *     NOT render in colour in a Windows title bar: DWM draws caption text
     *     monochrome, so the disc arrived as a black-brown blob on the amber
     *     tint - worse than nothing, because it was mass with no meaning.
     *
     * So the title marker carries SHAPE and the frame tint carries COLOUR, and
     * neither tries to do the other's job. Solid BMP triangles: filled, high
     * contrast against any caption background, guaranteed monochrome so they
     * cannot be mangled by an emoji font, and the direction is readable at a
     * glance. UP means data left you for the host, DOWN means the host put
     * something into your clipboard.
     *
     * Colour still has to be optional-extra rather than the signal: the tint is
     * Windows 11 only, and on Windows 10 these glyphs are the whole marker.
     *
     * U+1F4CB is astral, so it is a surrogate pair; the triangles and the pause
     * sign are BMP.
     */
    if (standing) {
        /* the direction is still carried: a permission to read and a permission
         * to write are not the same standing state */
        if (dir == (CLIP_ACT_READ | CLIP_ACT_WRITE))
            return paused ? L"\U0001F4CB▲▼⏸" : L"\U0001F4CB▲▼";
        if (dir == CLIP_ACT_READ)
            return paused ? L"\U0001F4CB▲⏸" : L"\U0001F4CB▲";
        return paused ? L"\U0001F4CB▼⏸" : L"\U0001F4CB▼";
    }
    if (dir == (CLIP_ACT_READ | CLIP_ACT_WRITE))
        return L"\U0001F4CB▲▼";
    if (dir == CLIP_ACT_READ)
        return L"\U0001F4CB▲";
    return L"\U0001F4CB▼";
}

/* Wrap the converted title with whichever clipboard markers apply. Returns a
 * fresh string; the caller frees. */
static wchar_t *kitty_clip_decorate_wide(WinGuiSeat *wgs, wchar_t *name)
{
    int activity = 0, state = OSC52_PERM_NONE;
    bool rd = false, wr = false;
    const wchar_t *lead = NULL, *front = NULL, *tail = NULL;
    wchar_t *out;
    size_t len;

    if (!wgs->term)
        return name;

    if (conf_get_bool(wgs->conf, CONF_clipboard_activity_mark))
        activity = term_clipboard_activity(wgs->term);
    if (conf_get_bool(wgs->conf, CONF_osc52_title_mark)) {
        state = term_osc52_perm_state(wgs->term, &rd, &wr);
        if (state != OSC52_PERM_NONE)
            tail = kitty_clip_icon((rd ? CLIP_ACT_READ : 0) |
                                   (wr ? CLIP_ACT_WRITE : 0),
                                   state == OSC52_PERM_PAUSED, true);
    }
    /* OSC 5522 paste-events mode: a standing privilege too, shown as a diamond
     * after the clipboard glyph (solid BMP shape, same reasoning as the
     * triangles): FILLED while a paste is read without a dialog, HOLLOW once
     * that clock has run out and the application's reads ask. Same setting as
     * the other standing markers. */
    if (conf_get_bool(wgs->conf, CONF_osc52_title_mark) &&
        term_osc5522_paste_events(wgs->term)) {
        static wchar_t pastemark[16];
        wcscpy(pastemark, tail ? tail : L"\U0001F4CB");
        wcscat(pastemark, term_osc5522_paste_tokens(wgs->term) ? L"\u25C6" : L"\u25C7");
        tail = pastemark;
    }
    if (activity)
        front = kitty_clip_icon(activity, false, false);
    /* KiTTY: THIS connection went through workplace proxy mode's proxy. Keyed to
     * the connection, not to the mode - a window opened before the mode was
     * switched on is not going through it and must not say so. In words, because
     * DWM renders the caption monochrome and a coloured glyph arrives as a black
     * blob: the title carries the shape, the frame tint carries the colour. */
    if (wgs->workplace_proxied)
        lead = KT_TITLE_WORKPLACE_LEAD;
    if (!front && !tail && !lead)
        return name;

    len = wcslen(name) + 1;
    if (lead)  len += wcslen(lead) + 3;
    if (front) len += wcslen(front) + 1;
    if (tail)  len += wcslen(tail) + 4;      /* " (" + ")" + slack */
    out = snewn(len, wchar_t);
    out[0] = L'\0';
    if (lead) {
        wcscat(out, lead);
        wcscat(out, L" ");
    }
    if (front) {
        wcscat(out, front);
        wcscat(out, L" ");
    }
    wcscat(out, name);
    if (tail) {
        wcscat(out, L" (");
        wcscat(out, tail);
        wcscat(out, L")");
    }
    sfree(name);
    return out;
}

static char *kitty_session_title_utf8(Terminal *term)
{
    wchar_t *wide;
    char *utf8;
    if (!term || !term->window_title || !*term->window_title)
        return NULL;
    wide = dup_mb_to_wc(term->wintitle_codepage, term->window_title);
    utf8 = dup_wc_to_mb(CP_UTF8, wide, "?");
    sfree(wide);
    return utf8;
}
#endif

static void close_session(void *vctx)
{
    WinGuiSeat *wgs = (WinGuiSeat *)vctx;
    char *newtitle;
    int i;
#ifdef MOD_PERSO
    char *base = kitty_session_title_utf8(wgs->term);
#endif

    /* KiTTY: event 201 - a close nothing else has reported (Disconnect,
     * Restart, suspend): the user's */
    kitty_wev_session_close("user", "", -1);
    wgs->session_closed = true;
#ifdef MOD_PERSO
    kitty_winprop_closed(wgs->term_hwnd, true);   /* the launcher's "(disconnected)" */
#endif
    int title_cp = DEFAULT_CODEPAGE;
#ifdef MOD_PERSO
    /* KiTTY (upstream cyd01/KiTTY #548): a FATAL-error close gets a warning-glyph
     * titlebar marker (U+26A0, passed as UTF-8 so it survives the conversion) so a
     * backgrounded/minimised window shows the session died; a normal close keeps
     * the plain "(inactive)". The marker clears automatically when the next
     * session sets its title (reconnect / Restart).
     *
     * KiTTY (hknet/KiTTY#22): keep the session's OWN title rather than replacing
     * it with the bare appname - with ten dead windows, "KiTTY (inactive)" says
     * nothing about which connection died. The marker goes in front and the
     * state suffix at the end, so the connection name stays in the first few
     * characters and survives taskbar truncation. */
    if (wgs->error_close) {
        /* a Local session had no connection to lose: "(failed)" */
        newtitle = dupprintf(kitty_session_is_local(wgs->conf) ?
                             KT_TITLE_LOCAL_FAILED : KT_TITLE_DISCONNECTED,
                             base ? base : kitty_product_name());
        title_cp = CP_UTF8;
    } else if (base) {
        newtitle = dupprintf(KT_TITLE_INACTIVE, base);
        title_cp = CP_UTF8;
    } else
#endif
        newtitle = dupprintf("%s (inactive)", kitty_product_name());
    win_set_icon_title(&wgs->termwin, newtitle, title_cp);
    win_set_title(&wgs->termwin, newtitle, title_cp);
    sfree(newtitle);
#ifdef MOD_PERSO
    sfree(base);
    /* a host-key question still open must never call the backend freed
     * below (dialog.c) */
    kitty_seat_questions_drop(&wgs->seat);
    /* and a master password prompt standing beside the session: cancelled,
     * its caller gets "locked" */
    kitty_mpw_session_ended();
#endif

    if (wgs->ldisc) {
        ldisc_free(wgs->ldisc);
        wgs->ldisc = NULL;
    }
    if (wgs->backend) {
        backend_free(wgs->backend);
        wgs->backend = NULL;
        term_provide_backend(wgs->term, NULL);
        seat_update_specials_menu(&wgs->seat);
    }
#ifdef MOD_FAR2L
    /* KiTTY: no backend, no far2l key events: the title loses its suffix.
     * No "far2l ended" notice: the connection itself is gone. */
    far2l_keys_note_quiet_off(&far2l_keys_note);
    far2l_title_refresh(wgs);
#endif

    /*
     * Show the Restart Session menu item. Do a precautionary
     * delete first to ensure we never end up with more than one.
     */
    for (i = 0; i < lenof(wgs->popup_menus); i++) {
        DeleteMenu(wgs->popup_menus[i].menu, IDM_RESTART, MF_BYCOMMAND);
        InsertMenu(wgs->popup_menus[i].menu, IDM_DUPSESS,
                   MF_BYCOMMAND | MF_ENABLED, IDM_RESTART, "&Restart Session");
    }
}

#ifdef MOD_RECONNECT
/*
 * KiTTY "Close + Restart": tear down the live session and immediately
 * bring up a fresh backend in ONE toplevel callback, so there is no
 * ordering race between a queued close and a posted restart. Mirrors the
 * IDM_RESTART body with a forced close_session in front. start_backend
 * removes the Restart menu item and clears session_closed, so the
 * menu/state end consistent.
 */
static void close_and_restart(void *vctx)
{
    WinGuiSeat *wgs = (WinGuiSeat *)vctx;
    SetSSHConnected(0);
    close_session(wgs);          /* frees ldisc+backend, nulls wgs->backend, sets session_closed */
    if (!wgs->backend) {         /* always true after close_session */
        lp_eventlog(&wgs->logpolicy, KT_TWIN_LOG_SESSION_RESTARTED);
        term_pwron(wgs->term, false);
        start_backend(wgs);      /* a connect failure leaves the window up */
    }
}
#endif

/*
 * Some machinery to deal with switching the window type between ANSI
 * and Unicode. We prefer Unicode, but some PuTTY builds still try to
 * run on machines so old that they don't support that mode. So we're
 * prepared to fall back to an ANSI window if we have to. For this
 * purpose, we swap out a few Windows API functions, and wrap
 * SetWindowText so that if we're not in Unicode mode we first convert
 * the wide string we're given.
 */
static bool unicode_window;
static BOOL (WINAPI *sw_PeekMessage)(LPMSG, HWND, UINT, UINT, UINT);
static LRESULT (WINAPI *sw_DispatchMessage)(const MSG *);
static LRESULT (WINAPI *sw_DefWindowProc)(HWND, UINT, WPARAM, LPARAM);
static void sw_SetWindowText(HWND hwnd, wchar_t *text)
{
    if (unicode_window) {
        SetWindowTextW(hwnd, text);
    } else {
        char *mb = dup_wc_to_mb(DEFAULT_CODEPAGE, text, "?");
        SetWindowTextA(hwnd, mb);
        sfree(mb);
    }
}

static HINSTANCE hprev;

/*
 * Also, registering window classes has to be done in a fiddly way.
 */
#define SETUP_WNDCLASS(wndclass, classname) do {                        \
        wndclass.style = 0;                                             \
        wndclass.lpfnWndProc = WndProc;                                 \
        wndclass.cbClsExtra = 0;                                        \
        wndclass.cbWndExtra = 8; /* KiTTY Ctrl-Tab: 2 DWORD create-timestamp */ \
        wndclass.hInstance = hinst;                                     \
        wndclass.hIcon = LoadIcon(hinst, MAKEINTRESOURCE(IDI_MAINICON)); \
        wndclass.hCursor = LoadCursor(NULL, IDC_IBEAM);                 \
        wndclass.hbrBackground = NULL;                                  \
        wndclass.lpszMenuName = NULL;                                   \
        wndclass.lpszClassName = classname;                             \
    } while (0)
wchar_t *terminal_window_class_w(void)
{
    static wchar_t *classname = NULL;
    if (!classname)
        classname = dup_mb_to_wc(DEFAULT_CODEPAGE, appname);
    if (!hprev) {
        WNDCLASSW wndclassw;
        SETUP_WNDCLASS(wndclassw, classname);
        RegisterClassW(&wndclassw);
    }
    return classname;
}
char *terminal_window_class_a(void)
{
    static char *classname = NULL;
    if (!classname)
        classname = dupcat(appname, ".ansi");
    if (!hprev) {
        WNDCLASSA wndclassa;
        SETUP_WNDCLASS(wndclassa, classname);
        RegisterClassA(&wndclassa);
    }
    return classname;
}

HINSTANCE hinst;

#ifdef MOD_NETDEBUG
#define NETDBG_TS(m) kitty_netdbg_ts(m)
#else
#define NETDBG_TS(m) ((void)0)
#endif

#ifdef MOD_PERSO
/* KiTTY: is the user looking at the Event Log right now?
 *
 * "Close window on exit" ends the whole process with PostQuitMessage(), and the
 * Event Log is a modeless dialog of that process - so closing the session takes
 * the log down with it, usually just as the user has opened it to find out what
 * the session did. An open Event Log is taken to mean "I am reading this", and
 * defers the AUTOMATIC close only; closing the window yourself still closes
 * everything immediately.
 *
 * Defined up here because the main message loop below is the first user. */
static bool kitty_eventlog_is_open(void)
{
    HWND log = event_log_window();
    return log != NULL && IsWindow(log);
}

/* >= 0 while an automatic close is waiting for the user to finish with the
 * Event Log; the value is the exit code that close would have used (0 for a
 * clean session end, 1 for a fatal error). The message loop carries it out as
 * soon as the log window is gone, so "close window on exit" is still honoured -
 * just deferred until the user has read what they opened the log for.
 *
 * Deliberately a file static rather than a field on WinGuiSeat: that struct is
 * shared with translation units compiled WITHOUT this executable's private
 * MOD_* defines, and a conditionally-compiled field in it once produced a
 * silent layout mismatch and a crash. */
static int kitty_coe_pending_exit = -1;

/* KiTTY: an automatic close requested while Windows' own modal loop runs.
 *
 * Network callbacks and timers run inside the menu and move/size loops (the
 * TIMER_MODALPUMP pump), so "close window on exit" can call for the quit from
 * there. A WM_QUIT posted then is taken by the menu loop and never reaches the
 * main loop: the window stayed open with its session ended. Inside a box raised
 * from the pump, the same WM_QUIT would end the box before it could be read.
 *
 * So the quit is held here (the first exit code wins), the loop is asked to end
 * with WM_CANCELMODE, and the main loop posts the quit once the loop is over. */
static bool kitty_in_menu_loop, kitty_in_move_loop;
/* Another window of ours in Windows' move/size loop or in a scroll bar's
 * loop: the Event Log, a notice,
 * any modeless box (kitty_movesize_hookproc starts the pump for it, the pump stops
 * itself once that loop is over). NULL when there is none. */
static HWND kitty_other_move_hwnd;
static int kitty_quit_after_modal = -1;

/* The main loop's work while a move/size loop or a menu holds the thread:
 * due timers, the frame signal, the queued callbacks, then the handle-based
 * backends (Local, serial, a proxy command) whose data waits on the handle
 * list. The handles are served until none is ready and no callback waits,
 * for at most KITTY_MODALPUMP_BUDGET ms per call, so the window being
 * dragged still follows the mouse. Called from the pump timer and from the
 * move/size messages of the dragged window (kitty_movesize_hookproc):
 * WM_TIMER is the last message Windows hands out. A drag with its repaints
 * kept it away for long stretches - the output then crawled. */
static int kitty_modal_pump_busy;
static LARGE_INTEGER kitty_modal_pump_last;
static void kitty_modal_pump(void)
{
    void gui_timing_pump(void);
    void kitty_pace_frame_pump(void);
    LARGE_INTEGER f, t0, t;
    bool flowing = false;
    kitty_modal_pump_busy++;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    gui_timing_pump();
    kitty_pace_frame_pump();
    run_toplevel_callbacks();
    for (;;) {
        HandleWaitList *hwl;
        DWORD n, left;
        bool hit;
        QueryPerformanceCounter(&t);
        left = (DWORD)((t.QuadPart - t0.QuadPart) * 1000 / f.QuadPart);
        if (left >= KITTY_MODALPUMP_BUDGET)
            break;
        left = KITTY_MODALPUMP_BUDGET - left;
        /* Once data flows, wait for the next piece as the main loop does:
         * a reader thread (ConPTY, serial) needs a moment to refill. Any
         * message - the drag's mouse input among them - ends the wait at
         * once. An idle session never waits here. */
        hwl = get_handle_wait_list();
        if (!hwl->nhandles)
            n = WAIT_TIMEOUT;
        else if (flowing && !toplevel_callback_pending())
            n = MsgWaitForMultipleObjectsEx(hwl->nhandles, hwl->handles, left,
                                            QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        else
            n = WaitForMultipleObjects(hwl->nhandles, hwl->handles, FALSE, 0);
        hit = n - WAIT_OBJECT_0 < (DWORD)hwl->nhandles;
        if (hit)
            handle_wait_activate(hwl, (int)(n - WAIT_OBJECT_0));
        handle_wait_list_free(hwl);
        run_toplevel_callbacks();
        if (hit)
            flowing = true;
        else if (!toplevel_callback_pending())
            break;
    }
    QueryPerformanceCounter(&kitty_modal_pump_last);
    kitty_modal_pump_busy--;
}

/* From the dragged window's messages and from WM_NETEVENT: the pump when it
 * has not run for KITTY_MODALPUMP_MS (0 = at once), never inside itself. The
 * pump timer calls kitty_modal_pump directly, also within a box the pump
 * raised, as before. */
static void kitty_modal_pump_due(int ms)
{
    LARGE_INTEGER f, t;
    if (kitty_modal_pump_busy)
        return;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t);
    if ((t.QuadPart - kitty_modal_pump_last.QuadPart) * 1000 >= ms * f.QuadPart)
        kitty_modal_pump();
}
/* KiTTY scroll by moving pixels: the terminal's hook (below, beside the draw
 * context functions) */
static bool kitty_win_scroll_rows(TermWin *tw, int top, int bot, int lines);
/* KiTTY cursor layer (beside wintw_draw_text) */
static void kitty_clayer_frame_end(WinGuiSeat *wgs);
static void kitty_clayer_blink(TermWin *tw, int half, bool ease);

#ifdef MOD_PERSO
/* hknet/KiTTY#88: after a display mode or work area change some systems
 * (Windows 10, Intel HD 530) keep a Direct2D window's picture up and left
 * of its place - the compositor loses the client area's offset while
 * Windows reports the window's geometry right. Moving the window one pixel
 * and back, making it one pixel wider and back, or hiding and showing it
 * makes the compositor place the picture again. [KiTTY] d2ddisplayrepair
 * picks one, nothing by default. A window hidden (tray, launcher) or
 * minimised shows nothing to misplace and is left alone: its showing again
 * places it anew. Move and wider skip a maximised window. */
static void kitty_d2d_display_repair(WinGuiSeat *wgs)
{
    const UINT f = SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER;
    int mode = kitty_d2d_display_repair_mode();
    HWND h;
    RECT r;
    if (!wgs || !mode || !kitty_painter_is_d2d(wgs->painter))
        return;
    h = wgs->term_hwnd;
    if (!IsWindowVisible(h) || IsIconic(h))
        return;
    if (mode != 3 && IsZoomed(h)) {
        char *line = dupprintf(KT_D2D_DISPREPAIR_MAX_EVENT,
                               mode == 1 ? "move" : "resize");
        logevent(wgs->logctx, line);
        sfree(line);
        return;
    }
    GetWindowRect(h, &r);
    switch (mode) {
      case 1:
        SetWindowPos(h, NULL, r.left + 1, r.top, 0, 0, f | SWP_NOSIZE);
        SetWindowPos(h, NULL, r.left, r.top, 0, 0, f | SWP_NOSIZE);
        logevent(wgs->logctx, KT_D2D_DISPREPAIR_MOVE_EVENT);
        break;
      case 2:
        /* wider, not narrower: a narrower window could lose a column */
        SetWindowPos(h, NULL, 0, 0, r.right - r.left + 1, r.bottom - r.top, f | SWP_NOMOVE);
        SetWindowPos(h, NULL, 0, 0, r.right - r.left, r.bottom - r.top, f | SWP_NOMOVE);
        logevent(wgs->logctx, KT_D2D_DISPREPAIR_RESIZE_EVENT);
        break;
      default: {
        /* without Windows' hide and show animation
         * (DWMWA_TRANSITIONS_FORCEDISABLED, 3). A window in front is put
         * in front again. */
        typedef HRESULT (WINAPI *dwmset_t)(HWND, DWORD, LPCVOID, DWORD);
        static dwmset_t dwmset;
        static bool tried;
        BOOL on = TRUE, off = FALSE;
        bool front = GetForegroundWindow() == h;
        if (!tried) {
            HMODULE dwm = load_system32_dll("dwmapi.dll");
            tried = true;
            dwmset = dwm ? (dwmset_t)(void *)GetProcAddress(
                               dwm, "DwmSetWindowAttribute") : NULL;
        }
        if (dwmset)
            dwmset(h, 3, &on, sizeof(on));
        ShowWindow(h, SW_HIDE);
        if (front) {
            ShowWindow(h, SW_SHOW);
            SetForegroundWindow(h);
        } else
            ShowWindow(h, SW_SHOWNA);
        if (dwmset)
            dwmset(h, 3, &off, sizeof(off));
        logevent(wgs->logctx, KT_D2D_DISPREPAIR_HIDE_EVENT);
        break;
      }
    }
}
#endif

#ifdef KITTY_TEST_BUILD_LABEL
/* hknet/KiTTY#88 test builds: the Direct2D picture sits up and left by the
 * frame and title bar after a long full cover, and a minimise and restore
 * puts it back. That does three things at once; with KITTY_TEST_D2D_REPAIR=1
 * the window menu offers each alone, to find which one is the repair:
 *   1  redraw everything: the whole window painted and presented again
 *   2  re-read the window frame: SetWindowPos SWP_FRAMECHANGED, Windows
 *      computes the frame and the client area again (nothing else moves)
 *   3  new swap chain buffers at the same size, then a full repaint
 * Repairs 1-3 leave the picture shifted while
 * Windows reports the window, the client area and the frame in place. So
 * the compositor holds a wrong place for the client area. Three more, each
 * acting on the window or the whole device:
 *   4  a new device and swap chain (release_device, made again at once)
 *   5  hide and show the window (SW_HIDE, SW_SHOWNA)
 *   6  minimise and restore by program (the manual repair, as one step)
 * Round 2 showed 4 fails and 5 repairs, after two display mode changes
 * while the window was covered. Round 3:
 *   7  cloak and uncloak (DWMWA_CLOAK): the compositor hides and shows the
 *      window's picture, the taskbar button stays where it is
 *   8  the frame extended one pixel into the client area and back
 *      (DwmExtendFrameIntoClientArea): the compositor fits frame and
 *      client area together again
 *   9  one pixel right and back (SetWindowPos)
 *  10  one pixel wider and back: a real size change like a minimise and
 *      restore, without the taskbar or the focus
 * Nothing repairs by itself: a shifted picture stays until an entry is
 * chosen, so each one can be tried on it.
 * Each writes the window's, the client area's and the visible frame's place
 * on the screen to the Terminal Window's Event Log. With the same switch the
 * window also logs every display, power, session and window event that
 * could move the compositor's picture (kitty_test88_event). */
static bool kitty_test_repair_on(void)
{
    const char *p = getenv("KITTY_TEST_D2D_REPAIR");
    return p && *p == '1';
}

/* The window's, the client area's and the visible frame's place on the
 * screen, with the monitor's device name. */
/* mon: MONITORINFOEX.szDevice, CCHDEVICENAME (32) characters at most */
struct kitty_test_geom { RECT wr, cr, fr; POINT o; char mon[40]; };
static void kitty_test_geometry(HWND h, struct kitty_test_geom *g)
{
    typedef HRESULT (WINAPI *dwmattr_t)(HWND, DWORD, PVOID, DWORD);
    static dwmattr_t dwmattr;
    static bool dwmtried;
    MONITORINFOEXA mi;
    HMONITOR hm;
    if (!dwmtried) {
        HMODULE dwm = LoadLibraryExA("dwmapi.dll", NULL,
                                     LOAD_LIBRARY_SEARCH_SYSTEM32);
        dwmtried = true;
        dwmattr = dwm ? (dwmattr_t)(void *)GetProcAddress(
                            dwm, "DwmGetWindowAttribute") : NULL;
    }
    memset(g, 0, sizeof(*g));
    GetWindowRect(h, &g->wr);
    GetClientRect(h, &g->cr);
    ClientToScreen(h, &g->o);
    g->fr = g->wr;
    if (dwmattr)                       /* DWMWA_EXTENDED_FRAME_BOUNDS */
        dwmattr(h, 9, &g->fr, sizeof(g->fr));
    strcpy(g->mon, "?");
    hm = MonitorFromWindow(h, MONITOR_DEFAULTTONULL);
    memset(&mi, 0, sizeof(mi));
    mi.cbSize = sizeof(mi);
    if (hm && GetMonitorInfoA(hm, (MONITORINFO *)&mi))
        memcpy(g->mon, mi.szDevice, sizeof(mi.szDevice));   /* NUL-terminated, 32 at most */
}

static void kitty_test_repair(WinGuiSeat *wgs, int which)
{
    static const char *const names[] = { "", "redraw", "frame", "buffers",
        "new device", "hide and show", "minimise and restore",
        "cloak and uncloak", "frame extension", "move one pixel",
        "resize one pixel" };
    HWND h = wgs->term_hwnd;
    const char *name = (which >= 1 && which <= 10) ? names[which] : "?";
    struct kitty_test_geom g;
    char *line;
    switch (which) {
      case 1:
        term_invalidate(wgs->term);
        InvalidateRect(h, NULL, FALSE);
        break;
      case 2:
        SetWindowPos(h, NULL, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE |
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE |
                     SWP_NOOWNERZORDER);
        break;
      case 3:
        if (!kitty_d2d_test_new_buffers(wgs->painter))
            name = "buffers, not done: not Direct2D or not now";
        break;
      case 4:
        if (!kitty_d2d_test_new_device(wgs->painter))
            name = "new device, not done: not Direct2D or not now";
        break;
      case 5:
        ShowWindow(h, SW_HIDE);
        ShowWindow(h, SW_SHOWNA);
        break;
      case 7: {
        typedef HRESULT (WINAPI *dwmset_t)(HWND, DWORD, LPCVOID, DWORD);
        HMODULE dwm = LoadLibraryExA("dwmapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        dwmset_t dwmset = dwm ? (dwmset_t)(void *)GetProcAddress(
                              dwm, "DwmSetWindowAttribute") : NULL;
        BOOL on = TRUE, off = FALSE;
        if (!dwmset || FAILED(dwmset(h, 13 /* DWMWA_CLOAK */, &on, sizeof(on))))
            name = "cloak and uncloak, not done: the compositor refused";
        else
            dwmset(h, 13, &off, sizeof(off));
        break;
      }
      case 8: {
        /* the margins of DwmExtendFrameIntoClientArea (MARGINS) */
        typedef struct { int l, r, t, b; } test_margins;
        typedef HRESULT (WINAPI *dwmext_t)(HWND, const test_margins *);
        HMODULE dwm = LoadLibraryExA("dwmapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        dwmext_t dwmext = dwm ? (dwmext_t)(void *)GetProcAddress(
                              dwm, "DwmExtendFrameIntoClientArea") : NULL;
        test_margins one = { 1, 1, 1, 1 }, none = { 0, 0, 0, 0 };
        if (!dwmext || FAILED(dwmext(h, &one)))
            name = "frame extension, not done: the compositor refused";
        else
            dwmext(h, &none);          /* the terminal window extends none */
        break;
      }
      case 9:
      case 10: {
        /* 9 one pixel right and back, 10 one pixel wider and back (wider:
         * a narrower window could lose a column and with it text) */
        RECT r;
        UINT f = SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER;
        GetWindowRect(h, &r);
        if (IsIconic(h) || IsZoomed(h)) {
            name = which == 9 ? "move, not done: minimised or maximised" :
                                "resize, not done: minimised or maximised";
            break;
        }
        if (which == 9) {
            SetWindowPos(h, NULL, r.left + 1, r.top, 0, 0, f | SWP_NOSIZE);
            SetWindowPos(h, NULL, r.left, r.top, 0, 0, f | SWP_NOSIZE);
        } else {
            SetWindowPos(h, NULL, 0, 0, r.right - r.left + 1, r.bottom - r.top, f | SWP_NOMOVE);
            SetWindowPos(h, NULL, 0, 0, r.right - r.left, r.bottom - r.top, f | SWP_NOMOVE);
        }
        break;
      }
      default:
        ShowWindow(h, SW_MINIMIZE);
        ShowWindow(h, SW_RESTORE);
        break;
    }
    kitty_test_geometry(h, &g);
    line = dupprintf(KT_TEST_REPAIR_EVENT, which, name,
                     (long)g.wr.left, (long)g.wr.top, (long)(g.wr.right - g.wr.left),
                     (long)(g.wr.bottom - g.wr.top), (long)g.o.x, (long)g.o.y,
                     (long)g.cr.right, (long)g.cr.bottom, (long)g.fr.left,
                     (long)g.fr.top, (long)(g.fr.right - g.fr.left),
                     (long)(g.fr.bottom - g.fr.top));
    logevent(wgs->logctx, line);
    sfree(line);
}

/* hknet/KiTTY#88 test builds, KITTY_TEST_D2D_REPAIR=1: one Event Log line
 * per display, power, session or window event that could move the
 * compositor's picture, with the window's place at that moment. The display
 * state and the session events are registered for at the first event. */
/* the power-saving settings logged beside the display state: their value
 * as Windows hands it over (1/0, or the plan's GUID for the plan) */
static const struct { GUID guid; const char *name; } kitty_test88_power[] = {
    { { 0xe00958c0, 0xc213, 0x4ace, { 0xac, 0x77, 0xfe, 0xcc, 0xed, 0x2e, 0xee, 0xa5 } },
      "battery saver (1 = on)" },                          /* GUID_POWER_SAVING_STATUS */
    { { 0x02731015, 0x4510, 0x4526, { 0x99, 0xe6, 0xe5, 0xa1, 0x7e, 0xbd, 0x1a, 0xea } },
      "monitor power (1 = on)" },                          /* GUID_MONITOR_POWER_ON */
    { { 0x2b84c20e, 0xad23, 0x4ddf, { 0x93, 0xdb, 0x05, 0xff, 0xbd, 0x7e, 0xfc, 0xa5 } },
      "session display (0 off, 1 on, 2 dimmed)" },          /* GUID_SESSION_DISPLAY_STATUS */
    { { 0x98a7f580, 0x01f7, 0x48aa, { 0x9c, 0x0f, 0x44, 0x35, 0x2c, 0x29, 0xe5, 0xc0 } },
      "away mode (1 = on)" },                              /* GUID_SYSTEM_AWAYMODE */
    { { 0x245d8541, 0x3943, 0x4422, { 0xb0, 0x25, 0x13, 0xa7, 0x84, 0xf6, 0x79, 0xb7 } },
      "power plan" },                                      /* GUID_POWERSCHEME_PERSONALITY */
    { { 0x5d3e9a59, 0xe9d5, 0x4b00, { 0xa6, 0xbd, 0xff, 0x34, 0xff, 0x51, 0x65, 0x48 } },
      "power source (0 mains, 1 battery, 2 UPS)" },        /* GUID_ACDC_POWER_SOURCE */
};

/* How much of the window other windows cover: its visible frame minus every
 * visible, not minimised, not cloaked window above it in the z-order (our
 * own Event Log included). DXGI reports none of this for a flip-model
 * window: the compositor keeps composing a covered window. Returns the
 * visible share in percent. *top: the window covering the most of it, in
 * full (sfree it). */
#define TIMER_TEST88_COVER 8788        /* free across window.c + kitty.c timer ids */
static int kitty_test88_cover(HWND h, char **top)
{
    typedef HRESULT (WINAPI *dwmattr_t)(HWND, DWORD, PVOID, DWORD);
    static dwmattr_t dwmattr;
    static bool dwmtried;
    RECT fr, r, x;
    HRGN vis;
    HWND w;
    long full, left = 0, best = 0;
    DWORD sz;
    RGNDATA *rd;
    *top = dupstr("-");
    if (!dwmtried) {
        HMODULE dwm = LoadLibraryExA("dwmapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        dwmtried = true;
        dwmattr = dwm ? (dwmattr_t)(void *)GetProcAddress(dwm, "DwmGetWindowAttribute") : NULL;
    }
    if (!dwmattr || FAILED(dwmattr(h, 9, &fr, sizeof(fr))))   /* DWMWA_EXTENDED_FRAME_BOUNDS */
        GetWindowRect(h, &fr);
    full = (long)(fr.right - fr.left) * (fr.bottom - fr.top);
    if (full <= 0)
        return 0;
    vis = CreateRectRgnIndirect(&fr);
    for (w = GetWindow(h, GW_HWNDPREV); w; w = GetWindow(w, GW_HWNDPREV)) {
        DWORD cl = 0;
        HRGN o;
        long a;
        if (!IsWindowVisible(w) || IsIconic(w) ||
            (GetWindowLongA(w, GWL_EXSTYLE) & WS_EX_TRANSPARENT))
            continue;
        if (dwmattr && SUCCEEDED(dwmattr(w, 14 /* DWMWA_CLOAKED */, &cl, sizeof(cl))) && cl)
            continue;
        if (!dwmattr || FAILED(dwmattr(w, 9, &r, sizeof(r))))
            GetWindowRect(w, &r);
        if (!IntersectRect(&x, &r, &fr))
            continue;
        o = CreateRectRgnIndirect(&r);
        CombineRgn(vis, vis, o, RGN_DIFF);
        DeleteObject(o);
        a = (long)(x.right - x.left) * (x.bottom - x.top);
        if (a > best) {
            /* the title in full, the class at Windows' longest (256) */
            int tl = GetWindowTextLengthA(w);
            char *t = snewn(tl + 2, char), *c = snewn(258, char);
            DWORD pid = 0;
            t[0] = c[0] = '\0';
            GetWindowTextA(w, t, tl + 2);
            GetClassNameA(w, c, 258);
            GetWindowThreadProcessId(w, &pid);
            best = a;
            sfree(*top);
            *top = dupprintf("\"%s\" (%s, %s)", t, c,
                             pid == GetCurrentProcessId() ? "this program" : "another program");
            sfree(t);
            sfree(c);
        }
    }
    sz = GetRegionData(vis, 0, NULL);
    rd = sz ? (RGNDATA *)malloc(sz) : NULL;
    if (rd && GetRegionData(vis, sz, rd)) {
        const RECT *rr = (const RECT *)rd->Buffer;
        DWORD i;
        for (i = 0; i < rd->rdh.nCount; i++)
            left += (long)(rr[i].right - rr[i].left) * (rr[i].bottom - rr[i].top);
    }
    free(rd);
    DeleteObject(vis);
    return (int)((left * 100 + full / 2) / full);
}

static void kitty_test88_event(WinGuiSeat *wgs, HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    static bool registered;
    /* a monitor's device name: CCHDEVICENAME (32) at most, see kitty_test_geom */
    static char lastmon[40];
    static int winstate;              /* 0 normal, 1 minimised, 2 maximised */
    static int monitors = -1, cloaked = -1;
    static long offx = -99999, offy = -99999;
    char *what = NULL, *dxgi, *line;  /* each line in full */
    struct kitty_test_geom g;
    if (!wgs || !wgs->logctx || h != wgs->term_hwnd)
        return;
    if (!registered) {
        typedef HANDLE (WINAPI *rpsn_t)(HANDLE, LPCGUID, DWORD);
        typedef BOOL (WINAPI *wtsreg_t)(HWND, DWORD);
        /* GUID_CONSOLE_DISPLAY_STATE: the display goes off, on or dim */
        static const GUID display_state = { 0x6fe69556, 0x704a, 0x47a0,
            { 0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47 } };
        HMODULE u32 = GetModuleHandleA("user32.dll");
        HMODULE wts = LoadLibraryExA("wtsapi32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        rpsn_t rpsn = u32 ? (rpsn_t)(void *)GetProcAddress(u32, "RegisterPowerSettingNotification") : NULL;
        wtsreg_t wtsreg = wts ? (wtsreg_t)(void *)GetProcAddress(wts, "WTSRegisterSessionNotification") : NULL;
        registered = true;
        if (rpsn) {
            size_t i;
            rpsn(h, &display_state, 0 /* DEVICE_NOTIFY_WINDOW_HANDLE */);
            for (i = 0; i < lenof(kitty_test88_power); i++)
                rpsn(h, &kitty_test88_power[i].guid, 0);
        }
        if (wtsreg)
            wtsreg(h, 0 /* NOTIFY_FOR_THIS_SESSION */);
        SetTimer(h, TIMER_TEST88_COVER, 2000, NULL);
    }
    switch (msg) {
      case WM_DISPLAYCHANGE:
        what = dupprintf("display mode %ux%u, %u bits",
                         (unsigned)LOWORD(lp), (unsigned)HIWORD(lp), (unsigned)wp);
        break;
      case WM_DPICHANGED: {
        const RECT *r = (const RECT *)lp;
        what = dupprintf("DPI change to %u, proposed %ld,%ld %ldx%ld",
                         (unsigned)LOWORD(wp), (long)r->left, (long)r->top,
                         (long)(r->right - r->left), (long)(r->bottom - r->top));
        break;
      }
      case WM_POWERBROADCAST:
        if (wp == 0x8013 /* PBT_POWERSETTINGCHANGE */ && lp) {
            const POWERBROADCAST_SETTING *ps = (const POWERBROADCAST_SETTING *)lp;
            DWORD v = ps->DataLength >= sizeof(DWORD) ? *(const DWORD *)ps->Data : 99;
            size_t i;
            const char *pname = NULL;
            for (i = 0; i < lenof(kitty_test88_power); i++)
                if (IsEqualGUID(&ps->PowerSetting, &kitty_test88_power[i].guid))
                    pname = kitty_test88_power[i].name;
            if (pname && ps->DataLength >= sizeof(DWORD))
                what = dupprintf("power: %s %lu", pname, (unsigned long)v);
            else if (pname)
                what = dupprintf("power: %s changed", pname);
            else
                what = dupprintf("display %s",
                                 v == 0 ? "off" : v == 1 ? "on" : v == 2 ? "dimmed" : "state unknown");
        } else if (wp == 0x000A /* PBT_APMPOWERSTATUSCHANGE */) {
            SYSTEM_POWER_STATUS sps;
            if (GetSystemPowerStatus(&sps))
                what = dupprintf("power source: %s, battery saver %s",
                                 sps.ACLineStatus == 1 ? "mains" : sps.ACLineStatus == 0 ? "battery" : "unknown",
                                 sps.SystemStatusFlag ? "on" : "off");
            else
                what = dupstr("power source changed");
        } else if (wp == PBT_APMSUSPEND) {
            what = dupstr("sleep");
        } else if (wp == PBT_APMRESUMEAUTOMATIC || wp == PBT_APMRESUMESUSPEND) {
            what = dupstr("resume from sleep");
        }
        break;
      case 0x02B1:                     /* WM_WTSSESSION_CHANGE */
        what = dupprintf("session %s",
                         wp == 1 ? "console connect" : wp == 2 ? "console disconnect" :
                         wp == 3 ? "remote connect" : wp == 4 ? "remote disconnect" :
                         wp == 7 ? "lock" : wp == 8 ? "unlock" : "change");
        break;
      case 0x031E:                     /* WM_DWMCOMPOSITIONCHANGED */
        what = dupstr("compositor change");
        break;
      case WM_ACTIVATEAPP:
        what = dupstr(wp ? "the program is active again" : "another program is active");
        break;
      case WM_TIMER:
        if (wp == TIMER_TEST88_COVER && !IsIconic(h)) {
            /* shown, partly covered or covered: a line at each change of
             * these three, none while the share moves within one */
            static int lastcover = -1;
            char *top;
            int pct = kitty_test88_cover(h, &top);
            int state = pct >= 100 ? 0 : pct <= 0 ? 2 : 1;
            if (state != lastcover) {
                if (state == 0)
                    what = dupstr("shown, no other window over it");
                else
                    what = dupprintf("%s (%d %% visible), the most by %s",
                                     state == 2 ? "covered" : "partly covered", pct, top);
                lastcover = state;
            }
            sfree(top);
        }
        break;
      case WM_SIZE: {
        /* each step of the manual repairs (minimise, maximise, restore)
         * with the place it leaves the window in */
        int now = wp == SIZE_MINIMIZED ? 1 : wp == SIZE_MAXIMIZED ? 2 :
                  wp == SIZE_RESTORED ? 0 : -1;
        if (now >= 0 && now != winstate) {
            static const char *const from[] = { "normal", "minimised", "maximised" };
            what = dupprintf("%s (was %s)",
                             now == 1 ? "minimised" : now == 2 ? "maximised" : "restored",
                             from[winstate]);
            winstate = now;
        }
        break;
      }
      case WM_WINDOWPOSCHANGED: {
        /* another monitor, a new offset of the client area in the window,
         * a change of the compositor's cloak (each one line) */
        typedef HRESULT (WINAPI *dwmattr_t)(HWND, DWORD, PVOID, DWORD);
        static dwmattr_t dwmattr;
        static bool dwmtried;
        DWORD cl = 0;
        long ox, oy;
        kitty_test_geometry(h, &g);
        ox = g.o.x - g.wr.left;
        oy = g.o.y - g.wr.top;
        if (lastmon[0] && strcmp(lastmon, g.mon))
            what = dupprintf("moved to another monitor (was %s)", lastmon);
        else if (offx != -99999 && !IsIconic(h) && (ox != offx || oy != offy))
            what = dupprintf("client area offset in the window now %ld,%ld (was %ld,%ld)",
                             ox, oy, offx, offy);
        strcpy(lastmon, g.mon);       /* both sized past CCHDEVICENAME */
        if (!IsIconic(h)) { offx = ox; offy = oy; }
        if (!dwmtried) {
            HMODULE dwm = LoadLibraryExA("dwmapi.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
            dwmtried = true;
            dwmattr = dwm ? (dwmattr_t)(void *)GetProcAddress(dwm, "DwmGetWindowAttribute") : NULL;
        }
        if (!what && dwmattr &&
            SUCCEEDED(dwmattr(h, 14 /* DWMWA_CLOAKED */, &cl, sizeof(cl)))) {
            int c = cl ? 1 : 0;
            if (cloaked >= 0 && c != cloaked)
                what = dupprintf("%s by the compositor (0x%lx)",
                                 c ? "cloaked" : "no longer cloaked", (unsigned long)cl);
            cloaked = c;
        }
        break;
      }
      case 0x0219:                     /* WM_DEVICECHANGE */
        if (wp == 0x0007)              /* DBT_DEVNODES_CHANGED */
            what = dupstr("devices changed (a monitor plugged in or out, among others)");
        break;
      case WM_SETTINGCHANGE:
        if (wp == SPI_SETWORKAREA) {
            what = dupstr("the work area changed");
        }
        break;
    }
    {
        int mc = GetSystemMetrics(SM_CMONITORS);
        if (monitors >= 0 && mc != monitors && !what)
            what = dupprintf("%d monitors now (were %d)", mc, monitors);
        monitors = mc;
    }
    if (!what)
        return;
    kitty_test_geometry(h, &g);
    dxgi = kitty_d2d_test_output_dup(wgs->painter);
    line = dupprintf(KT_TEST_EVENT_FMT, what,
                     (long)g.wr.left, (long)g.wr.top, (long)(g.wr.right - g.wr.left),
                     (long)(g.wr.bottom - g.wr.top), (long)g.o.x, (long)g.o.y,
                     (long)g.cr.right, (long)g.cr.bottom, (long)g.fr.left,
                     (long)g.fr.top, (long)(g.fr.right - g.fr.left),
                     (long)(g.fr.bottom - g.fr.top), g.mon, dxgi);
    logevent(wgs->logctx, line);
    sfree(line);
    sfree(dxgi);
    sfree(what);
}
#endif
static void kitty_post_quit(HWND hwnd, int code)
{
    if (kitty_in_menu_loop || kitty_in_move_loop || kitty_other_move_hwnd) {
        if (kitty_quit_after_modal < 0)
            kitty_quit_after_modal = code;
        if (kitty_other_move_hwnd)     /* that window's loop must end */
            PostMessage(kitty_other_move_hwnd, WM_CANCELMODE, 0, 0);
        else if (hwnd)
            PostMessage(hwnd, WM_CANCELMODE, 0, 0);
        return;
    }
    PostQuitMessage(code);
}
#endif

#ifdef MOD_LAUNCHER
/* Defined with the other command-line helpers below; WinMain's launcher
 * dispatch is its first user. */
static bool kitty_cmdline_has_token(const char *cl, const char *tok);
#endif

#ifdef MOD_PERSO
/* Defined with the window-placement code below; the message loop's deferred
 * close is its first user. */
static void kitty_on_window_closing(WinGuiSeat *wgs, HWND hwnd);
#endif

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmdline, int show)
{
    MSG msg;
    HRESULT hr;
    int guess_width, guess_height;

    NETDBG_TS("WinMain: enter");
    dll_hijacking_protection();
    enable_dit();

#ifdef MOD_PERSO
    /* KiTTY: the rename guard, before any window, ini or registry access - and
     * therefore before the -launcher / -cfgbox / -ed dispatches
     * further down, all of which pass through here. The stock PuTTY targets
     * that also build this file are deliberately not guarded. */
    {
        /* "putty" too: tools that expect a putty.exe are pointed at a
         * renamed copy, a long-standing use that must keep working. */
        static const char *const names[] = { "kitty", "putty" };
        if (kitty_rename_guard(names, lenof(names), 1))
            ExitProcess(1);
    }
    /* KiTTY: and, in a signed release build, does this file still carry our
     * signature? Compiled to nothing in a dev or test build. */
    if (kitty_signature_guard(1))
        ExitProcess(1);
    /* KiTTY: and, in a stamped release build, does this file still match its
     * integrity stamp? Compiled to nothing in a dev or test build. */
    if (kitty_selfcheck_guard(1))
        ExitProcess(1);
    /* KiTTY: the running program file's identity, before anything can start
     * kitty.exe again (kitty_selfstart.h). */
    kitty_selfstart_init();
    /* KiTTY: Break for a Local session (conpty.c): the helper attaches to
     * the program's console, sends the event and ends - before any
     * window, ini or registry access. */
    {
        int brk = conpty_break_helper(cmdline);
        if (brk >= 0)
            ExitProcess(brk);
    }
#endif

    hinst = inst;
    hprev = prev;

    sk_init();
    NETDBG_TS("after sk_init (winsock)");

    init_common_controls();

    /* Set Explicit App User Model Id so that jump lists don't cause
       PuTTY to hang on to removable media. */

    set_explicit_app_user_model_id();

    /* Ensure a Maximize setting in Explorer doesn't maximise the
     * config box. */
    defuse_showwindow();

    init_winver();

    /*
     * If we're running a version of Windows that doesn't support
     * WM_MOUSEWHEEL, find out what message number we should be
     * using instead.
     */
    if (osMajorVersion < 4 ||
        (osMajorVersion == 4 && osPlatformId != VER_PLATFORM_WIN32_NT))
        wm_mousewheel = RegisterWindowMessage("MSWHEEL_ROLLMSG");

    init_help();

    init_winfuncs();
    NETDBG_TS("after init_winfuncs");

    setup_gui_timing();

#ifdef MOD_PERSO
    /* KiTTY core activation: initialise KiTTY (crypt, config dir, kitty.ini,
     * shortcuts, save-mode/registry). hinst is set; PuTTY registry exists so
     * no first-run dialog. */
    /* KiTTY: the start-up inside InitWinMain can raise boxes of its own - on a
     * read-only medium the store setup says it cannot create kitty.ini or the
     * sessions directory - and a dialog created before the theming hook is
     * in place stays light. Hook them too, with the preference read straight
     * from kitty.ini, the registry or the system by the kitty.ini resolver, which
     * needs nothing loaded (kageant and kittygen start this way). Re-pointed
     * to the application's own reading right after InitWinMain, below. */
    kitty_theme_hook_dialogs(kitty_theme_pref_dark);
    NETDBG_TS("before InitWinMain");
    InitWinMain();
    NETDBG_TS("after InitWinMain");
    /* KiTTY: test builds only - the global settings as read here, then exit
     * (KITTY_TEST_SETTINGS_DUMP). A release build calls an empty function */
    { extern void kitty_testdoor_settings_kitty(void); kitty_testdoor_settings_kitty(); }
    /* KiTTY: -masterpwfile before any argument - the store is set up now
     * (InitWinMain), and -load must find the master password already there
     * whatever the order on the command line (cmdline.c) */
    { extern void kitty_masterpwfile_prescan(void); kitty_masterpwfile_prescan(); }

    /* KiTTY: from here on every dialog this thread creates - the configuration
     * box, the auxiliary windows, and the message boxes whose window procedure
     * lives inside Windows - paints in the chosen theme. It must come after
     * InitWinMain, which is what makes the setting readable, and before the
     * first window, so none is created untreated. The TERMINAL is not a dialog
     * and is deliberately untouched: its colours are its own settings. */
    kitty_theme_hook_dialogs(kitty_theme_app_dark);
    /* ...and re-read, cache dropped, when any KiTTY++ window announces that
     * the Appearance setting was stored (kitty_theme_announce_change). */
    kitty_theme_hook_pref(kitty_theme_app_pref, kitty_theme_app_pref_forget);
    /* The popup menus follow the same setting - the terminal's right-click
     * menu and system menu included. They are drawn by Windows from the
     * process-wide app mode, so it is set here, before the first menu exists;
     * without this they stayed light until the first dialog appeared and then
     * followed the system instead of the setting. */
    kitty_theme_app_mode(kitty_theme_app_pref());
    /* The configuration box is a dialog with a window class of its own, so it
     * is not the "#32770" the hook recognises by default and has to be named.
     * (windows/dialog.c passes this string to ShinyDialogBox.) */
    kitty_theme_hook_class("PuTTYConfigBox");
    /* The same for the host-key Security Alert, which ShinyDialogBox creates
     * with a class of its own too (windows/dialog.c, IDD_HOSTKEY)... */
    kitty_theme_hook_class("PuTTYHostKeyDialog");
    /* ...and its "More info" window (IDD_HK_MOREINFO), a class of its own */
    kitty_theme_hook_class("PuTTYHostKeyMoreInfo");
    /* ...and for the kscp transfer window of Send File / Get File
     * (kitty/kitty_xfer.c), a PLAIN window: no dialog manager behind it, its
     * background is the class brush, which the hook repaints while dark. */
    kitty_theme_hook_window_class("KiTTYxferwin");

    /* KiTTY hidden editor (blocnote): SHIFT+F2 / CTRL+SHIFT+F2 / the kitty.ini
     * drag-drop / -edit relaunch KiTTY as "kitty.exe -ed[b] [file]". Intercept
     * that here and run the editor's own message loop instead of opening a
     * terminal session. (The intercept that the original KiTTY put at the top
     * of WinMain was dropped during the port; -ed/-edb otherwise fall through
     * to cmdline_error "unknown option".) */
    {
        char *cl = cmdline ? cmdline : (char *)"";
        while (*cl == ' ') cl++;
        if (!strncmp(cl, "-ed ", 4) || !strcmp(cl, "-ed") ||
            !strncmp(cl, "-edb ", 5) || !strcmp(cl, "-edb")) {
            kitty_wev_missing_features();   /* event 902 at every start */
            return Notepad_WinMain(inst, prev, cl, show);
        }
#ifdef MOD_LAUNCHER
        /* KiTTY session launcher: "kitty.exe -launcher" opens the launcher
         * window (a quick-launch list of saved sessions) instead of a session.
         *
         * The option is looked for ANYWHERE on the command line, not only at
         * its start. It used to be matched as a prefix, so
         * "kitty.exe -restrict-acl -launcher" - the form FEATURES.md
         * recommends for hardening the process that holds the session list -
         * fell through to the ordinary parser and died with "unknown option".
         *
         * And because the launcher is dispatched from here, BEFORE the command
         * line is parsed, -restrict-acl has to be honoured here too: otherwise
         * that command would have started an unrestricted launcher, which is
         * the exact failure this marker work is about - believing you are
         * hardened when you are not. "&R" from a parent KiTTY is handled the
         * same way, by the shared prefix helper. */
        /* KiTTY: "-cfgpanel <path>" opens the configuration box on that panel
         * instead of Session. Used by the workplace-proxy "did not answer"
         * notice to land the user on Connection/Proxy. Stripped here rather
         * than parsed later: the ordinary parser would reject it, and the panel
         * is not a session setting. */
        {
            char *p = strstr(cl, "-cfgpanel");
            if (p) {
                char panel[128];
                int i = 0;
                char *q = p + strlen("-cfgpanel");
                while (*q == ' ' || *q == '\t') q++;
                if (*q == '"') {
                    /* Quoted: panel paths can contain spaces
                     * ("Connection/SSH/Host keys"), and the screenshot
                     * pipeline addresses every panel by its exact path. */
                    q++;
                    while (*q && *q != '"' && i < (int)sizeof(panel)-1)
                        panel[i++] = *q++;
                    if (*q == '"') q++;
                } else {
                    while (*q && *q != ' ' && *q != '\t' && i < (int)sizeof(panel)-1)
                        panel[i++] = *q++;
                }
                panel[i] = '\0';
                if (panel[0])
                    kitty_cfgbox_open_on_panel(panel);
                /* blank the option out so the ordinary parser never sees it */
                while (p < q) *p++ = ' ';
            }
        }
        /* KiTTY: "-hkfilter <host>" and "-hkselect <hash>": the Host Keys
         * leaf opens with its filter set and that key selected (the notice
         * of a key the host key update stored). Stripped like -cfgpanel. */
        {
            static const char *const sw[] = { "-hkfilter", "-hkselect" };
            char *vals[2] = { NULL, NULL };
            for (int k = 0; k < 2; k++) {
                char *p = strstr(cl, sw[k]);
                if (p) {
                    char *q = p + strlen(sw[k]);
                    const char *v;
                    while (*q == ' ' || *q == '\t') q++;
                    if (*q == '"') {
                        v = ++q;
                        while (*q && *q != '"') q++;
                        vals[k] = dupprintf("%.*s", (int)(q - v), v);
                        if (*q == '"') q++;
                    } else {
                        v = q;
                        while (*q && *q != ' ' && *q != '\t') q++;
                        vals[k] = dupprintf("%.*s", (int)(q - v), v);
                    }
                    while (p < q) *p++ = ' ';
                }
            }
            if (vals[0] || vals[1])
                kitty_cfgbox_hk_filter(vals[0] ? vals[0] : "", vals[1] ? vals[1] : "");
            sfree(vals[0]);
            sfree(vals[1]);
        }
        /* KiTTY: "-cfgloaded" marks the session this box restores at startup
         * as deliberately loaded - the launcher's hotkey-conflict balloon
         * sets it, so fixing the hotkey it named saves back without the
         * overwrite warning. Stripped here like -cfgpanel above. */
        {
            char *p = strstr(cl, "-cfgloaded");
            if (p) {
                char *q = p + strlen("-cfgloaded");
                kitty_cfgbox_open_loaded();
                while (p < q) *p++ = ' ';
            }
        }
        {
            extern void kitty_mpw_consume_cmdline_switch(char *);
            char *lcl = handle_restrict_acl_cmdline_prefix(cl);
            if (kitty_cmdline_has_token(lcl, "-launcher")) {
                if (kitty_cmdline_has_token(lcl, "-restrict-acl") ||
                    kitty_cmdline_has_token(lcl, "-restrict_acl") ||
                    kitty_cmdline_has_token(lcl, "-restrictacl"))
                    restrict_process_acl();
                /* Let the MSI Restart Manager relaunch the tray launcher after
                 * an in-place upgrade closes it - restricted if we are. */
                RegisterApplicationRestart(restricted_acl() ?
                                           L"-restrict-acl -launcher" :
                                           L"-launcher", 0);
                /* the master key of the window that started it */
                kitty_mpw_consume_cmdline_switch(lcl);
                kitty_wev_missing_features();   /* event 902 at every start */
                return Launcher_WinMain(inst, prev, lcl, show);
            }
            /* KiTTY: "kitty.exe -manage" opens Manage Sessions alone, with
             * no configuration window behind it (kitty_sessorg.c); its Edit
             * opens one in this process. */
            if (kitty_cmdline_has_token(lcl, "-manage")) {
                extern int kitty_manage_WinMain(void);
                if (kitty_cmdline_has_token(lcl, "-restrict-acl") ||
                    kitty_cmdline_has_token(lcl, "-restrict_acl") ||
                    kitty_cmdline_has_token(lcl, "-restrictacl"))
                    restrict_process_acl();
                kitty_mpw_consume_cmdline_switch(lcl);
                kitty_wev_missing_features();   /* event 902 at every start */
                return kitty_manage_WinMain();
            }
        }
#endif
        /* KiTTY: terminal-session Restart Manager registration used to live here,
         * keyed off the raw command line. It moved to gui_term_process_cmdline()
         * in putty.c (just before prepare_session), where conf is fully populated
         * so we can (a) also cover a saved session Opened from the config box -
         * which reaches WinMain with NO -load/@ on the command line and was
         * therefore never registered - and (b) rebuild a CLEAN "-load NAME"
         * instead of replaying "-mpwkey <handle>"/"-send-to-tray", which broke
         * the relaunch. Only "-launcher" (tray) and "-ed" (editor) are handled
         * from the raw command line, above, because they never load a session. */
    }
#endif

    WinGuiSeat *wgs = snew(WinGuiSeat);
    memset(wgs, 0, sizeof(*wgs));
    wgs_link(wgs);

    wgs->seat.vt = &win_seat_vt;
    wgs->logpolicy.vt = &win_gui_logpolicy_vt;
    wgs->termwin.vt = &windows_termwin_vt;

    wgs->caret_x = wgs->caret_y = -1;
    wgs->busy_status = BUSY_NOT;

    wgs->conf = conf_new();

    /*
     * Initialize COM.
     */
    hr = CoInitialize(NULL);
    if (hr != S_OK && hr != S_FALSE) {
        char *str = dupprintf("%s Fatal Error", kitty_product_name());
        kitty_info_box(NULL, str, "Failed to initialize COM subsystem", NULL);
        sfree(str);
        return 1;
    }

    /*
     * Process the command line.
     * (If the command line doesn't provide enough info to start a
     * session, this will detour via the config box.)
     */
    NETDBG_TS("before gui_term_process_cmdline");
    gui_term_process_cmdline(wgs->conf, cmdline);
    NETDBG_TS("after gui_term_process_cmdline (config box / connect decided)");

    memset(&wgs->ucsdata, 0, sizeof(wgs->ucsdata));

    conf_cache_data(wgs);

    /*
     * Guess some defaults for the window size. This all gets
     * updated later, so we don't really care too much. However, we
     * do want the font width/height guesses to correspond to a
     * large font rather than a small one...
     */

    wgs->font_width = 10;
    wgs->font_height = 20;
    wgs->extra_width = 25 + strip_width(wgs);
    wgs->extra_height = 28;
    guess_width = wgs->extra_width + wgs->font_width * conf_get_int(
        wgs->conf, CONF_width);
    guess_height = wgs->extra_height + wgs->font_height * conf_get_int(
        wgs->conf, CONF_height);
    {
        RECT r;
        get_fullscreen_rect(wgs, &r);
        if (guess_width > r.right - r.left)
            guess_width = r.right - r.left;
        if (guess_height > r.bottom - r.top)
            guess_height = r.bottom - r.top;
    }

    {
        int winmode = WS_OVERLAPPEDWINDOW | WS_VSCROLL;
        int exwinmode = 0;
        const struct BackendVtable *vt =
            backend_vt_from_proto(be_default_protocol);
        bool resize_forbidden = false;
        if (vt && vt->flags & BACKEND_RESIZE_FORBIDDEN)
            resize_forbidden = true;
        wchar_t *uappname = dup_mb_to_wc(DEFAULT_CODEPAGE, appname);
        wgs->window_name = dup_mb_to_wc(DEFAULT_CODEPAGE, appname);
        kitty_logbox_retitle(wgs->window_name);
        wgs->icon_name = dup_mb_to_wc(DEFAULT_CODEPAGE, appname);
        if (!conf_get_bool(wgs->conf, CONF_scrollbar))
            winmode &= ~(WS_VSCROLL);
        if (conf_get_int(wgs->conf, CONF_resize_action) == RESIZE_DISABLED ||
            resize_forbidden)
            winmode &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);
        if (conf_get_bool(wgs->conf, CONF_alwaysontop))
            exwinmode |= WS_EX_TOPMOST;
        if (conf_get_bool(wgs->conf, CONF_sunken_edge))
            exwinmode |= WS_EX_CLIENTEDGE;
#ifdef MOD_PERSO
        /* KiTTY (classic parity): which of the window's own buttons exist. See
         * conf.h - dropping WS_SYSMENU removes all three caption buttons whatever
         * the other settings say, because Windows will not draw one without it.
         * "Closable" is handled separately, on the system menu (kitty_apply_window_
         * buttons), so that it also greys the X and disables Alt+F4. */
        winmode = kitty_window_button_styles(wgs->conf, winmode);
        /* KiTTY: a Direct2D window where transparency is allowed is layered
         * from its creation (at full opacity, set right after), and stays
         * so. Its flip-model swap chain is then dimmed by the layered alpha
         * like GDI's output, title bar included; making an open flip-model
         * window layered later freezes it (paint-d2d.c). The renderer is
         * asked once, here, for this style and for the painter below, so
         * the two cannot disagree (kitty_renderer_is_d2d). */
        bool kitty_want_d2d = kitty_renderer_is_d2d();
        /* renderer=d2dcomp (hknet/KiTTY#88): no redirection surface, so the
         * compositor shows only our own composition visual (paint-d2d.c).
         * Windows' scroll bar cannot show on such a window: it draws its
         * own (kitty_sb_*). Transparency stays the layered alpha, which dims
         * the visual and the frame alike (measured). Not for a window
         * embedded in another program (#554): unmeasured there. */
        bool kitty_want_comp = kitty_want_d2d && kitty_renderer_is_d2dcomp() &&
                               !KITTY_EMBEDDED();
        if (kitty_want_comp) {
            exwinmode |= 0x00200000;   /* WS_EX_NOREDIRECTIONBITMAP, Windows 8 */
            winmode &= ~WS_VSCROLL;
        }
        wgs->comp_window = kitty_want_comp;
        if (kitty_want_d2d && GetTransparencyFlag())
            exwinmode |= WS_EX_LAYERED;
      kitty_make_window:
#endif

#ifdef TEST_ANSI_WINDOW
        /* For developer testing of ANSI window support, pretend
         * CreateWindowExW failed */
        wgs->term_hwnd = NULL;
        SetLastError(ERROR_CALL_NOT_IMPLEMENTED);
#else
        unicode_window = true;
        sw_PeekMessage = PeekMessageW;
        sw_DispatchMessage = DispatchMessageW;
        sw_DefWindowProc = DefWindowProcW;
        wgs->term_hwnd = CreateWindowExW(
            exwinmode, terminal_window_class_w(), uappname,
            winmode, CW_USEDEFAULT, CW_USEDEFAULT,
            guess_width, guess_height, NULL, NULL, inst, NULL);
#endif

#if defined LEGACY_WINDOWS || defined TEST_ANSI_WINDOW
        if (!wgs->term_hwnd && GetLastError() == ERROR_CALL_NOT_IMPLEMENTED) {
            /* Fall back to an ANSI window, swapping in all the ANSI
             * window message handling functions */
            unicode_window = false;
            sw_PeekMessage = PeekMessageA;
            sw_DispatchMessage = DispatchMessageA;
            sw_DefWindowProc = DefWindowProcA;
            wgs->term_hwnd = CreateWindowExA(
                exwinmode, terminal_window_class_a(), appname,
                winmode, CW_USEDEFAULT, CW_USEDEFAULT,
                guess_width, guess_height, NULL, NULL, inst, NULL);
        }
#endif

        if (!wgs->term_hwnd) {
            modalfatalbox("Unable to create terminal window: %s",
                          win_strerror(GetLastError()));
        }
        /* KiTTY: the title bar and border follow the Appearance setting like
         * the dialogs do - set before the window is shown, so it never flashes
         * the other way. The client area stays the session's own colours. */
#ifdef MOD_PERSO
        kitty_theme_frame(wgs->term_hwnd, kitty_theme_app_dark());
        /* a layered window is not drawn at all until its attributes are set */
        if (exwinmode & WS_EX_LAYERED)
            SetLayeredWindowAttributes(wgs->term_hwnd, 0, 255, LWA_ALPHA);
#endif
        /* The window's painter (paint.h): KiTTY paints with Direct2D unless
         * [KiTTY] renderer=gdi asks for GDI, the one every build has. Where
         * Direct2D cannot be used (Windows older than 8.1, or its creation
         * fails) the window silently uses GDI. */
        wgs->painter = NULL;
#ifdef MOD_PERSO
        if (kitty_want_d2d)
            wgs->painter = kitty_painter_d2d_new(
                wgs->term_hwnd, conf_get_int(wgs->conf, CONF_font_quality),
                kitty_want_comp);
        if (!wgs->painter && kitty_want_comp) {
            /* renderer=d2dcomp could not be made: a window without a
             * redirection surface shows nothing GDI draws, so it is made
             * again as a plain Direct2D window, with Windows' scroll bar.
             * Nothing hangs on it yet (no seat in GWLP_USERDATA). WndProc
             * lets its messages pass (kitty_win_recreating). */
            kitty_comp_fallback_step = (unsigned long)(ULONG_PTR)
                GetPropA(wgs->term_hwnd, "KiTTY.renderer.fail");
            kitty_win_recreating = true;
            DestroyWindow(wgs->term_hwnd);
            kitty_win_recreating = false;
            wgs->term_hwnd = NULL;
            kitty_want_comp = wgs->comp_window = false;
            exwinmode &= ~0x00200000;
            if (conf_get_bool(wgs->conf, CONF_scrollbar))
                winmode |= WS_VSCROLL;
            goto kitty_make_window;
        }
#endif
        if (!wgs->painter)
            wgs->painter = kitty_painter_gdi_new(wgs->term_hwnd, &wgs->pal);
#ifdef MOD_PERSO
        {
            /* the display's ready signal, if this painter has one, for the
             * frame pacing (windows/kitty_pace.c) */
            void kitty_pace_set_frame_signal(HANDLE);
            kitty_pace_set_frame_signal(kp_frame_signal(wgs->painter));
        }
        /* rows that only scrolled keep their pixels (terminal.c) */
        kitty_term_scroll_hook = kitty_win_scroll_rows;
        /* the cursor's blink, for the cursor layer (kitty_clayer_blink) */
        kitty_cursor_blink_hook = kitty_clayer_blink;
#ifdef MOD_FAR2L
        /* far2l images: the cell size and origin (kitty_far2l_image_term.c) */
        kitty_far2l_cell_hook = far2l_cell_size;
#endif
        /* kitty graphics: PNG and zlib decoding (kitty_gfx_term.c), and
         * JPEG for iTerm2 images */
        kitty_gfx_decode_png_hook = gfx_decode_png;
        kitty_gfx_decode_file_hook = gfx_decode_file;
        kitty_gfx_decode_anim_hook = gfx_decode_anim;
        kitty_gfx_inflate_hook = gfx_inflate;
        /* the animations wait while the window cannot be seen */
        kitty_gfx_paused_hook = gfx_paused;
#endif
#ifdef MOD_PERSO
        /* KiTTY: a terminal window has existed in this process. What
         * [ConfigBox] noexit is about - see the respawn at the foot of the
         * message loop. */
        kitty_terminal_window_created = true;
#endif
        /* KiTTY: Hello-protected key files (userauth hooks). The window
         * anchors the prompt card and names this instance on it. */
        kitty_hello_terminal_init(wgs->term_hwnd);
#ifdef MOD_PERSO
        /* KiTTY: a login TYPED at the SSH prompts goes into the running
         * session's settings, so "Duplicate session" and the transfer tools
         * (WinSCP, FileZilla, kscp) get it too, not only a login that was
         * stored in the session. The setters honour [KiTTY]
         * userpasssshnosave. Process-global, so installing it once is
         * enough; it writes whichever seat is active (kitty_set_active_seat).
         * Refs hknet/KiTTY#50. */
        {
            ssh_userauth_set_credentials_hook(kitty_userauth_credentials);
            /* the first-connect offer: a new host key, then the login */
            ssh_userauth_set_done_hook(kitty_userauth_done);
            kitty_hostkey_stored_hook = kitty_hostkey_stored;
            kitty_logging_error_hook = kitty_logging_error;
            kitty_eventlog_line_hook = kitty_evlog_line;
            kitty_switchnotice_click = kitty_evlog_click;
            {
                extern void (*kitty_portfwd_dynamic_hook)(unsigned, bool);
                kitty_portfwd_dynamic_hook = kitty_pf_dynamic;
            }
        }
#endif
#ifdef MOD_PERSO
        /* KiTTY #554: embed into the host window. SetParent is done HERE (after
         * creation), not via CreateWindow's hWndParent, because the latter breaks
         * keyboard focus for the embedded terminal (Remote4Support fork note).
         * We also switch to WS_CHILD: a plain SetParent on an overlapped window
         * leaves it an owned pop-up (GetParent==0, drawn at its own screen
         * coordinates, invisible inside the host) -- WS_CHILD makes it a real
         * clipped child and wires up the parent focus chain. Then fill the host's
         * client area; the host may resize us afterwards via WM_SIZE. */
        if (KITTY_EMBEDDED()) {
            if (IsWindow(kitty_hwnd_parent)) {
                LONG_PTR st = GetWindowLongPtr(wgs->term_hwnd, GWL_STYLE);
                st &= ~(WS_OVERLAPPEDWINDOW | WS_POPUP);
                st |= WS_CHILD;
                SetWindowLongPtr(wgs->term_hwnd, GWL_STYLE, st);
                /* Drop the sunken/raised frame so the terminal sits flush in the
                 * host pane (no sub-window border). */
                LONG_PTR ex = GetWindowLongPtr(wgs->term_hwnd, GWL_EXSTYLE);
                ex &= ~(WS_EX_CLIENTEDGE | WS_EX_WINDOWEDGE |
                        WS_EX_DLGMODALFRAME | WS_EX_STATICEDGE);
                SetWindowLongPtr(wgs->term_hwnd, GWL_EXSTYLE, ex);
                SetParent(wgs->term_hwnd, kitty_hwnd_parent);
                kitty_hwnd_parent_main =
                    GetAncestor(kitty_hwnd_parent, GA_ROOTOWNER);
                SetWindowPos(wgs->term_hwnd, NULL, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                             SWP_FRAMECHANGED);
                RECT prc;
                if (GetClientRect(kitty_hwnd_parent, &prc) &&
                    prc.right > 0 && prc.bottom > 0)
                    MoveWindow(wgs->term_hwnd, 0, 0, prc.right - prc.left,
                               prc.bottom - prc.top, TRUE);
                /* fill-tracking timer is armed after ShowWindow (below). */
            } else {
                kitty_hwnd_parent = NULL;   /* stale handle: behave normally */
            }
        }
#endif
        memset(&wgs->dpi_info, 0, sizeof(struct _dpi_info));
        init_dpi_info(wgs);
        sfree(uappname);
    }

    SetWindowLongPtr(wgs->term_hwnd, GWLP_USERDATA, (LONG_PTR)wgs);
#ifdef MOD_PERSO
    /* KiTTY Ctrl-Tab: stamp this window's creation time into the 8 class-extra
     * bytes so CtrlTabWindowProc can order windows for next/prev switching. */
    if (conf_get_int(wgs->conf, CONF_ctrl_tab_switch) && GetCtrlTabFlag()) {
        int wx = GetClassLong(wgs->term_hwnd, GCL_CBWNDEXTRA);
        FILETIME ft; GetSystemTimeAsFileTime(&ft);
        SetWindowLong(wgs->term_hwnd, wx - 8, ft.dwHighDateTime);
        SetWindowLong(wgs->term_hwnd, wx - 4, ft.dwLowDateTime);
    }
    /* KiTTY: accept files dropped on the terminal window (kscp upload), unless
     * the session has that switched off - then the window is not registered for
     * drops at all, so the cursor shows "forbidden" instead of the drop being
     * accepted and then quietly dropped. Re-applied after Change Settings. */
    DragAcceptFiles(wgs->term_hwnd, conf_get_bool(wgs->conf, CONF_kscp_dragdrop));
#endif

    /*
     * Initialise the fonts, simultaneously correcting the guesses
     * for font_{width,height}.
     */
    NETDBG_TS("win: before init_fonts");
    init_fonts(wgs, 0, 0);
    NETDBG_TS("win: after init_fonts");

    /*
     * Prepare a logical palette.
     */
    init_palette(wgs);

    /*
     * Initialise the terminal. (We have to do this _after_
     * creating the window, since the terminal is the first thing
     * which will call schedule_timer(), which will in turn call
     * timer_change_notify() which will expect hwnd to exist.)
     */
    wgs->term = term_init(wgs->conf, &wgs->ucsdata, &wgs->termwin);
#ifdef MOD_PERSO
    /* -title: the window-only title (term_set_window_only_title) */
    if (kitty_cli_title) {
        term_set_window_only_title(wgs->term, kitty_cli_title);
        sfree(kitty_cli_title);
        kitty_cli_title = NULL;
    }
    /* Ease blinking: every step is a frame, a GDI frame costs the most
     * (KiTTY.renderer 1 = the GDI painter, paint-gdi.c) */
    if ((ULONG_PTR)GetPropA(wgs->term_hwnd, "KiTTY.renderer") == 1)
        term_set_fade_rate(wgs->term, 15);
    /* the cursor's blink on the painter's layer, where it has one: no
     * frames for it (kitty_clayer_*) */
    if (kp_layer_ok(wgs->painter)) {
        wgs->clayer_on = true;
        term_set_cursor_layer(wgs->term, true);
    }
    /* the fonts were measured before the terminal existed (CSI 16 t) */
    term_notify_cell_size_pixels(wgs->term, wgs->font_width, wgs->font_height);
    term_notify_dpi(wgs->term, wgs->dpi_info.cur_dpi.y);   /* ReportCellSize */
    kitty_set_active_seat(wgs);
    /* -loginscript: deferred here because ReadInitScript writes the GLOBAL conf,
     * which kitty_set_active_seat has only just made valid (it was NULL during
     * the putty.c command-line parse). Consume once. */
    if (kitty_cli_loginscript) {
        ReadInitScript(kitty_cli_loginscript);
        sfree(kitty_cli_loginscript);
        kitty_cli_loginscript = NULL;
    } else {
        /*
         * Arm the session's stored login script, exactly as classic KiTTY did
         * (ReadInitScript(NULL) at this point in its own window.c).
         *
         * This wiring was LOST in the forward-port to 0.84: the driver that scans
         * incoming data was re-added, but nothing ever loaded the stored script
         * into ScriptFileContent, so for the life of 0.84 a saved script has been
         * written, shown and protected - and then silently never run unless
         * somebody typed /loadinitscript. Classic armed it here, on reconnect, and
         * when the file was picked in the config box.
         *
         * Restored without a gate, deliberately. It is our regression, so the fix
         * is to do what the user already configured and classic already did;
         * making them re-approve their own working setup would charge them for
         * our mistake. ReadInitScript self-skips when there is nothing stored.
         */
        ReadInitScript(NULL);
    }
    kitty_apply_transparency(wgs);
    /* kitty_apply_window_pos is deferred until AFTER the startup sizing/clamp
     * block below, so the single-monitor working-area clamp can't undo a
     * cross-monitor restore (see kitty_apply_window_pos). */
    /* KiTTY feature: per-session icon (CONF_icone / CONF_iconefile) */
    kitty_apply_icon(wgs->term_hwnd, wgs->conf);
#ifdef MOD_BACKGROUNDIMAGE
    /* KiTTY feature: background image - load the configured image into the
     * module-global backgrounddc. The paint-time blit is wired in
     * do_text_internal (per-cell compositing for default-bg cells), adapted
     * to 0.84's direct-to-window paint path. */
    kitty_apply_background(wgs->term_hwnd, wgs->conf);
    /* KiTTY background-image slideshow: arm a repeating timer rotating the image
     * through the folder. Period = CONF_bg_slideshow, else ImageSlideDelay (ini
     * "slidedelay"). Inert unless a bg image is active with a positive delay. */
    if (GetBackgroundImageFlag()
        && conf_get_int(wgs->conf, CONF_bg_type) != 0) {
        int slide = conf_get_int(wgs->conf, CONF_bg_slideshow);
        int period = slide > 0 ? slide : (ImageSlideDelay > 0 ? ImageSlideDelay : 0);
        if (period > 0)
            SetTimer(wgs->term_hwnd, TIMER_SLIDEBG_WIN, period * 1000, NULL);
    }
#endif
    /* KiTTY feature: auto-minimise-to-tray when SendToTray is set.
     * Skipped when embedded (#554): a child window in the tray is nonsense. */
    if (conf_get_int(wgs->conf, CONF_sendtotray) && !KITTY_EMBEDDED())
        SetAutoSendToTray(1);
    /* KiTTY feature: auto-command sent automatically after login.
     * First fire is delayed to let the connection establish ([KiTTY]
     * initdelay, seconds); subsequent lines re-arm at autocommand_delay
     * (see WM_TIMER below). */
    {
        const char *ac = conf_get_str(wgs->conf, CONF_autocommand);
        if (ac && ac[0])
            SetTimer(wgs->term_hwnd, TIMER_AUTOCOMMAND,
                     init_delay > 0 ? init_delay : 1500, NULL);
    }
    /* KiTTY feature: anti-idle. The timer PERIOD is the configured interval
     * ([KiTTY] antiidledelay, in seconds), so kitty_antiidle_tick() just sends.
     * Classic KiTTY instead ran a fixed 30-second timer and counted ticks to
     * AntiIdleCountMax; that counter is gone (7e2e290f) and nothing here counts
     * any more.
     *
     * Milliseconds computed in 64 bits and bounded before the cast: seconds is
     * an int from kitty.ini, and a 32-bit multiply by 1000 wraps at 4,294,968
     * seconds - which arms a 704 ms timer instead of a 49-day one. kitty.c caps
     * the value at a day, and this is the second half of that same belt: a
     * caller reaching AntiIdleSeconds another way cannot produce a flood here.
     * (USER_TIMER_MAXIMUM is Windows' own ceiling, ~24.8 days.) */
    {
        const char *ai = conf_get_str(wgs->conf, CONF_antiidle);
        if ((ai && ai[0]) || AntiIdleStr[0]) {
            long long secs = (AntiIdleSeconds > 0 ? AntiIdleSeconds : 180);
            long long ms = secs * 1000LL;
            if (ms > (long long)USER_TIMER_MAXIMUM) ms = USER_TIMER_MAXIMUM;
            SetTimer(wgs->term_hwnd, TIMER_ANTIIDLE, (UINT)ms, NULL);
        }
    }
    /* KiTTY feature: rutty scripting. The on-connect script is armed in
     * start_backend, not here: this runs once per PROCESS, and the script has to
     * run once per CONNECTION. See kitty_arm_script_on_connect(). */
#endif
    setup_clipboards(wgs->term, wgs->conf);
    wgs->logctx = log_init(&wgs->logpolicy, wgs->conf);
    term_provide_logctx(wgs->term, wgs->logctx);
#ifdef MOD_PERSO
    /* KiTTY: the font line init_fonts could not write yet (no log then) */
    kitty_font_event(wgs);
    if (cmdline_link_user_refused())   /* the ssh:// link's user name */
        logevent(wgs->logctx, KT_URL_USER_REFUSED_EVENT);
    if (kitty_comp_fallback_step) {    /* renderer=d2dcomp made again plain */
        char *m = dupprintf(KT_D2D_COMP_FALLBACK_EVENT, kitty_comp_fallback_step);
        logevent(wgs->logctx, m);
        sfree(m);
    }
    /* KiTTY feature: URL hyperlinks - init urlhack + compile regex. After
     * log_init: a custom pattern that does not compile is reported in this
     * Terminal Window's Event Log (urlhack_report_fallback), which needs logctx. */
    kitty_url_init();
    kitty_url_config(wgs->conf);
    {
        /* KiTTY: arm log rotation (hknet/KiTTY#92, logging.c): no timer
         * for a name that cannot change, else a check every minute (or
         * every N s if that is shorter). */
        int rot = conf_get_int(wgs->conf, CONF_logtimerotation);
        unsigned period = (rot > 0 && wgs->term_hwnd) ?
            logfile_rotation_setup(wgs->logctx, rot) : 0;
        if (period)
            SetTimer(wgs->term_hwnd, TIMER_LOGROTATION, period, NULL);
    }
#endif
    term_size(wgs->term, conf_get_int(wgs->conf, CONF_height),
              conf_get_int(wgs->conf, CONF_width),
              conf_get_int(wgs->conf, CONF_savelines));

    /*
     * Correct the guesses for extra_{width,height}.
     */
    {
        RECT cr, wr;
        GetWindowRect(wgs->term_hwnd, &wr);
        GetClientRect(wgs->term_hwnd, &cr);
        wgs->offset_width = wgs->offset_height =
            conf_get_int(wgs->conf, CONF_window_border);
        set_extra_from_rects(wgs, &wr, &cr);
    }

    /*
     * Compute what size we _really_ want the window to be.
     */
    guess_width = wgs->extra_width + wgs->font_width * wgs->term->cols;
    guess_height = wgs->extra_height + wgs->font_height * wgs->term->rows;

    /*
     * Resize the window to that size, also repositioning it if it's extended
     * off the edge of a monitor.
     */
    {
        /* Find the previous coordinates of the window */
        RECT winr;
        GetWindowRect(wgs->term_hwnd, &winr);

        int x = winr.left;
        int y = winr.top;

        /* Adjust them if necessary */
        RECT war;
        if (get_workingarea_rect(wgs, &war)) {
            /*
             * Try to ensure the window is entirely within the monitor's
             * working area, by adjusting its position if not.
             *
             * We first move it left, if it overlaps off the right side. Then
             * we move it right if it overlaps off the left side. This means
             * that if it's wider than the working area (so that some overlap
             * is unavoidable), we prefer to get its left edge in bounds than
             * its right edge. Similarly, we do the y checks in the same
             * order, privileging the top edge over the bottom.
             */
            if (x + guess_width > war.right)
                x = war.right - guess_width;
            if (x < war.left)
                x = war.left;
            if (y + guess_height > war.bottom)
                y = war.bottom - guess_height;
            if (y < war.top)
                y = war.top;
        }

        /* And set the window to the final size and position we've chosen.
         * Skipped when embedded (#554): the window is sized to the host's client
         * area and must not be repositioned to monitor coordinates. */
#ifdef MOD_PERSO
        if (!KITTY_EMBEDDED())
#endif
        SetWindowPos(wgs->term_hwnd, NULL, x, y, guess_width, guess_height,
                    SWP_NOREDRAW | SWP_NOZORDER);
    }

#ifdef MOD_PERSO
    /* KiTTY: apply remembered/pinned window position AFTER the sizing+clamp
     * block above, so the single-monitor working-area clamp can't undo a
     * restore onto another (possibly different-DPI) monitor. Done before
     * ShowWindow, so there's no visible jump. True when the remembered
     * placement was left maximised: shown maximised below. */
    bool kitty_start_max = kitty_apply_window_pos(wgs);
#endif

    /*
     * Set up a caret bitmap, with no content.
     */
    {
        char *bits;
        int size = (wgs->font_width + 15) / 16 * 2 * wgs->font_height;
        bits = snewn(size, char);
        memset(bits, 0, size);
        wgs->caretbm = CreateBitmap(wgs->font_width, wgs->font_height,
                                    1, 1, bits);
        sfree(bits);
    }
    CreateCaret(wgs->term_hwnd, wgs->caretbm,
                wgs->font_width, wgs->font_height);

    /*
     * Initialise the scroll bar.
     */
    {
        SCROLLINFO si;

        si.cbSize = sizeof(si);
        si.fMask = SIF_ALL | SIF_DISABLENOSCROLL;
        si.nMin = 0;
        si.nMax = wgs->term->rows - 1;
        si.nPage = wgs->term->rows;
        si.nPos = 0;
        wgs->sb_total = wgs->sb_page = wgs->term->rows;
        wgs->sb_start = 0;
        if (!wgs->comp_window)         /* KiTTY: renderer=d2dcomp has its own */
            SetScrollInfo(wgs->term_hwnd, SB_VERT, &si, false);
    }

    /*
     * Prepare the mouse handler.
     */
    wgs->lastact = MA_NOTHING;
    wgs->lastbtn = MBT_NOTHING;
    wgs->dbltime = GetDoubleClickTime();

    /*
     * Set up the session-control options on the system menu.
     */
    {
        HMENU m;
        int j;
        char *str;
#ifdef MOD_PERSO
        HMENU winmenu, toolmenu;
#endif

        wgs->popup_menus[SYSMENU].menu = GetSystemMenu(wgs->term_hwnd, false);
        wgs->popup_menus[CTXMENU].menu = CreatePopupMenu();

        /* KiTTY: keep an explicit Paste command in both the system menu and
         * right-click context menu. In Windows mouse mode, right-click opens the
         * context menu instead of pasting, so the menu item is the discoverable
         * paste path (matching classic KiTTY/PuTTY behaviour). */

        wgs->savedsess_menu = CreateMenu();
        get_sesslist(&sesslist, true);
        update_savedsess_menu(wgs);

        for (j = 0; j < lenof(wgs->popup_menus); j++) {
            m = wgs->popup_menus[j].menu;

            AppendMenu(m, MF_ENABLED, IDM_SHOWLOG, "&Event Log");
            AppendMenu(m, MF_SEPARATOR, 0, 0);
            /* KiTTY: "New Session..." (config box with DEFAULT settings) is
             * hidden - "Inherit New Session" covers the case with this
             * window's settings pre-loaded, and a fresh default box is one
             * kitty.exe start away. Restore the line if users miss it (the
             * IDM_NEWSESS handler is still in place). */
            /* AppendMenu(m, MF_ENABLED, IDM_NEWSESS, "Ne&w Session..."); */
            AppendMenu(m, MF_ENABLED, IDM_DUPSESS, "&Duplicate Session");
#ifdef MOD_PERSO
            AppendMenu(m, MF_ENABLED, IDM_NEWDUPSESS, KT_SYSMENU_INHERIT_NEW_SESSION);
#endif
#ifdef MOD_RECONNECT
            AppendMenu(m, MF_ENABLED, IDM_RESTARTSESSION, KT_SYSMENU_CLOSE_RESTART);
#endif
            AppendMenu(m, MF_POPUP | MF_ENABLED, (UINT_PTR)wgs->savedsess_menu,
                       "Sa&ved Sessions");
#ifdef MOD_PERSO
            AppendMenu(m, MF_ENABLED, IDM_SAVENEWSESS, KT_SYSMENU_SAVE_AS_NEW);
#endif
            AppendMenu(m, MF_ENABLED, IDM_RECONF, "Chan&ge Settings...");
            AppendMenu(m, MF_SEPARATOR, 0, 0);
            AppendMenu(m, MF_ENABLED, IDM_PASTE, "&Paste");
            bool copyall_enabled = !copyall_refused(wgs);
            AppendMenu(m, copyall_enabled ? MF_ENABLED : MF_GRAYED,
                       IDM_COPYALL, "C&opy All to Clipboard");
#ifdef MOD_PERSO
            {   /* KiTTY: the scrollback search's bar, with its key shown */
                char label[256];
                AppendMenu(m, MF_ENABLED, IDM_SEARCH,
                           ShortcutMenuText(KT_SYSMENU_FIND, GetShortcutKey(IDM_SEARCH),
                                            label, sizeof label));
            }
#endif
            AppendMenu(m, MF_ENABLED, IDM_CLRSB, "C&lear Scrollback");
            AppendMenu(m, MF_ENABLED, IDM_RESET, "Rese&t Terminal");
#ifndef MOD_PERSO
            AppendMenu(m, MF_SEPARATOR, 0, 0);
            /* Full Screen: when Alt+Enter toggling is enabled for this
             * session, advertise the key in the label so the user knows
             * how to leave full screen (no title bar / menu is visible). */
            AppendMenu(m, (conf_get_int(wgs->conf, CONF_resize_action)
                           == RESIZE_DISABLED) ? MF_GRAYED : MF_ENABLED,
                       IDM_FULLSCREEN,
                       conf_get_bool(wgs->conf, CONF_fullscreenonaltenter)
                       ? "&Full Screen (Alt+Enter)" : "&Full Screen");
#endif
#ifdef MOD_PERSO
            /* ---- "Window" submenu: appearance & window state ---- */
            winmenu = CreatePopupMenu();
            /* Two ways to not get these: the feature switched off globally
             * (kitty.ini [KiTTY] transparency=no), or this session carrying -1,
             * which means "never dim this window". kitty_sync_transparency_menu
             * keeps that in step if the session value changes later. */
            if (GetTransparencyFlag()
                && conf_get_int(wgs->conf, CONF_transparencynumber) != -1) {
                AppendMenu(winmenu, MF_ENABLED, IDM_TRANSPARUP,   KT_SYSMENU_TRANSPARENCY_UP);
                AppendMenu(winmenu, MF_ENABLED, IDM_TRANSPARDOWN, KT_SYSMENU_TRANSPARENCY_DOWN);
                AppendMenu(winmenu, MF_SEPARATOR, 0, 0);
            }
            AppendMenu(winmenu, MF_ENABLED, IDM_FONTUP,       KT_SYSMENU_FONT_UP);
            AppendMenu(winmenu, MF_ENABLED, IDM_FONTDOWN,     KT_SYSMENU_FONT_DOWN);
            /* greyed in WM_INITMENUPOPUP while there is nothing to reset */
            AppendMenu(winmenu, MF_GRAYED,  IDM_FONTRESET,    KT_SYSMENU_FONT_RESET);
            AppendMenu(winmenu, MF_SEPARATOR, 0, 0);
            AppendMenu(winmenu, MF_ENABLED, IDM_FONTNEGATIVE, KT_SYSMENU_INVERT_COLOURS);
            AppendMenu(winmenu, MF_ENABLED, IDM_FONTBLACKANDWHITE, KT_SYSMENU_BLACK_ON_WHITE);
            AppendMenu(winmenu, MF_SEPARATOR, 0, 0);
            /* Full Screen with the window's other states; its key (Alt+Enter
             * or a [Shortcuts] one) is shown by kitty_menu_show_shortcuts */
            AppendMenu(winmenu, (conf_get_int(wgs->conf, CONF_resize_action)
                                 == RESIZE_DISABLED) ? MF_GRAYED : MF_ENABLED,
                       IDM_FULLSCREEN, KT_SYSMENU_FULL_SCREEN);
            AppendMenu(winmenu, MF_ENABLED, IDM_VISIBLE,      KT_SYSMENU_ALWAYS_ON_TOP);
            AppendMenu(winmenu, MF_ENABLED, IDM_WINROL,       KT_SYSMENU_ROLLUP);
            AppendMenu(winmenu, MF_ENABLED, IDM_TOTRAY,       KT_SYSMENU_SEND_TO_TRAY);
            AppendMenu(winmenu, MF_ENABLED, IDM_PROTECT,      KT_SYSMENU_PROTECT);
            /* A name in front of the title and in the launcher's list
             * (kitty_window_name_set). */
            AppendMenu(winmenu, MF_ENABLED, IDM_WINNAME,      KT_SYSMENU_NAME_WINDOW);
            AppendMenu(m, MF_POPUP | MF_ENABLED, (UINT_PTR)winmenu, KT_SYSMENU_WINDOW);

            /* ---- "Tools" submenu: transfer & integration ---- */
            toolmenu = CreatePopupMenu();
            AppendMenu(toolmenu, MF_ENABLED, IDM_SHOWPORTFWD, KT_SYSMENU_PORT_FORWARDINGS);
            AppendMenu(toolmenu, MF_SEPARATOR, 0, 0);
            /* Enabled or greyed in WM_INITMENUPOPUP: whether the tool behind
             * each entry exists can change while the window is open. The
             * shortcut after the tab is refreshed there too: the Shortcuts
             * switch on this menu turns the keys off and on. */
            {
                char label[256];
                AppendMenu(toolmenu, MF_ENABLED, IDM_WINSCP,
                           ShortcutMenuText(KT_SYSMENU_START_WINSCP,
                                            GetShortcutKey(IDM_WINSCP), label, sizeof label));
                AppendMenu(toolmenu, MF_ENABLED, IDM_PSCP,
                           ShortcutMenuText(KT_SYSMENU_SEND_FILE_PSCP,
                                            GetShortcutKey(IDM_PSCP), label, sizeof label));
                AppendMenu(toolmenu, MF_ENABLED, IDM_GETFILE,
                           ShortcutMenuText(KT_SYSMENU_GET_FILE,
                                            GetShortcutKey(IDM_GETFILE), label, sizeof label));
            }
            AppendMenu(toolmenu, MF_SEPARATOR, 0, 0);
            AppendMenu(toolmenu, MF_ENABLED, IDM_MNOTEPAD, KT_SYSMENU_OPEN_MNOTEPAD);
            AppendMenu(toolmenu, MF_ENABLED, IDM_MNOTEPAD_CLIP, KT_SYSMENU_OPEN_MNOTEPAD_CLIP);
            AppendMenu(toolmenu, MF_SEPARATOR, 0, 0);
            {
                int sa = kitty_script_active();
                AppendMenu(toolmenu, sa ? MF_GRAYED : MF_ENABLED,
                           IDM_RUNSCRIPTFILE, KT_SYSMENU_RUN_SCRIPT_FILE);
                AppendMenu(toolmenu, sa ? MF_ENABLED : MF_GRAYED,
                           IDM_STOPSCRIPT, KT_SYSMENU_STOP_SCRIPT);
                AppendMenu(toolmenu, MF_ENABLED,
                           IDM_TYPETEXTFILE, KT_SYSMENU_TYPE_TEXT_FILE);
            }
#ifdef MOD_ZMODEM
            /*
             * KiTTY does not implement ZModem: it drives the rz/sz helpers the
             * user supplies (Connection > ZModem). With no helper configured
             * the entries are NOT SHOWN - an entry whose only possible outcome
             * is "Unable to find ZModem receive program" reads as a broken
             * feature rather than an unconfigured one, and a greyed row that
             * explains itself in its own label is still a row nobody asked for.
             * Receive needs rz and Upload needs sz, set independently, so they
             * appear independently.
             *
             * The CONFIG PANEL stays visible regardless: it is where the paths
             * are set, so gating it on them would lock the feature away.
             */
            /* Nothing is added here: the ZModem entries are inserted (and
             * removed) in WM_INITMENUPOPUP, because whether they belong in the
             * menu at all depends on paths Change Settings can alter while the
             * window is open. */
#endif
            AppendMenu(toolmenu, MF_SEPARATOR, 0, 0);
            AppendMenu(toolmenu, MF_ENABLED, IDM_PRINT,        KT_SYSMENU_PRINT_CLIPBOARD);
            /* Both log items are re-labelled and enabled/greyed in
             * WM_INITMENUPOPUP: whether there is a log at all, and whether
             * clearing or rotating is what will happen, are only known when
             * the menu is opened. */
            AppendMenu(toolmenu, MF_ENABLED, IDM_OPENLOGFILE,  KT_SYSMENU_OPEN_LOG_FILE);
            AppendMenu(toolmenu, MF_ENABLED, IDM_CLEARLOGFILE, KT_SYSMENU_CLEAR_LOG_FILE);
            /* "Export current settings" exports the RUNNING session, a per-
             * connection action, so it belongs on the terminal menu. Whole-store
             * "Export all" / "Import" live in the config box (Session panel),
             * reachable at launch without a connection. */
            AppendMenu(toolmenu, MF_ENABLED, IDM_EXPORTSETTINGS, KT_SYSMENU_EXPORT_SETTINGS);
            AppendMenu(toolmenu, MF_SEPARATOR, 0, 0);
            AppendMenu(toolmenu, MF_ENABLED, IDM_SHORTCUTSTOGGLE, KT_SYSMENU_SHORTCUTS);
            AppendMenu(toolmenu, MF_ENABLED | (GetHyperlinkFlag() ? MF_CHECKED : 0),
                       IDM_HYPERLINKTOGGLE, KT_SYSMENU_HYPERLINKS);
            /* Armed windows are visibly armed: the check mark is the only way to
             * tell, before typing arrives, which of your windows will accept it. */
            /* Named like the ZModem entries above: the menu says WHERE the
             * setting lives, because a toggle with no home is the kind of thing
             * people flip once and never find again. The label carries the
             * panel; the Event Log carries the reason when a broadcast is
             * refused. */
            AppendMenu(toolmenu, MF_ENABLED |
                       (conf_get_bool(wgs->conf, CONF_kitty_accept_broadcast) ? MF_CHECKED : 0),
                       IDM_BROADCASTTOGGLE,
                       KT_SYSMENU_ACCEPT_BROADCAST);
            /* the script bridge's arm, beside it and named the same way */
            AppendMenu(toolmenu, MF_ENABLED |
                       (kitty_scriptbridge_armed(wgs) ? MF_CHECKED : 0),
                       IDM_SCRIPTBRIDGETOGGLE,
                       KT_SYSMENU_ACCEPT_SCRIPTBRIDGE);
            AppendMenu(m, MF_POPUP | MF_ENABLED, (UINT_PTR)toolmenu, KT_SYSMENU_TOOLS);

            /* KiTTY "Shortcuts for predefined commands": read the registry
             * Commands keys into the entry table (kitty_menuslots.c) and add a "&User Command"
             * submenu. Keyboard shortcuts (Ctrl+Shift+A..Z) dispatch via
             * WM_COMMAND IDM_USERCMD+n -> ManageSpecialCommand (handled in the
             * WM_COMMAND default case). Added to both the system menu and the
             * right-click context menu; context-menu clicks fire WM_COMMAND. */
            InitSpecialMenu(m, conf_get_str(wgs->conf, CONF_folder),
                            conf_get_str(wgs->conf, CONF_sessionname));

            AppendMenu(m, MF_SEPARATOR, 0, 0);
            AppendMenu(m, MF_ENABLED, IDM_QUIT, KT_MENU_EXIT);
#endif
            AppendMenu(m, MF_SEPARATOR, 0, 0);
            if (has_help())
                AppendMenu(m, MF_ENABLED, IDM_HELP, "&Help");
            str = dupprintf("&About %s", kitty_product_name());
            AppendMenu(m, MF_ENABLED, IDM_ABOUT, str);
            sfree(str);
#ifdef MOD_PERSO
            AppendMenu(m, MF_ENABLED, IDM_CHECKUPDATE, KT_SYSMENU_CHECK_UPDATES);
#ifdef KITTY_TEST_BUILD_LABEL
            if (kitty_test_repair_on()) {  /* hknet/KiTTY#88 test builds */
                AppendMenu(m, MF_SEPARATOR, 0, 0);
                AppendMenu(m, MF_ENABLED, IDM_TEST_REPAIR1, KT_TEST_MENU_REPAIR_REDRAW);
                AppendMenu(m, MF_ENABLED, IDM_TEST_REPAIR2, KT_TEST_MENU_REPAIR_FRAME);
                AppendMenu(m, MF_ENABLED, IDM_TEST_REPAIR3, KT_TEST_MENU_REPAIR_BUFFERS);
                AppendMenu(m, MF_ENABLED, IDM_TEST_REPAIR4, KT_TEST_MENU_REPAIR_DEVICE);
                AppendMenu(m, MF_ENABLED, IDM_TEST_REPAIR5, KT_TEST_MENU_REPAIR_HIDESHOW);
                AppendMenu(m, MF_ENABLED, IDM_TEST_REPAIR6, KT_TEST_MENU_REPAIR_MINRESTORE);
                AppendMenu(m, MF_ENABLED, IDM_TEST_REPAIR7, KT_TEST_MENU_REPAIR_CLOAK);
                AppendMenu(m, MF_ENABLED, IDM_TEST_REPAIR8, KT_TEST_MENU_REPAIR_FRAMEEXT);
                AppendMenu(m, MF_ENABLED, IDM_TEST_REPAIR9, KT_TEST_MENU_REPAIR_MOVE);
                AppendMenu(m, MF_ENABLED, IDM_TEST_REPAIR10, KT_TEST_MENU_REPAIR_RESIZE);
            }
#endif
#endif
        }
    }

#ifdef MOD_PERSO
    /* KiTTY: grey Close if this session may not be closed. Must run AFTER the
     * system menu above has been built, because GetSystemMenu(FALSE) hands back
     * the menu that setup populated. */
    kitty_apply_close_button(wgs, wgs->term_hwnd);
    /* KiTTY: the Serial submenu from the start, so a port that failed to
     * open can still be changed from it (the back end only adds it once
     * the port is open) */
    kitty_serial_menu_update_wgs(wgs);
#endif

    if (restricted_acl()) {
        lp_eventlog(&wgs->logpolicy, "Running with restricted process ACL");
    }

    winselgui_set_hwnd(wgs->term_hwnd);
#ifdef MOD_PERSO
    /* KiTTY: the session's Comment, if its panel asks for it, BEFORE the
     * connection is started - a note about the session is something its owner
     * should see at once, and printing it here means it is on screen even when
     * the connection never comes up. Here rather than inside start_backend,
     * which is also the Restart Session path: this runs once per window, so a
     * reconnect does not repeat the note. */
    kitty_print_session_comment(wgs->term, wgs->conf);
    /* KiTTY: other files that decode to this saved session's name - which
     * one was opened, in the Event Log and as a NOTE line (folder store). */
    kitty_report_session_twins(wgs->term, wgs->conf);
#endif
    NETDBG_TS("win: before start_backend");
    start_backend(wgs);
    NETDBG_TS("win: after start_backend");

#ifdef MOD_PERSO
    /* KiTTY: name whatever this Windows was too old to provide - once, in the
     * terminal and in the Event Log. HERE rather than inside start_backend,
     * which is also the reconnect path: the answer is a property of the
     * machine and does not change between one connection and the next. */
    kitty_report_missing_features(wgs->term);
#endif

    /*
     * Set up the initial input locale.
     */
    set_input_locale(wgs, GetKeyboardLayout(0));

    /*
     * Finally show the window!
     */
#ifdef MOD_PERSO
    /* KiTTY feature: maximize on start (no-global; reads this seat's conf).
     * Also a window that was closed maximised: "Save settings on exit" keeps
     * that as WindowState, "Remember window position and size" in its entry. Shown
     * maximised over the normal placement applied above, which un-maximising
     * returns to. WindowState counts only while "Save settings on exit" is on:
     * nothing else rewrites it, and no panel shows it. Skipped when embedded
     * (#554): the host window owns sizing. */
    if ((conf_get_int(wgs->conf, CONF_maximize) ||
         (conf_get_bool(wgs->conf, CONF_saveonexit) &&
          conf_get_int(wgs->conf, CONF_windowstate)) ||
         kitty_start_max) &&
        !KITTY_EMBEDDED())
        show = SW_SHOWMAXIMIZED;
#endif
    ShowWindow(wgs->term_hwnd, show);
    SetForegroundWindow(wgs->term_hwnd);

    term_set_focus(wgs->term, GetForegroundWindow() == wgs->term_hwnd);
#ifdef MOD_PERSO
    /* #554: a WS_CHILD doesn't take focus from SetForegroundWindow; focus it
     * directly so keystrokes go to the embedded terminal. */
    if (KITTY_EMBEDDED()) {
        SetFocus(wgs->term_hwnd);
        term_set_focus(wgs->term, true);
        /* The host (mRemoteNG) does not reliably resize a self-parented child,
         * so poll its client rect and keep filling it. Armed here (post-show)
         * rather than at creation, where SetTimer didn't take. */
        SetTimer(wgs->term_hwnd, TIMER_EMBEDFILL, 200, NULL);
    }
#endif
    UpdateWindow(wgs->term_hwnd);
#ifdef MOD_PERSO
    /* KiTTY: the application notification, if this process still owes it.
     * Here rather than at connect: the note has nothing to do with the
     * session, and a terminal whose connection fails must still show it.
     * Self-settling, so a process that opens a configuration box as well
     * shows the note once. */
    kitty_notes_show_pending(wgs->term_hwnd);
    /* KiTTY feature: fullscreen on start (no-global; reads this seat's conf).
     * Skipped when embedded (#554). */
    if (conf_get_int(wgs->conf, CONF_fullscreen) && !KITTY_EMBEDDED())
        PostMessage(wgs->term_hwnd, WM_COMMAND, IDM_FULLSCREEN, 0);
    /* KiTTY feature: send to tray on start - the session setting "Send to tray"
     * (CONF_sendtotray, armed in SetAutoSendToTray above) or "-send-to-tray" on
     * the command line. Deferred rather than done right here: hiding the window
     * the instant it appears would also hide the host-key prompt, the password
     * prompt and any connection error, so we poll and only drop to the tray once
     * the session is really up (see TIMER_SENDTOTRAY below). A session that
     * never connects therefore stays visible, which is what you want.
     * Skipped when embedded (#554): a child window in the tray is nonsense. */
    if (GetAutoSendToTray() && !KITTY_EMBEDDED())
        SetTimer(wgs->term_hwnd, TIMER_SENDTOTRAY,
                 init_delay > 0 ? init_delay : 2000, NULL);
#endif

    gui_terminal_ready(wgs->term_hwnd, &wgs->seat, wgs->backend);

    while (1) {
        int n;
        DWORD timeout;

        if (toplevel_callback_pending() ||
            PeekMessage(&msg, NULL, 0, 0, PM_NOREMOVE)) {
            /*
             * If we have anything we'd like to do immediately, set
             * the timeout for MsgWaitForMultipleObjects to zero so
             * that we'll only do a quick check of our handles and
             * then get on with whatever that was.
             *
             * One such option is a pending toplevel callback. The
             * other is a non-empty Windows message queue, which you'd
             * think we could leave to MsgWaitForMultipleObjects to
             * check for us along with all the handles, but in fact we
             * can't because once PeekMessage in one iteration of this
             * loop has removed a message from the queue, the whole
             * queue is considered uninteresting by the next
             * invocation of MWFMO. So we check ourselves whether the
             * message queue is non-empty, and if so, set this timeout
             * to zero to ensure MWFMO doesn't block.
             */
            timeout = 0;
        } else {
            timeout = INFINITE;
            /* The messages seem unreliable; especially if we're being tricky */
            term_set_focus(wgs->term, GetForegroundWindow() == wgs->term_hwnd);
        }

        HandleWaitList *hwl = get_handle_wait_list();

        n = MsgWaitForMultipleObjects(hwl->nhandles, hwl->handles, false,
                                      timeout, QS_ALLINPUT);

        if ((unsigned)(n - WAIT_OBJECT_0) < (unsigned)hwl->nhandles)
            handle_wait_activate(hwl, n - WAIT_OBJECT_0);
        handle_wait_list_free(hwl);

        while (sw_PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT)
                goto finished;         /* two-level break */
#ifdef MOD_PERSO
            /* the window menu's Copy All token: the next command only */
            if (!((msg.message == WM_COMMAND || msg.message == WM_SYSCOMMAND) &&
                  (msg.wParam & ~0xF) == IDM_COPYALL))
                kitty_copyall_menu_token = false;
#endif

            HWND logbox = event_log_window();
            if (!(IsWindow(logbox) && IsDialogMessage(logbox, &msg)) &&
                !ShinyAuxDialogMessage(&msg) /* KiTTY modeless About + /help */)
                sw_DispatchMessage(&msg);

            /*
             * WM_NETEVENT messages seem to jump ahead of others in
             * the message queue. I'm not sure why; the docs for
             * PeekMessage mention that messages are prioritised in
             * some way, but I'm unclear on which priorities go where.
             *
             * Anyway, in practice I observe that WM_NETEVENT seems to
             * jump to the head of the queue, which means that if we
             * were to only process one message every time round this
             * loop, we'd get nothing but NETEVENTs if the server
             * flooded us with data, and stop responding to any other
             * kind of window message. So instead, we keep on round
             * this loop until we've consumed at least one message
             * that _isn't_ a NETEVENT, or run out of messages
             * completely (whichever comes first). And we don't go to
             * run_toplevel_callbacks (which is where the netevents
             * are actually processed, causing fresh NETEVENT messages
             * to appear) until we've done this.
             */
            if (msg.message != WM_NETEVENT)
                break;
        }

        run_toplevel_callbacks();
#ifdef MOD_ZMODEM
        /* KiTTY ZModem: pump the helper's stdout to the backend each loop. */
        if (kitty_zmodem_active())
            kitty_zmodem_process();
#endif
#ifdef MOD_PERSO
        /* KiTTY: an automatic close was held back while the user read the Event
         * Log (see kitty_coe_pending_exit). They have now closed it, so do what
         * "close window on exit" asked for in the first place. */
        if (kitty_coe_pending_exit >= 0 && !kitty_eventlog_is_open()) {
            int code = kitty_coe_pending_exit;
            kitty_coe_pending_exit = -1;
            /* PostQuitMessage gives no WM_DESTROY, so save the position here,
             * exactly as the immediate close paths do. */
            kitty_on_window_closing(wgs, wgs->term_hwnd);
            PostQuitMessage(code);
        }
        /* a close called for inside a menu or move/size loop (see
         * kitty_post_quit): that loop is over when we are back here */
        if (kitty_quit_after_modal >= 0 &&
            !kitty_in_menu_loop && !kitty_in_move_loop &&
            !kitty_other_move_hwnd) {
            int code = kitty_quit_after_modal;
            kitty_quit_after_modal = -1;
            PostQuitMessage(code);
        }
#endif
    }

  finished:
#if defined(MOD_PERSO) && defined(MOD_RECONNECT)
    /*
     * KiTTY [ConfigBox] noexit=yes: when a TERMINAL window closes, spawn a
     * fresh instance (which starts at the config box) so the user lands back
     * in the session picker instead of at an empty desktop.
     *
     * The gate is "a terminal window existed", not "the backend connected".
     * It used to be the latter, which meant the one case where coming back is
     * most useful - a connection that never came up, a mistyped host - was
     * exactly the case that dropped the user out of KiTTY altogether and made
     * them start it again by hand.
     *
     * That does not reopen the loop the old gate was there to close. A
     * dismissed configuration box never reaches this point at all: all three
     * do_config() callers in windows/putty.c call cleanup_exit() the moment it
     * returns false, so the message loop below is only ever entered once a
     * terminal window exists. The flag says so explicitly rather than leaving
     * it to be re-derived from the control flow.
     *
     * Still skipped while Windows is shutting down or logging off: respawning
     * then fights the shutdown.
     */
    if (GetConfigBoxNoExitFlag() && kitty_terminal_window_created &&
        !GetSystemMetrics(SM_SHUTTINGDOWN))
        kitty_respawn_config_box();
#endif
#ifdef MOD_PERSO
    /* KiTTY: a password file of a helper started just now goes once it has
     * read it - at most 10 s more here, the next start's sweep after that */
    kitty_xfer_wait_deletes(10000);
#endif
    cleanup_exit(msg.wParam);          /* this doesn't return... */
    return msg.wParam;                 /* ... but optimiser doesn't know */
}

static void wgs_cleanup(WinGuiSeat *wgs)
{
#ifdef MOD_PERSO
    /* KiTTY: the window is closing, so its passwords are cleared. The Conf
     * itself outlives this (upstream never frees wgs->conf - the process is
     * about to end), which is exactly why the strings are cleared here rather
     * than left for conf_free, which does not clear what it frees. */
    kitty_pw_wipe(wgs->conf);
    /* KiTTY: log retention's end-of-session pass (cyd01/KiTTY#439). Nothing
     * else ever closes the session log - upstream leaves it to the process
     * exit - so this is the one place where the log is known to be finished.
     * The context itself is not freed: the terminal and backend still hold
     * pointers to it, and logevent() on it stays safe. */
    if (wgs->logctx)
        logfile_session_end(wgs->logctx);
#endif
    deinit_fonts(wgs);
    sfree(wgs->logpal);
    if (wgs->pal)
        DeleteObject(wgs->pal);
    if (wgs->painter)
        kitty_painter_free(wgs->painter);
    wgs_unlink(wgs);
    sfree(wgs);
}

#ifdef MOD_LAUNCHER
/* KiTTY: is `tok` present on `cl` as a whole whitespace-separated word? Used by
 * the launcher dispatch in WinMain, which runs before the real command-line
 * parser and so has to recognise its own options by hand. Whole-word matching
 * keeps "-launcher" from being found inside a path or a session name. */
static bool kitty_cmdline_has_token(const char *cl, const char *tok)
{
    size_t n = strlen(tok);
    while (*cl) {
        const char *start;
        while (*cl == ' ' || *cl == '\t')
            cl++;
        if (!*cl)
            break;
        start = cl;
        while (*cl && *cl != ' ' && *cl != '\t')
            cl++;
        if ((size_t)(cl - start) == n && !strncmp(start, tok, n))
            return true;
    }
    return false;
}
#endif

char *handle_restrict_acl_cmdline_prefix(char *p)
{
    /*
     * Process the &R prefix on a command line, which is equivalent to
     * -restrict-acl but lexically easier to prepend when another
     * instance of ourself automatically constructs a command line.
     *
     * If successful, restricts the process ACL and advances the input
     * pointer past the prefix. Returns the updated pointer (whether
     * it moved or not).
     */
    while (*p && isspace((unsigned char)*p))
        p++;
    if (*p == '&' && p[1] == 'R' &&
        (!p[2] || p[2] == '@' || p[2] == '&')) {
        /* &R restrict-acl prefix */
        restrict_process_acl();
        p += 2;
    }
    return p;
}

bool handle_special_sessionname_cmdline(char *p, Conf *conf)
{
    /*
     * Process the special form of command line with an initial @
     * followed by the name of a saved session with _no quoting or
     * escaping_. This is a very convenient means of automated
     * saved-session launching, via IDM_SAVEDSESS or Windows 7 jump
     * lists.
     *
     * If successful, the whole command line has been interpreted in
     * this way, so there's nothing left to parse into other arguments.
     */
    if (*p != '@')
        return false;

    ptrlen sessionname = ptrlen_from_asciz(p + 1);
    while (sessionname.len > 0 &&
           isspace(((unsigned char *)sessionname.ptr)[sessionname.len-1]))
        sessionname.len--;

    char *dup = mkstr(sessionname);
#ifdef MOD_PERSO
    /* KiTTY (hknet/KiTTY#55): a folder path, or a bare name that exists in
     * one folder only. One in several folders is the -load error, not a
     * guess and not a fall-through to the ordinary argument parse (which
     * would take the name for a host). */
    {
        char *resolved = NULL, *err = NULL;
        if (kitty_session_resolve(dup, &resolved, &err, 1) == KSP_AMBIGUOUS)
            cmdline_error("%s", err);
        sfree(err);
        if (resolved) {
            sfree(dup);
            dup = resolved;
        }
    }
#endif
    bool loaded = do_defaults(dup, conf);
    sfree(dup);

    return loaded;
}

bool handle_special_filemapping_cmdline(char *p, Conf *conf)
{
    /*
     * Process the special form of command line with an initial &
     * followed by the hex value of a HANDLE for a file mapping object
     * and the size of the data contained in it, which we must
     * interpret as a serialised Conf.
     *
     * If successful, the whole command line has been interpreted in
     * this way, so there's nothing left to parse into other arguments.
     */

    if (*p != '&')
        return false;

    HANDLE filemap;
    unsigned cpsize;
    if (sscanf(p + 1, "%p:%u", &filemap, &cpsize) != 2)
        return false;

    void *cp = MapViewOfFile(filemap, FILE_MAP_READ, 0, 0, cpsize);
    if (!cp)
        return false;

    BinarySource src[1];
    BinarySource_BARE_INIT(src, cp, cpsize);
    if (!conf_deserialise(conf, src))
        modalfatalbox("Serialised configuration data was invalid");
    /* KiTTY: the password fields arrived wrapped for the LOGON - the window
     * that started this one cannot wrap for a process it does not run in.
     * Re-wrap them for this process before anything reads them. Unguarded:
     * kitty_pwmem.c is in `utils`, which every binary links. */
    kitty_pw_seal_all(conf);
    UnmapViewOfFile(cp);
    CloseHandle(filemap);
    return true;
}

static void setup_clipboards(Terminal *term, Conf *conf)
{
    assert(term->mouse_select_clipboards[0] == CLIP_LOCAL);

    term->n_mouse_select_clipboards = 1;

    if (conf_get_bool(conf, CONF_mouseautocopy)) {
        term->mouse_select_clipboards[
            term->n_mouse_select_clipboards++] = CLIP_SYSTEM;
    }

    switch (conf_get_int(conf, CONF_mousepaste)) {
      case CLIPUI_IMPLICIT:
        term->mouse_paste_clipboard = CLIP_LOCAL;
        break;
      case CLIPUI_EXPLICIT:
        term->mouse_paste_clipboard = CLIP_SYSTEM;
        break;
      default:
        term->mouse_paste_clipboard = CLIP_NULL;
        break;
    }
}

/*
 * Clean up and exit.
 */
void cleanup_exit(int code)
{
    /* KiTTY: event 201 for a session still open as the program ends: the
     * window closed by the user */
    kitty_wev_session_close("user", "", -1);
    /*
     * Clean up.
     */
    while (wgslisthead.next != &wgslisthead) {
        WinGuiSeat *wgs = container_of(
            wgslisthead.next, WinGuiSeat, wgslistnode);
        wgs_cleanup(wgs);
    }
    sk_cleanup();

#ifdef MOD_PERSO
    winfb_log_close();                 /* KiTTY font fallback */
#endif
    random_save_seed();
    shutdown_help();

    /* Clean up COM. */
    CoUninitialize();

    exit(code);
}

#ifdef MOD_PERSO
/*
 * KiTTY: the folders of the Saved Sessions menu, as a tree. A folder name
 * carries its parents, separated by a backslash ("prod\web"), and the
 * launcher's tray menu has always shown that as a submenu inside a submenu;
 * this menu showed one flat entry literally called "prod\web" beside "prod".
 * Same shape in both now: a folder is created with its parents first, so a
 * parent's index is always lower than its children's.
 */
#define KITTY_MENU_FOLDERS_MAX 64
struct kitty_menu_folders {
    HMENU menu[KITTY_MENU_FOLDERS_MAX];
    char *path[KITTY_MENU_FOLDERS_MAX];
    int parent[KITTY_MENU_FOLDERS_MAX];    /* -1 = directly in the menu */
    int nsub[KITTY_MENU_FOLDERS_MAX];      /* subfolders already put in front */
    int n;
};

/* The slot of folder `path`, made on demand; -1 when the table is full. */
static int kitty_menu_folder_slot(struct kitty_menu_folders *f, const char *path)
{
    const char *sep;
    int j, parent = -1;

    /* one folder whatever the case of its spelling: the spelling that
     * sorts first by byte is shown */
    for (j = 0; j < f->n; j++)
        if (!stricmp(f->path[j], path)) {
            if (strcmp(path, f->path[j]) < 0) {
                sfree(f->path[j]);
                f->path[j] = dupstr(path);
            }
            return j;
        }
    sep = strrchr(path, '\\');
    if (sep && sep != path) {
        char *up = dupprintf("%.*s", (int)(sep - path), path);
        parent = kitty_menu_folder_slot(f, up);
        sfree(up);
        if (parent < 0)
            return -1;
    }
    if (f->n >= KITTY_MENU_FOLDERS_MAX)
        return -1;
    j = f->n++;
    f->path[j] = dupstr(path);
    f->menu[j] = CreateMenu();
    f->parent[j] = parent;
    f->nsub[j] = 0;
    return j;
}
#endif

/*
 * Refresh the saved-session submenu from `sesslist'.
 */
static void update_savedsess_menu(WinGuiSeat *wgs)
{
    int i;
    int limit = ((sesslist.nsessions <= MENU_SAVED_MAX+1) ? sesslist.nsessions
                                                          : MENU_SAVED_MAX+1);
    /* DeleteMenu, not RemoveMenu: it destroys a submenu along with its item, so
     * the folder popups built below do not leak on every rebuild. */
    while (DeleteMenu(wgs->savedsess_menu, 0, MF_BYPOSITION))
        continue;
#ifdef MOD_PERSO
    /*
     * KiTTY: one submenu per folder, unfiled sessions after them.
     *
     * A folder is an attribute of a session, so this is a view, exactly as the
     * config box's folder rows are - the store is not touched. It is NOT gated
     * on [ConfigBox] foldernavigation: that setting chooses how the config box
     * DIALOG presents the list, while the launcher's tray menu has grouped by
     * folder since long before it existed. Gating here would have produced a
     * fourth answer to "what sessions do I have" rather than removing one.
     *
     * The command id still derives from the session's index in sesslist, so
     * where an item sits in the menu does not affect what it opens.
     */
    {
        struct kitty_menu_folders f;
        int nfolders = 0, j;
        int *unfiled = (limit > 1) ? snewn(limit, int) : NULL;
        int nunfiled = 0, k, nrows = 0;
        /* Walked folder first, then by the name an item shows: folders are
         * made (and placed) in their own order, and each menu lists its
         * sessions by name - a session stored by its bare name with a Folder
         * value sorts among the ones stored as "folder\name" paths. */
        char **flds = (limit > 1) ? snewn(limit, char *) : NULL;
        struct ksp_shown_row *rows =
            (limit > 1) ? snewn(limit, struct ksp_shown_row) : NULL;

        f.n = 0;
        /* skip sesslist.sessions[0] == Default Settings */
        for (i = 1; i < limit; i++) {
            char *fld = kitty_read_session_folder_cached(sesslist.sessions[i]);
            /* the launcher's own tidying: '/' reads as '\', no blanks around it */
            if (fld)
                CleanFolderName(fld);
            flds[nrows] = fld;
            rows[nrows].id = sesslist.sessions[i];
            rows[nrows].folder = fld;
            rows[nrows].idx = i;
            nrows++;
        }
        ksp_sort_shown_by_folder(rows, nrows);
        /* each folder's sessions in the order stored for it */
        {
            struct ksp_order_store ost;
            ksp_order_store_current(&ost);
            ksp_order_shown_rows(&ost, rows, nrows, NULL);
            ksp_order_store_free(&ost);
        }
        for (k = 0; k < nrows; k++) {
            const char *fld = rows[k].folder;
            bool filed;
            int slot = -1;
            i = rows[k].idx;
            filed = (fld && *fld && strcmp(fld, "Default") != 0);
            if (filed)
                slot = kitty_menu_folder_slot(&f, fld);
            if (slot >= 0) {
                /* inside its folder's menu the item shows its own name */
                AppendMenu(f.menu[slot], MF_ENABLED,
                           IDM_SAVED_MIN + (i-1)*MENU_SAVED_STEP,
                           ksp_leaf(sesslist.sessions[i]));
            } else if (unfiled) {
                /* Unfiled, or more folders than this menu will hold: either way
                 * the session stays VISIBLE at the top level rather than being
                 * dropped into a folder that was never created. */
                unfiled[nunfiled++] = i;
            }
        }
        for (k = 0; k < nrows; k++)
            sfree(flds[k]);
        sfree(flds);
        sfree(rows);

        /* Hang every folder where it belongs: a top-level one on the menu, a
         * nested one in FRONT of its parent's sessions, under its last name
         * component - subfolders first, then sessions, as the launcher has it.
         * Parents come before their children in the table, so a parent's menu
         * exists (and is itself placed) by the time a child is inserted. */
        /* each level of folders in the order stored for it */
        {
            struct ksp_order_store ost;
            int p, k2, nk;
            int *kids = snewn(f.n > 0 ? f.n : 1, int);
            int *perm = snewn(f.n > 0 ? f.n : 1, int);
            char **nm = snewn(f.n > 0 ? f.n : 1, char *);
            ksp_order_store_current(&ost);
            for (p = -1; p < f.n; p++) {
                nk = 0;
                for (j = 0; j < f.n; j++)
                    if (f.parent[j] == p)
                        kids[nk++] = j;
                if (!nk)
                    continue;
                for (k2 = 0; k2 < nk; k2++) {
                    const char *sep = strrchr(f.path[kids[k2]], '\\');
                    nm[k2] = (char *)((p >= 0 && sep) ? sep + 1 : f.path[kids[k2]]);
                }
                ksp_order_sort_level(&ost, p < 0 ? NULL : f.path[p],
                                     KSP_ORDER_FOLDER, nm, nk, perm, NULL);
                for (k2 = 0; k2 < nk; k2++) {
                    const char *label = nm[perm[k2]];
                    j = kids[perm[k2]];
                    if (p < 0) {
                        AppendMenu(wgs->savedsess_menu, MF_POPUP | MF_ENABLED,
                                   (UINT_PTR)f.menu[j], label);
                        nfolders++;
                    } else {
                        InsertMenu(f.menu[p], f.nsub[p]++,
                                   MF_BYPOSITION | MF_POPUP | MF_ENABLED,
                                   (UINT_PTR)f.menu[j], label);
                    }
                }
            }
            ksp_order_store_free(&ost);
            sfree(nm);
            sfree(perm);
            sfree(kids);
        }
        for (j = 0; j < f.n; j++)
            sfree(f.path[j]);
        if (nfolders && nunfiled)
            AppendMenu(wgs->savedsess_menu, MF_SEPARATOR, 0, 0);
        for (j = 0; j < nunfiled; j++)
            AppendMenu(wgs->savedsess_menu, MF_ENABLED,
                       IDM_SAVED_MIN + (unfiled[j]-1)*MENU_SAVED_STEP,
                       sesslist.sessions[unfiled[j]]);
        sfree(unfiled);

        if (sesslist.nsessions <= 1)
            AppendMenu(wgs->savedsess_menu, MF_GRAYED, IDM_SAVED_MIN,
                       KT_SYSMENU_NO_SESSIONS);
        return;
    }
#undef KITTY_MENU_FOLDERS_MAX
#endif
    /* skip sesslist.sessions[0] == Default Settings */
    for (i = 1; i < limit; i++)
        AppendMenu(wgs->savedsess_menu, MF_ENABLED,
                   IDM_SAVED_MIN + (i-1)*MENU_SAVED_STEP,
                   sesslist.sessions[i]);
    if (sesslist.nsessions <= 1)
        AppendMenu(wgs->savedsess_menu, MF_GRAYED, IDM_SAVED_MIN,
                   "(No sessions)");
}

#ifdef MOD_PERSO
/* KiTTY: the Serial submenu (kitty/kitty_serialmenu.c) goes in front of the
 * separator under Special Command, or - with no specials - in front of the
 * Event Log with a separator of its own. */
static void kitty_serial_menu_update_wgs(WinGuiSeat *wgs)
{
    HMENU menus[lenof(wgs->popup_menus)];
    for (size_t j = 0; j < lenof(wgs->popup_menus); j++)
        menus[j] = wgs->popup_menus[j].menu;
    kitty_serial_menu_update(menus, (int)lenof(menus), wgs->conf,
                             wgs->specials_menu ? IDM_SPECIALSEP : IDM_SHOWLOG,
                             !wgs->specials_menu);
}
#endif

/*
 * Update the Special Commands submenu.
 */
static void win_seat_update_specials_menu(Seat *seat)
{
    WinGuiSeat *wgs = container_of(seat, WinGuiSeat, seat);
    HMENU new_menu;
    int i, j;

    if (wgs->backend)
        wgs->specials = backend_get_specials(wgs->backend);
    else
        wgs->specials = NULL;

    if (wgs->specials) {
        /* We can't use Windows to provide a stack for submenus, so
         * here's a lame "stack" that will do for now. */
        HMENU saved_menu = NULL;
        int nesting = 1;
        new_menu = CreatePopupMenu();
        for (i = 0; nesting > 0; i++) {
            assert(IDM_SPECIAL_MIN + 0x10 * i < IDM_SPECIAL_MAX);
            switch (wgs->specials[i].code) {
              case SS_SEP:
                AppendMenu(new_menu, MF_SEPARATOR, 0, 0);
                break;
              case SS_SUBMENU:
                assert(nesting < 2);
                nesting++;
                saved_menu = new_menu; /* XXX lame stacking */
                new_menu = CreatePopupMenu();
                AppendMenu(saved_menu, MF_POPUP | MF_ENABLED,
                           (UINT_PTR) new_menu, wgs->specials[i].name);
                break;
              case SS_EXITMENU:
                nesting--;
                if (nesting) {
                    new_menu = saved_menu; /* XXX lame stacking */
                    saved_menu = NULL;
                }
                break;
              default:
                AppendMenu(new_menu, MF_ENABLED, IDM_SPECIAL_MIN + 0x10 * i,
                           wgs->specials[i].name);
                break;
            }
        }
        /* Squirrel the highest special. */
        wgs->n_specials = i - 1;
    } else {
        new_menu = NULL;
        wgs->n_specials = 0;
    }

    for (j = 0; j < lenof(wgs->popup_menus); j++) {
        if (wgs->specials_menu) {
            /* XXX does this free up all submenus? */
            DeleteMenu(wgs->popup_menus[j].menu, (UINT_PTR)wgs->specials_menu,
                       MF_BYCOMMAND);
            DeleteMenu(wgs->popup_menus[j].menu, IDM_SPECIALSEP, MF_BYCOMMAND);
        }
        if (new_menu) {
            InsertMenu(wgs->popup_menus[j].menu, IDM_SHOWLOG,
                       MF_BYCOMMAND | MF_POPUP | MF_ENABLED,
                       (UINT_PTR) new_menu, "S&pecial Command");
            InsertMenu(wgs->popup_menus[j].menu, IDM_SHOWLOG,
                       MF_BYCOMMAND | MF_SEPARATOR, IDM_SPECIALSEP, 0);
        }
    }
    wgs->specials_menu = new_menu;
#ifdef MOD_PERSO
    /* KiTTY: the Serial submenu beside it (hknet/KiTTY#86) */
    kitty_serial_menu_update_wgs(wgs);
#endif
}

static void update_mouse_pointer(WinGuiSeat *wgs)
{
    LPTSTR curstype = NULL;
    bool force_visible = false;
    static bool forced_visible = false;
    switch (wgs->busy_status) {
      case BUSY_NOT:
        if (wgs->pointer_indicates_raw_mouse)
            curstype = IDC_ARROW;
        else
            curstype = IDC_IBEAM;
        break;
      case BUSY_WAITING:
        curstype = IDC_APPSTARTING; /* this may be an abuse */
        force_visible = true;
        break;
      case BUSY_CPU:
        curstype = IDC_WAIT;
        force_visible = true;
        break;
      default:
        unreachable("Bad busy_status");
    }
    {
        HCURSOR cursor = LoadCursor(NULL, curstype);
        SetClassLongPtr(wgs->term_hwnd, GCLP_HCURSOR, (LONG_PTR)cursor);
        SetCursor(cursor); /* force redraw of cursor at current posn */
    }
    if (force_visible != forced_visible) {
        /* We want some cursor shapes to be visible always.
         * Along with show_mouseptr(), this manages the ShowCursor()
         * counter such that if we switch back to a non-force_visible
         * cursor, the previous visibility state is restored. */
        ShowCursor(force_visible);
        forced_visible = force_visible;
    }
}

static void win_seat_set_busy_status(Seat *seat, BusyStatus status)
{
    WinGuiSeat *wgs = container_of(seat, WinGuiSeat, seat);
    wgs->busy_status = status;
    update_mouse_pointer(wgs);
}

static void wintw_set_raw_mouse_mode(TermWin *tw, bool activate)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    wgs->send_raw_mouse = activate;
}

static void wintw_set_raw_mouse_mode_pointer(TermWin *tw, bool activate)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    wgs->pointer_indicates_raw_mouse = activate;
    update_mouse_pointer(wgs);
}


/* Some network devices (switches/routers) emit a channel-referencing packet
 * (e.g. SSH2_MSG_CHANNEL_REQUEST) for a channel they just tore down, right after
 * sending a clean "exit status 0" on logout. PuTTY makes any message for a
 * nonexistent channel a FATAL protocol error, so without special handling an
 * ordinary logout would either spuriously auto-reconnect or pop a scary fatal
 * box. Recognise that post-logout artifact so connection_fatal can close
 * cleanly. (Observed on a Cisco switch: exit status 0, immediately followed by
 * SSH2_MSG_CHANNEL_REQUEST for a nonexistent channel.)
 *
 * NOTE: this is belt-and-braces with ssh_post_exit_teardown_error() in
 * ssh/ssh.c, which suppresses the fatal at the protocol layer -- but (since
 * v2 of the upstream patch) only when the exit code is known AND the
 * connection has nothing else live (no forwarding/X11/agent channels, no
 * sharing downstreams). This helper additionally catches the same device
 * artifact if it arrives without an exit status, or while another channel
 * is still open. Kept for now; revisit if upstream PuTTY accepts the ssh.c
 * change. */
static bool kitty_is_benign_channel_close_msg(const char *msg)
{
    return msg && strstr(msg, "nonexistent channel") != NULL;
}

/*
 * KiTTY: the wait step of the mid-session "Change Settings" box
 * (dialog.c do_reconfig -> ShinyDialogBoxPumped). It serves what the main
 * loop serves - the handle waits (network, helpers, the frame signal) and
 * the queued callbacks - and returns once a window message may be waiting,
 * so the session keeps running while the box is open. Not under MOD_PERSO:
 * dialog.c is in the shared guiterminal library and calls it from every GUI
 * target.
 */
void kitty_reconf_wait(void)
{
    DWORD n, timeout;
    HandleWaitList *hwl;

    /* a message already queued, or a callback pending: do not block */
    timeout = (toplevel_callback_pending() ||
               HIWORD(GetQueueStatus(QS_ALLINPUT))) ? 0 : INFINITE;
    hwl = get_handle_wait_list();
    n = MsgWaitForMultipleObjects(hwl->nhandles, hwl->handles, false,
                                  timeout, QS_ALLINPUT);
    if ((unsigned)(n - WAIT_OBJECT_0) < (unsigned)hwl->nhandles)
        handle_wait_activate(hwl, n - WAIT_OBJECT_0);
    handle_wait_list_free(hwl);
    run_toplevel_callbacks();
#ifdef MOD_ZMODEM
    if (kitty_zmodem_active())
        kitty_zmodem_process();
#endif
}

#ifdef MOD_PERSO
/* KiTTY: the open mid-session "Change Settings" box of this thread, or NULL
 * (its class: dialog.c do_reconfig) */
static BOOL CALLBACK kitty_reconf_box_enum(HWND h, LPARAM lp)
{
    char cls[32];
    if (GetClassNameA(h, cls, sizeof(cls)) && !strcmp(cls, "PuTTYConfigBox") &&
        IsWindowVisible(h)) {
        *(HWND *)lp = h;
        return FALSE;
    }
    return TRUE;
}
static HWND kitty_reconf_box(void)
{
    HWND h = NULL;
    EnumThreadWindows(GetCurrentThreadId(), kitty_reconf_box_enum, (LPARAM)&h);
    return h;
}
/* the window was asked to close while that box was open: it closes once the
 * box is gone (IDM_RECONF) */
static bool kitty_close_after_reconf = false;
#endif

/* KiTTY hyperlink underline: repaint only the rows whose link membership
 * changed in the last kitty_url_rescan(), instead of InvalidateRect(whole
 * window) which forced a full repaint on every screen update and flickered on
 * live output.  Rows being drawn anyway just repaint once more (same content,
 * no visible flicker); untouched rows are left alone.
 * The rows are marked for the terminal's next paced frame, not invalidated
 * for a WM_PAINT: that was a second frame right after each one, and with
 * Direct2D its Present waited for the next refresh - a screen of links
 * scrolled at half the display's rate. */
#ifdef MOD_PERSO   /* KiTTY-only; both call sites are MOD_PERSO-guarded too, so
                    * this is inert (and uncompiled) in the stock GUI variants. */
static void kitty_url_invalidate_dirty_rows(WinGuiSeat *wgs)
{
    int r, with_links;
    if (!wgs->term || !wgs->term_hwnd)
        return;
    /* Underline = Always (1): every link change shows; On hover (2): only
     * the rows the pointer's link changed */
    with_links = conf_get_int(wgs->conf, CONF_url_underline) == 1;
    for (r = 0; r < wgs->term->rows; r++) {
        if (!kitty_url_row_dirty(r, with_links))
            continue;
        term_paint(wgs->term, 0, r, wgs->term->cols - 1, r, false);
    }
    kitty_url_dirty_clear();
}
#endif

/*
 * Print a message box and close the connection.
 */
static void win_seat_connection_fatal(Seat *seat, const char *msg)
{
    WinGuiSeat *wgs = container_of(seat, WinGuiSeat, seat);
#ifdef MOD_PERSO
    /* KiTTY: event 201 (kitty_winevent.h); a benign post-logout channel
     * message ends a session that closed normally */
    kitty_wev_session_close(kitty_is_benign_channel_close_msg(msg) ? "closed" :
                            kitty_wev_close_result(msg), msg, -1);
    /* KiTTY: a benign post-logout channel artifact (see helper) is not a real
     * disconnect -- the remote already sent a clean exit status. Treat it as a
     * normal session end: no auto-reconnect, no fatal box, honour close-on-exit
     * (the exit was clean, so AUTO closes the window). */
    if (kitty_is_benign_channel_close_msg(msg)) {
        int coe = conf_get_int(wgs->conf, CONF_close_on_exit);
        show_mouseptr(wgs, true);
        wgs->session_closed = true;
#ifdef MOD_PERSO
        kitty_winprop_closed(wgs->term_hwnd, true);   /* the launcher's "(disconnected)" */
#endif
        if (coe == FORCE_ON || coe == AUTO) {
            /* KiTTY: defer while the user is reading the Event Log, exactly as
             * exit_callback and the fatal-error close below do. This path was
             * missed when that was introduced, and it is the one a Cisco takes:
             * its late channel message arrives AFTER the session ended, so the
             * program quit from under an open Event Log - at whatever moment
             * the message loop next ran, which looks like "the window vanished
             * when I clicked something". */
            if (kitty_eventlog_is_open()) {
                kitty_coe_pending_exit = 0;
                logevent(wgs->logctx, KT_TWIN_LOG_ENDED_LOG_OPEN);
                return;
            }
            kitty_on_window_closing(wgs, wgs->term_hwnd);
            kitty_post_quit(wgs->term_hwnd, 0);   /* may run inside a menu loop */
        } else {
            queue_toplevel_callback(close_session, wgs);
        }
        return;
    }
#endif
#ifdef MOD_RECONNECT
    /* KiTTY auto-reconnect: on an abnormal drop of a session that had FULLY
     * authenticated at least once, arm the reconnect timer instead of
     * message-boxing -- but never on an authentication failure (would burn the
     * server's auth-try budget and risk an IP ban), never after the normal exit
     * path has already marked the session closed, and never on a session that
     * never authenticated (gated per-session, not on the stale process-global
     * is_backend_first_connected).
     *
     * The per-session FailureReconnect option is part of the CONDITION, not
     * just of the timer below: inherited from classic KiTTY, this branch was
     * entered on the global flag alone (which defaults to ON), so a session
     * with reconnect-on-failure switched OFF still had its fatal error
     * swallowed here - no retry AND no error shown, the window just went
     * quiet. A session that is not going to retry now falls through to the
     * normal inline-error path, like the other three call sites of this flag
     * pair (start_backend, the wakeup handler, the keypress handler). */
    /* hknet/KiTTY#66: whether, when and how is the condition table's
     * (kitty/kitty_reconnect.c): a session that was in and dropped gets its
     * reconnect; a failed reconnect attempt is classified by how far it got -
     * a refused login stops, a locked agent key waits for its unlock. It
     * replaces the "message contains authentication" test of 0.84.1.37, which
     * missed a login the server closed while the agent held the signature. */
    bool rc_wait = false;
    if (GetAutoreconnectFlag() && conf_get_int(wgs->conf, CONF_failure_reconnect) &&
        !wgs->session_closed && !kitty_session_is_local(wgs->conf) &&
        wgs->ever_authenticated && kitty_reconnect_failure(wgs, msg, &rc_wait)) {
        SetConnBreakIcon(wgs->term_hwnd);
        SetSSHConnected(0);
        wgs->session_closed = true;
#ifdef MOD_PERSO
        kitty_winprop_closed(wgs->term_hwnd, true);   /* the launcher's "(disconnected)" */
#endif
        /* KiTTY (hknet/KiTTY#22): the link was lost, so the titlebar gets the
         * warning marker here too. Without this the marker was unreachable
         * whenever auto-reconnect is enabled - i.e. in exactly the case that
         * leaves a screenful of dead windows - because this branch returns
         * before the one below that sets the flag. start_backend() clears it
         * again once the session is back. */
        wgs->error_close = true;
        queue_toplevel_callback(close_session, wgs);
        lp_eventlog(&wgs->logpolicy, KT_TWIN_LOG_LOST_RECONNECT);
        SetTimer(wgs->term_hwnd,
                 rc_wait ? TIMER_RECONNECT_WAIT : TIMER_RECONNECT,
                 wgs->kr_delay_ms, NULL);
        return;
    }
#endif
#ifdef MOD_PERSO
    /*
     * KiTTY, workplace proxy mode: this connection went through the
     * mode's proxy and never came up. Overwhelmingly that means the user has
     * left the place where that proxy exists - so say so, and offer to switch
     * the mode off, at the one moment the offer is useful.
     *
     * A NOTICE, not a dialog: the whole point of the inline error below is that
     * a fatal error does not block the terminal (#548), and a modal question
     * here would take that back. Clicking the notice switches the mode off.
     *
     * Gated on never having authenticated, so this is about a connection that
     * failed to establish, not about a working session that later dropped.
     */
    {
        char wp[256];
        if (!wgs->ever_authenticated && wgs->workplace_proxied &&
            kitty_workplace_query(wp, sizeof(wp))) {
            char *note = dupprintf(
                KT_TWIN_WORKPLACE_NOTICE_TEXT, wp);
            kitty_notice_show(KT_TWIN_WORKPLACE_NOTICE_TITLE, note,
                              RGB(0, 100, 0), GetNoticeSeconds(), wgs->term_hwnd,
                              WM_KITTY_WORKPLACE_DISARM);
            sfree(note);
        }
    }
    /* KiTTY: instead of a modal "Fatal Error" box that blocks the terminal,
     * print the error INLINE (red label, default-coloured detail) and let the
     * session go inactive, so the user can read it and choose Restart / next
     * steps without an OK-click (cf. upstream #548). Auto-reconnect has already
     * been ruled out above for this disconnect. The modal box is kept only when
     * "close window on exit" is forced ON (the window is about to vanish, so
     * inline text wouldn't be seen). */
    if (!GetModalErrorsFlag() && conf_get_int(wgs->conf, CONF_close_on_exit) != FORCE_ON) {
        kitty_term_print_inline_error(wgs->term, msg, true);
        show_mouseptr(wgs, true);
        wgs->error_close = true;   /* #548: warning titlebar marker via close_session */
        queue_toplevel_callback(close_session, wgs);
        return;
    }
#endif
    char *title = dupprintf("%s Fatal Error", kitty_product_name());
    show_mouseptr(wgs, true);
    kitty_info_box(wgs->term_hwnd, title, msg, NULL);
    sfree(title);

    bool coe_force = (conf_get_int(wgs->conf, CONF_close_on_exit) == FORCE_ON);
#ifdef MOD_PERSO
    /* KiTTY: as in exit_callback - an open Event Log is the user reading why
     * this went wrong, and a fatal error is exactly when that matters. */
    if (coe_force && kitty_eventlog_is_open()) {
        coe_force = false;
        kitty_coe_pending_exit = 1;   /* close once the log is dismissed */
        logevent(wgs->logctx, KT_TWIN_LOG_CLOSED_LOG_OPEN);
    }
#endif
    if (coe_force) {
#ifdef MOD_PERSO
        /* Same as exit_callback: this fatal-error close uses PostQuitMessage
         * (no WM_DESTROY), so save the remembered position here too. */
        kitty_on_window_closing(wgs, wgs->term_hwnd);
        kitty_post_quit(wgs->term_hwnd, 1);   /* may run inside a menu loop */
#else
        PostQuitMessage(1);
#endif
    } else {
        queue_toplevel_callback(close_session, wgs);
    }
}

/*
 * Print a message box and don't close the connection.
 */
static void win_seat_nonfatal(Seat *seat, const char *msg)
{
    WinGuiSeat *wgs = container_of(seat, WinGuiSeat, seat);
#ifdef MOD_PERSO
    /* KiTTY (upstream cyd01/KiTTY #548): surface non-fatal errors INLINE in the terminal (yellow
     * label) instead of a modal box that traps the window. The connection stays
     * up, so we only print -- no session close. */
    if (!GetModalErrorsFlag() && wgs->term) {
        kitty_term_print_inline_error(wgs->term, msg, false);
        show_mouseptr(wgs, true);
        return;
    }
#endif
    char *title = dupprintf("%s Error", kitty_product_name());
    show_mouseptr(wgs, true);
#ifdef MOD_PERSO
    /* KiTTY: the box modelessly - the error is non-fatal, the session goes
     * on, and a modal box stood in front of it until it was answered. The
     * modal one only when the modeless one could not be made. */
    if (!kitty_info_modeless(wgs->term_hwnd, title, msg, NULL, NULL))
#endif
        kitty_info_box(wgs->term_hwnd, title, msg, NULL);
    sfree(title);
}

static HWND find_window_for_msgbox(void)
{
    if (wgslisthead.next != &wgslisthead) {
        WinGuiSeat *wgs = container_of(
            wgslisthead.next, WinGuiSeat, wgslistnode);
        return wgs->term_hwnd;
    }
    return NULL;
}

/*
 * Report an error at the command-line parsing stage.
 */
void cmdline_error(const char *fmt, ...)
{
    va_list ap;
    char *message, *title;

    va_start(ap, fmt);
    message = dupvprintf(fmt, ap);
    va_end(ap);
    title = dupprintf("%s Command Line Error", kitty_product_name());
    kitty_info_box(find_window_for_msgbox(), title, message, NULL);
    sfree(message);
    sfree(title);
    exit(1);
}

static inline rgb rgb_from_colorref(COLORREF cr)
{
    rgb toret;
    toret.r = GetRValue(cr);
    toret.g = GetGValue(cr);
    toret.b = GetBValue(cr);
    return toret;
}

static void wintw_palette_get_overrides(TermWin *tw, Terminal *term)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    if (conf_get_bool(wgs->conf, CONF_system_colour)) {
        rgb rgb;

        rgb = rgb_from_colorref(GetSysColor(COLOR_WINDOWTEXT));
        term_palette_override(term, OSC4_COLOUR_fg, rgb);
        term_palette_override(term, OSC4_COLOUR_fg_bold, rgb);

        rgb = rgb_from_colorref(GetSysColor(COLOR_WINDOW));
        term_palette_override(term, OSC4_COLOUR_bg, rgb);
        term_palette_override(term, OSC4_COLOUR_bg_bold, rgb);

        rgb = rgb_from_colorref(GetSysColor(COLOR_HIGHLIGHTTEXT));
        term_palette_override(term, OSC4_COLOUR_cursor_fg, rgb);

        rgb = rgb_from_colorref(GetSysColor(COLOR_HIGHLIGHT));
        term_palette_override(term, OSC4_COLOUR_cursor_bg, rgb);
    }
}

/* The text-run helpers that used to sit here (exact_textout, the RTL-aware
 * general_textout) are the GDI painter's now: windows/paint-gdi.c. */

static int get_font_width(WinGuiSeat *wgs, HDC hdc, const TEXTMETRIC *tm)
{
    int ret;
    /* Note that the TMPF_FIXED_PITCH bit is defined upside down :-( */
    if (!(tm->tmPitchAndFamily & TMPF_FIXED_PITCH)) {
        ret = tm->tmAveCharWidth;
    } else {
#define FIRST '0'
#define LAST '9'
        ABCFLOAT widths[LAST-FIRST + 1];
        int j;

        wgs->font_varpitch = true;
        wgs->font_dualwidth = true;
        if (GetCharABCWidthsFloat(hdc, FIRST, LAST, widths)) {
            ret = 0;
            for (j = 0; j < lenof(widths); j++) {
                int width = (int)(0.5 + widths[j].abcfA +
                                  widths[j].abcfB + widths[j].abcfC);
                if (ret < width)
                    ret = width;
            }
        } else {
            ret = tm->tmMaxCharWidth;
        }
#undef FIRST
#undef LAST
    }
    return ret;
}

static void init_dpi_info(WinGuiSeat *wgs)
{
    if (wgs->dpi_info.cur_dpi.x == 0 || wgs->dpi_info.cur_dpi.y == 0) {
        if (p_GetDpiForMonitor && p_MonitorFromWindow) {
            UINT dpiX, dpiY;
            HMONITOR currentMonitor = p_MonitorFromWindow(
                wgs->term_hwnd, MONITOR_DEFAULTTOPRIMARY);
            if (p_GetDpiForMonitor(currentMonitor, MDT_EFFECTIVE_DPI,
                                   &dpiX, &dpiY) == S_OK) {
                wgs->dpi_info.cur_dpi.x = (int)dpiX;
                wgs->dpi_info.cur_dpi.y = (int)dpiY;
            }
        }

        /* Fall back to system DPI */
        if (wgs->dpi_info.cur_dpi.x == 0 || wgs->dpi_info.cur_dpi.y == 0) {
            HDC hdc = GetDC(wgs->term_hwnd);
            wgs->dpi_info.cur_dpi.x = GetDeviceCaps(hdc, LOGPIXELSX);
            wgs->dpi_info.cur_dpi.y = GetDeviceCaps(hdc, LOGPIXELSY);
            ReleaseDC(wgs->term_hwnd, hdc);
        }
    }
}

/*
 * Initialise all the fonts we will need initially. There may be as many as
 * three or as few as one.  The other (potentially) twenty-one fonts are done
 * if/when they are needed.
 *
 * We also:
 *
 * - check the font width and height, correcting our guesses if
 *   necessary.
 *
 * - verify that the bold font is the same width as the ordinary
 *   one, and engage shadow bolding if not.
 *
 * - verify that the underlined font is the same width as the
 *   ordinary one (manual underlining by means of line drawing can
 *   be done in a pinch).
 *
 * - find a trust sigil icon that will look OK with the chosen font.
 */
#ifdef MOD_PERSO
/* KiTTY: the window's font in the Terminal Window's Event Log, at the start
 * (once the log exists) and after every font change: the setting, the cell,
 * the face GDI selected with its weight, and under Direct2D the file and
 * weight it draws with. Written only when the text differs from the last
 * one, so a resize that rebuilds the same font adds nothing. */
static void kitty_font_event(WinGuiSeat *wgs)
{
    static char *last = NULL;
    FontSpec *fs;
    HDC dc;
    HFONT old;
    TEXTMETRICA tm;
    char face[LF_FACESIZE] = "";
    char *line, *note = NULL, *all;

    if (!wgs->logctx || !wgs->fonts[FONT_NORMAL])
        return;
    fs = conf_get_fontspec(wgs->conf, CONF_font);
    dc = GetDC(wgs->term_hwnd);
    old = SelectObject(dc, wgs->fonts[FONT_NORMAL]);
    GetTextFaceA(dc, sizeof(face), face);
    if (!GetTextMetricsA(dc, &tm))
        tm.tmWeight = -1;
    SelectObject(dc, old);
    ReleaseDC(wgs->term_hwnd, dc);
    line = dupprintf(KT_FONT_EVENT, fs->name, fs->height, wgs->font_width,
                     wgs->font_height, face, (int)tm.tmWeight);
    if (wgs->painter)
        note = kp_font_note(wgs->painter, wgs->fonts[FONT_NORMAL]);
    all = dupcat(line, " | ", note ? note : "");
    if (!last || strcmp(last, all)) {
        logevent(wgs->logctx, line);
        if (note)
            logevent(wgs->logctx, note);
        sfree(last);
        last = all;
    } else
        sfree(all);
    sfree(line);
    sfree(note);
}
#endif

static void init_fonts(WinGuiSeat *wgs, int pick_width, int pick_height)
{
    TEXTMETRIC tm;
    OUTLINETEXTMETRIC otm;
    CPINFO cpinfo;
    FontSpec *font;
    int fontsize[3];
    int i;
    int quality;
    HDC hdc;
    int fw_dontcare, fw_bold;

    for (i = 0; i < FONT_MAXNO; i++)
        wgs->fonts[i] = NULL;

    wgs->bold_font_mode =
        conf_get_int(wgs->conf, CONF_bold_style) & BOLD_STYLE_FONT ?
        BOLD_FONT : BOLD_NONE;
    wgs->bold_colours =
        conf_get_int(wgs->conf, CONF_bold_style) & BOLD_STYLE_COLOUR ?
        true : false;
    wgs->und_mode = UND_FONT;

    font = conf_get_fontspec(wgs->conf, CONF_font);
    if (font->isbold) {
        fw_dontcare = FW_BOLD;
        fw_bold = FW_HEAVY;
    } else {
        fw_dontcare = FW_DONTCARE;
        fw_bold = FW_BOLD;
    }

    hdc = GetDC(wgs->term_hwnd);

#ifdef MOD_PERSO
    /*
     * KiTTY line spacing (CONF_line_spacing, a percentage; 100 = the font's own
     * metrics). Needed here because the branch below has to know it: a
     * pick_height handed to us is a CELL height that ALREADY includes the extra,
     * and the font itself must be created at the glyph height. Resizing calls
     * this function with the current font_height, so without the inverse step a
     * cell would grow a little more on every resize.
     *
     * Clamped: under 100 would crop glyphs against their own metrics, and past
     * 300 the text is lost in the gap.
     */
    int kitty_linespc = conf_get_int(wgs->conf, CONF_line_spacing);
    if (kitty_linespc < 100) kitty_linespc = 100;
    if (kitty_linespc > 300) kitty_linespc = 300;
#endif

    if (pick_height) {
#ifdef MOD_PERSO
        wgs->font_height = MulDiv(pick_height, 100, kitty_linespc);  /* cell -> glyph */
#else
        wgs->font_height = pick_height;
#endif
    } else {
        wgs->font_height = font->height;
        if (wgs->font_height > 0) {
            wgs->font_height = -MulDiv(
                wgs->font_height, wgs->dpi_info.cur_dpi.y, 72);
        }
    }
    wgs->font_width = pick_width;

    quality = conf_get_int(wgs->conf, CONF_font_quality);
#define f(i,c,w,u)                                                      \
    wgs->fonts[i] = CreateFont(                                         \
        wgs->font_height, wgs->font_width, 0, 0, w, false, u, false, c, \
        OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, FONT_QUALITY(quality), \
        FIXED_PITCH | FF_DONTCARE, font->name)

    f(FONT_NORMAL, font->charset, fw_dontcare, false);

    SelectObject(hdc, wgs->fonts[FONT_NORMAL]);
    GetTextMetrics(hdc, &tm);
    if (GetOutlineTextMetrics(hdc, sizeof(otm), &otm))
        wgs->font_strikethrough_y = tm.tmAscent - otm.otmsStrikeoutPosition;
    else
        wgs->font_strikethrough_y = tm.tmAscent - (tm.tmAscent * 3 / 8);

    GetObject(wgs->fonts[FONT_NORMAL], sizeof(LOGFONT), &wgs->lfont);

    /* Note that the TMPF_FIXED_PITCH bit is defined upside down :-( */
    if (!(tm.tmPitchAndFamily & TMPF_FIXED_PITCH)) {
        wgs->font_varpitch = false;
        wgs->font_dualwidth = (tm.tmAveCharWidth != tm.tmMaxCharWidth);
    } else {
        wgs->font_varpitch = true;
        wgs->font_dualwidth = true;
    }
    if (pick_width == 0 || pick_height == 0) {
        wgs->font_height = tm.tmHeight;
        wgs->font_width = get_font_width(wgs, hdc, &tm);
    }

    {
        CHARSETINFO info;
        DWORD cset = tm.tmCharSet;
        memset(&info, 0xFF, sizeof(info));

        /* !!! Yes the next line is right */
        if (cset == OEM_CHARSET)
            wgs->ucsdata.font_codepage = GetOEMCP();
        else if (TranslateCharsetInfo ((DWORD *)(ULONG_PTR)cset,
                                       &info, TCI_SRCCHARSET))
            wgs->ucsdata.font_codepage = info.ciACP;
        else
            wgs->ucsdata.font_codepage = -1;

        GetCPInfo(wgs->ucsdata.font_codepage, &cpinfo);
        wgs->ucsdata.dbcs_screenfont = (cpinfo.MaxCharSize > 1);
    }

    f(FONT_UNDERLINE, font->charset, fw_dontcare, true);

    /*
     * Some fonts, e.g. 9-pt Courier, draw their underlines
     * outside their character cell. We successfully prevent
     * screen corruption by clipping the text output, but then
     * we lose the underline completely. Here we try to work
     * out whether this is such a font, and if it is, we set a
     * flag that causes underlines to be drawn by hand.
     *
     * Having tried other more sophisticated approaches (such
     * as examining the TEXTMETRIC structure or requesting the
     * height of a string), I think we'll do this the brute
     * force way: we create a small bitmap, draw an underlined
     * space on it, and test to see whether any pixels are
     * foreground-coloured. (Since we expect the underline to
     * go all the way across the character cell, we only search
     * down a single column of the bitmap, half way across.)
     */
    {
        HDC und_dc;
        HBITMAP und_bm, und_oldbm;
        int i;
        bool gotit;
        COLORREF c;

        und_dc = CreateCompatibleDC(hdc);
        und_bm = CreateCompatibleBitmap(
            hdc, wgs->font_width, wgs->font_height);
        und_oldbm = SelectObject(und_dc, und_bm);
        SelectObject(und_dc, wgs->fonts[FONT_UNDERLINE]);
        SetTextAlign(und_dc, TA_TOP | TA_LEFT | TA_NOUPDATECP);
        SetTextColor(und_dc, RGB(255, 255, 255));
        SetBkColor(und_dc, RGB(0, 0, 0));
        SetBkMode(und_dc, OPAQUE);
        ExtTextOut(und_dc, 0, 0, ETO_OPAQUE, NULL, " ", 1, NULL);
        gotit = false;
        for (i = 0; i < wgs->font_height; i++) {
            c = GetPixel(und_dc, wgs->font_width / 2, i);
            if (c != RGB(0, 0, 0))
                gotit = true;
        }
        SelectObject(und_dc, und_oldbm);
        DeleteObject(und_bm);
        DeleteDC(und_dc);
        if (!gotit) {
            wgs->und_mode = UND_LINE;
            DeleteObject(wgs->fonts[FONT_UNDERLINE]);
            wgs->fonts[FONT_UNDERLINE] = 0;
        }
    }

    if (wgs->bold_font_mode == BOLD_FONT) {
        f(FONT_BOLD, font->charset, fw_bold, false);
    }
#undef f

    wgs->descent = tm.tmAscent + 1;
    if (wgs->descent >= wgs->font_height)
        wgs->descent = wgs->font_height - 1;

#ifdef MOD_PERSO
    /*
     * KiTTY line spacing: the glyph height is settled by here, so grow the CELL
     * and remember by how much the glyph has to move down inside it. The extra
     * is split evenly above and below - hanging it all underneath looks like a
     * misaligned font rather than like spacing.
     *
     * descent and font_strikethrough_y both follow the glyph, because they
     * position the underline, the underline cursor and the strike-through, and
     * all three are measured downwards from the TOP of the cell. Leave them
     * alone and they stay where the text used to be: the strike-through in
     * particular then lands above the letters and reads as an overline.
     * Everything else keys off font_height and needs no changes - the
     * background of a cell is filled to the full, taller rectangle, so the extra
     * space carries the cell's own colour.
     *
     * WARNING: Box-drawing characters (U+2500 and friends) stop joining vertically at
     * anything above 100: the glyph is drawn at its own size in a taller cell,
     * so gaps appear between rows. That is inherent - every terminal offering
     * line spacing does it - and is why the default is 100.
     */
    wgs->font_yshift = 0;
    if (kitty_linespc > 100) {
        int glyph_height = wgs->font_height;
        int cell_height = MulDiv(glyph_height, kitty_linespc, 100);
        wgs->font_yshift = (cell_height - glyph_height) / 2;
        wgs->font_height = cell_height;
        wgs->descent += wgs->font_yshift;
        wgs->font_strikethrough_y += wgs->font_yshift;
    }
#endif

    for (i = 0; i < 3; i++) {
        if (wgs->fonts[i]) {
            if (SelectObject(hdc, wgs->fonts[i]) && GetTextMetrics(hdc, &tm))
                fontsize[i] = (get_font_width(wgs, hdc, &tm) +
                               256 * tm.tmHeight);
            else
                fontsize[i] = -i;
        } else
            fontsize[i] = -i;
    }

#ifdef MOD_PERSO
    /* KiTTY font fallback: (re)build the fallback state against the freshly
     * created primary font (also runs on font/DPI changes via reset_window's
     * deinit_fonts + init_fonts cycle). No-op when [FontFallback] active=no. */
    winfb_reinit_from_config(hdc, &wgs->lfont, wgs->font_width,
                             wgs->font_height);
#endif

    ReleaseDC(wgs->term_hwnd, hdc);

    if (trust_icon != INVALID_HANDLE_VALUE) {
        DestroyIcon(trust_icon);
    }
    trust_icon = LoadImage(hinst, MAKEINTRESOURCE(IDI_MAINICON),
                           IMAGE_ICON, wgs->font_width*2, wgs->font_height,
                           LR_DEFAULTCOLOR);

    if (fontsize[FONT_UNDERLINE] != fontsize[FONT_NORMAL]) {
        wgs->und_mode = UND_LINE;
        DeleteObject(wgs->fonts[FONT_UNDERLINE]);
        wgs->fonts[FONT_UNDERLINE] = 0;
    }

    if (wgs->bold_font_mode == BOLD_FONT &&
        fontsize[FONT_BOLD] != fontsize[FONT_NORMAL]) {
        wgs->bold_font_mode = BOLD_SHADOW;
        DeleteObject(wgs->fonts[FONT_BOLD]);
        wgs->fonts[FONT_BOLD] = 0;
    }
    wgs->fontflag[0] = true;
    wgs->fontflag[1] = true;
    wgs->fontflag[2] = true;

    init_ucs(wgs->conf, &wgs->ucsdata);
#ifdef MOD_PERSO
    /* KiTTY: a painter that caches per HFONT must drop the old ones */
    if (wgs->painter)
        kp_fonts_changed(wgs->painter);
    /* KiTTY: the cell size, for CSI 16 t and the kitty graphics grid (a
     * font or DPI change comes through here) */
    if (wgs->term) {
        term_notify_cell_size_pixels(wgs->term, wgs->font_width,
                                     wgs->font_height);
        term_notify_dpi(wgs->term, wgs->dpi_info.cur_dpi.y);
        /* the OSC 3008 breadcrumb and the switch notices are one
         * terminal line high: every font change reaches them here - a
         * new DPI, Font Up/Down, the font set in Change Settings */
        kitty_ctxcrumb_refresh(wgs);
        kitty_switchnotice_line(wgs->font_height);
    }
    kitty_font_event(wgs);
#endif
}

static void another_font(WinGuiSeat *wgs, int fontno)
{
    int basefont;
    int fw_dontcare, fw_bold, quality;
    int c, w, x;
    bool u;
    char *s;
    FontSpec *font;

    if (fontno < 0 || fontno >= FONT_MAXNO || wgs->fontflag[fontno])
        return;

    basefont = (fontno & ~(FONT_BOLDUND));
    if (basefont != fontno && !wgs->fontflag[basefont])
        another_font(wgs, basefont);

    font = conf_get_fontspec(wgs->conf, CONF_font);

    if (font->isbold) {
        fw_dontcare = FW_BOLD;
        fw_bold = FW_HEAVY;
    } else {
        fw_dontcare = FW_DONTCARE;
        fw_bold = FW_BOLD;
    }

    c = font->charset;
    w = fw_dontcare;
    u = false;
    s = font->name;
    x = wgs->font_width;

    if (fontno & FONT_WIDE)
        x *= 2;
    if (fontno & FONT_NARROW)
        x = (x+1)/2;
    if (fontno & FONT_OEM)
        c = OEM_CHARSET;
    if (fontno & FONT_BOLD)
        w = fw_bold;
    if (fontno & FONT_UNDERLINE)
        u = true;

    quality = conf_get_int(wgs->conf, CONF_font_quality);

    wgs->fonts[fontno] =
        CreateFont(wgs->font_height * (1 + !!(fontno & FONT_HIGH)), x, 0, 0, w,
                   false, u, false, c, OUT_DEFAULT_PRECIS,
                   CLIP_DEFAULT_PRECIS, FONT_QUALITY(quality),
                   DEFAULT_PITCH | FF_DONTCARE, s);

    wgs->fontflag[fontno] = true;
}

static void deinit_fonts(WinGuiSeat *wgs)
{
    int i;
    for (i = 0; i < FONT_MAXNO; i++) {
        if (wgs->fonts[i])
            DeleteObject(wgs->fonts[i]);
        wgs->fonts[i] = 0;
        wgs->fontflag[i] = false;
    }

    if (trust_icon != INVALID_HANDLE_VALUE) {
        DestroyIcon(trust_icon);
    }
    trust_icon = INVALID_HANDLE_VALUE;
#ifdef MOD_PERSO
    winfb_cleanup();                   /* KiTTY font fallback */
#endif
}

static void wintw_request_resize(TermWin *tw, int w, int h)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    const struct BackendVtable *vt;
    int width, height;
    int resize_action = conf_get_int(wgs->conf, CONF_resize_action);
    bool deny_resize = false;

    /* Suppress server-originated resizing attempts if local resizing
     * is disabled entirely, or if it's supposed to change
     * rows/columns but the window is maximised. */
    if (resize_action == RESIZE_DISABLED
        || (resize_action == RESIZE_TERM && IsZoomed(wgs->term_hwnd))) {
        deny_resize = true;
    }

    vt = backend_vt_from_proto(be_default_protocol);
    if (vt && vt->flags & BACKEND_RESIZE_FORBIDDEN)
        deny_resize = true;
    if (h == wgs->term->rows && w == wgs->term->cols) deny_resize = true;

    /* We still need to acknowledge a suppressed resize attempt. */
    if (deny_resize) {
        term_resize_request_completed(wgs->term);
        return;
    }

    /* Sanity checks ... */
    {
        RECT ss;
        if (get_fullscreen_rect(wgs, &ss)) {
            /* Make sure the values aren't too big */
            width = (ss.right - ss.left - wgs->extra_width) / 4;
            height = (ss.bottom - ss.top - wgs->extra_height) / 6;

            if (w > width || h > height) {
                term_resize_request_completed(wgs->term);
                return;
            }
            if (w < 15)
                w = 15;
            if (h < 1)
                h = 1;
        }
    }

    if (resize_action != RESIZE_FONT && !IsZoomed(wgs->term_hwnd)
        && !KITTY_IS_EMBEDDED(wgs->term_hwnd)) {
        width = wgs->extra_width + wgs->font_width * w;
        height = wgs->extra_height + wgs->font_height * h;

        SetWindowPos(wgs->term_hwnd, NULL, 0, 0, width, height,
                     SWP_NOACTIVATE | SWP_NOCOPYBITS |
                     SWP_NOMOVE | SWP_NOZORDER);
    } else {
        /*
         * If we're resizing by changing the font, we must tell the
         * terminal the new size immediately, so that reset_window
         * will know what to do.
         */
        term_size(wgs->term, h, w, conf_get_int(wgs->conf, CONF_savelines));
        reset_window(wgs, 0);
    }

    term_resize_request_completed(wgs->term);
    InvalidateRect(wgs->term_hwnd, NULL, true);
}

/*
 * Client-area layout. Left to right the client area holds the left margin
 * (offset_width), the text, the right margin and (KiTTY) the mark strip,
 * a few pixels at the right edge where failed commands are ticked.
 * extra_width/height is what the window is larger than the text, i.e. what
 * to add to font_width*cols / font_height*rows for a window size. With no
 * strip each helper equals the expression it replaced.
 */
#ifdef MOD_PERSO
#define KITTY_STRIP_PX96 4             /* strip width at 96 dpi */
#endif

#ifdef MOD_PERSO
/* KiTTY renderer=d2dcomp: the window draws its own scroll bar (no
 * redirection surface, so Windows' bar would not show), where it shows one:
 * the scroll bar setting, or its full-screen one. */
static bool kitty_sb_shown(WinGuiSeat *wgs)
{
    return wgs->comp_window &&
        conf_get_bool(wgs->conf, is_full_screen(wgs) ?
                      CONF_scrollbar_in_fullscreen : CONF_scrollbar);
}
#endif

/* The strip at the client area's right edge: the failed-command and search
 * marks (KITTY_STRIP_PX96 wide), or with renderer=d2dcomp our own scroll
 * bar, Windows' width, with the marks inside it. */
static int strip_width(WinGuiSeat *wgs)
{
#ifdef MOD_PERSO
    int dpi;
    dpi = wgs->dpi_info.cur_dpi.x > 0 ? wgs->dpi_info.cur_dpi.x : 96;
    if (kitty_sb_shown(wgs))
        return p_GetSystemMetricsForDpi ?
            p_GetSystemMetricsForDpi(SM_CXVSCROLL, dpi) :
            MulDiv(GetSystemMetrics(SM_CXVSCROLL), dpi, 96);
    if (!conf_get_bool(wgs->conf, CONF_failed_marks))
        return 0;
    return MulDiv(KITTY_STRIP_PX96, dpi, 96);
#else
    (void)wgs;
    return 0;
#endif
}

/* The client width left for margins and text. */
static int text_width_of(WinGuiSeat *wgs, int client_w)
{
    return client_w - strip_width(wgs);
}

static int centred_offset_width(WinGuiSeat *wgs, int client_w)
{
    return (text_width_of(wgs, client_w) - wgs->font_width*wgs->term->cols)/2;
}

static int centred_offset_height(WinGuiSeat *wgs, int client_h)
{
    return (client_h - wgs->font_height*wgs->term->rows)/2;
}

static void set_extra_from_rects(WinGuiSeat *wgs, const RECT *wr,
                                 const RECT *cr)
{
    wgs->extra_width = wr->right - wr->left - cr->right + cr->left +
        wgs->offset_width*2 + strip_width(wgs);
    wgs->extra_height = wr->bottom - wr->top - cr->bottom + cr->top +
        wgs->offset_height*2;
}

/* Is the client area exactly the text plus its margins (and strip)? */
static bool client_fits_text(WinGuiSeat *wgs, int w, int h)
{
    return w == wgs->font_width*wgs->term->cols + wgs->offset_width*2 +
                strip_width(wgs) &&
           h == wgs->font_height*wgs->term->rows + wgs->offset_height*2;
}

#ifdef MOD_PERSO
#define KITTY_STRIP_TICKS 4096         /* marks drawn per frame at most */

/* KiTTY: the terminal's default background over r - the background image
 * when one is loaded (as under text cells of the default background), else
 * the colour c. */
static void kitty_paint_default_bg(WinGuiSeat *wgs, const RECT *r,
                                   COLORREF c)
{
#ifdef MOD_BACKGROUNDIMAGE
    extern HDC backgrounddc;           /* kitty_image.c, NULL until loaded */
    extern int kitty_bg_origin_x, kitty_bg_origin_y;
    if (backgrounddc && r->right > r->left && r->bottom > r->top) {
        POINT o;
        o.x = r->left;
        o.y = r->top;
        ClientToScreen(wgs->term_hwnd, &o);
        kp_blit_background(wgs->painter, r, backgrounddc,
                           o.x - kitty_bg_origin_x, o.y - kitty_bg_origin_y);
        return;
    }
#endif
    kp_fill_rect(wgs->painter, r, c);
}

/* KiTTY: the mark strip - the right-most strip_width() pixels of the client
 * area, the default background (the image when one is loaded) with a red
 * tick per failed command, placed by
 * where its line is in scrollback + screen. Drawn into the current frame;
 * `clip` limits the drawing (WM_PAINT), NULL draws the whole strip. */
/* KiTTY renderer=d2dcomp: our own scroll bar, the strip at the client
 * area's right edge (strip_width). No arrow buttons: the track is the whole
 * height. The thumb is the view's share of scrollback + screen, at least
 * 20 px (96 dpi) tall. No scrollback, no thumb. False: no own bar here. */
struct kitty_sbgeo {
    RECT bar;
    int track_top, track_len, thumb_top, thumb_len, maxpos;
};
static bool kitty_sb_geometry(WinGuiSeat *wgs, struct kitty_sbgeo *g)
{
    RECT cr;
    int sw, dpi, minthumb, start;
    if (!kitty_sb_shown(wgs) || !wgs->term_hwnd ||
        !GetClientRect(wgs->term_hwnd, &cr))
        return false;
    sw = strip_width(wgs);
    g->bar = cr;
    g->bar.left = cr.right - sw;
    if (g->bar.left < cr.left)
        g->bar.left = cr.left;
    g->track_top = cr.top;
    g->track_len = cr.bottom - cr.top;
    g->thumb_top = g->track_top;
    g->thumb_len = 0;
    g->maxpos = wgs->sb_total - wgs->sb_page;
    if (g->maxpos <= 0 || g->track_len <= 0 || wgs->sb_total <= 0) {
        g->maxpos = 0;
        return true;
    }
    dpi = wgs->dpi_info.cur_dpi.y > 0 ? wgs->dpi_info.cur_dpi.y : 96;
    minthumb = MulDiv(20, dpi, 96);
    g->thumb_len = (int)((long long)g->track_len * wgs->sb_page /
                         wgs->sb_total);
    if (g->thumb_len < minthumb)
        g->thumb_len = minthumb;
    if (g->thumb_len > g->track_len)
        g->thumb_len = g->track_len;
    start = wgs->sb_start < 0 ? 0 :
            wgs->sb_start > g->maxpos ? g->maxpos : wgs->sb_start;
    g->thumb_top = g->track_top + (int)((long long)(g->track_len - g->thumb_len) *
                                        start / g->maxpos);
    return true;
}

/* The bar's track and thumb, in the app's light or dark theme. The thumb is
 * lighter (dark) or darker (light) under the pointer and while held. */
static void kitty_sb_draw(WinGuiSeat *wgs, const struct kitty_sbgeo *g,
                          const RECT *clip)
{
    bool dark = kitty_theme_app_dark();
    COLORREF track = dark ? RGB(32, 32, 32) : RGB(240, 240, 240);
    COLORREF thumb = wgs->sb_drag ?
                         (dark ? RGB(176, 176, 176) : RGB(96, 96, 96)) :
                     wgs->sb_hover == 2 ?
                         (dark ? RGB(144, 144, 144) : RGB(136, 136, 136)) :
                         (dark ? RGB(104, 104, 104) : RGB(192, 192, 192));
    RECT r, part;
    int m;
    if (IntersectRect(&part, &g->bar, clip))
        kp_fill_rect(wgs->painter, &part, track);
    if (g->thumb_len <= 0)
        return;
    m = (g->bar.right - g->bar.left) / 4;   /* the thumb narrower than the track */
    r.left = g->bar.left + m;
    r.right = g->bar.right - m;
    if (r.right <= r.left) {
        r.left = g->bar.left;
        r.right = g->bar.right;
    }
    r.top = g->thumb_top;
    r.bottom = g->thumb_top + g->thumb_len;
    if (IntersectRect(&part, &r, clip))
        kp_fill_rect(wgs->painter, &part, thumb);
}

/* The bar drawn again now, in a frame of its own (as a scroll draws it,
 * wintw_free_draw_ctx): hover, held, released, the theme switched. With
 * an InvalidateRect instead, row d2d_comp_bar saw the thumb keep its old
 * colour on screen. */
static void kitty_sb_redraw(WinGuiSeat *wgs)
{
    struct kitty_sbgeo g;
    if (!wgs || !kitty_sb_geometry(wgs, &g))
        return;
    wgs->strip_dirty = true;
    if (wintw_setup_draw_ctx(&wgs->termwin))
        wintw_free_draw_ctx(&wgs->termwin);
}

/* the thumb held at y: the view's top line where the thumb's top is */
static void kitty_sb_drag_to(WinGuiSeat *wgs, int y)
{
    struct kitty_sbgeo g;
    long long pos;
    if (!kitty_sb_geometry(wgs, &g) || g.maxpos <= 0 ||
        g.track_len <= g.thumb_len)
        return;
    pos = (long long)(y - wgs->sb_grab - g.track_top) * g.maxpos /
          (g.track_len - g.thumb_len);
    if (pos < 0)
        pos = 0;
    if (pos > g.maxpos)
        pos = g.maxpos;
    term_scroll(wgs->term, 1, (int)pos);
}

/* a click on the track: half a screen, as PuTTY's SB_PAGEUP / SB_PAGEDOWN */
static void kitty_sb_page(WinGuiSeat *wgs, int dir)
{
    term_scroll(wgs->term, 0, dir * wgs->term->rows / 2);
}

static void kitty_sb_end(WinGuiSeat *wgs, bool release)
{
    wgs->sb_drag = false;
    wgs->sb_repeat = 0;
    KillTimer(wgs->term_hwnd, TIMER_SB_REPEAT);
    if (release && GetCapture() == wgs->term_hwnd)
        ReleaseCapture();
    kitty_sb_redraw(wgs);
}

/* The mouse on our own bar (WndProc, before every other handler, so the
 * bar never starts a selection, a paste, a menu or the host's mouse
 * reporting): the thumb dragged, the track held (pages, again every 50 ms
 * after 400 ms, until the thumb reaches the pointer), the hover, an arrow
 * pointer. True: handled, *ret the answer. The wheel is not taken: it
 * scrolls as anywhere in the window. */
static bool kitty_sb_mouse(WinGuiSeat *wgs, HWND hwnd, UINT msg, WPARAM wp,
                           LPARAM lp, LRESULT *ret)
{
    struct kitty_sbgeo g;
    POINT pt;
    pt.x = (short)LOWORD(lp);
    pt.y = (short)HIWORD(lp);
    switch (msg) {
      case WM_LBUTTONDOWN:
      case WM_LBUTTONDBLCLK:
        if (!kitty_sb_geometry(wgs, &g) || !PtInRect(&g.bar, pt))
            return false;
        SetCapture(hwnd);
        if (g.thumb_len > 0 && pt.y >= g.thumb_top &&
            pt.y < g.thumb_top + g.thumb_len) {
            wgs->sb_drag = true;
            wgs->sb_grab = pt.y - g.thumb_top;
            kitty_sb_redraw(wgs);
        } else if (g.thumb_len > 0) {
            wgs->sb_repeat = pt.y < g.thumb_top ? -1 : +1;
            wgs->sb_y = pt.y;
            kitty_sb_page(wgs, wgs->sb_repeat);
            SetTimer(hwnd, TIMER_SB_REPEAT, 400, NULL);
        }
        *ret = 0;
        return true;
      case WM_MOUSEMOVE: {
        int h;
        bool in;
        if (wgs->sb_drag) {
            kitty_sb_drag_to(wgs, pt.y);
            *ret = 0;
            return true;
        }
        if (wgs->sb_repeat) {
            wgs->sb_y = pt.y;
            *ret = 0;
            return true;
        }
        if (!kitty_sb_geometry(wgs, &g))
            return false;
        in = PtInRect(&g.bar, pt) != 0;
        h = !in ? 0 : (g.thumb_len > 0 && pt.y >= g.thumb_top &&
                       pt.y < g.thumb_top + g.thumb_len) ? 2 : 1;
        if (h != wgs->sb_hover) {
            wgs->sb_hover = h;
            kitty_sb_redraw(wgs);
        }
        if (in && !wgs->sb_tracking) {
            TRACKMOUSEEVENT t;
            t.cbSize = sizeof(t);
            t.dwFlags = TME_LEAVE;
            t.hwndTrack = hwnd;
            t.dwHoverTime = 0;
            if (TrackMouseEvent(&t))
                wgs->sb_tracking = true;
        }
        if (!in)
            return false;
        *ret = 0;
        return true;
      }
      case WM_MOUSELEAVE:
        wgs->sb_tracking = false;
        if (wgs->sb_hover) {
            wgs->sb_hover = 0;
            kitty_sb_redraw(wgs);
        }
        return false;                  /* the window's own handling too */
      case WM_LBUTTONUP:
        if (!wgs->sb_drag && !wgs->sb_repeat)
            return false;
        kitty_sb_end(wgs, true);
        *ret = 0;
        return true;
      case WM_CAPTURECHANGED:
        if (wgs->sb_drag || wgs->sb_repeat)
            kitty_sb_end(wgs, false);
        return false;
      case WM_TIMER:
        if (wp != TIMER_SB_REPEAT)
            return false;
        if (!wgs->sb_repeat || !kitty_sb_geometry(wgs, &g)) {
            KillTimer(hwnd, TIMER_SB_REPEAT);
        } else {
            if ((wgs->sb_repeat < 0 && wgs->sb_y < g.thumb_top) ||
                (wgs->sb_repeat > 0 && wgs->sb_y >= g.thumb_top + g.thumb_len))
                kitty_sb_page(wgs, wgs->sb_repeat);
            SetTimer(hwnd, TIMER_SB_REPEAT, 50, NULL);
        }
        *ret = 0;
        return true;
      case WM_SETCURSOR:
        if (LOWORD(lp) != HTCLIENT || !kitty_sb_geometry(wgs, &g))
            return false;
        GetCursorPos(&pt);
        ScreenToClient(hwnd, &pt);
        if (!PtInRect(&g.bar, pt) && !wgs->sb_drag)
            return false;
        SetCursor(LoadCursor(NULL, IDC_ARROW));
        *ret = TRUE;
        return true;
      case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
      case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MBUTTONDBLCLK:
        if (!kitty_sb_geometry(wgs, &g) || !PtInRect(&g.bar, pt))
            return false;
        *ret = 0;                      /* no paste, no menu from the bar */
        return true;
    }
    return false;
}

static void kitty_strip_paint(WinGuiSeat *wgs, const RECT *clip)
{
    static int marks[KITTY_STRIP_TICKS], smarks[KITTY_STRIP_TICKS];
    RECT cr, strip, draw;
    int sw, n, ns, scur, total, i, tick_h, dpi_y, h, last_bottom, pass;
    int track_top, track_len, thumb_len, maxpos;
    struct kitty_sbgeo sbg;
    bool own;

    sw = strip_width(wgs);
    if (sw <= 0 || !wgs->painter || !wgs->term || !wgs->term_hwnd)
        return;
    if (!GetClientRect(wgs->term_hwnd, &cr))
        return;
    strip = cr;
    strip.left = cr.right - sw;
    if (strip.left < cr.left)
        strip.left = cr.left;
    if (clip) {
        if (!IntersectRect(&draw, &strip, clip))
            return;
    } else {
        draw = strip;
    }
    own = kitty_sb_geometry(wgs, &sbg);     /* renderer=d2dcomp: our own bar */
    /* the badge keeps left of our bar (paint-d2d.c badge_rect) */
    if (own)
        SetPropA(wgs->term_hwnd, "KiTTY.d2dcomp.bar",
                 (HANDLE)(ULONG_PTR)(DWORD)sw);
    else
        RemovePropA(wgs->term_hwnd, "KiTTY.d2dcomp.bar");
    /* Our bar is drawn whole whenever a paint reaches it, not only the
     * paint's rectangle of it. */
    if (own) {
        draw = strip;
        kitty_sb_draw(wgs, &sbg, &draw);
    }
    else
        kitty_paint_default_bg(wgs, &draw,
                               wgs->colours[ATTR_DEFBG >> ATTR_BGSHIFT]);

    n = term_failed_marks(wgs->term, marks, KITTY_STRIP_TICKS, &total);
    /* the scrollback search's hits, amber, the current one taller */
    ns = term_search_marks(wgs->term, smarks, KITTY_STRIP_TICKS, &scur);
    h = cr.bottom - cr.top;
    if ((n <= 0 && ns <= 0 && scur < 0) || total <= 0 || h <= 0)
        return;
    dpi_y = wgs->dpi_info.cur_dpi.y > 0 ? wgs->dpi_info.cur_dpi.y : 96;
    tick_h = MulDiv(2, dpi_y, 96);
    if (tick_h < 2)
        tick_h = 2;

    /* Where the ticks go: along the scrollbar's track, the way the thumb
     * moves, so a tick is level with the thumb's top edge when its line is
     * the top line of the view (a prompt key leaves it there). Windows keeps
     * the thumb at a minimum size, so a line's place is the thumb position
     * that shows it, not just its share of the track. Without a visible
     * scrollbar the whole client height stands for scrollback + screen. */
    track_top = cr.top;
    track_len = h;
    thumb_len = 0;
    if (own) {                         /* the marks inside our own bar */
        track_top = sbg.track_top;
        track_len = sbg.track_len;
        thumb_len = sbg.thumb_len;
    } else {
        SCROLLBARINFO sbi;
        memset(&sbi, 0, sizeof(sbi));
        sbi.cbSize = sizeof(sbi);
        if (GetScrollBarInfo(wgs->term_hwnd, OBJID_VSCROLL, &sbi) &&
            !(sbi.rgstate[0] & (STATE_SYSTEM_INVISIBLE |
                                STATE_SYSTEM_OFFSCREEN |
                                STATE_SYSTEM_UNAVAILABLE))) {
            POINT a, b;
            a.x = b.x = 0;
            a.y = sbi.rcScrollBar.top + sbi.dxyLineButton;
            b.y = sbi.rcScrollBar.bottom - sbi.dxyLineButton;
            ScreenToClient(wgs->term_hwnd, &a);
            ScreenToClient(wgs->term_hwnd, &b);
            if (b.y > a.y) {
                track_top = a.y;
                track_len = b.y - a.y;
                thumb_len = sbi.xyThumbBottom - sbi.xyThumbTop;
                if (thumb_len < 0 || thumb_len > track_len)
                    thumb_len = 0;
            }
        }
    }
    maxpos = total - wgs->term->rows;  /* the top line when at the bottom */

    /* pass 0: the failed commands, red; pass 1: the search's hits, amber;
     * pass 2: the current hit, bright amber and three ticks tall */
    for (pass = 0; pass < 3; pass++) {
        const int *list = pass == 0 ? marks : pass == 1 ? smarks : &scur;
        int count = pass == 0 ? n : pass == 1 ? ns : (scur >= 0 ? 1 : 0);
        COLORREF col = pass == 0 ? RGB(220, 40, 40) :
                       pass == 1 ? RGB(160, 105, 0) : RGB(255, 191, 0);
        int th = pass == 2 ? tick_h * 3 : tick_h;
        last_bottom = cr.top - 1;
        for (i = 0; i < count; i++) {
            RECT tick, part;
            int y;
            if (thumb_len > 0 && maxpos > 0) {
                if (list[i] <= maxpos)
                    y = track_top + (int)((long long)list[i] *
                                          (track_len - thumb_len) / maxpos);
                else                   /* on the last screen: inside the thumb */
                    y = track_top + track_len - thumb_len +
                        (int)((long long)(list[i] - maxpos) * thumb_len /
                              wgs->term->rows);
            } else {
                y = track_top + (int)((long long)list[i] * track_len / total);
            }
            if (pass == 2)
                y -= tick_h;           /* centred on the line */
            if (y > cr.bottom - th)
                y = cr.bottom - th;
            if (y < cr.top)
                y = cr.top;
            if (y < last_bottom)
                continue;              /* overlaps the tick before */
            tick.left = strip.left;
            tick.right = strip.right;
            tick.top = y;
            tick.bottom = y + th;
            last_bottom = tick.bottom;
            if (clip && !IntersectRect(&part, &tick, clip))
                continue;
            kp_fill_rect(wgs->painter, clip ? &part : &tick, col);
        }
    }
}
#endif

static void recompute_window_offset(WinGuiSeat *wgs)
{
    RECT cr;
    GetClientRect(wgs->term_hwnd, &cr);

    int win_width  = cr.right - cr.left;
    int win_height = cr.bottom - cr.top;

    int new_offset_width = centred_offset_width(wgs, win_width);
    int new_offset_height = centred_offset_height(wgs, win_height);

    if (wgs->offset_width != new_offset_width ||
        wgs->offset_height != new_offset_height) {
        wgs->offset_width = new_offset_width;
        wgs->offset_height = new_offset_height;
        InvalidateRect(wgs->term_hwnd, NULL, true);
    }
}

static void reset_window(WinGuiSeat *wgs, int reinit)
{
    /*
     * This function decides how to resize or redraw when the
     * user changes something.
     *
     * This function doesn't like to change the terminal size but if the
     * font size is locked that may be it's only soluion.
     */
    int win_width, win_height, text_w, resize_action, window_border;
    RECT cr, wr;

    /* Current window sizes ... */
    GetWindowRect(wgs->term_hwnd, &wr);
    GetClientRect(wgs->term_hwnd, &cr);

    win_width  = cr.right - cr.left;
    win_height = cr.bottom - cr.top;
    text_w = text_width_of(wgs, win_width);   /* the client width for text */

    resize_action = conf_get_int(wgs->conf, CONF_resize_action);
    window_border = conf_get_int(wgs->conf, CONF_window_border);

    if (resize_action == RESIZE_DISABLED)
        reinit = 2;

    /* Are we being forced to reload the fonts ? */
    if (reinit>1) {
        deinit_fonts(wgs);
        init_fonts(wgs, 0, 0);
    }

    /* Oh, looks like we're minimised */
    if (win_width == 0 || win_height == 0)
        return;

    /* Is the window out of position ? */
    if (!reinit) {
        recompute_window_offset(wgs);
    }

    if (IsZoomed(wgs->term_hwnd) || KITTY_IS_EMBEDDED(wgs->term_hwnd)) {
        /* We're fullscreen (or embedded as a child via -hwndparent, #554): we
         * must not change the size of the window, so absorb the change into the
         * font size or the terminal itself. When embedded we always reflow the
         * TERMINAL (rows/cols) to the host-fixed window, so a font-size change
         * keeps the chosen font and just changes how much fits -- it never
         * resizes the embedded window (which would break the host's layout).
         */

        wgs->extra_width = wr.right - wr.left - cr.right + cr.left +
            strip_width(wgs);
        wgs->extra_height = wr.bottom - wr.top - cr.bottom + cr.top;

        if (resize_action != RESIZE_TERM && !KITTY_IS_EMBEDDED(wgs->term_hwnd)) {
            if (wgs->font_width != text_w/wgs->term->cols ||
                wgs->font_height != win_height/wgs->term->rows) {
                int fw = (text_w - 2*window_border) / wgs->term->cols;
                int fh = (win_height - 2*window_border) / wgs->term->rows;
                /* In case that subtraction made the font size go
                 * negative in an edge case, bound it below by 1 */
                if (fw < 1) fw = 1;
                if (fh < 1) fh = 1;
                deinit_fonts(wgs);
                init_fonts(wgs, fw, fh);
                wgs->offset_width = centred_offset_width(wgs, win_width);
                wgs->offset_height = centred_offset_height(wgs, win_height);
                InvalidateRect(wgs->term_hwnd, NULL, true);
            }
        } else {
            if (wgs->font_width * wgs->term->cols != text_w ||
                wgs->font_height * wgs->term->rows != win_height) {
                /* Our only choice at this point is to change the
                 * size of the terminal; Oh well.
                 */
                term_size(wgs->term,
                          (win_height - 2*window_border) / wgs->font_height,
                          (text_w - 2*window_border) / wgs->font_width,
                          conf_get_int(wgs->conf, CONF_savelines));
                wgs->offset_width =
                    (text_w - window_border - wgs->font_width*wgs->term->cols) / 2;
                wgs->offset_height =
                    (win_height - window_border - wgs->font_height*wgs->term->rows) / 2;
                InvalidateRect(wgs->term_hwnd, NULL, true);
            }
        }
        return;
    }

    /* Resize window after DPI change */
    if (reinit == 3 && p_GetSystemMetricsForDpi && p_AdjustWindowRectExForDpi) {
        RECT rect;
        rect.left = rect.top = 0;
        rect.right = (wgs->font_width * wgs->term->cols);
        if (conf_get_bool(wgs->conf, CONF_scrollbar) && !wgs->comp_window)
            rect.right += p_GetSystemMetricsForDpi(SM_CXVSCROLL,
                                                   wgs->dpi_info.cur_dpi.x);
        rect.bottom = (wgs->font_height * wgs->term->rows);
        p_AdjustWindowRectExForDpi(
            &rect, GetWindowLongPtr(wgs->term_hwnd, GWL_STYLE),
            FALSE, GetWindowLongPtr(wgs->term_hwnd, GWL_EXSTYLE),
            wgs->dpi_info.cur_dpi.x);
        rect.right += (window_border * 2) + strip_width(wgs);
        rect.bottom += (window_border * 2);
        OffsetRect(&wgs->dpi_info.new_wnd_rect,
                   ((wgs->dpi_info.new_wnd_rect.right -
                     wgs->dpi_info.new_wnd_rect.left) -
                    (rect.right - rect.left)) / 2,
                   ((wgs->dpi_info.new_wnd_rect.bottom -
                     wgs->dpi_info.new_wnd_rect.top) -
                    (rect.bottom - rect.top)) / 2);
        SetWindowPos(wgs->term_hwnd, NULL,
                     wgs->dpi_info.new_wnd_rect.left,
                     wgs->dpi_info.new_wnd_rect.top,
                     rect.right - rect.left, rect.bottom - rect.top,
                     SWP_NOZORDER);

        InvalidateRect(wgs->term_hwnd, NULL, true);
        return;
    }

    /* Hmm, a force re-init means we should ignore the current window
     * so we resize to the default font size.
     */
    if (reinit>0) {
        wgs->offset_width = wgs->offset_height = window_border;
        set_extra_from_rects(wgs, &wr, &cr);

        if (!client_fits_text(wgs, win_width, win_height)) {

            /* If this is too large windows will resize it to the maximum
             * allowed window size, we will then be back in here and resize
             * the font or terminal to fit.
             */
            SetWindowPos(wgs->term_hwnd, NULL, 0, 0,
                         wgs->font_width*wgs->term->cols + wgs->extra_width,
                         wgs->font_height*wgs->term->rows + wgs->extra_height,
                         SWP_NOMOVE | SWP_NOZORDER);
        }

        InvalidateRect(wgs->term_hwnd, NULL, true);
        return;
    }

    /* Okay the user doesn't want us to change the font so we try the
     * window. But that may be too big for the screen which forces us
     * to change the terminal.
     */
    if ((resize_action == RESIZE_TERM && reinit<=0) ||
        (resize_action == RESIZE_EITHER && reinit<0) ||
        reinit>0) {
        wgs->offset_width = wgs->offset_height = window_border;
        set_extra_from_rects(wgs, &wr, &cr);

        if (!client_fits_text(wgs, win_width, win_height)) {

            RECT ss;
            int width, height;

            get_fullscreen_rect(wgs, &ss);

            width = (ss.right - ss.left - wgs->extra_width) / wgs->font_width;
            height = (ss.bottom - ss.top - wgs->extra_height)/wgs->font_height;

            /* Grrr too big */
            if ( wgs->term->rows > height || wgs->term->cols > width ) {
                if (resize_action == RESIZE_EITHER) {
                    /* Make the font the biggest we can */
                    if (wgs->term->cols > width)
                        wgs->font_width =
                            (ss.right - ss.left - wgs->extra_width) /
                            wgs->term->cols;
                    if (wgs->term->rows > height)
                        wgs->font_height =
                            (ss.bottom - ss.top - wgs->extra_height) /
                            wgs->term->rows;

                    deinit_fonts(wgs);
                    init_fonts(wgs, wgs->font_width, wgs->font_height);

                    width = (ss.right - ss.left - wgs->extra_width) /
                        wgs->font_width;
                    height = (ss.bottom - ss.top - wgs->extra_height) /
                        wgs->font_height;
                } else {
                    if ( height > wgs->term->rows ) height = wgs->term->rows;
                    if ( width > wgs->term->cols )  width = wgs->term->cols;
                    term_size(wgs->term, height, width,
                              conf_get_int(wgs->conf, CONF_savelines));
                }
            }

            SetWindowPos(wgs->term_hwnd, NULL, 0, 0,
                         wgs->font_width*wgs->term->cols + wgs->extra_width,
                         wgs->font_height*wgs->term->rows + wgs->extra_height,
                         SWP_NOMOVE | SWP_NOZORDER);

            InvalidateRect(wgs->term_hwnd, NULL, true);
        }
        return;
    }

    /* We're allowed to or must change the font but do we want to ?  */

    if (wgs->font_width != (text_w-window_border*2)/wgs->term->cols ||
        wgs->font_height != (win_height-window_border*2)/wgs->term->rows) {

        deinit_fonts(wgs);
        init_fonts(wgs, (text_w-window_border*2)/wgs->term->cols,
                   (win_height-window_border*2)/wgs->term->rows);
        wgs->offset_width = centred_offset_width(wgs, win_width);
        wgs->offset_height = centred_offset_height(wgs, win_height);

        set_extra_from_rects(wgs, &wr, &cr);

        InvalidateRect(wgs->term_hwnd, NULL, true);
    }
}

static void set_input_locale(WinGuiSeat *wgs, HKL kl)
{
    char lbuf[20];

    GetLocaleInfo(LOWORD(kl), LOCALE_IDEFAULTANSICODEPAGE,
                  lbuf, sizeof(lbuf));

    wgs->kbd_codepage = atoi(lbuf);
}

static void click(WinGuiSeat *wgs, Mouse_Button b, int x, int y,
                  bool shift, bool ctrl, bool alt)
{
    int thistime = GetMessageTime();

    if (wgs->send_raw_mouse &&
        !(shift && conf_get_bool(wgs->conf, CONF_mouse_override))) {
        wgs->lastbtn = MBT_NOTHING;
        term_mouse(wgs->term, b, translate_button(wgs, b), MA_CLICK,
                   x, y, shift, ctrl, alt);
        return;
    }

    if (wgs->lastbtn == b && thistime - wgs->lasttime < wgs->dbltime) {
        wgs->lastact = (wgs->lastact == MA_CLICK ? MA_2CLK :
                   wgs->lastact == MA_2CLK ? MA_3CLK :
                   wgs->lastact == MA_3CLK ? MA_CLICK : MA_NOTHING);
    } else {
        wgs->lastbtn = b;
        wgs->lastact = MA_CLICK;
    }
    if (wgs->lastact != MA_NOTHING)
        term_mouse(wgs->term, b, translate_button(wgs, b), wgs->lastact,
                   x, y, shift, ctrl, alt);
    wgs->lasttime = thistime;
}

/*
 * Translate a raw mouse button designation (LEFT, MIDDLE, RIGHT)
 * into a cooked one (SELECT, EXTEND, PASTE).
 */
static Mouse_Button translate_button(WinGuiSeat *wgs, Mouse_Button button)
{
    if (button == MBT_LEFT)
        return MBT_SELECT;
    if (button == MBT_MIDDLE)
        return conf_get_int(wgs->conf, CONF_mouse_is_xterm) == MOUSE_XTERM ?
            MBT_PASTE : MBT_EXTEND;
    if (button == MBT_RIGHT)
        return conf_get_int(wgs->conf, CONF_mouse_is_xterm) == MOUSE_XTERM ?
            MBT_EXTEND : MBT_PASTE;
    return 0;                          /* shouldn't happen */
}

static void show_mouseptr(WinGuiSeat *wgs, bool show)
{
    /* NB that the counter in ShowCursor() is also frobbed by
     * update_mouse_pointer() */
    static bool cursor_visible = true;
    if (wgs) {
        if (!conf_get_bool(wgs->conf, CONF_hide_mouseptr))
            show = true; /* hiding mouse pointer disabled in Conf */
    } else {
        /*
         * You can pass wgs==NULL if you want to _show_ the pointer
         * rather than hiding it, because that's never disallowed.
         */
        assert(show);
    }
    if (cursor_visible && !show)
        ShowCursor(false);
    else if (!cursor_visible && show)
        ShowCursor(true);
    cursor_visible = show;
}

static bool is_alt_pressed(void)
{
    BYTE keystate[256];
    int r = GetKeyboardState(keystate);
    if (!r)
        return false;
    if (keystate[VK_MENU] & 0x80)
        return true;
    if (keystate[VK_RMENU] & 0x80)
        return true;
    return false;
}

static void exit_callback(void *vctx)
{
    WinGuiSeat *wgs = (WinGuiSeat *)vctx;
    int exitcode, close_on_exit;

    if (!wgs->session_closed &&
        (exitcode = backend_exitcode(wgs->backend)) >= 0) {
        /* KiTTY: event 201; INT_MAX is a fatal error, reported by
         * win_seat_connection_fatal with its message */
        if (exitcode != INT_MAX)
            kitty_wev_session_close("closed", "", exitcode);
        close_on_exit = conf_get_int(wgs->conf, CONF_close_on_exit);
        /* Abnormal exits will already have set session_closed and taken
         * appropriate action. */
        bool coe_close = (close_on_exit == FORCE_ON ||
                          (close_on_exit == AUTO && exitcode != INT_MAX));
#ifdef MOD_PERSO
        /* KiTTY: a Local session's program is a clean exit only with exit
         * code 0. Any other code leaves the window up with the exit line
         * below. wsl.exe ends with 1 when WSL is stopped under it: the
         * window used to vanish as if the user had typed exit. */
        if (close_on_exit == AUTO && exitcode != 0 &&
            kitty_session_is_local(wgs->conf))
            coe_close = false;
        /* KiTTY: not while the Event Log is open - see kitty_eventlog_is_open().
         * Say so in the log itself, which is the window the user is reading. */
        if (coe_close && kitty_eventlog_is_open()) {
            coe_close = false;
            kitty_coe_pending_exit = 0;   /* close once the log is dismissed */
            logevent(wgs->logctx, KT_TWIN_LOG_ENDED_LOG_OPEN);
        }
#endif
        if (coe_close) {
#ifdef MOD_PERSO
            /* KiTTY: the session ended (e.g. Ctrl+D / remote logout) and we're
             * about to close. This path uses PostQuitMessage, which does NOT
             * generate WM_DESTROY, so the position must be saved here too -- else
             * "remember window position" never records a window closed this way. */
            kitty_on_window_closing(wgs, wgs->term_hwnd);
            kitty_post_quit(wgs->term_hwnd, 0);   /* may run inside a menu loop */
#else
            PostQuitMessage(0);
#endif
        } else {
            queue_toplevel_callback(close_session, wgs);
            wgs->session_closed = true;
#ifdef MOD_PERSO
            kitty_winprop_closed(wgs->term_hwnd, true);   /* the launcher's "(disconnected)" */
#endif
            /* exitcode == INT_MAX indicates that the connection was closed
             * by a fatal error, so an error box will be coming our way and
             * we should not generate this informational one. */
            if (exitcode != INT_MAX) {
                show_mouseptr(wgs, true);
#ifdef MOD_PERSO
                /* KiTTY (upstream cyd01/KiTTY #548): print the informational close INLINE instead of a
                 * modal box that traps the window (which stays open in this
                 * branch). */
                /* A Local session: the program ended, with its exit code;
                 * no remote host was involved. */
                bool local = kitty_session_is_local(wgs->conf);
                if (local) {
                    /* the Terminal Window's Event Log too */
                    char *ev = dupprintf(KT_TWIN_PROCESS_EXITED_FMT, exitcode);
                    logevent(wgs->logctx, ev);
                    sfree(ev);
                }
                if (!GetModalErrorsFlag() && wgs->term) {
                    char *line = local ?
                        dupprintf(KT_TWIN_PROCESS_EXITED_INLINE,
                                  kitty_product_name(), exitcode) :
                        dupprintf(KT_TWIN_CLOSED_BY_HOST_INLINE,
                                  kitty_product_name());
                    term_data(wgs->term, line, strlen(line));
                    sfree(line);
                } else if (local) {
                    char *text = dupprintf(KT_TWIN_PROCESS_EXITED_FMT, exitcode);
                    kitty_info_box(wgs->term_hwnd, kitty_product_name(),
                                   text, NULL);
                    sfree(text);
                } else
#endif
                kitty_info_box(wgs->term_hwnd, kitty_product_name(),
                               "Connection closed by remote host", NULL);
            }
        }
    }
}

static void win_seat_notify_remote_exit(Seat *seat)
{
    WinGuiSeat *wgs = container_of(seat, WinGuiSeat, seat);
    queue_toplevel_callback(exit_callback, wgs);
}

static void conf_cache_data(WinGuiSeat *wgs)
{
    /* Cache some items from conf to speed lookups in very hot code */
    wgs->cursor_type = conf_get_int(wgs->conf, CONF_cursor_type);
    wgs->vtmode = conf_get_int(wgs->conf, CONF_vtmode);
}

static const int clips_system[] = { CLIP_SYSTEM };


static void wm_size_resize_term(WinGuiSeat *wgs, LPARAM lParam)
{
    int width = LOWORD(lParam);
    int height = HIWORD(lParam);
    int border_size = conf_get_int(wgs->conf, CONF_window_border);

    int w = (text_width_of(wgs, width) - border_size*2) / wgs->font_width;
    int h = (height - border_size*2) / wgs->font_height;

    if (w < 1) w = 1;
    if (h < 1) h = 1;

    if (wgs->resizing) {
        /*
         * If we're in the middle of an interactive resize, we don't
         * call term_size. This means that, firstly, the user can drag
         * the size back and forth indecisively without wiping out any
         * actual terminal contents, and secondly, the Terminal
         * doesn't call back->size in turn for each increment of the
         * resizing drag, so we don't spam the server with huge
         * numbers of resize events.
         */
        wgs->need_backend_resize = true;
#ifdef MOD_PERSO
        /* KiTTY: once the frame rests RESIZE_REST_MS the terminal takes the
         * size after all (TIMER_RESIZEREST), the lines re-wrapped and the
         * server told - one resize per rest, not one per mouse step - so
         * the drag shows what the size will look like. */
        SetTimer(wgs->term_hwnd, TIMER_RESIZEREST, RESIZE_REST_MS, NULL);
#endif
    } else {
        term_size(wgs->term, h, w,
                  conf_get_int(wgs->conf, CONF_savelines));
    }
    conf_set_int(wgs->conf, CONF_height, h);
    conf_set_int(wgs->conf, CONF_width, w);
}

#ifdef MOD_PERSO
/* KiTTY Ctrl-Tab session switching: find the next/prev KiTTY window by the
 * per-window creation timestamp stored in the 8 extra window-class bytes.
 * Only windows with Ctrl+Tab switching on are candidates (the property below,
 * set in kitty_winprops_publish): a window with it off keeps Ctrl+Tab for the
 * program inside it and could not be left with the key once reached.
 * Windows of builds without the property are skipped too. */
#define KITTY_CTRLTAB_PROP L"KiTTY.ctrltab"
struct ctrl_tab_info {
    int direction;
    HWND  self;
    DWORD self_hi_date_time;
    DWORD self_lo_date_time;
    HWND  next;
    DWORD next_hi_date_time;
    DWORD next_lo_date_time;
    int   next_self;
};
static BOOL CALLBACK CtrlTabWindowProc(HWND hwnd, LPARAM lParam) {
    struct ctrl_tab_info* info = (struct ctrl_tab_info*) lParam;
    char class_name[16];
    int wndExtra;
    if (info->self != hwnd
        && (wndExtra = GetClassLong(hwnd, GCL_CBWNDEXTRA)) >= 8
        && GetClassName(hwnd, class_name, sizeof class_name) >= 5
        && memcmp(class_name, KiTTYClassName, 5) == 0
        && GetPropW(hwnd, KITTY_CTRLTAB_PROP) != NULL) {
        DWORD hwnd_hi_date_time = GetWindowLong(hwnd, wndExtra - 8);
        DWORD hwnd_lo_date_time = GetWindowLong(hwnd, wndExtra - 4);
        int hwnd_self, hwnd_next;
        hwnd_self = hwnd_hi_date_time - info->self_hi_date_time;
        if (hwnd_self == 0) hwnd_self = hwnd_lo_date_time - info->self_lo_date_time;
        hwnd_self *= info->direction;
        hwnd_next = hwnd_hi_date_time - info->next_hi_date_time;
        if (hwnd_next == 0) hwnd_next = hwnd_lo_date_time - info->next_lo_date_time;
        hwnd_next *= info->direction;
        if (((hwnd_self > 0) && (hwnd_next < 0))
            || (((hwnd_self > 0) || (hwnd_next < 0)) && (info->next_self <= 0))) {
            info->next = hwnd;
            info->next_hi_date_time = hwnd_hi_date_time;
            info->next_lo_date_time = hwnd_lo_date_time;
            info->next_self = hwnd_self;
        }
    }
    return TRUE;
}
#endif

#ifdef MOD_PERSO
/*
 * KiTTY: the exit confirmation is modeless. A modal box stopped the session
 * it asks about - no output, no keepalive answered, a server's close unseen -
 * for as long as it stood. One at a time per window; the answer arrives in
 * kitty_close_answer, and Yes closes from a top-level callback, outside the
 * box's own message. Where no modeless box can be made, the modal one is
 * asked as before.
 */
extern HWND kitty_confirm_modeless_yes(HWND owner, const char *caption,
                                       const char *text, int front,
                                       void (*done)(int yes, void *ctx),
                                       void *ctx);
static HWND kitty_close_box = NULL;
static bool kitty_close_box_group = false;   /* leads a group (TIMER_CLOSEGROUP) */

static void kitty_close_go(void *vctx)
{
    WinGuiSeat *wgs = (WinGuiSeat *)vctx;
    if (!wgs->term_hwnd || !IsWindow(wgs->term_hwnd))
        return;
    kitty_window_leaving(wgs->term_hwnd);
    DestroyWindow(wgs->term_hwnd);
}

static void kitty_close_answer(int yes, void *vctx)
{
    bool group = kitty_close_box_group;
    kitty_close_box = NULL;
    kitty_close_box_group = false;
    if (group)
        kitty_closegroup_answer(yes);
    if (yes)
        queue_toplevel_callback(kitty_close_go, vctx);
}

/* Ask modeless; false: no box made (the caller asks modal). */
static bool kitty_close_ask(WinGuiSeat *wgs, const char *title,
                            const char *msg, bool group)
{
    HWND box = kitty_confirm_modeless_yes(wgs->term_hwnd, title, msg,
                                          group ? 1 : 0, kitty_close_answer,
                                          wgs);
    if (!box)
        return false;
    kitty_close_box = box;
    kitty_close_box_group = group;
    return true;
}

/*
 * KiTTY: what the user starts from the terminal runs beside the session -
 * the pickers on a thread of their own (kitty_pick_async), the questions
 * modeless. A modal box or a common dialog on this thread runs a message
 * loop of its own that serves no network events, and the session stood
 * still for as long as it was open. The answers come back here with the
 * window, not the seat: the window may have gone in the meantime.
 */
static WinGuiSeat *kitty_wgs_of(HWND hwnd)
{
    return (hwnd && IsWindow(hwnd)) ?
        (WinGuiSeat *)GetWindowLongPtr(hwnd, GWLP_USERDATA) : NULL;
}

/* 1 while the terminal window's connection is open (kitty_shortcuts.c: the
 * Restart Session key then goes on to the server) */
int kitty_window_session_live(HWND hwnd)
{
    WinGuiSeat *wgs = kitty_wgs_of(hwnd);
    return wgs && wgs->backend != NULL;
}

/* Run script file (RuTTY, IDM_RUNSCRIPTFILE): the script is sent once a file
 * has been picked. One picker at a time. */
static void *kitty_script_pick = NULL;

static void kitty_script_picked(void *ctx, const char *path)
{
    WinGuiSeat *wgs = kitty_wgs_of((HWND)ctx);
    kitty_script_pick = NULL;
    if (path && wgs && wgs->backend) {
        /* a script started meanwhile: refused with an Event Log line */
        Filename *sf = filename_from_str(path);
        kitty_script_send_file(wgs->conf, wgs->backend, sf,
                               wgs->logctx, wgs->term_hwnd);
        filename_free(sf);
    }
}

/* [KiTTY] pastesize: the question before a large paste, modeless. It holds
 * the text; Yes pastes it into the session as it is then, anything else
 * drops it. One question at a time: a second large paste brings the open
 * one to the front and is dropped. */
typedef struct { HWND hwnd; wchar_t *text; size_t len; } kitty_paste_ask_t;
static HWND kitty_paste_box = NULL;

static void kitty_paste_answer(int yes, void *ctx)
{
    kitty_paste_ask_t *pa = (kitty_paste_ask_t *)ctx;
    WinGuiSeat *wgs = kitty_wgs_of(pa->hwnd);
    kitty_paste_box = NULL;
    if (yes && wgs && wgs->term)
        term_do_paste(wgs->term, pa->text, pa->len);
    smemclr(pa->text, pa->len * sizeof(wchar_t));
    sfree(pa->text);
    sfree(pa);
}

/* The clipboard balloon's click: "block this server's clipboard writes?",
 * modeless. Yes blocks them, No opens the Event Log, as before. One question
 * at a time. */
static HWND kitty_clipblock_box = NULL;

static void kitty_clipblock_apply(WinGuiSeat *wgs)
{
    if (wgs->term)
        wgs->term->osc52_allowed = OSC52_CLIPBOARD_DENY;
    /* the live Conf too, so Change Settings shows the truth and
     * far2l's own policy is not left at something else */
    conf_set_int(wgs->conf, CONF_osc52_clipboard, OSC52_CLIPBOARD_DENY);
    if (wgs->term)
        wgs->term->clip_allowed = 0;
#ifdef MOD_FAR2L
    /* and a far2l box that is open closes as refused */
    if (wgs->term)
        term_far2l_block(wgs->term);
#endif
    conf_set_int(wgs->conf, CONF_shared_clipboard, SHARED_CLIPBOARD_DISABLED);
    logevent(wgs->logctx, KT_TWIN_LOG_CLIP_WRITES_BLOCKED);
}

static void kitty_clipblock_answer(int yes, void *ctx)
{
    HWND hwnd = (HWND)ctx;
    WinGuiSeat *wgs = kitty_wgs_of(hwnd);
    kitty_clipblock_box = NULL;
    if (!wgs)
        return;
    if (yes)
        kitty_clipblock_apply(wgs);
    else if (IsWindowVisible(hwnd))     /* not the window closing under it */
        showeventlog(hwnd);
}
#endif

#ifdef MOD_PERSO
/*
 * KiTTY: weakcrypto=refuse, Change Settings' Apply (kitty_config_session.c
 * kitty_reconf_apply_check). New Kex, Cipher or MAC lists with no common
 * algorithm with the server above the "warn below here" entry: the key
 * exchange Apply starts ends the session. Confirmation first, No the default.
 * The box runs inside the pumped Change Settings box: the session keeps
 * running. No: Change Settings stays open, nothing applied.
 */
extern bool (*kitty_reconf_apply_check)(Conf *conf);
static WinGuiSeat *kitty_reconf_check_wgs = NULL;

static bool kitty_refuse_apply_check(Conf *conf)
{
    WinGuiSeat *wgs = kitty_reconf_check_wgs;
    char *kind, *msg;
    int yes;

    if (!wgs || !wgs->backend)
        return true;
    kind = ssh_kitty_refuse_rekey_conflict(wgs->backend, conf);
    if (!kind)
        return true;
    msg = dupprintf(KT_WEAKCRYPTO_REKEY_CONFIRM, kind);
    yes = kitty_confirm_box(NULL, KT_WEAKCRYPTO_REKEY_TITLE, msg,
                            KT_WEAKCRYPTO_REKEY_WARN);
    sfree(msg);
    sfree(kind);
    return yes != 0;
}
#endif

static LRESULT CALLBACK WndProc(HWND hwnd, UINT message,
                                WPARAM wParam, LPARAM lParam)
{
    HDC hdc;
    int resize_action;
    WinGuiSeat *wgs = (WinGuiSeat *)GetWindowLongPtr(hwnd, GWLP_USERDATA);

#ifdef MOD_PERSO
    /* KiTTY: a renderer=d2dcomp window being destroyed to be made again
     * (WinMain): none of this program's handling, no PostQuitMessage */
    if (kitty_win_recreating)
        return sw_DefWindowProc(hwnd, message, wParam, lParam);
    {
        LRESULT sbr = 0;
        if (wgs && wgs->comp_window &&
            kitty_sb_mouse(wgs, hwnd, message, wParam, lParam, &sbr))
            return sbr;
    }
#endif

#if defined(MOD_PERSO) && defined(KITTY_TEST_BUILD_LABEL)
    {
        static int on = -1;            /* hknet/KiTTY#88: KITTY_TEST_D2D_REPAIR=1 */
        if (on < 0)
            on = kitty_test_repair_on() ? 1 : 0;
        if (on)
            kitty_test88_event(wgs, hwnd, message, wParam, lParam);
    }
#endif
#ifdef MOD_PERSO
    /* KiTTY, hknet/KiTTY#88: a display mode or work area change - the
     * repair (kitty_d2d_display_repair) is posted, so it runs after Windows
     * has handled the change, once per change */
    if (message == WM_DISPLAYCHANGE ||
        (message == WM_SETTINGCHANGE && wParam == SPI_SETWORKAREA))
        PostMessage(hwnd, WM_KITTY_D2D_DISPLAY_REPAIR, 0, 0);
    /* KiTTY: the taskbar button was (re)created - Explorer restarted - so a
     * host's taskbar progress (OSC 9;4) goes back on it. A registered
     * message, so it cannot be a case label; it carries on to the default. */
    kitty_hostnotify_taskbar_message(message);
#endif
    switch (message) {
      case WM_CREATE:
        break;
#ifdef MOD_PERSO
      case WM_DROPFILES:
        /* KiTTY: a file was dropped on the terminal -> kscp upload. Shift
         * held at the drop types the remote paths once it succeeds. */
        OnDropFiles(hwnd, (HDROP)wParam,
                    (GetKeyState(VK_SHIFT) & 0x8000) != 0);
        return 0;
      case MYWM_NOTIFYICON:
        /* systray icon clicked -> restore the window sent to the tray */
        if (lParam == WM_LBUTTONUP || lParam == WM_RBUTTONUP ||
            lParam == WM_LBUTTONDBLCLK)
            RestoreFromTray(hwnd);
        return 0;
      case WM_TIMER:
#ifdef MOD_PERSO
        if ((UINT_PTR)wParam == TIMER_COPYALL_LOG ||
            (UINT_PTR)wParam == TIMER_COPYALL_LOG + 1) {
            kitty_copyall_log_timer(wgs, (int)((UINT_PTR)wParam -
                                               TIMER_COPYALL_LOG));
            return 0;
        }
        if ((UINT_PTR)wParam == TIMER_MODALPUMP) {
            kitty_modal_pump();        /* inside a modal loop */
            /* started for another window's move or scroll
             * (kitty_movesize_hookproc): that window gets no message here
             * when its loop ends, so the pump checks with GetGUIThreadInfo
             * whether the thread is still in one. A scroll loop holds the
             * mouse capture for that window or its scroll bar control. */
            if (kitty_other_move_hwnd && !kitty_in_menu_loop &&
                !kitty_in_move_loop) {
                GUITHREADINFO gti;
#ifdef KITTY_TEST_BUILD_LABEL
                /* for the move-loop harness: pump ticks for another window */
                SetPropA(hwnd, "KiTTY.test.otherpump", (HANDLE)((ULONG_PTR)
                         GetPropA(hwnd, "KiTTY.test.otherpump") + 1));
#endif
                memset(&gti, 0, sizeof(gti));
                gti.cbSize = sizeof(gti);
                if (!GetGUIThreadInfo(GetCurrentThreadId(), &gti) ||
                    (!(gti.flags & (GUI_INMOVESIZE | GUI_INMENUMODE)) &&
                     !(gti.hwndCapture &&
                       (gti.hwndCapture == kitty_other_move_hwnd ||
                        IsChild(kitty_other_move_hwnd, gti.hwndCapture))))) {
                    kitty_other_move_hwnd = NULL;
                    KillTimer(hwnd, TIMER_MODALPUMP);
                }
            }
            return 0;
        }
        if ((UINT_PTR)wParam == TIMER_RESIZEREST) {
            KillTimer(hwnd, TIMER_RESIZEREST);
            if (wgs && wgs->resizing && wgs->need_backend_resize) {
                wgs->need_backend_resize = false;
                term_size(wgs->term, conf_get_int(wgs->conf, CONF_height),
                          conf_get_int(wgs->conf, CONF_width),
                          conf_get_int(wgs->conf, CONF_savelines));
                InvalidateRect(hwnd, NULL, true);
            }
            return 0;
        }
        if ((UINT_PTR)wParam == TIMER_CLIPACTIVITY) {
            /* The clipboard activity marker has run its few seconds. Take it
             * down: refreshing the title re-reads term_clipboard_activity(),
             * which has now lapsed, so both the icon and the tint are removed. */
            KillTimer(hwnd, TIMER_CLIPACTIVITY);
            kitty_refresh_title();
            if (wgs && wgs->term)
                kitty_osc52_state_changed(wgs->term);
            return 0;
        }
        if ((UINT_PTR)wParam == TIMER_EMBEDFILL) {
            /* #554: keep the embedded child filling the host's client area. */
            if (KITTY_EMBEDDED() && IsWindow(kitty_hwnd_parent)) {
                RECT prc, wr;
                if (GetClientRect(kitty_hwnd_parent, &prc) &&
                    prc.right > 0 && prc.bottom > 0 &&
                    GetWindowRect(hwnd, &wr)) {
                    /* our current size (child origin is 0,0 in the parent) */
                    int cw = wr.right - wr.left, ch = wr.bottom - wr.top;
                    if (cw != prc.right || ch != prc.bottom)
                        MoveWindow(hwnd, 0, 0, prc.right, prc.bottom, TRUE);
                }
            } else {
                KillTimer(hwnd, TIMER_EMBEDFILL);
            }
            return 0;
        }
        if ((UINT_PTR)wParam == TIMER_SENDTOTRAY) {
            /* Repeating tick: hide to the tray as soon as the session is up.
             * ever_authenticated is set post-auth for SSH and on connect for
             * every other backend, so we never hide a window that is still
             * showing a host-key/password prompt or an error. If the session
             * never gets there, the timer just keeps ticking and the window
             * stays where the user can see it. AutoSendToTray is deliberately
             * left set: from now on a manual minimise goes to the tray too,
             * which is the rest of what this option means. */
            if (wgs && wgs->backend && wgs->ever_authenticated) {
                KillTimer(hwnd, TIMER_SENDTOTRAY);
                kitty_send_to_tray(hwnd);
            }
            return 0;
        }
        if ((UINT_PTR)wParam == TIMER_CLOSEGROUP) {
            /* One confirmation for windows closed together (WM_CLOSE,
             * kitty_bridge.c kitty_closegroup_*). */
            int count = 1, yes;
            char *title, *msg, *additional = NULL;
            switch (kitty_closegroup_poll(hwnd, &count)) {
              case KCG_CLOSE:
                kitty_window_leaving(hwnd);
                DestroyWindow(hwnd);
                return 0;
              case KCG_SHOWBOX:
                break;
              default:                           /* KCG_WAIT, KCG_STAY */
                return 0;
            }
            if (wgs->session_closed) {             /* ended while it waited */
                kitty_closegroup_answer(1);
                kitty_window_leaving(hwnd);
                DestroyWindow(hwnd);
                return 0;
            }
            title = dupprintf("%s Exit Confirmation", KT_CAP_KITTYPP);
            if (count > 1)
                msg = dupprintf(KT_CLOSE_GROUP_CONFIRM, count);
            else {
                if (wgs->backend && wgs->backend->vt->close_warn_text)
                    additional = wgs->backend->vt->close_warn_text(wgs->backend);
                msg = dupprintf("Are you sure you want to close this session?%s%s",
                                additional ? "\n" : "",
                                additional ? additional : "");
            }
            /* Raised from a timer, not from the click: the box is put on top
             * of every window, or it could open unseen behind others. The
             * windows of the group allowed this process the foreground when
             * they joined (kitty_closegroup_request). */
            SetForegroundWindow(hwnd);
            if (kitty_close_ask(wgs, title, msg, true)) {
                sfree(title);              /* answered in kitty_close_answer */
                sfree(msg);
                sfree(additional);
                return 0;
            }
            yes = kitty_confirm_box_yes_front(hwnd, title, msg, NULL);
            kitty_closegroup_answer(yes);
            sfree(title);
            sfree(msg);
            sfree(additional);
            if (yes) {
                kitty_window_leaving(hwnd);
                DestroyWindow(hwnd);
            }
            return 0;
        }
#ifdef MOD_LAUNCHER
        if ((UINT_PTR)wParam == TIMER_LAUNCHERWATCH) {
            /* See launcher_watch_set. Shown again by other means (another
             * launcher's Unhide all): nothing left to watch. */
            DWORD pid = 0;
            if (launcher_hider != NULL)
                GetWindowThreadProcessId(launcher_hider, &pid);
            if (IsWindowVisible(hwnd)) {
                KillTimer(hwnd, TIMER_LAUNCHERWATCH);
                launcher_hider = NULL;
            } else if (launcher_hider == NULL || !IsWindow(launcher_hider) ||
                       pid != launcher_hider_pid) {
                if (++launcher_gone_for >= launcher_unhide_after) {
                    KillTimer(hwnd, TIMER_LAUNCHERWATCH);
                    launcher_hider = NULL;
                    kitty_launcher_unhide(hwnd);
                }
            }
            return 0;
        }
#endif
#endif
        if ((UINT_PTR)wParam == TIMER_SENDQ) {
            kitty_sendq_tick(hwnd);   /* the typing queue (kitty_broadcast.c) */
            return 0;
        }
        if ((UINT_PTR)wParam == TIMER_AUTOCOMMAND) {
            KillTimer(hwnd, TIMER_AUTOCOMMAND);
            if (kitty_autocommand_tick(hwnd))
                SetTimer(hwnd, TIMER_AUTOCOMMAND,
                         autocommand_delay > 0 ? autocommand_delay : 5, NULL);
            return 0;
        }
        if ((UINT_PTR)wParam == TIMER_ANTIIDLE) {
            /* Repeating, and left armed: the period already IS the configured
             * interval, so every tick sends. No counter (see where it is set). */
            kitty_antiidle_tick(hwnd);
            return 0;
        }
        if ((UINT_PTR)wParam == TIMER_SCRIPT) {
            KillTimer(hwnd, TIMER_SCRIPT);
            /*
             * KiTTY has two scripting engines and they must not run at once.
             * Both watch the same incoming data in win_seat_output and both
             * send, with nothing between them, so each would end up reacting to
             * output the other caused.
             *
             * They are SEQUENCED rather than one being switched off, because the
             * two do different jobs and the order is obvious: the login script
             * answers the prompts that get you in, and the rutty script sends a
             * file once you are in. So rutty waits while the login script still
             * has entries left, and starts when it has run out.
             *
             * Bounded, because a login script whose prompt never arrives would
             * otherwise hold rutty off for ever. After the cap, rutty starts
             * anyway and says so - a script that was going to be sent should not
             * be silently dropped because another one is stuck.
             */
            if (ScriptFileContent != NULL && ScriptFileContent[0]) {
                if (++wgs->script_defer_ticks <= 40) {          /* ~60s */
                    if (wgs->script_defer_ticks == 1)
                        lp_eventlog(&wgs->logpolicy,
                            KT_TWIN_LOG_RUTTY_WAITING);
                    SetTimer(hwnd, TIMER_SCRIPT, 1500, NULL);
                    return 0;
                }
                lp_eventlog(&wgs->logpolicy,
                    KT_TWIN_LOG_RUTTY_STARTING);
            }
            /* This tick takes over the start (normally the exhaustion hook in
             * win_seat_output gets there first and this timer is disarmed);
             * either way the hook must not fire again afterwards. */
            wgs->script_deferred = false;
            if (wgs->backend) {
                Filename *sf = conf_get_filename(wgs->conf, CONF_scriptfile);
                kitty_script_send_file(wgs->conf, wgs->backend, sf,
                                       wgs->logctx, wgs->term_hwnd);
            }
            return 0;
        }
#ifdef MOD_BACKGROUNDIMAGE
        if ((UINT_PTR)wParam == TIMER_SLIDEBG_WIN) {
            /* periodic: advance the slideshow image and repaint (no KillTimer). */
            if (GetBackgroundImageFlag()) {
                NextBgImage(hwnd);
                InvalidateRect(hwnd, NULL, TRUE);
            }
            return 0;
        }
#endif
        if ((UINT_PTR)wParam == TIMER_LOGROTATION) {
            /* KiTTY: a check of the rotation: a new log file when the
             * name changed and N s have passed (logging.c) - the next write
             * reopens it under the freshly substituted name. */
            if (wgs && wgs->logctx)
                logfile_rotation_tick(wgs->logctx,
                    conf_get_int(wgs->conf, CONF_logtimerotation));
            return 0;
        }
#ifdef MOD_RECONNECT
        if ((UINT_PTR)wParam == TIMER_RECONNECT) {
            KillTimer(hwnd, TIMER_RECONNECT);
            if (wgs && !wgs->backend) {
                lp_eventlog(&wgs->logpolicy,
                            KT_TWIN_LOG_NO_BACKEND_RECONNECT);
                PostMessage(hwnd, WM_COMMAND, IDM_RESTART, 0);
            }
            return 0;
        }
        /* hknet/KiTTY#66: a locked agent key - queried locally, never the
         * server: still locked, query again in 5 s; usable, one attempt;
         * gone (or no agent), stop and report it */
        if ((UINT_PTR)wParam == TIMER_RECONNECT_WAIT) {
            KillTimer(hwnd, TIMER_RECONNECT_WAIT);
            if (wgs && !wgs->backend) {
                int locked = kitty_reconnect_key_locked();
                if (locked > 0) {
                    SetTimer(hwnd, TIMER_RECONNECT_WAIT, 5000, NULL);
                } else if (locked == 0) {
                    lp_eventlog(&wgs->logpolicy, KT_RC_LOG_UNLOCKED);
                    PostMessage(hwnd, WM_COMMAND, IDM_RESTART, 0);
                } else {
                    lp_eventlog(&wgs->logpolicy, KT_RC_LOG_KEYGONE);
                    if (wgs->term)
                        kitty_term_print_inline_error(wgs->term,
                                                      KT_RC_LOG_KEYGONE, 1);
                }
            }
            return 0;
        }
#endif
        break;
#endif
#ifdef MOD_RECONNECT
      case WM_POWERBROADCAST:
        if (wgs && GetAutoreconnectFlag()
            && conf_get_int(wgs->conf, CONF_wakeup_reconnect)
            && wgs->ever_authenticated
            /* a Local program is neither closed at suspend nor restarted
             * at resume */
            && !kitty_session_is_local(wgs->conf)) {
            switch (wParam) {
              case PBT_APMRESUMESUSPEND:
              case PBT_APMRESUMEAUTOMATIC:
              case PBT_APMRESUMECRITICAL:
              case PBT_APMQUERYSUSPENDFAILED:
                if (wgs->session_closed && !wgs->backend) {
                    lp_eventlog(&wgs->logpolicy,
                                KT_TWIN_LOG_WAKEUP_RECONNECT);
                    SetTimer(wgs->term_hwnd, TIMER_RECONNECT,
                             GetReconnectDelay()*1000, NULL);
                }
                break;
              case PBT_APMSUSPEND:
                if (!wgs->session_closed && wgs->backend) {
                    lp_eventlog(&wgs->logpolicy,
                                KT_TWIN_LOG_SUSPEND_DISCONNECT);
                    wgs->session_closed = true;
#ifdef MOD_PERSO
                    kitty_winprop_closed(wgs->term_hwnd, true);   /* the launcher's "(disconnected)" */
#endif
                    queue_toplevel_callback(close_session, wgs);
                }
                break;
            }
        }
        break;
#endif
#ifdef MOD_PERSO
      case WM_QUERYENDSESSION:
        /* KiTTY: consent to a Windows logoff/shutdown or an MSI Restart
         * Manager shutdown. (DefWindowProc already returns TRUE here, but be
         * explicit - the real teardown happens in WM_ENDSESSION.) */
        return true;
      case WM_ENDSESSION:
        if (wParam) {
            /* The session really is ending (logoff / shutdown / an in-place
             * MSI upgrade driven by the Restart Manager). Tear THIS window
             * down promptly and unconditionally - deliberately NOT through the
             * WM_CLOSE "Are you sure you want to close this session?" prompt,
             * which would block the end-session until Windows/RM times out and
             * FORCE-terminates us. Exiting cleanly here (WM_DESTROY saves the
             * window placement, then PostQuitMessage) is what lets the Restart
             * Manager bring a registered session back after the upgrade. */
            DestroyWindow(hwnd);
        }
        return 0;
#endif
      case WM_CLOSE: {
        char *title, *msg, *additional = NULL;
#ifdef MOD_PERSO
        /* KiTTY: Change Settings is open (the session runs behind it, so this
         * can arrive): the box goes first, as a Cancel, and this close is
         * done again once it has gone - the box still uses this window's
         * settings until then. */
        if (wgs->reconfiguring) {
            HWND box = kitty_reconf_box();
            kitty_close_after_reconf = true;
            if (box)
                PostMessage(box, WM_CLOSE, 0, 0);
            return 0;
        }
#endif
#ifdef MOD_PERSO
        /*
         * KiTTY: this session may not be closed by the user.
         *
         * Greying SC_CLOSE takes care of the X and Alt+F4, but NOT of the
         * taskbar's own "Close window", which posts WM_CLOSE straight here and
         * would otherwise walk past a disabled menu item as though it were not
         * there. This is the point of the setting for an embedded or kiosk
         * KiTTY, so it has to hold from every direction.
         *
         * Only WM_CLOSE. A Windows shutdown or logoff arrives as
         * WM_QUERYENDSESSION and is deliberately left alone - refusing to close
         * for a user is a feature, refusing to close for the operating system is
         * a hung machine at shutdown. A session that ends on its own still ends:
         * this blocks the request to close, not the closing.
         */
        if (!conf_get_bool(wgs->conf, CONF_window_closable) &&
            !wgs->session_closed) {
            MessageBeep(MB_ICONWARNING);
            return 0;
        }
#endif
        show_mouseptr(wgs, true);
#ifdef MOD_PERSO
        /* KiTTY: the exit confirmation is already up (kitty_close_ask): a
         * second close request only brings it forward */
        if (kitty_close_box && IsWindow(kitty_close_box)) {
            SetForegroundWindow(kitty_close_box);
            return 0;
        }
        /* KiTTY: windows closed together (the taskbar's "Close all windows")
         * share one confirmation: this one joins or leads a group and the
         * answer arrives by TIMER_CLOSEGROUP (kitty_bridge.c). */
        if (!wgs->session_closed &&
            conf_get_bool(wgs->conf, CONF_warn_on_close) &&
            kitty_closegroup_request(hwnd))
            return 0;
        /* KiTTY: the product name in the title. */
        title = dupprintf("%s Exit Confirmation", KT_CAP_KITTYPP);
#else
        title = dupprintf("%s Exit Confirmation", appname);
#endif
        if (wgs->backend && wgs->backend->vt->close_warn_text) {
            additional = wgs->backend->vt->close_warn_text(wgs->backend);
        }
        msg = dupprintf("Are you sure you want to close this session?%s%s",
                        additional ? "\n" : "",
                        additional ? additional : "");
#ifdef MOD_PERSO
        if (!wgs->session_closed &&
            conf_get_bool(wgs->conf, CONF_warn_on_close) &&
            kitty_close_ask(wgs, title, msg, false)) {
            sfree(title);                  /* answered in kitty_close_answer */
            sfree(msg);
            sfree(additional);
            return 0;
        }
#endif
        if (wgs->session_closed ||
            !conf_get_bool(wgs->conf, CONF_warn_on_close) ||
            kitty_confirm_box_yes(hwnd, title, msg, NULL)) {
#ifdef MOD_PERSO
            /* KiTTY: while it is still in front (kitty_window_leaving) */
            kitty_window_leaving(hwnd);
#endif
            DestroyWindow(hwnd);
        }
        sfree(title);
        sfree(msg);
        sfree(additional);
        return 0;
      }
#ifdef MOD_PERSO
      case WM_COPYDATA: {
        /*
         * KiTTY: BROADCAST TO ALL WINDOWS - the receiving half.
         *
         * SendCommandAllWindows() (kitty.c) posts WM_COPYDATA with dwData==1 to
         * every window of KiTTY's class. It is reached two ways, both offered to
         * the user today:
         *     /command <text>          - "run a command or send text in ALL windows"
         *     kitty.exe -sendcmd <text>
         * The receiver was lost in the 0.85 port, so both silently did nothing:
         * the sender exited 0, DefWindowProc dropped the message, and no window
         * ever saw it. 0.76 had this case (KiTTY/0.76b_My_PuTTY/windows/window.c).
         *
         * It TYPES the text into the session (SendKeyboardPlus), exactly as 0.76
         * did - it does NOT run internal commands. Worth keeping that way:
         * routing this through InternalCommand would let any process on the
         * machine drive /delreg and friends in every open window, which is a far
         * larger thing than typing into a terminal.
         *
         * 0.76 put this case and rutty's AHK ids in an #ifdef either/or, so a
         * build with rutty silently lost the broadcast. Both are dispatched from
         * the one switch on dwData here.
         */
        PCOPYDATASTRUCT cds = (PCOPYDATASTRUCT)lParam;
        if (cds && kitty_sbridge_is_id(cds->dwData)) {
            /* The script bridge (kitty_scriptbridge.c): ids 5-10, keyed
             * with the session's script bridge key, else the
             * installation's - its own key, not the broadcast's. */
            struct kitty_sbridge_msg sm;
            const char *sbgroup = conf_get_str(wgs->conf, CONF_kitty_scriptbridge_key);
            if (!sbgroup || !*sbgroup) sbgroup = kitty_sbridge_install_key();
            sm.cds = cds;
            sm.self = hwnd;
            sm.sender = (HWND)wParam;
            sm.conf = wgs->conf;
            sm.backend = wgs->backend;
            sm.logctx = wgs->logctx;
            sm.group = sbgroup;
            sm.armed = kitty_scriptbridge_armed(wgs);
            return kitty_sbridge_copydata(&sm);
        }
        if (!cds || cds->cbData == 0 || cds->lpData == NULL)
            return 0;

        if (cds->dwData == 3) {
            /*
             * "Who is listening?" - the send console's live view (KiTTY++
             * Settings > Automation > Broadcast, kitty_config.c). Answered
             * ONLY by a window that would actually type a broadcast right
             * now: master switch on AND this session armed. Everything else
             * stays silent, exactly as it would for the broadcast itself, so
             * the list shows what a send reaches and nothing more.
             *
             * The answer goes back as a WM_COPYDATA of its own, dwData 4,
             * "<key>\0<session name>\0", to the window in wParam. The probe
             * is a SendMessage, so the asker is blocked inside it and
             * receives this reply there; nothing is posted, nothing outlives
             * the call. The key is what THIS session listens for (its own or
             * the install's), which is the value the console groups by.
             * The RETURN VALUE says the same thing without the reply - 1 =
             * would accept, 0 = would not - so an asker with no window of
             * its own (a test harness) can still tell.
             */
            HWND asker = (HWND)wParam;
            const char *mygroup, *name;
            char *reply;
            size_t glen, nlen;
            COPYDATASTRUCT out;
            if (!kitty_broadcast_default() || !kitty_broadcast_armed(wgs))
                return 0;
            if (!asker || !IsWindow(asker))
                return 1;
            mygroup = conf_get_str(wgs->conf, CONF_kitty_broadcast_key);
            if (!mygroup || !*mygroup) mygroup = kitty_broadcast_group();
            name = conf_get_str(wgs->conf, CONF_sessionname);
            if (!name) name = "";
            glen = strlen(mygroup); nlen = strlen(name);
            reply = snewn(glen + 1 + nlen + 1, char);
            memcpy(reply, mygroup, glen); reply[glen] = '\0';
            memcpy(reply + glen + 1, name, nlen); reply[glen + 1 + nlen] = '\0';
            out.dwData = 4;
            out.cbData = (DWORD)(glen + 1 + nlen + 1);
            out.lpData = reply;
            SendMessage(asker, WM_COPYDATA, (WPARAM)hwnd, (LPARAM)&out);
            sfree(reply);
            return 1;
        }

        if (cds->dwData == 1) {
            /* The pre-group format: bare text, no way to tell which install
             * sent it. Refused rather than obeyed, and SAID so - this whole
             * feature spent two releases broken precisely because it failed
             * silently. */
            logevent(wgs->logctx, KT_TWIN_LOG_BC_REFUSED_NOGROUP);
            return 0;
        }

        if (cds->dwData == 2) {
            /* "<group>\0<text>", neither part assumed NUL-terminated: it comes
             * from another process, so it is copied into a bounded buffer of
             * our own before anything looks at it. */
            size_t n = cds->cbData;
            char *buf, *text;
            const char *mygroup;
            if (n > 65536) n = 65536;
            buf = snewn(n + 2, char);
            memcpy(buf, cds->lpData, n);
            buf[n] = '\0';
            buf[n + 1] = '\0';              /* so the text half is terminated */
            text = buf + strlen(buf) + 1;
            if (text > buf + n) text = buf + n;   /* no NUL found: empty text */

            /* MASTER first: [KiTTY] sendcmdmode=no means the feature is
             * inert on this install, whatever a session says. */
            if (!kitty_broadcast_default()) {
                logevent(wgs->logctx, KT_TWIN_LOG_BC_REFUSED_DISABLED);
                sfree(buf);
                return 0;
            }
            /* The key this SESSION listens for: its own if set, else the
             * install's. A session with its own key answers only to that one. */
            mygroup = conf_get_str(wgs->conf, CONF_kitty_broadcast_key);
            if (!mygroup || !*mygroup) mygroup = kitty_broadcast_group();
            if (strcmp(buf, mygroup) != 0) {
                /* Another KiTTY install - the portable copy on a stick talking
                 * to the laptop's windows, typically. Not ours to obey. */
                char *m = dupprintf(KT_TWIN_LOG_BC_REFUSED_OTHER_INSTALL,
                                    buf, mygroup);
                logevent(wgs->logctx, m);
                sfree(m);
                sfree(buf);
                return 0;
            }
            if (!kitty_broadcast_armed(wgs)) {
                logevent(wgs->logctx, KT_TWIN_LOG_BC_REFUSED_SESSION);
                sfree(buf);
                return 0;
            }
            {
                char *m = dupprintf(KT_TWIN_LOG_BC_ACCEPTED, (int)strlen(text));
                logevent(wgs->logctx, m);
                sfree(m);
            }
            SendKeyboardPlus(hwnd, text);
            sfree(buf);
            return 1;
        }
        return 0;                      /* not ours - let the default happen */
      }
#endif
      case WM_DESTROY:
#ifdef MOD_PORTKNOCKING
        /* KiTTY: a running knock sequence must not connect a closed window */
        kitty_knock_cancel(wgs->knock);
        wgs->knock = NULL;
#endif
#ifdef MOD_PERSO
        /* KiTTY: remember this window's position (topology-keyed) for next time. */
        kitty_on_window_closing(wgs, hwnd);
        /* KiTTY: the launcher's atoms and its notice (hknet/KiTTY#54) - a
         * no-op when an earlier route already did it. */
        kitty_window_leaving(hwnd);
#endif
        show_mouseptr(wgs, true);
        PostQuitMessage(0);
        return 0;
      case WM_INITMENUPOPUP:
#ifdef MOD_PERSO
        /* Change Settings can turn a session's transparency to or from -1 while
         * the window is open; the menu was built once, so re-check it here. */
        kitty_sync_transparency_menu((HMENU)wParam, wgs->conf, IDM_TRANSPARUP,
                                     IDM_TRANSPARDOWN, IDM_FONTUP);
        /* Font Reset: only after a Font Up/Down or Ctrl+wheel step */
        EnableMenuItem((HMENU)wParam, IDM_FONTRESET, MF_BYCOMMAND |
                       (kitty_font_can_reset(wgs->conf) ? MF_ENABLED : MF_GRAYED));
        {
            /* KiTTY: the two log items. Both are dead without a log, and the
             * second one does two different jobs: with a time in the file name
             * a close-and-reopen starts a NEW file (rotate), with a fixed name
             * it can only truncate the one we have (clear). Say which. */
            HMENU mp = (HMENU)wParam;
            bool haslog = (wgs && wgs->logctx &&
                           logfile_current_file(wgs->logctx) != NULL);
            EnableMenuItem(mp, IDM_OPENLOGFILE, MF_BYCOMMAND |
                           (haslog ? MF_ENABLED : (MF_DISABLED | MF_GRAYED)));
            EnableMenuItem(mp, IDM_CLEARLOGFILE, MF_BYCOMMAND |
                           (haslog ? MF_ENABLED : (MF_DISABLED | MF_GRAYED)));
            if (haslog)
                ModifyMenu(mp, IDM_CLEARLOGFILE, MF_BYCOMMAND | MF_STRING,
                           IDM_CLEARLOGFILE,
                           logfile_name_varies(wgs->logctx) ?
                           KT_SYSMENU_NEW_LOG_FILE : KT_SYSMENU_CLEAR_LOG_FILE);
        }
        /* The external-tool entries are rebuilt every time the Tools menu
         * opens: the session decides which of the four it shows at all
         * (Connection > File-Transfer-Settings, "Tools menu"), and one whose executable
         * is not there is greyed. Both can change while the window is open
         * (Change Settings), so neither is decided when the menu is built.
         * The menu is recognised by "Port forwardings", its first entry, which
         * is always there; the block sits after the separator that follows
         * it. DELETE FIRST, THEN COMPUTE THE POSITION (see the ZModem block
         * below for why). The probe touches the disk, so only this menu
         * pays for it. */
        {
            HMENU mp = (HMENU)wParam;
            if (GetMenuState(mp, IDM_SHOWPORTFWD, MF_BYCOMMAND) != (UINT)-1) {
                bool kscp = kitty_xfer_tool_ready(0);
                bool winscp = kitty_xfer_tool_ready(1);
                int i, count, at = -1;
                char label[256];
                UINT grey = MF_DISABLED | MF_GRAYED;

                DeleteMenu(mp, IDM_WINSCP,    MF_BYCOMMAND);
                DeleteMenu(mp, IDM_FILEZILLA, MF_BYCOMMAND);
                DeleteMenu(mp, IDM_PSCP,      MF_BYCOMMAND);
                DeleteMenu(mp, IDM_GETFILE,   MF_BYCOMMAND);

                count = GetMenuItemCount(mp);
                for (i = 0; i < count; i++) {
                    if (GetMenuItemID(mp, i) == IDM_SHOWPORTFWD) {
                        at = i + 2;         /* past the separator under it */
                        break;
                    }
                }
                if (at > count)
                    at = count;
                if (at >= 0) {
                    /* The key after the tab follows the Shortcuts switch. */
                    if (kitty_xfer_tool_shown(wgs->conf, 1))
                        InsertMenu(mp, at++, MF_BYPOSITION | MF_STRING |
                                   (winscp ? MF_ENABLED : grey), IDM_WINSCP,
                                   ShortcutMenuText(KT_SYSMENU_START_WINSCP,
                                                    GetShortcutKey(IDM_WINSCP),
                                                    label, sizeof label));
                    /* FileZilla is an optional companion: its entry exists
                     * only while its executable does. */
                    if (kitty_xfer_tool_shown(wgs->conf, 2) && kitty_xfer_tool_ready(2))
                        InsertMenu(mp, at++, MF_BYPOSITION | MF_STRING | MF_ENABLED,
                                   IDM_FILEZILLA,
                                   ShortcutMenuText(KT_SYSMENU_START_FILEZILLA,
                                                    GetShortcutKey(IDM_FILEZILLA),
                                                    label, sizeof label));
                    if (kitty_xfer_tool_shown(wgs->conf, 0))
                        InsertMenu(mp, at++, MF_BYPOSITION | MF_STRING |
                                   (kscp ? MF_ENABLED : grey), IDM_PSCP,
                                   ShortcutMenuText(KT_SYSMENU_SEND_FILE_PSCP,
                                                    GetShortcutKey(IDM_PSCP),
                                                    label, sizeof label));
                    if (kitty_xfer_tool_shown(wgs->conf, 3))
                        InsertMenu(mp, at++, MF_BYPOSITION | MF_STRING |
                                   (kscp ? MF_ENABLED : grey), IDM_GETFILE,
                                   ShortcutMenuText(KT_SYSMENU_GET_FILE,
                                                    GetShortcutKey(IDM_GETFILE),
                                                    label, sizeof label));
                }
            }
        }
#ifdef MOD_ZMODEM
        if (GetZModemFlag()) {
            /*
             * The ZModem entries are rebuilt every time this menu opens, and a
             * helper that is not configured gets no entry at all. Change
             * Settings can set or clear a path while the window is open, so the
             * decision cannot be made when the menu is built.
             *
             * WARNING: DELETE FIRST, THEN COMPUTE POSITIONS. MF_BYCOMMAND deletion is
             * position-independent, but the insertion below is BY POSITION, and
             * a position taken before the deletions would be off by however
             * many rows the deletions removed.
             */
            HMENU mp = (HMENU)wParam;
            bool xfer = kitty_zmodem_active();
            /* Where rz/sz live is a property of this PC now, not of the
             * session - kitty.ini [KiTTY] rzcommand / szcommand. */
            bool has_rz = *kitty_zmodem_command(0) != '\0';
            bool has_sz = *kitty_zmodem_command(1) != '\0';
            int i, count, at = -1;

            DeleteMenu(mp, IDM_XYZSTART,  MF_BYCOMMAND);
            DeleteMenu(mp, IDM_XYZUPLOAD, MF_BYCOMMAND);
            DeleteMenu(mp, IDM_XYZABORT,  MF_BYCOMMAND);

            /* Where the block belongs: directly before the separator that
             * precedes "Print clipboard". Anchoring on a command rather than a
             * fixed index keeps this correct as the menu above it changes -
             * the script entries, for one, are conditional too. */
            count = GetMenuItemCount(mp);
            for (i = 0; i < count; i++) {
                if (GetMenuItemID(mp, i) == IDM_PRINT) {
                    at = (i > 0) ? i - 1 : 0;   /* before that separator */
                    break;
                }
            }
            if (at >= 0 && (has_rz || has_sz)) {
                if (has_rz)
                    InsertMenu(mp, at++, MF_BYPOSITION | MF_STRING |
                               (xfer ? (MF_DISABLED | MF_GRAYED) : MF_ENABLED),
                               IDM_XYZSTART, KT_SYSMENU_ZMODEM_RECEIVE);
                if (has_sz)
                    InsertMenu(mp, at++, MF_BYPOSITION | MF_STRING |
                               (xfer ? (MF_DISABLED | MF_GRAYED) : MF_ENABLED),
                               IDM_XYZUPLOAD, KT_SYSMENU_ZMODEM_UPLOAD);
                /* Abort belongs with them, and is live only during a transfer. */
                InsertMenu(mp, at++, MF_BYPOSITION | MF_STRING |
                           (xfer ? MF_ENABLED : (MF_DISABLED | MF_GRAYED)),
                           IDM_XYZABORT, KT_SYSMENU_ZMODEM_ABORT);
            }
        }
#endif
#endif
#ifdef MOD_PERSO
        /* KiTTY: the Serial submenu is filled as it opens - the ports
         * present now, the speed and the port in force ticked */
        kitty_serial_menu_popup((HMENU)wParam, wgs->conf, wgs->backend);
        /* the [Shortcuts] keys after a tab, in whichever menu opens - last,
         * after the blocks above have set the items' texts */
        kitty_menu_show_shortcuts((HMENU)wParam,
                                  wgs && conf_get_bool(wgs->conf, CONF_fullscreenonaltenter));
#endif
        if ((HMENU)wParam == wgs->savedsess_menu) {
            /* About to pop up Saved Sessions sub-menu.
             * Refresh the session list. */
            get_sesslist(&sesslist, false); /* free */
            get_sesslist(&sesslist, true);
            update_savedsess_menu(wgs);
            return 0;
        }
        break;
#ifdef MOD_PERSO
      case WM_NCLBUTTONDBLCLK:
        /* KiTTY: double-click the title bar to roll up the window (when winrol
         * enabled); otherwise fall through to the normal maximise toggle. */
        if (wParam == HTCAPTION && GetWinrolFlag()) {
            kitty_rollup(wgs->term_hwnd,
                         conf_get_int(wgs->conf, CONF_resize_action));
            return 0;
        }
        break;
      case WM_NCRBUTTONDOWN:
      case WM_NCRBUTTONUP:
        /* KiTTY: a right click on the minimize button sends the window to the
         * tray (hknet/KiTTY#54). Both halves of the click are kept from
         * DefWindowProc, which would otherwise turn the release into a
         * WM_CONTEXTMENU and open the system menu over the button. Decided on
         * wParam, the hit code Windows already worked out; every other part
         * of the frame keeps its normal right click. */
        if (wParam == HTMINBUTTON && !KITTY_EMBEDDED()) {
            if (message == WM_NCRBUTTONUP)
                kitty_send_to_tray(hwnd);
            return 0;
        }
        break;
      case WM_NCLBUTTONDOWN:
        /* KiTTY: Ctrl + a left click on the minimize button sends the window
         * to the tray as well. Acted on at the press and kept from
         * DefWindowProc: its button tracking would minimize the window on the
         * release. Without Ctrl the button minimizes as always. */
        if (wParam == HTMINBUTTON && !KITTY_EMBEDDED() &&
            (GetKeyState(VK_CONTROL) & 0x8000)) {
            kitty_send_to_tray(hwnd);
            return 0;
        }
        break;
#endif
#ifdef MOD_PERSO
      case WM_KITTY_CLIPBALLOON:
        /*
         * KiTTY: the transient clipboard tray balloon was clicked. Open the Event
         * Log, because that is where the detail is.
         *
         * The balloon is rate-limited on purpose - every one of these events fires
         * at a moment the remote host chose - so it can only ever say THAT
         * something was dropped, never how many times or which. Saying so and then
         * making the log one click away is the difference between a notification
         * and an answer.
         *
         * lParam carries the mouse/balloon event; NIN_BALLOONUSERCLICK is the
         * balloon body being clicked, and a plain left-click on the icon in the
         * few seconds it exists means the same thing here.
         */
        if (lParam == NIN_BALLOONUSERCLICK || lParam == WM_LBUTTONUP) {
            SetForegroundWindow(hwnd);
            if (kitty_clipboard_balloon_action() == CLIP_BALLOON_BLOCK_WRITES) {
                /*
                 * A server is repeatedly overwriting the clipboard. Being told
                 * that is no use without a way to stop it, and hunting through
                 * the configuration box while it is still happening is not a way
                 * to stop it - so the click IS the fix, behind one confirmation.
                 * The confirmation is modeless (kitty_clipblock_answer): a
                 * modal one stopped the session while it stood.
                 */
                if (kitty_clipblock_box && IsWindow(kitty_clipblock_box)) {
                    SetForegroundWindow(kitty_clipblock_box);
                } else {
                    kitty_clipblock_box = kitty_confirm_modeless_yes(hwnd,
                        KT_CAP_BLOCK_CLIP_WRITES, KT_TWIN_BLOCK_CLIP_WRITES_Q,
                        0, kitty_clipblock_answer, (void *)hwnd);
                    /* no modeless box here: the box as before */
                    if (!kitty_clipblock_box) {
                        if (kitty_confirm_box_yes(hwnd,
                                KT_CAP_BLOCK_CLIP_WRITES,
                                KT_TWIN_BLOCK_CLIP_WRITES_Q,
                                NULL))
                            kitty_clipblock_apply(wgs);
                        else
                            showeventlog(hwnd);
                    }
                }
            } else {
                showeventlog(hwnd);
            }
        }
        return 0;
#endif
      case WM_COMMAND:
      case WM_SYSCOMMAND:
        switch (wParam & ~0xF) {       /* low 4 bits reserved to Windows */
          case SC_VSCROLL:
          case SC_HSCROLL:
            if (message == WM_SYSCOMMAND) {
                /* As per the long comment in WM_VSCROLL handler: give
                 * this message the default handling, which starts a
                 * subsidiary message loop, but set a flag so that
                 * when we're re-entered from that loop, scroll events
                 * within an interactive scrollbar-drag can be handled
                 * differently. */
                wgs->in_scrollbar_loop = true;
                LRESULT result = sw_DefWindowProc(
                    hwnd, message, wParam, lParam);
                wgs->in_scrollbar_loop = false;
                return result;
            }
            break;
          case IDM_SHOWLOG:
#ifdef MOD_PERSO
            /* the Event Log open: its notice goes and stays away */
            kitty_switchnotice_hide(KSN_EVLOG);
#endif
            showeventlog(hwnd);
            break;
          case IDM_NEWSESS:
          case IDM_DUPSESS:
          case IDM_SAVEDSESS: {
            char b[2048];
            char *cl;
            const char *argprefix;
            bool inherit_handles;
            STARTUPINFO si;
            PROCESS_INFORMATION pi;
            HANDLE filemap = NULL;
            /* KiTTY: share the unlocked master password with the spawned child so
             * it doesn't re-prompt (launcher-mpw-sharing). mpwtok is prepended to
             * the child command line; mpwmap is inheritable and closed after the
             * spawn. Empty/NULL when nothing is unlocked or not in portable mode.
             * Declared unconditionally so the dupprintf below compiles in the
             * stock (non-MOD_PERSO) variants too. */
            HANDLE mpwmap = NULL; char mpwtok[64] = "";
#ifdef MOD_PERSO
            { extern HANDLE kitty_mpw_export_inherit_blob(const char*, char*, size_t);
              mpwmap = kitty_mpw_export_inherit_blob("&K", mpwtok, sizeof(mpwtok)); }
#endif

            if (restricted_acl())
                argprefix = "&R";
            else
                argprefix = "";

            if (wParam == IDM_DUPSESS) {
                /*
                 * Allocate a file-mapping memory chunk for the
                 * config structure.
                 */
                SECURITY_ATTRIBUTES sa;
                strbuf *serbuf;
                void *p;
                int size;

                /* KiTTY: the password fields travel WRAPPED FOR THE LOGON -
                 * the wrapping this process uses is its own and means nothing
                 * in the child, and the cleartext must not be what lies in a
                 * shared section. Done on a copy, so this window keeps its own
                 * wrapping; the child re-wraps for itself in
                 * handle_special_filemapping_cmdline. */
                {
                    Conf *wire = conf_copy(wgs->conf);
                    kitty_pw_seal_for_handoff(wire);
                    serbuf = strbuf_new_nm();
                    conf_serialise(BinarySink_UPCAST(serbuf), wire);
                    kitty_pw_wipe(wire);   /* conf_free does not clear */
                    conf_free(wire);
                }
                size = serbuf->len;

                sa.nLength = sizeof(sa);
                sa.lpSecurityDescriptor = NULL;
#ifdef MOD_PERSO
                /* KiTTY: inheritable for the start below only, by that child
                 * only (kitty_create_process_with_handles) */
                sa.bInheritHandle = false;
#else
                sa.bInheritHandle = true;
#endif
                filemap = CreateFileMapping(INVALID_HANDLE_VALUE,
                                            &sa,
                                            PAGE_READWRITE,
                                            0, size, NULL);
                if (filemap && filemap != INVALID_HANDLE_VALUE) {
                    p = MapViewOfFile(filemap, FILE_MAP_WRITE, 0, 0, size);
                    if (p) {
                        memcpy(p, serbuf->s, size);
                        UnmapViewOfFile(p);
                    }
                }

                strbuf_free(serbuf);
                inherit_handles = true;
                cl = dupprintf("putty %s%s&%p:%u", argprefix, mpwtok,
                               filemap, (unsigned)size);
            } else if (wParam == IDM_SAVEDSESS) {
                unsigned int sessno = ((lParam - IDM_SAVED_MIN)
                                       / MENU_SAVED_STEP) + 1;
                if (sessno < (unsigned)sesslist.nsessions) {
                    const char *session = sesslist.sessions[sessno];
                    cl = dupprintf("putty %s%s@%s", argprefix, mpwtok, session);
                    inherit_handles = (mpwtok[0] != '\0');
                } else
                    break;
            } else /* IDM_NEWSESS */ {
                cl = dupprintf("putty%s%s%s",
                               (*argprefix || *mpwtok) ? " " : "",
                               argprefix, mpwtok);
                inherit_handles = (mpwtok[0] != '\0');
            }

            GetModuleFileName(NULL, b, sizeof(b) - 1);
            si.cb = sizeof(si);
            si.lpReserved = NULL;
            si.lpDesktop = NULL;
            si.lpTitle = NULL;
            si.dwFlags = 0;
            si.cbReserved2 = 0;
            si.lpReserved2 = NULL;
            BOOL started;
#ifdef MOD_PERSO
            /* KiTTY: the settings and master-key mappings go to this child
             * and no other (inherit_handles is implied by the handles) */
            {
                extern BOOL kitty_create_process_with_handles(
                    const char *, char *, DWORD, const char *, STARTUPINFOA *,
                    PROCESS_INFORMATION *, const HANDLE *, int);
                HANDLE give[2];
                give[0] = filemap;
                give[1] = mpwmap;
                (void)inherit_handles;
                started = kitty_create_process_with_handles(
                    b, cl, NORMAL_PRIORITY_CLASS, NULL, &si, &pi, give, 2);
            }
#else
            started = CreateProcess(b, cl, NULL, NULL, inherit_handles,
                                    NORMAL_PRIORITY_CLASS, NULL, NULL, &si, &pi);
#endif
            if (started) {
#ifdef MOD_PERSO
                /* Hand the foreground right to the spawned window. Without this
                 * the Windows foreground lock keeps focus on the parent window,
                 * so a duplicated/new session opens behind and unfocused. */
                AllowSetForegroundWindow(pi.dwProcessId);
#endif
                CloseHandle(pi.hProcess);
                CloseHandle(pi.hThread);
            }
#ifdef MOD_PERSO
            else {
                /* KiTTY: a start that failed (kitty.exe renamed or moved
                 * while this window runs) did nothing visible at all: the
                 * menu item seemed dead. The notice window and this
                 * Terminal Window's Event Log, as for the other programs started
                 * from a session (RunCommand, kitty_winutil.c). */
                const char *why = kitty_win_reason(GetLastError());
                char *msg = dupprintf(KT_START_FAILED_FMT, b, why);
                char *ev = dupprintf(KT_START_FAILED_EVENT_FMT, b, why);
                lp_eventlog(&wgs->logpolicy, ev);
                kitty_notice_show(KT_CAP_START_FAILED, msg, RGB(190, 110, 0),
                                  GetNoticeSeconds(), NULL, 0);
                sfree(ev);
                sfree(msg);
            }
#endif

            if (filemap)
                CloseHandle(filemap);
            if (mpwmap)
                CloseHandle(mpwmap);
            sfree(cl);
            break;
          }
          case IDM_RESTART:
            if (!wgs->backend) {
                lp_eventlog(&wgs->logpolicy, "----- Session restarted -----");
                term_pwron(wgs->term, false);
                start_backend(wgs);
            }

            break;
#ifdef MOD_RECONNECT
          case IDM_RESTARTSESSION:
            /* If already disconnected, just reconnect (same as IDM_RESTART).
             * If live, do the safe close+restart on a single toplevel cb so
             * close->pwron->start cannot interleave with a posted message. */
            if (!wgs->backend)
                PostMessage(hwnd, WM_COMMAND, IDM_RESTART, 0);
            else
                queue_toplevel_callback(close_and_restart, wgs);
            break;
#endif
          case IDM_REKEY:
            /* [Shortcuts] keyexchange: fire the SSH "Repeat key exchange"
             * special by looking up its SS_REKEY code. The classic-KiTTY
             * shortcut sent the command id of a fixed specials-menu index
             * (19), but 0.84 builds the specials list dynamically per
             * session, so a fixed index can land on a different special
             * (e.g. a signal) or past the end of the menu. No-op when the
             * backend has no rekey special (non-SSH, or session dead). */
            if (wgs->backend && wgs->specials) {
                int si;
                for (si = 0; si < wgs->n_specials; si++) {
                    if (wgs->specials[si].code == SS_REKEY) {
                        backend_special(wgs->backend, SS_REKEY,
                                        wgs->specials[si].arg);
                        break;
                    }
                }
            }
            break;
          case IDM_RECONF: {
            Conf *prev_conf;
            int init_lvl = 1;
            bool reconfig_result;

            if (wgs->reconfiguring)
                break;
            else
                wgs->reconfiguring = true;

            term_pre_reconfig(wgs->term, wgs->conf);
            prev_conf = conf_copy(wgs->conf);

#ifdef MOD_PERSO
            if (force_reconf == 0) {
                /* KiTTY silent apply: conf was already mutated in-place
                 * (Invert colours / Black on white etc.) - skip the dialog
                 * and just push the new conf into the terminal/palette. */
                force_reconf = 1;
                reconfig_result = true;
            } else
#endif
            {
#ifdef MOD_PERSO
                /* the Apply check (weakcrypto=refuse) for this window */
                WinGuiSeat *prev_check = kitty_reconf_check_wgs;
                kitty_reconf_check_wgs = wgs;
                kitty_reconf_apply_check = kitty_refuse_apply_check;
#endif
                reconfig_result = do_reconfig(
                    hwnd, wgs->conf,
                    wgs->backend ? backend_cfg_info(wgs->backend) : 0);
#ifdef MOD_PERSO
                kitty_reconf_check_wgs = prev_check;
                if (!prev_check)
                    kitty_reconf_apply_check = NULL;
#endif
            }
            wgs->reconfiguring = false;
#ifdef MOD_PERSO
            /* KiTTY: the window was asked to close while the box was open
             * (WM_CLOSE above): now it can */
            if (kitty_close_after_reconf) {
                kitty_close_after_reconf = false;
                conf_free(prev_conf);
                PostMessage(hwnd, WM_CLOSE, 0, 0);
                break;
            }
#endif
            if (!reconfig_result) {
                conf_free(prev_conf);
                break;
            }

            conf_cache_data(wgs);

#ifdef MOD_PERSO
            /* KiTTY automatic saving: back up the registry hive to kitty.sav
             * each time the configuration dialog is closed with changes
             * applied. Self-skips in dir mode or when no sav file is set. */
            SaveRegistryKey();
            /* KiTTY: the upload-on-drop switch takes effect at once - the
             * window is registered for drops, or unregistered, to match what
             * the session now says. */
            DragAcceptFiles(hwnd, conf_get_bool(wgs->conf, CONF_kscp_dragdrop));
            /* KiTTY: Session > Broadcast may have flipped Accept broadcast;
             * the (BROADCAST) title marker follows the new state. */
            kitty_refresh_title();
            /* KiTTY: the %KITTY_WINDOW% base may have changed with the
             * session; the next use claims a number under the new one. */
            kitty_winprops_publish(wgs);
#endif

            resize_action = conf_get_int(wgs->conf, CONF_resize_action);
            {
                /* Disable full-screen if resizing forbidden */
                int i;
                for (i = 0; i < lenof(wgs->popup_menus); i++)
                    EnableMenuItem(wgs->popup_menus[i].menu, IDM_FULLSCREEN,
                                   MF_BYCOMMAND |
                                   (resize_action == RESIZE_DISABLED
                                    ? MF_GRAYED : MF_ENABLED));
                /* Gracefully unzoom if necessary */
                if (IsZoomed(hwnd) && (resize_action == RESIZE_DISABLED))
                    ShowWindow(hwnd, SW_RESTORE);
            }

            /* Update the enablement of IDM_COPYALL */
            {
                bool copyall_enabled = !copyall_refused(wgs);
                for (int i = 0; i < lenof(wgs->popup_menus); i++)
                    EnableMenuItem(wgs->popup_menus[i].menu, IDM_COPYALL,
                                   MF_BYCOMMAND |
                                   (copyall_enabled ? MF_ENABLED : MF_GRAYED));
            }

            /* Pass new config data to the logging module */
            log_reconfig(wgs->logctx, wgs->conf);
#ifdef MOD_PERSO
            /* KiTTY: log rotation set up again when its settings changed */
            if (conf_get_int(wgs->conf, CONF_logtimerotation) !=
                    conf_get_int(prev_conf, CONF_logtimerotation) ||
                conf_get_int(wgs->conf, CONF_logtype) !=
                    conf_get_int(prev_conf, CONF_logtype) ||
                !filename_equal(conf_get_filename(wgs->conf, CONF_logfilename),
                                conf_get_filename(prev_conf, CONF_logfilename))) {
                int rot = conf_get_int(wgs->conf, CONF_logtimerotation);
                unsigned period = rot > 0 ?
                    logfile_rotation_setup(wgs->logctx, rot) : 0;
                KillTimer(hwnd, TIMER_LOGROTATION);
                if (period)
                    SetTimer(hwnd, TIMER_LOGROTATION, period, NULL);
            }
#endif

            /*
             * Flush the line discipline's edit buffer in the
             * case where local editing has just been disabled.
             */
            if (wgs->ldisc) {
                ldisc_configure(wgs->ldisc, wgs->conf);
                ldisc_echoedit_update(wgs->ldisc);
            }

            /* Pass new config data to the terminal */
            term_reconfig(wgs->term, wgs->conf);
            setup_clipboards(wgs->term, wgs->conf);
#ifdef MOD_PERSO
            /* the Ctrl+Tab flag the other windows look for follows a change
             * made here at once, not at the next title change */
            kitty_winprops_publish(wgs);
            /* the red frame of an OSC 3008 root context follows its switch */
            if (conf_get_bool(wgs->conf, CONF_ctx3008_root_frame) !=
                conf_get_bool(prev_conf, CONF_ctx3008_root_frame))
                kitty_osc52_state_changed(wgs->term);
            /* and so does the background tint */
            if (kitty_ctx_tint_apply(wgs))
                kitty_ctx_tint_repaint(wgs);
            /* and the breadcrumb: its switch, and the font's line height */
            kitty_ctxcrumb_refresh(wgs);
#endif

            /* Reinitialise the colour palette, in case the terminal
             * just read new settings out of Conf */
            if (wgs->pal)
                DeleteObject(wgs->pal);
            wgs->pal = NULL;
            term_notify_palette_changed(wgs->term);

            /* Pass new config data to the back end */
#ifdef MOD_PERSO
            /* KiTTY: expanded like the copy start_backend hands over - an SSH
             * main channel not yet opened (still authenticating) takes its
             * environment and command from what arrives here. */
            if (wgs->backend) {
                Conf *identconf = kitty_winident_conf(wgs, wgs->conf);
                backend_reconfig(wgs->backend, identconf ? identconf : wgs->conf);
                if (identconf)
                    conf_free(identconf);
                /* KiTTY: a serial setting the port refused is put back to
                 * the one in force (hknet/KiTTY#86) */
                kitty_serial_after_reconfig(wgs->conf, wgs->backend);
            }
#else
            if (wgs->backend)
                backend_reconfig(wgs->backend, wgs->conf);
#endif

            /* Screen size changed ? */
            if (conf_get_int(wgs->conf, CONF_height) !=
                conf_get_int(prev_conf, CONF_height) ||
                conf_get_int(wgs->conf, CONF_width) !=
                conf_get_int(prev_conf, CONF_width) ||
                conf_get_int(wgs->conf, CONF_savelines) !=
                conf_get_int(prev_conf, CONF_savelines) ||
                resize_action == RESIZE_FONT ||
                (resize_action == RESIZE_EITHER && IsZoomed(hwnd)) ||
                resize_action == RESIZE_DISABLED)
                term_size(wgs->term, conf_get_int(wgs->conf, CONF_height),
                          conf_get_int(wgs->conf, CONF_width),
                          conf_get_int(wgs->conf, CONF_savelines));

            /* Enable or disable the scroll bar, etc */
            {
                LONG nflg, flag = GetWindowLongPtr(hwnd, GWL_STYLE);
                LONG nexflag, exflag =
                    GetWindowLongPtr(hwnd, GWL_EXSTYLE);

                nexflag = exflag;
                if (conf_get_bool(wgs->conf, CONF_alwaysontop) !=
                    conf_get_bool(prev_conf, CONF_alwaysontop)) {
                    if (conf_get_bool(wgs->conf, CONF_alwaysontop)) {
                        nexflag |= WS_EX_TOPMOST;
                        SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                                     SWP_NOMOVE | SWP_NOSIZE);
                    } else {
                        nexflag &= ~(WS_EX_TOPMOST);
                        SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0,
                                     SWP_NOMOVE | SWP_NOSIZE);
                    }
                }
                if (conf_get_bool(wgs->conf, CONF_sunken_edge))
                    nexflag |= WS_EX_CLIENTEDGE;
                else
                    nexflag &= ~(WS_EX_CLIENTEDGE);

                nflg = flag;
                if (conf_get_bool(wgs->conf, is_full_screen(wgs) ?
                                  CONF_scrollbar_in_fullscreen :
                                  CONF_scrollbar) && !wgs->comp_window)
                    nflg |= WS_VSCROLL;
                else
                    nflg &= ~WS_VSCROLL;
#ifdef MOD_PERSO
                /* KiTTY renderer=d2dcomp: its own bar is client width, so a
                 * bar switched on or off lays the window out again */
                if (wgs->comp_window &&
                    (conf_get_bool(prev_conf, CONF_scrollbar) !=
                     conf_get_bool(wgs->conf, CONF_scrollbar) ||
                     conf_get_bool(prev_conf, CONF_scrollbar_in_fullscreen) !=
                     conf_get_bool(wgs->conf, CONF_scrollbar_in_fullscreen))) {
                    wgs->strip_dirty = true;
                    init_lvl = 2;
                }
#endif

                if (resize_action == RESIZE_DISABLED ||
                    is_full_screen(wgs))
                    nflg &= ~WS_THICKFRAME;
                else
                    nflg |= WS_THICKFRAME;

                if (resize_action == RESIZE_DISABLED)
                    nflg &= ~WS_MAXIMIZEBOX;
                else
                    nflg |= WS_MAXIMIZEBOX;

#ifdef MOD_PERSO
                /* KiTTY: the window-button settings, re-applied after Change
                 * Settings. LAST, so that switching maximise off wins over the
                 * resize-action line above rather than being undone by it - the
                 * two disagree only when the user asked for no maximise button
                 * AND left resizing enabled, and the explicit setting is the one
                 * they typed. */
                nflg = kitty_window_button_styles(wgs->conf, nflg);
                kitty_apply_close_button(wgs, hwnd);
#endif

                if (nflg != flag || nexflag != exflag) {
                    if (nflg != flag)
                        SetWindowLongPtr(hwnd, GWL_STYLE, nflg);
                    if (nexflag != exflag)
                        SetWindowLongPtr(hwnd, GWL_EXSTYLE, nexflag);

                    SetWindowPos(hwnd, NULL, 0, 0, 0, 0,
                                 SWP_NOACTIVATE | SWP_NOCOPYBITS |
                                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                                 SWP_FRAMECHANGED);

                    init_lvl = 2;
                }
            }

            /* Oops */
            if (resize_action == RESIZE_DISABLED && IsZoomed(hwnd)) {
                force_normal(hwnd);
                init_lvl = 2;
            }

            {
                FontSpec *font = conf_get_fontspec(wgs->conf, CONF_font);
                FontSpec *prev_font = conf_get_fontspec(prev_conf,
                                                        CONF_font);

                if (!strcmp(font->name, prev_font->name) ||
                    !strcmp(conf_get_str(wgs->conf, CONF_line_codepage),
                            conf_get_str(prev_conf, CONF_line_codepage)) ||
                    font->isbold != prev_font->isbold ||
                    font->height != prev_font->height ||
                    font->charset != prev_font->charset ||
                    conf_get_int(wgs->conf, CONF_font_quality) !=
                    conf_get_int(prev_conf, CONF_font_quality) ||
                    conf_get_int(wgs->conf, CONF_vtmode) !=
                    conf_get_int(prev_conf, CONF_vtmode) ||
                    conf_get_int(wgs->conf, CONF_bold_style) !=
                    conf_get_int(prev_conf, CONF_bold_style) ||
#ifdef MOD_PERSO
                    /* KiTTY line spacing changes the CELL height, so the fonts
                     * and the whole layout have to be rebuilt - without this,
                     * changing it in Change Settings did nothing until the
                     * window was next resized. */
                    conf_get_int(wgs->conf, CONF_line_spacing) !=
                    conf_get_int(prev_conf, CONF_line_spacing) ||
#endif
                    resize_action == RESIZE_DISABLED ||
                    resize_action == RESIZE_EITHER ||
                    resize_action != conf_get_int(prev_conf,
                                                  CONF_resize_action))
                    init_lvl = 2;
            }

            InvalidateRect(hwnd, NULL, true);
            reset_window(wgs, init_lvl);

            conf_free(prev_conf);
            break;
          }
          case IDM_COPYALL:
            /* If CONF_copyall is false, refuse this command: it might
             * have been maliciously injected from outside our
             * process, so we can't rely on setting the menu item to
             * MF_GRAYED to prevent it happening. */
            {
                int why = copyall_refused(wgs);
#ifdef MOD_PERSO
                /* KiTTY: sent by another program ([KiTTY] copyallremote) */
                bool own = kitty_copyall_from_own;
                if (!own && kitty_copyall_menu_token && !InSendMessage()) {
                    GUITHREADINFO gti;
                    memset(&gti, 0, sizeof(gti));
                    gti.cbSize = sizeof(gti);
                    own = !(GetGUIThreadInfo(GetCurrentThreadId(), &gti) &&
                            (gti.flags & GUI_INMENUMODE));
                }
                kitty_copyall_menu_token = false;
                if (!why && !own && !kitty_copyall_remote_allowed())
                    why = 2;
                kitty_copyall_copied = !why;
#endif
                if (!why)
                    term_copyall(wgs->term, clips_system,
                                 lenof(clips_system));
#ifdef MOD_PERSO
                else
                    kitty_copyall_refusal(wgs, why == 2);   /* notable lines */
#endif
            }
            break;
          case IDM_COPY:
            term_request_copy(wgs->term, clips_system, lenof(clips_system));
            break;
          case IDM_PASTE:
            term_request_paste(wgs->term, CLIP_SYSTEM);
            break;
          case IDM_CLRSB:
            term_clrsb(wgs->term);
            break;
          case IDM_RESET:
            term_pwron(wgs->term, true);
            if (wgs->ldisc)
                ldisc_echoedit_update(wgs->ldisc);
            break;
#if defined(MOD_PERSO) && defined(KITTY_TEST_BUILD_LABEL)
          case IDM_TEST_REPAIR1:       /* hknet/KiTTY#88 test builds */
          case IDM_TEST_REPAIR2:
          case IDM_TEST_REPAIR3:
          case IDM_TEST_REPAIR4:
          case IDM_TEST_REPAIR5:
          case IDM_TEST_REPAIR6:
          case IDM_TEST_REPAIR7:
          case IDM_TEST_REPAIR8:
          case IDM_TEST_REPAIR9:
          case IDM_TEST_REPAIR10:
            kitty_test_repair(wgs, (int)(((wParam & ~0xF) - IDM_TEST_REPAIR1) / 0x10) + 1);
            break;
#endif
          case IDM_ABOUT:
            /* Unified branded About box (same one as the config dialog's About
             * button -> AboutProc); the old KiTTY-specific KittyAboutProc dialog
             * is retired to keep the two About boxes consistent. */
            showabout(hwnd);
            break;
#ifdef MOD_PERSO
          case IDM_MNOTEPAD:
            RunPuttyEd(hwnd, NULL);
            break;
          case IDM_MNOTEPAD_CLIP:
            RunPuttyEd(hwnd, "1");
            break;
          case IDM_CHECKUPDATE:
            CheckVersionFromWebSite(hwnd, 1);   /* live terminal: no-update -> title notice */
            break;
#endif
          case IDM_HELP:
            launch_help(hwnd, NULL);
            break;
          case SC_MOUSEMENU:
            /*
             * We get this if the System menu has been activated
             * using the mouse.
             */
            show_mouseptr(wgs, true);
            break;
          case SC_KEYMENU:
            /*
             * We get this if the System menu has been activated
             * using the keyboard. This might happen from within
             * TranslateKey, in which case it really wants to be
             * followed by a `space' character to actually _bring
             * the menu up_ rather than just sitting there in
             * `ready to appear' state.
             */
            show_mouseptr(wgs, true);    /* make sure pointer is visible */
            if (lParam == 0)
                PostMessage(hwnd, WM_CHAR, ' ', 0);
            break;
          case IDM_FULLSCREEN:
            flip_full_screen(wgs);
            break;
#ifdef MOD_PERSO
          case IDM_TRANSPARUP:
          case IDM_TRANSPARDOWN:
            kitty_menu_adjust_transparency(wgs->term_hwnd, wgs->conf,
                                           (wParam & ~0xF) == IDM_TRANSPARUP);
            break;
          case IDM_VISIBLE:
            kitty_menu_toggle_alwaysontop(wgs->term_hwnd, wgs->conf);
            break;
          case IDM_TOTRAY:
            kitty_send_to_tray(wgs->term_hwnd);
            break;
#ifdef MOD_LAUNCHER
          /* Posted by the launcher (kitty_launcher.c ManageHideOne,
           * ManageUnHideOne, ManageSwitch). Nothing handled them after the
           * port, so Hide all, Unhide all and the session entries did nothing. */
          /* lParam of a hide is the launcher's window (WM_COMMAND only: a
           * WM_SYSCOMMAND lParam is a cursor position), watched by
           * TIMER_LAUNCHERWATCH while this window stays hidden. */
          case IDM_HIDE:
          case IDM_SWITCH_HIDE: {
            bool was_visible = IsWindowVisible(wgs->term_hwnd);
            if ((wParam & ~0xF) == IDM_HIDE)
                kitty_launcher_hide(wgs->term_hwnd);
            else if (GetVisibleFlag() == VISIBLE_TRAY)
                /* This window's entry in the launcher's Open Sessions was
                 * chosen while it sits behind its own tray icon: the choice
                 * brings it back as a click on that icon would. Hide all
                 * and Unhide all still leave it where it is. */
                RestoreFromTray(wgs->term_hwnd);
            else
                kitty_launcher_switch_hide(wgs->term_hwnd);
            launcher_watch_set(wgs->term_hwnd, was_visible,
                               message == WM_COMMAND ? (HWND)lParam : NULL);
            break;
          }
          case IDM_UNHIDE:
            /* lParam = the launcher's window: its entry chose THIS window
             * with "Show one window at a time" on (ManageShowOnly), which
             * brings it back from its own tray icon too. Unhide all sends
             * no window, and leaves such a window where it is. */
            if (message == WM_COMMAND && lParam &&
                GetVisibleFlag() == VISIBLE_TRAY)
                RestoreFromTray(wgs->term_hwnd);
            else
                kitty_launcher_unhide(wgs->term_hwnd);
            launcher_watch_set(wgs->term_hwnd, false, NULL);
            break;
#endif
          case IDM_WINROL:
            kitty_rollup(wgs->term_hwnd, conf_get_int(wgs->conf, CONF_resize_action));
            break;
          case IDM_RUNSCRIPTFILE: {
            char *fn;
            if (!kitty_script_enabled()) {
                /* a report: modeless, the session goes on */
                if (!kitty_info_modeless(wgs->term_hwnd, KT_CAP_KITTY,
                                         KT_TWIN_SCRIPT_DISABLED, NULL, NULL))
                    kitty_info_box(wgs->term_hwnd, KT_CAP_KITTY,
                                   KT_TWIN_SCRIPT_DISABLED, NULL);
                break;
            }
            if (wgs->backend && kitty_script_active()) {
                logevent(wgs->logctx, KT_RUTTY_REFUSED_BUSY);
                break;
            }
            if (!wgs->backend || kitty_script_pick)
                break;
            /* the picker beside the session (kitty_script_picked) */
            kitty_script_pick = kitty_pick_async(wgs->term_hwnd,
                KITTY_PICK_OPEN, NULL, KT_TWIN_SCRIPT_FILE_TITLE,
                KT_TWIN_SCRIPT_FILE_FILTER, kitty_script_picked,
                (void *)wgs->term_hwnd);
            if (kitty_script_pick)
                break;
            /* no thread for the picker: on this one, as before */
            fn = kitty_pick_open_dup(wgs->term_hwnd, KT_TWIN_SCRIPT_FILE_TITLE,
                                     KT_TWIN_SCRIPT_FILE_FILTER, NULL);
            if (fn && fn[0]) {
                Filename *sf = filename_from_str(fn);
                kitty_script_send_file(wgs->conf, wgs->backend, sf,
                                       wgs->logctx, wgs->term_hwnd);
                filename_free(sf);
            }
            sfree(fn);
            break;
          }
          case IDM_STOPSCRIPT:
            kitty_script_stop();
            lp_eventlog(&wgs->logpolicy, KT_TWIN_LOG_SCRIPT_STOPPED);
            break;
          case IDM_TYPETEXTFILE:
            kitty_type_text_file_pick(wgs->term_hwnd);
            break;
          case IDM_NEWDUPSESS: {
            /* A new window that starts at the configuration box carrying this
             * session's settings.
             *
             * KiTTY (cyd01/KiTTY#519): in the quick-connect way of working the
             * host comes WITH them, so the next machine in a cluster is reached
             * by editing one character of the one in front of you. The box puts
             * the caret in Host Name with the text selected, so typing replaces
             * it and Enter keeps it. Otherwise the host is dropped and the box
             * comes up empty, as it always has.
             *
             * Quick connect is reached two ways: [ConfigBox] loadlastsession=no
             * sets it for good, and loading "Default Settings" arms it for one
             * run (windows/putty.c). GetQuickConnectMode() is still true here -
             * the config box and the session it opened are the same process. */
            Conf *handoff = conf_copy(wgs->conf);
            if (GetLoadLastSessionFlag() && !GetQuickConnectMode())
                conf_set_str(handoff, CONF_host, "");
            RunConfigBoxWithConfSettings(handoff);
            kitty_pw_wipe(handoff);   /* conf_free does not clear */
            conf_free(handoff);
            break;
          }
          case IDM_FONTUP:
            kitty_font_resize(wgs->term, wgs->conf, 1);
            break;
          case IDM_FONTDOWN:
            kitty_font_resize(wgs->term, wgs->conf, -1);
            break;
          case IDM_FONTRESET:
            kitty_font_reset(wgs->term, wgs->conf);
            break;
          case IDM_PROTECT:
            kitty_protect(wgs->term_hwnd, &wgs->termwin, wgs->conf);
            break;
          case IDM_WINNAME:
            /* the box calls kitty_window_name_set on OK */
            kitty_winname_box(wgs->term_hwnd);
            break;
          case IDM_SAVENEWSESS:
            /* the name box, then /savenew (kitty_commands.c) */
            kitty_savenew_box(wgs->term_hwnd);
            break;
          case IDM_PRINT:
            kitty_print(wgs->term_hwnd);
            break;
          case IDM_FONTNEGATIVE:
            kitty_negative(wgs->term_hwnd);
            break;
          case IDM_FONTBLACKANDWHITE:
            kitty_bw(wgs->term_hwnd);
            break;
          case IDM_CLEARLOGFILE:
            /* Do what the label promised (see WM_INITMENUPOPUP). Previously
             * this closed and reopened through logfopen(), which asks the
             * "file already exists" setting again - so in append mode an
             * explicit clear silently did nothing. */
            if (wgs->logctx &&
                conf_get_int(wgs->conf, CONF_logtype) != LGTYP_NONE) {
                if (logfile_name_varies(wgs->logctx))
                    logfile_rotate(wgs->logctx);
                else
                    logfile_clear(wgs->logctx);
            }
            break;
          case IDM_SEARCH:
            /* KiTTY: search the scrollback (kitty_searchbar.c) */
            kitty_searchbar_open(wgs->term_hwnd);
            break;
          case IDM_OPENLOGFILE: {
            /* KiTTY: open the session's own log in whatever the system uses
             * for it (hknet/KiTTY#31). Flush first - with "flush log file
             * frequently" off, the newest lines are still in the C buffer,
             * and those are exactly the ones being looked for. The path is
             * the one f_open wrote to: %VAR% expanded (hknet/KiTTY#70), and
             * wide, so a profile folder outside the ANSI code page opens. */
            const Filename *lf = wgs->logctx ? logfile_current_file(wgs->logctx)
                                             : NULL;
            if (lf) {
                wchar_t *wlf = filename_expand_wstr(lf);
                logflush(wgs->logctx);
                /* SEE_MASK_FLAG_NO_UI: without it the shell puts up its own
                 * modal error box (association pointing at a missing program)
                 * in front of the session before the report below. */
                SHELLEXECUTEINFOW sei;
                memset(&sei, 0, sizeof(sei));
                sei.cbSize = sizeof(sei);
                sei.fMask = SEE_MASK_FLAG_NO_UI;
                sei.hwnd = hwnd;
                sei.lpVerb = L"open";
                sei.lpFile = wlf;
                sei.nShow = SW_SHOWNORMAL;
                if (!ShellExecuteExW(&sei)) {
                    /* Reported, never silent - but in the notice window and
                     * the Event Log: a modal box here stood in front of the
                     * live session and stopped it until it was answered. The
                     * log itself keeps being written. */
                    DWORD err = GetLastError();
                    char *shown = filename_expand_str(lf);
                    const char *why = kitty_win_reason(err);
                    char *msg = dupprintf(KT_OPEN_LOG_FAILED_FMT, shown, why);
                    char *ev = dupprintf(KT_OPEN_LOG_FAILED_EVENT_FMT, shown, why);
                    logevent(wgs->logctx, ev);
                    kitty_notice_show(KT_CAP_OPEN_LOG_FILE, msg, RGB(190, 110, 0),
                                      GetNoticeSeconds(), NULL, 0);
                    sfree(ev);
                    sfree(msg);
                    sfree(shown);
                }
                sfree(wlf);
            } else {
                /* No log open: nothing to show. The menu greys this out, so
                 * getting here means the state changed under the menu. */
                MessageBeep(MB_ICONWARNING);
            }
            break;
          }
          case IDM_RESIZE: {
            /* KiTTY: resize terminal to lParam cols(LOWORD) x rows(HIWORD) */
            int w = LOWORD(lParam), h = HIWORD(lParam);
            if (w < 1) w = 1;
            if (h < 1) h = 1;
            conf_set_int(wgs->conf, CONF_width, w);
            conf_set_int(wgs->conf, CONF_height, h);
            term_size(wgs->term, h, w,
                      conf_get_int(wgs->conf, CONF_savelines));
            reset_window(wgs, 0);
            break;
          }
          case IDM_REPOS:
            /* KiTTY: move window to lParam x(LOWORD) y(HIWORD) */
            kitty_menu_reposition(wgs->term_hwnd, wgs->conf,
                                  LOWORD(lParam), HIWORD(lParam));
            break;
          case IDM_SHOWPORTFWD:
            kitty_showportfwd(wgs->term_hwnd, wgs->conf);
            break;
          case IDM_SHORTCUTSTOGGLE:
            kitty_shortcuts_toggle(wgs->term_hwnd);
            break;
          case IDM_WINSCP:
            kitty_start_winscp(wgs->term_hwnd);
            break;
          case IDM_PSCP:
            kitty_send_file(wgs->term_hwnd);
            break;
          case IDM_GETFILE:
            kitty_get_file(wgs->term_hwnd);
            break;
          case IDM_FILEZILLA:
            kitty_start_filezilla(wgs->term_hwnd);
            break;
          case IDM_EXPORTSETTINGS:
            kitty_export_settings(wgs->term_hwnd, wgs->conf);
            break;
          case IDM_BROADCASTTOGGLE: {
            /* The quick view of the session setting: flips the SAME conf value
             * Session > Broadcast edits, so the two never disagree. Not saved
             * unless the session is - an unsaved flip reverts on next load. */
            int on = !kitty_broadcast_armed(wgs);
            conf_set_bool(wgs->conf, CONF_kitty_accept_broadcast, on != 0);
            CheckMenuItem(GetSystemMenu(hwnd, FALSE), IDM_BROADCASTTOGGLE,
                          MF_BYCOMMAND | (on ? MF_CHECKED : MF_UNCHECKED));
            logevent(wgs->logctx, on ? KT_TWIN_LOG_BC_WINDOW_ON
                                     : KT_TWIN_LOG_BC_WINDOW_OFF);
            kitty_refresh_title();      /* the (BROADCAST) marker follows */
            break;
          }
          case IDM_SCRIPTBRIDGETOGGLE: {
            /* The same conf value as Session > Scripting, as the broadcast
             * toggle above. Off also ends a prompt binding at once. */
            int on = !kitty_scriptbridge_armed(wgs);
            conf_set_bool(wgs->conf, CONF_kitty_accept_scriptbridge, on != 0);
            CheckMenuItem(GetSystemMenu(hwnd, FALSE), IDM_SCRIPTBRIDGETOGGLE,
                          MF_BYCOMMAND | (on ? MF_CHECKED : MF_UNCHECKED));
            logevent(wgs->logctx, on ? KT_SBRIDGE_WINDOW_ON
                                     : KT_SBRIDGE_WINDOW_OFF);
            if (!on)
                kitty_sbridge_unbind(KT_SBRIDGE_WHY_OFF);
            break;
          }
          case IDM_HYPERLINKTOGGLE:
            /* KiTTY: enable/disable URL hyperlink detection at runtime */
            kitty_menu_toggle_hyperlink(hwnd);
            break;
          case IDM_QUIT:
            /* KiTTY: immediate exit without the close confirmation prompt */
            kitty_window_leaving(hwnd);
            DestroyWindow(hwnd);
            break;
#ifdef MOD_ZMODEM
          case IDM_XYZSTART:
            if (GetZModemFlag())
                kitty_zmodem_receive(hwnd, IDM_XYZSTART, wgs->conf, wgs->backend, wgs->logctx, wgs->term);
            break;
          case IDM_XYZUPLOAD:
            if (GetZModemFlag())
                kitty_zmodem_send(hwnd, IDM_XYZUPLOAD, wgs->conf, wgs->backend, wgs->logctx, wgs->term);
            break;
          case IDM_XYZABORT:
            if (GetZModemFlag())
                kitty_zmodem_cancel();
            break;
#endif
#endif
          default:
            if (wParam >= IDM_SAVED_MIN && wParam < IDM_SAVED_MAX) {
                SendMessage(hwnd, WM_SYSCOMMAND, IDM_SAVEDSESS, wParam);
            }
            if (wParam >= IDM_SPECIAL_MIN && wParam <= IDM_SPECIAL_MAX) {
                int i = (wParam - IDM_SPECIAL_MIN) / 0x10;
                /*
                 * Ensure we haven't been sent a bogus SYSCOMMAND
                 * which would cause us to reference invalid memory
                 * and crash. Perhaps I'm just too paranoid here.
                 */
                if (i >= wgs->n_specials)
                    break;
                if (wgs->backend)
                    backend_special(wgs->backend, wgs->specials[i].code,
                                    wgs->specials[i].arg);
            }
#ifdef MOD_PERSO
            /* KiTTY: the Serial submenu's range (hknet/KiTTY#86) */
            if (kitty_serial_menu_command(hwnd, wParam & ~(WPARAM)0xF,
                                          wgs->conf, wgs->backend,
                                          wgs->term, wgs->logctx))
                break;
            /* KiTTY predefined-command shortcuts: Ctrl+Shift+A..Z (and User
             * Command context-menu clicks) arrive here as WM_COMMAND
             * IDM_USERCMD+n; run the n-th command of the entry table. */
            {
                int nb = (int)LOWORD(wParam) - IDM_USERCMD;
                if (nb >= 0 && nb < NB_MENU_MAX)
                    ManageSpecialCommand(wgs->term_hwnd, nb);
            }
#endif
        }
        break;

#define X_POS(l) ((int)(short)LOWORD(l))
#define Y_POS(l) ((int)(short)HIWORD(l))

#define TO_CHR_X(x) px_to_col(wgs, (x))   /* KiTTY: the shared helpers */
#define TO_CHR_Y(y) px_to_row(wgs, (y))
      case WM_LBUTTONDOWN:
      case WM_MBUTTONDOWN:
      case WM_RBUTTONDOWN:
      case WM_LBUTTONUP:
      case WM_MBUTTONUP:
      case WM_RBUTTONUP:
#ifdef MOD_PERSO
        /* KiTTY mouse shortcuts: Shift+Ctrl+LClick = duplicate session,
         * Ctrl+MClick = send to tray. Protect mode disables them. */
        if (GetProtectFlag()) break;
        if (GetMouseShortcutsFlag()) {
            if (message == WM_LBUTTONUP &&
                (wParam & MK_SHIFT) && (wParam & MK_CONTROL)) {
                if (wgs->backend)
                    SendMessage(hwnd, WM_COMMAND, IDM_DUPSESS, 0);
                break;
            } else if (message == WM_MBUTTONUP && (wParam & MK_CONTROL)) {
                SendMessage(hwnd, WM_COMMAND, IDM_TOTRAY, 0);
                break;
            }
        }
#endif
        if (message == WM_RBUTTONDOWN &&
            ((wParam & MK_CONTROL) ||
             (conf_get_int(wgs->conf, CONF_mouse_is_xterm) == MOUSE_WINDOWS))) {
            POINT cursorpos;

            /* Just in case this happened in mid-select */
            term_cancel_selection_drag(wgs->term);

            show_mouseptr(wgs, true);    /* make sure pointer is visible */
            GetCursorPos(&cursorpos);
#ifdef MOD_PERSO
            /* KiTTY: the chosen command returned, not posted: Copy All
             * from here is KiTTY++'s own (kitty_copyall_own). Any other
             * command is posted as TrackPopupMenu posts it. */
            {
                UINT_PTR cmd = (UINT_PTR)TrackPopupMenu(
                    wgs->popup_menus[CTXMENU].menu,
                    TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON |
                    TPM_RETURNCMD, cursorpos.x, cursorpos.y, 0, hwnd, NULL);
                if ((cmd & ~0xF) == IDM_COPYALL)
                    kitty_copyall_own(hwnd);
                else if (cmd)
                    PostMessage(hwnd, WM_COMMAND, cmd, 0);
            }
#else
            TrackPopupMenu(wgs->popup_menus[CTXMENU].menu,
                           TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON,
                           cursorpos.x, cursorpos.y,
                           0, hwnd, NULL);
#endif
            break;
        }
        {
            int button;
            bool press;

            switch (message) {
              case WM_LBUTTONDOWN:
                button = MBT_LEFT;
                wParam |= MK_LBUTTON;
                press = true;
                break;
              case WM_MBUTTONDOWN:
                button = MBT_MIDDLE;
                wParam |= MK_MBUTTON;
                press = true;
                break;
              case WM_RBUTTONDOWN:
                button = MBT_RIGHT;
                wParam |= MK_RBUTTON;
                press = true;
                break;
              case WM_LBUTTONUP:
                button = MBT_LEFT;
                wParam &= ~MK_LBUTTON;
                press = false;
                break;
              case WM_MBUTTONUP:
                button = MBT_MIDDLE;
                wParam &= ~MK_MBUTTON;
                press = false;
                break;
              case WM_RBUTTONUP:
                button = MBT_RIGHT;
                wParam &= ~MK_RBUTTON;
                press = false;
                break;
              default: /* shouldn't happen */
                button = 0;
                press = false;
            }
            show_mouseptr(wgs, true);
            /*
             * Special case: in full-screen mode, if the left
             * button is clicked in the very top left corner of the
             * window, we put up the System menu instead of doing
             * selection.
             */
            {
                bool mouse_on_hotspot = false;
                POINT pt;

                GetCursorPos(&pt);
#ifndef NO_MULTIMON
                if (p_GetMonitorInfoA && p_MonitorFromPoint) {
                    HMONITOR mon;
                    MONITORINFO mi;

                    mon = p_MonitorFromPoint(pt, MONITOR_DEFAULTTONULL);

                    if (mon != NULL) {
                        mi.cbSize = sizeof(MONITORINFO);
                        p_GetMonitorInfoA(mon, &mi);

                        if (mi.rcMonitor.left == pt.x &&
                            mi.rcMonitor.top == pt.y) {
                            mouse_on_hotspot = true;
                        }
                    }
                } else
#endif
                if (pt.x == 0 && pt.y == 0) {
                    mouse_on_hotspot = true;
                }
                if (is_full_screen(wgs) && press &&
                    button == MBT_LEFT && mouse_on_hotspot) {
                    SendMessage(hwnd, WM_SYSCOMMAND, SC_MOUSEMENU,
                                MAKELPARAM(pt.x, pt.y));
                    return 0;
                }
            }

#ifdef MOD_FAR2L
            /* KiTTY: far2l extensions active and the application asked for
             * the mouse - a far2l mouse event instead of the xterm report. */
            if (far2l_mouse_wanted(wgs, (wParam & MK_SHIFT) != 0) &&
                far2l_mouse_button(wgs, button, press, wParam,
                                   TO_CHR_X(X_POS(lParam)),
                                   TO_CHR_Y(Y_POS(lParam)))) {
                if (press)
                    SetCapture(hwnd);
                else if (!(wParam & (MK_LBUTTON | MK_MBUTTON | MK_RBUTTON)))
                    ReleaseCapture();
                return 0;
            }
#endif
            if (press) {
#ifdef MOD_PERSO
                if (message == WM_LBUTTONDOWN) {
                    wgs->url_press_valid = true;
                    wgs->url_press_x = TO_CHR_X(X_POS(lParam));
                    wgs->url_press_y = TO_CHR_Y(Y_POS(lParam));
                }
#endif
                click(wgs, button,
                      TO_CHR_X(X_POS(lParam)), TO_CHR_Y(Y_POS(lParam)),
                      wParam & MK_SHIFT, wParam & MK_CONTROL,
                      is_alt_pressed());
                SetCapture(hwnd);
            } else {
#ifdef MOD_PERSO
                /* KiTTY URL hyperlinks: on left-button release, if (ctrl+)click
                 * lands on a detected URL region, launch it instead of
                 * completing a selection - only for a click: the button went
                 * down on the same cell. A selection that merely ends over a
                 * link opens nothing. */
                bool url_same_cell = wgs->url_press_valid &&
                    wgs->url_press_x == TO_CHR_X(X_POS(lParam)) &&
                    wgs->url_press_y == TO_CHR_Y(Y_POS(lParam));
                if (message == WM_LBUTTONUP)
                    wgs->url_press_valid = false;
                if (message == WM_LBUTTONUP && url_same_cell &&
                    GetHyperlinkFlag() &&
                    kitty_url_click(wgs->term, wgs->conf, hwnd, wgs->logctx,
                                    TO_CHR_X(X_POS(lParam)),
                                    TO_CHR_Y(Y_POS(lParam)),
                                    (wParam & MK_CONTROL) != 0)) {
                    term_cancel_selection_drag(wgs->term);
                    if (!(wParam & (MK_LBUTTON | MK_MBUTTON | MK_RBUTTON)))
                        ReleaseCapture();
                    return 0;
                }
#endif
                term_mouse(wgs->term, button, translate_button(wgs, button),
                           MA_RELEASE, TO_CHR_X(X_POS(lParam)),
                           TO_CHR_Y(Y_POS(lParam)), wParam & MK_SHIFT,
                           wParam & MK_CONTROL, is_alt_pressed());
                if (!(wParam & (MK_LBUTTON | MK_MBUTTON | MK_RBUTTON)))
                    ReleaseCapture();
            }
        }
        return 0;
      case WM_MOUSEMOVE:
        /*
         * Windows seems to like to occasionally send MOUSEMOVE
         * events even if the mouse hasn't moved. Don't unhide
         * the mouse pointer in this case.
         */
        if (wgs->last_mousemove != WM_MOUSEMOVE ||
            wParam != wgs->last_wm_mousemove_wParam ||
            lParam != wgs->last_wm_mousemove_lParam) {
            show_mouseptr(wgs, true);
            wgs->last_mousemove = WM_MOUSEMOVE;
            wgs->last_wm_mousemove_wParam = wParam;
            wgs->last_wm_mousemove_lParam = lParam;
        }
        /*
         * Add the mouse position and message time to the random
         * number noise.
         */
        noise_ultralight(NOISE_SOURCE_MOUSEPOS, lParam);

#ifdef MOD_FAR2L
        /* KiTTY: far2l mouse events - a move to another cell, with the
         * buttons held, instead of the xterm drag/move report. */
        if (far2l_mouse_wanted(wgs, (wParam & MK_SHIFT) != 0))
            far2l_mouse_move(wgs, wParam, TO_CHR_X(X_POS(lParam)),
                             TO_CHR_Y(Y_POS(lParam)));
        else
#endif
        if (wParam & (MK_LBUTTON | MK_MBUTTON | MK_RBUTTON) &&
            GetCapture() == hwnd) {
            Mouse_Button b;
            if (wParam & MK_LBUTTON)
                b = MBT_LEFT;
            else if (wParam & MK_MBUTTON)
                b = MBT_MIDDLE;
            else
                b = MBT_RIGHT;
            term_mouse(wgs->term, b, translate_button(wgs, b), MA_DRAG,
                       TO_CHR_X(X_POS(lParam)),
                       TO_CHR_Y(Y_POS(lParam)), wParam & MK_SHIFT,
                       wParam & MK_CONTROL, is_alt_pressed());
        } else {
            term_mouse(wgs->term, MBT_NOTHING, MBT_NOTHING, MA_MOVE,
                       TO_CHR_X(X_POS(lParam)),
                       TO_CHR_Y(Y_POS(lParam)), false,
                       false, false);
        }
#ifdef MOD_PERSO
        /* KiTTY URL hyperlinks: update the hand cursor when hovering over a
         * link.  Link regions are kept current by the rescan in
         * wintw_setup_draw_ctx() whenever screen content changes; re-scanning
         * here would re-run the URL regex over the whole visible screen at
         * pointer speed for no new information. */
        if (GetHyperlinkFlag()) {
            kitty_url_hover(wgs->term, wgs->conf, hwnd,
                            TO_CHR_X(X_POS(lParam)), TO_CHR_Y(Y_POS(lParam)),
                            conf_get_int(wgs->conf, CONF_url_hover_cursor));
            /* On hover: the link under the pointer changed - its rows */
            if (kitty_url_hover_dirty())
                kitty_url_invalidate_dirty_rows(wgs);
        } else
            kitty_url_preview_hide();
#endif
        return 0;
#ifdef MOD_PERSO
      case WM_MOUSELEAVE:
        /* KiTTY: the pointer left the window - the OSC 8 target preview
         * and an On-hover underline are hidden too (kitty_url.c requests this
         * message while either is up) */
        kitty_url_preview_hide();
        kitty_url_hover_leave();
        if (kitty_url_hover_dirty())
            kitty_url_invalidate_dirty_rows(wgs);
        return 0;
#endif
      case WM_NCMOUSEMOVE:
        if (wgs->last_mousemove != WM_NCMOUSEMOVE ||
            wParam != wgs->last_wm_ncmousemove_wParam ||
            lParam != wgs->last_wm_ncmousemove_lParam) {
            show_mouseptr(wgs, true);
            wgs->last_mousemove = WM_NCMOUSEMOVE;
            wgs->last_wm_ncmousemove_wParam = wParam;
            wgs->last_wm_ncmousemove_lParam = lParam;
        }
        noise_ultralight(NOISE_SOURCE_MOUSEPOS, lParam);
        break;
      case WM_IGNORE_CLIP:
        wgs->ignore_clip = wParam; /* don't panic on DESTROYCLIPBOARD */
        break;
      case WM_DESTROYCLIPBOARD:
#ifdef MOD_FAR2L
        /* In far2l clipboard-sync mode the clipboard is owned/managed by the
         * far2l extension, so don't treat loss of ownership as a paste-cancel. */
        if (!(wgs->term->far2l_ext == 1 && wgs->term->clip_allowed)) {
            if (!wgs->ignore_clip)
                term_lost_clipboard_ownership(wgs->term, CLIP_SYSTEM);
        }
#else
        if (!wgs->ignore_clip)
            term_lost_clipboard_ownership(wgs->term, CLIP_SYSTEM);
#endif
        wgs->ignore_clip = false;
        return 0;
      case WM_PAINT: {
        PAINTSTRUCT p;
#ifdef MOD_PERSO
        /* KiTTY renderer=d2dcomp: the window has no redirection surface.
         * Its WM_PAINT DC has an empty clip (paint-d2d.c traces it in test
         * builds). Painting rcPaint repainted nothing there. The update
         * region is read before BeginPaint. */
        RECT kupd;
        bool kupd_ok = wgs->comp_window && GetUpdateRect(hwnd, &kupd, FALSE);
#endif

        HideCaret(hwnd);
        hdc = BeginPaint(hwnd, &p);
#ifdef MOD_PERSO
        if (kupd_ok)
            p.rcPaint = kupd;
#endif
        if (wgs->pal) {
            SelectPalette(hdc, wgs->pal, true);
            RealizePalette(hdc);
        }

        /*
         * We have to be careful about term_paint(). It will
         * set a bunch of character cells to INVALID and then
         * call do_paint(), which will redraw those cells and
         * _then mark them as done_. This may not be accurate:
         * when painting in WM_PAINT context we are restricted
         * to the rectangle which has just been exposed - so if
         * that only covers _part_ of a character cell and the
         * rest of it was already visible, that remainder will
         * not be redrawn at all. Accordingly, we must not
         * paint any character cell in a WM_PAINT context which
         * already has a pending update due to terminal output.
         * The simplest solution to this - and many, many
         * thanks to Hung-Te Lin for working all this out - is
         * not to do any actual painting at _all_ if there's a
         * pending terminal update: just mark the relevant
         * character cells as INVALID and wait for the
         * scheduled full update to sort it out.
         *
         * I have a suspicion this isn't the _right_ solution.
         * An alternative approach would be to have terminal.c
         * separately track what _should_ be on the terminal
         * screen and what _is_ on the terminal screen, and
         * have two completely different types of redraw (one
         * for full updates, which syncs the former with the
         * terminal itself, and one for WM_PAINT which syncs
         * the latter with the former); yet another possibility
         * would be to have the Windows front end do what the
         * GTK one already does, and maintain a bitmap of the
         * current terminal appearance so that WM_PAINT becomes
         * completely trivial. However, this should do for now.
         */
#ifdef MOD_PERSO
        /* A painter that cannot draw now (Direct2D between a lost device
         * and its re-creation) must not be drawn into; it invalidates the
         * window itself once it can draw again. */
        if (!kp_begin(wgs->painter, hdc)) {
            EndPaint(hwnd, &p);
            ShowCaret(hwnd);
            return 0;
        }
#else
        kp_begin(wgs->painter, hdc);
#endif
        /* KiTTY: deliberately not px_to_col/px_to_row - this range
         * truncates where they floor, which differs for an empty rcPaint
         * (right or bottom 0); kept as upstream has it. */
        term_paint(wgs->term,
                   (p.rcPaint.left-wgs->offset_width)/wgs->font_width,
                   (p.rcPaint.top-wgs->offset_height)/wgs->font_height,
                   (p.rcPaint.right-wgs->offset_width-1)/wgs->font_width,
                   (p.rcPaint.bottom-wgs->offset_height-1)/wgs->font_height,
                   !wgs->term->window_update_pending);
#ifdef MOD_PERSO
        /* KiTTY: the overlay (far2l images, kitty graphics) over what was
         * just drawn - before the border fill, which leaves the DC's
         * clipping changed */
        kitty_overlay_frame(wgs);
#endif

        if (p.fErase ||
            p.rcPaint.left  < col_to_px(wgs, 0, wgs->font_width) ||
            p.rcPaint.top   < row_to_px(wgs, 0) ||
            p.rcPaint.right >= col_to_px(wgs, wgs->term->cols, wgs->font_width) ||
            p.rcPaint.bottom>= row_to_px(wgs, wgs->term->rows)) {
            RECT keep;
            keep.left = col_to_px(wgs, 0, wgs->font_width);
            keep.top = row_to_px(wgs, 0);
            keep.right = col_to_px(wgs, wgs->term->cols, wgs->font_width);
            keep.bottom = row_to_px(wgs, wgs->term->rows);
            kp_fill_outside(wgs->painter, &p.rcPaint, &keep,
                            wgs->colours[ATTR_DEFBG>>ATTR_BGSHIFT]);
        }
#ifdef MOD_PERSO
        kitty_strip_paint(wgs, &p.rcPaint);   /* KiTTY: the mark strip */
        kitty_clayer_frame_end(wgs);          /* KiTTY: the cursor layer */
#endif
        kp_end(wgs->painter);
        SelectObject(hdc, GetStockObject(SYSTEM_FONT));
        SelectObject(hdc, GetStockObject(WHITE_PEN));
        EndPaint(hwnd, &p);
        ShowCaret(hwnd);
        return 0;
      }
      case WM_NETEVENT:
      case WM_DONE_WITH_SOCKET:
        winselgui_response(message, wParam, lParam);
#ifdef MOD_PERSO
        /* KiTTY: the main loop digests what a socket brought (the queued
         * callbacks) after each WM_NETEVENT. Inside a move/size loop or a
         * menu it is parked, so that happens here, as fast as the data
         * comes, not once per pump tick. */
        if (kitty_in_menu_loop || kitty_in_move_loop || kitty_other_move_hwnd)
            kitty_modal_pump_due(0);
#endif
        return 0;
      case WM_SETFOCUS:
        term_set_focus(wgs->term, true);
        CreateCaret(hwnd, wgs->caretbm, wgs->font_width, wgs->font_height);
        ShowCaret(hwnd);
        flash_window(wgs, 0);               /* stop */
#ifdef MOD_PERSO
        /* KiTTY: a program's done/error (OSC 7501) has now been seen. */
        kitty_hostnotify_focus(wgs->term);
#endif
        wgs->compose_state = 0;
        term_update(wgs->term);
        break;
      case WM_KILLFOCUS:
#ifdef MOD_PERSO
        kitty_url_preview_hide();      /* KiTTY: no OSC 8 preview left behind */
#endif
        show_mouseptr(wgs, true);
        term_set_focus(wgs->term, false);
        DestroyCaret();
        wgs->caret_x = wgs->caret_y = -1; /* ensure caret replaced next time */
        term_update(wgs->term);
        break;
#ifdef MOD_PERSO
      case WM_MENUSELECT:
        /* KiTTY: the window menu's Copy All token (kitty_copyall_own).
         * The close notification keeps it for the command that follows. */
        if (!(HIWORD(wParam) == 0xFFFF && !lParam)) {
            GUITHREADINFO gti;
            memset(&gti, 0, sizeof(gti));
            gti.cbSize = sizeof(gti);
            kitty_copyall_menu_token =
                !(HIWORD(wParam) & MF_POPUP) &&
                (LOWORD(wParam) & ~0xF) == IDM_COPYALL && !InSendMessage() &&
                GetGUIThreadInfo(GetCurrentThreadId(), &gti) &&
                (gti.flags & GUI_INMENUMODE);
        }
        break;
      case WM_ENTERMENULOOP:
        kitty_in_menu_loop = true;   /* see kitty_post_quit */
        SetTimer(hwnd, TIMER_MODALPUMP, KITTY_MODALPUMP_MS, NULL);
        break;
      case WM_EXITMENULOOP:
        kitty_in_menu_loop = false;
        KillTimer(hwnd, TIMER_MODALPUMP);
        break;
#endif
      case WM_ENTERSIZEMOVE:
        EnableSizeTip(true);
        wgs->resizing = true;
        wgs->need_backend_resize = false;
#ifdef MOD_PERSO
        term_set_dragging(wgs->term, true);
        /* Windows' own loop owns the thread until the move ends; ours,
         * where network data is digested and the window updated, is
         * parked - the cursor blinks (a timer message) while `top` stands
         * still. A timer message the modal loop does deliver pumps the
         * pending work meanwhile. */
        SetTimer(hwnd, TIMER_MODALPUMP, KITTY_MODALPUMP_MS, NULL);
        kitty_in_move_loop = true;   /* see kitty_post_quit */
        /* the drag is paced by that timer, not held for the display */
        kitty_pace_set_sizing(true);
#endif
        break;
      case WM_EXITSIZEMOVE:
        EnableSizeTip(false);
        wgs->resizing = false;
#ifdef MOD_PERSO
        KillTimer(hwnd, TIMER_MODALPUMP);
        kitty_in_move_loop = false;
        kitty_pace_set_sizing(false);
#endif
        if (wgs->need_backend_resize) {
            term_size(wgs->term, conf_get_int(wgs->conf, CONF_height),
                      conf_get_int(wgs->conf, CONF_width),
                      conf_get_int(wgs->conf, CONF_savelines));
            InvalidateRect(hwnd, NULL, true);
        }
#ifdef MOD_PERSO
        KillTimer(hwnd, TIMER_RESIZEREST);
        term_set_dragging(wgs->term, false);   /* the older rows now */
#endif
#ifdef MOD_BACKGROUNDIMAGE
        {
            /* a Stretch+ image to the new place and size (kitty_image.c) */
            extern void kitty_bg_follow_window(HWND hwnd);
            kitty_bg_follow_window(hwnd);
        }
#endif
        recompute_window_offset(wgs);
        break;
#ifdef MOD_PERSO
      case WM_WINDOWPOSCHANGING:
        /* #554: hard-lock the embedded child to the host's client area. Every
         * SetWindowPos/MoveWindow funnels through here, so whatever tries to move
         * or resize the window (a font-size change in particular) is overridden to
         * fill the parent. The terminal can then only reflow rows/cols -- it can
         * never move or resize the pane. (Parent-driven resizes don't reach the
         * child, so TIMER_EMBEDFILL still covers those.) */
        {
          /* Only clamp for the explicit -hwndparent SELF-embed (we manage the
           * window and fill the host). When a host like mRemoteNG reparents us
           * itself, IT positions/sizes the window (deliberately offsetting the
           * frame off-screen); clamping there just fights it and makes the window
           * wobble. reset_window already stops a font change from resizing the
           * window, so no clamp is needed for the host-managed case. */
          HWND host = kitty_hwnd_parent;
          if (host && IsWindow(host)) {
            RECT prc;
            if (GetClientRect(host, &prc) &&
                prc.right > 0 && prc.bottom > 0) {
                WINDOWPOS *wp = (WINDOWPOS *)lParam;
                wp->x = 0; wp->y = 0;
                wp->cx = prc.right; wp->cy = prc.bottom;
                wp->flags &= ~(SWP_NOSIZE | SWP_NOMOVE);
            }
          }
        }
        break;   /* let DefWindowProc apply the (adjusted) WINDOWPOS */
#endif
      case WM_SIZING:
        /*
         * This does two jobs:
         * 1) Keep the sizetip uptodate
         * 2) Make sure the window size is _stepped_ in units of the font size.
         */
        resize_action = conf_get_int(wgs->conf, CONF_resize_action);
        if (resize_action == RESIZE_TERM ||
            (resize_action == RESIZE_EITHER && !is_alt_pressed())) {
            int width, height, w, h, ew, eh;
            LPRECT r = (LPRECT) lParam;

            if (!wgs->need_backend_resize && resize_action == RESIZE_EITHER &&
                (conf_get_int(wgs->conf, CONF_height) != wgs->term->rows ||
                 conf_get_int(wgs->conf, CONF_width) != wgs->term->cols)) {
                /*
                 * Great! It seems that both the terminal size and the
                 * font size have been changed and the user is now dragging.
                 *
                 * It will now be difficult to get back to the configured
                 * font size!
                 *
                 * This would be easier but it seems to be too confusing.
                 */
                conf_set_int(wgs->conf, CONF_height, wgs->term->rows);
                conf_set_int(wgs->conf, CONF_width, wgs->term->cols);

                InvalidateRect(hwnd, NULL, true);
                wgs->need_backend_resize = true;
            }

            width = r->right - r->left - wgs->extra_width;
            height = r->bottom - r->top - wgs->extra_height;
            w = (width + wgs->font_width / 2) / wgs->font_width;
            if (w < 1)
                w = 1;
            h = (height + wgs->font_height / 2) / wgs->font_height;
            if (h < 1)
                h = 1;
            UpdateSizeTip(hwnd, w, h);
            ew = width - w * wgs->font_width;
            eh = height - h * wgs->font_height;
            if (ew != 0) {
                if (wParam == WMSZ_LEFT ||
                    wParam == WMSZ_BOTTOMLEFT || wParam == WMSZ_TOPLEFT)
                    r->left += ew;
                else
                    r->right -= ew;
            }
            if (eh != 0) {
                if (wParam == WMSZ_TOP ||
                    wParam == WMSZ_TOPRIGHT || wParam == WMSZ_TOPLEFT)
                    r->top += eh;
                else
                    r->bottom -= eh;
            }
            if (ew || eh)
                return 1;
            else
                return 0;
        } else {
            int width, height, w, h, rv = 0;
            int window_border = conf_get_int(wgs->conf, CONF_window_border);
            int ex_width = wgs->extra_width +
                (window_border - wgs->offset_width) * 2;
            int ex_height = wgs->extra_height +
                (window_border - wgs->offset_height) * 2;
            LPRECT r = (LPRECT) lParam;

            width = r->right - r->left - ex_width;
            height = r->bottom - r->top - ex_height;

            w = (width + wgs->term->cols/2)/wgs->term->cols;
            h = (height + wgs->term->rows/2)/wgs->term->rows;
            if ( r->right != r->left + w*wgs->term->cols + ex_width)
                rv = 1;

            if (wParam == WMSZ_LEFT ||
                wParam == WMSZ_BOTTOMLEFT || wParam == WMSZ_TOPLEFT)
                r->left = r->right - w*wgs->term->cols - ex_width;
            else
                r->right = r->left + w*wgs->term->cols + ex_width;

            if (r->bottom != r->top + h*wgs->term->rows + ex_height)
                rv = 1;

            if (wParam == WMSZ_TOP ||
                wParam == WMSZ_TOPRIGHT || wParam == WMSZ_TOPLEFT)
                r->top = r->bottom - h*wgs->term->rows - ex_height;
            else
                r->bottom = r->top + h*wgs->term->rows + ex_height;

            return rv;
        }
        /* break;  (never reached) */
      case WM_FULLSCR_ON_MAX:
        wgs->fullscr_on_max = true;
        break;
#ifdef MOD_PERSO
      case WM_SHOWWINDOW:
        /* Sent to the tray and back: an owned window is hidden with a
         * minimised owner, not with a hidden one. */
        kitty_psoverlay_owner_shown(wParam != 0);
        kitty_ctxcrumb_owner_shown(wParam != 0);
        kitty_switchnotice_owner_shown(wParam != 0);
        break;
#endif
      case WM_MOVE:
        term_notify_window_pos(wgs->term, LOWORD(lParam), HIWORD(lParam));
        sys_cursor_update(wgs);
#ifdef MOD_PERSO
        kitty_note_normal_rect(wgs, hwnd);
        /* The background image lies in screen coordinates: a moved window
         * keeps the pixels it had (the DWM moves them along), so the image
         * would travel with it, and every line painted later would show a
         * seam against the rest. Repaint all of it at the new place. */
        {
            extern HDC backgrounddc;   /* kitty_image.c, NULL until loaded */
            if (backgrounddc)
                InvalidateRect(hwnd, NULL, false);
        }
#ifdef MOD_BACKGROUNDIMAGE
        /* a move outside a drag (keyboard, snap, a program): a Stretch+
         * image to the new place. A drag: at WM_EXITSIZEMOVE. */
        if (!wgs->resizing && !IsIconic(hwnd)) {
            extern void kitty_bg_follow_window(HWND hwnd);
            kitty_bg_follow_window(hwnd);
        }
#endif
        kitty_psoverlay_follow();      /* the program status overlay */
        kitty_searchbar_follow(hwnd);  /* the scrollback search's bar */
        kitty_ctxcrumb_follow();       /* the OSC 3008 breadcrumb */
        kitty_switchnotice_follow();   /* the one-line switch notices */
#endif
        break;
      case WM_SIZE:
#ifdef MOD_PERSO
        /* KiTTY: a window coming back from minimised can first report an
         * empty client area (a layered window: 288 x 0 before its real
         * size). The terminal must not take it: shrunk to one row it drops
         * every line below the cursor, and the server would get the size
         * too. Only a minimised window has no client area. */
        if (wParam != SIZE_MINIMIZED &&
            (LOWORD(lParam) == 0 || HIWORD(lParam) == 0))
            return 0;
#endif
#ifdef MOD_BACKGROUNDIMAGE
        /* maximise, restore, snap: a Stretch+ image to the new size. A
         * drag: at WM_EXITSIZEMOVE. */
        if (!wgs->resizing && wParam != SIZE_MINIMIZED) {
            extern void kitty_bg_follow_window(HWND hwnd);
            kitty_bg_follow_window(hwnd);
        }
#endif
        /* The painter's surfaces follow the client area (a GPU painter
         * re-creates its swap chain buffers; GDI has nothing to do). */
        if (wgs->painter)
            kp_resize(wgs->painter, LOWORD(lParam), HIWORD(lParam));
        resize_action = conf_get_int(wgs->conf, CONF_resize_action);
#ifdef MOD_PERSO
        kitty_note_normal_rect(wgs, hwnd);
        /* The overlay keeps its corner; minimised, it hides with the window. */
        kitty_psoverlay_follow();
        kitty_searchbar_follow(hwnd);  /* the scrollback search's bar too */
        kitty_ctxcrumb_follow();       /* and the breadcrumb */
        kitty_switchnotice_follow();   /* and the switch notices */
#endif
#ifdef MOD_PERSO
        /* #554: once a host (mRemoteNG) has reparented us, our font DPI may be
         * stale -- the window was created on whatever monitor Windows first
         * placed it (often a different scaling than the host's pane), and a
         * reparent doesn't send WM_DPICHANGED. Re-detect the DPI of the monitor
         * we're actually shown on now and re-init the fonts once, so the text
         * isn't rendered 2x too big (or small) for the host. */
        if (!wgs->embed_dpi_synced && KITTY_IS_EMBEDDED(hwnd)) {
            wgs->embed_dpi_synced = true;
            /* NB: do NOT strip the window frame here. The host (mRemoteNG) sizes
             * and positions us assuming our normal frame (it offsets the caption
             * off-screen); removing the frame desynchronises that and makes the
             * window wobble on BOTH axes during a resize drag. Leave the frame
             * intact and only correct the font DPI below. */
            int olddpi = wgs->dpi_info.cur_dpi.y;
            wgs->dpi_info.cur_dpi.x = wgs->dpi_info.cur_dpi.y = 0;
            init_dpi_info(wgs);
            if (wgs->dpi_info.cur_dpi.y != olddpi)
                reset_window(wgs, 2);   /* re-init fonts at the corrected DPI */
        }
#endif
        term_notify_minimised(wgs->term, wParam == SIZE_MINIMIZED);
#ifdef MOD_PERSO
        {
            /* frame pacing: a minimised window paints once a second at
             * most; restored, the cooldown it was holding ends now */
            void kitty_pace_set_hidden(bool);
            void term_kitty_shown(Terminal *);
            kitty_pace_set_hidden(wParam == SIZE_MINIMIZED);
            if (wParam != SIZE_MINIMIZED)
                term_kitty_shown(wgs->term);
        }
#endif
#ifdef MOD_PERSO
        /* KiTTY feature: when minimised and SendToTray active, hide to tray */
        if (wParam == SIZE_MINIMIZED && GetAutoSendToTray()) {
            kitty_send_to_tray(hwnd);
            return 0;
        }
#endif
        {
            /*
             * WM_SIZE's lParam tells us the size of the client area.
             * But historic PuTTY practice is that we want to tell the
             * terminal the size of the overall window.
             */
            RECT r;
            GetWindowRect(hwnd, &r);
            term_notify_window_size_pixels(
                wgs->term, r.right - r.left, r.bottom - r.top);
#ifdef MOD_PERSO
            /* KiTTY: and the cell size (CSI 16 t, kitty graphics) */
            term_notify_cell_size_pixels(wgs->term, wgs->font_width,
                                         wgs->font_height);
            term_notify_dpi(wgs->term, wgs->dpi_info.cur_dpi.y);
#endif
        }
        if (wParam == SIZE_MINIMIZED)
            sw_SetWindowText(hwnd,
                             conf_get_bool(wgs->conf, CONF_win_name_always) ?
                             wgs->window_name : wgs->icon_name);
        if (wParam == SIZE_RESTORED || wParam == SIZE_MAXIMIZED)
            sw_SetWindowText(hwnd, wgs->window_name);
        if (wParam == SIZE_RESTORED) {
            wgs->processed_resize = false;
            clear_full_screen(wgs);
            if (wgs->processed_resize) {
                /*
                 * Inhibit normal processing of this WM_SIZE; a
                 * secondary one was triggered just now by
                 * clear_full_screen which contained the correct
                 * client area size.
                 */
                return 0;
            }
        }
        if (wParam == SIZE_MAXIMIZED && wgs->fullscr_on_max) {
            wgs->fullscr_on_max = false;
            wgs->processed_resize = false;
            make_full_screen(wgs);
            if (wgs->processed_resize) {
                /*
                 * Inhibit normal processing of this WM_SIZE; a
                 * secondary one was triggered just now by
                 * make_full_screen which contained the correct client
                 * area size.
                 */
                return 0;
            }
        }

        wgs->processed_resize = true;

#ifdef MOD_PERSO
        /* KiTTY: a live DPI change. Windows has already moved the window to
         * the new DPI (its frame is rescaled, so the client shrank or grew),
         * but our WM_DPICHANGED has not run yet and the fonts are still the
         * old DPI's. Re-gridding now loses rows and columns for good (24 x 80
         * became 22 x 78 at 100 -> 150 %, either renderer, whichever message
         * Windows delivered first). Leave the grid alone: reset_window(3)
         * then resizes the window to keep it, and the WM_SIZE that sends
         * comes back here with the new fonts. Maximise and restore keep
         * their own handling; an embedded window gets no WM_DPICHANGED. */
        if (p_GetDpiForWindow && !KITTY_IS_EMBEDDED(hwnd) &&
            wParam != SIZE_MINIMIZED &&
            !(wParam == SIZE_MAXIMIZED && !wgs->was_zoomed) &&
            !(wParam == SIZE_RESTORED && wgs->was_zoomed)) {
            UINT now = p_GetDpiForWindow(hwnd);
            if (!wgs->dpi_info.win_dpi)
                wgs->dpi_info.win_dpi = now;            /* first sight */
            else if (now && now != wgs->dpi_info.win_dpi) {
                sys_cursor_update(wgs);
                return 0;
            }
        }
#endif

        if (resize_action == RESIZE_DISABLED) {
            /* A resize, well it better be a minimize. */
            reset_window(wgs, -1);
        } else {
            if (wParam == SIZE_MAXIMIZED) {
#ifdef MOD_PERSO
                /* KiTTY: prev_* is the grid of the NORMAL window, which a
                 * window closed maximised saves. A maximised window coming
                 * back from minimised gets SIZE_MAXIMIZED again, with the
                 * maximised grid: keep the first one. */
                if (!wgs->was_zoomed) {
                    wgs->prev_rows = wgs->term->rows;
                    wgs->prev_cols = wgs->term->cols;
                }
                wgs->was_zoomed = true;
#else
                wgs->was_zoomed = true;
                wgs->prev_rows = wgs->term->rows;
                wgs->prev_cols = wgs->term->cols;
#endif
                if (resize_action == RESIZE_TERM)
                    wm_size_resize_term(wgs, lParam);
                reset_window(wgs, 0);
            } else if (wParam == SIZE_RESTORED && wgs->was_zoomed) {
                wgs->was_zoomed = false;
                if (resize_action == RESIZE_TERM) {
                    wm_size_resize_term(wgs, lParam);
                    reset_window(wgs, 2);
                } else if (resize_action != RESIZE_FONT)
                    reset_window(wgs, 2);
                else
                    reset_window(wgs, 0);
            } else if (wParam == SIZE_MINIMIZED) {
                /* do nothing */
            } else if (resize_action == RESIZE_TERM ||
                       (resize_action == RESIZE_EITHER &&
                        !is_alt_pressed())) {
                wm_size_resize_term(wgs, lParam);

                /*
                 * Sometimes, we can get a spontaneous resize event
                 * outside a WM_SIZING interactive drag which wants to
                 * set us to a new specific SIZE_RESTORED size. An
                 * example is what happens if you press Windows+Right
                 * and then Windows+Up: the first operation fits the
                 * window to the right-hand half of the screen, and
                 * the second one changes that for the top right
                 * quadrant. In that situation, if we've responded
                 * here by resizing the terminal, we may still need to
                 * recompute the border around the window and do a
                 * full redraw to clear the new border.
                 */
                if (!wgs->resizing)
                    recompute_window_offset(wgs);
            } else {
                reset_window(wgs, 0);
            }
        }
        sys_cursor_update(wgs);
#ifdef MOD_PERSO
        /* [KiTTY] size=yes: keep the [cols x rows] title suffix live while
         * resizing (the set-title path dedupes, so this is a no-op unless the
         * decorated title actually changed). */
        if (GetTitleBarFlag() && GetSizeFlag())
            kitty_refresh_title();
#endif
        return 0;
      case WM_DPICHANGED:
        wgs->dpi_info.cur_dpi.x = LOWORD(wParam);
        wgs->dpi_info.cur_dpi.y = HIWORD(wParam);
        wgs->dpi_info.new_wnd_rect = *(RECT*)(lParam);
        /* KiTTY: the DPI the fonts are now made for, before reset_window,
         * so the WM_SIZE its own SetWindowPos sends re-grids (see WM_SIZE) */
        wgs->dpi_info.win_dpi = LOWORD(wParam);
        reset_window(wgs, 3);
        return 0;
      case WM_VSCROLL:
        switch (LOWORD(wParam)) {
          case SB_BOTTOM:
            term_scroll(wgs->term, -1, 0);
            break;
          case SB_TOP:
            term_scroll(wgs->term, +1, 0);
            break;
          case SB_LINEDOWN:
            term_scroll(wgs->term, 0, +1);
            break;
          case SB_LINEUP:
            term_scroll(wgs->term, 0, -1);
            break;
          case SB_PAGEDOWN:
            term_scroll(wgs->term, 0, +wgs->term->rows / 2);
            break;
          case SB_PAGEUP:
            term_scroll(wgs->term, 0, -wgs->term->rows / 2);
            break;
          case SB_THUMBPOSITION:
          case SB_THUMBTRACK: {
            /*
             * Use GetScrollInfo instead of HIWORD(wParam) to get
             * 32-bit scroll position.
             */
            SCROLLINFO si;

            si.cbSize = sizeof(si);
            si.fMask = SIF_TRACKPOS;
            if (GetScrollInfo(hwnd, SB_VERT, &si) == 0)
                si.nTrackPos = HIWORD(wParam);
            term_scroll(wgs->term, 1, si.nTrackPos);
            break;
          }
        }

        if (wgs->in_scrollbar_loop) {
            /*
             * Allow window updates to happen during interactive
             * scroll.
             *
             * When the user takes hold of our window's scrollbar and
             * wobbles it interactively back and forth, or presses on
             * one of the arrow buttons at the ends, the first thing
             * that happens is that this window procedure receives
             * WM_SYSCOMMAND / SC_VSCROLL. [1] The default handler for
             * that window message starts a subsidiary message loop,
             * which continues to run until the user lets go of the
             * scrollbar again. All WM_VSCROLL / SB_THUMBTRACK
             * messages are generated by the handlers within that
             * subsidiary message loop.
             *
             * So, during that time, _our_ message loop is not
             * running, which means toplevel callbacks and timers and
             * so forth are not happening, which means that when we
             * redraw the window and set a timer to clear the cooldown
             * flag 20ms later, that timer never fires, and we aren't
             * able to keep redrawing the window.
             *
             * The 'obvious' answer would be to seize that SYSCOMMAND
             * ourselves and inhibit the default handler, so that our
             * message loop carries on running. But that would mean
             * we'd have to reimplement the whole of the scrollbar
             * handler!
             *
             * So instead we apply a bodge: set a static variable that
             * indicates that we're _in_ that sub-loop, and if so,
             * decide it's OK to manually call term_update() proper,
             * bypassing the timer and cooldown and rate-limiting
             * systems completely, whenever we see an SB_THUMBTRACK.
             * This shouldn't cause a rate overload, because we're
             * only doing it once per UI event!
             *
             * [1] Actually, there's an extra oddity where SC_HSCROLL
             * and SC_VSCROLL have their documented values the wrong
             * way round. Many people on the Internet have noticed
             * this, e.g. https://stackoverflow.com/q/55528397
             */
            term_update(wgs->term);
        }
        break;
      case WM_PALETTECHANGED:
        if ((HWND) wParam != hwnd && wgs->pal != NULL) {
            HDC hdc = make_hdc(wgs);
            if (hdc) {
                if (RealizePalette(hdc) > 0)
                    UpdateColors(hdc);
                free_hdc(wgs, hdc);
            }
        }
        break;
      case WM_QUERYNEWPALETTE:
        if (wgs->pal != NULL) {
            HDC hdc = make_hdc(wgs);
            if (hdc) {
                if (RealizePalette(hdc) > 0)
                    UpdateColors(hdc);
                free_hdc(wgs, hdc);
                return true;
            }
        }
        return false;
      case WM_KEYDOWN:
      case WM_SYSKEYDOWN:
      case WM_KEYUP:
      case WM_SYSKEYUP:
        /*
         * Add the scan code and keypress timing to the random
         * number noise.
         */
        noise_ultralight(NOISE_SOURCE_KEY, lParam);
#ifdef MOD_PERSO
        /* KiTTY: a key after the find bar closed: the hit it left lit goes */
        if ((message == WM_KEYDOWN || message == WM_SYSKEYDOWN) && wgs->term)
            kitty_search_forget(wgs->term);
#endif

#ifdef MOD_PERSO
        /* When the session is inactive (ended/disconnected, no backend), let
         * Ctrl+D close the window from the keyboard -- otherwise only Alt+F4 or
         * the mouse can dismiss it. Goes through WM_CLOSE, which closes without
         * a prompt once session_closed and saves the remembered position. */
        if (message == WM_KEYDOWN && !wgs->backend && wgs->session_closed &&
            (wParam == 'D' || wParam == 'd') &&
            (GetKeyState(VK_CONTROL) & 0x8000)) {
            PostMessage(hwnd, WM_CLOSE, 0, 0);
            return 0;
        }
#ifdef MOD_RECONNECT
        /* Classic KiTTY: an ordinary keypress (e.g. Enter) in a window whose
         * session has ended restarts the session (hknet/KiTTY#12). Only plain
         * typing keys qualify: modifier keys themselves, Tab, arrows and
         * F-keys are ignored, as is any chord with Ctrl/Alt held, so Ctrl+D
         * close, Ctrl-Tab switching and the shortcuts dispatcher keep working
         * on a dead window. Gated like the other MOD_RECONNECT paths:
         * autoreconnect enabled and the session authenticated at least once
         * (never re-dial on a failed login) - or the server closed while
         * the host-key question was still open, which is no failed login
         * either. */
        /* Enter alone also restarts a session that never logged in (a login
         * that failed because the agent had no key yet, after a Windows
         * restart brought the window back): a key press is the user's own
         * request, not a re-dial - every other key keeps the gate above. */
        if (message == WM_KEYDOWN && !wgs->backend && wgs->session_closed &&
            GetAutoreconnectFlag() &&
            (wgs->ever_authenticated || wgs->closed_unanswered ||
             wParam == VK_RETURN) &&
            !(GetKeyState(VK_CONTROL) & 0x8000) &&
            !(GetKeyState(VK_MENU) & 0x8000) &&
            wParam != VK_CONTROL && wParam != VK_SHIFT && wParam != VK_MENU &&
            wParam != VK_TAB && wParam != VK_LEFT && wParam != VK_UP &&
            wParam != VK_RIGHT && wParam != VK_DOWN &&
            !(wParam >= VK_F1 && wParam <= VK_F16)) {
            lp_eventlog(&wgs->logpolicy,
                        KT_TWIN_LOG_KEY_RECONNECT);
            PostMessage(hwnd, WM_COMMAND, IDM_RESTART, 0);
            return 0;
        }
#endif
#ifdef MOD_FAR2L
        /* KiTTY: far2l extensions active - every key goes to the host as a
         * far2l event instead of through the key translation below, ahead of
         * KiTTY's own shortcuts and Ctrl+Tab switching. Not while input is
         * locked (Protect, rolled up): the dispatcher below keeps the keys. */
        if (far2l_events_on(wgs) && !far2l_input_locked() &&
            far2l_key_message(wgs, message, wParam, lParam))
            return 0;
#endif
        /* KiTTY Ctrl-Tab session switching (consume VK_TAB+Ctrl first). */
        if (wParam == VK_TAB)      /* KITTY_TEST_CTRLTAB_TRACE test runs: ctrltab.log (kitty_bridge.c) */
            kitty_ctrltab_trace("hwnd %p %s Tab: ctrl key state %d, async %d, "
                                "session switch %d, global %d, own flag %d, fg %p",
                                (void *)hwnd,
                                message == WM_KEYUP ? "UP" : "DOWN",
                                (GetKeyState(VK_CONTROL) & 0x8000) != 0,
                                (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0,
                                conf_get_int(wgs->conf, CONF_ctrl_tab_switch),
                                GetCtrlTabFlag(),
                                GetPropW(hwnd, KITTY_CTRLTAB_PROP) != NULL,
                                (void *)GetForegroundWindow());
        if (wParam == VK_TAB && (GetKeyState(VK_CONTROL) & 0x8000)) {
            if (conf_get_int(wgs->conf, CONF_ctrl_tab_switch) && GetCtrlTabFlag()) {
                /* Switch on the PRESS of Tab, once (not on auto-repeat, bit 30
                 * of lParam): classic KiTTY switched on the release, and a
                 * quick Ctrl+Tab whose Ctrl came up first did nothing. The
                 * release is swallowed here, or in the window switched to. */
                if (message == WM_KEYDOWN && !(lParam & (1 << 30))) {
                    int wx = GetClassLong(hwnd, GCL_CBWNDEXTRA);
                    struct ctrl_tab_info info = {
                        (GetKeyState(VK_SHIFT) & 0x8000) ? 1 : -1, hwnd, };
                    BOOL fgok = FALSE;
                    info.next_hi_date_time = info.self_hi_date_time =
                        GetWindowLong(hwnd, wx - 8);
                    info.next_lo_date_time = info.self_lo_date_time =
                        GetWindowLong(hwnd, wx - 4);
                    EnumWindows(CtrlTabWindowProc, (LPARAM)&info);
                    if (info.next != NULL && info.next != hwnd)
                        fgok = SetForegroundWindow(info.next);
                    kitty_ctrltab_trace("hwnd %p switch: next %p (visible %d, "
                                        "iconic %d), SetForegroundWindow %d, fg now %p",
                                        (void *)hwnd, (void *)info.next,
                                        info.next ? IsWindowVisible(info.next) : -1,
                                        info.next ? IsIconic(info.next) : -1,
                                        (int)fgok, (void *)GetForegroundWindow());
                    return 0;
                }
                return sw_DefWindowProc(hwnd, message, wParam, lParam);
            }
        }
        /* KiTTY keyboard shortcuts dispatcher. */
        if (GetShortcutsFlag()) {
            if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN) {
                if (ManageShortcuts(
                        wgs->term, wgs->conf, hwnd, clips_system, (int)wParam,
                        GetKeyState(VK_SHIFT)   & 0x8000,
                        GetKeyState(VK_CONTROL) & 0x8000,
                        (GetKeyState(VK_MENU) & 0x8000) || (GetKeyState(VK_LMENU) & 0x8000),
                        GetKeyState(VK_RMENU)   & 0x8000,
                        (GetKeyState(VK_RWIN) & 0x8000) || (GetKeyState(VK_LWIN) & 0x8000)))
                    return 0;
            }
        } else {
            /* The keys off: only the key of "Shortcuts on/off" is checked.
             * It switches them on again. */
            if ((message == WM_KEYDOWN || message == WM_SYSKEYDOWN) &&
                ShortcutsOffKey(
                    hwnd, (int)wParam,
                    GetKeyState(VK_SHIFT)   & 0x8000,
                    GetKeyState(VK_CONTROL) & 0x8000,
                    (GetKeyState(VK_MENU) & 0x8000) || (GetKeyState(VK_LMENU) & 0x8000),
                    GetKeyState(VK_RMENU)   & 0x8000,
                    (GetKeyState(VK_RWIN) & 0x8000) || (GetKeyState(VK_LWIN) & 0x8000)))
                return 0;
            if (GetProtectFlag() == 1)
                return 0;
        }
#endif
#ifdef MOD_FAR2L
        /* KiTTY: far2l extensions active but input locked - what the
         * dispatcher above did not take (the releases) goes nowhere, not
         * to far2l as a stray release event. */
        if (far2l_events_on(wgs) && far2l_input_locked())
            return 0;
#endif

        /*
         * We don't do TranslateMessage since it disassociates the
         * resulting CHAR message from the KEYDOWN that sparked it,
         * which we occasionally don't want. Instead, we process
         * KEYDOWN, and call the Win32 translator functions so that
         * we get the translations under _our_ control.
         */
        {
#ifdef MOD_PERSO
            /* KiTTY: room for a kitty keyboard protocol sequence with
             * alternates, event type and text (KKP_BUFFER_SIZE). */
            unsigned char buf[64];
#else
            unsigned char buf[20];
#endif
            int len;

            if (wParam == VK_PROCESSKEY || /* IME PROCESS key */
                wParam == VK_PACKET) {     /* 'this key is a Unicode char' */
                if (message == WM_KEYDOWN) {
                    MSG m;
                    m.hwnd = hwnd;
                    m.message = WM_KEYDOWN;
                    m.wParam = wParam;
                    m.lParam = lParam & 0xdfff;
                    TranslateMessage(&m);
                } else break; /* pass to Windows for default processing */
            } else {
                len = TranslateKey(wgs, message, wParam, lParam, buf);
                if (len == -1)
                    return sw_DefWindowProc(hwnd, message, wParam, lParam);

                if (len != 0) {
                    /*
                     * We need not bother about stdin backlogs
                     * here, because in GUI PuTTY we can't do
                     * anything about it anyway; there's no means
                     * of asking Windows to hold off on KEYDOWN
                     * messages. We _have_ to buffer everything
                     * we're sent.
                     */
                    term_keyinput(wgs->term, -1, buf, len);
                    show_mouseptr(wgs, false);
                }
            }
        }
        return 0;
      case WM_INPUTLANGCHANGE:
        /* wParam == Font number */
        /* lParam == Locale */
        set_input_locale(wgs, (HKL)lParam);
        sys_cursor_update(wgs);
        break;
      case WM_IME_STARTCOMPOSITION: {
        HIMC hImc = ImmGetContext(hwnd);
        ImmSetCompositionFont(hImc, &wgs->lfont);
        ImmReleaseContext(hwnd, hImc);
        break;
      }
      case WM_IME_COMPOSITION: {
        HIMC hIMC;
        int n;
        char *buff;

        if (osPlatformId == VER_PLATFORM_WIN32_WINDOWS ||
            osPlatformId == VER_PLATFORM_WIN32s)
            break; /* no Unicode */

        if ((lParam & GCS_RESULTSTR) == 0) /* Composition unfinished. */
            break; /* fall back to DefWindowProc */

        hIMC = ImmGetContext(hwnd);
        n = ImmGetCompositionStringW(hIMC, GCS_RESULTSTR, NULL, 0);

        if (n > 0) {
            int i;
            buff = snewn(n, char);
            ImmGetCompositionStringW(hIMC, GCS_RESULTSTR, buff, n);
            /*
             * Jaeyoun Chung reports that Korean character
             * input doesn't work correctly if we do a single
             * term_keyinputw covering the whole of buff. So
             * instead we send the characters one by one.
             */
            /* don't divide SURROGATE PAIR */
            if (wgs->ldisc) {
                for (i = 0; i < n; i += 2) {
                    WCHAR hs = *(unsigned short *)(buff+i);
                    if (IS_HIGH_SURROGATE(hs) && i+2 < n) {
                        WCHAR ls = *(unsigned short *)(buff+i+2);
                        if (IS_LOW_SURROGATE(ls)) {
                            term_keyinputw(
                                wgs->term, (unsigned short *)(buff+i), 2);
                            i += 2;
                            continue;
                        }
                    }
                    term_keyinputw(
                        wgs->term, (unsigned short *)(buff+i), 1);
                }
            }
            free(buff);
        }
        ImmReleaseContext(hwnd, hIMC);
        return 1;
      }

      case WM_IME_CHAR:
        if (wParam & 0xFF00) {
            char buf[2];

            buf[1] = wParam;
            buf[0] = wParam >> 8;
            term_keyinput(wgs->term, wgs->kbd_codepage, buf, 2);
        } else {
            char c = (unsigned char) wParam;
            term_seen_key_event(wgs->term);
            term_keyinput(wgs->term, wgs->kbd_codepage, &c, 1);
        }
        return (0);
      case WM_CHAR:
      case WM_SYSCHAR:
        /*
         * Nevertheless, we are prepared to deal with WM_CHAR
         * messages, should they crop up. So if someone wants to
         * post the things to us as part of a macro manoeuvre,
         * we're ready to cope.
         */
        if (unicode_window) {
            wchar_t c = wParam;

            if (IS_HIGH_SURROGATE(c)) {
                wgs->pending_surrogate = c;
            } else if (IS_SURROGATE_PAIR(wgs->pending_surrogate, c)) {
                wchar_t pair[2];
                pair[0] = wgs->pending_surrogate;
                pair[1] = c;
                term_keyinputw(wgs->term, pair, 2);
            } else if (!IS_SURROGATE(c)) {
                term_keyinputw(wgs->term, &c, 1);
            }
        } else {
            char c = (unsigned char)wParam;
            term_seen_key_event(wgs->term);
            if (wgs->ldisc)
                term_keyinput(wgs->term, CP_ACP, &c, 1);
        }
        return 0;
#ifdef MOD_PERSO
      case WM_KITTY_D2D_DISPLAY_REPAIR:
        kitty_d2d_display_repair(wgs);
        return 0;
      case WM_SETTINGCHANGE:
        /* KiTTY: the system switched between light and dark - a frame that
         * follows the system (Appearance = follow the system) follows now,
         * through the resting-state path so a workplace green is kept. */
        if (lParam && ((unicode_window && !wcscmp((const wchar_t *)lParam, L"ImmersiveColorSet")) ||
                       (!unicode_window && !strcmp((const char *)lParam, "ImmersiveColorSet")))) {
            /* ...and the menus: a system menu opened before the switch keeps
             * the theme it cached unless that cache is dropped. */
            kitty_theme_system_changed();
            kitty_frame_restore_resting();
            kitty_sb_redraw(wgs);      /* renderer=d2dcomp: our own bar too */
        }
        break;
#endif
      case WM_SYSCOLORCHANGE:
        if (conf_get_bool(wgs->conf, CONF_system_colour)) {
            /* Refresh palette from system colours. */
            term_notify_palette_changed(wgs->term);
            /* Force a repaint of the terminal window. */
            term_invalidate(wgs->term);
        }
        break;
      case WM_GOT_CLIPDATA:
        process_clipdata(wgs, (HGLOBAL)lParam, wParam);
        return 0;
#ifdef MOD_PERSO
      case WM_KITTY_D2D_OCCLUSION:      /* KiTTY: DXGI, hknet/KiTTY#88 */
        kitty_d2d_occlusion_msg(hwnd);
        return 0;
#endif
#ifdef MOD_PERSO
      case WM_KITTY_EVLOG_NOTE: {
        int lines;
        char *line = evnote_take(&kitty_evnote_queue, &lines);
        if (line)                      /* else an earlier message took it */
            kitty_evlog_show(wgs, line, lines);
        free(line);
        return 0;
      }
      case WM_KITTY_PORTFWD_FAIL:
        kitty_pf_fail_note(wgs, (char *)lParam);   /* takes the line */
        return 0;
      case WM_KITTY_PORTFWD_SETTINGS:
        /* the notice of a port forwarding not opened was clicked: Change
         * Settings of this session, on the Tunnels panel - forwardings
         * added, changed or removed there apply to the running connection */
        if (!wgs->reconfiguring) {
            kitty_cfgbox_open_on_panel("Connection/SSH/Tunnels");
            SendMessage(hwnd, WM_SYSCOMMAND, IDM_RECONF, 0);
            kitty_cfgbox_open_on_panel("");
        }
        return 0;
      case WM_KITTY_WORKPLACE_DISARM:
        /*
         * The "your workplace proxy did not answer" notice was clicked.
         *
         * It does NOT switch the mode off. Disarming a whole proxy setup from
         * one click on a notice is too much for a click to do, and the user may
         * well want the mode and simply be somewhere else for an hour. So this
         * opens a configuration window straight at Connection/Proxy, where the
         * switch, the proxy in use and the timeout are all in front of them and
         * the decision is theirs.
         *
         * A new window rather than this session's Change Settings: the Proxy
         * panel is not offered mid-session, so Change Settings would open on a
         * box that does not contain the thing they came for.
         */
        kitty_open_cfgpanel_window(hwnd, "Application/Workplace proxy");
        return 0;
      case WM_KITTY_FOREIGN_SESSIONS:
        /*
         * The "also showing your old sessions" notice was clicked. Same shape
         * as the two below: put the user in front of the setting rather than
         * changing it for them, in a NEW window - the Application tab is not
         * built mid-session, so Change Settings would open on a box that does
         * not contain what they clicked for.
         */
        kitty_open_cfgpanel_window(hwnd, "Application/Migration");
        return 0;
      case WM_KITTY_HOSTKEY_STORED: {
        /*
         * The "New host key stored" notice (kitty_hk00_ui.c) was clicked:
         * the Host Keys leaf in a NEW window, filtered to that host with the
         * new key selected - the Application tab is not built mid-session.
         * A quote in a host name cannot end the switch's value: it goes.
         */
        const char *host, *hash;
        if (kitty_hk00_ui_last_stored(&host, &hash)) {
            strbuf *sb = strbuf_new();
            put_dataz(sb, "-hkfilter \"");
            for (const char *p = host; *p; p++)
                if (*p != '"')
                    put_byte(sb, *p);
            put_fmt(sb, "\" -hkselect \"%s\"", hash);
            kitty_open_cfgpanel_window_args(hwnd, "Application/Security/Host Keys",
                                            sb->s);
            strbuf_free(sb);
        }
        return 0;
      }
      case WM_KITTY_AGENT_CHECKED:
        /* The agent check (kitty_win.c), called off the UI thread, found
         * that the program answering our agent requests is not ours, or
         * could not inspect it: show the notice here. wParam is the
         * verdict, lParam the text, ours to free (the notice does). */
        kitty_agent_unverified_notice((int)wParam, (char *)lParam);
        return 0;
      case WM_KITTY_AGENT_UNVERIFIED:
        /*
         * The "SSH agent not verified" notice (kitty_win.c) was clicked.
         * Same shape as the workplace notice above: put the user in front
         * of the page rather than changing anything for them - Trusted
         * Agents, where the program can be trusted - and a NEW window
         * rather than Change Settings, because the Application panels are
         * not offered mid-session.
         */
        kitty_open_cfgpanel_window(hwnd, "Application/Security/Trusted Agents");
        return 0;
#endif
      default:
#ifdef MOD_PERSO
        /* KiTTY: the Appearance setting was stored, here or in another KiTTY++
         * window (kitty_theme_announce_change). The terminal is not a themed
         * dialog, so it re-reads here what the subclass re-reads there: the
         * cache dropped, the preference read again from this copy's own store,
         * the popup menus' app mode set from it. Then the FRAME only - title
         * bar, border, scroll bar - through the resting-state path, the one a
         * system switch takes (a workplace green stays green). The terminal's
         * colours, its renderer and its layered state are not touched. Only
         * when the darkness moved: an unchanged store leaves a clipboard tint
         * that is up at the moment alone. */
        if (kitty_theme_is_change_message(message)) {
            bool was_dark;
            kitty_theme_app_pref_forget();
            kitty_theme_app_mode(kitty_theme_app_pref());
            kitty_theme_follow_store();   /* the dialogs this process has open */
            if (!kitty_theme_frame_dark(MainHwnd, &was_dark) ||
                was_dark != kitty_theme_app_dark())
                kitty_frame_restore_resting();
            kitty_sb_redraw(wgs);      /* renderer=d2dcomp: our own bar too */
            /* the strength of the OSC 3008 tint is an Appearance setting */
            kitty_ctx_tint_forget();
            kitty_evlog_forget();       /* the Event Log badge's seconds */
            if (kitty_ctx_tint_apply(wgs))
                kitty_ctx_tint_repaint(wgs);
            /* the breadcrumb's colours and its opacity, an Appearance setting too */
            kitty_ctxcrumb_restyle();
            kitty_switchnotice_restyle();  /* the notices' colours too */
            return 0;
        }
#endif
        if (message == wm_mousewheel || message == WM_MOUSEWHEEL
                                                || message == WM_MOUSEHWHEEL) {
            bool shift_pressed = false, control_pressed = false;

            if (message == WM_MOUSEWHEEL || message == WM_MOUSEHWHEEL) {
                wgs->wheel_accumulator += (short)HIWORD(wParam);
                shift_pressed=LOWORD(wParam) & MK_SHIFT;
                control_pressed=LOWORD(wParam) & MK_CONTROL;
            } else {
                BYTE keys[256];
                wgs->wheel_accumulator += (int)wParam;
                if (GetKeyboardState(keys)!=0) {
                    shift_pressed=keys[VK_SHIFT]&0x80;
                    control_pressed=keys[VK_CONTROL]&0x80;
                }
            }

            /* process events when the threshold is reached */
            while (abs(wgs->wheel_accumulator) >= WHEEL_DELTA) {
                int b;

                /* reduce amount for next time */
                if (wgs->wheel_accumulator > 0) {
                    b = message == WM_MOUSEHWHEEL ? MBT_WHEEL_RIGHT : MBT_WHEEL_UP;
                    wgs->wheel_accumulator -= WHEEL_DELTA;
                } else if (wgs->wheel_accumulator < 0) {
                    b =  message == WM_MOUSEHWHEEL ? MBT_WHEEL_LEFT : MBT_WHEEL_DOWN;
                    wgs->wheel_accumulator += WHEEL_DELTA;
                } else
                    break;

                if (wgs->send_raw_mouse &&
                    !(conf_get_bool(wgs->conf, CONF_mouse_override) &&
                      shift_pressed)) {
                    /* Mouse wheel position is in screen coordinates for
                     * some reason */
                    POINT p;
                    p.x = X_POS(lParam); p.y = Y_POS(lParam);
                    if (ScreenToClient(hwnd, &p)) {
#ifdef MOD_FAR2L
                        /* KiTTY: far2l extensions active - one far2l
                         * wheel event per notch instead. */
                        if (far2l_events_on(wgs))
                            far2l_mouse_wheel(
                                wgs, message == WM_MOUSEHWHEEL,
                                (b == MBT_WHEEL_UP || b == MBT_WHEEL_RIGHT) ?
                                F2L_WHEEL_NOTCH : -F2L_WHEEL_NOTCH,
                                (message == WM_MOUSEWHEEL ||
                                 message == WM_MOUSEHWHEEL) ?
                                LOWORD(wParam) : 0,
                                TO_CHR_X(p.x), TO_CHR_Y(p.y));
                        else
#endif
                        /* send a mouse-down followed by a mouse up */
                        term_mouse(wgs->term, b, translate_button(wgs, b),
                                   MA_CLICK,
                                   TO_CHR_X(p.x),
                                   TO_CHR_Y(p.y), shift_pressed,
                                   control_pressed, is_alt_pressed());
                    } /* else: not sure when this can fail */
                }
#ifdef MOD_PERSO
                else if (control_pressed && message != WM_MOUSEHWHEEL) {
                    /* KiTTY: Ctrl + mouse wheel = zoom the terminal font, via the
                     * same path as the Font Up/Down menu items. MOD_PERSO only:
                     * kitty_font_resize() lives in kitty_bridge.c, which the stock
                     * putty build (which also compiles this file) does not link. */
                    kitty_font_resize(wgs->term, wgs->conf,
                                      b == MBT_WHEEL_UP ? 1 : -1);
                }
#endif
                else if (message != WM_MOUSEHWHEEL) {
#ifdef MOD_PERSO
                    /*
                     * KiTTY: how far one wheel notch scrolls, from
                     * CONF_scrolllines ("Lines at a time" / LinesAtAScroll).
                     *
                     *   -1  half a screen - the default, and what this did
                     *       unconditionally before, so nobody's scrolling moves
                     *       unless they ask for it
                     *   -2  a whole screen
                     *    N  that many lines, for N > 0
                     *
                     * Anything below -2 is a value nobody meant; 3 lines is the
                     * Windows convention and beats scrolling by a negative
                     * number of lines.
                     *
                     * The setting has been on the Window panel and in every
                     * saved session all along - nothing read it, so it did
                     * nothing at all. */
                    int lines;
                    {
                        int cs = conf_get_int(wgs->conf, CONF_scrolllines);
                        lines = (cs == -1) ? wgs->term->rows / 2 :
                                (cs == -2) ? wgs->term->rows :
                                (cs   <  0) ? 3 : cs;
                        if (lines < 1)
                            lines = 1;   /* 0 would make the wheel do nothing */
                    }
                    term_scroll(wgs->term, 0,
                                b == MBT_WHEEL_UP ? -lines : lines);
#else
                    /* trigger a scroll */
                    term_scroll(wgs->term, 0,
                                b == MBT_WHEEL_UP ?
                                -wgs->term->rows / 2 : wgs->term->rows / 2);
#endif
                }
            }
            return 0;
        }
    }

    /*
     * Any messages we don't process completely above are passed through to
     * DefWindowProc() for default processing.
     */
    return sw_DefWindowProc(hwnd, message, wParam, lParam);
}

/*
 * Move the system caret. (We maintain one, even though it's
 * invisible, for the benefit of blind people: apparently some
 * helper software tracks the system caret, so we should arrange to
 * have one.)
 */
static void wintw_set_cursor_pos(TermWin *tw, int x, int y)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    int cx, cy;

    if (!wgs->term->has_focus) return;

    /*
     * Avoid gratuitously re-updating the cursor position and IMM
     * window if there's no actual change required.
     */
    cx = col_to_px(wgs, x, wgs->font_width);
    cy = row_to_px(wgs, y);
    if (cx == wgs->caret_x && cy == wgs->caret_y)
        return;
    wgs->caret_x = cx;
    wgs->caret_y = cy;

    sys_cursor_update(wgs);
}

static void sys_cursor_update(WinGuiSeat *wgs)
{
    COMPOSITIONFORM cf;
    HIMC hIMC;

    if (!wgs->term->has_focus) return;

    if (wgs->caret_x < 0 || wgs->caret_y < 0)
        return;

    SetCaretPos(wgs->caret_x, wgs->caret_y);

    /* IMM calls on Win98 and beyond only */
    if (osPlatformId == VER_PLATFORM_WIN32s) return; /* 3.11 */

    if (osPlatformId == VER_PLATFORM_WIN32_WINDOWS &&
        osMinorVersion == 0) return; /* 95 */

    /* we should have the IMM functions */
    hIMC = ImmGetContext(wgs->term_hwnd);
    cf.dwStyle = CFS_POINT;
    cf.ptCurrentPos.x = wgs->caret_x;
    cf.ptCurrentPos.y = wgs->caret_y;
    ImmSetCompositionWindow(hIMC, &cf);

    ImmReleaseContext(wgs->term_hwnd, hIMC);
}

static void draw_horizontal_line_on_text(
    WinGuiSeat *wgs, int y, int lattr, RECT line_box, COLORREF colour)
{
    if (lattr == LATTR_TOP || lattr == LATTR_BOT) {
        y *= 2;
        if (lattr == LATTR_BOT)
            y -= wgs->font_height;
    }

    if (!(0 <= y && y < wgs->font_height))
        return;

    kp_line(wgs->painter, line_box.left, line_box.top + y,
            line_box.right, line_box.top + y, colour);
}

/*
 * KiTTY: a row of the cell for the underline, mapped as the helper above
 * maps it for double-height lines; false when it falls outside the cell.
 */
static bool underline_row(WinGuiSeat *wgs, int y, int lattr, int *out)
{
    if (lattr == LATTR_TOP || lattr == LATTR_BOT) {
        y *= 2;
        if (lattr == LATTR_BOT)
            y -= wgs->font_height;
    }
    if (!(0 <= y && y < wgs->font_height))
        return false;
    *out = y;
    return true;
}

/*
 * KiTTY: the underline in the style SGR 4:n chose (UL_STYLE_*). Every
 * pattern takes its phase from the window x, not from the run's left edge:
 * a partial redraw repaints a single run, and patterns started per run would
 * show seams. Lines are clamped into the cell; the same pixels go to both
 * renderers (kp_line / kp_pixel), so GDI and Direct2D match.
 */
static void draw_underline_styled(
    WinGuiSeat *wgs, int style, int lattr, RECT box, COLORREF colour)
{
    int y = wgs->descent, fh = wgs->font_height, row, x;

    switch (style) {
      case UL_STYLE_DOUBLE: {
        int y2 = (y + 2 < fh) ? y + 2 : y - 2;
        draw_horizontal_line_on_text(wgs, y, lattr, box, colour);
        draw_horizontal_line_on_text(wgs, y2, lattr, box, colour);
        break;
      }
      case UL_STYLE_DOTTED:
        if (!underline_row(wgs, y, lattr, &row))
            break;
        for (x = box.left; x < box.right; x++)
            if (!(x & 1))
                kp_pixel(wgs->painter, x, box.top + row, colour);
        break;
      case UL_STYLE_DASHED: {
        int dash = wgs->font_width / 2, gap = wgs->font_width / 4, period;
        if (dash < 2) dash = 2;
        if (gap < 1) gap = 1;
        period = dash + gap;
        if (!underline_row(wgs, y, lattr, &row))
            break;
        for (x = box.left; x < box.right; ) {
            int ph = x % period, end;
            if (ph >= dash) {               /* in a gap: to the next dash */
                x += period - ph;
                continue;
            }
            end = x + (dash - ph);
            if (end > box.right)
                end = box.right;
            kp_line(wgs->painter, x, box.top + row, end, box.top + row, colour);
            x = end;
        }
        break;
      }
      case UL_STYLE_CURLY: {
        /* a triangle wave, amplitude 1 (2 on large fonts), one period per
         * cell; its centre is moved up when the cell has no room below */
        int a = (fh >= 24) ? 2 : 1, p = wgs->font_width, base = y;
        if (p < 4) p = 4;
        if (base + a > fh - 1) base = fh - 1 - a;
        if (base - a < 0) base = a;
        for (x = box.left; x < box.right; x++) {
            int q = ((x % p) * 4 * a) / p;          /* 0 .. 4a-1 */
            int dy = (q <= 2 * a) ? q - a : 3 * a - q;
            if (underline_row(wgs, base + dy, lattr, &row))
                kp_pixel(wgs->painter, x, box.top + row, colour);
        }
        break;
      }
      default:                              /* UL_STYLE_SINGLE */
        draw_horizontal_line_on_text(wgs, y, lattr, box, colour);
        break;
    }
}

#ifdef MOD_PERSO
/* KiTTY: set while do_text_internal draws a run again with its neighbours'
 * glyphs (wintw_draw_fringe): the rectangle of that run. */
static const RECT *kitty_fringe_clip = NULL;
#endif

/*
 * The colours a cell's text and background are drawn in, from its
 * attributes: reverse video, bold and blink brightening, the TuTTY slots,
 * true colour and dim. is_cursor: the attributes carry the block cursor's
 * own colours, which bold and the slots leave alone. Shared by the text
 * drawing and, for Ease blinking, the cursor's fade toward the cell.
 */
static void cell_colours(WinGuiSeat *wgs, unsigned long attr,
                         truecolour truecolour, bool is_cursor,
                         COLORREF *fgp, COLORREF *bgp)
{
    COLORREF fg, bg;
    int nfg, nbg, t;

    nfg = ((attr & ATTR_FGMASK) >> ATTR_FGSHIFT);
    nbg = ((attr & ATTR_BGMASK) >> ATTR_BGSHIFT);
    if (attr & ATTR_REVERSE) {
        struct optionalrgb trgb;

        t = nfg;
        nfg = nbg;
        nbg = t;

        trgb = truecolour.fg;
        truecolour.fg = truecolour.bg;
        truecolour.bg = trgb;
    }
    if (wgs->bold_colours && (attr & ATTR_BOLD) && !is_cursor) {
        if (nfg < 16) nfg |= 8;
        else if (nfg >= 256) nfg |= 1;
    }
    if (wgs->bold_colours && (attr & ATTR_BLINK)) {
        if (nbg < 16) nbg |= 8;
        else if (nbg >= 256) nbg |= 1;
    }
#ifdef MOD_TUTTYCOLOR
    /* KiTTY (TuTTY): colour underlined text with the dedicated under_fg slot. */
    if ((attr & ATTR_UNDER) && !is_cursor &&
        conf_get_int(wgs->conf, CONF_under_colour))
        nfg = OSC4_COLOUR_under_fg;
#endif
#ifdef MOD_TUTTYCOLOR
    /* KiTTY (TuTTY): colour the selection with the dedicated sel_fg/sel_bg
     * slots instead of reverse-video. terminal.c only sets ATTR_SELECTED
     * when CONF_sel_colour is on, so no extra conf check is needed here. */
    if ((attr & ATTR_SELECTED) && !is_cursor) {
        nfg = OSC4_COLOUR_sel_fg;
        nbg = OSC4_COLOUR_sel_bg;
        /* Palette slots must override any 24-bit truecolour on the cell,
         * otherwise the truecolour.fg.enabled branch below ignores nfg/nbg. */
        truecolour.fg.enabled = false;
        truecolour.bg.enabled = false;
    }
#endif
    if (!wgs->pal && truecolour.fg.enabled)
        fg = RGB(truecolour.fg.r, truecolour.fg.g, truecolour.fg.b);
    else
        fg = wgs->colours[nfg];

    if (!wgs->pal && truecolour.bg.enabled)
        bg = RGB(truecolour.bg.r, truecolour.bg.g, truecolour.bg.b);
    else
        bg = wgs->colours[nbg];

    if (!wgs->pal && (attr & ATTR_DIM)) {
        fg = RGB(GetRValue(fg) * 2 / 3,
                 GetGValue(fg) * 2 / 3,
                 GetBValue(fg) * 2 / 3);
    }
    *fgp = fg;
    *bgp = bg;
}

#ifdef MOD_PERSO
/* KiTTY: Ease blinking - colour a at level 255, colour b at level 0 */
static COLORREF kitty_fade_mix(COLORREF a, COLORREF b, int level)
{
    int r = (GetRValue(a) * level + GetRValue(b) * (255 - level) + 127) / 255;
    int g = (GetGValue(a) * level + GetGValue(b) * (255 - level) + 127) / 255;
    int bl = (GetBValue(a) * level + GetBValue(b) * (255 - level) + 127) / 255;
    return RGB(r, g, bl);
}
#endif

/*
 * Draw a line of text in the window, at given character
 * coordinates, in given attributes.
 *
 * We are allowed to fiddle with the contents of `text'.
 */
static void do_text_internal(
    WinGuiSeat *wgs, int x, int y, wchar_t *text, int len,
    unsigned long attr, int lattr, truecolour truecolour)
{
    COLORREF fg, bg;
    int nfont;
    RECT line_box;
    bool force_manual_underline = false;
    int fnt_width, char_width;
    int text_adjust = 0;
    int xoffset = 0;
    int maxlen, remaining;
    bool opaque;
    bool is_cursor = false;
    int *lpDx = NULL;
    size_t lpDx_len = 0;
    bool use_lpDx;
    wchar_t *wbuf = NULL;
    char *cbuf = NULL;
    size_t wbuflen = 0, cbuflen = 0;
    int len2; /* for SURROGATE PAIR */
#ifdef MOD_PERSO
    /* KiTTY: the prompt marks ride in lattr; the failed one is drawn. */
    bool failed_mark = (lattr & LATTR_FAILED) &&
                       conf_get_bool(wgs->conf, CONF_failed_marks);
#endif

    lattr &= LATTR_MODE;

    char_width = fnt_width = wgs->font_width * (1 + (lattr != LATTR_NORM));

    if (attr & ATTR_WIDE)
        char_width *= 2;

    /* Only want the left half of double width lines */
    if (lattr != LATTR_NORM && x*2 >= wgs->term->cols)
        return;

#ifdef MOD_PERSO
    /* Capture character coords before the pixel conversion below, for the URL
     * hyperlink underline span test at the end of this function. */
    int kitty_url_col = x, kitty_url_row = y;
#endif

    x = col_to_px(wgs, x, fnt_width);
    y = row_to_px(wgs, y);

#ifdef MOD_PERSO
    /* KiTTY: the cell's own colours, which a fading cursor mixes with */
    unsigned long cell_attr = attr;
    struct truecolour cell_tc = truecolour;   /* the parameter hides the type name */
#endif
    if ((attr & ATTR_ACTCURS) &&
#ifdef MOD_PERSO
        /* KiTTY: the shape a program set with DECSCUSR, else the session's */
        (term_cursor_type(wgs->term, wgs->cursor_type) == CURSOR_BLOCK ||
         wgs->term->big_cursor)) {
#else
        (wgs->cursor_type == CURSOR_BLOCK || wgs->term->big_cursor)) {
#endif
        truecolour.fg = truecolour.bg = optionalrgb_none;
        /* KiTTY: the underline keeps its style, in the cursor's text colour */
        truecolour.ul.mode &= UL_STYLE_MASK;
        attr &= ~(ATTR_REVERSE|ATTR_BLINK|ATTR_COLOURS|ATTR_DIM);
        /* cursor fg and bg */
        attr |= (260 << ATTR_FGSHIFT) | (261 << ATTR_BGSHIFT);
        is_cursor = true;
    }

    nfont = 0;
    if (wgs->vtmode == VT_POORMAN && lattr != LATTR_NORM) {
        /* Assume a poorman font is borken in other ways too. */
        lattr = LATTR_WIDE;
    } else
        switch (lattr) {
          case LATTR_NORM:
            break;
          case LATTR_WIDE:
            nfont |= FONT_WIDE;
            break;
          default:
            nfont |= FONT_WIDE + FONT_HIGH;
            break;
        }
    if (attr & ATTR_NARROW)
        nfont |= FONT_NARROW;

#ifdef USES_VTLINE_HACK
    /* Special hack for the VT100 linedraw glyphs. */
    if (text[0] >= 0x23BA && text[0] <= 0x23BD) {
        switch ((unsigned char) (text[0])) {
          case 0xBA:
            text_adjust = -2 * wgs->font_height / 5;
            break;
          case 0xBB:
            text_adjust = -1 * wgs->font_height / 5;
            break;
          case 0xBC:
            text_adjust = wgs->font_height / 5;
            break;
          case 0xBD:
            text_adjust = 2 * wgs->font_height / 5;
            break;
        }
        if (lattr == LATTR_TOP || lattr == LATTR_BOT)
            text_adjust *= 2;
        text[0] = wgs->ucsdata.unitab_xterm['q'];
        if (attr & ATTR_UNDER) {
            attr &= ~ATTR_UNDER;
            force_manual_underline = true;
        }
    }
#endif

#ifdef MOD_PERSO
    /*
     * KiTTY line spacing: push the glyph down by half the cell's spare height,
     * so the extra is shared above and below the text. Every glyph draw in this
     * function offsets by text_adjust, so one addition covers them all - and it
     * happens AFTER the VT100 linedraw hack above, which ASSIGNS text_adjust
     * rather than adding to it and would otherwise throw the shift away. The
     * background rectangles do not use text_adjust, so they keep filling the
     * whole, taller cell.
     */
    text_adjust += wgs->font_yshift;
#endif

    /* Anything left as an original character set is unprintable. */
    if (DIRECT_CHAR(text[0]) &&
        (len < 2 || !IS_SURROGATE_PAIR(text[0], text[1]))) {
        int i;
        for (i = 0; i < len; i++)
            text[i] = 0xFFFD;
    }

    /* OEM CP */
    if ((text[0] & CSET_MASK) == CSET_OEMCP)
        nfont |= FONT_OEM;

    if (wgs->bold_font_mode == BOLD_FONT && (attr & ATTR_BOLD))
        nfont |= FONT_BOLD;
    /* KiTTY: the font's own underline only for the plain single line in the
     * text colour; a styled or coloured one (SGR 4:n, 58) is drawn by hand,
     * or the font's solid line would show under the wave or the dots */
    if ((attr & ATTR_UNDER) && truecolour.ul.mode != 0)
        force_manual_underline = true;
    else if (wgs->und_mode == UND_FONT && (attr & ATTR_UNDER))
        nfont |= FONT_UNDERLINE;
    another_font(wgs, nfont);
    if (!wgs->fonts[nfont]) {
        if (nfont & FONT_UNDERLINE)
            force_manual_underline = true;
        /* Don't do the same for manual bold, it could be bad news. */

        nfont &= ~(FONT_BOLD | FONT_UNDERLINE);
    }
    another_font(wgs, nfont);
    if (!wgs->fonts[nfont])
        nfont = FONT_NORMAL;
    cell_colours(wgs, attr, truecolour, is_cursor, &fg, &bg);
#ifdef MOD_PERSO
    /* KiTTY: Ease blinking - the cursor part-faded shows its colours mixed
     * with the cell's own, blinking text part-faded mixes into its
     * background. Colours, not alpha: the same pixels on GDI and Direct2D. */
    if (is_cursor) {
        int level = term_blink_level(wgs->term, false);
        if (level < 255) {
            COLORREF cfg, cbg;
            cell_colours(wgs, cell_attr, cell_tc, false, &cfg, &cbg);
            fg = kitty_fade_mix(fg, cfg, level);
            bg = kitty_fade_mix(bg, cbg, level);
        }
    } else if (attr & ATTR_FADE) {
        fg = kitty_fade_mix(fg, bg, term_blink_level(wgs->term, true));
    }
#endif

    line_box.left = x;
    line_box.top = y;
    line_box.right = x + char_width * len;
    line_box.bottom = y + wgs->font_height;
    /* adjust line_box.right for SURROGATE PAIR & VARIATION SELECTOR */
    {
        int i;
        int rc_width = 0;
        for (i = 0; i < len ; i++) {
            if (i+1 < len && IS_HIGH_VARSEL(text[i], text[i+1])) {
                i++;
            } else if (i+1 < len && IS_SURROGATE_PAIR(text[i], text[i+1])) {
                rc_width += char_width;
                i++;
            } else if (IS_LOW_VARSEL(text[i])) {
                /* do nothing */
            } else {
                rc_width += char_width;
            }
        }
        line_box.right = line_box.left + rc_width;
    }

    /* Only want the left half of double width lines */
    if (line_box.right > col_to_px(wgs, wgs->term->cols, wgs->font_width))
        line_box.right = col_to_px(wgs, wgs->term->cols, wgs->font_width);

#ifdef MOD_PERSO
    /* KiTTY: a fringe draw: the text starts at the neighbour's cell, the
     * run's rectangle is the clip */
    bool fringe = kitty_fringe_clip != NULL;
    if (fringe)
        line_box = *kitty_fringe_clip;
#endif

    if (wgs->font_varpitch) {
        /*
         * If we're using a variable-pitch font, we unconditionally
         * draw the glyphs one at a time and centre them in their
         * character cells (which means in particular that we must
         * disable the lpDx mechanism). This gives slightly odd but
         * generally reasonable results.
         */
        xoffset = char_width / 2;
        use_lpDx = false;
        maxlen = 1;
    } else {
        /*
         * In a fixed-pitch font, we draw the whole string in one go
         * in the normal way.
         */
        xoffset = 0;
        use_lpDx = true;
        maxlen = len;
    }
    /* Font, colours, background mode and alignment for the runs below. */
    kp_style(wgs->painter, wgs->fonts[nfont], fg, bg,
             !(attr & TATTR_COMBINING), wgs->font_varpitch);

    opaque = true;                     /* start by erasing the rectangle */
#ifdef MOD_BACKGROUNDIMAGE
    /*
     * KiTTY background-image compositing, adapted to 0.84's direct-to-window
     * paint path (0.76b used a textdc back-buffer that 0.84 removed). For
     * cells whose background is the terminal default background AND a
     * background image is loaded, blit the matching region of the desktop-
     * sized background DC straight into this cell's rectangle, then draw the
     * glyphs with a TRANSPARENT background so the image shows through. Cells
     * with a non-default background (selections, colour runs, the cursor)
     * keep the normal opaque fill, exactly as without an image. Entirely
     * inert when no image is loaded (backgrounddc == NULL), so normal
     * rendering is provably unchanged.
     */
    {
        extern HDC backgrounddc;       /* kitty_image.c, NULL until loaded */
        if (opaque && backgrounddc && bg == wgs->colours[258] &&
            line_box.right > line_box.left) {
            POINT bgloc;
            extern int kitty_bg_origin_x, kitty_bg_origin_y;
            bgloc.x = line_box.left;
            bgloc.y = line_box.top;
            /* backgrounddc holds the image in screen coordinates of the
             * virtual desktop, whose origin need not be (0,0) */
            ClientToScreen(wgs->term_hwnd, &bgloc);
            kp_blit_background(wgs->painter, &line_box, backgrounddc,
                               bgloc.x - kitty_bg_origin_x,
                               bgloc.y - kitty_bg_origin_y);
            kp_opaque(wgs->painter, false);
            opaque = false;            /* don't ETO_OPAQUE over the image */
        }
    }
#endif
#ifdef MOD_PERSO
    /* KiTTY: kitty graphics pictures under the text (z < 0), between the
     * background and the glyphs */
    if (kitty_gfx_under_run(wgs, &line_box, bg, !opaque, is_cursor)) {
        kp_opaque(wgs->painter, false);
        opaque = false;
    }
#endif
    for (remaining = len; remaining > 0;
         text += len, remaining -= len, x += char_width * len2) {
        len = (maxlen < remaining ? maxlen : remaining);
        /* don't divide SURROGATE PAIR and VARIATION SELECTOR */
        len2 = len;
        if (maxlen == 1) {
            if (remaining >= 1 && IS_SURROGATE_PAIR(text[0], text[1]))
                len++;
            if (remaining-len >= 1 && IS_LOW_VARSEL(text[len]))
                len++;
            else if (remaining-len >= 2 &&
                     IS_HIGH_VARSEL(text[len], text[len+1]))
                len += 2;
        }

        if (len > lpDx_len)
            sgrowarray(lpDx, lpDx_len, len);

        {
            int i;
            /* only last char has dx width in SURROGATE PAIR and
             * VARIATION sequence */
            for (i = 0; i < len; i++) {
                lpDx[i] = char_width;
                if (i+1 < len && IS_HIGH_VARSEL(text[i], text[i+1])) {
                    if (i > 0) lpDx[i-1] = 0;
                    lpDx[i] = 0;
                    i++;
                    lpDx[i] = char_width;
                } else if (i+1 < len && IS_SURROGATE_PAIR(text[i],text[i+1])) {
                    lpDx[i] = 0;
                    i++;
                    lpDx[i] = char_width;
                } else if (IS_LOW_VARSEL(text[i])) {
                    if (i > 0) lpDx[i-1] = 0;
                    lpDx[i] = char_width;
                }
            }
        }

        /* We're using a private area for direct to font. (512 chars.) */
        if (wgs->ucsdata.dbcs_screenfont &&
            (text[0] & CSET_MASK) == CSET_ACP) {
            /* Ho Hum, dbcs fonts are a PITA! */
            /* To display on W9x I have to convert to UCS */
            int nlen, mptr;

            sgrowarray(wbuf, wbuflen, len);
            for (nlen = mptr = 0; mptr<len; mptr++) {
                wbuf[nlen] = 0xFFFD;
                if (IsDBCSLeadByteEx(wgs->ucsdata.font_codepage,
                                     (BYTE) text[mptr])) {
                    char dbcstext[2];
                    dbcstext[0] = text[mptr] & 0xFF;
                    dbcstext[1] = text[mptr+1] & 0xFF;
                    lpDx[nlen] += char_width;
                    MultiByteToWideChar(
                        wgs->ucsdata.font_codepage, MB_USEGLYPHCHARS,
                        dbcstext, 2, wbuf+nlen, 1);
                    mptr++;
                } else {
                    char dbcstext[1];
                    dbcstext[0] = text[mptr] & 0xFF;
                    MultiByteToWideChar(
                        wgs->ucsdata.font_codepage, MB_USEGLYPHCHARS,
                        dbcstext, 1, wbuf+nlen, 1);
                }
                nlen++;
            }
            if (nlen <= 0)
                goto out;                /* Eeek! */

            kp_text_w(wgs->painter, x + xoffset,
                      y - wgs->font_height * (lattr == LATTR_BOT) + text_adjust,
                      &line_box, opaque, wbuf, nlen, (use_lpDx ? lpDx : NULL));
            if (wgs->bold_font_mode == BOLD_SHADOW && (attr & ATTR_BOLD)) {
                kp_opaque(wgs->painter, false);
                kp_text_w(wgs->painter, x + xoffset - 1,
                          y - wgs->font_height * (lattr == LATTR_BOT) + text_adjust,
                          &line_box, false, wbuf, nlen,
                          (use_lpDx ? lpDx : NULL));
            }

            lpDx[0] = -1;
        } else if (DIRECT_FONT(text[0])) {
            sgrowarray(cbuf, cbuflen, len);
            for (size_t i = 0; i < len; i++)
                cbuf[i] = text[i] & 0xFF;

            kp_text_a(wgs->painter, x + xoffset,
                      y - wgs->font_height * (lattr == LATTR_BOT) + text_adjust,
                      &line_box, opaque, cbuf, len, (use_lpDx ? lpDx : NULL));
            if (wgs->bold_font_mode == BOLD_SHADOW && (attr & ATTR_BOLD)) {
                kp_opaque(wgs->painter, false);

                /* GRR: This draws the character outside its box and
                 * can leave 'droppings' even with the clip box! I
                 * suppose I could loop it one character at a time ...
                 * yuk.
                 *
                 * Or ... I could do a test print with "W", and use +1
                 * or -1 for this shift depending on if the leftmost
                 * column is blank...
                 */
                kp_text_a(wgs->painter, x + xoffset - 1,
                          y - wgs->font_height * (lattr == LATTR_BOT) + text_adjust,
                          &line_box, false, cbuf, len,
                          (use_lpDx ? lpDx : NULL));
            }
        } else {
            /* And 'normal' unicode characters */
            sgrowarray(wbuf, wbuflen, len);
            for (int i = 0; i < len; i++)
                wbuf[i] = text[i];

#ifdef MOD_PERSO
            /* KiTTY font fallback (cyd01/KiTTY#555): when a character here
             * is missing from the primary font but present in a configured
             * fallback font, draw per-font runs instead. The all-primary
             * case (the overwhelmingly common one) stays on general_textout
             * below, keeping RTL handling and Windows' built-in font
             * linking exactly as before. */
            WinFB_Run fb_runs[WINFB_MAX_RUNS];
            int fb_nruns = winfb_split(wbuf, len, fb_runs, WINFB_MAX_RUNS);
            /* The fallback module draws with GDI itself; a painter with no
             * DC (a GPU renderer) has its own fallback, so its runs go the
             * ordinary way below. The DC is asked for only when fallback
             * runs are due: handing it out makes the GDI painter forget
             * which style its DC holds (paint-gdi.c). */
            HDC fb_hdc = NULL;
            if (fb_nruns > 1 || (fb_nruns == 1 && fb_runs[0].slot >= 0))
                fb_hdc = kp_hdc(wgs->painter);
            if (fb_hdc) {
                winfb_draw_runs(
                    fb_hdc, x + xoffset,
                    y - wgs->font_height * (lattr==LATTR_BOT) + text_adjust,
                    &line_box, wbuf, len, (use_lpDx ? lpDx : NULL),
                    fb_runs, fb_nruns,
                    opaque && !(attr & TATTR_COMBINING),
                    (nfont & FONT_BOLD) != 0, false,
                    (nfont & FONT_UNDERLINE) != 0);
            } else
#endif
            /* print Glyphs as they are, without Windows' Shaping*/
            kp_text_general(
                wgs->painter, x + xoffset,
                y - wgs->font_height * (lattr==LATTR_BOT) + text_adjust,
                &line_box, opaque && !(attr & TATTR_COMBINING),
                wgs->font_varpitch, wbuf, len, lpDx);

            /* And the shadow bold hack. */
            if (wgs->bold_font_mode == BOLD_SHADOW && (attr & ATTR_BOLD)) {
                kp_opaque(wgs->painter, false);
                kp_text_w(wgs->painter, x + xoffset - 1,
                          y - wgs->font_height * (lattr == LATTR_BOT) + text_adjust,
                          &line_box, false, wbuf, len,
                          (use_lpDx ? lpDx : NULL));
            }
        }

        /*
         * If we're looping round again, stop erasing the background
         * rectangle.
         */
        kp_opaque(wgs->painter, false);
        opaque = false;
    }

#ifdef MOD_PERSO
    if (fringe)
        goto out;                      /* KiTTY: the run has no lines */
#endif

    if (lattr != LATTR_TOP &&
        (force_manual_underline || (wgs->und_mode == UND_LINE &&
                                    (attr & ATTR_UNDER)))) {
        /* KiTTY: the underline colour (SGR 58) where one is set, else the
         * text's - so DIM and the TuTTY under_fg slot still apply to it */
        COLORREF ulc = fg;
        if ((truecolour.ul.mode & UL_COLOUR_MASK) == UL_COLOUR_RGB && !wgs->pal)
            ulc = RGB(truecolour.ul.r, truecolour.ul.g, truecolour.ul.b);
        else if ((truecolour.ul.mode & UL_COLOUR_MASK) == UL_COLOUR_INDEX)
            ulc = wgs->colours[truecolour.ul.r];
        draw_underline_styled(wgs, truecolour.ul.mode & UL_STYLE_MASK,
                              lattr, line_box, ulc);
    }

    if (attr & ATTR_STRIKE)
        draw_horizontal_line_on_text(wgs, wgs->font_strikethrough_y, lattr,
                                     line_box, fg);

#ifdef MOD_PERSO
    /* KiTTY URL hyperlink underline: underline the cells of this run that fall
     * inside a detected link region.  The underline-enabled conf lookup is
     * hoisted out here, once per text run, rather than paid per cell.
     * Coalesce contiguous link cells into spans so we issue one line per span
     * rather than per cell. */
    if (lattr != LATTR_TOP && GetHyperlinkFlag() &&
        conf_get_int(wgs->conf, CONF_url_underline)) {
        int kk, span0 = -1;
        int mode = conf_get_int(wgs->conf, CONF_url_underline);   /* 1 Always, 2 On hover */
        for (kk = 0; kk <= len; kk++) {
            int inlink = (kk < len) &&
                kitty_url_cell_underlined(kitty_url_col + kk, kitty_url_row, mode);
            if (inlink) {
                if (span0 < 0) span0 = kk;
            } else if (span0 >= 0) {
                RECT ul = line_box;
                ul.left  = line_box.left + span0 * char_width;
                ul.right = line_box.left + kk * char_width;
                draw_horizontal_line_on_text(wgs, wgs->descent, lattr, ul, fg);
                span0 = -1;
            }
        }
    }

    /* KiTTY: a failed command's prompt line (OSC 133) - a red line along
     * the top of the line, about a sixteenth of the cell high. */
    if (failed_mark && lattr != LATTR_BOT) {
        int k, thick = wgs->font_height / 16;
        if (thick < 1)
            thick = 1;
        for (k = 0; k < thick; k++)
            kp_line(wgs->painter, line_box.left, line_box.top + k,
                    line_box.right, line_box.top + k, RGB(220, 40, 40));
    }
#endif

  out:
    sfree(lpDx);
    sfree(wbuf);
    sfree(cbuf);
}

#ifdef MOD_PERSO
/*
 * KiTTY: the cursor on the painter's layer (paint.h layer_*; Direct2D). The
 * compositor blinks or fades it, so a blinking cursor costs no frames of
 * ours. The frame draws the cursor's cell without the cursor; the cursor's
 * own drawing goes into the layer, which stands over that cell. At the end
 * of a frame the layer moves to where the cursor was drawn, or hides when
 * text was drawn over its cell without one (the cursor went or turned
 * passive). The terminal draws the cursor steady and tells the blink
 * (kitty_cursor_blink_hook).
 */
static int kitty_clayer_cell_width(WinGuiSeat *wgs, unsigned long attr,
                                   int lattr)
{
    int w = wgs->font_width * (1 + ((lattr & LATTR_MODE) != LATTR_NORM));
    return (attr & ATTR_WIDE) ? 2 * w : w;
}

/* text drawn into the frame: over the shown layer's cell? */
static void kitty_clayer_cover(WinGuiSeat *wgs, int x, int y, int len,
                               unsigned long attr, int lattr)
{
    int fw = wgs->font_width * (1 + ((lattr & LATTR_MODE) != LATTR_NORM));
    RECT r, o;
    if (!wgs->clayer_shown || wgs->clayer_covered)
        return;
    r.left = col_to_px(wgs, x, fw);
    r.right = r.left + kitty_clayer_cell_width(wgs, attr, lattr) * len;
    r.top = row_to_px(wgs, y);
    r.bottom = r.top + wgs->font_height;
    if (IntersectRect(&o, &r, &wgs->clayer_at))
        wgs->clayer_covered = true;
}

/* The cursor into the layer: false when the layer cannot be drawn. */
static bool kitty_clayer_cursor(WinGuiSeat *wgs, TermWin *tw, int x, int y,
                                wchar_t *text, int len, unsigned long attr,
                                int lattr, truecolour tc)
{
    int ctype = term_cursor_type(wgs->term, wgs->cursor_type);
    bool block = (ctype == CURSOR_BLOCK || wgs->term->big_cursor) &&
                 *text != UCSWIDE;
    int fw = wgs->font_width * (1 + ((lattr & LATTR_MODE) != LATTR_NORM));
    RECT r;
    r.left = col_to_px(wgs, x, fw);
    r.right = r.left + kitty_clayer_cell_width(wgs, attr, lattr);
    r.top = row_to_px(wgs, y);
    r.bottom = r.top + wgs->font_height;
    if (!kp_layer_begin(wgs->painter, &r, block))
        return false;
    wgs->clayer_in = true;
    wintw_draw_cursor(tw, x, y, text, len, attr, lattr, tc);
    wgs->clayer_in = false;
    kp_layer_end(wgs->painter);
    wgs->clayer_drawn = true;
    wgs->clayer_rect = r;
    return true;
}

/* The layer could not be drawn: the terminal blinks the cursor in frames
 * again, everything drawn anew. */
static void kitty_clayer_stop(WinGuiSeat *wgs)
{
    wgs->clayer_on = false;
    if (wgs->clayer_shown) {
        kp_layer_place(wgs->painter, false, &wgs->clayer_at);
        wgs->clayer_shown = false;
    }
    term_set_cursor_layer(wgs->term, false);
}

static void kitty_clayer_frame_end(WinGuiSeat *wgs)
{
    if (!wgs->clayer_on)
        return;
    if (wgs->clayer_drawn) {
        kp_layer_place(wgs->painter, true, &wgs->clayer_rect);
        wgs->clayer_at = wgs->clayer_rect;
        wgs->clayer_shown = true;
    } else if (wgs->clayer_covered && wgs->clayer_shown) {
        kp_layer_place(wgs->painter, false, &wgs->clayer_at);
        wgs->clayer_shown = false;
    }
    wgs->clayer_drawn = wgs->clayer_covered = false;
}

/* kitty_cursor_blink_hook: the terminal's blink, restarted or stopped */
static void kitty_clayer_blink(TermWin *tw, int half, bool ease)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    if (wgs->clayer_on && wgs->painter)
        kp_layer_blink(wgs->painter, half, ease);
}
#endif

/*
 * Wrapper that handles combining characters.
 */
static void wintw_draw_text(
    TermWin *tw, int x, int y, wchar_t *text, int len,
    unsigned long attr, int lattr, truecolour truecolour)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    KP_T0;
#ifdef MOD_PERSO
    /* KiTTY: the cursor is the layer's, the frame gets the cell without it */
    if (wgs->clayer_on && !wgs->clayer_in) {
        attr &= ~ATTR_ACTCURS;
        kitty_clayer_cover(wgs, x, y, len, attr, lattr);
    }
#endif
    if (attr & TATTR_COMBINING) {
        unsigned long a = 0;
        int len0 = 1;
        /* don't divide SURROGATE PAIR and VARIATION SELECTOR */
        if (len >= 2 && IS_SURROGATE_PAIR(text[0], text[1]))
            len0 = 2;
        if (len-len0 >= 1 && IS_LOW_VARSEL(text[len0])) {
            attr &= ~TATTR_COMBINING;
            do_text_internal(wgs, x, y, text, len0+1, attr, lattr, truecolour);
            text += len0+1;
            len -= len0+1;
            a = TATTR_COMBINING;
        } else if (len-len0 >= 2 && IS_HIGH_VARSEL(text[len0], text[len0+1])) {
            attr &= ~TATTR_COMBINING;
            do_text_internal(wgs, x, y, text, len0+2, attr, lattr, truecolour);
            text += len0+2;
            len -= len0+2;
            a = TATTR_COMBINING;
        } else {
            attr &= ~TATTR_COMBINING;
        }

        while (len--) {
            if (len >= 1 && IS_SURROGATE_PAIR(text[0], text[1])) {
                do_text_internal(wgs, x, y, text, 2, attr | a, lattr,
                                 truecolour);
                len--;
                text++;
            } else
                do_text_internal(wgs, x, y, text, 1, attr | a, lattr,
                                 truecolour);

            text++;
            a = TATTR_COMBINING;
        }
    } else
        do_text_internal(wgs, x, y, text, len, attr, lattr, truecolour);
    KP_T1(KP_PAINT);
}

#ifdef MOD_PERSO
/*
 * KiTTY: the run of cells clip_x0 .. clip_x1-1 drawn once more, its text
 * starting at cell x with the neighbours' glyphs around it, in one call
 * clipped to the run (terminal.c, kitty_fringe_text). GDI clips each run to
 * its rectangle, so a run drawn on its own lacks the antialiasing fringe
 * that the neighbour's glyph puts into it when both are drawn as one run. A
 * painter without that loss (Direct2D) draws nothing here.
 */
static void wintw_draw_fringe(
    TermWin *tw, int x, int y, wchar_t *text, int len,
    unsigned long attr, int lattr, truecolour truecolour,
    int clip_x0, int clip_x1)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    RECT clip;

    if (!kp_cuts_fringes(wgs->painter) ||
        (lattr & LATTR_MODE) != LATTR_NORM || clip_x0 >= clip_x1)
        return;
    /* Lines drawn over the run after its glyphs (a failed prompt's mark, a
     * detected URL's underline) would lie under this glyph: no fringe. */
    if ((lattr & LATTR_FAILED) && conf_get_bool(wgs->conf, CONF_failed_marks))
        return;
    if (GetHyperlinkFlag()) {
        int mode = conf_get_int(wgs->conf, CONF_url_underline);
        int k;
        for (k = clip_x0; mode && k < clip_x1; k++)
            if (kitty_url_cell_underlined(k, y, mode))
                return;
    }

    KP_T0;
    clip.left = col_to_px(wgs, clip_x0, wgs->font_width);
    clip.right = col_to_px(wgs, clip_x1, wgs->font_width);
    clip.top = row_to_px(wgs, y);
    clip.bottom = clip.top + wgs->font_height;
    kitty_fringe_clip = &clip;
    do_text_internal(wgs, x, y, text, len, attr, lattr, truecolour);
    kitty_fringe_clip = NULL;
    KP_T1(KP_PAINT);
}
#endif

static void wintw_draw_cursor(
    TermWin *tw, int x, int y, wchar_t *text, int len,
    unsigned long attr, int lattr, truecolour truecolour)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    int fnt_width;
    int char_width;
#ifdef MOD_PERSO
    /* KiTTY: the shape a program set with DECSCUSR, else the session's */
    int ctype = term_cursor_type(wgs->term, wgs->cursor_type);
#else
    int ctype = wgs->cursor_type;
#endif
#ifdef MOD_PERSO
    /* KiTTY: the active cursor goes into the cursor layer */
    if (wgs->clayer_on && !wgs->clayer_in && (attr & ATTR_ACTCURS)) {
        if (kitty_clayer_cursor(wgs, tw, x, y, text, len, attr, lattr,
                                truecolour))
            return;
        /* a failed layer is released by the painter: once made anew
         * (a lost composition device), else the frames blink it */
        if (kp_layer_ok(wgs->painter)) {
            wgs->clayer_shown = false;     /* a new visual shows nothing yet */
            if (kitty_clayer_cursor(wgs, tw, x, y, text, len, attr, lattr,
                                    truecolour))
                return;
        }
        kitty_clayer_stop(wgs);        /* drawn into the frame below */
    }
#endif
    /* KITTY_PERF: a block cursor returns through win_draw_text, which counts
     * itself; only the drawing below is counted here. */
    KP_T0;

    lattr &= LATTR_MODE;

    if ((attr & ATTR_ACTCURS) &&
        (ctype == CURSOR_BLOCK || wgs->term->big_cursor)) {
        if (*text != UCSWIDE) {
            win_draw_text(tw, x, y, text, len, attr, lattr, truecolour);
            return;
        }
        ctype = CURSOR_VERTICAL_LINE;
        attr |= ATTR_RIGHTCURS;
    }

    fnt_width = char_width = wgs->font_width * (1 + (lattr != LATTR_NORM));
    if (attr & ATTR_WIDE)
        char_width *= 2;
    x = col_to_px(wgs, x, fnt_width);
    y = row_to_px(wgs, y);

    if ((attr & ATTR_PASCURS) &&
        (ctype == CURSOR_BLOCK || wgs->term->big_cursor)) {
        RECT r;
        r.left = x;
        r.right = x + char_width - 1;
        r.top = y;
        r.bottom = y + wgs->font_height - 1;
        kp_rect_outline(wgs->painter, &r, wgs->colours[261]);
    } else if ((attr & (ATTR_ACTCURS | ATTR_PASCURS)) &&
               ctype != CURSOR_BLOCK) {
        int startx, starty, dx, dy, length, i;
        if (ctype == CURSOR_UNDERLINE) {
            startx = x;
            starty = y + wgs->descent;
            dx = 1;
            dy = 0;
            length = char_width;
        } else /* ctype == CURSOR_VERTICAL_LINE */ {
            int xadjust = 0;
            if (attr & ATTR_RIGHTCURS)
                xadjust = char_width - 1;
            startx = x + xadjust;
            starty = y;
            dx = 0;
            dy = 1;
            length = wgs->font_height;
        }
        if (attr & ATTR_ACTCURS) {
            COLORREF ccol = wgs->colours[261];
#ifdef MOD_PERSO
            /* KiTTY: Ease blinking - part-faded, mixed into the cell's
             * background */
            int level = term_blink_level(wgs->term, false);
            if (level < 255) {
                COLORREF cfg, cbg;
                cell_colours(wgs, attr, truecolour, false, &cfg, &cbg);
                ccol = kitty_fade_mix(ccol, cbg, level);
            }
#endif
            kp_line(wgs->painter, startx, starty,
                    startx + dx * length, starty + dy * length,
                    ccol);
        } else {
            for (i = 0; i < length; i++) {
                if (i % 2 == 0) {
                    kp_pixel(wgs->painter, startx, starty,
                             wgs->colours[261]);
                }
                startx += dx;
                starty += dy;
            }
        }
    }
    KP_T1(KP_PAINT);
}

static void wintw_draw_trust_sigil(TermWin *tw, int x, int y)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);

    x = col_to_px(wgs, x, wgs->font_width);
    y = row_to_px(wgs, y);

    kp_icon(wgs->painter, x, y, trust_icon,
            wgs->font_width * 2, wgs->font_height);
}

/* This function gets the actual width of a character in the normal font.
 */
static int wintw_char_width(TermWin *tw, int uc)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    int ibuf = 0;

    /* If the font max is the same as the font ave width then this
     * function is a no-op.
     */
    if (!wgs->font_dualwidth) return 1;

    switch (uc & CSET_MASK) {
      case CSET_ASCII:
        uc = wgs->ucsdata.unitab_line[uc & 0xFF];
        break;
      case CSET_LINEDRW:
        uc = wgs->ucsdata.unitab_xterm[uc & 0xFF];
        break;
      case CSET_SCOACS:
        uc = wgs->ucsdata.unitab_scoacs[uc & 0xFF];
        break;
    }
    if (DIRECT_FONT(uc)) {
        if (wgs->ucsdata.dbcs_screenfont) return 1;

        /* Speedup, I know of no font where ascii is the wrong width */
        if ((uc&~CSET_MASK) >= ' ' && (uc&~CSET_MASK)<= '~')
            return 1;

        HFONT font;
        if ( (uc & CSET_MASK) == CSET_ACP ) {
            font = wgs->fonts[FONT_NORMAL];
        } else if ( (uc & CSET_MASK) == CSET_OEMCP ) {
            another_font(wgs, FONT_OEM);
            if (!wgs->fonts[FONT_OEM]) return 0;

            font = wgs->fonts[FONT_OEM];
        } else
            return 0;

        if (!kp_char_width(wgs->painter, font, uc & ~CSET_MASK, false, &ibuf))
            return 0;
    } else {
        /* Speedup, I know of no font where ascii is the wrong width */
        if (uc >= ' ' && uc <= '~') return 1;

        if (!kp_char_width(wgs->painter, wgs->fonts[FONT_NORMAL], uc, true,
                           &ibuf))
            return 0;
    }

    ibuf += wgs->font_width / 2 -1;
    ibuf /= wgs->font_width;

    return ibuf;
}

DECL_WINDOWS_FUNCTION(static, BOOL, FlashWindowEx, (PFLASHWINFO));
DECL_WINDOWS_FUNCTION(static, BOOL, ToUnicodeEx,
                      (UINT, UINT, const BYTE *, LPWSTR, int, UINT, HKL));
DECL_WINDOWS_FUNCTION(static, BOOL, PlaySoundW, (LPCWSTR, HMODULE, DWORD));
DECL_WINDOWS_FUNCTION(static, BOOL, PlaySoundA, (LPCSTR, HMODULE, DWORD));

static void init_winfuncs(void)
{
    HMODULE user32_module = load_system32_dll("user32.dll");
    HMODULE winmm_module = load_system32_dll("winmm.dll");
    HMODULE shcore_module = load_system32_dll("shcore.dll");
    GET_WINDOWS_FUNCTION(user32_module, FlashWindowEx);
    GET_WINDOWS_FUNCTION(user32_module, ToUnicodeEx);
    GET_WINDOWS_FUNCTION(winmm_module, PlaySoundW);
    GET_WINDOWS_FUNCTION(winmm_module, PlaySoundA);
    GET_WINDOWS_FUNCTION_NO_TYPECHECK(user32_module, GetMonitorInfoA);
    GET_WINDOWS_FUNCTION_NO_TYPECHECK(user32_module, MonitorFromPoint);
    GET_WINDOWS_FUNCTION_NO_TYPECHECK(user32_module, MonitorFromWindow);
    GET_WINDOWS_FUNCTION_NO_TYPECHECK(shcore_module, GetDpiForMonitor);
    GET_WINDOWS_FUNCTION_NO_TYPECHECK(user32_module, GetSystemMetricsForDpi);
    GET_WINDOWS_FUNCTION_NO_TYPECHECK(user32_module, AdjustWindowRectExForDpi);
    GET_WINDOWS_FUNCTION_NO_TYPECHECK(user32_module, GetDpiForWindow);
}

#ifdef MOD_PERSO
/* KiTTY xterm modifyOtherKeys: the sequence for this key at the terminal's
 * level (kitty_modkeys.c has the rules), or 0 when the key keeps its
 * ordinary encoding. Only the keys xterm calls ordinary come here: Enter,
 * Tab, Backspace, Escape, Space and the digit, letter and OEM keys; the
 * cursor, editing, keypad and function keys carry their modifiers in their
 * own sequences. The character a key produces is looked up with Ctrl and
 * Alt cleared from the keyboard state (Shift and Caps Lock kept), which is
 * xterm's keysym, and without touching the dead-key state where Windows
 * allows that (bit 2 of the flags, Windows 10 1607 on). A key that yields no
 * single character - a dead key, an unassigned key - is left alone.
 * output holds 20 bytes at least; the longest sequence is 16. */
static int kitty_modkeys_translate(WinGuiSeat *wgs, unsigned mods, WPARAM vk,
                                   int scan, const BYTE *keystate, HKL layout,
                                   unsigned char *output, size_t outsz)
{
    int key = KMK_KEY_CHAR;
    unsigned ch = 0;

    switch (vk) {
      case VK_RETURN: key = KMK_KEY_ENTER; break;
      case VK_TAB: key = KMK_KEY_TAB; break;
      case VK_BACK: key = KMK_KEY_BACKSPACE; break;
      case VK_ESCAPE: key = KMK_KEY_ESCAPE; break;
      default: {
        BYTE ks[256];
        wchar_t wbuf[4];
        int r;
        if (!(vk == VK_SPACE || (vk >= '0' && vk <= '9') ||
              (vk >= 'A' && vk <= 'Z') || (vk >= 0xBA && vk <= 0xE2)))
            return 0;
        if (!p_ToUnicodeEx)
            return 0;
        memcpy(ks, keystate, sizeof(ks));
        ks[VK_CONTROL] = ks[VK_LCONTROL] = ks[VK_RCONTROL] = 0;
        ks[VK_MENU] = ks[VK_LMENU] = ks[VK_RMENU] = 0;
        r = p_ToUnicodeEx((UINT)vk, (UINT)scan, ks, wbuf, lenof(wbuf),
                          1 << 2, layout);
        if (r != 1 || IS_SURROGATE(wbuf[0]))
            return 0;
        ch = wbuf[0];
        break;
      }
    }
    return (int)kitty_modkeys_encode(
        wgs->term->modify_other_keys, mods, key, ch,
        conf_get_bool(wgs->conf, CONF_bksp_is_delete), (char *)output, outsz);
}

/* KiTTY kitty keyboard protocol: ToUnicodeEx for one key with the modifier
 * state given (KKP_SHIFT: Shift held; nothing else, Caps Lock included),
 * without touching the dead-key state where Windows allows that (bit 2 of
 * the flags, Windows 10 1607 on). Returns the code point, 0 when the key
 * yields no single character. */
static unsigned kitty_kkp_probe(WPARAM vk, int scan, const BYTE *keystate,
                                HKL layout, unsigned mods)
{
    BYTE ks[256];
    wchar_t wbuf[4];
    int r;

    memcpy(ks, keystate, sizeof(ks));
    ks[VK_SHIFT] = ks[VK_LSHIFT] = ks[VK_RSHIFT] = (mods & KKP_SHIFT) ? 0x80 : 0;
    ks[VK_CONTROL] = ks[VK_LCONTROL] = ks[VK_RCONTROL] = 0;
    ks[VK_MENU] = ks[VK_LMENU] = ks[VK_RMENU] = 0;
    ks[VK_CAPITAL] = 0;
    /* as a press: the key-up bit of the scan code is not what is asked */
    r = p_ToUnicodeEx((UINT)vk, (UINT)(scan & ~KF_UP), ks, wbuf, lenof(wbuf),
                      1 << 2, layout);
    if (r == 2 && IS_SURROGATE_PAIR(wbuf[0], wbuf[1]))
        return FROM_SURROGATES(wbuf[0], wbuf[1]);
    if (r != 1 || IS_SURROGATE(wbuf[0]))
        return 0;
    return wbuf[0];
}

/* KiTTY kitty keyboard protocol: the sequence for this key event at the
 * flags in force on the shown screen (kitty_kittykeys.c has the rules), or
 * 0 when the key keeps its ordinary encoding - every key at flags 0 - or -1
 * when the message is consumed with nothing to send: a dead key pressed
 * with flag 8, whose state is now pending exactly as the ordinary path
 * would have left it, and which that path would compose twice. After the
 * window's own keys, which keep their priority; before the fixed encodings
 * it replaces.
 *
 * vk and ext: the virtual key and its extended bit as Windows sent them,
 * before the keypad sanitising of TranslateKey, so a keypad key is known
 * as one. The key is looked up with Shift, Ctrl, Alt and Caps Lock cleared
 * (the protocol's unshifted key), the shifted key with Shift alone, the
 * base-layout key from the scan code; the text a key types with the real
 * state, which for a press with flag 8 consumes the dead-key state as the
 * ordinary path would. The right Alt is AltGr here and never a reported
 * modifier key. output needs KKP_BUFFER_SIZE bytes. */
static int kitty_kkp_translate(WinGuiSeat *wgs, unsigned flags, unsigned mods,
                               int event, WPARAM vk, bool ext, int scan,
                               const BYTE *keystate, HKL layout,
                               unsigned char *output, size_t outsz)
{
    KittyKeyEvent ev;
    bool charkey = false, textkey = false;
    int n;

    memset(&ev, 0, sizeof(ev));
    ev.mods = mods;
    ev.event = event;

    switch (vk) {
      case VK_ESCAPE: ev.key = KKP_KEY_ESCAPE; break;
      case VK_RETURN: ev.key = ext ? KKP_KEY_KP_ENTER : KKP_KEY_ENTER; break;
      case VK_TAB: ev.key = KKP_KEY_TAB; break;
      case VK_BACK: ev.key = KKP_KEY_BACKSPACE; break;
      case VK_INSERT: ev.key = ext ? KKP_KEY_INSERT : KKP_KEY_KP_INSERT; break;
      case VK_DELETE: ev.key = ext ? KKP_KEY_DELETE : KKP_KEY_KP_DELETE; break;
      case VK_HOME: ev.key = ext ? KKP_KEY_HOME : KKP_KEY_KP_HOME; break;
      case VK_END: ev.key = ext ? KKP_KEY_END : KKP_KEY_KP_END; break;
      case VK_PRIOR: ev.key = ext ? KKP_KEY_PAGE_UP : KKP_KEY_KP_PAGE_UP; break;
      case VK_NEXT: ev.key = ext ? KKP_KEY_PAGE_DOWN : KKP_KEY_KP_PAGE_DOWN; break;
      case VK_UP: ev.key = ext ? KKP_KEY_UP : KKP_KEY_KP_UP; break;
      case VK_DOWN: ev.key = ext ? KKP_KEY_DOWN : KKP_KEY_KP_DOWN; break;
      case VK_LEFT: ev.key = ext ? KKP_KEY_LEFT : KKP_KEY_KP_LEFT; break;
      case VK_RIGHT: ev.key = ext ? KKP_KEY_RIGHT : KKP_KEY_KP_RIGHT; break;
      case VK_CLEAR: ev.key = KKP_KEY_KP_BEGIN; break;
      case VK_DECIMAL: ev.key = KKP_KEY_KP_DECIMAL; textkey = true; break;
      case VK_DIVIDE: ev.key = KKP_KEY_KP_DIVIDE; textkey = true; break;
      case VK_MULTIPLY: ev.key = KKP_KEY_KP_MULTIPLY; textkey = true; break;
      case VK_SUBTRACT: ev.key = KKP_KEY_KP_SUBTRACT; textkey = true; break;
      case VK_ADD: ev.key = KKP_KEY_KP_ADD; textkey = true; break;
      case VK_CAPITAL: ev.key = KKP_KEY_CAPS_LOCK; break;
      case VK_SCROLL: ev.key = KKP_KEY_SCROLL_LOCK; break;
      case VK_NUMLOCK: ev.key = KKP_KEY_NUM_LOCK; break;
      case VK_SNAPSHOT: ev.key = KKP_KEY_PRINT_SCREEN; break;
      case VK_PAUSE: ev.key = KKP_KEY_PAUSE; break;
      case VK_APPS: ev.key = KKP_KEY_MENU; break;
      case VK_MEDIA_PLAY_PAUSE: ev.key = KKP_KEY_MEDIA_PLAY_PAUSE; break;
      case VK_MEDIA_STOP: ev.key = KKP_KEY_MEDIA_STOP; break;
      case VK_MEDIA_NEXT_TRACK: ev.key = KKP_KEY_MEDIA_TRACK_NEXT; break;
      case VK_MEDIA_PREV_TRACK: ev.key = KKP_KEY_MEDIA_TRACK_PREVIOUS; break;
      case VK_VOLUME_DOWN: ev.key = KKP_KEY_LOWER_VOLUME; break;
      case VK_VOLUME_UP: ev.key = KKP_KEY_RAISE_VOLUME; break;
      case VK_VOLUME_MUTE: ev.key = KKP_KEY_MUTE_VOLUME; break;
      case VK_SHIFT:
        ev.key = (scan & 0xff) == 0x36 ? KKP_KEY_RIGHT_SHIFT : KKP_KEY_LEFT_SHIFT;
        break;
      case VK_CONTROL:
        ev.key = ext ? KKP_KEY_RIGHT_CONTROL : KKP_KEY_LEFT_CONTROL;
        break;
      case VK_MENU:
        if (ext)
            return 0;                  /* AltGr */
        ev.key = KKP_KEY_LEFT_ALT;
        break;
      case VK_LWIN: ev.key = KKP_KEY_LEFT_SUPER; break;
      case VK_RWIN: ev.key = KKP_KEY_RIGHT_SUPER; break;
      default:
        if (vk >= VK_F1 && vk <= VK_F24) {
            ev.key = KKP_KEY_F1 + (unsigned)(vk - VK_F1);
        } else if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) {
            ev.key = KKP_KEY_KP_0 + (unsigned)(vk - VK_NUMPAD0);
            textkey = true;
        } else if (vk == VK_SPACE || (vk >= '0' && vk <= '9') ||
                   (vk >= 'A' && vk <= 'Z') || (vk >= 0xBA && vk <= 0xE2)) {
            charkey = true;
        } else {
            return 0;                  /* not a key this knows */
        }
        break;
    }

    if ((charkey || textkey) && !p_ToUnicodeEx)
        return 0;
    if (charkey) {
        ev.key = kitty_kkp_probe(vk, scan, keystate, layout, 0);
        if (mods & KKP_SHIFT)
            ev.shifted = kitty_kkp_probe(vk, scan, keystate, layout, KKP_SHIFT);
        ev.base = kitty_kkp_base_key((unsigned)scan & 0xff);
    }
    if ((charkey || textkey) && event != KKP_RELEASE &&
        !(mods & (KKP_CTRL | KKP_ALT | KKP_SUPER))) {
        wchar_t wbuf[4];
        int r;
        if (flags & KKP_ALL_KEYS) {
            /* the one look-up that may change the dead-key state */
            r = p_ToUnicodeEx((UINT)vk, (UINT)scan, keystate, wbuf,
                              lenof(wbuf), 0, layout);
            if (r < 0)
                return -1;             /* a dead key: pending, consumed */
        } else {
            r = p_ToUnicodeEx((UINT)vk, (UINT)(scan & ~KF_UP), keystate,
                              wbuf, lenof(wbuf), 1 << 2, layout);
            if (r < 0)
                return 0;              /* a dead key types text: legacy */
        }
        if (r == 2 && IS_SURROGATE_PAIR(wbuf[0], wbuf[1]))
            ev.text = FROM_SURROGATES(wbuf[0], wbuf[1]);
        else if (r >= 1 && !IS_SURROGATE(wbuf[r - 1]))
            ev.text = wbuf[r - 1];     /* r == 2: a failed compose, its key */
    }

    n = kitty_kkp_encode(flags, &ev, (char *)output, outsz);
    return n > 0 ? n : 0;
}
#endif

#ifdef MOD_PERSO
/* KiTTY: while set, TranslateKey takes the modifier state from here
 * instead of GetKeyboardState (kitty_type_vkey). */
static const BYTE *kitty_keystate_override = NULL;
#endif

/*
 * Translate a WM_(SYS)?KEY(UP|DOWN) message into a string of ASCII
 * codes. Returns number of bytes used, zero to drop the message,
 * -1 to forward the message to Windows, or another negative number
 * to indicate a NUL-terminated "special" string.
 */
static int TranslateKey(WinGuiSeat *wgs, UINT message, WPARAM wParam,
                        LPARAM lParam, unsigned char *output)
{
    BYTE keystate[256];
    int scan, shift_state;
    bool left_alt = false, key_down;
    int r, i;
    unsigned char *p = output;
    int funky_type = conf_get_int(wgs->conf, CONF_funky_type);
    bool no_applic_k = conf_get_bool(wgs->conf, CONF_no_applic_k);
    bool ctrlaltkeys = conf_get_bool(wgs->conf, CONF_ctrlaltkeys);
    bool nethack_keypad = conf_get_bool(wgs->conf, CONF_nethack_keypad);
    char keypad_key = '\0';

    HKL kbd_layout = GetKeyboardLayout(0);

#ifdef MOD_PERSO
    /* KiTTY kitty keyboard protocol: the key as Windows sent it, before
     * the Num Lock and keypad rewriting of wParam below. */
    WPARAM kkp_vk = wParam;
    bool kkp_ext = (HIWORD(lParam) & KF_EXTENDED) != 0;
#define KKP_MODS(alt) \
    (((keystate[VK_SHIFT] & 0x80) ? KKP_SHIFT : 0) | \
     ((keystate[VK_CONTROL] & 0x80) ? KKP_CTRL : 0) | \
     ((alt) ? KKP_ALT : 0) | \
     (((keystate[VK_LWIN] | keystate[VK_RWIN]) & 0x80) ? KKP_SUPER : 0) | \
     ((keystate[VK_CAPITAL] & 1) ? KKP_CAPS : 0) | \
     ((keystate[VK_NUMLOCK] & 1) ? KKP_NUM : 0))
#endif

#ifdef MOD_PERSO
    /* KiTTY: a key typed by kitty_type_vkey brings its own modifier state,
     * so it needs no key press through Windows' keyboard */
    if (kitty_keystate_override) {
        memcpy(keystate, kitty_keystate_override, sizeof(keystate));
        r = 1;
    } else
#endif
    r = GetKeyboardState(keystate);
    if (!r)
        memset(keystate, 0, sizeof(keystate));
    else {
#if 0
#define SHOW_TOASCII_RESULT
        {                              /* Tell us all about key events */
            static BYTE oldstate[256];
            static int first = 1;
            static int scan;
            int ch;
            if (first)
                memcpy(oldstate, keystate, sizeof(oldstate));
            first = 0;

            if ((HIWORD(lParam) & (KF_UP | KF_REPEAT)) == KF_REPEAT) {
                debug("+");
            } else if ((HIWORD(lParam) & KF_UP)
                       && scan == (HIWORD(lParam) & 0xFF)) {
                debug(". U");
            } else {
                debug(".\n");
                if (wParam >= VK_F1 && wParam <= VK_F20)
                    debug("K_F%d", wParam + 1 - VK_F1);
                else
                    switch (wParam) {
                      case VK_SHIFT:
                        debug("SHIFT");
                        break;
                      case VK_CONTROL:
                        debug("CTRL");
                        break;
                      case VK_MENU:
                        debug("ALT");
                        break;
                      default:
                        debug("VK_%02x", wParam);
                    }
                if (message == WM_SYSKEYDOWN || message == WM_SYSKEYUP)
                    debug("*");
                debug(", S%02x", scan = (HIWORD(lParam) & 0xFF));

                ch = MapVirtualKeyEx(wParam, 2, kbd_layout);
                if (ch >= ' ' && ch <= '~')
                    debug(", '%c'", ch);
                else if (ch)
                    debug(", $%02x", ch);

                if ((keystate[VK_SHIFT] & 0x80) != 0)
                    debug(", S");
                if ((keystate[VK_CONTROL] & 0x80) != 0)
                    debug(", C");
                if ((HIWORD(lParam) & KF_EXTENDED))
                    debug(", E");
                if ((HIWORD(lParam) & KF_UP))
                    debug(", U");
            }

            if ((HIWORD(lParam) & (KF_UP | KF_REPEAT)) == KF_REPEAT);
            else if ((HIWORD(lParam) & KF_UP))
                oldstate[wParam & 0xFF] ^= 0x80;
            else
                oldstate[wParam & 0xFF] ^= 0x81;

            for (ch = 0; ch < 256; ch++)
                if (oldstate[ch] != keystate[ch])
                    debug(", M%02x=%02x", ch, keystate[ch]);

            memcpy(oldstate, keystate, sizeof(oldstate));
        }
#endif

        if (wParam == VK_MENU && (HIWORD(lParam) & KF_EXTENDED)) {
            keystate[VK_RMENU] = keystate[VK_MENU];
        }

#ifdef MOD_DISABLEALTGR
        /* KiTTY "Disable AltGr": make the RIGHT Alt key behave like the left
         * one. The tests below (KF_ALTDOWN, and the key_down branch) treat a
         * keystroke as Alt only while right-Alt is NOT down, which is exactly
         * what lets an international layout compose AltGr+Q into "@". Clearing
         * the state here removes that exemption, so AltGr stops composing and
         * sends Alt+key instead - for people who want Alt shortcuts from either
         * Alt key. It is the off switch for AltGr, not a fix for it.
         *
         * The setting existed in this port - saved, loaded, with a checkbox -
         * but this line, its entire implementation, was never carried over, so
         * the box did nothing at all. */
        if (conf_get_int(wgs->conf, CONF_disablealtgr)) {
            keystate[VK_RMENU] = 0;
        }
#endif


        /* Nastiness with NUMLock - Shift-NUMLock is left alone though */
        if ((funky_type == FUNKY_VT400 ||
             (funky_type <= FUNKY_LINUX && wgs->term->app_keypad_keys &&
              !no_applic_k))
            && wParam == VK_NUMLOCK && !(keystate[VK_SHIFT] & 0x80)) {

            wParam = VK_EXECUTE;

            /* UnToggle NUMLock */
            if ((HIWORD(lParam) & (KF_UP | KF_REPEAT)) == 0)
                keystate[VK_NUMLOCK] ^= 1;
        }

        /* And write back the 'adjusted' state */
        SetKeyboardState(keystate);
    }

    /* Disable Auto repeat if required */
    if (wgs->term->repeat_off &&
        (HIWORD(lParam) & (KF_UP | KF_REPEAT)) == KF_REPEAT)
        return 0;

    if ((HIWORD(lParam) & KF_ALTDOWN) && (keystate[VK_RMENU] & 0x80) == 0)
        left_alt = true;

    key_down = ((HIWORD(lParam) & KF_UP) == 0);

#ifdef MOD_PERSO
    /* KiTTY modifyOtherKeys: Ctrl with the left Alt, remembered before the
     * AltGr fixup below may turn it into AltGr. */
    bool ctrl_left_alt = left_alt && (keystate[VK_CONTROL] & 0x80);
#endif

    /* Make sure Ctrl-ALT is not the same as AltGr for ToAscii unless told. */
    if (left_alt && (keystate[VK_CONTROL] & 0x80)) {
        if (ctrlaltkeys)
            keystate[VK_MENU] = 0;
        else {
            keystate[VK_RMENU] = 0x80;
            left_alt = false;
        }
    }

    scan = (HIWORD(lParam) & (KF_UP | KF_EXTENDED | 0xFF));
    shift_state = ((keystate[VK_SHIFT] & 0x80) != 0)
        + ((keystate[VK_CONTROL] & 0x80) != 0) * 2;

#ifdef MOD_FAR2L
    /* KiTTY: the paste keys open far2l's clipboard read gate - Ctrl+V with or
     * without Shift, and Shift+Ins, never with Alt (AltGr included). Ctrl+V
     * goes to far2l as a key and far2l then reads the clipboard; Shift+Ins
     * may paste here as well, which marks the gesture again. */
    if (key_down && (message == WM_KEYDOWN || message == WM_SYSKEYDOWN) &&
        !(HIWORD(lParam) & KF_ALTDOWN) && !(keystate[VK_MENU] & 0x80) &&
        !(keystate[VK_RMENU] & 0x80) &&
        ((wParam == 'V' && (shift_state & 2)) ||
         (wParam == VK_INSERT && shift_state == 1)))
        term_far2l_paste_gesture(wgs->term);
#endif

    /* Note if AltGr was pressed and if it was used as a compose key */
    if (!wgs->compose_state) {
        wgs->compose_keycode = 0x100;
        if (conf_get_bool(wgs->conf, CONF_compose_key)) {
            if (wParam == VK_MENU && (HIWORD(lParam) & KF_EXTENDED))
                wgs->compose_keycode = wParam;
        }
        if (wParam == VK_APPS)
            wgs->compose_keycode = wParam;
    }

    if (wParam == wgs->compose_keycode) {
        if (wgs->compose_state == 0 &&
            (HIWORD(lParam) & (KF_UP | KF_REPEAT)) == 0)
            wgs->compose_state = 1;
        else if (wgs->compose_state == 1 && (HIWORD(lParam) & KF_UP))
            wgs->compose_state = 2;
        else
            wgs->compose_state = 0;
    } else if (wgs->compose_state == 1 && wParam != VK_CONTROL)
        wgs->compose_state = 0;

    if (wgs->compose_state > 1 && left_alt)
        wgs->compose_state = 0;

    /* Sanitize the number pad if not using a PC NumPad */
    if (left_alt || (wgs->term->app_keypad_keys && !no_applic_k
                     && funky_type != FUNKY_XTERM) ||
        funky_type == FUNKY_VT400 || nethack_keypad || wgs->compose_state) {
        if ((HIWORD(lParam) & KF_EXTENDED) == 0) {
            int nParam = 0;
            switch (wParam) {
              case VK_INSERT:
                nParam = VK_NUMPAD0;
                break;
              case VK_END:
                nParam = VK_NUMPAD1;
                break;
              case VK_DOWN:
                nParam = VK_NUMPAD2;
                break;
              case VK_NEXT:
                nParam = VK_NUMPAD3;
                break;
              case VK_LEFT:
                nParam = VK_NUMPAD4;
                break;
              case VK_CLEAR:
                nParam = VK_NUMPAD5;
                break;
              case VK_RIGHT:
                nParam = VK_NUMPAD6;
                break;
              case VK_HOME:
                nParam = VK_NUMPAD7;
                break;
              case VK_UP:
                nParam = VK_NUMPAD8;
                break;
              case VK_PRIOR:
                nParam = VK_NUMPAD9;
                break;
              case VK_DELETE:
                nParam = VK_DECIMAL;
                break;
            }
            if (nParam) {
                if (keystate[VK_NUMLOCK] & 1)
                    shift_state |= 1;
                wParam = nParam;
            }
        }
    }

    /* If a key is pressed and AltGr is not active */
    if (key_down && (keystate[VK_RMENU] & 0x80) == 0 && !wgs->compose_state) {
        /* Okay, prepare for most alts then ... */
        if (left_alt)
            *p++ = '\033';

        /* Lets see if it's a pattern we know all about ... */
        if (wParam == VK_PRIOR && shift_state == 1) {
            SendMessage(wgs->term_hwnd, WM_VSCROLL, SB_PAGEUP, 0);
            return 0;
        }
        if (wParam == VK_PRIOR && shift_state == 3) { /* ctrl-shift-pageup */
            SendMessage(wgs->term_hwnd, WM_VSCROLL, SB_TOP, 0);
            return 0;
        }
        if (wParam == VK_NEXT && shift_state == 3) { /* ctrl-shift-pagedown */
            SendMessage(wgs->term_hwnd, WM_VSCROLL, SB_BOTTOM, 0);
            return 0;
        }

        if (wParam == VK_PRIOR && shift_state == 2) {
            SendMessage(wgs->term_hwnd, WM_VSCROLL, SB_LINEUP, 0);
            return 0;
        }
        if (wParam == VK_NEXT && shift_state == 1) {
            SendMessage(wgs->term_hwnd, WM_VSCROLL, SB_PAGEDOWN, 0);
            return 0;
        }
        if (wParam == VK_NEXT && shift_state == 2) {
            SendMessage(wgs->term_hwnd, WM_VSCROLL, SB_LINEDOWN, 0);
            return 0;
        }
        if ((wParam == VK_PRIOR || wParam == VK_NEXT) && shift_state == 3) {
            term_scroll_to_selection(wgs->term, (wParam == VK_PRIOR ? 0 : 1));
            return 0;
        }
        if (wParam == VK_INSERT && shift_state == 2) {
            switch (conf_get_int(wgs->conf, CONF_ctrlshiftins)) {
              case CLIPUI_IMPLICIT:
                break;          /* no need to re-copy to CLIP_LOCAL */
              case CLIPUI_EXPLICIT:
                term_request_copy(wgs->term, clips_system,
                                  lenof(clips_system));
                break;
              default:
                break;
            }
            return 0;
        }
        if (wParam == VK_INSERT && shift_state == 1) {
            switch (conf_get_int(wgs->conf, CONF_ctrlshiftins)) {
              case CLIPUI_IMPLICIT:
                term_request_paste(wgs->term, CLIP_LOCAL);
                break;
              case CLIPUI_EXPLICIT:
                term_request_paste(wgs->term, CLIP_SYSTEM);
                break;
              default:
                break;
            }
            return 0;
        }
        if (wParam == 'C' && shift_state == 3) {
            switch (conf_get_int(wgs->conf, CONF_ctrlshiftcv)) {
              case CLIPUI_IMPLICIT:
                break;          /* no need to re-copy to CLIP_LOCAL */
              case CLIPUI_EXPLICIT:
                term_request_copy(wgs->term, clips_system,
                                  lenof(clips_system));
                break;
              default:
                break;
            }
            return 0;
        }
        if (wParam == 'V' && shift_state == 3) {
            switch (conf_get_int(wgs->conf, CONF_ctrlshiftcv)) {
              case CLIPUI_IMPLICIT:
                term_request_paste(wgs->term, CLIP_LOCAL);
                break;
              case CLIPUI_EXPLICIT:
                term_request_paste(wgs->term, CLIP_SYSTEM);
                break;
              default:
                break;
            }
            return 0;
        }
        if (left_alt && wParam == VK_F4 &&
            conf_get_bool(wgs->conf, CONF_alt_f4)) {
            return -1;
        }
        if (left_alt && wParam == VK_SPACE &&
            conf_get_bool(wgs->conf, CONF_alt_space)) {
            SendMessage(wgs->term_hwnd, WM_SYSCOMMAND, SC_KEYMENU, 0);
            return -1;
        }
        if (left_alt && wParam == VK_RETURN &&
            conf_get_bool(wgs->conf, CONF_fullscreenonaltenter) &&
            (conf_get_int(wgs->conf, CONF_resize_action) != RESIZE_DISABLED)) {
            if ((HIWORD(lParam) & (KF_UP | KF_REPEAT)) != KF_REPEAT)
                flip_full_screen(wgs);
            return -1;
        }
        /* Control-Numlock for app-keypad mode switch */
        if (wParam == VK_PAUSE && shift_state == 2) {
            wgs->term->app_keypad_keys = !wgs->term->app_keypad_keys;
            return 0;
        }

#ifdef MOD_PERSO
        /* KiTTY: kitty keyboard protocol. With flags pushed on the shown
         * screen (CSI > flags u) every key the protocol covers goes out as
         * it says - the CSI u forms, the legacy functional forms, or
         * today's bytes where it leaves them alone - and modifyOtherKeys
         * below does not apply. Flags 0, the default, changes nothing. After
         * the window's own keys above, which keep their priority; before
         * the fixed encodings and the key switch below, which it replaces. */
        {
            unsigned kkp_flags = term_kkp_flags(wgs->term);
            if (kkp_flags) {
                int n = kitty_kkp_translate(
                    wgs, kkp_flags, KKP_MODS(left_alt),
                    (HIWORD(lParam) & KF_REPEAT) ? KKP_REPEAT : KKP_PRESS,
                    kkp_vk, kkp_ext, scan, keystate, kbd_layout, output,
                    KKP_BUFFER_SIZE);
                if (n > 0)
                    return n;
                if (n < 0)
                    return 0;
            }
        }
        /* KiTTY: xterm modifyOtherKeys (CSI > 4 ; level m). A modified
         * ordinary key goes out as CSI 27 ; mod ; code ~ in place of its
         * character, control character or ESC-prefixed form. Level 0, the
         * default, changes nothing. After the window's own keys above, which
         * keep their priority; before the fixed encodings below, which it
         * replaces. Keypad Enter is a keypad key and stays. */
        if (wgs->term->modify_other_keys && !term_kkp_flags(wgs->term) &&
            !(wParam == VK_RETURN && (HIWORD(lParam) & KF_EXTENDED))) {
            unsigned mods = ((shift_state & 1) ? KMK_SHIFT : 0) |
                            ((shift_state & 2) ? KMK_CTRL : 0) |
                            (left_alt ? KMK_ALT : 0);
            int n = kitty_modkeys_translate(wgs, mods, wParam, scan, keystate,
                                            kbd_layout, output, 20);
            if (n)
                return n;
        }
#endif

        if (wParam == VK_BACK && shift_state == 0) {    /* Backspace */
            *p++ = (conf_get_bool(wgs->conf, CONF_bksp_is_delete) ?
                    0x7F : 0x08);
            *p++ = 0;
            return -2;
        }
        if (wParam == VK_BACK && shift_state == 1) {    /* Shift Backspace */
            /* We do the opposite of what is configured */
            *p++ = (conf_get_bool(wgs->conf, CONF_bksp_is_delete) ?
                    0x08 : 0x7F);
            *p++ = 0;
            return -2;
        }
        if (wParam == VK_TAB && shift_state == 1) {     /* Shift tab */
            *p++ = 0x1B;
            *p++ = '[';
            *p++ = 'Z';
            return p - output;
        }
#ifdef MOD_PERSO
        /* Tab with Ctrl held produces no WM_CHAR, so without an explicit
         * mapping the keystroke is swallowed; send the xterm modifyOtherKeys
         * encoding like classic KiTTY (hknet/KiTTY#15). Only reached when
         * CtrlTabSwitch is off - window switching consumes the key first. */
        if (wParam == VK_TAB && shift_state == 2) {
            p += sprintf((char *)p, "\x1b[27;5;9~");   /* Ctrl-Tab */
            return p - output;
        }
        if (wParam == VK_TAB && shift_state == 3) {
            p += sprintf((char *)p, "\x1b[27;6;9~");   /* Ctrl-Shift-Tab */
            return p - output;
        }
#endif
        if (wParam == VK_SPACE && shift_state == 2) {   /* Ctrl-Space */
            *p++ = 0;
            return p - output;
        }
        if (wParam == VK_SPACE && shift_state == 3) {   /* Ctrl-Shift-Space */
            *p++ = 160;
            return p - output;
        }
        if (wParam == VK_CANCEL && shift_state == 2) {  /* Ctrl-Break */
            if (wgs->backend)
                backend_special(wgs->backend, SS_BRK, 0);
            return 0;
        }
        if (wParam == VK_PAUSE) {      /* Break/Pause */
            *p++ = 26;
            *p++ = 0;
            return -2;
        }
        /* Control-2 to Control-8 are special */
        if (shift_state == 2 && wParam >= '2' && wParam <= '8') {
            *p++ = "\000\033\034\035\036\037\177"[wParam - '2'];
            return p - output;
        }
        if (shift_state == 2 && (wParam == 0xBD || wParam == 0xBF)) {
            *p++ = 0x1F;
            return p - output;
        }
        if (shift_state == 2 && (wParam == 0xDF || wParam == 0xDC)) {
            *p++ = 0x1C;
            return p - output;
        }
        if (shift_state == 3 && wParam == 0xDE) {
            *p++ = 0x1E;               /* Ctrl-~ == Ctrl-^ in xterm at least */
            return p - output;
        }

        switch (wParam) {
            bool consumed_alt;

          case VK_NUMPAD0: keypad_key = '0'; goto numeric_keypad;
          case VK_NUMPAD1: keypad_key = '1'; goto numeric_keypad;
          case VK_NUMPAD2: keypad_key = '2'; goto numeric_keypad;
          case VK_NUMPAD3: keypad_key = '3'; goto numeric_keypad;
          case VK_NUMPAD4: keypad_key = '4'; goto numeric_keypad;
          case VK_NUMPAD5: keypad_key = '5'; goto numeric_keypad;
          case VK_NUMPAD6: keypad_key = '6'; goto numeric_keypad;
          case VK_NUMPAD7: keypad_key = '7'; goto numeric_keypad;
          case VK_NUMPAD8: keypad_key = '8'; goto numeric_keypad;
          case VK_NUMPAD9: keypad_key = '9'; goto numeric_keypad;
          case VK_DECIMAL: keypad_key = '.'; goto numeric_keypad;
          case VK_ADD: keypad_key = '+'; goto numeric_keypad;
          case VK_SUBTRACT: keypad_key = '-'; goto numeric_keypad;
          case VK_MULTIPLY: keypad_key = '*'; goto numeric_keypad;
          case VK_DIVIDE: keypad_key = '/'; goto numeric_keypad;
          case VK_EXECUTE: keypad_key = 'G'; goto numeric_keypad;
            /* also the case for VK_RETURN below can sometimes come here */
          numeric_keypad:
            /* Left Alt overrides all numeric keypad usage to act as
             * numeric character code input */
            if (left_alt) {
                if (keypad_key >= '0' && keypad_key <= '9')
                    wgs->alt_numberpad_accumulator =
                        wgs->alt_numberpad_accumulator * 10 + keypad_key - '0';
                else
                    wgs->alt_numberpad_accumulator = 0;
                break;
            }

            {
                int nchars = format_numeric_keypad_key(
                    (char *)p, wgs->term, keypad_key,
                    shift_state & 1, shift_state & 2);
                if (!nchars) {
                    /*
                     * If we didn't get an escape sequence out of the
                     * numeric keypad key, then that must be because
                     * we're in Num Lock mode without application
                     * keypad enabled. In that situation we leave this
                     * keypress to the ToUnicode/ToAsciiEx handler
                     * below, which will translate it according to the
                     * appropriate keypad layout (e.g. so that what a
                     * Brit thinks of as keypad '.' can become ',' in
                     * the German layout).
                     *
                     * An exception is the keypad Return key: if we
                     * didn't get an escape sequence for that, we
                     * treat it like ordinary Return, taking into
                     * account Telnet special new line codes and
                     * config options.
                     */
                    if (keypad_key == '\r')
                        goto ordinary_return_key;
                    break;
                }

                p += nchars;
                return p - output;
            }

            int fkey_number;
          case VK_F1: fkey_number = 1; goto numbered_function_key;
          case VK_F2: fkey_number = 2; goto numbered_function_key;
          case VK_F3: fkey_number = 3; goto numbered_function_key;
          case VK_F4: fkey_number = 4; goto numbered_function_key;
          case VK_F5: fkey_number = 5; goto numbered_function_key;
          case VK_F6: fkey_number = 6; goto numbered_function_key;
          case VK_F7: fkey_number = 7; goto numbered_function_key;
          case VK_F8: fkey_number = 8; goto numbered_function_key;
          case VK_F9: fkey_number = 9; goto numbered_function_key;
          case VK_F10: fkey_number = 10; goto numbered_function_key;
          case VK_F11: fkey_number = 11; goto numbered_function_key;
          case VK_F12: fkey_number = 12; goto numbered_function_key;
          case VK_F13: fkey_number = 13; goto numbered_function_key;
          case VK_F14: fkey_number = 14; goto numbered_function_key;
          case VK_F15: fkey_number = 15; goto numbered_function_key;
          case VK_F16: fkey_number = 16; goto numbered_function_key;
          case VK_F17: fkey_number = 17; goto numbered_function_key;
          case VK_F18: fkey_number = 18; goto numbered_function_key;
          case VK_F19: fkey_number = 19; goto numbered_function_key;
          case VK_F20: fkey_number = 20; goto numbered_function_key;
          numbered_function_key:
            consumed_alt = false;
            p += format_function_key((char *)p, wgs->term, fkey_number,
                                     shift_state & 1, shift_state & 2,
                                     left_alt, &consumed_alt);
            if (consumed_alt) {
                /* supersedes the usual prefixing of Esc */
                p -= 1;
                memmove(output, output + 1, p - output);
            }
            return p - output;

            SmallKeypadKey sk_key;
          case VK_HOME: sk_key = SKK_HOME; goto small_keypad_key;
          case VK_END: sk_key = SKK_END; goto small_keypad_key;
          case VK_INSERT: sk_key = SKK_INSERT; goto small_keypad_key;
          case VK_DELETE: sk_key = SKK_DELETE; goto small_keypad_key;
          case VK_PRIOR: sk_key = SKK_PGUP; goto small_keypad_key;
          case VK_NEXT: sk_key = SKK_PGDN; goto small_keypad_key;
          small_keypad_key:
            /* These keys don't generate terminal input with Ctrl */
            if (shift_state & 2)
                break;

            consumed_alt = false;
            p += format_small_keypad_key((char *)p, wgs->term, sk_key,
                                         shift_state & 1, shift_state & 2,
                                         left_alt, &consumed_alt);
            if (consumed_alt) {
                /* supersedes the usual prefixing of Esc */
                p -= 1;
                memmove(output, output + 1, p - output);
            }
            return p - output;

            char xkey;
          case VK_UP: xkey = 'A'; goto arrow_key;
          case VK_DOWN: xkey = 'B'; goto arrow_key;
          case VK_RIGHT: xkey = 'C'; goto arrow_key;
          case VK_LEFT: xkey = 'D'; goto arrow_key;
          case VK_CLEAR: xkey = 'G'; goto arrow_key; /* close enough */
          arrow_key:
            consumed_alt = false;
            {
                bool a_shift = (shift_state & 1) != 0;
                bool a_ctrl  = (shift_state & 2) != 0;
                bool a_alt   = left_alt;
                /*
                 * KiTTY: optionally route the Alt-style "word navigation"
                 * sequence (ESC[1;3 D/C, which shells bind to back/forward-word)
                 * onto Ctrl and/or Alt for the Left/Right arrows. Only meaningful
                 * in xterm-bitmap arrow mode and not in VT52 (where the modifier
                 * isn't encoded), so those are left untouched.
                 */
                if ((xkey == 'C' || xkey == 'D') && !wgs->term->vt52_mode &&
                    wgs->term->sharrow_type == SHARROW_BITMAP) {
                    switch (conf_get_int(wgs->conf, CONF_word_nav_modifier)) {
                      case WORDNAV_CTRL:        /* swap Ctrl <-> Alt */
                        { bool t = a_ctrl; a_ctrl = a_alt; a_alt = t; }
                        break;
                      case WORDNAV_BOTH:        /* either modifier -> word-nav */
                        if (a_ctrl || a_alt) { a_ctrl = false; a_alt = true; }
                        break;
                      /* WORDNAV_ALT: default PuTTY behaviour, no change */
                    }
                }
                p += format_arrow_key((char *)p, wgs->term, xkey,
                                      a_shift, a_ctrl, a_alt, &consumed_alt);
                /*
                 * The leading ESC at output[0] exists iff REAL Alt was down (see
                 * `if (left_alt) *p++='\033'` earlier). Strip it only when Alt was
                 * consumed into the bitmap AND really down, so a faked Alt (e.g.
                 * Ctrl-as-word-nav with real Alt up) never strips a byte that was
                 * never prefixed.
                 */
                if (consumed_alt && left_alt) {
                    /* supersedes the usual prefixing of Esc */
                    p -= 1;
                    memmove(output, output + 1, p - output);
                }
            }
            return p - output;

          case VK_RETURN:
            if (HIWORD(lParam) & KF_EXTENDED) {
                keypad_key = '\r';
                goto numeric_keypad;
            }
          ordinary_return_key:
#ifdef MOD_PERSO
            /* KiTTY: Shift+Enter sends LF (session setting
             * ShiftEnterSendsLF), only while no keyboard protocol is in
             * force. The keypad Enter keeps CR. */
            if (kitty_modkeys_shift_enter_lf(
                    conf_get_int(wgs->conf, CONF_shift_enter_lf) != 0,
                    ((shift_state & 1) ? KMK_SHIFT : 0) |
                    ((shift_state & 2) ? KMK_CTRL : 0) |
                    (left_alt ? KMK_ALT : 0),
                    (HIWORD(lParam) & KF_EXTENDED) != 0,
                    term_kkp_flags(wgs->term),
                    wgs->term->modify_other_keys)) {
                *p++ = '\n';
                return p - output;
            }
#endif
            if (shift_state == 0 && wgs->term->cr_lf_return) {
                *p++ = '\r';
                *p++ = '\n';
                return p - output;
            } else {
                *p++ = 0x0D;
                *p++ = 0;
                return -2;
            }
        }
    }

#ifdef MOD_PERSO
    /* KiTTY: kitty keyboard protocol, a key released with flag 2 (report
     * event types) in force: the release event, where the protocol has one
     * for the key. Without the flag a release sends nothing, as it always
     * did. Not with AltGr held or a compose pending, like the presses. */
    if (!key_down && (keystate[VK_RMENU] & 0x80) == 0 &&
        !wgs->compose_state) {
        unsigned kkp_flags = term_kkp_flags(wgs->term);
        if (kkp_flags & KKP_EVENT_TYPES) {
            int n = kitty_kkp_translate(
                wgs, kkp_flags, KKP_MODS(left_alt), KKP_RELEASE,
                kkp_vk, kkp_ext, scan, keystate, kbd_layout, output,
                KKP_BUFFER_SIZE);
            if (n > 0)
                return n;
        }
    }
#endif

    /* Okay we've done everything interesting; let windows deal with
     * the boring stuff */
    {
        bool capsOn = false;

        /* helg: clear CAPS LOCK state if caps lock switches to cyrillic */
        if (keystate[VK_CAPITAL] != 0 &&
            conf_get_bool(wgs->conf, CONF_xlat_capslockcyr)) {
            capsOn = !left_alt;
            keystate[VK_CAPITAL] = 0;
        }

        wchar_t keys_unicode[3];

        /* XXX how do we know what the max size of the keys array should
         * be is? There's indication on MS' website of an Inquire/InquireEx
         * functioning returning a KBINFO structure which tells us. */
        if (osPlatformId == VER_PLATFORM_WIN32_NT && p_ToUnicodeEx) {
            r = p_ToUnicodeEx(wParam, scan, keystate, keys_unicode,
                              lenof(keys_unicode), 0, kbd_layout);
        } else {
            /* XXX 'keys' parameter is declared in MSDN documentation as
             * 'LPWORD lpChar'.
             * The experience of a French user indicates that on
             * Win98, WORD[] should be passed in, but on Win2K, it should
             * be BYTE[]. German WinXP and my Win2K with "US International"
             * driver corroborate this.
             * Experimentally I've conditionalised the behaviour on the
             * Win9x/NT split, but I suspect it's worse than that.
             * See wishlist item `win-dead-keys' for more horrible detail
             * and speculations. */
            int i;
            WORD keys[3];
            BYTE keysb[3];
            r = ToAsciiEx(wParam, scan, keystate, keys, 0, kbd_layout);
            if (r > 0) {
                for (i = 0; i < r; i++) {
                    keysb[i] = (BYTE)keys[i];
                }
                MultiByteToWideChar(CP_ACP, 0, (LPCSTR)keysb, r,
                                    keys_unicode, lenof(keys_unicode));
            }
        }
#ifdef SHOW_TOASCII_RESULT
        if (r == 1 && !key_down) {
            if (wgs->alt_numberpad_accumulator) {
                if (in_utf(term) || ucsdata.dbcs_screenfont)
                    debug(", (U+%04x)", wgs->alt_numberpad_accumulator);
                else
                    debug(", LCH(%d)", wgs->alt_numberpad_accumulator);
            } else {
                debug(", ACH(%d)", keys_unicode[0]);
            }
        } else if (r > 0) {
            int r1;
            debug(", ASC(");
            for (r1 = 0; r1 < r; r1++) {
                debug("%s%d", r1 ? "," : "", keys_unicode[r1]);
            }
            debug(")");
        }
#endif
        if (r > 0) {
            WCHAR keybuf;

            p = output;
            for (i = 0; i < r; i++) {
                wchar_t wch = keys_unicode[i];

                if (wgs->compose_state == 2 && wch >= ' ' && wch < 0x80) {
                    wgs->compose_char = wch;
                    wgs->compose_state++;
                    continue;
                }
                if (wgs->compose_state == 3 && wch >= ' ' && wch < 0x80) {
                    int nc;
                    wgs->compose_state = 0;

                    if ((nc = check_compose(wgs->compose_char, wch)) == -1) {
                        MessageBeep(MB_ICONHAND);
                        return 0;
                    }
                    keybuf = nc;
                    term_keyinputw(wgs->term, &keybuf, 1);
                    continue;
                }

                wgs->compose_state = 0;

                if (!key_down) {
                    if (wgs->alt_numberpad_accumulator) {
                        if (in_utf(wgs->term) ||
                            wgs->ucsdata.dbcs_screenfont) {
                            keybuf = wgs->alt_numberpad_accumulator;
                            term_keyinputw(wgs->term, &keybuf, 1);
                        } else {
                            char ch = (char) wgs->alt_numberpad_accumulator;
                            /*
                             * We need not bother about stdin
                             * backlogs here, because in GUI PuTTY
                             * we can't do anything about it
                             * anyway; there's no means of asking
                             * Windows to hold off on KEYDOWN
                             * messages. We _have_ to buffer
                             * everything we're sent.
                             */
                            term_keyinput(wgs->term, -1, &ch, 1);
                        }
                        wgs->alt_numberpad_accumulator = 0;
                    } else {
                        term_keyinputw(wgs->term, &wch, 1);
                    }
                } else {
                    if (capsOn && wch < 0x80) {
                        WCHAR cbuf[2];
                        cbuf[0] = 27;
                        cbuf[1] = xlat_uskbd2cyrllic(wch);
                        term_keyinputw(
                            wgs->term, cbuf+!left_alt, 1+!!left_alt);
                    } else {
                        WCHAR cbuf[2];
                        cbuf[0] = '\033';
                        cbuf[1] = wch;
                        term_keyinputw(
                            wgs->term, cbuf +!left_alt, 1+!!left_alt);
                    }
                }
                show_mouseptr(wgs, false);
            }

            return p - output;
        }
    }

#ifdef MOD_PERSO
    /* KiTTY modifyOtherKeys, Ctrl+Alt taken as AltGr ("Control-Alt is
     * different from AltGr" off): a key AltGr turns into a character went
     * out as that character above; one it does not is Ctrl+Alt+key. */
    if (key_down && r == 0 && ctrl_left_alt && !wgs->compose_state) {
        unsigned kkp_flags = term_kkp_flags(wgs->term);
        if (kkp_flags) {
            /* KiTTY: the kitty keyboard protocol first, as above */
            int n = kitty_kkp_translate(
                wgs, kkp_flags, KKP_MODS(true) | KKP_CTRL,
                (HIWORD(lParam) & KF_REPEAT) ? KKP_REPEAT : KKP_PRESS,
                kkp_vk, kkp_ext, scan, keystate, kbd_layout, output,
                KKP_BUFFER_SIZE);
            if (n > 0)
                return n;
            if (n < 0)
                return 0;
        } else if (wgs->term->modify_other_keys) {
            unsigned mods = KMK_CTRL | KMK_ALT |
                            ((keystate[VK_SHIFT] & 0x80) ? KMK_SHIFT : 0);
            int n = kitty_modkeys_translate(wgs, mods, wParam, scan, keystate,
                                            kbd_layout, output, 20);
            if (n)
                return n;
        }
    }
#undef KKP_MODS
#endif

    /*
     * ALT alone may or may not want to bring up the System menu.
     * If it's not meant to, we return 0 on presses or releases of
     * ALT, to show that we've swallowed the keystroke. Otherwise
     * we return -1, which means Windows will give the keystroke
     * its default handling (i.e. bring up the System menu).
     */
    if (wParam == VK_MENU && !conf_get_bool(wgs->conf, CONF_alt_only))
        return 0;

    return -1;
}

#ifdef MOD_PERSO
/* KiTTY [KiTTY] wintitle=yes: decorate every window title with live status
 * markers - the [cols x rows] size suffix ([KiTTY] size=yes, maximised
 * included) and (PROTECTED)/(ONTOP). The raw title is remembered so
 * kitty_refresh_title() can re-decorate when a state changes (resize, protect
 * or always-on-top toggle). SECURITY: unlike classic KiTTY the title text is
 * never PARSED here - the old __xy title-scan dispatcher stays dead and
 * decoration is strictly one-way output. */
static char *kitty_raw_title = NULL;
static int kitty_raw_title_cp = DEFAULT_CODEPAGE;

/* "Print dynamic ports in window title" (Connection > SSH > Tunnels): the
 * local ports the dynamic (SOCKS) forwardings listen on, in the order they
 * opened. Kept by kitty_pf_dynamic (ssh/portfwd.c's hook). Empty again
 * when the connection ends. */
static unsigned *kitty_socks_ports = NULL;
static size_t kitty_socks_n = 0, kitty_socks_size = 0;

static void kitty_pf_dynamic(unsigned port, bool listening)
{
    size_t i;
    for (i = 0; i < kitty_socks_n; i++)
        if (kitty_socks_ports[i] == port)
            break;
    if (listening && i == kitty_socks_n) {
        sgrowarray(kitty_socks_ports, kitty_socks_size, kitty_socks_n);
        kitty_socks_ports[kitty_socks_n++] = port;
    } else if (!listening && i < kitty_socks_n) {
        memmove(kitty_socks_ports + i, kitty_socks_ports + i + 1,
                (kitty_socks_n - i - 1) * sizeof(*kitty_socks_ports));
        kitty_socks_n--;
    } else {
        return;
    }
    kitty_refresh_title();
}

static void kitty_put_socks_ports(WinGuiSeat *wgs, strbuf *sb)
{
    size_t i;
    if (!kitty_socks_n || !wgs->conf ||
        !conf_get_bool(wgs->conf, CONF_ssh_tunnel_print_in_title))
        return;
    put_dataz(sb, KT_TITLE_SOCKS_OPEN);
    for (i = 0; i < kitty_socks_n; i++)
        put_fmt(sb, "%s%u", i ? KT_TITLE_SOCKS_SEP : "", kitty_socks_ports[i]);
    put_dataz(sb, KT_TITLE_SOCKS_CLOSE);
}

static char *kitty_decorate_title(WinGuiSeat *wgs, const char *title)
{
    strbuf *sb;
    if (!GetTitleBarFlag()) {
        /* the SOCKS ports are a session setting of their own: shown also
         * without the other markers */
        sb = strbuf_new();
        put_dataz(sb, title);
        kitty_put_socks_ports(wgs, sb);
        return strbuf_to_str(sb);
    }
    sb = strbuf_new();
    put_dataz(sb, title);
    kitty_put_socks_ports(wgs, sb);
    /* Maximised too: classic KiTTY skipped the suffix while zoomed, and the
     * revived feature kept that habit (79ef06be1) - but a maximised terminal
     * has a real size, and it is the one users most want to read off.
     * Columns first, like PuTTY's own resize tip (sizetip.c), xterm and
     * everyone else; classic KiTTY printed rows first. */
    if (GetSizeFlag() && wgs->term)
        put_fmt(sb, KT_TITLE_SIZE, wgs->term->cols, wgs->term->rows);
    if (GetProtectFlag())
        put_dataz(sb, KT_TITLE_PROTECTED);
    if (conf_get_bool(wgs->conf, CONF_alwaysontop))
        put_dataz(sb, KT_TITLE_ONTOP);
    /* KiTTY: this terminal RECEIVES broadcasts - the session accepts them and
     * the installation's master switch is on. Both, on purpose: a session
     * ticked while sendcmdmode is off receives nothing, and a marker that
     * said otherwise would be a lie. Refreshed by the Tools toggle and by
     * Change Settings (both call kitty_refresh_title()). */
    if (kitty_broadcast_default() && kitty_broadcast_armed(wgs))
        put_dataz(sb, KT_TITLE_BROADCAST);
    /* KiTTY: this process runs with the restricted ACL (-restrict-acl, "&R"
     * from a parent, or [KiTTY] restrictacl=yes). Unlike its neighbours the
     * state cannot change after startup, so it needs no kitty_refresh_title()
     * plumbing - but it is worth showing, because a restrictacl= line in the
     * wrong kitty.ini leaves the user believing they are hardened in silence. */
    if (restricted_acl())
        put_dataz(sb, KT_TITLE_RESTRICTED);
    /* KiTTY: what a program on the host reports (OSC 7501): 45%, working,
     * blocked, failed, done. Refreshed by kitty_hostnotify.c on a change. */
    put_dataz(sb, kitty_hostnotify_title_marker());
    /*
     * KiTTY: a clipboard permission is live. Agreeing to be read once is not
     * agreeing to be read invisibly from then on, so while the permission lasts it
     * is on the window.
     *
     * "(paused)" is the case that earns this its keep. Losing focus suspends the
     * permission, and losing focus is exactly when the user CAN read the title -
     * they are looking at something in front of this window. A permission that
     * silently stopped applying would be worse than none, because they would have
     * no idea why the editor had stopped seeing pastes.
     *
     * Short markers, and at the end: the connection name has to survive the
     * taskbar cutting the title off, so it keeps the first characters.
     */
    /* The clipboard markers are NOT added here. They are Unicode, and this
     * function works on the session's raw title in whatever codepage it arrived
     * in - appending UTF-8 to a codepage-1252 title mangles both. They go on in
     * wintw_set_title instead, after the conversion to wide characters, where
     * there is no codepage left to get wrong. */
    return strbuf_to_str(sb);
}

/* Re-apply the decorations to the last raw title (called after a state
 * change). The set-title path dedupes, so this is cheap when nothing moved. */
void kitty_active_logevent(const char *msg)
{
    WinGuiSeat *wgs;
    if (!MainHwnd) return;
    wgs = (WinGuiSeat *)GetWindowLongPtr(MainHwnd, GWLP_USERDATA);
    if (wgs && wgs->logctx)
        logevent(wgs->logctx, msg);
}

void kitty_refresh_title(void)
{
    WinGuiSeat *wgs;
    if (!MainHwnd || !kitty_raw_title) return;
    wgs = (WinGuiSeat *)GetWindowLongPtr(MainHwnd, GWLP_USERDATA);
    if (!wgs) return;
    win_set_title(&wgs->termwin, kitty_raw_title, kitty_raw_title_cp);
}

/* KiTTY: the end of the update check's title notice (kitty_updater.c). The
 * notice wrote the window text past the title the terminal holds: the held
 * title goes back without the duplicate check (Unicode, with every title
 * change made during the notice). The frame goes back through its owners:
 * the theme's colours, then a clipboard tint, workplace green or root red
 * (kitty_osc52_state_changed). */
void kitty_title_notice_end(void)
{
    WinGuiSeat *wgs;
    if (!MainHwnd) return;
    wgs = (WinGuiSeat *)GetWindowLongPtr(MainHwnd, GWLP_USERDATA);
    if (!wgs) return;
    kitty_refresh_title();
    if (wgs->window_name &&
        (conf_get_bool(wgs->conf, CONF_win_name_always) || !IsIconic(wgs->term_hwnd)))
        sw_SetWindowText(wgs->term_hwnd, wgs->window_name);
    kitty_theme_frame(wgs->term_hwnd, kitty_theme_app_dark());
    kitty_osc52_state_changed(wgs->term);
}

/*
 * KiTTY: the window's NAME ("Terminal Name...", hknet/KiTTY#54) and what
 * this window publishes about itself for the launcher.
 *
 * The name belongs to the window, not to the session: it is not saved, and a
 * new window of the same session starts without one. It goes IN FRONT of the
 * title, whatever [KiTTY] wintitle is set to (the user chose it, and the taskbar
 * button keeps the first characters), and after the codepage conversion, for
 * the reason the clipboard markers are: the name is Unicode, the raw title may
 * be in any codepage.
 *
 * The launcher's "Open Sessions" list reads three window PROPERTIES of this
 * window (kitty_launcher.c, struct THWin), each holding a GLOBAL ATOM with the
 * text - a property value is a plain number any process can read, and the
 * global atom table gives the text back, without a message to this window:
 *   "KiTTY.session"  the saved session's name, else user@host (else the host)
 *   "KiTTY.folder"   that session's Folder; absent for "Default" or none
 *   "KiTTY.winname"  the name; absent when there is none
 *   "KiTTY.icontitle" the shown icon title (what a minimised window shows,
 *                    before any decoration)
 *   "KiTTY.hosttitle" the title the host set last; absent when none
 * Refreshed on every title change (a changed value only), removed with the
 * window. Each atom's text is "<window handle in hex>|<value>": the atom table
 * compares case-insensitively and shares equal strings, so without the handle
 * two windows named "db" and "DB" would read back as the one added first, and
 * a value like "#123" would be taken as an integer atom. The launcher drops
 * everything up to the first '|'. An atom holds 255 characters at most, so a
 * value is cut at 245.
 */
static wchar_t *kitty_winname = NULL;          /* NULL or "" = no name */

const wchar_t *kitty_window_name_get(void)
{
    return kitty_winname ? kitty_winname : L"";
}

/* The name in front of the converted title. Takes `name`, returns the title
 * to show (the same string when there is no window name). */
static wchar_t *kitty_winname_decorate_wide(wchar_t *name)
{
    wchar_t *out;
    size_t len;
    if (!kitty_winname || !*kitty_winname)
        return name;
    len = wcslen(kitty_winname) + wcslen(KT_WINLABEL_SEP) + wcslen(name) + 1;
    out = snewn(len, wchar_t);
    wcscpy(out, kitty_winname);
    wcscat(out, KT_WINLABEL_SEP);
    wcscat(out, name);
    sfree(name);
    return out;
}

struct kitty_winprop {
    const wchar_t *prop;     /* the property's name */
    ATOM atom;               /* the atom this window holds, 0 = none */
    wchar_t value[256];      /* its text, to see a change */
};
/* The fourth is not the launcher's: "KiTTY.identbase" is the base of
 * %KITTY_WINDOW% (the session's "Terminal Name base", else the session value
 * of the first), which the windows compare to share out their numbers
 * (kitty_win_ordinal_claim). */
static struct kitty_winprop kitty_winprops[6] = {
    { L"KiTTY.session" }, { L"KiTTY.folder" }, { L"KiTTY.winname" },
    { L"KiTTY.identbase" }, { L"KiTTY.icontitle" }, { L"KiTTY.hosttitle" },
};
static int kitty_win_ordinal_claim(WinGuiSeat *wgs);

static void kitty_winprop_set(HWND hwnd, struct kitty_winprop *p,
                              const wchar_t *value)
{
    wchar_t v[256], text[256];
    ATOM a = 0;
    wcsncpy(v, value ? value : L"", 245);
    v[245] = L'\0';
    if (p->atom && !wcscmp(v, p->value))
        return;                                  /* unchanged */
    /* The old atom goes first: were it still there, a new value differing
     * only in case would get it back, with the old spelling. */
    RemovePropW(hwnd, p->prop);
    if (p->atom)
        GlobalDeleteAtom(p->atom);
    if (v[0]) {
        _snwprintf(text, lenof(text), L"%lX|%ls",
                   (unsigned long)(ULONG_PTR)hwnd, v);
        text[lenof(text) - 1] = L'\0';
        a = GlobalAddAtomW(text);
    }
    if (a)
        SetPropW(hwnd, p->prop, (HANDLE)(ULONG_PTR)a);
    p->atom = a;
    wcscpy(p->value, a ? v : L"");
}

static void kitty_winprops_publish(WinGuiSeat *wgs)
{
    const char *sn, *folder, *host, *user;
    char base[256];       /* no more wide characters than bytes: fits wbase */
    wchar_t wbase[256], wfolder[256];
    bool user_utf8 = false;
    UINT base_cp = CP_ACP;
    HWND hwnd = wgs ? wgs->term_hwnd : NULL;

    if (!hwnd)
        return;
    sn = conf_get_str(wgs->conf, CONF_sessionname);
    folder = conf_get_str(wgs->conf, CONF_folder);
    host = conf_get_str(wgs->conf, CONF_host);
    /* The user name is a STR_AMBI setting: conf_get_str refuses it (an
     * assertion), and it may be UTF-8 rather than the ANSI codepage. */
    user = conf_get_str_ambi(wgs->conf, CONF_username, &user_utf8);
    if (sn && *sn && strcmp(sn, "Default Settings") != 0) {
        snprintf(base, sizeof(base), "%s", sn);
        if (!folder || !strcmp(folder, "Default"))
            folder = "";
    } else {
        if (host && *host && user && *user) {
            snprintf(base, sizeof(base), "%s@%s", user, host);
            if (user_utf8)
                base_cp = CP_UTF8;
        } else
            snprintf(base, sizeof(base), "%s", host ? host : "");
        folder = "";
    }
    if (!MultiByteToWideChar(base_cp, 0, base, -1, wbase, lenof(wbase)))
        wbase[0] = L'\0';
    wbase[lenof(wbase) - 1] = L'\0';
    if (!MultiByteToWideChar(CP_ACP, 0, folder, -1, wfolder, lenof(wfolder)))
        wfolder[0] = L'\0';
    wfolder[lenof(wfolder) - 1] = L'\0';
    kitty_winprop_set(hwnd, &kitty_winprops[0], wbase);
    kitty_winprop_set(hwnd, &kitty_winprops[1], wfolder);
    kitty_winprop_set(hwnd, &kitty_winprops[2], kitty_window_name_get());
    {
        /* The %KITTY_WINDOW% base: "Terminal Name base" with Windows'
         * %VAR% expanded (%USERNAME%-db, so two people on one server account
         * do not meet in one tmux session), else the session value. An
         * unknown %name% stays as written, as in the #472 paths; a result
         * that does not fit keeps the text as typed. */
        const char *wn = conf_get_str(wgs->conf, CONF_window_name);
        wchar_t wtyped[256], wident[256];
        if (!wn || !*wn ||
            !MultiByteToWideChar(CP_ACP, 0, wn, -1, wtyped, lenof(wtyped))) {
            wcscpy(wident, wbase);
        } else {
            DWORD got;
            wtyped[lenof(wtyped) - 1] = L'\0';
            got = ExpandEnvironmentStringsW(wtyped, wident, lenof(wident));
            if (!got || got > lenof(wident))
                wcscpy(wident, wtyped);
        }
        wident[lenof(wident) - 1] = L'\0';
        kitty_winprop_set(hwnd, &kitty_winprops[3], wident);
    }
    /* The launcher labels a window by its icon title, and tells windows of
     * one session apart by the host's title (kitty_launcher.c). */
    kitty_winprop_set(hwnd, &kitty_winprops[4],
                      wgs->icon_name ? wgs->icon_name : L"");
    {
        int hcp = DEFAULT_CODEPAGE;
        const char *ht = wgs->term ? term_host_title(wgs->term, &hcp) : NULL;
        wchar_t *wht = ht ? dup_mb_to_wc(hcp, ht) : NULL;
        kitty_winprop_set(hwnd, &kitty_winprops[5], wht ? wht : L"");
        sfree(wht);
    }
    /* The window's number (KiTTY.ordinal) from the start, not only when
     * %KITTY_WINDOW% first needs it: the launcher numbers windows that look
     * the same by it. A named window holds none. */
    if (!kitty_winname || !*kitty_winname)
        kitty_win_ordinal_claim(wgs);
    /* Ctrl+Tab takes part in the switching only between windows that have it
     * on: the flag is what CtrlTabWindowProc looks for in the others. */
    if (conf_get_int(wgs->conf, CONF_ctrl_tab_switch) && GetCtrlTabFlag())
        SetPropW(hwnd, KITTY_CTRLTAB_PROP, (HANDLE)1);
    else
        RemovePropW(hwnd, KITTY_CTRLTAB_PROP);
}

/*
 * "The session is over, the window is still open" (connection closed or
 * lost, the window kept by close-on-exit or waiting to reconnect): the
 * launcher's Open Sessions shows the entry with "(disconnected)". A plain
 * flag property, no atom - the launcher only asks whether it is there. Set
 * wherever session_closed is set, cleared when a new connection starts.
 */
#define KITTY_CLOSED_PROP L"KiTTY.closed"
/* This window's number among the open windows of its session, for
 * %KITTY_WINDOW% without a name (kitty_win_ordinal_claim). A plain number. */
#define KITTY_ORDINAL_PROP L"KiTTY.ordinal"
static void kitty_winprop_closed(HWND hwnd, bool closed)
{
    if (!hwnd)
        return;
    if (closed) {
        SetPropW(hwnd, KITTY_CLOSED_PROP, (HANDLE)1);
        /* Every route that ends a session comes through here: a host's
         * taskbar progress (OSC 9;4) ends with it. */
        kitty_hostnotify_session_ended();
    } else
        RemovePropW(hwnd, KITTY_CLOSED_PROP);
}

/* The window is going: its atoms with it. */
static void kitty_winprops_remove(HWND hwnd)
{
    int i;
    for (i = 0; i < lenof(kitty_winprops); i++)
        kitty_winprop_set(hwnd, &kitty_winprops[i], L"");
    RemovePropW(hwnd, KITTY_CTRLTAB_PROP);
    RemovePropW(hwnd, KITTY_CLOSED_PROP);
    RemovePropW(hwnd, KITTY_ORDINAL_PROP);
}

/* The window is about to go, for good: the global atoms are released (they
 * outlive the process otherwise, until the user logs off) and the launcher is
 * notified (kitty_launcher_window_gone). Once per window, from whichever route
 * gets there first - just before DestroyWindow (WM_CLOSE, TIMER_CLOSEGROUP),
 * kitty_on_window_closing (the PostQuitMessage routes, which never see
 * WM_DESTROY) and WM_DESTROY itself. The early calls matter: this window is
 * still on the screen and in front, so the launcher may put the next one in
 * front. */
static void kitty_window_leaving(HWND hwnd)
{
    static bool left = false;
    if (left || !hwnd)
        return;
    left = true;
    kitty_hostnotify_session_ended();   /* the taskbar progress (OSC 9;4) */
    kitty_hostnotify_shutdown();        /* ...and its COM interface */
    kitty_winprops_remove(hwnd);
    if (!KITTY_EMBEDDED())
        kitty_launcher_window_gone(hwnd);
}

/* This window's number for %KITTY_WINDOW% (kitty_win_ordinal_claim, below):
 * 0 = none claimed; the number -winslot asks for, 0 = none. */
#define KITTY_ORDINAL_MAX 1024
static int kitty_win_ordinal = 0;
static int kitty_win_ordinal_want = 0;

void kitty_window_slot_want(int n)
{
    kitty_win_ordinal_want = (n >= 1 && n <= KITTY_ORDINAL_MAX) ? n : 0;
}

/*
 * The Restart Manager command line of a window of a SAVED session: -load
 * "<session>", plus -winname "<name>" while the window has a name, else
 * -winslot <n> once it holds a number, so that a Windows restart or an
 * in-place upgrade brings the window back as the same %KITTY_WINDOW% - and a
 * remote session keyed on it re-attaches. Called at startup (windows/putty.c,
 * before the window exists), on every change of the name and when a number
 * is claimed. An unsaved session is not registered here: it keeps the bare
 * relaunch putty.c gives it, which reopens the configuration box.
 *
 * The name is quoted by the rules the command line is split with
 * (split_into_argv): a quote becomes \", and backslashes are doubled where
 * they precede a quote or the closing quote. A line that would not fit the
 * Restart Manager's limit is registered without the name.
 */
#ifndef RESTART_MAX_CMD_LINE
#define RESTART_MAX_CMD_LINE 1024
#endif
void kitty_restart_register_session(const char *sessname)
{
    wchar_t wcl[RESTART_MAX_CMD_LINE];
    char rcl[2048];
    const wchar_t *name = kitty_window_name_get();

    if (!sessname || !*sessname)
        return;
    snprintf(rcl, sizeof(rcl), "-load \"%s\"", sessname);
    if (MultiByteToWideChar(CP_ACP, 0, rcl, -1, wcl, lenof(wcl)) <= 0)
        return;
    if (*name) {
        size_t n = wcslen(name), i, j, bs = 0, k;
        wchar_t *arg = snewn(2 * n + 16, wchar_t);
        wcscpy(arg, L" -winname \"");
        j = wcslen(arg);
        for (i = 0; i < n; i++) {
            if (name[i] == L'\\') {
                bs++;
                continue;
            }
            for (k = 0; k < (name[i] == L'"' ? 2 * bs + 1 : bs); k++)
                arg[j++] = L'\\';
            bs = 0;
            arg[j++] = name[i];
        }
        for (k = 0; k < 2 * bs; k++)
            arg[j++] = L'\\';
        arg[j++] = L'"';
        arg[j] = L'\0';
        if (wcslen(wcl) + j < lenof(wcl))
            wcscat(wcl, arg);
        sfree(arg);
    } else if (kitty_win_ordinal > 0 || kitty_win_ordinal_want > 0) {
        /* before the claim: the number -winslot asked for */
        wchar_t arg[32];
        _snwprintf(arg, lenof(arg), L" -winslot %d", kitty_win_ordinal > 0 ?
                   kitty_win_ordinal : kitty_win_ordinal_want);
        arg[lenof(arg) - 1] = L'\0';
        if (wcslen(wcl) + wcslen(arg) < lenof(wcl))
            wcscat(wcl, arg);
    }
    RegisterApplicationRestart(wcl, 0);
}

/* Set (or, empty, clear) the window's name: from the "Terminal Name" box
 * (kitty_inputbox.c) and -winname (windows/putty.c) - a name given to this
 * one window. The session's "Terminal Name base" is not a name: it only
 * changes the base of the numbered %KITTY_WINDOW%. Blanks around it are
 * dropped, and it is cut at 245 characters - what the launcher's property can
 * carry (kitty_winprop_set), so the title, the launcher and %KITTY_WINDOW%
 * all see the same name. A named window gives up its number, so the next new
 * window of its base can take it. */
#define KITTY_WINNAME_MAX 245
/* /title <text>: the window-only title (placeholders expanded by the
 * terminal); NULL or "" = the configured title again. Not saved. */
void kitty_window_only_title_set(const char *title)
{
    WinGuiSeat *wgs;
    if (MainHwnd &&
        (wgs = (WinGuiSeat *)GetWindowLongPtr(MainHwnd, GWLP_USERDATA)) != NULL &&
        wgs->term)
        term_set_window_only_title(wgs->term, title);
}

void kitty_window_name_set(const wchar_t *name)
{
    WinGuiSeat *wgs;
    size_t len;
    while (name && (*name == L' ' || *name == L'\t'))
        name++;
    len = name ? wcslen(name) : 0;
    if (len > KITTY_WINNAME_MAX)
        len = KITTY_WINNAME_MAX;
    while (len && (name[len - 1] == L' ' || name[len - 1] == L'\t'))
        len--;
    sfree(kitty_winname);
    kitty_winname = NULL;
    if (len) {
        kitty_winname = snewn(len + 1, wchar_t);
        memcpy(kitty_winname, name, len * sizeof(wchar_t));
        kitty_winname[len] = L'\0';
        kitty_win_ordinal = 0;
        if (MainHwnd)
            RemovePropW(MainHwnd, KITTY_ORDINAL_PROP);
    }
    kitty_refresh_title();
    if (MainHwnd &&
        (wgs = (WinGuiSeat *)GetWindowLongPtr(MainHwnd, GWLP_USERDATA)) != NULL) {
        kitty_winprops_publish(wgs);
        /* the Restart Manager relaunches it under the new name */
        kitty_restart_register_session(
            conf_get_str(wgs->conf, CONF_sessionname));
    }
}

/*
 * KiTTY: the window's identity for the far end (cyd01/KiTTY#473).
 *
 * A remote tmux or screen session can be re-attached after a dropped
 * connection, a restart of KiTTY++ or a reboot of this machine only if the
 * far end is told WHICH window is asking. These tokens tell it:
 *
 *   %KITTY_WINDOW%   the window's name; without one, the base + "-" + the
 *                    window's number among the open windows of that base:
 *                    db, db-2 (number 1 is the base alone). The base is
 *                    the session's "Terminal Name
 *                    base" (WindowName), else the session as the launcher
 *                    lists it (the saved session, else user@host)
 *   %KITTY_SESSION%  the saved session's name; empty for an unsaved one
 *   %KITTY_USER%     the configured user name (may be empty)
 *   %KITTY_HOST%     the configured host
 *   %KITTY_PORT%     the configured port
 *   %KITTY_HWND%     this window's handle, in hex
 *
 * They are expanded for every connection attempt of this window, in three
 * places: the VALUES of the environment variables (Connection > Login >
 * Environment - sent
 * as SSH "env" requests, so the server's sshd needs "AcceptEnv KITTY_*";
 * telnet sends them too), the SSH remote command (both through
 * kitty_winident_conf, into the copy start_backend hands the backend), and
 * the auto-command (kitty_autocommand_tick, typed into the session, so it
 * needs nothing from the server). The stored settings keep the tokens.
 *
 * Namespaced so they never meet the %VAR% expansion of paths
 * (cyd01/KiTTY#472). A name matches ignoring case, like Windows' own %VAR%;
 * an unknown %KITTY_...% and every other %...% stay exactly as they are.
 *
 * What an inserted value may contain (kitty_winident_put):
 *  - control characters are dropped: C0 (tab, CR, LF ...), DEL, C1 and the
 *    Unicode line and paragraph separators - a line break in a name would end
 *    a typed command early;
 *  - a character the target's code page cannot hold becomes '_', never '?'
 *    (a shell wildcard), and no best-fit substitute is taken (that can turn a
 *    look-alike into a real quote);
 *  - in the auto-command only, a backslash is doubled: KiTTY reads that text
 *    for its own \n, \p ... escapes, and the doubled one arrives as one.
 * Spaces and quotes are left alone, so a name gives the same value by every
 * route. The command decides the quoting: tmux new -A -s '%KITTY_WINDOW%'.
 *
 * The number is claimed the first time it is needed, published as
 * KITTY_ORDINAL_PROP beside the base (KiTTY.identbase): the number -winslot
 * asked for when no other open window of the same base holds it, else the
 * smallest free one. A named mutex covers the scan and the publishing, so two
 * windows starting together cannot take the same number. It is kept while the
 * base stays the same; a changed base claims again, asking for the old
 * number first. The Restart Manager line then carries it (-winslot), so a
 * Windows restart brings the window back as the same %KITTY_WINDOW%.
 */
static wchar_t kitty_win_ordinal_base[256];   /* the base it was claimed for */

struct kitty_ordinal_scan {
    HWND self;
    const wchar_t *base;
    bool used[KITTY_ORDINAL_MAX + 1];
};

static BOOL CALLBACK kitty_ordinal_enum(HWND hwnd, LPARAM lp)
{
    struct kitty_ordinal_scan *s = (struct kitty_ordinal_scan *)lp;
    wchar_t text[256];
    const wchar_t *bar;
    ATOM a;
    int n;

    if (hwnd == s->self)
        return TRUE;
    n = (int)(INT_PTR)GetPropW(hwnd, KITTY_ORDINAL_PROP);
    if (n <= 0 || n > KITTY_ORDINAL_MAX)
        return TRUE;
    a = (ATOM)(ULONG_PTR)GetPropW(hwnd, L"KiTTY.identbase");
    if (!a || !GlobalGetAtomNameW(a, text, lenof(text)))
        return TRUE;
    bar = wcschr(text, L'|');        /* "<hwnd>|<base>", see above */
    if (bar && !_wcsicmp(bar + 1, s->base))
        s->used[n] = true;
    return TRUE;
}

static int kitty_win_ordinal_claim(WinGuiSeat *wgs)
{
    struct kitty_ordinal_scan *s;
    const wchar_t *base = kitty_winprops[3].value;
    HANDLE lock;
    bool held = false;
    int n;

    if (kitty_win_ordinal) {
        if (!_wcsicmp(base, kitty_win_ordinal_base))
            return kitty_win_ordinal;
        kitty_win_ordinal_want = kitty_win_ordinal;   /* base changed */
        kitty_win_ordinal = 0;
    }
    lock = CreateMutexW(NULL, FALSE, L"Local\\KiTTY.winident.slot");
    if (lock) {
        DWORD r = WaitForSingleObject(lock, 2000);
        held = (r == WAIT_OBJECT_0 || r == WAIT_ABANDONED);
    }
    s = snew(struct kitty_ordinal_scan);
    memset(s, 0, sizeof(*s));
    s->self = wgs->term_hwnd;
    s->base = base;
    EnumWindows(kitty_ordinal_enum, (LPARAM)s);
    if (kitty_win_ordinal_want && !s->used[kitty_win_ordinal_want]) {
        n = kitty_win_ordinal_want;
    } else {
        for (n = 1; n < KITTY_ORDINAL_MAX && s->used[n]; n++)
            ;
    }
    sfree(s);
    kitty_win_ordinal = n;
    kitty_win_ordinal_want = 0;
    wcsncpy(kitty_win_ordinal_base, base, lenof(kitty_win_ordinal_base) - 1);
    kitty_win_ordinal_base[lenof(kitty_win_ordinal_base) - 1] = L'\0';
    if (wgs->term_hwnd)
        SetPropW(wgs->term_hwnd, KITTY_ORDINAL_PROP, (HANDLE)(INT_PTR)n);
    if (held)
        ReleaseMutex(lock);
    if (lock)
        CloseHandle(lock);
    /* the Restart Manager brings it back with this number */
    kitty_restart_register_session(conf_get_str(wgs->conf, CONF_sessionname));
    return n;
}

enum { KWI_WINDOW, KWI_SESSION, KWI_USER, KWI_HOST, KWI_PORT, KWI_HWND };
static const char *const kitty_winident_names[] = {
    "KITTY_WINDOW", "KITTY_SESSION", "KITTY_USER",
    "KITTY_HOST", "KITTY_PORT", "KITTY_HWND",
};

/* The text a token stands for, newly allocated. */
static wchar_t *kitty_winident_value(WinGuiSeat *wgs, Conf *conf, int which)
{
    wchar_t w[300];
    const char *s;
    bool utf8 = false;

    w[0] = L'\0';
    switch (which) {
      case KWI_WINDOW:
        if (*kitty_window_name_get()) {
            _snwprintf(w, lenof(w), L"%ls", kitty_window_name_get());
        } else {
            int n;
            kitty_winprops_publish(wgs);     /* the base, current */
            n = kitty_win_ordinal_claim(wgs);
            /* the first window is the base alone: db, db-2, db-3 */
            if (kitty_winprops[3].value[0] && n == 1)
                _snwprintf(w, lenof(w), L"%ls", kitty_winprops[3].value);
            else if (kitty_winprops[3].value[0])
                _snwprintf(w, lenof(w), L"%ls-%d", kitty_winprops[3].value, n);
            else
                _snwprintf(w, lenof(w), L"%d", n);
        }
        w[lenof(w) - 1] = L'\0';
        break;
      case KWI_SESSION:
        s = conf_get_str(conf, CONF_sessionname);
        if (s && *s && strcmp(s, "Default Settings") != 0)
            return dup_mb_to_wc(CP_ACP, s);
        break;
      case KWI_USER:
        /* STR_AMBI: conf_get_str would assert, and it may be UTF-8 */
        s = conf_get_str_ambi(conf, CONF_username, &utf8);
        return dup_mb_to_wc(utf8 ? CP_UTF8 : CP_ACP, s ? s : "");
      case KWI_HOST:
        s = conf_get_str(conf, CONF_host);
        return dup_mb_to_wc(CP_ACP, s ? s : "");
      case KWI_PORT:
        _snwprintf(w, lenof(w), L"%d", conf_get_int(conf, CONF_port));
        w[lenof(w) - 1] = L'\0';
        break;
      case KWI_HWND:
        _snwprintf(w, lenof(w), L"%lX",
                   (unsigned long)(ULONG_PTR)wgs->term_hwnd);
        w[lenof(w) - 1] = L'\0';
        break;
    }
    {
        size_t len = wcslen(w) + 1;
        wchar_t *out = snewn(len, wchar_t);
        memcpy(out, w, len * sizeof(wchar_t));
        return out;
    }
}

/* Append value `v` to `sb` in code page `cp`, cleaned as the block comment
 * above says; `typed` = the auto-command (backslashes doubled). */
static void kitty_winident_put(strbuf *sb, const wchar_t *v, UINT cp,
                               bool typed)
{
    size_t n = wcslen(v), i, j = 0;
    wchar_t *clean = snewn(2 * n + 1, wchar_t);
    const char *defchar = "_";
    DWORD flags = WC_NO_BEST_FIT_CHARS;
    int len;

    for (i = 0; i < n; i++) {
        wchar_t c = v[i];
        if (c < 0x20 || c == 0x7F || (c >= 0x80 && c <= 0x9F) ||
            c == 0x2028 || c == 0x2029)
            continue;
        if (typed && c == L'\\')
            clean[j++] = L'\\';
        clean[j++] = c;
    }
    clean[j] = L'\0';
    if (cp == CP_ACP)
        cp = GetACP();              /* which may be UTF-8 on this system */
    if (cp == CP_UTF8) {
        defchar = NULL;             /* both refused for UTF-8 */
        flags = 0;
    }
    if (j && (len = WideCharToMultiByte(cp, flags, clean, -1, NULL, 0,
                                        defchar, NULL)) > 0) {
        char *mb = snewn(len, char);
        if (WideCharToMultiByte(cp, flags, clean, -1, mb, len,
                                defchar, NULL) > 0)
            put_dataz(sb, mb);
        sfree(mb);
    }
    sfree(clean);
}

/* Expand the %KITTY_...% tokens of `in` (text in code page `cp`). Returns a
 * new string, or NULL when there was nothing to expand - the caller keeps
 * its own text then. */
static char *kitty_winident_expand(WinGuiSeat *wgs, Conf *conf,
                                   const char *in, UINT cp, bool typed)
{
    strbuf *sb = NULL;
    const char *p, *done;

    if (!wgs || !in || !strchr(in, '%'))
        return NULL;
    p = done = in;
    while ((p = strchr(p, '%')) != NULL) {
        const char *end = strchr(p + 1, '%');
        size_t len;
        int k, which = -1;
        wchar_t *v;

        if (!end)
            break;
        len = end - (p + 1);
        for (k = 0; k < lenof(kitty_winident_names); k++)
            if (strlen(kitty_winident_names[k]) == len &&
                !_strnicmp(p + 1, kitty_winident_names[k], len)) {
                which = k;
                break;
            }
        if (which < 0) {
            p++;       /* not ours: this '%' stays, the next may open one */
            continue;
        }
        if (!sb)
            sb = strbuf_new();
        put_data(sb, done, p - done);
        v = kitty_winident_value(wgs, conf, which);
        kitty_winident_put(sb, v, cp, typed);
        sfree(v);
        p = done = end + 1;
    }
    if (!sb)
        return NULL;
    put_dataz(sb, done);
    return strbuf_to_str(sb);
}

/* The session's Conf with the tokens expanded in the environment-variable
 * values and the SSH remote command, for the backend; NULL = none there. */
static Conf *kitty_winident_conf(WinGuiSeat *wgs, Conf *src)
{
    Conf *out = NULL;
    char *key, *val, *x;
    bool utf8 = false;

    /* Walk `src`, write `out`: replacing an entry frees it, and `key`
     * points into the Conf being walked. */
    for (val = conf_get_str_strs(src, CONF_environmt, NULL, &key);
         val != NULL;
         val = conf_get_str_strs(src, CONF_environmt, key, &key)) {
        if ((x = kitty_winident_expand(wgs, src, val, CP_ACP, false)) != NULL) {
            if (!out)
                out = conf_copy(src);
            conf_set_str_str(out, CONF_environmt, key, x);
            sfree(x);
        }
    }
    /* STR_AMBI: stored back in the encoding it came in */
    val = conf_get_str_ambi(src, CONF_remote_cmd, &utf8);
    if ((x = kitty_winident_expand(wgs, src, val, utf8 ? CP_UTF8 : CP_ACP,
                                   false)) != NULL) {
        if (!out)
            out = conf_copy(src);
        if (utf8)
            conf_set_utf8(out, CONF_remote_cmd, x);
        else
            conf_set_str(out, CONF_remote_cmd, x);
        sfree(x);
    }
    return out;
}

/* The auto-command's text with the tokens expanded (kitty_bridge.c), for the
 * active terminal window; NULL = nothing to expand. */
char *kitty_winident_expand_typed(const char *in)
{
    WinGuiSeat *wgs = MainHwnd ?
        (WinGuiSeat *)GetWindowLongPtr(MainHwnd, GWLP_USERDATA) : NULL;
    if (!wgs)
        return NULL;
    return kitty_winident_expand(wgs, wgs->conf, in, CP_ACP, true);
}
#endif

static void wintw_set_title(TermWin *tw, const char *title, int codepage)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
#ifdef MOD_PERSO
    wchar_t *new_window_name;
    {
        char *decorated;
        if (kitty_raw_title != title) {   /* self-alias via kitty_refresh_title */
            sfree(kitty_raw_title);
            kitty_raw_title = dupstr(title);
            kitty_raw_title_cp = codepage;
        }
        decorated = kitty_decorate_title(wgs, kitty_raw_title);
        new_window_name = dup_mb_to_wc(codepage, decorated);
        sfree(decorated);
        /* Clipboard markers go on AFTER the codepage conversion: they are Unicode,
         * and the title itself may have arrived in any codepage. */
        new_window_name = kitty_clip_decorate_wide(wgs, new_window_name);
#ifdef MOD_FAR2L
        /* far2l has the keyboard: last, so the title ends in it, and not
         * subject to [KiTTY] wintitle - the shortcuts are off meanwhile, and
         * the title is where that shows. */
        if (far2l_keys_note.live) {
            wchar_t *t = snewn(wcslen(new_window_name) +
                               wcslen(KT_FAR2L_TITLE_KEYS) + 1, wchar_t);
            wcscpy(t, new_window_name);
            wcscat(t, KT_FAR2L_TITLE_KEYS);
            sfree(new_window_name);
            new_window_name = t;
        }
#endif
        /* The window's name in front of everything (kitty_window_name_set),
         * and the launcher's properties brought up to date. */
        new_window_name = kitty_winname_decorate_wide(new_window_name);
        kitty_winprops_publish(wgs);
    }
#else
    wchar_t *new_window_name = dup_mb_to_wc(codepage, title);
#endif
    if (!wcscmp(new_window_name, wgs->window_name)) {
        sfree(new_window_name);
        return;
    }
    sfree(wgs->window_name);
    wgs->window_name = new_window_name;
    kitty_logbox_retitle(wgs->window_name);   /* KiTTY: the Event Log's title */
    if (conf_get_bool(wgs->conf, CONF_win_name_always) ||
        !IsIconic(wgs->term_hwnd))
        sw_SetWindowText(wgs->term_hwnd, wgs->window_name);
}

static void wintw_set_icon_title(TermWin *tw, const char *title, int codepage)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    wchar_t *new_icon_name = dup_mb_to_wc(codepage, title);
    if (!wcscmp(new_icon_name, wgs->icon_name)) {
        sfree(new_icon_name);
        return;
    }
    sfree(wgs->icon_name);
    wgs->icon_name = new_icon_name;
    if (!conf_get_bool(wgs->conf, CONF_win_name_always) &&
        IsIconic(wgs->term_hwnd))
        sw_SetWindowText(wgs->term_hwnd, wgs->icon_name);
#ifdef MOD_PERSO
    kitty_winprops_publish(wgs);       /* KiTTY.icontitle, the launcher's */
#endif
}

static void wintw_set_scrollbar(TermWin *tw, int total, int start, int page)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    SCROLLINFO si;

#ifdef MOD_PERSO
    /* KiTTY: the scrollback changed, so the mark strip is drawn again with
     * the next frame (wintw_free_draw_ctx). renderer=d2dcomp: that strip is
     * the scroll bar, drawn from these. Windows' bar is never touched (a
     * SetScrollInfo would make one appear). */
    wgs->strip_dirty = true;
    wgs->sb_total = total;
    wgs->sb_start = start;
    wgs->sb_page = page;
    if (wgs->comp_window)
        return;
#endif
    if (!conf_get_bool(wgs->conf, is_full_screen(wgs) ?
                       CONF_scrollbar_in_fullscreen : CONF_scrollbar))
        return;

    si.cbSize = sizeof(si);
    si.fMask = SIF_ALL | SIF_DISABLENOSCROLL;
    si.nMin = 0;
    si.nMax = total - 1;
    si.nPage = page;
    si.nPos = start;
    if (wgs->term_hwnd)
        SetScrollInfo(wgs->term_hwnd, SB_VERT, &si, true);
}

static bool wintw_setup_draw_ctx(TermWin *tw)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    bool ok;
    {
        KP_T0;
        ok = wgs->term_hwnd && kp_begin(wgs->painter, NULL);
        KP_T1(KP_PAINT);
    }
#ifdef MOD_PERSO
    /* Keep URL link regions current at paint time: content changes always
     * repaint, so one scan per repaint burst keeps hover/click hit-tests and
     * the hyperlink underline current.  This is the only rescan driver (the
     * mouse-move path only hit-tests), so it must run even with underlining
     * off. The rows whose underline changed are repainted after the frame
     * (wintw_free_draw_ctx). */
    if (ok && GetHyperlinkFlag()) {
        KP_T0;
        kitty_url_rescan(wgs->term, wgs->conf);
        /* the link under an open preview may have scrolled away */
        kitty_url_preview_refresh(wgs->term, wgs->conf, wgs->term_hwnd);
        KP_T1(KP_URL);
    }
#endif
    return ok;
}

#ifdef MOD_PERSO
/* KiTTY scroll by moving pixels (terminal.c kitty_term_scroll_hook): display
 * rows top..bot moved by `lines` (positive = up) since the last frame; move
 * their pixels in the frame being drawn. Not with a background image: it is
 * tied to screen positions and must not move with the text. */
static bool kitty_win_scroll_rows(TermWin *tw, int top, int bot, int lines)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    RECT band;
#ifdef MOD_BACKGROUNDIMAGE
    {
        extern HDC backgrounddc;       /* kitty_image.c, NULL until loaded */
        if (backgrounddc)
            return false;
    }
#endif
    if (!wgs->painter || wgs->font_height <= 0 || !wgs->term)
        return false;
#ifdef MOD_FAR2L
    /* Nor with far2l images shown: they stay where they are while the text
     * moves, and GDI draws them into the very pixels that would move. The
     * rows are compared and drawn instead, the images over them. */
    if (kitty_far2l_images_any(wgs->term))
        return false;
#endif
    /* Nor with kitty graphics placements on the screen shown: they move
     * with the text, but the band's rows are drawn again instead and the
     * images over them (the safe form). Every cell of the band, not only
     * those whose text changed: an image over blank rows would otherwise
     * leave its old pixels where the text stayed blank. */
    if (kitty_gfx_any(wgs->term)) {
        term_paint(wgs->term, 0, top, wgs->term->cols - 1, bot, false);
        return false;
    }
    band.left = col_to_px(wgs, 0, wgs->font_width);
    band.right = col_to_px(wgs, wgs->term->cols, wgs->font_width);
    band.top = row_to_px(wgs, top);
    band.bottom = row_to_px(wgs, bot + 1);
    if (!kp_scroll_rows(wgs->painter, &band, -lines * wgs->font_height))
        return false;
    /* link underlines moved with the pixels (kitty_url_frame_done) */
    kitty_url_note_shift(top, bot, lines);
    return true;
}
#endif

static void wintw_free_draw_ctx(TermWin *tw)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    KP_T0;
#ifdef MOD_PERSO
    if (wgs->strip_dirty) {            /* KiTTY: the mark strip */
        wgs->strip_dirty = false;
        kitty_strip_paint(wgs, NULL);
    }
#endif
#ifdef MOD_PERSO
    kitty_overlay_frame(wgs);   /* KiTTY: images over the frame's text */
    kitty_clayer_frame_end(wgs);   /* KiTTY: the cursor layer */
#endif
    kp_end(wgs->painter);   /* Direct2D presents the frame here */
    KP_T1(KP_PAINT);
#ifdef MOD_PERSO
    /* the rows whose link underline changed are repainted, unless the link
     * only moved with the pixels */
    if (GetHyperlinkFlag()) {
        KP_T0;
        if ((kitty_url_frame_done() || kitty_url_hover_dirty()) &&
            conf_get_int(wgs->conf, CONF_url_underline))
            kitty_url_invalidate_dirty_rows(wgs);
        KP_T1(KP_URL);
    }
#endif
}

/* A DC on the terminal window for measuring and palette work, outside a
 * paint (painting itself goes through the painter, paint.h). */
static HDC make_hdc(WinGuiSeat *wgs)
{
    HDC hdc;

    if (!wgs->term_hwnd)
        return NULL;

    hdc = GetDC(wgs->term_hwnd);
    if (!hdc)
        return NULL;

    SelectPalette(hdc, wgs->pal, false);
    return hdc;
}

static void free_hdc(WinGuiSeat *wgs, HDC hdc)
{
    assert(wgs->term_hwnd);
    SelectPalette(hdc, GetStockObject(DEFAULT_PALETTE), false);
    ReleaseDC(wgs->term_hwnd, hdc);
}

/*
 * Set up the colour palette.
 */
static void init_palette(WinGuiSeat *wgs)
{
    wgs->pal = NULL;
    if (!wgs->logpal) {
        wgs->logpal = snew_plus(
            LOGPALETTE, (OSC4_NCOLOURS - 1) * sizeof(PALETTEENTRY));
        wgs->logpal->palVersion = 0x300;
        wgs->logpal->palNumEntries = OSC4_NCOLOURS;
        for (unsigned i = 0; i < OSC4_NCOLOURS; i++)
            wgs->logpal->palPalEntry[i].peFlags = PC_NOCOLLAPSE;
    }
}

static void wintw_palette_set(TermWin *tw, unsigned start,
                              unsigned ncolours, const rgb *colours_in)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    assert(start <= OSC4_NCOLOURS);
    assert(ncolours <= OSC4_NCOLOURS - start);

    for (unsigned i = 0; i < ncolours; i++) {
        const rgb *in = &colours_in[i];
        PALETTEENTRY *out = &wgs->logpal->palPalEntry[i + start];
        out->peRed = in->r;
        out->peGreen = in->g;
        out->peBlue = in->b;
        wgs->colours[i + start] =
            RGB(in->r, in->g, in->b) ^ wgs->colorref_modifier;
#ifdef MOD_PERSO
        /* KiTTY: the default background as the terminal set it; the OSC
         * 3008 tint goes on top of this (kitty_ctx_tint_apply) */
        if (i + start == OSC4_COLOUR_bg || i + start == OSC4_COLOUR_bg_bold)
            wgs->kitty_bg_untinted[i + start - OSC4_COLOUR_bg] =
                RGB(in->r, in->g, in->b);
#endif
    }
#ifdef MOD_PERSO
    kitty_ctx_tint_apply(wgs);
#endif

    bool got_new_palette = false;

    if (!wgs->tried_pal && conf_get_bool(wgs->conf, CONF_try_palette)) {
        HDC hdc = GetDC(wgs->term_hwnd);
        if (GetDeviceCaps(hdc, RASTERCAPS) & RC_PALETTE) {
            wgs->pal = CreatePalette(wgs->logpal);
            if (wgs->pal) {
                SelectPalette(hdc, wgs->pal, false);
                RealizePalette(hdc);
                SelectPalette(hdc, GetStockObject(DEFAULT_PALETTE), false);

                /* Convert all RGB() values in colours[] into PALETTERGB(),
                 * and ensure we stick to that later */
                wgs->colorref_modifier = PALETTERGB(0, 0, 0) ^ RGB(0, 0, 0);
                for (unsigned i = 0; i < OSC4_NCOLOURS; i++)
                    wgs->colours[i] ^= wgs->colorref_modifier;

                /* Inhibit the SetPaletteEntries call below */
                got_new_palette = true;
            }
        }
        ReleaseDC(wgs->term_hwnd, hdc);
        wgs->tried_pal = true;
    }

    if (wgs->pal && !got_new_palette) {
        /* We already had a palette, so replace the changed colours in the
         * existing one. */
        SetPaletteEntries(wgs->pal, start, ncolours,
                          wgs->logpal->palPalEntry + start);

        HDC hdc = make_hdc(wgs);
        UnrealizeObject(wgs->pal);
        RealizePalette(hdc);
        free_hdc(wgs, hdc);
    }

    if (start <= OSC4_COLOUR_bg && OSC4_COLOUR_bg < start + ncolours) {
        /* If Default Background changes, we need to ensure any space between
         * the text area and the window border is redrawn. */
        InvalidateRect(wgs->term_hwnd, NULL, true);
    }
}

void write_aclip(HWND hwnd, int clipboard, char *data, int len)
{
    HGLOBAL clipdata;
    void *lock;

    if (clipboard != CLIP_SYSTEM)
        return;

    clipdata = GlobalAlloc(GMEM_DDESHARE | GMEM_MOVEABLE, len + 1);
    if (!clipdata)
        return;
    lock = GlobalLock(clipdata);
    if (!lock)
        return;
    memcpy(lock, data, len);
    ((unsigned char *) lock)[len] = 0;
    GlobalUnlock(clipdata);

    if (OpenClipboard(hwnd)) {
        EmptyClipboard();
        SetClipboardData(CF_TEXT, clipdata);
        CloseClipboard();
    } else
        GlobalFree(clipdata);
}

typedef struct _rgbindex {
    int index;
    COLORREF ref;
} rgbindex;

int cmpCOLORREF(void *va, void *vb)
{
    COLORREF a = ((rgbindex *)va)->ref;
    COLORREF b = ((rgbindex *)vb)->ref;
    return (a < b) ? -1 : (a > b) ? +1 : 0;
}

/*
 * Note: unlike write_aclip() this will not append a nul.
 */
static void wintw_clip_write(
    TermWin *tw, int clipboard, wchar_t *data, int *attr,
    truecolour *truecolour, int len, bool must_deselect)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    HGLOBAL clipdata, clipdata2, clipdata3;
    int len2;
    void *lock, *lock2, *lock3;

    if (clipboard != CLIP_SYSTEM)
        return;

    len2 = WideCharToMultiByte(CP_ACP, 0, data, len, 0, 0, NULL, NULL);

    clipdata = GlobalAlloc(GMEM_DDESHARE | GMEM_MOVEABLE,
                           len * sizeof(wchar_t));
    clipdata2 = GlobalAlloc(GMEM_DDESHARE | GMEM_MOVEABLE, len2);

    if (!clipdata || !clipdata2) {
        if (clipdata)
            GlobalFree(clipdata);
        if (clipdata2)
            GlobalFree(clipdata2);
        return;
    }
    if (!(lock = GlobalLock(clipdata))) {
        GlobalFree(clipdata);
        GlobalFree(clipdata2);
        return;
    }
    if (!(lock2 = GlobalLock(clipdata2))) {
        GlobalUnlock(clipdata);
        GlobalFree(clipdata);
        GlobalFree(clipdata2);
        return;
    }

    memcpy(lock, data, len * sizeof(wchar_t));
    WideCharToMultiByte(CP_ACP, 0, data, len, lock2, len2, NULL, NULL);

    if (conf_get_bool(wgs->conf, CONF_rtf_paste)) {
        wchar_t unitab[256];
        strbuf *rtf = strbuf_new();
        unsigned char *tdata = (unsigned char *)lock2;
        wchar_t *udata = (wchar_t *)lock;
        int uindex = 0, tindex = 0;
        int multilen, blen, alen, i;
        char before[16], after[4];
        int fgcolour,  lastfgcolour  = -1;
        int bgcolour,  lastbgcolour  = -1;
        COLORREF fg,   lastfg = -1;
        COLORREF bg,   lastbg = -1;
        int attrBold,  lastAttrBold  = 0;
        int attrUnder, lastAttrUnder = 0;
        int palette[OSC4_NCOLOURS];
        int numcolours;
        tree234 *rgbtree = NULL;
        FontSpec *font = conf_get_fontspec(wgs->conf, CONF_font);

        get_unitab(CP_ACP, unitab, 0);

        put_fmt(
            rtf, "{\\rtf1\\ansi\\deff0{\\fonttbl\\f0\\fmodern %s;}\\f0\\fs%d",
            font->name, font->height*2);

        /*
         * Add colour palette
         * {\colortbl ;\red255\green0\blue0;\red0\green0\blue128;}
         */

        /*
         * First - Determine all colours in use
         *    o  Foregound and background colours share the same palette
         */
        if (attr) {
            memset(palette, 0, sizeof(palette));
            for (i = 0; i < (len-1); i++) {
                fgcolour = ((attr[i] & ATTR_FGMASK) >> ATTR_FGSHIFT);
                bgcolour = ((attr[i] & ATTR_BGMASK) >> ATTR_BGSHIFT);

                if (attr[i] & ATTR_REVERSE) {
                    int tmpcolour = fgcolour;   /* Swap foreground and background */
                    fgcolour = bgcolour;
                    bgcolour = tmpcolour;
                }

                if (wgs->bold_colours && (attr[i] & ATTR_BOLD)) {
                    if (fgcolour  <   8)        /* ANSI colours */
                        fgcolour +=   8;
                    else if (fgcolour >= 256)   /* Default colours */
                        fgcolour ++;
                }

                if ((attr[i] & ATTR_BLINK)) {
                    if (bgcolour  <   8)        /* ANSI colours */
                        bgcolour +=   8;
                    else if (bgcolour >= 256)   /* Default colours */
                        bgcolour ++;
                }

                palette[fgcolour]++;
                palette[bgcolour]++;
            }

            if (truecolour) {
                rgbtree = newtree234(cmpCOLORREF);
                for (i = 0; i < (len-1); i++) {
                    if (truecolour[i].fg.enabled) {
                        rgbindex *rgbp = snew(rgbindex);
                        rgbp->ref = RGB(truecolour[i].fg.r,
                                        truecolour[i].fg.g,
                                        truecolour[i].fg.b);
                        if (add234(rgbtree, rgbp) != rgbp)
                            sfree(rgbp);
                    }
                    if (truecolour[i].bg.enabled) {
                        rgbindex *rgbp = snew(rgbindex);
                        rgbp->ref = RGB(truecolour[i].bg.r,
                                        truecolour[i].bg.g,
                                        truecolour[i].bg.b);
                        if (add234(rgbtree, rgbp) != rgbp)
                            sfree(rgbp);
                    }
                }
            }

            /*
             * Next - Create a reduced palette
             */
            numcolours = 0;
            for (i = 0; i < OSC4_NCOLOURS; i++) {
                if (palette[i] != 0)
                    palette[i]  = ++numcolours;
            }

            if (rgbtree) {
                rgbindex *rgbp;
                for (i = 0; (rgbp = index234(rgbtree, i)) != NULL; i++)
                    rgbp->index = ++numcolours;
            }

            /*
             * Finally - Write the colour table
             */
            put_datapl(rtf, PTRLEN_LITERAL("{\\colortbl ;"));

            for (i = 0; i < OSC4_NCOLOURS; i++) {
                if (palette[i] != 0) {
                    const PALETTEENTRY *pe = &wgs->logpal->palPalEntry[i];
                    put_fmt(rtf, "\\red%d\\green%d\\blue%d;",
                            pe->peRed, pe->peGreen, pe->peBlue);
                }
            }
            if (rgbtree) {
                rgbindex *rgbp;
                for (i = 0; (rgbp = index234(rgbtree, i)) != NULL; i++)
                    put_fmt(rtf, "\\red%d\\green%d\\blue%d;",
                            GetRValue(rgbp->ref), GetGValue(rgbp->ref),
                            GetBValue(rgbp->ref));
            }
            put_datapl(rtf, PTRLEN_LITERAL("}"));
        }

        /*
         * We want to construct a piece of RTF that specifies the
         * same Unicode text. To do this we will read back in
         * parallel from the Unicode data in `udata' and the
         * non-Unicode data in `tdata'. For each character in
         * `tdata' which becomes the right thing in `udata' when
         * looked up in `unitab', we just copy straight over from
         * tdata. For each one that doesn't, we must WCToMB it
         * individually and produce a \u escape sequence.
         *
         * It would probably be more robust to just bite the bullet
         * and WCToMB each individual Unicode character one by one,
         * then MBToWC each one back to see if it was an accurate
         * translation; but that strikes me as a horrifying number
         * of Windows API calls so I want to see if this faster way
         * will work. If it screws up badly we can always revert to
         * the simple and slow way.
         */
        while (tindex < len2 && uindex < len &&
               tdata[tindex] && udata[uindex]) {
            if (tindex + 1 < len2 &&
                tdata[tindex] == '\r' &&
                tdata[tindex+1] == '\n') {
                tindex++;
                uindex++;
            }

            /*
             * Set text attributes
             */
            if (attr) {
                /*
                 * Determine foreground and background colours
                 */
                if (truecolour && truecolour[tindex].fg.enabled) {
                    fgcolour = -1;
                    fg = RGB(truecolour[tindex].fg.r,
                             truecolour[tindex].fg.g,
                             truecolour[tindex].fg.b);
                } else {
                    fgcolour = ((attr[tindex] & ATTR_FGMASK) >> ATTR_FGSHIFT);
                    fg = -1;
                }

                if (truecolour && truecolour[tindex].bg.enabled) {
                    bgcolour = -1;
                    bg = RGB(truecolour[tindex].bg.r,
                             truecolour[tindex].bg.g,
                             truecolour[tindex].bg.b);
                } else {
                    bgcolour = ((attr[tindex] & ATTR_BGMASK) >> ATTR_BGSHIFT);
                    bg = -1;
                }

                if (attr[tindex] & ATTR_REVERSE) {
                    int tmpcolour = fgcolour;       /* Swap foreground and background */
                    fgcolour = bgcolour;
                    bgcolour = tmpcolour;

                    COLORREF tmpref = fg;
                    fg = bg;
                    bg = tmpref;
                }

                if (wgs->bold_colours && (attr[tindex] & ATTR_BOLD) &&
                    (fgcolour >= 0)) {
                    if (fgcolour  <   8)            /* ANSI colours */
                        fgcolour +=   8;
                    else if (fgcolour >= 256)       /* Default colours */
                        fgcolour ++;
                }

                if ((attr[tindex] & ATTR_BLINK) && (bgcolour >= 0)) {
                    if (bgcolour  <   8)            /* ANSI colours */
                        bgcolour +=   8;
                    else if (bgcolour >= 256)       /* Default colours */
                        bgcolour ++;
                }

                /*
                 * Collect other attributes
                 */
                if (wgs->bold_font_mode != BOLD_NONE)
                    attrBold  = attr[tindex] & ATTR_BOLD;
                else
                    attrBold  = 0;

                attrUnder = attr[tindex] & ATTR_UNDER;

                /*
                 * Reverse video
                 *   o  If video isn't reversed, ignore colour attributes for default foregound
                 *      or background.
                 *   o  Special case where bolded text is displayed using the default foregound
                 *      and background colours - force to bolded RTF.
                 */
                if (!(attr[tindex] & ATTR_REVERSE)) {
                    if (bgcolour >= 256)            /* Default color */
                        bgcolour  = -1;             /* No coloring */

                    if (fgcolour >= 256) {          /* Default colour */
                        if (wgs->bold_colours && (fgcolour & 1) &&
                            bgcolour == -1)
                            attrBold = ATTR_BOLD;   /* Emphasize text with bold attribute */

                        fgcolour  = -1;             /* No coloring */
                    }
                }

                /*
                 * Write RTF text attributes
                 */
                if ((lastfgcolour != fgcolour) || (lastfg != fg)) {
                    lastfgcolour  = fgcolour;
                    lastfg        = fg;
                    if (fg == -1) {
                        put_fmt(rtf, "\\cf%d ",
                                (fgcolour >= 0) ? palette[fgcolour] : 0);
                    } else {
                        rgbindex rgb, *rgbp;
                        rgb.ref = fg;
                        if ((rgbp = find234(rgbtree, &rgb, NULL)) != NULL)
                            put_fmt(rtf, "\\cf%d ", rgbp->index);
                    }
                }

                if ((lastbgcolour != bgcolour) || (lastbg != bg)) {
                    lastbgcolour  = bgcolour;
                    lastbg        = bg;
                    if (bg == -1)
                        put_fmt(rtf, "\\highlight%d ",
                                (bgcolour >= 0) ? palette[bgcolour] : 0);
                    else {
                        rgbindex rgb, *rgbp;
                        rgb.ref = bg;
                        if ((rgbp = find234(rgbtree, &rgb, NULL)) != NULL)
                            put_fmt(rtf, "\\highlight%d ", rgbp->index);
                    }
                }

                if (lastAttrBold != attrBold) {
                    lastAttrBold  = attrBold;
                    put_datapl(rtf, attrBold ?
                               PTRLEN_LITERAL("\\b ") :
                               PTRLEN_LITERAL("\\b0 "));
                }

                if (lastAttrUnder != attrUnder) {
                    lastAttrUnder  = attrUnder;
                    put_datapl(rtf, attrUnder ?
                               PTRLEN_LITERAL("\\ul ") :
                               PTRLEN_LITERAL("\\ulnone "));
                }
            }

            if (unitab[tdata[tindex]] == udata[uindex]) {
                multilen = 1;
                before[0] = '\0';
                after[0] = '\0';
                blen = alen = 0;
            } else {
                multilen = WideCharToMultiByte(CP_ACP, 0, unitab+uindex, 1,
                                               NULL, 0, NULL, NULL);
                if (multilen != 1) {
                    blen = sprintf(before, "{\\uc%d\\u%d", (int)multilen,
                                   (int)udata[uindex]);
                    alen = 1; strcpy(after, "}");
                } else {
                    blen = sprintf(before, "\\u%d", (int)udata[uindex]);
                    alen = 0; after[0] = '\0';
                }
            }
            assert(tindex + multilen <= len2);

            put_data(rtf, before, blen);
            for (i = 0; i < multilen; i++) {
                if (tdata[tindex+i] == '\\' ||
                    tdata[tindex+i] == '{' ||
                    tdata[tindex+i] == '}') {
                    put_byte(rtf, '\\');
                    put_byte(rtf, tdata[tindex+i]);
                } else if (tdata[tindex+i] == 0x0D || tdata[tindex+i] == 0x0A) {
                    put_datapl(rtf, PTRLEN_LITERAL("\\par\r\n"));
                } else if (tdata[tindex+i] > 0x7E || tdata[tindex+i] < 0x20) {
                    put_fmt(rtf, "\\'%02x", tdata[tindex+i]);
                } else {
                    put_byte(rtf, tdata[tindex+i]);
                }
            }
            put_data(rtf, after, alen);

            tindex += multilen;
            uindex++;
        }

        put_datapl(rtf, PTRLEN_LITERAL("}\0\0")); /* Terminate RTF stream */

        clipdata3 = GlobalAlloc(GMEM_DDESHARE | GMEM_MOVEABLE, rtf->len);
        if (clipdata3 && (lock3 = GlobalLock(clipdata3)) != NULL) {
            memcpy(lock3, rtf->u, rtf->len);
            GlobalUnlock(clipdata3);
        }
        strbuf_free(rtf);

        if (rgbtree) {
            rgbindex *rgbp;
            while ((rgbp = delpos234(rgbtree, 0)) != NULL)
                sfree(rgbp);
            freetree234(rgbtree);
        }
    } else
        clipdata3 = NULL;

    GlobalUnlock(clipdata);
    GlobalUnlock(clipdata2);

    if (!must_deselect)
        SendMessage(wgs->term_hwnd, WM_IGNORE_CLIP, true, 0);

    if (OpenClipboard(wgs->term_hwnd)) {
        EmptyClipboard();
        SetClipboardData(CF_UNICODETEXT, clipdata);
        SetClipboardData(CF_TEXT, clipdata2);
        if (clipdata3)
            SetClipboardData(RegisterClipboardFormat(CF_RTF), clipdata3);
        CloseClipboard();
    } else {
        GlobalFree(clipdata);
        GlobalFree(clipdata2);
    }

    if (!must_deselect)
        SendMessage(wgs->term_hwnd, WM_IGNORE_CLIP, false, 0);
}

static DWORD WINAPI clipboard_read_threadfunc(void *param)
{
    HWND hwnd = (HWND)param;
    HGLOBAL clipdata;

    if (OpenClipboard(NULL)) {
        if ((clipdata = GetClipboardData(CF_UNICODETEXT))) {
            SendMessage(hwnd, WM_GOT_CLIPDATA,
                        (WPARAM)true, (LPARAM)clipdata);
        } else if ((clipdata = GetClipboardData(CF_TEXT))) {
            SendMessage(hwnd, WM_GOT_CLIPDATA,
                        (WPARAM)false, (LPARAM)clipdata);
        }
        CloseClipboard();
    }

    return 0;
}

static void process_clipdata(WinGuiSeat *wgs, HGLOBAL clipdata, bool unicode)
{
    wchar_t *clipboard_contents = NULL;
    size_t clipboard_length = 0;

    if (unicode) {
        wchar_t *p = GlobalLock(clipdata);
        wchar_t *p2;

        if (p) {
            /* Unwilling to rely on Windows having wcslen() */
            for (p2 = p; *p2; p2++);
            clipboard_length = p2 - p;
            clipboard_contents = snewn(clipboard_length + 1, wchar_t);
            memcpy(clipboard_contents, p, clipboard_length * sizeof(wchar_t));
            clipboard_contents[clipboard_length] = L'\0';
        }
    } else {
        char *s = GlobalLock(clipdata);
        int i;

        if (s) {
            i = MultiByteToWideChar(CP_ACP, 0, s, strlen(s) + 1, 0, 0);
            clipboard_contents = snewn(i, wchar_t);
            MultiByteToWideChar(CP_ACP, 0, s, strlen(s) + 1,
                                clipboard_contents, i);
            clipboard_length = i - 1;
            clipboard_contents[clipboard_length] = L'\0';
        }
    }

    if (clipboard_contents) {
#ifdef MOD_PERSO
        /* [KiTTY] pastesize: ask before pasting more than N characters
         * (0 = unlimited), so a mis-aimed paste of a huge clipboard
         * cannot flood the shell unconfirmed. */
        int limit = GetPasteSize();
        if (limit > 0 && clipboard_length > (size_t)limit) {
            char msg[160];
            kitty_paste_ask_t *pa;
            if (kitty_paste_box && IsWindow(kitty_paste_box)) {
                /* one question at a time: this paste is dropped */
                SetForegroundWindow(kitty_paste_box);
                sfree(clipboard_contents);
                return;
            }
            sprintf(msg, KT_TWIN_PASTE_LIMIT_Q,
                    (unsigned long)clipboard_length, limit);
            /* modeless (kitty_paste_answer), holding the text: the
             * clipboard thread waits on this message, and a modal box
             * stopped the session as well. Yes is the default: the user
             * already pressed the paste key, so Enter alone pastes. */
            pa = snew(kitty_paste_ask_t);
            pa->hwnd = wgs->term_hwnd;
            pa->text = clipboard_contents;
            pa->len = clipboard_length;
            kitty_paste_box = kitty_confirm_modeless_yes(wgs->term_hwnd,
                KT_CAP_PASTE, msg, 0, kitty_paste_answer, pa);
            if (kitty_paste_box)
                return;                  /* the text is the question's now */
            sfree(pa);
            /* no modeless box here: the box as before */
            if (!kitty_confirm_box_yes(wgs->term_hwnd, KT_CAP_PASTE, msg,
                                       NULL)) {
                sfree(clipboard_contents);
                return;
            }
        }
#endif
        term_do_paste(wgs->term, clipboard_contents, clipboard_length);
    }

    sfree(clipboard_contents);
}

static void wintw_clip_request_paste(TermWin *tw, int clipboard)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    assert(clipboard == CLIP_SYSTEM);

    /*
     * I always thought pasting was synchronous in Windows; the
     * clipboard access functions certainly _look_ synchronous,
     * unlike the X ones. But in fact it seems that in some
     * situations the contents of the clipboard might not be
     * immediately available, and the clipboard-reading functions
     * may block. This leads to trouble if the application
     * delivering the clipboard data has to get hold of it by -
     * for example - talking over a network connection which is
     * forwarded through this very PuTTY.
     *
     * Hence, we spawn a subthread to read the clipboard, and do
     * our paste when it's finished. The thread will send a
     * message back to our main window when it terminates, and
     * that tells us it's OK to paste.
     */
    DWORD in_threadid; /* required for Win9x */
    HANDLE hThread = CreateThread(NULL, 0, clipboard_read_threadfunc,
                                  wgs->term_hwnd, 0, &in_threadid);
    if (hThread)
        CloseHandle(hThread);          /* we don't need the thread handle */
}

/*
 * Print a modal (Really Bad) message box and perform a fatal exit.
 */
void modalfatalbox(const char *fmt, ...)
{
    va_list ap;
    char *message, *title;

    va_start(ap, fmt);
    message = dupvprintf(fmt, ap);
    va_end(ap);
    show_mouseptr(NULL, true);
    title = dupprintf("%s Fatal Error", kitty_product_name());
    /* Deliberately still a raw MessageBox: it must be MB_SYSTEMMODAL and must
     * work when the process is too broken to load a dialog template. */
    MessageBox(find_window_for_msgbox(), message, title,
               MB_SYSTEMMODAL | MB_ICONERROR | MB_OK);
    sfree(message);
    sfree(title);
    cleanup_exit(1);
}

/*
 * Print a message box and don't close the connection.
 */
void nonfatal(const char *fmt, ...)
{
    va_list ap;
    char *message, *title;

    va_start(ap, fmt);
    message = dupvprintf(fmt, ap);
    va_end(ap);
    show_mouseptr(NULL, true);
    title = dupprintf("%s Error", kitty_product_name());
    kitty_info_box(find_window_for_msgbox(), title, message, NULL);
    sfree(message);
    sfree(title);
}

static bool flash_window_ex(WinGuiSeat *wgs, DWORD dwFlags,
                            UINT uCount, DWORD dwTimeout)
{
    if (p_FlashWindowEx) {
        FLASHWINFO fi;
        fi.cbSize = sizeof(fi);
        fi.hwnd = wgs->term_hwnd;
        fi.dwFlags = dwFlags;
        fi.uCount = uCount;
        fi.dwTimeout = dwTimeout;
        return (*p_FlashWindowEx)(&fi);
    }
    else
        return false; /* shrug */
}

/*
 * Timer for platforms where we must maintain window flashing manually
 * (e.g., Win95).
 */
static void flash_window_timer(void *vctx, unsigned long now)
{
    WinGuiSeat *wgs = (WinGuiSeat *)vctx;
    if (wgs->flashing && now == wgs->next_flash) {
        flash_window(wgs, 1);
    }
}

/*
 * Manage window caption / taskbar flashing, if enabled.
 * 0 = stop, 1 = maintain, 2 = start
 */
static void flash_window(WinGuiSeat *wgs, int mode)
{
    int beep_ind = conf_get_int(wgs->conf, CONF_beep_ind);
    if ((mode == 0) || (beep_ind == B_IND_DISABLED)) {
        /* stop */
        if (wgs->flashing) {
            wgs->flashing = false;
            if (p_FlashWindowEx)
                flash_window_ex(wgs, FLASHW_STOP, 0, 0);
            else
                FlashWindow(wgs->term_hwnd, false);
        }

    } else if (mode == 2) {
        /* start */
        if (!wgs->flashing) {
            wgs->flashing = true;
            if (p_FlashWindowEx) {
                /* For so-called "steady" mode, we use uCount=2, which
                 * seems to be the traditional number of flashes used
                 * by user notifications (e.g., by Explorer).
                 * uCount=0 appears to enable continuous flashing, per
                 * "flashing" mode, although I haven't seen this
                 * documented. */
                flash_window_ex(wgs, FLASHW_ALL | FLASHW_TIMER,
                                (beep_ind == B_IND_FLASH ? 0 : 2),
                                0 /* system cursor blink rate */);
                /* No need to schedule timer */
            } else {
                FlashWindow(wgs->term_hwnd, true);
                wgs->next_flash = schedule_timer(450, flash_window_timer, wgs);
            }
        }

    } else if ((mode == 1) && (beep_ind == B_IND_FLASH)) {
        /* maintain */
        if (wgs->flashing && !p_FlashWindowEx) {
            FlashWindow(wgs->term_hwnd, true);    /* toggle */
            wgs->next_flash = schedule_timer(450, flash_window_timer, wgs);
        }
    }
}

/*
 * Beep.
 */
static void wintw_bell(TermWin *tw, int mode)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    if (mode == BELL_DEFAULT) {
        /*
         * For MessageBeep style bells, we want to be careful of
         * timing, because they don't have the nice property of
         * PlaySound bells that each one cancels the previous
         * active one. So we limit the rate to one per 50ms or so.
         */
        long beepdiff;

        beepdiff = GetTickCount() - wgs->last_beep_time;
        if (beepdiff >= 0 && beepdiff < 50)
            return;
        MessageBeep(MB_OK);
        /*
         * The above MessageBeep call takes time, so we record the
         * time _after_ it finishes rather than before it starts.
         */
        wgs->last_beep_time = GetTickCount();
    } else if (mode == BELL_WAVEFILE) {
        Filename *bell_wavefile = conf_get_filename(
            wgs->conf, CONF_bell_wavefile);
        /* KiTTY: %VAR% in the path is expanded here, where the file is
         * played; the stored setting keeps the variable (cyd01/KiTTY#472). */
        wchar_t *bell_wpath = filename_expand_wstr(bell_wavefile);
        char *bell_cpath = filename_expand_str(bell_wavefile);
        DWORD snd = SND_ASYNC | SND_FILENAME;
        bool success;
#ifdef MOD_PERSO
        /* KiTTY: SND_ASYNC queues the sound and returns success before the
         * file is even opened - a file that is not there played the system's
         * default sound and "Unable to play sound file ... Using default
         * sound instead" below never came. That case is checked here. */
        if (GetFileAttributesW(bell_wpath) == INVALID_FILE_ATTRIBUTES)
            success = false;
        else
#endif
        success = (
            p_PlaySoundW ? p_PlaySoundW(bell_wpath, NULL, snd) :
            p_PlaySoundA ? p_PlaySoundA(bell_cpath, NULL, snd) : false);
        sfree(bell_wpath);
        sfree(bell_cpath);
        if (!success) {
#ifdef MOD_PERSO
            /* KiTTY: the bell rings in the middle of the output, so the
             * report is a line in the terminal's Event Log (a notable one:
             * the Event Log badge shows it). A modal box stopped the
             * session until it was answered. */
            logeventf(wgs->logctx, KT_BELL_LOG_WAV_FAILED_FMT,
                      bell_wavefile->utf8path);
#else
            char *buf, *otherbuf;
            show_mouseptr(wgs, true);
            buf = dupprintf(
                "Unable to play sound file\n%s\nUsing default sound instead",
                bell_wavefile->utf8path);
            otherbuf = dupprintf("%s Sound Error", kitty_product_name());
            message_box(wgs->term_hwnd, buf, otherbuf,
                        MB_OK | MB_ICONEXCLAMATION, true, 0);
            sfree(buf);
            sfree(otherbuf);
#endif
            conf_set_int(wgs->conf, CONF_beep, BELL_DEFAULT);
        }
    } else if (mode == BELL_PCSPEAKER) {
        long beepdiff;

        beepdiff = GetTickCount() - wgs->last_beep_time;
        if (beepdiff >= 0 && beepdiff < 50)
            return;

        /*
         * We must beep in different ways depending on whether this
         * is a 95-series or NT-series OS.
         */
        if (osPlatformId == VER_PLATFORM_WIN32_NT)
            Beep(800, 100);
        else
            MessageBeep(-1);
        wgs->last_beep_time = GetTickCount();
    }
    /* Otherwise, either visual bell or disabled; do nothing here */
    if (!wgs->term->has_focus) {
        flash_window(wgs, 2);               /* start */
    }
}

/*
 * Minimise or restore the window in response to a server-side
 * request.
 */
static void wintw_set_minimised(TermWin *tw, bool minimised)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    if (IsIconic(wgs->term_hwnd)) {
        if (!minimised)
            ShowWindow(wgs->term_hwnd, SW_RESTORE);
    } else {
        if (minimised)
            ShowWindow(wgs->term_hwnd, SW_MINIMIZE);
    }
}

/*
 * Move the window in response to a server-side request.
 */
static void wintw_move(TermWin *tw, int x, int y)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    int resize_action = conf_get_int(wgs->conf, CONF_resize_action);
    if (resize_action == RESIZE_DISABLED ||
        resize_action == RESIZE_FONT ||
        IsZoomed(wgs->term_hwnd))
        return;

    SetWindowPos(wgs->term_hwnd, NULL, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
}

/*
 * Move the window to the top or bottom of the z-order in response
 * to a server-side request.
 */
static void wintw_set_zorder(TermWin *tw, bool top)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    if (conf_get_bool(wgs->conf, CONF_alwaysontop))
        return;                        /* ignore */
    SetWindowPos(wgs->term_hwnd, top ? HWND_TOP : HWND_BOTTOM, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE);
}

/*
 * Refresh the window in response to a server-side request.
 */
static void wintw_refresh(TermWin *tw)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    InvalidateRect(wgs->term_hwnd, NULL, true);
}

/*
 * Maximise or restore the window in response to a server-side
 * request.
 */
static void wintw_set_maximised(TermWin *tw, bool maximised)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    if (IsZoomed(wgs->term_hwnd)) {
        if (!maximised)
            ShowWindow(wgs->term_hwnd, SW_RESTORE);
    } else {
        if (maximised)
            ShowWindow(wgs->term_hwnd, SW_MAXIMIZE);
    }
}

/*
 * See if we're in full-screen mode.
 */
static bool is_full_screen(WinGuiSeat *wgs)
{
    if (!IsZoomed(wgs->term_hwnd))
        return false;
    if (GetWindowLongPtr(wgs->term_hwnd, GWL_STYLE) & WS_CAPTION)
        return false;
    return true;
}

/* Get a MONITORINFO structure for the nearest available monitor, if the
 * multimon API is available and returns success. Shared subroutine between
 * get_fullscreen_rect() and get_workingarea_rect(). */
static bool get_monitor_info(WinGuiSeat *wgs, MONITORINFO *mi)
{
#if defined(MONITOR_DEFAULTTONEAREST) && !defined(NO_MULTIMON)
    if (p_GetMonitorInfoA && p_MonitorFromWindow) {
        HMONITOR mon;
        mon = p_MonitorFromWindow(wgs->term_hwnd, MONITOR_DEFAULTTONEAREST);
        mi->cbSize = sizeof(*mi);
        p_GetMonitorInfoA(mon, mi);
        return true;
    }
#endif
    return false;
}


/* Get the rect/size of a full-screen window on the nearest available
 * monitor in multimon systems; default to something sensible if only
 * one monitor is present. */
static bool get_fullscreen_rect(WinGuiSeat *wgs, RECT *ss)
{
#if defined(MONITOR_DEFAULTTONEAREST) && !defined(NO_MULTIMON)
    MONITORINFO mi;
    if (get_monitor_info(wgs, &mi)) {
        /* structure copy */
        *ss = mi.rcMonitor;
        return true;
    }
#endif
/* could also use code like this:
        ss->left = ss->top = 0;
        ss->right = GetSystemMetrics(SM_CXSCREEN);
        ss->bottom = GetSystemMetrics(SM_CYSCREEN);
*/
    return GetClientRect(GetDesktopWindow(), ss);
}

#ifdef MOD_FAR2L
#include "../kitty/kitty_far2l.h"
#ifndef SM_CXPADDEDBORDER
#define SM_CXPADDEDBORDER 92           /* Vista and later; 0 before */
#endif
/*
 * KiTTY far2l: the largest terminal this window can have, in cells - what
 * far2l asks with GET_WINDOW_MAXSIZE so that its "toggle window size" knows
 * whether to maximise or restore.
 *
 * Maximised or full screen: the client area as it is. Otherwise the work area
 * of this window's monitor less the frame the window keeps when maximised (a
 * maximised window's sizing border lies outside the work area, so only the
 * caption, menu and scroll bar are subtracted). When a resize changes the font
 * rather than the rows and columns, or is switched off, the current size is
 * the largest there is.
 */
bool kitty_far2l_max_cells(Terminal *term, int *rows, int *cols)
{
    struct WinGuiSeatListNode *node;
    WinGuiSeat *wgs = NULL;
    RECT wr, cr, work;
    int border, w, h, action;

    for (node = wgslisthead.next; node != &wgslisthead; node = node->next) {
        WinGuiSeat *s = container_of(node, WinGuiSeat, wgslistnode);
        if (s->term == term) {
            wgs = s;
            break;
        }
    }
    if (!wgs || !wgs->term_hwnd || wgs->font_width <= 0 || wgs->font_height <= 0)
        return false;

    action = conf_get_int(wgs->conf, CONF_resize_action);
    if (action == RESIZE_FONT || action == RESIZE_DISABLED) {
        *rows = term->rows;
        *cols = term->cols;
        return true;
    }

    border = conf_get_int(wgs->conf, CONF_window_border);
    if (!GetClientRect(wgs->term_hwnd, &cr))
        return false;
    if (IsZoomed(wgs->term_hwnd)) {
        w = cr.right - cr.left;
        h = cr.bottom - cr.top;
    } else {
        LONG_PTR style = GetWindowLongPtr(wgs->term_hwnd, GWL_STYLE);
        int fx = 0, fy = 0;
        if (!GetWindowRect(wgs->term_hwnd, &wr) ||
            !get_workingarea_rect(wgs, &work))
            return false;
        if (style & WS_THICKFRAME) {
            fx = GetSystemMetrics(SM_CXSIZEFRAME) +
                 GetSystemMetrics(SM_CXPADDEDBORDER);
            fy = GetSystemMetrics(SM_CYSIZEFRAME) +
                 GetSystemMetrics(SM_CXPADDEDBORDER);
        }
        w = (work.right - work.left) -
            ((wr.right - wr.left) - (cr.right - cr.left) - 2 * fx);
        h = (work.bottom - work.top) -
            ((wr.bottom - wr.top) - (cr.bottom - cr.top) - 2 * fy);
    }
    w -= 2 * border + strip_width(wgs);
    h -= 2 * border;
    if (w < wgs->font_width || h < wgs->font_height)
        return false;
    *cols = w / wgs->font_width;
    *rows = h / wgs->font_height;
    return true;
}

static WinGuiSeat *far2l_seat_of(Terminal *term)
{
    struct WinGuiSeatListNode *node;
    for (node = wgslisthead.next; node != &wgslisthead; node = node->next) {
        WinGuiSeat *s = container_of(node, WinGuiSeat, wgslistnode);
        if (term && s->term == term)
            return s;
    }
    return NULL;
}

/* A settle timer ran out: tell the state if it held and is news. */
static void far2l_keys_timer(void *ctx, unsigned long now)
{
    WinGuiSeat *wgs = far2l_seat_of((Terminal *)ctx);
    int due;
    if (!wgs)
        return;
    due = far2l_keys_note_due(&far2l_keys_note, now);
    if (due)
        kitty_far2l_keys_notice(wgs->term, due > 0);
}

/* The title follows far2l_keys_note.live. With a title set, the normal
 * decoration path adds or drops the suffix (wintw_set_title). Before any title
 * was set (a raw session that has not drawn yet, a host that never sends one)
 * there is no raw title to decorate, so the suffix goes on or off the text the
 * window shows - without becoming the raw title, which would freeze the
 * window's initial text into every later decoration. */
static void far2l_title_refresh(WinGuiSeat *wgs)
{
    wchar_t now[1024], *t;
    size_t n, sl = wcslen(KT_FAR2L_TITLE_KEYS);
    bool has;
    if (kitty_raw_title || !wgs) {
        kitty_refresh_title();
        return;
    }
    if (!GetWindowTextW(wgs->term_hwnd, now, lenof(now) - (int)sl - 1))
        return;
    n = wcslen(now);
    has = n >= sl && !wcscmp(now + n - sl, KT_FAR2L_TITLE_KEYS);
    if (far2l_keys_note.live && !has)
        wcscat(now, KT_FAR2L_TITLE_KEYS);
    else if (!far2l_keys_note.live && has)
        now[n - sl] = L'\0';
    else
        return;
    t = dupwcs(now);
    sfree(wgs->window_name);
    wgs->window_name = t;
    kitty_logbox_retitle(wgs->window_name);
    sw_SetWindowText(wgs->term_hwnd, wgs->window_name);
}

/* Re-read whether the key events are on: the title at once, the notice
 * after the settle time. */
static void far2l_keys_sync(WinGuiSeat *wgs)
{
    if (!wgs || !wgs->term)
        return;
    if (!far2l_keys_note_set(&far2l_keys_note, far2l_events_on(wgs),
                             GETTICKCOUNT()))
        return;
    far2l_title_refresh(wgs);
    schedule_timer(F2L_KEYS_SETTLE_MS, far2l_keys_timer, wgs->term);
}

/* terminal.c changed far2l_input_gen. It may be inside the parser, or in
 * term_init before the window knows its terminal: the state is re-read from
 * a toplevel callback. */
static bool far2l_keys_sync_queued;

static void far2l_keys_sync_cb(void *ctx)
{
    far2l_keys_sync_queued = false;
    far2l_keys_sync(far2l_seat_of((Terminal *)ctx));
}

void kitty_far2l_events_changed(Terminal *term)
{
    if (far2l_keys_sync_queued)
        return;
    far2l_keys_sync_queued = true;
    queue_toplevel_callback(far2l_keys_sync_cb, term);
}
#endif


/* Similar to get_fullscreen_rect, but retrieves the working area of the
 * monitor (minus the taskbar) instead of its full extent. */
static bool get_workingarea_rect(WinGuiSeat *wgs, RECT *ss)
{
#if defined(MONITOR_DEFAULTTONEAREST) && !defined(NO_MULTIMON)
    MONITORINFO mi;
    if (get_monitor_info(wgs, &mi)) {
        /* structure copy */
        *ss = mi.rcWork;
        return true;
    }
#endif
    /* Fallback is the same as get_monitor_rect, which is good _enough_:
     * if the window overlaps the taskbar, that's not too bad a failure. */
    return GetClientRect(GetDesktopWindow(), ss);
}


/*
 * Go full-screen. This should only be called when we are already
 * maximised.
 */
static void make_full_screen(WinGuiSeat *wgs)
{
    DWORD style;
    RECT ss;

    assert(IsZoomed(wgs->term_hwnd));

    if (is_full_screen(wgs))
        return;

    /* Remove the window furniture. */
    style = GetWindowLongPtr(wgs->term_hwnd, GWL_STYLE);
    style &= ~(WS_CAPTION | WS_BORDER | WS_THICKFRAME);
    if (conf_get_bool(wgs->conf, CONF_scrollbar_in_fullscreen) &&
        !wgs->comp_window)
        style |= WS_VSCROLL;
    else
        style &= ~WS_VSCROLL;
    SetWindowLongPtr(wgs->term_hwnd, GWL_STYLE, style);

    /* Resize ourselves to exactly cover the nearest monitor. */
    get_fullscreen_rect(wgs, &ss);
    SetWindowPos(wgs->term_hwnd, HWND_TOP, ss.left, ss.top,
                 ss.right - ss.left, ss.bottom - ss.top, SWP_FRAMECHANGED);

    /* We may have changed size as a result */

    reset_window(wgs, 0);

    /* Tick the menu item in the System and context menus. */
    {
        int i;
        for (i = 0; i < lenof(wgs->popup_menus); i++)
            CheckMenuItem(wgs->popup_menus[i].menu,
                          IDM_FULLSCREEN, MF_CHECKED);
    }
}

/*
 * Clear the full-screen attributes.
 */
static void clear_full_screen(WinGuiSeat *wgs)
{
    DWORD oldstyle, style;

    /* Reinstate the window furniture. */
    style = oldstyle = GetWindowLongPtr(wgs->term_hwnd, GWL_STYLE);
    style |= WS_CAPTION | WS_BORDER;
    if (conf_get_int(wgs->conf, CONF_resize_action) == RESIZE_DISABLED)
        style &= ~WS_THICKFRAME;
    else
        style |= WS_THICKFRAME;
    if (conf_get_bool(wgs->conf, CONF_scrollbar) && !wgs->comp_window)
        style |= WS_VSCROLL;
    else
        style &= ~WS_VSCROLL;
    if (style != oldstyle) {
        SetWindowLongPtr(wgs->term_hwnd, GWL_STYLE, style);
        SetWindowPos(wgs->term_hwnd, NULL, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                     SWP_FRAMECHANGED);
    }

    /* Untick the menu item in the System and context menus. */
    {
        int i;
        for (i = 0; i < lenof(wgs->popup_menus); i++)
            CheckMenuItem(wgs->popup_menus[i].menu,
                          IDM_FULLSCREEN, MF_UNCHECKED);
    }
}

/*
 * Toggle full-screen mode.
 */
static void flip_full_screen(WinGuiSeat *wgs)
{
    if (is_full_screen(wgs)) {
        ShowWindow(wgs->term_hwnd, SW_RESTORE);
    } else if (IsZoomed(wgs->term_hwnd)) {
        make_full_screen(wgs);
    } else {
        SendMessage(wgs->term_hwnd, WM_FULLSCR_ON_MAX, 0, 0);
        ShowWindow(wgs->term_hwnd, SW_MAXIMIZE);
    }
}

static size_t win_seat_output(Seat *seat, SeatOutputType type,
                              const void *data, size_t len)
{
    WinGuiSeat *wgs = container_of(seat, WinGuiSeat, seat);
#ifdef MOD_ZMODEM
    /* KiTTY ZModem: while a transfer is active, route incoming backend bytes to
     * the helper's stdin instead of the terminal. (0.76b did this in
     * terminal.c term_data; here we keep terminal.c untouched.) */
    if (kitty_zmodem_active() && type == SEAT_OUTPUT_STDOUT)
        return kitty_zmodem_recv_data(data, len);
#endif
#ifdef MOD_PERSO
    /* KiTTY rutty scripting: observe incoming host data for waitfor/halton
     * (OBSERVE-only - the data still flows on to the terminal below). Same
     * interception point as ZModem; no terminal.c edits. Also after a
     * script ended, until the prompt its last line brings back arrives. */
    if (kitty_script_watching() && type == SEAT_OUTPUT_STDOUT)
        kitty_script_remote(data, len);
    /* The script bridge's prompt event (kitty_scriptbridge.c): observe-only
     * as well, and whether a script runs or not. */
    if (kitty_sbridge_bound() && type == SEAT_OUTPUT_STDOUT)
        kitty_sbridge_remote(data, len);
#endif
    {
        size_t consumed = term_data(wgs->term, data, len);
#ifdef MOD_PERSO
        /*
         * KiTTY automatic logon script: scan incoming server output for the
         * challenge string and auto-send the configured reply. The driving call
         * lived in 0.76b term_data and was dropped during the forward-port; it is
         * re-added here as an OBSERVE-only hook, since this port does not edit
         * terminal.c. ManageInitScript self-skips when ScriptFileContent is NULL.
         *
         * AFTER term_data, not before, and it matters on screen. Running it first
         * meant the script matched the prompt and echoed its reply BEFORE the
         * prompt itself had been drawn, so a login read back-to-front:
         *
         *     testuser          <- the reply, echoed
         *     login: hunter2    <- the prompt that caused it, then the next reply
         *     Password:         <- drawn last
         *
         * The script sees identical bytes either way, so this costs nothing and
         * restores the order classic KiTTY showed when it drove this from inside
         * term_data.
         */
        if (ScriptFileContent != NULL && type == SEAT_OUTPUT_STDOUT)
            ManageInitScript(data, len);
        /*
         * A rutty script deferred behind that login script starts HERE, the
         * moment the login script has consumed its last entry - still inside
         * the processing of the chunk whose match consumed it. Whatever the
         * login script's final send provokes needs a server round trip and so
         * arrives in a LATER chunk, which the engine is now observing; a
         * timer tick instead of this reopened the missed-prompt race for any
         * first step that waits. The fallback timer is disarmed with it.
         */
        if (wgs->script_deferred &&
            !(ScriptFileContent != NULL && ScriptFileContent[0])) {
            wgs->script_deferred = false;
            KillTimer(wgs->term_hwnd, TIMER_SCRIPT);
            if (conf_get_int(wgs->conf, CONF_script_mode) == 1) {
                Filename *sf = conf_get_filename(wgs->conf, CONF_scriptfile);
                if (sf && filename_to_str(sf)[0])
                    kitty_script_send_file(wgs->conf, wgs->backend, sf,
                                           wgs->logctx, wgs->term_hwnd);
            }
        }
#endif
        return consumed;
    }
}

static void wintw_unthrottle(TermWin *tw, size_t bufsize)
{
    WinGuiSeat *wgs = container_of(tw, WinGuiSeat, termwin);
    if (wgs->backend)
        backend_unthrottle(wgs->backend, bufsize);
}

static bool win_seat_eof(Seat *seat)
{
    return true;   /* do respond to incoming EOF with outgoing */
}

static SeatPromptResult win_seat_get_userpass_input(Seat *seat, prompts_t *p)
{
    WinGuiSeat *wgs = container_of(seat, WinGuiSeat, seat);
    SeatPromptResult spr;
    spr = cmdline_get_passwd_input(p, &wgs->cmdline_get_passwd_state, true);
#ifdef MOD_PERSO
    /* KiTTY auto-login password: when no -pw was supplied, answer a single
     * password prompt to the server (plain SSH password OR keyboard-interactive)
     * from the stored CONF_password. Login is silent by design - the user
     * consented when they set the password in the config dialog.
     * NOTE: CONF_password is held WRAPPED in memory (kitty/kitty_pwmem.c), so
     * it is unwrapped into a local buffer that is burned before this returns;
     * do NOT call GetPasswordInConfig(), which applies an extra MASKPASS that
     * would garble the value (that helper assumes the MASKPASS-encoded form
     * produced by the now-stubbed RenewPassword). */
    if (spr.kind == SPRK_INCOMPLETE && !wgs->autopw_tried &&
        p->n_prompts == 1 && !p->prompts[0]->echo && p->to_server &&
        !p->from_proxy_hop &&   /* a jump host's prompt is not this session's */
        !kitty_pw_empty(wgs->conf, CONF_password)) {
        /* Answer the stored password ONCE per connection. If the server rejects
         * it and re-prompts, do NOT auto-resend (that would burn the server's
         * MaxAuthTries and risk an IP ban); fall through to the interactive
         * prompt so the user can correct it or cancel. */
        char pw[KITTY_PW_MAX + 1];
        size_t pwlen = kitty_pw_get(wgs->conf, CONF_password, pw, sizeof(pw));
        wgs->autopw_tried = true;
        if (pwlen > 0) {
            kitty_pwdebug("AUTH send pw: len=%d prompt=[%s]", (int)pwlen,
                          p->prompts[0]->prompt ? p->prompts[0]->prompt : "");
            prompt_set_result(p->prompts[0], pw);
            spr = SPR_OK;
        }
        smemclr(pw, sizeof(pw));
    }
#endif
    if (spr.kind == SPRK_INCOMPLETE)
        spr = term_get_userpass_input(wgs->term, p);
#ifdef MOD_FAR2L
    far2l_keys_sync(wgs);    /* KiTTY: a prompt in the window holds the events */
#endif
#ifdef MOD_RECONNECT
    /* hknet/KiTTY#66: a prompt of THIS session still open (a jump host's is
     * not) - a server that closes now did so on a user who did not answer */
    if (!p->from_proxy_hop)
        kitty_reconnect_prompt_open(spr.kind == SPRK_INCOMPLETE);
#endif
    return spr;
}

static void win_seat_set_trust_status(Seat *seat, bool trusted)
{
    WinGuiSeat *wgs = container_of(seat, WinGuiSeat, seat);
    term_set_trust_status(wgs->term, trusted);
}

static bool win_seat_can_set_trust_status(Seat *seat)
{
    return true;
}

static bool win_seat_get_cursor_position(Seat *seat, int *x, int *y)
{
    WinGuiSeat *wgs = container_of(seat, WinGuiSeat, seat);
    term_get_cursor_position(wgs->term, x, y);
    return true;
}

static bool win_seat_get_window_pixel_size(Seat *seat, int *x, int *y)
{
    WinGuiSeat *wgs = container_of(seat, WinGuiSeat, seat);
    RECT r;
    GetWindowRect(wgs->term_hwnd, &r);
    *x = r.right - r.left;
    *y = r.bottom - r.top;
    return true;
}

#ifdef MOD_PERSO
/* ===== KiTTY bridge: expose the active WinGuiSeat as globals (single-window shim) =====
 * Intermediate step toward the no-global integration. */
Conf *conf = NULL;
static WinGuiSeat *kitty_active_wgs = NULL;

/* A Save under a new name in Change Settings: a window with no saved session
 * (an ssh:// link, Quick Connect, a typed host) belongs to the session saved
 * from then on - later saves land there, and Windows reopens it after a
 * restart. A window that has one keeps it: there the Save is a copy.
 * 1 = the window took the name. */
int kitty_window_adopt_session(const char *name)
{
    WinGuiSeat *wgs = kitty_active_wgs;
    const char *cur;
    if (!wgs || !name || !*name)
        return 0;
    cur = conf_get_str(wgs->conf, CONF_sessionname);
    if (cur && *cur)
        return 0;
    conf_set_str(wgs->conf, CONF_sessionname, name);
    kitty_restart_register_session(name);
    return 1;
}
/* The session behind a Seat, or NULL for a seat no terminal window owns -
 * an SSH jump host's inner client, for one, which authenticates behind a
 * seat of its own (proxy/sshproxy.c) and whose login must never be written
 * into the session that goes through it. */
Conf *kitty_seat_conf(Seat *seat)
{
    struct WinGuiSeatListNode *node;
    for (node = wgslisthead.next; node != &wgslisthead; node = node->next) {
        WinGuiSeat *wgs = container_of(node, WinGuiSeat, wgslistnode);
        if (&wgs->seat == seat)
            return wgs->conf;
    }
    return NULL;
}

/* ---- The first-connect offer: a window with no saved session (an ssh://
 * link, Quick Connect, a typed host) that has just logged in for the first
 * time to a host whose key was new offers to keep the connection as a
 * session - once per window, while [KiTTY] offernewsessioncreation is not no. A notice:
 * modeless, it never takes the keyboard from the session. ---- */
/* A test build, KITTY_TEST_NOTICE_TRACE set: one line per step of the offer, for
 * the harness (the notices' own trace file, kitty_hostnotify.c). */
static void kitty_offer_trace(const char *fmt, ...)
{
#ifdef KITTY_TEST_BUILD_LABEL
    const char *path = getenv("KITTY_TEST_NOTICE_TRACE");
    FILE *f;
    va_list ap;
    if (!path || !*path || !(f = fopen(path, "a")))
        return;
    fputs("offer ", f);
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
#else
    (void)fmt;
#endif
}

static WinGuiSeat *kitty_seat_wgs(Seat *seat)
{
    struct WinGuiSeatListNode *node;
    for (node = wgslisthead.next; node != &wgslisthead; node = node->next) {
        WinGuiSeat *wgs = container_of(node, WinGuiSeat, wgslistnode);
        if (&wgs->seat == seat)
            return wgs;
    }
    return NULL;   /* a jump host's own seat: not a window's connection */
}

/* dialog.c, kitty_hostkey_stored_hook: a new host key was accepted */
static void kitty_hostkey_stored(Seat *seat)
{
    WinGuiSeat *wgs = kitty_seat_wgs(seat);
    if (wgs)
        wgs->kitty_newkey_stored = true;
}

/* dialog.c, kitty_logging_error_hook: the session log could not be opened.
 * The session goes on without it. Reported in the notice window, which never
 * takes the focus; logging.c has written the Event Log line already. PuTTY
 * wrote the line into the terminal, in the middle of the remote's output. */
static bool kitty_logging_error(Seat *seat, const char *event)
{
    char *text;
    (void)seat;
    text = dupprintf(KT_LOG_OPEN_FAILED_FMT, event);
    kitty_notice_show(KT_CAP_LOG_OPEN_FAILED, text, RGB(190, 110, 0),
                      GetNoticeSeconds(), NULL, 0);
    sfree(text);
    return true;
}

/* dialog.c, kitty_eventlog_line_hook: is this terminal Event Log line
 * notable (kitty_evclass.c, the one table)? A notable one is posted to the
 * window for the Event Log notice while the Event Log window is closed. Any
 * thread: only the table and PostMessage here. */
static bool kitty_evlog_line(const char *line, bool logbox_open)
{
    char *dup;
    if (!kitty_evclass_is_notable(line))
        return false;
    if (kitty_evclass_is_portfwd_failure(line) && MainHwnd) {
        dup = dupstr(line);
        if (!PostMessage(MainHwnd, WM_KITTY_PORTFWD_FAIL, 0, (LPARAM)dup))
            sfree(dup);
    }
    if (!logbox_open && MainHwnd && evnote_put(&kitty_evnote_queue, line) &&
        !PostMessage(MainHwnd, WM_KITTY_EVLOG_NOTE, 0, 0))
        evnote_post_failed(&kitty_evnote_queue);
    return true;
}

/*
 * The notice of a port forwarding not opened. The failures of one
 * connection start (or of one Change Settings) come within moments of each
 * other - local ports at once, a remote refusal after the server answers -
 * so they are collected until none came for 2 seconds, then shown as one
 * notice: failed and configured counts, the first line. A click opens
 * Change Settings on Connection > SSH > Tunnels. Off for the session with
 * "Notice for a forwarding not opened". The Event Log lines stay.
 */
static int kitty_pf_fail_count = 0;
static char *kitty_pf_fail_first = NULL;
static unsigned long kitty_pf_fail_when;

static void kitty_pf_notice_closed(void *ctx, int clicked)
{
    HWND hwnd = (HWND)ctx;
    if (clicked == 1 && IsWindow(hwnd))
        PostMessage(hwnd, WM_KITTY_PORTFWD_SETTINGS, 0, 0);
}

static void kitty_pf_fail_show(void *ctx, unsigned long now)
{
    WinGuiSeat *wgs = (WinGuiSeat *)ctx;
    if (now != kitty_pf_fail_when || !kitty_pf_fail_count)
        return;
    if (wgs->conf && conf_get_bool(wgs->conf, CONF_portfwd_fail_notice)) {
        int total = 0;
        char *key, *val, *title, *text;
        KittyNoticeExtras x;
        for (val = conf_get_str_strs(wgs->conf, CONF_portfwd, NULL, &key);
             val; val = conf_get_str_strs(wgs->conf, CONF_portfwd, key, &key))
            total++;
        if (total < kitty_pf_fail_count)
            total = kitty_pf_fail_count;
        title = dupprintf(KT_CAP_PORTFWD_FAILED_FMT, kitty_pf_fail_count, total);
        text = kitty_pf_fail_count > 1 ?
            dupprintf(KT_PORTFWD_FAILED_MORE_FMT, kitty_pf_fail_first,
                      kitty_pf_fail_count - 1) :
            dupstr(kitty_pf_fail_first);
        memset(&x, 0, sizeof(x));
        x.action = KT_PORTFWD_FAILED_ACTION;
        kitty_notice_show_x(title, text, RGB(190, 110, 0), GetNoticeSeconds(),
                            NULL, 0, kitty_pf_notice_closed,
                            (void *)wgs->term_hwnd, &x);
        sfree(text);
        sfree(title);
    }
    kitty_pf_fail_count = 0;
    sfree(kitty_pf_fail_first);
    kitty_pf_fail_first = NULL;
}

static void kitty_pf_fail_note(WinGuiSeat *wgs, char *line)
{
    if (!kitty_pf_fail_count++) {
        kitty_pf_fail_first = line;
    } else {
        sfree(line);
    }
    kitty_pf_fail_when = schedule_timer(2 * TICKSPERSEC, kitty_pf_fail_show, wgs);
}

/* [KiTTY] eventlognotice: "open" = until the Event Log opens (-1), a
 * number = seconds (0 = never, at most 3600), nothing stored or another
 * word = 5 seconds, the default. Read at every notable line. */
static int kitty_evlog_notice_read(void)
{
    char buf[16] = "";
    char *end;
    long n;
    if (!ReadParameterN(KI_SECTION_KITTY, KI_EVENTLOGNOTICE, buf, sizeof(buf)) || !buf[0])
        return 5;
    if (!stricmp(buf, "open"))
        return -1;
    n = strtol(buf, &end, 10);
    if (end == buf || *end || n < 0)
        return 5;
    return n > 3600 ? 3600 : (int)n;
}

/* [KiTTY] eventlognotice, an Appearance setting: read once, again after
 * the broadcast (kitty_evlog_forget). -2: not read. */
static int kitty_evlog_secs = -2;

static void kitty_evlog_forget(void)
{
    kitty_evlog_secs = -2;
}

static int kitty_evlog_notice_secs(void)
{
    if (kitty_evlog_secs == -2)
        kitty_evlog_secs = kitty_evlog_notice_read();
    return kitty_evlog_secs;
}

/* The Event Log badge: "Event Log: N new" at the top right, N the notable
 * lines since it came up, the latest line in its tooltip. Never while the
 * Event Log window is open. */
static void kitty_evlog_show(struct WinGuiSeat *wgs, const char *line,
                             int lines)
{
    static int count = 0;              /* the lines the badge counts now */
    int secs = kitty_evlog_notice_secs();
    char *text, *tip;
    if (secs == 0 || event_log_window())
        return;
    if (kitty_switchnotice_showing(KSN_EVLOG, KSN_LOOK_EVLOG))
        count += lines;
    else
        count = lines;
    text = dupprintf(KT_EVLOG_BADGE_FMT, count);
    tip = dupprintf("%s\n%s", line, KT_EVLOG_BADGE_TIP);
    kitty_switchnotice_badge(text, tip, secs, wgs ? wgs->font_height : 0);
    sfree(tip);
    sfree(text);
}

/* A click on the Event Log badge: the Event Log window opens. */
static void kitty_evlog_click(int slot)
{
    if (slot == KSN_EVLOG && MainHwnd)
        PostMessage(MainHwnd, WM_SYSCOMMAND, IDM_SHOWLOG, 0);
}

/* Save as session: Change Settings with the name filled in, as the window
 * menu's Save as New Session... does. Don't ask again: offernewsessioncreation=no.
 * Not now, the time running out, a click beside the buttons: nothing. */
static void kitty_offer_closed(void *ctx, int clicked)
{
    HWND hwnd = (HWND)ctx;
    kitty_offer_trace("closed clicked=%d window=%d", clicked, IsWindow(hwnd) ? 1 : 0);
    if (clicked == 1) {
        if (IsWindow(hwnd))
            kitty_offer_trace("save posted=%d",
                              PostMessage(hwnd, WM_SYSCOMMAND, IDM_SAVENEWSESS, 0) ? 1 : 0);
    } else if (clicked == KITTY_NOTICE_BUTTON3) {
        int ok = WriteParameter(INIT_SECTION, KI_OFFERSESSION, "no");
        kitty_offer_trace("never written=%d", ok);
        if (!ok)
            kitty_notice_show(KT_OFFER_NOT_WRITTEN_TITLE, KT_OFFER_NOT_WRITTEN,
                              RGB(0, 100, 0), GetNoticeSeconds(), NULL, 0);
    }
}

/* ssh_userauth_set_done_hook: the server let the session in */
static void kitty_userauth_done(Seat *seat, const char *username)
{
    WinGuiSeat *wgs = kitty_seat_wgs(seat);
    const char *sn, *host;
    char *where, *text;
    int port;
    KittyNoticeExtras x;

    if (!wgs || !wgs->kitty_newkey_stored || wgs->kitty_offer_made)
        return;
    wgs->kitty_offer_made = true;
    sn = conf_get_str(wgs->conf, CONF_sessionname);
    /* readonly=yes: no session can be saved, so none is offered */
    if ((sn && *sn) || !GetOfferSessionFlag() || GetReadOnlyFlag())
        return;
    host = conf_get_str(wgs->conf, CONF_host);
    port = conf_get_int(wgs->conf, CONF_port);
    where = port == 22 ? dupstr(host) : dupprintf("%s:%d", host, port);
    text = dupprintf(KT_OFFER_TEXT, username && *username ? username : "", where);
    memset(&x, 0, sizeof(x));
    x.action = KT_OFFER_SAVE;
    x.action2 = KT_OFFER_NOTNOW;
    x.action3 = KT_OFFER_NEVER;
    kitty_offer_trace("shown user=%s where=%s", username ? username : "", where);
    kitty_notice_show_x(KT_OFFER_TITLE, text, RGB(0, 100, 0), GetNoticeSeconds(),
                        NULL, 0, kitty_offer_closed, (void *)wgs->term_hwnd, &x);
    sfree(text);
    sfree(where);
}

/* KiTTY: the terminal window a Seat belongs to, for the host key update's
 * question and notice (kitty/kitty_hk00_ui.c): its own, or - for a jump
 * host's connection, which runs on a Seat of its own - the window of this
 * process. A TempSeat (the host-key phase) stands for the real one. */
bool kitty_hk00_window(Seat *seat, HWND *hwnd, Terminal **term,
                       LogContext **logctx)
{
    WinGuiSeat *wgs = kitty_active_wgs;
    if (seat && is_tempseat(seat))
        seat = tempseat_get_real(seat);
    if (seat && seat->vt == &win_seat_vt)
        wgs = container_of(seat, WinGuiSeat, seat);
    if (!wgs || !wgs->term_hwnd || !wgs->term)
        return false;
    *hwnd = wgs->term_hwnd;
    *term = wgs->term;
    *logctx = wgs->logctx;
    return true;
}

/* KiTTY: Yes in the "Migrate host key" message box (kitty/kitty_hkverify.h).
 * The window's own connection only, not a jump host's: the in-memory
 * session flag CONF_ssh_migrate_hostkey (not saved, cleared once the next
 * backend has started), then Restart Session. The restart closes the
 * connection of the question. false: no restart. */
bool kitty_hkverify_restart(Seat *seat)
{
#ifdef MOD_RECONNECT
    WinGuiSeat *wgs;
    if (seat && is_tempseat(seat))
        seat = tempseat_get_real(seat);
    if (!seat || seat->vt != &win_seat_vt)
        return false;
    wgs = container_of(seat, WinGuiSeat, seat);
    if (!wgs->term_hwnd || !wgs->conf)
        return false;
    conf_set_bool(wgs->conf, CONF_ssh_migrate_hostkey, true);
    PostMessage(wgs->term_hwnd, WM_COMMAND, IDM_RESTARTSESSION, 0);
    return true;
#else
    (void)seat;
    return false;
#endif
}

/* KiTTY: the pin migration wrote the saved session (kitty_hkverify.h): the
 * running session takes the session's pins, so Restart Session, Save and
 * Change Settings go on with them */
void kitty_hkverify_pins_saved(Seat *seat, const char *session)
{
    WinGuiSeat *wgs;
    Conf *saved;
    const char *k;
    if (seat && is_tempseat(seat))
        seat = tempseat_get_real(seat);
    if (!seat || seat->vt != &win_seat_vt || !session)
        return;
    wgs = container_of(seat, WinGuiSeat, seat);
    if (!wgs->conf)
        return;
    saved = conf_new();
    if (load_settings(session, saved)) {
        while ((k = conf_get_str_nthstrkey(wgs->conf,
                                           CONF_ssh_manual_hostkeys,
                                           0)) != NULL) {
            char *gone = dupstr(k);
            conf_del_str_str(wgs->conf, CONF_ssh_manual_hostkeys, gone);
            sfree(gone);
        }
        for (int i = 0; (k = conf_get_str_nthstrkey(
                             saved, CONF_ssh_manual_hostkeys, i)) != NULL;
             i++)
            conf_set_str_str(wgs->conf, CONF_ssh_manual_hostkeys, k, "");
    }
    conf_free(saved);
}

/* Another window of ours starts a move or a resize by the mouse or the
 * keyboard (the Event Log, a notice, any modeless box). Windows' move/size
 * loop then owns the thread until it ends, and our main loop - where network
 * data is digested and the terminal updated - is parked: the terminal stood
 * still while the Event Log was dragged. The terminal's own pump timer
 * (TIMER_MODALPUMP, as for its own move and its menus) does the work
 * meanwhile. Windows sends every window WM_ENTERSIZEMOVE and WM_EXITSIZEMOVE
 * around that loop. A WH_CALLWNDPROC hook on this thread sees them for all
 * our windows. The CBT notification HCBT_MOVESIZE did not come for a move
 * begun from the window's menu. The terminal window's own move is left to
 * its WM_ENTERSIZEMOVE. */
static HHOOK kitty_movesize_hook;
static LRESULT CALLBACK kitty_movesize_hookproc(int code, WPARAM wp, LPARAM lp)
{
    const CWPSTRUCT *cwp = (const CWPSTRUCT *)lp;
    /* A scroll bar of another window of ours held by the mouse (the Event
     * Log's list): Windows' scroll loop owns the thread as the move loop
     * does. A window's own scroll bar starts it with WM_SYSCOMMAND SC_VSCROLL
     * / SC_HSCROLL (a thumb held still sends nothing else), every step sends
     * WM_VSCROLL / WM_HSCROLL, the end SB_ENDSCROLL. The terminal's own
     * scroll bar is left as it was: output arriving there would move the
     * view being dragged. */
    if (code == HC_ACTION && cwp &&
        (cwp->message == WM_VSCROLL || cwp->message == WM_HSCROLL ||
         (cwp->message == WM_SYSCOMMAND &&
          ((cwp->wParam & 0xFFF0) == SC_VSCROLL ||
           (cwp->wParam & 0xFFF0) == SC_HSCROLL))) &&
        kitty_active_wgs && kitty_active_wgs->term_hwnd &&
        cwp->hwnd != kitty_active_wgs->term_hwnd) {
        HWND t = kitty_active_wgs->term_hwnd;
        if (cwp->message != WM_SYSCOMMAND &&
            LOWORD(cwp->wParam) == SB_ENDSCROLL) {
            if (cwp->hwnd == kitty_other_move_hwnd) {
                kitty_other_move_hwnd = NULL;
                if (!kitty_in_menu_loop && !kitty_in_move_loop)
                    KillTimer(t, TIMER_MODALPUMP);
            }
        } else if (!kitty_other_move_hwnd) {
            kitty_other_move_hwnd = cwp->hwnd;
            SetTimer(t, TIMER_MODALPUMP, KITTY_MODALPUMP_MS, NULL);
        }
    }
    /* each step of a drag or a scroll, for any window of ours (the
     * terminal's own included): the pump, as the main loop runs after every
     * message */
    if (code == HC_ACTION && cwp &&
        (cwp->message == WM_MOVING || cwp->message == WM_SIZING ||
         cwp->message == WM_WINDOWPOSCHANGED ||
         cwp->message == WM_VSCROLL || cwp->message == WM_HSCROLL) &&
        (kitty_in_move_loop || kitty_other_move_hwnd))
        kitty_modal_pump_due(0);
    if (code == HC_ACTION && cwp &&
        (cwp->message == WM_ENTERSIZEMOVE || cwp->message == WM_EXITSIZEMOVE) &&
        kitty_active_wgs && kitty_active_wgs->term_hwnd &&
        cwp->hwnd != kitty_active_wgs->term_hwnd) {
        HWND t = kitty_active_wgs->term_hwnd;
        if (cwp->message == WM_ENTERSIZEMOVE) {
            kitty_other_move_hwnd = cwp->hwnd;
            SetTimer(t, TIMER_MODALPUMP, KITTY_MODALPUMP_MS, NULL);
#ifdef KITTY_TEST_BUILD_LABEL
            /* for the move-loop harness: how often a move began */
            SetPropA(t, "KiTTY.test.movesize", (HANDLE)((ULONG_PTR)
                     GetPropA(t, "KiTTY.test.movesize") + 1));
#endif
        } else if (cwp->hwnd == kitty_other_move_hwnd) {
            kitty_other_move_hwnd = NULL;
            if (!kitty_in_menu_loop && !kitty_in_move_loop)
                KillTimer(t, TIMER_MODALPUMP);
        }
    }
    return CallNextHookEx(kitty_movesize_hook, code, wp, lp);
}

void kitty_set_active_seat(WinGuiSeat *wgs) {
    kitty_active_wgs = wgs;
    if (!kitty_movesize_hook)          /* once per process, this thread */
        kitty_movesize_hook = SetWindowsHookEx(WH_CALLWNDPROC,
                                               kitty_movesize_hookproc, NULL,
                                               GetCurrentThreadId());
    conf = wgs ? wgs->conf : NULL;
    /* Track the active terminal hwnd so KiTTY keystroke-injection paths
     * (login script, special commands, input box) have a valid target.
     * Previously only set on the background-image / input-box paths, leaving
     * it NULL in a plain session. */
    if (wgs && wgs->term_hwnd) MainHwnd = wgs->term_hwnd;
}

/* Did the active window's connection go through workplace proxy mode's proxy?
 * The frame tint (kitty/kitty_osc52.c) asks this rather than asking whether the
 * MODE is on, for the same reason the title marker does: the colour describes
 * this connection, and connections outlive switchings of the mode in both
 * directions. */
int kitty_active_seat_workplace_proxied(void) {
    return kitty_active_wgs && kitty_active_wgs->workplace_proxied;
}

/* Does the host say the active window's session runs as root (OSC 3008),
 * with ContextRootFrame on? The frame's resting colour asks this
 * (kitty/kitty_osc52.c). */
int kitty_active_seat_root(void) {
    const struct CtxStack *s;
    if (!kitty_active_wgs || !kitty_active_wgs->term ||
        !conf_get_bool(kitty_active_wgs->conf, CONF_ctx3008_root_frame))
        return 0;
    s = term_ctx3008(kitty_active_wgs->term);
    return s && ctx_elevated(s);
}

/* [KiTTY] ctxtint: how far the tint below goes, in percent - subtle (the
 * default) 10, medium 20, strong 30 (Application > KiTTY++ Settings >
 * Appearance). Read once, and again after the Appearance broadcast. */
static int kitty_ctx_tint_pct = -1;
/* [KiTTY] osc3008ctxnotice: the switch notice's seconds, also an
 * Appearance setting: read once, again after the broadcast. */
static int kitty_ctx_notice_secs = -1;

static void kitty_ctx_tint_forget(void)
{
    kitty_ctx_tint_pct = -1;
    kitty_ctx_notice_secs = -1;
}

static int kitty_ctx_tint_strength(void)
{
    if (kitty_ctx_tint_pct < 0) {
        char buf[16] = "";
        ReadParameterN(KI_SECTION_KITTY, KI_CTXTINT, buf, sizeof(buf));
        kitty_ctx_tint_pct = !stricmp(buf, "strong") ? 30 :
                             !stricmp(buf, "medium") ? 20 : 10;
    }
    return kitty_ctx_tint_pct;
}

/* A slight shift of the default background while the host says who the
 * session runs as (OSC 3008, ContextRootTint): part of the way to pure red
 * as root - at 10% black becomes (25,0,0), white (255,229,229) - and to
 * pure yellow as a switched user (run0 -u) - black (25,25,0), white
 * (255,255,229) - the hues run0 tints with itself. Information, not an
 * alarm - the frame (ContextRootFrame) is the louder one. Only the
 * window's copy changes: the terminal's palette, and with it what OSC 11
 * reports, stays the configured colour. Cells with a colour of their own
 * keep it. Both painters take it from wgs->colours. True when the colours
 * changed, for the caller to repaint. */
static bool kitty_ctx_tint_apply(WinGuiSeat *wgs)
{
    const struct CtxStack *s;
    CtxAs as = CTX_AS_PLAIN;
    bool changed = false;

    s = wgs->term ? term_ctx3008(wgs->term) : NULL;
    if (s && conf_get_bool(wgs->conf, CONF_ctx3008_root_tint))
        as = ctx_runs_as(s);
    for (int i = 0; i < 2; i++) {
        COLORREF c = wgs->kitty_bg_untinted[i];
        int r = GetRValue(c), g = GetGValue(c), b = GetBValue(c);
        int p = kitty_ctx_tint_strength();
        if (as == CTX_AS_ROOT)
            c = RGB(r + (255 - r) * p / 100, g * (100 - p) / 100,
                    b * (100 - p) / 100);
        else if (as == CTX_AS_SWITCHED)
            c = RGB(r + (255 - r) * p / 100, g + (255 - g) * p / 100,
                    b * (100 - p) / 100);
        c ^= wgs->colorref_modifier;
        if (wgs->colours[OSC4_COLOUR_bg + i] != c) {
            wgs->colours[OSC4_COLOUR_bg + i] = c;
            changed = true;
        }
    }
    return changed;
}

/* Every cell again, not only the window: the text has not changed, so the
 * terminal would leave the old background on screen (palette_rebuild does
 * the same for a palette change). */
static void kitty_ctx_tint_repaint(WinGuiSeat *wgs)
{
    if (wgs->term)
        term_invalidate(wgs->term);
    InvalidateRect(wgs->term_hwnd, NULL, true);
}

/* The window has just turned red or yellow, or back: on a switch TO root
 * or to another user a line at the top of the terminal area says why, for
 * [KiTTY] osc3008ctxnotice seconds (kitty/kitty_switchnotice.c); nothing
 * when the context ends. ctx_switch_notice decides, platform-free. */
static void kitty_ctx_switch_notice(WinGuiSeat *wgs)
{
    int as;
    char *line = term_ctx3008_take_notice(wgs->term, &as);

    if (!line)
        return;                        /* no switch to root or a user */
    if (kitty_ctx_notice_secs < 0)
        kitty_ctx_notice_secs = kitty_switchnotice_seconds(KI_OSC3008CTXNOTICE);
    if (kitty_ctx_notice_secs > 0)
        kitty_switchnotice_show(KSN_CTX3008, as == CTX_AS_ROOT ? KSN_LOOK_ROOT :
                                KSN_LOOK_USER, 0, line, kitty_ctx_notice_secs,
                                wgs->font_height);
    sfree(line);
}

void kitty_ctx3008_user_changed(Terminal *term)
{
    struct WinGuiSeatListNode *node;

    for (node = wgslisthead.next; node != &wgslisthead; node = node->next) {
        WinGuiSeat *wgs = container_of(node, WinGuiSeat, wgslistnode);
        if (wgs->term != term)
            continue;
        if (conf_get_bool(wgs->conf, CONF_ctx3008_root_frame))
            kitty_osc52_state_changed(term);
        if (kitty_ctx_tint_apply(wgs))
            kitty_ctx_tint_repaint(wgs);
        kitty_ctx_switch_notice(wgs);
        return;
    }
}

/* The line height of the window showing term (the switch notices take
 * it, kitty/kitty_hostnotify.c asks for the OSC 7501 one). */
int kitty_term_line_px(Terminal *term)
{
    struct WinGuiSeatListNode *node;

    for (node = wgslisthead.next; node != &wgslisthead; node = node->next) {
        WinGuiSeat *wgs = container_of(node, WinGuiSeat, wgslistnode);
        if (wgs->term == term)
            return wgs->font_height;
    }
    return 0;
}

/* OSC 3008: the breadcrumb follows the chain, the screen and the setting
 * (kitty/kitty_ctxcrumb.c, which decides where it goes and when it shows:
 * the session has it on and something has switched - two segments or
 * more; in the terminal area not while the alternate screen is up). */
static void kitty_ctxcrumb_refresh(WinGuiSeat *wgs)
{
    CtxSeg seg[CTX_DEPTH_MAX];
    const struct CtxStack *s;
    int n = 0;

    if (!wgs || !wgs->term || !wgs->conf)
        return;
    s = term_ctx3008(wgs->term);
    if (s)
        n = ctx_breadcrumb(s, seg, CTX_DEPTH_MAX);
    if (n > CTX_DEPTH_MAX)
        n = CTX_DEPTH_MAX;
    kitty_ctxcrumb_update(seg, n, conf_get_bool(wgs->conf, CONF_ctx3008_breadcrumb),
                          term_alt_screen_shown(wgs->term),
                          conf_get_str(wgs->conf, CONF_sessionname), wgs->font_height);
}

void kitty_ctx3008_chain_changed(Terminal *term)
{
    struct WinGuiSeatListNode *node;

    for (node = wgslisthead.next; node != &wgslisthead; node = node->next) {
        WinGuiSeat *wgs = container_of(node, WinGuiSeat, wgslistnode);
        if (wgs->term == term) {
            kitty_ctxcrumb_refresh(wgs);
            return;
        }
    }
}

/* KiTTY: the terminal of terminal window hwnd, for the find bar. */
const char *kitty_searchbar_session(HWND hwnd)
{
    WinGuiSeat *wgs;
    if (!hwnd || !IsWindow(hwnd))
        return "";
    wgs = (WinGuiSeat *)GetWindowLongPtr(hwnd, GWLP_USERDATA);
    if (!wgs || wgs->term_hwnd != hwnd || !wgs->conf)
        return "";
    return conf_get_str(wgs->conf, CONF_sessionname);
}

Terminal *kitty_searchbar_term(HWND hwnd)
{
    WinGuiSeat *wgs;
    if (!hwnd || !IsWindow(hwnd))
        return NULL;
    wgs = (WinGuiSeat *)GetWindowLongPtr(hwnd, GWLP_USERDATA);
    if (!wgs || wgs->term_hwnd != hwnd)
        return NULL;
    return wgs->term;
}

/* KiTTY: is the shell in window hwnd on another machine than the
 * connection's? OSC 3008 first (ctx_moved_machine), then the OSC 7
 * baseline (kitty_remote_cwd_moved_host). 1 = moved, *where = the host
 * name when one was sent (else NULL); 0 = not moved, or nothing tells. */
int kitty_shell_moved(HWND hwnd, const char **where)
{
    WinGuiSeat *wgs;
    const struct CtxStack *s;
    const char *h;

    *where = NULL;
    if (hwnd && IsWindow(hwnd)) {
        wgs = (WinGuiSeat *)GetWindowLongPtr(hwnd, GWLP_USERDATA);
        if (wgs && wgs->term_hwnd == hwnd && wgs->term &&
            (s = term_ctx3008(wgs->term)) != NULL && ctx_moved_machine(s, where))
            return 1;
    }
    if ((h = kitty_remote_cwd_moved_host()) != NULL) {
        *where = h;
        return 1;
    }
    return 0;
}

void do_eventlog(const char *st) {
    if (kitty_active_wgs && kitty_active_wgs->logctx)
        logevent(kitty_active_wgs->logctx, st);
}
int kitty_eventlog_ready(void) {
    return kitty_active_wgs && kitty_active_wgs->logctx;
}
/* KiTTY: text (in the ANSI code page) typed into the terminal window hwnd as
 * a paste would be: through term_do_paste, so it is bracketed when the
 * program asked for bracketed paste and goes through the line discipline.
 * Nothing when the window or its connection is gone. */
void kitty_paste_text(HWND hwnd, const char *text) {
    WinGuiSeat *wgs;
    wchar_t *w;
    int n;
    if (!hwnd || !text || !*text || !IsWindow(hwnd)) return;
    wgs = (WinGuiSeat *)GetWindowLongPtr(hwnd, GWLP_USERDATA);
    if (!wgs || wgs->term_hwnd != hwnd || !wgs->term || !wgs->ldisc) return;
    n = MultiByteToWideChar(CP_ACP, 0, text, -1, NULL, 0);
    if (n <= 1) return;
    w = snewn(n, wchar_t);
    MultiByteToWideChar(CP_ACP, 0, text, -1, w, n);
    term_do_paste(wgs->term, w, n - 1);
    sfree(w);
}
/* KiTTY: one key, typed into window hwnd's terminal as if pressed with the
 * modifiers in mods (KITTY_VKEY_*): TranslateKey makes the bytes, with
 * this modifier state instead of Windows' keyboard state, and they go to
 * the terminal's input. No key press reaches Windows: the window need not
 * have the focus, and a key Windows itself acts on (Win, Alt+Tab) cannot
 * be sent this way. 0 when hwnd is no terminal window. */
int kitty_type_vkey(HWND hwnd, int vk, int mods)
{
    WinGuiSeat *wgs = kitty_wgs_of(hwnd);
    BYTE ks[256];
    unsigned char buf[64];
    UINT scan, msg = WM_KEYDOWN;
    LPARAM lp;
    int len;

    if (!wgs || !wgs->term || vk <= 0 || vk > 0xFE)
        return 0;
    memset(ks, 0, sizeof(ks));
    if (mods & KITTY_VKEY_CTRL)
        ks[VK_CONTROL] = ks[VK_LCONTROL] = 0x80;
    if (mods & KITTY_VKEY_SHIFT)
        ks[VK_SHIFT] = ks[VK_LSHIFT] = 0x80;
    if (mods & KITTY_VKEY_ALT) {
        ks[VK_MENU] = ks[VK_LMENU] = 0x80;
        msg = WM_SYSKEYDOWN;
    }
    if (mods & KITTY_VKEY_ALTGR)
        ks[VK_MENU] = ks[VK_RMENU] = ks[VK_CONTROL] = ks[VK_LCONTROL] = 0x80;
    if (GetKeyState(VK_NUMLOCK) & 1)
        ks[VK_NUMLOCK] = 1;
    if (GetKeyState(VK_CAPITAL) & 1)
        ks[VK_CAPITAL] = 1;
    ks[vk] |= 0x80;
    scan = MapVirtualKeyA((UINT)vk, 0 /* MAPVK_VK_TO_VSC */) & 0xFF;
    lp = 1 | ((LPARAM)scan << 16);
    switch (vk) {                      /* the grey keys, not the keypad's */
      case VK_HOME: case VK_END: case VK_PRIOR: case VK_NEXT:
      case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN:
      case VK_INSERT: case VK_DELETE: case VK_DIVIDE: case VK_CANCEL:
        lp |= (LPARAM)KF_EXTENDED << 16;
        break;
    }
    if (mods & KITTY_VKEY_ALT)
        lp |= (LPARAM)KF_ALTDOWN << 16;
    kitty_keystate_override = ks;
    len = TranslateKey(wgs, msg, (WPARAM)vk, lp, buf);
    kitty_keystate_override = NULL;
    if (len > 0)
        term_keyinput(wgs->term, -1, buf, len);
    return 1;
}

/* KiTTY: the break the broadcast's \c sends (Ctrl+Break), straight to the
 * backend: no key press through Windows */
void kitty_send_break(HWND hwnd)
{
    WinGuiSeat *wgs = kitty_wgs_of(hwnd);
    if (wgs && wgs->backend)
        backend_special(wgs->backend, SS_BRK, 0);
}

void SendStrToTerminal(const char *str, const int len) {
    int i;
    if (len <= 0 || !kitty_active_wgs || !kitty_active_wgs->term) return;
    for (i = 0; i < len; i++) {
        char c = (char)(unsigned char)str[i];
        if (kitty_active_wgs->ldisc)
            term_keyinput(kitty_active_wgs->term, -1, &c, 1);
    }
}
void ResetWindow(int reinit) {
    if (kitty_active_wgs) reset_window(kitty_active_wgs, reinit);
}
void resize(int height, int width) {
    (void)height; (void)width; /* TODO: terminal resize bridge */
}

#ifdef MOD_BACKGROUNDIMAGE
/* Colour accessor required by kitty_image.c, served from the
 * active WinGuiSeat (KiTTY is effectively single-window). */
COLORREF return_colours258(void) {
    /* 258 = ATTR_DEFBG index in KiTTY's colour table = default background. */
    return kitty_active_wgs ? kitty_active_wgs->colours[258] : RGB(0,0,0);
}
#endif
#endif

#ifdef MOD_PERSO
/* ===== KiTTY feature: window transparency (NO-GLOBAL) =====
 * Reads CONF_transparencynumber from THIS seat's conf and applies it to
 * THIS seat's window. No global conf/term/hwnd -- fully per-WinGuiSeat,
 * compatible with multiple simultaneous seats (e.g. sshproxy).
 * Value 0 = opaque (default, no effect); 1..254 = increasing translucency. */
/* May this window be made layered now? A window that has presented a
 * flip-model swap chain (the Direct2D painter) shows nothing new once its
 * presentation changes - layered on or off included - so a Direct2D window
 * is layered at its creation when transparency is allowed, and one that was
 * not stays unlayered: its transparency then applies to the next window. A
 * GDI window, or one layered already, may. The painter names itself in the
 * window property KiTTY.renderer (1 GDI, 2/3 Direct2D). */
bool kitty_window_may_layer(HWND hwnd)
{
    if (GetWindowLongPtr(hwnd, GWL_EXSTYLE) & WS_EX_LAYERED)
        return true;
    return (ULONG_PTR)GetPropA(hwnd, "KiTTY.renderer") <= 1;
}

void kitty_apply_transparency(WinGuiSeat *wgs)
{
    if (!wgs || !wgs->term_hwnd) return;
    /* kitty.ini transparency=no switches the feature off, not merely its
     * controls: a session carrying a level must still open opaque. */
    if (!GetTransparencyFlag()) return;
    int t = conf_get_int(wgs->conf, CONF_transparencynumber);
    if (t <= 0) return;                 /* opaque / disabled */
    if (t > 254) t = 254;
    if (!kitty_window_may_layer(wgs->term_hwnd)) return;
    SetWindowLongPtr(wgs->term_hwnd, GWL_EXSTYLE,
                     GetWindowLongPtr(wgs->term_hwnd, GWL_EXSTYLE) | WS_EX_LAYERED);
    SetLayeredWindowAttributes(wgs->term_hwnd, 0, (BYTE)(255 - t), LWA_ALPHA);
}
#endif

#ifdef MOD_PERSO
/* ===== KiTTY: window position memory =====
 * "Remember window position and size" keeps, PER SESSION and per monitor LAYOUT, the
 * window's top-left and its terminal size in columns x rows (so a docked
 * dual-monitor layout and an undocked single screen each remember their own
 * spot, Word-style). The layout hash and the two stores - the session's own
 * TermPos_<layout> entry, and the SHARED WinPos_<layout> entry that only
 * windows without a session of their own write - live in
 * kitty/kitty_winpos.c. Uses PHYSICAL screen coordinates (GetWindowRect on
 * save / SetWindowPos on restore) rather than GetWindowPlacement/
 * SetWindowPlacement: under Per-Monitor-V2 DPI awareness (see
 * windows/kitty.mft) WINDOWPLACEMENT.rcNormalPosition is NOT reinterpreted
 * for the target monitor's DPI, so a placement captured on a secondary
 * monitor at a different scale is misapplied on restore (the window ends up
 * at a default position) -- the exact failure seen on mixed-DPI
 * multi-monitor setups. GetWindowRect/SetWindowPos work in the unified
 * virtual-desktop pixel space and round-trip correctly across mixed-DPI
 * monitors. The size is remembered as a terminal grid, not in pixels, so a
 * layout with another DPI keeps the same columns x rows. A session that pins
 * CONF_xpos/ypos still wins. The restore is applied AFTER the startup
 * sizing/clamp block (see the call site), so the single-monitor working-area
 * clamp can't undo it. */
#include "../kitty/kitty_winpos.h"

static void kitty_winpos_key(char *buf, int n)
{
    kitty_winpos_layout_key(buf, (size_t)n, "WinPos", kitty_winpos_layout_hash());
}

/* ---- window-position diagnostics ---------------------------------------------
 * Test builds only. Inert unless the environment variable
 * KITTY_TEST_WINPOS_DEBUG is set. Then it appends a trace (monitor topology,
 * topology key, save/restore rects, results) to %TEMP%\kitty_winpos.log.
 * Used to diagnose "remember window position" on multi-monitor / mixed-DPI
 * layouts. */
#ifdef KITTY_TEST_BUILD_LABEL
static int kitty_winpos_dbg_enabled(void)
{
    /* Off by default. KITTY_TEST_WINPOS_DEBUG=1 traces to
     * %TEMP%\kitty_winpos.log. */
    static int cached = -1;
    if (cached < 0)
        cached = GetEnvironmentVariableA("KITTY_TEST_WINPOS_DEBUG", NULL, 0) ? 1 : 0;
    return cached;
}
static void kitty_winpos_dbg(const char *fmt, ...)
{
    if (!kitty_winpos_dbg_enabled()) return;
    char path[MAX_PATH];
    DWORD n = GetTempPathA(sizeof(path), path);
    if (!n || n >= sizeof(path) - 20) return;
    strcat(path, "kitty_winpos.log");
    FILE *fp = fopen(path, "a");
    if (!fp) return;
    SYSTEMTIME st; GetLocalTime(&st);
    fprintf(fp, "%02d:%02d:%02d.%03d ", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    va_list ap; va_start(ap, fmt); vfprintf(fp, fmt, ap); va_end(ap);
    fputc('\n', fp);
    fclose(fp);
}
static BOOL CALLBACK kitty_topo_logenum(HMONITOR hm, HDC dc, LPRECT rc, LPARAM lp)
{
    MONITORINFO mi; mi.cbSize = sizeof(mi);
    if (GetMonitorInfo(hm, &mi))
        kitty_winpos_dbg("  monitor rcMonitor=(%ld,%ld,%ld,%ld) rcWork=(%ld,%ld,%ld,%ld) primary=%d",
            mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right, mi.rcMonitor.bottom,
            mi.rcWork.left, mi.rcWork.top, mi.rcWork.right, mi.rcWork.bottom,
            (mi.dwFlags & MONITORINFOF_PRIMARY) ? 1 : 0);
    (void)dc; (void)rc; (void)lp;
    return TRUE;
}
static void kitty_winpos_dump_topo(const char *when)
{
    if (!kitty_winpos_dbg_enabled()) return;
    kitty_winpos_dbg("%s: monitor topology:", when);
    EnumDisplayMonitors(NULL, NULL, kitty_topo_logenum, 0);
}
#else
/* A release build: no trace. The arguments stay in a dead branch, so a
 * value computed only for the trace is still used and the compiler drops
 * the call with its texts. */
static inline void kitty_winpos_dbg_off(const char *fmt, ...) { (void)fmt; }
#define kitty_winpos_dbg(...) \
    do { if (0) kitty_winpos_dbg_off(__VA_ARGS__); } while (0)
#define kitty_winpos_dump_topo(when) ((void)(when))
#endif

/* KiTTY: everything a closing window has to persist, in ONE place - there are
 * five exit routes (four PostQuitMessage paths that never see WM_DESTROY, plus
 * WM_DESTROY itself), and each used to carry its own copy of the placement
 * save. A sixth route would have silently skipped it.
 *
 * Two independent per-session options:
 *   "Remember window position and size"  -> this session's entry for the current
 *                                  monitor layout (position + columns x rows);
 *                                  a window without a session of its own
 *                                  writes the SHARED entry instead.
 *   "Save settings on exit"     -> write this session back, including the
 *                                  window's current size and position.
 *
 * The settings save deliberately skips an unnamed session (an ad-hoc "type a
 * host and go" window has nothing to be saved into) and "Default Settings"
 * (rewriting the template from one window's final state is how every later
 * session inherits a stray change). CONF_width/height already track the live
 * terminal size - they are updated on every resize - so only the position and
 * the maximised state need filling in here. A window closed maximised saves
 * its NORMAL placement plus WindowState=1, so it re-opens maximised and
 * un-maximising returns it to where it was. */

/* Maximised now, or minimised from maximised (IsZoomed is false then). */
static bool kitty_window_maximised(HWND hwnd)
{
    WINDOWPLACEMENT wp;
    if (IsZoomed(hwnd)) return true;
    if (!IsIconic(hwnd)) return false;
    wp.length = sizeof(wp);
    return GetWindowPlacement(hwnd, &wp) &&
           (wp.flags & WPF_RESTORETOMAXIMIZED) != 0;
}

/* The terminal grid of the normal (not maximised) window. */
static void kitty_normal_grid(WinGuiSeat *wgs, int *cols, int *rows)
{
    if (wgs->was_zoomed && wgs->prev_cols > 0 && wgs->prev_rows > 0) {
        *cols = wgs->prev_cols;
        *rows = wgs->prev_rows;
    } else {
        *cols = wgs->term ? wgs->term->cols : conf_get_int(wgs->conf, CONF_width);
        *rows = wgs->term ? wgs->term->rows : conf_get_int(wgs->conf, CONF_height);
    }
}

/* WM_MOVE / WM_SIZE: keep the rectangle of the normal window. Windows has
 * already set the maximised or minimised state when those arrive for a
 * maximise or a minimise, so those rectangles are not taken. */
static void kitty_note_normal_rect(WinGuiSeat *wgs, HWND hwnd)
{
    RECT r;
    if (!wgs || !hwnd || IsZoomed(hwnd) || IsIconic(hwnd)) return;
    if (!GetWindowRect(hwnd, &r)) return;
    wgs->normal_rect = r;
    wgs->normal_rect_valid = true;
}

static void kitty_on_window_closing(WinGuiSeat *wgs, HWND hwnd)
{
    if (!wgs) return;
    if (!hwnd) hwnd = wgs->term_hwnd;

    /* the launcher's atoms and its notice, while this window is still up */
    kitty_window_leaving(hwnd);

    if (conf_get_bool(wgs->conf, CONF_remember_winpos))
        kitty_save_window_placement(wgs, hwnd);

    if (conf_get_bool(wgs->conf, CONF_saveonexit)) {
        const char *name = conf_get_str(wgs->conf, CONF_sessionname);
        if (name && *name && strcmp(name, "Default Settings") != 0) {
            char *err;
            bool maxed = hwnd && kitty_window_maximised(hwnd);
            if (hwnd && !IsIconic(hwnd) && !maxed) {
                RECT r;
                if (GetWindowRect(hwnd, &r)) {
                    conf_set_int(wgs->conf, CONF_xpos, (int)r.left);
                    conf_set_int(wgs->conf, CONF_ypos, (int)r.top);
                }
            } else if (maxed) {
                int cols, rows;
                if (wgs->normal_rect_valid) {
                    conf_set_int(wgs->conf, CONF_xpos, (int)wgs->normal_rect.left);
                    conf_set_int(wgs->conf, CONF_ypos, (int)wgs->normal_rect.top);
                }
                /* CONF_width/height followed the maximised grid */
                kitty_normal_grid(wgs, &cols, &rows);
                conf_set_int(wgs->conf, CONF_width, cols);
                conf_set_int(wgs->conf, CONF_height, rows);
            }
            conf_set_int(wgs->conf, CONF_windowstate, maxed ? 1 : 0);
            err = save_settings(name, wgs->conf);
            if (err) sfree(err);   /* closing: nowhere left to show it */
        }
    }
}

/* Save THIS window's top-left and terminal grid for the current monitor
 * layout (on close): into the session's own entry, or - for an unnamed
 * session and a window opened as "Default Settings" - into the SHARED
 * entry. A maximised window (also one minimised from maximised) saves its
 * normal placement with the maximised mark; one minimised from normal is not
 * remembered. "Default Settings" itself is never written. */
static void kitty_save_window_placement(WinGuiSeat *wgs, HWND hwnd)
{
    if (!wgs || !hwnd) return;
    if (KITTY_IS_EMBEDDED(hwnd)) { kitty_winpos_dbg("SAVE skipped: embedded"); return; }   /* #554 */
    bool maxed = kitty_window_maximised(hwnd);
    if (IsIconic(hwnd) && !maxed) { kitty_winpos_dbg("SAVE skipped: iconic"); return; }
    RECT r;
    if (maxed) {
        if (!wgs->normal_rect_valid) { kitty_winpos_dbg("SAVE skipped: maximised, no normal rect"); return; }
        r = wgs->normal_rect;
    } else if (!GetWindowRect(hwnd, &r)) { kitty_winpos_dbg("SAVE skipped: GetWindowRect failed"); return; }
    const char *name = conf_get_str(wgs->conf, CONF_sessionname);
    unsigned long layout = kitty_winpos_layout_hash();
    struct kitty_termpos pos;
    pos.left = (int)r.left;
    pos.top = (int)r.top;
    if (maxed)
        kitty_normal_grid(wgs, &pos.cols, &pos.rows);
    else {
        pos.cols = wgs->term ? wgs->term->cols : conf_get_int(wgs->conf, CONF_width);
        pos.rows = wgs->term ? wgs->term->rows : conf_get_int(wgs->conf, CONF_height);
    }
    pos.maximised = maxed ? 1 : 0;
    char keyname[64]; kitty_winpos_key(keyname, sizeof(keyname));
    kitty_winpos_dump_topo("SAVE");
    kitty_winpos_dbg("SAVE layout=%s session='%s' pos=(%d,%d) grid=%dx%d max=%d",
                     keyname, name ? name : "", pos.left, pos.top, pos.cols, pos.rows,
                     pos.maximised);
    int ok;
    if (kitty_winpos_is_shared_window(name))
        ok = kitty_winpos_shared_set(layout, &pos);
    else
        ok = kitty_winpos_session_set(name, layout, &pos);
    kitty_winpos_dbg("SAVE %s -> %s", kitty_winpos_is_shared_window(name) ? "shared" : "session",
                     ok ? "ok" : "FAILED");
}

/* True if the screen point (x,y) lies on some visible monitor, so we never
 * strand a window off-screen when the layout has changed since the save. */
static BOOL kitty_point_on_monitor(int x, int y)
{
    POINT pt; pt.x = x; pt.y = y;
    if (!p_MonitorFromPoint) return TRUE;   /* can't check -> allow */
    return p_MonitorFromPoint(pt, MONITOR_DEFAULTTONULL) != NULL;
}

/* The work area of the monitor nearest to (x,y). Returns 0 when the monitor
 * APIs are not there (a very old Windows), in which case nothing is clamped. */
static int kitty_nearest_work_area(int x, int y, RECT *work)
{
    POINT pt;
    HMONITOR mon;
    MONITORINFO mi;
    if (!p_MonitorFromPoint || !p_GetMonitorInfoA) return 0;
    pt.x = x; pt.y = y;
    mon = p_MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    if (!mon) return 0;
    mi.cbSize = sizeof(mi);
    if (!p_GetMonitorInfoA(mon, &mi)) return 0;
    *work = mi.rcWork;
    return 1;
}

/* The work area a window rectangle may fill: the work area widened by the
 * window's invisible resize border, the part of GetWindowRect outside the
 * frame Windows draws (DWMWA_EXTENDED_FRAME_BOUNDS). Windows 10 and 11 put
 * that border on the left, right and bottom, so a window snapped to a screen
 * edge reaches past the work area by it. Fitted without it, such a window
 * moved inward by the border on every restore: one snapped to the left half
 * of the screen came back to the right by it. Without DWM (Windows XP) the
 * work area stays as it is. */
static void kitty_fit_area(HWND hwnd, const RECT *work, RECT *area)
{
    typedef HRESULT (WINAPI *dwmattr_t)(HWND, DWORD, PVOID, DWORD);
    static dwmattr_t dwmattr;
    static bool dwmtried;
    RECT wr, fr;
    *area = *work;
    if (!dwmtried) {
        HMODULE dwm = LoadLibraryExA("dwmapi.dll", NULL,
                                     LOAD_LIBRARY_SEARCH_SYSTEM32);
        dwmtried = true;
        dwmattr = dwm ? (dwmattr_t)(void *)GetProcAddress(
                            dwm, "DwmGetWindowAttribute") : NULL;
    }
    if (!dwmattr || !GetWindowRect(hwnd, &wr) ||
        FAILED(dwmattr(hwnd, 9, &fr, sizeof(fr))))   /* DWMWA_EXTENDED_FRAME_BOUNDS */
        return;
    /* a frame inside the window rectangle, by a border width at most */
    if (fr.left < wr.left || fr.top < wr.top ||
        fr.right > wr.right || fr.bottom > wr.bottom ||
        fr.left - wr.left > 64 || fr.top - wr.top > 64 ||
        wr.right - fr.right > 64 || wr.bottom - fr.bottom > 64)
        return;
    area->left -= fr.left - wr.left;
    area->top -= fr.top - wr.top;
    area->right += wr.right - fr.right;
    area->bottom += wr.bottom - fr.bottom;
}

/* Move the top-left (*x,*y) so that a w x h window lies inside the work
 * area. A window too large for it keeps its left and top edges inside. */
static void kitty_fit_in_work(const RECT *work, int w, int h, int *x, int *y)
{
    if (w > 0 && *x + w > work->right)  *x = (int)work->right - w;
    if (h > 0 && *y + h > work->bottom) *y = (int)work->bottom - h;
    if (*x < work->left) *x = (int)work->left;
    if (*y < work->top)  *y = (int)work->top;
}

/* Restore this session's remembered placement for the current monitor
 * layout: position AND terminal size (columns x rows), the latter turned into
 * pixels with this window's font metrics. A session without an entry of its
 * own falls back once to the SHARED entry (which is also what an unnamed
 * session and a "Default Settings" window use). A placement is never applied
 * where the user cannot reach it: a top-left that is on no current monitor
 * is moved onto the nearest monitor's work area, and a grid larger than that
 * work area is reduced to fit. Returns 1 if a placement was applied; *maxed
 * is then set when the window was closed maximised. */
static int kitty_restore_window_placement(WinGuiSeat *wgs, bool *maxed)
{
    HWND hwnd = wgs ? wgs->term_hwnd : NULL;
    if (!hwnd) return 0;
    const char *name = conf_get_str(wgs->conf, CONF_sessionname);
    unsigned long layout = kitty_winpos_layout_hash();
    struct kitty_termpos pos;
    int found = 0;
    const char *from = "none";
    char keyname[64]; kitty_winpos_key(keyname, sizeof(keyname));
    kitty_winpos_dump_topo("RESTORE");
    if (!kitty_winpos_is_shared_window(name) &&
        kitty_winpos_session_get(name, layout, &pos)) {
        found = 1; from = "session";
    } else if (kitty_winpos_shared_get(layout, &pos)) {
        found = 1; from = "shared";
    }
    if (!found) {
        kitty_winpos_dbg("RESTORE layout=%s session='%s': no entry", keyname, name ? name : "");
        return 0;
    }
    kitty_winpos_dbg("RESTORE layout=%s from=%s pos=(%d,%d) grid=%dx%d max=%d",
                     keyname, from, pos.left, pos.top, pos.cols, pos.rows,
                     pos.maximised);

    RECT work, wr, cr;
    int have_work = kitty_nearest_work_area(pos.left + 8, pos.top + 8, &work);
    if (!have_work && !kitty_point_on_monitor(pos.left + 8, pos.top + 8)) {
        kitty_winpos_dbg("RESTORE skipped: top-left off-screen and no monitor API");
        return 0;
    }

    /* First onto that monitor, at the size the start-up gave the window. A
     * monitor with another DPI sends WM_DPICHANGED inside this call: the
     * fonts are made for that DPI and reset_window(3) resizes the window for
     * them. Only then do the pixels and the clamp below fit that monitor.
     * With the start-up monitor's metrics, a window coming from a 150 %
     * monitor was 1.5 times too large for a 100 % one: the clamp pushed it
     * up and to the left. It could also cut the grid. */
    UINT flags = SWP_NOZORDER | SWP_NOACTIVATE;
    if (have_work && GetWindowRect(hwnd, &wr)) {
        int x0 = pos.left, y0 = pos.top;
        kitty_fit_in_work(&work, (int)(wr.right - wr.left),
                          (int)(wr.bottom - wr.top), &x0, &y0);
        SetWindowPos(hwnd, NULL, x0, y0, 0, 0, flags | SWP_NOSIZE);
        /* the frame is rescaled with the DPI */
        if (GetWindowRect(hwnd, &wr) && GetClientRect(hwnd, &cr))
            set_extra_from_rects(wgs, &wr, &cr);
        /* and so is the invisible border */
        RECT area;
        kitty_fit_area(hwnd, &work, &area);
        kitty_winpos_dbg("RESTORE work (%ld,%ld,%ld,%ld), with the border (%ld,%ld,%ld,%ld)",
                         work.left, work.top, work.right, work.bottom,
                         area.left, area.top, area.right, area.bottom);
        work = area;
        kitty_winpos_dbg("RESTORE moved to (%d,%d) first, font %dx%d extra %dx%d",
                         x0, y0, wgs->font_width, wgs->font_height,
                         wgs->extra_width, wgs->extra_height);
    }

    /* Pixels for the grid, with the metrics of the monitor it is on now. */
    int w = 0, h = 0;
    int cols = pos.cols, rows = pos.rows;
    if (cols > 0 && rows > 0 && wgs->font_width > 0 && wgs->font_height > 0) {
        if (have_work) {
            int maxc = ((work.right - work.left) - wgs->extra_width) / wgs->font_width;
            int maxr = ((work.bottom - work.top) - wgs->extra_height) / wgs->font_height;
            if (maxc >= 1 && cols > maxc) cols = maxc;
            if (maxr >= 1 && rows > maxr) rows = maxr;
        }
        w = wgs->extra_width + wgs->font_width * cols;
        h = wgs->extra_height + wgs->font_height * rows;
    } else {
        /* Position only (an entry written by an earlier version): keep this
         * window's current size for the clamp. */
        if (GetWindowRect(hwnd, &wr)) {
            w = (int)(wr.right - wr.left);
            h = (int)(wr.bottom - wr.top);
        }
    }

    /* Onto the nearest monitor, fully inside its work area where the size
     * allows (the left and top edges win when it does not). */
    int x = pos.left, y = pos.top;
    if (have_work)
        kitty_fit_in_work(&work, w, h, &x, &y);

    /* Applying a size triggers WM_SIZE, which snaps the terminal grid to the
     * client area. Position only when the grid is not known. */
    if (pos.cols <= 0 || pos.rows <= 0) { w = 0; h = 0; flags |= SWP_NOSIZE; }
    int ok = SetWindowPos(hwnd, NULL, x, y, w, h, flags) ? 1 : 0;
    kitty_winpos_dbg("RESTORE SetWindowPos(%d,%d,%dx%d grid=%dx%d) -> %d",
                     x, y, w, h, cols, rows, ok);
    if (ok) *maxed = pos.maximised != 0;
    return ok;
}

/* Drag a pinned top-left back onto a visible monitor. A fixed position is typed
 * by hand (or comes from -xpos/-ypos, or from a session saved on a machine with
 * other screens), so it can easily name a spot that no longer exists - and a
 * window placed there is gone as far as the user is concerned. Nudged onto the
 * nearest monitor's work area instead, keeping the window fully on screen where
 * its size allows. */
static void kitty_clamp_pin_to_visible(HWND hwnd, int *x, int *y)
{
    POINT pt;
    HMONITOR mon;
    MONITORINFO mi;
    RECT wr;
    int w = 0, h = 0;

    if (kitty_point_on_monitor(*x + 8, *y + 8)) return;   /* already visible */
    if (!p_MonitorFromPoint || !p_GetMonitorInfoA) return;

    pt.x = *x; pt.y = *y;
    mon = p_MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    if (!mon) return;
    mi.cbSize = sizeof(mi);
    if (!p_GetMonitorInfoA(mon, &mi)) return;

    if (hwnd && GetWindowRect(hwnd, &wr)) {
        w = (int)(wr.right - wr.left);
        h = (int)(wr.bottom - wr.top);
    }
    RECT area;
    kitty_fit_area(hwnd, &mi.rcWork, &area);
    kitty_fit_in_work(&area, w, h, x, y);
    kitty_winpos_dbg("APPLY pin was off-screen, clamped to (%d,%d)", *x, *y);
}

/* Move THIS seat's window.
 *
 * A FIXED position (Window > Appearance: "Open the window at a fixed position"
 * + Top/Left) wins, because it is an explicit instruction - the user typed
 * coordinates, or passed -xpos/-ypos - while "remember window position" is a
 * convenience that follows the window around. If the pinned spot is not on any
 * current monitor it is clamped onto the nearest one rather than obeyed.
 *
 * The precedence used to be the other way round, and had to be: nothing
 * consulted the enabling checkbox, so a session whose stored TermXPos/TermYPos
 * happened to be (0,0) looked like an explicit pin and was forced to the screen
 * corner. Now that CONF_set_windowpos actually gates the pin, "no pin" and
 * "pinned at the corner" are distinguishable and the natural order works.
 *
 * Returns true when the remembered placement was closed maximised: the
 * caller shows the window maximised over it. */
bool kitty_apply_window_pos(WinGuiSeat *wgs)
{
    bool maxed = false;
    if (!wgs || !wgs->term_hwnd) return false;
    if (KITTY_EMBEDDED()) { kitty_winpos_dbg("APPLY skipped: embedded"); return false; }   /* #554 */
    int x = conf_get_int(wgs->conf, CONF_xpos);
    int y = conf_get_int(wgs->conf, CONF_ypos);
    int remember = conf_get_bool(wgs->conf, CONF_remember_winpos);
    int pinned = conf_get_bool(wgs->conf, CONF_set_windowpos);
    kitty_winpos_dbg("APPLY xpos=%d ypos=%d pinned=%d remember=%d",
                     x, y, pinned, remember);

    /* Negative coordinates are valid: a monitor left of or above the main
     * one has them. -1,-1 is the default of both, a position never typed. */
    if (pinned && !(x == -1 && y == -1)) {
        int px = x, py = y;
        RECT wr;
        kitty_clamp_pin_to_visible(wgs->term_hwnd, &x, &y);
        SetWindowPos(wgs->term_hwnd, NULL, x, y, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        /* On a monitor with another DPI, WM_DPICHANGED ran inside that call:
         * reset_window(3) resized the window and centred it on the rectangle
         * Windows suggested. The top-left goes back to the pin, clamped with
         * the size the window has now. */
        x = px; y = py;
        kitty_clamp_pin_to_visible(wgs->term_hwnd, &x, &y);
        if (GetWindowRect(wgs->term_hwnd, &wr) && (wr.left != x || wr.top != y))
            SetWindowPos(wgs->term_hwnd, NULL, x, y, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        kitty_winpos_dbg("APPLY pinned CONF pos (%d,%d) set", x, y);
        return false;
    }
    if (remember && kitty_restore_window_placement(wgs, &maxed)) {
        kitty_winpos_dbg("APPLY restored remembered position, maximised=%d", maxed);
        return maxed;
    }
    return false;
}
#endif
