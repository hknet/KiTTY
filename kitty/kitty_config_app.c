/*
 * kitty_config_app.c - the Application tab of the configuration box: workplace proxy mode,
 * the helper-program paths, the host-key trust store, Config Window and
 * Security, the KiTTY++ Settings tree with the broadcast console, the
 * kitty.ini viewer, the shortcut editor and migration.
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
#include "kitty_osc52.h"      /* kitty_frame_restore_resting: the terminal frame follows the theme */
#include "kitty_defs.h"    /* KITTY_DEFAULT_SESSION */
#include "kitty_win.h"   /* SetTextToClipboard */
#include "kitty_updater.h"
#include "kitty_winutil.h"
#include "kitty_dlgbox.h"
#include <limits.h>
#include "kitty_theme.h"   /* the app-wide colour theme, for Application > Config Window */
#include "kitty_storage.h" /* the one-time old-sessions notice bits */
#include "kitty_migrate.h" /* Application > Migration: the session importer */
#include "kitty_text.h"    /* the words the panels show */
#include "kitty_selfstart.h"   /* kitty.exe starting kitty.exe: the file identity check */
#include "kitty_inikeys.h" /* KI_*: the kitty.ini key names */
#include "kitty_mpw_value.h"   /* KMPW_SET_*: the master password setting */
#include "kitty_secretstore.h" /* kitty_mpw_store_value, kitty_mpw_cost_applies */
#include "kitty_algbaseline.h" /* kitty_hostkey_type_name: the Type column */
#include "kitty_globalsettings.h"   /* a policy key's savemode */
#include "kitty_inifile.h"          /* kitty_store_ro_by_policy */
static void scb_policy_lines(struct controlbox *b);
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
#include "kitty_exportbundle.h"
#include "kitty_registry.h"
#include "kitty_userpath.h"
#include "kitty_startup_shortcut.h"   /* System > Shortcuts: kitty_shortcut_write */
#include <shlobj.h>                   /* SHGetFolderPathA: the Desktop and the Start menu */
#include "kitty_storemove.h"
#include "kitty_store.h"   /* kitty_store_hostkey_rename */
#include "kitty_atomicfile.h"   /* kitty_write_file_whole: the Event Viewer view file */
#include "kitty_mpw.h"
#include "kitty_config.h"
#include "kitty_msgbox.h"   /* themed MessageBox routing */
#include "kitty_pwmem.h"    /* passwords wrapped in memory */
#include <commctrl.h>       /* SetWindowSubclass: the shortcut editor's key-capture field */
#include "kitty_hostkeys.h"
#include "kitty_hostkey_verify.h"
#include "kitty_config_int.h"   /* what the kitty_config_*.c files share */

/* Application > Security > Algorithms: the four lists of this box
 * (NULL before the panel is built). */
static struct kitty_algbaseline_panel *kitty_algbaseline_active;

/* The panel's fill control: the Host key list, the last one. The panel's
 * free height lands there first. kitty_algbaseline_distribute shares it. */
dlgcontrol *kitty_algbaseline_fill_ctrl(void)
{
    return kitty_algbaseline_active ? kitty_algbaseline_active->list[3] : NULL;
}

/* Is `ctrl` one of the lists that grow (Cipher, Kex, Host key)? Such a list
 * is not rounded to whole rows (windows/controls.c). */
bool kitty_algbaseline_grows(dlgcontrol *ctrl)
{
    struct kitty_algbaseline_panel *kp = kitty_algbaseline_active;
    return kp && ctrl &&
        (ctrl == kp->list[0] || ctrl == kp->list[2] || ctrl == kp->list[3]);
}

/* One list taller or shorter by dh: the list and a frame around it
 * (the group box) change height. Everything below it moves by dh. */
static void kitty_algbaseline_resize(HWND parent, HWND list, int dh)
{
    RECT lr;
    HWND item;

    if (!dh || !GetWindowRect(list, &lr))
        return;
    MapWindowPoints(NULL, parent, (POINT *)&lr, 2);
    for (item = GetWindow(parent, GW_CHILD); item;
         item = GetWindow(item, GW_HWNDNEXT)) {
        RECT r;
        if (!GetWindowRect(item, &r))
            continue;
        MapWindowPoints(NULL, parent, (POINT *)&r, 2);
        if (item == list || (r.top < lr.top && r.bottom > lr.bottom))
            SetWindowPos(item, NULL, 0, 0, r.right - r.left,
                         r.bottom - r.top + dh,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        else if (r.top >= lr.bottom)
            SetWindowPos(item, NULL, r.left, r.top + dh, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}

/* After the panel fill: the height of Cipher, Kex and Host key in total,
 * shared in 3 equal parts (the rest of the division to Host key). MAC keeps
 * its 6 rows. The Reset button and the group box end stay where the fill
 * put them. */
void kitty_algbaseline_distribute(void)
{
    static const int grow[3] = { 0, 2, 3 };
    struct kitty_algbaseline_panel *kp = kitty_algbaseline_active;
    HWND h[3], parent;
    int cur[3], total = 0, share;

    if (!kp)
        return;
    for (int i = 0; i < 3; i++) {
        RECT r;
        h[i] = kitty_cfg_ctrl_list_hwnd(kp->list[grow[i]]);
        if (!h[i] || !GetWindowRect(h[i], &r))
            return;
        cur[i] = r.bottom - r.top;
        total += cur[i];
    }
    parent = GetParent(h[0]);
    if (!parent || GetParent(h[1]) != parent || GetParent(h[2]) != parent)
        return;
    share = total / 3;
    /* from the top: each change moves the lists below it */
    kitty_algbaseline_resize(parent, h[0], share - cur[0]);
    kitty_algbaseline_resize(parent, h[1], share - cur[1]);
    kitty_algbaseline_resize(parent, h[2], (total - 2 * share) - cur[2]);
}
#include "kitty_sessorg.h"      /* Organize sessions (hknet/KiTTY#55) */
#include "kitty_eventids.h"     /* the Event Viewer view: sources and log */
#include "kitty_scriptbridge.h"  /* the Script bridge leaf: the installation's key */
#include "kitty_winerr.h"       /* kitty_win_reason: the Hardening group's failure line */
#include "kitty_winkeys.h"   /* Windows' own keys */

#define KITTY_WORKPLACE_STATE_ON  "Workplace proxy mode is ON for every connection."

/* How long "switch off after" can be set to. 0 means no timeout: the mode then
 * ends only when it is switched off or the launcher exits, which is still a
 * bounded promise because the launcher dies with the logon. */
static const struct { const char *label; unsigned int minutes; } wpmode_spans[] = {
    { KT_CFG_WPMODE_1H,                60 },
    { KT_CFG_WPMODE_2H,               120 },
    { KT_CFG_WPMODE_4H,               240 },
    { KT_CFG_WPMODE_8H,               480 },
    { KT_CFG_WPMODE_12H,              720 },
    { KT_CFG_WPMODE_LAUNCHER_EXIT,       0 },
};

#define KSET(key) P((void *)kset_find(key))

/* ==== Workplace proxy mode: the switch, its labels, the arming ========== */

/* Keep the state line accurate. Called from the button's refresh, so
 * it follows every action taken in this box; a change made elsewhere is picked
 * up by the poll below. */
void kitty_wpmode_state_label(struct wpmode_data *wd, dlgparam *dlg)
{
    char armed[256];
    if (!wd->state)
        return;
    if (kitty_workplace_query(armed, sizeof(armed))) {
        /* WARNING: No proxy name here, and nothing longer: the control was sized from
         * the OFF wording when the panel was built, so a longer line is CLIPPED
         * mid-sentence rather than wrapped. The name is in the droplist two rows
         * below anyway. */
        dlg_label_change(wd->state, dlg, KITTY_WORKPLACE_STATE_ON);
    } else {
        dlg_label_change(wd->state, dlg, KITTY_WORKPLACE_STATE_OFF);
    }
}

/* Enable or grey one workplace control, label included: a droplist is more
 * than one window, so every id the control owns is walked. Resolution goes
 * through kitty_cfg_item - the panel host owns these windows, so a bare
 * GetDlgItem on the dialog finds nothing. */
static void kitty_wpmode_enable_ctrl(dlgcontrol *ctrl, dlgparam *dlg, bool on)
{
    int i;
    if (!ctrl || !dlg)
        return;
    for (i = 0; i < dlg->nctrltrees; i++) {
        struct winctrl *c = winctrl_findbyctrl(dlg->controltrees[i], ctrl);
        if (c) {
            for (int k = 0; k < c->num_ids; k++) {
                HWND h = kitty_cfg_item(dlg->hwnd, c->base_id + k);
                if (h)
                    EnableWindow(h, on);
            }
            return;
        }
    }
}

/* The leaf is always in the tree; without a named proxy defined its controls
 * grey out and the info line states what to do about it. Live in both
 * directions - saving the first proxy on Named Proxies ungreys it, deleting
 * the last one greys it again (the poll watches the count). */
void kitty_wpmode_grey(struct wpmode_data *wd, dlgparam *dlg)
{
    bool have = kitty_has_proxy_definitions();
    if (wd->noproxy)
        dlg_label_change(wd->noproxy, dlg, have ? " " :
                         KT_WORKPLACE_PROXY_NEEDS_NAMED);
    kitty_wpmode_enable_ctrl(wd->list, dlg, have);
    kitty_wpmode_enable_ctrl(wd->hours, dlg, have);
    kitty_wpmode_enable_ctrl(wd->button, dlg, have);
}

void kitty_wpmode_button_label(dlgcontrol *ctrl, dlgparam *dlg)
{
    char armed[256], left[64];
    if (kitty_workplace_query(armed, sizeof(armed))) {
        /* The proxy is shown in the droplist directly above, so the button shows
         * only what pressing it does and how long the mode has left. */
        char *s;
        kitty_workplace_left_text(left, sizeof(left));
        s = left[0] ? dupprintf(KT_CFG_WPMODE_SWITCH_OFF_LEFT, left)
                    : dupstr(KT_CFG_WPMODE_SWITCH_OFF);
        dlg_label_change(ctrl, dlg, s);
        sfree(s);
    } else {
        dlg_label_change(ctrl, dlg, KT_WORKPLACE_PROXY_SWITCH);
    }
}

void kitty_wpmode_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                 void *data, int event)
{
    struct wpmode_data *wd = (struct wpmode_data *)ctrl->context.p;

    if (ctrl == wd->list) {
        if (event == EVENT_REFRESH) {
            /* Preselect what the mode is using, or failing that what it last
             * used - the answer to "switch it back on with what?". */
            char cur[256] = "", armed[256] = "", remembered[256] = "";
            int i, row = 0, sel = 0;
            /* Which to preselect: what the mode is using, else what it last
             * used. The entries show which is which, the same way the tray menu
             * does - a droplist of bare names cannot explain why one of
             * them is showing. */
            if (!kitty_workplace_query(armed, sizeof(armed)))
                armed[0] = '\0';
            if (!ReadParameterN(INIT_SECTION, KI_WORKPLACEPROXY,
                                remembered, sizeof(remembered)))
                remembered[0] = '\0';
            /* A choice already made in this box wins: the list is also rebuilt
             * when the mode changes elsewhere (to move the "(in use)" tag), and
             * that must not drag the user's selection somewhere they did not
             * put it. */
            snprintf(cur, sizeof(cur), "%s",
                     (wd->picked && wd->name && wd->name[0]) ? wd->name :
                     (armed[0] ? armed : remembered));
            dlg_update_start(ctrl, dlg);
            dlg_listbox_clear(ctrl, dlg);
            for (i = 0; i < MAX_PROXY && proxies[i].name; i++) {
                const char *tag = "";
                if (!strcmp(proxies[i].name, KITTY_PROXY_NONE) ||
                    !strcmp(proxies[i].name, KITTY_PROXY_SESSION))
                    continue;
                if (armed[0] && !strcmp(armed, proxies[i].name))
                    tag = KT_CFG_WPMODE_TAG_IN_USE;
                else if (remembered[0] && !strcmp(remembered, proxies[i].name))
                    tag = KT_CFG_WPMODE_TAG_LAST_USED;
                if (*tag) {
                    char *label = dupprintf("%s%s", proxies[i].name, tag);
                    dlg_listbox_add(ctrl, dlg, label);
                    sfree(label);
                } else {
                    dlg_listbox_add(ctrl, dlg, proxies[i].name);
                }
                if (cur[0] && !strcmp(cur, proxies[i].name))
                    sel = row;
                row++;
            }
            dlg_listbox_select(ctrl, dlg, sel);
            dlg_update_done(ctrl, dlg);
            /* The entries carry "(in use)"/"(last used)", so they are longer
             * than the closed control: widen the dropped-down list to fit. */
            kitty_dlg_droplist_fit(ctrl, dlg);
            {
                const char *n = kitty_pxload_name_at(sel);
                sfree(wd->name);
                wd->name = n ? dupstr(n) : NULL;
            }
        } else if (event == EVENT_SELCHANGE) {
            const char *n = kitty_pxload_name_at(dlg_listbox_index(ctrl, dlg));
            if (n) {
                sfree(wd->name);
                wd->name = dupstr(n);
                wd->picked = true;      /* a real choice, not a preselection */
                /* Remember the choice as soon as it is made, not only when the
                 * mode is switched on: this droplist and the launcher's menu
                 * read the same remembered selection, so picking here is also
                 * how you tell the launcher what to offer next time. */
                WriteParameter(INIT_SECTION, KI_WORKPLACEPROXY, wd->name);
            }
        }
        return;
    }

    if (ctrl == wd->hours) {
        if (event == EVENT_REFRESH) {
            char stored[32] = "";
            unsigned int m = 240;           /* a working afternoon */
            size_t i, sel = 0;
            if (ReadParameterN(INIT_SECTION, KI_WORKPLACEMINUTES, stored, sizeof(stored))
                && atoi(stored) >= 0)
                m = (unsigned int)atoi(stored);
            dlg_update_start(ctrl, dlg);
            dlg_listbox_clear(ctrl, dlg);
            for (i = 0; i < lenof(wpmode_spans); i++) {
                dlg_listbox_add(ctrl, dlg, wpmode_spans[i].label);
                if (wpmode_spans[i].minutes == m)
                    sel = i;
            }
            dlg_listbox_select(ctrl, dlg, sel);
            dlg_update_done(ctrl, dlg);
            wd->minutes = wpmode_spans[sel].minutes;
        } else if (event == EVENT_SELCHANGE) {
            int i = dlg_listbox_index(ctrl, dlg);
            if (i >= 0 && i < (int)lenof(wpmode_spans)) {
                char m[32];
                wd->minutes = wpmode_spans[i].minutes;
                sprintf(m, "%u", wd->minutes);
                WriteParameter(INIT_SECTION, KI_WORKPLACEMINUTES, m);   /* remembered */
            }
        }
        return;
    }

    if (event == EVENT_REFRESH) {           /* the button and the state line */
        kitty_wpmode_button_label(ctrl, dlg);
        kitty_wpmode_state_label(wd, dlg);
        kitty_wpmode_grey(wd, dlg);
        return;
    }
    if (event != EVENT_ACTION)
        return;

    char armed[256];
    if (kitty_workplace_query(armed, sizeof(armed))) {
        /* On: request the launcher to switch the mode off. */
        if (!kitty_workplace_request(0, 0))
            dlg_error_msg(dlg, KT_CFG_WPMODE_OFF_FAILED);
    } else {
        char m[32];
        if (!wd->name || !wd->name[0]) {
            dlg_beep(dlg);
            return;
        }
        /* Remember the SELECTION first: a running launcher arms from it, and a
         * launcher started below is handed the same name. */
        WriteParameter(INIT_SECTION, KI_WORKPLACEPROXY, wd->name);
        sprintf(m, "%u", wd->minutes);
        WriteParameter(INIT_SECTION, KI_WORKPLACEMINUTES, m);
        if (!kitty_workplace_request(1, wd->minutes) &&
            !kitty_workplace_start_launcher(wd->name, wd->minutes))
            dlg_error_msg(dlg, KT_CFG_WPMODE_ON_FAILED);
    }
    dlg_refresh(NULL, dlg);
}

/* "Edit" button beside the Proxy-choice droplist (and at the foot of the
 * Connection/Proxy panel): open the named-proxy editor, then refresh so the
 * droplist re-lists the current set. Note: whether the Session-panel droplist
 * *exists* is fixed when the config box is built (kitty_proxy_choice_shown() in
 * auto mode), so crossing 0<->1 proxies only takes effect on the next config-box
 * open; the editor shows a one-time "reopen the configuration" note in that
 * case (kitty_proxy_gui.c). Making it live is a scoped follow-up (would require
 * rebuilding the whole ctrlbox). */

/* ==== Helper-program paths and the update switch ======================== */

/* The update check: an application setting in kitty.ini, so it reads and
 * writes there rather than through the session's Conf. Immediate - there is no
 * Save on an application setting, and nothing else in the box would carry it. */
static void kitty_checkupdate_global_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                             void *data, int event)
{
    if (event == EVENT_REFRESH)
        dlg_checkbox_set(ctrl, dlg, kitty_check_update_enabled() != 0);
    else if (event == EVENT_VALCHANGE)
        kitty_set_check_update_enabled(dlg_checkbox_get(ctrl, dlg) ? 1 : 0);
}

void kitty_proxyedit_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                    void *data, int event)
{
    if (event == EVENT_ACTION) {
        Conf *conf = (Conf *)data;
        /* Open the editor ON the definition currently chosen in the override
         * droplist this button sits beside - that is almost always the one the
         * user means to edit. The two built-ins are not definitions, so they pass
         * nothing and the editor opens on defaults as before. */
        const char *sel = conf ? conf_get_str(conf, CONF_proxyselection) : NULL;
        if (sel && (!strcmp(sel, KITTY_PROXY_SESSION) ||
                    !strcmp(sel, KITTY_PROXY_NONE)))
            sel = NULL;
        /* The definitions now have a PANEL of their own on the Application tab,
         * so this button is a way there rather than a second editor. The button
         * stays where it is: it is an entry point, not a setting that moved,
         * and someone editing a session's proxy is exactly who wants it. */
        kitty_proxy_panel_preselect(sel);
        kitty_cfg_goto_panel("Application/Named Proxies");
    }
}

/* Where an installer puts a helper, offered as a display HINT when kitty.ini
 * stores no path for it - shown, never written (the refresh guard below).
 * The probes run in this order: %ProgramFiles%, %ProgramW6432% (the 64-bit
 * folder, seen from a 32-bit build), %ProgramFiles(x86)%, then the per-user
 * %LOCALAPPDATA%\Programs; the first file that exists wins. Helpers without
 * a row (rz, sz) get no hint. Mirrors SearchWinSCP() and SearchFileZilla()
 * in kitty_xfer.c. */
static const struct { const char *key; const char *under_programs; } kitty_toolpath_hints[] = {
    { KI_WINSCPPATH,    "WinSCP\\WinSCP.exe" },
    { KI_FILEZILLAPATH, "FileZilla FTP Client\\filezilla.exe" },
};
/* The hint whole (sfree it); "" when there is none. */
static char *kitty_toolpath_hint(const char *key)
{
    static const char *const vars[] = { "ProgramFiles", "ProgramW6432", "ProgramFiles(x86)" };
    size_t i, v;
    for (i = 0; i < lenof(kitty_toolpath_hints); i++) {
        const char *rel = kitty_toolpath_hints[i].under_programs;
        char *local, *cand;
        if (strcmp(kitty_toolpath_hints[i].key, key)) continue;
        for (v = 0; v < lenof(vars); v++) {
            char *base = kitty_getenv_dup(vars[v]);
            cand = base ? dupprintf("%s\\%s", base, rel) : NULL;
            sfree(base);
            if (cand && existfile(cand))
                return cand;
            sfree(cand);
        }
        if ((local = kitty_getenv_dup("LOCALAPPDATA")) != NULL) {
            cand = dupprintf("%s\\Programs\\%s", local, rel);
            sfree(local);
            if (existfile(cand))
                return cand;
            sfree(cand);
        }
        /* else what this run's search found elsewhere (beside kitty.exe,
         * WinSCPDir, PATH): it is used, and no longer written to the store */
        {
            const char *run = !strcmp(key, KI_WINSCPPATH) ? WinSCPPath :
                              !strcmp(key, KI_FILEZILLAPATH) ? FileZillaPath : NULL;
            if (run && run[0] && existfile(run))
                return dupstr(run);
        }
        break;
    }
    return dupstr("");
}

/*
 * A helper program's path is a GLOBAL app setting in kitty.ini ([KiTTY]
 * WinSCPPath, FileZillaPath, rz and sz), NOT a per-session CONF_ key - so it
 * cannot use conf_filesel_handler. On REFRESH the stored path is shown, or,
 * for a helper with a hint row above, the installer's location when nothing
 * is stored yet (display only, never written on refresh). On VALCHANGE
 * whatever the user selected or typed is persisted. ctrl->context.p holds
 * the kitty.ini key. The rz and sz paths used to be per-session
 * (CONF_rzcommand / CONF_szcommand), so the path went into every saved
 * session and had to be set again for each host.
 */
static void kitty_toolpath_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                   void *data, int event)
{
    const char *key = (const char *)ctrl->context.p;
    /* dlg_editbox_set() / dlg_filesel_set() fire a re-entrant EVENT_VALCHANGE
     * (see the autopw handler note above); this guard stops the refresh-time
     * value - a hint in particular - from being written back to kitty.ini, so
     * only genuine user edits persist. */
    static int refreshing = 0;

    if (event == EVENT_REFRESH) {
        /* the stored path, else the hint, whole */
        /* store-pairs: read param KiTTY KI_WINSCPPATH,KI_FILEZILLAPATH,KI_RZCOMMAND,KI_SZCOMMAND - the helper paths of Transfers & Tools (ctrl->context.p) */
        char *stored = ReadParameterDup(INIT_SECTION, (char *)key);
        Filename *fn;
        refreshing = 1;
        if (!stored[0]) {
            sfree(stored);
            stored = kitty_toolpath_hint(key);
        }
        fn = filename_from_str(stored);
        sfree(stored);
        dlg_filesel_set(ctrl, dlg, fn);
        filename_free(fn);
        refreshing = 0;
    } else if (event == EVENT_VALCHANGE) {
        Filename *fn;
        char *val;
        if (refreshing)
            return;
        fn = dlg_filesel_get(ctrl, dlg);
        val = dupstr(filename_to_str(fn));   /* whole: it was cut at 4 KB */
        /* store-pairs: write param KiTTY KI_WINSCPPATH,KI_FILEZILLAPATH,KI_RZCOMMAND,KI_SZCOMMAND - the helper paths of Transfers & Tools (ctrl->context.p) */
        WriteParameter(INIT_SECTION, (char *)key, val);
        sfree(val);
        filename_free(fn);
    }
}

/* (The Proxy panel's pre-set loader used to be pinned to the BOTTOM of the
 * panel area, which left a blank band between the session's own fields and
 * the loader. It follows the layout now, directly under them.) */

/* ==== The kitty.ini view's placement (the view itself is further down) ==== */

/* The kitty.ini view's Edit button: flush with the view's right edge. The
 * layout gives it a column that widens with the window and leaves the button
 * at the column's left, which reads as "somewhere right-ish". Placed after
 * the layout, from the rectangles Windows produced, like the session-list
 * buttons. */
void kitty_iniview_place(void)
{
    struct iniview_data *iv = kitty_iniview_active;
    HWND hview, hbtn;
    RECT vr, br;
    POINT pt;

    if (!iv || !iv->view || !iv->editbtn)
        return;
    hview = kitty_cfg_ctrl_hwnd(iv->view);
    hbtn = kitty_cfg_ctrl_hwnd(iv->editbtn);
    if (!hview || !hbtn || !GetWindowRect(hview, &vr) || !GetWindowRect(hbtn, &br))
        return;
    pt.x = vr.right - (br.right - br.left);
    pt.y = br.top;
    ScreenToClient(GetParent(hbtn), &pt);
    SetWindowPos(hbtn, NULL, pt.x, pt.y, 0, 0,
                 SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

/* ---- Security > Host keys: the trust store, listed ----------------------- */


static int hk_selected(struct hk_data *hk, dlgparam *dlg, int *idx, int max);

/* Verdicts are matched by host, port, type and key number: a host can have
 * two keys of one type (hostkeyspertype), each with a verdict of its own. */
static struct hk_verdict *hk_verdict_find(struct hk_data *hk,
                                          const struct kitty_hostkey_entry *e)
{
    for (int i = 0; i < hk->nverdicts; i++) {
        struct hk_verdict *v = &hk->verdicts[i];
        if (v->port == e->port && v->nth == e->nth &&
            !strcmp(v->keytype, e->keytype) && !strcmp(v->host, e->host))
            return v;
    }
    return NULL;
}

static void hk_verdict_clear(struct hk_verdict *v)
{
    sfree(v->status); sfree(v->sha256); sfree(v->md5); sfree(v->error); sfree(v->when);
    v->status = v->sha256 = v->md5 = v->error = v->when = NULL;
}

/* The verdict slot for a key, made if absent (its strings cleared). */
static struct hk_verdict *hk_verdict_slot(struct hk_data *hk,
                                          const struct kitty_hostkey_entry *e)
{
    struct hk_verdict *v = hk_verdict_find(hk, e);
    if (!v) {
        sgrowarray(hk->verdicts, hk->verdicts_alloc, hk->nverdicts);
        v = &hk->verdicts[hk->nverdicts++];
        memset(v, 0, sizeof(*v));
        v->host = dupstr(e->host); v->port = e->port;
        v->keytype = dupstr(e->keytype); v->nth = e->nth;
    } else
        hk_verdict_clear(v);
    return v;
}

static void hk_verdict_set(struct hk_verdict *v, const char *status,
                           const char *sha256, const char *md5,
                           const char *error, const char *when)
{
    hk_verdict_clear(v);
    v->status = dupstr(status);
    v->sha256 = dupstr(sha256 ? sha256 : "");
    v->md5 = dupstr(md5 ? md5 : "");
    v->error = dupstr(error ? error : "");
    v->when = dupstr(when ? when : "");
}

/* An ISO stamp "YYYY-MM-DDThh:mm:ss" -> the date "YYYY-MM-DD" (the column)
 * or "YYYY-MM-DD hh:mm:ss" (the detail); "-" for none. Static buffer. */
static const char *hk_stamp(const char *iso, bool date_only)
{
    static char buf[32];
    if (!iso || !iso[0])
        return "-";
    strncpy(buf, iso, sizeof(buf) - 1);
    buf[sizeof(buf) - 1] = '\0';
    if (date_only && strlen(buf) > 10)
        buf[10] = '\0';
    else if (buf[10] == 'T')
        buf[10] = ' ';
    return buf;
}

/* The klink call that repeats a row's check, for the detail box. */
static char *hk_klink_line(const struct kitty_hostkey_entry *e)
{
    return strchr(e->host, ':') ?
        dupprintf("klink -scan -t %s [%s]:%d", e->type_display, e->host, e->port) :
        dupprintf("klink -scan -t %s %s:%d", e->type_display, e->host, e->port);
}

/* The detail box: the selected key in full, or the hint when none is. */
static void hk_show_detail(struct hk_data *hk, dlgparam *dlg,
                           const struct kitty_hostkey_entry *e)
{
    strbuf *sb;
    if (!hk->detail)
        return;
    sb = strbuf_new();
    if (!e)
        put_dataz(sb, KT_HK_DETAIL_NONE);
    else {
        struct hk_verdict *v = hk_verdict_find(hk, e);
        char *klink = hk_klink_line(e);
        char *first = dupstr(hk_stamp(e->first_seen, false));
        put_fmt(sb, KT_HK_DETAIL, e->host, e->port,
                kitty_hostkey_type_name(e->keytype), e->bits,
                e->sha256[0] ? e->sha256 : "-", e->md5[0] ? e->md5 : "-",
                first, hk_stamp(e->last_written, false));
        if (e->of >= 2)                 /* two or more keys of its type */
            put_fmt(sb, "\r\n" KT_HK_DETAIL_NTH, e->nth, e->of);
        put_fmt(sb, "\r\n" KT_HK_DETAIL_CHECK, klink);
        if (v && v->status) {
            char *when = dupstr(hk_stamp(v->when, false));
            put_fmt(sb, "\r\n" KT_HK_DETAIL_VERIFIED, when, v->status);
            if (v->sha256[0])
                put_fmt(sb, "\r\n" KT_HK_DETAIL_PRESENTED, v->sha256, v->md5);
            if (v->error[0])
                put_fmt(sb, "\r\n%s", v->error);
            sfree(when);
        }
        sfree(first); sfree(klink);
    }
    dlg_editbox_set(hk->detail, dlg, sb->s);
    strbuf_free(sb);
}

/* One row's text, the column order of KT_HK_COL_HEAD. Caller frees. A key
 * of a type the host has two or more of carries its number in front of the
 * Type column, so a long type is cut at its end and not the number. */
static char *hk_row_text(struct hk_data *hk, const struct kitty_hostkey_entry *e)
{
    const struct hk_verdict *v = hk_verdict_find(hk, e);
    /* The column is headed SHA256, so the hash goes in bare; the detail box
     * and Copy carry the "SHA256:" form. */
    const char *sha = e->sha256[0] ? e->sha256 : "-";
    char *first = dupstr(hk_stamp(e->first_seen, true));
    char *mark = e->of >= 2 ? dupprintf(KT_HK_KEY_N, e->nth, e->of) : dupstr("");
    const char *name = kitty_hostkey_type_name(e->keytype);
    char *type = e->bits ? dupprintf("%s%s %d", mark, name, e->bits) :
                           dupprintf("%s%s", mark, name);
    char *row;
    if (!strncmp(sha, "SHA256:", 7)) sha += 7;
    row = dupprintf("%s:%d\t%s\t%s\t%s\t%s\t%s", e->host, e->port, type, sha, first,
                    hk_stamp(e->last_written, true),
                    v && v->status ? v->status : "-");
    sfree(first); sfree(type); sfree(mark);
    return row;
}

/* ---- sorting: the header row is the control -------------------------------- */

static struct hk_data *hk_sort_hk;      /* qsort has no context argument */

static int hk_cmp_str(const char *a, const char *b)
{
    int c = stricmp(a ? a : "", b ? b : "");
    return c ? c : strcmp(a ? a : "", b ? b : "");
}

static int hk_sort_cmp(const void *av, const void *bv)
{
    struct hk_data *hk = hk_sort_hk;
    const struct kitty_hostkey_entry *a = &hk->keys->items[*(const int *)av];
    const struct kitty_hostkey_entry *b = &hk->keys->items[*(const int *)bv];
    int c = 0;
    switch (hk->sort_col) {
      case 1: c = hk_cmp_str(kitty_hostkey_type_name(a->keytype),
                             kitty_hostkey_type_name(b->keytype));
              if (!c) c = a->bits - b->bits;
              break;
      case 2: c = strcmp(a->sha256, b->sha256); break;
      case 3: c = strcmp(a->first_seen, b->first_seen); break;
      case 4: c = strcmp(a->last_written, b->last_written); break;
      case 5: {
        const struct hk_verdict *va = hk_verdict_find(hk, a), *vb = hk_verdict_find(hk, b);
        c = hk_cmp_str(va && va->status ? va->status : "", vb && vb->status ? vb->status : "");
        break;
      }
      default: break;
    }
    /* host, port, type, key number: the default order, also for every tie */
    if (!c) c = hk_cmp_str(a->host, b->host);
    if (!c) c = a->port - b->port;
    if (!c) c = hk_cmp_str(kitty_hostkey_type_name(a->keytype),
                           kitty_hostkey_type_name(b->keytype));
    if (!c) c = a->nth - b->nth;
    return hk->sort_desc ? -c : c;
}

/* ---- the filter ------------------------------------------------------------ */

/* needle in hay, ASCII letters in any case */
static bool hk_contains(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    if (!n)
        return true;
    for (; hay && *hay; hay++)
        if (!strnicmp(hay, needle, n))
            return true;
    return false;
}

/* The filter matches the host:port as the row shows it, the key type, and
 * the full fingerprints with or without their "SHA256:" / "MD5:" - not the
 * stamps, the verdict or the "(n of m)" mark. */
static bool hk_matches(struct hk_data *hk, const struct kitty_hostkey_entry *e)
{
    const char *f = hk->filtertext;
    bool hit;
    char *hp, *md5;
    if (!f || !*f)
        return true;
    hp = dupprintf("%s:%d", e->host, e->port);
    md5 = dupprintf("MD5:%s", e->md5);
    hit = hk_contains(hp, f) || hk_contains(e->type_display, f) ||
        hk_contains(kitty_hostkey_type_name(e->keytype), f) ||
        hk_contains(e->sha256, f) || hk_contains(md5, f);
    sfree(hp);
    sfree(md5);
    return hit;
}

/* The count line: every key, or how many the filter shows. */
static void hk_count_line(struct hk_data *hk, dlgparam *dlg, int shown)
{
    char *line;
    if (!hk->banner || hk->run)
        return;
    if (!hk->filtertext || !*hk->filtertext)
        line = dupprintf(KT_HK_COUNT, hk->keys->n, hk->keys->n == 1 ? "" : "s");
    else if (shown)
        line = dupprintf(KT_HK_COUNT_FILTERED, shown, hk->keys->n);
    else
        line = dupprintf(KT_HK_FILTER_NONE, hk->filtertext);
    dlg_label_change(hk->banner, dlg, line);
    sfree(line);
}

/* A key as the reload finds it again: host, port, type, key number. */
struct hk_key_id { char *host; int port; char *keytype; int nth; };

static bool hk_key_is(const struct hk_key_id *k, const struct kitty_hostkey_entry *e)
{
    return k->port == e->port && k->nth == e->nth &&
        !strcmp(k->keytype, e->keytype) && !strcmp(k->host, e->host);
}

/* Fill the list. reenum: read the store again (not while Verify runs - its
 * rows index the list it started on). keep: the selection, the scroll
 * position and the detail stay. A selected key that is gone or hidden by
 * the filter drops out of the selection. */
static void hk_refill(struct hk_data *hk, dlgparam *dlg, bool reenum, bool keep)
{
    HWND h = kitty_cfg_ctrl_hwnd(hk->listbox);
    struct hk_key_id *kept = NULL;
    int nkept = 0, top = 0, i, *order, shown = 0, nsel = 0, selid = -1;

    if (keep && hk->keys && h) {
        int idx[4096];
        int n = hk_selected(hk, dlg, idx, lenof(idx));
        kept = snewn(n + 1, struct hk_key_id);
        for (i = 0; i < n; i++) {
            const struct kitty_hostkey_entry *e = &hk->keys->items[idx[i]];
            kept[nkept].host = dupstr(e->host);
            kept[nkept].port = e->port;
            kept[nkept].keytype = dupstr(e->keytype);
            kept[nkept].nth = e->nth;
            nkept++;
        }
        top = (int)SendMessage(h, LB_GETTOPINDEX, 0, 0);
    }
    if (reenum || !hk->keys) {
        kitty_hostkeys_free(hk->keys);
        hk->keys = kitty_hostkeys_enumerate();
    }
    order = snewn(hk->keys->n + 1, int);
    for (i = 0; i < hk->keys->n; i++) order[i] = i;
    hk_sort_hk = hk;
    qsort(order, hk->keys->n, sizeof(int), hk_sort_cmp);
    dlg_update_start(hk->listbox, dlg);
    dlg_listbox_clear(hk->listbox, dlg);
    dlg_listbox_addwithid(hk->listbox, dlg, KT_HK_COL_HEAD, -1);
    for (i = 0; i < hk->keys->n; i++) {
        const struct kitty_hostkey_entry *e = &hk->keys->items[order[i]];
        char *row;
        if (!hk_matches(hk, e))
            continue;                    /* not shown, so not selected either */
        row = hk_row_text(hk, e);
        dlg_listbox_addwithid(hk->listbox, dlg, row, order[i]);
        sfree(row);
        shown++;
        if (h) {
            bool sel = false;
            for (int k = 0; k < nkept && !sel; k++)
                sel = hk_key_is(&kept[k], e);
            /* opened from the notice of a key just stored: that key */
            if (hk->select_hash && !strcmp(e->sha256, hk->select_hash))
                sel = true;
            if (sel) {
                SendMessage(h, LB_SETSEL, TRUE, shown);   /* row 0 is the header */
                nsel++;
                selid = order[i];
            }
        }
    }
    dlg_update_done(hk->listbox, dlg);
    if (h && keep)
        SendMessage(h, LB_SETTOPINDEX, top, 0);
    if (hk->select_hash) {
        sfree(hk->select_hash);
        hk->select_hash = NULL;
    }
    sfree(order);
    for (i = 0; i < nkept; i++) { sfree(kept[i].host); sfree(kept[i].keytype); }
    sfree(kept);
    hk_show_detail(hk, dlg, nsel == 1 ? &hk->keys->items[selid] : NULL);
    hk_count_line(hk, dlg, shown);
}

static void hk_fill(struct hk_data *hk, dlgparam *dlg)
{
    hk_refill(hk, dlg, true, false);
}

/* Rewrite one row in place (a verdict came in) - the selection stays. */
static void hk_update_row(struct hk_data *hk, int idx)
{
    HWND h = kitty_cfg_ctrl_hwnd(hk->listbox);
    int n, r;
    if (!h || !hk->keys || idx < 0 || idx >= hk->keys->n) return;
    n = (int)SendMessage(h, LB_GETCOUNT, 0, 0);
    for (r = 1; r < n; r++) {
        if ((int)SendMessage(h, LB_GETITEMDATA, r, 0) == idx) {
            char *row = hk_row_text(hk, &hk->keys->items[idx]);
            bool sel = SendMessage(h, LB_GETSEL, r, 0) > 0;
            int top = (int)SendMessage(h, LB_GETTOPINDEX, 0, 0);
            SendMessage(h, WM_SETREDRAW, FALSE, 0);
            SendMessage(h, LB_DELETESTRING, r, 0);
            SendMessage(h, LB_INSERTSTRING, r, (LPARAM)row);
            SendMessage(h, LB_SETITEMDATA, r, idx);
            if (sel) SendMessage(h, LB_SETSEL, TRUE, r);
            SendMessage(h, LB_SETTOPINDEX, top, 0);
            SendMessage(h, WM_SETREDRAW, TRUE, 0);
            InvalidateRect(h, NULL, TRUE);
            sfree(row);
            break;
        }
    }
}

/* The column under the mouse, for a click on the header row. */
static int hk_column_at_cursor(struct hk_data *hk)
{
    HWND h = kitty_cfg_ctrl_hwnd(hk->listbox);
    POINT pt; RECT r;
    int width, x, acc = 0, i;
    if (!h || !GetCursorPos(&pt) || !ScreenToClient(h, &pt) || !GetClientRect(h, &r))
        return 0;
    width = r.right - r.left;
    x = pt.x - r.left;
    if (width <= 0) return 0;
    for (i = 0; i < hk->listbox->listbox.ncols - 1; i++) {
        acc += hk->listbox->listbox.percentages[i];
        if (x < width * acc / 100) return i;
    }
    return hk->listbox->listbox.ncols - 1;
}

/* The MISMATCH row in red (controls.c queries per row). */
static bool hk_row_ink(dlgcontrol *ctrl, int id, bool dark, COLORREF *ink)
{
    struct hk_data *hk = (struct hk_data *)ctrl->context.p;
    const struct hk_verdict *v;
    if (!hk || !hk->keys || id < 0 || id >= hk->keys->n) return false;
    v = hk_verdict_find(hk, &hk->keys->items[id]);
    if (!v || !v->status || strcmp(v->status, "MISMATCH")) return false;
    *ink = dark ? RGB(255, 110, 110) : RGB(192, 0, 0);
    return true;
}

/* ---- Verify: klink in the background, judged here ------------------------- */

static void hk_run_stop(struct hk_data *hk)
{
    if (hk->timer) { KillTimer(NULL, hk->timer); hk->timer = 0; }
    if (hk->run) { kitty_hkv_release(hk->run); hk->run = NULL; }
}

/* Row i of the list is among the rows the run verifies and belongs to job
 * j (the same host, port and type: one klink call per type). */
static bool hk_job_row(struct hk_data *hk, const struct kitty_hkv_job *j, int i)
{
    const struct kitty_hostkey_entry *e = &hk->keys->items[i];
    bool asked = false;
    for (int k = 0; k < hk->nvrows && !asked; k++)
        asked = hk->vrows[k] == i;
    return asked && e->port == j->port && !strcmp(e->keytype, j->keytype) &&
        !strcmp(e->host, j->host);
}

/* A finished job -> the verdicts of its rows. klink's own stored/new/MISMATCH
 * is about the REGISTRY store. The key text is judged against OUR store,
 * against every stored key of its type: the key presented reads OK, another
 * stored key of that type "not signing", a key equal to none MISMATCH. */
static void hk_judge(struct hk_data *hk, const struct kitty_hkv_job *j)
{
    const char *status = j->status;  /* not offered / unreachable / no klink / klink failed */
    struct kitty_hostkey_entry pres;
    int cmp = -1;
    memset(&pres, 0, sizeof(pres));
    if (j->key[0]) {
        cmp = check_stored_host_key(j->host, j->port, j->keytype, j->key);
        kitty_hostkey_describe_text(j->keytype, j->key, &pres);
    }
    for (int i = 0; hk->keys && i < hk->keys->n; i++) {
        const struct kitty_hostkey_entry *e = &hk->keys->items[i];
        struct hk_verdict *v;
        if (!hk_job_row(hk, j, i))
            continue;
        if (j->key[0])
            status = cmp == 1 ? "not stored" :
                     cmp == 2 ? "MISMATCH" :
                     (pres.sha256 && !strcmp(pres.sha256, e->sha256)) ? "OK" :
                     KT_HK_V_STANDBY;
        v = hk_verdict_slot(hk, e);
        hk_verdict_set(v, status, j->sha256, j->md5, j->error, j->when);
        hk_update_row(hk, i);
    }
    sfree(pres.keytype); sfree(pres.type_display); sfree(pres.sha256); sfree(pres.md5);
}

static struct hk_data *hk_timer_hk;     /* the one run at a time */

static void CALLBACK hk_timer_proc(HWND hwnd, UINT msg, UINT_PTR id, DWORD now)
{
    struct hk_data *hk = hk_timer_hk;
    struct kitty_hkv_job *jobs;
    int n, i, ok = 0, standby = 0, bad = 0, other = 0, seen = 0;
    if (!hk || !hk->run || !hk->dlg) return;
    jobs = kitty_hkv_jobs(hk->run, &n);
    for (i = 0; i < n; i++) {
        LONG st = InterlockedCompareExchange(&jobs[i].state, 0, 0);
        if (st == KHKV_RUNNING && hk->shown_state[i] != KHKV_RUNNING) {
            char *line = dupprintf(KT_HK_VERIFYING, jobs[i].host, jobs[i].port);
            for (int r = 0; r < hk->keys->n; r++)
                if (hk_job_row(hk, &jobs[i], r)) {
                    hk_verdict_set(hk_verdict_slot(hk, &hk->keys->items[r]),
                                   KT_HK_RUNNING, "", "", "", "");
                    hk_update_row(hk, r);
                }
            dlg_label_change(hk->banner, hk->dlg, line);
            sfree(line);
            hk->shown_state[i] = KHKV_RUNNING;
        } else if (st == KHKV_DONE && hk->shown_state[i] != KHKV_DONE) {
            hk_judge(hk, &jobs[i]);
            hk->shown_state[i] = KHKV_DONE;
            /* the detail follows a selected row's verdict as it lands */
            {
                int sel[2];
                if (hk_selected(hk, hk->dlg, sel, 2) == 1 &&
                    hk_job_row(hk, &jobs[i], sel[0]))
                    hk_show_detail(hk, hk->dlg, &hk->keys->items[sel[0]]);
            }
        }
        if (st == KHKV_DONE) seen++;
    }
    if (seen == n) {
        for (i = 0; i < hk->nvrows; i++) {
            const struct hk_verdict *v = hk_verdict_find(hk, &hk->keys->items[hk->vrows[i]]);
            const char *s = v ? v->status : NULL;
            if (!s) continue;
            if (!strcmp(s, "OK")) ok++;
            else if (!strcmp(s, KT_HK_V_STANDBY)) standby++;
            else if (!strcmp(s, "MISMATCH")) bad++;
            else other++;
        }
        {
            int nk = hk->nvrows;
            char *line = dupprintf(KT_HK_VERIFIED_SUMMARY, nk, nk == 1 ? "" : "s",
                                   ok, standby, bad, other);
            dlg_label_change(hk->banner, hk->dlg, line);
            sfree(line);
        }
        hk_run_stop(hk);
    }
}

/* Start verifying the given entries: one klink call per host, port and type.
 * The server presents the key it signs with. Every stored key of that type
 * is judged against it. */
static void hk_verify(struct hk_data *hk, dlgparam *dlg, const int *idx, int n)
{
    struct kitty_hkv_job *jobs;
    int i, nj = 0;
    if (hk->run) { dlg_label_change(hk->banner, dlg, KT_HK_VERIFY_BUSY); return; }
    if (n <= 0) return;
    jobs = snewn(n, struct kitty_hkv_job);
    memset(jobs, 0, n * sizeof(*jobs));
    for (i = 0; i < n; i++) {
        const struct kitty_hostkey_entry *e = &hk->keys->items[idx[i]];
        bool dup = false;
        for (int k = 0; k < nj && !dup; k++)
            dup = jobs[k].port == e->port && !strcmp(jobs[k].keytype, e->keytype) &&
                !strcmp(jobs[k].host, e->host);
        if (dup) continue;
        jobs[nj].host = e->host; jobs[nj].port = e->port; jobs[nj].keytype = e->keytype;
        nj++;
    }
    hk->run = kitty_hkv_start(jobs, nj);
    sfree(jobs);
    if (!hk->run) { dlg_label_change(hk->banner, dlg, KT_HK_VERIFY_NOTHREAD); return; }
    sfree(hk->vrows);
    hk->vrows = snewn(n, int);
    for (i = 0; i < n; i++) hk->vrows[i] = idx[i];
    hk->nvrows = n;
    sfree(hk->shown_state);
    hk->shown_state = snewn(nj, LONG);
    for (i = 0; i < nj; i++) hk->shown_state[i] = KHKV_PENDING;
    hk->dlg = dlg;
    hk_timer_hk = hk;
    hk->timer = SetTimer(NULL, 0, 250, hk_timer_proc);
    dlg_label_change(hk->banner, dlg, KT_HK_VERIFY_STARTING);
}

/* The selected entries, in list order. Returns how many; fills idx[]. */
static int hk_selected(struct hk_data *hk, dlgparam *dlg, int *idx, int max)
{
    int i, n = 0;
    for (i = 0; hk->keys && i <= hk->keys->n && n < max; i++) {
        int id;
        if (!dlg_listbox_issel(hk->listbox, dlg, i))
            continue;
        id = dlg_listbox_getid(hk->listbox, dlg, i);
        if (id >= 0 && id < hk->keys->n)
            idx[n++] = id;
    }
    return n;
}

/* Every row the list shows (the filter's), in list order. */
static int hk_shown(struct hk_data *hk, int *idx, int max)
{
    HWND h = kitty_cfg_ctrl_hwnd(hk->listbox);
    int n = 0, rows = h ? (int)SendMessage(h, LB_GETCOUNT, 0, 0) : 0;
    for (int r = 1; r < rows && n < max; r++) {
        int id = (int)SendMessage(h, LB_GETITEMDATA, r, 0);
        if (hk->keys && id >= 0 && id < hk->keys->n)
            idx[n++] = id;
    }
    return n;
}

/* Delete in this order: the higher key number of a type first, as deleting
 * a key moves the keys after it up one number. */
static struct hk_data *hk_del_hk;
static int hk_del_cmp(const void *av, const void *bv)
{
    const struct kitty_hostkey_entry *a = &hk_del_hk->keys->items[*(const int *)av];
    const struct kitty_hostkey_entry *b = &hk_del_hk->keys->items[*(const int *)bv];
    return b->nth - a->nth;
}

/* ---- the leaf follows the store ---------------------------------------------
 * A key stored by another process (a session, klink) shows up without a
 * click: the store itself is watched - the SshHostKeys key in the registry
 * (RegNotifyChangeKeyValue), the host key folder in a folder store
 * (FindFirstChangeNotification) - and the box's one-second tick reloads the
 * list when it changed. A Verify run going on holds the reload back until
 * it ends. */

static void hk_watch_close(struct hk_data *hk)
{
    if (hk->watch_kind == 1) {
        if (hk->watch) CloseHandle(hk->watch);
        if (hk->watch_key) RegCloseKey(hk->watch_key);
    } else if (hk->watch_kind == 2 && hk->watch)
        FindCloseChangeNotification(hk->watch);
    hk->watch = NULL;
    hk->watch_key = NULL;
    hk->watch_kind = 0;
}

/* (Re)arm the watch. false when the store cannot be watched yet (no key
 * stored at all: the registry key or the folder does not exist). */
static bool hk_watch_arm(struct hk_data *hk)
{
    if (hk->watch_kind == 1) {
        ResetEvent(hk->watch);
        return RegNotifyChangeKeyValue(hk->watch_key, FALSE,
                                       REG_NOTIFY_CHANGE_NAME |
                                       REG_NOTIFY_CHANGE_LAST_SET,
                                       hk->watch, TRUE) == ERROR_SUCCESS;
    }
    if (hk->watch_kind == 2)
        return FindNextChangeNotification(hk->watch) != 0;
    if (store_is_file()) {
        char *dir = portable_item_path("SshHostKeys", "");
        HANDLE w = dir ? FindFirstChangeNotificationA(
            dir, FALSE, FILE_NOTIFY_CHANGE_FILE_NAME |
            FILE_NOTIFY_CHANGE_LAST_WRITE) : INVALID_HANDLE_VALUE;
        sfree(dir);
        if (w == INVALID_HANDLE_VALUE)
            return false;
        hk->watch = w;
        hk->watch_kind = 2;
        return true;
    } else {
        HKEY k;
        if (RegOpenKeyExA(HKEY_CURRENT_USER, kitty_reg_hostkeys(), 0,
                          KEY_NOTIFY, &k) != ERROR_SUCCESS)
            return false;
        hk->watch_key = k;
        hk->watch = CreateEventA(NULL, TRUE, FALSE, NULL);
        hk->watch_kind = 1;
        if (!hk->watch) {
            hk_watch_close(hk);
            return false;
        }
        if (RegNotifyChangeKeyValue(k, FALSE, REG_NOTIFY_CHANGE_NAME |
                                    REG_NOTIFY_CHANGE_LAST_SET, hk->watch,
                                    TRUE) != ERROR_SUCCESS) {
            hk_watch_close(hk);
            return false;
        }
        return true;
    }
}

void kitty_hk_poll(dlgparam *dlg)
{
    struct hk_data *hk = kitty_hk_active;
    (void)dlg;
    if (!hk || !hk->listbox || !hk->dlg || !hk->keys)
        return;                          /* the leaf was not filled yet */
    if (!hk->watch_kind) {
        if (hk_watch_arm(hk))
            hk->reload_pending = true;   /* it may have come into being */
    } else if (WaitForSingleObject(hk->watch, 0) == WAIT_OBJECT_0) {
        hk->reload_pending = true;
        if (!hk_watch_arm(hk))
            hk_watch_close(hk);          /* gone: armed again on the next tick */
    }
    if (hk->reload_pending && !hk->run) {
        hk->reload_pending = false;
        hk_refill(hk, hk->dlg, true, true);
    }
}

/* The filter field's cue banner (once laid out: it needs the window). */
void hk_set_cue(struct hk_data *hk)
{
    HWND h, parent;
    wchar_t hint[128];
    char cls[16];
    int base, k;
    if (!hk || !hk->filter || !(h = kitty_cfg_ctrl_hwnd(hk->filter)))
        return;
    /* A labelled edit is two windows. The first one is the label, the edit
     * is the next id along. */
    parent = GetParent(h);
    base = GetDlgCtrlID(h);
    for (k = 0; k < 3; k++) {
        HWND c = GetDlgItem(parent, base + k);
        if (c && GetClassNameA(c, cls, sizeof(cls)) && !stricmp(cls, "Edit")) { h = c; break; }
    }
    if (k == 3) return;
    if (MultiByteToWideChar(CP_ACP, 0, KT_HK_FILTER_CUE, -1, hint, lenof(hint)))
        SendMessageW(h, EM_SETCUEBANNER, TRUE, (LPARAM)hint);
}

static void kitty_hk_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    struct hk_data *hk = (struct hk_data *)ctrl->context.p;
    int which = ctrl->context2.i;          /* 0 list, 1 copy, 2 delete, 3 detail, 4 verify, 5 filter */
    int idx[4096], n, i;

    if (!hk) return;
    hk->dlg = dlg;
    switch (which) {
      case 0:
        if (event == EVENT_REFRESH) {
            hk_fill(hk, dlg);
        } else if (event == EVENT_SELCHANGE) {
            HWND h = kitty_cfg_ctrl_hwnd(ctrl);
            if (h && SendMessage(h, LB_GETSEL, 0, 0) > 0) {
                /* the header row. A MOUSE click there sorts by that column;
                 * the arrow keys landing on it (extended selection selects
                 * the caret row) just step back to the first key. */
                RECT hr;
                POINT pt;
                bool mouse = GetKeyState(VK_LBUTTON) < 0 && GetCursorPos(&pt) &&
                    ScreenToClient(h, &pt) &&
                    SendMessage(h, LB_GETITEMRECT, 0, (LPARAM)&hr) != LB_ERR &&
                    PtInRect(&hr, pt);
                SendMessage(h, LB_SETSEL, FALSE, 0);
                if (mouse) {
                    int col = hk_column_at_cursor(hk);
                    if (col == hk->sort_col) hk->sort_desc = !hk->sort_desc;
                    else { hk->sort_col = col; hk->sort_desc = false; }
                    /* a sort keeps the keys (Verify's rows index them) */
                    hk_refill(hk, dlg, false, true);
                    break;
                }
                if (SendMessage(h, LB_GETCOUNT, 0, 0) > 1) {
                    SendMessage(h, LB_SETSEL, TRUE, 1);
                    SendMessage(h, LB_SETCARETINDEX, 1, 0);
                }
            }
            n = hk_selected(hk, dlg, idx, lenof(idx));
            hk_show_detail(hk, dlg, n == 1 ? &hk->keys->items[idx[0]] : NULL);
        }
        break;
      case 3:                              /* the detail box: display only */
        break;
      case 5:                              /* the filter: the list follows each key */
        if (event == EVENT_REFRESH) {
            /* dlg_editbox_set reports a change: not a typed one */
            hk->filter_refreshing = true;
            dlg_editbox_set(ctrl, dlg, hk->filtertext ? hk->filtertext : "");
            hk->filter_refreshing = false;
        } else if (event == EVENT_VALCHANGE && !hk->filter_refreshing) {
            sfree(hk->filtertext);
            hk->filtertext = dlg_editbox_get(ctrl, dlg);
            if (hk->keys)
                hk_refill(hk, dlg, false, true);
        }
        break;
      case 4:                              /* Verify: the selection, else every row shown */
        if (event == EVENT_ACTION) {
            n = hk_selected(hk, dlg, idx, lenof(idx));
            if (!n)
                n = hk_shown(hk, idx, lenof(idx));
            if (!n) { dlg_label_change(hk->banner, dlg, KT_HK_VERIFY_EMPTY); break; }
            hk_verify(hk, dlg, idx, n);
        }
        break;
      case 1:                              /* Copy */
        if (event == EVENT_ACTION) {
            strbuf *sb;
            n = hk_selected(hk, dlg, idx, lenof(idx));
            if (!n) { dlg_label_change(hk->banner, dlg, KT_HK_NOSEL); break; }
            sb = strbuf_new();
            for (i = 0; i < n; i++) {
                const struct kitty_hostkey_entry *e = &hk->keys->items[idx[i]];
                const struct hk_verdict *v = hk_verdict_find(hk, e);
                char *line = kitty_hostkey_describe(e);
                put_fmt(sb, "%s  %s  %s", line,
                        e->first_seen[0] ? e->first_seen : "-",
                        e->last_written[0] ? e->last_written : "-");
                if (v && v->status)
                    put_fmt(sb, "  %s", v->status);
                put_dataz(sb, "\r\n");
                sfree(line);
            }
            SetTextToClipboard(sb->s);
            strbuf_free(sb);
            {
                char *msg = dupprintf(KT_HK_COPIED, n, n == 1 ? "" : "s");
                dlg_label_change(hk->banner, dlg, msg);
                sfree(msg);
            }
        }
        break;
      case 2:                              /* Delete */
        if (kitty_cfg_ro_control(ctrl, dlg, event))
            break;                           /* readonly=yes: greyed */
        if (event == EVENT_ACTION) {
            char *q;
            int done = 0;
            n = hk_selected(hk, dlg, idx, lenof(idx));
            if (!n) { dlg_label_change(hk->banner, dlg, KT_HK_NOSEL); break; }
            if (hk->run) { dlg_label_change(hk->banner, dlg, KT_HK_VERIFY_BUSY); break; }
            if (n == 1) {
                const struct kitty_hostkey_entry *e = &hk->keys->items[idx[0]];
                if (e->of >= 2) {
                    /* one of two or more keys of its type: the others stay */
                    char *hp = dupprintf("%s:%d", e->host, e->port);
                    q = dupprintf(KT_HK_CONFIRM_DELETE_KEEP, e->nth, e->of,
                                  kitty_hostkey_type_name(e->keytype), hp);
                    sfree(hp);
                } else {
                    char *hp = dupprintf("%s:%d (%s)", e->host, e->port,
                                         kitty_hostkey_type_name(e->keytype));
                    q = dupprintf(KT_HK_CONFIRM_DELETE, hp);
                    sfree(hp);
                }
            } else
                q = dupprintf(KT_HK_CONFIRM_DELETE_N, n);
            if (MessageBoxA(kitty_cfg_modal_owner(), q, KT_CAP_KITTY,
                            MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) {
                hk_del_hk = hk;
                qsort(idx, n, sizeof(int), hk_del_cmp);
                for (i = 0; i < n; i++) {
                    const struct kitty_hostkey_entry *e = &hk->keys->items[idx[i]];
                    if (kitty_hostkey_delete_nth(e->host, e->port, e->keytype, e->nth))
                        done++;
                }
                hk_fill(hk, dlg);
                {
                    char *msg = dupprintf(KT_HK_DELETED, done, done == 1 ? "" : "s");
                    dlg_label_change(hk->banner, dlg, msg);
                    sfree(msg);
                }
            }
            sfree(q);
        }
        break;
    }
}

/* The box is closing (windows/dialog.c, before its memory goes): a running
 * verification keeps its worker thread - it frees the run itself when the
 * last klink returns - but the timer that polled it stops here. The store
 * is no longer watched, the panel state is forgotten. */
/* the closing hook before this panel's: chained, or the panels built
 * earlier (Broadcast, the named proxy editor) lost theirs */
static void (*hk_prev_closing_hook)(void);

static void hk_box_closing(void)
{
    struct hk_data *hk = kitty_hk_active;
    if (hk) {
        hk_run_stop(hk);
        hk_watch_close(hk);
        for (int i = 0; i < hk->nverdicts; i++) {
            hk_verdict_clear(&hk->verdicts[i]);
            sfree(hk->verdicts[i].host); sfree(hk->verdicts[i].keytype);
        }
        sfree(hk->verdicts);
        sfree(hk->shown_state);
        sfree(hk->vrows);
        sfree(hk->filtertext);
        sfree(hk->select_hash);
        kitty_hostkeys_free(hk->keys);
        hk->verdicts = NULL; hk->keys = NULL; hk->shown_state = NULL;
        hk->vrows = NULL; hk->filtertext = NULL; hk->select_hash = NULL;
        hk->nverdicts = 0; hk->verdicts_alloc = 0; hk->nvrows = 0;
    }
    hk_timer_hk = NULL;
    kitty_hk_active = NULL;
    if (hk_prev_closing_hook)
        hk_prev_closing_hook();
}

static void scb_panel_hostkeys(struct controlbox *b)
{
    static const char *const path = KCFG_PATH_HOSTKEYS;
    struct hk_data *hk = (struct hk_data *)ctrl_alloc(b, sizeof(*hk));
    struct controlset *s;
    dlgcontrol *c;

    /* A previous box's run keeps its thread; its timer must not reach the
     * freed panel state. */
    if (kitty_hk_active && kitty_hk_active->run)
        hk_run_stop(kitty_hk_active);
    hk_timer_hk = NULL;
    memset(hk, 0, sizeof(*hk));
    kitty_hk_active = hk;
    if (kitty_cfg_box_closing_hook != hk_box_closing) {
        hk_prev_closing_hook = kitty_cfg_box_closing_hook;
        kitty_cfg_box_closing_hook = hk_box_closing;
    }
    /* opened from the notice of a key the host key update stored
     * (-hkfilter / -hkselect): the filter set to the host, that key selected */
    if (kitty_cfgbox_hk_filter_text) {
        hk->filtertext = kitty_cfgbox_hk_filter_text;
        kitty_cfgbox_hk_filter_text = NULL;
    }
    if (kitty_cfgbox_hk_select_hash) {
        hk->select_hash = kitty_cfgbox_hk_select_hash;
        kitty_cfgbox_hk_select_hash = NULL;
    }
    ctrl_settitle(b, path, KT_HK_TITLE);
    s = ctrl_getset(b, path, "keys", KT_HK_GROUP);
    /* the search box, the group's first row: the list follows each key */
    hk->filter = ctrl_editbox(s, KT_HK_FILTER, NO_SHORTCUT, 85, HELPCTX(kitty_host_keys),
                              kitty_hk_handler, P(hk), P(NULL));
    hk->filter->context2 = I(5);
    hk->listbox = ctrl_listbox(s, NULL, NO_SHORTCUT, HELPCTX(kitty_host_keys),
                               kitty_hk_handler, P(hk));
    hk->listbox->context2 = I(0);
    hk->listbox->listbox.height = 4;     /* the floor; the fill hook grows it */
    hk->listbox->listbox.multisel = 2;   /* extended: the arrow keys select */
    hk->listbox->listbox.headerrow = true;
    hk->listbox->listbox.rowink = hk_row_ink;
    hk->listbox->listbox.ncols = 6;
    hk->listbox->listbox.percentages = snewn(6, int);
    hk->listbox->listbox.percentages[0] = 26;   /* Host */
    hk->listbox->listbox.percentages[1] = 20;   /* Type and bits */
    hk->listbox->listbox.percentages[2] = 16;   /* SHA256 (a prefix; the detail box has it whole) */
    hk->listbox->listbox.percentages[3] = 11;   /* First seen */
    hk->listbox->listbox.percentages[4] = 11;   /* Last written */
    hk->listbox->listbox.percentages[5] = 16;   /* Verified */
    /* The selected key in full: both fingerprints, both stamps, the klink
     * call that repeats the check, and the verdict. A read-only edit, so
     * the text can be selected and copied too. */
    hk->detail = ctrl_editbox_multiline(s, NULL, NO_SHORTCUT, 6, true,
                                        HELPCTX(kitty_host_keys),
                                        kitty_hk_handler, P(hk), P(NULL));
    hk->detail->context2 = I(3);
    /* The count / progress / summary line gets the full width: the
     * verification summary did not fit beside three buttons. */
    hk->banner = ctrl_text(s, " ", HELPCTX(kitty_host_keys));
    ctrl_columns(s, 3, 34, 33, 33);
    c = ctrl_pushbutton(s, KT_HK_COPY, NO_SHORTCUT, HELPCTX(kitty_host_keys),
                        kitty_hk_handler, P(hk));
    c->context2 = I(1); c->column = 0;
    c = ctrl_pushbutton(s, KT_HK_DELETE, NO_SHORTCUT, HELPCTX(kitty_host_keys),
                        kitty_hk_handler, P(hk));
    c->context2 = I(2); c->column = 1;
    c = ctrl_pushbutton(s, KT_HK_VERIFY, NO_SHORTCUT, HELPCTX(kitty_host_keys),
                        kitty_hk_handler, P(hk));
    c->context2 = I(4); c->column = 2;
    hk->verify = c;
    ctrl_columns(s, 1, 100);
}

/* Security > Host keys > Settings: the settings for every session, stored
 * as the other KiTTY++ Settings (kset_keys: kitty.ini or the registry, by
 * the store in use). A leaf of their own: on the list's panel they took the
 * rows the list needs (at 200% the list kept a header and three rows). */
static void scb_panel_hostkey_settings(struct controlbox *b)
{
    struct controlset *s;

    ctrl_settitle(b, KCFG_PATH_HOSTKEY_SETTINGS, KT_HK_SETTINGS_TITLE);
    s = ctrl_getset(b, KCFG_PATH_HOSTKEY_SETTINGS, "switches",
                    KT_HK_SWITCHES_GROUP);
    ctrl_checkbox(s, KT_HK_ACCEPTNEW_ALL, NO_SHORTCUT, HELPCTX(kitty_host_key_settings),
                  kitty_kset_handler, P((void *)kset_find(KI_AUTOSTORESSHKEY)));
    /* updatehostkeys, its four values. Width 100: the label on a
     * line of its own, the list below it at full width (the texts are long) */
    ctrl_droplist(s, KT_HK_UPDATE_ALL, NO_SHORTCUT, 100, HELPCTX(kitty_host_key_settings),
                  kitty_kset_handler, P((void *)kset_find(KI_UPDATEHOSTKEYS)));
    /* hostkeyspertype: 1-32 */
    ctrl_editbox(s, KT_HK_PERTYPE, NO_SHORTCUT, 25, HELPCTX(kitty_host_key_settings),
                 kitty_kset_handler, P((void *)kset_find(KI_HOSTKEYSPERTYPE)), ED_STR);
    /* [KiTTY] hostkeymigration, greyed when a policy sets it */
    ctrl_checkbox(s, KT_SECURITY_HOSTKEYMIGRATION, NO_SHORTCUT,
                  HELPCTX(kitty_host_key_settings), kitty_kset_handler,
                  KSET(KI_HOSTKEYMIGRATION));
}

/* ---- the splitter between the list and the detail box ---------------------- */

/*
 * After a Verify, the detail box is where the full
 * fingerprints and the verdict are read, and four visible lines are few. A
 * thin bar between the list and the box moves the boundary with the mouse:
 * the list gives what the box gains. The offset is remembered for the
 * process (the panel is re-laid out on every resize and every visit; the
 * placement hook puts the boundary back where it was dragged to).
 */
static int hk_split_offset = 0;             /* px the boundary was dragged down (+) or up (-) */
HWND hk_splitter = NULL;
static HWND hk_split_above = NULL, hk_split_below = NULL;   /* the list, the detail box */
static int hk_split_drag_y = -1;            /* screen y at button-down, -1 = not dragging */
static int hk_split_min_above = 60, hk_split_min_below = 40;

static bool hk_split_rects(RECT *a, RECT *b)
{
    HWND parent;
    if (!hk_split_above || !hk_split_below || !IsWindow(hk_split_above) || !IsWindow(hk_split_below))
        return false;
    parent = GetParent(hk_split_above);
    if (!GetWindowRect(hk_split_above, a) || !GetWindowRect(hk_split_below, b))
        return false;
    MapWindowPoints(NULL, parent, (POINT *)a, 2);
    MapWindowPoints(NULL, parent, (POINT *)b, 2);
    return true;
}

/* Put the boundary at anchor + dy (clamped, whole rows). `a`/`b` are the
 * rects the drag started from, in parent coordinates. Whole rows, because
 * a list box rounds its height to them anyway: requesting a row-multiple
 * means the list ends exactly where the box and the bar are put, and a
 * move that rounds to the row already shown does nothing at all - the
 * three windows move in ONE deferred pass, so a drag does not flicker
 * (the first version flickered on every drag). */
static int hk_split_shown_dy = INT_MIN;     /* the dy last applied in this drag */
static void hk_split_apply(const RECT *a, const RECT *b, int dy)
{
    int gap = b->top - a->bottom, ih;
    HDWP dwp;
    if (!hk_split_above || !hk_split_below) return;
    ih = (int)SendMessage(hk_split_above, LB_GETITEMHEIGHT, 0, 0);
    if (ih > 0) dy = (dy >= 0 ? (dy + ih / 2) / ih : -((-dy + ih / 2) / ih)) * ih;   /* whole rows */
    if ((a->bottom - a->top) + dy < hk_split_min_above) dy = hk_split_min_above - (a->bottom - a->top);
    if ((b->bottom - b->top) - dy < hk_split_min_below) dy = (b->bottom - b->top) - hk_split_min_below;
    if (ih > 0) dy = (dy / ih) * ih;                    /* the clamp must not break the row grid */
    if (dy == hk_split_shown_dy) return;                /* nothing changed: no repaint */
    hk_split_shown_dy = dy;
    dwp = BeginDeferWindowPos(3);
    if (dwp) dwp = DeferWindowPos(dwp, hk_split_above, NULL, 0, 0, a->right - a->left,
                                  (a->bottom - a->top) + dy,
                                  SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    if (dwp) dwp = DeferWindowPos(dwp, hk_split_below, NULL, b->left, a->bottom + dy + gap,
                                  b->right - b->left, b->bottom - (a->bottom + dy + gap),
                                  SWP_NOZORDER | SWP_NOACTIVATE);
    if (dwp && hk_splitter)
        dwp = DeferWindowPos(dwp, hk_splitter, HWND_TOP, a->left, a->bottom + dy - 2,
                             a->right - a->left, gap + 4, SWP_NOACTIVATE);
    if (dwp) EndDeferWindowPos(dwp);
}

/* the drag: anchor rects and the offset at button-down */
static RECT hk_drag_a, hk_drag_b;
static int hk_drag_off0;

static LRESULT CALLBACK hk_splitter_proc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
      case WM_SETCURSOR:
        SetCursor(LoadCursor(NULL, IDC_SIZENS));
        return TRUE;
      case WM_LBUTTONDOWN: {
        POINT pt; GetCursorPos(&pt);
        if (!hk_split_rects(&hk_drag_a, &hk_drag_b)) return 0;
        hk_split_drag_y = pt.y;
        hk_drag_off0 = hk_split_offset;
        hk_split_shown_dy = INT_MIN;
        SetCapture(hwnd);
        return 0;
      }
      case WM_MOUSEMOVE:
        if (hk_split_drag_y >= 0 && (wParam & MK_LBUTTON)) {
            POINT pt; GetCursorPos(&pt);
            /* always from the anchor: the total drag, not a delta chain */
            hk_split_apply(&hk_drag_a, &hk_drag_b, pt.y - hk_split_drag_y);
            if (hk_split_shown_dy != INT_MIN)
                hk_split_offset = hk_drag_off0 + hk_split_shown_dy;
        }
        return 0;
      case WM_LBUTTONUP:
      case WM_CAPTURECHANGED:
        if (hk_split_drag_y >= 0) { hk_split_drag_y = -1; if (GetCapture() == hwnd) ReleaseCapture(); }
        return 0;
      case WM_ERASEBKGND:
        return 1;
      case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT r; GetClientRect(hwnd, &r);
        {
            HBRUSH back = kitty_theme_backbrush(GetParent(hwnd));
            FillRect(hdc, &r, back ? back : GetSysColorBrush(COLOR_BTNFACE));
        }
        /* the grip: three dots in the middle, in the text colour, dimmed */
        {
            bool dark = kitty_theme_window_dark(GetParent(hwnd));
            COLORREF ink = dark ? RGB(150, 150, 150) : GetSysColor(COLOR_GRAYTEXT);
            int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
            for (int i = -1; i <= 1; i++) {
                RECT d = { cx + i * 6 - 1, cy - 1, cx + i * 6 + 1, cy + 1 };
                HBRUSH b = CreateSolidBrush(ink);
                FillRect(hdc, &d, b);
                DeleteObject(b);
            }
        }
        EndPaint(hwnd, &ps);
        return 0;
      }
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

/* Called from the placement hook once the leaf is laid out: create or move
 * the bar into the gap between the list and the detail box, then put the
 * boundary back where it was last dragged. */
void hk_place_splitter(struct hk_data *hk)
{
    static bool registered = false;
    HWND above, below, parent;
    RECT a, b;
    int want;

    if (!hk || !hk->listbox || !hk->detail) return;
    above = kitty_cfg_ctrl_hwnd(hk->listbox);
    below = kitty_cfg_ctrl_hwnd(hk->detail);
    if (!above || !below) return;
    hk_split_above = above; hk_split_below = below;
    parent = GetParent(above);
    if (!registered) {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = hk_splitter_proc;
        wc.hInstance = GetModuleHandle(NULL);
        wc.lpszClassName = "KittySplitter";
        wc.hCursor = LoadCursor(NULL, IDC_SIZENS);
        RegisterClassA(&wc);
        registered = true;
    }
    if (hk_splitter && (!IsWindow(hk_splitter) || GetParent(hk_splitter) != parent)) {
        if (IsWindow(hk_splitter)) DestroyWindow(hk_splitter);
        hk_splitter = NULL;
    }
    if (!hk_split_rects(&a, &b)) return;
    /* the list's row height bounds the drag: two rows plus the header at least */
    {
        int ih = (int)SendMessage(above, LB_GETITEMHEIGHT, 0, 0);
        if (ih > 0) hk_split_min_above = ih * 3 + 4;
        hk_split_min_below = ih > 0 ? ih * 2 + 4 : 40;
    }
    if (!hk_splitter)
        hk_splitter = CreateWindowExA(0, "KittySplitter", "", WS_CHILD | WS_VISIBLE,
                                      a.left, a.bottom - 2, a.right - a.left, (b.top - a.bottom) + 4,
                                      parent, NULL, GetModuleHandle(NULL), NULL);
    else
        SetWindowPos(hk_splitter, HWND_TOP, a.left, a.bottom - 2, a.right - a.left,
                     (b.top - a.bottom) + 4, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    /* the layout put the boundary at its natural place; re-apply the drag */
    want = hk_split_offset;
    hk_split_shown_dy = INT_MIN;
    if (want) {
        hk_split_apply(&a, &b, want);
        hk_split_offset = hk_split_shown_dy != INT_MIN ? hk_split_shown_dy : 0;
    }
}

/* ==== Updates, foreign sessions, agent check, missing features ========== */

static void checkupdate_button_handler(dlgcontrol *ctrl, dlgparam *dp,
                                       void *data, int event)
{
    if (event == EVENT_ACTION)
        CheckVersionFromWebSite(GetActiveWindow(), 0);   /* config box: no live terminal */
}

/* KiTTY: checkbox to also show (and thus allow deleting) sessions stored in the
 * read-only fallback hives (old 9bis KiTTY + stock PuTTY). Off by default so the
 * list shows only KiTTY's own sessions and a stock-PuTTY session is never
 * deleted unless the user deliberately reveals it. Toggling re-enumerates the
 * list immediately. The flag lives in the registry (windows/storage.c). */
/*
 * The line under the saved-session list, and the button beside it.
 *
 * It exists for one reason: the list is showing sessions the user did not
 * create in this KiTTY, and nothing else on the panel shows it. The button
 * is the same jump the proxy panel uses - the setting lives on one panel
 * only, and this is a pointer to it, not a second copy of it.
 */
void kitty_foreignnotice_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                        void *data, int event)
{
    (void)ctrl; (void)dlg; (void)data;
    if (event == EVENT_ACTION)
        kitty_cfg_goto_panel("Application/Migration");
}

static void kitty_showforeign_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                      void *data, int event)
{
    struct sessionsaver_data *ssd =
        (struct sessionsaver_data *)ctrl->context.p;
    if (!ssd)
        ssd = session_filter_ssd;      /* Application > Migration */
    if (kitty_cfg_ro_control(ctrl, dlg, event))
        return;                        /* readonly=yes: kept as stored */
    if (event == EVENT_REFRESH) {
        dlg_checkbox_set(ctrl, dlg, kitty_get_show_foreign_sessions());
    } else if (event == EVENT_VALCHANGE) {
        kitty_set_show_foreign_sessions(dlg_checkbox_get(ctrl, dlg));
        /* re-enumerate so the list shows/hides the foreign sessions at once */
        if (ssd) {
            get_sesslist(&ssd->sesslist, false);
            get_sesslist(&ssd->sesslist, true);
            kitty_session_folder_cache_clear();
            dlg_refresh(ssd->listbox, dlg);
        }
    }
}

/* KiTTY: [KiTTY] verifyagent - the warning a signed kitty.exe shows when an
 * unverified program answers its SSH agent requests (kitty_win.c, the
 * serving-agent check). A GLOBAL application setting, deliberately not part
 * of the session's Conf: the checkbox reads and writes the settings store
 * directly, and a change applies to windows opened from then on. */
static void kitty_verifyagent_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                      void *data, int event)
{
    (void)data;
    if (event == EVENT_REFRESH) {
        char cfg[16];
        int warn = 1;
        if (ReadParameterN(INIT_SECTION, KI_VERIFYAGENT, cfg, sizeof(cfg)) &&
            !stricmp(cfg, "no"))
            warn = 0;
        dlg_checkbox_set(ctrl, dlg, warn);
    } else if (event == EVENT_VALCHANGE) {
        WriteParameter(INIT_SECTION, KI_VERIFYAGENT,
                       dlg_checkbox_get(ctrl, dlg) ? "yes" : "no");
    }
}

/* KiTTY: [KiTTY] warnmissingfeatures - the one line a session prints listing
 * what this version of Windows cannot provide (kitty_win.c,
 * kitty_report_missing_features). Global, like the switch above, and read
 * when a window opens: a change reaches the windows opened after it. The
 * Event Log entry is written whatever this is set to - the checkbox governs
 * the interruption, not the record. */
/* Application > Security > KiTTY++ Event Viewer: a custom view of the
 * suite's records - the source the 9xx records are written under
 * (KiTTY++), and the sources of the session, console-tool and
 * kittygen records (kitty_eventids.h), in the Application log, where those
 * land without the system-wide installation, and in the log KiTTY++_Session
 * when that installation made it (a query naming a missing log fails the
 * whole view). The view is a file in the temp folder handed to eventvwr /v:
 * (Vista on); Windows XP's Event Viewer takes no view, so there - or when
 * the view cannot be written or started - the whole log opens. */
#define KITTY_SESSION_EVENTLOG_KEY \
    "SYSTEM\\CurrentControlSet\\Services\\EventLog\\" KITTY_EVLOG_SESSION

static int kitty_session_eventlog_exists(void)
{
    return kitty_winkey_exists(HKEY_LOCAL_MACHINE, KITTY_SESSION_EVENTLOG_KEY, 0);
}

static void kitty_eventviewer_open(HWND owner)
{
    char view[1536];
    /* %TEMP% and the view file whole */
    char *tmp = kitty_temp_path_dup(), *path, *args;
    int len = snprintf(view, sizeof(view),
        "<ViewerConfig><QueryConfig><QueryParams><UserQuery/></QueryParams>"
        "<QueryNode><Name>" KT_CAP_KITTYPP "</Name><QueryList>"
        "<Query Id=\"0\" Path=\"Application\"><Select Path=\"Application\">"
        "*[System[Provider[@Name='" KT_RENAME_GUARD_TITLE "']]]"
        "</Select><Select Path=\"Application\">"
        "*[System[Provider[@Name='" KITTY_EVSRC_KITTY "' or @Name='"
        KITTY_EVSRC_CLI "' or @Name='" KITTY_EVSRC_KITTYGEN "']]]"
        "</Select>%s</Query></QueryList></QueryNode></QueryConfig></ViewerConfig>",
        kitty_session_eventlog_exists() ?
        "<Select Path=\"" KITTY_EVLOG_SESSION "\">*</Select>" : "");

    if (LOBYTE(LOWORD(GetVersion())) >= 6 && tmp &&
        len > 0 && len < (int)sizeof(view)) {
        int shown;
        path = dupprintf("%sKiTTYpp-events.xml", tmp);
        args = dupprintf("/v:\"%s\"", path);
        shown = kitty_write_file_whole(path, view, (size_t)len) &&
            (INT_PTR)ShellExecuteA(owner, "open", "eventvwr.exe", args, NULL,
                                   SW_SHOWNORMAL) > 32;
        sfree(path);
        sfree(args);
        if (shown) {
            sfree(tmp);
            return;
        }
    }
    sfree(tmp);
    ShellExecuteA(owner, "open", "eventvwr.msc", NULL, NULL, SW_SHOWNORMAL);
}

static void kitty_eventviewer_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                      void *data, int event)
{
    (void)ctrl; (void)data;
    if (event == EVENT_ACTION)
        kitty_eventviewer_open(dlg->hwnd);
}

static void kitty_warnfeatures_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                       void *data, int event)
{
    (void)data;
    if (event == EVENT_REFRESH) {
        char cfg[16];
        int say = 1;
        if (ReadParameterN(INIT_SECTION, KI_WARNMISSINGFEATURES, cfg,
                           sizeof(cfg)) && !stricmp(cfg, "no"))
            say = 0;
        dlg_checkbox_set(ctrl, dlg, say);
    } else if (event == EVENT_VALCHANGE) {
        WriteParameter(INIT_SECTION, KI_WARNMISSINGFEATURES,
                       dlg_checkbox_get(ctrl, dlg) ? "yes" : "no");
    }
}


/*
 * setup_config_box, split into one static helper per panel group. The
 * helper bodies are the exact former contents of the single big function
 * (moved verbatim, in the same order - panel creation order defines the
 * treeview); only the signatures and per-helper local declarations are
 * new. setup_config_box itself is now just the dispatcher at the bottom.
 */

/*
 * Each per-protocol configuration GUI panel is conditionally
 * displayed. We don't display it if this binary doesn't contain a
 * backend for its protocol at all; we don't display it if we're
 * already in mid-session with a different protocol selected; and
 * even if we _do_ have this protocol selected, we don't display
 * the panel if the protocol doesn't permit any mid-session
 * reconfiguration anyway. (Used by the SSH and serial/telnet/
 * rlogin/SUPDUP helpers below; midsession/protocol are their
 * parameters.)
 */


/*
 * The program name the six panel titles print ("Basic options for your %s
 * session", "Options controlling %s's window", ...): KiTTY++.
 */
const char *scb_title_appname(void)
{
    return KT_CAP_KITTYPP;
}


/* ==== Config Window: theme, flags, sizes - and Security ================= */

/*
 * Application > Config Window.
 *
 * Settings about the configuration box itself. All three are kitty.ini keys,
 * not session values, so the handlers read and write there directly - there is
 * no Save on an application setting and no Conf that could carry them.
 *
 * WARNING: the box's geometry cannot take effect in the window you are looking
 * at - it is decided when the box is built, so a change here writes the file
 * and the next configuration window comes up with it. The theme is the
 * exception: it is applied at once, here and in every other open KiTTY++
 * window (kitty_cfgwin_theme_handler). The panel shows which is which rather
 * than leaving someone to wonder why nothing moved.
 */
static void kitty_cfgwin_theme_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                       void *data, int event)
{
    static const int prefs[] = { KITTY_THEME_SYSTEM, KITTY_THEME_LIGHT,
                                 KITTY_THEME_DARK };
    static const char *const names[] = { KT_CFG_THEME_FOLLOW_WINDOWS, KT_CFG_THEME_LIGHT, KT_CFG_THEME_DARK };
    int i;

    if (event == EVENT_REFRESH) {
        int cur = kitty_theme_app_pref();
        dlg_update_start(ctrl, dlg);
        dlg_listbox_clear(ctrl, dlg);
        for (i = 0; i < 3; i++)
            dlg_listbox_addwithid(ctrl, dlg, names[i], prefs[i]);
        for (i = 0; i < 3; i++)
            if (prefs[i] == cur)
                dlg_listbox_select(ctrl, dlg, i);
        dlg_update_done(ctrl, dlg);
    } else if (event == EVENT_SELCHANGE) {
        int idx = dlg_listbox_index(ctrl, dlg);
        if (idx >= 0 && idx < 3) {
            WriteParameter(INIT_SECTION, KI_THEME,
                           (char *)kitty_theme_pref_to_string(prefs[idx]));
            kitty_theme_app_pref_forget();   /* the cached answer is stale */
            /*
             * And show it, here, now.
             *
             * Without this the colours changed only on the next activation,
             * when the CBT hook re-themes a window whose remembered darkness
             * no longer matches, so the setting looked inert until you
             * clicked away and back. This is that same call, made at the
             * moment the choice is made; the theme reads the store we have
             * just written.
             */
            kitty_theme_apply(kitty_cfg_modal_owner(), kitty_theme_app_dark());
            /* ...and the other windows of this process: Manage Sessions
             * opened by Manage..., Arrange, the boxes it owns. */
            kitty_theme_follow_store();
            /* ...and the terminal's own title bar and border, through the
             * resting-state path (a workplace green stays green). In the
             * hand-off process there is no terminal and the call is a no-op. */
            kitty_frame_restore_resting();
            /* ...and the popup menus of this process, from the next one
             * opened (the app mode, then FlushMenuThemes). */
            kitty_theme_app_mode(kitty_theme_app_pref());
            /* ...and every other open KiTTY++ window, in this process and in
             * all the others - Manage Sessions, other configuration windows,
             * the launcher, kageant, kittygen, the terminals' frames. Each
             * re-reads its own store, so a copy keeping the setting elsewhere
             * (portable next to installed) stays as it is. Our own windows get
             * it too and find nothing left to change. */
            kitty_theme_announce_change();
        }
    }
}

/*
 * The Session-panel group on Application > Config Window.
 *
 * These settings were all kitty.ini-only until now, and they share a shape:
 * each decides what the configuration window PUTS IN the Session panel, and
 * each is read when the panel's controls are declared - so a change lands in
 * the next configuration window, not this one. Stated once at the foot of the
 * group rather than on every control.
 *
 * ctrl->context.p holds the key, exactly as the number fields above do.
 */
/* kitty.c owns these; declared here because this file has no header for them
 * and an implicit declaration disagrees with the const-qualified real one. */

static void kitty_cfgwin_flag_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                      void *data, int event)
{
    const char *key = (const char *)ctrl->context.p;
    int cur;

    /* read from kitty.ini at every use, no running copy: nothing to set */
    if (!strcmp(key, KI_CONFIGBOX_CONFIRMDELETE)) {
        if (event == EVENT_REFRESH)
            dlg_checkbox_set(ctrl, dlg, kitty_cfg_confirm_delete() != 0);
        else if (event == EVENT_VALCHANGE)
            /* store-pairs: write param ConfigBox KI_CONFIGBOX_CONFIRMDELETE - the one key of this branch */
            WriteParameter(KI_SECTION_CONFIGBOX, (char *)key,
                           dlg_checkbox_get(ctrl, dlg) ? "yes" : "no");
        return;
    }

    /* read once per process at the first scroll (windows/dialog.c,
     * kitty_cfg_scroll_animated): a change takes effect at the next start */
    if (!strcmp(key, KI_CONFIGBOX_ANIMATE)) {
        if (event == EVENT_REFRESH) {
            char v[16] = "";
            ReadParameterN(KI_SECTION_CONFIGBOX, KI_CONFIGBOX_ANIMATE,
                           v, sizeof(v));
            dlg_checkbox_set(ctrl, dlg, !stricmp(v, "yes"));
        } else if (event == EVENT_VALCHANGE)
            /* store-pairs: write param ConfigBox KI_CONFIGBOX_ANIMATE - the one key of this branch */
            WriteParameter(KI_SECTION_CONFIGBOX, (char *)key,
                           dlg_checkbox_get(ctrl, dlg) ? "yes" : "no");
        return;
    }

    if (!strcmp(key, KI_CONFIGBOX_FILTER))              cur = GetSessionFilterFlag();
    else if (!strcmp(key, KI_CONFIGBOX_FOLDERNAVIGATION)) cur = GetFolderNavigationFlag();
    else if (!strcmp(key, KI_CONFIGBOX_SUPDUP))          cur = GetConfigBoxSupdupFlag();
    else if (!strcmp(key, KI_CONFIGBOX_RLOGIN))          cur = GetConfigBoxRloginFlag();
    else                                      cur = GetLoadLastSessionFlag();

    if (event == EVENT_REFRESH) {
        dlg_checkbox_set(ctrl, dlg, cur != 0);
    } else if (event == EVENT_VALCHANGE) {
        int on = dlg_checkbox_get(ctrl, dlg) ? 1 : 0;
        /* store-pairs: write param ConfigBox KI_CONFIGBOX_FILTER,KI_CONFIGBOX_FOLDERNAVIGATION,KI_CONFIGBOX_SUPDUP,KI_CONFIGBOX_RLOGIN,KI_CONFIGBOX_LOADLASTSESSION - the checkboxes of this handler (ctrl->context.p) */
        WriteParameter(KI_SECTION_CONFIGBOX, (char *)key, on ? "yes" : "no");
        /* The running value too - EVENT_REFRESH answers from it, so writing
         * only the file leaves the box redisplaying the old state the moment
         * the panel is left and re-entered. */
        if (!strcmp(key, KI_CONFIGBOX_FILTER))               SetSessionFilterFlag(on);
        else if (!strcmp(key, KI_CONFIGBOX_FOLDERNAVIGATION)) SetFolderNavigationFlag(on);
        else if (!strcmp(key, KI_CONFIGBOX_SUPDUP))          SetConfigBoxSupdupFlag(on);
        else if (!strcmp(key, KI_CONFIGBOX_RLOGIN))          SetConfigBoxRloginFlag(on);
        else                                       SetLoadLastSessionFlag(on);
    }
}

/* Show "Default Settings": never / always / only in root - [ConfigBox]
 * defaultsettings=no|yes|root (kitty_params.c; the list queries
 * kitty_default_row_shown in kitty_config_session.c). */
static void kitty_cfgwin_defaultrow_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                            void *data, int event)
{
    static const int vals[] = { 0, 1, 2 };
    static const char *const names[] = {
        KT_SESSION_PARAMETER_DEFAULT_NEVER, KT_SESSION_PARAMETER_DEFAULT_ALWAYS,
        KT_SESSION_PARAMETER_DEFAULT_ROOT };
    static const char *const keys[] = { "no", "yes", "root" };
    int i;
    (void)data;

    if (event == EVENT_REFRESH) {
        int cur = GetDefaultSettingsFlag();
        dlg_update_start(ctrl, dlg);
        dlg_listbox_clear(ctrl, dlg);
        for (i = 0; i < 3; i++)
            dlg_listbox_addwithid(ctrl, dlg, names[i], vals[i]);
        for (i = 0; i < 3; i++)
            if (vals[i] == cur)
                dlg_listbox_select(ctrl, dlg, i);
        dlg_update_done(ctrl, dlg);
    } else if (event == EVENT_SELCHANGE) {
        int idx = dlg_listbox_index(ctrl, dlg);
        if (idx >= 0 && idx < 3) {
            WriteParameter(KI_SECTION_CONFIGBOX, KI_CONFIGBOX_DEFAULTSETTINGS, (char *)keys[idx]);
            SetDefaultSettingsFlag(vals[idx]);   /* the list follows without a restart */
        }
    }
}

/* Reset Default Settings: after a confirmation, "Default Settings" is
 * rewritten with the built-in defaults. load_open_settings(NULL) reads no
 * stored key, so every value is conf.h's default - the KiTTY++ defaults,
 * which test_conf pins. Written with save_settings, the Save button's call,
 * so the registry and the session folder both land where a Save lands; the
 * store is backed up first, as before any overwrite of a saved session. */
static void kitty_reset_default_answer(int yes, void *ctx)
{
    extern int kitty_backup_before(HWND owner, int own_report);
    extern char *kitty_backup_not_done(void);
    Conf *conf;
    char *err;
    (void)ctx;
    if (!yes || GetReadOnlyFlag())     /* readonly=yes: the button is greyed */
        return;
    conf = conf_new();
    load_open_settings(NULL, conf);
    /* no backup and not chosen to go on without one: the stop takes the
     * reset's own failure path */
    { extern void kitty_mpw_user_action_begin(void); kitty_mpw_user_action_begin(); }
    err = kitty_backup_before(kitty_cfg_modal_owner(), 1)
        ? save_settings(KITTY_DEFAULT_SESSION, conf) : kitty_backup_not_done();
    { extern void kitty_mpw_user_action_end(void); kitty_mpw_user_action_end(); }
    conf_free(conf);
    if (err) {
        char *msg = dupprintf(KT_SESSION_PARAMETER_RESET_DEFAULT_FAILED, err);
        kitty_info_modeless(kitty_cfg_modal_owner(), KT_SESSION_PARAMETER_RESET_DEFAULT,
                            msg, NULL, NULL);
        sfree(msg);
        sfree(err);
        return;
    }
    kitty_info_modeless(kitty_cfg_modal_owner(), KT_SESSION_PARAMETER_RESET_DEFAULT,
                        KT_SESSION_PARAMETER_RESET_DEFAULT_DONE, NULL, NULL);
}

static void kitty_reset_default_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                        void *data, int event)
{
    (void)data;
    if (kitty_cfg_ro_control(ctrl, dlg, event))
        return;                        /* readonly=yes: greyed */
    if (event != EVENT_ACTION)
        return;
    if (!kitty_confirm_modeless_words(kitty_cfg_modal_owner(),
                                      KT_SESSION_PARAMETER_RESET_DEFAULT,
                                      KT_SESSION_PARAMETER_RESET_DEFAULT_Q, NULL,
                                      KT_SESSION_PARAMETER_RESET_DEFAULT_YES,
                                      KT_SESSION_PARAMETER_RESET_DEFAULT_NO,
                                      kitty_reset_default_answer, NULL))
        MessageBeep(MB_ICONWARNING);   /* no box: nothing is reset */
}

/* Two droplists in the same group: the named-proxy chooser's visibility, and
 * what a double click on a saved session does. */
static void kitty_cfgwin_proxysel_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                          void *data, int event)
{
    static const int vals[] = { 0, 1, -1 };            /* auto, yes, no */
    static const char *const names[] = {
        KT_CFG_PROXYCHOOSER_ONCE_DEFINED, KT_SESSION_ALWAYS, KT_SESSION_NEVER };
    static const char *const keys[] = { "auto", "yes", "no" };
    int i;

    if (event == EVENT_REFRESH) {
        int cur = GetProxySelectionFlag();
        dlg_update_start(ctrl, dlg);
        dlg_listbox_clear(ctrl, dlg);
        for (i = 0; i < 3; i++)
            dlg_listbox_addwithid(ctrl, dlg, names[i], vals[i]);
        for (i = 0; i < 3; i++)
            if (vals[i] == cur)
                dlg_listbox_select(ctrl, dlg, i);
        dlg_update_done(ctrl, dlg);
    } else if (event == EVENT_SELCHANGE) {
        int idx = dlg_listbox_index(ctrl, dlg);
        if (idx >= 0 && idx < 3) {
            WriteParameter(KI_SECTION_CONFIGBOX, KI_CONFIGBOX_PROXYSELECTION, (char *)keys[idx]);
            SetProxySelectionFlag(vals[idx]);
        }
    }
}

/* How deep the category tree comes up expanded. Stored as "all" or a depth. */
static void kitty_cfgwin_expand_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                        void *data, int event)
{
    static const char *const names[] = {
        KT_CFG_TREE_EVERYTHING, KT_CFG_TREE_TOP_ONLY, KT_CFG_TREE_TWO_LEVELS, KT_CFG_TREE_THREE_LEVELS };
    static const char *const keys[] = { "all", "1", "2", "3" };
    static const int depths[] = { 99, 1, 2, 3 };
    int i;

    if (event == EVENT_REFRESH) {
        int cur = kitty_category_expand_depth;
        dlg_update_start(ctrl, dlg);
        dlg_listbox_clear(ctrl, dlg);
        for (i = 0; i < 4; i++)
            dlg_listbox_addwithid(ctrl, dlg, names[i], depths[i]);
        /* Anything deeper than the offered list is "everything" as far as
         * this box is concerned - it is what the user sees. */
        dlg_listbox_select(ctrl, dlg, 0);
        for (i = 1; i < 4; i++)
            if (depths[i] == cur)
                dlg_listbox_select(ctrl, dlg, i);
        dlg_update_done(ctrl, dlg);
    } else if (event == EVENT_SELCHANGE) {
        int idx = dlg_listbox_index(ctrl, dlg);
        if (idx >= 0 && idx < 4) {
            WriteParameter(KI_SECTION_CONFIGBOX, KI_CONFIGBOX_CATEGORYEXPAND, (char *)keys[idx]);
            kitty_category_expand_depth = depths[idx];
        }
    }
}

/* Respawning the picker when a connected window closes. */
static void kitty_cfgwin_noexit_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                        void *data, int event)
{

    if (event == EVENT_REFRESH) {
        dlg_checkbox_set(ctrl, dlg, GetConfigBoxNoExitFlag() != 0);
    } else if (event == EVENT_VALCHANGE) {
        int on = dlg_checkbox_get(ctrl, dlg) ? 1 : 0;
        WriteParameter(KI_SECTION_CONFIGBOX, KI_CONFIGBOX_NOEXIT, on ? "yes" : "no");
        SetConfigBoxNoExitFlag(on);
    }
}

static void kitty_cfgwin_fixedsize_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                           void *data, int event)
{

    if (event == EVENT_REFRESH) {
        dlg_checkbox_set(ctrl, dlg, GetConfigBoxFixedSizeFlag() != 0);
    } else if (event == EVENT_VALCHANGE) {
        int on = dlg_checkbox_get(ctrl, dlg) ? 1 : 0;
        WriteParameter(KI_SECTION_CONFIGBOX, KI_CONFIGBOX_FIXEDSIZEWINDOW, on ? "yes" : "no");
        SetConfigBoxFixedSizeFlag(on);
        kitty_cfgbox_apply_fixed_size();
    }
}

static void kitty_cfgwin_dblclick_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                          void *data, int event)
{
    static const char *const names[] = { KT_CFG_DBLCLICK_OPEN_CLOSE,
                                         KT_CFG_DBLCLICK_START_NEW };
    static const char *const keys[] = { "open", "start" };
    int i;

    if (event == EVENT_REFRESH) {
        int cur = GetDblClickFlag() ? 1 : 0;
        dlg_update_start(ctrl, dlg);
        dlg_listbox_clear(ctrl, dlg);
        for (i = 0; i < 2; i++)
            dlg_listbox_addwithid(ctrl, dlg, names[i], i);
        dlg_listbox_select(ctrl, dlg, cur);
        dlg_update_done(ctrl, dlg);
    } else if (event == EVENT_SELCHANGE) {
        int idx = dlg_listbox_index(ctrl, dlg);
        if (idx >= 0 && idx < 2) {
            WriteParameter(KI_SECTION_CONFIGBOX, KI_CONFIGBOX_DBLCLICK, (char *)keys[idx]);
            SetDblClickFlag(idx);
            kitty_session_sync_default_button(dlg);
        }
    }
}

static void kitty_cfgwin_num_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                     void *data, int event)
{
    const char *key = (const char *)ctrl->context.p;

    if (event == EVENT_REFRESH) {
        extern int GetConfigBoxHeight(void);        /* kitty.c: rows */
        extern int GetConfigBoxWindowHeight(void);  /* kitty.c: pixels, 0 = fit */
        extern int GetConfigBoxWindowWidth(void);   /* kitty.c: pixels, 0 = fit */
        char buf[32];
        int v = !strcmp(key, KI_CONFIGBOX_HEIGHT)      ? GetConfigBoxHeight()
              : !strcmp(key, KI_CONFIGBOX_WINDOWWIDTH) ? GetConfigBoxWindowWidth()
                                            : GetConfigBoxWindowHeight();
        buf[0] = '\0';
        if (v > 0)
            sprintf(buf, "%d", v);
        /*
         * dlg_editbox_set fires EVENT_VALCHANGE, and there is no re-entry
         * guard inside it. Unguarded, every refresh of this panel wrote the
         * number straight back - which would PIN the default into kitty.ini
         * for someone who had never set it, purely because they opened the
         * panel and looked at it.
         */
        cfgwin_refreshing = 1;
        dlg_editbox_set(ctrl, dlg, buf);
        cfgwin_refreshing = 0;
    } else if (event == EVENT_VALCHANGE && !cfgwin_refreshing) {
        /* Written as it is typed, like every other application setting here:
         * there is no Save on this panel. Half-typed numbers reach the file
         * and are immediately replaced by the next keystroke - harmless,
         * because neither key does anything until the next window is built. */
        char *s;
        /* "Lock window size": the two window fields refuse edits - the typed
         * text is put back to the stored value at once. This box has no way
         * to grey a control, so refusing is how read-only is shown. */
        if (strcmp(key, KI_CONFIGBOX_HEIGHT) != 0 && kitty_cfgbox_size_locked()) {
            kitty_cfgwin_num_handler(ctrl, dlg, data, EVENT_REFRESH);
            return;
        }
        s = dlg_editbox_get(ctrl, dlg);
        if (s[0]) {
            /*
             * Store what will actually be USED, not what was typed.
             *
             * A number the box then clamps is not the setting: leaving it in
             * the file means the field redisplays a size the window never
             * had, and the user is left looking for the reason nothing
             * happened. The row count has KITTY_CFG_SESSION_ROWS_MIN as its
             * floor (kitty_defs.h, shared with kitty_config_session_rows and
             * the label text); the window sizes have
             * the box's own minimum, which only dialog.c knows, so it reports
             * back what it applied.
             */
            char applied[32];
            const char *store = s;         /* NEVER reassign s - it is freed */
            if (!strcmp(key, KI_CONFIGBOX_HEIGHT)) {
                int v = atoi(s);
                if (v < KITTY_CFG_SESSION_ROWS_MIN)
                    v = KITTY_CFG_SESSION_ROWS_MIN;
                sprintf(applied, "%d", v);
                store = applied;
            }
            /* store-pairs: write param ConfigBox KI_CONFIGBOX_HEIGHT,KI_CONFIGBOX_WINDOWHEIGHT,KI_CONFIGBOX_WINDOWWIDTH - the number fields of this handler (ctrl->context.p) */
            WriteParameter(KI_SECTION_CONFIGBOX, (char *)key, (char *)store);
            /*
             * And into the RUNNING program, not only the file.
             *
             * EVENT_REFRESH above answers from these two, because they are
             * what the box is actually built from. Writing the file alone
             * left them disagreeing: the number was stored, the next window
             * came up the new size - and this panel snapped back to the old
             * value as soon as it was left and re-entered, which reads as the
             * field refusing to take the change.
             */
            if (!strcmp(key, KI_CONFIGBOX_HEIGHT))
                SetConfigBoxHeight(atoi(store));   /* the clamped one */
            else if (!strcmp(key, KI_CONFIGBOX_WINDOWWIDTH))
                SetConfigBoxWindowWidth(atoi(s));
            else
                SetConfigBoxWindowHeight(atoi(s));
            if (!strcmp(key, KI_CONFIGBOX_HEIGHT)) {
                /*
                 * Live, now that the button column is placed from the list's
                 * measured rectangle instead of being spaced by a computed
                 * number of blank rows: the row count no longer decides how
                 * many CONTROLS the set holds, so it is a property the panel
                 * can simply be laid out again with.
                 *
                 * Two steps, and both are needed - the control carries the
                 * height, and the panel carries the control.
                 */
                if (kitty_session_ssd && kitty_session_ssd->listbox)
                    kitty_session_ssd->listbox->listbox.height =
                        kitty_config_session_rows();
                kitty_cfgbox_relayout_panel("Session");
            } else {
                kitty_cfgbox_apply_size();
            }
        }
        sfree(s);
    }
}

static void scb_panel_config_window(struct controlbox *b, bool midsession)
{
    struct controlset *s;

    if (midsession)
        return;

    ctrl_settitle(b, "Application/Config Window",
                  KT_CONFIG_WINDOW_THIS_WINDOW);

    /* The colour theme is NOT here any more: it is one setting for the whole
     * suite, and sits on KiTTY++ Settings > Appearance. */
    s = ctrl_getset(b, "Application/Config Window", "look", KT_CONFIG_WINDOW_CATEGORY_TREE);
    /* The percentage is the LIST's share of the line: 30 leaves the label
     * its room and makes the list as narrow as its two short entries allow. */
    ctrl_droplist(s, KT_CONFIG_WINDOW_CATEGORY_TREE_OPENS_SHOWING, NO_SHORTCUT, 30,
                  HELPCTX(kitty_theme), kitty_cfgwin_expand_handler, P(NULL));
    /* The two rarely used protocols' leaves. Both panels are always built;
     * the Session tree leaves one out while its checkbox is off and the session
     * in the box uses another protocol (windows/dialog.c), so the next visit
     * to the Session tab already follows the tick. */
    ctrl_checkbox(s, KT_CONFIG_WINDOW_DISPLAY_SUPDUP, NO_SHORTCUT,
                  HELPCTX(kitty_theme), kitty_cfgwin_flag_handler,
                  P(KI_CONFIGBOX_SUPDUP));
    ctrl_checkbox(s, KT_CONFIG_WINDOW_DISPLAY_RLOGIN, NO_SHORTCUT,
                  HELPCTX(kitty_theme), kitty_cfgwin_flag_handler,
                  P(KI_CONFIGBOX_RLOGIN));
    /* [ConfigBox] animate: windows/dialog.c reads it at each scroll.
     * Hidden until every scrolling part of the program scrolls smoothly,
     * the Category tree first. Until then kitty.ini only. */
#if KITTY_CFG_ANIMATE_CONTROL
    ctrl_checkbox(s, KT_CONFIG_WINDOW_ANIMATED_SCROLLING, NO_SHORTCUT,
                  HELPCTX(kitty_theme), kitty_cfgwin_flag_handler,
                  P(KI_CONFIGBOX_ANIMATE));
#endif

    s = ctrl_getset(b, "Application/Config Window", "size", KT_CONFIG_WINDOW_SIZE);
    /* PIXELS. dialog.c multiplies these by the DPI scale and gives the window
     * that size; they are not dialog units, whatever the old label stated.
     * Both labels carry the same short text: the width's was long enough to
     * run under its own edit box at this font. */
    ctrl_editbox(s, KT_CONFIG_WINDOW_WINDOW_HEIGHT_IN_PIXELS_BLANK,
                 NO_SHORTCUT, 30, HELPCTX(kitty_theme),
                 kitty_cfgwin_num_handler, P(KI_CONFIGBOX_WINDOWHEIGHT), ED_STR);
    ctrl_editbox(s, KT_CONFIG_WINDOW_WINDOW_WIDTH_IN_PIXELS_BLANK,
                 NO_SHORTCUT, 30, HELPCTX(kitty_theme),
                 kitty_cfgwin_num_handler, P(KI_CONFIGBOX_WINDOWWIDTH), ED_STR);
    ctrl_checkbox(s, KT_CONFIG_WINDOW_LOCK_WINDOW_SIZE, NO_SHORTCUT,
                  HELPCTX(kitty_theme), kitty_cfgwin_fixedsize_handler,
                  P(NULL));

    s = ctrl_getset(b, "Application/Config Window", "closing",
                    KT_CONFIG_WINDOW_CLOSING_A_TERMINAL_WINDOW);
    ctrl_checkbox(s, KT_CONFIG_WINDOW_COME_BACK_TO_THIS_WINDOW,
                  NO_SHORTCUT, HELPCTX(kitty_theme),
                  kitty_cfgwin_noexit_handler, P(NULL));
}

/*
 * Application > Security, and its Certification authorities leaf.
 *
 * Both hold things that are true of the INSTALLATION rather than of one
 * connection: whether an unverified agent is worth warning about, and which
 * host CAs this machine trusts. The CA records were always store-wide - see
 * enum_host_ca_start() - but the only way to reach them was a pop-up launched
 * from a session's SSH panel, which read as though they belonged to that
 * session.
 *
 * The CA leaf builds the SAME controls as that pop-up, from
 * setup_ca_config_box_at() in ssh/ca-config.c, without its Done button: the
 * configuration box has buttons of its own.
 */
/*
 * Application > Security > Hardening: [KiTTY] restrictacl (the restricted
 * process ACL, kitty_params.c SetRestrictAclFlag). The checkbox is the
 * kitty.ini key - read from kitty.ini only, never the user's registry, where
 * a stale value could cancel it. "Lock for all users..." starts kitty.exe
 * elevated (-machinelock) to write it into the machine key, "Unlock..."
 * removes it there. A policy key or the machine key holding it greys the
 * checkbox. Under a policy there is no button.
 */
static dlgcontrol *khard_cb, *khard_line, *khard_btn;
static int khard_refreshing = 0;
static char *khard_result = NULL;       /* the last Lock/Unlock's failure, or NULL */

static void khard_refresh(dlgparam *dlg)
{
    int src = 0;
    char buf[16] = "";
    const char *ini = GetKittyIniFile();
    char *h = kitty_settings_hardening_dup(KI_RESTRICTACL, &src);
    int refusal = kitty_inifile_write_refusal();
    bool noini = refusal == KITTY_INI_REFUSED_NOPATH ||
                 refusal == KITTY_INI_REFUSED_NOCONF;
    bool on;
    HWND bh;
    if (h)
        on = !stricmp(h, "yes");
    else {
        /* store-pairs: read file KiTTY restrictacl - kitty.ini only (kitty_params.c rdini row) */
        if (!noini && readINI(ini, INIT_SECTION, KI_RESTRICTACL, buf, sizeof(buf)))
            on = !stricmp(buf, "yes");
        else {
            /* the user's own value absent: an administrator's recommended
             * one, shown live - not a lock */
            char *r = kitty_settings_recommended_text_dup(NULL, KI_RESTRICTACL);
            on = r && !stricmp(r, "yes");
            free(r);
        }
    }
    free(h);
    khard_refreshing = 1;
    dlg_checkbox_set(khard_cb, dlg, on);
    khard_refreshing = 0;
    kitty_dlg_enable(khard_cb, dlg, !src && !noini && !GetReadOnlyFlag());
    dlg_text_set(khard_line, dlg,
                 khard_result ? khard_result :
                 src == KS_SOURCE_MACHINE_KEY ? KT_SEC_HARD_LOCKED :
                 src ? KT_SEC_HARD_ADMIN :
                 refusal == KITTY_INI_REFUSED_NOCONF ? KT_KSET_STORAGE_NOCONF :
                 noini ? KT_SEC_HARD_NOINI : KT_SEC_HARD_NEXTSTART);
    dlg_label_change(khard_btn, dlg, src == KS_SOURCE_MACHINE_KEY ?
                     KT_SEC_HARD_UNLOCK : KT_SEC_HARD_LOCK);
    /* a policy decides: nothing for the machine key to add */
    kitty_dlg_enable(khard_btn, dlg, src == 0 || src == KS_SOURCE_MACHINE_KEY);
    /* the UAC shield, as Windows marks a button that needs it */
    if ((bh = kitty_dlg_ctrl_hwnd(dlg, khard_btn)) != NULL)
        SendMessage(bh, 0x160C /* BCM_SETSHIELD */, 0, TRUE);
}

static void khard_cb_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data,
                             int event)
{
    (void)data;
    if (event == EVENT_REFRESH) {
        sfree(khard_result);
        khard_result = NULL;
        khard_refresh(dlg);
    } else if (event == EVENT_VALCHANGE && !khard_refreshing) {
        int src = 0;
        char *h = kitty_settings_hardening_dup(KI_RESTRICTACL, &src);
        free(h);
        if (!src) {
            /* store-pairs: write file KiTTY restrictacl - the checkbox writes kitty.ini only */
            writeINI(GetKittyIniFile(), INIT_SECTION, KI_RESTRICTACL,
                     dlg_checkbox_get(ctrl, dlg) ? "yes" : "no");
        }
        khard_refresh(dlg);
    }
}

static void khard_line_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data,
                               int event)
{
    (void)ctrl; (void)dlg; (void)data; (void)event;
}

static void khard_btn_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data,
                              int event)
{
    SHELLEXECUTEINFOA sei;
    char *exe, *params;
    int src = 0;
    char *h;
    (void)data;
    if (event != EVENT_ACTION)
        return;
    h = kitty_settings_hardening_dup(KI_RESTRICTACL, &src);
    free(h);
    if (src != 0 && src != KS_SOURCE_MACHINE_KEY)
        return;                            /* a policy decides */
    if ((exe = kitty_module_path_dup(NULL)) == NULL)
        return;
    params = dupprintf("-machinelock %s=%s", KI_RESTRICTACL,
                       src == KS_SOURCE_MACHINE_KEY ? "" : "yes");
    memset(&sei, 0, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.hwnd = dlg->hwnd;
    sei.lpVerb = "runas";
    sei.lpFile = exe;
    sei.lpParameters = params;
    sei.nShow = SW_HIDE;
    sfree(khard_result);
    khard_result = NULL;
    HANDLE hold;
    BOOL ok = kitty_selfstart_check(exe, NULL, &hold) && ShellExecuteExA(&sei);
    kitty_selfstart_release(hold);
    if (ok) {
        DWORD code = 1;
        if (sei.hProcess) {
            WaitForSingleObject(sei.hProcess, 30000);
            if (!GetExitCodeProcess(sei.hProcess, &code))
                code = 1;
            CloseHandle(sei.hProcess);
        }
        if (code != 0)
            khard_result = dupprintf(KT_SEC_HARD_FAILED_FMT,
                                     kitty_win_reason(ERROR_ACCESS_DENIED));
    } else if (GetLastError() == ERROR_CANCELLED) {
        khard_result = dupstr(KT_SEC_HARD_CANCELLED);
    } else {
        khard_result = dupprintf(KT_SEC_HARD_FAILED_FMT,
                                 kitty_win_reason(GetLastError()));
    }
    sfree(params);
    sfree(exe);
    (void)ctrl;
    khard_refresh(dlg);
}

/* Application > Security > Master Password: the master password hash of a
 * folder store ([KiTTY] masterpasswordmemory KiB, masterpasswordtime ms,
 * kitty_secretstore.c). The drop-down list shows kitty.ini's value, else
 * the store's own, else the default. A change writes both keys. The store
 * moves at the next unlock. Greyed outside a folder store with
 * PortablePasswordProtection=master and with readonly=yes. */
static const struct { unsigned mem, ms; } mpwcost_presets[] = {
    { 65536, 500 }, { 262144, 1000 }, { 1048576, 1000 }, { 1572864, 2000 },
#if defined(_WIN64)
    { 2097152, 2000 },
#endif
};
#define MPWCOST_NPRESET ((int)lenof(mpwcost_presets))
struct mpwcost_panel {
    dlgcontrol *now, *list, *mem, *ms, *warn;
    int custom;                     /* Custom picked: the fields are live */
};

static void mpwcost_fmt_mem(char *buf, size_t n, unsigned kib)
{
    if (kib >= 1048576 && kib % 1048576 == 0)
        snprintf(buf, n, "%u GiB", kib / 1048576);
    else if (kib >= 1048576 && (kib % 1048576) * 10ULL % 1048576 == 0)
        snprintf(buf, n, "%u.%u GiB", kib / 1048576, (kib % 1048576) * 10 / 1048576);
    else
        snprintf(buf, n, "%u MiB", kib / 1024);
}
static void mpwcost_fmt_ms(char *buf, size_t n, unsigned ms)
{
    if (ms % 1000 == 0)
        snprintf(buf, n, "%u s", ms / 1000);
    else if (ms % 100 == 0)
        snprintf(buf, n, "%u.%u s", ms / 1000, ms % 1000 / 100);
    else
        snprintf(buf, n, "%u ms", ms);
}
static char *mpwcost_preset_name(int i)
{
    char m[32], t[32];
    mpwcost_fmt_mem(m, sizeof(m), mpwcost_presets[i].mem);
    mpwcost_fmt_ms(t, sizeof(t), mpwcost_presets[i].ms);
    if (mpwcost_presets[i].mem == KMPW_SET_MEM_DEFAULT &&
        mpwcost_presets[i].ms == KMPW_SET_MS_DEFAULT) {
        char *b = dupprintf("%s, %s", m, t);
        char *r = dupprintf(KT_MPWCOST_DEFAULT_FMT, b);
        sfree(b);
        return r;
    }
    return dupprintf("%s, %s", m, t);
}

/* The value shown: kitty.ini's, else the store's, else the default. */
static void mpwcost_current(unsigned *mem, unsigned *ms)
{
    char *a = kitty_inifile_read_dup(INIT_SECTION, KI_MASTERPASSWORDMEMORY);
    char *b = kitty_inifile_read_dup(INIT_SECTION, KI_MASTERPASSWORDTIME);
    unsigned sm, st;
    if (a || b) {
        *mem = a ? (unsigned)strtoul(a, NULL, 10) : KMPW_SET_MEM_DEFAULT;
        *ms = b ? (unsigned)strtoul(b, NULL, 10) : KMPW_SET_MS_DEFAULT;
    } else if (kitty_mpw_store_value(&sm, &st) == 1 && st) {
        *mem = sm;
        *ms = st;
    } else {
        *mem = KMPW_SET_MEM_DEFAULT;
        *ms = KMPW_SET_MS_DEFAULT;
    }
    free(a);
    free(b);
}

static void mpwcost_write(unsigned mem, unsigned ms)
{
    char a[24], b[24];
    snprintf(a, sizeof(a), "%u", mem);
    snprintf(b, sizeof(b), "%u", ms);
    kitty_inifile_write(INIT_SECTION, KI_MASTERPASSWORDMEMORY, a);
    kitty_inifile_write(INIT_SECTION, KI_MASTERPASSWORDTIME, b);
}

static void mpwcost_show(struct mpwcost_panel *p, dlgparam *dlg)
{
    unsigned mem, ms, sm, st;
    int live = kitty_mpw_cost_applies() && !GetReadOnlyFlag();
    int r = kitty_mpw_store_value(&sm, &st);
    char m[32], t[32], *line;
    mpwcost_current(&mem, &ms);
    if (r == 1 && st) {
        mpwcost_fmt_mem(m, sizeof(m), sm);
        mpwcost_fmt_ms(t, sizeof(t), st);
        line = dupprintf(KT_MPWCOST_NOW_FMT, m, t);
    } else if (r == 1) {
        mpwcost_fmt_mem(m, sizeof(m), sm);
        line = dupprintf(KT_MPWCOST_NOW_OLD_FMT, m);
    } else
        line = dupstr(r < 0 ? KT_MPWCOST_NOW_BAD : KT_MPWCOST_NOW_NONE);
    dlg_label_change(p->now, dlg, line);
    sfree(line);
    dlg_label_change(p->warn, dlg, mem > 1572864 ? KT_MPWCOST_WARN : " ");
    kitty_dlg_enable(p->list, dlg, live);
    kitty_dlg_enable(p->mem, dlg, live && p->custom);
    kitty_dlg_enable(p->ms, dlg, live && p->custom);
}

static void mpwcost_list_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                 void *data, int event)
{
    struct mpwcost_panel *p = (struct mpwcost_panel *)ctrl->context.p;
    unsigned mem, ms;
    int i, sel = -1;
    (void)data;
    if (event == EVENT_REFRESH) {
        mpwcost_current(&mem, &ms);
        dlg_update_start(ctrl, dlg);
        dlg_listbox_clear(ctrl, dlg);
        for (i = 0; i < MPWCOST_NPRESET; i++) {
            char *n = mpwcost_preset_name(i);
            dlg_listbox_addwithid(ctrl, dlg, n, i);
            sfree(n);
            if (mpwcost_presets[i].mem == mem && mpwcost_presets[i].ms == ms)
                sel = i;
        }
        dlg_listbox_addwithid(ctrl, dlg, KT_MPWCOST_CUSTOM, MPWCOST_NPRESET);
        p->custom = (sel < 0);
        dlg_listbox_select(ctrl, dlg, sel < 0 ? MPWCOST_NPRESET : sel);
        dlg_update_done(ctrl, dlg);
        mpwcost_show(p, dlg);
    } else if (event == EVENT_SELCHANGE) {
        i = dlg_listbox_index(ctrl, dlg);
        if (i >= 0 && i < MPWCOST_NPRESET) {
            p->custom = 0;
            mpwcost_write(mpwcost_presets[i].mem, mpwcost_presets[i].ms);
        } else if (i == MPWCOST_NPRESET) {
            /* Custom: the fields start at the value in force */
            p->custom = 1;
            mpwcost_current(&mem, &ms);
            mpwcost_write(mem, ms);
        }
        p->mem->handler(p->mem, dlg, data, EVENT_REFRESH);
        p->ms->handler(p->ms, dlg, data, EVENT_REFRESH);
        mpwcost_show(p, dlg);
    }
}

/* Memory in MiB, time in ms: written while inside the Custom range. */
static void mpwcost_field_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                  void *data, int event)
{
    struct mpwcost_panel *p = (struct mpwcost_panel *)ctrl->context.p;
    int is_mem = (ctrl == p->mem);
    unsigned mem, ms;
    char buf[24];
    (void)data;
    mpwcost_current(&mem, &ms);
    if (event == EVENT_REFRESH) {
        snprintf(buf, sizeof(buf), "%u", is_mem ? mem / 1024 : ms);
        dlg_editbox_set(ctrl, dlg, buf);
    } else if (event == EVENT_VALCHANGE && p->custom) {
        char *s = dlg_editbox_get(ctrl, dlg);
        unsigned v = (unsigned)strtoul(s, NULL, 10);
        sfree(s);
        if (is_mem && v >= KMPW_SET_MEM_MIN / 1024 &&
            v <= KMPW_SET_MEM_MAX / 1024)
            mpwcost_write(v * 1024, ms);
        else if (!is_mem && v >= KMPW_SET_MS_MIN && v <= KMPW_SET_MS_MAX)
            mpwcost_write(mem, v);
        mpwcost_show(p, dlg);
    }
}

static void scb_panel_mpw_cost(struct controlbox *b)
{
    struct mpwcost_panel *p = (struct mpwcost_panel *)
        ctrl_alloc(b, sizeof(struct mpwcost_panel));
    const char *path = "Application/Security/Master Password";
    char *range;
    struct controlset *s;
    memset(p, 0, sizeof(*p));
    ctrl_settitle(b, path, KT_MPWCOST_TITLE);
    s = ctrl_getset(b, path, "hash", KT_MPWCOST_GROUP);
    ctrl_text(s, KT_MPWCOST_SCOPE, HELPCTX(kitty_master_password));
    p->now = ctrl_text(s, " ", HELPCTX(kitty_master_password));
    p->list = ctrl_droplist(s, KT_MPWCOST_LIST, NO_SHORTCUT, 45,
                            HELPCTX(kitty_master_password), mpwcost_list_handler, P(p));
    p->mem = ctrl_editbox(s, KT_MPWCOST_MEM, NO_SHORTCUT, 30,
                          HELPCTX(kitty_master_password), mpwcost_field_handler,
                          P(p), ED_STR);
    p->ms = ctrl_editbox(s, KT_MPWCOST_MS, NO_SHORTCUT, 30,
                         HELPCTX(kitty_master_password), mpwcost_field_handler,
                         P(p), ED_STR);
    range = dupprintf(KT_MPWCOST_RANGE_FMT, KMPW_SET_MEM_MIN / 1024,
                      KMPW_SET_MEM_MAX / 1024);
    ctrl_text(s, range, HELPCTX(kitty_master_password));
    sfree(range);
    p->warn = ctrl_text(s, " ", HELPCTX(kitty_master_password));
    ctrl_text(s, KT_MPWCOST_CHANGE, HELPCTX(kitty_master_password));
    ctrl_text(s, KT_MPWCOST_EXPORT, HELPCTX(kitty_master_password));
}

static void scb_panel_security(struct controlbox *b, bool midsession)
{
    struct controlset *s;

    if (midsession)
        return;

    ctrl_settitle(b, KCFG_PATH_SECURITY, KT_SECURITY_SECURITY);
    s = ctrl_getset(b, KCFG_PATH_SECURITY, "hardening", KT_SEC_HARDENING);
    khard_cb = ctrl_checkbox(s, KT_SEC_HARD_RESTRICTACL, NO_SHORTCUT,
                             HELPCTX(kitty_storage), khard_cb_handler, P(NULL));
    khard_line = ctrl_text(s, KT_SEC_HARD_NEXTSTART, HELPCTX(kitty_storage));
    khard_line->handler = khard_line_handler;
    ctrl_columns(s, 2, 55, 45);
    khard_btn = ctrl_pushbutton(s, KT_SEC_HARD_LOCK, NO_SHORTCUT,
                                HELPCTX(kitty_storage), khard_btn_handler, P(NULL));
    khard_btn->column = 1;
    ctrl_columns(s, 1, 100);
    s = ctrl_getset(b, KCFG_PATH_SECURITY, "agent", KT_SECURITY_SSH_AGENT);
    ctrl_checkbox(s, KT_SECURITY_WARN_WHEN_AN_UNVERIFIED_AGENT,
                  NO_SHORTCUT, HELPCTX(kitty_verifyagent),
                  kitty_verifyagent_handler, P(NULL));
    /* a kset number (KSET_NUMBER is defined further down) */
    /* 18: a number up to 60 needs little room, the label needs the rest */
    ctrl_editbox(s, KT_SECURITY_AGENT_PIPE_WAIT, NO_SHORTCUT, 18,
                 HELPCTX(kitty_verifyagent), kitty_kset_handler,
                 KSET(KI_AGENTPIPEWAIT), ED_STR);
    ctrl_checkbox(s, KT_SECURITY_AGENT_WMCOPYDATA, NO_SHORTCUT,
                  HELPCTX(kitty_verifyagent), kitty_kset_handler,
                  KSET(KI_AGENTWMCOPYDATA));
    s = ctrl_getset(b, KCFG_PATH_SECURITY, "termwin", KT_SECURITY_TERMWIN_GROUP);
    ctrl_checkbox(s, KT_SECURITY_COPYALLREMOTE, NO_SHORTCUT,
                  HELPCTX(behaviour_copyall), kitty_kset_handler,
                  KSET(KI_COPYALLREMOTE));

    /* What this Windows is too old to provide. On the Security panel because
     * most of what goes missing on an old system protects something - Windows
     * Hello, encrypted memory for secrets - and because someone who has read
     * the line once needs somewhere to turn it off. */
    s = ctrl_getset(b, KCFG_PATH_SECURITY, "thiswindows",
                    KT_SECURITY_WINDOWS_SUPPORTED_FEATURES);
    ctrl_checkbox(s, KT_SECURITY_NOTIFY_UNSUPPORTED_LIBS,
                  NO_SHORTCUT, HELPCTX(kitty_missing_features),
                  kitty_warnfeatures_handler, P(NULL));
    ctrl_text(s, KT_SECURITY_MISSING_CAN_LIMIT, HELPCTX(kitty_missing_features));
    ctrl_text(s, KT_SECURITY_LIMIT_HELLO,  HELPCTX(kitty_missing_features));
    ctrl_text(s, KT_SECURITY_LIMIT_DARK,   HELPCTX(kitty_missing_features));
    ctrl_text(s, KT_SECURITY_LIMIT_DPI,    HELPCTX(kitty_missing_features));
    ctrl_text(s, KT_SECURITY_LIMIT_MEMENC, HELPCTX(kitty_missing_features));
    ctrl_text(s, KT_SECURITY_LIMIT_SSO,    HELPCTX(kitty_missing_features));
    ctrl_text(s, KT_SECURITY_LIMIT_IPV6,   HELPCTX(kitty_missing_features));
    ctrl_text(s, KT_SECURITY_EVENTLOG_ALWAYS, HELPCTX(kitty_missing_features));

    /* The suite's records in the Windows Event Log (kitty_winevent.h): one
     * switch per program, each read when that program starts, and the
     * button that opens the Event Viewer on them. kageant's agent log has
     * its own switch in kageant (agentlogsink). */
    s = ctrl_getset(b, KCFG_PATH_SECURITY, "winevent",
                    KT_SECURITY_WINDOWS_EVENT_LOG);
    ctrl_checkbox(s, KT_SECURITY_EVLOG_SESSIONS, NO_SHORTCUT,
                  HELPCTX(kitty_windows_eventlog), kitty_kset_handler,
                  P((void *)kset_find(KI_SESSIONEVENTLOG)));
    ctrl_checkbox(s, KT_SECURITY_EVLOG_CLI, NO_SHORTCUT,
                  HELPCTX(kitty_windows_eventlog), kitty_kset_handler,
                  P((void *)kset_find(KI_CLIEVENTLOG)));
    ctrl_checkbox(s, KT_SECURITY_EVLOG_KITTYGEN, NO_SHORTCUT,
                  HELPCTX(kitty_windows_eventlog), kitty_kset_handler,
                  P((void *)kset_find(KI_KITTYGENEVENTLOG)));
    ctrl_pushbutton(s, KT_SECURITY_EVENT_VIEWER, NO_SHORTCUT,
                    HELPCTX(kitty_event_viewer), kitty_eventviewer_handler, P(NULL));

    /* The tracing switch ([KiTTY] debug) was on Automation, but what it
     * traces - session lookups, the automatic command, key remaps, helper
     * command lines - is not the automation's alone, so its group is here,
     * at the bottom of the panel. Same KiTTY++ Settings machinery
     * (kitty_kset_handler over the kset_keys table), only the panel moved. */
    s = ctrl_getset(b, KCFG_PATH_SECURITY, "diag", KT_SECURITY_DIAGNOSTICS);
    ctrl_checkbox(s, KT_KSET_TW_DEBUG, NO_SHORTCUT, HELPCTX(kitty_verifyagent),
                  kitty_kset_handler, P((void *)kset_find(KI_DEBUG)));

    /* Security > Algorithms. Group one: [KiTTY] weakcrypto, a drop-down
     * (KSET_DROPLIST is defined further down), greyed when a policy sets
     * it. The box takes 30% of the row: at 55% the label was cut
     * (screenshot at 200%, 12-04). Group two: the algorithm baseline
     * ([KiTTY] cryptobaseline and the four lists, kitty_algbaseline.h),
     * each list greyed with its Up and Down when a policy holds it. */
    ctrl_settitle(b, KCFG_PATH_ALGBASELINE,
                  KT_ALGBASELINE_TITLE);
    s = ctrl_getset(b, KCFG_PATH_ALGBASELINE, "weak",
                    KT_ALGORITHMS_WEAK_GROUP);
    ctrl_droplist(s, KT_SECURITY_WEAKCRYPTO, NO_SHORTCUT, 30,
                  HELPCTX(kitty_verifyagent), kitty_kset_handler,
                  KSET(KI_WEAKCRYPTO));
    s = ctrl_getset(b, KCFG_PATH_ALGBASELINE, "main",
                    KT_ALGBASELINE_GROUP);
    ctrl_checkbox(s, KT_ALGBASELINE_APPLY, NO_SHORTCUT,
                  HELPCTX(kitty_verifyagent), kitty_kset_handler,
                  KSET(KI_CRYPTOBASELINE));
    {
        static const struct { const char *label, *key; int list; } kab[4] = {
            { KT_ALGBASELINE_CIPHER,  KI_BASELINECIPHER,  CONF_ssh_cipherlist },
            { KT_ALGBASELINE_MAC,     KI_BASELINEMAC,     CONF_ssh_maclist },
            { KT_ALGBASELINE_KEX,     KI_BASELINEKEX,     CONF_ssh_kexlist },
            { KT_ALGBASELINE_HOSTKEY, KI_BASELINEHOSTKEY, CONF_ssh_hklist },
        };
        struct kitty_algbaseline_panel *kp = (struct kitty_algbaseline_panel *)
            ctrl_alloc(b, sizeof(struct kitty_algbaseline_panel));
        for (int l = 0; l < 4; l++) {
            dlgcontrol *lc = ctrl_draglist(s, kab[l].label, NO_SHORTCUT,
                                           HELPCTX(kitty_verifyagent),
                                           kitty_algbaseline_list_handler,
                                           KSET(kab[l].key));
            lc->context2 = I(kab[l].list);
            lc->listbox.height = 6;     /* the floor: Cipher, Kex and Host key grow */
            kp->list[l] = lc;
        }
        kitty_algbaseline_active = kp;
        ctrl_pushbutton(s, KT_ALGBASELINE_RESET, NO_SHORTCUT,
                        HELPCTX(kitty_verifyagent),
                        kitty_algbaseline_reset_handler, P(kp));
    }

    if (has_ca_config_box) {
        ctrl_settitle(b, "Application/Security/Certificate Authorities",
                      KT_CERTIFICATE_AUTHORITIES_TRUSTED_HOST_CERTIFICATE_AUTHORITIES);
        /*
         * State what the panel is FOR before showing its controls.
         *
         * Upstream's version is a pop-up reached from a session's Host keys
         * panel, where the surrounding context supplies the meaning. Standing
         * on its own it offers a name, a key and a host expression with no
         * hint of where any of them come from.
         */
        s = ctrl_getset(b, "Application/Security/Certificate Authorities",
                        "intro", NULL);
        ctrl_text(s, KT_CERTIFICATE_AUTHORITIES_A_CERTIFICATE_AUTHORITY_SIGNS_HOST, HELPCTX(kitty_host_cas));
        setup_ca_config_box_at(
            b, "Application/Security/Certificate Authorities", false);
        /* No trailing note about the Valid-hosts expression: dangling under
         * the whole editor it explained nothing in particular, and the help
         * carries the expression syntax in full. */
    }

    /* Security > Interactive Login: what happens to a login you TYPE. After a
     * login the name and password go into the running session's settings
     * (SetUsernameInConfig / SetPasswordInConfig in kitty.c), which a
     * duplicate inherits and a mid-session Save writes out. The switch
     * stops that; a password stored on the Login panel on purpose is not
     * touched by it. */
    ctrl_settitle(b, "Application/Security/Interactive Login", KT_PASSWORDS_TITLE);
    s = ctrl_getset(b, "Application/Security/Interactive Login", "typed", KT_PASSWORDS_TYPED);
    /* The settings tree's handler and table (declared above scb_panel_zmodem,
     * defined with the KiTTY++ Settings leaves further down). */
    ctrl_checkbox(s, KT_KSET_CN_NOSAVE, NO_SHORTCUT, HELPCTX(kitty_passwords),
                  kitty_kset_handler, P((void *)kset_find(KI_USERPASSSSHNOSAVE)));
    ctrl_text(s, KT_PASSWORDS_TYPED_DEFAULT, HELPCTX(kitty_passwords));
    ctrl_text(s, KT_PASSWORDS_TYPED_CONSEQUENCE, HELPCTX(kitty_passwords));

    /* Security > Master Password: the folder store's master password hash */
    scb_panel_mpw_cost(b);

    /* Security > Client Identity: what KiTTY reports to an SSH server as its
     * identity. The whole banner follows the field as it is typed - the field
     * edits one token, and only the full string shows its effect. */
    ctrl_settitle(b, "Application/Security/Client Identity", KT_CLIENT_IDENTITY_TITLE);
    s = ctrl_getset(b, "Application/Security/Client Identity", "banner", KT_CLIENT_IDENTITY_BANNER);
    ctrl_editbox(s, KT_KSET_CN_SSHVERSION, NO_SHORTCUT, 100, HELPCTX(kitty_client_identity),
                 kitty_kset_handler, P((void *)kset_find(KI_SSHVERSION)), ED_STR);
    kset_sshver_preview = ctrl_text(s, " ", HELPCTX(kitty_client_identity));
    ctrl_text(s, KT_KSET_CN_SSHVERSION_NOTE, HELPCTX(kitty_client_identity));

    /* Security > Clipboard: the large-paste guard. One global key
     * ([KiTTY] pastesize) - there is no per-session form of it. */
    ctrl_settitle(b, "Application/Security/Clipboard", KT_CLIPBOARD_TITLE);
    s = ctrl_getset(b, "Application/Security/Clipboard", "paste", KT_CLIPBOARD_PASTE);
    {
        /* label + field, then the unit after the field on the same row */
        dlgcontrol *pc;
        ctrl_columns(s, 2, 72, 28);
        pc = ctrl_editbox(s, KT_KSET_TW_PASTESIZE, NO_SHORTCUT, 30, HELPCTX(kitty_clipboard),
                          kitty_kset_handler, P((void *)kset_find(KI_PASTESIZE)), ED_STR);
        pc->column = 0;
        pc = ctrl_text(s, KT_KSET_TW_PASTESIZE_UNIT, HELPCTX(kitty_clipboard));
        pc->column = 1;
        ctrl_columns(s, 1, 100);
    }
    ctrl_text(s, KT_CLIPBOARD_PASTE_SCOPE, HELPCTX(kitty_clipboard));

    /* Security > Application Notification: one note for the whole
     * installation, shown by the first window of every KiTTY++ process
     * (kitty/kitty_notes.c). Stored as one escaped line in [KiTTY] notes,
     * hence KSET_MULTITEXT rather than KSET_TEXT. */
    ctrl_settitle(b, "Application/Security/Application Notification",
                  KT_APPNOTIFICATION_TITLE);
    s = ctrl_getset(b, "Application/Security/Application Notification",
                    "note", NULL);
    ctrl_editbox_multiline(s, KT_APPNOTIFICATION_FIELD, NO_SHORTCUT, 6, false,
                           HELPCTX(kitty_application_notification),
                           kitty_kset_handler,
                           P((void *)kset_find(KI_NOTES)), ED_STR);
    ctrl_text(s, KT_APPNOTIFICATION_NOTE,
              HELPCTX(kitty_application_notification));
    /* Off by default: the note is meant to be shown at every start, and
     * silencing it is the deliberate choice. */
    ctrl_checkbox(s, KT_APPNOTIFICATION_ONCE, NO_SHORTCUT,
                  HELPCTX(kitty_application_notification),
                  kitty_kset_handler, P((void *)kset_find(KI_NOTESONCE)));

    /* Security > Host keys: the trust store, listed (kitty_hostkeys.c). */
    scb_panel_hostkeys(b);
    scb_panel_hostkey_settings(b);   /* its leaf: the switches */
    /* Security > Applications: the program files beside this one and
     * whether they check out (kitty_config_apps.c). */
    scb_panel_applications(b);
    /* Security > Trusted Agents: the administrator's list of foreign SSH
     * agents (kitty_config_trusted.c). */
    scb_panel_trusted_agents(b);
}

/* A control per kind, so the leaf builders read as a list of settings. */
#define KSET_CHECKBOX(s, label, key, hc) \
    ctrl_checkbox(s, label, NO_SHORTCUT, HELPCTX(hc), kitty_kset_handler, KSET(key))
#define KSET_NUMBER(s, label, key, hc) \
    ctrl_editbox(s, label, NO_SHORTCUT, 25, HELPCTX(hc), kitty_kset_handler, KSET(key), ED_STR)
#define KSET_TEXTBOX(s, label, key, hc) \
    ctrl_editbox(s, label, NO_SHORTCUT, 100, HELPCTX(hc), kitty_kset_handler, KSET(key), ED_STR)
#define KSET_DROPLIST(s, label, key, hc) \
    ctrl_droplist(s, label, NO_SHORTCUT, 55, HELPCTX(hc), kitty_kset_handler, KSET(key))
#define KSET_FILESEL(s, label, title, key, hc) \
    ctrl_filesel(s, label, NO_SHORTCUT, FILTER_ALL_FILES, false, title, HELPCTX(hc), kitty_kset_handler, KSET(key))

/*
 * A switch with a field that means nothing while it is off: the field is
 * greyed, never cleared - it keeps its value and is live again with it.
 *
 * The switch is an ordinary kset checkbox whose context2 holds the dependent
 * control. kitty_kset_handler runs first, so on VALCHANGE the new state is
 * already in the running value; the switch is then read with kset_get_int -
 * the same source the checkbox is refreshed from, so the grey always agrees
 * with the tick shown. None of these switches is shown reversed
 * (kset_shown_reversed), so the value and the tick are the same thing.
 */
static void kset_master_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                void *data, int event)
{
    const struct kset_key *k = (const struct kset_key *)ctrl->context.p;
    kitty_kset_handler(ctrl, dlg, data, event);
    if (k && ctrl->context2.p &&
        (event == EVENT_REFRESH || event == EVENT_VALCHANGE))
        kitty_dlg_enable((dlgcontrol *)ctrl->context2.p, dlg,
                         kset_get_int(k) != 0 &&
                         !kitty_kset_policy_held(
                             ((dlgcontrol *)ctrl->context2.p)->context.p));
}

/* KSET_CHECKBOX for such a switch; the caller sets context2 to the field once
 * the field is built. Both must be on the same panel, as kitty_dlg_enable
 * only reaches a control that is laid out. */
#define KSET_MASTER_CHECKBOX(s, label, key, hc) \
    ctrl_checkbox(s, label, NO_SHORTCUT, HELPCTX(hc), kset_master_handler, KSET(key))

/* Where the whole subtree lives. */

/* KiTTY++ Settings > Appearance > Shared window position: the entry that
 * windows without a session of their own (an unnamed session, a "Default
 * Settings" window) write and that a session without an entry of its own
 * reads once (kitty_winpos.c). Two read-only lines - this monitor layout's
 * entry, and how many layouts hold one - rebuilt after Reset, which removes
 * the shared entries for every layout and nothing else. */
static dlgcontrol *ksharedpos_lines[2];

/* ==== System: the shared window position and the system paths =========== */

static void ksharedpos_text(char lines[2][256])
{
    struct kitty_termpos pos;
    int have = kitty_winpos_shared_get(kitty_winpos_layout_hash(), &pos);
    if (have && pos.cols > 0 && pos.rows > 0)
        snprintf(lines[0], 256, KT_KSET_WD_SHAREDPOS_THIS,
                 pos.left, pos.top, pos.cols, pos.rows);
    else if (have)
        snprintf(lines[0], 256, KT_KSET_WD_SHAREDPOS_THIS_POS_ONLY,
                 pos.left, pos.top);
    else
        snprintf(lines[0], 256, "%s", KT_KSET_WD_SHAREDPOS_NONE);
    snprintf(lines[1], 256, KT_KSET_WD_SHAREDPOS_COUNT,
             kitty_winpos_shared_count());
}
static void ksharedpos_refresh(dlgparam *dlg)
{
    char lines[2][256];
    int i;
    ksharedpos_text(lines);
    for (i = 0; i < 2; i++)
        if (ksharedpos_lines[i])
            dlg_label_change(ksharedpos_lines[i], dlg, lines[i]);
}
static void kitty_sharedpos_reset_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                          void *data, int event)
{
    (void)data;
    if (kitty_cfg_ro_control(ctrl, dlg, event))
        return;                        /* readonly=yes: greyed */
    if (event != EVENT_ACTION)
        return;
    if (!kitty_confirm_box(GetActiveWindow(), KT_CAP_SHAREDPOS_RESET,
                           KT_CFG_SHAREDPOS_RESET_Q, NULL))
        return;
    kitty_winpos_shared_reset();
    ksharedpos_refresh(dlg);
}

/* KiTTY++ Settings > System: what Windows hands to this program, and the
 * buttons that register it. The five lines are rebuilt after every click. */
static dlgcontrol *ksys_lines[5];
static void ksys_refresh(dlgparam *dlg)
{
    char lines[5][256];
    int i;
    kitty_shell_integration_state(lines);
    for (i = 0; i < 5; i++)
        if (ksys_lines[i])
            dlg_label_change(ksys_lines[i], dlg, lines[i]);
}
static void kitty_system_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                 void *data, int event)
{
    const char *q;
    (void)data;
    if (event != EVENT_ACTION)
        return;
    /* Every button requests a confirmation first: the first cut registered
     * on a bare click. */
    q = ctrl->context.i == 2 ? KT_SYSTEM_UNREGISTER_Q :
        ctrl->context.i == 1 ? KT_SYSTEM_TAKEOVER_Q : KT_SYSTEM_REGISTER_Q;
    if (MessageBoxA(GetActiveWindow(), q, KT_SYSTEM_TITLE,
                    MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
        return;
    if (ctrl->context.i == 2)
        kitty_shell_integration_unregister();
    else
        kitty_shell_integration_register(ctrl->context.i == 1);
    ksys_refresh(dlg);
}

/* System > "Add this folder to the user PATH" (kitty_userpath.c) */
static void kitty_syspath_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    if (event == EVENT_REFRESH) {
        /* on the machine PATH (system MSI): checked, no user entry to add */
        bool machine = kitty_userpath_on_machine_path();
        dlg_checkbox_set(ctrl, dlg, machine || kitty_userpath_contains_exe_dir());
        kitty_dlg_enable(ctrl, dlg, !machine);
    } else if (event == EVENT_VALCHANGE) {
        char *err = NULL;
        if (!kitty_userpath_set_exe_dir(dlg_checkbox_get(ctrl, dlg), &err)) {
            char *msg = dupprintf(KT_SYSTEM_PATH_FAIL, err);
            MessageBoxA(kitty_cfg_modal_owner(), msg, KT_SYSTEM_TITLE, MB_OK | MB_ICONERROR);
            sfree(msg); sfree(err);
        }
        dlg_checkbox_set(ctrl, dlg, kitty_userpath_contains_exe_dir());
    }
}

/*
 * System > Shortcuts: the installer's entry points for a copy unpacked
 * from the ZIP (the Desktop: the four of kitty.exe), written for wherever this exe really is (a .lnk stores its
 * target's absolute path, so none can be shipped inside the ZIP). The Start
 * menu set goes into a folder of its own, "KiTTY++ (portable)", never the
 * installer's; the Desktop set beside whatever is there, its main entry as
 * "KiTTY++ (portable)" (the installers' Desktop shortcut is "KiTTY++"). A
 * shortcut of the same name that points to ANOTHER kitty.exe is replaced
 * only after a question (modeless, one at a time); one pointing here is
 * simply rewritten, so pressing the button again updates the set. Icons
 * come from the exe by resource id (negative index): no .ico file is needed
 * beside it.
 */
static const struct ksc_item {
    const char *name, *args;
    int icon;                           /* 0 = the exe's own, <0 = a resource id */
    const char *file;                   /* NULL: this kitty.exe, else a
                                         * program beside it: Start menu
                                         * only, skipped when absent */
} ksc_items[] = {
    { KT_SYSTEM_SC_NAME_MAIN,     "",              0, NULL },
    { KT_SYSTEM_SC_NAME_QUICK,    "-quickconnect", -IDI_QUICKICON, NULL },
    { KT_SYSTEM_SC_NAME_MANAGE,   "-manage",       -IDI_MANAGEICON, NULL },
    { KT_SYSTEM_SC_NAME_LAUNCHER, "-launcher",     0, NULL },
    { KT_SYSTEM_SC_NAME_KEYGEN,   "",              0, "kittygen.exe" },
    { KT_SYSTEM_SC_NAME_AGENT,    "",              0, "kageant.exe" },
    { KT_SYSTEM_SC_NAME_SFTP,     "",              0, "ksftp.exe" },
};

struct ksc_job {
    /* each held whole (sfree them with the job): a cut exe path was the
     * program the shortcuts started, a cut folder the one they went to */
    char *dir, *exe, *workdir;
    const char *where;                  /* KT_SYSTEM_SC_WHERE_* */
    size_t i;
    int made, skipped, failed;
    int desktop, old_asked, old_removed;
};

static void ksc_step(struct ksc_job *j);

/* Item i's file name in this job's folder */
static const char *ksc_name(const struct ksc_job *j, size_t i)
{
    return (j->desktop && i == 0) ? KT_SYSTEM_SC_NAME_DESKTOP : ksc_items[i].name;
}

static void ksc_job_free(struct ksc_job *j)
{
    sfree(j->dir);
    sfree(j->exe);
    sfree(j->workdir);
    sfree(j);
}

static int ksc_same_exe(const char *a, const char *b)
{
    /* the long forms whole; a path without one is compared as it is (a
     * long form too big for the old buffer left it unfilled) */
    char *la = kitty_long_path_dup(a), *lb = kitty_long_path_dup(b);
    int same = !stricmp(la ? la : a, lb ? lb : b);
    sfree(la);
    sfree(lb);
    return same;
}

/* the shortcut's program: this kitty.exe, or the one beside it. NULL for a
 * sibling on the Desktop or a sibling not there */
static char *ksc_target_dup(const struct ksc_job *j, size_t i)
{
    char *t;
    if (!ksc_items[i].file)
        return dupstr(j->exe);
    if (j->desktop)
        return NULL;
    t = dupprintf("%s\\%s", j->workdir, ksc_items[i].file);
    if (GetFileAttributesA(t) == INVALID_FILE_ATTRIBUTES) {
        sfree(t);
        return NULL;
    }
    return t;
}

static void ksc_write(struct ksc_job *j)
{
    const struct ksc_item *it = &ksc_items[j->i];
    char *lnk = dupprintf("%s\\%s.lnk", j->dir, ksc_name(j, j->i));
    char *target = ksc_target_dup(j, j->i);
    if (target && kitty_shortcut_write(lnk, target, it->args, j->workdir,
                                       target, it->icon))
        j->made++;
    else
        j->failed++;
    sfree(target);
    sfree(lnk);
}

static void ksc_answer(int yes, void *ctx)
{
    struct ksc_job *j = (struct ksc_job *)ctx;
    if (yes)
        ksc_write(j);
    else
        j->skipped++;
    j->i++;
    ksc_step(j);
}

/* Up to 0.85.1.17 this panel wrote the Desktop entry as "KiTTY++.lnk", the
 * name the installers' Desktop shortcut has now. One that points HERE is
 * this panel's (an installer's points at the installed exe, whose panel
 * has no buttons): once the new one points here too, it is offered for
 * removal, so the Desktop does not keep both. Any other is left alone. */
static int ksc_old_desktop_ours(const struct ksc_job *j)
{
    char *oldl = dupprintf("%s\\%s.lnk", j->dir, KT_SYSTEM_SC_NAME_MAIN);
    char *newl = dupprintf("%s\\%s.lnk", j->dir, KT_SYSTEM_SC_NAME_DESKTOP);
    char *to = kitty_startup_shortcut_target_dup(oldl);
    char *tn = kitty_startup_shortcut_target_dup(newl);
    int ours = to && ksc_same_exe(to, j->exe) &&
        tn && ksc_same_exe(tn, j->exe);
    sfree(to);
    sfree(tn);
    sfree(oldl);
    sfree(newl);
    return ours;
}

static void ksc_old_answer(int yes, void *ctx)
{
    struct ksc_job *j = (struct ksc_job *)ctx;
    if (yes) {
        char *oldl = dupprintf("%s\\%s.lnk", j->dir, KT_SYSTEM_SC_NAME_MAIN);
        j->old_removed = DeleteFileA(oldl) != 0;
        sfree(oldl);
    }
    ksc_step(j);                        /* all four done: the result line */
}

/* The next shortcut; puts up the question (and returns, the answer goes on) at a clash; then
 * the older Desktop entry; the result line once all is done. */
static void ksc_step(struct ksc_job *j)
{
    for (; j->i < lenof(ksc_items); j->i++) {
        char *target = ksc_target_dup(j, j->i), *lnk, *other;
        int clash;
        if (!target)
            continue;                   /* not on the Desktop, or not there */
        lnk = dupprintf("%s\\%s.lnk", j->dir, ksc_name(j, j->i));
        other = GetFileAttributesA(lnk) != INVALID_FILE_ATTRIBUTES ?
            kitty_startup_shortcut_target_dup(lnk) : NULL;
        clash = other && !ksc_same_exe(other, target);
        sfree(target);
        sfree(lnk);
        if (clash) {
            char *q = dupprintf(KT_SYSTEM_SC_CLASH_Q, ksc_name(j, j->i),
                                j->where, other);
            HWND box = kitty_confirm_modeless_words(
                kitty_cfg_modal_owner(), KT_SYSTEM_TITLE, q, NULL,
                KT_SYSTEM_SC_REPLACE, KT_SYSTEM_SC_SKIP, ksc_answer, j);
            sfree(q);
            sfree(other);
            if (box)
                return;                 /* ksc_answer carries on */
            j->skipped++;               /* no box: nothing is replaced */
            continue;
        }
        sfree(other);
        ksc_write(j);
    }
    if (j->desktop && !j->old_asked) {
        j->old_asked = 1;
        if (ksc_old_desktop_ours(j)) {
            char *q = dupprintf(KT_SYSTEM_SC_OLD_Q, KT_SYSTEM_SC_NAME_MAIN,
                                KT_SYSTEM_SC_NAME_DESKTOP);
            HWND box = kitty_confirm_modeless_words(
                kitty_cfg_modal_owner(), KT_SYSTEM_TITLE, q, NULL,
                KT_SYSTEM_SC_REPLACE, KT_SYSTEM_SC_SKIP, ksc_old_answer, j);
            sfree(q);
            if (box)
                return;                 /* ksc_old_answer carries on */
        }
    }
    {
        char *msg = dupprintf(KT_SYSTEM_SC_DONE, j->made, j->where), *t;
        if (j->skipped) {
            t = dupprintf("%s" KT_SYSTEM_SC_SKIPPED, msg, j->skipped);
            sfree(msg);
            msg = t;
        }
        if (j->failed) {
            t = dupprintf("%s" KT_SYSTEM_SC_FAILED, msg, j->failed);
            sfree(msg);
            msg = t;
        }
        if (j->old_removed) {
            t = dupprintf("%s" KT_SYSTEM_SC_OLD_REMOVED, msg,
                          KT_SYSTEM_SC_NAME_MAIN);
            sfree(msg);
            msg = t;
        }
        kitty_info_modeless(kitty_cfg_modal_owner(), KT_SYSTEM_TITLE, msg,
                            NULL, NULL);
        sfree(msg);
    }
    ksc_job_free(j);
}

/* context.i: 0 Start menu, 1 Desktop */
static void kitty_sysshortcuts_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                       void *data, int event)
{
    struct ksc_job *j;
    char *base = NULL, *slash;
    WCHAR wbase[MAX_PATH + 1];
    int desktop = ctrl->context.i;
    (void)dlg; (void)data;
    if (event != EVENT_ACTION)
        return;
    j = snew(struct ksc_job);
    memset(j, 0, sizeof(*j));
    j->desktop = desktop;
    /* the folder wide, converted whole (see kitty_startup_dir_dup) */
    if ((j->exe = kitty_module_path_dup(NULL)) == NULL ||
        SHGetFolderPathW(NULL, desktop ? CSIDL_DESKTOPDIRECTORY : CSIDL_PROGRAMS,
                         NULL, SHGFP_TYPE_CURRENT, wbase) != S_OK ||
        (wbase[MAX_PATH] = L'\0', (base = kitty_wide_to_acp_dup(wbase)) == NULL)) {
        ksc_job_free(j);
        MessageBeep(MB_ICONWARNING);
        return;
    }
    j->workdir = dupstr(j->exe);
    if ((slash = strrchr(j->workdir, '\\')) != NULL)
        *slash = '\0';
    if (desktop) {
        j->dir = dupstr(base);
        j->where = KT_SYSTEM_SC_WHERE_DESKTOP;
    } else {
        j->dir = dupprintf("%s\\%s", base, KT_SYSTEM_SC_FOLDER);
        j->where = KT_SYSTEM_SC_WHERE_START;
        if (!CreateDirectoryA(j->dir, NULL) &&
            GetLastError() != ERROR_ALREADY_EXISTS) {
            char *msg = dupprintf(KT_SYSTEM_SC_NO_FOLDER, j->dir);
            kitty_info_modeless(kitty_cfg_modal_owner(), KT_SYSTEM_TITLE, msg,
                                NULL, NULL);
            sfree(msg);
            sfree(base);
            ksc_job_free(j);
            return;
        }
    }
    sfree(base);
    ksc_step(j);
}

#ifdef MOD_LAUNCHER
/* Application > Launcher, "Global hotkey:" and its Apply. Typing stores
 * nothing; Apply checks the combination (kitty_launcher_hotkey_check,
 * global) and stores it only when it is free or the running launcher holds
 * it as this global hotkey - otherwise its box reports why. Empty + Apply
 * removes it. A value typed and not applied goes when the panel is left
 * (the refresh on showing it reads the store). */
static dlgcontrol *kla_hotkey_edit;

static void kitty_launcher_globalkey_apply_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                                   void *data, int event)
{
    char *s;
    (void)ctrl; (void)data;
    if (event != EVENT_ACTION || !kla_hotkey_edit) return;
    s = dlg_editbox_get(kla_hotkey_edit, dlg);
    kitty_launcher_hotkey_check(s, NULL, 1);
    sfree(s);
}
#endif

/*
 * Application > Launcher > Start (hknet/KiTTY#54): "Start Launcher at Login"
 * and "Start Launcher Now". Neither is a kitty.ini key: the checkbox is the
 * Startup-folder shortcut the tray menu's "Start at login" makes (one shared
 * implementation, kitty_launcher.c), the button starts this exe -launcher.
 *
 * The button is greyed while a launcher of this install runs. It learns of a
 * change three ways: the panel coming into view (EVENT_REFRESH), the notice
 * every launcher posts when it starts and when it exits normally
 * (KITTY_LAUNCHER_STATE_MESSAGE, through windows/dialog.c), and - for a
 * launcher that was killed and could report nothing - the box's one-second
 * tick, which looks only while this panel is on screen.
 */
static dlgcontrol *kla_start_btn;       /* found again by the tick and the notice */
static int kla_last_running = -1;

static void kla_start_btn_state(dlgparam *dlg)
{
#ifdef MOD_LAUNCHER
    kla_last_running = kitty_launcher_window() != NULL;
    kitty_dlg_enable(kla_start_btn, dlg, !kla_last_running);
#else
    (void)dlg;
#endif
}

static void kitty_launcher_autostart_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                             void *data, int event)
{
    (void)data;
#ifdef MOD_LAUNCHER
    if (event == EVENT_REFRESH) {
        dlg_checkbox_set(ctrl, dlg, kitty_launcher_autostart_on() != 0);
    } else if (event == EVENT_VALCHANGE) {
        /* A refusal (the installer's all-users shortcut, another KiTTY's) is
         * explained by the toggle; the box then shows the real state again. */
        (void)kitty_launcher_autostart_toggle(kitty_cfg_modal_owner());
        dlg_checkbox_set(ctrl, dlg, kitty_launcher_autostart_on() != 0);
    }
#else
    (void)ctrl; (void)dlg; (void)event;
#endif
}

static void kitty_launcher_startnow_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                            void *data, int event)
{
    (void)data;
#ifdef MOD_LAUNCHER
    if (event == EVENT_REFRESH) {
        kla_start_btn_state(dlg);
    } else if (event == EVENT_ACTION) {
        /* Started without waiting for it: the launcher's own start notice
         * confirms the grey a moment later, and the box never freezes. */
        if (!kitty_launcher_window() && kitty_launcher_spawn())
            kitty_dlg_enable(ctrl, dlg, false);
        else
            kla_start_btn_state(dlg);
    }
#else
    (void)ctrl; (void)dlg; (void)event;
#endif
}

/* The box's one-second tick (kitty_config_shared.c). */
void kitty_cfgbox_launcher_poll(dlgparam *dlg)
{
#ifdef MOD_LAUNCHER
    if (!kla_start_btn || !kitty_dlg_ctrl_shown(kla_start_btn, dlg))
        return;                         /* not on screen: nothing to look at */
    if ((kitty_launcher_window() != NULL) != kla_last_running)
        kla_start_btn_state(dlg);
#else
    (void)dlg;
#endif
}

/* The launcher's start/exit notice (windows/dialog.c). The message's id is
 * registered once; 0 means "none" to the caller. The state is looked up
 * again rather than taken from wParam: with "A second launcher: Starts
 * anyway" one may exit while another runs. */
UINT kitty_cfgbox_launcher_msg(void)
{
    static UINT msg = 0;
    if (!msg)
        msg = RegisterWindowMessageA(KITTY_LAUNCHER_STATE_MESSAGE);
    return msg;
}
void kitty_cfgbox_launcher_changed(dlgparam *dlg)
{
    if (kla_start_btn)
        kla_start_btn_state(dlg);       /* a panel never laid out: nothing to grey */
}

/* ======================================================================
 * KiTTY++ Settings > Automation > Broadcast
 *
 * Three things on one leaf: the installation's master switch (sendcmdmode),
 * the installation's group key (sendcmdgroup, editable here - the panel used
 * to only SHOW it), and a send console: which sessions accept broadcasts,
 * grouped by the key they listen for, and a box of commands sent to the
 * selected groups one line at a time.
 *
 * The KiTTY++ Settings tree exists only in the start-up configuration window
 * (scb_panel_kitty_settings returns mid-session), so this leaf never sits on
 * a terminal of its own. The send still goes through the include-self form
 * of the sender, so the design's decision "the console reaches the terminal
 * it was opened from too" holds if that ever changes.
 * ====================================================================== */


/* One row of either view: a session name and the key it listens for. */
struct kbc_entry {
    char *name;
    char *key;
    HWND win;                      /* the live view: the terminal that answered; NULL in the saved view */
};

/* The leaf's state. File-scope, not ctrl_alloc'd: the send runs on a timer
 * that may outlive a hasty close of the box, and a timer callback must never
 * dereference storage the controlbox freed. Only the start-up window builds
 * this leaf, so one instance is enough. */
static struct kbc_state {
    dlgcontrol *keybox, *keyprov;
    bool setting;                  /* writing the key box ourselves */
    dlgcontrol *show;              /* the view droplist */
    dlgcontrol *list;              /* sessions, grouped under their key */
    dlgcontrol *groups;            /* the keys, multi-select */
    dlgcontrol *cmds;              /* the commands, one per line */
    dlgcontrol *load, *send, *status, *note;
    int live;                      /* 1 = open terminals, 0 = saved sessions */
    char **keys; int nkeys;        /* distinct keys of the current view */
    struct kbc_entry *shown; int nshown;   /* the rows of the last fill: the list ids index it */
    /* the send in progress */
    char **lines; int nlines, at;
    char **sendkeys; int nsendkeys;
    char saved_override[80];       /* -sendcmdkey as it was before the send */
    UINT_PTR timer;
    dlgparam *dlg;
    HWND dlghwnd;                  /* checked with IsWindow before dlg is used */
} kbc;

static void kbc_send_stop(bool restore_status);

/* ---- the group key ------------------------------------------------------ */

static void kbc_key_set_box(dlgparam *dlg, const char *text)
{
    kbc.setting = true;
    dlg_editbox_set(kbc.keybox, dlg, text);
    kbc.setting = false;
}

static void kbc_key_update_prov(dlgparam *dlg)
{
    if (!kbc.keyprov) return;
    dlg_label_change(kbc.keyprov, dlg,
                     kitty_broadcast_group_from_ini() ? KT_KSET_BC_KEY_CUSTOM
                                                      : KT_KSET_BC_KEY_DERIVED);
}

static void kbc_key_box_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    const struct kset_key *k = kset_find(KI_SENDCMDGROUP);
    if (event == EVENT_REFRESH) {
        /* The key IN EFFECT: the stored one, or the derived one when nothing
         * is stored - never an empty box. */
        kbc_key_set_box(dlg, kitty_broadcast_group());
        kbc_key_update_prov(dlg);
    } else if (event == EVENT_VALCHANGE) {
        char *typed;
        if (kbc.setting)
            return;                /* our own text echoed back */
        typed = dlg_editbox_get(ctrl, dlg);
        if (!k) { sfree(typed); return; }
        if (typed && *typed) {
            /* Held back until the typing stops, like the other text fields;
             * the running value follows at once so the line below is right. */
            kset_defer_write(k, typed);
            kitty_broadcast_set_group(typed);
        } else {
            /* Emptied by hand = back to the derived key, written now so the
             * next kitty_broadcast_group() does not read the stale store. */
            kset_write(k, "");
            kitty_broadcast_set_group("");
        }
        sfree(typed);
        kbc_key_update_prov(dlg);
    }
}

static void kbc_key_copy_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    if (event != EVENT_ACTION) return;
    SetTextToClipboard(kitty_broadcast_group());
}

/* Clear = the derived key again: the store forgets sendcmdgroup, the cache is
 * dropped, the box shows what is now in effect. */
static void kbc_key_clear_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    const struct kset_key *k = kset_find(KI_SENDCMDGROUP);
    if (event != EVENT_ACTION) return;
    if (k) kset_write(k, "");
    kitty_broadcast_set_group("");
    kbc_key_set_box(dlg, kitty_broadcast_group());
    kbc_key_update_prov(dlg);
}

/* ---- Automation > Script bridge: the installation's key -----------------
 * The shape of the Broadcast leaf's group key (label line, box + buttons,
 * one provenance line). The box shows the key in effect, the stored one or
 * the derived one. Emptied = derived again. New key stores a random one.
 * The key is read when a window starts: a change reaches the terminals
 * opened afterwards. */
static struct {
    dlgcontrol *keybox, *keyprov;
    bool setting;
} ksbk;

static void ksbk_set_box(dlgparam *dlg, const char *text)
{
    ksbk.setting = true;
    dlg_editbox_set(ksbk.keybox, dlg, text);
    ksbk.setting = false;
}

static void ksbk_update_prov(dlgparam *dlg)
{
    if (!ksbk.keyprov) return;
    dlg_label_change(ksbk.keyprov, dlg,
                     kitty_sbridge_install_key_stored() ? KT_KSET_SB_KEY_SET
                                                        : KT_KSET_SB_KEY_DERIVED);
}

static void ksbk_box_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    const struct kset_key *k = kset_find(KI_SCRIPTBRIDGEKEY);
    if (event == EVENT_REFRESH) {
        ksbk_set_box(dlg, kitty_sbridge_install_key());
        ksbk_update_prov(dlg);
    } else if (event == EVENT_VALCHANGE) {
        char *typed;
        if (ksbk.setting)
            return;                /* our own text echoed back */
        typed = dlg_editbox_get(ctrl, dlg);
        if (!k) { sfree(typed); return; }
        if (typed && *typed) {
            kset_defer_write(k, typed);
            kitty_sbridge_set_install_key(typed);
        } else {
            kset_write(k, "");
            kitty_sbridge_set_install_key("");
        }
        sfree(typed);
        ksbk_update_prov(dlg);
    }
}

static void ksbk_copy_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    if (event != EVENT_ACTION) return;
    SetTextToClipboard(kitty_sbridge_install_key());
}

/* New key: a random key, stored. readonly=yes greys the button; without
 * random bytes from Windows the key stays as it is and a box says so. */
static void ksbk_new_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    const struct kset_key *k = kset_find(KI_SCRIPTBRIDGEKEY);
    char *nk;
    if (kitty_cfg_ro_control(ctrl, dlg, event))
        return;
    if (event != EVENT_ACTION || !k) return;
    nk = kitty_sbridge_new_key_dup();
    if (!nk) {
        MessageBox(NULL, KT_KSET_SB_NEWKEY_FAILED, KT_CAP_ERROR, MB_OK | MB_ICONERROR);
        return;
    }
    if (kset_write(k, nk))
        kitty_sbridge_set_install_key(nk);
    sfree(nk);
    ksbk_set_box(dlg, kitty_sbridge_install_key());
    ksbk_update_prov(dlg);
}

/* ---- the two views ------------------------------------------------------ */

static void kbc_entries_free(struct kbc_entry *e, int n)
{
    int i;
    for (i = 0; i < n; i++) { sfree(e[i].name); sfree(e[i].key); }
    sfree(e);
}

static void kbc_entries_add(struct kbc_entry **e, int *n, int *cap,
                            const char *name, const char *key, HWND win)
{
    if (*n == *cap) {
        *cap = *cap ? *cap * 2 : 16;
        *e = sresize(*e, *cap, struct kbc_entry);
    }
    (*e)[*n].name = dupstr(name ? name : "");
    (*e)[*n].key = dupstr(key && *key ? key : kitty_broadcast_group());
    (*e)[*n].win = win;
    (*n)++;
}

/* The saved sessions that accept broadcasts, from the ACTIVE store (registry
 * or the portable session files - the storage API hides which), with the key
 * each listens for: its own, or this installation's. */
static int kbc_scan_saved(struct kbc_entry **out)
{
    struct kbc_entry *e = NULL;
    int n = 0, cap = 0;
    settings_e *en = enum_settings_start();
    strbuf *name = strbuf_new();
    *out = NULL;
    if (!en) { strbuf_free(name); return 0; }
    while (enum_settings_next(en, name)) {
        settings_r *h = open_settings_r(name->s);
        if (h) {
            if (read_setting_i(h, "AcceptBroadcast", 0)) {
                char *k = read_setting_s(h, "BroadcastKey");
                kbc_entries_add(&e, &n, &cap, name->s, k, NULL);
                sfree(k);
            }
            close_settings_r(h);
        }
        strbuf_clear(name);
    }
    enum_settings_finish(en);
    strbuf_free(name);
    *out = e;
    return n;
}

/* The live view queries every terminal window "would you type a broadcast
 * right now?" (WM_COPYDATA dwData 3, windows/window.c). A window that would
 * answers with a WM_COPYDATA of its own, dwData 4, "<key>\0<session name>",
 * sent to the message-only window below while the asker is still inside its
 * SendMessage; a window that would not stays silent, exactly as it would for
 * the broadcast itself. So the list is what a send reaches, not what is
 * configured somewhere. */
static struct {
    struct kbc_entry *e;
    int n, cap;
} kbc_probe;

static LRESULT CALLBACK kbc_probe_wndproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_COPYDATA) {
        PCOPYDATASTRUCT c = (PCOPYDATASTRUCT)l;
        if (c && c->dwData == 4 && c->cbData > 0 && c->lpData) {
            /* Bounded copy: it comes from another process. */
            size_t n = c->cbData;
            char *buf, *name;
            if (n > 4096) n = 4096;
            buf = snewn(n + 2, char);
            memcpy(buf, c->lpData, n);
            buf[n] = '\0'; buf[n + 1] = '\0';
            name = buf + strlen(buf) + 1;
            if (name > buf + n) name = buf + n;
            if (!*name) {
                /* An unnamed session: the window title stands in. */
                char title[256];
                title[0] = '\0';
                if (w && IsWindow((HWND)w))
                    GetWindowTextA((HWND)w, title, sizeof(title));
                kbc_entries_add(&kbc_probe.e, &kbc_probe.n, &kbc_probe.cap, title, buf, (HWND)w);
            } else {
                kbc_entries_add(&kbc_probe.e, &kbc_probe.n, &kbc_probe.cap, name, buf, (HWND)w);
            }
            sfree(buf);
            return 1;
        }
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static BOOL CALLBACK kbc_probe_enum(HWND hwnd, LPARAM lp)
{
    char cls[256];
    GetClassNameA(hwnd, cls, sizeof(cls));
    if (!strcmp(cls, KiTTYClassName)) {
        COPYDATASTRUCT d;
        DWORD_PTR res = 0;
        d.dwData = 3;
        d.cbData = 1;                  /* an empty string: the question needs no text */
        d.lpData = (void *)"";
        /* NOT SMTO_BLOCK: the answer arrives as a sent message to this thread
         * while it waits here, and SMTO_BLOCK would refuse to take it. */
        SendMessageTimeoutA(hwnd, WM_COPYDATA, (WPARAM)(HWND)lp, (LPARAM)&d,
                            SMTO_ABORTIFHUNG, 1000, &res);
    }
    return TRUE;
}

static int kbc_scan_live(struct kbc_entry **out)
{
    static bool registered = false;
    static const char cls[] = "KiTTYBroadcastProbe";
    HINSTANCE hinst = GetModuleHandleA(NULL);
    HWND h;
    *out = NULL;
    if (!registered) {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = kbc_probe_wndproc;
        wc.hInstance = hinst;
        wc.lpszClassName = cls;
        registered = RegisterClassA(&wc) != 0;
        if (!registered) return 0;
    }
    h = CreateWindowExA(0, cls, "", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, hinst, NULL);
    if (!h) return 0;
    kbc_probe.e = NULL; kbc_probe.n = 0; kbc_probe.cap = 0;
    EnumWindows(kbc_probe_enum, (LPARAM)h);
    DestroyWindow(h);
    *out = kbc_probe.e;
    kbc_probe.e = NULL;
    return kbc_probe.n;
}

static int kbc_entry_cmp(const void *a, const void *b)
{
    const struct kbc_entry *x = (const struct kbc_entry *)a, *y = (const struct kbc_entry *)b;
    int c = strcmp(x->key, y->key);
    return c ? c : strcmp(x->name, y->name);
}

static void kbc_keys_free(void)
{
    int i;
    for (i = 0; i < kbc.nkeys; i++) sfree(kbc.keys[i]);
    sfree(kbc.keys);
    kbc.keys = NULL; kbc.nkeys = 0;
    kbc_entries_free(kbc.shown, kbc.nshown);
    kbc.shown = NULL; kbc.nshown = 0;
}

/* The selection of both lists, held by identity across a refill. The end of
 * a Send refills them (the count line, the windows that still listen). The
 * same groups and the same session row stay selected, so one command after
 * another goes to the same targets. A window that closed meanwhile has no
 * row any more and drops out of the selection. */
struct kbc_sel {
    char **keys; int nkeys;        /* the groups selected */
    char *heading;                 /* a key's heading row selected in the list */
    struct kbc_entry row;          /* or a session row (name NULL = none) */
};

/* The LISTBOX window of a list control. kitty_cfg_ctrl_hwnd returns the
 * control's first window, which for a list with a label (the groups) is the
 * label: the list box has the next id. */
static HWND kbc_listbox_hwnd(dlgcontrol *ctrl)
{
    HWND h = kitty_cfg_ctrl_hwnd(ctrl);
    char cls[16];
    int i;
    for (i = 0; h && i < 3; i++) {
        if (GetClassNameA(h, cls, sizeof(cls)) && !lstrcmpiA(cls, "LISTBOX"))
            return h;
        h = GetDlgItem(GetParent(h), GetDlgCtrlID(h) + 1);
    }
    return NULL;
}

static void kbc_sel_take(struct kbc_sel *s)
{
    HWND h;
    int i, n, r, id;
    memset(s, 0, sizeof(*s));
    if ((h = kbc_listbox_hwnd(kbc.groups)) != NULL) {
        n = (int)SendMessage(h, LB_GETCOUNT, 0, 0);
        for (i = 0; i < n && i < kbc.nkeys; i++)
            if ((int)SendMessage(h, LB_GETSEL, i, 0) > 0) {
                s->keys = sresize(s->keys, s->nkeys + 1, char *);
                s->keys[s->nkeys++] = dupstr(kbc.keys[i]);
            }
    }
    if ((h = kbc_listbox_hwnd(kbc.list)) == NULL)
        return;
    r = (int)SendMessage(h, LB_GETCURSEL, 0, 0);
    if (r <= 0)
        return;                    /* nothing, or the column header */
    id = (int)SendMessage(h, LB_GETITEMDATA, r, 0);
    if (id >= 0 && id < kbc.nshown) {
        s->row.name = dupstr(kbc.shown[id].name);
        s->row.key = dupstr(kbc.shown[id].key);
        s->row.win = kbc.shown[id].win;
    } else if (id == -1) {
        /* a heading: the headings come in the order of kbc.keys */
        int k = -1;
        for (i = 1; i <= r; i++)
            if ((int)SendMessage(h, LB_GETITEMDATA, i, 0) == -1)
                k++;
        if (k >= 0 && k < kbc.nkeys)
            s->heading = dupstr(kbc.keys[k]);
    }
}

static bool kbc_sel_has_row(const struct kbc_sel *s, const struct kbc_entry *e)
{
    if (!s->row.name)
        return false;
    if (s->row.win || e->win)
        return s->row.win == e->win;           /* a terminal: the same window */
    return !strcmp(s->row.name, e->name) && !strcmp(s->row.key, e->key);
}

static bool kbc_sel_has_key(const struct kbc_sel *s, const char *key)
{
    int i;
    for (i = 0; i < s->nkeys; i++)
        if (!strcmp(s->keys[i], key))
            return true;
    return false;
}

static void kbc_sel_free(struct kbc_sel *s)
{
    int i;
    for (i = 0; i < s->nkeys; i++) sfree(s->keys[i]);
    sfree(s->keys);
    sfree(s->heading);
    sfree(s->row.name);
    sfree(s->row.key);
    memset(s, 0, sizeof(*s));
}

/* Rebuild both lists and the status line from the current view. */
static void kbc_fill(dlgparam *dlg)
{
    struct kbc_entry *e = NULL;
    struct kbc_sel sel;
    int n, i, row, pick = -1;
    char *line;
    HWND h;

    if (!kbc.list || !kbc.groups) return;
    n = kbc.live ? kbc_scan_live(&e) : kbc_scan_saved(&e);
    if (n > 1) qsort(e, n, sizeof(*e), kbc_entry_cmp);

    kbc_sel_take(&sel);                /* read through the old rows */
    kbc_keys_free();
    for (i = 0; i < n; i++) {
        if (i == 0 || strcmp(e[i].key, e[i - 1].key) != 0) {
            kbc.keys = sresize(kbc.keys, kbc.nkeys + 1, char *);
            kbc.keys[kbc.nkeys++] = dupstr(e[i].key);
        }
    }

    /* The sessions, one heading row per key (the key in the first column,
     * id -1 like the column header), the sessions of that key beneath it. */
    dlg_update_start(kbc.list, dlg);
    dlg_listbox_clear(kbc.list, dlg);
    dlg_listbox_addwithid(kbc.list, dlg, KT_KSET_BC_COL_HEAD, -1);
    row = 1;
    for (i = 0; i < n; i++) {
        if (i == 0 || strcmp(e[i].key, e[i - 1].key) != 0) {
            dlg_listbox_addwithid(kbc.list, dlg, e[i].key, -1);
            if (pick < 0 && sel.heading && !strcmp(sel.heading, e[i].key))
                pick = row;
            row++;
        }
        line = dupprintf("    %s\t%s", e[i].name, e[i].key);
        dlg_listbox_addwithid(kbc.list, dlg, line, i);
        sfree(line);
        if (pick < 0 && kbc_sel_has_row(&sel, &e[i]))
            pick = row;
        row++;
    }
    dlg_update_done(kbc.list, dlg);
    (void)pick;    /* the list is a view: no row is selected again */

    /* The keys to send to. */
    dlg_update_start(kbc.groups, dlg);
    dlg_listbox_clear(kbc.groups, dlg);
    for (i = 0; i < kbc.nkeys; i++)
        dlg_listbox_addwithid(kbc.groups, dlg, kbc.keys[i], i);
    dlg_update_done(kbc.groups, dlg);
    if (sel.nkeys && (h = kbc_listbox_hwnd(kbc.groups)) != NULL)
        for (i = 0; i < kbc.nkeys; i++)
            if (kbc_sel_has_key(&sel, kbc.keys[i]))
                SendMessage(h, LB_SETSEL, TRUE, i);
    kbc_sel_free(&sel);

    if (!kbc.timer) {
        line = dupprintf(kbc.live ? KT_KSET_BC_STATUS_LIVE : KT_KSET_BC_STATUS_SAVED,
                         n, kbc.nkeys);
        dlg_label_change(kbc.status, dlg, line);
        sfree(line);
    }
    /* Only the live view can send: the saved view shows a note, and the button
     * follows it (and stays off while a send runs). */
    dlg_label_change(kbc.note, dlg, kbc.live ? " " : KT_KSET_BC_SWITCH_NOTE);
    kitty_dlg_enable_button(kbc.send, dlg, kbc.live && !kbc.timer);

    /* The rows stay: the next fill reads the selection through them. */
    kbc.shown = e;
    kbc.nshown = n;
}

static void kbc_show_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    if (event == EVENT_REFRESH) {
        dlg_update_start(ctrl, dlg);
        dlg_listbox_clear(ctrl, dlg);
        dlg_listbox_addwithid(ctrl, dlg, KT_KSET_BC_SHOW_SAVED, 0);
        dlg_listbox_addwithid(ctrl, dlg, KT_KSET_BC_SHOW_LIVE, 1);
        dlg_listbox_select(ctrl, dlg, kbc.live ? 1 : 0);
        dlg_update_done(ctrl, dlg);
        kbc_fill(dlg);
    } else if (event == EVENT_SELCHANGE) {
        int i = dlg_listbox_index(ctrl, dlg);
        kbc.live = (i == 1);
        kbc_fill(dlg);
    }
}

/* The lists and the command box keep their own state; nothing to do on the
 * framework's events. The command box is read when Send is pressed. */
static void kbc_noop_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
}

/* ---- the commands ------------------------------------------------------- */

/* Fill the box from a file. Empty lines are KEPT (each is a bare Return when
 * sent), a UTF-8 BOM is skipped, CRLF and LF both end a line, and the file's
 * trailing newline ends the last line rather than adding an empty one. */
static void kbc_load_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    char *path;
    FILE *fp;
    strbuf *sb;
    char chunk[4096];
    size_t n;
    if (event != EVENT_ACTION) return;
    /* the file picked whole */
    if ((path = kitty_pick_open_dup(GetActiveWindow(), KT_KSET_BC_LOAD,
                                    "Text files (*.txt)|*.txt|All files (*.*)|*.*|",
                                    NULL)) == NULL)
        return;                                  /* cancelled */
    fp = fopen(path, "rb");
    sfree(path);
    if (!fp) {
        dlg_error_msg(dlg, KT_CFG_LOGINSCRIPT_OPEN_FAILED);
        return;
    }
    sb = strbuf_new();
    while ((n = fread(chunk, 1, sizeof(chunk), fp)) > 0)
        put_data(sb, chunk, n);
    fclose(fp);
    {
        strbuf *out = strbuf_new();
        const char *s = sb->s, *end = sb->s + sb->len;
        bool first = true;
        if (end - s >= 3 && (unsigned char)s[0] == 0xEF &&
            (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF)
            s += 3;
        while (s < end) {
            const char *nl = memchr(s, '\n', end - s);
            size_t len = nl ? (size_t)(nl - s) : (size_t)(end - s);
            if (len > 0 && s[len - 1] == '\r') len--;
            if (!first) put_dataz(out, "\r\n");
            first = false;
            put_data(out, s, len);
            s = nl ? nl + 1 : end;
        }
        dlg_editbox_set(kbc.cmds, dlg, out->s);
        strbuf_free(out);
    }
    strbuf_free(sb);
}

static void kbc_lines_free(void)
{
    int i;
    for (i = 0; i < kbc.nlines; i++) sfree(kbc.lines[i]);
    sfree(kbc.lines);
    kbc.lines = NULL; kbc.nlines = 0; kbc.at = 0;
    for (i = 0; i < kbc.nsendkeys; i++) sfree(kbc.sendkeys[i]);
    sfree(kbc.sendkeys);
    kbc.sendkeys = NULL; kbc.nsendkeys = 0;
}

/* One line to every selected group. An empty line is the "\n" escape: an
 * empty broadcast is dropped by sender and receiver alike, and the escape is
 * what SendKeyboardPlus turns into a bare Return. The send key is set per
 * group and put back afterwards, so a -sendcmdkey the process started with
 * survives the console. */
static void kbc_send_line(int at)
{
    int g;
    const char *line = kbc.lines[at];
    for (g = 0; g < kbc.nsendkeys; g++) {
        kitty_broadcast_set_send_key(kbc.sendkeys[g]);
        SendCommandAllWindowsEx(NULL, (char *)(*line ? line : "\\n"), 1);
    }
    kitty_broadcast_set_send_key(kbc.saved_override[0] ? kbc.saved_override : NULL);
}

static void kbc_progress(dlgparam *dlg)
{
    char *line = dupprintf(KT_KSET_BC_SENDING, kbc.at + 1, kbc.nlines);
    dlg_label_change(kbc.status, dlg, line);
    sfree(line);
}

/* The box is modeless: a loop with Sleep(commanddelay) between the lines would
 * freeze it, so the lines go out one per timer tick instead. */
static void CALLBACK kbc_timer_proc(HWND hwnd, UINT msg, UINT_PTR id, DWORD now)
{
    if (!kbc.timer) return;
    if (!kbc.dlghwnd || !IsWindow(kbc.dlghwnd)) {
        /* The box went away under the send: stop, touch no control. */
        kbc_send_stop(false);
        return;
    }
    if (kbc.at + 1 >= kbc.nlines) {
        kbc_send_stop(true);
        return;
    }
    kbc.at++;
    kbc_progress(kbc.dlg);
    kbc_send_line(kbc.at);
}

static void kbc_send_stop(bool restore_status)
{
    if (kbc.timer) {
        KillTimer(NULL, kbc.timer);
        kbc.timer = 0;
    }
    kbc_lines_free();
    if (restore_status && kbc.dlg && kbc.dlghwnd && IsWindow(kbc.dlghwnd))
        kbc_fill(kbc.dlg);              /* the count line, and Send is back */
}

static void kbc_send_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    char *text;
    int i;
    if (event != EVENT_ACTION) return;
    if (!kbc.live || kbc.timer) return;   /* the saved view cannot send; one send at a time */

    /* The groups chosen. Nothing chosen = nothing to do. */
    for (i = 0; i < kbc.nkeys; i++) {
        if (dlg_listbox_issel(kbc.groups, dlg, i)) {
            kbc.sendkeys = sresize(kbc.sendkeys, kbc.nsendkeys + 1, char *);
            kbc.sendkeys[kbc.nsendkeys++] = dupstr(kbc.keys[i]);
        }
    }
    if (!kbc.nsendkeys) return;

    /* The lines: one command per line, CRLF or LF, the box's trailing newline
     * adds nothing. Empty lines stay - each is a bare Return. */
    text = dlg_editbox_get(kbc.cmds, dlg);
    {
        const char *s = text, *end = text + strlen(text);
        while (s < end) {
            const char *nl = memchr(s, '\n', end - s);
            size_t len = nl ? (size_t)(nl - s) : (size_t)(end - s);
            char *line;
            if (len > 0 && s[len - 1] == '\r') len--;
            line = snewn(len + 1, char);
            memcpy(line, s, len);
            line[len] = '\0';
            kbc.lines = sresize(kbc.lines, kbc.nlines + 1, char *);
            kbc.lines[kbc.nlines++] = line;
            s = nl ? nl + 1 : end;
        }
    }
    sfree(text);
    if (!kbc.nlines) { kbc_lines_free(); return; }

    snprintf(kbc.saved_override, sizeof(kbc.saved_override), "%s",
             kitty_broadcast_send_key_override());
    kbc.dlg = dlg;
    kbc.dlghwnd = dlg->hwnd;
    kbc.at = 0;
    kbc.timer = SetTimer(NULL, 0, autocommand_delay > 0 ? autocommand_delay : 5,
                         kbc_timer_proc);
    kitty_dlg_enable_button(kbc.send, dlg, false);
    kbc_progress(dlg);
    kbc_send_line(0);                     /* the first line goes now */
    if (kbc.nlines == 1)
        kbc_send_stop(true);
}

/* The box is closing: a send in flight stops, and whoever else hooked the
 * close (the Host keys panel) still gets its call. */
static void (*kbc_prev_closing_hook)(void) = NULL;
static void kbc_box_closing(void)
{
    kbc_send_stop(false);
    kbc.dlg = NULL; kbc.dlghwnd = NULL;
    kbc.keybox = kbc.keyprov = kbc.show = kbc.list = kbc.groups = NULL;
    kbc.cmds = kbc.load = kbc.send = kbc.status = kbc.note = NULL;
    kbc_keys_free();
    if (kbc_prev_closing_hook)
        kbc_prev_closing_hook();
}

static void kbc_leaf(struct controlbox *b)
{
    struct controlset *s;
    dlgcontrol *c;

    kbc_send_stop(false);
    kbc_keys_free();
    memset(&kbc, 0, sizeof(kbc));
    if (kitty_cfg_box_closing_hook != kbc_box_closing) {
        kbc_prev_closing_hook = kitty_cfg_box_closing_hook;
        kitty_cfg_box_closing_hook = kbc_box_closing;
    }

    ctrl_settitle(b, KSET_PATH("Automation/Broadcast"), KT_KSET_BC_TITLE);

    /* The master switch, moved off the Automation page. */
    s = ctrl_getset(b, KSET_PATH("Automation/Broadcast"), "broadcast", KT_KSET_AU_BROADCAST);
    KSET_CHECKBOX(s, KT_KSET_AU_SENDCMD, KI_SENDCMDMODE, kitty_kset_broadcast);
    ctrl_text(s, KT_KSET_AU_SENDCMD_NOTE, HELPCTX(kitty_kset_broadcast));

    /* The installation's group key: the same shape as Session > Broadcast
     * (label on its own line, box + Copy + Clear, one provenance line), so
     * the two panels read alike. The key is read when a window starts, so
     * a change here reaches the terminals opened afterwards. */
    s = ctrl_getset(b, KSET_PATH("Automation/Broadcast"), "groupkey", KT_KSET_BC_GROUPKEY);
    ctrl_text(s, KT_KSET_BC_GROUPKEY_LABEL, HELPCTX(kitty_kset_broadcast));
    ctrl_columns(s, 3, 60, 20, 20);
    c = ctrl_editbox(s, NULL, NO_SHORTCUT, 100, HELPCTX(kitty_kset_broadcast),
                     kbc_key_box_handler, P(NULL), ED_STR);
    c->column = 0;
    kbc.keybox = c;
    c = ctrl_pushbutton(s, KT_LOGGING_COPY, NO_SHORTCUT, HELPCTX(kitty_kset_broadcast),
                        kbc_key_copy_handler, P(NULL));
    c->column = 1;
    c = ctrl_pushbutton(s, KT_LOGGING_CLEAR, NO_SHORTCUT, HELPCTX(kitty_kset_broadcast),
                        kbc_key_clear_handler, P(NULL));
    c->column = 2;
    ctrl_columns(s, 1, 100);
    /* Built with the longer wording so the line's height fits both. */
    kbc.keyprov = ctrl_text(s, KT_KSET_BC_KEY_CUSTOM, HELPCTX(kitty_kset_broadcast));

    /* The send console. */
    s = ctrl_getset(b, KSET_PATH("Automation/Broadcast"), "send", KT_KSET_BC_SEND);
    kbc.show = ctrl_droplist(s, KT_KSET_BC_SHOW, NO_SHORTCUT, 60,
                             HELPCTX(kitty_kset_broadcast), kbc_show_handler, P(NULL));
    kbc.list = ctrl_listbox(s, KT_KSET_BC_LIST_LABEL, NO_SHORTCUT,
                            HELPCTX(kitty_kset_broadcast),
                            kbc_noop_handler, P(NULL));
    /* a view: Send goes to the selected groups, never to a row here */
    kbc.list->listbox.viewonly = true;
    kbc.list->listbox.height = 5;
    kbc.list->listbox.headerrow = true;
    kbc.list->listbox.ncols = 2;
    kbc.list->listbox.percentages = snewn(2, int);
    kbc.list->listbox.percentages[0] = 45;   /* Session */
    kbc.list->listbox.percentages[1] = 55;   /* Key */
    kbc.status = ctrl_text(s, " ", HELPCTX(kitty_kset_broadcast));
    kbc.groups = ctrl_listbox(s, KT_KSET_BC_GROUPS, NO_SHORTCUT,
                              HELPCTX(kitty_kset_broadcast), kbc_noop_handler, P(NULL));
    kbc.groups->listbox.height = 3;
    kbc.groups->listbox.multisel = 1;        /* several groups at once */
    kbc.cmds = ctrl_editbox_multiline(s, KT_KSET_BC_COMMANDS, NO_SHORTCUT, 5, false,
                                      HELPCTX(kitty_kset_broadcast),
                                      kbc_noop_handler, P(NULL), P(NULL));
    ctrl_columns(s, 2, 50, 50);
    kbc.load = ctrl_pushbutton(s, KT_KSET_BC_LOAD, NO_SHORTCUT, HELPCTX(kitty_kset_broadcast),
                               kbc_load_handler, P(NULL));
    kbc.load->column = 0;
    kbc.send = ctrl_pushbutton(s, KT_KSET_BC_SEND_BTN, NO_SHORTCUT, HELPCTX(kitty_kset_broadcast),
                               kbc_send_handler, P(NULL));
    kbc.send->column = 1;
    ctrl_columns(s, 1, 100);
    /* Built with the note so its height fits; blank while the live view shows. */
    kbc.note = ctrl_text(s, KT_KSET_BC_SWITCH_NOTE, HELPCTX(kitty_kset_broadcast));
}

/* ==== The KiTTY++ Settings leaves, built from the kset table ============ */

static void scb_panel_kitty_settings_leaves(struct controlbox *b)
{
    struct controlset *s;
    dlgcontrol *m;                     /* a switch whose field it greys */

    /* a box built without the Launcher panel must not keep an older box's button */
    kla_start_btn = NULL;
    kla_last_running = -1;

    /* ---- Appearance: the colour theme of every window of the suite ---- */
    ctrl_settitle(b, KSET_PATH("Appearance"), KT_APPEARANCE_TITLE);
    s = ctrl_getset(b, KSET_PATH("Appearance"), "colours", KT_APPEARANCE_COLOURS);
    ctrl_droplist(s, KT_CONFIG_WINDOW_COLOURS, NO_SHORTCUT, 40, HELPCTX(kitty_appearance),
                  kitty_cfgwin_theme_handler, P(NULL));
    ctrl_text(s, KT_CONFIG_WINDOW_ONE_SETTING_FOR_THE_WHOLE, HELPCTX(kitty_appearance));
    /* Stated beside the control: a change reaches every open KiTTY++ window at
     * once, not only this one and the windows opened afterwards
     * (kitty_cfgwin_theme_handler announces it). */
    ctrl_text(s, KT_CONFIG_WINDOW_CHANGES_APPLY_TO_WINDOWS_OPENED, HELPCTX(kitty_appearance));
    /* How strong the OSC 3008 background tint is - red as root, yellow as a
     * switched user. Whether a session shows it at all is its own setting. */
    s = ctrl_getset(b, KSET_PATH("Appearance"), "ctxtint", KT_APPEARANCE_CTXTINT_GROUP);
    ctrl_droplist(s, KT_APPEARANCE_CTXTINT, NO_SHORTCUT, 40, HELPCTX(kitty_appearance),
                  kitty_kset_handler, KSET(KI_CTXTINT));
    ctrl_text(s, KT_APPEARANCE_CTXTINT_NOTE, HELPCTX(kitty_appearance));
    /* Below it: how long the one-line notice shows when the window turns
     * red or yellow (OSC 3008) and the one for a job's switch (OSC 7501),
     * 0 = never. Below their note: how long the Event Log badge of a
     * notable line shows, from presets. */
    KSET_NUMBER(s, KT_APPEARANCE_CTXNOTICE, KI_OSC3008CTXNOTICE, kitty_appearance);
    KSET_NUMBER(s, KT_APPEARANCE_PSNOTICE, KI_OSC7501NOTICE, kitty_appearance);
    ctrl_text(s, KT_APPEARANCE_NOTICE_NOTE, HELPCTX(kitty_appearance));
    KSET_DROPLIST(s, KT_APPEARANCE_EVLOGNOTICE, KI_EVENTLOGNOTICE, kitty_appearance);
    /* How opaque the OSC 3008 breadcrumb is and where it goes; whether a
     * session shows it is its own setting (Terminal > Notifications). */
    s = ctrl_getset(b, KSET_PATH("Appearance"), "ctxcrumb", KT_APPEARANCE_CRUMB_GROUP);
    KSET_NUMBER(s, KT_APPEARANCE_CRUMB_OPACITY, KI_CTXBREADCRUMBOPACITY, kitty_appearance);
    ctrl_droplist(s, KT_APPEARANCE_CRUMB_PLACE, NO_SHORTCUT, 40, HELPCTX(kitty_appearance),
                  kitty_kset_handler, KSET(KI_CTXBREADCRUMBPLACE));
    ctrl_text(s, KT_APPEARANCE_CRUMB_NOTE, HELPCTX(kitty_appearance));

    /* ---- Keys & Mouse, and its Shortcuts leaf ---- */
    ctrl_settitle(b, KSET_PATH("Keys & Mouse"), KT_KSET_TW_TITLE);
    s = ctrl_getset(b, KSET_PATH("Keys & Mouse"), "behaviour", KT_KSET_TW_BEHAVIOUR);
    KSET_CHECKBOX(s, KT_KSET_TW_MOUSECHORDS, KI_MOUSESHORTCUTS, kitty_kset_terminal);
    ctrl_text(s, KT_KSET_TW_MOUSECHORDS_NOTE, HELPCTX(kitty_kset_terminal));
    /* Narrower droplist than the macro's: the label needs the room. */
    ctrl_droplist(s, KT_KSET_TW_FUNKEYS, NO_SHORTCUT, 40, HELPCTX(kitty_kset_terminal),
                  kitty_kset_handler, KSET(KI_FUNKEYS));
    ctrl_text(s, KT_KSET_TW_FUNKEYS_NOTE, HELPCTX(kitty_kset_terminal));

    ctrl_settitle(b, KSET_PATH("Keys & Mouse/Shortcuts"), KT_KSET_SC_TITLE);
    s = ctrl_getset(b, KSET_PATH("Keys & Mouse/Shortcuts"), "switch", NULL);
    KSET_CHECKBOX(s, KT_KSET_SC_ENABLE, KI_SHORTCUTS, kitty_kset_shortcuts);
    /* The switch decides whether keys fire; the editor below works either
     * way, its edits go to the file. */
    scb_panel_shortcut_editor(b, KSET_PATH("Keys & Mouse/Shortcuts"));

    /* ---- Automation ---- */
    ctrl_settitle(b, KSET_PATH("Automation"), KT_KSET_AU_TITLE);
    s = ctrl_getset(b, KSET_PATH("Automation"), "pacing", KT_KSET_AU_PACING);
    KSET_NUMBER(s, KT_KSET_AU_INITDELAY, KI_INITDELAY, kitty_kset_automation);
    KSET_NUMBER(s, KT_KSET_AU_BCDELAY, KI_BCDELAY, kitty_kset_automation);
    KSET_NUMBER(s, KT_KSET_AU_INTERNALDELAY, KI_INTERNALDELAY, kitty_kset_automation);
    KSET_NUMBER(s, KT_KSET_AU_COMMANDDELAY, KI_COMMANDDELAY, kitty_kset_automation);
    s = ctrl_getset(b, KSET_PATH("Automation"), "scripts", KT_KSET_AU_SCRIPTS);
    m = KSET_MASTER_CHECKBOX(s, KT_KSET_AU_SCRIPTMODE, KI_SCRIPTMODE, kitty_kset_automation);
    m->context2 = P(KSET_TEXTBOX(s, KT_KSET_AU_SCRIPTFILTER, KI_SCRIPTFILEFILTER, kitty_kset_automation));
    ctrl_text(s, KT_KSET_AU_SCRIPTFILTER_NOTE, HELPCTX(kitty_kset_automation));
    /* The broadcast group (master switch, group key) and the send console
     * are the Automation > Broadcast leaf now; the tracing switch went to
     * Application > Security (it traces more than the automation). */
    kbc_leaf(b);
    /* Automation > Script bridge: the level of kitty_scriptbridge.c. Which
     * sessions accept it is their own setting (Session > Scripting). */
    ctrl_settitle(b, KSET_PATH("Automation/Script bridge"), KT_KSET_SB_TITLE);
    s = ctrl_getset(b, KSET_PATH("Automation/Script bridge"), "scriptbridge", KT_KSET_SB_GROUP);
    KSET_DROPLIST(s, KT_KSET_SB_LEVEL, KI_SCRIPTBRIDGE, kitty_kset_scriptbridge);
    ctrl_text(s, KT_KSET_SB_NOTE, HELPCTX(kitty_kset_scriptbridge));
    ctrl_text(s, KT_KSET_SB_NOTE_PROMPT, HELPCTX(kitty_kset_scriptbridge));
    ctrl_text(s, KT_KSET_SB_NOTE_BOUNDARY, HELPCTX(kitty_kset_scriptbridge));
    s = ctrl_getset(b, KSET_PATH("Automation/Script bridge"), "sbkey", KT_KSET_SB_KEY);
    ctrl_text(s, KT_KSET_SB_KEY_LABEL, HELPCTX(kitty_kset_scriptbridge));
    ctrl_columns(s, 3, 60, 20, 20);
    {
        dlgcontrol *kc;
        kc = ctrl_editbox(s, NULL, NO_SHORTCUT, 100, HELPCTX(kitty_kset_scriptbridge),
                          ksbk_box_handler, P(NULL), ED_STR);
        kc->column = 0;
        ksbk.keybox = kc;
        kc = ctrl_pushbutton(s, KT_LOGGING_COPY, NO_SHORTCUT, HELPCTX(kitty_kset_scriptbridge),
                             ksbk_copy_handler, P(NULL));
        kc->column = 1;
        kc = ctrl_pushbutton(s, KT_KSET_SB_NEWKEY, NO_SHORTCUT, HELPCTX(kitty_kset_scriptbridge),
                             ksbk_new_handler, P(NULL));
        kc->column = 2;
    }
    ctrl_columns(s, 1, 100);
    /* built with the longer wording: the line's height is fixed here */
    ksbk.keyprov = ctrl_text(s, KT_KSET_SB_KEY_SET, HELPCTX(kitty_kset_scriptbridge));

    /* ---- Terminal: the title bar and the feature switches of the terminal
     * window, with Font Fallback and Printing as leaves of their own. The
     * shared position and the icon library stay on Appearance (ctrl_getset
     * appends to that panel wherever it is called from). Groups appear in
     * the order they are first created, so Title bar comes first here. ---- */
    ctrl_settitle(b, KSET_PATH("Terminal"), KT_KSET_WD_TITLE);
    s = ctrl_getset(b, KSET_PATH("Terminal"), "titlebar", KT_KSET_WD_TITLEBAR);
    /* The help follows the panel the group sits on: F1 opens the Terminal
     * panel's page, not the Appearance one. */
    KSET_CHECKBOX(s, KT_KSET_WD_WINTITLE, KI_WINTITLE, kitty_kset_window);
    ctrl_text(s, KT_KSET_WD_WINTITLE_NOTE, HELPCTX(kitty_kset_window));
    KSET_NUMBER(s, KT_KSET_WD_NOTICESECS, KI_NOTICESECONDS, kitty_kset_window);
    KSET_CHECKBOX(s, KT_KSET_WD_PSOVERLAY, KI_PSOVERLAY, kitty_kset_window);
    ctrl_text(s, KT_KSET_WD_PSOVERLAY_NOTE, HELPCTX(kitty_kset_window));
    KSET_CHECKBOX(s, KT_KSET_WD_SIZE, KI_SIZE, kitty_kset_window);
    KSET_CHECKBOX(s, KT_KSET_WD_WINROLL, KI_WINROLL, kitty_kset_window);
    /* The shared terminal-window position, after Colours on Appearance.
     * Read-only, plus Reset. */
    {
        char lines[2][256];
        int i;
        s = ctrl_getset(b, KSET_PATH("Appearance"), "sharedpos", KT_KSET_WD_SHAREDPOS);
        ksharedpos_text(lines);
        for (i = 0; i < 2; i++)
            ksharedpos_lines[i] = ctrl_text(s, lines[i], HELPCTX(kitty_appearance));
        ctrl_pushbutton(s, KT_KSET_WD_SHAREDPOS_RESET, NO_SHORTCUT,
                        HELPCTX(kitty_appearance), kitty_sharedpos_reset_handler, I(0));
    }
    s = ctrl_getset(b, KSET_PATH("Terminal"), "features", KT_KSET_WD_FEATURES);
    KSET_CHECKBOX(s, KT_KSET_WD_CTRLTAB, KI_CTRLTAB, kitty_kset_window);
    KSET_CHECKBOX(s, KT_KSET_WD_TRANSPARENCY, KI_TRANSPARENCY, kitty_kset_window);
    m = KSET_MASTER_CHECKBOX(s, KT_KSET_WD_BGIMAGE, KI_BGIMAGE, kitty_kset_window);
    KSET_CHECKBOX(s, KT_KSET_TW_HYPERLINK, KI_HYPERLINK, kitty_kset_window);
    m->context2 = P(KSET_NUMBER(s, KT_KSET_WD_SLIDEDELAY, KI_SLIDEDELAY, kitty_kset_window));
    KSET_CHECKBOX(s, KT_KSET_WD_SHRINK, KI_SHRINKBITMAP, kitty_kset_window);
    /* [KiTTY] sendtermenv: COLORTERM / TERM_PROGRAM for new connections */
    KSET_CHECKBOX(s, KT_KSET_WD_SENDTERMENV, KI_SENDTERMENV, kitty_kset_window);
    /* [KiTTY] traymode: the label above a full-width list - the entries are
     * too long for the half-width droplist beside a label. */
    ctrl_droplist(s, KT_KSET_WD_TRAYMODE, NO_SHORTCUT, 100, HELPCTX(kitty_kset_window),
                  kitty_kset_handler, KSET(KI_TRAYMODE));
    /* Not a feature: the library the per-session icon numbers index into
     * (kitty_startup.c loads it at startup, kitty++.icl or the exe when unset). */
    s = ctrl_getset(b, KSET_PATH("Appearance"), "icons", KT_KSET_WD_ICONS);
    KSET_FILESEL(s, KT_KSET_WD_ICONFILE, KT_KSET_WD_ICONFILE_SELECT, KI_ICONFILE, kitty_appearance);
    ctrl_text(s, KT_KSET_WD_ICONFILE_NOTE, HELPCTX(kitty_appearance));
    KSET_CHECKBOX(s, KT_KSET_WD_SESSIONICONS, KI_SESSIONICONS, kitty_appearance);

    /* Terminal > Renderer, the first leaf under Terminal: how the window is
     * drawn. In Bugs: what a Direct2D window does after a display mode or
     * work area change (hknet/KiTTY#88: a compositor that keeps the picture
     * at the wrong place). The repair list has its label above it: the
     * entries are too long for the half-width droplist beside a label. */
    ctrl_settitle(b, KSET_PATH("Terminal/Renderer"), KT_KSET_WD_RENDERER_TITLE);
    s = ctrl_getset(b, KSET_PATH("Terminal/Renderer"), "renderer", KT_KSET_WD_RENDERER_GROUP);
    KSET_DROPLIST(s, KT_KSET_WD_RENDERER, KI_RENDERER, kitty_kset_renderer);
    KSET_CHECKBOX(s, KT_KSET_WD_D2DGDIFONT, KI_D2DGDIFONT, kitty_kset_renderer);
    KSET_DROPLIST(s, KT_KSET_WD_FRAMEPACE, KI_FRAMEPACE, kitty_kset_renderer);
    ctrl_text(s, KT_KSET_WD_RENDERER_NOTE, HELPCTX(kitty_kset_renderer));
    s = ctrl_getset(b, KSET_PATH("Terminal/Renderer"), "bugs", KT_KSET_WD_BUGS);
    ctrl_droplist(s, KT_KSET_WD_DISPREPAIR, NO_SHORTCUT, 100, HELPCTX(kitty_kset_renderer),
                  kitty_kset_handler, KSET(KI_D2DDISPLAYREPAIR));
    ctrl_text(s, KT_KSET_WD_DISPREPAIR_NOTE, HELPCTX(kitty_kset_renderer));

    /* Terminal > Font Fallback: the master switch greys the list below it.
     * [FontFallback] is stored as every setting is: the registry (its own
     * subkey, kitty_settings_section_subkey) or kitty.ini. */
    ctrl_settitle(b, KSET_PATH("Terminal/Font Fallback"), KT_KSET_WD_FONTFB_TITLE);
    s = ctrl_getset(b, KSET_PATH("Terminal/Font Fallback"), "fontfb", KT_KSET_WD_FONTFB);
    m = KSET_MASTER_CHECKBOX(s, KT_KSET_WD_FONTFB_ACTIVE, KI_FONTFALLBACK_ACTIVE, kitty_kset_fontfb);
    m->context2 = P(KSET_TEXTBOX(s, KT_KSET_WD_FONTFB_LIST, KI_FONTFALLBACK_FALLBACK, kitty_kset_fontfb));
    ctrl_text(s, KT_KSET_WD_FONTFB_LIST_NOTE, HELPCTX(kitty_kset_fontfb));

    /* Terminal > Printing: the layout of KiTTY's own text printout ([Print],
     * its own registry subkey in registry mode). */
    ctrl_settitle(b, KSET_PATH("Terminal/Printing"), KT_KSET_WD_PRINTING_TITLE);
    s = ctrl_getset(b, KSET_PATH("Terminal/Printing"), "printing", KT_KSET_WD_PRINTING);
    KSET_NUMBER(s, KT_KSET_WD_PRINT_PITCH, KI_PRINT_HEIGHT, kitty_kset_printing);
    KSET_NUMBER(s, KT_KSET_WD_PRINT_LINES, KI_PRINT_MAXLINE, kitty_kset_printing);
    KSET_NUMBER(s, KT_KSET_WD_PRINT_CHARS, KI_PRINT_MAXCHAR, kitty_kset_printing);

    /* ---- Connection & reconnect ---- */
    ctrl_settitle(b, KSET_PATH("Reconnect & Prompts"), KT_KSET_CN_TITLE);
    s = ctrl_getset(b, KSET_PATH("Reconnect & Prompts"), "reconnect", KT_KSET_CN_RECONNECT);
    m = KSET_MASTER_CHECKBOX(s, KT_KSET_CN_AUTORECONNECT, KI_AUTORECONNECT, kitty_kset_connection);
    ctrl_text(s, KT_KSET_CN_AUTORECONNECT_NOTE, HELPCTX(kitty_kset_connection));
    m->context2 = P(KSET_NUMBER(s, KT_KSET_CN_DELAY, KI_RECONNECTDELAY, kitty_kset_connection));
    KSET_NUMBER(s, KT_KSET_CN_MAXDELAY, KI_RECONNECTMAXDELAY, kitty_kset_connection);
    KSET_NUMBER(s, KT_KSET_CN_BACKOFF, KI_RECONNECTBACKOFF, kitty_kset_connection);
    /* hknet/KiTTY#66: what follows a failed reconnect attempt, by condition
     * (kitty/kitty_reconnect.c holds the table and its defaults) */
    ctrl_text(s, KT_RC_WHEN, HELPCTX(kitty_reconnect_rules));
    KSET_DROPLIST(s, KT_RC_COND_DNS,         KI_RECONNECT_DNS,         kitty_reconnect_rules);
    KSET_DROPLIST(s, KT_RC_COND_TCP,         KI_RECONNECT_TCP,         kitty_reconnect_rules);
    KSET_DROPLIST(s, KT_RC_COND_PRELOGIN,    KI_RECONNECT_PRELOGIN,    kitty_reconnect_rules);
    KSET_DROPLIST(s, KT_RC_COND_AGENTLOCKED, KI_RECONNECT_AGENTLOCKED, kitty_reconnect_rules);
    KSET_DROPLIST(s, KT_RC_COND_PROMPT,      KI_RECONNECT_PROMPT,      kitty_reconnect_rules);
    KSET_DROPLIST(s, KT_RC_COND_NOKEY,       KI_RECONNECT_NOKEY,       kitty_reconnect_rules);
    KSET_DROPLIST(s, KT_RC_COND_LOGINCLOSED, KI_RECONNECT_LOGINCLOSED, kitty_reconnect_rules);
    KSET_DROPLIST(s, KT_RC_COND_REFUSED,     KI_RECONNECT_REFUSED,     kitty_reconnect_rules);
    KSET_DROPLIST(s, KT_RC_COND_OTHER,       KI_RECONNECT_OTHER,       kitty_reconnect_rules);
    s = ctrl_getset(b, KSET_PATH("Reconnect & Prompts"), "confirm", KT_KSET_CN_CONFIRM);
    KSET_CHECKBOX(s, KT_KSET_CN_MODALERRORS, KI_MODALERRORS, kitty_kset_connection);
    KSET_DROPLIST(s, KT_KSET_CN_NEWKEY, KI_MODALNEWHOSTKEYCONFIRMATION, kitty_kset_connection);
    KSET_DROPLIST(s, KT_KSET_CN_CHANGEDKEY, KI_MODALCHANGEDHOSTKEYCONFIRMATION, kitty_kset_connection);
    KSET_DROPLIST(s, KT_KSET_CN_WEAKKEY, KI_MODALWEAKKEYCONFIRMATION, kitty_kset_connection);

    /* ---- Named Proxies > Proxy-Forwards: the jump-host chain limit is a
     * named-proxy matter, so it lives under that panel ---- */
    ctrl_settitle(b, "Application/Named Proxies/Proxy-Forwards", KT_PXFWD_TITLE);
    s = ctrl_getset(b, "Application/Named Proxies/Proxy-Forwards", "chains", KT_PXFWD_CHAINS);
    KSET_NUMBER(s, KT_KSET_CN_CHAINMAX, KI_PROXYCHAINMAX, kitty_proxy_forwards);
    ctrl_text(s, KT_PXFWD_NOTE, HELPCTX(kitty_proxy_forwards));

    /* ---- Transfers & Tools: the helper programs, with WinSCP and ZModem
     * as leaves of their own (they were "External tools") ---- */
    ctrl_settitle(b, KSET_PATH("Transfers & Tools"), KT_KSET_TT_TITLE);
    s = ctrl_getset(b, KSET_PATH("Transfers & Tools"), "kscp", KT_KSET_TT_KSCP);
    KSET_FILESEL(s, KT_KSET_TT_PSCPPATH, KT_KSET_TT_PSCPPATH_SELECT, KI_PSCPPATH, kitty_helper_paths);
    ctrl_text(s, KT_KSET_TT_PSCPPATH_NOTE, HELPCTX(kitty_helper_paths));
    /* What the search found at this start, so a blank field still shows
     * the reader which binary is in use. */
    {
        char *stored = ReadParameterDup(INIT_SECTION, KI_PSCPPATH);
        if (!stored[0]) {
            /* the found path whole: the line was cut at 1400 bytes */
            char *found = dupprintf(KT_KSET_TT_PSCPPATH_FOUND,
                     PSCPPath && PSCPPath[0] ? PSCPPath : KT_KSET_TT_PSCPPATH_NONE);
            ctrl_text(s, found, HELPCTX(kitty_helper_paths));
            sfree(found);
        }
        sfree(stored);
    }
    KSET_TEXTBOX(s, KT_KSET_TT_PSCPPORT, KI_PSCPPORT, kitty_helper_paths);
    {
        /* The download folder is local: a folder picker beside it. The
         * button's context is the box it fills. */
        kitty_controls_set_dir_picker(kitty_pick_dir_dup);   /* the row's Locate... */
        ctrl_filesel(s, KT_KSET_TT_DOWNLOADDIR, NO_SHORTCUT, FILTER_FOLDERS,
                     false, NULL, HELPCTX(kitty_helper_paths),
                     kitty_kset_handler, KSET(KI_DOWNLOADDIR));
        ctrl_text(s, KT_KSET_TT_DOWNLOADDIR_NOTE, HELPCTX(kitty_helper_paths));
        /* The upload folder is local as well: where Send File opens and
         * where a name the far end requests to read (kitten transfer) is
         * looked up. Never the remote target of an upload. */
        ctrl_filesel(s, KT_KSET_TT_UPLOADDIR, NO_SHORTCUT, FILTER_FOLDERS,
                     false, NULL, HELPCTX(kitty_helper_paths),
                     kitty_kset_handler, KSET(KI_UPLOADDIR));
        ctrl_text(s, KT_KSET_TT_UPLOADDIR_NOTE, HELPCTX(kitty_helper_paths));
    }
    KSET_CHECKBOX(s, KT_KSET_TT_NOTIFY, KI_TRANSFERNOTIFICATION, kitty_helper_paths);

    /* The global defaults of the two kitten transfer limits; the session's
     * OSC 5113 (kitten transfer) group on Connection > File-Transfer-Settings overrides
     * them per session. */
    ctrl_settitle(b, KSET_PATH("Transfers & Tools/OSC 5113 (kitten)"), KT_KSET_KITTEN_TITLE);
    s = ctrl_getset(b, KSET_PATH("Transfers & Tools/OSC 5113 (kitten)"), "defaults", KT_KSET_KITTEN_DEFAULTS);
    KSET_NUMBER(s, KT_TRANSFERS_MAX_MB, KI_TRANSFERMAXMB, kitty_kset_kitten);
    ctrl_text(s, KT_KSET_KITTEN_MAX_NOTE, HELPCTX(kitty_kset_kitten));
    KSET_CHECKBOX(s, KT_TRANSFERS_FULL_PATH, KI_TRANSFERFULLPATH, kitty_kset_kitten);
    ctrl_text(s, KT_KSET_KITTEN_NOTE, HELPCTX(kitty_kset_kitten));

    ctrl_settitle(b, KSET_PATH("Transfers & Tools/WinSCP"), KT_WINSCP_WINSCP);
    s = ctrl_getset(b, KSET_PATH("Transfers & Tools/WinSCP"), "path", KT_WINSCP_EXECUTABLE);
    ctrl_filesel(s, KT_WINSCP_WINSCP_EXECUTABLE, NO_SHORTCUT,
                 FILTER_ALL_FILES, false, KT_WINSCP_SELECT_WINSCP_EXECUTABLE,
                 HELPCTX(kitty_helper_paths), kitty_toolpath_handler, P(KI_WINSCPPATH));
    /* kitty_helper_paths = "The Transfers & Tools panel", which describes the
     * helper programs; kitty_winscp is the KSCP panel's topic. */
    ctrl_text(s, KT_WINSCP_THE_OTHER_WINSCP_SETTINGS_BELONG, HELPCTX(kitty_helper_paths));

    ctrl_settitle(b, KSET_PATH("Transfers & Tools/FileZilla"), KT_FZ_FILEZILLA);
    s = ctrl_getset(b, KSET_PATH("Transfers & Tools/FileZilla"), "path", KT_WINSCP_EXECUTABLE);
    ctrl_filesel(s, KT_FZ_EXECUTABLE, NO_SHORTCUT,
                 FILTER_ALL_FILES, false, KT_FZ_SELECT_EXECUTABLE,
                 HELPCTX(kitty_helper_paths), kitty_toolpath_handler, P(KI_FILEZILLAPATH));
    ctrl_text(s, KT_FZ_THE_OTHER_SETTINGS_BELONG, HELPCTX(kitty_helper_paths));

    ctrl_settitle(b, KSET_PATH("Transfers & Tools/ZModem"), KT_ZMODEM_ZMODEM);
    /* The installation-wide switch ([KiTTY] zmodem) sits on this leaf, which
     * is always built. A session's ZModem panel is not built with the switch
     * off and points here instead. */
    s = ctrl_getset(b, KSET_PATH("Transfers & Tools/ZModem"), "global", NULL);
    ctrl_checkbox(s, KT_ZMODEM_GLOBAL_ENABLE, NO_SHORTCUT,
                  HELPCTX(kitty_helper_paths), kitty_kset_handler,
                  P((void *)kset_find(KI_ZMODEM)));
    s = ctrl_getset(b, KSET_PATH("Transfers & Tools/ZModem"), "cmds", KT_EXTERNAL_TOOLS_HELPER_PROGRAMS);
    ctrl_filesel(s, KT_ZMODEM_RECEIVE_COMMAND_RZ_2, NO_SHORTCUT,
                 FILTER_ALL_FILES, false,
                 KT_ZMODEM_SELECT_COMMAND_TO_RECEIVE_ZMODEM,
                 HELPCTX(kitty_helper_paths), kitty_toolpath_handler, P(KI_RZCOMMAND));
    ctrl_filesel(s, KT_ZMODEM_SEND_COMMAND_SZ_2, NO_SHORTCUT,
                 FILTER_ALL_FILES, false,
                 KT_ZMODEM_SELECT_COMMAND_TO_SEND_ZMODEM,
                 HELPCTX(kitty_helper_paths), kitty_toolpath_handler, P(KI_SZCOMMAND));
    /* Two lines, two controls: the panel machinery takes no newline. */
    ctrl_text(s, KT_ZMODEM_NOTE_OPTIONS, HELPCTX(kitty_helper_paths));
    ctrl_text(s, KT_ZMODEM_NOTE_RECEIVED, HELPCTX(kitty_helper_paths));

    /* ---- Launcher ---- */
    ctrl_settitle(b, KSET_PATH("Launcher"), KT_KSET_LA_TITLE);
    s = ctrl_getset(b, KSET_PATH("Launcher"), "intro", NULL);
    ctrl_text(s, KT_KSET_LA_READ_AT_START, HELPCTX(kitty_kset_launcher));
    s = ctrl_getset(b, KSET_PATH("Launcher"), "menu", KT_KSET_LA_MENU);
    KSET_CHECKBOX(s, KT_KSET_LA_RELOAD, KI_LAUNCHER_RELOAD, kitty_kset_launcher_menu);
    KSET_CHECKBOX(s, KT_KSET_LA_TRAY_QUICKSERIAL, KI_LAUNCHER_TRAYQUICKSERIAL,
                  kitty_kset_launcher_menu);
    KSET_DROPLIST(s, KT_KSET_LA_SECOND, KI_LAUNCHER_ALREADYRUNCHECK, kitty_kset_launcher);
    KSET_DROPLIST(s, KT_KSET_LA_DBLCLICK, KI_LAUNCHER_DBLCLICK, kitty_kset_launcher);
#ifdef MOD_LAUNCHER
    {
        /* the global hotkey under the double-click choice it carries out,
         * its Apply beside it. The field starts on the drop lists' column:
         * KSET_DROPLIST's 55% leaves the label 45%, and column 1 of 45/35/20
         * starts at that same 45% by the same arithmetic (windows/controls.c),
         * at any width - an edit's own share of a narrower column rounds
         * differently and missed it. The label is a text of its own on the
         * row; the panel's row pass centres it on the field. */
        dlgcontrol *c;
        ctrl_columns(s, 3, 45, 35, 20);
        c = ctrl_text(s, KT_KSET_LA_GLOBALHOTKEY, HELPCTX(kitty_kset_launcher));
        c->column = 0;
        kla_hotkey_edit = ctrl_editbox(s, NULL, NO_SHORTCUT, 100,
                                       HELPCTX(kitty_kset_launcher), kitty_kset_handler,
                                       KSET(KI_LAUNCHER_GLOBALHOTKEY), ED_STR);
        kla_hotkey_edit->column = 1;
        c = ctrl_pushbutton(s, KT_KSET_LA_GLOBALHOTKEY_APPLY, NO_SHORTCUT,
                            HELPCTX(kitty_kset_launcher),
                            kitty_launcher_globalkey_apply_handler, P(NULL));
        c->column = 2;
        c->align_next_to = kla_hotkey_edit;
        ctrl_columns(s, 1, 100);
    }
#endif
    {
        /* the field, then its unit beside it ("ends: [ 3 ] s"), centred on
         * the field by the framework (align_next_to) */
        dlgcontrol *num, *unit;
        ctrl_columns(s, 2, 94, 6);
        num = ctrl_editbox(s, KT_KSET_LA_UNHIDE, NO_SHORTCUT, 11,
                           HELPCTX(kitty_kset_launcher), kitty_kset_handler,
                           KSET(KI_LAUNCHER_UNHIDEAFTER), ED_STR);
        num->column = 0;
        unit = ctrl_text(s, KT_KSET_UNIT_SECONDS, HELPCTX(kitty_kset_launcher));
        unit->column = 1;
        unit->align_next_to = num;
        ctrl_columns(s, 1, 100);
    }
    ctrl_text(s, KT_KSET_LA_UNHIDE_NEVER, HELPCTX(kitty_kset_launcher));
    s = ctrl_getset(b, KSET_PATH("Launcher"), "workplace", KT_KSET_LA_WORKPLACE);
    KSET_CHECKBOX(s, KT_KSET_LA_EXITWITH, KI_LAUNCHER_EXITWITHWORKPLACE, kitty_kset_launcher);
    KSET_NUMBER(s, KT_KSET_LA_NOTICE, KI_LAUNCHER_NOTICESECONDS, kitty_kset_launcher);
#ifdef MOD_LAUNCHER
    /* The last group, the button across the whole panel (no ctrl_columns: a
     * full-content-width push button stretches with the box, windows/controls.c). */
    s = ctrl_getset(b, KSET_PATH("Launcher"), "start", KT_KSET_LA_START);
    ctrl_checkbox(s, KT_KSET_LA_START_AT_LOGIN, NO_SHORTCUT,
                  HELPCTX(kitty_kset_launcher), kitty_launcher_autostart_handler, P(NULL));
    kla_start_btn = ctrl_pushbutton(s, KT_KSET_LA_START_NOW, NO_SHORTCUT,
                                    HELPCTX(kitty_kset_launcher),
                                    kitty_launcher_startnow_handler, P(NULL));
#endif
    /* [Launcher] classname is deliberately NOT shown: it exists only to keep
     * two installations' launchers from taking each other for "already
     * running", is set by hand in kitty.ini for that one purpose, and a
     * line reporting it carried no information. The help explains it. */

    /* ---- System: the Windows shell integration ---- */
    {
        char lines[5][256];
        dlgcontrol *bc;
        int i;
        kitty_shell_integration_state(lines);
        ctrl_settitle(b, KSET_PATH("System"), KT_SYSTEM_TITLE);
        s = ctrl_getset(b, KSET_PATH("System"), "state", KT_SYSTEM_STATE_GROUP);
        for (i = 0; i < 5; i++)
            ksys_lines[i] = ctrl_text(s, lines[i], HELPCTX(kitty_system));
        s = ctrl_getset(b, KSET_PATH("System"), "register", KT_SYSTEM_REGISTER_GROUP);
        ctrl_text(s, KT_SYSTEM_NOTE, HELPCTX(kitty_system));
        /* One full-width button per action, each under the line that
         * describes it: two side by side were too narrow for their words,
         * and did not show how they differed. */
        ctrl_text(s, KT_SYSTEM_REGISTER_LINE, HELPCTX(kitty_system));
        bc = ctrl_pushbutton(s, KT_SYSTEM_REGISTER, NO_SHORTCUT,
                             HELPCTX(kitty_system), kitty_system_handler, I(0));
        ctrl_text(s, KT_SYSTEM_TAKEOVER_LINE, HELPCTX(kitty_system));
        bc = ctrl_pushbutton(s, KT_SYSTEM_TAKEOVER, NO_SHORTCUT,
                             HELPCTX(kitty_system), kitty_system_handler, I(1));
        ctrl_text(s, KT_SYSTEM_UNREGISTER_LINE, HELPCTX(kitty_system));
        bc = ctrl_pushbutton(s, KT_SYSTEM_UNREGISTER, NO_SHORTCUT,
                             HELPCTX(kitty_system), kitty_system_handler, I(2));
        (void)bc;
        /* The command-line tools reachable from any shell: this folder on
         * the user's PATH. The box shows the registry's state, not a
         * setting of ours (kitty_userpath.c). */
        s = ctrl_getset(b, KSET_PATH("System"), "path", KT_SYSTEM_PATH_GROUP);
        ctrl_checkbox(s, KT_SYSTEM_PATH_CHECK, NO_SHORTCUT, HELPCTX(kitty_system),
                      kitty_syspath_handler, P(NULL));
        ctrl_text(s, kitty_userpath_on_machine_path() ? KT_SYSTEM_PATH_MACHINE
                                                       : KT_SYSTEM_PATH_NOTE,
                  HELPCTX(kitty_system));
        /* The installer's entry points, for a copy from the ZIP. */
        s = ctrl_getset(b, KSET_PATH("System"), "shortcuts", KT_SYSTEM_SC_GROUP);
        if (kitty_exe_from_msi()) {
            /* the installer made them and removes them: no second set */
            ctrl_text(s, KT_SYSTEM_SC_MSI, HELPCTX(kitty_system));
        } else {
            ctrl_text(s, KT_SYSTEM_SC_LINE, HELPCTX(kitty_system));
            ctrl_columns(s, 2, 50, 50);
            bc = ctrl_pushbutton(s, KT_SYSTEM_SC_STARTMENU, NO_SHORTCUT,
                                 HELPCTX(kitty_system), kitty_sysshortcuts_handler, I(0));
            bc->column = 0;
            bc = ctrl_pushbutton(s, KT_SYSTEM_SC_DESKTOP, NO_SHORTCUT,
                                 HELPCTX(kitty_system), kitty_sysshortcuts_handler, I(1));
            bc->column = 1;
            ctrl_columns(s, 1, 100);
        }
    }

    /* ---- System > Session Integration: what an ssh:// or telnet:// link
     * opens (kitty_urlsession.c; the match rule is in the help) ---- */
    ctrl_settitle(b, KSET_PATH("System/Session Integration"), KT_URLSESS_TITLE);
    s = ctrl_getset(b, KSET_PATH("System/Session Integration"), "links", NULL);
    ctrl_text(s, KT_URLSESS_NOTE, HELPCTX(kitty_urlsessions));
    KSET_DROPLIST(s, KT_URLSESS_OPEN, KI_URLSESSIONS, kitty_urlsessions);
    KSET_CHECKBOX(s, KT_URLSESS_OFFER, KI_OFFERSESSION, kitty_urlsessions);
}

/* ---- Storage & Backup > KiTTY.ini ------------------------------------- */

/* The file the view is showing, "" when there is none. */
static const char *iniview_path(const struct iniview_data *iv)
{
    return iv->showing ? iv->example_path : iv->ini_path;
}

/* Is this line's key one whose value must not be shown? A user may put a
 * secret into kitty.ini by hand, and a screenshot of this panel must be safe
 * to share. Comment lines (the example is all comments) are shown as they
 * are; only a live "key=value" is masked - and only when the key ENDS with
 * the word: "passphrasecacheseconds" is a number and
 * "PortablePasswordProtection" a mode, and a substring test hid both. */
static bool iniview_key_is_secret(const char *line, size_t keylen)
{
    static const char *const words[] = { "password", "passphrase", "secret", "token" };
    char key[128];
    size_t i, w;
    while (keylen > 0 && (line[keylen - 1] == ' ' || line[keylen - 1] == '\t'))
        keylen--;                      /* "key = value" spacing */
    if (keylen == 0 || keylen >= sizeof(key))
        return false;
    for (i = 0; i < keylen; i++)
        key[i] = (char)tolower((unsigned char)line[i]);
    key[keylen] = '\0';
    for (w = 0; w < lenof(words); w++) {
        size_t wl = strlen(words[w]);
        if (keylen >= wl && !strcmp(key + keylen - wl, words[w]))
            return true;
    }
    return false;
}

/* The file's text for the edit box: CRLF line ends (a LF-only file shows as
 * one line otherwise), secrets masked. Caller frees. */
static char *iniview_read(const char *path, FILETIME *written, bool *ok)
{
    WIN32_FILE_ATTRIBUTE_DATA fad;
    FILE *fp;
    long len;
    char *raw, *p, *end;
    strbuf *out;

    *ok = false;
    memset(written, 0, sizeof(*written));
    if (!path || !path[0])
        return dupstr(KT_INIVIEW_NO_FILE);
    if (GetFileAttributesExA(path, GetFileExInfoStandard, &fad))
        *written = fad.ftLastWriteTime;
    fp = fopen(path, "rb");
    if (!fp)
        return dupstr(KT_INIVIEW_NOT_FOUND);
    fseek(fp, 0, SEEK_END);
    len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (len < 0) len = 0;
    raw = snewn((size_t)len + 1, char);
    len = (long)fread(raw, 1, (size_t)len, fp);
    fclose(fp);
    raw[len] = '\0';
    *ok = true;

    out = strbuf_new();
    p = raw;
    while (*p) {
        end = strchr(p, '\n');
        size_t n = end ? (size_t)(end - p) : strlen(p);
        size_t body = n;
        const char *eq;
        if (body && p[body - 1] == '\r')
            body--;
        eq = memchr(p, '=', body);
        if (eq && p[0] != ';' && p[0] != '#' &&
            iniview_key_is_secret(p, (size_t)(eq - p))) {
            put_data(out, p, (size_t)(eq - p) + 1);
            put_dataz(out, KT_INIVIEW_MASK);
        } else {
            put_data(out, p, body);
        }
        put_datapl(out, PTRLEN_LITERAL("\r\n"));
        if (!end)
            break;
        p = end + 1;
    }
    smemclr(raw, (size_t)len);
    sfree(raw);
    return strbuf_to_str(out);
}

static void iniview_load(struct iniview_data *iv, dlgparam *dlg, bool keep_scroll)
{
    HWND h = kitty_cfg_ctrl_hwnd(iv->view);
    int first = 0;
    char *text;

    if (h && keep_scroll)
        first = (int)SendMessage(h, EM_GETFIRSTVISIBLELINE, 0, 0);
    text = iniview_read(iniview_path(iv), &iv->shown_write, &iv->shown_valid);
    dlg_editbox_set(iv->view, dlg, text);
    smemclr(text, strlen(text));
    sfree(text);
    if (h && keep_scroll && first > 0)
        SendMessage(h, EM_LINESCROLL, 0, first);
}

/* Once a second while the leaf is on screen: a changed last-write time
 * replaces the text, keeping the scroll position. A stat per second, no
 * change notification to own and close. */
void kitty_iniview_poll(dlgparam *dlg)
{
    struct iniview_data *iv = kitty_iniview_active;
    WIN32_FILE_ATTRIBUTE_DATA fad;
    const char *path;

    if (!iv || !iv->view || !dlg || !dlg_is_visible(iv->view, dlg))
        return;
    path = iniview_path(iv);
    if (!path[0])
        return;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fad)) {
        if (iv->shown_valid)              /* the file went away */
            iniview_load(iv, dlg, false);
        return;
    }
    if (!iv->shown_valid ||
        CompareFileTime(&fad.ftLastWriteTime, &iv->shown_write) != 0)
        iniview_load(iv, dlg, true);
}

static void kitty_iniview_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                  void *data, int event)
{
    struct iniview_data *iv = (struct iniview_data *)ctrl->context.p;

    if (ctrl == iv->show) {
        if (event == EVENT_REFRESH) {
            dlg_update_start(ctrl, dlg);
            dlg_listbox_clear(ctrl, dlg);
            dlg_listbox_addwithid(ctrl, dlg, KT_INIVIEW_SHOW_INI, 0);
            if (iv->example_path[0])
                dlg_listbox_addwithid(ctrl, dlg, KT_INIVIEW_SHOW_EXAMPLE, 1);
            dlg_listbox_select(ctrl, dlg, iv->showing);
            dlg_update_done(ctrl, dlg);
        } else if (event == EVENT_SELCHANGE) {
            int i = dlg_listbox_index(ctrl, dlg);
            iv->showing = (i > 0 && iv->example_path[0]) ? 1 : 0;
            iniview_load(iv, dlg, false);
        }
    } else if (ctrl == iv->view) {
        if (event == EVENT_REFRESH)
            iniview_load(iv, dlg, false);
        /* EVENT_VALCHANGE: the box is read-only; dlg_editbox_set fires it,
         * and there is nothing to store. */
    } else if (ctrl == iv->editbtn && event == EVENT_ACTION) {
        if (!iv->ini_path[0]) {
            MessageBoxA(kitty_cfg_modal_owner(), KT_INIVIEW_NO_FILE, KT_CAP_KITTY,
                        MB_OK | MB_ICONINFORMATION);
            return;
        }
        if (MessageBoxA(kitty_cfg_modal_owner(), KT_INIVIEW_EDIT_WARN, KT_CAP_KITTY,
                        MB_OKCANCEL | MB_ICONWARNING) != IDOK)
            return;
        /* The user's editor, never a write of our own. "edit" is the verb an
         * .ini file registers; "open" is the fallback for a machine that
         * has none. */
        if ((INT_PTR)ShellExecuteA(dlg->hwnd, "edit", iv->ini_path, NULL,
                                   NULL, SW_SHOWNORMAL) <= 32)
            ShellExecuteA(dlg->hwnd, "open", iv->ini_path, NULL, NULL,
                          SW_SHOWNORMAL);
    }
}

/* A copy of s in the box's memory: it lives and goes with the box. */
static char *iniview_box_str(struct controlbox *b, const char *s)
{
    char *p = (char *)ctrl_alloc(b, strlen(s) + 1);
    strcpy(p, s);
    return p;
}

/* The leaf itself. `ini` is GetKittyIniFile() as the caller has it. */
static void scb_panel_iniview(struct controlbox *b, const char *ini)
{
    static const char *const path =
        KCFG_PATH_INIVIEW;
    struct iniview_data *iv;
    struct controlset *s;
    dlgcontrol *c;
    char *line;

    iv = (struct iniview_data *)ctrl_alloc(b, sizeof(*iv));
    memset(iv, 0, sizeof(*iv));
    kitty_iniview_active = iv;
    /* both paths whole, in the box's own memory (freed with it) */
    iv->ini_path = iniview_box_str(b, (ini && ini[0]) ? ini : "");
    iv->example_path = iniview_box_str(b, "");
    /* The example ships beside the executable (MSI and ZIP alike). */
    {
        char *exe = kitty_module_dir_dup(NULL);
        if (exe) {
            char *ex = dupprintf("%s\\kitty.ini.example", exe);
            if (existfile(ex))
                iv->example_path = iniview_box_str(b, ex);
            sfree(ex);
            sfree(exe);
        }
    }

    ctrl_settitle(b, path, KT_INIVIEW_TITLE);
    s = ctrl_getset(b, path, "show", NULL);
    iv->show = ctrl_droplist(s, KT_INIVIEW_SHOW, NO_SHORTCUT, 60,
                             HELPCTX(kitty_ini_view), kitty_iniview_handler,
                             P(iv));
    /* One path line, the configuration file's: a full path wraps to two or
     * three rows at this font, and the panel has to fit the window's minimum
     * with the view still showing something. The example's place is shown by
     * its dropdown entry (it ships beside kitty.exe); its absence is stated
     * here, because then the dropdown has only one entry and no reason. */
    line = dupprintf(KT_INIVIEW_PATH_INI,
             iv->ini_path[0] ? iv->ini_path : KT_INIVIEW_NONE);
    ctrl_text(s, line, HELPCTX(kitty_ini_view));
    sfree(line);
    if (!iv->example_path[0])
        ctrl_text(s, KT_INIVIEW_NO_EXAMPLE, HELPCTX(kitty_ini_view));

    /* Four rows is the FLOOR: the fill hook grows the box to the window. */
    s = ctrl_getset(b, path, "view", NULL);
    iv->view = ctrl_editbox_multiline(s, NULL, NO_SHORTCUT, 4, true,
                                      HELPCTX(kitty_ini_view),
                                      kitty_iniview_handler, P(iv), P(NULL));
    ctrl_text(s, KT_INIVIEW_TAKES_EFFECT, HELPCTX(kitty_ini_view));
    ctrl_columns(s, 2, 70, 30);
    c = ctrl_pushbutton(s, KT_INIVIEW_EDIT, NO_SHORTCUT,
                        HELPCTX(kitty_ini_view), kitty_iniview_handler, P(iv));
    c->column = 1;
    iv->editbtn = c;
    ctrl_columns(s, 1, 100);
}

/* ---- Keys & Mouse > Shortcuts: the shortcut editor -------------------------
 *
 * Two header-row lists over the [Shortcuts] section of kitty.ini, on two
 * leaves: every table action with the key it has (an unassigned one shows
 * an empty Key cell) on Shortcuts, and the AutoText entries - the key
 * combinations that type a text - on its AutoText sub-leaf.
 * A click on a row puts its key into the capture field under the list;
 * Save writes the row back in the {CONTROL}{F4} syntax, Default puts the
 * built-in key back, Delete and New serve the AutoText list. Every write
 * goes to kitty.ini and is followed by InitShortcuts(), so the key is live
 * in every window of this process, then the lists are rebuilt.
 *
 * The capture field is a read-only edit subclassed for WM_KEYDOWN: the key
 * pressed is taken with the modifiers held (the key state, plus the
 * modifier keys seen as messages, so a posted sequence captures too) and
 * shown as ShortcutKeyText(); Backspace or Delete clears it. Tab and
 * Escape keep their dialog meaning, Alt+F4 closes the box: none of the
 * three can be captured. */

enum { SC_CTX_ALIST, SC_CTX_AKEY, SC_CTX_ASAVE, SC_CTX_ADEFAULT,
       SC_CTX_TLIST, SC_CTX_TKEY, SC_CTX_TTEXT, SC_CTX_TSAVE, SC_CTX_TDELETE,
       SC_CTX_TNEW };
enum { SC_SUBCLASS_ACTIONS = 7, SC_SUBCLASS_TEXTS = 8 };

/* One AutoText row: its key's name and its text as stored, both read whole */
struct sc_text { char *name; char *text; int code; };

struct sc_data {
    dlgparam *dlg;
    dlgcontrol *alist, *akey, *asave, *adefault, *anote;
    dlgcontrol *tlist, *tkey, *ttext, *tsave, *tdelete, *tnew, *tnote;
    int asel;                       /* the selected action, -1 = none */
    int acode;                      /* the key in its capture field */
    int asort_col; bool asort_desc;
    struct sc_text *texts; int ntexts;   /* sc_store: every remap of the list */
    int tsel;                       /* the selected AutoText row, -1 = none / New */
    int tcode;
    bool tediting;                  /* a row is selected, or New was pressed */
    int tsort_col; bool tsort_desc;
    /* modifier keys seen as key messages by a capture field */
    int mod_shift, mod_control, mod_alt, mod_altgr, mod_win;
};
static struct sc_data *kitty_sc_active;


dlgcontrol *kitty_sc_fill_ctrl(bool autotext)
{
    if (!kitty_sc_active) return NULL;
    return autotext ? kitty_sc_active->tlist : kitty_sc_active->alist;
}

static HWND sc_hwnd(dlgcontrol *ctrl)
{
    return ctrl ? kitty_cfg_ctrl_hwnd(ctrl) : NULL;
}

static void sc_enable(struct sc_data *sc, dlgcontrol *ctrl, bool on)
{
    if (ctrl && sc->dlg)
        kitty_wpmode_enable_ctrl(ctrl, sc->dlg, on);
}

static void sc_report(const char *text)
{
    kitty_info_box(kitty_cfg_modal_owner(), KT_KSET_TITLE, text, NULL);
}

/* Is there a kitty.ini a write can land in? Reports why not otherwise. */
static bool sc_can_write(void)
{
    const char *ini = GetKittyIniFile();
    if (!ini || !ini[0]) { sc_report(KT_KSET_SC_NO_INI); return false; }
    if (kitty_inifile_noconf_blocks()) { sc_report(KT_KSET_STORAGE_NOCONF); return false; }
    if (GetReadOnlyFlag()) { sc_report(KT_KSET_SC_READONLY); return false; }
    return true;
}

/* The key text of a code, or the ini spelling when the code has no name
 * (a numeric AutoText key): the row must show something. */
static void sc_key_text(int code, const char *fallback, char *buf, size_t size)
{
    if (!ShortcutKeyText(code, buf, size))
        snprintf(buf, size, "%s", fallback ? fallback : "");
}

/* The collision rule, both lists, both buttons: a code is refused when
 * another action holds it, an AutoText key holds it (other than the row
 * being edited), KiTTY keeps it, or it is Alt+F4. True = refused, and the
 * message has been shown. */
static bool sc_collides(struct sc_data *sc, int code, int skip_action, int skip_text)
{
    char key[64], msg[256];
    int i;
    if (!code) return false;
    sc_key_text(code, NULL, key, sizeof(key));
    if (ShortcutKeyReserved(code) == 2) { sc_report(KT_KSET_SC_ALTF4); return true; }
    if (ShortcutKeyReserved(code) == 1) {
        snprintf(msg, sizeof(msg), KT_KSET_SC_RESERVED, key); sc_report(msg); return true;
    }
    for (i = 0; i < ShortcutActionCount(); i++)
        if (i != skip_action && ShortcutActionValue(i) == code) {
            snprintf(msg, sizeof(msg), KT_KSET_SC_USED_BY_ACTION, key, ShortcutActionName(i));
            sc_report(msg); return true;
        }
    for (i = 0; i < sc->ntexts; i++)
        if (i != skip_text && sc->texts[i].code == code) {
            snprintf(msg, sizeof(msg), KT_KSET_SC_USED_BY_TEXT, key); sc_report(msg); return true;
        }
    return false;
}

/* ---- the actions list ---- */

static struct sc_data *sc_sort_sc;
static int sc_cmp_action(const void *av, const void *bv)
{
    int a = *(const int *)av, b = *(const int *)bv, c = 0;
    if (sc_sort_sc->asort_col == 1) {
        char ka[64], kb[64];
        sc_key_text(ShortcutActionValue(a), NULL, ka, sizeof(ka));
        sc_key_text(ShortcutActionValue(b), NULL, kb, sizeof(kb));
        c = stricmp(ka, kb);
    }
    if (!c) c = stricmp(ShortcutActionName(a), ShortcutActionName(b));
    return sc_sort_sc->asort_desc ? -c : c;
}

/* One fill for both lists: the entries' indexes sorted by cmp, the header
 * row, one two-column row per entry with its index as the row id, and the
 * selected entry selected again. row() writes the two cells of entry i. */
typedef void (*sc_row_fn)(struct sc_data *sc, int i, char *left, size_t lsize,
                          char *right, size_t rsize);
static void sc_fill_list(struct sc_data *sc, dlgcontrol *list, int n, int sel,
                         const char *head, int (*cmp)(const void *, const void *),
                         sc_row_fn row)
{
    int i, *order;
    if (!sc->dlg) return;
    order = snewn(n + 1, int);
    for (i = 0; i < n; i++) order[i] = i;
    sc_sort_sc = sc;
    qsort(order, n, sizeof(int), cmp);
    dlg_update_start(list, sc->dlg);
    dlg_listbox_clear(list, sc->dlg);
    dlg_listbox_addwithid(list, sc->dlg, head, -1);
    for (i = 0; i < n; i++) {
        char left[512], right[512], *text;
        row(sc, order[i], left, sizeof(left), right, sizeof(right));
        text = dupprintf("%s\t%s", left, right);
        dlg_listbox_addwithid(list, sc->dlg, text, order[i]);
        sfree(text);
        if (order[i] == sel)
            dlg_listbox_select(list, sc->dlg, i + 1);
    }
    dlg_update_done(list, sc->dlg);
    sfree(order);
}

/* an action row: its name, then the key it has (empty when unassigned) */
static void sc_action_row(struct sc_data *sc, int i, char *left, size_t lsize,
                          char *right, size_t rsize)
{
    snprintf(left, lsize, "%s", ShortcutActionName(i));
    sc_key_text(ShortcutActionValue(i), NULL, right, rsize);
}

static void sc_fill_actions(struct sc_data *sc)
{
    sc_fill_list(sc, sc->alist, ShortcutActionCount(), sc->asel,
                 KT_KSET_SC_ACTIONS_HEAD, sc_cmp_action, sc_action_row);
}

/* The line under a key field (the actions leaf and the AutoText leaf
 * have one each): which user-command slot a Ctrl+Shift+letter takes
 * away; blank for any other key. */
static void sc_note(struct sc_data *sc, dlgcontrol *note, int code)
{
    char key[64], line[256];
    int slot = ShortcutKeyUserCommand(code);
    if (!note || !sc->dlg) return;
    if (slot) {
        sc_key_text(code, NULL, key, sizeof(key));
        snprintf(line, sizeof(line), KT_KSET_SC_USERCMD_NOTE, key, slot);
        dlg_label_change(note, sc->dlg, line);
    } else {
        dlg_label_change(note, sc->dlg, " ");
    }
}

static void sc_show_action(struct sc_data *sc)
{
    char key[64];
    bool on = sc->asel >= 0;
    sc_key_text(sc->acode, NULL, key, sizeof(key));
    dlg_editbox_set(sc->akey, sc->dlg, on ? key : "");
    sc_enable(sc, sc->akey, on);
    sc_enable(sc, sc->asave, on);
    sc_enable(sc, sc->adefault, on);
    sc_note(sc, sc->anote, sc->acode);
}

/* Save (actions): the captured key, or the empty value, to kitty.ini. */
static void sc_save_action(struct sc_data *sc, int code)
{
    char syntax[64];
    if (sc->asel < 0) return;
    if (sc_collides(sc, code, sc->asel, -1)) return;
    if (!sc_can_write()) return;
    syntax[0] = '\0';
    if (code) ShortcutKeySyntax(code, syntax, sizeof(syntax));
    writeINI(GetKittyIniFile(), KI_SECTION_SHORTCUTS, ShortcutActionKey(sc->asel), syntax);
    InitShortcuts();
    sc->acode = ShortcutActionValue(sc->asel);
    sc_fill_actions(sc);
    sc_show_action(sc);
}

/* ---- the AutoText list ---- */

/* The entries of the [Shortcuts] list line, each with its own line: read
 * as InitShortcuts reads them, the text raw (the escapes as typed). */
/* The rows live here, not in the box's own data (freed with the box, which
 * would leave them behind): every read frees the rows of the last one. */
static struct sc_text *sc_store = NULL;
static size_t sc_nstore = 0, sc_storesize = 0;

static void sc_read_texts(struct sc_data *sc)
{
    char *list, *p, *q;
    for (size_t i = 0; i < sc_nstore; i++) {
        sfree(sc_store[i].name);
        if (sc_store[i].text) {
            smemclr(sc_store[i].text, strlen(sc_store[i].text));
            sfree(sc_store[i].text);
        }
    }
    sc_nstore = 0;
    sc->texts = sc_store;
    sc->ntexts = 0;
    list = ShortcutsIniDup(KI_SC_LIST);
    p = list;
    while (*p) {
        char *text;
        while (*p == ' ') p++;
        if (!*p) break;
        q = p;
        while (*q && *q != ' ') q++;
        if (*q) *q++ = '\0';
        /* store-pairs: read file Shortcuts * - the AutoText texts, by the key names of the list */
        text = ShortcutsIniDup(p);
        if (text[0]) {
            struct sc_text *t;
            sgrowarray(sc_store, sc_storesize, sc_nstore);
            t = &sc_store[sc_nstore++];
            t->name = dupstr(p);
            t->text = text;
            t->code = (p[0] >= '0' && p[0] <= '9') ? atoi(p) : DefineShortcuts(t->name);
        } else {
            sfree(text);
        }
        p = q;
    }
    sfree(list);
    sc->texts = sc_store;
    sc->ntexts = (int)sc_nstore;
}

/* The list line rewritten with one name taken out and one put in (either
 * may be NULL). The names of parked entries - in the list, no line of
 * their own - stay where they were. */
static void sc_write_list(const char *remove, const char *add)
{
    char *list = ShortcutsIniDup(KI_SC_LIST), *p, *q;
    strbuf *out = strbuf_new();
    bool present = false;
    p = list;
    while (*p) {
        while (*p == ' ') p++;
        if (!*p) break;
        q = p;
        while (*q && *q != ' ') q++;
        if (*q) *q++ = '\0';
        if (remove && !strcmp(p, remove)) { p = q; continue; }
        if (add && !strcmp(p, add)) present = true;
        if (out->len) put_byte(out, ' ');
        put_dataz(out, p);
        p = q;
    }
    if (add && !present) {
        if (out->len) put_byte(out, ' ');
        put_dataz(out, add);
    }
    writeINI(GetKittyIniFile(), KI_SECTION_SHORTCUTS, KI_SC_LIST, out->s);
    strbuf_free(out);
    sfree(list);
}

static int sc_cmp_text(const void *av, const void *bv)
{
    const struct sc_text *a = &sc_sort_sc->texts[*(const int *)av];
    const struct sc_text *b = &sc_sort_sc->texts[*(const int *)bv];
    int c = 0;
    if (sc_sort_sc->tsort_col == 1) c = stricmp(a->text, b->text);
    if (!c) {
        char ka[64], kb[64];
        sc_key_text(a->code, a->name, ka, sizeof(ka));
        sc_key_text(b->code, b->name, kb, sizeof(kb));
        c = stricmp(ka, kb);
    }
    return sc_sort_sc->tsort_desc ? -c : c;
}

/* an AutoText row: its key (the ini spelling when the key has no name),
 * then the text it types */
static void sc_text_row(struct sc_data *sc, int i, char *left, size_t lsize,
                        char *right, size_t rsize)
{
    sc_key_text(sc->texts[i].code, sc->texts[i].name, left, lsize);
    snprintf(right, rsize, "%s", sc->texts[i].text);
}

static void sc_fill_texts(struct sc_data *sc)
{
    if (!sc->dlg) return;
    sc_read_texts(sc);
    sc_fill_list(sc, sc->tlist, sc->ntexts, sc->tsel,
                 KT_KSET_SC_AUTOTEXT_HEAD, sc_cmp_text, sc_text_row);
}

static void sc_show_text(struct sc_data *sc)
{
    char key[64];
    bool row = sc->tsel >= 0 && sc->tsel < sc->ntexts;
    sc_key_text(sc->tcode, row ? sc->texts[sc->tsel].name : NULL, key, sizeof(key));
    dlg_editbox_set(sc->tkey, sc->dlg, sc->tediting && sc->tcode ? key : "");
    dlg_editbox_set(sc->ttext, sc->dlg, row ? sc->texts[sc->tsel].text : "");
    sc_enable(sc, sc->tkey, sc->tediting);
    sc_enable(sc, sc->ttext, sc->tediting);
    sc_enable(sc, sc->tsave, sc->tediting && sc->tcode != 0);
    sc_enable(sc, sc->tdelete, row);
    sc_note(sc, sc->tnote, sc->tediting ? sc->tcode : 0);
}

/* Save (AutoText): the {KEY}=text line, and the key into the list line;
 * a row whose key changed loses its old line first. */
static void sc_save_text(struct sc_data *sc)
{
    char name[64], *text;
    const char *old = NULL;
    int i;
    if (!sc->tediting || !sc->tcode) return;
    if (!ShortcutKeySyntax(sc->tcode, name, sizeof(name))) return;
    text = dlg_editbox_get(sc->ttext, sc->dlg);
    if (!text || !text[0]) { sfree(text); sc_report(KT_KSET_SC_TEXT_EMPTY); return; }
    if (sc_collides(sc, sc->tcode, -1, sc->tsel)) { sfree(text); return; }
    if (!sc_can_write()) { sfree(text); return; }
    if (sc->tsel >= 0 && sc->tsel < sc->ntexts && strcmp(sc->texts[sc->tsel].name, name))
        old = sc->texts[sc->tsel].name;
    /* store-pairs: write file Shortcuts * - an AutoText text, by its key name */
    if (old) delINI(GetKittyIniFile(), KI_SECTION_SHORTCUTS, old);
    /* store-pairs: write file Shortcuts * - an AutoText text, by its key name */
    writeINI(GetKittyIniFile(), KI_SECTION_SHORTCUTS, name, text);
    sc_write_list(old, name);
    sfree(text);
    InitShortcuts();
    sc_read_texts(sc);
    sc->tsel = -1;
    for (i = 0; i < sc->ntexts; i++)
        if (!strcmp(sc->texts[i].name, name)) sc->tsel = i;
    sc_fill_texts(sc);
    sc_show_text(sc);
}

static void sc_delete_text(struct sc_data *sc)
{
    if (sc->tsel < 0 || sc->tsel >= sc->ntexts) return;
    if (!sc_can_write()) return;
    /* store-pairs: write file Shortcuts * - an AutoText text, by its key name */
    delINI(GetKittyIniFile(), KI_SECTION_SHORTCUTS, sc->texts[sc->tsel].name);
    sc_write_list(sc->texts[sc->tsel].name, NULL);
    InitShortcuts();
    sc->tsel = -1; sc->tcode = 0; sc->tediting = false;
    sc_fill_texts(sc);
    sc_show_text(sc);
}

/* ---- the capture field ---- */

/* A modifier key seen as a message: remembered, so a sequence of posted
 * key messages composes like a held key. Returns true for a modifier. */
static bool sc_mod_track(struct sc_data *sc, int vk, bool down)
{
    int v = down ? 1 : 0;
    switch (vk) {
      case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT:       sc->mod_shift = v; return true;
      case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL: sc->mod_control = v; return true;
      case VK_MENU: case VK_LMENU:                         sc->mod_alt = v; return true;
      case VK_RMENU:                                       sc->mod_alt = v; sc->mod_altgr = v; return true;
      case VK_LWIN: case VK_RWIN:                          sc->mod_win = v; return true;
      default: return false;
    }
}

static void sc_capture(struct sc_data *sc, bool actions, int vk, LPARAM lp)
{
    char key[64];
    int shift = sc->mod_shift || (GetKeyState(VK_SHIFT) & 0x8000);
    int control = sc->mod_control || (GetKeyState(VK_CONTROL) & 0x8000);
    int alt = sc->mod_alt || (GetKeyState(VK_MENU) & 0x8000) || (lp & (1 << 29));
    int altgr = sc->mod_altgr || (GetKeyState(VK_RMENU) & 0x8000);
    int win = sc->mod_win || (GetKeyState(VK_LWIN) & 0x8000) || (GetKeyState(VK_RWIN) & 0x8000);
    int code;
    if ((vk == VK_BACK || vk == VK_DELETE) && !shift && !control && !alt && !win) {
        code = 0;
    } else {
        code = ShortcutKeyCode(vk, shift, control, alt, altgr, win);
        if (!ShortcutKeyText(code, key, sizeof(key)))
            return;                     /* a key with no name: not one */
    }
    if (actions) {
        if (sc->asel < 0) return;
        sc->acode = code;
        sc_show_action(sc);
    } else {
        if (!sc->tediting) return;
        sc->tcode = code;
        sc_key_text(code, NULL, key, sizeof(key));
        dlg_editbox_set(sc->tkey, sc->dlg, code ? key : "");
        sc_enable(sc, sc->tsave, code != 0);
        sc_note(sc, sc->tnote, code);
    }
}

static LRESULT CALLBACK sc_capture_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp,
                                        UINT_PTR id, DWORD_PTR ref)
{
    struct sc_data *sc = (struct sc_data *)ref;
    bool actions = (id == SC_SUBCLASS_ACTIONS);
    switch (msg) {
      case WM_NCDESTROY:
        RemoveWindowSubclass(h, sc_capture_proc, id);
        break;
      case WM_GETDLGCODE: {
        /* Every key but Tab and Escape, which keep their dialog meaning. */
        const MSG *m = (const MSG *)lp;
        if (m && (m->message == WM_KEYDOWN || m->message == WM_SYSKEYDOWN) &&
            (m->wParam == VK_TAB || m->wParam == VK_ESCAPE))
            break;
        return DLGC_WANTALLKEYS | DLGC_WANTCHARS | DLGC_WANTARROWS;
      }
      case WM_KILLFOCUS:
        sc->mod_shift = sc->mod_control = sc->mod_alt = sc->mod_altgr = sc->mod_win = 0;
        break;
      case WM_CHAR: case WM_SYSCHAR: case WM_DEADCHAR: case WM_SYSDEADCHAR:
        return 0;                       /* the field shows key names, not characters */
      case WM_KEYUP: case WM_SYSKEYUP:
        sc_mod_track(sc, (int)wp, false);
        return 0;
      case WM_KEYDOWN: case WM_SYSKEYDOWN: {
        int vk = (int)wp;
        if (sc_mod_track(sc, vk, true))
            return 0;                   /* a modifier alone shows nothing */
        if (vk == VK_TAB || vk == VK_ESCAPE)
            break;
        if (vk == VK_F4 && (sc->mod_alt || (GetKeyState(VK_MENU) & 0x8000) || (lp & (1 << 29))))
            break;                      /* Alt+F4 closes the box */
        sc_capture(sc, actions, vk, lp);
        return 0;
      }
    }
    return DefSubclassProc(h, msg, wp, lp);
}

/* The field as built by controls.c is an ordinary edit: made read-only,
 * given its hint, and subclassed here, once its window exists. */
static void sc_capture_attach(struct sc_data *sc, dlgcontrol *field, UINT_PTR id)
{
    HWND h = sc_hwnd(field), parent;
    wchar_t hint[128];
    char cls[16];
    int base, k;
    if (!h) return;
    /* A labelled edit is two windows, and the first one is the label: the
     * edit is the next id along. */
    parent = GetParent(h);
    base = GetDlgCtrlID(h);
    for (k = 0; k < 3; k++) {
        HWND c = GetDlgItem(parent, base + k);
        if (c && GetClassNameA(c, cls, sizeof(cls)) && !stricmp(cls, "Edit")) { h = c; break; }
    }
    if (k == 3) return;
    SendMessage(h, EM_SETREADONLY, TRUE, 0);
    if (MultiByteToWideChar(CP_ACP, 0, KT_KSET_SC_KEY_HINT, -1, hint, lenof(hint)))
        SendMessageW(h, EM_SETCUEBANNER, TRUE, (LPARAM)hint);
    SetWindowSubclass(h, sc_capture_proc, id, (DWORD_PTR)sc);
}

/* A click on a header-row list: the header sorts (a mouse click there)
 * or is stepped off (the keyboard landing on it); a row selects. Returns
 * the row's id, -1 for none. */
static int sc_list_click(struct sc_data *sc, dlgcontrol *list, int *sort_col, bool *sort_desc, int ncols, const int *pct)
{
    HWND h = sc_hwnd(list);
    int idx = dlg_listbox_index(list, sc->dlg);
    if (idx == 0 && h) {
        RECT hr; POINT pt;
        bool mouse = (GetKeyState(VK_LBUTTON) & 0x8000) && GetCursorPos(&pt) &&
            ScreenToClient(h, &pt) &&
            SendMessage(h, LB_GETITEMRECT, 0, (LPARAM)&hr) != LB_ERR &&
            PtInRect(&hr, pt);
        if (mouse) {
            RECT r; int col = 0;
            if (GetClientRect(h, &r) && r.right > r.left) {
                int acc = 0, i;
                for (i = 0; i < ncols - 1; i++) {
                    acc += pct[i];
                    if (pt.x < (r.right - r.left) * acc / 100) break;
                    col = i + 1;
                }
            }
            if (col == *sort_col) *sort_desc = !*sort_desc;
            else { *sort_col = col; *sort_desc = false; }
            return -2;                  /* re-sort */
        }
        if (SendMessage(h, LB_GETCOUNT, 0, 0) > 1) {
            SendMessage(h, LB_SETCURSEL, 1, 0);
            idx = 1;
        } else {
            SendMessage(h, LB_SETCURSEL, (WPARAM)-1, 0);
            return -1;
        }
    }
    if (idx < 0) return -1;
    return dlg_listbox_getid(list, sc->dlg, idx);
}

static const int sc_apct[2] = { 62, 38 };
static const int sc_tpct[2] = { 30, 70 };

static void kitty_sc_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    struct sc_data *sc = (struct sc_data *)ctrl->context.p;
    int which = ctrl->context2.i;
    if (!sc) return;
    sc->dlg = dlg;
    switch (which) {
      case SC_CTX_ALIST:
        if (event == EVENT_REFRESH) {
            sc_fill_actions(sc);
            sc_show_action(sc);
        } else if (event == EVENT_SELCHANGE) {
            int id = sc_list_click(sc, sc->alist, &sc->asort_col, &sc->asort_desc, 2, sc_apct);
            if (id == -2) { sc_fill_actions(sc); break; }
            sc->asel = id;
            sc->acode = id >= 0 ? ShortcutActionValue(id) : 0;
            sc_show_action(sc);
        }
        break;
      case SC_CTX_AKEY:
        if (event == EVENT_REFRESH) sc_capture_attach(sc, ctrl, SC_SUBCLASS_ACTIONS);
        break;
      case SC_CTX_ASAVE:
        if (event == EVENT_ACTION) sc_save_action(sc, sc->acode);
        break;
      case SC_CTX_ADEFAULT:
        if (event == EVENT_ACTION && sc->asel >= 0)
            sc_save_action(sc, ShortcutActionDefault(sc->asel));
        break;
      case SC_CTX_TLIST:
        if (event == EVENT_REFRESH) {
            sc_fill_texts(sc);
            sc_show_text(sc);
        } else if (event == EVENT_SELCHANGE) {
            int id = sc_list_click(sc, sc->tlist, &sc->tsort_col, &sc->tsort_desc, 2, sc_tpct);
            if (id == -2) { sc_fill_texts(sc); break; }
            sc->tsel = id;
            sc->tediting = id >= 0;
            sc->tcode = id >= 0 ? sc->texts[id].code : 0;
            sc_show_text(sc);
        }
        break;
      case SC_CTX_TKEY:
        if (event == EVENT_REFRESH) sc_capture_attach(sc, ctrl, SC_SUBCLASS_TEXTS);
        break;
      case SC_CTX_TTEXT:
        break;
      case SC_CTX_TSAVE:
        if (event == EVENT_ACTION) sc_save_text(sc);
        break;
      case SC_CTX_TDELETE:
        if (event == EVENT_ACTION) sc_delete_text(sc);
        break;
      case SC_CTX_TNEW:
        if (event == EVENT_ACTION) {
            HWND h = sc_hwnd(sc->tlist);
            if (h) SendMessage(h, LB_SETCURSEL, (WPARAM)-1, 0);
            sc->tsel = -1; sc->tcode = 0; sc->tediting = true;
            sc_show_text(sc);
        }
        break;
    }
}

static dlgcontrol *sc_list(struct controlset *s, struct sc_data *sc, int ctx,
                           const int *pct, HelpCtx helpctx)
{
    dlgcontrol *c = ctrl_listbox(s, NULL, NO_SHORTCUT, helpctx,
                                 kitty_sc_handler, P(sc));
    c->context2 = I(ctx);
    c->listbox.height = 4;              /* the floor; each list grows into its leaf's spare height */
    c->listbox.multisel = 0;
    c->listbox.headerrow = true;
    c->listbox.ncols = 2;
    c->listbox.percentages = snewn(2, int);
    c->listbox.percentages[0] = pct[0];
    c->listbox.percentages[1] = pct[1];
    return c;
}

void scb_panel_shortcut_editor(struct controlbox *b, const char *path)
{
    struct sc_data *sc = (struct sc_data *)ctrl_alloc(b, sizeof(*sc));
    struct controlset *s;
    dlgcontrol *c;
    char note[256];

    memset(sc, 0, sizeof(*sc));
    sc->asel = -1; sc->tsel = -1;
    kitty_sc_active = sc;

    s = ctrl_getset(b, path, "actions", KT_KSET_SC_ACTIONS);
    sc->alist = sc_list(s, sc, SC_CTX_ALIST, sc_apct, HELPCTX(kitty_kset_shortcuts));
    ctrl_columns(s, 3, 50, 25, 25);
    c = ctrl_editbox(s, KT_KSET_SC_KEY, NO_SHORTCUT, 72, HELPCTX(kitty_kset_shortcuts),
                     kitty_sc_handler, P(sc), P(NULL));
    c->context2 = I(SC_CTX_AKEY); c->column = 0; sc->akey = c;
    c = ctrl_pushbutton(s, KT_KSET_SC_SAVE, NO_SHORTCUT, HELPCTX(kitty_kset_shortcuts),
                        kitty_sc_handler, P(sc));
    c->context2 = I(SC_CTX_ASAVE); c->column = 1; sc->asave = c;
    c = ctrl_pushbutton(s, KT_KSET_SC_DEFAULT, NO_SHORTCUT, HELPCTX(kitty_kset_shortcuts),
                        kitty_sc_handler, P(sc));
    c->context2 = I(SC_CTX_ADEFAULT); c->column = 2; sc->adefault = c;
    ctrl_columns(s, 1, 100);
    /* Built with the longest text it will carry and two lines reserved
     * either way, so the note set later wraps into the same height; blanked
     * when the panel shows. */
    snprintf(note, sizeof(note), KT_KSET_SC_USERCMD_NOTE, "Ctrl+Shift+W", 23);
    sc->anote = ctrl_text(s, note, HELPCTX(kitty_kset_shortcuts));
    sc->anote->text.lines = 2;

    /* The AutoText entries on a leaf of their own under Shortcuts, with
     * their own help page. The same sc_data serves both leaves. The path
     * is spelt out (not built from `path`) so the help-index audit can
     * attribute the leaf's controls to it. */
    ctrl_settitle(b, KSET_PATH("Keys & Mouse/Shortcuts/AutoText"), KT_KSET_SC_AUTOTEXT_TITLE);
    s = ctrl_getset(b, KSET_PATH("Keys & Mouse/Shortcuts/AutoText"), "autotext", KT_KSET_SC_AUTOTEXT);
    sc->tlist = sc_list(s, sc, SC_CTX_TLIST, sc_tpct, HELPCTX(kitty_kset_autotext));
    ctrl_columns(s, 2, 50, 50);
    c = ctrl_editbox(s, KT_KSET_SC_KEY, NO_SHORTCUT, 72, HELPCTX(kitty_kset_autotext),
                     kitty_sc_handler, P(sc), P(NULL));
    c->context2 = I(SC_CTX_TKEY); c->column = 0; sc->tkey = c;
    ctrl_columns(s, 1, 100);
    c = ctrl_editbox(s, KT_KSET_SC_TEXT, NO_SHORTCUT, 75, HELPCTX(kitty_kset_autotext),
                     kitty_sc_handler, P(sc), P(NULL));
    c->context2 = I(SC_CTX_TTEXT); sc->ttext = c;
    ctrl_columns(s, 3, 34, 33, 33);
    c = ctrl_pushbutton(s, KT_KSET_SC_SAVE, NO_SHORTCUT, HELPCTX(kitty_kset_autotext),
                        kitty_sc_handler, P(sc));
    c->context2 = I(SC_CTX_TSAVE); c->column = 0; sc->tsave = c;
    c = ctrl_pushbutton(s, KT_KSET_SC_DELETE, NO_SHORTCUT, HELPCTX(kitty_kset_autotext),
                        kitty_sc_handler, P(sc));
    c->context2 = I(SC_CTX_TDELETE); c->column = 1; sc->tdelete = c;
    c = ctrl_pushbutton(s, KT_KSET_SC_NEW, NO_SHORTCUT, HELPCTX(kitty_kset_autotext),
                        kitty_sc_handler, P(sc));
    c->context2 = I(SC_CTX_TNEW); c->column = 2; sc->tnew = c;
    ctrl_columns(s, 1, 100);
    /* The send routine's trailing-backslash rule, stated where the text is
     * typed; the help carries the rest. Two lines reserved: the sentence
     * wraps at the panel width. */
    c = ctrl_text(s, KT_KSET_SC_AUTOTEXT_NOTE " " KT_KSET_SC_AUTOTEXT_NOTE_HELP,
                  HELPCTX(kitty_kset_autotext));
    c->text.lines = 2;
    /* The user-command note of the key field, last so that its blank
     * reservation does not open a gap between the Key and Text rows. */
    sc->tnote = ctrl_text(s, note, HELPCTX(kitty_kset_autotext));
    sc->tnote->text.lines = 2;
}

/* ==== The folder store's host-key folder and the file endings ===========
 * (hknet/KiTTY#56), on Storage & Backup. All are kitty.ini [KiTTY] keys that
 * only mean anything in a folder store, so in the registry store the rows are
 * greyed; so are they when nothing can be written (readonly=yes, conf=no). */

static bool kitty_sp_folder_store_writable(void)
{
    const char *ini = GetKittyIniFile();
    return kitty_storage_is_portable() && ini && ini[0] &&
        !GetReadOnlyFlag();   /* the folder store: conf=no does not hold it back */
}

/* The session list, re-read: the suffix changes the names it shows. */
static void kitty_sp_refresh_session_list(dlgparam *dlg)
{
    struct sessionsaver_data *ssd = kitty_session_ssd;
    if (ssd && ssd->listbox) {
        get_sesslist(&ssd->sesslist, false);
        get_sesslist(&ssd->sesslist, true);
        kitty_session_folder_cache_clear();
        dlg_refresh(ssd->listbox, dlg);
    }
    kitty_notify_launcher_sessions_changed();
}

/* Application > Migration > "Organize sessions..." (hknet/KiTTY#55). */
static void kitty_sessorg_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                  void *data, int event)
{
    (void)ctrl; (void)dlg; (void)data;
    if (event == EVENT_ACTION)
        kitty_sessorg_open(kitty_cfg_modal_owner());
}

/* Session Folder Alignment... (was Manage Sessions' Arrange): the question
 * what it does to the store, then the move (kitty_sessorg_arrange). */
static void kitty_arrange_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                  void *data, int event)
{
    (void)ctrl; (void)dlg; (void)data;
    if (event == EVENT_ACTION)
        kitty_sessorg_arrange(kitty_cfg_modal_owner(), 0);
}

static dlgcontrol *ksp_suffix_edit = NULL;

/* The suffix-rename question's answer (modeless: the configuration window
 * carries on while it stands). Yes renames the files from the old suffix to
 * the new and reports what happened; No leaves them as they are. */
struct ksp_suffix_ask {
    char *oldsuf, *newsuf;
};
static void kitty_sp_suffix_answer(int yes, void *ctx)
{
    struct ksp_suffix_ask *a = (struct ksp_suffix_ask *)ctx;
    if (yes) {
        strbuf *clashes = strbuf_new(), *msg = strbuf_new();
        int done = kitty_session_suffix_rename(a->oldsuf, a->newsuf, 0, clashes);
        put_fmt(msg, KT_SP_SUFFIX_RENAMED, done);
        if (clashes->len) {
            const char *p;
            int nclash = 1;
            for (p = clashes->s; *p; p++)
                if (*p == '\n')
                    nclash++;
            put_datapl(msg, PTRLEN_LITERAL("\n\n"));
            put_fmt(msg, KT_SP_SUFFIX_LEFT, nclash);
        }
        /* The clash list goes into the box's scrolling field: it can be
         * long, and the box must stay on the screen. */
        kitty_info_modeless(kitty_cfg_modal_owner(), KT_CAP_KITTYPP, msg->s,
                            clashes->len ? clashes->s : NULL, NULL);
        strbuf_free(msg);
        strbuf_free(clashes);
        kitty_config_session_store_changed();
    }
    sfree(a->oldsuf);
    sfree(a->newsuf);
    sfree(a);
}

/* The text box: shows the suffix in force. Typing changes nothing until
 * "Apply suffix" - a rename of files must not fire per keystroke. */
static void kitty_sp_suffix_edit_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                         void *data, int event)
{
    (void)data;
    if (event == EVENT_REFRESH) {
        cfgwin_refreshing = 1;
        dlg_editbox_set(ctrl, dlg, kitty_session_suffix());
        cfgwin_refreshing = 0;
        kitty_dlg_enable(ctrl, dlg, kitty_sp_folder_store_writable());
    }
}

/*
 * "Apply suffix": the new suffix goes into kitty.ini and into force, and the
 * session files that carry the old one (or none) are offered a rename, once.
 * Declining keeps the files as they are and still applies the suffix: a file
 * without it stays listed and gets it on its next save.
 */
/* hknet/KiTTY#61: Inherit Default Settings - kitty.ini [KiTTY]
 * inheritdefaultsettings. Ticking it prompts first, in the themed box, No the
 * default: a user name and password kept in Default Settings then go into
 * every session that leaves them out. In effect at once for this process
 * (windows/storage.c); a write that fails leaves the tick as it was and is
 * reported by WriteParameter. */
static dlgcontrol *ksp_nondefault_cb = NULL, *ksp_comment_btn = NULL;
static void kitty_sp_inherit_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                     void *data, int event)
{
    (void)data;
    if (event == EVENT_REFRESH) {
        dlg_checkbox_set(ctrl, dlg, kitty_inherit_default_settings() != 0);
    } else if (event == EVENT_VALCHANGE) {
        bool on = dlg_checkbox_get(ctrl, dlg);
        if (on) {
            char *q = FileExtension[0] ? dupprintf(KT_SP_INHERIT_Q_FMT, FileExtension)
                                       : dupstr(KT_SP_INHERIT_Q_NOEXT);
            int yes = kitty_confirm_box(kitty_cfg_modal_owner(), KT_CAP_KITTYPP, q, NULL);
            sfree(q);
            if (!yes) {
                dlg_checkbox_set(ctrl, dlg, false);
                return;
            }
        }
        if (WriteParameter(INIT_SECTION, KI_INHERITDEFAULTSETTINGS, on ? "yes" : "no"))
            kitty_set_inherit_default_settings(on);
        else
            dlg_checkbox_set(ctrl, dlg, kitty_inherit_default_settings() != 0);
        /* the two beneath it follow (greyed without it) */
        if (ksp_nondefault_cb)
            dlg_refresh(ksp_nondefault_cb, dlg);
        if (ksp_comment_btn)
            dlg_refresh(ksp_comment_btn, dlg);
    }
}

/* Save only non-default settings - kitty.ini [KiTTY]
 * saveonlynondefaultsettings (windows/storage.c) - and "Comment out
 * defaults", both only while Inherit Default Settings is on: without it a
 * key left out reads as the built-in default. Ticking the box rewrites no
 * session; the button does, once for every session, after the backup. */
static void kitty_sp_nondefault_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                        void *data, int event)
{
    (void)data;
    if (event == EVENT_REFRESH) {
        dlg_checkbox_set(ctrl, dlg, kitty_save_only_nondefault() != 0);
        kitty_dlg_enable(ctrl, dlg, kitty_inherit_default_settings() != 0);
    } else if (event == EVENT_VALCHANGE) {
        bool on = dlg_checkbox_get(ctrl, dlg);
        if (WriteParameter(INIT_SECTION, KI_SAVEONLYNONDEFAULTSETTINGS, on ? "yes" : "no"))
            kitty_set_save_only_nondefault(on);
        else
            dlg_checkbox_set(ctrl, dlg, kitty_save_only_nondefault() != 0);
    }
}

static void kitty_sp_comment_defaults_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                              void *data, int event)
{
    extern int kitty_backup_before(HWND owner, int own_report);
    extern char *kitty_backup_not_done(void);
    HWND owner;
    char *msg;
    (void)data;
    if (event == EVENT_REFRESH) {
        /* readonly=yes: it rewrites every session - greyed */
        kitty_dlg_enable(ctrl, dlg, kitty_inherit_default_settings() != 0 &&
                         !GetReadOnlyFlag());
        return;
    }
    if (event != EVENT_ACTION || !kitty_inherit_default_settings() ||
        GetReadOnlyFlag())
        return;
    owner = kitty_cfg_modal_owner();
    /* hknet/KiTTY#61: it rewrites every session, so a question first with
     * the sessions it would change (none: no question) */
    {
        int would = kitty_store_count_defaults(KITTY_DEFAULT_SESSION);
        int answer;
        if (would <= 0) {
            kitty_info_modeless(owner, KT_CAP_KITTYPP,
                                KT_SP_COMMENT_DEFAULTS_NONE, NULL, NULL);
            return;
        }
        msg = dupprintf(store_is_file() ? KT_SP_COMMENT_DEFAULTS_Q_FMT :
                        KT_SP_COMMENT_DEFAULTS_REG_Q_FMT, would);
        answer = MessageBoxA(owner, msg, KT_CAP_KITTYPP,
                             MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
        sfree(msg);
        if (answer != IDYES)
            return;
    }
    if (!kitty_backup_before(owner, 1)) {
        msg = kitty_backup_not_done();
    } else {
        int failed = 0;
        int n = kitty_store_comment_out_defaults(KITTY_DEFAULT_SESSION, &failed);
        msg = failed ? dupprintf(KT_SP_COMMENT_DEFAULTS_FAILED, n, failed)
                     : dupprintf(KT_SP_COMMENT_DEFAULTS_DONE, n);
        kitty_config_session_store_changed();
    }
    kitty_info_modeless(owner, KT_CAP_KITTYPP, msg, NULL, NULL);
    sfree(msg);
}

static void kitty_sp_suffix_apply_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                          void *data, int event)
{
    char *nw, *old;
    const char *p;
    int n;
    (void)data;
    if (event == EVENT_REFRESH) {
        kitty_dlg_enable(ctrl, dlg, kitty_sp_folder_store_writable());
        return;
    }
    if (event != EVENT_ACTION || !ksp_suffix_edit ||
        !kitty_sp_folder_store_writable())
        return;
    nw = dlg_editbox_get(ksp_suffix_edit, dlg);
    str_rtrim(nw, " \t");
    for (p = nw; *p; p++)
        if ((unsigned char)*p < 0x20 || strchr("\\/:*?\"<>|", *p))
            break;
    /* fileextension's rule, as old KiTTY had it: a dot in front if missing */
    if (!*p && nw[0] && nw[0] != '.') {
        char *dotted = dupprintf(".%s", nw);
        sfree(nw);
        nw = dotted;
        p = nw + strlen(nw);
    }
    old = dupstr(kitty_session_suffix());
    if (*p || !strcmp(old, nw)) {
        /* Not a file-name ending, or nothing changed: put the value in
         * force back. */
        dlg_beep(dlg);
        dlg_refresh(ksp_suffix_edit, dlg);
        sfree(nw);
        sfree(old);
        return;
    }
    /* The suffix applies at once; the rename of the files is the question,
     * put up in a modeless box whose answer does the rename
     * (kitty_sp_suffix_answer). */
    n = kitty_session_suffix_rename(old, nw, 1, NULL);
    /* old KiTTY's key: also the registered file type and the dialogs' filter */
    writeINI(GetKittyIniFile(), INIT_SECTION, KI_FILEEXTENSION, nw);
    if (strlen(nw) < sizeof(FileExtension))
        snprintf(FileExtension, sizeof(FileExtension), "%s", nw);
    kitty_set_session_suffix(nw);
    /* recorded as applied whatever the rename question's answer: the
     * start-up question is for hand edits of kitty.ini only */
    kitty_store_ending_mark(KI_FILEEXTENSIONAPPLIED, nw);
    kitty_store_mark_dirty();
    kitty_sp_refresh_session_list(dlg);
    if (n > 0) {
        char *q = dupprintf(KT_SP_SUFFIX_RENAME_Q, n,
                            old[0] ? old : KT_SP_SUFFIX_NONE,
                            nw[0] ? nw : KT_SP_SUFFIX_NONE);
        struct ksp_suffix_ask *a = snew(struct ksp_suffix_ask);
        a->oldsuf = old;
        a->newsuf = nw;
        old = nw = NULL;
        if (!kitty_confirm_modeless_words(kitty_cfg_modal_owner(), KT_CAP_KITTYPP,
                                          q, NULL, NULL, NULL,
                                          kitty_sp_suffix_answer, a)) {
            sfree(a->oldsuf);
            sfree(a->newsuf);
            sfree(a);
        }
        sfree(q);
    }
    sfree(nw);
    sfree(old);
}

static dlgcontrol *ksp_hostkeys_edit = NULL;

/* "Host keys folder": the folder store's host-key folder in force, written
 * to kitty.ini [KiTTY] sshhostkeys as it is typed (empty = the SshHostKeys
 * folder beside Sessions). The registry store shows its key, read-only. */
static void kitty_sp_hostkeys_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                      void *data, int event)
{
    (void)data;
    if (event == EVENT_REFRESH) {
        char *shown;
        if (kitty_storage_is_portable()) {
            shown = kitty_hostkey_dir()[0] ? dupstr(kitty_hostkey_dir()) :
                portable_subdir_path("SshHostKeys");
        } else {
            shown = dupprintf(KT_SP_HOSTKEYS_REGISTRY, kitty_reg_hostkeys());
        }
        cfgwin_refreshing = 1;
        dlg_editbox_set(ctrl, dlg, shown ? shown : "");
        cfgwin_refreshing = 0;
        sfree(shown);
        kitty_dlg_enable(ctrl, dlg, kitty_sp_folder_store_writable());
    } else if (event == EVENT_VALCHANGE && !cfgwin_refreshing &&
               kitty_sp_folder_store_writable()) {
        char *v = dlg_editbox_get(ctrl, dlg);
        str_rtrim(v, " \t");
        writeINI(GetKittyIniFile(), INIT_SECTION, KI_SSHHOSTKEYS, v);
        {
            /* in force at once as the next start reads it: a relative
             * value against the store root, not the current folder */
            char *dir = kitty_store_resolve_dir(v);
            kitty_set_hostkey_dir(dir ? dir : "");
            sfree(dir);
        }
        sfree(v);
    }
}

static void kitty_sp_hostkeys_browse_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                             void *data, int event)
{
    char *dir, *cur;
    (void)data;
    if (event == EVENT_REFRESH) {
        kitty_dlg_enable(ctrl, dlg, kitty_sp_folder_store_writable());
        return;
    }
    if (event != EVENT_ACTION || !ksp_hostkeys_edit ||
        !kitty_sp_folder_store_writable())
        return;
    cur = dlg_editbox_get(ksp_hostkeys_edit, dlg);
    /* the folder picked whole: the picker wrote up to 4096 bytes into a
     * buffer of 520 */
    if ((dir = kitty_pick_dir_dup(dlg->hwnd, cur, KT_SP_HOSTKEYS_FOLDER)) != NULL) {
        if (dir[0])
            dlg_editbox_set(ksp_hostkeys_edit, dlg, dir);   /* VALCHANGE writes it */
        sfree(dir);
    }
    sfree(cur);
}

static dlgcontrol *ksp_keyext_edit = NULL;

/* "Host Key File Extension": the ending in force (kitty.ini [KiTTY]
 * hostkeyextension). Typing changes nothing until Apply. */
static void kitty_sp_keyext_edit_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                         void *data, int event)
{
    (void)data;
    if (event == EVENT_REFRESH) {
        cfgwin_refreshing = 1;
        dlg_editbox_set(ctrl, dlg, kitty_hostkey_suffix());
        cfgwin_refreshing = 0;
        kitty_dlg_enable(ctrl, dlg, kitty_sp_folder_store_writable());
    }
}

/*
 * Its Apply: the ending goes into kitty.ini and into force, and the host-key
 * files are renamed to it at once, without a question - what a start does
 * after the key is edited by hand. The box gives the count and the names left
 * as they are because their new name exists already.
 */
static void kitty_sp_keyext_apply_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                          void *data, int event)
{
    char *nw, buf[64];
    strbuf *clashes;
    const char *p;
    int done;
    (void)data;
    if (event == EVENT_REFRESH) {
        kitty_dlg_enable(ctrl, dlg, kitty_sp_folder_store_writable());
        return;
    }
    if (event != EVENT_ACTION || !ksp_keyext_edit ||
        !kitty_sp_folder_store_writable())
        return;
    nw = dlg_editbox_get(ksp_keyext_edit, dlg);
    str_rtrim(nw, " \t");
    for (p = nw; *p; p++)
        if ((unsigned char)*p < 0x20 || strchr("\\/:*?\"<>|", *p))
            break;
    snprintf(buf, sizeof(buf), "%s", nw);
    kitty_ext_dot(buf, sizeof(buf));    /* a dot in front if missing */
    if (*p || strlen(buf) > 15 || !strcmp(buf, kitty_hostkey_suffix())) {
        /* Not a file-name ending (old KiTTY kept 15 characters), or nothing
         * changed: put the value in force back. */
        sfree(nw);
        dlg_beep(dlg);
        dlg_refresh(ksp_keyext_edit, dlg);
        return;
    }
    sfree(nw);
    /* "none" stays in kitty.ini as an empty key, as fileextension does: the
     * key is always there once the store has started (kstore_store_endings) */
    writeINI(GetKittyIniFile(), INIT_SECTION, KI_HOSTKEYEXTENSION, buf);
    kitty_set_hostkey_suffix(buf);
    clashes = strbuf_new();             /* every name: the list was cut at 4 KB */
    done = kitty_store_hostkey_rename(0, clashes);
    {
        strbuf *msg = strbuf_new();
        put_fmt(msg, KT_SP_KEYEXT_RENAMED, done);
        if (clashes->len) {
            int nclash = 1;
            for (p = clashes->s; *p; p++)
                if (*p == '\n')
                    nclash++;
            put_datapl(msg, PTRLEN_LITERAL("\n\n"));
            put_fmt(msg, KT_SP_SUFFIX_LEFT, nclash);
        }
        kitty_info_modeless(kitty_cfg_modal_owner(), KT_CAP_KITTYPP, msg->s,
                            clashes->len ? clashes->s : NULL, NULL);
        strbuf_free(msg);
    }
    strbuf_free(clashes);
    kitty_store_mark_dirty();
}

/*
 * The start-up question (hknet/KiTTY#56): kitty.ini's fileextension or
 * hostkeyextension was edited by hand since its files were last renamed
 * (fileextensionapplied / hostkeyextensionapplied record that). Put up once
 * the configuration box is up, modeless; nothing is renamed until it is
 * answered. Yes renames and reports; No records the new endings as applied,
 * so the question does not come back; Storage & Backup... records nothing
 * and opens that panel, as does closing the box unanswered - the question
 * then comes back at the next start. A change with nothing to rename is
 * recorded without a word.
 */
struct ksp_endings {
    char swas[64], snow[64], kwas[64], know[64];
    int ns, nk;                 /* files to rename; 0 = that side not in the question */
};

static const char *ksp_ending_shown(const char *e)
{
    return e[0] ? e : KT_SP_SUFFIX_NONE;
}

static void ksp_endings_result_answer(int yes, void *ctx)
{
    (void)ctx;
    if (yes)
        kitty_cfg_goto_panel(KSET_PATH("Storage & Backup"));
}

static void ksp_endings_answer(int answer, void *ctx)
{
    struct ksp_endings *e = (struct ksp_endings *)ctx;
    if (answer == 1) {
        strbuf *msg = strbuf_new(), *left = strbuf_new();
        if (e->ns) {
            int done = kitty_session_suffix_rename(e->swas, e->snow, 0, left);
            put_fmt(msg, KT_SP_SUFFIX_RENAMED, done);
            kitty_store_ending_mark(KI_FILEEXTENSIONAPPLIED, e->snow);
        }
        if (e->nk) {
            strbuf *kc = strbuf_new();
            /* renames from the recorded ending and records the new one */
            int done = kitty_store_hostkey_rename(0, kc);
            if (msg->len)
                put_byte(msg, '\n');
            put_fmt(msg, KT_SP_KEYEXT_RENAMED, done);
            if (kc->len) {
                if (left->len)
                    put_byte(left, '\n');
                put_dataz(left, kc->s);
            }
            strbuf_free(kc);
        }
        if (left->len) {
            const char *p;
            int nleft = 1;
            for (p = left->s; *p; p++)
                if (*p == '\n')
                    nleft++;
            put_datapl(msg, PTRLEN_LITERAL("\n\n"));
            put_fmt(msg, KT_SP_SUFFIX_LEFT, nleft);
        }
        kitty_store_mark_dirty();
        kitty_config_session_store_changed();
        kitty_confirm_modeless_words(kitty_cfg_modal_owner(), KT_CAP_KITTYPP, msg->s,
                                     left->len ? left->s : NULL,
                                     KT_SP_ENDINGS_GOTO, KT_SP_ENDINGS_OK,
                                     ksp_endings_result_answer, NULL);
        strbuf_free(msg);
        strbuf_free(left);
    } else if (answer == 3) {           /* No, pressed */
        if (e->ns)
            kitty_store_ending_mark(KI_FILEEXTENSIONAPPLIED, e->snow);
        if (e->nk)
            kitty_store_ending_mark(KI_HOSTKEYEXTENSIONAPPLIED, e->know);
    } else if (answer == 2) {
        kitty_cfg_goto_panel(KSET_PATH("Storage & Backup"));
    }
    sfree(e);
}

/* Whether kitty.ini's endings differ from those last applied (no file is
 * looked at): the cheap check before the configuration box's timer. */
int kitty_sp_endings_changed(void)
{
    char was[64];
    if (!kitty_sp_folder_store_writable())
        return 0;
    kitty_store_ending_applied(KI_FILEEXTENSIONAPPLIED, was, sizeof(was));
    if (stricmp(was, kitty_session_suffix()))
        return 1;
    kitty_store_ending_applied(KI_HOSTKEYEXTENSIONAPPLIED, was, sizeof(was));
    return stricmp(was, kitty_hostkey_suffix()) != 0;
}

void kitty_sp_endings_offer(HWND owner)
{
    struct ksp_endings *e;
    strbuf *q;
    if (!kitty_sp_endings_changed())
        return;
    e = snew(struct ksp_endings);
    memset(e, 0, sizeof(*e));
    kitty_store_ending_applied(KI_FILEEXTENSIONAPPLIED, e->swas, sizeof(e->swas));
    snprintf(e->snow, sizeof(e->snow), "%s", kitty_session_suffix());
    kitty_store_ending_applied(KI_HOSTKEYEXTENSIONAPPLIED, e->kwas, sizeof(e->kwas));
    snprintf(e->know, sizeof(e->know), "%s", kitty_hostkey_suffix());
    if (stricmp(e->swas, e->snow)) {
        e->ns = kitty_session_suffix_rename(e->swas, e->snow, 1, NULL);
        if (!e->ns)                     /* nothing to rename: just record it */
            kitty_store_ending_mark(KI_FILEEXTENSIONAPPLIED, e->snow);
    }
    if (stricmp(e->kwas, e->know)) {
        e->nk = kitty_store_hostkey_rename(1, NULL);
        if (!e->nk)
            kitty_store_ending_mark(KI_HOSTKEYEXTENSIONAPPLIED, e->know);
    }
    if (!e->ns && !e->nk) {
        sfree(e);
        return;
    }
    q = strbuf_new();
    put_fmt(q, "%s\n", KT_SP_ENDINGS_Q);
    if (e->ns) {
        put_byte(q, '\n');
        put_fmt(q, KT_SP_ENDINGS_Q_SESS, e->ns, ksp_ending_shown(e->swas),
                ksp_ending_shown(e->snow));
    }
    if (e->nk) {
        put_byte(q, '\n');
        put_fmt(q, KT_SP_ENDINGS_Q_KEYS, e->nk, ksp_ending_shown(e->kwas),
                ksp_ending_shown(e->know));
    }
    put_fmt(q, "\n\n%s", KT_SP_ENDINGS_Q_LEFT);
    if (e->nk && e->kwas[0]) {
        put_byte(q, '\n');
        put_fmt(q, KT_SP_ENDINGS_Q_OLDKEYS, e->kwas);
    }
    if (!kitty_confirm_modeless3(owner, KT_CAP_KITTYPP, q->s, NULL,
                                 KT_SP_ENDINGS_YES, KT_SP_ENDINGS_GOTO,
                                 KT_SP_ENDINGS_NO, ksp_endings_answer, e))
        sfree(e);                       /* not shown: put up again at the next start */
    strbuf_free(q);
}

/* ==== The tree's roots: KiTTY++ Settings, Session Panel ================= */

static void scb_panel_kitty_settings(struct controlbox *b, bool midsession)
{
    /* kitty_common.c's values, which this file has no header for */
    enum { KSET_SAVEMODE_REG = 0, KSET_SAVEMODE_FILE = 1, KSET_SAVEMODE_DIR = 2 };
    static const char *const storage = KSET_PATH("Storage & Backup");
    struct controlset *s;
    char line[1400], buf[4096];
    const char *ini = GetKittyIniFile();
    const char *sav = GetKittySavFile();
    int mode = GetIniFileFlag();
    /* the backup counts and the password policy are settings of the store
     * in charge: conf=no (kitty.ini) does not lock them */
    bool locked = GetReadOnlyFlag();

    if (midsession)
        return;

    ctrl_settitle(b, "Application/KiTTY++ Settings", KT_KSET_TITLE);
    s = ctrl_getset(b, "Application/KiTTY++ Settings", "intro", NULL);
    ctrl_text(s, KT_KSET_INTRO_WHOLE, HELPCTX(kitty_settings_tree));
    ctrl_text(s, KT_KSET_INTRO_WHERE, HELPCTX(kitty_settings_tree));

    ctrl_settitle(b, storage, KT_KSET_STORAGE_TITLE);

    /* The status: store, file, and whether writes are possible. ctrl_text
     * copies its string, so a line built here need not outlive the call. */
    s = ctrl_getset(b, storage, "status", KT_SP_STORAGE_THIS_KITTYPP);
    if (mode == KSET_SAVEMODE_DIR)
        snprintf(line, sizeof(line), KT_KSET_STORAGE_STORE_FOLDER,
                 ConfigDirectory ? ConfigDirectory : "");
    else if (mode == KSET_SAVEMODE_FILE)
        snprintf(line, sizeof(line), "%s", KT_KSET_STORAGE_STORE_SAV);
    else
        snprintf(line, sizeof(line), KT_KSET_STORAGE_STORE_REGISTRY,
                 kitty_registry_base());
    if (kitty_settings_policy_source(KI_SAVEMODE, -1) != KS_SOURCE_NONE)
        strncat(line, KT_KSET_STORAGE_POLICY_HELD, sizeof(line) - strlen(line) - 1);
    ctrl_text(s, line, HELPCTX(kitty_storage));
    if (!ini || !ini[0] || !existfile(ini))
        snprintf(line, sizeof(line), "%s", KT_KSET_STORAGE_INI_NONE);
    else
        snprintf(line, sizeof(line), KT_KSET_STORAGE_INI, ini);
    ctrl_text(s, line, HELPCTX(kitty_storage));
    /* KiTTY (hknet/KiTTY#56): where accepted host keys are kept. A folder
     * store's folder can be moved here; the registry store's key is shown
     * read-only, its Browse... greyed. */
    {
        dlgcontrol *c;
        ctrl_columns(s, 2, 75, 25);
        ksp_hostkeys_edit = ctrl_editbox(s, KT_SP_HOSTKEYS_FOLDER, NO_SHORTCUT, 65,
                                         HELPCTX(kitty_storage),
                                         kitty_sp_hostkeys_handler, P(NULL), P(NULL));
        ksp_hostkeys_edit->column = 0;
        c = ctrl_pushbutton(s, KT_SP_HOSTKEYS_BROWSE, NO_SHORTCUT, HELPCTX(kitty_storage),
                            kitty_sp_hostkeys_browse_handler, P(NULL));
        c->column = 1;
        c->align_next_to = ksp_hostkeys_edit;
        ctrl_columns(s, 1, 100);
        /* the host-key files' ending, and the session files' (hknet/KiTTY#56):
         * old KiTTY's hostkeyextension and fileextension; each Apply renames */
        ctrl_columns(s, 2, 75, 25);
        ksp_keyext_edit = ctrl_editbox(s, KT_SP_KEYEXT_LABEL, NO_SHORTCUT, 50,
                                       HELPCTX(kitty_storage),
                                       kitty_sp_keyext_edit_handler, P(NULL), P(NULL));
        ksp_keyext_edit->column = 0;
        c = ctrl_pushbutton(s, KT_SP_SUFFIX_APPLY, NO_SHORTCUT, HELPCTX(kitty_storage),
                            kitty_sp_keyext_apply_handler, P(NULL));
        c->column = 1;
        c->align_next_to = ksp_keyext_edit;
        ctrl_columns(s, 1, 100);
        ctrl_columns(s, 2, 75, 25);
        ksp_suffix_edit = ctrl_editbox(s, KT_SP_SUFFIX_LABEL, NO_SHORTCUT, 50,
                                       HELPCTX(kitty_storage),
                                       kitty_sp_suffix_edit_handler, P(NULL), P(NULL));
        ksp_suffix_edit->column = 0;
        c = ctrl_pushbutton(s, KT_SP_SUFFIX_APPLY, NO_SHORTCUT, HELPCTX(kitty_storage),
                            kitty_sp_suffix_apply_handler, P(NULL));
        c->column = 1;
        c->align_next_to = ksp_suffix_edit;
        ctrl_columns(s, 1, 100);
    }
    ctrl_checkbox(s, KT_SP_INHERIT_LABEL, NO_SHORTCUT, HELPCTX(kitty_storage),
                  kitty_sp_inherit_handler, P(NULL));
    ctrl_text(s, KT_SP_INHERIT_HELP, HELPCTX(kitty_storage));
    ctrl_columns(s, 2, 60, 40);
    ksp_nondefault_cb = ctrl_checkbox(s, KT_SP_NONDEFAULT_LABEL, NO_SHORTCUT,
                                      HELPCTX(kitty_storage),
                                      kitty_sp_nondefault_handler, P(NULL));
    ksp_nondefault_cb->column = 0;
    ksp_comment_btn = ctrl_pushbutton(s, KT_SP_COMMENT_DEFAULTS, NO_SHORTCUT,
                                      HELPCTX(kitty_storage),
                                      kitty_sp_comment_defaults_handler, P(NULL));
    ksp_comment_btn->column = 1;
    ksp_comment_btn->align_next_to = ksp_nondefault_cb;
    ctrl_columns(s, 1, 100);
    if (GetReadOnlyFlag())
        ctrl_text(s, kitty_store_ro_by_policy() ? KT_KSET_STORAGE_READONLY_POLICY
                                                : KT_KSET_STORAGE_READONLY,
                  HELPCTX(kitty_storage));
    if (kitty_inifile_noconf_blocks())
        ctrl_text(s, KT_KSET_STORAGE_NOCONF, HELPCTX(kitty_storage));

    /* The backups: the ONE count this store mode reads - a folder store
     * keeps portablebackupcount copies of itself, the registry modes keep
     * savbackupcount .sav exports - editable when a write can land, shown as
     * text when not. The other mode's key would be a field that does
     * nothing here, which is the confusion this tree exists to remove. */
    s = ctrl_getset(b, storage, "backups", KT_KSET_BACKUPS);
    {
        const bool dir = (mode == KSET_SAVEMODE_DIR);
        const char *key = dir ? "portablebackupcount" : "savbackupcount";
        if (!locked) {
            ctrl_editbox(s, dir ? KT_KSET_BACKUPS_DIR : KT_KSET_BACKUPS_REG,
                         NO_SHORTCUT, 20, HELPCTX(kitty_storage),
                         kitty_kset_backupcount_handler, P((char *)key), ED_STR);
        } else {
            snprintf(line, sizeof(line),
                     dir ? KT_KSET_BACKUPS_DIR_SHOWN : KT_KSET_BACKUPS_REG_SHOWN,
                     /* store-pairs: read param KiTTY KI_PORTABLEBACKUPCOUNT,KI_SAVBACKUPCOUNT - the count of this store mode */
                     kitty_kset_backupcount(key));
            ctrl_text(s, line, HELPCTX(kitty_storage));
        }
    }
    /* Where they go. A folder store copies itself under its own Backups
     * folder; the registry modes export the hive to timestamped files
     * beside the sav path. */
    if (mode == KSET_SAVEMODE_DIR)
        snprintf(line, sizeof(line), KT_KSET_BACKUPS_DIR_PATH,
                 ConfigDirectory ? ConfigDirectory : "");
    else
        snprintf(line, sizeof(line), KT_KSET_BACKUPS_SAV_PATH,
                 sav ? sav : "");
    ctrl_text(s, line, HELPCTX(kitty_storage));

    /* restrictacl: display only, on purpose. It is the one key read from
     * kitty.ini alone so that a stale registry value can never cancel a
     * hardening switch, and a control here would write to the registry. */

    /* The rest of what the store is: which hive, which session-file
     * extension, which legacy salt - display only, each would move or
     * strand data if edited here - and the folder store's password policy,
     * which is read at save time and so needs no running value. */
    s = ctrl_getset(b, storage, "identity", NULL);
    buf[0] = '\0';
    ReadParameterN(INIT_SECTION, KI_KICLASSNAME, buf, sizeof(buf));
    snprintf(line, sizeof(line), KT_KSET_STORAGE_KICLASS,
             buf[0] ? buf : KT_KSET_STORAGE_KICLASS_DEFAULT);
    ctrl_text(s, line, HELPCTX(kitty_storage));
    buf[0] = '\0';
    /* kitty.ini only, where it is written (kitty_params.c LoadParameters) */
    if (!readINI(GetKittyIniFile(), INIT_SECTION, KI_FILEEXTENSION, buf, sizeof(buf)))
        buf[0] = '\0';
    snprintf(line, sizeof(line), KT_KSET_STORAGE_FILEEXT, buf[0] ? buf : ".ktx");
    ctrl_text(s, line, HELPCTX(kitty_storage));
    buf[0] = '\0';
    ReadParameterN(INIT_SECTION, KI_CRYPTSALT, buf, sizeof(buf));
    snprintf(line, sizeof(line), KT_KSET_STORAGE_CRYPTSALT, buf[0] ? buf : "0");
    ctrl_text(s, line, HELPCTX(kitty_storage));
    if (mode == KSET_SAVEMODE_DIR) {
        s = ctrl_getset(b, storage, "passwords", KT_KSET_STORAGE_PWGROUP);
        if (!locked) {
            KSET_DROPLIST(s, KT_KSET_STORAGE_PWPROT, KI_PORTABLEPASSWORDPROTECTION, kitty_storage);
            ctrl_text(s, KT_KSET_STORAGE_PWPROT_NOTE, HELPCTX(kitty_storage));
        }
    }

    /* Storage & Backup > KiTTY.ini: the file itself, read-only. */
    scb_panel_iniview(b, ini);

    scb_panel_kitty_settings_leaves(b);
}

/*
 * Application > Config Window > Session panel (was "Session parameter").
 *
 * The saved-session list and what it offers, kept apart from the window that
 * happens to draw it: Config Window is about the window - its colours, its
 * size, its tree - and these are about sessions. They were together while
 * there was only one panel to put them on.
 */
static void scb_panel_session_parameter(struct controlbox *b, bool midsession)
{
    struct controlset *s;

    if (midsession)
        return;

    ctrl_settitle(b, "Application/Config Window/Session Panel", KT_SESSION_PARAMETER_THE_SESSION_LIST);

    s = ctrl_getset(b, "Application/Config Window/Session Panel", "list", KT_SESSION_PARAMETER_THE_LIST);
    ctrl_editbox(s, KT_SESSION_PARAMETER_LENGTH_IN_ROWS_7, NO_SHORTCUT, 30,
                 HELPCTX(kitty_folders), kitty_cfgwin_num_handler, P(KI_CONFIGBOX_HEIGHT),
                 ED_STR);
    ctrl_droplist(s, KT_SESSION_PARAMETER_SHOW_DEFAULT_SETTINGS, NO_SHORTCUT, 55,
                  HELPCTX(kitty_folders), kitty_cfgwin_defaultrow_handler, P(NULL));
    ctrl_pushbutton(s, KT_SESSION_PARAMETER_RESET_DEFAULT, NO_SHORTCUT,
                    HELPCTX(kitty_folders), kitty_reset_default_handler, P(NULL));
    /* the Session panel keeps the value of its build (kitty_config_session.c,
     * kitty_folder_rows_window): a click takes effect at the next start */
    ctrl_checkbox(s, KT_SESSION_PARAMETER_SHOW_FOLDERS_AS_ROWS_NOT,
                  NO_SHORTCUT, HELPCTX(kitty_folders),
                  kitty_cfgwin_flag_handler, P(KI_CONFIGBOX_FOLDERNAVIGATION));
    ctrl_checkbox(s, KT_SESSION_PARAMETER_SEARCH_THE_LIST_AS_YOU,
                  NO_SHORTCUT, HELPCTX(kitty_folders),
                  kitty_cfgwin_flag_handler, P(KI_CONFIGBOX_FILTER));
    /* the Delete button, the list's Delete menu item and the Del key */
    ctrl_checkbox(s, KT_SESSION_PARAMETER_CONFIRM_DELETE,
                  NO_SHORTCUT, HELPCTX(kitty_folders),
                  kitty_cfgwin_flag_handler, P(KI_CONFIGBOX_CONFIRMDELETE));

    s = ctrl_getset(b, "Application/Config Window/Session Panel", "opening", KT_SESSION_PARAMETER_OPENING);
    ctrl_checkbox(s, KT_SESSION_PARAMETER_OPEN_ON_THE_LAST_USED,
                  NO_SHORTCUT, HELPCTX(kitty_quickconnect),
                  kitty_cfgwin_flag_handler, P(KI_CONFIGBOX_LOADLASTSESSION));
    ctrl_text(s, KT_SESSION_PARAMETER_QUICK_CONNECT_STARTS_EVERY_KITTY,
              HELPCTX(kitty_quickconnect));
    ctrl_droplist(s, KT_SESSION_PARAMETER_DOUBLE_CLICK_A_SESSION, NO_SHORTCUT, 55,
                  HELPCTX(kitty_quickconnect), kitty_cfgwin_dblclick_handler, P(NULL));
    /* Enter and the default button follow the same setting (hknet/KiTTY#101) */
    ctrl_text(s, KT_SESSION_PARAMETER_DOUBLE_CLICK_ENTER_TOO, HELPCTX(kitty_quickconnect));

    s = ctrl_getset(b, "Application/Config Window/Session Panel", "proxy", KT_SESSION_PARAMETER_PROXY);
    ctrl_droplist(s, KT_SESSION_PARAMETER_SHOW_THE_PROXY_CHOOSER, NO_SHORTCUT, 55,
                  HELPCTX(kitty_folders), kitty_cfgwin_proxysel_handler, P(NULL));
    /* Stated here because "Never" does more than hide one droplist. */
    ctrl_text(s, KT_SESSION_PARAMETER_NEVER_ALSO_HIDES_THE_EDIT, HELPCTX(kitty_folders));
}

/*
 * The APPLICATION tab's panels (KiTTY).
 *
 * These are settings about the program, not about the session in front of
 * you, and they are reached through the Session | Application tabs above the
 * category tree rather than by a root in the session tree. Their paths carry
 * an "Application/" prefix, which is how the tree build distinguishes the two
 * tabs; the prefix is stripped when the items are inserted, so the tree shows
 * "Updates" rather than "Application/Updates" under a tab already called
 * Application.
 *
 * "Check for updates" is the [KiTTY] checkupdate key
 * (kitty_check_update_enabled in kitty_win.c); the CONF_check_update_startup
 * option only remains so that saved sessions carrying CheckUpdateStartup
 * still load.
 */
/*
 * Application > Migration: the sessions in the old hives, and Import.
 *
 * The list is not the saved-session list. That one answers "what can I open",
 * so it hides a foreign session behind a session of ours with the same name
 * and disappears entirely when the show-old-sessions switch is off - and both
 * of those are sessions this panel still has to be able to import.
 */
struct import_data {
    dlgcontrol *listbox;
    dlgcontrol *banner;
    struct kitty_foreign_list *found;
};

/* ==== Migration, the ini and store moves ================================ */

static void import_say(struct import_data *im, dlgparam *dlg, const char *what)
{
    if (im && im->banner)
        dlg_label_change(im->banner, dlg, what);
}

static void kitty_import_list_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                      void *data, int event)
{
    struct import_data *im = (struct import_data *)ctrl->context.p;
    int i;

    if (event != EVENT_REFRESH || !im)
        return;
    /* Re-read the hives on every refresh: an import adds no row (the source is
     * left alone) but a delete from the session list removes one. */
    kitty_foreign_list_free(im->found);
    im->found = kitty_foreign_sessions();

    dlg_update_start(ctrl, dlg);
    dlg_listbox_clear(ctrl, dlg);
    for (i = 0; i < im->found->n; i++) {
        char *row = dupprintf("%s\t%s", im->found->items[i].name,
                              kitty_foreign_hive_label(im->found->items[i].hive));
        dlg_listbox_addwithid(ctrl, dlg, row, i);
        sfree(row);
    }
    dlg_update_done(ctrl, dlg);
}

static void kitty_import_action_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                        void *data, int event)
{
    struct import_data *im = (struct import_data *)ctrl->context.p;
    struct kitty_namelist dropped;
    strbuf *names;
    int i, done = 0, failed = 0;

    if (kitty_cfg_ro_control(ctrl, dlg, event))
        return;                        /* readonly=yes: greyed */
    if (event != EVENT_ACTION || !im || !im->found || !im->listbox)
        return;

    memset(&dropped, 0, sizeof(dropped));
    names = strbuf_new();
    for (i = 0; i < im->found->n; i++) {
        char *got;
        int which;
        if (!dlg_listbox_issel(im->listbox, dlg, i))
            continue;
        /* The row carries the index it was filled from. Reading the row rather
         * than trusting the loop counter is what keeps this honest if the two
         * ever stop being filled in one pass - and an out-of-range answer
         * (LB_ERR) is then a row to skip rather than a wild read. */
        which = dlg_listbox_getid(im->listbox, dlg, i);
        if (which < 0 || which >= im->found->n)
            continue;
        got = kitty_import_foreign_session(im->found->items[which].name,
                                           im->found->items[which].hive,
                                           &dropped);
        if (!got) {
            failed++;
            continue;
        }
        if (done)
            put_dataz(names, ", ");
        put_dataz(names, got);
        sfree(got);
        done++;
    }

    if (!done && !failed) {
        strbuf_free(names);
        kitty_namelist_clear(&dropped);
        import_say(im, dlg, KT_MIG_IMP_NOSEL);
        return;
    }

    /* The saved-session list gains the copies at once, rather than at the next
     * configuration window. */
    if (done && session_filter_ssd) {
        get_sesslist(&session_filter_ssd->sesslist, false);
        get_sesslist(&session_filter_ssd->sesslist, true);
        kitty_session_folder_cache_clear();
        dlg_refresh(session_filter_ssd->listbox, dlg);
    }

    /*
     * ONE summary for the whole import, not a message per session: the names
     * the copies got (they differ from the originals where the name was taken)
     * and, once, the settings that were left behind.
     */
    {
        strbuf *msg = strbuf_new();
        if (done)
            put_fmt(msg, KT_MIG_BOX_OK, done, done == 1 ? "" : "s", names->s);
        if (failed)
            put_fmt(msg, KT_MIG_BOX_FAILED, failed, failed == 1 ? "" : "s");
        if (dropped.n) {
            char *list = kitty_namelist_join(&dropped, ", ");
            put_fmt(msg, KT_MIG_BOX_DROPPED, list);
            put_dataz(msg, KT_MIG_BOX_SEEHELP);
            sfree(list);
        }
        MessageBoxA(kitty_cfg_modal_owner(), msg->s, KT_MIG_BOX_TITLE,
                    MB_OK | MB_ICONINFORMATION);
        strbuf_free(msg);
    }

    import_say(im, dlg, done ? KT_MIG_IMP_DONE : KT_MIG_IMP_NONE);
    strbuf_free(names);
    kitty_namelist_clear(&dropped);
}

/*
 * The line every Application panel ends with, EXCEPT the two that are not
 * true of: Named Proxies and the CA editor both hold an edit until Save.
 * One helper rather than a line copied into each panel, so it can be reworded
 * or dropped in one place.
 */
/* Application > Migration: the whole-store Export all / Import all pair
 * (context 0 = export, 1 = import). The work lives in kitty_bridge.c; the
 * import refresh reaches the Session panel's list through the same ssd the
 * button distribution uses. */
/* Application > Migration > KiTTY++ Storage: the two store moves of
 * kitty_storemove.c. Taking a folder store in changes the session list. */
static void kitty_inimig_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                 void *data, int event)
{
    (void)data;
    if (ctrl->context.i == 1 && kitty_cfg_ro_control(ctrl, dlg, event))
        return;                        /* readonly=yes: Take... greyed */
    if (event != EVENT_ACTION)
        return;
    if (ctrl->context.i == 0) {
        kitty_make_portable_copy(GetActiveWindow());
    } else {
        struct sessionsaver_data *ssd = kitty_session_ssd;
        kitty_take_folder_store(GetActiveWindow());
        if (ssd && ssd->listbox) {
            get_sesslist(&ssd->sesslist, false);
            get_sesslist(&ssd->sesslist, true);
            kitty_session_folder_cache_clear();
            dlg_refresh(ssd->listbox, dlg);
        }
        kitty_notify_launcher_sessions_changed();
    }
}

static void kitty_storexfer_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                    void *data, int event)
{
    (void)data;
    if (ctrl->context.i == 1 && kitty_cfg_ro_control(ctrl, dlg, event))
        return;                        /* readonly=yes: Import all greyed */
    if (event != EVENT_ACTION)
        return;
    if (ctrl->context.i == 0) {
        kitty_export_all_sessions(GetActiveWindow());
    } else {
        struct sessionsaver_data *ssd = kitty_session_ssd;
        kitty_import_sessions(GetActiveWindow());
        if (ssd && ssd->listbox) {
            get_sesslist(&ssd->sesslist, false);
            get_sesslist(&ssd->sesslist, true);
            kitty_session_folder_cache_clear();
            dlg_refresh(ssd->listbox, dlg);
        }
        kitty_notify_launcher_sessions_changed();
    }
}

/* ---- Migration > (old) KiTTY Folders ------------------------------------ */

static int migf_refreshing = 0;        /* dlg_editbox_set fires VALCHANGE */

/* The folder typed or chosen as the target, cleaned the way the Session
 * panel cleans a new folder name; KiTTYimport when the field is empty. */
static char *migf_target_folder(struct migf_data *m, dlgparam *dlg)
{
    /* the name whole: it was cut at 256 bytes, and the sessions went into
     * a folder of the cut name */
    char *t = m->target ? dlg_editbox_get(m->target, dlg) : NULL;
    char *folder = dupstr((t && *t) ? t : KT_MIGF_DEFAULT_FOLDER);
    sfree(t);
    CleanFolderName(folder);
    if (!folder[0]) {
        sfree(folder);
        folder = dupstr(KT_MIGF_DEFAULT_FOLDER);
    }
    return folder;
}

/* m->root / m->folder take over v (the old value freed) */
static void migf_set(char **slot, char *v)
{
    sfree(*slot);
    *slot = v;
}

/* The box is closing: the panel's own memory goes with it, and whoever
 * else hooked the close still gets its call. */
static void (*migf_prev_closing_hook)(void) = NULL;
static void migf_box_closing(void)
{
    struct migf_data *m = kitty_migf_active;
    if (m) {
        migf_set(&m->root, NULL);
        migf_set(&m->folder, NULL);
        kitty_folder_scan_free(m->found);
        m->found = NULL;
    }
    kitty_migf_active = NULL;
    if (migf_prev_closing_hook)
        migf_prev_closing_hook();
}

/* Session | Path | Target | State, one row per file found. The target name
 * is worked out here, row by row, exactly as the import will hand it out -
 * names this list already claimed count as taken - so the column shows what
 * WILL happen. */
static void migf_fill_list(struct migf_data *m, dlgparam *dlg)
{
    struct kitty_namelist taken;
    int i;

    if (!m->listbox)
        return;
    memset(&taken, 0, sizeof(taken));
    dlg_update_start(m->listbox, dlg);
    dlg_listbox_clear(m->listbox, dlg);
    /* Row 0 is the column header (listbox.headerrow): id -1, so every
     * loop over selected rows skips it. */
    dlg_listbox_addwithid(m->listbox, dlg, KT_MIGF_COL_HEAD, -1);
    for (i = 0; m->found && i < m->found->n; i++) {
        struct kitty_folder_scan_item *it = &m->found->items[i];
        char *target = kitty_import_folder_target_name(it->name, it->folder, &taken);
        const char *state =
            it->state == KFS_UNREADABLE    ? KT_MIGF_ST_UNREADABLE :
            it->state == KFS_PASSWORD      ? KT_MIGF_ST_PASSWORD :
            it->state == KFS_PASSWORD_MPW  ? KT_MIGF_ST_MPW :
            (target && strcmp(target, it->name)) ? KT_MIGF_ST_EXISTS : KT_MIGF_ST_READY;
        /* Path LAST, and relative to the scanned folder: the tab stops align
         * the three short columns, and the one of any length runs off the
         * end where it pushes nothing. */
        const char *rel = it->path;
        size_t rootlen = m->root ? strlen(m->root) : 0;
        if (rootlen && !_strnicmp(rel, m->root, rootlen) && rel[rootlen] == '\\')
            rel += rootlen + 1;
        char *row = dupprintf("%s\t%s\t%s\t%s\t%s", it->name, state,
                              it->folder, target ? target : "", rel);
        dlg_listbox_addwithid(m->listbox, dlg, row, i);
        sfree(row);
        if (target && it->state != KFS_UNREADABLE)
            kitty_namelist_add(&taken, target);
        sfree(target);
    }
    dlg_update_done(m->listbox, dlg);
    kitty_namelist_clear(&taken);
}

static void migf_say(struct migf_data *m, dlgparam *dlg, const char *what)
{
    if (m->banner)
        dlg_label_change(m->banner, dlg, what);
}

static void kitty_migf_handler(dlgcontrol *ctrl, dlgparam *dlg,
                               void *data, int event)
{
    struct migf_data *m = (struct migf_data *)ctrl->context.p;
    int which = ctrl->context2.i;      /* 0 folder box, 1 browse, 2 scan,
                                          3 target combo, 4 assign, 5 list,
                                          6 import, 7 suffix */
    if (!m)
        return;

    switch (which) {
      case 0:                          /* the folder to scan */
        if (event == EVENT_REFRESH) {
            migf_refreshing = 1;
            dlg_editbox_set(ctrl, dlg, m->root ? m->root : "");
            migf_refreshing = 0;
        } else if (event == EVENT_VALCHANGE && !migf_refreshing) {
            migf_set(&m->root, dlg_editbox_get(ctrl, dlg));   /* whole */
        }
        break;

      case 1:                          /* Browse... */
        if (event == EVENT_ACTION) {
            /* the folder picked whole: the picker wrote up to 4096 bytes
             * into a buffer of 520 */
            char *dir = kitty_pick_dir_dup(dlg->hwnd, NULL, NULL);
            if (dir && !dir[0]) { sfree(dir); dir = NULL; }
            if (dir) {
                char *suf;
                migf_set(&m->root, dir);
                if (m->folderbox)
                    dlg_refresh(m->folderbox, dlg);
                /* The suffix that store was kept with, when it records one. */
                suf = kitty_store_suffix_of(m->root);
                snprintf(m->suffix, sizeof(m->suffix), "%s", suf);
                sfree(suf);
                if (m->suffixbox)
                    dlg_refresh(m->suffixbox, dlg);
            }
        }
        break;

      case 2:                          /* Scan */
        if (event == EVENT_ACTION) {
            char *folder;
            strbuf *line;
            if (!m->root || !m->root[0]) { migf_say(m, dlg, KT_MIGF_NO_FOLDER); break; }
            if (!existdirectory(m->root)) { migf_say(m, dlg, KT_MIGF_NOT_A_DIR); break; }
            folder = migf_target_folder(m, dlg);
            kitty_folder_scan_free(m->found);
            m->found = kitty_scan_folder_store(m->root, folder);
            sfree(folder);
            /* A typed folder gets its suffix looked up here, unless one was
             * typed already. */
            if (!m->suffix[0]) {
                char *suf = kitty_store_suffix_of(m->root);
                snprintf(m->suffix, sizeof(m->suffix), "%s", suf);
                sfree(suf);
                /* No store setting gives one, and every file ends in .ktx:
                 * an Export all folder, whose names must not keep the ending. */
                if (!m->suffix[0] && kitty_folder_scan_all_end_in(m->found, ".ktx"))
                    snprintf(m->suffix, sizeof(m->suffix), "%s", ".ktx");
                if (m->suffixbox)
                    dlg_refresh(m->suffixbox, dlg);
            }
            kitty_folder_scan_set_suffix(m->found, m->suffix);
            migf_fill_list(m, dlg);
            line = strbuf_new();
            if (m->found->n)
                put_fmt(line, KT_MIGF_FOUND, m->found->n, m->found->n == 1 ? "" : "s",
                        m->found->dirs_seen, m->found->dirs_seen == 1 ? "" : "s");
            else
                put_dataz(line, KT_MIGF_FOUND_NONE);
            if (m->found->hit_depth)
                put_fmt(line, KT_MIGF_LIMIT_DEPTH, KFS_MAX_DEPTH);
            if (m->found->hit_count)
                put_fmt(line, KT_MIGF_LIMIT_COUNT, KFS_MAX_FILES);
            migf_say(m, dlg, line->s);
            strbuf_free(line);
        }
        break;

      case 7:                          /* Suffix to remove from file names */
        if (event == EVENT_REFRESH) {
            migf_refreshing = 1;
            dlg_editbox_set(ctrl, dlg, m->suffix);
            migf_refreshing = 0;
        } else if (event == EVENT_VALCHANGE && !migf_refreshing) {
            char *s = dlg_editbox_get(ctrl, dlg);
            snprintf(m->suffix, sizeof(m->suffix), "%s", s);
            sfree(s);
            /* The list shows the names as they will be imported. */
            if (m->found) {
                kitty_folder_scan_set_suffix(m->found, m->suffix);
                migf_fill_list(m, dlg);
            }
        }
        break;

      case 3:                          /* Import into folder: */
        if (event == EVENT_REFRESH) {
            int i;
            dlg_update_start(ctrl, dlg);
            dlg_listbox_clear(ctrl, dlg);
            dlg_listbox_add(ctrl, dlg, KT_MIGF_DEFAULT_FOLDER);
            for (i = 0; FolderList && FolderList[i]; i++)
                if (FolderList[i][0] && strcmp(FolderList[i], KT_MIGF_DEFAULT_FOLDER))
                    dlg_listbox_add(ctrl, dlg, FolderList[i]);
            /* What the user typed or picked survives a refresh; only a box
             * that never had a value shows the default. */
            if (!m->folder || !m->folder[0])
                migf_set(&m->folder, dupstr(KT_MIGF_DEFAULT_FOLDER));
            migf_refreshing = 1;
            dlg_editbox_set(ctrl, dlg, m->folder);
            migf_refreshing = 0;
            dlg_update_done(ctrl, dlg);
        } else if ((event == EVENT_VALCHANGE || event == EVENT_SELCHANGE) &&
                   !migf_refreshing) {
            migf_set(&m->folder, dlg_editbox_get(ctrl, dlg));   /* whole */
        }
        break;

      case 4:                          /* Assign to selected */
        if (event == EVENT_ACTION) {
            char *folder;
            int i, n = 0;
            if (!m->found || !m->listbox) { migf_say(m, dlg, KT_MIGF_NOSEL); break; }
            folder = migf_target_folder(m, dlg);
            /* Rows = the header + one per file: the loop runs over ROWS. */
            for (i = 0; i <= m->found->n; i++) {
                int id;
                if (!dlg_listbox_issel(m->listbox, dlg, i))
                    continue;
                id = dlg_listbox_getid(m->listbox, dlg, i);
                if (id < 0 || id >= m->found->n)
                    continue;
                sfree(m->found->items[id].folder);
                m->found->items[id].folder = dupstr(folder);
                n++;
            }
            sfree(folder);
            migf_fill_list(m, dlg);
            migf_say(m, dlg, n ? KT_MIGF_ASSIGNED : KT_MIGF_NOSEL);
        }
        break;

      case 5:                          /* the list */
        if (event == EVENT_REFRESH) {
            migf_fill_list(m, dlg);
        } else if (event == EVENT_SELCHANGE) {
            /* The header row cannot be selected: a click on it (or a
             * select-all) is undone at once. */
            HWND h = kitty_cfg_ctrl_hwnd(ctrl);
            if (h && SendMessage(h, LB_GETSEL, 0, 0) > 0)
                SendMessage(h, LB_SETSEL, FALSE, 0);
        }
        break;

      case 6:                          /* Import selected */
        if (kitty_cfg_ro_control(ctrl, dlg, event))
            break;                     /* readonly=yes: greyed */
        if (event == EVENT_ACTION) {
            struct kitty_namelist dropped, taken;
            strbuf *names;
            char *store_pass = NULL;   /* the source store's master password, or NULL */
            int i, done = 0, failed = 0, nopw = 0;

            if (!m->found || !m->listbox) { migf_say(m, dlg, KT_MIGF_NOSEL); break; }
            memset(&dropped, 0, sizeof(dropped));
            memset(&taken, 0, sizeof(taken));
            /*
             * The source store's master password, prompted for ONCE per
             * import and only when a selected row needs it. The import's own
             * prompt and the import's own key: our store's unlock is not
             * touched. Three tries against the first such file; cancel or
             * three misses and those sessions import without their passwords.
             */
            {
                const char *probe = NULL;
                for (i = 0; i <= m->found->n && !probe; i++) {
                    int id;
                    if (!dlg_listbox_issel(m->listbox, dlg, i))
                        continue;
                    id = dlg_listbox_getid(m->listbox, dlg, i);
                    if (id >= 0 && id < m->found->n &&
                        m->found->items[id].state == KFS_PASSWORD_MPW)
                        probe = m->found->items[id].path;
                }
                store_pass = NULL;
                for (int tries = 0; probe && tries < 3 && !store_pass; tries++) {
                    char *p = kitty_mpw_gui_ask_import(dlg->hwnd, KT_MIGF_MPW_PROMPT);
                    if (!p)
                        break;                       /* cancelled: import without */
                    if (kitty_import_store_pass_fits(probe, p))
                        store_pass = p;
                    else {
                        smemclr(p, strlen(p));
                        free(p);
                    }
                }
            }
            names = strbuf_new();
            for (i = 0; i <= m->found->n; i++) {   /* rows: header + files */
                struct kitty_folder_scan_item *it;
                char *target;
                bool lost = false;
                int id;
                if (!dlg_listbox_issel(m->listbox, dlg, i))
                    continue;
                id = dlg_listbox_getid(m->listbox, dlg, i);
                if (id < 0 || id >= m->found->n)
                    continue;
                it = &m->found->items[id];
                if (it->state == KFS_UNREADABLE) { failed++; continue; }
                target = kitty_import_folder_target_name(it->name, it->folder, &taken);
                if (!target || !kitty_import_file_session(it->path, target, it->folder,
                                                          store_pass, &dropped, &lost)) {
                    sfree(target);
                    failed++;
                    continue;
                }
                kitty_namelist_add(&taken, target);
                if (done)
                    put_dataz(names, ", ");
                put_dataz(names, target);
                sfree(target);
                done++;
                if (lost)
                    nopw++;
            }
            if (!done && !failed) {
                strbuf_free(names);
                kitty_namelist_clear(&dropped);
                kitty_namelist_clear(&taken);
                migf_say(m, dlg, KT_MIGF_NOSEL);
                break;
            }
            if (done) {
                /* The Session panel is out of date now: the list has new rows,
                 * the folder combo (or the folder rows) a new folder, and the
                 * name box may hold a session that no longer sits where it
                 * did. The same three refreshes a folder change makes; the
                 * launcher is notified as well. */
                struct sessionsaver_data *ssd = kitty_session_ssd;
                InitFolderList();
                if (ssd && ssd->listbox) {
                    get_sesslist(&ssd->sesslist, false);
                    get_sesslist(&ssd->sesslist, true);
                    kitty_session_folder_cache_clear();
                    if (ssd->editbox)    dlg_refresh(ssd->editbox, dlg);
                    if (ssd->folderlist) dlg_refresh(ssd->folderlist, dlg);
                    dlg_refresh(ssd->listbox, dlg);
                }
                kitty_notify_launcher_sessions_changed();
                if (m->target)
                    dlg_refresh(m->target, dlg);
            }
            {
                strbuf *msg = strbuf_new();
                if (done)
                    put_fmt(msg, KT_MIGF_BOX_OK, done, done == 1 ? "" : "s", names->s);
                if (nopw)
                    put_fmt(msg, KT_MIGF_BOX_NOPW, nopw);
                if (failed)
                    put_fmt(msg, KT_MIGF_BOX_FAILED, failed, failed == 1 ? "" : "s");
                if (dropped.n) {
                    char *list = kitty_namelist_join(&dropped, ", ");
                    put_fmt(msg, KT_MIG_BOX_DROPPED, list);
                    put_dataz(msg, KT_MIG_BOX_SEEHELP);
                    sfree(list);
                }
                MessageBoxA(kitty_cfg_modal_owner(), msg->s, KT_MIGF_BOX_TITLE,
                            MB_OK | MB_ICONINFORMATION);
                strbuf_free(msg);
            }
            migf_fill_list(m, dlg);    /* "already exists" is true now */
            migf_say(m, dlg, done ? KT_MIGF_DONE : KT_MIGF_NONE);
            strbuf_free(names);
            kitty_namelist_clear(&dropped);
            kitty_namelist_clear(&taken);
            if (store_pass) { smemclr(store_pass, strlen(store_pass)); free(store_pass); }
        }
        break;
    }
}

static void scb_panel_folder_import(struct controlbox *b)
{
    static const char *const path = KCFG_PATH_OLD_FOLDERS;
    struct migf_data *m;
    struct controlset *s;
    dlgcontrol *c;

    m = (struct migf_data *)ctrl_alloc(b, sizeof(*m));
    memset(m, 0, sizeof(*m));
    kitty_migf_active = m;
    if (kitty_cfg_box_closing_hook != migf_box_closing) {
        migf_prev_closing_hook = kitty_cfg_box_closing_hook;
        kitty_cfg_box_closing_hook = migf_box_closing;
    }

    ctrl_settitle(b, path, KT_MIGF_TITLE);

    s = ctrl_getset(b, path, "scan", KT_MIGF_SCAN_GROUP);
    ctrl_text(s, KT_MIGF_SCAN_INTRO, HELPCTX(kitty_import_folders));
    m->folderbox = ctrl_editbox(s, KT_MIGF_FOLDER, NO_SHORTCUT, 100,
                                HELPCTX(kitty_import_folders),
                                kitty_migf_handler, P(m), I(0));
    /* KiTTY (hknet/KiTTY#56): the old store's session file suffix. */
    m->suffixbox = ctrl_editbox(s, KT_MIGF_SUFFIX, NO_SHORTCUT, 30,
                                HELPCTX(kitty_import_folders),
                                kitty_migf_handler, P(m), I(7));
    ctrl_columns(s, 2, 50, 50);
    c = ctrl_pushbutton(s, KT_MIGF_BROWSE, NO_SHORTCUT, HELPCTX(kitty_import_folders),
                        kitty_migf_handler, P(m));
    c->context2 = I(1); c->column = 0;
    c = ctrl_pushbutton(s, KT_MIGF_SCAN, NO_SHORTCUT, HELPCTX(kitty_import_folders),
                        kitty_migf_handler, P(m));
    c->context2 = I(2); c->column = 1;
    ctrl_columns(s, 1, 100);

    s = ctrl_getset(b, path, "target", KT_MIGF_TARGET_GROUP);
    m->target = ctrl_combobox(s, KT_MIGF_TARGET, NO_SHORTCUT, 60,
                              HELPCTX(kitty_import_folders),
                              kitty_migf_handler, P(m), I(3));
    ctrl_text(s, KT_MIGF_TARGET_NOTE, HELPCTX(kitty_import_folders));
    ctrl_columns(s, 2, 50, 50);
    c = ctrl_pushbutton(s, KT_MIGF_ASSIGN, NO_SHORTCUT, HELPCTX(kitty_import_folders),
                        kitty_migf_handler, P(m));
    c->context2 = I(4); c->column = 1;
    ctrl_columns(s, 1, 100);

    s = ctrl_getset(b, path, "list", KT_MIGF_LIST_GROUP);
    m->listbox = ctrl_listbox(s, NULL, NO_SHORTCUT, HELPCTX(kitty_import_folders),
                              kitty_migf_handler, P(m));
    m->listbox->context2 = I(5);
    m->listbox->listbox.height = 6;    /* the floor; the fill hook grows it */
    m->listbox->listbox.multisel = 1;
    m->listbox->listbox.headerrow = true;   /* row 0 = the column header */
    m->listbox->listbox.ncols = 5;
    m->listbox->listbox.percentages = snewn(5, int);
    m->listbox->listbox.percentages[0] = 20;   /* Session */
    m->listbox->listbox.percentages[1] = 20;   /* State */
    m->listbox->listbox.percentages[2] = 14;   /* Folder */
    m->listbox->listbox.percentages[3] = 22;   /* Saved as */
    m->listbox->listbox.percentages[4] = 24;   /* Path */
    /* The result line and the button share one row, directly under the
     * list: a line of its own put the button a full row further down. */
    ctrl_columns(s, 2, 60, 40);
    m->banner = ctrl_text(s, " ", HELPCTX(kitty_import_folders));
    m->banner->column = 0;
    c = ctrl_pushbutton(s, KT_MIGF_IMPORT, NO_SHORTCUT, HELPCTX(kitty_import_folders),
                        kitty_migf_handler, P(m));
    c->context2 = I(6); c->column = 1;
    ctrl_columns(s, 1, 100);
}

/* ==== The Application tab's root panels ================================= */

void scb_panel_application(struct controlbox *b, bool midsession)
{
    struct controlset *s;

    if (midsession)
        return;                        /* no application tab mid-session */
    {
        /* [ConfigBox] applicationsettings=no: no Application tab at all. The
         * tab strip already degrades to one tab when no Application/ path
         * exists (it is how the stock variants behave), and the jumps to
         * those panels check the strip before going. */
        if (!GetConfigBoxApplicationSettingsFlag())
            return;
    }

    /* The named-proxy editor, which used to be a pop-up window. */
    kitty_proxy_build_panel(b);

    scb_panel_config_window(b, midsession);
    scb_panel_session_parameter(b, midsession);
    scb_panel_kitty_settings(b, midsession);   /* includes Transfers & Tools */
    scb_panel_security(b, midsession);

    /*
      * Migration: moving sessions between installations. The whole-store
      * Export all / Import all pair leads, because it concerns every install;
      * the foreign-hive blocks below it appear only on registry-backed
      * installs whose old hives actually hold sessions - a portable store has
      * no foreign hive to reveal, and an empty switch explains nothing.
      */
    {
        ctrl_settitle(b, "Application/Migration", KT_MIG_TITLE);
        s = ctrl_getset(b, "Application/Migration", "storexfer",
                        KT_MIG_STORE_GROUP);
        ctrl_columns(s, 2, 50, 50);
        {
            dlgcontrol *c2;
            /* help: this panel's section, which describes them (they left
             * the Session panel, whose section 4.1.2 F1 still opened) */
            c2 = ctrl_pushbutton(s, KT_SESSION_EXPORT_ALL, NO_SHORTCUT,
                                 HELPCTX(kitty_import_sessions),
                                 kitty_storexfer_handler, I(0));
            c2->column = 0;
            c2 = ctrl_pushbutton(s, KT_SESSION_IMPORT_ALL, NO_SHORTCUT,
                                 HELPCTX(kitty_import_sessions),
                                 kitty_storexfer_handler, I(1));
            c2->column = 1;
        }
        ctrl_columns(s, 1, 100);

        /* KiTTY (hknet/KiTTY#55): the session/folder editor - moving many
         * sessions between folders - lives here as well as under the
         * session list, and beside it the alignment of sessions filed by
         * their Folder value only (Arrange, which left Manage Sessions). */
        s = ctrl_getset(b, "Application/Migration", "organize",
                        KT_SP_ORG_MIGRATION_GROUP);
        ctrl_columns(s, 2, 50, 50);
        {
            dlgcontrol *c3 = ctrl_pushbutton(s, KT_SP_ORG_MIGRATION, NO_SHORTCUT,
                                             HELPCTX(kitty_import_sessions),
                                             kitty_sessorg_handler, P(NULL));
            c3->column = 0;
            c3 = ctrl_pushbutton(s, KT_SP_ORG_ALIGN, NO_SHORTCUT,
                                 HELPCTX(kitty_import_sessions),
                                 kitty_arrange_handler, P(NULL));
            c3->column = 1;
        }
        ctrl_columns(s, 1, 100);

        if (GetIniFileFlag() == 0 /* SAVEMODE_REG */ &&
            kitty_has_foreign_sessions()) {
            s = ctrl_getset(b, "Application/Migration", "foreign",
                            KT_MIG_OLD_GROUP);
            ctrl_text(s, KT_MIG_OLD_INTRO, HELPCTX(kitty_import_sessions));
            ctrl_checkbox(s, KT_MIG_SHOW_BOX, NO_SHORTCUT, HELPCTX(kitty_import_sessions),
                          kitty_showforeign_handler, P(NULL));
            /* The switch also gates loading by name (open_settings_r), so a
             * hidden old session is not found by -load either - stated here,
             * where the switch is. */
            ctrl_text(s, KT_MIG_SHOW_NOTE, HELPCTX(kitty_import_sessions));

            {
                struct import_data *im = (struct import_data *)
                    ctrl_alloc(b, sizeof(struct import_data));
                memset(im, 0, sizeof(*im));

                s = ctrl_getset(b, "Application/Migration", "import",
                                KT_MIG_IMP_GROUP);
                ctrl_text(s, KT_MIG_IMP_INTRO, HELPCTX(kitty_import_sessions));
                im->listbox = ctrl_listbox(s, NULL, NO_SHORTCUT,
                                           HELPCTX(kitty_import_sessions),
                                           kitty_import_list_handler, P(im));
                im->listbox->listbox.height = 6;
                im->listbox->listbox.multisel = 1;
                im->listbox->listbox.ncols = 2;
                im->listbox->listbox.percentages = snewn(2, int);
                im->listbox->listbox.percentages[0] = 70;
                im->listbox->listbox.percentages[1] = 30;
                /* Button at its natural width against the panel's right
                 * border - a full-width action bar it is not. The banner
                 * starts blank; it exists to carry the import's RESULT
                 * (import_say), not an instruction nobody needed. */
                {
                    dlgcontrol *bc;
                    ctrl_columns(s, 2, 55, 45);
                    bc = ctrl_pushbutton(s, KT_MIG_IMP_BUTTON, NO_SHORTCUT,
                                         HELPCTX(kitty_import_sessions),
                                         kitty_import_action_handler, P(im));
                    bc->column = 1;
                    ctrl_columns(s, 1, 100);
                }
                im->banner = ctrl_text(s, " ",
                                       HELPCTX(kitty_import_sessions));
            }
        }
    }

    /* Application > Migration > KiTTY++ Storage: registry <-> folder
     * store, both ways. "Take ... into this registry" makes no sense for a
     * copy that already runs from a folder, so only the registry-mode copy
     * offers it. */
    {
        const char *p = "Application/Migration/KiTTY++ Storage";
        dlgcontrol *bc;
        ctrl_settitle(b, p, KT_INIMIG_TITLE);
        s = ctrl_getset(b, p, "copy", KT_INIMIG_OUT_GROUP);
        ctrl_text(s, KT_INIMIG_OUT_INTRO, HELPCTX(kitty_ini_migration));
        ctrl_columns(s, 2, 55, 45);
        bc = ctrl_pushbutton(s, KT_INIMIG_OUT_BUTTON, NO_SHORTCUT,
                             HELPCTX(kitty_ini_migration),
                             kitty_inimig_handler, I(0));
        bc->column = 1;
        ctrl_columns(s, 1, 100);
        if (GetIniFileFlag() != 2 /* SAVEMODE_DIR */) {
            s = ctrl_getset(b, p, "take", KT_INIMIG_IN_GROUP);
            ctrl_text(s, KT_INIMIG_IN_INTRO, HELPCTX(kitty_ini_migration));
            ctrl_text(s, KT_INIMIG_IN_NOTE, HELPCTX(kitty_ini_migration));
            ctrl_columns(s, 2, 55, 45);
            bc = ctrl_pushbutton(s, KT_INIMIG_IN_BUTTON, NO_SHORTCUT,
                                 HELPCTX(kitty_ini_migration),
                                 kitty_inimig_handler, I(1));
            bc->column = 1;
            ctrl_columns(s, 1, 100);
        }
    }

    /* Migration > (old) KiTTY Folders: sessions kept in files. */
    scb_panel_folder_import(b);

    ctrl_settitle(b, "Application/Updates", KT_UPDATES_KEEPING_KITTY_UP_TO_DATE);
    s = ctrl_getset(b, "Application/Updates", "check", KT_UPDATES_UPDATE_CHECK);
    /* On startup, check for a newer release and show a one-line notice in the
     * terminal when a session opens. Edits kitty.ini, not the session. */
    ctrl_checkbox(s, KT_UPDATES_CHECK_FOR_UPDATES_WHEN_KITTY, NO_SHORTCUT,
                  HELPCTX(kitty_updater), kitty_checkupdate_global_handler, P(NULL));
    /* The check on demand, next to the switch that decides whether it happens
     * by itself. */
    ctrl_pushbutton(s, KT_UPDATES_CHECK_FOR_UPDATES_NOW, NO_SHORTCUT,
                    HELPCTX(kitty_updater), checkupdate_button_handler, P(NULL));

    scb_policy_lines(b);
}

/* KiTTY: a panel with a setting a policy key holds (kitty_kset_policy_held)
 * gets one line at its top - under its title, above its first group. The
 * settings themselves are greyed by their handler. */
static void scb_policy_lines(struct controlbox *b)
{
    for (int i = 0; i < b->nctrlsets; i++) {
        const char *path = b->ctrlsets[i]->pathname;
        bool held = false;
        struct controlset *s;
        int at, k;

        if (i > 0 && !strcmp(b->ctrlsets[i - 1]->pathname, path))
            continue;                  /* a path once, at its first set */
        for (int j = i; j < b->nctrlsets && !held &&
                 !strcmp(b->ctrlsets[j]->pathname, path); j++)
            for (size_t c = 0; c < b->ctrlsets[j]->ncontrols && !held; c++) {
                dlgcontrol *ct = b->ctrlsets[j]->ctrls[c];
                if ((ct->handler == kitty_kset_handler ||
                     ct->handler == kset_master_handler) &&
                    kitty_kset_policy_held(ct->context.p))
                    held = true;
            }
        if (!held)
            continue;
        s = ctrl_getset(b, path, "kitty-policy", NULL);   /* the path's last set */
        ctrl_text(s, KT_KSET_POLICY_PANEL, HELPCTX(kitty_application_tab));
        /* moved up: right after the title set (ncolumns 0), else first */
        at = i + (b->ctrlsets[i]->ncolumns == 0 ? 1 : 0);
        for (k = at; k < b->nctrlsets && b->ctrlsets[k] != s; k++)
            ;
        if (k < b->nctrlsets && k > at) {
            memmove(&b->ctrlsets[at + 1], &b->ctrlsets[at],
                    (size_t)(k - at) * sizeof(*b->ctrlsets));
            b->ctrlsets[at] = s;
        }
    }
}
