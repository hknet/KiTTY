#include "putty.h"
#include "../kitty/kitty_atomicfile.h"   /* kitty_make_folder */
#include "storage.h"
#include "../kitty/kitty_msgbox.h"   /* themed MessageBox routing */
#include "../kitty/kitty_oldwin_reg.h"   /* XP: post-XP APIs via oldwin */
#include "kitty_buildlabel.h"   /* the test build's label, if this is one */
#ifdef KITTY_TEST_BUILD_LABEL
/* -demo-templates, below. Declared here because the variants built without
 * MOD_PERSO take it from their stubs and include no KiTTY dialog header. */
void kitty_demo_templates(void);
#endif

#ifdef MOD_PERSO
/* KiTTY helpers (putty.c does not include kitty.h) */
#include "../kitty/kitty_storemove.h"
#include "../kitty/kitty_text.h"   /* shared captions + command-line wordings */
#include "../kitty/kitty_winerr.h" /* kitty_win_reason: -importdir of a folder it cannot read */
#include "../kitty/kitty_urlsession.h"   /* a link opens a matching saved session */
#include "../kitty/kitty_pwmem.h"  /* passwords wrapped in memory */
#ifdef MOD_PERSO
#include "../kitty/kitty.h"
#include "../kitty/kitty_params.h"
#include "../kitty/kitty_regbackup.h"
#include "../kitty/kitty_startup.h"
#include "../kitty/kitty_broadcast.h"
#include "../kitty/kitty_bridge.h"
#include "../kitty/kitty_exportbundle.h"
#include "../kitty/kitty_win.h"
#include "../kitty/kitty_winutil.h"
#include "../kitty/kitty_dlgbox.h"
#include "../kitty/kitty_winevent.h"   /* event 902 at the start of a mode without terminal */
#include "../kitty/kitty_proxy.h"      /* the export's named proxies left out */
#include "../kitty/kitty_tools.h"
#include "../kitty/kitty_registry.h"
#include "../kitty/kitty_storage.h"
#include "../kitty/kitty_secretstore.h"
#include "../kitty/kitty_commands.h"   /* kitty_cli_help_box */
#include "../kitty/kitty_inifile.h"    /* kitty_store_readonly: readonly=yes */
#include "../kitty/kitty_globalsettings.h"   /* -machinelock: the machine key */
#include "../kitty/kitty_trustedagents.h"    /* -trustagent: the entry for a program */
#include "../kitty/kitty_serialports.h"   /* quick connect to a serial line */
#include "../kitty/kitty_config.h"   /* kitty_cfgbox_startup_loaded: Load last used Session */
#include "kitty_gui.h"
#endif
/* -exportall <dir> / -importdir <dir>: whole-store move; stashed here and run
 * just before the config box (storage backend is initialised by then), then
 * exit. kitty_export_all_to_dir/kitty_import_dir are the no-UI cores. */
static char *kitty_cli_exportdir = NULL;
static char *kitty_cli_importdir = NULL;
/* Both store-changing paths below tell a running launcher, as the config
 * box's own import does (kitty_config_shared.c). */
void kitty_notify_launcher_sessions_changed(void);
/* -portablecopy <dir> / -takefolder <dir>: the two moves of
 * kitty_storemove.c, driven without their dialogs; the password rules
 * of -exportall / -importdir apply. */
static char *kitty_cli_portablecopy = NULL;
static char *kitty_cli_takefolder = NULL;
/* -backupnow: write the store backup (kitty*.sav / Backups\) and exit -
 * the same backup the config box makes, on demand for scripts. */
static int kitty_cli_backupnow = 0;
/* -update: open the updater and exit. What kageant's "Update available" entry
 * starts - the agent holds the keys and has no network code of its own. */
static int kitty_cli_update = 0;
void kitty_update_run_standalone(void);      /* kitty/kitty_updater.c */
/* -winscp / -filezilla: the loaded session opened in WinSCP (1) or
 * FileZilla (2) with no terminal window, then exit - the launcher's "Open in
 * WinSCP". Acted on after the command line in full, so the switch works
 * before -load as well as after it. */
static int kitty_cli_xfer = 0;
/* Bundle transport protection for the do-and-exit paths above. The password is
 * taken from a FILE, never from argv: a command-line password is visible in the
 * process list, in Task Manager and in shell history. (A password sitting in a
 * file readable by the same account is its own compromise - it is the caller's
 * job to place and remove it.) The DPAPI switch is for a scripted local backup,
 * which needs no password at all because the bundle never leaves the machine. */
static char *kitty_cli_bundlepw = NULL;
/* the -bundlepwfile password wiped after its last use (the secret store
 * keeps its own copy) */
static void kitty_cli_bundlepw_burn(void)
{
    if (kitty_cli_bundlepw) {
        burnstr(kitty_cli_bundlepw);
        kitty_cli_bundlepw = NULL;
    }
}
static bool kitty_cli_bundle_thispc = false;
/* do-and-exit / pre-window utility switches (kitty modules; putty.c lacks kitty.h) */
extern void CreateSSHHandler(int force, int peruser, int assume_yes,
                             int withputty);         /* kitty_registry.c: URL handlers */

static void kitty_settings_load_hook(const char *section, Conf *conf, bool exists)
{
    /* KiTTY: remember the real saved session name so placeholders like %%s
     * can be expanded in the window title. Keep shared settings.c free of
     * KiTTY policy: it only calls this hook when the KiTTY GUI target registers
     * it. */
    if (exists && section && *section &&
        strcmp(section, "Default Settings") != 0)
        conf_set_str(conf, CONF_sessionname, section);

    /*
     * KiTTY: a session written by an older KiTTY may carry a "Notes" value -
     * the second free-text field the send-text box's Shift+F2 / Shift+F3 wrote
     * and the old build showed in a modal box at session start. There is one
     * note field now, so fold it into the Comment and switch the Comment
     * panel's "Notify the user at login" on. The store is not touched here:
     * the old value goes on the next save (windows/storage.c, kitty_retired_keys,
     * which says why a read path must not write). The merge is idempotent, so a
     * session that is never saved does not accumulate copies of the note.
     *
     * Re-opened rather than read from the load that just ran: settings.c hands
     * this hook the Conf, not the handle. open_settings_r() is the same
     * first-hive-wins read, so it reads the hive the Conf came from.
     */
    /*
     * KiTTY: and the same read answers the second question about an older
     * session - which file-transfer protocol it was saved with. One value,
     * WinSCPProtocol, used to drive kscp's -scp/-sftp flag and the WinSCP and
     * FileZilla URL schemes alike; each tool has its own key now. A session
     * that has the old key and neither of the new ones predates the split, so
     * the two new values are derived from it once
     * (kitty_xfer_migrate_protocol). The store is not written here - the
     * ordinary save writes every key, so the derived values are persisted the
     * next time the session is saved. Absence is what makes this idempotent:
     * once either new key exists, the session is left alone.
     */
    if (exists && section && *section) {
        const int absent = -32768;   /* no protocol value is negative */
        settings_r *r = open_settings_r(section);
        if (r) {
            char *note = read_setting_s(r, "Notes");
            if (note) {
                kitty_merge_legacy_note(conf, note);
                sfree(note);
            }
            int oldprot = read_setting_i(r, "WinSCPProtocol", absent);
            if (oldprot != absent &&
                read_setting_i(r, "KscpProtocol", absent) == absent &&
                read_setting_i(r, "FileZillaProtocol", absent) == absent)
                kitty_xfer_migrate_protocol(conf, oldprot);
            close_settings_r(r);
        }
        /* FileZillaPasswordMode 2 (the password on FileZilla's command
         * line) is gone: such a session gets the temporary configuration */
        if (conf_get_int(conf, CONF_filezilla_pwmode) == 2) {
            conf_set_int(conf, CONF_filezilla_pwmode, 1);
        }
    }

    /*
     * KiTTY: [KiTTY] funkeys in kitty.ini chooses the function-key mode a
     * session starts with when it does not already have one of its own.
     *
     * Why it exists (cyd01/KiTTY#556, "F13-F24 do nothing"): on a modern
     * keyboard those keys ARE Shift+F1..F12, and terminfo says so - xterm's
     * kf13 is CSI 1;2P and kf24 is CSI 24;2~, the ordinary F-key with the
     * shift modifier encoded. PuTTY emits exactly that in its "Xterm 216+"
     * mode and in no other: the default mode folds Shift into the key NUMBER
     * instead, so Shift+F1 arrives as F11 and F13 upwards are unreachable. The
     * keys were never missing; the default is simply older than the convention
     * every host now assumes.
     *
     * Applied to a session that does not exist yet, and to DEFAULT SETTINGS
     * whether or not those have been saved - so it reaches every new session,
     * including the one the configuration box opens on.
     *
     * WARNING: A saved, NAMED session always keeps the mode it was saved with: it
     * stores LinuxFunctionKeys explicitly, and silently changing the keyboard
     * under an existing session is exactly the kind of surprise this setting is
     * meant to remove. Changing one is a one-off on its Keyboard panel.
     */
    if (!exists || !section || !strcmp(section, "Default Settings")) {
        int fk = GetFunkeysDefault();
        if (fk >= 0)
            conf_set_int(conf, CONF_funky_type, fk);
    }
}
#endif

extern bool sesslist_demo_mode;
extern Filename *dialog_box_demo_screenshot_filename;
static strbuf *demo_terminal_data = NULL;
static Filename *terminal_demo_screenshot_filename;

/* KiTTY: TOOLTYPE_GUI - read by -migrate-hostkey only (cmdline.c) */
const unsigned cmdline_tooltype =
    TOOLTYPE_HOST_ARG |
    TOOLTYPE_PORT_ARG |
    TOOLTYPE_NO_VERBOSE_OPTION |
    TOOLTYPE_GUI;

#ifdef MOD_NETDEBUG
#define NETDBG_TS(m) kitty_netdbg_ts(m)
#else
#define NETDBG_TS(m) ((void)0)
#endif

#ifdef MOD_PERSO
/* KiTTY: -cfgbox, set by a parent KiTTY that wants this window to START at the
 * configuration box carrying the settings it sent, rather than connect with
 * them. */
static bool kitty_start_at_config_box = false;
/* KiTTY: -quickconnect (kageant's "Quick Connect"): the configuration box on
 * Default Settings in quick-connect mode, whatever session was used last. */
static bool kitty_start_quick_connect = false;
/* KiTTY: -quickconnectserial: the same with Serial selected, the first port
 * detected and the speed of the last quick serial connect (hknet/KiTTY#86) */
static bool kitty_start_quick_serial = false;
#endif

#ifdef MOD_PERSO
/* A do-and-exit run's result (KittyCliReport), with the report lines of
 * passwords a save kept that no output took as they came - no console,
 * nothing redirected (kitty_mpw_gui.c, ksec_kept_hold): the result is then
 * a box, and those lines are in it. */
static void kitty_cli_result(const char *title, const char *msg, int warn)
{
    int more = 0;
    const char *held = kitty_mpw_kept_held(&more);
    char *full = dupprintf("%s%s%s", msg, held ? "\n" : "", held ? held : "");
    if (more > 0) {
        char *t = dupprintf("%s" KT_BUNDLE_SKIPPED_MORE_FMT, full, more);
        sfree(full);
        full = t;
    }
    KittyCliReport(title, full, warn || held);
    sfree(full);
}

/* readonly=yes: a do-and-exit run that writes the settings store is refused
 * before it starts - the refusal on the run's own report path, exit 1 */
static void kitty_cli_store_refused(const char *title)
{
    char *msg;
    if (!kitty_store_readonly())
        return;
    msg = dupprintf(KT_STORE_RO_NOT_SAVED, kitty_store_ro_reason());
    KittyCliReport(title, msg, 1);
    sfree(msg);
    cleanup_exit(1);
}
#endif

void gui_term_process_cmdline(Conf *conf, char *cmdline)
{
    char *p;
    bool special_launchable_argument = false;
    bool demo_config_box = false;

    NETDBG_TS("cmdline: enter");
    settings_set_default_protocol(be_default_protocol);
    /* Find the appropriate default port. */
    {
        const struct BackendVtable *vt =
            backend_vt_from_proto(be_default_protocol);
        settings_set_default_port(0); /* illegal */
        if (vt)
            settings_set_default_port(vt->default_port);
    }
    conf_set_int(conf, CONF_logtype, LGTYP_NONE);

#ifdef MOD_PERSO
    settings_set_load_hook(kitty_settings_load_hook);
#endif
    do_defaults(NULL, conf);
    NETDBG_TS("cmdline: after do_defaults");

    p = handle_restrict_acl_cmdline_prefix(cmdline);
#ifdef MOD_PERSO
    /* KiTTY: consume a "&K<handle>:<size>" master-key token from a parent KiTTY
     * (launcher-mpw-sharing) BEFORE the session is loaded, so the child unlocks
     * from the inherited key instead of re-prompting. No token -> p unchanged. */
    { extern char *kitty_mpw_import_inherit_blob(char *); p = kitty_mpw_import_inherit_blob(p); }
#endif

    if (handle_special_sessionname_cmdline(p, conf)) {
        if (!conf_launchable(conf) && !do_config(conf)) {
#ifdef MOD_PERSO
            kitty_wev_missing_features();   /* no terminal: event 902 here */
#endif
            cleanup_exit(0);
        }
        special_launchable_argument = true;
    } else if (handle_special_filemapping_cmdline(p, conf)) {
        special_launchable_argument = true;
    } else if (!*p) {
        /* Do-nothing case for an empty command line - or rather,
         * for a command line that's empty _after_ we strip off
         * the &R prefix. */
    } else {
        /*
         * Otherwise, break up the command line and deal with
         * it sensibly.
         */
        CmdlineArgList *arglist = cmdline_arg_list_from_GetCommandLineW();
        size_t arglistpos = 0;
        while (arglist->args[arglistpos]) {
            CmdlineArg *arg = arglist->args[arglistpos++];
            CmdlineArg *nextarg = arglist->args[arglistpos];
            const char *p = cmdline_arg_to_str(arg);
            int ret = cmdline_process_param(arg, nextarg, 1, conf);
            if (ret == -2) {
                cmdline_error("option \"%s\" requires an argument", p);
            } else if (ret == 2) {
                arglistpos++;          /* skip next argument */
            } else if (ret == 1) {
#if defined(MOD_PERSO) && defined(MOD_CONPTY)
                /* KiTTY "Local": -conpty needs no host to start, so it
                 * counts as a launchable argument (cmdline_host_ok wants a
                 * host or a loaded session and would open the box). */
                if (!strcmp(p, "-conpty"))
                    special_launchable_argument = true;
#endif
                continue;          /* nothing further needs doing */
#if defined(MOD_PERSO) && defined(MOD_CONPTY)
            } else if (!strcmp(p, "-e")) {
                /* KiTTY "Local" (hknet/KiTTY#84): the rest of the command
                 * line, unparsed, is the program line - as kitty_pterm's -e
                 * was. It selects the Local type and ends the switches. */
                if (!nextarg)
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                {
                    char *cmd = cmdline_arg_remainder_utf8(nextarg);
                    conf_set_utf8(conf, CONF_local_cmd, cmd);
                    sfree(cmd);
                }
                conf_set_int(conf, CONF_protocol, PROT_CONPTY);
                conf_set_int(conf, CONF_port, 0);
                special_launchable_argument = true;   /* as -conpty above */
                break;
#endif
#ifdef MOD_PERSO
            } else if (!strcmp(p, "-mpwkey")) {
                /* KiTTY: inherited master-key handle from a parent KiTTY
                 * (launcher-mpw-sharing). Consume it BEFORE any later -load so the
                 * session's stored password decrypts without a prompt. */
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                { extern void kitty_mpw_consume_handle_str(const char *);
                  kitty_mpw_consume_handle_str(
                      cmdline_arg_to_str(arglist->args[arglistpos++])); }
            } else if (!strcmp(p, "-confmap")) {
                /* KiTTY: settings handed over by a parent KiTTY through shared
                 * memory - "<inherited handle>:<size>", holding a serialised
                 * Conf (kitty_bridge.c RunConfigBoxWithConfSettings).
                 *
                 * REPLACES conf wholesale, so it is written first on the command
                 * lines that use it; anything set by an earlier switch would be
                 * overwritten here.
                 *
                 * Unlike the "&<handle>:<size>" form, which means "here is a
                 * complete session, launch it" and consumes the whole command
                 * line, this is an ordinary switch, so -restrict-acl and
                 * -mpwkey can travel with it. */
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                {
                    const char *v = cmdline_arg_to_str(arglist->args[arglistpos++]);
                    HANDLE filemap;
                    unsigned cpsize;
                    if (sscanf(v, "%p:%u", &filemap, &cpsize) != 2) {
                        cmdline_error(KT_CLI_BAD_ARG, v, p);
                    } else {
                        void *cp = MapViewOfFile(filemap, FILE_MAP_READ, 0, 0,
                                                 cpsize);
                        if (cp) {
                            BinarySource src[1];
                            BinarySource_BARE_INIT(src, cp, cpsize);
                            if (!conf_deserialise(conf, src))
                                modalfatalbox(KT_CLI_CONFMAP_INVALID);
                            /* The password fields travelled wrapped for the
                             * LOGON; re-wrap them for this process before
                             * anything reads them (kitty_pwmem.c). */
                            kitty_pw_seal_all(conf);
                            UnmapViewOfFile(cp);
                        }
                        CloseHandle(filemap);
                    }
                }
            } else if (!strcmp(p, "-cfgbox")) {
                /* KiTTY: stop at the configuration box even though the settings
                 * we were given could be connected with. "Inherit New
                 * Session...": the point is to edit the host before connecting,
                 * so the box has to appear WITH the host in it. */
                kitty_start_at_config_box = true;
            } else if (!strcmp(p, "-quickconnect")) {
                kitty_start_quick_connect = true;
            } else if (!strcmp(p, "-quickconnectserial")) {
                kitty_start_quick_connect = true;
                kitty_start_quick_serial = true;
            } else if (!strcmp(p, "-winscp")) {
                kitty_cli_xfer = 1;
            } else if (!strcmp(p, "-filezilla")) {
                kitty_cli_xfer = 2;
            } else if (!strcmp(p, "-fullscreen")) {
                conf_set_int(conf, CONF_fullscreen, 1);
            } else if (!strcmp(p, "-send-to-tray")) {
                /* KiTTY: start the session straight in the systray (tunnels).
                 * Sets the process-global rather than CONF_sendtotray so it
                 * cannot be undone by a "-load" appearing later on the command
                 * line - which is exactly the order the launcher writes into
                 * the shortcuts it creates ("-load NAME -send-to-tray"). */
                { extern void SetAutoSendToTray(const int flag);
                  SetAutoSendToTray(1); }
            } else if (!strcmp(p, "-noctrltab")) {
                /* KiTTY: turn Ctrl+Tab window switching off for this window,
                 * whatever [KiTTY] ctrltab says. Classic KiTTY had this switch;
                 * it did not come across with the rest of the feature. */
                { extern void SetCtrlTabFlag(const int flag);
                  SetCtrlTabFlag(0); }
            } else if (!strcmp(p, "-xpos")) {
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                int x = atoi(cmdline_arg_to_str(arglist->args[arglistpos++]));
                /* Negative values are valid: a monitor left of or above the
                 * main one has them. -1 is the "no position" default, so the
                 * other coordinate, when still -1, becomes 0. */
                conf_set_int(conf, CONF_xpos, x);
                if (conf_get_int(conf, CONF_ypos) == -1)
                    conf_set_int(conf, CONF_ypos, 0);
                conf_set_bool(conf, CONF_set_windowpos, true);
            } else if (!strcmp(p, "-ypos")) {
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                int y = atoi(cmdline_arg_to_str(arglist->args[arglistpos++]));
                conf_set_int(conf, CONF_ypos, y);
                if (conf_get_int(conf, CONF_xpos) == -1)
                    conf_set_int(conf, CONF_xpos, 0);
                conf_set_bool(conf, CONF_set_windowpos, true);
            } else if (!strcmp(p, "-hwndparent")) {
                /* KiTTY #554: embed the terminal as a child of the given host
                 * window (mRemoteNG / Remote4Support). The value is the parent
                 * window handle as a DECIMAL integer, matching the PuTTYNG /
                 * Remote4Support forks. The reparent itself happens in window.c
                 * right after the window is created. */
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                {
                    const char *hv = cmdline_arg_to_str(arglist->args[arglistpos++]);
                    kitty_hwnd_parent =
                        (HWND)(intptr_t)_strtoi64(hv, NULL, 10);
                }
            } else if (!strcmp(p, "-title")) {
                /* KiTTY: the window-only title - held outside the conf, so a
                 * -load on either side of it cannot drop it and no save can
                 * write it (window.c hands it to the terminal). */
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                sfree(kitty_cli_title);
                kitty_cli_title =
                    dupstr(cmdline_arg_to_str(arglist->args[arglistpos++]));
            } else if (!strcmp(p, "-winname")) {
                /* KiTTY: the window's name from the start (cyd01/KiTTY#473) -
                 * the name "Terminal Name..." sets, and %KITTY_WINDOW%.
                 * Set on the window rather than in conf, so a -load on either
                 * side of it cannot undo it. The Restart Manager relaunches a
                 * named window with this switch. */
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                {
                    CmdlineArg *wa = arglist->args[arglistpos++];
                    const char *u = cmdline_arg_to_utf8(wa);
                    wchar_t *wn = u ? dup_mb_to_wc(CP_UTF8, u) :
                        dup_mb_to_wc(CP_ACP, cmdline_arg_to_str(wa));
                    kitty_window_name_set(wn);
                    sfree(wn);
                }
            } else if (!strcmp(p, "-winslot")) {
                /* KiTTY: the number an unnamed window asks for in its
                 * %KITTY_WINDOW% (<base>-<n>), taken when no other open
                 * window of the same base holds it. The Restart Manager
                 * relaunches an unnamed window with this switch. */
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                kitty_window_slot_want(
                    atoi(cmdline_arg_to_str(arglist->args[arglistpos++])));
            } else if (!strcmp(p, "-folder")) {
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                const char *fld = cmdline_arg_to_str(arglist->args[arglistpos++]);
                conf_set_str(conf, CONF_folder, fld);
            } else if (!strcmp(p, "-cmd")) {
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                conf_set_str(conf, CONF_autocommand,
                             cmdline_arg_to_str(arglist->args[arglistpos++]));
            } else if (!strcmp(p, "-codepage")) {
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                conf_set_str(conf, CONF_line_codepage,
                             cmdline_arg_to_str(arglist->args[arglistpos++]));
            } else if (!strcmp(p, "-rcmd")) {
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                /* CONF_remote_cmd is STR_AMBI; conf_set_str is safe (conf.c
                 * asserts STR||STR_AMBI, stores utf8=false). */
                conf_set_str(conf, CONF_remote_cmd,
                             cmdline_arg_to_str(arglist->args[arglistpos++]));
            } else if (!strcmp(p, "-log")) {
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                Filename *fn = cmdline_arg_to_filename(arglist->args[arglistpos++]);
                conf_set_filename(conf, CONF_logfilename, fn);
                filename_free(fn);                    /* conf_set_filename copies */
                conf_set_int(conf, CONF_logtype, 1);  /* 0.76b literal; 1 == LGTYP_ASCII */
                conf_set_int(conf, CONF_logxfovr, 1); /* 1 == LGXF_OVR (overwrite) */
                conf_set_bool(conf, CONF_logflush, true);
            } else if (!strcmp(p, "-kload") || !strcmp(p, "-loadfile")) {
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                /* Load a KiTTY .ktx session file into conf (read-side of the
                 * forced settings; load_open_settings_forced takes char*). */
                char *kf = dupstr(cmdline_arg_to_str(arglist->args[arglistpos++]));
                if (strlen(kf) > 0) {
                    /* An entry that runs a program or writes a file: Windows'
                     * zone policy for the file decides first. */
                    if (!kitty_ktx_gate(kf)) {
                        sfree(kf);
                        cleanup_exit(0);
                    }
                    load_open_settings_forced(kf, conf);
                    special_launchable_argument = true;
                }
                sfree(kf);
            } else if (!strcmp(p, "-exportall")) {
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_DIR, p);
                sfree(kitty_cli_exportdir);
                kitty_cli_exportdir =
                    dupstr(cmdline_arg_to_str(arglist->args[arglistpos++]));
            } else if (!strcmp(p, "-importdir")) {
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_DIR, p);
                sfree(kitty_cli_importdir);
                kitty_cli_importdir =
                    dupstr(cmdline_arg_to_str(arglist->args[arglistpos++]));
            } else if (!strcmp(p, "-backupnow")) {
                kitty_cli_backupnow = 1;
            } else if (!strcmp(p, "-update")) {
                kitty_cli_update = 1;
            } else if (!strcmp(p, "-portablecopy")) {
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_DIR, p);
                sfree(kitty_cli_portablecopy);
                kitty_cli_portablecopy =
                    dupstr(cmdline_arg_to_str(arglist->args[arglistpos++]));
            } else if (!strcmp(p, "-takefolder")) {
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_DIR, p);
                sfree(kitty_cli_takefolder);
                kitty_cli_takefolder =
                    dupstr(cmdline_arg_to_str(arglist->args[arglistpos++]));
            } else if (!strcmp(p, "-bundlepwfile")) {
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_FILE, p);
                {
                    const char *path = cmdline_arg_to_str(arglist->args[arglistpos++]);
                    FILE *fp = fopen(path, "r");
                    if (!fp)
                        cmdline_error(KT_CLI_BUNDLEPW_OPEN_FAILED, path);
                    else {
                        char *pw = chomp(fgetline(fp));
                        fclose(fp);
                        if (!pw || !pw[0])
                            cmdline_error(KT_CLI_BUNDLEPW_READ_FAILED, path);
                        else {
                            if (kitty_cli_bundlepw)
                                burnstr(kitty_cli_bundlepw);
                            kitty_cli_bundlepw = pw;
                            pw = NULL;
                        }
                        if (pw) burnstr(pw);
                    }
                }
            } else if (!strcmp(p, "-bundlethispc")) {
                kitty_cli_bundle_thispc = true;
            } else if (!strcmp(p, "-loginscript")) {
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                /* Defer: ReadInitScript writes the GLOBAL conf, which is NULL
                 * until kitty_set_active_seat. Stash the path; window.c runs it
                 * from a post-window-create hook. */
                sfree(kitty_cli_loginscript);
                kitty_cli_loginscript =
                    dupstr(cmdline_arg_to_str(arglist->args[arglistpos++]));
            } else if (!strcmp(p, "-classname")) {
                /* Set the window class name. Runs after InitWinMain (so it
                 * overrides the kitty.ini KiClassName default) but before the
                 * window is created, so it takes effect on the class. */
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                const char *cn = cmdline_arg_to_str(arglist->args[arglistpos++]);
                if (cn && *cn) {
                    strncpy(KiTTYClassName, cn, 127);
                    KiTTYClassName[127] = '\0';
                    appname = KiTTYClassName;
                }
            } else if (!strcmp(p, "-mungestr")) {
                /* Utility: print the munged form of a string and quit. */
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                const char *in = cmdline_arg_to_str(arglist->args[arglistpos++]);
                char *b = snewn(4 * strlen(in) + 1, char);
                mungestr(in, b);
                KittyCliReport("mungestr", b, 0);
                SetTextToClipboard(b);
                sfree(b);
                cleanup_exit(0);
            } else if (!strcmp(p, "-sendcmdkey")) {
                /* Aim the broadcast: only sessions carrying this key accept it.
                 * Must be parsed BEFORE -sendcmd is acted on, so on the command
                 * line it may appear either side of it - the value is stored and
                 * read when the broadcast is sent. */
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                kitty_broadcast_set_send_key(
                    cmdline_arg_to_str(arglist->args[arglistpos++]));
            } else if (!strcmp(p, "-sendcmd")) {
                /* Send a command to all running KiTTY windows, then quit. */
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                char *cmd = dupstr(cmdline_arg_to_str(arglist->args[arglistpos++]));
                if (strlen(cmd) > 0)
                    SendCommandAllWindows(NULL, cmd);
                sfree(cmd);
                /* KiTTY: 2 when a window did not take it (hung, or no
                 * answer within the broadcast's timeout) */
                cleanup_exit(kitty_broadcast_skipped() ? 2 : 0);
            } else if (!strcmp(p, "-sendcmdfile")) {
                /*
                 * The file form of -sendcmd: every line of the file is one
                 * broadcast, sent in order with [KiTTY] commanddelay between
                 * them, the same pacing the automatic command uses. Each line
                 * is typed and followed by Return by the receiver
                 * (SendKeyboardPlus adds it); an EMPTY line is a bare Return,
                 * carried as the "\n" escape because an empty broadcast is
                 * dropped on both ends. The file's trailing newline ends the
                 * last line and adds nothing. UTF-8 is passed through as
                 * bytes (a BOM is skipped); CRLF and LF both end a line.
                 * -sendcmdkey applies as for -sendcmd. Then quit.
                 */
                bool skipped_any = false;   /* KiTTY: exit 2 when a window did not take a line */
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                {
                    char *path = dupstr(cmdline_arg_to_str(arglist->args[arglistpos++]));
                    FILE *fp = fopen(path, "rb");
                    if (!fp) {
                        MessageBox(NULL, KT_CLI_EDIT_FILE_NOT_FOUND,
                                   KT_CAP_ERROR, MB_OK | MB_ICONERROR);
                        sfree(path);
                        cleanup_exit(1);
                    }
                    {
                        strbuf *sb = strbuf_new();
                        char chunk[4096];
                        size_t n;
                        while ((n = fread(chunk, 1, sizeof(chunk), fp)) > 0)
                            put_data(sb, chunk, n);
                        fclose(fp);
                        {
                            const char *s = sb->s, *end = sb->s + sb->len;
                            bool first = true;
                            if (end - s >= 3 && (unsigned char)s[0] == 0xEF &&
                                (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF)
                                s += 3;                     /* UTF-8 BOM */
                            while (s < end) {
                                const char *nl = memchr(s, '\n', end - s);
                                size_t len = nl ? (size_t)(nl - s) : (size_t)(end - s);
                                char *line;
                                if (len > 0 && s[len - 1] == '\r')
                                    len--;
                                line = snewn(len + 1, char);
                                memcpy(line, s, len);
                                line[len] = '\0';
                                if (!first)
                                    Sleep(autocommand_delay);
                                first = false;
                                SendCommandAllWindows(NULL, len ? line : "\\n");
                                if (kitty_broadcast_skipped())
                                    skipped_any = true;
                                sfree(line);
                                s = nl ? nl + 1 : end;
                            }
                        }
                        strbuf_free(sb);
                    }
                    sfree(path);
                }
                cleanup_exit(skipped_any ? 2 : 0);
            } else if (!strcmp(p, "-edit")) {
                /* Open the KiTTY session-file editor on a file, then quit. */
                if (!arglist->args[arglistpos])
                    cmdline_error(KT_CLI_OPTION_NEEDS_ARG, p);
                char *ef = dupstr(cmdline_arg_to_str(arglist->args[arglistpos++]));
                kitty_wev_missing_features();   /* event 902 at every start */
                if (existfile(ef))
                    kitty_edit_file_cli(ef);   /* a failed start: box + event log */
                else
                    MessageBox(NULL, KT_CLI_EDIT_FILE_NOT_FOUND,
                               KT_CAP_ERROR, MB_OK | MB_ICONERROR);
                sfree(ef);
                cleanup_exit(0);
            } else if (!strcmp(p, "-machinelock") && arglistpos < arglist->nargs) {
                /* KiTTY: Application > Security > Hardening, "Lock for all
                 * users..." / "Unlock...", starts this elevated: one
                 * hardening switch into the machine key (kitty_globalsettings.h
                 * KS_MACHINE_PATH), "name=" removes it. Only the names and
                 * values listed. Exit 0 done, 1 not done. */
                const char *a = cmdline_arg_to_str(arglist->args[arglistpos++]);
                const char *eq = a ? strchr(a, '=') : NULL;
                size_t nl = strlen(KI_RESTRICTACL);
                int ok = 0;
                if (eq && (size_t)(eq - a) == nl && !strnicmp(a, KI_RESTRICTACL, nl) &&
                    (!eq[1] || !stricmp(eq + 1, "yes")))
                    ok = kitty_settings_machine_set(KI_RESTRICTACL,
                                                    eq[1] ? eq + 1 : NULL);
                cleanup_exit(ok ? 0 : 1);
            } else if ((!strcmp(p, "-trustagent") || !strcmp(p, "-untrustagent")) &&
                       arglistpos < arglist->nargs) {
                /* KiTTY: Application > Security > Trusted Agents starts this
                 * elevated. -trustagent <program>: kitty_trust_confirm_store
                 * with role "agent" (this process reads the program and
                 * asks, No the default). -untrustagent <entry> [<entry>...]:
                 * those values out of the machine key's list (Remove... hands
                 * every selected row over, one prompt). Exit 0 done,
                 * 1 failed, 2 declined, 3 the program cannot be trusted. */
                const char *a = cmdline_arg_to_str(arglist->args[arglistpos++]);
                int code;
                if (!strcmp(p, "-untrustagent")) {
                    code = (a && *a && kitty_settings_machine_trusted_set(a, 0)) ? 0 : 1;
                    /* nargs counts the list's closing NULL: walk to it */
                    while (arglist->args[arglistpos]) {
                        const char *e = cmdline_arg_to_str(arglist->args[arglistpos++]);
                        if (!e || !*e || !kitty_settings_machine_trusted_set(e, 0))
                            code = 1;
                    }
                } else
                    code = kitty_trust_confirm_store(a, KITTY_TRUST_ROLE_AGENT);
                cleanup_exit(code);
            } else if (!strcmp(p, "-fileassoc")) {
                /* Register the KiTTY .ktx file association, then quit. Same
                 * options and the same manners as -sshhandler below: machine
                 * -wide when it can be, this user otherwise, an extension
                 * someone else opens left alone unless -force. */
                bool force = false, peruser = false, assume_yes = false;
                bool uninstall = false;
                for (size_t a = 0; a < arglist->nargs; a++) {
                    const char *ap = cmdline_arg_to_str(arglist->args[a]);
                    if (ap && !strcmp(ap, "-force"))
                        force = true;
                    else if (ap && !strcmp(ap, "-user"))
                        peruser = true;
                    else if (ap && !strcmp(ap, "-yes"))
                        assume_yes = true;
                    else if (ap && !strcmp(ap, "-uninstall"))
                        uninstall = true;
                }
                if (uninstall)
                    RemoveFileAssoc();
                else
                    CreateFileAssoc(force, peruser, assume_yes);
                cleanup_exit(0);
            } else if (!strcmp(p, "-help") || !strcmp(p, "--help") ||
                       !strcmp(p, "-h") || !strcmp(p, "-?")) {
                /* KiTTY: print the command-line options at the prompt and
                 * quit. There was no way to ask: a GUI program with three
                 * dozen switches and no -help is a program whose switches
                 * only their author knows. */
                char *help = dupprintf(
                    KT_CLI_HELP_FMT, kitty_product_name(), BUILD_VERSION, GetHelpMessage());
                /* At the prompt when there is one. Without a console the
                 * list goes into the scrolling command-list window - a
                 * message box would be taller than a small screen. */
                if (!KittyCliPrint(help) &&
                    !kitty_cli_help_box(KT_CAP_CLI_HELP, help))
                    KittyCliReport(KT_CAP_CLI, help, 0);
                sfree(help);
                cleanup_exit(0);
            } else if (!strcmp(p, "-sshhandler")) {
                /* Register KiTTY as the telnet/ssh/putty URL protocol handler,
                 * then quit. Machine-wide when elevated, for this user
                 * otherwise; protocols another program already handles are
                 * left alone and reported unless -force is given as well
                 * (scanned for over the whole command line, since it may
                 * follow this option). */
                bool force = false, peruser = false, assume_yes = false;
                bool withputty = false, uninstall = false;
                for (size_t a = 0; a < arglist->nargs; a++) {
                    const char *ap = cmdline_arg_to_str(arglist->args[a]);
                    if (ap && !strcmp(ap, "-force"))
                        force = true;
                    else if (ap && !strcmp(ap, "-user"))
                        peruser = true;
                    else if (ap && !strcmp(ap, "-yes"))
                        assume_yes = true;
                    else if (ap && !strcmp(ap, "-puttyurl"))
                        withputty = true;
                    else if (ap && !strcmp(ap, "-uninstall"))
                        uninstall = true;
                }
                if (uninstall)
                    RemoveSSHHandler();
                else
                    CreateSSHHandler(force, peruser, assume_yes, withputty);
                cleanup_exit(0);
#endif
            } else if (!strcmp(p, "-cleanup")) {
                /*
                 * `putty -cleanup'. Remove all registry
                 * entries associated with PuTTY, and also find
                 * and delete the random seed file.
                 */
                char *s1, *s2;
#ifdef MOD_PERSO
                /* readonly=yes: nothing is wiped - refused before the question */
                kitty_cli_store_refused(KT_CAP_KITTY);
#endif
#ifdef MOD_PERSO
                /* the store in use: a folder store keeps kitty.ini and the
                 * program, the registry is not written */
                if (store_is_file()) {
                    char *root = portable_root_dir();
                    s1 = dupprintf(KT_CLEANUP_Q_FOLDER, root ? root : "");
                    sfree(root);
                } else
                    s1 = dupprintf(KT_CLEANUP_Q_REGISTRY, kitty_product_name(),
                                   kitty_registry_base());
#else
                s1 = dupprintf("This procedure will remove ALL Registry entries\n"
                               "associated with %s, and will also remove\n"
                               "the random seed file. (This only affects the\n"
                               "currently logged-in user.)\n"
                               "\n"
                               "THIS PROCESS WILL DESTROY YOUR SAVED SESSIONS.\n"
                               "Are you really sure you want to continue?",
                               kitty_product_name());
#endif
                s2 = dupprintf("%s Warning", kitty_product_name());
                if (message_box(NULL, s1, s2,
                                MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2,
                                false, HELPCTXID(option_cleanup)) == IDYES) {
                    cleanup_all();
                }
                sfree(s1);
                sfree(s2);
                exit(0);
            } else if (!strcmp(p, "-pgpfp")) {
                pgp_fingerprints_msgbox(NULL);
                exit(0);
            } else if (has_ca_config_box &&
                       (!strcmp(p, "-host-ca") || !strcmp(p, "--host-ca") ||
                        !strcmp(p, "-host_ca") || !strcmp(p, "--host_ca"))) {
                show_ca_config_box(NULL);
                exit(0);
            } else if (!strcmp(p, "-cfgpanel")) {
                /* KiTTY: already acted on by the WinMain pre-scan
                 * (windows/window.c), which reads - and blanks it from - the
                 * ANSI command line. THIS parser works from GetCommandLineW,
                 * a separate copy the blanking cannot reach, so the option
                 * has to be known here too or it derails the parse ("unknown
                 * option") - which is what kept -cfgpanel and
                 * -demo-config-box from composing for per-panel screenshots.
                 * Skip it and its argument; the panel is already recorded. */
                if (arglist->args[arglistpos])
                    arglistpos++;
            } else if (!strcmp(p, "-cfgloaded")) {
                /* KiTTY: same story as -cfgpanel above, no argument. The
                 * pre-scan already recorded it; just don't derail. */
#ifdef KITTY_TEST_BUILD_LABEL
            /* Review tooling exists in TEST BUILDS only - a release knows
             * neither the flag nor the code. */
            } else if (!strcmp(p, "-demo-templates")) {
                /* KiTTY: page through every template dialog as authored,
                 * for spacing review (kitty_dlgbox.c). */
                kitty_demo_templates();
                exit(0);
#endif
            } else if (!strcmp(p, "-demo-config-box")) {
                if (!arglist->args[arglistpos]) {
                    cmdline_error("%s expects an output filename", p);
                } else {
                    demo_config_box = true;
                    dialog_box_demo_screenshot_filename =
                        cmdline_arg_to_filename(arglist->args[arglistpos++]);
                }
            } else if (!strcmp(p, "-demo-terminal")) {
                if (!arglist->args[arglistpos] ||
                    !arglist->args[arglistpos+1]) {
                    cmdline_error("%s expects input and output filenames", p);
                } else {
                    const char *infile =
                        cmdline_arg_to_str(arglist->args[arglistpos++]);
                    terminal_demo_screenshot_filename =
                        cmdline_arg_to_filename(arglist->args[arglistpos++]);
                    FILE *fp = fopen(infile, "rb");
                    if (!fp)
                        cmdline_error("can't open input file '%s'", infile);
                    demo_terminal_data = strbuf_new();
                    char buf[4096];
                    int retd;
                    while ((retd = fread(buf, 1, sizeof(buf), fp)) > 0)
                        put_data(demo_terminal_data, buf, retd);
                    fclose(fp);
                }
            } else if (*p != '-') {
                cmdline_error("unexpected argument \"%s\"", p);
            } else {
                cmdline_error("unknown option \"%s\"", p);
            }
        }
    }

#ifdef MOD_PERSO
    /* KiTTY: an ssh:// or telnet:// link opens the saved session it matches
     * ([KiTTY] urlsessions). Before the replay below, so an option given
     * with the link still applies on top of the session, as with -load. */
    kitty_urlsession_apply(conf);
#endif
    NETDBG_TS("cmdline: before cmdline_run_saved");
    cmdline_run_saved(conf);
    NETDBG_TS("cmdline: after cmdline_run_saved");


#ifdef MOD_PERSO
    /* Whole-store export/import (do-and-exit). Runs here, after the storage
     * backend is initialised, so it targets the active store (registry or
     * portable). The bundle carries its OWN protection - a password from
     * -bundlepwfile, or -bundlethispc for a local-only backup - so neither path
     * touches the store's master password. */
    if (kitty_cli_exportdir) {
        int fail = 0, n, wrapfailed;
        char *msg, *skips;
        /* No silent fallback, exactly as in the GUI: without one of the two
         * switches this used to CREATE a master password for the user's own
         * store as a side effect. Say what to pass instead of doing that. */
        if (!kitty_cli_bundlepw && !kitty_cli_bundle_thispc) {
            KittyCliReport(KT_CAP_SESSION_EXPORT, KT_CLI_EXPORT_NEEDS_PROTECTION, 1);
            cleanup_exit(1);
        }
        /* the folder with its parents (a path that may not exist yet);
         * not there: nothing written */
        if (!kitty_make_folder(kitty_cli_exportdir)) {
            char *why = dupprintf(KT_STOREMOVE_COPY_NO_FOLDER_FMT,
                                  win_strerror(GetLastError()));
            msg = dupprintf(KT_STOREMOVE_COPY_BLOCKED, kitty_cli_exportdir, why);
            kitty_cli_bundlepw_burn();
            KittyCliReport(KT_CAP_SESSION_EXPORT, msg, 1);
            sfree(why);
            sfree(msg);
            cleanup_exit(1);
        }
        if (kitty_cli_bundle_thispc) kitty_set_bundle_dpapi_only(1);
        else                         kitty_set_bundle_passphrase(kitty_cli_bundlepw);
        kitty_cli_bundlepw_burn();
        n = kitty_export_all_to_dir(kitty_cli_exportdir, &fail);
        /* a password left out (its wrap failed) is a partial result, as a
         * failed session is: listed, and the run exits 1 */
        wrapfailed = kitty_bundle_wrap_failed();
        skips = kitty_bundle_wrap_report();
        kitty_clear_bundle_context();
        msg = dupprintf(KT_CLI_EXPORT_DONE,
                        n, fail, kitty_cli_exportdir,
                        kitty_cli_bundle_thispc ? KT_CLI_EXPORT_THISPC_NOTE : "");
        if (skips) {                  /* the folder and the list whole */
            char *all = dupcat(msg, skips);
            sfree(msg);
            msg = all;
            sfree(skips);
        }
        /* the named proxies not loadable, counted in fail */
        if ((skips = kitty_export_proxies_skipped_report()) != NULL) {
            char *all = dupcat(msg, skips);
            sfree(msg);
            msg = all;
            sfree(skips);
        }
        kitty_cli_result(KT_CAP_SESSION_EXPORT, msg, (fail || wrapfailed));
        sfree(msg);
        cleanup_exit((fail || wrapfailed) ? 1 : 0);
    }
    if (kitty_cli_importdir) {
        int fail = 0, prox = 0, n;
        int kept = kitty_mpw_kept_count();   /* passwords kept: master password locked */
        int nosetup = kitty_mpw_kept_nosetup_count();   /* ... or never set up */
        int dpapi = kitty_mpw_kept_dpapi_count();       /* ... or DPAPI failed */
        char *msg;
        kitty_cli_store_refused(KT_CAP_SESSION_IMPORT);   /* readonly=yes */
        /* A password-protected bundle with no password given would fall through
         * to the master-password prompt - which is interactive, and this path
         * exists for scripts. Refuse with the switch name instead. */
        if (kitty_bundle_needs_password(kitty_cli_importdir) && !kitty_cli_bundlepw) {
            KittyCliReport(KT_CAP_SESSION_IMPORT, KT_CLI_IMPORT_NEEDS_PASSWORD, 1);
            cleanup_exit(1);
        }
        /* A "this PC only" bundle of another account or PC: nothing imported,
         * as with the Import button. Was: its sessions imported with empty
         * passwords, exit code 0. */
        if (kitty_bundle_dpapi_foreign(kitty_cli_importdir)) {
            KittyCliReport(KT_CAP_SESSION_IMPORT, KT_BRIDGE_IMPORT_DPAPI_FOREIGN, 1);
            cleanup_exit(1);
        }
        if (kitty_cli_bundlepw) {
            kitty_set_bundle_import(1);
            kitty_set_bundle_passphrase(kitty_cli_bundlepw);
            kitty_cli_bundlepw_burn();
        }
        n = kitty_import_dir(kitty_cli_importdir, &fail, &prox, NULL, 1);
        kitty_clear_bundle_context();
        if (n < 0) {
            msg = dupprintf(KT_IMPORT_FOLDER_UNREADABLE_FMT, kitty_cli_importdir,
                            kitty_win_reason(GetLastError()));
            kitty_cli_result(KT_CAP_SESSION_IMPORT, msg, 1);
            sfree(msg);
            cleanup_exit(1);
        }
        /* before the box: a running launcher need not wait for its answer */
        kitty_notify_launcher_sessions_changed();
        msg = dupprintf(KT_CLI_IMPORT_DONE,
                        n, prox, fail, kitty_cli_importdir);
        /* a password not saved (the master password locked) is a partial
         * result, as a failed session is */
        kept = kitty_mpw_kept_count() - kept;
        nosetup = kitty_mpw_kept_nosetup_count() - nosetup;
        dpapi = kitty_mpw_kept_dpapi_count() - dpapi;
        if (kept > 0) {
            char *add = dupprintf(nosetup == kept ? KT_CLI_IMPORT_NOSETUP_FMT :
                                  dpapi == kept   ? KT_CLI_IMPORT_DPAPI_FMT
                                                  : KT_CLI_IMPORT_KEPT_FMT,
                                  kept);
            char *all = dupcat(msg, add);
            sfree(add);
            sfree(msg);
            msg = all;
        }
        kitty_cli_result(KT_CAP_SESSION_IMPORT, msg, fail || kept > 0);
        sfree(msg);
        cleanup_exit((fail || kept > 0) ? 1 : 0);
    }
    /* Whole-store moves between the registry and a folder (do-and-exit),
     * the command-line form of Application > Migration > KiTTY.ini
     * migration. Same password rules as above: the copy's master password
     * comes from -bundlepwfile, or -bundlethispc chooses DPAPI. */
    if (kitty_cli_update) {
        kitty_update_run_standalone();
        cleanup_exit(0);
    }
    if (kitty_cli_xfer) {
        /* The session's password was decrypted as -load read it, with the
         * master password unlocked there when it needed it. No session, or
         * one without a host: nothing to open. */
        kitty_wev_missing_features();   /* no terminal: event 902 here */
        if (!*conf_get_str(conf, CONF_host) &&
            !*conf_get_str(conf, CONF_sftpconnect))
            cmdline_error(KT_CLI_XFER_NEEDS_SESSION,
                          kitty_cli_xfer == 1 ? "-winscp" : "-filezilla");
        kitty_xfer_cli_open(conf, kitty_cli_xfer);
        cleanup_exit(0);
    }
    if (kitty_cli_backupnow) {
        char *msg;
        kitty_cli_store_refused(KT_CAP_BACKUP);   /* readonly=yes: no backup */
        /* it reported "written" whether or not anything was */
        if (!SaveRegistryKeyNow()) {
            msg = dupprintf(KT_CLI_BACKUP_FAILED_FMT, kitty_sav_save_reason());
            KittyCliReport(KT_CAP_BACKUP, msg, 1);
            sfree(msg);
            cleanup_exit(1);
        }
        msg = dupprintf(KT_CLI_BACKUP_DONE,
                        GetKittySavFile() ? GetKittySavFile() : KT_CLI_BACKUP_NO_TARGET);
        KittyCliReport(KT_CAP_BACKUP, msg, 0);
        sfree(msg);
        cleanup_exit(0);
    }
    if (kitty_cli_portablecopy) {
        struct ksm_result r;
        char *msg;   /* the summary whole: 2048 bytes cut it */
        if (!kitty_cli_bundlepw && !kitty_cli_bundle_thispc) {
            KittyCliReport(KT_CAP_PORTABLE_COPY, KT_CLI_PORTABLECOPY_NEEDS_PROTECTION, 1);
            cleanup_exit(1);
        }
        kitty_portable_copy_core(kitty_cli_portablecopy,
                                 kitty_cli_bundle_thispc ? NULL : kitty_cli_bundlepw,
                                 kitty_cli_bundle_thispc, &r, &msg);
        kitty_cli_bundlepw_burn();
        kitty_cli_result(KT_CAP_PORTABLE_COPY, msg ? msg : "", r.fail);
        sfree(msg);
        cleanup_exit(r.fail ? 1 : 0);
    }
    if (kitty_cli_takefolder) {
        struct ksm_result r;
        char *msg;   /* the summary whole: 2048 bytes cut it */
        kitty_cli_store_refused(KT_CAP_TAKE_FOLDER);   /* readonly=yes */
        if (kitty_take_folder_needs_password(kitty_cli_takefolder) &&
            !kitty_cli_bundlepw) {
            KittyCliReport(KT_CAP_TAKE_FOLDER, KT_CLI_TAKEFOLDER_NEEDS_PASSWORD, 1);
            cleanup_exit(1);
        }
        kitty_take_folder_core(kitty_cli_takefolder, kitty_cli_bundlepw, 1,
                               &r, &msg);
        kitty_cli_bundlepw_burn();
        kitty_notify_launcher_sessions_changed();
        kitty_cli_result(KT_CAP_TAKE_FOLDER, msg ? msg : "", r.fail);
        sfree(msg);
        cleanup_exit(r.fail ? 1 : 0);
    }
#endif

    if (demo_config_box) {
        /* KiTTY: upstream fakes the session list here so a demo shot cannot
         * leak the user's real sessions. In PORTABLE mode the store is a
         * prepared fixture - the screenshot pipeline's clean room seeds the
         * synthetic sessions and folders the picture exists to show - so the
         * fake would hide exactly that. Registry mode keeps the fake: that
         * store is the user's. */
        extern int kitty_storage_is_portable(void);
        if (!kitty_storage_is_portable())
            sesslist_demo_mode = true;
        load_open_settings(NULL, conf);
        conf_set_str(conf, CONF_host, "demo-server.example.com");
        do_config(conf);
        cleanup_exit(0);
    } else if (demo_terminal_data) {
        /* Ensure conf will cause an immediate session launch */
        load_open_settings(NULL, conf);
        conf_set_str(conf, CONF_host, "demo-server.example.com");
        conf_set_int(conf, CONF_close_on_exit, FORCE_OFF);
    } else {
        /*
         * Bring up the config dialog if the command line hasn't
         * (explicitly) specified a launchable configuration.
         */
#ifdef MOD_PERSO
        /* KiTTY: -cfgbox wins over "these settings are launchable". */
        if (kitty_start_at_config_box)
            special_launchable_argument = false;
#endif
        if (!(special_launchable_argument || cmdline_host_ok(conf))
#ifdef MOD_PERSO
            || kitty_start_at_config_box
#endif
            ) {
#ifdef MOD_PERSO
            /* KiTTY: prompt once, up front, to unlock the portable master
             * password (launcher-mpw-sharing "unlock at startup") BEFORE the
             * last-session pre-fill below, so the pre-fill decrypts the stored
             * password into conf - an unlocked store bypasses the defer, so the
             * pre-filled session can be Opened directly without retyping it.
             * No-op in registry mode / already unlocked (e.g. a key inherited
             * from a parent KiTTY) / when no master password is set. */
            { extern int kitty_mpw_startup_unlock(void); kitty_mpw_startup_unlock(); }
            /* KiTTY: auto-load the last-used session into the config box so it
             * opens pre-filled (and the saved-session list auto-selects it).
             * Only if it still exists.
             *
             * Two ways out of it, both quick connect (hknet/KiTTY#23): the box
             * comes up on Default Settings with the caret in Host Name, so a
             * typed host always starts from the same known configuration. Set
             * [ConfigBox] loadlastsession=no to work that way permanently; or
             * simply load "Default Settings" once, which is remembered like any
             * other session and arms the mode until another session is loaded.
             * The second needs no setting and no switching back and forth. */
            {
                char *lastsess = kitty_get_last_session_dup(); /* in full */
                bool havelast = lastsess != NULL && *lastsess;

                if (kitty_start_quick_connect || !GetLoadLastSessionFlag() ||
                    (havelast && !strcmp(lastsess, "Default Settings"))) {
                    SetQuickConnectMode(1);
                    /* Quick Connect Serial: Serial, the first port detected,
                     * the speed of the last one */
                    if (kitty_start_quick_serial)
                        kitty_serial_quick_setup(conf);
                } else if (havelast && !kitty_start_at_config_box) {
                    /* Not when a parent handed us settings: they are the whole
                     * point of this window, and loading the last-used session
                     * over the top would throw them away. */
                    struct sesslist sl;
                    int i, found = 0;
                    get_sesslist(&sl, true);
                    for (i = 0; i < sl.nsessions; i++)
                        if (!strcmp(sl.sessions[i], lastsess)) { found = 1; break; }
                    get_sesslist(&sl, false);
                    if (found) {
                        /* Defer any master-password prompt: the startup pre-fill
                         * must not force an unlock before the config box even
                         * appears. A protected password loads locked (empty);
                         * an explicit Load / "show password" / connect prompts
                         * at the real point of use. */
                        kitty_set_defer_mpw_prompt(1);
                        load_settings(lastsess, conf);
                        kitty_set_defer_mpw_prompt(0);
                        /* counted as Load: Save writes it back without
                         * the overwrite question */
                        kitty_cfgbox_startup_loaded(lastsess, conf);
                    }
                }
                sfree(lastsess);
            }
#endif
#ifdef MOD_PERSO
            /* KiTTY: register a BARE relaunch (no arguments -> reopens the
             * configuration box) BEFORE we show it, so that if an in-place MSI
             * upgrade closes this window while the config box is open - the
             * case where the update was started from the config window and it
             * never came back - the Restart Manager brings the
             * config box back, like it does the tray apps. If the user then Opens
             * a saved session, the registration just before prepare_session below
             * upgrades this to -load "NAME"; an ad-hoc/host-typed Open leaves the
             * bare config-box relaunch in place (we can't restore a live ad-hoc
             * connection, but a reappearing window beats a silent vanish). */
            RegisterApplicationRestart(L"", 0);
#endif
            NETDBG_TS("cmdline: before do_config (config box)");
            if (!do_config(conf)) {
#ifdef MOD_PERSO
                kitty_wev_missing_features();   /* no terminal: event 902 here */
#endif
                cleanup_exit(0);
            }
#ifdef MOD_PERSO
            /* KiTTY: back up the config store when the startup config box is
             * committed (Open) - portable: a dated Backups\ folder; registry:
             * kitty084.sav. Previously only a mid-session "Change Settings" apply
             * did this, so a portable user who never reconfigures mid-session
             * got no backup. Self-skips when disabled / no sav target. */
            SaveRegistryKey();
            /* KiTTY: a quick connect to a serial line remembers its speed
             * for the next one (hknet/KiTTY#86) */
            kitty_serial_quick_remember(conf);
#endif
            NETDBG_TS("cmdline: after do_config (user closed config box)");
        }
    }

#ifdef MOD_PERSO
    /* KiTTY: register this terminal with the MSI Restart Manager so an in-place
     * upgrade relaunches it afterwards, reconnecting the session. We do it HERE
     * rather than from the raw command line in WinMain so that EVERY launch path
     * is covered uniformly: command-line "-load NAME", the "@NAME" shortcut, and
     * - the case the old WinMain check missed - a saved session Opened from the
     * config box (no launchable argument on the command line). conf is fully
     * populated at this point, so CONF_sessionname reliably holds the saved
     * session's name, or is empty for an ad-hoc/host-typed terminal.
     *
     * We rebuild a CLEAN `-load "NAME"` from that name instead of replaying the
     * original command line: launcher-spawned sessions carry a "-mpwkey <handle>"
     * token whose inherited handle is DEAD in the relaunched process (so the
     * replayed relaunch failed to start), plus "-send-to-tray".
     *
     * A session that knows its saved-session name registers as `-load "NAME"`.
     * That includes sessions arriving via the &filemap conf-passing path
     * (kitty_bridge.c / RunConfig: config-box Start, Duplicate Session, "open
     * new with current settings", password-auth sessions): conf_serialise
     * carries every set key, NOT_SAVED ones like CONF_sessionname included, so
     * the child knows its name (a Start-spawned child
     * registers -load). Only a genuinely unnamed launchable session (ad-hoc
     * host typed into the box) registers a BARE relaunch, which reopens the
     * config box - a blank reopen beats a silent vanish.
     *
     * History, so nobody re-breaks this: the .58 upgrade rollback ("a critical
     * application holds files in use - reboot necessary") was NOT caused by a
     * missing name here - it was the always-on restricted-ACL bug in
     * RunConfig (kitty_launcher.c, fixed alongside this comment): the Restart
     * Manager cannot inspect an ACL-restricted process, classifies it
     * RmCritical, and then neither shows its files-in-use dialog nor closes/
     * restarts ANY window; the installer's CloseApplication step rescues the
     * upgrade but nothing reopens. Registration here only helps once the
     * process is inspectable. Quoting matches the other KiTTY `-load "NAME"`
     * builders (plain double quotes, no escaping). */
    {
        const char *sessname = conf_get_str(conf, CONF_sessionname);
        if (sessname && *sessname) {
            /* -load "NAME", and -winname "<name>" while the window has one,
             * else -winslot <n> (window.c; re-registered there whenever the
             * name or the number changes). */
            kitty_restart_register_session(sessname);
        } else if (conf_launchable(conf)) {
            RegisterApplicationRestart(L"", 0);
        }
    }
#endif

    NETDBG_TS("cmdline: before prepare_session");
    prepare_session(conf);
    NETDBG_TS("cmdline: after prepare_session / return");
}

const struct BackendVtable *backend_vt_from_conf(Conf *conf)
{
    if (demo_terminal_data) {
        return &null_backend;
    }

    /*
     * Select protocol. This is farmed out into a table in a
     * separate file to enable an ssh-free variant.
     */
    const struct BackendVtable *vt = backend_vt_from_proto(
        conf_get_int(conf, CONF_protocol));
    if (!vt) {
        char *str = dupprintf("%s Internal Error", kitty_product_name());
        MessageBox(NULL, "Unsupported protocol number found",
                   str, MB_OK | MB_ICONEXCLAMATION);
        sfree(str);
        cleanup_exit(1);
    }
    return vt;
}

const wchar_t *get_app_user_model_id(void)
{
#ifdef MOD_PERSO
    /* KiTTY: must match the AppUserModelID the installer puts on the pinned
     * shortcuts ("kappernet.KiTTY"); otherwise the running window's taskbar
     * button groups under an unregistered AUMID and shows a blank icon even
     * though its window icon is valid. */
    return L"kappernet.KiTTY";
#else
    return L"SimonTatham.PuTTY";
#endif
}

static void demo_terminal_screenshot(void *ctx, unsigned long now)
{
    HWND hwnd = (HWND)ctx;
    char *err = save_screenshot(hwnd, terminal_demo_screenshot_filename);
    if (err) {
        MessageBox(hwnd, err, "Demo screenshot failure", MB_OK | MB_ICONERROR);
        sfree(err);
    }
    cleanup_exit(0);
}

void gui_terminal_ready(HWND hwnd, Seat *seat, Backend *backend)
{
    if (demo_terminal_data) {
        ptrlen data = ptrlen_from_strbuf(demo_terminal_data);
        seat_stdout(seat, data.ptr, data.len);
        schedule_timer(TICKSPERSEC, demo_terminal_screenshot, (void *)hwnd);
    }
}
