/*
 * kitty_config_shared.c - what both tabs of the configuration box use: the INT-typed
 * checkbox handler, the dialog helpers, the kitty.ini settings engine (the
 * kset table and its handler, which Application leaves and two session
 * panels mount), the remembered category folds, the box size and the
 * red/bold caption rules.
 */
#include <assert.h>
#include <stdlib.h>
#include "putty.h"
#include "dialog.h"
#include "storage.h"
#include "tree234.h"
#include "ssh.h"     /* KiTTY: ppk_loadpub_f + ssh2_fingerprint_blob (key pin) */
#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif
#include "kitty_proxy.h"   /* proxy-choice droplist: proxies[], GetProxySelectionFlag, MAX_PROXY */
#include "kitty_workplace.h"  /* workplace proxy mode: query/request the arming */
#include "kitty_defs.h"    /* KITTY_DEFAULT_SESSION */
#include "kitty_win.h"   /* SetTextToClipboard */
#include "kitty_winutil.h"
#include <limits.h>
#include "kitty_theme.h"   /* the app-wide colour theme, for Application > Config Window */
#include "kitty_storage.h" /* the one-time old-sessions notice bits */
#include "kitty_migrate.h" /* Application > Migration: the session importer */
#include "kitty_text.h"    /* the words the panels show */
#include "kitty_inikeys.h" /* KI_*: the kitty.ini key names */
#include "kitty_globalsettings.h"   /* a policy key's settings: greyed */
#include "kitty_notes.h"   /* the application notification: its escapes and its notice */
#include "kitty_oldwin.h"   /* record what an older Windows does not have */
#include "kitty_winpos.h"   /* the remembered window position, per session and monitor layout */
#include "kitty_common.h"
#include "kitty.h"
#include "kitty_params.h"
#include "kitty_broadcast.h"
#include "kitty_launcher.h"
#include "kitty_tools.h"
#include "kitty_gui.h"
#include "mini/mini.h"
#include "kitty_bridge.h"
#include "kitty_winerr.h"  /* kitty_win_reason: a failed setting write */
#include "kitty_registry.h"
#include "kitty_userpath.h"
#include "kitty_storemove.h"
#include "kitty_mpw.h"
#include "kitty_config.h"
#include "kitty_msgbox.h"   /* themed MessageBox routing */
#include "kitty_pwmem.h"    /* passwords wrapped in memory */
#include <commctrl.h>       /* SetWindowSubclass: the shortcut editor's key-capture field */
#include "kitty_hostkeys.h"
#include "kitty_hostkey_verify.h"
#include "kitty_hostkey_acceptnew.h"   /* autostoresshkey */
#include "kitty_hostkeys00.h"          /* updatehostkeys */
#include "kitty_config_int.h"   /* what the kitty_config_*.c files share */
#include "kitty_scriptbridge.h" /* the Script bridge level and key */

/* Declarations from other KiTTY modules that this file does not reach
 * through a header. The MOD_PERSO fences in this file are always true: it
 * is never compiled without that define. */
/* KiTTY folder-management engine (kitty_config.c does not include kitty_tools.h/kitty.h) */
/* Selects an editable combo's whole text so the next keystroke replaces it;
 * see the implementation comment in windows/controls.c for why the field is
 * not simply emptied instead. */

#define KITTY_LAUNCHER_REFRESH_MESSAGE "KiTTYLauncherRefreshSessionsAndHotkeys"

/* ==== Helpers both tabs use ============================================= */

/* The store changed: every launcher and every configuration window of
 * another kitty.exe reads its sessions and folders again (the launcher its
 * menu, a configuration window its lists: kitty_cfgbox_store_msg). wParam
 * names this process, so a window of the sender does not read twice. */
void kitty_notify_launcher_sessions_changed(void)
{
    UINT msg = RegisterWindowMessageA(KITTY_LAUNCHER_REFRESH_MESSAGE);
    if (msg)
        PostMessageA(HWND_BROADCAST, msg, (WPARAM)GetCurrentProcessId(), 0);
}

/* windows/dialog.c: the configuration window answers the message above
 * when another process sent it (kitty_config_session_store_reread). */
UINT kitty_cfgbox_store_msg(void)
{
    static UINT msg = 0;
    if (!msg)
        msg = RegisterWindowMessageA(KITTY_LAUNCHER_REFRESH_MESSAGE);
    return msg;
}

/* Checkbox handler for KiTTY keys that are stored as INT (0/1) rather
 * than BOOL (the standard conf_checkbox_handler asserts on INT keys in
 * 0.84). Context is the CONF_ key. */
void kitty_checkbox_int_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                       void *data, int event)
{
    int key = ctrl->context.i;
    Conf *conf = (Conf *)data;
    if (event == EVENT_REFRESH)
        dlg_checkbox_set(ctrl, dlg, conf_get_int(conf, key) != 0);
    else if (event == EVENT_VALCHANGE)
        conf_set_int(conf, key, dlg_checkbox_get(ctrl, dlg) ? 1 : 0);
}

/*
 * The control's caption, as a FUNCTION of (choice, session) rather than a pair of
 * hard-coded strings - workplace-proxy mode adds a third state to this same
 * control, and hard-coding two would mean rewriting it then.
 *
 * An override is active whenever the choice would change what the STORED session
 * does. That includes picking "No proxy" for a session that has one: suppressing
 * the session's proxy is a real change, not a neutral position.
 */
/* The two captions, named so that windows/dialog.c can recognise the active one
 * and draw it BOLD without knowing anything else about this control. */

/* The line-spacing label. Unlike the captions above, this one does not change
 * its wording when it turns red - a static is laid out once at the width of its
 * initial text, so a longer string is simply cut off. The colour is driven by
 * the flag below instead, and the text is only re-set to force a repaint. */
bool g_linespc_out_of_range = false;

/* Called from windows/dialog.c's WM_CTLCOLORSTATIC for every static in the config
 * box, so it must be cheap and must answer false for everything else. Stubbed to
 * false for the stock variants in windows/kitty_config_stubs.c. */
bool kitty_red_caption(const char *text)
{
    if (!text)
        return false;
    if (!strcmp(text, KITTY_PROXY_LABEL_ACTIVE))
        return true;
    /* Workplace proxy mode's live state line while the mode is ON. Prefix, not
     * equality: the proxy's name is appended to it. Same bold red as above and
     * for the same reason - something is overriding this session right now, and
     * in ordinary body text that sentence was read as more of the paragraph
     * around it. */
    if (!strncmp(text, "Workplace proxy mode is ON",
                 strlen("Workplace proxy mode is ON")))
        return true;
    /* The line-spacing label while the typed number is outside 100-300. The
     * value is clamped when the fonts are built either way, so the red means
     * that the number in the box is not the number in use. */
    return g_linespc_out_of_range && !strcmp(text, KITTY_LINESPC_LABEL);
}

/* Captions drawn BOLD (but in the ordinary colour, unlike the one above): the
 * lead line of the workplace-proxy box, because that box is the one thing on
 * the Proxy panel that is NOT part of the session in front of you, and it has
 * to look different at a glance rather than on a careful read. Matched by text
 * for the same reason as above - no id has to be plumbed through the portable
 * control layer. Same cheap-and-false-by-default contract, and the same stub in
 * windows/kitty_config_stubs.c.
 *
 * WARNING: The box's GROUP TITLE cannot be bolded this way: a
 * group box is a themed BUTTON and draws its own caption, ignoring the font
 * selected into the DC here. Hence the bold lead line INSIDE the box - which is
 * an ordinary static, and does honour it. */
/* One sentence, used wherever a control sits on a session's panel without
 * belonging to the session - the workplace-proxy box, and the WinSCP executable
 * path further down. Using the same wording every time is the point. */
#define KITTY_NOT_SESSION_LEAD    "This is NOT a setting of this session."

bool kitty_bold_caption(const char *text)
{
    return text && !strcmp(text, KITTY_NOT_SESSION_LEAD);
}

/*
 * Connection/Proxy: switching WORKPLACE PROXY MODE on and off.
 *
 * The mode routes EVERY connection this install starts through one chosen
 * proxy, whatever each session stores, until it is switched off. It is not a
 * session setting and nothing here is saved into the session: what is written
 * is the SELECTION (which proxy the mode uses), because the mode being ON is
 * only ever a launcher holding the arming.
 *
 * So this button does not set a value, it sends the launcher a request: switch
 * on, and if no launcher of this install is running, one is started already
 * armed. That indirection is the design - the launcher going away is what
 * switches the mode off, so it has to be the thing holding it.
 */
/* Declared again here (and again below, for the WinSCP path): this file keeps
 * its kitty.c accessors next to the code that uses them rather than in a
 * header, and the workplace handler sits above the other copy. */

/* The live state line. The ON wording is matched by windows/dialog.c and drawn
 * BOLD RED - the same treatment the armed proxy-override caption gets, for the
 * same reason: something is overriding this session right now. Prefix-matched,
 * because the proxy's name is appended to it. */
/* Both must fit ONE line at the panel width: the control keeps the size it was
 * given when the panel was built, so a longer replacement is clipped. */

/*
 * KiTTY: let a droplist's DROPPED-DOWN list be wider than the closed control,
 * so entries are readable in full when it is open even though the closed box is
 * only as wide as the panel allows. CB_SETDROPPEDWIDTH is the only way to do
 * this; the portable dlg_* API has no notion of it.
 *
 * Measured from the entries themselves rather than guessed, and clamped to the
 * dialog's own width so it cannot spill off the window.
 */
void kitty_dlg_droplist_fit(dlgcontrol *ctrl, dlgparam *dlg)
{
    int i;
    if (!ctrl || !dlg)
        return;
    for (i = 0; i < dlg->nctrltrees; i++) {
        struct winctrl *c = winctrl_findbyctrl(dlg->controltrees[i], ctrl);
        HWND cb;
        if (!c)
            continue;
        cb = GetDlgItem(dlg->hwnd, c->base_id + 1);   /* label, then the combo */
        if (!cb)
            return;
        {
            HDC dc = GetDC(cb);
            HFONT f = (HFONT)SendMessage(cb, WM_GETFONT, 0, 0);
            HFONT old = f ? (HFONT)SelectObject(dc, f) : NULL;
            int n = (int)SendMessage(cb, CB_GETCOUNT, 0, 0), k, wmax = 0;
            RECT dr;
            for (k = 0; k < n; k++) {
                char buf[512];
                SIZE sz;
                int len = (int)SendMessage(cb, CB_GETLBTEXTLEN, k, 0);
                if (len <= 0 || len >= (int)sizeof(buf))
                    continue;
                SendMessageA(cb, CB_GETLBTEXT, k, (LPARAM)buf);
                if (GetTextExtentPoint32A(dc, buf, (int)strlen(buf), &sz) &&
                    sz.cx > wmax)
                    wmax = sz.cx;
            }
            if (old) SelectObject(dc, old);
            ReleaseDC(cb, dc);
            wmax += GetSystemMetrics(SM_CXVSCROLL) + 16;   /* scrollbar + padding */
            if (GetClientRect(dlg->hwnd, &dr) && wmax > dr.right - dr.left - 24)
                wmax = dr.right - dr.left - 24;
            if (wmax > 0)
                SendMessage(cb, CB_SETDROPPEDWIDTH, (WPARAM)wmax, 0);
        }
        return;
    }
}

/* Is this control laid out right now - i.e. is its panel the one on screen?
 * dlg_label_change asserts on a control that is not, so anything refreshing
 * from OUTSIDE a user action (the poll below) has to check first. Same
 * winctrl_findbyctrl walk as kitty_dlg_enable_button, and here for the same
 * reason: windows/controls.c is built without MOD_PERSO. */
static bool kitty_dlg_ctrl_present(dlgcontrol *ctrl, dlgparam *dlg)
{
    int i;
    if (!ctrl || !dlg)
        return false;
    for (i = 0; i < dlg->nctrltrees; i++)
        if (winctrl_findbyctrl(dlg->controltrees[i], ctrl))
            return true;
    return false;
}

/*
 * Called on a timer by the config box (windows/dialog.c) so that switching the
 * mode from the TRAY reaches a config box that is already open. Without it the
 * box kept showing "ON" until the user left the panel and came back - the state
 * is held by another process, so nothing in this one hears about the change
 *.
 *
 * Deliberately narrow: it repaints the two workplace controls and only when the
 * armed state has actually MOVED. A blanket dlg_refresh() every second would
 * re-read the whole panel from the Conf and could throw away what the user is
 * in the middle of typing in the fields above.
 */
static void kset_deferred_tick(void);   /* the held-back write, below */

void kitty_cfgbox_workplace_poll(dlgparam *dlg)
{
    static int last = -1, last_have = -1;
    char armed[256];
    int now, have;
    struct wpmode_data *wd = kitty_wpmode_active;
    kitty_iniview_poll(dlg);           /* the kitty.ini view follows its file */
    kitty_hk_poll(dlg);                /* the Host Keys leaf follows its store */
    /* A field that writes only once the typing has stopped (the Application
     * Notification) is written from here: this tick is the box's clock. */
    kset_deferred_tick();
    /* The configuration box is the first window of a KiTTY++ started with no
     * session, and of "-cfgbox", so it owes the application notification the
     * same way the terminal and the launcher do. This poll is armed for every
     * box (windows/dialog.c, one second), which is the earliest KiTTY-side
     * tick after the box exists; the flag settles itself, so a box opened
     * from a terminal that already showed the note shows nothing. */
    kitty_notes_show_pending(NULL);
    /* Application > Launcher's "Start Launcher Now": greyed while a launcher
     * runs. A killed launcher cannot report its exit, so while that panel is
     * ON SCREEN (and only then) this tick looks once (kitty_config_app.c). */
    kitty_cfgbox_launcher_poll(dlg);
    now = kitty_workplace_query(armed, sizeof(armed)) ? 1 : 0;
    /* Opening the config box is one of the ways KiTTY gets started, so it is
     * also one of the places that owes the "the mode is not active any more"
     * notice when the launcher went away without reporting it. Self-clearing:
     * it fires at most once, whichever path reaches it first. Checked only
     * when the mode is NOT held and that is news (the first tick, or the
     * holder just went away): while it is held nothing can be owed, and
     * checking every second meant a registry read per second for the life
     * of the box. */
    if (now == 0 && last != 0)
        kitty_workplace_show_pending_notice();
    if (!wd || !dlg) {
        last = now;
        return;
    }
    have = kitty_has_proxy_definitions() ? 1 : 0;
    if (now == last && have == last_have)
        return;
    last = now;
    last_have = have;
    if (!kitty_dlg_ctrl_present(wd->button, dlg))
        return;                         /* another panel is showing */
    kitty_wpmode_button_label(wd->button, dlg);
    kitty_wpmode_state_label(wd, dlg);
    kitty_wpmode_grey(wd, dlg);
    /* The droplist carries state too - it marks the proxy the mode is using
     * "(in use)" - so it has to follow a change made from the tray as well, or
     * it would go on pointing at a proxy that is no longer in use. */
    if (wd->list)
        dlg_refresh(wd->list, dlg);
}

/*
 * KiTTY: enable or grey out a config-box BUTTON.
 *
 * The cross-platform dlg_* API has no such call and never had one - it only
 * ever carried what every backend could implement, so upstream's own config.c
 * cannot grey a control either. This lives here rather than in dialog.h or
 * windows/controls.c on purpose: both of those rebase with every PuTTY bump,
 * and windows/controls.c compiles into the shared library WITHOUT MOD_PERSO,
 * where a guarded addition would be silently dead code.
 *
 * Buttons only: kept for its callers, it is kitty_dlg_enable() below, which
 * covers every control type.
 */
void kitty_dlg_enable_button(dlgcontrol *ctrl, dlgparam *dlg,
                                    bool enabled)
{
    kitty_dlg_enable(ctrl, dlg, enabled);
}

/*
 * KiTTY: enable or grey out a config-box control of ANY type - every window
 * it is made of (an edit box with a label is a static plus the edit; a text
 * line is one borderless edit), all ids from base_id for num_ids. Nothing
 * happens for a control whose panel is not laid out.
 *
 * Resolved through kitty_cfg_item(), never a bare GetDlgItem on the dialog:
 * a panel's controls are children of the panel host window, not of the
 * dialog, and GetDlgItem does not look at grandchildren - so it found
 * nothing and the grey silently did not happen.
 */
/*
 * KiTTY: is this control ON SCREEN right now? Stricter than
 * kitty_dlg_ctrl_present ("laid out"): the panel cache keeps a visited panel
 * laid out as a hidden window, and a check that runs on a timer must not do
 * its work for a panel nobody is looking at. IsWindowVisible looks at the
 * ancestors too, so a hidden panel host answers false.
 */
bool kitty_dlg_ctrl_shown(dlgcontrol *ctrl, dlgparam *dlg)
{
    int i;
    if (!ctrl || !dlg)
        return false;
    for (i = 0; i < dlg->nctrltrees; i++) {
        struct winctrl *c = winctrl_findbyctrl(dlg->controltrees[i], ctrl);
        if (c) {
            HWND h = kitty_cfg_item(dlg->hwnd, c->base_id);
            return h && IsWindowVisible(h);
        }
    }
    return false;
}

void kitty_dlg_enable(dlgcontrol *ctrl, dlgparam *dlg, bool enabled)
{
    int i, id;
    if (!ctrl || !dlg)
        return;
    for (i = 0; i < dlg->nctrltrees; i++) {
        struct winctrl *c = winctrl_findbyctrl(dlg->controltrees[i], ctrl);
        if (c) {
            for (id = c->base_id; id < c->base_id + c->num_ids; id++) {
                HWND h = kitty_cfg_item(dlg->hwnd, id);
                if (h)
                    EnableWindow(h, enabled);
            }
            return;
        }
    }
}

/* readonly=yes: the controls whose action writes the settings store - a
 * Save, a Delete, an import into the store - are greyed. Disabled on every
 * EVENT_REFRESH, as a panel switch rebuilds the controls, and the caller's
 * own refresh then runs on (it must not enable the control again). An
 * action that still arrives (a keyboard path) is refused with a beep: the
 * greyed control is the report. The settings panels themselves stay
 * editable - a change there applies to the running program and is not
 * stored. True when the event goes no further. */
bool kitty_cfg_ro_control(dlgcontrol *ctrl, dlgparam *dlg, int event)
{
    if (!GetReadOnlyFlag())
        return false;
    if (event == EVENT_REFRESH) {
        kitty_dlg_enable(ctrl, dlg, false);
        return false;
    }
    if (event == EVENT_ACTION || event == EVENT_VALCHANGE) {
        dlg_beep(dlg);
        return true;
    }
    return false;
}

/* [ConfigBox] fixedsizewindow: the box keeps its size. dialog.c reads the
 * flag through kitty_cfgbox_size_locked() (it compiles into the stock
 * variants too, where a stub answers 0) and re-fits the frame when the box
 * is ticked, so the change shows in the window it was made in. */
int kitty_cfgbox_size_locked(void)
{
    return GetConfigBoxFixedSizeFlag() != 0;
}

/*
 * A number in kitty.ini, edited as text.
 *
 * It shows the value IN FORCE, not the file's text: both keys have a working
 * default, and an empty box next to a box that plainly has a height reads as
 * "nothing is set here" when something is. The one number that is still shown
 * blank is windowheight = 0, which is not a height at all - it means "however
 * tall the list makes it".
 *
 * An empty box therefore writes nothing rather than writing a 0 that would be
 * read back as a real height.
 */
int cfgwin_refreshing = 0;

/*
 * The box was dragged to a new size: store it as the same two keys the fields
 * below edit, so the drag and the fields are one setting. Called from
 * windows/dialog.c on WM_EXITSIZEMOVE (stubbed out for the stock variants,
 * whose box does not resize).
 *
 * Both the file and the running program, for the reason spelt out in the
 * VALCHANGE arm below: EVENT_REFRESH answers from the running values, so
 * writing only the file leaves the fields showing the old size.
 */
/* ---- remembered category folds --------------------------------------------
 *
 * categoryexpand sets how the tree opens by DEFAULT; what the user changed
 * BY HAND wins over it in BOTH directions - a collapsed node stays collapsed
 * and an explicitly expanded one stays expanded, whatever the default is.
 * Only the DEVIATIONS are stored, so changing categoryexpand still moves
 * every node the user never touched.
 *
 * Stored as [ConfigBox] collapsed, a comma-separated list of tree PATHS
 * ("Connection/Login"): a bare path is a collapse override, a path prefixed
 * with '+' an expand override. (Values written before the expand side
 * existed were bare collapse paths and read unchanged.)
 */
#define CFGTREE_FOLDS_MAX 48
static char *cfgtree_folds[CFGTREE_FOLDS_MAX];   /* "path" or "+path" */
static int cfgtree_nfolds = 0;
static int cfgtree_folds_loaded = 0;

static int cfgtree_fold_find(const char *path)
{
    for (int i = 0; i < cfgtree_nfolds; i++) {
        const char *e = cfgtree_folds[i];
        if (*e == '+') e++;
        if (!strcmp(e, path))
            return i;
    }
    return -1;
}

static void cfgtree_folds_load(void)
{
    char buf[2048] = "";
    if (cfgtree_folds_loaded)
        return;
    cfgtree_folds_loaded = 1;
    if (!ReadParameterN(KI_SECTION_CONFIGBOX, KI_CONFIGBOX_COLLAPSED, buf, sizeof(buf)))
        return;
    for (char *p = buf; *p; ) {
        char *q = strchr(p, ',');
        if (q) *q = '\0';
        while (*p == ' ') p++;
        if (*p && cfgtree_nfolds < CFGTREE_FOLDS_MAX &&
            cfgtree_fold_find(*p == '+' ? p + 1 : p) < 0)
            cfgtree_folds[cfgtree_nfolds++] = dupstr(p);
        if (!q) break;
        p = q + 1;
    }
}

/* -1 = no override recorded, 0 = keep it collapsed, 1 = keep it expanded. */
int kitty_cfgtree_get_fold(const char *path)
{
    int i;
    cfgtree_folds_load();
    i = cfgtree_fold_find(path);
    if (i < 0)
        return -1;
    return cfgtree_folds[i][0] == '+' ? 1 : 0;
}

/* Record what the user's tree shows: a state matching the DEFAULT clears any
 * override, a deviation stores one in its direction. */
void kitty_cfgtree_set_fold(const char *path, int expanded,
                            int default_expanded)
{
    int i;
    cfgtree_folds_load();
    i = cfgtree_fold_find(path);
    if (!!expanded == !!default_expanded) {
        if (i >= 0) {
            sfree(cfgtree_folds[i]);
            cfgtree_folds[i] = cfgtree_folds[--cfgtree_nfolds];
        }
        return;
    }
    if (i >= 0) {
        sfree(cfgtree_folds[i]);
        cfgtree_folds[i] = expanded ? dupcat("+", path) : dupstr(path);
    } else if (cfgtree_nfolds < CFGTREE_FOLDS_MAX) {
        cfgtree_folds[cfgtree_nfolds++] =
            expanded ? dupcat("+", path) : dupstr(path);
    }
}

void kitty_cfgtree_folds_save(void)
{
    char buf[2048] = "";
    size_t used = 0;
    if (!cfgtree_folds_loaded)
        return;                        /* nothing was ever read or changed */
    for (int i = 0; i < cfgtree_nfolds; i++) {
        size_t n = strlen(cfgtree_folds[i]);
        if (used + n + 2 >= sizeof(buf)) break;
        if (used) buf[used++] = ',';
        memcpy(buf + used, cfgtree_folds[i], n + 1);
        used += n;
    }
    WriteParameter(KI_SECTION_CONFIGBOX, KI_CONFIGBOX_COLLAPSED, buf);
}

void kitty_cfgbox_store_size(int w, int h)
{
    char buf[32];

    if (w > 0) {
        sprintf(buf, "%d", w);
        WriteParameter(KI_SECTION_CONFIGBOX, KI_CONFIGBOX_WINDOWWIDTH, buf);
        SetConfigBoxWindowWidth(w);
    }
    if (h > 0) {
        sprintf(buf, "%d", h);
        WriteParameter(KI_SECTION_CONFIGBOX, KI_CONFIGBOX_WINDOWHEIGHT, buf);
        SetConfigBoxWindowHeight(h);
    }
}

/* ==== The kitty.ini settings engine (kset) ============================== */

/* The backup counts are read at BACKUP time through ReadParameterN
 * (SaveRegistryKeyEx and SavePortableDirBackup in kitty_regbackup.c), never cached at
 * startup: the store IS the running value, so the refresh reads the same
 * key the change wrote. Default 5, the backup code's own. */
int kitty_kset_backupcount(const char *key)
{
    char buf[32];
    if (ReadParameterN(INIT_SECTION, key, buf, sizeof(buf)))
        return atoi(buf);
    return 5;
}

/* ctrl->context.p holds the key. */
void kitty_kset_backupcount_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                           void *data, int event)
{
    const char *key = (const char *)ctrl->context.p;
    char buf[32];

    if (event == EVENT_REFRESH) {
        /* store-pairs: read param KiTTY KI_PORTABLEBACKUPCOUNT,KI_SAVBACKUPCOUNT - the count of this store mode (ctrl->context.p) */
        sprintf(buf, "%d", kitty_kset_backupcount(key));
        /* dlg_editbox_set fires EVENT_VALCHANGE: unguarded, showing the
         * default would write it. */
        cfgwin_refreshing = 1;
        dlg_editbox_set(ctrl, dlg, buf);
        cfgwin_refreshing = 0;
    } else if (event == EVENT_VALCHANGE && !cfgwin_refreshing) {
        char *s = dlg_editbox_get(ctrl, dlg);
        if (s[0]) {
            /* Stored as it will be USED: the backup code treats anything
             * below 1 as off and caps at 50. */
            int v = atoi(s);
            if (v < 0) v = 0;
            if (v > 50) v = 50;
            sprintf(buf, "%d", v);
            /* store-pairs: write param KiTTY KI_PORTABLEBACKUPCOUNT,KI_SAVBACKUPCOUNT - the count of this store mode (ctrl->context.p) */
            WriteParameter(INIT_SECTION, (char *)key, buf);
        }
        sfree(s);
    }
}

/*
 * ---- The plain global keys of the settings tree -------------------------
 *
 * One table row per key: where it is stored, what kind of control shows it,
 * and how the RUNNING program is updated. An Application panel has no Save,
 * so the store and the running value must change together or the panel
 * snaps back to the old value on its next refresh. A row with no running-value
 * hook is a key the program reads from the store at the moment of use, so
 * the store IS the running value.
 *
 * file_only rows are read and written in kitty.ini whatever the store mode:
 * the [Print] keys because their registry names would collide with the
 * config box's own (WriteParameter drops the section, so [Print] height and
 * [ConfigBox] height would be ONE registry value), and [FontFallback]
 * because its list is file-only and splitting one feature over two stores
 * helps nobody.
 */
/* KSET_MULTITEXT is KSET_TEXT for a field that holds LINES: the store keeps
 * the one-line escaped form (kitty_notes.c owns the escape pair), the field
 * shows the text itself. A plain KSET_TEXT would write the edit box's CRLF
 * straight into kitty.ini and cut the value in half at the first line end. */
enum kset_kind { KSET_BOOL, KSET_INT, KSET_SECS, KSET_TEXT, KSET_MULTITEXT,
                 KSET_CHOICE, KSET_FILE };
struct kset_choice { const char *name; const char *stored; int value; };
struct kset_key {
    const char *section, *key;
    enum kset_kind kind;
    bool file_only;
    int (*get)(void);              /* running value, or... */
    void (*set)(int);
    int *var;                      /* ...the variable itself */
    int min, max;                  /* KSET_INT: clamp; KSET_SECS: min, in ms */
    int dflt;                      /* shown when neither store nor program answers */
    const char *(*get_str)(void);  /* KSET_TEXT / KSET_FILE running value */
    void (*set_str)(const char *);
    const struct kset_choice *choices;
    int nchoices;
};

/* kitty.c, kitty_common.c, kitty_bridge.c, kitty_image.c, winfont_fallback.c:
 * the running values. Declared here because this file has no
 * header for them. */
extern int  GetShortcutsFlag(void);            extern void SetShortcutsFlag(const int);
extern int  GetMouseShortcutsFlag(void);       extern void SetMouseShortcutsFlag(const int);
extern int  GetHyperlinkFlag(void);            extern void SetHyperlinkFlag(const int);
extern int  GetFunkeysDefault(void);           extern void SetFunkeysDefault(const int);
extern int  GetPasteSize(void);                extern void SetPasteSize(const int);
extern int  kitty_script_enabled(void);        extern void kitty_script_set_enabled(int);
extern int  kitty_broadcast_default(void);     extern void kitty_broadcast_set_enabled(int);
extern int  GetTitleBarFlag(void);             extern void SetTitleBarFlag(const int);
extern int  GetPsOverlayFlag(void);            extern void SetPsOverlayFlag(const int);
extern int  GetSizeFlag(void);                 extern void SetSizeFlag(const int);
extern int  GetWinrolFlag(void);               extern void SetWinrolFlag(const int);
extern int  GetCtrlTabFlag(void);              extern void SetCtrlTabFlag(const int);
extern int  GetTransparencyFlag(void);         extern void SetTransparencyEnabled(const int);
extern int  GetSendTermEnvFlag(void);          extern void SetSendTermEnvFlag(const int);
extern int  GetBackgroundImageFlag(void);      extern void SetBackgroundImageFlag(const int);
extern int  GetShrinkBitmapEnable(void);       extern void SetShrinkBitmapEnable(int);
extern char *GetIconFile(void);                extern void SetIconFile(const char *);
extern int  GetFontFallbackFlag(void);         extern void SetFontFallbackFlag(int);
extern int  GetAutoreconnectFlag(void);        extern void SetAutoreconnectFlag(const int);
extern int  GetReconnectDelay(void);           extern void SetReconnectDelay(const int);
extern int  GetReconnectMaxDelay(void);        extern void SetReconnectMaxDelay(const int);
extern int  GetReconnectBackoff(void);         extern void SetReconnectBackoff(const int);
extern int  GetProxyChainMax(void);            extern void SetProxyChainMax(const int);
extern int  GetUserPassSSHNoSave(void);        extern void SetUserPassSSHNoSave(const int);
extern int  GetModalErrorsFlag(void);          extern void SetModalErrorsFlag(const int);
extern int  GetModalNewHostKeyConfirmationFlag(void);
extern int  GetModalChangedHostKeyConfirmationFlag(void);
extern int  GetModalWeakKeyConfirmationFlag(void);
extern const char *get_sshver(void);           extern void set_sshver(const char *);
extern int  GetZModemFlag(void);               extern void SetZModemFlag(const int);
extern char *PSCPPath;                         extern void SetPSCPPath(const char *);

static const char *kset_get_iconfile(void) { return GetIconFile(); }

/* pscpport: unset has always meant the session's port (kitty_xfer.c), and the
 * label reads "* = the session's port" - so the field shows "*" rather than an
 * empty box when nothing is set. Writing "*" back is
 * the same thing spelled out. */
static const char *kset_get_pscpport(void)
{
    static char buf[64];
    if (!ReadParameterN(INIT_SECTION, KI_PSCPPORT, buf, sizeof(buf)) || !buf[0])
        return "*";
    return buf;
}

const struct kset_key *kset_find(const char *key);
int kset_write(const struct kset_key *k, const char *text);
/* "Locate..." beside the download folder: the Explorer folder picker
 * (OpenDirName, kitty_winutil.c), the pick written like a typed value and the
 * box (the button's context) refreshed. */
static void kset_set_debug(int v) { debug_flag = v; }
static int  kset_get_debug(void) { return debug_flag; }
/* Security > Host keys: the running values, so a change holds in this
 * process at once (the switches themselves keep int setters) */
static int  kset_get_acceptnew(void) { return kitty_hostkey_accept_new_all(); }
static int  kset_get_hk00(void) { return kitty_hk00_mode(); }
static int  kset_get_hk00_pertype(void) { return kitty_hk00_pertype(); }

static const struct kset_choice kset_prompt_choices[] = {
    { KT_KSET_CH_POPUP, "yes", 1 }, { KT_KSET_CH_TERMINAL, "no", 0 } };
/* Automation > Script bridge: scriptbridge (kitty_scriptbridge.h KSB_LEVEL_*) */
static const struct kset_choice kset_scriptbridge_choices[] = {
    { KT_KSET_SB_LEVEL_NO,      "no",      0 },
    { KT_KSET_SB_LEVEL_INBOUND, "inbound", 1 },
    { KT_KSET_SB_LEVEL_PROMPT,  "prompt",  2 } };
/* Host keys > Settings: updatehostkeys (kitty_hostkeys00.h KHK00_MODE_*) */
static const struct kset_choice kset_hk00_choices[] = {
    { KT_HK_UPD_CH_YES, "yes", KHK00_MODE_YES },
    { KT_HK_UPD_CH_ASKREMOVE, "askremove", KHK00_MODE_ASKREMOVE },
    { KT_HK_UPD_CH_ASK, "ask", KHK00_MODE_ASK },
    { KT_HK_UPD_CH_NO,  "no",  KHK00_MODE_NO } };

/* Reconnect by failure condition (kitty/kitty_reconnect.c): the stored words
 * are what kitty_reconnect.c reads; the values are its KRA_* codes. Every
 * row offers every action - the defaults carry the advice, the choice is the
 * admin's; a locked agent key can also wait for the unlock. */
static const struct kset_choice kset_rc_choices[] = {
    { KT_RC_ACT_RETRY, "retry", -1 }, { KT_RC_ACT_THREE, "3", 3 },
    { KT_RC_ACT_ONCE, "1", 1 },       { KT_RC_ACT_STOP, "stop", 0 } };
static const struct kset_choice kset_rc_agent_choices[] = {
    { KT_RC_ACT_WAIT, "wait", -2 },   { KT_RC_ACT_RETRY, "retry", -1 },
    { KT_RC_ACT_THREE, "3", 3 },      { KT_RC_ACT_ONCE, "1", 1 },
    { KT_RC_ACT_STOP, "stop", 0 } };

/* Terminal: the renderer and the frame pacing ([KiTTY] renderer /
 * framepace, read when a window is created / at startup). */
static const struct kset_choice kset_renderer_choices[] = {
    { KT_KSET_WD_RENDERER_GDI, "gdi", 0 }, { KT_KSET_WD_RENDERER_D2D, "d2d", 1 },
    { KT_KSET_WD_RENDERER_D2DCOMP, "d2dcomp", 2 } };
static const struct kset_choice kset_framepace_choices[] = {
    { KT_KSET_WD_FP_AUTO, "auto", -1 }, { KT_KSET_WD_FP_30, "33", 33 },
    { KT_KSET_WD_FP_20, "50", 50 },     { KT_KSET_WD_FP_FIXED, "0", 0 } };
/* Terminal: where a window sent to the tray goes ([KiTTY] traymode, read by
 * kitty_bridge.c kitty_send_to_tray at every send - no running copy). */
static const struct kset_choice kset_traymode_choices[] = {
    { KT_KSET_WD_TRAY_AUTO, "auto", 0 }, { KT_KSET_WD_TRAY_OWN, "own", 1 },
    { KT_KSET_WD_TRAY_LAUNCHER, "launcher", 2 } };

/* Direct2D needs Windows 8.1 (6.3); read from ntdll, which reports the true
 * version to a process whose manifest claims less. */
static bool kset_d2d_supported(void)
{
    typedef LONG (WINAPI *fn_RtlGetVersion)(PRTL_OSVERSIONINFOW);
    static int known = -1;
    if (known < 0) {
        HMODULE nt = GetModuleHandleA("ntdll.dll");
        fn_RtlGetVersion p = nt ? (fn_RtlGetVersion)(void *)GetProcAddress(nt, "RtlGetVersion") : NULL;
        RTL_OSVERSIONINFOW vi;
        known = 0;
        memset(&vi, 0, sizeof(vi));
        vi.dwOSVersionInfoSize = sizeof(vi);
        if (p && p(&vi) == 0)
            known = (vi.dwMajorVersion > 6 ||
                     (vi.dwMajorVersion == 6 && vi.dwMinorVersion >= 3)) ? 1 : 0;
    }
    return known == 1;
}
/* Direct2D unless the stored value is "gdi" (in any case): nothing stored,
 * empty and any other word all mean Direct2D, the default. A stored choice
 * keeps winning over the default. Below Windows 8.1 the answer is GDI
 * whatever is stored, so such a window is neither layered for Direct2D nor
 * offered it. */
bool kitty_renderer_is_d2d(void)
{
    char v[16] = "";
    ReadParameterN(KI_SECTION_KITTY, KI_RENDERER, v, sizeof(v));
    return stricmp(v, "gdi") != 0 && kset_d2d_supported();
}
/* renderer=d2dcomp: Direct2D shown by a composition visual of our own on a
 * window without a redirection surface (paint-d2d.c, window.c). An older
 * KiTTY++ reads the word as plain Direct2D. */
bool kitty_renderer_is_d2dcomp(void)
{
    char v[16] = "";
    ReadParameterN(KI_SECTION_KITTY, KI_RENDERER, v, sizeof(v));
    return stricmp(v, "d2dcomp") == 0 && kset_d2d_supported();
}
/* [KiTTY] d2dgdifont=yes: Direct2D draws with the face GDI selected for the
 * window's font (windows/paint-d2d.c font_of), default no. */
bool kitty_d2d_gdi_font(void)
{
    char v[16] = "";
    ReadParameterN(KI_SECTION_KITTY, KI_D2DGDIFONT, v, sizeof(v));
    return stricmp(v, "yes") == 0;
}
/* Terminal > Renderer > Bugs: [KiTTY] d2ddisplayrepair, what a Direct2D
 * window does after a display mode or work area change (windows/window.c
 * kitty_d2d_display_repair, hknet/KiTTY#88). Read at each change, so a new
 * choice applies to open windows. */
static const struct kset_choice kset_disprepair_choices[] = {
    { KT_KSET_WD_DR_NO, "no", 0 },         { KT_KSET_WD_DR_MOVE, "move", 1 },
    { KT_KSET_WD_DR_RESIZE, "resize", 2 }, { KT_KSET_WD_DR_HIDE, "hide", 3 } };
/* 0 nothing (the default, also for an unknown word), 1 move, 2 resize,
 * 3 hide and show */
int kitty_d2d_display_repair_mode(void)
{
    char v[16] = "";
    size_t i;
    ReadParameterN(KI_SECTION_KITTY, KI_D2DDISPLAYREPAIR, v, sizeof(v));
    for (i = 0; i < lenof(kset_disprepair_choices); i++)
        if (!stricmp(v, kset_disprepair_choices[i].stored))
            return kset_disprepair_choices[i].value;
    return 0;
}
static void kset_set_framepace(int v)
{
    char buf[16];
    void kitty_pace_set_setting(const char *);
    if (v < 0) strcpy(buf, "auto"); else sprintf(buf, "%d", v);
    kitty_pace_set_setting(buf);
}
/* Appearance: how far the OSC 3008 background tint goes ([KiTTY] ctxtint,
 * percent of the way to red or yellow; windows/window.c reads it). The
 * Appearance broadcast makes every open terminal read it again. */
/* Appearance: how long the Event Log badge shows ([KiTTY] eventlognotice) */
static const struct kset_choice kset_evlognotice_choices[] = {
    { KT_APPEARANCE_EVLOG_NEVER, "0",    0 },
    { KT_APPEARANCE_EVLOG_5S,    "5",    5 },
    { KT_APPEARANCE_EVLOG_10S,   "10",   10 },
    { KT_APPEARANCE_EVLOG_30S,   "30",   30 },
    { KT_APPEARANCE_EVLOG_60S,   "60",   60 },
    { KT_APPEARANCE_EVLOG_OPEN,  "open", -1 } };
static const struct kset_choice kset_ctxtint_choices[] = {
    { KT_APPEARANCE_CTXTINT_SUBTLE, "subtle", 10 },
    { KT_APPEARANCE_CTXTINT_MEDIUM, "medium", 20 },
    { KT_APPEARANCE_CTXTINT_STRONG, "strong", 30 } };
static void kset_set_ctxtint(int v)
{
    (void)v;
    kitty_theme_announce_change();
}
/* Appearance: the OSC 3008 breadcrumb's opacity ([KiTTY] ctxbreadcrumbopacity,
 * percent; kitty/kitty_ctxcrumb.c reads it). Announced like the tint, so the
 * open terminals draw it again. */
static void kset_set_ctxcrumb(int v)
{
    (void)v;
    kitty_theme_announce_change();
}
/* ... and its place ([KiTTY] ctxbreadcrumbplace), announced the same way,
 * as the OSC 3008 switch notice's seconds ([KiTTY] osc3008ctxnotice). */
static const struct kset_choice kset_ctxcrumbplace_choices[] = {
    { KT_APPEARANCE_CRUMB_PLACE_TITLE,  "title",  0 },
    { KT_APPEARANCE_CRUMB_PLACE_WINDOW, "window", 1 } };
static const struct kset_choice kset_funkeys_choices[] = {
    { KT_KSET_FK_XTERM216, "xterm216", FUNKY_XTERM_216 },   /* the built-in default */
    { KT_KSET_FK_TILDE,    "tilde",    FUNKY_TILDE },
    { KT_KSET_FK_LINUX,    "linux",    FUNKY_LINUX },
    { KT_KSET_FK_XTERMR6,  "xtermr6",  FUNKY_XTERM },
    { KT_KSET_FK_VT400,    "vt400",    FUNKY_VT400 },
    { KT_KSET_FK_VT100P,   "vt100p",   FUNKY_VT100P },
    { KT_KSET_FK_SCO,      "sco",      FUNKY_SCO } };
static const struct kset_choice kset_second_launcher_choices[] = {
    { KT_KSET_LA_SECOND_EXITS, "yes", 1 }, { KT_KSET_LA_SECOND_STARTS, "no", 0 } };
/* [Launcher] traydblclick: what a double click on the tray icon opens */
static const struct kset_choice kset_launcher_dblclick_choices[] = {
    { KT_KSET_LA_DBL_CONFIG, "config", 0 }, { KT_KSET_LA_DBL_MANAGE, "manage", 1 },
    { KT_KSET_LA_DBL_QUICK, "quickconnect", 2 },
    { KT_KSET_LA_DBL_QUICKSERIAL, "quickconnectserial", 3 } };
/* [KiTTY] urlsessions: what an ssh:// or telnet:// link opens */
static const struct kset_choice kset_urlsessions_choices[] = {
    { KT_URLSESS_OPEN_DEFAULT, "no", 0 }, { KT_URLSESS_OPEN_SAVED, "yes", 1 } };
/* Security: weakcrypto (ssh/transport2.c kitty_weakcrypto_refused) */
static const struct kset_choice kset_weakcrypto_choices[] = {
    { KT_SECURITY_WEAKCRYPTO_PROMPT, "prompt", 0 },
    { KT_SECURITY_WEAKCRYPTO_REFUSE, "refuse", 1 } };
static const struct kset_choice kset_pwprot_choices[] = {
    { KT_KSET_STORAGE_PWPROT_MASTER, "master", 0 },
    { KT_KSET_STORAGE_PWPROT_DPAPI,  "dpapi",  1 },
    { KT_KSET_STORAGE_PWPROT_LEGACY, "legacy", 2 } };

static const struct kset_key kset_keys[] = {
    /* Terminal windows + Shortcuts */
    { INIT_SECTION, KI_SHORTCUTS,      KSET_BOOL, false, GetShortcutsFlag, SetShortcutsFlag, NULL, 0, 0, 1 },
    { INIT_SECTION, KI_MOUSESHORTCUTS, KSET_BOOL, false, GetMouseShortcutsFlag, SetMouseShortcutsFlag, NULL, 0, 0, 1 },
    { INIT_SECTION, KI_HYPERLINK,      KSET_BOOL, false, GetHyperlinkFlag, SetHyperlinkFlag, NULL, 0, 0, 1 },
    { INIT_SECTION, KI_FUNKEYS,        KSET_CHOICE, false, GetFunkeysDefault, SetFunkeysDefault, NULL, 0, 0, FUNKY_XTERM_216,
      NULL, NULL, kset_funkeys_choices, lenof(kset_funkeys_choices) },
    { INIT_SECTION, KI_PASTESIZE,      KSET_INT, false, GetPasteSize, SetPasteSize, NULL, 0, 100000000, 5120 },
    { INIT_SECTION, KI_DEBUG,          KSET_BOOL, false, kset_get_debug, kset_set_debug, NULL, 0, 0, 0 },
    /* Security > Windows Event Log: each program reads its switch once, when
     * it starts (kitty_winevent.h), so the store is the value */
    { INIT_SECTION, KI_SESSIONEVENTLOG,  KSET_BOOL, false, NULL, NULL, NULL, 0, 0, 0 },
    { INIT_SECTION, KI_CLIEVENTLOG,      KSET_BOOL, false, NULL, NULL, NULL, 0, 0, 0 },
    { INIT_SECTION, KI_KITTYGENEVENTLOG, KSET_BOOL, false, NULL, NULL, NULL, 0, 0, 0 },
    /* Security > Host keys: accept-new for every session, and the host key
     * update (kitty_hostkey_acceptnew.h, kitty_hostkeys00.h) */
    { INIT_SECTION, KI_AUTOSTORESSHKEY,  KSET_BOOL, false, kset_get_acceptnew, kitty_hostkey_accept_new_set_all, NULL, 0, 0, 0 },
    { INIT_SECTION, KI_UPDATEHOSTKEYS,   KSET_CHOICE, false, kset_get_hk00, kitty_hk00_set_mode, NULL, 0, 0, KHK00_MODE_YES,
      NULL, NULL, kset_hk00_choices, lenof(kset_hk00_choices) },
    { INIT_SECTION, KI_HOSTKEYSPERTYPE,  KSET_INT, false, kset_get_hk00_pertype, kitty_hk00_set_pertype, NULL,
      1, KHK00_PERTYPE_MAX, KHK00_PERTYPE_DEFAULT },
    /* Automation */
    { INIT_SECTION, KI_INITDELAY,      KSET_SECS, false, NULL, NULL, &init_delay, 0, 0, 2000 },
    { INIT_SECTION, KI_BCDELAY,        KSET_INT, false, NULL, NULL, &between_char_delay, 0, 10000, 0 },
    { INIT_SECTION, KI_INTERNALDELAY,  KSET_INT, false, NULL, NULL, &internal_delay, 1, 10000, 10 },
    { INIT_SECTION, KI_COMMANDDELAY,   KSET_SECS, false, NULL, NULL, &autocommand_delay, 5, 0, 50 },
    { INIT_SECTION, KI_SCRIPTMODE,     KSET_BOOL, false, kitty_script_enabled, kitty_script_set_enabled, NULL, 0, 0, 1 },
    { INIT_SECTION, KI_SCRIPTFILEFILTER, KSET_TEXT, false, NULL, NULL, NULL, 0, 0, 0 },
    { INIT_SECTION, KI_SENDCMDMODE,    KSET_BOOL, false, kitty_broadcast_default, kitty_broadcast_set_enabled, NULL, 0, 0, 0 },
    { INIT_SECTION, KI_SCRIPTBRIDGE,   KSET_CHOICE, false, kitty_sbridge_level, kitty_sbridge_set_level, NULL, 0, 0, 0,
      NULL, NULL, kset_scriptbridge_choices, lenof(kset_scriptbridge_choices) },
    /* The installation's group key. Empty in the store = derived (kitty.c);
     * the Broadcast leaf's own handler drives this row, not KSET_TEXTBOX,
     * because the field SHOWS the derived key when nothing is stored. */
    { INIT_SECTION, KI_SENDCMDGROUP,   KSET_TEXT, false, NULL, NULL, NULL, 0, 0, 0, NULL, kitty_broadcast_set_group },
    /* The installation's script bridge key, the same shape: empty in the
     * store = derived (kitty_scriptbridge.c), the Script bridge leaf's own
     * handler drives the row. */
    { INIT_SECTION, KI_SCRIPTBRIDGEKEY, KSET_TEXT, false, NULL, NULL, NULL, 0, 0, 0, NULL, kitty_sbridge_set_install_key },
    /* Window & display */
    { INIT_SECTION, KI_WINTITLE,       KSET_BOOL, false, GetTitleBarFlag, SetTitleBarFlag, NULL, 0, 0, 1 },
    /* how long a notice of kitty.exe stays when nothing else sets its time;
     * read at each notice (GetNoticeSeconds), so a change applies at once */
    { INIT_SECTION, KI_NOTICESECONDS,  KSET_INT, false, NULL, NULL, NULL, 1, 600, 15 },
    /* Security > SSH key authentication: seconds to wait for a busy agent
     * pipe, read at each agent request (kitty_win.c, the console tools) */
    { INIT_SECTION, KI_AGENTPIPEWAIT,  KSET_INT, false, NULL, NULL, NULL, 0, 60, 5 },
    { INIT_SECTION, KI_AGENTWMCOPYDATA, KSET_BOOL, false, NULL, NULL, NULL, 0, 0, 1 },
    /* Security > Terminal windows: read at each Copy All (windows/window.c) */
    { INIT_SECTION, KI_COPYALLREMOTE,   KSET_BOOL, false, NULL, NULL, NULL, 0, 0, 0 },
    /* read at each weak-crypto prompt (kitty_win.c, the console tools) */
    { INIT_SECTION, KI_WEAKCRYPTO,     KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, 0,
      NULL, NULL, kset_weakcrypto_choices, lenof(kset_weakcrypto_choices) },
    /* read at each connection (kitty_win.c, the console tools) */
    { INIT_SECTION, KI_HOSTKEYMIGRATION, KSET_BOOL, false, NULL, NULL, NULL, 0, 0, 1 },
    /* Security > Algorithms: read at each connection and when the
     * configuration window opens outside a session (kitty_algbaseline.h).
     * The lists have their own handler (kitty_config_upstream.c). */
    { INIT_SECTION, KI_CRYPTOBASELINE, KSET_BOOL, false, NULL, NULL, NULL, 0, 0, 0 },
    { INIT_SECTION, KI_BASELINECIPHER, KSET_TEXT, false, NULL, NULL, NULL, 0, 0, 0 },
    { INIT_SECTION, KI_BASELINEMAC,    KSET_TEXT, false, NULL, NULL, NULL, 0, 0, 0 },
    { INIT_SECTION, KI_BASELINEKEX,    KSET_TEXT, false, NULL, NULL, NULL, 0, 0, 0 },
    { INIT_SECTION, KI_BASELINEHOSTKEY, KSET_TEXT, false, NULL, NULL, NULL, 0, 0, 0 },
    /* System > Session Integration: read when a link starts kitty.exe
     * (GetUrlSessionsFlag), so a change applies to the next link */
    { INIT_SECTION, KI_URLSESSIONS,    KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, 0,
      NULL, NULL, kset_urlsessions_choices, lenof(kset_urlsessions_choices) },
    /* read after each first login to a new host (GetOfferSessionFlag) */
    { INIT_SECTION, KI_OFFERSESSION,   KSET_BOOL, false, NULL, NULL, NULL, 0, 0, 1 },
    { INIT_SECTION, KI_PSOVERLAY,      KSET_BOOL, false, GetPsOverlayFlag, SetPsOverlayFlag, NULL, 0, 0, 1 },
    { INIT_SECTION, KI_SIZE,           KSET_BOOL, false, GetSizeFlag, SetSizeFlag, NULL, 0, 0, 0 },
    { INIT_SECTION, KI_WINROLL,        KSET_BOOL, false, GetWinrolFlag, SetWinrolFlag, NULL, 0, 0, 1 },
    { INIT_SECTION, KI_CTRLTAB,        KSET_BOOL, false, GetCtrlTabFlag, SetCtrlTabFlag, NULL, 0, 0, 1 },
    { INIT_SECTION, KI_TRANSPARENCY,   KSET_BOOL, false, GetTransparencyFlag, SetTransparencyEnabled, NULL, 0, 0, 1 },
    /* COLORTERM / TERM_PROGRAM defaults: the next connection reads it */
    { INIT_SECTION, KI_SENDTERMENV,    KSET_BOOL, false, GetSendTermEnvFlag, SetSendTermEnvFlag, NULL, 0, 0, 1 },
    /* No setter: the renderer is read when a window is created, and choosing
     * Direct2D leaves window transparency alone - a Direct2D window where
     * transparency is allowed is layered from its creation (windows/window.c),
     * so the two go together. Default Direct2D (kitty_renderer_is_d2d); with
     * nothing stored a Windows below 8.1 shows GDI (the refresh below). */
    { INIT_SECTION, KI_RENDERER,       KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, 1,
      NULL, NULL, kset_renderer_choices, lenof(kset_renderer_choices) },
    /* read when a Direct2D window is created (kitty_d2d_gdi_font) */
    { INIT_SECTION, KI_D2DGDIFONT,     KSET_BOOL, false, NULL, NULL, NULL, 0, 0, 0 },
    /* read at each display change (kitty_d2d_display_repair_mode) */
    { INIT_SECTION, KI_D2DDISPLAYREPAIR, KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, 0,
      NULL, NULL, kset_disprepair_choices, lenof(kset_disprepair_choices) },
    { INIT_SECTION, KI_FRAMEPACE,     KSET_CHOICE, false, NULL, kset_set_framepace, NULL, 0, 0, -1,
      NULL, NULL, kset_framepace_choices, lenof(kset_framepace_choices) },
    { INIT_SECTION, KI_CTXTINT,        KSET_CHOICE, false, NULL, kset_set_ctxtint, NULL, 0, 0, 10,
      NULL, NULL, kset_ctxtint_choices, lenof(kset_ctxtint_choices) },
    { INIT_SECTION, KI_CTXBREADCRUMBOPACITY, KSET_INT, false, NULL, kset_set_ctxcrumb, NULL, 40, 100, 70 },
    { INIT_SECTION, KI_CTXBREADCRUMBPLACE, KSET_CHOICE, false, NULL, kset_set_ctxcrumb, NULL, 0, 0, 0,
      NULL, NULL, kset_ctxcrumbplace_choices, lenof(kset_ctxcrumbplace_choices) },
    /* the one-line notices on a switch (OSC 3008, OSC 7501), seconds, 0 =
     * never. OSC 3008: read once per process, again on the announcement
     * (windows/window.c kitty_ctx_switch_notice). OSC 7501: read at every
     * notice (kitty_switchnotice_seconds). */
    { INIT_SECTION, KI_OSC3008CTXNOTICE, KSET_INT, false, NULL, kset_set_ctxcrumb, NULL, 0, 10, 2 },
    { INIT_SECTION, KI_OSC7501NOTICE,    KSET_INT, false, NULL, NULL, NULL, 0, 10, 2 },
    /* the Event Log badge: never, seconds or until the Event Log opens,
     * read once per process, again on the announcement (windows/window.c
     * kitty_evlog_notice_secs) */
    { INIT_SECTION, KI_EVENTLOGNOTICE,   KSET_CHOICE, false, NULL, kset_set_ctxcrumb, NULL, 0, 0, 5,
      NULL, NULL, kset_evlognotice_choices, lenof(kset_evlognotice_choices) },
    { INIT_SECTION, KI_BGIMAGE,        KSET_BOOL, false, GetBackgroundImageFlag, SetBackgroundImageFlag, NULL, 0, 0, 0 },
    { INIT_SECTION, KI_SLIDEDELAY,     KSET_INT, false, NULL, NULL, &ImageSlideDelay, 0, 86400, 0 },
    { INIT_SECTION, KI_SHRINKBITMAP,   KSET_BOOL, false, GetShrinkBitmapEnable, SetShrinkBitmapEnable, NULL, 0, 0, 1 },
    { INIT_SECTION, KI_TRAYMODE,       KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, 0,
      NULL, NULL, kset_traymode_choices, lenof(kset_traymode_choices) },
    { INIT_SECTION, KI_ICONFILE,       KSET_FILE, false, NULL, NULL, NULL, 0, 0, 0, kset_get_iconfile, SetIconFile },
    /* read when the launcher menu or Manage Sessions' list is built
     * (kitty_session_icons_on), so a change shows in the next one. The
     * Session panel's list follows at once (a new layout). */
    { INIT_SECTION, KI_SESSIONICONS,   KSET_BOOL, false, NULL, kitty_config_session_icons_changed, NULL, 0, 0, 0 },
    { KI_SECTION_PRINT, KI_PRINT_HEIGHT,              KSET_INT, false, NULL, NULL, &PrintCharSize, 1, 10000, 100 },
    { KI_SECTION_PRINT, KI_PRINT_MAXLINE,             KSET_INT, false, NULL, NULL, &PrintMaxLinePerPage, 1, 1000, 60 },
    { KI_SECTION_PRINT, KI_PRINT_MAXCHAR,             KSET_INT, false, NULL, NULL, &PrintMaxCharPerLine, 1, 1000, 85 },
    { KI_SECTION_FONTFALLBACK, KI_FONTFALLBACK_ACTIVE,       KSET_BOOL, false, GetFontFallbackFlag, SetFontFallbackFlag, NULL, 0, 0, 1 },
    { KI_SECTION_FONTFALLBACK, KI_FONTFALLBACK_FALLBACK,     KSET_TEXT, false, NULL, NULL, NULL, 0, 0, 0, NULL, kitty_fontfallback_apply_list },
    /* Connection & reconnect */
    { INIT_SECTION, KI_AUTORECONNECT,  KSET_BOOL, false, GetAutoreconnectFlag, SetAutoreconnectFlag, NULL, 0, 0, 1 },
    { INIT_SECTION, KI_RECONNECTDELAY, KSET_INT, false, GetReconnectDelay, SetReconnectDelay, NULL, 1, 3600, 5 },
    { INIT_SECTION, KI_RECONNECTMAXDELAY, KSET_INT, false, GetReconnectMaxDelay, SetReconnectMaxDelay, NULL, 1, 86400, 300 },
    { INIT_SECTION, KI_RECONNECTBACKOFF,  KSET_INT, false, GetReconnectBackoff, SetReconnectBackoff, NULL, 1, 10, 2 },
    { INIT_SECTION, KI_RECONNECT_DNS,         KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, -1,
      NULL, NULL, kset_rc_choices, lenof(kset_rc_choices) },
    { INIT_SECTION, KI_RECONNECT_TCP,         KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, -1,
      NULL, NULL, kset_rc_choices, lenof(kset_rc_choices) },
    { INIT_SECTION, KI_RECONNECT_PRELOGIN,    KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, 3,
      NULL, NULL, kset_rc_choices, lenof(kset_rc_choices) },
    { INIT_SECTION, KI_RECONNECT_AGENTLOCKED, KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, -2,
      NULL, NULL, kset_rc_agent_choices, lenof(kset_rc_agent_choices) },
    { INIT_SECTION, KI_RECONNECT_PROMPT,      KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, 0,
      NULL, NULL, kset_rc_choices, lenof(kset_rc_choices) },
    { INIT_SECTION, KI_RECONNECT_NOKEY,       KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, 0,
      NULL, NULL, kset_rc_choices, lenof(kset_rc_choices) },
    { INIT_SECTION, KI_RECONNECT_LOGINCLOSED, KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, 1,
      NULL, NULL, kset_rc_choices, lenof(kset_rc_choices) },
    { INIT_SECTION, KI_RECONNECT_REFUSED,     KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, 0,
      NULL, NULL, kset_rc_choices, lenof(kset_rc_choices) },
    { INIT_SECTION, KI_RECONNECT_OTHER,       KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, 1,
      NULL, NULL, kset_rc_choices, lenof(kset_rc_choices) },
    { INIT_SECTION, KI_PROXYCHAINMAX,  KSET_INT, false, GetProxyChainMax, SetProxyChainMax, NULL, 1, 100, 5 },
    { INIT_SECTION, KI_USERPASSSSHNOSAVE, KSET_BOOL, false, GetUserPassSSHNoSave, SetUserPassSSHNoSave, NULL, 0, 0, 0 },
    { INIT_SECTION, KI_MODALERRORS,    KSET_BOOL, false, GetModalErrorsFlag, SetModalErrorsFlag, NULL, 0, 0, 0 },
    { INIT_SECTION, KI_MODALNEWHOSTKEYCONFIRMATION, KSET_CHOICE, false,
      GetModalNewHostKeyConfirmationFlag, SetModalNewHostKeyConfirmationFlag, NULL, 0, 0, 1,
      NULL, NULL, kset_prompt_choices, lenof(kset_prompt_choices) },
    { INIT_SECTION, KI_MODALCHANGEDHOSTKEYCONFIRMATION, KSET_CHOICE, false,
      GetModalChangedHostKeyConfirmationFlag, SetModalChangedHostKeyConfirmationFlag, NULL, 0, 0, 1,
      NULL, NULL, kset_prompt_choices, lenof(kset_prompt_choices) },
    { INIT_SECTION, KI_MODALWEAKKEYCONFIRMATION, KSET_CHOICE, false,
      GetModalWeakKeyConfirmationFlag, SetModalWeakKeyConfirmationFlag, NULL, 0, 0, 1,
      NULL, NULL, kset_prompt_choices, lenof(kset_prompt_choices) },
    { INIT_SECTION, KI_SSHVERSION,     KSET_TEXT, false, NULL, NULL, NULL, 0, 0, 0, get_sshver, set_sshver },
    /* Security > Application Notification: the note every KiTTY++ process
     * shows once, in the notice window (kitty/kitty_notes.c). */
    { INIT_SECTION, KI_NOTES,          KSET_MULTITEXT, false, NULL, NULL, NULL, 0, 0, 0,
      NULL, kitty_notes_set_running },
    { INIT_SECTION, KI_NOTESONCE,      KSET_BOOL, false, NULL, NULL, NULL, 0, 0, 0 },
    /* Transfers & Tools */
    /* Shown from the STORE, not the running value: the startup search fills
     * PSCPPath in memory with what it found, and showing that here made a
     * cleared field look as if the path had come back. */
    { INIT_SECTION, KI_PSCPPATH,       KSET_FILE, false, NULL, NULL, NULL, 0, 0, 0, NULL, SetPSCPPath },
    { INIT_SECTION, KI_PSCPPORT,       KSET_TEXT, false, NULL, NULL, NULL, 0, 0, 0, kset_get_pscpport, NULL },
    { INIT_SECTION, KI_DOWNLOADDIR,   KSET_FILE, false, NULL, NULL, NULL, 0, 0, 0 },   /* a folder row (FILTER_FOLDERS): the handler must drive it as a file-select, not an edit box */
    { INIT_SECTION, KI_UPLOADDIR,     KSET_FILE, false, NULL, NULL, NULL, 0, 0, 0 },   /* a folder row too: the local Default Upload Folder */
    { INIT_SECTION, KI_TRANSFERNOTIFICATION, KSET_BOOL, false, NULL, NULL, NULL, 0, 0, 1 },
    /* Transfers & Tools > OSC 5113 (kitten): the global defaults a session
     * follows until it sets its own (Connection > File-Transfer-Settings) */
    { INIT_SECTION, KI_TRANSFERMAXMB, KSET_INT, false, NULL, NULL, NULL, 0, 0, 1024 },   /* max 0 = unbounded; 0 = no limit */
    { INIT_SECTION, KI_TRANSFERFULLPATH, KSET_BOOL, false, NULL, NULL, NULL, 0, 0, 0 },
    /* Launcher: a separate process, which reads each of these from the store
     * when it uses it (reload at every menu rebuild, see kset_write) */
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_RELOAD,           KSET_BOOL, false, NULL, NULL, NULL, 0, 0, 1 },
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_ALREADYRUNCHECK,  KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, 1,
      NULL, NULL, kset_second_launcher_choices, lenof(kset_second_launcher_choices) },
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_DBLCLICK,         KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, 0,
      NULL, NULL, kset_launcher_dblclick_choices, lenof(kset_launcher_dblclick_choices) },
    /* Quick Connect Serial in the tray menu (hknet/KiTTY#86) */
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_TRAYQUICKSERIAL,  KSET_BOOL, false, NULL, NULL, NULL, 0, 0, 0 },
    /* empty = no global hotkey; written once the typing stops (KSET_TEXT) */
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_GLOBALHOTKEY,     KSET_TEXT, false, NULL, NULL, NULL, 0, 0, 0 },
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_EXITWITHWORKPLACE, KSET_BOOL, false, NULL, NULL, NULL, 0, 0, 1 },
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_NOTICESECONDS,    KSET_INT, false, NULL, NULL, NULL, 1, 600, 15 },
    /* read by the TERMINAL when a launcher hides it (windows/window.c) */
    { KI_SECTION_LAUNCHER, KI_LAUNCHER_UNHIDEAFTER,      KSET_INT, false, NULL, NULL, NULL, 0, 3600, 3 },
    /* Connection > ZModem: the global switch (the panel borrows the handler) */
    { INIT_SECTION, KI_ZMODEM,         KSET_BOOL, false, GetZModemFlag, SetZModemFlag, NULL, 0, 0, 1 },
    /* Storage & Backup: the folder-store password policy, read at save time */
    { INIT_SECTION, KI_PORTABLEPASSWORDPROTECTION, KSET_CHOICE, false, NULL, NULL, NULL, 0, 0, 0,
      NULL, NULL, kset_pwprot_choices, lenof(kset_pwprot_choices) },
};

/* The banner preview under the client-version field (Connections leaf). */
dlgcontrol *kset_sshver_preview = NULL;
static void kset_show_banner(dlgparam *dlg)
{
    char banner[128], line[200];
    if (!kset_sshver_preview)
        return;
    kitty_ssh_banner_preview(banner, sizeof(banner));
    snprintf(line, sizeof(line), KT_KSET_CN_SSHVERSION_PREVIEW, banner);
    dlg_label_change(kset_sshver_preview, dlg, line);
}

const struct kset_key *kset_find(const char *key)
{
    for (size_t i = 0; i < lenof(kset_keys); i++)
        if (!strcmp(kset_keys[i].key, key))
            return &kset_keys[i];
    return NULL;
}

/* The stored value in full (sfree it); "" when it is not set. */
static char *kset_read_dup(const struct kset_key *k)
{
    if (k->file_only) {
        const char *ini = GetKittyIniFile();
        char *v = (ini && ini[0]) ? kitty_read_ini_dup(ini, k->section, k->key) : NULL;
        return v ? v : dupstr("");
    }
    return ReadParameterDup(k->section, k->key);
}

/* Into a caller's buffer, for the short values (numbers, keywords): 1 when
 * it is set and fits in full; one that does not fit counts as not set,
 * never as a cut value. */
static int kset_read(const struct kset_key *k, char *buf, size_t size)
{
    char *v = kset_read_dup(k);
    int ok = v[0] && strlen(v) < size;
    buf[0] = '\0';
    if (ok)
        strcpy(buf, v);
    sfree(v);
    return ok;
}

/* A failed write used to go unnoticed: the panel showed the new value, the
 * next start the old one. It is reported now, once per setting until that
 * setting stores again - an edit box writes on every keystroke. A box per
 * character would be worse than none. */
/* 1 stored. 0 not: reported once per setting in a row, and the caller
 * leaves the running value alone and shows the stored one again
 * (kitty_kset_handler). */
int kset_write(const struct kset_key *k, const char *text)
{
    static const struct kset_key *failed_last = NULL;
    const char *ini = GetKittyIniFile();
    int ok = 1;
    if (k->file_only) {
        if (ini && ini[0] && !GetReadOnlyFlag())
            ok = writeINI(ini, k->section, k->key, text);
    } else {
        ok = WriteParameterNoReport(k->section, (char *)k->key, (char *)text);
    }
    if (ok) {
        if (failed_last == k) failed_last = NULL;
        /* A running launcher rebuilds its menu on the refresh broadcast, and
         * reads [Launcher] reload at that rebuild: unticking "Keep my
         * hand-edited launcher menu" reached it only at the next Save or
         * Refresh. Ticked, the refresh leaves the hand-edited menu alone.
         * The same refresh registers the global hotkey again. It also adds
         * or removes Quick Connect Serial. */
        if (!strcmp(k->section, KI_SECTION_LAUNCHER) &&
            (!strcmp(k->key, KI_LAUNCHER_RELOAD) ||
             !strcmp(k->key, KI_LAUNCHER_GLOBALHOTKEY) ||
             !strcmp(k->key, KI_LAUNCHER_TRAYQUICKSERIAL)))
            kitty_notify_launcher_sessions_changed();
        return 1;
    }
    if (failed_last != k) {
        DWORD err = GetLastError();
        char *where, *msg;
        failed_last = k;
        if (k->file_only || IniFileFlag == SAVEMODE_DIR)
            where = dupstr(ini && ini[0] ? ini : "kitty.ini");
        else
            where = dupprintf("HKCU\\%s", kitty_registry_base());
        msg = dupprintf(KT_KSET_WRITE_FAILED_FMT, k->section, k->key, where,
                        kitty_win_reason(err));
        MessageBox(NULL, msg, KT_CAP_ERROR, MB_OK | MB_ICONERROR);
        sfree(msg);
        sfree(where);
    }
    return 0;
}

/*
 * A write held back until the typing stops.
 *
 * The configuration box has no Save and reports EVENT_VALCHANGE for every
 * keystroke, which is right for a port number and wrong for a paragraph: the
 * Application Notification would write the whole note to the store once per
 * character. Windows delivers EN_KILLFOCUS for a plain edit box to
 * windows/controls.c, which turns it into no handler event at all, so there
 * is nothing to write "on leaving the field" from; instead the text is
 * remembered here and written when one of three things happens - a second
 * passes with no further keystroke (the box's own one-second tick), the
 * panel is switched, or the box closes.
 *
 * One row at a time is enough: only one field defers, and moving to another
 * panel flushes before anything else can.
 */
static const struct kset_key *kset_deferred_key = NULL;
static char *kset_deferred_text = NULL;    /* in full; set with the key */
static int kset_deferred_quiet = 0;    /* ticks since the last keystroke */

void kset_defer_write(const struct kset_key *k, const char *text)
{
    /* copied first: `text` may be the held text itself */
    char *t = dupstr(text ? text : "");
    if (kset_deferred_key && kset_deferred_key != k)
        kset_write(kset_deferred_key, kset_deferred_text);
    kset_deferred_key = k;
    sfree(kset_deferred_text);
    kset_deferred_text = t;
    kset_deferred_quiet = 0;
}

/* Write it now. Called on a panel switch and when the box closes
 * (windows/dialog.c), and from the tick below once the typing has stopped. */
void kitty_cfgbox_flush_pending(void)
{
    if (!kset_deferred_key)
        return;
    kset_write(kset_deferred_key, kset_deferred_text);
    kset_deferred_key = NULL;
    sfree(kset_deferred_text);
    kset_deferred_text = NULL;
    kset_deferred_quiet = 0;
}

/* One second of quiet is the end of a burst of typing. */
static void kset_deferred_tick(void)
{
    if (!kset_deferred_key)
        return;
    if (++kset_deferred_quiet >= 1)
        kitty_cfgbox_flush_pending();
}

/* The running value, or the store, or the default - in that order. */
int kset_get_int(const struct kset_key *k)
{
    char buf[64];
    if (k->get) return k->get();
    if (k->var) return *k->var < k->min ? k->min : *k->var;   /* -1 = unset shows as the floor */
    if (kset_read(k, buf, sizeof(buf))) {
        if (k->kind == KSET_BOOL)
            return !stricmp(buf, "yes") ? 1 : !stricmp(buf, "no") ? 0 : k->dflt;
        return atoi(buf);
    }
    return k->dflt;
}

/* A switch whose checkbox shows the OPPOSITE of what its key stores.
 * [Launcher] reload=yes lets the launcher rebuild its menu from the saved
 * sessions, and is the default; the box is the exception a person chooses,
 * "keep my hand-edited menu", so a tick stores reload=no. */
static bool kset_shown_reversed(const struct kset_key *k)
{
    return !strcmp(k->key, KI_LAUNCHER_RELOAD);
}

static void kset_set_int(const struct kset_key *k, int v)
{
    if (k->set) k->set(v);
    else if (k->var) *k->var = v;
}

/* The algorithm baseline's lists (kitty_config_upstream.c): the stored
 * text in full (sfree it), "" when it is not set */
char *kitty_kset_read_text(const struct kset_key *k)
{
    return kset_read_dup(k);
}

/* The registry name is the key, in its section's subkey for a sectioned
 * section (kitty_settings_section_subkey). A kitty.ini-only key is not in a
 * policy yet. */
bool kitty_kset_policy_held(const void *kset_key)
{
    const struct kset_key *k = (const struct kset_key *)kset_key;
    return k && !k->file_only &&
           kitty_settings_policy_source_in(k->section, k->key, -1) !=
               KS_SOURCE_NONE;
}

void kitty_kset_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    const struct kset_key *k = (const struct kset_key *)ctrl->context.p;
    char buf[64];     /* numbers and keywords; text values are held in full */

    if (!k)
        return;
    if (event == EVENT_REFRESH) {
        cfgwin_refreshing = 1;      /* dlg_*_set fires VALCHANGE - never write a refresh */
        switch (k->kind) {
          case KSET_BOOL:
            dlg_checkbox_set(ctrl, dlg, (kset_get_int(k) != 0) != kset_shown_reversed(k));
            break;
          case KSET_INT:
            sprintf(buf, "%d", kset_get_int(k));
            dlg_editbox_set(ctrl, dlg, buf);
            break;
          case KSET_SECS:
            sprintf(buf, "%g", kset_get_int(k) / 1000.0);
            dlg_editbox_set(ctrl, dlg, buf);
            break;
          case KSET_TEXT: {
            char *v = (k->get_str && k->get_str()) ? dupstr(k->get_str())
                                                  : kset_read_dup(k);
            dlg_editbox_set(ctrl, dlg, v);
            sfree(v);
            if (!strcmp(k->key, KI_SSHVERSION))
                kset_show_banner(dlg);
            break;
          }
          case KSET_MULTITEXT: {
            /* The store holds one escaped line; the box shows the lines. A
             * write this field is still holding back is the newer text: a
             * refresh that landed inside that second would otherwise put
             * the stale stored value back over what is being typed. */
            char *stored = (kset_deferred_key == k && kset_deferred_text) ?
                dupstr(kset_deferred_text) : kset_read_dup(k);
            /* decoded, every line end may become CR LF: twice the room */
            size_t dn = strlen(stored) * 2 + 1;
            char *text = snewn(dn, char);
            kitty_notes_decode(stored, text, dn);
            dlg_editbox_set(ctrl, dlg, text);
            sfree(text);
            sfree(stored);
            break;
          }
          case KSET_FILE: {
            Filename *fn;
            char *v = (k->get_str && k->get_str()) ? dupstr(k->get_str())
                                                  : kset_read_dup(k);
            fn = filename_from_str(v);
            sfree(v);
            dlg_filesel_set(ctrl, dlg, fn);
            filename_free(fn);
            break;
          }
          case KSET_CHOICE: {
            int cur = -2, i;
            char *other = NULL;        /* eventlognotice: seconds none of the choices */
            if (k->get || k->var) {
                cur = kset_get_int(k);
            } else {
                /* no running value: match the stored text, else the default */
                bool matched = false;
                cur = k->dflt;
                buf[0] = '\0';
                if (kset_read(k, buf, sizeof(buf)))
                    for (i = 0; i < k->nchoices; i++)
                        if (!stricmp(buf, k->choices[i].stored)) { cur = k->choices[i].value; matched = true; break; }
                /* The Event Log badge takes any number of seconds from
                 * kitty.ini (1-3600): one of those is shown as an extra
                 * entry, selected, so the box shows what is in force. */
                if (!matched && !strcmp(k->key, KI_EVENTLOGNOTICE) && buf[0] &&
                    strspn(buf, "0123456789") == strlen(buf) && atoi(buf) > 0) {
                    other = dupprintf(KT_APPEARANCE_EVLOG_OTHER_FMT,
                                      atoi(buf) > 3600 ? "3600" : buf);
                    cur = -100;
                }
                /* The renderer's default is Direct2D, which a Windows below
                 * 8.1 cannot use: with no stored choice show GDI, what the
                 * window really paints with there. */
                if (!matched && !strcmp(k->key, KI_RENDERER) && !kset_d2d_supported())
                    cur = 0;
            }
            dlg_update_start(ctrl, dlg);
            dlg_listbox_clear(ctrl, dlg);
            for (i = 0; i < k->nchoices; i++) {
                const char *name = k->choices[i].name;
                /* Direct2D on a Windows below 8.1: offered, labelled as such,
                 * and refused when picked (a plain combo box cannot grey
                 * one entry) */
                if (!strcmp(k->key, KI_RENDERER) && k->choices[i].value >= 1 &&
                    !kset_d2d_supported())
                    name = k->choices[i].value == 2 ? KT_KSET_WD_RENDERER_D2DCOMP_OLD
                                                    : KT_KSET_WD_RENDERER_D2D_OLD;
                dlg_listbox_addwithid(ctrl, dlg, name, k->choices[i].value);
            }
            if (other) {
                dlg_listbox_addwithid(ctrl, dlg, other, cur);
                dlg_listbox_select(ctrl, dlg, k->nchoices);
                sfree(other);
            }
            for (i = 0; i < k->nchoices; i++)
                if (k->choices[i].value == cur) { dlg_listbox_select(ctrl, dlg, i); break; }
            dlg_update_done(ctrl, dlg);
            break;
          }
        }
        cfgwin_refreshing = 0;
        /* a policy key's value: shown, greyed (label included) */
        if (kitty_kset_policy_held(k))
            kitty_dlg_enable(ctrl, dlg, false);
    } else if (event == EVENT_VALCHANGE && !cfgwin_refreshing &&
               kitty_kset_policy_held(k)) {
        /* a held setting: nothing written, the policy's value shown again
         * (a click sent to the greyed control still flips it on screen) */
        dlg_refresh(ctrl, dlg);
    } else if (event == EVENT_VALCHANGE && !cfgwin_refreshing) {
        /* A write that fails changes nothing: the running value stays, and
         * the control shows the stored value again (dlg_refresh re-enters
         * this handler with EVENT_REFRESH). In a number or text field every
         * keystroke is a write, so a store that cannot be written takes no
         * typing there - nothing typed could be kept. */
        switch (k->kind) {
          case KSET_BOOL: {
            int on = (dlg_checkbox_get(ctrl, dlg) != 0) != kset_shown_reversed(k) ? 1 : 0;
            if (kset_write(k, on ? "yes" : "no"))
                kset_set_int(k, on);
            else
                dlg_refresh(ctrl, dlg);
            break;
          }
          case KSET_INT: {
            char *s = dlg_editbox_get(ctrl, dlg);
            if (s[0]) {
                /* stored as it will be USED: clamped to what the code accepts */
                int v = atoi(s);
                if (v < k->min) v = k->min;
                if (k->max > 0 && v > k->max) v = k->max;
                sprintf(buf, "%d", v);
                if (kset_write(k, buf))
                    kset_set_int(k, v);
                else
                    dlg_refresh(ctrl, dlg);
            }
            sfree(s);
            break;
          }
          case KSET_SECS: {
            char *s = dlg_editbox_get(ctrl, dlg);
            if (s[0]) {
                double secs = atof(s);
                int ms = (int)(secs * 1000.0 + 0.5);
                if (ms < k->min) ms = k->min;
                sprintf(buf, "%g", ms / 1000.0);
                if (kset_write(k, buf))
                    kset_set_int(k, ms);
                else
                    dlg_refresh(ctrl, dlg);
            }
            sfree(s);
            break;
          }
          case KSET_TEXT: {
            char *s = dlg_editbox_get(ctrl, dlg);
            int stored;
            /* The launcher's global hotkey is not written while typing at
             * all: its Apply button checks and stores it
             * (kitty_launcher_hotkey_check, global). Every write makes a
             * running launcher register it again, and "Ctrl+Alt+K" typed
             * key by key passes through "Ctrl+A", which it would take from
             * every program. */
            if (!strcmp(k->section, KI_SECTION_LAUNCHER) &&
                !strcmp(k->key, KI_LAUNCHER_GLOBALHOTKEY)) {
                sfree(s);
                break;
            }
            stored = kset_write(k, s);
            if (stored && k->set_str) k->set_str(s);
            sfree(s);
            if (!stored)
                dlg_refresh(ctrl, dlg);
            else if (!strcmp(k->key, KI_SSHVERSION))
                kset_show_banner(dlg);
            break;
          }
          case KSET_MULTITEXT: {
            /* Every keystroke reports VALCHANGE, and a store write per
             * character typed into a paragraph of text is not what this
             * field should cost. So: the running copy is updated at once,
             * so anything reading it agrees with what is on screen, and the
             * WRITE is held back until the typing stops (kset_deferred_*
             * below: a second of quiet, a panel switch, or the box closing).
             */
            char *s = dlg_editbox_get(ctrl, dlg);
            /* escaped, a character takes at most two, plus the quote wrap */
            size_t en = strlen(s) * 2 + 3;
            char *enc = snewn(en, char);
            kitty_notes_encode(s, enc, en);
            kset_defer_write(k, enc);
            sfree(enc);
            if (k->set_str) k->set_str(s);
            sfree(s);
            break;
          }
          case KSET_FILE: {
            Filename *fn = dlg_filesel_get(ctrl, dlg);
            char *v = dupstr(filename_to_str(fn));   /* in full */
            filename_free(fn);
            if (kset_write(k, v)) {
                if (k->set_str) k->set_str(v);
            } else {
                dlg_refresh(ctrl, dlg);
            }
            sfree(v);
            break;
          }
          case KSET_CHOICE:
            break;              /* droplists report EVENT_SELCHANGE */
        }
    } else if (event == EVENT_SELCHANGE && k->kind == KSET_CHOICE && !cfgwin_refreshing) {
        int idx = dlg_listbox_index(ctrl, dlg);
        if (idx >= 0 && idx < k->nchoices) {
            if (!strcmp(k->key, KI_RENDERER) && k->choices[idx].value >= 1 &&
                !kset_d2d_supported()) {
                /* snap back to GDI: nothing stored */
                cfgwin_refreshing = 1;
                dlg_listbox_select(ctrl, dlg, 0);
                cfgwin_refreshing = 0;
                return;
            }
            if (!kset_write(k, k->choices[idx].stored)) {
                dlg_refresh(ctrl, dlg);
                return;
            }
            kset_set_int(k, k->choices[idx].value);
            /* Direct2D and window transparency do not exclude each other
             * (a Direct2D window is layered from its creation when
             * transparency is allowed, window.c), so the renderer choice
             * leaves the transparency checkbox alone. */
        }
    }
}
