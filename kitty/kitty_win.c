/*
 * kitty_win.c - the Win32 glue that stays with the terminal window:
 *   - the auto-login password consent,
 *   - inline terminal messages: the session comment and connection errors,
 *   - terminal system-menu actions, the config-box respawn and the
 *     window-title placeholder window,
 *   - the missing-optional-features report and the unverified-agent notice,
 *   - the application-wide theme and check-for-updates settings.
 * The file and folder pickers, printing, the clipboard and process launching
 * are in kitty_winutil.c, the themed boxes in kitty_dlgbox.c, the in-app
 * updater in kitty_updater.c.
 */
#include "kitty_win.h"
#include "kitty_authenticode.h"   /* shared Authenticode trust + CN gate */
#include "kitty_agentcheck.h"     /* which program answers our agent requests */
#include "kitty_notice.h"          /* near-the-clock warning window */
#include "kitty_rc_additions.h"   /* IDD_UPDATEBOX, IDC_UPD_TEXT, IDC_UPD_UPDATE */
#include "kitty_theme.h"           /* the app-wide colour theme */
#include "../windows/putty-rc.h"   /* -demo-templates: the shared dialog ids */
#include "kitty_oldwin.h"   /* APIs newer than the oldest Windows we load on */
#include "kitty_text.h"     /* shared captions */
#include "kitty_selfstart.h"   /* kitty.exe starting kitty.exe: the file identity check */
#include "kitty_inikeys.h"  /* KI_*: the kitty.ini key names */
#include "kitty_algbaseline.h"   /* the algorithm baseline hook */
#include <wininet.h>   /* CheckVersionFromWebSite: GitHub releases query */
#include <wintrust.h>  /* in-app updater: Authenticode trust verification */
#include <softpub.h>   /* WINTRUST_ACTION_GENERIC_VERIFY_V2 */
#include <msi.h>       /* in-app updater: install-type detection by UpgradeCode */
#include "kitty_gui.h"
#include "kitty.h"
#include "kitty_params.h"
#include "kitty_storage.h"
#include "kitty_auxpos.h"
#include "kitty_winutil.h"   /* debug_logevent */
#include "kitty_winevent.h"  /* 902 missing-features */
#include "kitty_dlgbox.h"    /* the themed boxes, kitty_dialog_icon */

/* KiTTY auto-login password consent. Shown the first time the user sets an
 * auto-login password in the configuration dialog (NOT at login time, so the
 * auto-login the user configured is never interrupted). Returns nonzero if the
 * user agrees to store the (reversibly-encrypted) password. */
/* windows/dialog.c: the window a modal raised from the configuration
 * box belongs on. kitty_win.c does not include dialog.h. */
HWND kitty_cfg_modal_owner(void);

int kitty_autopw_warn( void ) {
	int r = kitty_message_box( kitty_cfg_modal_owner(),
		KT_WIN_AUTOPW_WARN,
		KT_CAP_AUTOPW,
		MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2 ) ;
	return (r == IDYES) ;
}

/*
 * Shared renderer for the non-modal connection-error paths in
 * windows/window.c win_seat_connection_fatal / win_seat_nonfatal (cf.
 * upstream cyd01/KiTTY #548): print the error INLINE in the terminal --
 * red "Fatal Error" or yellow "Error" label, default-coloured detail --
 * instead of a modal box that traps the window.  Newlines are normalised
 * to CRLF so the message doesn't staircase down the terminal; for fatal
 * errors a trailing empty quoted description (servers often send
 * '...: ""') is trimmed.  The caller keeps the seat-side consequences
 * (mouse pointer, session close / titlebar marker).
 */
/* KiTTY: the session's Comment, framed, at the clean top of the session -
 * printed BEFORE the connection is started (windows/window.c, just ahead of
 * start_backend), so a note about the session is there at once and is on
 * screen even when the connection never comes up. Only when the Comment
 * panel's "Notify the user at login" is on and there is a note. */
void kitty_print_session_comment(Terminal *term, Conf *conf)
{
    const char *c = conf ? conf_get_str(conf, CONF_comment) : NULL;
    char *body, *line;
    size_t bl = 0;
    const char *p;
    if (!term || !c || !c[0] || !conf_get_bool(conf, CONF_comment_notify))
        return;
    body = snewn(strlen(c) * 2 + 1, char);
    for (p = c; *p; p++) {
        if (*p == '\r') continue;
        else if (*p == '\n') { body[bl++] = '\r'; body[bl++] = '\n'; }
        else body[bl++] = *p;
    }
    body[bl] = 0;
    line = dupprintf(
        KT_WIN_SESSION_NOTE_FRAME, body);
    term_data(term, line, strlen(line));
    sfree(line);
    sfree(body);
}

/* KiTTY: a saved session of the folder store opened while other files decode
 * to its name (old KiTTY's "srv%20web.ktx" beside "srv web.ktx"): which file
 * was opened and which are not used - in the Event Log, one line each, and as
 * one yellow NOTE line in the terminal. Printed with the Comment, once per
 * window, never on a reconnect. The list shows the other files as red rows. */
void kitty_report_session_twins(Terminal *term, Conf *conf)
{
    const char *name = conf ? conf_get_str(conf, CONF_sessionname) : NULL;
    char **others, *reached = NULL;
    int n = 0, i;
    if (!store_is_file() || !name || !*name)
        return;
    others = ksf_session_others(name, &reached, &n);
    if (n > 0 && reached) {
        strbuf *list = strbuf_new();
        char *which, *line;
        for (i = 0; i < n; i++) {
            debug_logevent(KT_WIN_SESSION_TWIN_LOG, name, reached, others[i]);
            if (i)
                put_dataz(list, ", ");
            put_dataz(list, others[i]);
        }
        which = dupprintf(n == 1 ? KT_WIN_SESSION_TWIN_ONE : KT_WIN_SESSION_TWIN_MANY,
                          list->s);
        line = dupprintf(KT_WIN_SESSION_TWIN_LINE, name, reached, which);
        if (term)
            term_data(term, line, strlen(line));
        sfree(line);
        sfree(which);
        strbuf_free(list);
    }
    for (i = 0; i < n; i++)
        sfree(others[i]);
    sfree(others);
    sfree(reached);
}

void kitty_term_print_inline_error(Terminal *term, const char *msg, int fatal)
{
    size_t mlen = msg ? strlen(msg) : 0;
    char *body = snewn(mlen * 2 + 1, char);
    size_t bl = 0;
    const char *p;
    char *line;
    for (p = msg ? msg : ""; *p; p++) {
        if (*p == '\r') continue;
        else if (*p == '\n') { body[bl++] = '\r'; body[bl++] = '\n'; }
        else body[bl++] = *p;
    }
    body[bl] = 0;
    if (fatal && bl >= 2 && body[bl-1] == '"' && body[bl-2] == '"') {
        bl -= 2;
        while (bl > 0 && (body[bl-1] == ' ' || body[bl-1] == ':' ||
                          body[bl-1] == '\r' || body[bl-1] == '\n')) bl--;
        body[bl] = 0;
    }
    line = dupprintf("\r\n\x1b[1;3%cm%s %s:\x1b[0m %s\r\n",
                     fatal ? '1' : '3', appname,
                     fatal ? KT_WIN_FATAL_ERROR : KT_CAP_ERROR, body);
    term_data(term, line, strlen(line));
    sfree(line);
    sfree(body);
}


/* ---- System-menu command handlers (KiTTY) --------------------------------
 * Bodies of a few WM_COMMAND cases in windows/window.c that manipulate only
 * the Win32 window and the session Conf (no window.c statics), lifted here so
 * the WndProc dispatch stays a thin one-line call per case and the upstream
 * file keeps a smaller diff. Cases that touch window.c internals (e.g. the
 * terminal resize path via reset_window) deliberately stay inline there. */


/* IDM_TRANSPARUP / IDM_TRANSPARDOWN: step the layered-window transparency.
 * Refuses on both opt-outs. -1 used to be clamped to 0 and stepped from there,
 * which let the menu undo a setting the keyboard already respected. */
void kitty_menu_adjust_transparency(HWND term_hwnd, Conf *conf, int up)
{
    int t = conf_get_int(conf, CONF_transparencynumber);
    if (!GetTransparencyFlag() || t < 0) return;
    t += up ? 10 : -10;
    if (t < 0) t = 0;
    if (t > 254) t = 254;
    conf_set_int(conf, CONF_transparencynumber, t);
    {
        /* a Direct2D window not layered at creation stays as it is
         * (window.c); the new level applies to the next window */
        bool kitty_window_may_layer(HWND);   /* window.c */
        if (!kitty_window_may_layer(term_hwnd)) return;
    }
    SetWindowLongPtr(term_hwnd, GWL_EXSTYLE,
        GetWindowLongPtr(term_hwnd, GWL_EXSTYLE) | WS_EX_LAYERED);
    SetLayeredWindowAttributes(term_hwnd, 0, (BYTE)(255 - t), LWA_ALPHA);
}

/* Position of a DIRECT child of this menu, or -1. Deliberately not
 * GetMenuState/MF_BYCOMMAND: those search submenus, so for the system
 * menu they answer about the Window submenu inside it - which meant the edits
 * landed one menu deeper than the position checks around them. */
static int kitty_menu_pos_of(HMENU menu, UINT id)
{
    int n = GetMenuItemCount(menu), i;
    for (i = 0; i < n; i++)
        if (GetMenuItemID(menu, i) == id)
            return i;
    return -1;
}

/* Add or remove the two transparency entries so the menu matches the session.
 * Called for every popup that opens; the anchor item (Font Up) identifies the
 * Window submenu, and being a DIRECT child is the test, so the system menu
 * that merely contains that submenu is left alone. IDs are passed in rather
 * than included, to keep the IDM_ table in one place. */
void kitty_sync_transparency_menu(HMENU menu, Conf *conf, UINT id_up,
                                  UINT id_down, UINT id_anchor)
{
    MENUITEMINFO mii;
    int anchor;
    bool want, have;

    if (!menu)
        return;
    anchor = kitty_menu_pos_of(menu, id_anchor);
    if (anchor < 0)
        return;                         /* not the Window submenu itself */

    want = GetTransparencyFlag() &&
        conf_get_int(conf, CONF_transparencynumber) != -1;
    have = kitty_menu_pos_of(menu, id_up) >= 0;
    if (want == have)
        return;

    if (!want) {
        DeleteMenu(menu, id_up, MF_BYCOMMAND);
        DeleteMenu(menu, id_down, MF_BYCOMMAND);
        /* The pair was followed by a separator, i.e. the item just before the
         * anchor. Found relative to the anchor rather than assumed at the top,
         * so it stays right if the submenu is reordered later. */
        anchor = kitty_menu_pos_of(menu, id_anchor);
        if (anchor > 0) {
            memset(&mii, 0, sizeof(mii));
            mii.cbSize = sizeof(mii);
            mii.fMask = MIIM_FTYPE;
            if (GetMenuItemInfo(menu, anchor - 1, TRUE, &mii) &&
                (mii.fType & MFT_SEPARATOR))
                DeleteMenu(menu, anchor - 1, MF_BYPOSITION);
        }
    } else {
        /* each insert goes before the anchor, which shifts down by one */
        InsertMenu(menu, anchor, MF_BYPOSITION, id_up, KT_SYSMENU_TRANSPARENCY_UP);
        InsertMenu(menu, anchor + 1, MF_BYPOSITION, id_down, KT_SYSMENU_TRANSPARENCY_DOWN);
        InsertMenu(menu, anchor + 2, MF_BYPOSITION | MF_SEPARATOR, 0, NULL);
    }
}

/* IDM_VISIBLE: toggle always-on-top. */
void kitty_menu_toggle_alwaysontop(HWND term_hwnd, Conf *conf)
{
    bool on = !conf_get_bool(conf, CONF_alwaysontop);
    conf_set_bool(conf, CONF_alwaysontop, on);
    SetWindowPos(term_hwnd, on ? HWND_TOPMOST : HWND_NOTOPMOST,
                 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    kitty_refresh_title();   /* keep the (ONTOP) title marker in sync */
}

/* [ConfigBox] noexit=yes: launch a fresh instance of ourselves with no
 * arguments, i.e. the configuration box, so closing a session lands the user
 * back in the session picker. Called from WinMain's exit path. */
void kitty_respawn_config_box(void)
{
    /* the program's own path whole: a cut one started whatever program
     * that shorter path named */
    char *module = kitty_module_path_dup(NULL), *cmd;
    STARTUPINFO si;
    PROCESS_INFORMATION pi;
    if (!module) return;
    cmd = dupprintf("\"%s\"", module);
    sfree(module);
    ZeroMemory(&si, sizeof(si));
    si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    HANDLE hold;
    BOOL ok = kitty_selfstart_check(NULL, cmd, &hold) &&
              CreateProcess(NULL, cmd, NULL, NULL, FALSE, 0, NULL, NULL,
                            &si, &pi);
    kitty_selfstart_release(hold);
    if (ok) {
        /* let the new config box take the foreground despite us being the
         * dying foreground process (same dance as RunCommand) */
        AllowSetForegroundWindow(pi.dwProcessId);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    sfree(cmd);
}

/* IDM_REPOS: move the window to x,y (clamped to >=1), remembering it in conf. */
void kitty_menu_reposition(HWND term_hwnd, Conf *conf, int x, int y)
{
    if (x < 1) x = 1;
    if (y < 1) y = 1;
    conf_set_int(conf, CONF_xpos, x);
    conf_set_int(conf, CONF_ypos, y);
    SetWindowPos(term_hwnd, 0, x, y, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE);
}

/* ---- Window-title placeholder reference (config box, Window > Behaviour) ----
 *
 * The placeholders KiTTY expands in a window title. Classic KiTTY listed them
 * as eight static lines squeezed into the panel; this is a modeless window, so
 * the list stays readable WHILE the title is being typed, and each entry can be
 * copied instead of retyped from memory. Keep in step with
 * kitty_expand_wintitle() and docs/window-title-placeholders.md.
 *
 * The codes carry two '%' because that is what goes into the field: a title is
 * run through a printf-style expansion first, so the clipboard has to hand over
 * exactly what must be pasted. */
static const struct { const char *code, *desc; } kitty_title_vars[] = {
    { "%%h", KT_WIN_TITLEVAR_H },
    { "%%s", KT_WIN_TITLEVAR_S },
    { "%%u", KT_WIN_TITLEVAR_U },
    { "%%p", KT_WIN_TITLEVAR_P },
    { "%%P", KT_WIN_TITLEVAR_PROTO },
    { "%%f", KT_WIN_TITLEVAR_F },
    { "%%l", KT_WIN_TITLEVAR_L },
    { "%%d", KT_WIN_TITLEVAR_D },
};

static HWND kitty_titlevars_dlg = NULL;

/* kitty_auxpos.c - shared aux-window placement/memory, as used by the About
 * boxes and the /help window. */

/* Put the selected placeholder - the code alone, not its description - on the
 * clipboard. */
static void kitty_titlevars_copy(HWND hwnd)
{
    int sel = (int)SendDlgItemMessage(hwnd, IDC_TITLEVARS_LIST, LB_GETCURSEL, 0, 0);
    HGLOBAL h;
    char *p;
    size_t n;
    if (sel < 0 || sel >= (int)lenof(kitty_title_vars)) { MessageBeep(0); return; }
    n = strlen(kitty_title_vars[sel].code) + 1;
    h = GlobalAlloc(GMEM_MOVEABLE, n);
    if (!h) return;
    p = (char *)GlobalLock(h);
    if (!p) { GlobalFree(h); return; }
    memcpy(p, kitty_title_vars[sel].code, n);
    GlobalUnlock(h);
    if (OpenClipboard(hwnd)) {
        EmptyClipboard();
        SetClipboardData(CF_TEXT, h);   /* the clipboard owns it now */
        CloseClipboard();
    } else {
        GlobalFree(h);
    }
}

static INT_PTR CALLBACK TitleVarsProc(HWND hwnd, UINT msg,
                                      WPARAM wParam, LPARAM lParam)
{
    (void)lParam;
    switch (msg) {
      case WM_INITDIALOG: {
        size_t i;
        char line[160];
        for (i = 0; i < lenof(kitty_title_vars); i++) {
            snprintf(line, sizeof(line), "%-6s %s",
                     kitty_title_vars[i].code, kitty_title_vars[i].desc);
            SendDlgItemMessage(hwnd, IDC_TITLEVARS_LIST, LB_ADDSTRING,
                               0, (LPARAM)line);
        }
        SendDlgItemMessage(hwnd, IDC_TITLEVARS_LIST, LB_SETCURSEL, 0, 0);
        /* The window wears the icon of whatever raised it, like every other
         * KiTTY window - it had none, which also left a blank in the
         * taskbar. */
        kitty_dialog_icon(hwnd, NULL);
        kitty_auxpos_apply(hwnd, KR_DLGPOS_TITLEVARS, GetWindow(hwnd, GW_OWNER), 1);
        return 1;
      }
      case WM_COMMAND:
        switch (LOWORD(wParam)) {
          case IDC_TITLEVARS_COPY:
            kitty_titlevars_copy(hwnd);
            return 1;
          case IDC_TITLEVARS_LIST:
            if (HIWORD(wParam) == LBN_DBLCLK) { kitty_titlevars_copy(hwnd); return 1; }
            return 0;
          case IDOK: case IDCANCEL:
            DestroyWindow(hwnd);
            return 1;
        }
        return 0;
      case WM_CLOSE:
        DestroyWindow(hwnd);
        return 1;
      case WM_DESTROY:
        kitty_auxpos_save(hwnd, KR_DLGPOS_TITLEVARS);
        ShinyRemoveAuxDialog(hwnd);
        kitty_titlevars_dlg = NULL;
        return 0;
    }
    return 0;
}

/* Open (or re-focus) the placeholder list. Modeless, and registered as an aux
 * dialog so it keeps its keyboard handling while the modal configuration box is
 * up - the whole point being that it can sit beside the field being edited. */
void kitty_show_title_placeholders(HWND owner)
{
    if (kitty_titlevars_dlg && IsWindow(kitty_titlevars_dlg)) {
        SetForegroundWindow(kitty_titlevars_dlg);
        return;
    }
    kitty_titlevars_dlg = CreateDialog(hinst, MAKEINTRESOURCE(IDD_TITLEVARS),
                                       owner, TitleVarsProc);
    if (kitty_titlevars_dlg) {
        ShinyAddAuxDialog(kitty_titlevars_dlg);
        ShowWindow(kitty_titlevars_dlg, SW_SHOW);
        SetForegroundWindow(kitty_titlevars_dlg);
    }
}

/* IDM_HYPERLINKTOGGLE: flip runtime URL detection and sync the menu check. */
void kitty_menu_toggle_hyperlink(HWND hwnd)
{
    int GetHyperlinkFlag(void);
    void SetHyperlinkFlag(int flag);
    int nf = !GetHyperlinkFlag();
    SetHyperlinkFlag(nf);
    CheckMenuItem(GetSystemMenu(hwnd, FALSE), IDM_HYPERLINKTOGGLE,
                  MF_BYCOMMAND | (nf ? MF_CHECKED : MF_UNCHECKED));
}


/* ------------------------------------------------------------------ *
 * KiTTY: client-side serving-agent verification (security pass #3).
 *
 * When kitty.exe has the SSH agent list or sign, SOMETHING answers on
 * our agent pipe / Pageant window. This confirms that something is a
 * genuine, our-publisher-signed KiTTY/kageant, and warns once if not - a
 * hostile program that grabbed the pipe/window would otherwise see every
 * key operation this session performs.
 *
 * Fail-quiet and best-effort: only a SIGNED (release) kitty.exe can
 * honestly demand a signed agent, so an unsigned dev build reports nothing;
 * an unreadable server process reports nothing. Never blocks the query - the
 * answer is already in hand when this runs. Configurable off via
 * [KiTTY] verifyagent=no.
 * ------------------------------------------------------------------ */

/* ------------------------------------------------------------------
 * What this Windows could not do.
 *
 * Every optional API KiTTY resolves at runtime is recorded with the feature
 * it powers (kitty_oldwin.c). On a Windows old enough to lack some of them
 * those features simply never happen - and "it did nothing" is the worst way
 * to learn that dark mode, or Windows Hello, is missing because of the
 * operating system rather than because of a setting.
 *
 * So it is reported twice: in full in the Event Log, where someone diagnosing
 * looks, and as ONE line in the terminal, where someone who is not
 * diagnosing will actually see it. The line is switched off with
 * [KiTTY] warnmissingfeatures=no - a fact about the machine does not change,
 * so whoever has read it once can switch it off.
 *
 * Once per process, which is once per terminal window, and never again on a
 * reconnect - unlike start_backend, which runs for every reconnect too.
 * ------------------------------------------------------------------ */
void kitty_report_missing_features(Terminal *term)
{
    static int done = 0;
    char *full, *brief, cfg[16];

    if (done)
        return;
    done = 1;

    full = kitty_oldwin_degraded();
    if (!full)
        return;                        /* this Windows has everything */

    /* The Event Log gets it whole, and gets it whatever the setting is:
     * switching the notice off is about not being interrupted, not about
     * hiding the answer from whoever goes looking for it. The session's
     * Event Log, and Windows' as event 902 (kitty_wev_missing_features,
     * once per process: a process that showed another window first has
     * written it then). */
    debug_logevent("%s", full);
    kitty_wev_missing_features();
    brief = kitty_oldwin_degraded_brief();
    sfree(full);

    if (ReadParameterN(KI_SECTION_KITTY, KI_WARNMISSINGFEATURES, cfg, sizeof(cfg)) &&
        !stricmp(cfg, "no")) {
        sfree(brief);
        return;
    }

    if (brief && term) {
        /* Yellow "NOTE:" with the body in the terminal's own colours - the
         * shape of the post-quantum advisory, one step below its red, because
         * this is information rather than a warning. */
        char *line = dupprintf(
            KT_WIN_MISSING_FEATURES_LINE, brief);
        term_data(term, line, strlen(line));
        sfree(line);
    }
    sfree(brief);
}

/* The agent check's notice, on the UI thread (directly from the check, or
 * through WM_KITTY_AGENT_CHECKED). `verdict` is KITTY_AGENT_UNVERIFIED with
 * the program's full path, or KITTY_AGENT_UNINSPECTED with the process and
 * Windows' error. `what` is freed here. */
void kitty_agent_unverified_notice(int verdict, char *what)
{
    /* Show WHO reports it (this terminal, not the agent) before showing
     * what was found - an anonymous amber box reads as "my key is
     * compromised" and confuses more than it warns. And state
     * what is actually at stake: the program SERVES the keys, so it can
     * see and sign with them - that is not the same as "your key
     * material leaked", which the first wording implied. Clicking the
     * notice lands on the setting that turns the warning off, for
     * people who run another agent on purpose. */
    HWND GetMainHwnd(void);
    char *msg = dupprintf(verdict == KITTY_AGENT_UNINSPECTED ?
                          KT_WIN_AGENT_UNINSPECTED : KT_WIN_AGENT_UNVERIFIED,
                          what);
    kitty_notice_show(KT_CAP_AGENT_UNVERIFIED, msg,
                      RGB(190, 110, 0), GetNoticeSeconds(),
                      GetMainHwnd(), WM_KITTY_AGENT_UNVERIFIED);
    sfree(msg);
    sfree(what);
}

/*
 * The agent check ([KiTTY] verifyagent), BEFORE the first request leaves:
 * agent-client.c calls the hook with the answering process's id, on the pipe
 * and on window messages alike. kitty_agentcheck_judge verifies that
 * program's signature cache-only (kitty_authenticode_verify_offline: no
 * revocation lookup, so no machine waits on a CRL server here) - a few tens
 * of milliseconds once per agent process. A worker thread used to do this after the
 * answer was in. The verdict is a notice, never a refusal: the request goes
 * on. On the window's own thread the notice is shown at once, so it stands
 * before a window-message request (SendMessage waits) gets its answer.
 */
static void kitty_agent_serving_check(unsigned long server_pid, int transport)
{
    char cfg[16];
    char *what = NULL;
    unsigned long err;
    int verdict;
    HWND GetMainHwnd(void);
    HWND main;

    /* Called once per agent process (agent-client.c): again when another
     * process serves the agent later in this run. Opt-out: */
    if (ReadParameterN(KI_SECTION_KITTY, KI_VERIFYAGENT, cfg, sizeof(cfg)) && !stricmp(cfg, "no"))
        return;

    verdict = kitty_agentcheck_judge(server_pid, transport, &what, &err);
    if (verdict == KITTY_AGENT_VERIFIED)
        return;
    if (verdict == KITTY_AGENT_TRUSTED) {
        /* an administrator's entry: a line, no notice (record 228) */
        debug_logevent(KT_WIN_AGENT_LOG_TRUSTED, what,
                       transport == KITTY_AGENT_TRANSPORT_WMCOPYDATA ?
                       KT_AGENT_OVER_WINDOW : transport ==
                       KITTY_AGENT_TRANSPORT_PIPE_WINDOWOWNER ?
                       KT_AGENT_OVER_PIPE_WINDOWOWNER : KT_AGENT_OVER_PIPE);
        sfree(what);
        return;
    }
    /* the Terminal Window's Event Log here. The judge writes the Windows
     * Event Log record (226, 227). */
    debug_logevent(verdict == KITTY_AGENT_UNINSPECTED ?
                   KT_WIN_AGENT_LOG_UNINSPECTED : KT_WIN_AGENT_LOG_UNVERIFIED,
                   what, transport == KITTY_AGENT_TRANSPORT_WMCOPYDATA ?
                   KT_AGENT_OVER_WINDOW : transport ==
                   KITTY_AGENT_TRANSPORT_PIPE_WINDOWOWNER ?
                   KT_AGENT_OVER_PIPE_WINDOWOWNER : KT_AGENT_OVER_PIPE);
    main = GetMainHwnd();
    if (main && GetWindowThreadProcessId(main, NULL) == GetCurrentThreadId())
        kitty_agent_unverified_notice(verdict, what);
    else if (!main || !PostMessage(main, WM_KITTY_AGENT_CHECKED,
                                   (WPARAM)verdict, (LPARAM)what))
        sfree(what);
}

/* [KiTTY] agentpipewait: seconds to wait for a busy agent pipe (agent-client.c
 * agent_pipe_open), 0-60, 5 when unset or not a number. A policy holds it
 * through ReadParameterN like every global key. */
static int kitty_agent_pipe_wait(void)
{
    char cfg[16];
    char *end;
    long v;
    if (!ReadParameterN(KI_SECTION_KITTY, KI_AGENTPIPEWAIT, cfg, sizeof(cfg)) || !cfg[0])
        return 5;
    v = strtol(cfg, &end, 10);
    if (*end || v < 0)
        return 5;
    return v > 60 ? 60 : (int)v;
}

/* No pipe instance came free in that time: one line in the Terminal
 * Window's Event Log, a notable one (kitty_evclass.c), so the window shows
 * it - the request fails there and no other line reports the cause. */
static void kitty_agent_pipe_busy(unsigned seconds)
{
    debug_logevent(KT_WIN_AGENT_PIPE_BUSY_FMT, seconds);
}

/* ssh/transport2.c (declared in ssh.h, which this file does not include) */
extern bool ssh_pq_warning_ansi;
extern bool ssh_weak_split_hint_to_stderr;
extern bool (*ssh_weakcrypto_refuse_hook)(void);
extern bool (*ssh_hostkey_migration_hook)(void);

/* [KiTTY] hostkeymigration: on unless the value is no. A policy holds it
 * through ReadParameterN. Read at each connection. */
static bool kitty_hostkey_migration(void)
{
    char cfg[16];
    return !ReadParameterN(KI_SECTION_KITTY, KI_HOSTKEYMIGRATION, cfg, sizeof(cfg)) ||
           stricmp(cfg, "no") != 0;
}

/* [KiTTY] cryptobaseline and the baseline's lists (kitty_algbaseline.h).
 * A policy holds them through ReadParameterN / ReadParameterDup. Read at
 * each connection and when the configuration window opens. */
static bool kitty_algbaseline_read(int key, int *out, int n)
{
    char cfg[16];
    const char *name;
    char *v;

    (void)n;
    if (!ReadParameterN(KI_SECTION_KITTY, KI_CRYPTOBASELINE, cfg, sizeof(cfg)) ||
        stricmp(cfg, "yes") != 0)
        return false;
    name = key == CONF_ssh_cipherlist ? KI_BASELINECIPHER :
           key == CONF_ssh_maclist ? KI_BASELINEMAC :
           key == CONF_ssh_kexlist ? KI_BASELINEKEX : KI_BASELINEHOSTKEY;
    /* store-pairs: read param KiTTY KI_BASELINECIPHER,KI_BASELINEMAC,KI_BASELINEKEX,KI_BASELINEHOSTKEY - the baseline's lists, by list */
    v = ReadParameterDup(KI_SECTION_KITTY, name);
    kitty_alglist_parse(key, v, out);
    sfree(v);
    return true;
}

/* [KiTTY] weakcrypto: refuse ends a connection that would prompt for an
 * algorithm below the "warn below here" entry (ssh/transport2.c). A policy
 * holds it through ReadParameterN. Read at each prompt, so a change applies to
 * the next connection. */
static bool kitty_weakcrypto_refuse(void)
{
    char cfg[16];
    return ReadParameterN(KI_SECTION_KITTY, KI_WEAKCRYPTO, cfg, sizeof(cfg)) &&
           stricmp(cfg, "refuse") == 0;
}

/* [KiTTY] agentwmcopydata: window messages when no agent pipe exists, yes
 * unless the value is no. A policy holds it through ReadParameterN. */
static int kitty_agent_wm_allowed(void)
{
    char cfg[16];
    return !ReadParameterN(KI_SECTION_KITTY, KI_AGENTWMCOPYDATA, cfg, sizeof(cfg)) ||
           stricmp(cfg, "no") != 0;
}

/* off while a "Pageant" window is there: one line in the Terminal Window's
 * Event Log */
static void kitty_agent_wm_off(void)
{
    debug_logevent("%s", KT_WIN_AGENT_WM_OFF);
}

void kitty_install_agent_check(void)
{
    agent_serving_check_hook = kitty_agent_serving_check;
    agent_pipe_wait_hook = kitty_agent_pipe_wait;
    agent_pipe_busy_hook = kitty_agent_pipe_busy;
    agent_wmcopydata_allowed_hook = kitty_agent_wm_allowed;
    agent_wmcopydata_off_hook = kitty_agent_wm_off;
    /* the post-quantum warning's red "WARNING:" (the terminal shows it) */
    ssh_pq_warning_ansi = true;
    /* the split-out upgrade hint: the Event Log only, never the terminal */
    ssh_weak_split_hint_to_stderr = false;
    ssh_weakcrypto_refuse_hook = kitty_weakcrypto_refuse;
    ssh_hostkey_migration_hook = kitty_hostkey_migration;
    kitty_algbaseline_hook = kitty_algbaseline_read;
}

/*
 * KiTTY: the application-wide colour theme, [KiTTY] theme in kitty.ini and the
 * value of the same name in the registry. It is read through ReadParameterN,
 * which is what makes portable mode, the session hive and the read-only flag
 * apply to it exactly as they do to every other global setting; the satellite
 * binaries reach the same value through kitty/kitty_theme_pref.c.
 *
 * Handed to the theme module at startup, so it is read once per dialog rather
 * than frozen at whatever it meant when KiTTY started - which is what lets
 * "follow the system" change with the system while a window is open.
 */

/* Remembered for two seconds: the theme hook reads it on every activation of
 * every dialog-class window, which is a store read (and a stat of kitty.ini)
 * per click-to-focus. The Application panel's setter forgets it at once
 * (kitty_theme_app_pref_forget), so a change applies to the next dialog. */
static int kitty_theme_pref_cached = -1;
static DWORD kitty_theme_pref_stamp = 0;

void kitty_theme_app_pref_forget(void)
{
    kitty_theme_pref_cached = -1;
}

int kitty_theme_app_pref(void)
{
    char buf[32];
    int v;
    DWORD now = GetTickCount();
    if (kitty_theme_pref_cached >= 0 && now - kitty_theme_pref_stamp < 2000)
        return kitty_theme_pref_cached;
    buf[0] = '\0';
    v = KITTY_THEME_SYSTEM;
    if (ReadParameterN(INIT_SECTION, KI_THEME, buf, sizeof(buf))) {
        v = kitty_theme_pref_from_string(buf);
        if (v < 0)
            v = KITTY_THEME_SYSTEM;
    }
    kitty_theme_pref_cached = v;
    kitty_theme_pref_stamp = now;
    return v;
}

bool kitty_theme_app_dark(void)
{
    return kitty_theme_dark_for(kitty_theme_app_pref());
}

/*
 * Whether to look for a new release at startup - an APPLICATION setting, in
 * kitty.ini as [KiTTY] checkupdate, defaulting to ON.
 *
 * It used to be CONF_check_update_startup, stored in every saved session and
 * read from whichever session opened first, which meant the answer depended on
 * which host you connected to. The old per-session key is retired on save (see
 * kitty_retired_keys in windows/storage.c), so it drains out of the store
 * rather than being migrated: there is nothing to migrate, since the setting
 * was never per-session in meaning.
 *
 * Read through ReadParameterN like the theme, so it works the same in every
 * save mode and can be answered without a Conf in hand.
 */

int kitty_check_update_enabled(void)
{
    char buf[32];
    buf[0] = '\0';
    if (!ReadParameterN(INIT_SECTION, KI_CHECKUPDATE, buf, sizeof(buf)))
        return 1;                      /* not set: on */
    return !(!_stricmp(buf, "no") || !_stricmp(buf, "0") ||
             !_stricmp(buf, "false") || !_stricmp(buf, "off"));
}

void kitty_set_check_update_enabled(int on)
{
    WriteParameter(INIT_SECTION, KI_CHECKUPDATE, on ? "yes" : "no");
}

/* Test builds only (kitty_testdoor_settings.c): kitty.exe's readers and
 * writers of the global settings the settings move records. */
#include "kitty_testdoor_settings.h"
#include "kitty_common.h"    /* GetReadOnlyFlag */
#include "kitty_winutil.h"   /* PrintCharSize */
#define KTS_GET(fn, key) \
    /* store-pairs: read param KiTTY theme,checkupdate,verifyagent,clieventlog,kittygeneventlog,framepace,Folders,autostoresshkey,readonly,KiClassName,showforeignsessions - the test door's reader (KTS_GET rows below) */ \
    static char *kts_kg_##fn(void) { return ReadParameterDup(INIT_SECTION, key); }
#define KTS_PARAM(fn, key) \
    KTS_GET(fn, key) \
    /* store-pairs: write param KiTTY theme,checkupdate,verifyagent,clieventlog,kittygeneventlog,framepace,Folders,autostoresshkey - the test door's writer (KTS_PARAM rows below) */ \
    static int kts_ks_##fn(const char *v) { return WriteParameter(INIT_SECTION, key, (char *)v); }
KTS_PARAM(theme, KI_THEME)
KTS_PARAM(checkupdate, KI_CHECKUPDATE)
KTS_PARAM(verifyagent, KI_VERIFYAGENT)
KTS_PARAM(clieventlog, KI_CLIEVENTLOG)
KTS_PARAM(kittygeneventlog, KI_KITTYGENEVENTLOG)
KTS_PARAM(framepace, KI_FRAMEPACE)
KTS_PARAM(folders, KI_FOLDERS)
KTS_PARAM(autostoresshkey, KI_AUTOSTORESSHKEY)
KTS_GET(readonly, KI_READONLY)
KTS_GET(kiclassname, KI_KICLASSNAME)
KTS_GET(showforeignsessions, KI_SHOWFOREIGNSESSIONS)
static char *kts_kg_showforeign_effective(void)
{ return kitty_testdoor_int_dup(kitty_get_show_foreign_sessions()); }
static int kts_ks_showforeign_effective(const char *v)
{ kitty_set_show_foreign_sessions(atoi(v)); return 1; }
static char *kts_kg_base(void) { return dupstr(kitty_registry_base()); }
/* the values the program works with, not only what a reader returns */
static char *kts_kg_theme_eff(void) { return kitty_testdoor_int_dup(kitty_theme_app_pref()); }
static char *kts_kg_cu_eff(void) { return kitty_testdoor_int_dup(kitty_check_update_enabled()); }
static char *kts_kg_print_h(void) { return kitty_testdoor_int_dup(PrintCharSize); }
/* [Print] height into the store in charge: its own registry subkey in
 * registry mode (kitty_settings_section_subkey) */
static int kts_ks_print_h(const char *v) { return WriteParameter(KI_SECTION_PRINT, KI_PRINT_HEIGHT, (char *)v); }
/* the process ACL restricted (restrictacl from a policy, the machine key or
 * kitty.ini, or -restrict-acl) */
static char *kts_kg_restrictacl(void) { return kitty_testdoor_int_dup(restricted_acl() ? 1 : 0); }
static char *kts_kg_cfgbox_h(void) { return kitty_testdoor_int_dup(GetConfigBoxHeight()); }
/* a state value (KiTTYState file or the hive) and a window position */
static char *kts_kg_state(void) { char *v = kitty_state_get_dup("QaProbeState"); return v ? v : dupstr("<null>"); }
static int kts_ks_state(const char *v) { kitty_state_set_string("QaProbeState", v); return 1; }
static char *kts_kg_state2(void) { char *v = kitty_state_get_dup("QaProbeOther"); return v ? v : dupstr("<null>"); }
static int kts_ks_state2(const char *v) { kitty_state_set_string("QaProbeOther", v); return 1; }
static int kts_ks_auxpos(const char *v) { return kitty_auxpos_seed("QaProbe", atoi(v), 2, 300, 200); }
static char *kts_kg_mode(void) { return kitty_testdoor_int_dup(IniFileFlag); }
static char *kts_kg_ro(void) { return kitty_testdoor_int_dup(GetReadOnlyFlag()); }
/* window places, terminal hints and helper hashes by key path (the
 * wrappers beside each reader, test builds only) */
static char *kts_kg_aux_name(void) { return kitty_testdoor_auxpos_dup("QaOld", 1); }
static char *kts_kg_aux_old(void) { return kitty_testdoor_auxpos_dup("QaOld", 0); }
static char *kts_kg_aux_str(void) { return kitty_testdoor_auxpos_dup("QaStr", 0); }
static char *kts_kg_aux_cfg(void) { return kitty_testdoor_auxpos_dup(KR_DLGPOS_CONFIGBOX, 0); }
static char *kts_kg_hint(void) { return kitty_testdoor_termenv_said_dup("qa-hint"); }
static char *kts_kg_hintf(void) { return kitty_testdoor_termenv_said_dup("qa-hintf"); }
static char *kts_kg_hintn(void) { return kitty_testdoor_termenv_said_dup("qa-new"); }
static int kts_ks_hintn(const char *v) { (void)v; return kitty_testdoor_termenv_mark("qa-new"); }
static char *kts_kg_helper(void) { return kitty_testdoor_helper_get_dup("C:\\QA\\Helper.exe"); }
static int kts_ks_helper(const char *v) { return kitty_testdoor_helper_put("C:\\QA\\Helper.exe", v); }
static int kts_ks_cfgbox(const char *v) { (void)v; return kitty_testdoor_cfgbox_restore(); }
/* the session lists outside the session store: the launcher's entries,
 * the folder list, a session's Folder and fields (bytes outside printable
 * ASCII and the separators as %xx) */
static char *kts_esc_dup(const char *s)
{
    strbuf *sb = strbuf_new();
    for (; s && *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c < 0x20 || c > 0x7e || c == '%' || c == ';' || c == '=')
            put_fmt(sb, "%%%02x", c);
        else
            put_byte(sb, c);
    }
    return strbuf_to_str(sb);
}
static const char *const kts_qa_sessions[] = {
    "qa-sess", "qa-hide", "qa-dw", "qa-bin", "qa-long", "QaDir\\qa-in",
};
static char *kts_kg_launcher(void)
{
    char *raw = kitty_testdoor_launcher_rows_dup();
    char *v = kts_esc_dup(raw);
    sfree(raw);
    return v;
}
static char *kts_kg_folderlist(void)
{
    strbuf *sb = strbuf_new();
    int i;
    InitFolderList();
    for (i = 0; FolderList && FolderList[i]; i++) {
        char *e = kts_esc_dup(FolderList[i]);
        put_fmt(sb, "%s%s", i ? ";" : "", e);
        sfree(e);
    }
    return strbuf_to_str(sb);
}
static char *kts_kg_sessfolder(void)
{
    strbuf *sb = strbuf_new();
    size_t i;
    for (i = 0; i < lenof(kts_qa_sessions); i++) {
        char *f = snewn(1024, char), *e;
        GetSessionFolderName(kts_qa_sessions[i], f);
        e = kts_esc_dup(f);
        put_fmt(sb, "%s%s=%s", i ? ";" : "", kts_qa_sessions[i], e);
        sfree(e);
        sfree(f);
    }
    return strbuf_to_str(sb);
}
static char *kts_kg_sessfield(void)
{
    static const char *const fields[] = { "HostName", "Folder", "LauncherHide" };
    strbuf *sb = strbuf_new();
    size_t i, j;
    for (i = 0; i < lenof(kts_qa_sessions); i++)
        for (j = 0; j < lenof(fields); j++) {
            char *v = GetSessionFieldDup(kts_qa_sessions[i], NULL, fields[j]);
            char *e = v ? kts_esc_dup(v) : dupstr("<null>");
            put_fmt(sb, "%s%s.%s=%s", (i || j) ? ";" : "",
                    kts_qa_sessions[i], fields[j], e);
            sfree(e);
            sfree(v);
        }
    return strbuf_to_str(sb);
}
/* the named proxies (list, one loaded, one saved, one deleted) and the
 * special menu (the Commands keys of the hive, a folder and a session) */
#include "kitty_proxy.h"
#include "kitty_menuslots.h"
#include "kitty_globalsettings.h"   /* kitty_settings_policy_source */
static char *kts_kg_proxylist(void)
{
    strbuf *sb = strbuf_new();
    int i, k = 0;
    InitProxyList();
    for (i = 2; i < MAX_PROXY; i++)
        if (proxies[i].name) {
            char *e = kts_esc_dup(proxies[i].name);
            put_fmt(sb, "%s%s", k++ ? ";" : "", e);
            sfree(e);
        }
    return strbuf_to_str(sb);
}
static char *kts_proxy_load(const char *name)
{
    Conf *c = conf_new();
    strbuf *sb = strbuf_new();
    char *h, *u, *x, *t;
    int r;
    do_defaults(NULL, c);
    r = LoadProxyInfo(c, name);
    h = kts_esc_dup(conf_get_str(c, CONF_proxy_host));
    u = kts_esc_dup(conf_get_str(c, CONF_proxy_username));
    x = kts_esc_dup(conf_get_str(c, CONF_proxy_exclude_list));
    t = kts_esc_dup(conf_get_str(c, CONF_proxy_telnet_command));
    put_fmt(sb, "ret=%d;type=%d;host=%s;port=%d;user=%s;excl=%s;dns=%d;"
            "local=%d;telnet=%s;log=%d;kind=%d", r,
            conf_get_int(c, CONF_proxy_type), h,
            conf_get_int(c, CONF_proxy_port), u, x,
            conf_get_int(c, CONF_proxy_dns),
            (int)conf_get_bool(c, CONF_even_proxy_localhost), t,
            conf_get_int(c, CONF_proxy_log_to_term),
            conf_get_int(c, CONF_proxy_host_kind));
    sfree(h);
    sfree(u);
    sfree(x);
    sfree(t);
    conf_free(c);
    return strbuf_to_str(sb);
}
static char *kts_kg_proxy_qapx(void) { return kts_proxy_load("QaPx"); }
static char *kts_kg_proxy_qadw(void) { return kts_proxy_load("QaDw"); }
static int kts_ks_proxy_save(const char *v)
{
    Conf *c = conf_new();
    int r;
    do_defaults(NULL, c);
    conf_set_int(c, CONF_proxy_type, PROXY_HTTP);
    conf_set_str(c, CONF_proxy_host, "new.example");
    conf_set_int(c, CONF_proxy_port, 8081);
    conf_set_str(c, CONF_proxy_username, "nu");
    conf_set_str(c, CONF_proxy_exclude_list, "nx");
    r = SaveProxyInfo(c, v);
    conf_free(c);
    return r;
}
static int kts_ks_proxy_del(const char *v) { return DeleteProxyInfo(v); }
/* kitty.exe's delete of a [KiTTY] setting (a reset) */
static int kts_ks_param_del(const char *v)
{
    /* store-pairs: write param KiTTY checkupdate - the test door's delete (the matrix's pol runs) */
    return DelParameter(KI_SECTION_KITTY, v);
}
static void kts_menu_walk(strbuf *sb, HMENU m, int depth)
{
    int i, n = GetMenuItemCount(m);
    for (i = 0; i < n; i++) {
        char *txt = snewn(256, char);
        HMENU sub = GetSubMenu(m, i);
        UINT st = GetMenuState(m, (UINT)i, MF_BYPOSITION);
        txt[0] = '\0';
        GetMenuStringA(m, (UINT)i, txt, 256, MF_BYPOSITION);
        if (st & MF_SEPARATOR)
            put_fmt(sb, "%s-", sb->len ? "," : "");
        else {
            char *e = kts_esc_dup(txt);
            put_fmt(sb, "%s%s", sb->len ? "," : "", e);
            sfree(e);
        }
        sfree(txt);
        if (sub && depth < 4) {
            put_fmt(sb, "[");
            kts_menu_walk(sb, sub, depth + 1);
            put_fmt(sb, "]");
        }
    }
}
/* Which policy key holds each name the matrix seeds (1 the machine's, 2 the
 * user's, 0 none): name:kind=source, kind s a REG_SZ, d a REG_DWORD. */
static char *kts_kg_policy(void)
{
    static const struct { const char *name; int dword; } n[] = {
        { "theme", 0 }, { "checkupdate", 0 }, { "verifyagent", 0 },
        { "verifyagent", 1 }, { "framepace", 0 }, { "savemode", 0 },
        { "NoticeTimeout", 1 }, { "ConfirmKeyUse", 1 },
        { "AllowWmCopyData", 0 }, { "AllowWmCopyData", 1 },
        { "SettingsTab", 1 }, { "ExtraPipe", 0 },
    };
    strbuf *sb = strbuf_new();
    size_t i;
    for (i = 0; i < sizeof(n) / sizeof(n[0]); i++)
        put_fmt(sb, "%s%s:%c=%d", i ? "," : "", n[i].name,
                n[i].dword ? 'd' : 's',
                kitty_settings_policy_source(n[i].name, n[i].dword));
    return strbuf_to_str(sb);
}
static char *kts_kg_specialmenu(void)
{
    HMENU m = CreatePopupMenu();
    strbuf *sb = strbuf_new();
    int i, n;
    InitSpecialMenu(m, "QaFld", "qa-sess");
    kts_menu_walk(sb, m, 0);
    n = kitty_menuslots_count();
    put_fmt(sb, ";slots=%d", n);
    for (i = 0; i < n; i++) {
        char *d = kitty_menuslots_get(i);
        char *e = kts_esc_dup(d);
        put_fmt(sb, ";%s", e);
        sfree(e);
    }
    DestroyMenu(m);
    return strbuf_to_str(sb);
}
void kitty_testdoor_settings_kitty(void)
{
    static const struct kts_probe p[] = {
        { "theme", kts_kg_theme, kts_ks_theme },
        { "checkupdate", kts_kg_checkupdate, kts_ks_checkupdate },
        { "verifyagent", kts_kg_verifyagent, kts_ks_verifyagent },
        { "clieventlog", kts_kg_clieventlog, kts_ks_clieventlog },
        { "kittygeneventlog", kts_kg_kittygeneventlog, kts_ks_kittygeneventlog },
        { "framepace", kts_kg_framepace, kts_ks_framepace },
        { "Folders", kts_kg_folders, kts_ks_folders },
        { "autostoresshkey", kts_kg_autostoresshkey, kts_ks_autostoresshkey },
        { "readonly", kts_kg_readonly, NULL },
        { "KiClassName", kts_kg_kiclassname, NULL },
        { "showforeignsessions", kts_kg_showforeignsessions, NULL },
        { "showforeign.effective", kts_kg_showforeign_effective, kts_ks_showforeign_effective },
        { "theme.effective", kts_kg_theme_eff, NULL },
        { "checkupdate.effective", kts_kg_cu_eff, NULL },
        { "print.height", kts_kg_print_h, kts_ks_print_h },
        { "restrictacl.state", kts_kg_restrictacl, NULL },
        { "configbox.height", kts_kg_cfgbox_h, NULL },
        { "state.QaProbeState", kts_kg_state, kts_ks_state },
        { "state.QaProbeOther", kts_kg_state2, kts_ks_state2 },
        { "auxpos.QaProbe", NULL, kts_ks_auxpos },
        { "store.base", kts_kg_base, NULL },
        { "store.mode", kts_kg_mode, NULL },
        { "store.readonly", kts_kg_ro, NULL },
        { "auxpos.name.QaOld", kts_kg_aux_name, NULL },
        { "auxpos.QaOld", kts_kg_aux_old, NULL },
        { "auxpos.QaStr", kts_kg_aux_str, NULL },
        { "auxpos.ConfigBox", kts_kg_aux_cfg, NULL },
        { "cfgbox.restore", NULL, kts_ks_cfgbox },
        { "termenv.qa-hint", kts_kg_hint, NULL },
        { "termenv.qa-hintf", kts_kg_hintf, NULL },
        { "termenv.qa-new", kts_kg_hintn, kts_ks_hintn },
        { "helper.qa", kts_kg_helper, kts_ks_helper },
        { "launcher.rows", kts_kg_launcher, NULL },
        { "folderlist", kts_kg_folderlist, NULL },
        { "session.folder", kts_kg_sessfolder, NULL },
        { "session.field", kts_kg_sessfield, NULL },
        { "proxy.list", kts_kg_proxylist, NULL },
        { "proxy.QaPx", kts_kg_proxy_qapx, NULL },
        { "proxy.QaDw", kts_kg_proxy_qadw, NULL },
        { "proxy.save", NULL, kts_ks_proxy_save },
        { "proxy.del", NULL, kts_ks_proxy_del },
        { "specialmenu", kts_kg_specialmenu, NULL },
        { "policy.source", kts_kg_policy, NULL },
        { "param.del", NULL, kts_ks_param_del },
    };
    kitty_testdoor_settings(p, (int)(sizeof(p) / sizeof(p[0])));
}
