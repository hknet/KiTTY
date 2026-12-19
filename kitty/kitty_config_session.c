/*
 * kitty_config_session.c - the Session tab of the configuration box: the session list with
 * its folders and filter, the per-session handlers, the host-key scan, and
 * the builders of the Session, Terminal, Window and Connection panels.
 * Connection/Proxy also emits Application/Workplace Proxy.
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
#include "kitty_secretstore.h" /* a login script kept: master password locked */
#include "kitty_migrate.h" /* Application > Migration: the session importer */
#include "kitty_text.h"    /* the words the panels show */
#include "kitty_inikeys.h" /* KI_*: the kitty.ini key names */
#include "kitty_notes.h"   /* the application notification: its escapes and its notice */
#include "kitty_oldwin.h"   /* record what an older Windows does not have */
#include "kitty_winpos.h"   /* the remembered window position, per session and monitor layout */
#include "kitty_sessionpath.h"   /* session names as folder paths (hknet/KiTTY#55) */
#include "kitty_sessionrename.h"  /* moving a session with what hangs off its name */
#include "kitty_sessorder.h"      /* the manual order of the rows */
#include "kitty_sessorg.h"       /* Organize sessions, Arrange, the folder-delete box */
#include "kitty_tags.h"          /* Session > Startup, "Session Tags" (hknet/KiTTY#60) */
#include "kitty_dlgbox.h"        /* the modeless info box */
#include "kitty_common.h"
#include "kitty.h"
#include "kitty_params.h"
#include "kitty_regbackup.h"
#include "kitty_broadcast.h"
#include "kitty_launcher.h"
#include "kitty_iconpick.h"   /* Choose... beside the icon number (#62) */
#include "kitty_sessicon.h"
#include "kitty_tools.h"
#include "kitty_gui.h"
#include "mini/mini.h"
#include "kitty_bridge.h"
#include "kitty_registry.h"
#include "kitty_userpath.h"
#include "kitty_storemove.h"
#include "kitty_mpw.h"
#include "kitty_config.h"
#include "kitty_msgbox.h"   /* themed MessageBox routing */
#include "kitty_pwmem.h"    /* passwords wrapped in memory */
#include <commctrl.h>       /* SetWindowSubclass: the shortcut editor's key-capture field */
#include <shellapi.h>       /* ShellExecuteW: a red row's Show in Explorer */
#include "kitty_hostkeys.h"
#include "kitty_hostkey_verify.h"
#include "kitty_hostkey_acceptnew.h"   /* the global accept-new switch */
#include "kitty_config_int.h"   /* what the kitty_config_*.c files share */
#include "kitty_algbaseline.h"   /* the note under the algorithm lists */
#include "kitty_serialports.h"  /* the serial line and speed drop-downs */
#include "kitty_logkeep.h"      /* the Logging panel greys on its time-code test */
#include "kitty_url_regex.h"    /* kitty_urlregex_error: the custom-regex field's red line */
#include "kitty_commentview.h"  /* the comment box under the list: links that open */
#include "kitty_authenticode.h"  /* kitty_verify_sibling_why: Create new Key... */
#include "kitty_winerr.h"        /* kitty_win_reason */
#include "kitty_scriptbridge.h" /* the script bridge key: the installation's */

#define KITTY_WORKPLACE_BOX_TITLE "Workplace proxy mode"
#define DISPLAY_RECONFIGURABLE_PROTOCOL(which_proto) \
    (backend_vt_from_proto(which_proto) && \
     (!midsession || protocol == (which_proto)))
#define DISPLAY_NON_RECONFIGURABLE_PROTOCOL(which_proto) \
    (backend_vt_from_proto(which_proto) && !midsession)

/* ==== Per-session handlers: position, scripts, passwords, pins ========== */

/* hknet/KiTTY#62: Choose... beside the icon number. A library in the file
 * field (.dll, .exe, .icl) shows its icons. Otherwise the built-in set
 * shows: a pick empties an .ico in the file field, because the file wins
 * over the number and the pick would change nothing on screen. */
struct icon_pick_ctrls { dlgcontrol *num, *file, *preview; };

/* The preview above them: the icon the window gets from what the panel
 * holds now (saved or not), drawn again at each change of the number, the
 * file or a pick. */
static HICON icon_preview_image(dlgcontrol *ctrl, void *data, int px, bool dark)
{
    Conf *conf = (Conf *)data;
    Filename *fn;
    char *file;
    HICON h;
    (void)ctrl;
    if (!conf)
        return NULL;
    fn = conf_get_filename(conf, CONF_iconefile);
    file = fn ? filename_expand_str(fn) : NULL;
    h = kitty_icon_for(conf_get_int(conf, CONF_icone), file, px, dark);
    sfree(file);
    return h;
}
static struct icon_pick_ctrls *g_icon_pick = NULL;
static void icon_preview_follow(dlgparam *dlg, int event)
{
    if ((event == EVENT_VALCHANGE || event == EVENT_REFRESH) &&
        g_icon_pick && g_icon_pick->preview)
        dlg_image_redraw(g_icon_pick->preview, dlg);
}
static void icon_num_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    conf_editbox_handler(ctrl, dlg, data, event);
    icon_preview_follow(dlg, event);
}
static void icon_file_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    conf_filesel_handler(ctrl, dlg, data, event);
    icon_preview_follow(dlg, event);
}
static void icon_pick_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    struct icon_pick_ctrls *ipc = (struct icon_pick_ctrls *)ctrl->context.p;
    Conf *conf = (Conf *)data;
    Filename *fn;
    char *path, *numtxt;
    bool lib;
    int cur, n;
    if (event != EVENT_ACTION)
        return;
    fn = dlg_filesel_get(ipc->file, dlg);
    path = filename_expand_str(fn);
    filename_free(fn);
    if (!path)
        path = dupstr("");
    lib = *path && kitty_icon_is_library(path);
    numtxt = dlg_editbox_get(ipc->num, dlg);
    cur = numtxt ? atoi(numtxt) : 0;
    sfree(numtxt);
    n = kitty_icon_pick(GetActiveWindow(), lib ? path : NULL, cur);
    if (n >= 0) {
        char buf[16];
        sprintf(buf, "%d", n);
        dlg_editbox_set(ipc->num, dlg, buf);
        conf_set_int(conf, CONF_icone, n);
        if (!lib && *path) {
            Filename *none = filename_from_str("");
            dlg_filesel_set(ipc->file, dlg, none);
            conf_set_filename(conf, CONF_iconefile, none);
            filename_free(none);
        }
        icon_preview_follow(dlg, EVENT_VALCHANGE);
    }
    sfree(path);
}

/* KiTTY: "Remember window position and size" keeps one entry per session and monitor
 * layout (kitty_winpos.c). With it on, the Position panel's Top/Left and the
 * Window panel's Columns/Rows show and edit that entry for the layout the
 * configuration box is on now: Load copies the entry into the conf, Save
 * writes the conf's values back into it. */
static void kitty_winpos_load_into_conf(const char *session, Conf *conf)
{
    struct kitty_termpos pos;
    if (!conf_get_bool(conf, CONF_remember_winpos)) return;
    if (!kitty_winpos_session_get(session, kitty_winpos_layout_hash(), &pos))
        return;
    conf_set_int(conf, CONF_xpos, pos.left);
    conf_set_int(conf, CONF_ypos, pos.top);
    if (pos.cols > 0 && pos.rows > 0) {
        conf_set_int(conf, CONF_width, pos.cols);
        conf_set_int(conf, CONF_height, pos.rows);
    }
}
static void kitty_winpos_save_from_conf(const char *session, Conf *conf)
{
    struct kitty_termpos pos;
    if (!conf_get_bool(conf, CONF_remember_winpos)) return;
    if (kitty_winpos_is_shared_window(session)) return;
    /* the panels show no maximised state: keep the one the entry has */
    if (!kitty_winpos_session_get(session, kitty_winpos_layout_hash(), &pos))
        pos.maximised = 0;
    pos.left = conf_get_int(conf, CONF_xpos);
    pos.top = conf_get_int(conf, CONF_ypos);
    pos.cols = conf_get_int(conf, CONF_width);
    pos.rows = conf_get_int(conf, CONF_height);
    kitty_winpos_session_set(session, kitty_winpos_layout_hash(), &pos);
}

/* Auto-login password editbox handler. Behaves like the stock ED_STR editbox,
 * but the first time the field is made non-empty in a dialog session it shows
 * a one-time security consent (the password is stored reversibly-encrypted; SSH
 * keys are recommended). Declining clears the field. Consent happens HERE, at
 * configuration time, so the auto-login itself stays silent at connect time. */
/*
 * The login script box: show the script as lines, store it protected.
 *
 * The conversions live in kitty.c next to ReadInitScript, so the legacy decode -
 * and with it the compiled-in constant being retired - stays in one file.
 *
 * EVENT_REFRESH decrypts for display; EVENT_VALCHANGE re-wraps what was typed.
 * That is the same shape the auto-login password below uses: the user handles
 * plaintext and the protection is invisible, rather than the raw stored value
 * being put in front of them to edit by hand.
 */

/* The login-script box, captured at build time so the "Load from file..." button
 * beside it can fill it in. Same trick as g_autopw_ctrl below. */
static dlgcontrol *g_loginscript_ctrl = NULL;

#ifdef MOD_FAR2L
/* "Forget always-allowed far2l clients": empties Far2lClientIds, so for every
 * far2l client the question comes back (with the far2l clipboard set to Ask). */
static void kitty_far2l_forget_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                       void *data, int event)
{
    Conf *conf = (Conf *)data;
    if (event == EVENT_ACTION)
        conf_set_str(conf, CONF_far2l_client_ids, "");
}
#endif

static void kitty_loginscript_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                      void *data, int event)
{
    Conf *conf = (Conf *)data;
    if (event == EVENT_REFRESH) {
        char *txt = kitty_loginscript_to_text(
            conf_get_str(conf, CONF_scriptfilecontent));
        dlg_editbox_set(ctrl, dlg, txt ? txt : "");
        if (txt) { smemclr(txt, strlen(txt)); sfree(txt); }
    } else if (event == EVENT_VALCHANGE) {
        char *txt = dlg_editbox_get(ctrl, dlg);
        int locked = 0;
        char *stored = kitty_loginscript_from_text(txt ? txt : "", &locked);
        if (locked) {
            /* the wrap was refused (the master password locked, DPAPI
             * failing): the stored script stays. Reported once per
             * session - this runs at every key typed */
            static char *told = NULL;    /* the session name, in full */
            const char *name = conf_get_str(conf, CONF_sessionname);
            if (!told || strcmp(told, name)) {
                sfree(told);
                told = dupstr(name);
                ksec_report_locked_save(KSEC_KEPT_SCRIPT, name);
            }
        } else
            conf_set_str(conf, CONF_scriptfilecontent, stored ? stored : "");
        if (stored) { smemclr(stored, strlen(stored)); sfree(stored); }
        if (txt) { smemclr(txt, strlen(txt)); sfree(txt); }
    }
}

/*
 * "Load from file..." beside the login-script box.
 *
 * Classic KiTTY had a file picker that read the script, inlined it into the
 * session and then cleared itself. This port had bound that picker to the wrong
 * setting entirely - CONF_scriptfile, which belongs to the rutty scripting - so
 * it silently changed a different feature and never loaded anything. This
 * replaces it honestly: read the file INTO THE BOX, and touch nothing else.
 *
 * It deliberately does not arm the running session or write CONF_scriptfile. The
 * file is a source of text, nothing more; what is saved with the session is
 * whatever ends up in the box, which the user can still read and edit before
 * saving. Setting the box fires the normal VALCHANGE, so the value is protected
 * and stored by the ordinary path.
 */
/* One line of fp in full, its line end off (sfree it); NULL at the end of
 * the file. A line is never split, whatever its length. */
static char *kcs_read_line_dup(FILE *fp)
{
    strbuf *sb = strbuf_new_nm();
    int c, any = 0;
    while ((c = fgetc(fp)) != EOF) {
        any = 1;
        if (c == '\n')
            break;
        put_byte(sb, (unsigned char)c);
    }
    if (!any) {
        strbuf_free(sb);
        return NULL;
    }
    while (sb->len && (sb->s[sb->len-1] == '\r' || sb->s[sb->len-1] == '\n'))
        strbuf_shrink_to(sb, sb->len - 1);
    return strbuf_to_str(sb);
}

static void kitty_loginscript_load_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                           void *data, int event)
{
    if (event != EVENT_ACTION)
        return;
    if (!g_loginscript_ctrl) {
        dlg_error_msg(dlg, KT_CFG_LOGINSCRIPT_NO_BOX);
        return;
    }
    {
        char *path = kitty_pick_open_dup(GetActiveWindow(),
                          KT_CFG_LOGINSCRIPT_SELECT,
                          "Script files (*.txt;*.ksc)|*.txt;*.ksc|All files (*.*)|*.*|",
                          NULL);
        if (!path)
            return;                       /* cancelled */
        {
            FILE *fp = fopen(path, "rb");
            strbuf *sb;
            char *line;
            sfree(path);
            if (!fp) {
                dlg_error_msg(dlg, KT_CFG_LOGINSCRIPT_OPEN_FAILED);
                return;
            }
            sb = strbuf_new_nm();
            while ((line = kcs_read_line_dup(fp)) != NULL) {
                size_t n = strlen(line);
                /* Blank lines are dropped here as well as on the way to storage:
                 * an empty wait-for entry matches ANY output and would fire the
                 * next send immediately. Better to never show one. */
                if (n > 0) {
                    if (sb->len)
                        put_dataz(sb, "\r\n");
                    put_dataz(sb, line);
                }
                smemclr(line, n);
                sfree(line);
            }
            fclose(fp);
            {
                char *txt = strbuf_to_str(sb);
                dlg_editbox_set(g_loginscript_ctrl, dlg, txt);
                smemclr(txt, strlen(txt));
                sfree(txt);
            }
        }
    }
}

static void kitty_autopw_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                 void *data, int event)
{
    Conf *conf = (Conf *)data;
    if (event == EVENT_REFRESH) {
        /* CONF_password is kept UTF-8 (the SSH password prompt is UTF-8, and the
         * storage layer normalises legacy values to UTF-8 on load), so display
         * and read the field as UTF-8 rather than the system codepage.
         * The Conf holds the value WRAPPED (kitty_pwmem.c): the plaintext
         * exists only in this buffer, burned before the handler returns. */
        char pw[KITTY_PW_MAX + 1];
        kitty_pw_get(conf, CONF_password, pw, sizeof(pw));
        dlg_editbox_set_utf8(ctrl, dlg, pw);
        smemclr(pw, sizeof(pw));
    } else if (event == EVENT_VALCHANGE) {
        char *val = dlg_editbox_get_utf8(ctrl, dlg);
        /* Warn only when a password is being SET where conf currently has none
         * (i.e. a genuinely new auto-login password). Editing a session that
         * already has a stored password leaves conf non-empty, so no warning -
         * this also covers the re-entrant VALCHANGE that dlg_editbox_set fires
         * during EVENT_REFRESH (conf already holds the loaded password then). */
        if (strlen(val) > 0 && kitty_pw_empty(conf, CONF_password)) {
            if (!kitty_autopw_warn()) {
                /* Declined: clear the field and do not store. */
                dlg_editbox_set(ctrl, dlg, "");
                conf_set_str(conf, CONF_password, "");
                smemclr(val, strlen(val));
                sfree(val);
                return;
            }
        }
        kitty_pw_set_burn(conf, CONF_password, val);
        sfree(val);
    }
}

/*
 * A password edit box bound to a Conf key, for the panels built in this file.
 *
 * The stock conf_editbox_handler cannot serve one: a password key does not
 * hold the password but the wrapped form (kitty_pwmem.h), which the field
 * would show as a blob and store back as the user's password. A private copy
 * rather than a shared helper - config.c has the same one - because the two
 * files are alternative implementations of one dialog and are never linked
 * together, and anything they could share would have to sit in the GUI
 * library that the command-line tools do not link.
 */
static void kitty_proxypw_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                  void *data, int event)
{
    Conf *conf = (Conf *)data;
    int key = ctrl->context.i;

    if (event == EVENT_REFRESH) {
        char pw[KITTY_PW_MAX + 1];
        kitty_pw_get(conf, key, pw, sizeof(pw));
        dlg_editbox_set(ctrl, dlg, pw);
        smemclr(pw, sizeof(pw));
    } else if (event == EVENT_VALCHANGE) {
        char *val = dlg_editbox_get(ctrl, dlg);
        kitty_pw_set_burn(conf, key, val);
        sfree(val);
    }
}

/* "Show password" checkbox: unmasks a password editbox so the user can read
 * back what is stored. The checkbox's context holds the ADDRESS of the
 * variable that holds its editbox, not the editbox itself: the panels are
 * built in whatever order the tree is walked, and a control captured at build
 * time is null until its own panel has been built. Going through the variable
 * means the checkbox always finds the field it belongs to, and one handler
 * serves every password field instead of a copy per panel.
 *
 * Always starts masked when a panel is (re)opened, whatever it was last time -
 * a stored password should not appear on screen because the box happens to
 * reopen on that panel. */
static dlgcontrol *g_autopw_ctrl = NULL;    /* Connection/Login auto-login */
static dlgcontrol *g_proxypw_ctrl = NULL;   /* Connection/Proxy */
static void kitty_showpw_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                 void *data, int event)
{
    dlgcontrol **field = (dlgcontrol **)ctrl->context.p;
    if (!field || !*field)
        return;
    if (event == EVENT_REFRESH) {
        dlg_checkbox_set(ctrl, dlg, false);
        dlg_editbox_set_masked(*field, dlg, false);
    } else if (event == EVENT_VALCHANGE) {
        dlg_editbox_set_masked(*field, dlg, dlg_checkbox_get(ctrl, dlg));
    }
}

/* KSCP panel: OSC 7 cwd tracking and a fixed remote upload directory are two
 * mutually exclusive ways to choose the drag-drop / WinSCP target. PuTTY's
 * dialog API has no primitive to grey a control, so exclusivity is enforced by
 * auto-toggling: ticking OSC 7 clears the fixed dir, and typing a fixed dir
 * unticks OSC 7. The sibling controls are captured when the panel is built. */
static dlgcontrol *g_osc7_track_ctrl = NULL;
static dlgcontrol *g_pscp_remotedir_ctrl = NULL;

static void kitty_osc7_track_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                     void *data, int event)
{
    Conf *conf = (Conf *)data;
    if (event == EVENT_REFRESH) {
        dlg_checkbox_set(ctrl, dlg, conf_get_bool(conf, CONF_osc7_cwd_tracking));
    } else if (event == EVENT_VALCHANGE) {
        bool on = dlg_checkbox_get(ctrl, dlg);
        conf_set_bool(conf, CONF_osc7_cwd_tracking, on);
        if (on && g_pscp_remotedir_ctrl) {
            /* switching to auto-tracking retires any fixed directory */
            conf_set_str(conf, CONF_pscpremotedir, "");
            dlg_editbox_set(g_pscp_remotedir_ctrl, dlg, "");
        }
    }
}

static void kitty_pscp_remotedir_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                         void *data, int event)
{
    Conf *conf = (Conf *)data;
    if (event == EVENT_REFRESH) {
        dlg_editbox_set(ctrl, dlg, conf_get_str(conf, CONF_pscpremotedir));
    } else if (event == EVENT_VALCHANGE) {
        char *s = dlg_editbox_get(ctrl, dlg);
        conf_set_str(conf, CONF_pscpremotedir, s);
        if (*s && g_osc7_track_ctrl) {
            /* a fixed directory and OSC 7 tracking are mutually exclusive */
            conf_set_bool(conf, CONF_osc7_cwd_tracking, false);
            dlg_checkbox_set(g_osc7_track_ctrl, dlg, false);
        }
        sfree(s);
    }
}

#ifdef MOD_LAUNCHER
/* Shared launcher-hotkey helpers (kitty_bridge.c; kitty_config.c does not
 * include kitty.h). The parser is the SAME one the launcher registers with,
 * so what this file warns about is what the launcher will actually do. */
extern int kitty_hotkey_conflict_scan(unsigned int mods, unsigned int vk,
                                      const char *exclude, char *names, int nameslen);

/* KiTTY: record the configured key file's SHA256 fingerprint as this
 * session's pin (CONF_publickey_fingerprint). Reads the PUBLIC half only -
 * no passphrase is involved. The check itself runs at connect time
 * (ssh/userauth2-client.c), before any offer or passphrase prompt. */
static void kitty_keyfile_pin_record_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                             void *data, int event)
{
    Conf *conf = (Conf *)data;
    Filename *kf;
    strbuf *blob;
    char *alg = NULL, *comment = NULL, *full, *m;
    const char *error = NULL, *bare;
    (void)ctrl;
    if (event != EVENT_ACTION) return;
    kf = conf_get_filename(conf, CONF_keyfile);
    if (!kf || filename_is_null(kf)) {
        MessageBox(GetActiveWindow(),
                   KT_CFG_PIN_CHOOSE_KEY_FIRST,
                   KT_CAP_KEY_FINGERPRINT_PIN, MB_OK | MB_ICONWARNING);
        return;
    }
    blob = strbuf_new();
    if (!ppk_loadpub_f(kf, &alg, BinarySink_UPCAST(blob), &comment, &error)) {
        m = dupprintf(KT_CFG_PIN_READ_FAILED,
                      error ? error : KT_MSG_UNKNOWN_ERROR);
        MessageBox(kitty_cfg_modal_owner(), m, KT_CAP_KEY_FINGERPRINT_PIN,
                   MB_OK | MB_ICONWARNING);
        sfree(m);
        strbuf_free(blob);
        return;
    }
    full = ssh2_fingerprint_blob(ptrlen_from_strbuf(blob), SSH_FPTYPE_SHA256);
    /* Store the bare "SHA256:..." token; the connect-time compare accepts
     * either form, but the field stays short and copyable this way. */
    bare = strstr(full, "SHA256:");
    if (!bare) bare = full;
    conf_set_str(conf, CONF_publickey_fingerprint, bare);
    /* Only the fingerprint box (the button's context): dlg_refresh(NULL)
     * redrew every control of the panel, which read as the configuration
      * window reloading. */
    dlg_refresh((dlgcontrol *)ctrl->context.p, dlg);
    m = dupprintf(KT_CFG_PIN_RECORDED, full);
    MessageBox(GetActiveWindow(), m, KT_CAP_KEY_FINGERPRINT_PIN,
               MB_OK | MB_ICONINFORMATION);
    sfree(m);
    sfree(full);
    sfree(alg);
    sfree(comment);
    strbuf_free(blob);
}

/* KiTTY: "Create new Key..." - start the key generator beside this program
 * (kittygen.exe in a release, puttygen.exe in a dev build), with the gate of
 * kageant's "New key..." (windows/pageant.c): a kittygen not signed by our
 * publisher is refused, a kittygen of another version needs a Yes (default
 * No). A restricted process starts a restricted key generator. */
static void kitty_new_key_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                  void *data, int event)
{
    static const char *const names[] = { "kittygen.exe", "puttygen.exe" };
    char *self, *g = NULL, *slash;
    HWND owner = kitty_cfg_modal_owner();
    int why;
    (void)ctrl; (void)dlg; (void)data;
    if (event != EVENT_ACTION) return;
    self = kitty_module_path_dup(NULL);
    slash = self ? strrchr(self, '\\') : NULL;
    if (slash) {
        *slash = '\0';
        for (size_t i = 0; i < lenof(names) && !g; i++) {
            char *c = dupprintf("%s\\%s", self, names[i]);
            if (GetFileAttributesA(c) != INVALID_FILE_ATTRIBUTES)
                g = c;
            else
                sfree(c);
        }
    }
    sfree(self);
    if (!g) {
        MessageBox(owner, KT_CFG_KITTYGEN_MISSING, KT_CAP_CFG_KEYGEN,
                   MB_ICONINFORMATION | MB_OK);
        return;
    }
    why = kitty_verify_sibling_why(g);
    if (why == KITTY_SIBLING_SIGNATURE) {
        MessageBox(owner, KT_CFG_KITTYGEN_BLOCKED, KT_CAP_CFG_KEYGEN_BLOCKED,
                   MB_ICONERROR | MB_OK);
    } else if (why != KITTY_SIBLING_VERSION ||
               MessageBox(owner, KT_CFG_KITTYGEN_UNVERIFIED_Q,
                          KT_CAP_CFG_KEYGEN_UNVERIFIED,
                          MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES) {
        if ((INT_PTR)ShellExecuteA(owner, NULL, g,
                                   restricted_acl() ? "-restrict-acl" : NULL,
                                   NULL, SW_SHOWNORMAL) <= 32) {
            char *m = dupprintf(KT_START_FAILED_FMT, g,
                                kitty_win_reason(GetLastError()));
            MessageBox(owner, m, KT_CAP_CFG_KEYGEN, MB_ICONERROR | MB_OK);
            sfree(m);
        }
    }
    sfree(g);
}

/* KiTTY: open the modeless window-title placeholder reference (kitty_win.c).
 * Owned by the active window - the configuration box - so it stacks with it
 * rather than getting lost behind it. */
static void kitty_title_placeholders_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                             void *data, int event)
{
    (void)ctrl; (void)dlg; (void)data;
    if (event != EVENT_ACTION) return;
    kitty_show_title_placeholders(GetActiveWindow());
}

/* One modifier (Ctrl+K, Alt+X) is allowed; the report adds that the
 * combination is then taken from every program. */
static int hotkey_one_modifier(unsigned int mods)
{
    mods &= MOD_ALT | MOD_CONTROL | MOD_SHIFT | MOD_WIN;
    return mods != 0 && (mods & (mods - 1)) == 0;
}

/* What the running launcher holds (mods, vk) as: 1 its global hotkey, 2 a
 * session's hotkey, 0 neither - or no launcher, or one that does not answer
 * (hung, or a build without the query). Queried by the registered message
 * kitty_launcher.c answers, so the answer is the launcher's state now, never
 * a RegisterHotKey probe that races its re-registration. */
static int hotkey_launcher_holds(HWND launcher, unsigned int mods, unsigned int vk)
{
    UINT q = RegisterWindowMessageA("KiTTYLauncherHotkeyHeld");
    DWORD_PTR r = 0;
    if (!launcher || !q ||
        !SendMessageTimeoutA(launcher, q, (WPARAM)mods, (LPARAM)vk,
                             SMTO_ABORTIFHUNG, 1000, &r))
        return 0;
    return r == 1 ? 1 : r == 2 ? 2 : 0;
}

/* Application > KiTTY++ Settings > Launcher, "Global hotkey:" + Apply: the
 * value is stored (and a running launcher made to register it again) only
 * when the combination is free, or the running launcher holds it as this
 * very global hotkey. Otherwise the box reports why and nothing is stored.
 * Empty removes the global hotkey. */
static void kitty_launcher_globalkey_apply(const char *spec)
{
    const struct kset_key *k = kset_find(KI_LAUNCHER_GLOBALHOTKEY);
    unsigned int mods, vk;
    char others[512], msg[1400], buf[256];
    const char *p, *pl;
    size_t n;
    int nc, held, free_now = 0, ok;
    HWND owner = kitty_cfg_modal_owner();
    /* the text as typed, without the blanks around it */
    for (p = spec ? spec : ""; *p == ' ' || *p == '\t'; p++) ;
    snprintf(buf, sizeof(buf), "%s", p);
    for (n = strlen(buf); n && (buf[n - 1] == ' ' || buf[n - 1] == '\t'); n--)
        buf[n - 1] = '\0';
    if (!k)
        return;
    if (!buf[0]) {
        if (kset_write(k, ""))
            kitty_info_box(owner, KT_CAP_LAUNCHER_HOTKEY,
                           KT_CFG_HOTKEY_GLOBAL_REMOVED, NULL);
        return;                    /* a failed write reported itself */
    }
    if (!kitty_parse_hotkey_spec(buf, &mods, &vk)) {
        kitty_info_box(owner, KT_CAP_LAUNCHER_HOTKEY, KT_CFG_HOTKEY_ENTER, NULL);
        return;
    }
    nc = kitty_hotkey_conflict_scan(mods, vk, NULL, others, sizeof(others));
    pl = nc == 1 ? "" : "s";
    held = hotkey_launcher_holds(kitty_launcher_window(), mods, vk);
    if (held == 0) {
        free_now = RegisterHotKey(NULL, 0x4B7A, mods | MOD_NOREPEAT, vk) != 0;
        if (free_now) UnregisterHotKey(NULL, 0x4B7A);
    }
    ok = held == 1 || (held == 0 && nc == 0 && free_now);
    if (ok) {
        if (!kset_write(k, buf))
            return;                /* a failed write reported itself */
        snprintf(msg, sizeof(msg), KT_CFG_HOTKEY_GLOBAL_STORED, buf);
        if (nc > 0) {
            char extra[700];
            snprintf(extra, sizeof(extra), KT_CFG_HOTKEY_GLOBAL_ALSO_SAVED,
                     pl, others, pl);
            strncat(msg, extra, sizeof(msg) - strlen(msg) - 1);
        }
    } else if (nc > 0) {
        snprintf(msg, sizeof(msg), KT_CFG_HOTKEY_GLOBAL_NOT_STORED_SAVED,
                 pl, others);
    } else if (held == 2) {
        snprintf(msg, sizeof(msg), "%s", KT_CFG_HOTKEY_GLOBAL_NOT_STORED_SESSION);
    } else {
        snprintf(msg, sizeof(msg), "%s", KT_CFG_HOTKEY_GLOBAL_NOT_STORED_SYSTEM);
    }
    if (hotkey_one_modifier(mods))
        strncat(msg, KT_CFG_HOTKEY_ONE_MODIFIER, sizeof(msg) - strlen(msg) - 1);
    kitty_info_box(owner, KT_CAP_LAUNCHER_HOTKEY, msg, NULL);
}

/* The report of a session's launcher-hotkey Check (Session > Startup); with
 * global = 1 the launcher's own global hotkey's Apply
 * (kitty_launcher_globalkey_apply above). A failed probe is not always
 * another program: the running launcher may hold the combination itself - as
 * its global hotkey, or as this session's saved one - and the box reports
 * that instead. Parsed pairs are compared, never strings. The suite's own
 * info box, not MessageBox - same face as every other KiTTY window. */
void kitty_launcher_hotkey_check(const char *spec, const char *self, int global)
{
    unsigned int mods, vk, gm, gv, sm, sv;
    char others[512], msg[1400];
    const char *pl;
    int nc, free_now, running, is_global, is_self;
    HWND owner = kitty_cfg_modal_owner();
    if (global) {
        kitty_launcher_globalkey_apply(spec);
        return;
    }
    if (!kitty_parse_hotkey_spec(spec, &mods, &vk)) {
        kitty_info_box(owner, KT_CAP_LAUNCHER_HOTKEY, KT_CFG_HOTKEY_ENTER, NULL);
        return;
    }
    /* The system-wide probe below cannot see WHICH saved session holds a
     * hotkey (a running launcher registers them under its own window), but the
     * store can: list the sessions here, where the collision is being made. */
    nc = kitty_hotkey_conflict_scan(mods, vk, self, others, sizeof(others));
    pl = nc == 1 ? "" : "s";
    is_global = kitty_launcher_global_hotkey(&gm, &gv, NULL, 0) &&
                gm == mods && gv == vk;
    is_self = self &&
              kitty_hotkey_of_session(self, &sm, &sv, NULL, 0) &&
              sm == mods && sv == vk;
    running = kitty_launcher_window() != NULL;
    free_now = RegisterHotKey(NULL, 0x4B7A, mods | MOD_NOREPEAT, vk) != 0;
    if (free_now) UnregisterHotKey(NULL, 0x4B7A);
    if (is_global && free_now) {
        snprintf(msg, sizeof(msg), "%s", KT_CFG_HOTKEY_FREE_BUT_GLOBAL);
    } else if (is_global && running) {
        snprintf(msg, sizeof(msg), "%s", KT_CFG_HOTKEY_HELD_BY_LAUNCHER_GLOBAL);
    } else if (free_now) {
        if (nc > 0)
            snprintf(msg, sizeof(msg), KT_CFG_HOTKEY_FREE_BUT_SAVED, pl, others);
        else
            snprintf(msg, sizeof(msg), "%s", KT_CFG_HOTKEY_FREE);
    } else if (nc > 0) {
        snprintf(msg, sizeof(msg), KT_CFG_HOTKEY_IN_USE_SAVED, pl, others);
    } else if (is_self && running) {
        snprintf(msg, sizeof(msg), "%s", KT_CFG_HOTKEY_HELD_BY_LAUNCHER_SELF);
    } else {
        snprintf(msg, sizeof(msg), "%s", KT_CFG_HOTKEY_IN_USE_SYSTEM);
    }
    if (hotkey_one_modifier(mods))
        strncat(msg, KT_CFG_HOTKEY_ONE_MODIFIER, sizeof(msg) - strlen(msg) - 1);
    kitty_info_box(owner, KT_CAP_LAUNCHER_HOTKEY, msg, NULL);
}

static void kitty_launcher_hotkey_check_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                                void *data, int event)
{
    Conf *conf = (Conf *)data;
    const char *self;
    (void)ctrl; (void)dlg;
    if (event != EVENT_ACTION) return;
    self = conf_get_str(conf, CONF_sessionname);
    kitty_launcher_hotkey_check(conf_get_str(conf, CONF_launcher_global_hotkey),
                                (self && *self) ? self : NULL, 0);
}
#endif

/* Proxy-choice droplist (KiTTY): lists named proxy definitions (plus the two
 * built-ins KITTY_PROXY_SESSION / KITTY_PROXY_NONE) and stores the chosen
 * name in CONF_proxyselection, which kitty_proxy_select() overlays onto the
 * session's proxy settings at connect time.
 *
 * WARNING: That overlay is an OPEN BUG, not a design to build on: it writes the
 * session's Proxy* fields, so a preset can destroy proxy credentials that exist
 * only in the session. Do not "fix" it by writing the fields here either - that
 * is the same data loss, moved earlier. */

/* ==== Connection > Proxy: override, choice, named-proxy loader ========== */

/*
 * Does the session itself carry proxy settings? That is what the control's
 * neutral position is derived from, and what "would this change anything?" is
 * measured against.
 */
static bool kitty_session_has_proxy(Conf *conf)
{
    return conf_get_int(conf, CONF_proxy_type) != PROXY_NONE;
}

/* The neutral entry for this session: the one that changes nothing. */
static const char *kitty_proxy_neutral(Conf *conf)
{
    return kitty_session_has_proxy(conf) ? KITTY_PROXY_SESSION
                                         : KITTY_PROXY_NONE;
}

/* Line spacing: an ordinary integer editbox, plus a label that warns when the
 * number typed into it is outside the range the terminal will actually honour.
 * The clamp lives in init_fonts (windows/window.c) and happens regardless; this
 * is only so the box does not sit there showing 900 as though 900 were in use.
 * Repainting the label is what makes the colour follow, since dialog.c picks the
 * colour from the label's text. */
static void kitty_linespacing_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                      void *data, int event)
{
    conf_editbox_handler(ctrl, dlg, data, event);

    if (event == EVENT_REFRESH || event == EVENT_VALCHANGE) {
        int v = conf_get_int((Conf *)data, CONF_line_spacing);
        bool bad = (v < 100 || v > 300);
        if (bad != g_linespc_out_of_range) {
            g_linespc_out_of_range = bad;
            /* Same text, deliberately: SetWindowText repaints the static either
             * way, and the repaint is the whole point - the colour is decided in
             * dialog.c's WM_CTLCOLORSTATIC, which only runs on a paint. */
            dlg_label_change(ctrl, dlg, KITTY_LINESPC_LABEL);
        }
    }
}

static const char *kitty_proxy_override_label(Conf *conf)
{
    const char *cur = conf_get_str(conf, CONF_proxyselection);

    if (!cur || !*cur)
        return KT_SESSION_PROXY_LABEL_IDLE;

    /*
     * Compare EFFECTS, not strings.
     *
     * Comparing the choice against the neutral entry looked right and was wrong:
     * on a session with NO proxy, "Session defined proxy" is a different string
     * from the neutral "No proxy" while doing exactly the same nothing - and the
     * caption then claimed an override was active when none was.
     *
     *   "Session defined proxy" -> use whatever the session has. Never an
     *                              override, whether that is a proxy or nothing.
     *   "No proxy"              -> an override ONLY if the session has a proxy,
     *                              because then it suppresses it. On a session
     *                              without one it changes nothing.
     *   a named proxy           -> always an override.
     */
    if (!strcmp(cur, KITTY_PROXY_SESSION))
        return KT_SESSION_PROXY_LABEL_IDLE;
    if (!strcmp(cur, KITTY_PROXY_NONE))
        return kitty_session_has_proxy(conf) ? KITTY_PROXY_LABEL_ACTIVE
                                             : KT_SESSION_PROXY_LABEL_IDLE;
    return KITTY_PROXY_LABEL_ACTIVE;
}

/*
 * Proxy-override droplist (KiTTY): the named proxy definitions plus the two
 * built-ins, applied to THIS CONNECTION ONLY (kitty_proxy_select() in
 * kitty_bridge.c hands it to a throwaway Conf copy; it never writes the session).
 *
 * WARNING: The control STARTS NEUTRAL every time the box opens, derived from the
 * session's own proxy settings, and a value stored in the session cannot preselect
 * it. That is deliberate: a remembered override is indistinguishable from a
 * setting, and honouring it here while a double-click on the session list ignores
 * it would mean the same session connecting differently depending on how it was
 * started. Nothing invisible decides behaviour.
 */
struct pxchoice_data { bool picked; };

/*
 * The live override control of the current config box, so that LOADING a session
 * can put it back to neutral.
 *
 * `picked` means "the user chose something in this box", and it must be scoped to
 * the SESSION, not to the box. It was scoped to the box at first, and that was the
 * bug: after touching the droplist once, loading another session no longer
 * re-derived the neutral value, so a stale "No proxy" survived onto a session that
 * did have a proxy - and the caption then correctly, and confusingly, called that
 * an active override.
 *
 * Same single-instance pattern as session_filter_ssd above: cleared when the
 * config box's saved-session data is freed, so it cannot dangle.
 */
static struct pxchoice_data *pxchoice_state = NULL;

/* Put the override back to "changes nothing" for whatever conf is now loaded. */
static void kitty_proxy_override_reset(Conf *conf)
{
    if (pxchoice_state)
        pxchoice_state->picked = false;
    conf_set_str(conf, CONF_proxyselection, kitty_proxy_neutral(conf));
}

static void kitty_proxy_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                void *data, int event)
{
    Conf *conf = (Conf *)data;
    struct pxchoice_data *pc = (struct pxchoice_data *)ctrl->context.p;
    if (event == EVENT_REFRESH) {
        const char *cur;
        int i, sel = 0;
        kitty_proxy_resolve_selection(conf);   /* drop a deleted proxy ref, etc. */
        /* Until the user picks something in THIS box, the control shows the
         * session's own state - never a value the session remembered. */
        if (pc && !pc->picked)
            conf_set_str(conf, CONF_proxyselection, kitty_proxy_neutral(conf));
        cur = conf_get_str(conf, CONF_proxyselection);
        dlg_update_start(ctrl, dlg);
        dlg_listbox_clear(ctrl, dlg);
        for (i = 0; i < MAX_PROXY && proxies[i].name; i++) {
            dlg_listbox_add(ctrl, dlg, proxies[i].name);
            if (cur && !strcmp(cur, proxies[i].name)) sel = i;
        }
        dlg_listbox_select(ctrl, dlg, sel);
        dlg_update_done(ctrl, dlg);
        dlg_label_change(ctrl, dlg, kitty_proxy_override_label(conf));
    } else if (event == EVENT_SELCHANGE) {
        int i = dlg_listbox_index(ctrl, dlg);
        if (i >= 0 && i < MAX_PROXY && proxies[i].name) {
            if (pc) pc->picked = true;
            conf_set_str(conf, CONF_proxyselection, proxies[i].name);
            dlg_label_change(ctrl, dlg, kitty_proxy_override_label(conf));
        }
    }
}

/*
 * Connection/Proxy: "Named proxy settings:" + Load into this window.
 *
 * The DELIBERATE way to make a named proxy permanent for a session, and the
 * counterpart to the Session-panel override, which must never write the session
 * (see kitty_proxy_select() in kitty_bridge.c). Without this there would be no way
 * to adopt a preset at all; with it, adopting one is an explicit act with a
 * confirmation, rather than a side effect of connecting.
 *
 * Writes the preset's WHOLE set - method, host, port, username, password, exclude
 * list, DNS, telnet command - because a half-loaded proxy is one that cannot
 * authenticate. That includes clearing the password when the preset has none,
 * which is exactly why it is confirmed every time.
 *
 * Nothing is stored until the session is saved, hence the wording "this window".
 */
struct pxload_data {
    char *name;
    dlgcontrol *list;
    dlgcontrol *button;
    /* the pin: where the LAYOUT put the loader (recorded on the first pin
     * after a build), so a later resize can move it down OR back up */
    int natural_y[3], natural_bottom, have_natural;
};

/* The live box's pre-set loader, for the pin below; set whenever the Proxy
 * panel is built, so it never outlives the controls it refers to. */
static struct pxload_data *kitty_pxload_active = NULL;

/*
 * Map a row of the load droplist back to a proxy name.
 *
 * The list omits the two built-ins (KITTY_PROXY_NONE, KITTY_PROXY_SESSION):
 * they are choices for the override, not definitions that can be loaded into a
 * session. So row N is NOT proxies[N] and the skip has to be repeated here.
 *
 * WARNING: Do NOT reach for dlg_editbox_get() to read the current text instead: this is
 * a DROPLIST, which has no edit field, and that call asserts
 * "c->ctrl->type == CTRL_EDITBOX" - it crashed the program with a runtime
 * assertion the first time this was written that way.
 */
const char *kitty_pxload_name_at(int row)
{
    int i, n = 0;
    if (row < 0)
        return NULL;
    for (i = 0; i < MAX_PROXY && proxies[i].name; i++) {
        if (!strcmp(proxies[i].name, KITTY_PROXY_NONE) ||
            !strcmp(proxies[i].name, KITTY_PROXY_SESSION))
            continue;
        if (n++ == row)
            return proxies[i].name;
    }
    return NULL;
}

/* Confirm and write one pre-set into the live Conf. Shared by the panel's
 * inline loader below; nothing is stored until the session is saved. */
static void kitty_pxload_apply(dlgparam *dlg, Conf *conf, const char *picked)
{
    {
        char *q = dupprintf(
            KT_CFG_PXLOAD_Q,
            picked, picked);
        /* The one case where the above is not the whole truth. */
        const char *warn =
            conf_get_bool(conf, CONF_saveonexit)
            ? KT_CFG_PXLOAD_SAVEONEXIT_WARN
            : NULL;
        bool go = kitty_confirm_box(GetActiveWindow(),
                                    KT_CAP_LOAD_NAMED_PROXY, q, warn);
        sfree(q);
        if (!go)
            return;                     /* nothing touched at all */

        if (LoadProxyInfo(conf, picked) != 1) {
            /* not loadable: the fields untouched, the notice says why */
            kitty_proxy_load_failed_notice(picked);
            return;
        }
        /* The fields ARE the preset now, so a remembered override pointing at it
         * (or at something else) would only be able to disagree. Clear it back to
         * "use the session's own proxy". */
        conf_set_str(conf, CONF_proxyselection, KITTY_PROXY_SESSION);
        dlg_refresh(NULL, dlg);         /* repaint the proxy fields we just wrote */
    }
}

/* The panel's own pre-set chooser: a droplist and a Load button at the FOOT
 * of the Proxy panel. It replaced a button that opened a separate picker
 * window - one more window for a one-row choice, and a window the theming
 * never reached. The droplist refills on every EVENT_REFRESH, so a pre-set
 * added or renamed in the Named-proxies editor is there when the user comes
 * back. */
static void kitty_pxload_inline_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                        void *data, int event)
{
    struct pxload_data *pd = (struct pxload_data *)ctrl->context.p;
    Conf *conf = (Conf *)data;

    if (ctrl == pd->list) {
        if (event == EVENT_REFRESH) {
            const char *cur = conf_get_str(conf, CONF_proxyselection);
            int i, sel = 0, n = 0;
            dlg_update_start(ctrl, dlg);
            dlg_listbox_clear(ctrl, dlg);
            for (i = 0; i < MAX_PROXY && proxies[i].name; i++) {
                if (!strcmp(proxies[i].name, KITTY_PROXY_NONE) ||
                    !strcmp(proxies[i].name, KITTY_PROXY_SESSION))
                    continue;
                dlg_listbox_add(ctrl, dlg, proxies[i].name);
                if (cur && !strcmp(cur, proxies[i].name))
                    sel = n;
                n++;
            }
            if (n)
                dlg_listbox_select(ctrl, dlg, sel);
            dlg_update_done(ctrl, dlg);
        }
        return;
    }

    if (event != EVENT_ACTION)          /* the Load button */
        return;
    {
        const char *name = kitty_pxload_name_at(dlg_listbox_index(pd->list, dlg));
        if (name)
            kitty_pxload_apply(dlg, conf, name);
    }
}

/*
 * KiTTY: the saved-session panel of the config box that is open, or NULL.
 *
 * Set as that panel's controls are declared and cleared with the dialog, the
 * same contract as kitty_cfg_session_filter_ctrl below - so it cannot dangle.
 * What needs it is the button column beside the session list: those buttons
 * are POSITIONED after the layout runs rather than spaced by blank rows, and
 * the placement has to be redone whenever the list's row count changes.
 */
struct sessionsaver_data *kitty_session_ssd = NULL;

/* hknet/KiTTY#62: a session row's icon (Application > KiTTY++ Settings >
 * Appearance, "Show session icons in KiTTY++"). Folder rows and ".." have
 * none: their names keep the place after the icons. */
static HICON kitty_session_row_icon(dlgcontrol *ctrl, int id, int px, bool dark)
{
    struct sessionsaver_data *ssd =
        (struct sessionsaver_data *)ctrl->context.p;
    if (!ssd || id < 0 || id >= ssd->sesslist.nsessions)
        return NULL;
    return kitty_session_icon(ssd->sesslist.sessions[id], px, dark);
}

/* The switch ticked or unticked: the Session panel is laid out again with
 * the list owner-drawn (icons) or plain. */
void kitty_config_session_icons_changed(int on)
{
    if (!kitty_session_ssd || !kitty_session_ssd->listbox)
        return;
    kitty_session_ssd->listbox->listbox.rowicon =
        on ? kitty_session_row_icon : NULL;
    kitty_cfgbox_relayout_panel("Session");
}

/* ==== The Session panel's list, folders, Load/Save/Delete =============== */

/* The saved-session list's length in rows, clamped to something usable. */
int kitty_config_session_rows(void)
{
    extern int GetConfigBoxHeight(void);       /* kitty.c: [ConfigBox] height */
    int rows = GetConfigBoxHeight();
    if (rows < KITTY_CFG_SESSION_ROWS_MIN) rows = KITTY_CFG_SESSION_ROWS_MIN;
    if (rows > KITTY_CFG_SESSION_ROWS_MAX) rows = KITTY_CFG_SESSION_ROWS_MAX;
    return rows;
}

/*
 * Spread the buttons beside the saved-session list down the height of that
 * list, measured from the list itself once everything has been laid out.
 *
 * The rule is the same at any height: Load sits at the top and Delete +
 * Del folder are centred in what is left below it (Export/Import moved to
 * Application/Migration). Nothing here depends on the row count, the
 * font or the DPI - it reads the rectangles Windows actually produced.
 *
 * Called from windows/dialog.c after the panel is laid out and BEFORE it is
 * measured, since moving these buttons is what decides how tall the panel is.
 */
void kitty_config_session_distribute(void)
{
    struct sessionsaver_data *ssd = kitty_session_ssd;
    dlgcontrol *top[1], *mid[2], *bot[2];
    int ntop = 0, nmid = 0, nbot = 0;
    HWND hlist;
    RECT lr, br;
    int listtop, listbot, bh, gap, y, i;

    if (!ssd || !ssd->listbox)
        return;
    hlist = kitty_cfg_ctrl_hwnd(ssd->listbox);
    if (!hlist || !GetWindowRect(hlist, &lr))
        return;

    if (ssd->loadbutton)      top[ntop++] = ssd->loadbutton;
    if (ssd->delbutton)       mid[nmid++] = ssd->delbutton;
    if (ssd->delfolderbutton) mid[nmid++] = ssd->delfolderbutton;
    if (!ntop && !nmid && !nbot)
        return;                        /* mid-session */

    /*
     * A button's height, and the gap the LAYOUT puts between two stacked
     * ones - both measured, neither guessed.
     *
     * The gap is read from the two buttons as the layout left them, before
     * anything here moves them: they are still stacked in declaration order
     * at this point, so the distance between the first two IS the engine's
     * own spacing. A constant would be wrong at the next font size, and a
     * fraction of the button height was wrong immediately - bh/3 came out at
     * 8 where the layout uses 4, which made the column half again as tall as
     * it needed to be and pushed it further past the foot of a short list
     * than the arrangement it replaced.
     */
    {
        dlgcontrol *first = ntop ? top[0] : (nmid ? mid[0] : bot[0]);
        dlgcontrol *second = (ntop && nmid) ? mid[0]
                           : (nmid > 1)     ? mid[1]
                           : (nmid && nbot) ? bot[0]
                           : (nbot > 1)     ? bot[1] : NULL;
        HWND h1 = kitty_cfg_ctrl_hwnd(first);
        if (!h1 || !GetWindowRect(h1, &br))
            return;
        bh = br.bottom - br.top;
        if (bh <= 0)
            return;
        gap = bh / 3;                          /* only if there is no second */
        if (second) {
            HWND h2 = kitty_cfg_ctrl_hwnd(second);
            RECT r2;
            if (h2 && GetWindowRect(h2, &r2) && r2.top > br.bottom)
                gap = (int)(r2.top - br.bottom);
        }
        if (gap < 2) gap = 2;
    }

    listtop = lr.top;
    listbot = lr.bottom;

    /* KiTTY (hknet/KiTTY#55): "Organize..." is built beside the comment
     * field, under the list. When the list is tall enough for it as well,
     * it moves up to the list's foot - bottom aligned with the list - and
     * the other buttons are spread above it; otherwise it stays where the
     * layout put it. */
    if (ssd->organizebutton && kitty_cfg_ctrl_hwnd(ssd->organizebutton)) {
        int n = ntop + nmid + 1;
        if (listbot - listtop >= n * bh + (n - 1) * gap + gap)
            bot[nbot++] = ssd->organizebutton;
    }

    /* Positions are set in the panel host's client coordinates. */
    #define KCS_MOVE(ctrl, ytop)                                            \
        do {                                                                \
            HWND h = kitty_cfg_ctrl_hwnd(ctrl);                             \
            RECT r;                                                         \
            POINT pt;                                                       \
            if (h && GetWindowRect(h, &r)) {                                \
                pt.x = r.left; pt.y = (ytop);                               \
                ScreenToClient(GetParent(h), &pt);                          \
                SetWindowPos(h, NULL, pt.x, pt.y, 0, 0,                     \
                             SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);   \
            }                                                               \
        } while (0)

    {
        int nall = ntop + nmid + nbot;
        int stack = nall * bh + (nall - 1) * gap;   /* all of them, touching */

        if (listbot - listtop < stack) {
            /*
             * Too short for the buttons that have to go beside it - five of
             * them need more than a very small list is tall. Stack them from
             * the top and let the column run past the list's foot: they
             * OVERLAP each other otherwise, which is the one outcome that is
             * unreadable rather than merely untidy. (The row count has a
             * floor, but a floor in ROWS cannot know the button height at
             * this font and DPI, so the check belongs here where both are
             * measured.)
             */
            y = listtop;
            for (i = 0; i < ntop; i++, y += bh + gap) KCS_MOVE(top[i], y);
            for (i = 0; i < nmid; i++, y += bh + gap) KCS_MOVE(mid[i], y);
            for (i = 0; i < nbot; i++, y += bh + gap) KCS_MOVE(bot[i], y);
        } else {
            int above, below, block, start;

            for (i = 0, y = listtop; i < ntop; i++, y += bh + gap)
                KCS_MOVE(top[i], y);

            for (i = 0, y = listbot - (nbot * bh + (nbot - 1) * gap);
                 i < nbot; i++, y += bh + gap)
                KCS_MOVE(bot[i], y);

            if (nmid) {
                above = listtop + (ntop ? ntop * (bh + gap) : 0);
                below = listbot - (nbot ? nbot * bh + (nbot - 1) * gap + gap
                                        : 0);
                block = nmid * bh + (nmid - 1) * gap;
                start = above + ((below - above) - block) / 3;  /* upper-centre */
                /* Clamped against BOTH neighbours, in that order: the bottom
                 * group is flush with the list foot and must not be walked
                 * into, and the top one is fixed. */
                if (start + block > below)
                    start = below - block;
                if (start < above)
                    start = above;
                for (i = 0, y = start; i < nmid; i++, y += bh + gap)
                    KCS_MOVE(mid[i], y);
            }
        }
    }
    #undef KCS_MOVE
}

/* KiTTY: the Session panel's name/search box of the current config dialog.
 * windows/dialog.c's Ctrl+F jump focuses it (and selects its content) from
 * any panel; registered when the panel is built, cleared with the dialog so
 * the pointer can never dangle. Stock variants get a NULL stub instead
 * (windows/kitty_config_stubs.c). */
static dlgcontrol *session_filter_ctrl = NULL;
dlgcontrol *kitty_config_session_filter_ctrl(void)
{
    return session_filter_ctrl;
}

/* KiTTY (hknet/KiTTY#23): the same dialog's "Host Name (or IP address)" box.
 * With [ConfigBox] loadlastsession=no the caret starts here rather than in the
 * saved-session name box, so a host can be typed and opened without touching
 * the mouse. Registered when the Session panel is built; the panel is rebuilt
 * on every treeview switch, so the pointer is only ever used while that panel
 * is the live one. */
static dlgcontrol *quickconnect_host_ctrl = NULL;
/* KiTTY: its Serial counterpart, the serial line drop-down in the same place
 * (shown instead of the host box while Serial is selected) */
static dlgcontrol *quickconnect_serline_ctrl = NULL;

/* The quick connect target for the protocol selected: the host box, or the
 * serial line drop-down that replaces it for Serial. */
static dlgcontrol *quickconnect_target(Conf *conf)
{
    if (conf && conf_get_int(conf, CONF_protocol) == PROT_SERIAL &&
        quickconnect_serline_ctrl)
        return quickconnect_serline_ctrl;
    return quickconnect_host_ctrl;
}

/* KiTTY: the same dialog's session-saver data, for the Ctrl+G "search
 * everywhere" jump (windows/dialog.c). Registered and cleared together with
 * session_filter_ctrl above, so it can never outlive the dialog. */
struct sessionsaver_data *session_filter_ssd = NULL;

/* [ConfigBox] foldernavigation - defined with the other folder-row helpers
 * below, but needed here by Ctrl+G, which sits above them. */
static bool kitty_folder_rows_on(void);
static bool kitty_folder_rows_active(struct sessionsaver_data *ssd);

/*
 * Ctrl+G: drop the folder filter back to the root list, then let the caller
 * run the ordinary Ctrl+F jump. Ctrl+F alone searches within whatever folder
 * is currently selected, so finding a session in another folder otherwise
 * means changing the folder combo by hand first.
 *
 * Only the filter moves: no session is loaded, re-filed or saved. Returns
 * true if the folder actually changed, so the caller can distinguish
 * "went global" from "was already global".
 */
bool kitty_config_select_root_folder(dlgparam *dp)
{
    struct sessionsaver_data *ssd = session_filter_ssd;
    /* The combo is not required: folder navigation removes it and steers by the
     * list instead, and Ctrl+G has to keep working there - it is the one route
     * back to the root that does not depend on any particular control being on
     * screen. Only the LIST is genuinely needed. */
    if (!ssd || !ssd->listbox)
        return false;
    /* Mid-session with folder rows configured there is NO folder control at
     * all - no combo (rows replaced it) and no rows (they navigate nothing
     * here) - so this had nothing to steer and moved the ambient folder
     * instead: Ctrl+G set CurrentFolder to the root, and the next Save re-filed
     * the running session there. A search must never move a session. */
    if (!ssd->folderlist && !kitty_folder_rows_active(ssd))
        return false;
    /* Arm the cross-folder search BEFORE the early-out below. With folder rows
     * the root level is not "everything" any more - it is the unfiled sessions
     * - so being at the root already is no reason to do nothing: that is
     * exactly when Ctrl+G still has work to do. */
    ssd->search_all = 1;
    /* A fresh Ctrl+G is a deliberate re-entry into the search box: whatever
     * wandering the focus did before it must not count as having left. */
    ssd->search_left = 0;
    if (!strcmp(CurrentFolder, "Default")) {
        if (ssd->listbox && dlg_is_visible(ssd->listbox, dp))
            dlg_refresh(ssd->listbox, dp);
        return false;                    /* already at the top; nothing moved */
    }
    kitty_set_current_folder("Default");
    kitty_set_last_folder(CurrentFolder);
    /* dlg_refresh rebuilds the combo and re-selects the row matching
     * CurrentFolder, suppressing the re-entrant VALCHANGE itself.
     *
     * Only when those controls are on screen, though. Ctrl+G comes from a
     * keyboard hook that is live on every panel, and the config box destroys
     * the controls of every panel but the visible one: dlg_refresh() itself
     * tolerates that (it calls the handler directly), but the handler goes on
     * to dlg_update_start()/dlg_listbox_clear(), which assert on a control
     * they cannot find. Skipping the refresh loses nothing - the panel
     * rebuilds from CurrentFolder when it is next shown.
     *
     * WARNING: And only when the control EXISTS: folder navigation builds no combo at
     * all, and dlg_is_visible(NULL) is not a question the dialog layer can
     * answer - it looks the control up in a tree234 and asserts. That fired as a
     * runtime assertion box the first time Ctrl+G was pressed in that mode, and
     * took the list refresh below down with it. */
    if (ssd->folderlist && dlg_is_visible(ssd->folderlist, dp))
        dlg_refresh(ssd->folderlist, dp);
    if (ssd->listbox && dlg_is_visible(ssd->listbox, dp))
        dlg_refresh(ssd->listbox, dp);
    return true;
}

/*
 * Focus tracking for the Ctrl+G cross-folder search - called by
 * winctrl_set_focus() (windows/controls.c) whenever any config-box control
 * gains the keyboard focus.
 *
 * The search stays armed while focus stays within the search box and the
 * session list: correcting the search text (even deleting all of it) and
 * picking a result are part of the search. Focus landing anywhere else marks
 * the search as LEFT but changes nothing yet - the list still shows
 * cross-folder rows, and disarming under them would remap rows to the wrong
 * sessions (a Load click gains focus too, and must act on the row that was
 * picked). The disarm happens when focus comes BACK to the search box: the
 * old search is over, the filter is dropped and the list rebuilt for the
 * current level, so what is shown and how it maps can never disagree.
 *
 * Reaches controls.c through the kitty_ctrl_focus_hook pointer, planted when
 * the session panel is built and cleared with it - controls.c also links into
 * binaries with no config code, which must not need a stub for this.
 */
static void kitty_config_ctrl_focus_gained(dlgcontrol *ctrl, dlgparam *dlg)
{
    struct sessionsaver_data *ssd = session_filter_ssd;
    if (!ssd || !ssd->search_all)
        return;
    if (ctrl == ssd->listbox)
        return;
    if (ctrl != ssd->editbox) {
        ssd->search_left = 1;
        return;
    }
    if (!ssd->search_left)
        return;
    ssd->search_all = 0;
    ssd->search_left = 0;
    sfree(ssd->searchfilter);
    ssd->searchfilter = dupstr("");
    if (ssd->listbox && dlg_is_visible(ssd->listbox, dlg))
        dlg_refresh(ssd->listbox, dlg);
    if (ssd->commentbox && dlg_is_visible(ssd->commentbox, dlg))
        dlg_refresh(ssd->commentbox, dlg);
}

/*
 * Ctrl+F / Ctrl+G: a search request ends a pending folder rename.
 *
 * Selecting a folder row makes the name box that folder's new name, and the box
 * stops filtering while it does - otherwise the live search rebuilds the list,
 * drops the selection and disarms the rename halfway through typing it. But
 * both search keys focus that same box WITHOUT changing the selection, so
 * without this they would land the cursor in a box that no longer searches:
 * a key whose whole purpose is searching, doing nothing visible.
 *
 * So the rule reads in both directions - a folder row selected means "renaming
 * this", and changing the selection OR a search request means "not any more".
 */
static void sessionsaver_update_save_button(struct sessionsaver_data *ssd,
                                            dlgparam *dlg);
/*
 * End a pending folder rename: drop the folder selection, and take the folder
 * name back out of the box if it is still the one we put there.
 *
 * Leaving it behind is an accident waiting to happen: the button has gone back
 * to "Save", the box still reads "tests", and one click writes the running
 * session into a NEW session called "tests", sitting beside the folder of that
 * name. Stepping into a folder is the easy way to reach that state.
 *
 * WARNING: Only when UNTOUCHED. This runs on every list rebuild, and typing in the box
 * rebuilds the list - so clearing unconditionally would wipe a search halfway
 * through typing it. Text the user has edited is theirs and stays.
 */
static void sessionsaver_end_folder_rename(struct sessionsaver_data *ssd,
                                           dlgparam *dlg)
{
    bool untouched = (ssd->folder_text_in_box && ssd->savedsession &&
                      !strcmp(ssd->folder_text_in_box, ssd->savedsession));
    sfree(ssd->selected_folder);
    ssd->selected_folder = NULL;
    sfree(ssd->folder_text_in_box);
    ssd->folder_text_in_box = NULL;
    if (untouched) {
        sfree(ssd->savedsession);
        ssd->savedsession = dupstr("");
        if (ssd->editbox)
            dlg_refresh(ssd->editbox, dlg);
    }
    sessionsaver_update_save_button(ssd, dlg);
}

/* KiTTY (hknet/KiTTY#55): the configuration box's dlgparam and Conf while it
 * is open, for what changes the store from OUTSIDE a control's handler - the
 * Organize window, Arrange, and the answers of the modeless boxes below. Set
 * by every sessionsaver_handler call, cleared with the box's data. */
static dlgparam *kcs_dlg = NULL;
static Conf *kcs_conf = NULL;

/* A message raised from the session list: modeless, owned by the
 * configuration window, which carries on behind it. */
static void kcs_tell(const char *msg)
{
    kitty_info_modeless(kitty_cfg_modal_owner(), KT_CAP_KITTYPP, msg, NULL, NULL);
}

/* Folder store without a suffix: is a session FILE where this folder would
 * go? Reports it (modeless) and answers true; a folder is then not made. */
static bool kcs_folder_blocked(const char *folder)
{
    char *blk, *msg;
    if (!store_is_file() || !(blk = ksf_folder_blocker(folder)))
        return false;
    msg = dupprintf(KT_SP_PATH_BLOCKED, blk);
    kcs_tell(msg);
    sfree(msg);
    sfree(blk);
    return true;
}

/* The one-time Arrange offer, raised once the configuration box is up. */
static VOID CALLBACK kcs_arrange_timer(HWND hwnd, UINT msg, UINT_PTR id,
                                       DWORD when)
{
    (void)hwnd; (void)msg; (void)when;
    KillTimer(NULL, id);
    if (kcs_dlg)
        kitty_sessorg_arrange(kitty_cfg_modal_owner(), 1);
}

/* The rename question for hand-edited file-name endings, the same way. */
static VOID CALLBACK kcs_endings_timer(HWND hwnd, UINT msg, UINT_PTR id,
                                       DWORD when)
{
    (void)hwnd; (void)msg; (void)when;
    KillTimer(NULL, id);
    if (kcs_dlg)
        kitty_sp_endings_offer(kitty_cfg_modal_owner());
}

void kitty_config_end_folder_rename(dlgparam *dp)
{
    struct sessionsaver_data *ssd = session_filter_ssd;
    if (!ssd || !ssd->selected_folder)
        return;
    sessionsaver_end_folder_rename(ssd, dp);
}

/*
 * KiTTY (hknet/KiTTY#55): the store changed from outside this panel's own
 * handlers (the Organize window, Arrange, the folder-delete box): the folder
 * list, the session list and the launcher follow. Nothing to do while no
 * configuration box is open.
 */
void kitty_config_session_store_changed(void)
{
    kitty_config_session_store_reread();
    kitty_notify_launcher_sessions_changed();
}

/* ...the same lists read again, nothing told to the others: what a
 * configuration window does when ANOTHER process changed the store
 * (windows/dialog.c, kitty_cfgbox_store_msg) - telling the others from
 * there would bounce the message between the processes. */
void kitty_config_session_store_reread(void)
{
    struct sessionsaver_data *ssd = session_filter_ssd;
    dlgparam *dlg = kcs_dlg;
    InitFolderList();
    kitty_session_folder_cache_clear();
    if (ssd && dlg && ssd->listbox) {
        get_sesslist(&ssd->sesslist, false);
        get_sesslist(&ssd->sesslist, true);
        if (ssd->editbox)
            dlg_refresh(ssd->editbox, dlg);
        if (ssd->folderlist)
            dlg_refresh(ssd->folderlist, dlg);
        dlg_refresh(ssd->listbox, dlg);
    }
}

/*
 * ...and a folder moved (`to`), or was deleted (`deleted`: its sessions went
 * to `to`, or it was empty and `to` is NULL). The level shown follows a
 * moved folder and steps up out of a deleted one, as the panel's own Del
 * folder does; the loaded session keeps pointing at itself.
 */
void kitty_config_session_folder_moved(const char *from, const char *to,
                                       int deleted)
{
    struct sessionsaver_data *ssd = session_filter_ssd;
    Conf *conf = kcs_conf;
    if (!ksp_folder_is_root(CurrentFolder) &&
        ksp_folder_within(CurrentFolder, from)) {
        char *np = deleted ? ksp_folder_parent(from)
                           : ksp_folder_moved_path(CurrentFolder, from, to);
        kitty_set_current_folder(np);
        sfree(np);
        kitty_set_last_folder(CurrentFolder);
    }
    if (!ssd || !to)
        return;
    if (conf && !ksp_folder_is_root(conf_get_str(conf, CONF_folder)) &&
        ksp_folder_within(conf_get_str(conf, CONF_folder), from)) {
        char *np = ksp_folder_moved_path(conf_get_str(conf, CONF_folder), from, to);
        conf_set_str(conf, CONF_folder, np);
        sfree(np);
    }
    if (ssd->loaded_from && strchr(ssd->loaded_from, '\\')) {
        char *lf = ksp_folder_of(ssd->loaded_from);
        if (lf && ksp_folder_within(lf, from)) {
            char *np = ksp_folder_moved_path(ssd->loaded_from, from, to);
            sfree(ssd->loaded_from);
            ssd->loaded_from = np;
            if (conf)
                conf_set_str(conf, CONF_sessionname, np);
        }
        sfree(lf);
    }
}

/* The answer of the folder-delete box raised by Del folder. */
static void kcs_delete_folder_done(int deleted, void *ctx)
{
    struct sessionsaver_data *ssd = session_filter_ssd;
    (void)ctx;
    if (deleted && ssd && kcs_dlg) {
        sfree(ssd->savedsession);
        ssd->savedsession = dupstr("");
    }
    kitty_config_session_store_changed();
}

static void sessionsaver_data_free(void *ssdv)
{
    struct sessionsaver_data *ssd = (struct sessionsaver_data *)ssdv;
    if (session_filter_ssd == ssd) {
        /* KiTTY (hknet/KiTTY#55): the box is going; nothing outside may
         * refresh it any more. */
        kcs_dlg = NULL;
        kcs_conf = NULL;
    }
    if (session_filter_ctrl == ssd->editbox)
        session_filter_ctrl = NULL;
    if (session_filter_ssd == ssd) {
        session_filter_ssd = NULL;
        kitty_ctrl_focus_hook = NULL;
    }
    /* The override control belonged to this config box; it is ctrl_alloc'd and
     * about to be freed with the ctrlbox, so drop the pointer rather than
     * leave it dangling for the next box that opens. */
    pxchoice_state = NULL;
    get_sesslist(&ssd->sesslist, false);
    sfree(ssd->savedsession);
    sfree(ssd->newfolder);
    sfree(ssd->searchfilter);
    sfree(ssd->folder_at_load);
    sfree(ssd->loaded_from);
    sfree(ssd->selected_folder);
    sfree(ssd->folder_text_in_box);
    for (int fr = 0; fr < ssd->nfolderrows; fr++)
        sfree(ssd->folderrows[fr]);
    sfree(ssd->folderrows);
    sfree(ssd);
}


/*
 * KiTTY folder navigation ([ConfigBox] foldernavigation=yes, hknet/KiTTY#26).
 *
 * Folders become ROWS of the saved-session list instead of entries in a combo:
 * the folders of the current level first, then the sessions at that level, with
 * ".." to step back out. Storage does not change - a folder is still an
 * attribute of a session - so this is a VIEW, and turning the setting off puts
 * everything back exactly as it was.
 *
 * Two kinds of row now share one listbox. The ID separates them: a session
 * row carries its session index (>= 0, as before), a navigation row carries a
 * NEGATIVE id. Everything that consumes a selection already rejects a negative
 * id - load_selected_session beeps on selid < 0, update_comment_display and the
 * SELCHANGE handler both test i >= 0 - so a folder row cannot be loaded, saved
 * over or commented on by accident. The combo's synthetic "<new folder...>" row
 * has used id -1 for the same reason, which is why the ids below start at -2.
 */
#define KITTY_ROW_PARENT       (-2)      /* the ".." row */
#define KITTY_ROW_FOLDER_BASE  (-1000)   /* FolderList[i]  ->  BASE - i */

/* The value at the window's build (scb_panel_session): the folder combo and
 * "New folder" exist or not from that point on, so the list and the buttons
 * follow the same value until the window closes. A click on the checkbox
 * takes effect at the next window. -1: no window built yet. */
static int kitty_folder_rows_window = -1;

static bool kitty_folder_rows_on(void)
{
    if (kitty_folder_rows_window >= 0)
        return kitty_folder_rows_window != 0;
    return GetFolderNavigationFlag();
}

/*
 * Are session folders available in this dialog at all?
 *
 * WARNING: This exists because "the folder combo" and "folders work" USED to be the
 * same condition, and several behaviours were written as `if (ssd->folderlist)`.
 * Folder navigation sets that pointer to NULL - it steers by the list instead -
 * so every one of those became a silent no-op in the new mode. The one that
 * mattered: Save stopped re-filing a session, so loading one from a folder,
 * stepping out to the root with ".." and saving left it in the old folder with
 * no warning at all. Query this, not the control.
 */
static bool kitty_folder_rows_on(void);
static bool kitty_folders_available(struct sessionsaver_data *ssd)
{
    return (ssd->folderlist || kitty_folder_rows_on());
}

/*
 * Does THIS dialog navigate folders as rows?
 *
 * The setting is global; the answer is not. Mid-session (Change Settings) the
 * saved-session list exists only to name a save target - there is no load, so
 * there is nothing to navigate TO - and the rows were drawn there with nothing
 * able to activate them: ".." and every folder row were inert, because the
 * handler that steps into them sits behind the same !midsession guard the load
 * path needs. A row that does nothing when clicked is worse than no row.
 *
 * Call this rather than kitty_folder_rows_on() for anything that decides what
 * the list LOOKS LIKE or what activating a row DOES. The plain setting still
 * answers "is this mode configured at all", which mid-session needs to know:
 * it is the reason no folder combo is built there either, and therefore the
 * reason the mid-session list must not be filtered by folder (see
 * kitty_session_on_level) - a filter with no control to change it.
 */
static bool kitty_folder_rows_active(struct sessionsaver_data *ssd)
{
    return kitty_folder_rows_on() && ssd && !ssd->midsession;
}

/* "Default" is the root list rather than a folder of that name - every filter
 * path in this file keys off that comparison, so it is spelt out once here. */
static bool kitty_at_root_level(void)
{
    return (!CurrentFolder[0] || !strcmp(CurrentFolder, "Default"));
}

/*
 * KiTTY (hknet/KiTTY#55): folders NEST. A folder is a path - "Linux\web" - and
 * a session stored under a path ("Linux\web\srv01") is in that path's folder
 * (kitty_read_session_folder answers the prefix without reading the store).
 * Both stores are case-insensitive, so folders are compared that way too: a
 * FolderList entry spelled "linux" and a session path "Linux\srv01" are the
 * same folder, not two rows.
 */
static bool kitty_folder_is_root(const char *f) { return ksp_folder_is_root(f); }
static bool kitty_folder_same(const char *a, const char *b) { return ksp_folder_same(a, b); }
/* Is `folder` the folder `top` or one below it? */
static bool kitty_folder_within(const char *folder, const char *top)
{
    return ksp_folder_within(folder, top);
}
/* The folder above `f` ("Default" above a top-level one). snewn'd. */
static char *kitty_folder_parent(const char *f) { return ksp_folder_parent(f); }
/* The row `folder` puts at `level` (kitty_sessionpath.h). snewn'd. */
static char *kitty_folder_child_row(const char *level, const char *folder)
{
    return ksp_folder_child_row(level, folder);
}

/*
 * Does this session belong on the level being shown?
 *
 * Index 0 is "Default Settings": it belongs to no folder and is deliberately
 * shown at every level (see the exemption at load_selected_session), so it is
 * never filtered out here.
 *
 * The root level is where the two modes differ, and it is the visible change
 * this setting makes: classic mode shows EVERY session at the root, annotating
 * the filed ones "[folder]"; folder-navigation mode shows only the UNFILED
 * ones, because the rest are reached by stepping into their folder row.
 */
/* Is a cross-folder search actually running? Ctrl+G arms it, but it only means
 * anything while something is typed - with an empty box "search everywhere" and
 * "show me the root" are the same list. */
static bool kitty_searching_all_folders(struct sessionsaver_data *ssd)
{
    return kitty_folder_rows_active(ssd) && ssd->search_all &&
        ssd->searchfilter && ssd->searchfilter[0];
}

/* Does the list show "Default Settings" right now? [ConfigBox]
 * defaultsettings: 0 never, 1 always, 2 only at the top level. BOTH loops -
 * the population and sessionsaver_folder_visible_position - call this, so the
 * index->row mapping cannot drift between them. */
static bool kitty_default_row_shown(void)
{
    extern int GetDefaultSettingsFlag(void);
    int f = GetDefaultSettingsFlag();
    return f == 1 || (f == 2 && kitty_at_root_level());
}

static bool kitty_session_on_level(struct sessionsaver_data *ssd, int i)
{
    char *fld;
    bool ok;
    if (i == 0)
        return true;
    if (kitty_searching_all_folders(ssd))
        return true;                 /* Ctrl+G: every folder is in scope */
    /* Mid-session CurrentFolder is the running session's OWN folder (seeded at
     * the list's first refresh), so filtering by it shows the session's
     * neighbours - which is the level the user is actually looking at. */
    if (!kitty_at_root_level()) {
        fld = kitty_read_session_folder_cached(ssd->sesslist.sessions[i]);
        ok = (fld && kitty_folder_same(fld, CurrentFolder));
        sfree(fld);
        return ok;
    }
    if (!kitty_folder_rows_active(ssd))
        return true;                 /* classic root list: everything shows */
    fld = kitty_read_session_folder_cached(ssd->sesslist.sessions[i]);
    ok = (!fld || !*fld || !strcmp(fld, "Default"));
    sfree(fld);
    return ok;
}

/* How many navigation/folder rows sit ABOVE the session rows. The population
 * loop and sessionsaver_folder_visible_position must agree exactly or the
 * index->row mapping drifts and the selection lands on the wrong line, so both
 * go through this rather than counting for themselves. */
static int kitty_nav_row_count(struct sessionsaver_data *ssd);

/* The order the session rows are drawn in: sesslist indices sorted by the name
 * a row shows (its leaf), then its folder - the classic root list reads
 * "srv01 [Linux\web]", so the name leads there too. sesslist itself stays in
 * get_sesslist's order (row ids are indices into it); the population loop and
 * sessionsaver_folder_visible_position both walk THIS order so they agree.
 * snewn'd, ssd->sesslist.nsessions entries. */
static int *kitty_session_row_order(struct sessionsaver_data *ssd)
{
    int i, n = ssd->sesslist.nsessions;
    int *order = snewn(n > 0 ? n : 1, int);
    struct ksp_shown_row *rows = snewn(n > 0 ? n : 1, struct ksp_shown_row);
    char **flds = snewn(n > 0 ? n : 1, char *);
    for (i = 0; i < n; i++) {
        flds[i] = kitty_read_session_folder_cached(ssd->sesslist.sessions[i]);
        rows[i].id = ssd->sesslist.sessions[i];
        rows[i].folder = flds[i];
        rows[i].idx = i;
    }
    ksp_sort_shown(rows, n);
    /* each folder's sessions in its stored order, among the rows they
     * hold (the classic list mixes folders: only their own rows move) */
    {
        struct ksp_order_store ost;
        ksp_order_store_current(&ost);
        ksp_order_shown_rows(&ost, rows, n, NULL);
        ksp_order_store_free(&ost);
    }
    for (i = 0; i < n; i++) {
        order[i] = rows[i].idx;
        sfree(flds[i]);
    }
    sfree(flds);
    sfree(rows);
    return order;
}

static int sessionsaver_folder_visible_position(struct sessionsaver_data *ssd,
                                                int sessindex)
{
    /* Folder navigation puts its rows above the sessions, so every session row
     * shifts down by that many. The rows themselves were worked out by the last
     * refresh, which is the only thing that can have drawn them. */
    int pos = kitty_nav_row_count(ssd), *order, found = -1;
    if (sessindex < 0 || sessindex >= ssd->sesslist.nsessions)
        return -1;
    order = kitty_session_row_order(ssd);   /* the population loop's order */
    for (int k = 0; k < ssd->sesslist.nsessions; k++) {
        int i = order[k];
        /* Must mirror the listbox population loop exactly, or index->row mapping
         * drifts. A hidden "Default Settings" (defaultsettings=no, or root
         * below the top level) occupies no row (without this the whole
         * selection was off by one). */
        if (!kitty_default_row_shown() &&
            !strcmp(ssd->sesslist.sessions[i], KITTY_DEFAULT_SESSION)) {
            if (i == sessindex) break;   /* the hidden row has no position */
            continue;
        }
        if (!kitty_session_on_level(ssd, i))
            continue;
        if (i == sessindex) {
            found = pos;
            break;
        }
        pos++;
    }
    sfree(order);
    return found;
}

/*
 * Helper function to load the session selected in the list box, if
 * any, as this is done in more than one place below. Returns 0 for
 * failure.
 */
static void sessionsaver_switch_folder(struct sessionsaver_data *ssd,
                                       dlgparam *dlg, const char *folder);

static bool load_session_at(struct sessionsaver_data *ssd, dlgparam *dlg,
                            Conf *conf, int i, bool *maybe_launch);

static bool load_selected_session(
    struct sessionsaver_data *ssd,
    dlgparam *dlg, Conf *conf, bool *maybe_launch)
{
    int i = dlg_listbox_index(ssd->listbox, dlg);
    int selid = i;
    if (i < 0) {
        dlg_beep(dlg);
        return false;
    }
    selid = dlg_listbox_getid(ssd->listbox, dlg, i);
    if (selid < 0 || selid >= ssd->sesslist.nsessions) {
        dlg_beep(dlg);
        return false;
    }
    return load_session_at(ssd, dlg, conf, selid, maybe_launch);
}

/* KiTTY: Manage Sessions' Edit... when it was opened from this box (see
 * kitty_sessorg.h): the session found by name in the store's list (not only
 * the folder shown), loaded as Load does. */
int kitty_config_session_load_named(const char *name)
{
    struct sessionsaver_data *ssd = session_filter_ssd;
    int i;
    if (!name || !ssd || !kcs_dlg || !kcs_conf || !ssd->listbox ||
        ssd->midsession)
        return 0;
    for (i = 0; i < ssd->sesslist.nsessions; i++)
        if (!strcmp(ssd->sesslist.sessions[i], name))
            return load_session_at(ssd, kcs_dlg, kcs_conf, i, NULL) ? 1 : 0;
    return 0;
}

/* KiTTY: "Load last used Session" (windows/putty.c): the last session was
 * read into `conf` before the box exists. What Load adds to load_settings,
 * so the box holds the same as after Load: the remembered window position
 * of this monitor layout, a neutral proxy override, the session counted as
 * loaded (the folder in view at that moment counts as its load folder, see
 * the name field's refresh). No second load_settings: that would prompt for
 * a master password the startup fill defers. */
void kitty_cfgbox_startup_loaded(const char *name, Conf *conf)
{
    kitty_winpos_load_into_conf(name, conf);
    kitty_proxy_override_reset(conf);
    kitty_cfgbox_open_loaded();
}

/* Load the store's session number `i` (an index of ssd->sesslist) into the
 * box: the body Load, a double click and Enter share. */
static bool load_session_at(struct sessionsaver_data *ssd, dlgparam *dlg,
                            Conf *conf, int i, bool *maybe_launch)
{
    bool isdef;
    isdef = !strcmp(ssd->sesslist.sessions[i], KITTY_DEFAULT_SESSION);
    load_settings(ssd->sesslist.sessions[i], conf);
    /* KiTTY: what is genuinely in the box now, for the Save guard. */
    sfree(ssd->loaded_from);
    ssd->loaded_from = dupstr(ssd->sesslist.sessions[i]);
    /* KiTTY: with "Remember window position and size" on, Top/Left and Columns/Rows
     * show this session's remembered entry for the monitor layout the box is
     * on now, so what the panel shows is what the window will open with. Only
     * then - with it off, a typed fixed position must not be overwritten by
     * an entry left behind from earlier. */
    kitty_winpos_load_into_conf(ssd->sesslist.sessions[i], conf);
    /* KiTTY: the proxy override belongs to the session that was showing, not to
     * the box. A newly loaded session starts with no override, derived from its
     * own proxy settings - so this covers Load, a double-click on the list, and
     * Enter from the search box alike, all of which come through here. */
    kitty_proxy_override_reset(conf);
    /* KiTTY: follow the loaded session into its folder, and remember which
     * folder it arrived in. The folder combo is the list filter, but Save also
     * uses it to file the session (it is the only way to move a session
     * between folders), so the two must agree: without this, loading a session
     * from a folder while viewing another one and pressing Save silently moved
     * it. The remembered value is the guard - Save only rewrites the session's
     * folder when the selection actually CHANGED after the load.
     *
     * "Default Settings" is exempt: the filter shows it under every folder, so
     * it belongs to none, and following its (meaningless, but real) stored
     * value would drag the view somewhere the user never chose. */
    if (kitty_folders_available(ssd) && !isdef) {
        const char *fld = conf_get_str(conf, CONF_folder);
        if (!fld || !*fld)
            fld = "Default";
        sessionsaver_switch_folder(ssd, dlg, fld);
        sfree(ssd->folder_at_load);
        ssd->folder_at_load = dupstr(fld);
        ssd->folder_new_selected = 0;
        sfree(ssd->newfolder);
        ssd->newfolder = dupstr("");
    }
    /* KiTTY: remember this as the last-loaded session, so the config box
     * re-selects/auto-loads it next time it opens. "Default Settings" is
     * remembered too (hknet/KiTTY#23): next start recognises it and comes up in
     * quick connect instead of pre-filling anything, so loading the defaults is
     * how that mode is armed - and loading any other session disarms it. */
    kitty_set_last_session(ssd->sesslist.sessions[i]);
    sfree(ssd->savedsession);
    /* KiTTY: keep "Default Settings" visible in the session-name box after
     * loading the defaults, instead of stock PuTTY's clearing it. The literal
     * name is already a normal value for savedsession (single-clicking the
     * list entry puts it there too) and the Save path maps it to the defaults
     * key. */
    ssd->savedsession = dupstr(isdef ? KITTY_DEFAULT_SESSION
                                     : ssd->sesslist.sessions[i]);
    sfree(ssd->searchfilter);
    ssd->searchfilter = dupstr("");
    if (maybe_launch)
        *maybe_launch = !isdef;
    /* Anything the panels cannot represent is noted while they refresh, and
     * reported once afterwards - one message about the session, rather than
     * one per setting. */
    kitty_conf_invalid_reset();
    kitty_conf_invalid_session_is(ssd->sesslist.sessions[i]);
    kitty_conf_validate(conf);
    dlg_refresh(NULL, dlg);
    /* Not reported here. With the panel cache a panel's controls do not exist
     * until it is first shown, and a handler that never runs cannot notice a
     * value it cannot represent - so at this moment the only settings checked
     * are the ones on panels already built. The rest are checked as the
     * background warm-up builds them, and the box reports when that finishes
     * (windows/dialog.c). */
    kitty_conf_invalid_report(dlg, ssd->sesslist.sessions[i]);
    /* Restore the selection, which might have been clobbered by
     * changing the value of the edit box. The listbox API wants a visible row
     * position, not the stable session id used in filtered/search lists. */
    {
        int row = sessionsaver_folder_visible_position(ssd, i);
        if (row >= 0)
            dlg_listbox_select(ssd->listbox, dlg, row);
    }
    /* KiTTY: dlg_refresh(NULL) above refreshed the read-only comment box while
     * the listbox selection was momentarily cleared (so it blanked); refresh it
     * again now the selection is restored, so the comment stays shown after Load. */
    if (ssd->commentbox)
        dlg_refresh(ssd->commentbox, dlg);

    /* KiTTY (hknet/KiTTY#23): loading the defaults arms quick connect NOW, in
     * this box, not only at the next start.
     *
     * kitty_set_last_session() above is what a future start reads, and that was
     * the whole of it: within the run where the user actually loaded "Default
     * Settings" nothing happened, so "load the defaults and type a host" only
     * came true after a restart. Loading any other session disarms it again, so
     * the two ways of working stay one click apart.
     *
     * With it armed, put the caret in Host Name and select what is there - the
     * same thing the box does when it opens in quick connect. The startup path
     * cannot do this one: it fires once, on the first refresh. */
    SetQuickConnectMode(isdef ? 1 : 0);
    kitty_dlg_mark_quickconnect(dlg, isdef);
    if (isdef && quickconnect_target(conf))
        dlg_set_focus_later(quickconnect_target(conf), dlg);
    return true;
}

/* KiTTY: the launch-intent rule shared by the Open and Start buttons
 * (hknet/KiTTY#18). What does the user mean to act on?
 *  - while the live search is filtering: the highlighted visible match;
 *  - else, if their last action was selecting a row in the session list:
 *    that selection;
 *  - anything else: the current (possibly tweaked) settings as they are.
 * The first two load into conf; returns false (already beeped) when that
 * load failed and the caller should give up. Keep this the ONLY place the
 * rule lives, so Open and Start can never drift apart. (The Enter-while-
 * searching case handles the filter itself before calling this - first
 * Enter selects, second starts.) */
/* KiTTY (hknet/KiTTY#102): the name field above the list shows the row
 * selected in the list. That row is not the loaded session. Enter in
 * the name field then means that row, as Enter in the list does. A folder
 * row, no selection, or the loaded session itself: false (the loaded
 * session, with any unsaved changes, stays the target). */
static bool sessionsaver_namebox_shows_other_row(
    struct sessionsaver_data *ssd, dlgparam *dlg, Conf *conf)
{
    const char *row, *loaded;
    int i, id;

    if (ssd->selected_folder || !ssd->savedsession)
        return false;
    i = dlg_listbox_index(ssd->listbox, dlg);
    if (i < 0)
        return false;
    id = dlg_listbox_getid(ssd->listbox, dlg, i);
    if (id < 0 || id >= ssd->sesslist.nsessions)
        return false;
    row = ssd->sesslist.sessions[id];
    if (strcmp(ssd->savedsession, row))
        return false;
    loaded = ssd->loaded_from ? ssd->loaded_from :
        conf_get_str(conf, CONF_sessionname);
    return !loaded || strcmp(loaded, row);
}

static bool sessionsaver_resolve_launch_target(
    struct sessionsaver_data *ssd, dlgparam *dlg, Conf *conf, dlgcontrol *ctrl)
{
    /*
     * Both ways of resolving the target read the saved-sessions list, and
     * NEITHER is meaningful unless that list is on screen. With the panel
     * cache the list exists on every panel (hidden), so dlg_is_visible() is
     * true everywhere: a row selected in the list, then a switch to another
     * panel, then Open or Start launched that row instead of the loaded
     * session the panels show (hknet/KiTTY#102). kitty_dlg_on_screen() is
     * true only while the Session panel is the one on screen. (Before the
     * cache the list did not exist off its panel. dlg_listbox_index()
     * asserted on it.)
     *
     * Start and Open live in the always-present action area, so they can be
     * pressed from anywhere. Typing a session name arms the search filter, and
     * the filter branch below used to load unconditionally: name a session,
     * switch to any other panel, press Start, and KiTTY died on the assertion
     * at windows/controls.c:2376 instead of launching. With the list not
     * displayed there is nothing highlighted to prefer, so the right answer is
     * to launch the current settings as they stand.
     */
    if (ssd->midsession || !ssd->listbox ||
        !kitty_dlg_on_screen(ssd->listbox, dlg))
        return true;

    if (ssd->searchfilter && ssd->searchfilter[0]) {
        if (!load_selected_session(ssd, dlg, conf, NULL)) {
            dlg_beep(dlg);
            return false;
        }
        return true;
    }
    if (dlg_last_focused(ctrl, dlg) == ssd->listbox ||
        (dlg_last_focused(ctrl, dlg) == ssd->editbox &&
         sessionsaver_namebox_shows_other_row(ssd, dlg, conf))) {
        if (!load_selected_session(ssd, dlg, conf, NULL)) {
            dlg_beep(dlg);
            return false;
        }
    }
    return true;
}

/* KiTTY: refresh the read-only comment box from the session currently selected
 * in the saved-sessions list. Indexing mirrors load_selected_session() so the
 * box always shows the comment of the session that Load would open. Shows the
 * empty string if nothing is selected or the session has no comment. */
static int sessionsaver_selected_session_index(struct sessionsaver_data *ssd, dlgparam *dlg)
{
    int i = dlg_listbox_index(ssd->listbox, dlg);
    if (i < 0)
        return -1;
    return dlg_listbox_getid(ssd->listbox, dlg, i);
}
static void update_comment_display(struct sessionsaver_data *ssd, dlgparam *dlg)
{
    int i;
    char *c;
    if (!ssd->commentbox)
        return;
    i = sessionsaver_selected_session_index(ssd, dlg);
    if (i < 0 || i >= ssd->sesslist.nsessions) {
        dlg_editbox_set(ssd->commentbox, dlg, KT_CFG_COMMENT_SELECT);
        return;
    }
    /* Read "Comment" directly, scanning all hives for a non-empty value, so
     * comments authored by an older KiTTY (held only in the 9bis hive) show
     * even before the session is re-saved into the new hive. */
    c = kitty_read_session_comment(ssd->sesslist.sessions[i]);
    dlg_editbox_set(ssd->commentbox, dlg, (c && *c) ? c : KT_CFG_COMMENT_NONE);
    sfree(c);
}

static int sessionsaver_filter_match(const char *sessionname, const char *filter)
{
    char *work, *tok;
    int first = 1, prefix = 0;
    if (!filter || !*filter)
        return 1;
    if (!sessionname)
        return 0;
    work = dupstr(filter);
    for (tok = strtok(work, " \t"); tok; tok = strtok(NULL, " \t")) {
        const char *p;
        size_t n = strlen(tok);
        int found = 0;
        if (first && !strnicmp(sessionname, tok, n))
            prefix = 1;
        for (p = sessionname; *p; p++)
            if (!strnicmp(p, tok, n)) {
                found = 1;
                break;
            }
        if (!found) {
            sfree(work);
            return 0;
        }
        first = 0;
    }
    sfree(work);
    return prefix ? 2 : 1;              /* prefix-token matches before substrings */
}

/*
 * The folders visible at the current level. With one level of drill-down that
 * is "all of them, at the root, and none once you are inside one" - so this
 * doubles as the answer to "am I somewhere I can go up from".
 *
 * The filter narrows folder rows exactly as it narrows session rows: they are
 * rows of the same list, and a filter that skipped one kind would behave
 * arbitrarily. ".." is the one exemption - it is the way out, so a search that
 * matches nothing still leaves it on screen rather than a dead end.
 */
static bool kitty_folder_row_visible(const char *name, const char *filter)
{
    /* The filter is matched against what the row SHOWS - the folder's own
     * name, not the path above it. */
    return name && name[0] && strcmp(name, "Default") != 0 &&
        sessionsaver_filter_match(ksp_leaf(name), filter) != 0;
}

/*
 * Work out which folders to draw, from TWO sources, because neither alone is
 * complete:
 *
 *  - the SESSIONS themselves. A folder is an attribute of a session
 *    (Folder=<name>), and that attribute is the design - kitty_read_session_folder
 *    reads it in every save mode. This is the authoritative source of "folders
 *    that have something in them".
 *
 *  - FolderList, the stored list ([KiTTY] Folders). Needed because a folder with
 *    nothing in it still exists and must still be shown; no session is filed
 *    in it, so scanning sessions alone would silently drop it.
 *
 * The union matters because FolderList is a stored list: deriving the rows
 * from the attribute too shows a folder as soon as a session is filed in it,
 * whether or not the stored list has caught up.
 */
static int kitty_folder_row_cmp(const void *av, const void *bv)
{
    const char *a = *(const char *const *)av, *b = *(const char *const *)bv;
    int c = ksp_name_cmp(ksp_leaf(a), ksp_leaf(b));
    return c ? c : strcmp(a, b);
}

/* One row per folder, whatever the case of its spelling: the spelling that
 * sorts first by byte is shown. Takes `row` (freed when not kept). */
static void kitty_folder_row_add(struct sessionsaver_data *ssd, size_t *cap,
                                 int *n, char *row)
{
    int j;
    for (j = 0; j < *n; j++)
        if (!stricmp(ssd->folderrows[j], row)) {
            if (strcmp(row, ssd->folderrows[j]) < 0) {
                sfree(ssd->folderrows[j]);
                ssd->folderrows[j] = row;
            } else {
                sfree(row);
            }
            return;
        }
    sgrowarray(ssd->folderrows, *cap, *n);
    ssd->folderrows[(*n)++] = row;
}

static void kitty_rebuild_folder_rows(struct sessionsaver_data *ssd,
                                      const char *filter)
{
    int i, n = 0;
    size_t cap = 0;
    for (i = 0; i < ssd->nfolderrows; i++)
        sfree(ssd->folderrows[i]);
    sfree(ssd->folderrows);
    ssd->folderrows = NULL;
    ssd->nfolderrows = 0;
    if (!kitty_folder_rows_active(ssd))
        return;

    /* KiTTY (hknet/KiTTY#55): folders nest, so every level has rows - the
     * CHILDREN of the level shown, each standing for its whole subtree
     * ("network" at the root, "network\test" inside "network"). The rows
     * grow as needed: sessions + 64 left out the stored folders past that. */
    for (i = 0; FolderList && FolderList[i] != NULL; i++) {
        char *row = kitty_folder_child_row(CurrentFolder, FolderList[i]);
        if (row && kitty_folder_row_visible(row, filter)) {
            kitty_folder_row_add(ssd, &cap, &n, row);
            row = NULL;
        }
        sfree(row);
    }

    for (i = 0; i < ssd->sesslist.nsessions; i++) {
        char *fld = kitty_read_session_folder_cached(ssd->sesslist.sessions[i]);
        char *row = kitty_folder_child_row(CurrentFolder, fld);
        if (row && kitty_folder_row_visible(row, filter)) {
            kitty_folder_row_add(ssd, &cap, &n, row);
            row = NULL;
        }
        sfree(row);
        sfree(fld);
    }
    ssd->nfolderrows = n;
    /* Gathered from two sources in their own orders; drawn by the name each
     * row shows, like the session rows below them, then in the order stored
     * for the level (Manage Sessions' drag and drop). Row ids are assigned
     * from this order afterwards (sessionsaver_add_nav_rows). */
    if (n > 1) {
        struct ksp_order_store ost;
        char **nm = snewn(n, char *), **copy = snewn(n, char *);
        int *perm = snewn(n, int), k;
        qsort(ssd->folderrows, n, sizeof(char *), kitty_folder_row_cmp);
        for (k = 0; k < n; k++)
            nm[k] = (char *)ksp_leaf(ssd->folderrows[k]);
        ksp_order_store_current(&ost);
        ksp_order_sort_level(&ost, CurrentFolder, KSP_ORDER_FOLDER, nm, n, perm, NULL);
        ksp_order_store_free(&ost);
        for (k = 0; k < n; k++)
            copy[k] = ssd->folderrows[perm[k]];
        memcpy(ssd->folderrows, copy, n * sizeof(char *));
        sfree(perm);
        sfree(copy);
        sfree(nm);
    }
}

static int kitty_nav_row_count(struct sessionsaver_data *ssd)
{
    if (!kitty_folder_rows_active(ssd))
        return 0;
    if (!kitty_at_root_level())
        return 1 + ssd->nfolderrows;     /* "..", then the subfolders */
    return ssd->nfolderrows;
}

/*
 * Put the navigation rows in, above the sessions.
 *
 * Folders are drawn with a trailing "/" and the way up as "..", the filesystem
 * spelling of the Explorer metaphor. A row has to be tellable from a session by
 * looking, in a list where a session may already read "name [folder]", and text
 * is what does that: marking them with icons was considered and dropped, since
 * a picture has no name for a screen reader to announce.
 */
static void sessionsaver_add_nav_rows(dlgcontrol *ctrl, dlgparam *dlg,
                                      struct sessionsaver_data *ssd)
{
    int i;
    if (!kitty_folder_rows_active(ssd))
        return;
    if (!kitty_at_root_level())
        dlg_listbox_addwithid(ctrl, dlg, "..", KITTY_ROW_PARENT);
    for (i = 0; i < ssd->nfolderrows; i++) {
        /* The row shows the folder's own name; it stands for the full path. */
        char *disp = dupprintf("%s/", ksp_leaf(ssd->folderrows[i]));
        dlg_listbox_addwithid(ctrl, dlg, disp, KITTY_ROW_FOLDER_BASE - i);
        sfree(disp);
    }
}

/* The folder a navigation row stands for, or NULL if the id is not one of
 * ours. ".." maps to the root, since one level of drill-down means up is
 * always the root. */
static const char *kitty_folder_for_row_id(struct sessionsaver_data *ssd, int id)
{
    int idx;
    if (id == KITTY_ROW_PARENT) {
        /* Folders nest (hknet/KiTTY#55): ".." is the folder above this one,
         * in full; good until the next call. */
        static char *parent = NULL;
        sfree(parent);
        parent = kitty_folder_parent(CurrentFolder);
        return parent;
    }
    if (id > KITTY_ROW_FOLDER_BASE)
        return NULL;
    idx = KITTY_ROW_FOLDER_BASE - id;
    if (idx < 0 || idx >= ssd->nfolderrows)
        return NULL;
    return ssd->folderrows[idx][0] ? ssd->folderrows[idx] : NULL;
}

static void sessionsaver_add_session_row(dlgcontrol *ctrl, dlgparam *dlg,
                                          struct sessionsaver_data *ssd,
                                          int session_index, bool searching)
{
    char *disp;
    /* KiTTY (hknet/KiTTY#55): a session stored under a folder path shows its
     * own name; where it lives is the level (or the bracket) that shows it. */
    const char *sessionname = ksp_leaf(ssd->sesslist.sessions[session_index]);
    const char *storedname = ssd->sesslist.sessions[session_index];
    int og = kitty_session_origin(storedname);
    /* Show which folder a session is in when the list is not already narrowed
     * to one - inside a folder the bracket would just repeat the selection on
     * every row. That means while searching (results come from everywhere),
     * and in the root list, which shows EVERY session rather than only the
     * unfiled ones. Searching keeps tagging unfiled sessions "[root]" so every
     * result is accounted for; browsing the root leaves them bare, where the
     * bracket is meant to point out the ones that live somewhere else. */
    bool root_view = kitty_at_root_level();
    /* Folder navigation normally never annotates: every row on screen belongs
     * to the level you are looking at, so the bracket would repeat the same
     * folder on every row.
     *
     * The exception is the Ctrl+G search, which deliberately spans folders -
     * there the results come from everywhere, so each one has to show where it
     * lives or the list is a set of names with no way to distinguish them. */
    bool annotate_folders = !kitty_folder_rows_active(ssd) ||
        kitty_searching_all_folders(ssd);
    char *fld = (annotate_folders && (searching || root_view)) ?
        kitty_read_session_folder(storedname) : NULL;
    bool filed = (fld && *fld && strcmp(fld, "Default"));
    if (annotate_folders && (searching || filed)) {
        const char *folder = filed ? fld : "root";
        if (og == 0)
            disp = dupprintf("%s [%s]", sessionname, folder);
        else
            disp = dupprintf("%s [%s]   (%s)", sessionname,
                             folder, og == 2 ? "PuTTY" : "old KiTTY");
        sfree(fld);
        dlg_listbox_addwithid(ctrl, dlg, disp, session_index);
        sfree(disp);
        return;
    }
    sfree(fld);
    if (og == 0) {
        dlg_listbox_addwithid(ctrl, dlg, sessionname, session_index);
    } else {
        disp = dupprintf("%s   (%s)", sessionname,
                         og == 2 ? "PuTTY" : "old KiTTY");
        dlg_listbox_addwithid(ctrl, dlg, disp, session_index);
        sfree(disp);
    }
}

static void kitty_root_folder_cannot_delete(dlgparam *dlg)
{
    typedef int (WINAPI *MessageBoxTimeoutA_t)(HWND,LPCSTR,LPCSTR,UINT,WORD,DWORD);
    HMODULE user32 = GetModuleHandleA("user32.dll");
    MessageBoxTimeoutA_t msgbox_timeout = user32 ?
        (MessageBoxTimeoutA_t)kitty_api_from(user32, "user32.dll", "MessageBoxTimeoutA", KITTY_API_OPTIONAL,
                                  "message boxes that close themselves") : NULL;
    if (msgbox_timeout)
        msgbox_timeout(kitty_cfg_modal_owner(), KT_CFG_ROOT_FOLDER_CANT_DELETE, KT_CAP_KITTY,
                       MB_OK | MB_ICONINFORMATION, 0, 5000);
    else
        MessageBoxA(kitty_cfg_modal_owner(), KT_CFG_ROOT_FOLDER_CANT_DELETE, KT_CAP_KITTY,
                    MB_OK | MB_ICONINFORMATION);
}

/* KiTTY folder combo, three shared pieces:
 *
 * - "Default" is not a folder but the ROOT session list, and the filter paths
 *   all key off strcmp(CurrentFolder, "Default"). Its LABEL is nevertheless
 *   user-settable ([KiTTY] RootFolderLabel in kitty.ini) - display only, the
 *   stored key stays "Default", so no comparison anywhere else changes.
 * - a synthetic "<new folder...>" row makes creating a folder an explicit
 *   choice instead of "type a name while something else is selected".
 * - ssd->createbutton relabels itself to match what it will actually do.
 */
#define KITTY_ROOT_FOLDER_LABEL_DEFAULT "All sessions (root)"
#define KITTY_NEW_FOLDER_ITEM           "<new folder...>"

/* What ssd->createbutton does with the text currently in the combo. Creating
 * has its own row, so a name typed over a SELECTION means "rename that", and
 * only the synthetic row means "create". */
#define KITTY_FOLDER_ACTION_NEW     0   /* create the typed folder */
#define KITTY_FOLDER_ACTION_RELABEL 1   /* set the root list's display label */
#define KITTY_FOLDER_ACTION_RENAME  2   /* rename the selected folder */

/* The folder combo's order: the root ("Default") first, then the folders by
 * name regardless of case, a subfolder right after its parent - '\' sorts
 * before every other character, so "Demo\test" comes before "Demo2" and
 * "work\customer" right under "work". qsort over indexes into FolderList. */
static int kitty_folder_order_cmp(const void *av, const void *bv)
{
    const char *a = FolderList[*(const int *)av];
    const char *b = FolderList[*(const int *)bv];
    bool ra = !strcmp(a, "Default"), rb = !strcmp(b, "Default");
    if (ra != rb)
        return ra ? -1 : 1;
    for (;; a++, b++) {
        int ca = *a == '\\' ? 1 : tolower((unsigned char)*a);
        int cb = *b == '\\' ? 1 : tolower((unsigned char)*b);
        if (!*a || !*b || ca != cb) {
            if (!*a && !*b)   /* the same but for case: a fixed order still */
                return strcmp(FolderList[*(const int *)av], FolderList[*(const int *)bv]);
            if (!*a)
                return -1;
            if (!*b)
                return 1;
            return ca - cb;
        }
    }
}

/* The root list's label in full (sfree it). */
static char *kitty_root_folder_label_dup(void)
{
    char *v = ReadParameterDup(INIT_SECTION, KI_ROOTFOLDERLABEL);
    if (!v[0]) {
        sfree(v);
        v = dupstr(KITTY_ROOT_FOLDER_LABEL_DEFAULT);
    }
    return v;
}

/* Names that may not become a folder, nor the root label: they either ARE the
 * root list under one of its spellings, or they are the synthetic create row. */
static bool kitty_folder_name_reserved(const char *name)
{
    char *rootlabel = kitty_root_folder_label_dup();
    bool r = !stricmp(name, "Default") || !stricmp(name, "All sessions") ||
        !stricmp(name, KITTY_ROOT_FOLDER_LABEL_DEFAULT) ||
        !stricmp(name, "root") || !stricmp(name, rootlabel) ||
        !stricmp(name, KITTY_NEW_FOLDER_ITEM);
    sfree(rootlabel);
    return r;
}

/* How many saved sessions sit in a folder. Entry 0, the "Default Settings"
 * pseudo-session, is not one of them: the filter shows it under every folder,
 * so it belongs to none, and counting it would show the user a folder holds
 * one more session than it does. It is still CLEARED by the move below, since
 * a stored folder on it feeds the folder-list rebuild.
 *
 * Membership is read with kitty_read_session_folder(), which looks in the
 * PRIMARY hive only - so sessions living solely in a legacy hive are never
 * members of anything, and the rewrite below never has to touch a hive we
 * treat as read-only. */
static int sessionsaver_folder_member_count_of(struct sessionsaver_data *ssd,
                                               const char *folder)
{
    int i, n = 0;
    if (!folder || !folder[0] || !strcmp(folder, "Default"))
        return 0;
    for (i = 0; i < ssd->sesslist.nsessions; i++) {
        char *fld;
        if (!strcmp(ssd->sesslist.sessions[i], KITTY_DEFAULT_SESSION))
            continue;                      /* belongs to no folder; see above */
        fld = kitty_read_session_folder_cached(ssd->sesslist.sessions[i]);
        /* Subfolders count too (hknet/KiTTY#55): emptying a folder moves its
         * whole subtree, and a folder whose sessions all sit one level down
         * is not empty. */
        if (fld && kitty_folder_within(fld, folder))
            n++;
        sfree(fld);
    }
    return n;
}

static int sessionsaver_folder_member_count(struct sessionsaver_data *ssd)
{
    return sessionsaver_folder_member_count_of(ssd, CurrentFolder);
}

/*
 * KiTTY (hknet/KiTTY#55): the name a folder's member gets when the folder
 * moves from `from` to `to` - its subtree keeps its shape below the new place:
 * "a\b\srv" moved from "a" to the root is "b\srv", to "x" it is "x\b\srv".
 * `path` is the member's path (a session path or a folder). snewn'd.
 */
static char *kitty_folder_moved_path(const char *path, const char *from,
                                     const char *to)
{
    return ksp_folder_moved_path(path, from, to);
}

/* Move every session in `from` to `to` ("Default" = the root list), by
 * rewriting just their "Folder" value. open_settings_w() updates in place in
 * both backends - the registry key keeps every value we do not write, and the
 * portable backend preloads the session file first - so this is a surgical
 * edit, not a load/save round trip: no password re-wrap, no conf
 * normalisation, nothing else touched.
 *
 * Returns the number moved, or -1 on failure (with dlg_error_msg already
 * shown). A partial failure leaves the sessions already moved in `to`; the
 * caller must NOT then drop `from` from the folder list, or the stragglers
 * would resurrect it anyway on the next rebuild. */
static int sessionsaver_move_folder_sessions(struct sessionsaver_data *ssd,
                                             dlgparam *dlg,
                                             const char *from, const char *to)
{
    int i, moved = 0;
    /*
     * KiTTY (hknet/KiTTY#55): sessions stored under a folder PATH are moved
     * by renaming them - key or file, Folder value, jump list, launcher and
     * every jump-host reference to them - and that is all or nothing: a name
     * already taken at the destination stops the whole move before anything
     * changes, and the message lists the clashes. The bare-name sessions
     * (filed by their Folder value only) follow below as before.
     */
    {
        char **kf = NULL, **kt = NULL;
        int nk = 0;
        for (i = 0; i < ssd->sesslist.nsessions; i++) {
            const char *sess = ssd->sesslist.sessions[i];
            char *fld;
            if (!strchr(sess, '\\'))
                continue;
            fld = ksp_folder_of(sess);
            if (fld && kitty_folder_within(fld, from)) {
                kf = sresize(kf, nk + 1, char *);
                kt = sresize(kt, nk + 1, char *);
                kf[nk] = dupstr(sess);
                kt[nk] = kitty_folder_moved_path(sess, from, to);
                nk++;
            }
            sfree(fld);
        }
        if (nk) {
            strbuf *rw = strbuf_new(), *cl = strbuf_new();
            char *err = NULL;
            int r = kitty_session_rename_many(kf, kt, nk, rw, cl, &err);
            int k;
            if (r == KITTY_SESSRENAME_CLASH) {
                char *rootlabel = kitty_root_folder_label_dup(), *msg;
                msg = dupprintf(KT_SP_MOVE_CLASH,
                                kitty_folder_is_root(to) ? rootlabel : to, cl->s);
                kcs_tell(msg);
                sfree(msg);
                sfree(rootlabel);
            } else if (r == KITTY_SESSRENAME_FAILED) {
                kcs_tell(err ? err : KT_MSG_UNKNOWN_ERROR);
            } else if (rw->len) {
                char *msg = dupprintf(KT_SP_JUMP_REWRITTEN, rw->s);
                kcs_tell(msg);
                sfree(msg);
            }
            sfree(err);
            strbuf_free(rw);
            strbuf_free(cl);
            for (k = 0; k < nk; k++) {
                sfree(kf[k]);
                sfree(kt[k]);
            }
            sfree(kf);
            sfree(kt);
            kitty_session_folder_cache_clear();
            if (r != KITTY_SESSRENAME_OK)
                return -1;
            moved += nk;
            /* The list the loop below walks still holds the old names. */
            get_sesslist(&ssd->sesslist, false);
            get_sesslist(&ssd->sesslist, true);
        }
    }
    for (i = 0; i < ssd->sesslist.nsessions; i++) {
        const char *sess = ssd->sesslist.sessions[i];
        bool isdef = !strcmp(sess, KITTY_DEFAULT_SESSION);
        char *fld, *destbuf = NULL;
        const char *dest;
        int match;
        char *errmsg = NULL;
        settings_w *w;
        if (strchr(sess, '\\'))
            continue;                    /* path sessions: moved above */
        fld = kitty_read_session_folder_cached(sess);
        match = (fld && kitty_folder_within(fld, from));
        if (match && !isdef)
            destbuf = kitty_folder_moved_path(fld, from, to);
        dest = isdef ? "Default" : destbuf;
        sfree(fld);
        if (!match) {
            sfree(destbuf);
            continue;
        }
        /* "Default Settings" is never carried into the new folder - it belongs
         * to none. Clearing it here is also what removes folder ghosts left by
         * earlier versions, which silently kept renamed/deleted folders alive. */
        w = open_settings_w(sess, &errmsg);
        if (!w) {
            char *msg = dupprintf(KT_CFG_SESSION_UPDATE_FAILED, sess,
                                  errmsg ? errmsg : KT_MSG_UNKNOWN_ERROR);
            sfree(errmsg);
            sfree(destbuf);
            kcs_tell(msg);
            sfree(msg);
            return -1;
        }
        write_setting_s(w, "Folder", dest);
        close_settings_w(w);
        sfree(destbuf);
        kitty_session_folder_cache_clear();
        if (!isdef)
            moved++;
    }
    return moved;
}

static bool sessionsaver_folder_exists(const char *name)
{
    int i;
    for (i = 0; FolderList && FolderList[i] != NULL; i++)
        if (FolderList[i][0] && kitty_folder_within(FolderList[i], name))
            return true;
    /* KiTTY (hknet/KiTTY#55): a folder that holds path sessions exists
     * whether or not the stored list contains it. */
    if (session_filter_ssd) {
        struct sessionsaver_data *ssd = session_filter_ssd;
        for (i = 0; i < ssd->sesslist.nsessions; i++) {
            char *fld = ksp_folder_of(ssd->sesslist.sessions[i]);
            bool yes = fld && kitty_folder_within(fld, name);
            sfree(fld);
            if (yes)
                return true;
        }
    }
    return false;
}

/* KiTTY (hknet/KiTTY#55): the stored folder list follows a rename or a
 * delete of a folder together with everything below it. `to` NULL deletes. */
static void kitty_folderlist_move_subtree(const char *from, const char *to)
{
    int i;
    char **moved = NULL;
    int nm = 0;
    InitFolderList();
    for (i = 0; FolderList && FolderList[i] != NULL; i++)
        if (FolderList[i][0] && kitty_folder_within(FolderList[i], from)) {
            moved = sresize(moved, nm + 1, char *);
            moved[nm++] = dupstr(FolderList[i]);
        }
    for (i = 0; i < nm; i++) {
        StringList_Del(FolderList, moved[i]);
        if (to) {
            char *np = kitty_folder_moved_path(moved[i], from, to);
            if (!kitty_folder_is_root(np))
                StringList_Add(&FolderList, np);
            sfree(np);
        }
        sfree(moved[i]);
    }
    sfree(moved);
    if (to && !kitty_folder_is_root(to))
        StringList_Add(&FolderList, to);
    SaveFolderList();
}

/* A name typed over the current selection renames it - the root list's label
 * if that is what is selected, otherwise the folder itself. Only the synthetic
 * row creates. Recomputed wherever the button is refreshed, so it can never
 * advertise an action that no longer applies. */
static void sessionsaver_recompute_folder_action(struct sessionsaver_data *ssd)
{
    bool pending = ssd->newfolder && ssd->newfolder[0];
    bool root_sel = (!CurrentFolder[0] || !strcmp(CurrentFolder, "Default"));
    if (ssd->folder_new_selected || !pending)
        ssd->folder_action = KITTY_FOLDER_ACTION_NEW;
    else
        ssd->folder_action = root_sel ? KITTY_FOLDER_ACTION_RELABEL :
            KITTY_FOLDER_ACTION_RENAME;
}

/*
 * Rename a folder, whether or not it is the one being browsed.
 *
 * A folder is not a container: membership is the "Folder" value of each
 * session, and InitFolderList() rebuilds the folder set from the stored list
 * PLUS a scan of those values. So the members are rewritten FIRST - renaming
 * only the list entry would be undone by the very next rebuild.
 *
 * `old` is passed in rather than read from CurrentFolder because the two routes
 * disagree about it: the combo renames the folder you are INSIDE, while a
 * folder ROW is only ever shown at the root, so that route renames one you are
 * not in. CurrentFolder therefore moves only when it was the renamed folder.
 *
 * Returns true if the folder was renamed. Reports its own errors.
 */
static bool sessionsaver_rename_folder_to(struct sessionsaver_data *ssd,
                                          dlgparam *dlg, Conf *conf,
                                          const char *old, const char *folder);
static bool sessionsaver_rename_folder(struct sessionsaver_data *ssd,
                                       dlgparam *dlg, Conf *conf,
                                       const char *oldname, const char *wanted)
{
    /* both in full, and copies: `oldname` may be CurrentFolder, which the
     * rename moves */
    char *folder = dupstr(wanted ? wanted : "");
    char *old = dupstr(oldname ? oldname : "");
    bool r;

    CleanFolderName(folder);
    /* KiTTY (hknet/KiTTY#55): a plain name renames a nested folder where it
     * is - "test" typed over "network\test" means "network\prod", not a move
     * to the top level. A path typed in full is taken as it is. */
    if (folder[0] && !strchr(folder, '\\') && strchr(old, '\\')) {
        char *parent = ksp_folder_of(old);
        if (parent) {
            char *full = dupprintf("%s\\%s", parent, folder);
            sfree(folder);
            folder = full;
            sfree(parent);
        }
    }
    r = sessionsaver_rename_folder_to(ssd, dlg, conf, old, folder);
    sfree(folder);
    sfree(old);
    return r;
}

static bool sessionsaver_rename_folder_to(struct sessionsaver_data *ssd,
                                          dlgparam *dlg, Conf *conf,
                                          const char *old, const char *folder)
{
    if (!folder[0] || !old[0]) {
        dlg_beep(dlg);
        return false;
    }
    if (!strcmp(folder, old))
        return false;                    /* nothing typed: not an error */
    if (kitty_folder_name_reserved(folder)) {
        dlg_error_msg(dlg, KT_CFG_FOLDER_NAME_RESERVED_ROOT);
        return false;
    }
    if (stricmp(folder, old) && sessionsaver_folder_exists(folder)) {
        dlg_error_msg(dlg, KT_CFG_FOLDER_EXISTS);
        return false;
    }
    if (sessionsaver_move_folder_sessions(ssd, dlg, old, folder) < 0)
        return false;

    /* KiTTY (hknet/KiTTY#55): its subfolders are renamed with it. */
    kitty_folderlist_move_subtree(old, folder);
    /* Only follow the rename if we were standing in that folder (or below
     * it). Renaming a row elsewhere must leave the view where it is. */
    if (kitty_folder_within(CurrentFolder, old) &&
        !kitty_folder_is_root(CurrentFolder)) {
        char *np = kitty_folder_moved_path(CurrentFolder, old, folder);
        kitty_set_current_folder(np);
        sfree(np);
        kitty_set_last_folder(CurrentFolder);
    }
    /* The loaded session, if it was in the renamed folder, must follow it or
     * the next Save would put it back under the old name. */
    if (kitty_folder_within(conf_get_str(conf, CONF_folder), old) &&
        !kitty_folder_is_root(conf_get_str(conf, CONF_folder))) {
        char *np = kitty_folder_moved_path(conf_get_str(conf, CONF_folder),
                                           old, folder);
        conf_set_str(conf, CONF_folder, np);
        sfree(np);
    }
    /* ...and so does its name, if it was stored under the old path. */
    if (ssd->loaded_from && strchr(ssd->loaded_from, '\\')) {
        char *lf = ksp_folder_of(ssd->loaded_from);
        if (lf && kitty_folder_within(lf, old)) {
            char *np = kitty_folder_moved_path(ssd->loaded_from, old, folder);
            sfree(ssd->loaded_from);
            ssd->loaded_from = np;
            conf_set_str(conf, CONF_sessionname, np);
        }
        sfree(lf);
    }
    sfree(ssd->newfolder);
    ssd->newfolder = dupstr("");
    ssd->folder_new_selected = 0;
    dlg_refresh(ssd->folderlist, dlg);      /* NULL in folder-row mode: fine */
    dlg_refresh(ssd->listbox, dlg);
    kitty_notify_launcher_sessions_changed();
    return true;
}

/* Deleting a folder that still holds sessions: the modeless box of
 * kitty_sessorg.c prompts for the destination and moves them
 * (hknet/KiTTY#55). */

/*
 * KiTTY: Delete pressed on "Default Settings".
 *
 * It is the template every new session starts from, so it genuinely cannot be
 * deleted; the old behaviour was a bare beep, which reads as a broken button.
 * Explain that, and offer the one outcome the user can actually have - hiding
 * it from the list via [ConfigBox] defaultsettings=no.
 *
 * Written with WriteParameter(), the store in charge: [ConfigBox] is a param
 * section. The ini_params[] row and LoadParameters read defaultsettings with
 * ReadParameterN. Application > Config Window > Session Panel writes it with
 * WriteParameter. A kitty.ini value written here lost to a hive value in
 * registry mode, so the row came back at the next start.
 *
 * The message points to that panel's "Show "Default Settings"" list, the
 * way to show the row again.
 */
static void sessionsaver_offer_hide_default(struct sessionsaver_data *ssd,
                                            dlgparam *dlg)
{
    const char *ini = GetKittyIniFile();
    const int dir = GetIniFileFlag() == SAVEMODE_DIR;
    char *msg, *where;
    int yes;

    /* readonly=yes, or a folder store without its kitty.ini (conf=no): the
     * setting cannot be stored, so no choice is offered. The registry modes
     * store it in the hive, with or without a kitty.ini. */
    if (GetReadOnlyFlag() || (dir && (!ini || !ini[0]))) {
        msg = dupprintf(KT_CFG_DEFAULT_CANT_DELETE_NOSAVE,
                        KITTY_DEFAULT_SESSION,
                        GetReadOnlyFlag() ? KT_CFG_DEFAULT_READONLY
                                          : KT_CFG_DEFAULT_NO_CONF);
        MessageBoxA(kitty_cfg_modal_owner(), msg, KT_CAP_KITTY, MB_OK | MB_ICONINFORMATION);
        sfree(msg);
        return;
    }

    msg = dupprintf(KT_CFG_DEFAULT_HIDE_Q, KITTY_DEFAULT_SESSION);
    yes = MessageBoxA(kitty_cfg_modal_owner(), msg, KT_CAP_KITTY,
                      MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
    sfree(msg);
    if (!yes)
        return;                          /* No = keep showing it */

    if (dir)
        CreateDefaultIniFile();          /* no-op when it already exists */
    /* readonly=yes is refused above: KITTY_RO_REFUSED cannot come back here.
     * NoReport: the box below gives the failure, not a second one. */
    if (!WriteParameterNoReport(KI_SECTION_CONFIGBOX, KI_CONFIGBOX_DEFAULTSETTINGS, "no")) {
        where = dir ? dupstr(ini) : dupprintf("HKCU\\%s", kitty_registry_base());
        msg = dupprintf(KT_CFG_DEFAULT_WRITE_FAILED, where, KITTY_DEFAULT_SESSION);
        sfree(where);
        MessageBoxA(kitty_cfg_modal_owner(), msg, KT_CAP_KITTY, MB_OK | MB_ICONERROR);
        sfree(msg);
        return;
    }

    SetDefaultSettingsFlag(0);           /* take effect without a restart */
    get_sesslist(&ssd->sesslist, false);
    get_sesslist(&ssd->sesslist, true);
    kitty_session_folder_cache_clear();
    dlg_refresh(ssd->listbox, dlg);
}

/*
 * Save is greyed out while the session name box is empty.
 *
 * An empty box meant "use whichever row is highlighted", and the user was never
 * shown which row that was: clicking a row copies its name INTO the box, so an
 * empty box means no row was clicked here - the highlight is the one the dialog
 * restored by itself. Reported live: a fresh box with new settings typed into
 * it, Save, and those settings landed in the last-used session with no prompt.
 * Nothing legitimate is lost - saving Default Settings still works by selecting
 * it, which fills the box with its name.
 */
/* "Save Session" (bottom row, Ctrl+S): active only with a loaded session
 * whose name and folder are unchanged since the load, so it can only write
 * that session in place - never rename, move or create one. Default
 * Settings, quick connect and a folder row selected: greyed. The Session
 * panel must be built: the save refreshes its name field. */
static bool sessionsaver_quicksave_ok(struct sessionsaver_data *ssd,
                                      dlgparam *dlg)
{
    if (!ssd->savesessbutton || GetReadOnlyFlag() || ssd->selected_folder)
        return false;
    if (!ssd->loaded_from || !ssd->loaded_from[0] ||
        !strcmp(ssd->loaded_from, KITTY_DEFAULT_SESSION))
        return false;
    if (!ssd->savedsession || strcmp(ssd->savedsession, ssd->loaded_from))
        return false;
    if (!kitty_dlg_ctrl_hwnd(dlg, ssd->editbox))
        return false;
    if (!ssd->midsession && kitty_folders_available(ssd) &&
        ssd->folder_at_load &&
        strcmp(!CurrentFolder[0] ? "Default" : CurrentFolder,
               ssd->folder_at_load))
        return false;
    return true;
}

static void sessionsaver_update_savesess_button(struct sessionsaver_data *ssd,
                                                dlgparam *dlg)
{
    if (ssd->savesessbutton)
        kitty_dlg_enable_button(ssd->savesessbutton, dlg,
                                sessionsaver_quicksave_ok(ssd, dlg));
}

static void sessionsaver_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                 void *data, int event);
/* Ctrl+S in the configuration window (windows/dialog.c keyboard hook): what
 * a click on "Save Session" does. Greyed: nothing. True: the key is used. */
bool kitty_config_session_quicksave(dlgparam *dlg)
{
    struct sessionsaver_data *ssd = session_filter_ssd;
    if (!ssd || !ssd->savesessbutton || !dlg || !kcs_conf)
        return false;
    if (sessionsaver_quicksave_ok(ssd, dlg))
        sessionsaver_handler(ssd->savesessbutton, dlg, kcs_conf, EVENT_ACTION);
    return true;
}

static void sessionsaver_update_save_button(struct sessionsaver_data *ssd,
                                            dlgparam *dlg)
{
    sessionsaver_update_savesess_button(ssd, dlg);
    if (!ssd->savebutton)
        return;
    /* KiTTY: the button shows what it will do. With a folder row selected the
     * box holds that folder's name, and pressing this renames it - so the
     * caption is the only thing showing the user that Save has become
     * something else. Compared by POINTER against the last literal used, as the
     * folder button does, so a redraw is issued only when it actually changes. */
    {
        const char *label = ssd->selected_folder ? KT_CFG_RENAME : KT_SESSION_SAVE;
        if (ssd->save_button_label != label) {
            dlg_label_change(ssd->savebutton, dlg, label);
            ssd->save_button_label = label;
        }
    }
    /* readonly=yes: nothing can be saved or renamed */
    kitty_dlg_enable_button(ssd->savebutton, dlg,
                            ssd->savedsession && ssd->savedsession[0] &&
                            !GetReadOnlyFlag());
}

static void sessionsaver_update_folder_button(struct sessionsaver_data *ssd,
                                              dlgparam *dlg)
{
    const char *label;
    sessionsaver_recompute_folder_action(ssd);
    if (!ssd->createbutton)          /* midsession / stock variants */
        return;
    if (kitty_folder_rows_on()) {
        /* One meaning, one label: the button acts on whatever is in the name
         * box when it is pressed. Nothing to announce. */
        label = KT_SESSION_NEW_FOLDER;
        if (ssd->folder_button_label != label) {
            dlg_label_change(ssd->createbutton, dlg, label);
            ssd->folder_button_label = label;
        }
        return;
    }
    /* Keep these SHORT: the button shares a 75/25 row with the combo, and
     * anything longer than "New folder" overflows its width. */
    label = (ssd->folder_action == KITTY_FOLDER_ACTION_NEW) ?
        KT_SESSION_NEW_FOLDER : KT_CFG_RENAME;
    if (ssd->folder_button_label == label)
        return;                      /* both are literals; no repaint needed */
    dlg_label_change(ssd->createbutton, dlg, label);
    ssd->folder_button_label = label;
}

/* Which FolderList entry does this text name, or -1? Matching is loose (case
 * insensitive) because it exists to let people SELECT a folder by typing.
 *
 * root_alias sets whether the root list's built-in spellings ("root", "All
 * sessions", "All sessions (root)") count as a match. They must NOT when the
 * root list is already selected: there, typing one of them is how you rename
 * its label back to the default, and treating it as "you selected the root
 * again" made the default the one name you could never type. */
static int sessionsaver_folder_index_for_text(const char *text, bool root_alias)
{
    int i, found = -1;
    char *rootlabel;
    if (!text || !*text)
        return -1;
    rootlabel = kitty_root_folder_label_dup();
    for (i = 0; FolderList && FolderList[i] != NULL; i++) {
        bool is_root;
        if (!FolderList[i][0])
            continue;
        is_root = !strcmp(FolderList[i], "Default");
        if (!stricmp(text, FolderList[i]) ||
            (is_root && root_alias && !stricmp(text, rootlabel)) ||
            (is_root && root_alias &&
             (!stricmp(text, KITTY_ROOT_FOLDER_LABEL_DEFAULT) ||
              !stricmp(text, "root") || !stricmp(text, "All sessions")))) {
            found = i;
            break;
        }
    }
    sfree(rootlabel);
    return found;
}

static void sessionsaver_switch_folder(struct sessionsaver_data *ssd,
                                       dlgparam *dlg, const char *folder)
{
    if (!strcmp(CurrentFolder, folder))
        return;
    /* Stepping into or out of a folder is a statement about WHERE you want to
     * look, so it ends the search that spanned everywhere. */
    ssd->search_all = 0;
    kitty_set_current_folder(folder);
    kitty_set_last_folder(CurrentFolder);
    sfree(ssd->searchfilter);
    ssd->searchfilter = dupstr("");
    dlg_refresh(ssd->listbox, dlg);
    if (ssd->commentbox)
        dlg_refresh(ssd->commentbox, dlg);
}

/*
 * KiTTY folder navigation: create the folder typed in the session-name box.
 *
 * Same rules and the same engine as the combo's create path - CleanFolderName,
 * the reserved-name refusal, StringList_Add + SaveFolderList - so the two ways
 * in cannot diverge in what they accept. What differs is only where the name
 * comes from, and that this one then STEPS INTO the new folder: it is a row in
 * the list now, and creating something you cannot see would be a strange
 * result. The name box is cleared, because its text was a folder name and would
 * otherwise be left behind as a session name or a search filter.
 */
static void sessionsaver_create_named_folder(struct sessionsaver_data *ssd,
                                             dlgparam *dlg)
{
    char *folder;
    /* KiTTY (hknet/KiTTY#55): a folder made while standing in "network" is
     * "network\test" - it is created where you are, like Explorer's. The
     * name in full. */
    if (!kitty_at_root_level() && ssd->savedsession && ssd->savedsession[0])
        folder = dupprintf("%s\\%s", CurrentFolder, ssd->savedsession);
    else
        folder = dupstr(ssd->savedsession ? ssd->savedsession : "");
    CleanFolderName(folder);
    if (!folder[0]) {
        /* Nothing typed: put the caret where the name goes rather than just
         * beeping, so the press shows what is missing, not only a refusal. */
        dlg_set_focus(ssd->editbox, dlg);
        sfree(folder);
        return;
    }
    if (kitty_folder_name_reserved(folder)) {
        dlg_error_msg(dlg, KT_CFG_FOLDER_NAME_RESERVED_ROOT);
        sfree(folder);
        return;
    }
    if (sessionsaver_folder_exists(folder)) {
        dlg_error_msg(dlg, KT_CFG_FOLDER_EXISTS);
        sfree(folder);
        return;
    }
    /* KiTTY (hknet/KiTTY#55): without a suffix the root session "Linux" is
     * the file Sessions\Linux, and a folder "Linux" could never hold one. */
    if (kcs_folder_blocked(folder)) {
        sfree(folder);
        return;
    }
    InitFolderList();
    StringList_Add(&FolderList, folder);
    SaveFolderList();
    sfree(ssd->savedsession);
    ssd->savedsession = dupstr("");
    sfree(ssd->searchfilter);
    ssd->searchfilter = dupstr("");
    sessionsaver_update_folder_button(ssd, dlg);
    dlg_refresh(ssd->editbox, dlg);
    /* Step into it. switch_folder refreshes the list for us; it compares against
     * CurrentFolder, so a folder created while already inside another one is
     * still a real change. */
    sessionsaver_switch_folder(ssd, dlg, folder);
    sfree(folder);
    kitty_notify_launcher_sessions_changed();
}

/*
 * KiTTY folder navigation: activate the highlighted row if it is a NAVIGATION
 * row, and return whether it was one.
 *
 * true  - it was a folder or "..": the level changed, nothing was loaded, and
 *         the caller must stop.
 * false - an ordinary session row (or the mode is off), so the caller's usual
 *         load/launch path should run exactly as before.
 *
 * Both ways of activating a row - double-click and Enter - come through here,
 * so they cannot drift apart.
 */
static bool sessionsaver_enter_selected_folder(struct sessionsaver_data *ssd,
                                               dlgparam *dlg)
{
    int row, id;
    const char *folder;
    if (!kitty_folder_rows_active(ssd) || !ssd->listbox)
        return false;
    row = dlg_listbox_index(ssd->listbox, dlg);
    if (row < 0)
        return false;
    id = dlg_listbox_getid(ssd->listbox, dlg, row);
    if (id >= 0)
        return false;                   /* a session row: not one of ours */
    folder = kitty_folder_for_row_id(ssd, id);
    if (!folder)
        return false;
    {
        /* Take a COPY first. switch_folder refreshes the list, and the refresh
         * rebuilds ssd->folderrows - which is where `folder` points. Passing it
         * straight through is a use-after-free the moment the name outlives the
         * array it came from. */
        char *want = dupstr(folder);
        sessionsaver_switch_folder(ssd, dlg, want);
        sfree(want);
    }
    return true;
}

/* ==== The list's red rows, its right-click menu and its keys ===============
 *
 * Red rows (hknet/KiTTY#59 follow-up): a session file of the folder store
 * whose name does not fit the ANSI code page cannot be used - a session name
 * is ANSI everywhere - so it is listed in red at its level, with a tip
 * stating that, and offers Show in Explorer and Rename... Its id is below every other
 * kind (KITTY_ROW_BAD_BASE - i), so like a folder row it can never be loaded,
 * saved over or commented on. The same for a file that decodes to the name of
 * another file, the one the name reaches (old KiTTY's "srv%20web.ktx" beside
 * "srv web.ktx", ksf_enum_twins): shown under its file name as on disk, the
 * ending kept, renamed to a free session name.
 *
 * The menu and the keys (hknet/KiTTY#26 refinements) carry the actions the
 * panel already has, through the same routes: Load and Delete as the
 * buttons with that row selected, Rename... as the Organize window's prompt,
 * a folder's Delete as Organize's Del folder (for THAT folder, not the level
 * shown), Open as a double-click. Backspace is "..".
 */
#define KITTY_ROW_BAD_BASE (-100000)     /* kcs_bad[i]  ->  BASE - i */
static struct ksp_bad_file *kcs_bad = NULL;
static int kcs_nbad = 0;

static void sessionsaver_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                 void *data, int event);

/* KiTTY: the mid-session Apply's check of the new settings, set by
 * windows/window.c around Change Settings: false keeps the box open with
 * nothing applied. NULL: no check. */
bool (*kitty_reconf_apply_check)(Conf *conf) = NULL;

static int kcs_bad_index(int id)
{
    int i = KITTY_ROW_BAD_BASE - id;
    return (id <= KITTY_ROW_BAD_BASE && i >= 0 && i < kcs_nbad) ? i : -1;
}

static void kcs_bad_reload(void)
{
    ksp_bad_free(kcs_bad, kcs_nbad);
    kcs_bad = NULL;
    kcs_nbad = 0;
    if (store_is_file()) {
        struct ksp_bad_file *tw;
        int ntw = 0;
        kcs_bad = ksp_walk_unusable(kitty_session_dir(), kitty_session_suffix(),
                                    &kcs_nbad);
        tw = ksf_enum_twins(&ntw);
        if (ntw > 0) {
            kcs_bad = sresize(kcs_bad, kcs_nbad + ntw, struct ksp_bad_file);
            memcpy(kcs_bad + kcs_nbad, tw, ntw * sizeof(*tw));
            kcs_nbad += ntw;
        }
        sfree(tw);                      /* the entries moved, not freed */
    }
}

/* At the level shown: folder rows show one level; the classic root shows
 * every file (as it shows every session), a chosen folder only its own. */
static bool kcs_bad_on_level(struct sessionsaver_data *ssd, int i)
{
    const char *f = kcs_bad[i].folder;
    if (kitty_at_root_level())
        return kitty_folder_rows_active(ssd) ? !f[0] : true;
    return !stricmp(f, CurrentFolder);
}

static void kcs_add_bad_rows(dlgcontrol *ctrl, dlgparam *dlg,
                             struct sessionsaver_data *ssd)
{
    int i;
    for (i = 0; i < kcs_nbad; i++) {
        if (!kcs_bad_on_level(ssd, i))
            continue;
        /* a folder drawn as the folder rows are, with a trailing "/" */
        const char *slash = kcs_bad[i].isdir ? "/" : "";
        char *d;
        if (!kitty_folder_rows_active(ssd) && kitty_at_root_level() &&
            kcs_bad[i].folder[0])
            d = dupprintf("%s%s [%s]", kcs_bad[i].shown, slash, kcs_bad[i].folder);
        else
            d = dupprintf("%s%s", kcs_bad[i].shown, slash);
        dlg_listbox_addwithid(ctrl, dlg, d, KITTY_ROW_BAD_BASE - i);
        sfree(d);
    }
}

static bool kcs_row_ink(dlgcontrol *ctrl, int id, bool dark, unsigned long *rgb)
{
    (void)ctrl;
    if (kcs_bad_index(id) < 0)
        return false;
    *rgb = kitty_theme_ink(dark, KITTY_INK_BAD);
    return true;
}

static const char *kcs_row_tip(dlgcontrol *ctrl, int id)
{
    int i = kcs_bad_index(id);
    (void)ctrl;
    if (i < 0)
        return NULL;
    if (kcs_bad[i].twin)
        return KT_SP_TWIN_TIP;
    return kcs_bad[i].isdir ? KT_SP_BAD_TIP_FOLDER : KT_SP_BAD_TIP;
}

/* Rename... on a red row: the new name typed (ANSI only), the file (or the
 * folder) renamed in its own folder with this store's escape - and, for a
 * file, its ending. A file is not renamed to a session name that exists
 * already, whatever file holds it: that would only make another twin. */
struct kcs_badren {
    wchar_t *wpath;
    char *folder;                       /* its folder in the list, "" = top */
    int isdir;
    HWND box;                           /* the rename box, owner of its refusals */
};

static wchar_t *kcs_acp_to_w(const char *s)
{
    int n = MultiByteToWideChar(CP_ACP, 0, s, -1, NULL, 0);
    wchar_t *w = snewn(n > 0 ? n : 1, wchar_t);
    if (n <= 0 || !MultiByteToWideChar(CP_ACP, 0, s, -1, w, n))
        w[0] = L'\0';
    return w;
}

static int kcs_bad_rename_done(const wchar_t *text, void *ctx)
{
    struct kcs_badren *r = (struct kcs_badren *)ctx;
    char *name;
    BOOL used = FALSE;
    int utf8 = (GetACP() == CP_UTF8), n;
    char *comp, *file;
    wchar_t *wfile, *target, *slash;
    size_t dl;
    if (!text) {                        /* Cancel or closed */
        sfree(r->wpath);
        sfree(r->folder);
        sfree(r);
        return 1;
    }
    /* the typed name in full: the size first, then the text */
    n = WideCharToMultiByte(CP_ACP, utf8 ? 0 : WC_NO_BEST_FIT_CHARS, text, -1,
                            NULL, 0, utf8 ? NULL : "?", utf8 ? NULL : &used);
    if (n <= 0 || used) {
        MessageBeep(MB_ICONWARNING);    /* still not ANSI: the box stays */
        return 0;
    }
    name = snewn(n, char);
    if (WideCharToMultiByte(CP_ACP, utf8 ? 0 : WC_NO_BEST_FIT_CHARS, text, -1,
                            name, n, utf8 ? NULL : "?",
                            utf8 ? NULL : &used) != n || used) {
        sfree(name);
        MessageBeep(MB_ICONWARNING);
        return 0;
    }
    str_rtrim(name, " \t");
    if (!name[0] || strchr(name, '\\') || !strcmp(name, KITTY_DEFAULT_SESSION)) {
        sfree(name);
        MessageBeep(MB_ICONWARNING);
        return 0;
    }
    if (!r->isdir) {
        char *id = r->folder[0] ? dupprintf("%s\\%s", r->folder, name) : dupstr(name);
        char *held = ksf_session_find(id);
        if (held) {
            char *msg = dupprintf(KT_SP_TWIN_NAME_TAKEN, id);
            /* owned by the rename box: closing it gives the box back */
            kitty_info_modeless(r->box ? r->box : kitty_cfg_modal_owner(),
                                KT_CAP_KITTYPP, msg, NULL, NULL);
            sfree(msg);
            sfree(held);
            sfree(id);
            sfree(name);
            return 0;
        }
        sfree(id);
    }
    comp = ksp_component_munge(name);
    sfree(name);
    file = dupcat(comp, r->isdir ? "" : kitty_session_suffix());
    wfile = kcs_acp_to_w(file);
    slash = wcsrchr(r->wpath, L'\\');
    dl = slash ? (size_t)(slash - r->wpath) + 1 : 0;
    target = snewn(dl + wcslen(wfile) + 1, wchar_t);
    memcpy(target, r->wpath, dl * sizeof(wchar_t));
    wcscpy(target + dl, wfile);
    if (GetFileAttributesW(target) != INVALID_FILE_ATTRIBUTES) {
        char *msg = dupprintf(KT_SP_SAVE_CLASH, file);
        kitty_info_modeless(r->box ? r->box : kitty_cfg_modal_owner(),
                            KT_CAP_KITTYPP, msg, NULL, NULL);
        sfree(msg);
        n = 0;
    } else if (!MoveFileW(r->wpath, target)) {
        MessageBeep(MB_ICONWARNING);
        n = 0;
    } else {
        n = 1;
    }
    sfree(target);
    sfree(wfile);
    sfree(file);
    sfree(comp);
    if (!n)
        return 0;
    sfree(r->wpath);
    sfree(r->folder);
    sfree(r);
    kitty_store_mark_dirty();
    kitty_config_session_store_changed();
    return 1;
}

static void kcs_bad_rename(int i)
{
    struct kcs_badren *r;
    const wchar_t *base;
    wchar_t *init;
    size_t sl;
    if (i < 0 || i >= kcs_nbad || GetReadOnlyFlag()) {
        MessageBeep(MB_ICONWARNING);
        return;
    }
    r = snew(struct kcs_badren);
    r->wpath = snewn(wcslen(kcs_bad[i].wpath) + 1, wchar_t);
    wcscpy(r->wpath, kcs_bad[i].wpath);
    r->isdir = kcs_bad[i].isdir;
    r->folder = dupstr(kcs_bad[i].folder);
    /* prefilled with the real name, a file's ending off - a twin with the
     * session name it decodes to, the name to change */
    base = wcsrchr(r->wpath, L'\\');
    base = base ? base + 1 : r->wpath;
    init = snewn(wcslen(base) + 1, wchar_t);
    wcscpy(init, base);
    if (kcs_bad[i].twin) {
        char *stem = dupstr(kcs_bad[i].shown), *dec;
        ksp_strip_suffix(stem, kitty_session_suffix());
        dec = ksp_component_unmunge(stem);
        sfree(stem);
        sfree(init);
        init = kcs_acp_to_w(dec);
        sfree(dec);
    } else if (!r->isdir) {
        wchar_t *wsuf = kcs_acp_to_w(kitty_session_suffix());
        size_t il = wcslen(init);
        sl = wcslen(wsuf);
        if (sl && il > sl && !_wcsicmp(init + il - sl, wsuf))
            init[il - sl] = L'\0';
        sfree(wsuf);
    }
    r->box = NULL;
    if (!(r->box = kitty_ask_text(kitty_cfg_modal_owner(),
                        r->isdir ? KT_SP_BAD_RENAME_FOLDER_CAP : KT_SP_BAD_RENAME_CAP,
                        kcs_bad[i].twin ? KT_SP_TWIN_RENAME_PROMPT :
                        KT_SP_BAD_RENAME_PROMPT, init, kcs_bad_rename_done, r))) {
        sfree(r->wpath);
        sfree(r->folder);
        sfree(r);
    }
    sfree(init);
}

static void kcs_bad_explorer(int i)
{
    wchar_t *args;
    if (i < 0 || i >= kcs_nbad)
        return;
    args = snewn(wcslen(kcs_bad[i].wpath) + 16, wchar_t);
    wcscpy(args, L"/select,\"");
    wcscat(args, kcs_bad[i].wpath);
    wcscat(args, L"\"");
    ShellExecuteW(NULL, L"open", L"explorer.exe", args, NULL, SW_SHOWNORMAL);
    sfree(args);
}

enum { KCS_M_LOAD = 1, KCS_M_OPEN, KCS_M_RENAME, KCS_M_DELETE, KCS_M_EXPLORER };

/* The answer to "Delete the session ...?": the delete the Delete button
 * does, by name (the row may have moved while the box stood). */
static void kcs_delete_session_answer(int yes, void *ctx)
{
    char *name = (char *)ctx;
    struct sessionsaver_data *ssd = session_filter_ssd;
    /* the backup, before the delete - or no delete */
    if (yes && ssd && kcs_dlg && ssd->listbox &&
        kitty_backup_before(kitty_cfg_modal_owner(), 0)) {
        kitty_session_order_forget(name);   /* its place in the manual order */
        del_settings(name);
        get_sesslist(&ssd->sesslist, false);
        get_sesslist(&ssd->sesslist, true);
        kitty_session_folder_cache_clear();
        dlg_refresh(ssd->listbox, kcs_dlg);
        kitty_notify_launcher_sessions_changed();
    }
    sfree(name);
}

/* [ConfigBox] confirmdelete (Application > Config Window > Session Panel):
 * a confirmation before a session is deleted - yes unless kitty.ini holds
 * no. Read at
 * every use, so a change counts in every open box. */
int kitty_cfg_confirm_delete(void)
{
    char buf[16] = "";
    ReadParameterN(KI_SECTION_CONFIGBOX, KI_CONFIGBOX_CONFIRMDELETE, buf, sizeof(buf));
    return stricmp(buf, "no") != 0;
}

/* The ONE way the list deletes a session - the Delete button, the Delete menu
 * item and the Del key all come here. Row id 0, "Default Settings", cannot go
 * and is offered to be hidden; nothing marked beeps; a session needs a confirmation
 * (unless confirmdelete=no), then backed up, then deleted
 * (kcs_delete_session_answer). */
static void kcs_delete_session(struct sessionsaver_data *ssd, dlgparam *dlg,
                               int id)
{
    char *name, *q;
    if (id == 0) {
        sessionsaver_offer_hide_default(ssd, dlg);
        return;
    }
    if (id < 0 || id >= ssd->sesslist.nsessions) {
        dlg_beep(dlg);
        return;
    }
    name = dupstr(ssd->sesslist.sessions[id]);
    if (!kitty_cfg_confirm_delete()) {
        kcs_delete_session_answer(1, name);
        return;
    }
    q = dupprintf(kitty_delete_reaches_old_copy(name) ? KT_SP_DEL_SESSION_OLD_Q
                                                      : KT_SP_DEL_SESSION_Q, name);
    if (!kitty_confirm_modeless_words(kitty_cfg_modal_owner(), KT_CAP_KITTYPP,
                                      q, NULL, KT_SP_MENU_DELETE,
                                      KT_SP_DEL_SESSION_CANCEL,
                                      kcs_delete_session_answer, name))
        sfree(name);
    sfree(q);
}

/* The folder a row stands for, copied (the rows are rebuilt by what the
 * action does), or NULL for "..", a session or a red row. */
static char *kcs_row_folder(struct sessionsaver_data *ssd, int id)
{
    const char *f;
    if (id >= 0 || id == KITTY_ROW_PARENT || kcs_bad_index(id) >= 0)
        return NULL;
    f = kitty_folder_for_row_id(ssd, id);
    return f ? dupstr(f) : NULL;
}

static void kcs_row_action(struct sessionsaver_data *ssd, int row, int id,
                           int cmd)
{
    dlgparam *dlg = kcs_dlg;
    int bad = kcs_bad_index(id);
    char *folder;
    if (!dlg || !ssd || !ssd->listbox || ssd->midsession)
        return;
    if (row >= 0)
        dlg_listbox_select(ssd->listbox, dlg, row);
    if ((cmd == KCS_M_RENAME || cmd == KCS_M_DELETE) && GetReadOnlyFlag()) {
        dlg_beep(dlg);                  /* readonly=yes: F2 and Del too */
        return;
    }
    switch (cmd) {
      case KCS_M_LOAD:
        if (id >= 0 && ssd->loadbutton)
            sessionsaver_handler(ssd->loadbutton, dlg, kcs_conf, EVENT_ACTION);
        break;
      case KCS_M_OPEN:
        sessionsaver_enter_selected_folder(ssd, dlg);
        break;
      case KCS_M_RENAME:
        if (bad >= 0) {
            kcs_bad_rename(bad);
        } else if (id > 0) {            /* not Default Settings */
            kitty_sessorg_rename(kitty_cfg_modal_owner(), 0,
                                 ssd->sesslist.sessions[id]);
        } else if ((folder = kcs_row_folder(ssd, id)) != NULL) {
            kitty_sessorg_rename(kitty_cfg_modal_owner(), 1, folder);
            sfree(folder);
        } else {
            dlg_beep(dlg);
        }
        break;
      case KCS_M_DELETE:
        if ((id == 0 && ssd->delbutton) ||
            (id > 0 && id < ssd->sesslist.nsessions)) {
            /* the Delete button's path: Default Settings offered to be
             * hidden, a session confirmed, backed up, deleted */
            kcs_delete_session(ssd, dlg, id);
        } else if ((folder = kcs_row_folder(ssd, id)) != NULL) {
            /* as the Del folder button does: the backup first, or no delete */
            if (kitty_backup_before(kitty_cfg_modal_owner(), 0))
                kitty_sessorg_delete_any_folder(kitty_cfg_modal_owner(), folder,
                                                kcs_delete_folder_done, NULL);
            sfree(folder);
        } else {
            dlg_beep(dlg);
        }
        break;
      case KCS_M_EXPLORER:
        kcs_bad_explorer(bad);
        break;
    }
}

static void kcs_row_menu(dlgcontrol *ctrl, int row, int id, int x, int y)
{
    struct sessionsaver_data *ssd = (struct sessionsaver_data *)ctrl->context.p;
    HMENU m;
    int cmd;
    /* readonly=yes: Rename and Delete write the store - greyed */
    UINT ro = GetReadOnlyFlag() ? MF_GRAYED : 0;
    if (!ssd || ssd->midsession || !kcs_dlg)
        return;
    m = CreatePopupMenu();
    if (!m)
        return;
    if (kcs_bad_index(id) >= 0) {
        AppendMenuA(m, MF_STRING, KCS_M_EXPLORER, KT_SP_MENU_EXPLORER);
        AppendMenuA(m, MF_STRING | ro, KCS_M_RENAME, KT_SP_MENU_RENAME);
    } else if (id == KITTY_ROW_PARENT) {
        AppendMenuA(m, MF_STRING, KCS_M_OPEN, KT_SP_MENU_OPEN);
    } else if (id < 0) {
        AppendMenuA(m, MF_STRING, KCS_M_OPEN, KT_SP_MENU_OPEN);
        AppendMenuA(m, MF_STRING | ro, KCS_M_RENAME, KT_SP_MENU_RENAME);
        AppendMenuA(m, MF_STRING | ro, KCS_M_DELETE, KT_SP_MENU_DELETE);
    } else {
        AppendMenuA(m, MF_STRING, KCS_M_LOAD, KT_SP_MENU_LOAD);
        AppendMenuA(m, MF_STRING | (id == 0 ? MF_GRAYED : ro), KCS_M_RENAME,
                    KT_SP_MENU_RENAME);
        AppendMenuA(m, MF_STRING | ro, KCS_M_DELETE, KT_SP_MENU_DELETE);
    }
    cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
                         x, y, 0, kitty_cfg_modal_owner(), NULL);
    DestroyMenu(m);
    if (cmd)
        kcs_row_action(ssd, row, id, cmd);
}

/* Backspace = ".." (folder rows, not at the root); F2 = Rename...; Del =
 * Delete, for the selected row. */
static bool kcs_row_key(dlgcontrol *ctrl, int vk)
{
    struct sessionsaver_data *ssd = (struct sessionsaver_data *)ctrl->context.p;
    dlgparam *dlg = kcs_dlg;
    int row, id;
    if (!ssd || ssd->midsession || !dlg)
        return false;
    if (vk == VK_BACK) {
        char *up;
        if (!kitty_folder_rows_active(ssd) || kitty_at_root_level())
            return false;
        up = kitty_folder_parent(CurrentFolder);
        sessionsaver_switch_folder(ssd, dlg, up);
        sfree(up);
        return true;
    }
    if (vk != VK_F2 && vk != VK_DELETE)
        return false;
    if (GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_MENU) < 0 ||
        GetKeyState(VK_SHIFT) < 0)
        return false;
    row = dlg_listbox_index(ssd->listbox, dlg);
    if (row < 0)
        return false;
    id = dlg_listbox_getid(ssd->listbox, dlg, row);
    if (vk == VK_DELETE && (kcs_bad_index(id) >= 0 || id == KITTY_ROW_PARENT))
        return false;                   /* nothing to delete there */
    if (vk == VK_F2 && id == KITTY_ROW_PARENT)
        return false;
    kcs_row_action(ssd, row, id, vk == VK_F2 ? KCS_M_RENAME : KCS_M_DELETE);
    return true;
}

/*
 * KiTTY (hknet/KiTTY#55): which session a Save writes.
 *
 * A session's identity is its folder path plus its name, so a name typed while
 * standing in "Linux\web" saves "Linux\web\<name>" - in classic mode the
 * folder combo is where you stand, with folder rows the level shown. A full
 * path typed into the box is taken as it is. Two things keep their old
 * behaviour on purpose: a session that already exists under its BARE name
 * (filed by its Folder value only, not yet arranged) is saved in place - its
 * folder is still the Folder value, as before - and Default Settings is
 * never filed. Mid-session the running session's own name is the target.
 *
 * A session loaded from one folder and saved while standing in another is
 * MOVED there, as Save has always re-filed it; under the path model that is a
 * rename (*move_from is set to the loaded name, the return is where it goes).
 */
static char *sessionsaver_save_target(struct sessionsaver_data *ssd,
                                      bool isdef, char **move_from)
{
    const char *name = ssd->savedsession;
    const char *cur = kitty_at_root_level() ? NULL : CurrentFolder;
    *move_from = NULL;
    if (isdef || !name || !name[0] || ssd->midsession ||
        !kitty_folders_available(ssd))
        return dupstr(name ? name : "");
    if (strchr(name, '\\')) {
        if (ssd->loaded_from && !strcmp(ssd->loaded_from, name) &&
            ssd->folder_at_load &&
            !kitty_folder_same(ssd->folder_at_load, cur)) {
            *move_from = dupstr(name);
            return cur ? dupprintf("%s\\%s", cur, ksp_leaf(name))
                       : dupstr(ksp_leaf(name));
        }
        return dupstr(name);
    }
    if (kitty_own_session_exists(name) || !cur)
        return dupstr(name);
    return dupprintf("%s\\%s", cur, name);
}

/* KiTTY (hknet/KiTTY#101): Enter presses the default button - Open, or Start
 * with [ConfigBox] dblclick=start. Both buttons handle Enter the same way
 * before they launch anything: a tag typed in Session > Startup's "New tag:"
 * is added, a highlighted folder row is entered, a live search loads its
 * match (a second Enter launches it). Returns true when Enter was one of
 * these. `btn` is the button pressed. */
static bool sessionsaver_enter_first(struct sessionsaver_data *ssd,
                                     dlgcontrol *btn, dlgparam *dlg,
                                     Conf *conf)
{
    dlgcontrol *last = dlg_last_focused(btn, dlg);

    /* Enter only: an access key (Alt+O, Alt+A), a click or Enter on the
     * button itself is a plain button press. */
    if (dlg_is_focused(btn, dlg) || GetKeyState(VK_RETURN) >= 0)
        return false;
    if (kitty_tags_enter(btn, dlg, conf))
        return true;
    if (ssd->midsession)
        return false;
    /* Enter with a folder row highlighted steps into it, exactly as a
     * double-click does - before the search branch, so that Enter in the
     * name box reaches a folder the filter has narrowed to. */
    if (last == ssd->listbox && sessionsaver_enter_selected_folder(ssd, dlg))
        return true;
    if ((last == ssd->editbox || last == ssd->listbox) &&
        ssd->searchfilter && ssd->searchfilter[0]) {
        if (load_selected_session(ssd, dlg, conf, NULL))
            dlg_set_focus(ssd->editbox, dlg);
        else
            dlg_beep(dlg);
        return true;
    }
    return false;
}

/* Open or Start as the default button, per [ConfigBox] dblclick (Enter and
 * the marked border follow the double-click action). */
void kitty_session_sync_default_button(dlgparam *dlg)
{
    struct sessionsaver_data *ssd = session_filter_ssd;

    if (!ssd || ssd->midsession || !ssd->startbutton)
        return;
    if (GetDblClickFlag() == 1)
        kitty_dlg_set_default_button(dlg, ssd->startbutton, ssd->okbutton);
    else
        kitty_dlg_set_default_button(dlg, ssd->okbutton, ssd->startbutton);
}

static void sessionsaver_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                 void *data, int event)
{
    Conf *conf = (Conf *)data;
    struct sessionsaver_data *ssd =
        (struct sessionsaver_data *)ctrl->context.p;

    /* KiTTY (hknet/KiTTY#55): what the Organize window and the modeless
     * boxes refresh through (kitty_config_session_store_changed). */
    if (ssd && ssd == session_filter_ssd) {
        kcs_dlg = dlg;
        kcs_conf = conf;
    }

    /* KiTTY (hknet/KiTTY#55): Organize... opens the Organize window. */
    if (ssd && ssd->organizebutton && ctrl == ssd->organizebutton) {
        if (event == EVENT_ACTION)
            kitty_sessorg_open(kitty_cfg_modal_owner());
        return;
    }

    if (event == EVENT_REFRESH) {
        /* readonly=yes: Delete, New folder (Rename, root label) and Del
         * folder write the store - greyed, re-applied on every refresh */
        if (ctrl == ssd->delbutton || ctrl == ssd->createbutton ||
            ctrl == ssd->delfolderbutton)
            kitty_cfg_ro_control(ctrl, dlg, event);
        /* KiTTY (hknet/KiTTY#55): the one-time Arrange offer, once the box
         * is up (a timer: this refresh runs while the window is still being
         * built). Checked once per process until it has been made, then
         * never again for this store; never mid-session. */
        if (ctrl == ssd->listbox && !ssd->midsession) {
            static int arrange_checked = 0;
            if (!arrange_checked) {
                arrange_checked = 1;
                /* first the endings (a rename changes the names Arrange
                 * would plan with), then Arrange */
                if (kitty_sp_endings_changed())
                    SetTimer(NULL, 0, 250, kcs_endings_timer);
                if (kitty_sessorg_arrange_pending())
                    SetTimer(NULL, 0, 400, kcs_arrange_timer);
            }
        }
        if (ctrl == ssd->editbox) {
            /*
             * KiTTY: mid-session, start with THIS session's name in the box.
             *
             * Change Settings exists to adjust the session you are in, so the
             * name you almost always want is the one you are already running -
             * and leaving the field blank meant retyping it to save a tweak,
             * which is both a nuisance and a chance to mistype it over some
             * other session.
             *
             * Only when the session HAS a name: CONF_sessionname is empty for a
             * typed-in host and for Default Settings, and prefilling either would
             * invent a save target the user never chose.
             *
             * Done here rather than at panel-build time because setup_config_box()
             * has no Conf to read; this is the first place the name is available.
             */
            /* No longer midsession-only: the STARTUP box can hold a loaded
             * session too - the hotkey-conflict balloon opens it that way,
             * and loadlastsession does at every start. The session label
             * reads CONF_sessionname and showed "loaded" while this box sat
             * empty and Save escalated to an overwrite warning about the
             * very session in force - two truths at once. One source:
             * the box shows the loaded name, the
             * list highlight follows it (the listbox refresh selects by
             * this field), and Save-back-to-it stops warning because
             * loaded_from now equals the box. */
            /* Save as New Session... (kitty_savenew_box): the field holds
             * the new name instead, and nothing counts as loaded, so a Save
             * onto a name that exists prompts first. Taken once. */
            if (!ssd->savedsession[0] && kitty_cfgbox_prefill_name) {
                sfree(ssd->savedsession);
                ssd->savedsession = kitty_cfgbox_prefill_name;
                kitty_cfgbox_prefill_name = NULL;
            }
            if (!ssd->savedsession[0]) {
                const char *sn = conf_get_str(conf, CONF_sessionname);
                if (sn && *sn) {
                    sfree(ssd->savedsession);
                    ssd->savedsession = dupstr(sn);
                    /* Loaded at startup (-cfgloaded, Manage Sessions'
                     * Edit..., "Load last used Session"): counted as Load,
                     * so Save writes it back without the overwrite
                     * question. The folder in view counts as the load
                     * folder, as after Load: Save keeps the session's own
                     * folder unless the view is changed first. */
                    if (kitty_cfgbox_loaded_deliberate && !ssd->loaded_from) {
                        ssd->loaded_from = dupstr(sn);
                        if (kitty_folders_available(ssd) && !ssd->folder_at_load)
                            ssd->folder_at_load = dupstr(
                                !CurrentFolder[0] ? "Default" : CurrentFolder);
                    }
                    /* Mid-session: the running session counts as loaded, as
                     * the save guard seeds it at Save ("Save Session") */
                    if (ssd->midsession && !ssd->loaded_from)
                        ssd->loaded_from = dupstr(sn);
                }
            }
            ssd->suppress_edit_valchange++;
            dlg_editbox_set(ctrl, dlg, ssd->savedsession);
            /* A session deep in folders is "Linux\web\eu\srv01": the field
             * shows the END of what was put in it, where the name is. Not
             * while it has the focus - there the text may be selected to be
             * typed over, and moving the caret would drop the selection. */
            if (!dlg_is_focused(ctrl, dlg))
                dlg_editbox_show_end(ctrl, dlg);
            if (ssd->listbox && !ssd->midsession)
                dlg_editbox_set_updown_target(ctrl, ssd->listbox, dlg);
            ssd->suppress_edit_valchange--;
            if (!ssd->initial_focus_set && !ssd->midsession) {
                ssd->initial_focus_set = 1;
                /* Quick connect (hknet/KiTTY#23): the box has come up on
                 * Default Settings and the first thing wanted is a host, not a
                 * session name. dlg_set_focus_later() selects the box's
                 * contents, so a host left over from last time is replaced by
                 * typing and kept by pressing Enter. */
                dlg_set_focus_later((GetQuickConnectMode() &&
                                     quickconnect_target(conf)) ?
                                    quickconnect_target(conf) : ctrl, dlg);
                /* ...and show it in the title bar, for the box that comes UP in
                 * quick connect. The Load path marks it when the mode changes
                 * later; this is the one case that happens before any Load. */
                kitty_dlg_mark_quickconnect(dlg, GetQuickConnectMode());
            }
            /* Re-applied on every refresh, not just when the text changes: a
             * panel switch rebuilds the controls, and an EnableWindow() made
             * before that would be lost. */
            sessionsaver_update_save_button(ssd, dlg);
        } else if (ctrl == ssd->listbox) {
            int i;
            /*
             * KiTTY: mid-session the list opens on the RUNNING SESSION'S OWN
             * folder, not on the ambient browse state.
             *
             * CurrentFolder is otherwise seeded from the persisted LastFolder,
             * which holds whatever was last browsed - possibly in an earlier
             * run - so Change Settings showed a folder that had nothing to do
             * with the session being changed. The folder comes from STORAGE for
             * the same reason the save does: the running Conf was filled at
             * launch and is stale if the session has been moved from another
             * window. CONF_folder is the fallback for a session that is not in
             * the store at all.
             *
             * Once per dialog: the user may still change folder with the combo
             * where there is one, and re-seeding on every refresh would undo
             * that. LastFolder is deliberately NOT written - a settings dialog
             * should not decide where the next config box opens.
             */
            if (ssd->midsession && !ssd->midsession_level_set) {
                const char *sn = conf_get_str(conf, CONF_sessionname);
                const char *cf = conf_get_str(conf, CONF_folder);
                char *fld = (sn && *sn) ? kitty_read_session_folder(sn) : NULL;
                const char *lvl = (fld && *fld) ? fld :
                                  ((cf && *cf) ? cf : "Default");
                kitty_set_current_folder(lvl);
                sfree(fld);
                ssd->midsession_level_set = 1;
            }
            if (ssd->editbox && !ssd->midsession)
                dlg_editbox_set_updown_target(ssd->editbox, ctrl, dlg);
            dlg_update_start(ctrl, dlg);
            dlg_listbox_clear(ctrl, dlg);
            /* the last session in full (NULL = none) */
            char *lastsess = kitty_get_last_session_dup();
            const char *filter = ssd->searchfilter ? ssd->searchfilter : "";
            bool searching = (filter[0] != '\0');
            int havelast = lastsess != NULL;
            int selpos = -1, lbpos = 0;
            /* Folder navigation: the rows of the current level go in first, and
             * the sessions follow. They are ordinary rows - selectable, reached
             * with the arrow keys, activated with Enter - not chrome. */
            kitty_rebuild_folder_rows(ssd, filter);
            sessionsaver_add_nav_rows(ctrl, dlg, ssd);
            lbpos = kitty_nav_row_count(ssd);
            int firstsession = -1;
            /* Rows in the order of the name they show, not of the stored
             * identity (kitty_session_row_order). */
            int *roworder = kitty_session_row_order(ssd);
            for (int pass = 2; pass >= 1; pass--) {
            for (int k = 0; k < ssd->sesslist.nsessions; k++) {
                int smatch;
                i = roworder[k];
                /* KiTTY [ConfigBox] defaultsettings=no, or =root below the top
                 * level: hide "Default Settings" from the saved-session list.
                 * It still exists as the new-session template (loaded by
                 * name). Row IDs are session indices, not positions, so
                 * skipping it here keeps the selection mapping correct. */
                if (!kitty_default_row_shown() &&
                    !strcmp(ssd->sesslist.sessions[i], KITTY_DEFAULT_SESSION))
                    continue;
                /* KiTTY folder filter: show only the sessions of the level
                 * being displayed, always keeping entry 0 ("Default Settings").
                 * What "this level" means differs between the classic combo and
                 * folder navigation - kitty_session_on_level knows, and
                 * sessionsaver_folder_visible_position calls the same function so
                 * the two can never disagree. */
                if (!kitty_session_on_level(ssd, i))
                    continue;
                smatch = sessionsaver_filter_match(ssd->sesslist.sessions[i], filter);
                if (searching && smatch != pass)
                    continue;
                sessionsaver_add_session_row(ctrl, dlg, ssd, i, searching);
                if (firstsession < 0)
                    firstsession = lbpos;
                /* Which row to auto-select: while searching, the exact typed
                 * name; otherwise the session currently in the name box (what
                 * the user last loaded/selected THIS dialog), falling back to
                 * the registry-remembered last session only while the box is
                 * still empty (i.e. at dialog open, matching the startup
                 * auto-load). Previously this always chose the remembered
                 * session, so a listbox refresh (e.g. returning from another
                 * panel) yanked the highlight off "Default Settings" back to
                 * the previously loaded session. */
                if ((searching ? !strcmp(ssd->sesslist.sessions[i], ssd->savedsession) :
                     (ssd->savedsession[0] ?
                      !strcmp(ssd->sesslist.sessions[i], ssd->savedsession) :
                      (havelast && !strcmp(ssd->sesslist.sessions[i], lastsess)))) &&
                    selpos < 0)
                    selpos = lbpos;
                lbpos++;
            }
            if (!searching)
                break;
            }
            sfree(roworder);
            sfree(lastsess);
            /* the session files no session name can reach, last and in red
             * (looked for again on each refresh; not while searching) */
            if (!searching && !ssd->midsession) {
                kcs_bad_reload();
                kcs_add_bad_rows(ctrl, dlg, ssd);
            }
            dlg_update_done(ctrl, dlg);
            /* KiTTY: auto-select the best visible match (chosen above):
             * typed match while searching, else the current name-box session,
             * else the remembered last session; default to row 0.
             *
             * With folder rows present, row 0 is a NAVIGATION row, and the
             * default has to skip past them to the first session: Enter on the
             * highlighted row loads it, so highlighting ".." or a folder would
             * turn that keystroke into "go somewhere else" - the one thing the
             * user did not type for. Falling back to row 0 is still right when
             * the level holds no sessions at all, because then the only row
             * there is the way out. */
            if (selpos < 0 && kitty_folder_rows_active(ssd) && firstsession >= 0)
                selpos = firstsession;
            if (selpos < 0 && lbpos > 0)
                selpos = 0;
            if (selpos >= 0) {
                ssd->suppress_list_selchange++;
                dlg_listbox_select(ctrl, dlg, selpos);
                ssd->suppress_list_selchange--;
            }
            /* A rebuilt list forgets that a folder row was picked, so the button
             * goes back to "Save". The selection above is made with the change
             * event suppressed, so nothing else would clear it - and a stale
             * "Rename" pointing at a folder the user can no longer see is
             * exactly the silent-mode failure this design avoids. Clicking the
             * row again arms it, deliberately. */
            sessionsaver_end_folder_rename(ssd, dlg);
        }
        else if (ssd->folderlist && ctrl == ssd->folderlist) {
            /* Row 0 is the synthetic create row (id -1, never looked up); the
             * real folders follow, so a folder's row is its position + 1. */
            int i, sel = -1, pos = 1;
            char *rootlabel = kitty_root_folder_label_dup();
            dlg_update_start(ctrl, dlg);
            dlg_listbox_clear(ctrl, dlg);
            if (ssd->createbutton)      /* creating needs the button to exist */
                dlg_listbox_addwithid(ctrl, dlg, KITTY_NEW_FOLDER_ITEM, -1);
            else
                pos = 0;
            /* In tree order (kitty_folder_order_cmp): FolderList itself is
             * in the order the folders were made, which put work\customer
             * between Demo and Demo\test. A row is found by its text, never
             * by its place, so the order is the display's alone. */
            int nf = 0, *order;
            for (i = 0; FolderList && FolderList[i] != NULL; i++)
                nf++;
            order = snewn(nf ? nf : 1, int);
            for (i = 0; i < nf; i++)
                order[i] = i;
            qsort(order, nf, sizeof(int), kitty_folder_order_cmp);
            for (int k = 0; k < nf; k++) {
                i = order[k];
                if (FolderList[i][0]) {
                    const char *disp = !strcmp(FolderList[i], "Default") ?
                        rootlabel : FolderList[i];
                    dlg_listbox_addwithid(ctrl, dlg, disp, i);
                    if (!strcmp(FolderList[i], CurrentFolder)) sel = pos;
                    pos++;
                }
            }
            sfree(order);
            dlg_update_done(ctrl, dlg);
            sfree(rootlabel);
            /* Selecting a row writes it into the edit half, which fires a
             * re-entrant VALCHANGE; suppress it so a refresh never looks like
             * the user typing.
             *
             * A typed-but-not-yet-applied name SURVIVES the refresh. Losing
             * focus fires CBN_KILLFOCUS -> EVENT_REFRESH (windows/controls.c),
             * so re-selecting the row here would wipe what the user typed while
             * ssd->newfolder still held it - the button would then act on a
             * name no longer visible anywhere, which is exactly the confusion
             * this rework removes. Keep text and pending state in agreement. */
            ssd->suppress_folder_valchange++;
            if (ssd->newfolder && ssd->newfolder[0])
                dlg_editbox_set(ctrl, dlg, ssd->newfolder);
            else if (ssd->folder_new_selected && ssd->createbutton)
                dlg_listbox_select(ctrl, dlg, 0);   /* stay on the create row */
            else if (sel >= 0)
                dlg_listbox_select(ctrl, dlg, sel);
            ssd->suppress_folder_valchange--;
            sessionsaver_update_folder_button(ssd, dlg);
        }
        else if (ssd->commentbox && ctrl == ssd->commentbox) {
            update_comment_display(ssd, dlg);
        }
        /* "Save Session": its own refresh plus every list refresh (a
         * folder change in view rebuilds the list) */
        if (ctrl == ssd->savesessbutton || ctrl == ssd->listbox)
            sessionsaver_update_savesess_button(ssd, dlg);
    } else if (event == EVENT_VALCHANGE) {
        int top, bottom, halfway, i;
        if (ctrl == ssd->editbox) {
            sfree(ssd->savedsession);
            ssd->savedsession = dlg_editbox_get(ctrl, dlg);
            /* Every keystroke: emptying the box must grey Save immediately, and
             * this runs before the early returns further down. */
            sessionsaver_update_save_button(ssd, dlg);
            /*
             * While a folder row is selected the box holds that folder's NEW
             * NAME, so typing must not also run the live search: the search
             * rebuilds the list, and a rebuild drops the selection - which
             * disarmed the rename halfway through typing it. The button then
             * showed "Save" again and the click created a SESSION named after the
             * folder. Filtering is meaningless here anyway; picking any other
             * row ends the rename and restores it.
             */
            if (ssd->selected_folder && !ssd->suppress_edit_valchange)
                return;
            if (!ssd->suppress_edit_valchange && GetSessionFilterFlag()) {
                /* [ConfigBox] filter=no keeps searchfilter empty, so typing
                 * a name never narrows the saved-sessions list. */
                sfree(ssd->searchfilter);
                ssd->searchfilter = dupstr(ssd->savedsession);
                /* An emptied box does NOT end the Ctrl+G search any more:
                 * deleting a mistyped letter (or the whole word) to correct it
                 * is part of the same search, and with the box empty the level
                 * list and "search everywhere" show the same rows anyway. The
                 * search ends when the level changes or when focus comes back
                 * after leaving the box - kitty_config_ctrl_focus_gained(). */
                dlg_refresh(ssd->listbox, dlg);
                if (ssd->commentbox)
                    dlg_refresh(ssd->commentbox, dlg);
                return;
            }
            /* We put this text in the box ourselves (a click on the list, or a
             * refresh) - the user did not type it, so the type-ahead search
             * below must not move their selection. Without this, clicking a
             * row fired EN_CHANGE synchronously and the search dragged the
             * highlight straight off the row that was just clicked. */
            if (ssd->suppress_edit_valchange)
                return;
            /* The search below is a binary chop, so it needs a SORTED list -
             * but "Default Settings" is forced to index 0 and does not sort
             * with the rest ('D' comes after every digit). Any name starting
             * with a digit therefore steered the chop left every time, landing
             * on 0, and the guard further down turned that into 1: with
             * IP-address session names, every click selected the FIRST stored
             * session. Chop over the sorted part only. */
            bottom = -1;
            if (ssd->sesslist.nsessions > 1 &&
                !strcmp(ssd->sesslist.sessions[0], KITTY_DEFAULT_SESSION) &&
                strcmp(ssd->savedsession, KITTY_DEFAULT_SESSION) != 0)
                bottom = 0;
            top = ssd->sesslist.nsessions;
            while (top-bottom > 1) {
                halfway = (top+bottom)/2;
                i = strcmp(ssd->savedsession, ssd->sesslist.sessions[halfway]);
                if (i <= 0 ) {
                    top = halfway;
                } else {
                    bottom = halfway;
                }
            }
            if (top == ssd->sesslist.nsessions) {
                top -= 1;
            }
            /* KiTTY: "Default Settings" is forced to index 0, so a real
             * session name that sorts before it lands the binary search on 0.
             * Move the highlight to the first real stored session instead. */
            if (top == 0 && ssd->sesslist.nsessions > 1 &&
                !strcmp(ssd->sesslist.sessions[0], KITTY_DEFAULT_SESSION) &&
                ssd->savedsession[0] &&
                strcmp(ssd->savedsession, KITTY_DEFAULT_SESSION) != 0)
                top = 1;
            /* `top` is a session INDEX from the binary search; the listbox wants a
             * VISIBLE ROW, which differs once a folder filter or defaultsettings=no
             * hides rows. Convert it (was the off-by-one that jumped the highlight
             * one row down per click when Default Settings is hidden). */
            { int row = sessionsaver_folder_visible_position(ssd, top);
              dlg_listbox_select(ssd->listbox, dlg, row >= 0 ? row : top); }
        }
        else if (ssd->folderlist && ctrl == ssd->folderlist) {
            char *text;
            if (ssd->suppress_folder_valchange)
                return;              /* our own dlg_listbox_select/editbox_set */
            text = dlg_editbox_get(ctrl, dlg);
            if (ssd->createbutton && !strcmp(text, KITTY_NEW_FOLDER_ITEM)) {
                /* The synthetic create row: select its label so the first
                 * keystroke replaces it. Nothing pending until then - the
                 * label itself is never treated as a folder name. */
                ssd->folder_new_selected = 1;
                sfree(ssd->newfolder);
                ssd->newfolder = dupstr("");
                ssd->suppress_folder_valchange++;
                kitty_dlg_combobox_select_all(ctrl, dlg);
                ssd->suppress_folder_valchange--;
            } else {
                /* Compare against what the combo currently DISPLAYS, exactly:
                 * anything else - including a change of case only - is a name
                 * the user wants to act on, not the selection they already had.
                 */
                bool root_sel = (!CurrentFolder[0] ||
                                 !strcmp(CurrentFolder, "Default"));
                char *rootlabel = kitty_root_folder_label_dup();
                const char *curdisp;
                int idx;
                curdisp = root_sel ? rootlabel : CurrentFolder;
                idx = strcmp(text, curdisp) ?
                    sessionsaver_folder_index_for_text(text, !root_sel) : -2;
                sfree(rootlabel);
                if (idx >= 0 && !strcmp(FolderList[idx], CurrentFolder))
                    idx = -1;    /* a different spelling of what is selected is
                                  * a rename of it, not a re-selection of it */
                if (idx == -2) {
                    /* Unchanged. Clear any pending name: this used to be left
                     * set, so text that was typed and then reverted (e.g. the
                     * combo restoring the selection on focus change) was still
                     * acted on by the button, under a name no longer visible
                     * anywhere. */
                    ssd->folder_new_selected = 0;
                    sfree(ssd->newfolder);
                    ssd->newfolder = dupstr("");
                } else if (idx >= 0) {
                    sessionsaver_switch_folder(ssd, dlg, FolderList[idx]);
                    ssd->folder_new_selected = 0;
                    sfree(ssd->newfolder);
                    ssd->newfolder = dupstr("");
                } else {
                    sfree(ssd->newfolder);
                    ssd->newfolder = dupstr(text);
                }
            }
            sessionsaver_update_folder_button(ssd, dlg);   /* recomputes first */
            sfree(text);
        }
    } else if (event == EVENT_SELCHANGE && ctrl == ssd->listbox) {
        /* KiTTY: single-clicking a saved session copies its name into the
         * "Saved Sessions" edit box, so Save/Load act on it without retyping
         * (e.g. selecting "Default Settings" lets you re-save it directly).
         * Also refreshes the read-only comment display. */
        int i = sessionsaver_selected_session_index(ssd, dlg);
        /*
         * KiTTY: selecting a FOLDER row puts its name in the box and turns Save
         * into Rename. Type a new name, press it, and the folder is renamed.
         *
         * Derived from the selection rather than armed by it: clicking a
         * session, stepping into a folder, searching, creating or deleting one
         * all move or rebuild the selection, and each of those either lands
         * here again or clears this in the list's refresh. An "armed" flag
         * would need every one of those exits handled by hand, and the failure
         * mode - Save silently meaning Rename - is the one worth engineering
         * out rather than remembering.
         */
        if (!ssd->suppress_list_selchange && kitty_folder_rows_active(ssd)) {
            const char *fld = NULL;
            int row = dlg_listbox_index(ssd->listbox, dlg);
            if (row >= 0) {
                int id = dlg_listbox_getid(ssd->listbox, dlg, row);
                /* ".." is a folder row too, but it refers to the level
                 * above rather than a folder anyone can rename. */
                if (id < 0 && id != KITTY_ROW_PARENT)
                    fld = kitty_folder_for_row_id(ssd, id);
            }
            sfree(ssd->selected_folder);
            ssd->selected_folder = fld ? dupstr(fld) : NULL;
            if (!fld) {
                /* Moving to a session row ends any rename. Drop the marker
                 * here rather than leaving it: a folder and a session may share
                 * a name ("tests/" and "tests" are different things and both
                 * show at the root), and a stale marker would then match the
                 * session name the user has just deliberately chosen - and take
                 * it back out of the box on the next rebuild. */
                sfree(ssd->folder_text_in_box);
                ssd->folder_text_in_box = NULL;
            }
            if (ssd->selected_folder) {
                /* The folder's own name, as the row shows it; a plain name
                 * typed over it renames the folder where it is (see
                 * sessionsaver_rename_folder). */
                sfree(ssd->savedsession);
                ssd->savedsession = dupstr(ksp_leaf(ssd->selected_folder));
                /* Remember what we put there, so it can be taken back out if
                 * the rename ends without the user having edited it. */
                sfree(ssd->folder_text_in_box);
                ssd->folder_text_in_box = dupstr(ksp_leaf(ssd->selected_folder));
                sfree(ssd->searchfilter);
                ssd->searchfilter = dupstr("");
                dlg_refresh(ssd->editbox, dlg);
            }
            sessionsaver_update_save_button(ssd, dlg);
        }
        if (!ssd->suppress_list_selchange && i >= 0 && i < ssd->sesslist.nsessions) {
            if (ssd->searchfilter && ssd->searchfilter[0]) {
                /* In live-search mode, arrowing through the filtered list must
                 * not overwrite the user's search text or collapse the filter.
                 * Load/Enter makes the highlighted result the saved-session
                 * edit value explicitly. */
            } else {
                sfree(ssd->savedsession);
                ssd->savedsession = dupstr(ssd->sesslist.sessions[i]);
                sfree(ssd->searchfilter);
                ssd->searchfilter = dupstr("");
                dlg_refresh(ssd->editbox, dlg);
            }
        }
        if (ssd->commentbox)
            update_comment_display(ssd, dlg);
    } else if (event == EVENT_ACTION) {
        bool mbl = false;
        /* KiTTY folder navigation: a double-click on a folder row STEPS INTO
         * it - it does not load anything, so the name box, the loaded session
         * and the Save target are all left alone. Handled before the load path
         * below rather than inside it, because "activate this row" means two
         * different things now and only the id shows which. */
        if (!ssd->midsession && ctrl == ssd->listbox &&
            sessionsaver_enter_selected_folder(ssd, dlg))
            return;
        if (!ssd->midsession &&
            (ctrl == ssd->listbox ||
             (ssd->loadbutton && ctrl == ssd->loadbutton))) {
            /*
             * The user has double-clicked a session, or hit Load.
             * We must load the selected session, and then
             * terminate the configuration dialog _if_ there was a
             * double-click on the list box _and_ that session
             * contains a hostname.
             */
            if (load_selected_session(ssd, dlg, conf, &mbl) &&
                (mbl && ctrl == ssd->listbox && conf_launchable(conf))) {
                /* [ConfigBox] dblclick=start: double-click acts like the Start
                 * button - launch in a new window, keep the config box open.
                 * Default (open) falls through to stock behaviour. */
                if (GetDblClickFlag() == 1) {
                    RunConfig(conf);
                    return;
                }
                dlg_end(dlg, 1);       /* it's all over, and succeeded */
            }
        } else if (ctrl == ssd->savebutton ||
                   (ssd->savesessbutton && ctrl == ssd->savesessbutton)) {
            bool isdef;
            /* "Save Session": the Save below, for the loaded session only */
            if (ctrl == ssd->savesessbutton &&
                !sessionsaver_quicksave_ok(ssd, dlg))
                return;
            if (kitty_cfg_ro_control(ctrl, dlg, event))
                return;                 /* readonly=yes: greyed */
            /* KiTTY: with a folder row selected this button is "Rename" and
             * acts on the folder, not on a session. Checked before anything
             * reads savedsession as a save target - it holds the FOLDER name
             * here, and saving a session under it would be the accident this
             * whole route has to avoid. */
            if (ssd->selected_folder) {
                char *oldname = dupstr(ssd->selected_folder);
                bool done = sessionsaver_rename_folder(ssd, dlg, conf, oldname,
                                                       ssd->savedsession);
                sfree(oldname);
                if (done) {
                    /* The list was rebuilt under us, which cleared the
                     * selection: the button is "Save" again and the box holds
                     * the new name, ready to be picked afresh. */
                    sfree(ssd->savedsession);
                    ssd->savedsession = dupstr("");
                    dlg_refresh(ssd->editbox, dlg);
                    sessionsaver_update_save_button(ssd, dlg);
                }
                return;
            }
            isdef = !strcmp(ssd->savedsession, KITTY_DEFAULT_SESSION);
            /* An EMPTY name box means the target is being taken from whichever
             * row happens to be highlighted, and the user was never shown it:
             * clicking a row copies its name INTO the box, so an empty box means
             * no row was clicked in this dialog - the highlight is the one this
             * box restored by itself. Reported live: a fresh box with settings
             * typed into it, Save, and those settings landed in the last-used
             * session with no prompt at all. Force the confirmation for this
             * path whatever else reports it as safe. */
            bool target_from_highlight = !ssd->savedsession[0];
            if (!ssd->savedsession[0]) {
                /* The VISIBLE row index is not the index into sesslist: a folder
                 * filter or a search filter shows a subset, and the id attached
                 * to each row is what maps back. Without the mapping, saving
                 * with an empty name box while a folder was selected picked
                 * whatever sat at that position in the UNFILTERED list - so the
                 * overwrite warning showed a session the user could not see, and
                 * agreeing to it would have written over that one. The delete
                 * path has always mapped; this one did not. */
                int i = sessionsaver_selected_session_index(ssd, dlg);
                if (i < 0 || i >= ssd->sesslist.nsessions) {
                    dlg_beep(dlg);
                    return;
                }
                isdef = !strcmp(ssd->sesslist.sessions[i], KITTY_DEFAULT_SESSION);
                sfree(ssd->savedsession);
                ssd->savedsession = dupstr(isdef ? "" :
                                           ssd->sesslist.sessions[i]);
            }
            {
                /* Which folder does this save file the session under?
                 *
                 * The folder combo is the list filter, so it must NOT quietly
                 * re-file a session just because of what was being viewed:
                 * loading a session from one folder while looking at another
                 * and pressing Save used to move it. It is however the only
                 * way to move a session between folders, so a selection the
                 * user CHANGED after loading still counts as "put it there".
                 *
                 * "Default Settings" is never filed anywhere: the filter shows
                 * it under every folder, so a stored folder on it is invisible
                 * yet still feeds the folder-list rebuild, which resurrects
                 * deleted and renamed folders. Normalising it here also clears
                 * any such value left by earlier versions. */
                /*
                 * KiTTY: mid-session, Save never re-files.
                 *
                 * CurrentFolder is the ambient BROWSE state, seeded from the
                 * persisted LastFolder whenever a config box is built, so
                 * mid-session it holds whatever folder was last browsed - quite
                 * possibly in an earlier run - and never the session's own.
                 * Treating that as a choice moved sessions silently: start one
                 * from a shortcut, change a setting, Save, and it was re-filed
                 * into an unrelated folder; Ctrl+G re-filed it to the root,
                 * because searching sets CurrentFolder.
                 *
                 * So mid-session the folder comes from STORAGE, read here at
                 * save time. Not from the running Conf: that was filled at
                 * launch and goes stale the moment the session is moved from
                 * another window, and writing it back would silently undo the
                 * move. A name that does not exist yet has no stored folder and
                 * keeps the running session's, so a copy lands beside the
                 * session it was copied from.
                 *
                 * Moving a session stays the startup config box's job, where the
                 * folder is on screen and choosing it is an act of its own.
                 */
                if (ssd->midsession) {
                    if (isdef) {
                        conf_set_str(conf, CONF_folder, "Default");
                    } else if (ssd->savedsession[0]) {
                        char *stored =
                            kitty_read_session_folder(ssd->savedsession);
                        if (stored && *stored)
                            conf_set_str(conf, CONF_folder, stored);
                        sfree(stored);
                    }
                } else if (kitty_folders_available(ssd)) {
                    const char *cur = !CurrentFolder[0] ? "Default" : CurrentFolder;
                    if (isdef)
                        conf_set_str(conf, CONF_folder, "Default");
                    else if (!ssd->folder_at_load ||
                             strcmp(cur, ssd->folder_at_load))
                        conf_set_str(conf, CONF_folder, cur);
                    /* else: keep the folder the session was loaded with */
                }
                /*
                 * KiTTY (hknet/KiTTY#55): the identity the save writes - see
                 * sessionsaver_save_target. A path's folder is the session's
                 * folder, so the Folder value is set to match it. A loaded
                 * session saved at another level is moved there first, with
                 * its password, jump list, launcher entries and the jump-host
                 * references to it; a name taken there stops the save.
                 */
                {
                    char *move_from = NULL;
                    char *target = sessionsaver_save_target(ssd, isdef,
                                                            &move_from);
                    if (move_from) {
                        strbuf *rw = strbuf_new(), *cl = strbuf_new();
                        char *err = NULL;
                        int r;
                        /* the backup before the move; none and not chosen
                         * to go on without: neither move nor save */
                        if (!kitty_backup_before(kitty_cfg_modal_owner(), 1)) {
                            char *msg = kitty_backup_not_done();
                            kcs_tell(msg);
                            sfree(msg);
                            strbuf_free(rw);
                            strbuf_free(cl);
                            sfree(move_from);
                            sfree(target);
                            return;
                        }
                        r = kitty_session_rename(move_from, target, rw, cl, &err);
                        if (r != KITTY_SESSRENAME_OK) {
                            char *rootlabel = kitty_root_folder_label_dup(), *msg,
                                 *fld = ksp_folder_of(target);
                            msg = (r == KITTY_SESSRENAME_CLASH) ?
                                dupprintf(KT_SP_MOVE_CLASH, fld ? fld : rootlabel,
                                          cl->s) :
                                dupstr(err ? err : KT_MSG_UNKNOWN_ERROR);
                            kcs_tell(msg);
                            sfree(msg);
                            sfree(rootlabel);
                            sfree(fld);
                            sfree(err);
                            strbuf_free(rw);
                            strbuf_free(cl);
                            sfree(move_from);
                            sfree(target);
                            return;
                        }
                        if (rw->len) {
                            char *msg = dupprintf(KT_SP_JUMP_REWRITTEN, rw->s);
                            kcs_tell(msg);
                            sfree(msg);
                        }
                        strbuf_free(rw);
                        strbuf_free(cl);
                        sfree(move_from);
                        /* What is in the box IS the moved session now. */
                        sfree(ssd->loaded_from);
                        ssd->loaded_from = dupstr(target);
                        kitty_notify_launcher_sessions_changed();
                    }
                    if (!isdef && target[0] && !ssd->midsession) {
                        char *fld = ksp_folder_of(target);
                        if (fld)
                            conf_set_str(conf, CONF_folder, fld);
                        else if (strchr(ssd->savedsession, '\\') ||
                                 !kitty_own_session_exists(target))
                            conf_set_str(conf, CONF_folder, "Default");
                        sfree(fld);
                    }
                    sfree(ssd->savedsession);
                    ssd->savedsession = target;
                }
                /*
                 * KiTTY: confirm before REPLACING a session you never loaded.
                 *
                 * The accident this stops, reported with an exact repro: load
                 * and start session A, then single-click session B in the list
                 * and press Save. Clicking a name only copies the NAME into the
                 * edit box - it does not load that session - so Save writes A's
                 * entire configuration over B. Host, port, protocol, everything,
                 * with no prompt and nothing on screen to show it happened. Stock
                 * PuTTY has always behaved this way; it is still somebody's whole
                 * session gone, and the person it happened to could not tell what
                 * they had done wrong.
                 *
                 * Shown only when BOTH hold: the target already exists, and it is
                 * not what was loaded into this box. So "load it, change it, save
                 * it" never sees this, nor does saving under a new name, nor two
                 * saves in a row. Default Settings is exempt - a freshly opened
                 * box has loaded nothing, and prompting there would nag the one
                 * save people make most deliberately.
                 */
                /*
                 * Mid-session (Change Settings) the box was never "Loaded" from
                 * the list - the settings came from the RUNNING SESSION - so
                 * loaded_from is NULL and the guard below would warn about
                 * saving your own session back over itself. That is the most
                 * ordinary thing to do mid-session, and a warning there is
                 * worse than no warning at all: it makes a safe action look
                 * destructive. Seed it from the session's own name instead.
                 */
                /* Only MID-SESSION, which is the case this seeding is for. A
                 * fresh box counts a session as loaded only when the startup
                 * marked it so (kitty_cfgbox_loaded_deliberate: the name field
                 * shows it). CONF_sessionname alone is no load. */
                if (ssd->midsession && !ssd->loaded_from) {
                    const char *sn = conf_get_str(conf, CONF_sessionname);
                    if (sn && *sn)
                        ssd->loaded_from = dupstr(sn);
                }
                if (!isdef && ssd->savedsession[0] &&
                    (target_from_highlight ||
                     !ssd->loaded_from ||
                     strcmp(ssd->loaded_from, ssd->savedsession) != 0)) {
                    /*
                     * The PRIMARY store only. open_settings_r() walks the
                     * precedence chain (ours, then the old 9bis KiTTY hive,
                     * then stock PuTTY), so a name that was free in the list
                     * - foreign sessions hidden - still answered "exists" for
                     * a session living only in an old store, and the box
                     * threatened to replace something Save never touches.
                     */
                    if (kitty_own_session_exists(ssd->savedsession)) {
                        char *q = target_from_highlight ? dupprintf(
                            KT_CFG_OVERWRITE_HIGHLIGHT_Q,
                            ssd->savedsession) : dupprintf(
                            KT_CFG_OVERWRITE_UNLOADED_Q,
                            ssd->savedsession);
                        bool go = kitty_dlg_confirm(
                            dlg, KT_CAP_OVERWRITE_SESSION, q);
                        sfree(q);
                        if (!go)
                            return;
                    } else if (!kitty_root_is_putty() &&
                               kitty_get_show_foreign_sessions()) {
                        /*
                         * Only an old store has the name, and that store is
                         * shown in the list: the new session is saved beside
                         * the old one and hides it from now on (loading is
                         * first-hive-wins). Not a replace - the prompt
                         * states what happens. With foreign sessions hidden
                         * the old one is not on screen, so no prompt.
                         */
                        const char *where = NULL;
                        settings_r *f = kitty_open_settings_r_hive(
                            ssd->savedsession, KSEC_HIVE_OLDKITTY);
                        if (f) {
                            where = KT_CFG_HIDE_FOREIGN_OLDKITTY;
                        } else {
                            f = kitty_open_settings_r_hive(
                                ssd->savedsession, KSEC_HIVE_PUTTY);
                            if (f)
                                where = KT_CFG_HIDE_FOREIGN_PUTTY;
                        }
                        if (f) {
                            close_settings_r(f);
                            char *q = dupprintf(KT_CFG_HIDE_FOREIGN_Q,
                                                ssd->savedsession, where);
                            bool go = kitty_dlg_confirm(
                                dlg, KT_CAP_HIDE_FOREIGN_SESSION, q);
                            sfree(q);
                            if (!go)
                                return;
                        }
                    }
                }
#ifdef MOD_LAUNCHER
                /* A launcher hotkey is a machine-wide claim, so saving one is
                 * where a conflict is CREATED - and where it must be reported.
                 * Two cases, decided against the store before the write:
                 * over the slot limit, the hotkey is disabled and the rest of
                 * the save goes through (silently keeping a hotkey that can
                 * never register would be worse); merely duplicated, the save
                 * is untouched and a warning after it lists the other holders
                 * (the box may hold settings mid-edit - do not rewrite them). */
                unsigned int hk_mods = 0, hk_vk = 0;
                int hk_warn = 0;
                if (ssd->savedsession[0] &&
                    conf_get_bool(conf, CONF_launcher_global_hotkey_enabled) &&
                    kitty_parse_hotkey_spec(
                        conf_get_str(conf, CONF_launcher_global_hotkey),
                        &hk_mods, &hk_vk)) {
                    if (kitty_hotkey_enabled_count(ssd->savedsession) >=
                        KITTY_LAUNCHER_HOTKEY_MAX) {
                        char m[300];
                        snprintf(m, sizeof(m),
                                 KT_CFG_HOTKEY_SLOTS_FULL,
                                 KITTY_LAUNCHER_HOTKEY_MAX);
                        MessageBox(GetActiveWindow(), m,
                                   KT_CAP_LAUNCHER_HOTKEY,
                                   MB_OK | MB_ICONWARNING);
                        conf_set_bool(conf,
                                      CONF_launcher_global_hotkey_enabled,
                                      false);
                        dlg_refresh(NULL, dlg);
                    } else {
                        hk_warn = 1;
                    }
                }
#endif
                /* Back up the store before OVERWRITING a saved session, so its
                 * previous contents stay recoverable. Blocking on purpose - an
                 * async snapshot could land after the write. Skipped when the
                 * name does not exist yet: a new session overwrites nothing, so
                 * there is nothing to preserve, and the routine snapshot after
                 * the save records the addition anyway. An empty name means
                 * Default Settings, which does exist and is worth preserving.
                 * No backup and not chosen to go on without one: no save -
                 * the stop takes the save's own error path below. */
                int backup_ok = 1;
                /* hknet/KiTTY#61: a locked session is refused here, before
                 * a backup is taken for a save that will not happen */
                char *locked = kitty_session_locked_msg(ssd->savedsession);
                if (!locked) {
                    settings_r *existing = open_settings_r(ssd->savedsession);
                    if (existing) {
                        close_settings_r(existing);
                        backup_ok = kitty_backup_before(kitty_cfg_modal_owner(), 1);
                    }
                }
                { extern void kitty_mpw_user_action_begin(void); kitty_mpw_user_action_begin(); }
                char *errmsg = locked ? locked
                             : backup_ok ? save_settings(ssd->savedsession, conf)
                                         : kitty_backup_not_done();
                { extern void kitty_mpw_user_action_end(void); kitty_mpw_user_action_end(); }
                if (errmsg) {
                    /* KiTTY: modeless, like every box of this window's flow -
                     * the save clash and the name-on-disk clash of the folder
                     * store (hknet/KiTTY#55, #56) arrive here. */
                    kcs_tell(errmsg);
                    sfree(errmsg);
                } else {
                    /* KiTTY: a Save under a NEW name is a copy, and the
                     * loaded session's remembered positions - every monitor
                     * layout's entry - are copied too, so the copy opens where
                     * its original does. */
                    if (ssd->savedsession[0] && ssd->loaded_from &&
                        strcmp(ssd->loaded_from, ssd->savedsession) != 0)
                        kitty_winpos_session_copy(ssd->loaded_from, ssd->savedsession);
                    /* What is in the box now IS this session, so a second Save
                     * in a row must not prompt to overwrite it again. */
                    if (ssd->savedsession[0]) {
                        sfree(ssd->loaded_from);
                        ssd->loaded_from = dupstr(ssd->savedsession);
                    }
                    /* A window with no saved session belongs to this one now
                     * - at once, Cancel or not, as the store already holds
                     * it; the box's copy follows, so OK keeps it. A window
                     * that has a session keeps it: the Save was a copy. */
                    if (ssd->midsession && !isdef && ssd->savedsession[0] &&
                        kitty_window_adopt_session(ssd->savedsession))
                        conf_set_str(conf, CONF_sessionname, ssd->savedsession);
                    /* KiTTY: Top/Left and Columns/Rows edit this session's
                     * remembered entry for the current monitor layout, so a
                     * Save writes it back too, after the copy, so what the
                     * panel shows wins for this layout (a named session only;
                     * Default Settings has no entry of its own). */
                    kitty_winpos_save_from_conf(ssd->savedsession, conf);
                    /* Make a running KiTTY Launcher refresh its saved-session
                     * list and re-register per-session global hotkeys. This is a
                     * best-effort broadcast; if no launcher is running, nothing
                     * happens and the next launcher start reads the new settings. */
                    kitty_notify_launcher_sessions_changed();
#ifdef MOD_LAUNCHER
                    /* Warn AFTER the save (the save itself is fine and kept)
                     * when other saved sessions hold this same hotkey. */
                    if (hk_warn) {
                        char hk_others[512];
                        if (kitty_hotkey_conflict_scan(hk_mods, hk_vk,
                                                       ssd->savedsession,
                                                       hk_others,
                                                       sizeof(hk_others)) > 0) {
                            char *m = dupprintf(
                                KT_CFG_HOTKEY_ALSO_ASSIGNED,
                                conf_get_str(conf, CONF_launcher_global_hotkey),
                                hk_others);
                            MessageBox(GetActiveWindow(), m,
                                       KT_CAP_LAUNCHER_HOTKEY,
                                       MB_OK | MB_ICONWARNING);
                            sfree(m);
                        }
                    }
#endif
                }
            }
            get_sesslist(&ssd->sesslist, false);
            get_sesslist(&ssd->sesslist, true);
            kitty_session_folder_cache_clear();
            dlg_refresh(ssd->editbox, dlg);
            /* KiTTY: remember the just-saved session so the listbox refresh
             * auto-selects it (with the correct visible index, even when a
             * folder filter is active). Skip the default settings pseudo-session. */
            if (ssd->savedsession && ssd->savedsession[0] &&
                strcmp(ssd->savedsession, KITTY_DEFAULT_SESSION) != 0)
                kitty_set_last_session(ssd->savedsession);
            dlg_refresh(ssd->listbox, dlg);
            /* KiTTY: the read-only comment display reads the comment back from
             * the STORE, so editing the comment on the Comment panel and saving
             * left it showing the previous text - the box looked as though the
             * edit had not been saved. The store has just been written, so
             * re-read it here. */
            if (ssd->commentbox)
                update_comment_display(ssd, dlg);
        } else if (!ssd->midsession &&
                   ssd->delbutton && ctrl == ssd->delbutton) {
            int i = dlg_listbox_index(ssd->listbox, dlg);
            if (kitty_cfg_ro_control(ctrl, dlg, event))
                return;                 /* readonly=yes: greyed */
            if (i >= 0) i = dlg_listbox_getid(ssd->listbox, dlg, i);
            /* KiTTY: the one delete path (kcs_delete_session). "Default
             * Settings" is the template every new session starts from, so it
             * cannot be deleted - but silently beeping looks like a broken
             * button: it is offered to be hidden instead. */
            kcs_delete_session(ssd, dlg, i);
        } else if (!ssd->midsession &&
                   ssd->createbutton && ctrl == ssd->createbutton) {
            /* Dual-purpose button - its label always shows which one applies
             * (sessionsaver_update_folder_button). The name comes from the
             * folder combo's edit half, never from the Saved Sessions field
             * (which holds the session name). */
            /*
             * KiTTY folder navigation: there IS no combo, so the name comes
             * from the session-name box - the third meaning that field gets
             * back once the combo is gone. Typing a name and pressing this
             * button makes what the user wants plain enough; an earlier
             * version made the first click "arm" the field and the second
             * create, which guarded against creating a folder out of a live
             * search filter and cost a hidden mode on every single use to do it.
             * The text that is there is the name.
             */
            if (kitty_cfg_ro_control(ctrl, dlg, event))
                return;                 /* readonly=yes: greyed */
            if (kitty_folder_rows_on()) {
                sessionsaver_create_named_folder(ssd, dlg);
                return;
            }
            if (!ssd->newfolder || !ssd->newfolder[0]) {
                dlg_beep(dlg);
            } else if (ssd->folder_action == KITTY_FOLDER_ACTION_RELABEL) {
                /* Rename the ROOT LIST'S LABEL only. Display-only: the stored
                 * folder key stays "Default", so nothing that filters on it
                 * changes. Not run through CleanFolderName - it is never used
                 * as a folder name, let alone a directory name. */
                char *label = dupstr(ssd->newfolder);   /* in full */
                if (!stricmp(label, KITTY_ROOT_FOLDER_LABEL_DEFAULT) ||
                    !stricmp(label, "All sessions") ||
                    !stricmp(label, "root")) {
                    /* Typing the built-in name back RESTORES the default label.
                     * Without this the reserved-name check below would make the
                     * default the one name you could never return to once you
                     * had renamed it. Stored empty = "use the default". */
                    char reset[1] = "";
                    WriteParameter(INIT_SECTION, KI_ROOTFOLDERLABEL, reset);
                    sfree(ssd->newfolder);
                    ssd->newfolder = dupstr("");
                    dlg_refresh(ssd->folderlist, dlg);
                } else if (!stricmp(label, "Default") ||
                           !stricmp(label, KITTY_NEW_FOLDER_ITEM)) {
                    /* NOT the full reserved-name check: that one also refuses
                     * the current label, which would block re-casing it
                     * ("Alle Sessions" -> "alle sessions"). */
                    dlg_error_msg(dlg, KT_CFG_FOLDER_NAME_RESERVED);
                } else if (sessionsaver_folder_exists(label)) {
                    dlg_error_msg(dlg, KT_CFG_FOLDER_EXISTS);
                } else {
                    WriteParameter(INIT_SECTION, KI_ROOTFOLDERLABEL, label);
                    sfree(ssd->newfolder);
                    ssd->newfolder = dupstr("");
                    dlg_refresh(ssd->folderlist, dlg);
                }
                sfree(label);
            } else if (ssd->folder_action == KITTY_FOLDER_ACTION_RENAME) {
                /* The combo renames the folder currently being browsed. */
                (void)sessionsaver_rename_folder(ssd, dlg, conf, CurrentFolder,
                                                 ssd->newfolder);
            } else {
                /* Create. StringList_Add dedupes internally. The name in
                 * full. */
                char *folder = dupstr(ssd->newfolder);
                CleanFolderName(folder);
                if (!folder[0]) {
                    dlg_beep(dlg);
                } else if (kitty_folder_name_reserved(folder)) {
                    dlg_error_msg(dlg, KT_CFG_FOLDER_NAME_RESERVED_ROOT);
                } else if (kcs_folder_blocked(folder)) {
                    /* KiTTY (hknet/KiTTY#55): a session file of that name
                     * is in the way on disk (no suffix); reported, not done. */
                } else {
                    InitFolderList();
                    StringList_Add(&FolderList, folder);
                    SaveFolderList();
                    kitty_set_current_folder(folder);
                    kitty_set_last_folder(CurrentFolder);
                    /* The new folder is now the SELECTION, not a pending
                     * create: clear the pending name so the refresh below
                     * selects its row instead of restoring typed text, and so
                     * a second click can't act on it again. */
                    sfree(ssd->newfolder);
                    ssd->newfolder = dupstr("");
                    ssd->folder_new_selected = 0;
                    ssd->folder_action = KITTY_FOLDER_ACTION_NEW;
                    dlg_refresh(ssd->folderlist, dlg);
                    dlg_refresh(ssd->listbox, dlg);
                }
            }
        } else if (!ssd->midsession &&
                   ssd->delfolderbutton && ctrl == ssd->delfolderbutton) {
            /* Delete the currently selected folder. */
            /* Back up before the rest of the chain is even evaluated: its
             * conditions have side effects - the member-count branch already
             * rewrites the sessions' Folder values - so a backup taken later
             * would miss exactly the state worth keeping. It therefore also
             * runs when the delete is declined, which is a cheap price. Only
             * the root check comes first: it changes nothing. No backup, and
             * not chosen to go on without one: nothing is touched. */
            if (kitty_cfg_ro_control(ctrl, dlg, event)) {
                /* readonly=yes: greyed */
            } else if (!CurrentFolder[0] || !strcmp(CurrentFolder, "Default")) {
                kitty_root_folder_cannot_delete(dlg);
            } else if (!kitty_backup_before(kitty_cfg_modal_owner(), 0)) {
                /* the stop has been reported */
            } else if (sessionsaver_folder_member_count(ssd) > 0) {
                /* KiTTY (hknet/KiTTY#55): a question in a modeless box that
                 * also offers where the sessions go (the root preselected); the
                 * box moves them, drops the folder and calls back. */
                kitty_sessorg_delete_folder(kitty_cfg_modal_owner(), CurrentFolder,
                                            kcs_delete_folder_done, NULL);
            } else if (/* No members, but "Default Settings" may still carry
                        * this folder - invisible in the UI, yet enough to
                        * rebuild the folder straight back. Clear it. */
                       sessionsaver_move_folder_sessions(ssd, dlg,
                                                         CurrentFolder,
                                                         "Default") < 0) {
                /* Declined, or the rewrite failed - either way the folder
                 * keeps something pointing at it and must NOT be dropped from
                 * the list: a folder is not a container, so InitFolderList()
                 * would rebuild it from those "Folder" values and the delete
                 * would only look like it worked. */
            } else {
                /* KiTTY (hknet/KiTTY#55): with its subfolders, which were
                 * emptied with it; the view steps up to the folder above. */
                char *up = kitty_folder_parent(CurrentFolder);
                kitty_folderlist_move_subtree(CurrentFolder, NULL);
                InitFolderList();
                kitty_set_current_folder(up);
                sfree(up);
                kitty_set_last_folder(CurrentFolder);
                sfree(ssd->savedsession);
                ssd->savedsession = dupstr("");
                dlg_refresh(ssd->editbox, dlg);
                dlg_refresh(ssd->folderlist, dlg);
                dlg_refresh(ssd->listbox, dlg);
                /* Its sessions moved to the root list: a running launcher
                 * still shows them in the folder's submenu until notified. */
                kitty_notify_launcher_sessions_changed();
            }
        } else if (ctrl == ssd->okbutton) {
            /* a tag, a folder row, a live search: see the function */
            if (sessionsaver_enter_first(ssd, ctrl, dlg, conf))
                return;
            if (!ssd->midsession &&
                (dlg_last_focused(ctrl, dlg) == ssd->editbox ||
                 dlg_last_focused(ctrl, dlg) == ssd->listbox)) {
                /* Open, from a click on the button, Tab + Space, or Enter
                 * while Open is the default button ([ConfigBox]
                 * dblclick=open): the resolved target opens in THIS window
                 * and the config box closes. Enter from the name box or the
                 * list ran Start here (hknet/KiTTY#101): Start is the default
                 * button with dblclick=start. */
                if (!sessionsaver_resolve_launch_target(ssd, dlg, conf,
                                                        ctrl))
                    return;
                if (conf_launchable(conf))
                    dlg_end(dlg, 1);
                else
                    dlg_beep(dlg);
                return;
            }
            if (ssd->midsession) {
                /* In a mid-session Change Settings, Apply is always OK -
                 * KiTTY: unless the session's check answers No (window.c,
                 * weakcrypto=refuse): the box stays open, nothing
                 * applied. */
                if (kitty_reconf_apply_check &&
                    !kitty_reconf_apply_check(conf))
                    return;
                dlg_end(dlg, 1);
                return;
            }
            /*
             * Annoying special case. If the `Open' button is
             * pressed while no host name is currently set, _and_
             * the session list previously had the focus, _and_
             * there was a session selected in that which had a
             * valid host name in it, then load it and go.
             */
            if (dlg_last_focused(ctrl, dlg) == ssd->listbox &&
                !conf_launchable(conf) &&
                kitty_dlg_on_screen(ssd->listbox, dlg)) {
                Conf *conf2 = conf_new();
                bool mbl = false;
                if (!load_selected_session(ssd, dlg, conf2, &mbl)) {
                    dlg_beep(dlg);
                    conf_free(conf2);
                    return;
                }
                /* If at this point we have a valid session, go! */
                if (mbl && conf_launchable(conf2)) {
                    conf_copy_into(conf, conf2);
                    dlg_end(dlg, 1);
                } else
                    dlg_beep(dlg);

                conf_free(conf2);
                return;
            }

            /*
             * Otherwise, do the normal thing: if we have a valid
             * session, get going.
             */
            if (conf_launchable(conf)) {
                dlg_end(dlg, 1);
            } else
                dlg_beep(dlg);
        } else if (ctrl == ssd->cancelbutton) {
            dlg_end(dlg, 0);
        }
        else if (ssd->startbutton && ctrl == ssd->startbutton) {
            /* Launch in a new window; keep box open. Shares the launch-intent
             * rule with the Open button: a highlighted search match or a
             * just-selected list row is loaded first, anything else starts
             * the current settings as they are. Also Enter while Start is
             * the default button ([ConfigBox] dblclick=start), with the
             * same Enter handling as Open first. */
            if (sessionsaver_enter_first(ssd, ctrl, dlg, conf))
                return;
            if (!sessionsaver_resolve_launch_target(ssd, dlg, conf, ctrl))
                return;
            if (conf_launchable(conf))
                RunConfig(conf);
            else
                dlg_beep(dlg);
        }
    }
}

/* ==== Buttons that jump to an Application panel ========================= */

/* KiTTY: the CA editor is a panel of the Application tab now (Security >
 * Certificate Authorities) - CAs are stored once per user, not per session -
 * so the button on the session's Host keys panel JUMPS there instead of
 * opening upstream's pop-up. */
static void host_ca_jump_handler(dlgcontrol *ctrl, dlgparam *dp,
                                 void *data, int event)
{
    if (event == EVENT_ACTION)
        kitty_cfg_goto_panel("Application/Security/Certificate Authorities");
}

/* KiTTY: a session panel's "open the application setting" button. Several
 * per-session panels have a counterpart under KiTTY++ Settings (the WinSCP
 * and FileZilla executable paths, the file-copy helper, the broadcast master
 * switch and group key); the button jumps to the panel whose path is in
 * ctrl->context.p. */
static void kitty_global_jump_handler(dlgcontrol *ctrl, dlgparam *dp,
                                      void *data, int event)
{
    if (event == EVENT_ACTION)
        kitty_cfg_goto_panel((const char *)ctrl->context.p);
}

/* ---- Window > Title & Icon: the combine hint ------------------------------- */

/* "No Host-Title: ..." while a combination is chosen and remote title
 * changing is off (Terminal > Features); blank otherwise. Built with " ",
 * so it holds one line. Refreshed when the panel shows and when the radios
 * change. */
static void kitty_title_combine_hint_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                             void *data, int event)
{
    Conf *conf = (Conf *)data;
    int mode;
    if (event != EVENT_REFRESH || !kitty_dlg_ctrl_hwnd(dlg, ctrl))
        return;
    mode = conf_get_int(conf, CONF_win_title_combine);
    dlg_label_change(ctrl, dlg,
                     ((mode == 1 || mode == 2) &&
                      conf_get_bool(conf, CONF_no_remote_wintitle)) ?
                     KT_TITLE_COMBINE_NO_HOST : " ");
}

static void kitty_xfer_protocol_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                        void *data, int event);

/* ---- Connection > SSH > Host keys: "Scan this host" ------------------------ */

/*
 * A secondary box (windows/dialog.c, kitty_cfg_show_aux_box) that queries the
 * session's host for every key type it has - one hidden klink per type in the
 * background, as Verify does - and lets the user take the answers into the
 * store: Accept stores a new key, or replaces a differing one after a second
 * question that shows both fingerprints; Decline leaves the store as it is
 * and, on a MISMATCH, offers to delete the stored key so the next connection
 * prompts afresh. Nothing is written without a click.
 */
struct hks_row {
    const char *keytype;            /* the store's id */
    char *type_display;
    int bits;
    char *sha256, *md5, *key;       /* presented */
    char *status;                   /* scanning / stored / new / MISMATCH / not offered / unreachable / ... */
    char *error;
    char *stored_sha256;            /* what the store holds, for the MISMATCH question; "" when nothing */
};

struct hks_data {
    char *host; int port;
    dlgcontrol *listbox, *detail, *banner, *accept, *decline, *closebtn;
    struct hks_row *rows; int nrows;
    struct kitty_hkv_run *run;
    LONG *shown_state;
    UINT_PTR timer;
    dlgparam *dlg;
    bool changed;                   /* the store was written or a key deleted */
    Conf *conf;                     /* the session, for Pin (manual host keys) */
    int pinned;                     /* fingerprints added to the session by Pin */
};
static struct hks_data *hks_active;     /* the one box at a time */
static dlgcontrol *kitty_kex_list;   /* Connection > SSH > Kex: the panel's fill control */
static dlgcontrol *kitty_tty_list;   /* Connection > SSH > TTY: the panel's fill control */
static dlgcontrol *kitty_tunnels_list;   /* Connection > SSH > Tunnels: the panel's fill control */
static dlgcontrol *kitty_manual_hk_list;/* the panel's manual-host-key list, refreshed after a Pin */

static void hks_row_set_status(struct hks_row *r, const char *status)
{
    sfree(r->status);
    r->status = dupstr(status);
}

static char *hk_pin_full(const char *pin, char **type);
static bool hk_pin_matches(const struct kitty_hostkey_entry *e,
                           const char *pin, const char *pinfp);

/* The presented key is one of the session's pins */
static bool hks_row_pinned(const struct hks_data *d, const struct hks_row *r)
{
    struct kitty_hostkey_entry e;
    const char *pin;
    bool pinned = false;
    if (!d->conf || !r->sha256 || !r->sha256[0])
        return false;
    memset(&e, 0, sizeof(e));
    e.sha256 = r->sha256;
    e.md5 = r->md5;
    for (int k = 0; !pinned && (pin = conf_get_str_nthstrkey(
                                    d->conf, CONF_ssh_manual_hostkeys,
                                    k)) != NULL; k++) {
        char *type, *fp = hk_pin_full(pin, &type);
        pinned = hk_pin_matches(&e, pin, fp);
        sfree(type);
        sfree(fp);
    }
    return pinned;
}

/* The Status column: "stored, pinned", "pinned, not stored", the scan's
 * status otherwise. ", weak": every signature of the key type below
 * "warn below here" in the session's host key list. Caller frees. */
static char *hks_status_text(const struct hks_data *d, const struct hks_row *r)
{
    const char *st = r->status;
    bool weak;
    if (!strcmp(st, KT_HKS_STATUS_SCANNING) || !strcmp(st, "unreachable"))
        return dupstr(st);
    if (hks_row_pinned(d, r)) {
        if (!strcmp(st, "stored")) st = KT_HKS_STATUS_STORED_PINNED;
        else if (!strcmp(st, "new")) st = KT_HKS_STATUS_PINNED_NOT_STORED;
    }
    weak = d->conf && kitty_hktype_weak(d->conf, r->keytype);
    return dupprintf("%s%s", st, weak ? KT_HKS_STATUS_WEAK : "");
}

static char *hks_row_text(const struct hks_data *d, const struct hks_row *r)
{
    const char *sha = r->sha256 && r->sha256[0] ? r->sha256 : "-";
    char bits[16], *status, *row;
    if (!strncmp(sha, "SHA256:", 7)) sha += 7;
    if (r->bits) sprintf(bits, "%d", r->bits); else strcpy(bits, "-");
    status = hks_status_text(d, r);
    row = dupprintf("%s\t%s\t%s\t%s", kitty_hostkey_type_name(r->keytype),
                    bits, sha, status);
    sfree(status);
    return row;
}

static void hks_fill(struct hks_data *d, dlgparam *dlg)
{
    int i;
    dlg_update_start(d->listbox, dlg);
    dlg_listbox_clear(d->listbox, dlg);
    dlg_listbox_addwithid(d->listbox, dlg, KT_HKS_COL_HEAD, -1);
    for (i = 0; i < d->nrows; i++) {
        char *row = hks_row_text(d, &d->rows[i]);
        dlg_listbox_addwithid(d->listbox, dlg, row, i);
        sfree(row);
    }
    dlg_update_done(d->listbox, dlg);
}

static void hks_update_row(struct hks_data *d, int idx)
{
    HWND h = kitty_dlg_ctrl_hwnd(d->dlg, d->listbox);
    int n, r;
    if (!h || idx < 0 || idx >= d->nrows) return;
    n = (int)SendMessage(h, LB_GETCOUNT, 0, 0);
    for (r = 1; r < n; r++) {
        if ((int)SendMessage(h, LB_GETITEMDATA, r, 0) == idx) {
            char *row = hks_row_text(d, &d->rows[idx]);
            bool sel = SendMessage(h, LB_GETSEL, r, 0) > 0;
            SendMessage(h, WM_SETREDRAW, FALSE, 0);
            SendMessage(h, LB_DELETESTRING, r, 0);
            SendMessage(h, LB_INSERTSTRING, r, (LPARAM)row);
            SendMessage(h, LB_SETITEMDATA, r, idx);
            if (sel) SendMessage(h, LB_SETSEL, TRUE, r);
            SendMessage(h, WM_SETREDRAW, TRUE, 0);
            InvalidateRect(h, NULL, TRUE);
            sfree(row);
            break;
        }
    }
}

static int hks_selected(struct hks_data *d, dlgparam *dlg)
{
    int i;
    for (i = 1; i <= d->nrows; i++)
        if (dlg_listbox_issel(d->listbox, dlg, i)) {
            int id = dlg_listbox_getid(d->listbox, dlg, i);
            if (id >= 0 && id < d->nrows) return id;
        }
    return -1;
}

/* All selected rows, in list order; how many. */
static int hks_selected_all(struct hks_data *d, dlgparam *dlg, int *idx, int max)
{
    int i, n = 0;
    for (i = 1; i <= d->nrows && n < max; i++)
        if (dlg_listbox_issel(d->listbox, dlg, i)) {
            int id = dlg_listbox_getid(d->listbox, dlg, i);
            if (id >= 0 && id < d->nrows) idx[n++] = id;
        }
    return n;
}

static void hks_show_detail(struct hks_data *d, dlgparam *dlg, int idx)
{
    strbuf *sb = strbuf_new();
    if (idx < 0)
        put_dataz(sb, KT_HKS_DETAIL_NONE);
    else {
        const struct hks_row *r = &d->rows[idx];
        bool stored = !strcmp(r->status, "stored");
        struct kitty_hostkey_list *l = kitty_hostkeys_enumerate();
        char *status = hks_status_text(d, r);
        put_fmt(sb, "%s  %s", kitty_hostkey_type_name(r->keytype), status);
        sfree(status);
        if (r->sha256 && r->sha256[0])
            put_fmt(sb, "\r\n" KT_HKS_DETAIL_PRESENTED, r->sha256, r->md5);
        /* every stored key of the type (hostkeyspertype): with the key
         * presented among them, the others read "not signing" */
        for (int i = 0; i < l->n; i++) {
            const struct kitty_hostkey_entry *e = &l->items[i];
            if (e->port != d->port || strcmp(e->keytype, r->keytype) ||
                strcmp(e->host, d->host))
                continue;
            if (!stored)
                put_fmt(sb, "\r\n" KT_HKS_DETAIL_STORED, e->sha256);
            else if (r->sha256 && strcmp(e->sha256, r->sha256)) {
                put_fmt(sb, "\r\n" KT_HKS_DETAIL_STORED, e->sha256);
                put_fmt(sb, "  %s", KT_HK_V_STANDBY);
            }
        }
        kitty_hostkeys_free(l);
        if (r->error && r->error[0])
            put_fmt(sb, "\r\n%s", r->error);
    }
    dlg_editbox_set(d->detail, dlg, sb->s);
    strbuf_free(sb);
}

/* The stored key's SHA256 for this host, port and type, or "". */
static char *hks_stored_sha256(const struct hks_data *d, const char *keytype)
{
    struct kitty_hostkey_list *l = kitty_hostkeys_enumerate();
    char *out = dupstr("");
    for (int i = 0; i < l->n; i++) {
        const struct kitty_hostkey_entry *e = &l->items[i];
        if (e->port == d->port && e->nth == 1 && !strcmp(e->keytype, keytype) &&
            !strcmp(e->host, d->host)) {
            sfree(out); out = dupstr(e->sha256); break;
        }
    }
    kitty_hostkeys_free(l);
    return out;
}

static bool hks_row_ink(dlgcontrol *ctrl, int id, bool dark, COLORREF *ink)
{
    struct hks_data *d = (struct hks_data *)ctrl->context.p;
    if (!d || id < 0 || id >= d->nrows || !d->rows[id].status) return false;
    if (strcmp(d->rows[id].status, "MISMATCH")) return false;
    *ink = dark ? RGB(255, 110, 110) : RGB(192, 0, 0);
    return true;
}

static void hks_run_stop(struct hks_data *d)
{
    if (d->timer) { KillTimer(NULL, d->timer); d->timer = 0; }
    if (d->run) { kitty_hkv_release(d->run); d->run = NULL; }
}

/* A finished job -> its row, judged against THIS store. */
static void hks_judge(struct hks_data *d, int idx, const struct kitty_hkv_job *j)
{
    struct hks_row *r = &d->rows[idx];
    sfree(r->sha256); sfree(r->md5); sfree(r->key); sfree(r->error);
    r->sha256 = dupstr(j->sha256); r->md5 = dupstr(j->md5);
    r->key = dupstr(j->key); r->error = dupstr(j->error);
    if (j->key[0]) {
        struct kitty_hostkey_entry e;
        int cmp = check_stored_host_key(d->host, d->port, r->keytype, j->key);
        memset(&e, 0, sizeof(e));
        kitty_hostkey_describe_text(r->keytype, j->key, &e);
        r->bits = e.bits;
        sfree(e.keytype); sfree(e.type_display); sfree(e.sha256); sfree(e.md5);
        hks_row_set_status(r, cmp == 0 ? "stored" : cmp == 1 ? "new" : "MISMATCH");
    } else
        hks_row_set_status(r, j->status);
}

static void CALLBACK hks_timer_proc(HWND hwnd, UINT msg, UINT_PTR id, DWORD now)
{
    struct hks_data *d = hks_active;
    struct kitty_hkv_job *jobs;
    int n, i, done = 0;
    if (!d || !d->run || !d->dlg) return;
    jobs = kitty_hkv_jobs(d->run, &n);
    for (i = 0; i < n; i++) {
        LONG st = InterlockedCompareExchange(&jobs[i].state, 0, 0);
        if (st == KHKV_DONE && d->shown_state[i] != KHKV_DONE) {
            hks_judge(d, i, &jobs[i]);
            hks_update_row(d, i);
            d->shown_state[i] = KHKV_DONE;
            if (hks_selected(d, d->dlg) == i) hks_show_detail(d, d->dlg, i);
        }
        if (st == KHKV_DONE) done++;
    }
    if (done == n) {
        int nnew = 0, nbad = 0, nstored = 0;
        for (i = 0; i < d->nrows; i++) {
            if (!strcmp(d->rows[i].status, "new")) nnew++;
            else if (!strcmp(d->rows[i].status, "MISMATCH")) nbad++;
            else if (!strcmp(d->rows[i].status, "stored")) nstored++;
        }
        {
            char *line = dupprintf(KT_HKS_DONE, nstored, nnew, nbad);
            dlg_label_change(d->banner, d->dlg, line);
            sfree(line);
        }
        hks_run_stop(d);
    } else {
        char *line = dupprintf(KT_HKS_SCANNING, done, n);
        dlg_label_change(d->banner, d->dlg, line);
        sfree(line);
    }
}

static void hks_box_closing(void)
{
    struct hks_data *d = hks_active;
    if (d) {
        hks_run_stop(d);
        for (int i = 0; i < d->nrows; i++) {
            struct hks_row *r = &d->rows[i];
            sfree(r->type_display); sfree(r->sha256); sfree(r->md5); sfree(r->key);
            sfree(r->status); sfree(r->error); sfree(r->stored_sha256);
        }
        sfree(d->rows); d->rows = NULL; d->nrows = 0;
        sfree(d->shown_state); d->shown_state = NULL;
    }
    hks_active = NULL;
}

static void kitty_hks_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    struct hks_data *d = (struct hks_data *)ctrl->context.p;
    int which = ctrl->context2.i;      /* 0 list, 1 detail, 2 accept, 3 decline, 4 close, 5 pin */
    int sel[16], nsel, k;

    if (!d) return;
    d->dlg = dlg;
    switch (which) {
      case 0:
        if (event == EVENT_REFRESH) {
            hks_fill(d, dlg);
            hks_show_detail(d, dlg, -1);
            if (!d->run && !d->timer) {
                /* the first refresh starts the scan */
                struct kitty_hkv_job *jobs = snewn(d->nrows, struct kitty_hkv_job);
                int i;
                memset(jobs, 0, d->nrows * sizeof(*jobs));
                for (i = 0; i < d->nrows; i++) {
                    jobs[i].host = d->host; jobs[i].port = d->port;
                    jobs[i].keytype = (char *)d->rows[i].keytype;
                }
                d->run = kitty_hkv_start(jobs, d->nrows);
                sfree(jobs);
                if (d->run) {
                    d->shown_state = snewn(d->nrows, LONG);
                    for (i = 0; i < d->nrows; i++) d->shown_state[i] = KHKV_PENDING;
                    hks_active = d;
                    d->timer = SetTimer(NULL, 0, 250, hks_timer_proc);
                    {
                        char *line = dupprintf(KT_HKS_SCANNING, 0, d->nrows);
                        dlg_label_change(d->banner, dlg, line);
                        sfree(line);
                    }
                } else
                    dlg_label_change(d->banner, dlg, KT_HK_VERIFY_NOTHREAD);
            }
        } else if (event == EVENT_SELCHANGE) {
            HWND h = kitty_dlg_ctrl_hwnd(dlg, ctrl);
            if (h && SendMessage(h, LB_GETSEL, 0, 0) > 0)
                SendMessage(h, LB_SETSEL, FALSE, 0);   /* the header row */
            hks_show_detail(d, dlg, hks_selected(d, dlg));
        }
        break;
      case 1:
        break;
      case 2: {                        /* Accept: every selected row */
        int stored = 0, nokey = 0, left = 0;
        if (kitty_cfg_ro_control(ctrl, dlg, event))
            break;                       /* readonly=yes: greyed */
        if (event != EVENT_ACTION) break;
        nsel = hks_selected_all(d, dlg, sel, lenof(sel));
        if (!nsel) { dlg_label_change(d->banner, dlg, KT_HKS_SELECT_ROW); break; }
        for (k = 0; k < nsel; k++) {
            struct hks_row *r = &d->rows[sel[k]];
            if (!r->key || !r->key[0]) { nokey++; continue; }
            if (!strcmp(r->status, "stored")) continue;
            if (!strcmp(r->status, "MISMATCH")) {
                /* the man-in-the-middle question: never one click, once per key */
                char *was = hks_stored_sha256(d, r->keytype);
                char *q = dupprintf(KT_HKS_CONFIRM_REPLACE, d->host, d->port,
                                    kitty_hostkey_type_name(r->keytype),
                                    was[0] ? was : "-", r->sha256);
                int answer = MessageBoxA(kitty_cfg_modal_owner(), q, KT_CAP_KITTY,
                                         MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
                sfree(q); sfree(was);
                if (answer != IDYES) { left++; continue; }
            }
            store_host_key(NULL, d->host, d->port, r->keytype, r->key);
            d->changed = true;
            hks_row_set_status(r, "stored");
            sfree(r->stored_sha256); r->stored_sha256 = dupstr(r->sha256);
            hks_update_row(d, sel[k]);
            stored++;
        }
        if (nsel == 1) hks_show_detail(d, dlg, sel[0]);
        if (stored) {
            char *line = left ? dupprintf(KT_HKS_STORED_LEFT, stored, stored == 1 ? "" : "s", left)
                              : dupprintf(KT_HKS_STORED_N, stored, stored == 1 ? "" : "s");
            dlg_label_change(d->banner, dlg, line);
            sfree(line);
        } else if (nokey == nsel)
            dlg_label_change(d->banner, dlg, KT_HKS_NOTHING_TO_ACCEPT);
        else if (left)
            dlg_label_change(d->banner, dlg, KT_HKS_LEFT);
        else
            dlg_label_change(d->banner, dlg, KT_HKS_ALREADY_STORED);
        break;
      }
      case 3: {                        /* Delete stored: the selected rows' stored keys */
        int nstored = 0, deleted = 0;
        strbuf *types;
        if (kitty_cfg_ro_control(ctrl, dlg, event))
            break;                       /* readonly=yes: greyed */
        if (event != EVENT_ACTION) break;
        nsel = hks_selected_all(d, dlg, sel, lenof(sel));
        if (!nsel) { dlg_label_change(d->banner, dlg, KT_HKS_SELECT_ROW); break; }
        types = strbuf_new();
        for (k = 0; k < nsel; k++) {
            struct hks_row *r = &d->rows[sel[k]];
            if (!r->stored_sha256 || !r->stored_sha256[0]) continue;
            if (nstored++) put_dataz(types, ", ");
            put_dataz(types, kitty_hostkey_type_name(r->keytype));
        }
        if (!nstored) {
            dlg_label_change(d->banner, dlg, KT_HKS_NONE_STORED);
            strbuf_free(types);
            break;
        }
        {
            /* one question for the lot, listing the types */
            char *q = dupprintf(KT_HKS_CONFIRM_DELETE_N, nstored == 1 ? "" : "s", types->s,
                                d->host, d->port);
            int answer = MessageBoxA(kitty_cfg_modal_owner(), q, KT_CAP_KITTY,
                                     MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2);
            sfree(q);
            if (answer == IDYES) {
                for (k = 0; k < nsel; k++) {
                    struct hks_row *r = &d->rows[sel[k]];
                    if (!r->stored_sha256 || !r->stored_sha256[0]) continue;
                    if (kitty_hostkey_delete(d->host, d->port, r->keytype)) deleted++;
                    d->changed = true;
                    sfree(r->stored_sha256); r->stored_sha256 = dupstr("");
                    /* what the host presents is now simply unknown to the store */
                    if (r->key && r->key[0]) hks_row_set_status(r, "new");
                    hks_update_row(d, sel[k]);
                }
            }
        }
        strbuf_free(types);
        if (nsel == 1) hks_show_detail(d, dlg, sel[0]);
        if (deleted) {
            char *line = dupprintf(KT_HKS_DELETED_N, deleted, deleted == 1 ? "" : "s");
            dlg_label_change(d->banner, dlg, line);
            sfree(line);
        } else
            dlg_label_change(d->banner, dlg, KT_HKS_LEFT);
        break;
      }
      case 5: {                        /* Pin: the presented fingerprints into the session's manual keys */
        int pinned = 0, listed = 0, nokey = 0;
        if (event != EVENT_ACTION) break;
        nsel = hks_selected_all(d, dlg, sel, lenof(sel));
        if (!nsel) { dlg_label_change(d->banner, dlg, KT_HKS_SELECT_ROW); break; }
        for (k = 0; k < nsel; k++) {
            struct hks_row *r = &d->rows[sel[k]];
            char *fp;
            if (!r->sha256 || !r->sha256[0] || !d->conf) { nokey++; continue; }
            fp = dupstr(r->sha256);
            if (!validate_manual_hostkey(fp)) { sfree(fp); nokey++; continue; }
            if (conf_get_str_str_opt(d->conf, CONF_ssh_manual_hostkeys, fp))
                listed++;
            else {
                conf_set_str_str(d->conf, CONF_ssh_manual_hostkeys, fp, "");
                pinned++;
            }
            sfree(fp);
            hks_update_row(d, sel[k]);  /* the Status column: pinned */
        }
        d->pinned += pinned;
        if (pinned || listed) {
            char *line = dupprintf(KT_HKS_PINNED, pinned, pinned == 1 ? "" : "s", listed);
            dlg_label_change(d->banner, dlg, line);
            sfree(line);
        } else
            dlg_label_change(d->banner, dlg, KT_HKS_PIN_NONE);
        break;
      }
      case 4:                          /* Close */
        if (event == EVENT_ACTION)
            dlg_end(dlg, d->changed ? 1 : 0);
        break;
    }
}

/* The box's controls (kitty_cfg_show_aux_box builds path "Main"). */
static void hks_setup(struct controlbox *b, void *ctx)
{
    struct hks_data *d = (struct hks_data *)ctx;
    struct controlset *s;
    dlgcontrol *c;
    char *line;

    s = ctrl_getset(b, "Main", "keys", NULL);
    line = dupprintf(KT_HKS_INTRO, d->host, d->port);
    ctrl_text(s, line, HELPCTX(kitty_ssh_hostscan));
    sfree(line);
    d->listbox = ctrl_listbox(s, NULL, NO_SHORTCUT, HELPCTX(kitty_ssh_hostscan),
                              kitty_hks_handler, P(d));
    d->listbox->context2 = I(0);
    d->listbox->listbox.height = d->nrows + 1;
    d->listbox->listbox.multisel = 2;    /* extended: the arrow keys select; issel needs a multi list */
    d->listbox->listbox.headerrow = true;
    d->listbox->listbox.rowink = hks_row_ink;
    d->listbox->listbox.ncols = 4;
    d->listbox->listbox.percentages = snewn(4, int);
    d->listbox->listbox.percentages[0] = 24;   /* Type: "ML-DSA-87 + ECDSA P-384" */
    d->listbox->listbox.percentages[1] = 7;    /* Bits */
    d->listbox->listbox.percentages[2] = 41;   /* SHA256 */
    d->listbox->listbox.percentages[3] = 28;   /* Status: "..., weak" */
    d->detail = ctrl_editbox_multiline(s, NULL, NO_SHORTCUT, 4, true,
                                       HELPCTX(kitty_ssh_hostscan),
                                       kitty_hks_handler, P(d), P(NULL));
    d->detail->context2 = I(1);
    d->banner = ctrl_text(s, " ", HELPCTX(kitty_ssh_hostscan));
    ctrl_columns(s, 4, 25, 25, 25, 25);
    c = ctrl_pushbutton(s, KT_HKS_ACCEPT, NO_SHORTCUT, HELPCTX(kitty_ssh_hostscan),
                        kitty_hks_handler, P(d));
    c->context2 = I(2); c->column = 0; d->accept = c;
    c = ctrl_pushbutton(s, KT_HKS_DECLINE, NO_SHORTCUT, HELPCTX(kitty_ssh_hostscan),
                        kitty_hks_handler, P(d));
    c->context2 = I(3); c->column = 1; d->decline = c;
    c = ctrl_pushbutton(s, KT_HKS_PIN, NO_SHORTCUT, HELPCTX(kitty_ssh_hostscan),
                        kitty_hks_handler, P(d));
    c->context2 = I(5); c->column = 2;
    c = ctrl_pushbutton(s, KT_HKS_CLOSE, NO_SHORTCUT, HELPCTX(kitty_ssh_hostscan),
                        kitty_hks_handler, P(d));
    c->context2 = I(4); c->column = 3; c->button.iscancel = true; d->closebtn = c;
    ctrl_columns(s, 1, 100);
}

/* Open the box for host:port. Returns true when the store was changed;
 * *pinned counts the fingerprints Pin added to the session. */
static bool kitty_hostkey_scan_box(const char *host, int port, Conf *conf, int *pinned)
{
    extern void kitty_cfg_show_aux_box(void (*setup)(struct controlbox *, void *),
                                       void *ctx, const char *caption, HWND owner,
                                       void (*closing)(void));   /* windows/dialog.c */
    struct hks_data d;
    const char *const *types;
    int ntypes, i;
    char *caption;
    bool changed;

    memset(&d, 0, sizeof(d));
    d.host = dupstr(host); d.port = port; d.conf = conf;
    types = kitty_hostkey_scan_types(&ntypes);
    d.rows = snewn(ntypes, struct hks_row);
    memset(d.rows, 0, ntypes * sizeof(struct hks_row));
    d.nrows = ntypes;
    for (i = 0; i < ntypes; i++) {
        struct kitty_hostkey_entry e;
        memset(&e, 0, sizeof(e));
        kitty_hostkey_describe_text(types[i], "", &e);
        d.rows[i].keytype = types[i];
        d.rows[i].type_display = e.type_display; e.type_display = NULL;
        sfree(e.keytype); sfree(e.sha256); sfree(e.md5);
        d.rows[i].status = dupstr(KT_HKS_STATUS_SCANNING);
        d.rows[i].sha256 = dupstr(""); d.rows[i].md5 = dupstr("");
        d.rows[i].key = dupstr(""); d.rows[i].error = dupstr("");
        d.rows[i].stored_sha256 = hks_stored_sha256(&d, types[i]);
    }
    caption = dupprintf(KT_HKS_CAPTION, host, port);
    hks_active = &d;
    kitty_cfg_show_aux_box(hks_setup, &d, caption, kitty_cfg_modal_owner(), hks_box_closing);
    sfree(caption);
    changed = d.changed;
    if (pinned) *pinned = d.pinned;
    sfree(d.host);
    return changed;
}

/* ---- the panel side: the line, the list and the button ------------------ */

static dlgcontrol *hkscan_line;         /* "Stored keys for host:port: n" */
static dlgcontrol *hkscan_list;         /* one row per stored key of the host */
static dlgcontrol *hkscan_button;       /* Scan/Edit */

/*
 * The rows of "Host keys or fingerprints to accept" and of "This host's
 * keys": "<key type>  SHA256:<fingerprint>". The session keeps each pin as
 * entered (a full key or a fingerprint). Only the row shows it this way.
 */

/* A full-key pin: its SHA256 fingerprint ("SHA256:..."), its key type in
 * *type. NULL: a fingerprint pin (a ':' is not in base64). Caller frees. */
static char *hk_pin_full(const char *pin, char **type)
{
    strbuf *blob;
    BinarySource src[1];
    ptrlen t;
    char *fp, *sp, *raw;

    *type = NULL;
    if (strchr(pin, ':'))
        return NULL;
    blob = base64_decode_sb(ptrlen_from_asciz(pin));
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(blob));
    t = get_string(src);
    if (get_err(src) || !t.len) {
        strbuf_free(blob);
        return NULL;
    }
    raw = mkstr(t);                     /* the protocol name: ssh-rsa */
    *type = dupstr(kitty_hostkey_type_name(raw));
    sfree(raw);
    fp = ssh2_fingerprint_blob(ptrlen_from_strbuf(blob), SSH_FPTYPE_SHA256);
    strbuf_free(blob);
    sp = strrchr(fp, ' ');              /* "<type> <bits> SHA256:..." */
    if (sp) {
        char *last = dupstr(sp + 1);
        sfree(fp);
        fp = last;
    }
    return fp;
}

/* A pin matches a stored key: the full key's fingerprint (pinfp) or the
 * fingerprint pin equals the key's SHA256 or MD5 fingerprint. */
static bool hk_pin_matches(const struct kitty_hostkey_entry *e,
                           const char *pin, const char *pinfp)
{
    const char *m, *p;
    if (e->sha256 && *e->sha256 && !strcmp(e->sha256, pinfp ? pinfp : pin))
        return true;
    if (pinfp || !e->md5 || !*e->md5)
        return false;
    m = strncmp(e->md5, "MD5:", 4) ? e->md5 : e->md5 + 4;
    p = strncmp(pin, "MD5:", 4) ? pin : pin + 4;
    return !stricmp(m, p);              /* hex digits: any case */
}

static bool hk_entry_is_host(const struct kitty_hostkey_entry *e,
                             const char *host, int port)
{
    return host && *host && e->port == port && !strcmp(e->host, host);
}

/* The pin's row: the key type (a fingerprint pin: of the stored key it
 * matches, else "type unknown"), "(not stored)" without a matching stored
 * key, the fingerprint. The mark before the fingerprint: a narrow window
 * cuts the row's end. */
static char *hk_pin_row(const char *pin, const char *host, int port,
                        const struct kitty_hostkey_list *l)
{
    char *type, *fp = hk_pin_full(pin, &type), *row;
    const struct kitty_hostkey_entry *hit = NULL;

    for (int i = 0; i < l->n && !hit; i++)
        if (hk_entry_is_host(&l->items[i], host, port) &&
            hk_pin_matches(&l->items[i], pin, fp))
            hit = &l->items[i];
    row = dupprintf("%s%s  %s",
                    type ? type : hit ? kitty_hostkey_type_name(hit->keytype) :
                    KT_HKPIN_TYPE_UNKNOWN,
                    hit ? "" : KT_HKPIN_NOT_STORED, fp ? fp : pin);
    sfree(type);
    sfree(fp);
    return row;
}

/* "Host keys or fingerprints to accept": one row per pin, in the order of
 * the session's pins (Remove takes the row's index). */
void kitty_manual_hk_fill(dlgcontrol *ctrl, dlgparam *dlg, Conf *conf)
{
    struct kitty_hostkey_list *l = kitty_hostkeys_enumerate();
    const char *host = conf_get_str(conf, CONF_host);
    int port = conf_get_int(conf, CONF_port);
    const char *pin;

    dlg_update_start(ctrl, dlg);
    dlg_listbox_clear(ctrl, dlg);
    for (int i = 0; (pin = conf_get_str_nthstrkey(
                         conf, CONF_ssh_manual_hostkeys, i)) != NULL; i++) {
        char *row = hk_pin_row(pin, host, port, l);
        dlg_listbox_add(ctrl, dlg, row);
        sfree(row);
    }
    dlg_update_done(ctrl, dlg);
    kitty_hostkeys_free(l);
    kitty_hk_lists_distribute();        /* the row counts changed */
}

static void hkscan_refresh_line(dlgparam *dlg, Conf *conf)
{
    const char *host = conf_get_str(conf, CONF_host);
    int port = conf_get_int(conf, CONF_port);
    char *line;
    if (!hkscan_line) return;
    if (hkscan_list) {
        dlg_update_start(hkscan_list, dlg);
        dlg_listbox_clear(hkscan_list, dlg);
    }
    if (!host || !*host) {
        line = dupstr(KT_HKSCAN_NO_HOST);
    } else {
        struct kitty_hostkey_list *l = kitty_hostkeys_enumerate();
        int n = 0;
        for (int i = 0; i < l->n; i++) {
            const struct kitty_hostkey_entry *e = &l->items[i];
            const char *pin;
            bool pinned = false;
            char *row;
            if (!hk_entry_is_host(e, host, port))
                continue;
            n++;                        /* every key counts */
            if (!hkscan_list)
                continue;
            for (int k = 0; !pinned && (pin = conf_get_str_nthstrkey(
                                            conf, CONF_ssh_manual_hostkeys,
                                            k)) != NULL; k++) {
                char *type, *fp = hk_pin_full(pin, &type);
                pinned = hk_pin_matches(e, pin, fp);
                sfree(type);
                sfree(fp);
            }
            row = dupprintf("%s%s  %s", kitty_hostkey_type_name(e->keytype),
                            pinned ? KT_HKSCAN_PINNED : "",
                            *e->sha256 ? e->sha256 : e->md5);
            dlg_listbox_add(hkscan_list, dlg, row);
            sfree(row);
        }
        line = n ? dupprintf(KT_HKSCAN_STORED, host, port, n)
                 : dupprintf(KT_HKSCAN_NONE, host, port);
        kitty_hostkeys_free(l);
    }
    if (hkscan_list)
        dlg_update_done(hkscan_list, dlg);
    dlg_label_change(hkscan_line, dlg, line);
    sfree(line);
    kitty_hk_lists_distribute();        /* the row counts changed */
}

/*
 * The Host keys panel's two lists share their height: "Host keys or
 * fingerprints to accept" (the fill control: the panel's free height comes
 * to it first) and the list of "This host's keys". Each list gets the rows
 * it needs up to an equal share, a list that needs fewer gives the rest to
 * the other. Rows neither list needs: half to each, an odd row to the
 * first list. 2 rows each at least.
 * Called after the layout (the panel's placed hook) and after either list
 * is filled again (Add key, Remove, Pin, a session loaded). The sum of both
 * heights stays: what lies between the lists moves, the group box around
 * each list follows its list. A list box keeps whole rows, so the heights
 * are set in whole rows and the second list takes what the first left.
 */
void kitty_hk_lists_distribute(void)
{
    HWND hp = kitty_manual_hk_list ? kitty_cfg_ctrl_hwnd(kitty_manual_hk_list) : NULL;
    HWND hs = hkscan_list ? kitty_cfg_ctrl_hwnd(hkscan_list) : NULL;
    HWND parent, item;
    RECT pr, sr, pc;
    int ih, border, total, rows, np, ns, p, s, left, k, newhp, dp;

    if (!hp || !hs || !(parent = GetParent(hp)) || GetParent(hs) != parent ||
        !GetWindowRect(hp, &pr) || !GetWindowRect(hs, &sr) ||
        !GetClientRect(hp, &pc))
        return;
    MapWindowPoints(NULL, parent, (POINT *)&pr, 2);
    MapWindowPoints(NULL, parent, (POINT *)&sr, 2);
    ih = (int)SendMessage(hp, LB_GETITEMHEIGHT, 0, 0);
    if (ih <= 0 || sr.top <= pr.bottom)
        return;
    border = (pr.bottom - pr.top) - (pc.bottom - pc.top);
    total = (pr.bottom - pr.top) + (sr.bottom - sr.top);
    rows = (total - 2 * border) / ih;
    if (rows < 4)
        return;                         /* 2 rows each: nothing to share */
    np = (int)SendMessage(hp, LB_GETCOUNT, 0, 0);
    ns = (int)SendMessage(hs, LB_GETCOUNT, 0, 0);
    p = max(2, min(np, rows - rows / 2));
    s = max(2, min(ns, rows / 2));
    left = rows - p - s;
    if (np > p) {
        k = min(left, np - p);
        p += k;
        left -= k;
    }
    if (ns > s) {
        k = min(left, ns - s);
        s += k;
        left -= k;
    }
    s += left / 2;                      /* rows neither list needs */
    p += left - left / 2;
    newhp = border + p * ih;
    dp = newhp - (pr.bottom - pr.top);
    if (!dp)
        return;
    /* the second list's new top and height, the first list's height */
    for (item = GetWindow(parent, GW_CHILD); item;
         item = GetWindow(item, GW_HWNDNEXT)) {
        RECT r;
        if (!GetWindowRect(item, &r))
            continue;
        MapWindowPoints(NULL, parent, (POINT *)&r, 2);
        if (item == hp || (r.top < pr.top && r.bottom > pr.bottom &&
                           r.bottom < sr.top)) {
            /* the first list, or its group box: taller or shorter */
            SetWindowPos(item, NULL, 0, 0, r.right - r.left,
                         r.bottom - r.top + dp,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        } else if (item == hs || (r.top < sr.top && r.bottom > sr.bottom &&
                                  r.top > pr.bottom)) {
            /* the second list, or its group box: moved, the other way */
            SetWindowPos(item, NULL, r.left, r.top + dp, r.right - r.left,
                         r.bottom - r.top - dp,
                         SWP_NOZORDER | SWP_NOACTIVATE);
        } else if (r.top >= pr.bottom && r.bottom <= sr.top) {
            /* between the lists: moved */
            SetWindowPos(item, NULL, r.left, r.top + dp, 0, 0,
                         SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
    }
    InvalidateRect(parent, NULL, TRUE);
}

/* The Kex panel's fill control: the key exchange list */
dlgcontrol *kitty_kex_fill_ctrl(void)
{
    return kitty_kex_list;
}

/* The TTY panel's fill control: the terminal modes list */
dlgcontrol *kitty_tty_fill_ctrl(void)
{
    return kitty_tty_list;
}

/* The Tunnels panel's fill control: the forwarded-ports list */
dlgcontrol *kitty_tunnels_fill_ctrl(void)
{
    return kitty_tunnels_list;
}

/* The Host keys panel's fill control: the pin list (none mid-session) */
dlgcontrol *kitty_manual_hk_fill_ctrl(void)
{
    return kitty_manual_hk_list;
}

/* The pins changed (Add key, Remove): the "pinned" marks again */
void kitty_hkscan_refresh(dlgparam *dlg)
{
    if (hkscan_list)
        dlg_refresh(hkscan_list, dlg);
}

static void kitty_hkscan_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data, int event)
{
    Conf *conf = (Conf *)data;
    /* the list's handler fills the line and the list, the button's acts */
    if (event == EVENT_REFRESH) {
        if (ctrl == hkscan_list)
            hkscan_refresh_line(dlg, conf);
    } else if (event == EVENT_ACTION && ctrl == hkscan_button) {
        const char *host = conf_get_str(conf, CONF_host);
        if (!host || !*host) {
            dlg_label_change(hkscan_line, dlg, KT_HKSCAN_NO_HOST);
            return;
        }
        int pinned = 0;
        kitty_hostkey_scan_box(host, conf_get_int(conf, CONF_port), conf, &pinned);
        hkscan_refresh_line(dlg, conf);
        if (pinned && kitty_manual_hk_list)
            dlg_refresh(kitty_manual_hk_list, dlg);   /* the list above shows the new pins */
    }
}
#define SCB_TITLE_APPNAME (scb_title_appname())

/* ==== The Session tab's builders, in tree order: Session ... Comment ==== */

/* The bottom button bar (Open/Start/Updates/Cancel) and the Session panel. */
void scb_panel_session(struct controlbox *b, bool midsession)
{
    struct sessionsaver_data *ssd;
    struct controlset *s;
    dlgcontrol *c;
    char *str;

    ssd = (struct sessionsaver_data *)
        ctrl_alloc_with_free(b, sizeof(struct sessionsaver_data),
                             sessionsaver_data_free);
    memset(ssd, 0, sizeof(*ssd));
    ssd->savedsession = dupstr("");
    ssd->newfolder = dupstr("");
    kitty_folder_rows_window = GetFolderNavigationFlag() ? 1 : 0;
    {
        char *lastfolder = kitty_get_last_folder_dup();   /* in full */
        if (lastfolder)
            kitty_set_current_folder(lastfolder);
        sfree(lastfolder);
    }
    ssd->midsession = midsession;

    /*
     * The standard panel that appears at the bottom of all panels:
     * Open, Cancel, Apply etc.
     */
    s = ctrl_getset(b, "", "", "");
    /* Six columns: About, Help, Save Session, Start, Open, Exit. Mid-session:
     * Save Session, Apply, Cancel in the right three. */
    ctrl_columns(s, 6, 16, 17, 17, 17, 17, 16);
    ssd->okbutton = ctrl_pushbutton(s,
                                    (midsession ? KT_CFG_BTN_APPLY : KT_CFG_BTN_OPEN),
                                    (char)(midsession ? 'a' : 'o'),
                                    HELPCTX(no_help),
                                    sessionsaver_handler, P(ssd));
    /* the default button (Enter, the marked border) follows the
     * double-click action: Start with [ConfigBox] dblclick=start */
    ssd->okbutton->button.isdefault = midsession || GetDblClickFlag() != 1;
    ssd->okbutton->column = 4;
    /* "Save Session": the loaded session written back in place, from any
     * panel. Greyed unless a session is loaded and its name and folder are
     * unchanged (sessionsaver_quicksave_ok). No Alt key: its letters are
     * taken on the panels. Ctrl+S (windows/dialog.c keyboard hook). */
    ssd->savesessbutton = ctrl_pushbutton(s, KT_CFG_BTN_SAVE_SESSION,
                                          NO_SHORTCUT, HELPCTX(no_help),
                                          sessionsaver_handler, P(ssd));
    ssd->savesessbutton->column = midsession ? 3 : 2;
    /* KiTTY "Start": launch the session in a new window without closing the
     * config box (only when launchable). */
    if (!midsession) {
        ssd->startbutton = ctrl_pushbutton(s, KT_KITTY_START, 'a',
                                           HELPCTX(no_help),
                                           sessionsaver_handler, P(ssd));
        ssd->startbutton->column = 3;
        ssd->startbutton->button.isdefault = GetDblClickFlag() == 1;
    } else {
        ssd->startbutton = NULL;
    }
    /* The "Updates" button that used to sit in this row is now "Check for
     * updates now" on the Application/Updates panel, where the update setting
     * is. It was abbreviated to one word only because a button in a five-column
     * row has no space for a sentence; on a panel it can state what it does. */
    /* Before a session this button ends the program (the Application
     * settings are already saved as they change, so there is nothing to
     * cancel): "Exit". Mid-session it drops the unapplied changes and goes
     * back to the terminal: "Cancel". "Exit" has no Alt key: this row shows
     * beside every panel, so its keys must be free on all of them, and E, X,
     * I and T are each taken somewhere (Esc still works: it is the cancel
     * button). */
    /* Opened by Manage Sessions' Edit (kitty.exe -manage), the button closes
     * only this window and Manage Sessions stays: "Close", with Alt+C as
     * Cancel has mid-session (no panel of the startup box takes C). */
    ssd->cancelbutton = ctrl_pushbutton(s,
                                        (midsession ? KT_KITTY_CANCEL :
                                         kitty_manage_editing() ? KT_SP_ORG_CLOSE :
                                         KT_KITTY_EXIT),
                                        (char)((midsession || kitty_manage_editing()) ?
                                               'c' : NO_SHORTCUT),
                                        HELPCTX(no_help),
                                        sessionsaver_handler, P(ssd));
    ssd->cancelbutton->button.iscancel = true;
    ssd->cancelbutton->column = 5;
    /* We carefully don't close the 6-column part, so that platform-
     * specific add-ons can put extra buttons alongside Open and Cancel. */

    /*
     * The Session panel. Titled like every other panel - it was the one
     * panel with no title element, which read as an omission next to the
     * rest.
     */
    str = dupprintf(KT_CFG_SESSION_TITLE_FMT, SCB_TITLE_APPNAME);
    ctrl_settitle(b, "Session", str);
    sfree(str);

    if (!midsession) {
        struct hostport *hp = (struct hostport *)
            ctrl_alloc(b, sizeof(struct hostport));
        memset(hp, 0, sizeof(*hp));

        s = ctrl_getset(b, "Session", "hostport",
                        KT_SESSION_SPECIFY_THE_DESTINATION);
        ctrl_columns(s, 2, 75, 25);
        c = ctrl_editbox(s, HOST_BOX_TITLE, 'n', 100,
                         HELPCTX(session_hostname),
                         config_host_handler, I(0), I(0));
        c->column = 0;
        hp->host = c;
        quickconnect_host_ctrl = c;   /* [ConfigBox] loadlastsession=no target */
        c = ctrl_editbox(s, PORT_BOX_TITLE, 'p', 100,
                         HELPCTX(session_hostname),
                         config_port_handler, I(0), I(0));
        c->column = 1;
        hp->port = c;
        /* KiTTY: for Serial, drop-downs of the detected ports and the
         * speeds in the same place, editable (a port not plugged in yet
         * can be typed). Overlays: no row of their own, the panel keeps
         * its layout (same_place_as, dialog.h). */
        c = ctrl_combobox(s, KT_CFG_SERIAL_LINE, 'n', 100,
                          HELPCTX(serial_line),
                          kitty_serline_handler, P(hp), I(0));
        c->column = 0;
        c->same_place_as = hp->host;
        c->editbox.dropdown = kitty_serline_dropdown;
        hp->serline = c;
        quickconnect_serline_ctrl = c;
        c = ctrl_combobox(s, KT_CFG_SPEED, 'p', 100,
                          HELPCTX(serial_speed),
                          kitty_serspeed_handler, P(hp), I(0));
        c->column = 1;
        c->same_place_as = hp->port;
        c->editbox.dropdown = kitty_serspeed_dropdown;
        hp->serspeed = c;

        ctrl_columns(s, 1, 100);
        ctrl_columns(s, 2, 62, 38);
        c = ctrl_radiobuttons(s, NULL, NO_SHORTCUT, 3,
                              HELPCTX(session_hostname),
                              config_protocols_handler, P(hp));
        c->column = 0;
        hp->protradio = c;
        c->radio.buttons = sresize(c->radio.buttons, PROTOCOL_LIMIT, char *);
        c->radio.shortcuts = sresize(c->radio.shortcuts, PROTOCOL_LIMIT, char);
        c->radio.buttondata = sresize(c->radio.buttondata, PROTOCOL_LIMIT,
                                      intorptr);
        assert(c->radio.nbuttons == 0);
        /* UI design assumes there exists at least one 'real' radio button */
        assert(n_ui_backends > 0 && n_ui_backends < PROTOCOL_LIMIT);
        for (size_t i = 0; i < n_ui_backends; i++) {
            assert(backends[i]);
            c->radio.buttons[c->radio.nbuttons] =
                dupstr(backends[i]->displayname_tc);
            c->radio.shortcuts[c->radio.nbuttons] =
                (backends[i]->protocol == PROT_SSH ? 's' :
                 backends[i]->protocol == PROT_SERIAL ? 'r' :
                 backends[i]->protocol == PROT_RAW ? 'w' :  /* FIXME unused */
                 NO_SHORTCUT);
            c->radio.buttondata[c->radio.nbuttons] =
                I(backends[i]->protocol);
            c->radio.nbuttons++;
        }
        /* UI design assumes there exists at least one droplist entry */
        assert(backends[c->radio.nbuttons]);

        c->radio.buttons[c->radio.nbuttons] = dupstr(KT_CFG_PROTO_OTHER);
        c->radio.shortcuts[c->radio.nbuttons] = 't';
        c->radio.buttondata[c->radio.nbuttons] = I(-1);
        c->radio.nbuttons++;

        c = ctrl_droplist(s, NULL, NO_SHORTCUT, 100,
                          HELPCTX(session_hostname),
                          config_protocols_handler, P(hp));
        hp->protlist = c;
        /* droplist is populated in config_protocols_handler */
        c->column = 1;

        /* Vertically centre the two protocol controls w.r.t. each other */
        hp->protlist->align_next_to = hp->protradio;

        ctrl_columns(s, 1, 100);
    }

    /*
     * The Load/Save panel is available even in mid-session.
     */
    s = ctrl_getset(b, "Session", "savedsessions",
                    midsession ? KT_CFG_SESSION_SAVE_CURRENT :
                    KT_CFG_SESSION_LOAD_SAVE_DELETE);
    /* KiTTY folder navigation: the name box shares its row with Save AND with
     * New folder, because the combo that used to carry folder creation is gone.
     * Three columns only in that mode, so the classic layout is untouched.
     *
     * The widths are not even thirds, and not proportional to the captions
     * either: the middle button carries "Save" OR "Rename", so it is sized for
     * the longer of the two, while "New folder" had spare room to give up. Both
     * are measured rather than judged by eye - the QA harness fails the build if
     * either caption comes within ten pixels of its border.
     * Icon buttons would have made them narrow and equal; they were dropped
     * rather than deferred, because a labelled button identifies itself to a
     * screen reader and an icon does not. */
    if (kitty_folder_rows_active(ssd))
        ctrl_columns(s, 3, 50, 22, 28);
    else
        ctrl_columns(s, 2, 75, 25);
    get_sesslist(&ssd->sesslist, true);
    kitty_session_folder_cache_clear();
    ssd->editbox = ctrl_editbox(s, NULL, 'e', 100,
                                HELPCTX(session_saved),
                                sessionsaver_handler, P(ssd), P(NULL));
    ssd->editbox->column = 0;
    session_filter_ctrl = ssd->editbox;   /* Ctrl+F jump target, see above */
    session_filter_ssd = ssd;             /* Ctrl+G root-folder jump */
    kitty_ctrl_focus_hook = kitty_config_ctrl_focus_gained; /* and its focus tracking */
    ssd->savebutton = ctrl_pushbutton(s, KT_SESSION_SAVE, 'v',
                                      HELPCTX(session_saved),
                                      sessionsaver_handler, P(ssd));
    ssd->savebutton->column = 1;
    ssd->savebutton->align_next_to = ssd->editbox;   /* centre on the name field */
    /* KiTTY folder navigation: creation lives here now, as a TEXT button and
     * permanently so - an icon button would carry no name for a screen reader
     * to announce, which a caption gives for nothing. */
    if (kitty_folder_rows_active(ssd)) {
        ssd->createbutton = ctrl_pushbutton(s, KT_SESSION_NEW_FOLDER, NO_SHORTCUT,
                                            HELPCTX(kitty_session_folders),
                                            sessionsaver_handler, P(ssd));
        ssd->createbutton->column = 2;
        ssd->createbutton->align_next_to = ssd->editbox;
    }
    ctrl_columns(s, 1, 100);
    ctrl_columns(s, 2, 75, 25);
    /* Folder selector + create button share their own synchronized row. */
    /* KiTTY: editable folder selector. Selecting a folder filters the list.
     * Creating one is an explicit choice - pick the synthetic "<new folder...>"
     * row, type the name, press New folder. With the root list selected instead,
     * a typed name renames its LABEL (display only) and the button shows that. */
    /* KiTTY folder navigation: the LIST is the navigation in that mode, so the
     * combo goes - two navigation models in one window is the thing to avoid.
     * "New folder" is dropped with it, not on its own account: the folder name
     * it acts on comes from the combo's edit half, so without the combo it has
     * no input. It returns beside the name box in a later step; until then this
     * mode creates no folders, which is why the setting is opt-in and off by
     * default. "Del folder" is a separate button beside the session list and is
     * NOT affected - it works on the folder you are currently inside. */
    if (!kitty_folder_rows_on()) {
        ssd->folderlist = ctrl_combobox(s, NULL, NO_SHORTCUT, 100,
                                        HELPCTX(kitty_session_folders),
                                        sessionsaver_handler, P(ssd), P(NULL));
        ssd->folderlist->column = 0;
        if (!midsession) {
            ssd->createbutton = ctrl_pushbutton(s, KT_SESSION_NEW_FOLDER, NO_SHORTCUT,
                                                HELPCTX(kitty_session_folders),
                                                sessionsaver_handler, P(ssd));
            ssd->createbutton->column = 1;
            ssd->createbutton->align_next_to = ssd->folderlist; /* centre on combo */
        }
    } else {
        ssd->folderlist = NULL;
    }
    /* KiTTY proxy choice: pick a named proxy definition to overlay onto this
     * session. Shown per [ConfigBox] proxyselection (yes/no/auto): auto shows it
     * when the user has proxy definitions (hknet/KiTTY#11). The droplist shares a
     * 75/25 row with an Edit button (create/edit/delete definitions), like the
     * folder combo + New folder. */
    if (kitty_proxy_choice_shown()) {
        ctrl_columns(s, 1, 100);
        ctrl_columns(s, 2, 75, 25);
        /* Caption is set at runtime by the handler - it states whether an override
         * is ACTIVE, and is a function of (choice, session). "Proxy choice" was
         * the old caption and was wrong: it read as a setting rather than as
         * something that amends only the next connection. */
        struct pxchoice_data *pcd = (struct pxchoice_data *)
            ctrl_alloc(b, sizeof(struct pxchoice_data));
        memset(pcd, 0, sizeof(*pcd));
        pxchoice_state = pcd;          /* so a session load can reset it */
        dlgcontrol *pc = ctrl_droplist(s, KT_SESSION_PROXY_OVERRIDE_OPTIONS, NO_SHORTCUT, 100,
                                       HELPCTX(kitty_proxy_override),
                                       kitty_proxy_handler, P(pcd));
        pc->column = 0;
        if (!midsession) {
            dlgcontrol *pe = ctrl_pushbutton(s, KT_SESSION_EDIT, NO_SHORTCUT,
                                             HELPCTX(kitty_proxy_override),
                                             kitty_proxyedit_handler, P(NULL));
            pe->column = 1;
            pe->align_next_to = pc;   /* centre the button on the droplist */
        }
        /* leave the row at 2 columns; the ctrl_columns(1) after #endif merges it,
         * matching the no-proxy path (a 1->1 transition would assert). */
    }
    ctrl_columns(s, 1, 100);
    ctrl_columns(s, 2, 75, 25);
    ssd->listbox = ctrl_listbox(s, NULL, NO_SHORTCUT,
                                HELPCTX(session_saved),
                                sessionsaver_handler, P(ssd));
    ssd->listbox->column = 0;
    /* KiTTY: red rows with their tip, the right-click menu and the keys
     * (kcs_row_*); the ink makes the list owner-drawn */
    ssd->listbox->listbox.rowink = kcs_row_ink;
    ssd->listbox->listbox.rowtip = kcs_row_tip;
    ssd->listbox->listbox.rowmenu = kcs_row_menu;
    ssd->listbox->listbox.rowkey = kcs_row_key;
    /*
     * KiTTY: the saved-session list height is user-configurable via kitty.ini
     * [ConfigBox] height (GetConfigBoxHeight()). The buttons beside it are
     * spread down that height AFTER the layout has run, by
     * kitty_config_session_distribute() - Load at the top, Delete and Del
     * folder centred below it (Export/Import live on Application/Migration).
     *
     * They used to be spaced by blank ctrl_text rows whose COUNT was computed
     * from the height here. That worked, and it welded the row count into the
     * CONTROLBOX: the number of controls in this set depended on it, so the
     * setting could not be changed without building the whole box again -
     * which is why it only ever took effect in the next window. Measuring the
     * list and placing the buttons against it costs nothing, holds at any
     * height, font and DPI, and can be redone whenever the number changes.
     */
    kitty_session_ssd = ssd;
    ssd->listbox->listbox.height = kitty_config_session_rows();
    ssd->listbox->listbox.rowicon =
        kitty_session_icons_on() ? kitty_session_row_icon : NULL;
    if (!midsession) {
        ssd->loadbutton = ctrl_pushbutton(s, KT_SESSION_LOAD, 'l',       /* top */
                                          HELPCTX(session_saved),
                                          sessionsaver_handler, P(ssd));
        ssd->loadbutton->column = 1;
        ssd->delbutton = ctrl_pushbutton(s, KT_SESSION_DELETE, 'd',      /* upper-centre */
                                         HELPCTX(session_saved),
                                         sessionsaver_handler, P(ssd));
        ssd->delbutton->column = 1;
    } else {
        /* We can't offer the Load button mid-session, as it would allow the
         * user to load and subsequently save settings they can't see. (And
         * also change otherwise immutable settings underfoot; that probably
         * shouldn't be a problem, but.) */
        ssd->loadbutton = NULL;
        /* Disable the Delete button mid-session too, for UI consistency. */
        ssd->delbutton = NULL;
    }
    /* KiTTY: destructive folder button lives with the other destructive action
     * beside the session list. */
    if (!midsession) {
        ssd->delfolderbutton = ctrl_pushbutton(s, KT_SESSION_DEL_FOLDER, NO_SHORTCUT,
                                               HELPCTX(kitty_session_folders),
                                               sessionsaver_handler, P(ssd));
        ssd->delfolderbutton->column = 1;      /* upper-centre, just under Delete */
        /* The whole-store Export all / Import all buttons used to sit at the
         * foot of this column; they are store management, not session
         * editing, and live on Application > Migration now. */
    } else {
        /* Defensive only: setup_config_box already memsets ssd to 0. */
        ssd->createbutton = NULL;
        ssd->delfolderbutton = NULL;
    }
    ctrl_columns(s, 1, 100);
    /*
     * KiTTY: why the list has sessions in it that were never created here.
     *
     * Shown ONCE - the bit is cleared as the control is built, so the next
     * configuration window comes up without the row and everything below it
     * moves back up. Registry modes only, and only while there is an old hive
     * to explain, which is the same gate the Migration panel is under.
     */
    if (!midsession &&
        kitty_foreign_notice_pending(KITTY_FOREIGN_NOTICE_LIST)) {
        if (GetIniFileFlag() == 0 /* SAVEMODE_REG */ &&
            kitty_has_foreign_sessions() &&
            kitty_get_show_foreign_sessions()) {
            dlgcontrol *nt, *nb;
            ctrl_columns(s, 2, 74, 26);
            /* PAST TENSE. The bit that puts this line here may have been
             * armed on an earlier run, so by the time anyone reads it they
             * may well have sessions of their own - present tense would then
             * be plainly untrue about the list they are looking at. */
            nt = ctrl_text(s, KT_SESSION_THIS_LIST_ALSO_HOLDS_SESSIONS, HELPCTX(kitty_old_sessions));
            nt->column = 0;
            nb = ctrl_pushbutton(s, KT_SESSION_OLD_SESSIONS, NO_SHORTCUT,
                                 HELPCTX(kitty_old_sessions),
                                 kitty_foreignnotice_handler, P(NULL));
            nb->column = 1;
            nb->align_next_to = nt;
            ctrl_columns(s, 1, 100);
            kitty_foreign_notice_clear(KITTY_FOREIGN_NOTICE_LIST);
        }
    }
    /* KiTTY: read-only display of the selected session's comment, below the list.
     * Empty comments show a clear placeholder directly inside the field. */
    /* KiTTY (hknet/KiTTY#55): "Organize..." takes the right quarter of
     * the comment's row, under the list's column of buttons; when the
     * list is tall enough, kitty_config_session_distribute() lifts it
     * to the list's foot. */
    if (!midsession)
        ctrl_columns(s, 2, 75, 25);
    ssd->commentbox = ctrl_editbox_multiline(
        s, NULL, NO_SHORTCUT, 2, true,
        HELPCTX(session_saved), sessionsaver_handler, P(ssd), P(NULL));
    /* Drawn by kitty_commentview.c: wrapped, links clickable, the same
     * WM_SETTEXT/WM_GETTEXT as the EDIT it replaces. Its class exists
     * before the panel's windows are made. */
    ssd->commentbox->editbox.linkview = kitty_commentview_register();
    if (!midsession) {
        ssd->commentbox->column = 0;
        ssd->organizebutton = ctrl_pushbutton(s, KT_SP_ORG_BUTTON, NO_SHORTCUT,
                                              HELPCTX(kitty_session_folders),
                                              sessionsaver_handler, P(ssd));
        ssd->organizebutton->column = 1;
        ctrl_columns(s, 1, 100);
    } else {
        ssd->organizebutton = NULL;
    }

    /* "Close window on exit" and "Save settings on exit" are on Window >
     * Behaviour ("Closing the window" / "Remembering"): both decide what the
     * WINDOW does when its session ends, and the closing hook in window.c
     * treats "Save settings on exit" and "Remember window position and size" as a
     * pair. "Hide this session from the launcher" is on Session/Startup. */

    /* KiTTY: settings about the APPLICATION rather than this connection, in
     * their own box so they stop reading as session options. They ended up on
     * the Session panel because there is nowhere else for app-wide settings
     * yet; the KiTTY++ Settings tree is their home now, and both are genuinely
     * global: "Check for updates" is the [KiTTY] checkupdate key
     * (kitty_check_update_enabled), no longer CONF_check_update_startup. */
    /* The old-sessions switch used to sit here, in an "Application" box at
     * the foot of this panel, because there was nowhere else for it. It is
     * now Application > Migration - it is about the installation and its
     * history, not about this session. */
}

/* KiTTY: the pattern the "use a default" button fills in. ISO-style date so it
 * sorts, seconds because a session log without them is hard to correlate, and
 * a trailing space so the stamp does not run into the logged line. */
#define KITTY_LOGTIMESTAMP_DEFAULT "%Y-%m-%d %H:%M:%S "

/*
 * One button doing both halves of the same decision: with the field empty it
 * offers a working pattern, with the field set it clears it. The label always
 * shows which, so the button is never a surprise.
 */
static void logtimestamp_button_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                        void *data, int event)
{
    Conf *conf = (Conf *)data;
    const char *cur = conf_get_str(conf, CONF_logtimestamp);
    bool empty = (!cur || !*cur);

    if (event == EVENT_REFRESH) {
        dlg_label_change(ctrl, dlg, empty ? KT_LOGGING_USE_A_DEFAULT_TIMESTAMP
                                          : KT_CFG_LOG_CLEAR_TIMESTAMP);
    } else if (event == EVENT_ACTION) {
        conf_set_str(conf, CONF_logtimestamp,
                     empty ? KITTY_LOGTIMESTAMP_DEFAULT : "");
        /* NULL: refresh every control. The edit box above has to show the new
         * value, and this button's own label has to flip with it. */
        dlg_refresh(NULL, dlg);
    }
}

/* The Session/Logging panel. */
/* Two masters grey the rest of this panel; greying never changes a value, so
 * a greyed field keeps what it holds and is live again with it.
 *
 * - "Session logging" set to None greys every control below the radio group:
 *   the file name, what to do with an existing file, flush, header, the
 *   rotation and retention rows, the timestamp field and its button, and the
 *   SSH packet-log options (lognone_rows). None of them does anything while
 *   nothing is logged.
 * - Rotation and log retention also do nothing unless the log file name holds
 *   a time code (&Y &M &D &T): the rotation row and the two retention rows -
 *   label, box and unit each - are live only while logging is on AND the name
 *   has one (logtime_rows).
 *
 * logging_grey() works the whole panel's state out from the Conf, and both
 * masters' handlers call it on every change and when a session is loaded, so
 * neither master can undo what the other decided. The notes under the
 * controls stay readable either way, since they explain why. */
#define LOGTIME_ROW_CTRLS 9
static dlgcontrol *logtime_rows[LOGTIME_ROW_CTRLS];
static int logtime_nrows;
#define LOGNONE_ROW_CTRLS 12
static dlgcontrol *lognone_rows[LOGNONE_ROW_CTRLS];
static int lognone_nrows;

static void logging_grey(Conf *conf, dlgparam *dlg)
{
    bool on = conf_get_int(conf, CONF_logtype) != LGTYP_NONE;
    bool timed = on && kitty_logkeep_has_time_code(
        conf_get_filename(conf, CONF_logfilename));
    int i;
    for (i = 0; i < lognone_nrows; i++)
        kitty_dlg_enable(lognone_rows[i], dlg, on);
    for (i = 0; i < logtime_nrows; i++)
        kitty_dlg_enable(logtime_rows[i], dlg, timed);
}

static void logfilename_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                void *data, int event)
{
    conf_filesel_handler(ctrl, dlg, data, event);
    if (event == EVENT_REFRESH || event == EVENT_VALCHANGE)
        logging_grey((Conf *)data, dlg);
}

/* The logging-type radios: the stock handler first - on REFRESH it may fall
 * back to None when the saved type is not offered here, so the Conf is read
 * only after that handler has run. */
static void logtype_handler(dlgcontrol *ctrl, dlgparam *dlg,
                            void *data, int event)
{
    loggingbuttons_handler(ctrl, dlg, data, event);
    if (event == EVENT_REFRESH || event == EVENT_VALCHANGE)
        logging_grey((Conf *)data, dlg);
}

void scb_panel_logging(struct controlbox *b, bool midsession, int protocol)
{
    struct controlset *s;
    dlgcontrol *c;                     /* each control logging_grey() drives */

    /*
     * The Session/Logging panel.
     */
    ctrl_settitle(b, "Session/Logging", KT_LOGGING_OPTIONS_CONTROLLING_SESSION_LOGGING);

    s = ctrl_getset(b, "Session/Logging", "main", NULL);
    /*
     * The logging buttons change depending on whether SSH packet
     * logging can sensibly be available.
     */
    {
        const char *sshlogname, *sshrawlogname;
        if ((midsession && protocol == PROT_SSH) ||
            (!midsession && backend_vt_from_proto(PROT_SSH))) {
            sshlogname = KT_CFG_LOG_SSH_PACKETS;
            sshrawlogname = KT_CFG_LOG_SSH_PACKETS_RAW;
        } else {
            sshlogname = NULL;         /* this will disable both buttons */
            sshrawlogname = NULL;      /* this will just placate optimisers */
        }
        ctrl_radiobuttons(s, KT_LOGGING_SESSION_LOGGING, NO_SHORTCUT, 2,
                          HELPCTX(logging_main),
                          logtype_handler,
                          I(CONF_logtype),
                          KT_LOGGING_NONE, 't', I(LGTYP_NONE),
                          KT_LOGGING_PRINTABLE_OUTPUT, 'p', I(LGTYP_ASCII),
                          KT_LOGGING_ALL_SESSION_OUTPUT, 'l', I(LGTYP_DEBUG),
                          sshlogname, 's', I(LGTYP_PACKETS),
                          sshrawlogname, 'r', I(LGTYP_SSHRAW));
    }
    logtime_nrows = 0;
    lognone_nrows = 0;
    c = ctrl_filesel(s, KT_LOGGING_LOG_FILE_NAME, 'f',
                     FILTER_ALL_FILES, true, KT_LOGGING_SELECT_SESSION_LOG_FILE_NAME,
                     HELPCTX(logging_filename),
                     logfilename_handler, I(CONF_logfilename));
    lognone_rows[lognone_nrows++] = c;
    ctrl_text(s, KT_LOGGING_LOG_FILE_NAME_CAN_CONTAIN,
              HELPCTX(logging_filename));
    c = ctrl_radiobuttons(s, KT_LOGGING_WHAT_TO_DO, 'e', 1,
                          HELPCTX(logging_exists),
                          conf_radiobutton_handler, I(CONF_logxfovr),
                          KT_LOGGING_ALWAYS_OVERWRITE, I(LGXF_OVR),
                          KT_LOGGING_ALWAYS_APPEND_TO_THE_END, I(LGXF_APN),
                          KT_LOGGING_ASK_THE_USER_EVERY_TIME, I(LGXF_ASK));
    lognone_rows[lognone_nrows++] = c;
    c = ctrl_checkbox(s, KT_LOGGING_FLUSH_LOG_FILE_FREQUENTLY, 'u',
                      HELPCTX(logging_flush),
                      conf_checkbox_handler, I(CONF_logflush));
    lognone_rows[lognone_nrows++] = c;
    c = ctrl_checkbox(s, KT_LOGGING_INCLUDE_HEADER, 'i',
                      HELPCTX(logging_header),
                      conf_checkbox_handler, I(CONF_logheader));
    lognone_rows[lognone_nrows++] = c;
    /* Two columns so the unit sits AFTER the field, reading "every [ 0 ]
     * sec." The old one-line label "Log rotation delay (sec, 0=off)" was
     * clipped to "Log rotation delay (sec," - the edit box took half the
     * row and the rest of the label had nowhere to go. */
    /* "Automatic logrotation every [ 0 ] sec." on ONE baseline.
     *
     * All three parts are the same KIND of control on purpose. An editbox
     * with a label draws that label as a STATIC positioned differently
     * from the box's own text, so a trailing word ends up ~9px above the
     * words it belongs to - it reads as hanging in the air. An UNWRAPPED
     * ctrl_text is laid out as a borderless read-only edit box, and a
     * label-less ctrl_editbox is a bare edit box, so all three are
     * EDITHEIGHT boxes on the same row and their text lines up. */
    ctrl_columns(s, 3, 52, 24, 24);
    c = ctrl_text(s, KT_LOGGING_AUTOMATIC_LOGROTATION_EVERY, HELPCTX(kitty_log_rotation));
    c->column = 0;
    c->text.wrap = false;
    logtime_rows[logtime_nrows++] = c;
    c = ctrl_editbox(s, NULL, NO_SHORTCUT, 100,
                     HELPCTX(kitty_log_rotation),
                     conf_editbox_handler, I(CONF_logtimerotation), ED_INT);
    c->column = 1;
    logtime_rows[logtime_nrows++] = c;
    c = ctrl_text(s, KT_LOGGING_SEC, HELPCTX(kitty_log_rotation));
    c->column = 2;
    c->text.wrap = false;
    logtime_rows[logtime_nrows++] = c;
    ctrl_columns(s, 1, 100);
    ctrl_text(s, KT_LOGGING_0_OFF_THE_LOG_FILE,
              HELPCTX(kitty_log_rotation));
    /* Log retention (cyd01/KiTTY#439): "Delete logs after [ 0 ] days" and
     * "Keep logsize below [ 0 ] MB", built exactly like the rotation row
     * above and for the same reason - three same-kind boxes on one
     * baseline. Each row closes its own columns: the layout refuses a
     * three-column set that follows another without a one-column reset.
     * Greyed with the rotation row while the name has no time code or
     * nothing is logged (logging_grey above); kitty_logkeep.c refuses the
     * rule at run time as well. */
    ctrl_columns(s, 3, 52, 24, 24);
    c = ctrl_text(s, KT_LOGGING_DELETE_LOGS_AFTER, HELPCTX(kitty_log_rotation));
    c->column = 0;
    c->text.wrap = false;
    logtime_rows[logtime_nrows++] = c;
    c = ctrl_editbox(s, NULL, NO_SHORTCUT, 100,
                     HELPCTX(kitty_log_rotation),
                     conf_editbox_handler, I(CONF_logkeepdays), ED_INT);
    c->column = 1;
    logtime_rows[logtime_nrows++] = c;
    c = ctrl_text(s, KT_LOGGING_DAYS, HELPCTX(kitty_log_rotation));
    c->column = 2;
    c->text.wrap = false;
    logtime_rows[logtime_nrows++] = c;
    ctrl_columns(s, 1, 100);
    ctrl_columns(s, 3, 52, 24, 24);
    c = ctrl_text(s, KT_LOGGING_KEEP_LOGSIZE_BELOW, HELPCTX(kitty_log_rotation));
    c->column = 0;
    c->text.wrap = false;
    logtime_rows[logtime_nrows++] = c;
    c = ctrl_editbox(s, NULL, NO_SHORTCUT, 100,
                     HELPCTX(kitty_log_rotation),
                     conf_editbox_handler, I(CONF_logkeepmb), ED_INT);
    c->column = 1;
    logtime_rows[logtime_nrows++] = c;
    c = ctrl_text(s, KT_LOGGING_MB, HELPCTX(kitty_log_rotation));
    c->column = 2;
    c->text.wrap = false;
    logtime_rows[logtime_nrows++] = c;
    ctrl_columns(s, 1, 100);
    ctrl_text(s, KT_LOGGING_KEEP_NOTE_1, HELPCTX(kitty_log_rotation));
    ctrl_text(s, KT_LOGGING_KEEP_NOTE_2, HELPCTX(kitty_log_rotation));
    ctrl_text(s, KT_LOGGING_KEEP_NOTE_3, HELPCTX(kitty_log_rotation));
    c = ctrl_editbox(s, KT_LOGGING_TIMESTAMP_STRFTIME_FORMAT, NO_SHORTCUT, 100,
                     HELPCTX(kitty_logging_stamps),
                     conf_editbox_handler, I(CONF_logtimestamp), ED_STR);
    lognone_rows[lognone_nrows++] = c;
    /* One button, two jobs: fill in a working pattern when the field is
     * empty, clear it when it is not - so the feature can be tried, and
     * undone, without knowing strftime. Its label shows which it will do. */
    c = ctrl_pushbutton(s, KT_LOGGING_USE_A_DEFAULT_TIMESTAMP, NO_SHORTCUT,
                        HELPCTX(kitty_logging_stamps), logtimestamp_button_handler, P(NULL));
    lognone_rows[lognone_nrows++] = c;
    /* The file-name field above explains its &-codes; this one explained
     * nothing at all, so the only way to learn the format was to guess. */
    ctrl_text(s, KT_LOGGING_WRITTEN_AT_THE_START,
              HELPCTX(kitty_logging_stamps));

    if ((midsession && protocol == PROT_SSH) ||
        (!midsession && backend_vt_from_proto(PROT_SSH))) {
        s = ctrl_getset(b, "Session/Logging", "ssh",
                        KT_LOGGING_OPTIONS_SPECIFIC_TO_SSH_PACKET);
        /* Greyed only by "None" (logging_grey above), not by the other
         * logging types: they are kept as set whatever is logged. */
        c = ctrl_checkbox(s, KT_LOGGING_OMIT_KNOWN_PASSWORD_FIELDS, 'k',
                          HELPCTX(logging_ssh_omit_password),
                          conf_checkbox_handler, I(CONF_logomitpass));
        lognone_rows[lognone_nrows++] = c;
        c = ctrl_checkbox(s, KT_LOGGING_OMIT_SESSION_DATA, 'd',
                          HELPCTX(logging_ssh_omit_data),
                          conf_checkbox_handler, I(CONF_logomitdata));
        lognone_rows[lognone_nrows++] = c;
    }
}

/* The Session/Scripting panel (KiTTY rutty scripting). */


/* ---- Session > Broadcast: the broadcast key -------------------------------
 *
 * The field shows the key this session listens for: its own if set, otherwise
 * the install's generated one. It is LOCKED by default so it cannot be changed
 * by a stray keystroke - the key is the aiming mechanism, and a typo silently
 * stops every broadcast reaching this session.
 *
 * PuTTY's config framework has no generic "disable this control", so the lock is
 * enforced here: while locked, an edit is reverted on the spot. Pressing Edit
 * unlocks and relabels the button to Save; pressing Save writes the typed value
 * into the session and locks the field again. Unsaved edits live in the live
 * conf only, so they revert when the session is next loaded.
 */
static void kitty_bkey_box_handler(dlgcontrol *ctrl, dlgparam *dp,
                                   void *data, int event);

static void kitty_bkey_clear_handler(dlgcontrol *ctrl, dlgparam *dp,
                                     void *data, int event);

/* State for one config box. Allocated with ctrl_alloc so it lives and dies with
 * the controlbox: file-scope statics would be shared by two config boxes open at
 * once (two terminals in Change Settings), and the second one built would leave
 * the first pointing at controls that are not in its dialog. */
struct kitty_bkey_state {
    dlgcontrol *box;
    dlgcontrol *prov;    /* the "where this key came from" line */
    bool setting;        /* we are writing the box ourselves - see set_box */
};

/* Write the box WITHOUT it counting as a user edit.
 *
 * SetDlgItemText makes the edit control notify EN_CHANGE, which the config
 * framework turns into EVENT_VALCHANGE - indistinguishable from typing. This
 * field is the one place that DISPLAYS something other than what it stores (the
 * inherited key, when the session has none of its own), so that reflex wrote the
 * displayed key straight back as a custom key: Clear looked like it did nothing,
 * and any later visit to the page - returning to it, or loading a session -
 * turned an inheriting session into a custom one at the next save. The
 * notification is sent, not posted, so it arrives inside this call and a plain
 * flag is enough.
 */
static void kitty_bkey_set_box(struct kitty_bkey_state *st, dlgparam *dp,
                               const char *text)
{
    st->setting = true;
    dlg_editbox_set(st->box, dp, text);
    st->setting = false;
}

/* Update that line from what is STORED. Three states, and it moves: pressing
 * Clear must not leave "Custom key for this session" sitting under a field that
 * now shows the installation's key.
 *
 * WARNING: dlg_label_change on a CTRL_TEXT cannot change the control's HEIGHT - that
 * was fixed at layout time (windows/controls.c). All three wordings are
 * therefore kept to one line of similar length; a longer one would be cut off.
 */
static void kitty_bkey_update_prov(struct kitty_bkey_state *st,
                                  dlgparam *dp, Conf *conf)
{
    const char *own;
    if (!st || !st->prov || !conf) return;
    own = conf_get_str(conf, CONF_kitty_broadcast_key);
    if (own && *own)
        dlg_label_change(st->prov, dp,
                         KT_CFG_BROADCAST_KEY_CUSTOM);
    else if (kitty_broadcast_group_from_ini())
        dlg_label_change(st->prov, dp,
                         KT_CFG_BROADCAST_KEY_INI);
    else
        dlg_label_change(st->prov, dp,
                         KT_LOGGING_DEFAULT_KEY_GENERATED);
}

/* Put the key on the clipboard. The field is ordinary and selectable, but the
 * key is a long generated string and its whole purpose is to be carried to
 * another session or into kitty.ini - one click beats a careful drag. */
static void kitty_bkey_copy_handler(dlgcontrol *ctrl, dlgparam *dp,
                                    void *data, int event)
{
    Conf *conf = (Conf *)data;
    if (event != EVENT_ACTION) return;
    {
        const char *k = conf_get_str(conf, CONF_kitty_broadcast_key);
        if (!k || !*k) k = kitty_broadcast_group();     /* the install's key */
        SetTextToClipboard(k);
    }
}

static void kitty_broadcast_key_controls(struct controlbox *b, struct controlset *s)
{
    struct kitty_bkey_state *st = (struct kitty_bkey_state *)
        ctrl_alloc(b, sizeof(struct kitty_bkey_state));
    dlgcontrol *c;
    st->box = NULL; st->prov = NULL; st->setting = false;
    /* An ordinary edit box, like every other field on this page: selectable,
     * double-clickable, copyable - which is the whole point, since the key
     * exists to be carried elsewhere. An earlier version locked it behind an
     * Edit button, which made the value awkward to copy and gave one control the
     * full width of the page for no benefit.
     *
     * Field and button share a row (75/25) so neither sprawls. */
    /* The label goes on its OWN full-width line, and the row below holds a
     * label-less box and the button. With the label attached to the editbox the
     * two controls start at different heights - the box sits under its label
     * while the button starts at the top of the row - and the button appears to
     * float above the field. */
    ctrl_text(s, KT_LOGGING_BROADCAST_KEY, HELPCTX(kitty_broadcast_key));
    ctrl_columns(s, 3, 60, 20, 20);
    c = ctrl_editbox(s, NULL, NO_SHORTCUT, 100,
                     HELPCTX(kitty_broadcast_key), kitty_bkey_box_handler,
                     P(st), ED_STR);
    c->column = 0;
    st->box = c;
    c = ctrl_pushbutton(s, KT_LOGGING_COPY, NO_SHORTCUT,
                        HELPCTX(kitty_broadcast_key), kitty_bkey_copy_handler, P(st));
    c->column = 1;
    c = ctrl_pushbutton(s, KT_LOGGING_CLEAR, NO_SHORTCUT,
                        HELPCTX(kitty_broadcast_key), kitty_bkey_clear_handler, P(st));
    c->column = 2;
    ctrl_columns(s, 1, 100);
    /* WHERE the value in front of the user came from. Three states, decided
     * when the panel is built - it does not follow typing, and does not need
     * to: what matters is that the field is never a mystery string on open.
     * Typing makes it custom (Clear puts it back), so the wording is chosen
     * from what is stored, not from what the box currently shows. */
    /* Built with a full-length placeholder because the panel builder has no
     * Conf to read: the first EVENT_REFRESH replaces it with the real state.
     * The placeholder sets the control's HEIGHT, which cannot change later, so
     * it must be as long as the longest wording. */
    st->prov = ctrl_text(s, KT_LOGGING_DEFAULT_KEY_GENERATED, HELPCTX(kitty_broadcast_key));
}

static void kitty_bkey_box_handler(dlgcontrol *ctrl, dlgparam *dp,
                                   void *data, int event)
{
    struct kitty_bkey_state *st = (struct kitty_bkey_state *)ctrl->context.p;
    Conf *conf = (Conf *)data;
    if (event == EVENT_REFRESH) {
        const char *k = conf_get_str(conf, CONF_kitty_broadcast_key);
        /* Empty means "the install's key" - SHOW that, rather than an empty box
         * the user cannot copy anything out of. */
        kitty_bkey_set_box(st, dp, (k && *k) ? k : kitty_broadcast_group());
        kitty_bkey_update_prov(st, dp, conf);
    } else if (event == EVENT_VALCHANGE) {
        /* ANYTHING typed is a custom key, stored exactly as typed - even when it
         * equals the installation's own. Guessing intent from the text is the
         * dilemma this avoids: "follow the installation" is a separate ACTION
         * (the Clear button), not a string that happens to match. */
        char *typed;
        if (st->setting)
            return;              /* our own text, echoed back - not an edit */
        typed = dlg_editbox_get(ctrl, dp);
        conf_set_str(conf, CONF_kitty_broadcast_key, typed ? typed : "");
        sfree(typed);
        kitty_bkey_update_prov(st, dp, conf);
    }
}

/* Back to the installation's key: stores empty, which is what "no key of my
 * own" means everywhere else in the code. */
static void kitty_bkey_clear_handler(dlgcontrol *ctrl, dlgparam *dp,
                                     void *data, int event)
{
    struct kitty_bkey_state *st = (struct kitty_bkey_state *)ctrl->context.p;
    Conf *conf = (Conf *)data;
    if (event != EVENT_ACTION) return;
    conf_set_str(conf, CONF_kitty_broadcast_key, "");
    kitty_bkey_set_box(st, dp, kitty_broadcast_group());   /* inherited again */
    kitty_bkey_update_prov(st, dp, conf);   /* ...and the line stops showing custom */
}


/* ---- the script bridge key of this session ------------------------------
 * The same shape as the broadcast key above (label line, box + Copy +
 * Clear, one provenance line), with its own key: a session's script bridge
 * key is not its broadcast key. Empty stored = the installation's key. */

static void kitty_sbkey_update_prov(struct kitty_bkey_state *st,
                                    dlgparam *dp, Conf *conf)
{
    const char *own;
    if (!st || !st->prov || !conf) return;
    own = conf_get_str(conf, CONF_kitty_scriptbridge_key);
    if (own && *own)
        dlg_label_change(st->prov, dp, KT_SCRIPTING_SB_KEY_CUSTOM);
    else if (kitty_sbridge_install_key_stored())
        dlg_label_change(st->prov, dp, KT_SCRIPTING_SB_KEY_STORED);
    else
        dlg_label_change(st->prov, dp, KT_SCRIPTING_SB_KEY_DERIVED);
}

static void kitty_sbkey_box_handler(dlgcontrol *ctrl, dlgparam *dp,
                                    void *data, int event)
{
    struct kitty_bkey_state *st = (struct kitty_bkey_state *)ctrl->context.p;
    Conf *conf = (Conf *)data;
    if (event == EVENT_REFRESH) {
        const char *k = conf_get_str(conf, CONF_kitty_scriptbridge_key);
        /* empty = the installation's key: SHOWN, so it can be copied */
        kitty_bkey_set_box(st, dp, (k && *k) ? k : kitty_sbridge_install_key());
        kitty_sbkey_update_prov(st, dp, conf);
    } else if (event == EVENT_VALCHANGE) {
        /* anything typed is this session's own key; Clear goes back */
        char *typed;
        if (st->setting)
            return;
        typed = dlg_editbox_get(ctrl, dp);
        conf_set_str(conf, CONF_kitty_scriptbridge_key, typed ? typed : "");
        sfree(typed);
        kitty_sbkey_update_prov(st, dp, conf);
    }
}

static void kitty_sbkey_copy_handler(dlgcontrol *ctrl, dlgparam *dp,
                                     void *data, int event)
{
    Conf *conf = (Conf *)data;
    const char *k;
    if (event != EVENT_ACTION) return;
    k = conf_get_str(conf, CONF_kitty_scriptbridge_key);
    SetTextToClipboard((k && *k) ? k : kitty_sbridge_install_key());
}

static void kitty_sbkey_clear_handler(dlgcontrol *ctrl, dlgparam *dp,
                                      void *data, int event)
{
    struct kitty_bkey_state *st = (struct kitty_bkey_state *)ctrl->context.p;
    Conf *conf = (Conf *)data;
    if (event != EVENT_ACTION) return;
    conf_set_str(conf, CONF_kitty_scriptbridge_key, "");
    kitty_bkey_set_box(st, dp, kitty_sbridge_install_key());
    kitty_sbkey_update_prov(st, dp, conf);
}

static void kitty_sbridge_key_controls(struct controlbox *b, struct controlset *s)
{
    struct kitty_bkey_state *st = (struct kitty_bkey_state *)
        ctrl_alloc(b, sizeof(struct kitty_bkey_state));
    dlgcontrol *c;
    st->box = NULL; st->prov = NULL; st->setting = false;
    ctrl_text(s, KT_SCRIPTING_SB_KEY, HELPCTX(kitty_scriptbridge));
    ctrl_columns(s, 3, 60, 20, 20);
    c = ctrl_editbox(s, NULL, NO_SHORTCUT, 100, HELPCTX(kitty_scriptbridge),
                     kitty_sbkey_box_handler, P(st), ED_STR);
    c->column = 0;
    st->box = c;
    c = ctrl_pushbutton(s, KT_LOGGING_COPY, NO_SHORTCUT,
                        HELPCTX(kitty_scriptbridge), kitty_sbkey_copy_handler, P(st));
    c->column = 1;
    c = ctrl_pushbutton(s, KT_LOGGING_CLEAR, NO_SHORTCUT,
                        HELPCTX(kitty_scriptbridge), kitty_sbkey_clear_handler, P(st));
    c->column = 2;
    ctrl_columns(s, 1, 100);
    /* built with the longest wording: the line's height is fixed here */
    st->prov = ctrl_text(s, KT_SCRIPTING_SB_KEY_CUSTOM, HELPCTX(kitty_scriptbridge));
}

void scb_panel_scripting(struct controlbox *b, bool midsession)
{
    struct controlset *s;
    dlgcontrol *c;

    /*
     * The Session/Scripting panel (KiTTY rutty scripting). Placed under Session
     * to match upstream KiTTY's layout, immediately after Session/Logging so the
     * config treeview builds in a valid order (no implicit parent path).
     */
    ctrl_settitle(b, "Session/Scripting",
                  KT_SCRIPTING_OPTIONS_CONTROLLING_AUTOMATED_SCRIPTING);
    s = ctrl_getset(b, "Session/Scripting", "main",
                    KT_SCRIPTING_SEND_A_SCRIPT_FILE);
    ctrl_checkbox(s, KT_SCRIPTING_RUN_THE_SCRIPT_ON_CONNECT, NO_SHORTCUT,
                  HELPCTX(kitty_scriptfile), kitty_checkbox_int_handler,
                  I(CONF_script_mode));
    ctrl_filesel(s, KT_SCRIPTING_SCRIPT_FILE, NO_SHORTCUT,
                 FILTER_ALL_FILES, false, KT_SCRIPTING_SELECT_SCRIPT_FILE,
                 HELPCTX(kitty_scriptfile),
                 conf_filesel_handler, I(CONF_scriptfile));
    ctrl_checkbox(s, KT_SCRIPTING_WAIT_FOR_A_PROMPT_BEFORE, NO_SHORTCUT,
                  HELPCTX(kitty_scriptfile), kitty_checkbox_int_handler,
                  I(CONF_script_enable));
    /* Belongs to the WAIT feature above, not to CR/LF where it used to
     * sit: it skips the wait for the FIRST line only. */
    ctrl_checkbox(s, KT_SCRIPTING_EXCEPT_FOR_FIRST_COMMAND, NO_SHORTCUT,
                  HELPCTX(kitty_scriptfile), kitty_checkbox_int_handler,
                  I(CONF_script_except));
    ctrl_editbox(s, KT_SCRIPTING_WAIT_FOR_TEXT, NO_SHORTCUT, 60,
                 HELPCTX(kitty_scriptfile), conf_editbox_handler,
                 I(CONF_script_waitfor), ED_STR);
    ctrl_editbox(s, KT_SCRIPTING_HALT_ON_TEXT, NO_SHORTCUT, 60,
                 HELPCTX(kitty_scriptfile), conf_editbox_handler,
                 I(CONF_script_halton), ED_STR);
    ctrl_editbox(s, KT_SCRIPTING_LINE_DELAY_MS, NO_SHORTCUT, 30,
                 HELPCTX(kitty_scriptfile), conf_editbox_handler,
                 I(CONF_script_line_delay), ED_INT);
    ctrl_editbox(s, KT_SCRIPTING_TIMEOUT_S, NO_SHORTCUT, 30,
                 HELPCTX(kitty_scriptfile), conf_editbox_handler,
                 I(CONF_script_timeout), ED_INT);
    ctrl_editbox(s, KT_SCRIPTING_CHARACTER_DELAY_MS, NO_SHORTCUT, 30,
                 HELPCTX(kitty_scriptfile), conf_editbox_handler,
                 I(CONF_script_char_delay), ED_INT);
    ctrl_editbox(s, KT_SCRIPTING_START_OF_CONDITION_COMMENT_LINE, NO_SHORTCUT, 30,
                 HELPCTX(kitty_scriptfile), conf_editbox_handler,
                 I(CONF_script_cond_line), ED_STR);
    ctrl_radiobuttons(s, KT_SCRIPTING_CR_LF_TRANSLATION, NO_SHORTCUT, 4,
                      HELPCTX(kitty_scriptfile), conf_radiobutton_handler,
                      I(CONF_script_crlf),
                      KT_SCRIPTING_OFF,   NO_SHORTCUT, I(0),   /* SCRIPT_OFF  */
                      KT_CFG_SCRIPT_NOLF, NO_SHORTCUT, I(1),   /* SCRIPT_NOLF */
                      KT_CFG_SCRIPT_CR,    NO_SHORTCUT, I(2),   /* SCRIPT_CR   */
                      KT_CFG_SCRIPT_REC,   NO_SHORTCUT, I(3));
 /* SCRIPT_REC  */
    ctrl_checkbox(s, KT_SCRIPTING_USE_CONDITIONS_FROM_FILE, NO_SHORTCUT,
                  HELPCTX(kitty_scriptfile), kitty_checkbox_int_handler,
                  I(CONF_script_cond_use));
    /* The script bridge (kitty_scriptbridge.c): another program plays a
     * script through this engine. The level is the installation's
     * (Automation > Script bridge); this is the session's arm. */
    s = ctrl_getset(b, "Session/Scripting", "scriptbridge",
                    KT_SCRIPTING_SCRIPT_BRIDGE);
    ctrl_checkbox(s, KT_SCRIPTING_ACCEPT_SCRIPT_BRIDGE, NO_SHORTCUT,
                  HELPCTX(kitty_scriptbridge), conf_checkbox_handler,
                  I(CONF_kitty_accept_scriptbridge));
    ctrl_text(s, KT_SCRIPTING_SCRIPT_BRIDGE_NOTE, HELPCTX(kitty_scriptbridge));
    kitty_sbridge_key_controls(b, s);
    /* ---- receiving broadcasts: its own leaf under Session -----------
     * Scripting drives THIS session from a file; a broadcast is another
     * window typing into it. Separate concerns, separate panels - and
     * Scripting was carrying both boxes on one tall page. */
    ctrl_settitle(b, "Session/Broadcast",
                  KT_BROADCAST_OPTIONS_CONTROLLING_BROADCASTS);
    s = ctrl_getset(b, "Session/Broadcast", "broadcast",
                    KT_SCRIPTING_ACCEPT_BROADCASTS_FROM_OTHER_KITTY);
    ctrl_checkbox(s, KT_SCRIPTING_ACCEPT_BROADCAST_MESSAGES, NO_SHORTCUT,
                  HELPCTX(kitty_sendcmd), conf_checkbox_handler,
                  I(CONF_kitty_accept_broadcast));
    ctrl_text(s, KT_SCRIPTING_ANOTHER_KITTY_CAN_TYPE_INTO,
              HELPCTX(kitty_sendcmd));
    /* The installation's master switch is an application setting; the
     * note shows where. From the start-up window the button jumps there
     * (the same mechanism as the Certificate Authorities jump on Host
     * keys). A running terminal's Change Settings window has no
     * Application tab (scb_panel_kitty_settings builds nothing
     * mid-session), so there the button is not created at all and a
     * second note shows where the leaf is instead. */
    ctrl_text(s, KT_CFG_BROADCAST_GLOBAL_NOTE, HELPCTX(kitty_sendcmd));
    if (midsession) {
        ctrl_text(s, KT_CFG_BROADCAST_GLOBAL_MIDSESSION, HELPCTX(kitty_sendcmd));
    } else {
        ctrl_columns(s, 2, 50, 50);
        c = ctrl_pushbutton(s, KT_CFG_BROADCAST_GLOBAL_JUMP, NO_SHORTCUT,
                            HELPCTX(kitty_sendcmd),
                            kitty_global_jump_handler, P(KSET_PATH("Automation/Broadcast")));
        c->column = 0;
        ctrl_columns(s, 1, 100);
    }
    ctrl_text(s, KT_SCRIPTING_ONLY_MESSAGES_CARRYING_THE_KEY,
              HELPCTX(kitty_sendcmd));
    kitty_broadcast_key_controls(b, s);

    /* KiTTY: the Session/Startup panel - how a session can be STARTED from
     * outside its own window. Its tags (hknet/KiTTY#60) start it from
     * Manage Sessions with the others of a tag. */
    ctrl_settitle(b, "Session/Startup",
                  KT_STARTUP_OPTIONS_CONTROLLING_HOW_THIS_SESSION);
    s = ctrl_getset(b, "Session/Startup", "tags", KT_STARTUP_TAGS_GROUP);
    kitty_tags_controls(s);
#ifdef MOD_LAUNCHER
    /* The launcher global hotkey, moved here from Window/Behaviour: a
     * machine-wide launch key is a session-startup concern, and Behaviour
     * had grown past the dialog's command buttons. */
    s = ctrl_getset(b, "Session/Startup", "launcher_hotkey",
                    KT_STARTUP_KITTY_LAUNCHER_GLOBAL_HOTKEY);
    ctrl_checkbox(s, KT_STARTUP_ENABLE_GLOBAL_HOTKEY, NO_SHORTCUT,
                  HELPCTX(kitty_launcher), conf_checkbox_handler,
                  I(CONF_launcher_global_hotkey_enabled));
    ctrl_editbox(s, KT_STARTUP_HOTKEY, NO_SHORTCUT, 40,
                 HELPCTX(kitty_launcher), conf_editbox_handler,
                 I(CONF_launcher_global_hotkey), ED_STR);
    ctrl_pushbutton(s, KT_STARTUP_CHECK_HOTKEY_AVAILABILITY, NO_SHORTCUT,
                    HELPCTX(kitty_launcher), kitty_launcher_hotkey_check_handler,
                    I(0));
    ctrl_text(s, KT_STARTUP_EXAMPLE_CTRL_ALT_K,
              HELPCTX(kitty_launcher));
    s = ctrl_getset(b, "Session/Startup", "launcher_config",
                    KT_STARTUP_LAUNCHER_CONFIGURATION);
    /* KiTTY: exclude this session from the kitty -launcher tray menu.
     * Moved here from the Session panel - it configures the launcher's
     * view of the session, not the session itself. */
    ctrl_checkbox(s, KT_SESSION_HIDE_THIS_SESSION, NO_SHORTCUT,
                  HELPCTX(kitty_hide_launcher), conf_checkbox_handler,
                  I(CONF_launcherhide));
#endif
}

/* Terminal/Notifications, "Desktop notifications": Off / When not focused /
 * Always, stored as HostNotify 0 / 1 / 2 (the item id is the value). */
static void kitty_hostnotify_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                     void *data, int event)
{
    Conf *conf = (Conf *)data;
    if (event == EVENT_REFRESH) {
        /* The value first: refilling the list sends a SELCHANGE. */
        int v = conf_get_int(conf, ctrl->context.i);
        if (v < 0 || v > 2)
            v = 1;
        dlg_update_start(ctrl, dlg);
        dlg_listbox_clear(ctrl, dlg);
        dlg_listbox_addwithid(ctrl, dlg, KT_FEATURES_HOSTNOTIFY_OFF, 0);
        dlg_listbox_addwithid(ctrl, dlg, KT_FEATURES_HOSTNOTIFY_UNFOCUSED, 1);
        dlg_listbox_addwithid(ctrl, dlg, KT_FEATURES_HOSTNOTIFY_ALWAYS, 2);
        dlg_listbox_select(ctrl, dlg, v);
        dlg_update_done(ctrl, dlg);
    } else if (event == EVENT_SELCHANGE) {
        int i = dlg_listbox_index(ctrl, dlg);
        conf_set_int(conf, ctrl->context.i,
                     i < 0 ? 1 : dlg_listbox_getid(ctrl, dlg, i));
    }
}

/* Connection > Reconnect options: "Retries after a failed login" -
 * 0 = as in KiTTY++ Settings, 1 = never (hknet/KiTTY#66) */
static void kitty_reconnect_login_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                          void *data, int event)
{
    Conf *conf = (Conf *)data;
    if (event == EVENT_REFRESH) {
        /* The value first: refilling the list sends a SELCHANGE. */
        int v = conf_get_int(conf, ctrl->context.i) ? 1 : 0;
        dlg_update_start(ctrl, dlg);
        dlg_listbox_clear(ctrl, dlg);
        dlg_listbox_addwithid(ctrl, dlg, KT_RC_SESS_ASSETTINGS, 0);
        dlg_listbox_addwithid(ctrl, dlg, KT_RC_SESS_NEVER, 1);
        dlg_listbox_select(ctrl, dlg, v);
        dlg_update_done(ctrl, dlg);
    } else if (event == EVENT_SELCHANGE) {
        int i = dlg_listbox_index(ctrl, dlg);
        conf_set_int(conf, ctrl->context.i,
                     i < 0 ? 0 : dlg_listbox_getid(ctrl, dlg, i));
    }
}

/* The Terminal panel and its Keyboard/Bell/Features sub-panels. */
void scb_panel_terminal(struct controlbox *b)
{
    struct controlset *s;

    /*
     * The Terminal panel.
     */
    ctrl_settitle(b, "Terminal", KT_TERMINAL_OPTIONS_CONTROLLING_THE_TERMINAL_EMULATION);

    s = ctrl_getset(b, "Terminal", "general", KT_TERMINAL_SET_VARIOUS_TERMINAL_OPTIONS);
    ctrl_checkbox(s, KT_TERMINAL_AUTO_WRAP_MODE_INITIALLY, 'w',
                  HELPCTX(terminal_autowrap),
                  conf_checkbox_handler, I(CONF_wrap_mode));
    ctrl_checkbox(s, KT_TERMINAL_DEC_ORIGIN_MODE_INITIALLY, 'd',
                  HELPCTX(terminal_decom),
                  conf_checkbox_handler, I(CONF_dec_om));
    ctrl_checkbox(s, KT_TERMINAL_IMPLICIT_CR_IN_EVERY_LF, 'r',
                  HELPCTX(terminal_lfhascr),
                  conf_checkbox_handler, I(CONF_lfhascr));
    ctrl_checkbox(s, KT_TERMINAL_IMPLICIT_LF_IN_EVERY_CR, 'f',
                  HELPCTX(terminal_crhaslf),
                  conf_checkbox_handler, I(CONF_crhaslf));
    ctrl_checkbox(s, KT_TERMINAL_USE_BACKGROUND_COLOUR_TO_ERASE, 'e',
                  HELPCTX(terminal_bce),
                  conf_checkbox_handler, I(CONF_bce));
    ctrl_checkbox(s, KT_TERMINAL_ENABLE_BLINKING_TEXT, 'n',
                  HELPCTX(terminal_blink),
                  conf_checkbox_handler, I(CONF_blinktext));
    ctrl_editbox(s, KT_TERMINAL_ANSWERBACK_TO_E, 's', 100,
                 HELPCTX(terminal_answerback),
                 conf_editbox_handler, I(CONF_answerback), ED_STR);

    s = ctrl_getset(b, "Terminal", "ldisc", KT_TERMINAL_LINE_DISCIPLINE_OPTIONS);
    ctrl_radiobuttons(s, KT_TERMINAL_LOCAL_ECHO, 'l', 3,
                      HELPCTX(terminal_localecho),
                      conf_radiobutton_handler,I(CONF_localecho),
                      KT_TERMINAL_AUTO, I(AUTO),
                      KT_TERMINAL_FORCE, I(FORCE_ON),
                      KT_TERMINAL_FORCE_OFF, I(FORCE_OFF));
    ctrl_radiobuttons(s, KT_TERMINAL_LOCAL_LINE_EDITING, 't', 3,
                      HELPCTX(terminal_localedit),
                      conf_radiobutton_handler,I(CONF_localedit),
                      KT_TERMINAL_AUTO, I(AUTO),
                      KT_TERMINAL_FORCE, I(FORCE_ON),
                      KT_TERMINAL_FORCE_OFF, I(FORCE_OFF));

    s = ctrl_getset(b, "Terminal", "printing", KT_TERMINAL_REMOTE_CONTROLLED_PRINTING);
    ctrl_combobox(s, KT_TERMINAL_PRINTER_TO_SEND_ANSI_PRINTER, 'p', 100,
                  HELPCTX(terminal_printing),
                  printerbox_handler, P(NULL), P(NULL));
#ifdef MOD_PRINTCLIP
    ctrl_checkbox(s, KT_TERMINAL_PRINT_TO_CLIPBOARD_INSTEAD, NO_SHORTCUT,
                  HELPCTX(kitty_printclip), kitty_printclip_handler,
                  I(CONF_printclip));
#endif

    /*
     * The Terminal/Keyboard panel.
     */
    ctrl_settitle(b, "Terminal/Keyboard",
                  KT_KEYBOARD_OPTIONS_CONTROLLING_THE_EFFECTS);

    s = ctrl_getset(b, "Terminal/Keyboard", "mappings",
                    KT_KEYBOARD_CHANGE_THE_SEQUENCES_SENT_BY);
    ctrl_radiobuttons(s, KT_KEYBOARD_THE_BACKSPACE_KEY, 'b', 2,
                      HELPCTX(keyboard_backspace),
                      conf_radiobutton_bool_handler,
                      I(CONF_bksp_is_delete),
                      KT_KEYBOARD_CONTROL_H, I(0), KT_KEYBOARD_CONTROL_127, I(1));
    ctrl_radiobuttons(s, KT_KEYBOARD_THE_HOME_AND_END_KEYS, 'e', 3,
                      HELPCTX(keyboard_homeend),
                      conf_radiobutton_handler,
                      I(CONF_rxvt_homeend),
                      KT_KEYBOARD_STANDARD, I(HOMEEND_STANDARD),
                      KT_KEYBOARD_RXVT, I(HOMEEND_RXVT),
                      KT_KEYBOARD_URXVT, I(HOMEEND_URXVT),
                      KT_KEYBOARD_HOMEEND_XTERM, I(HOMEEND_XTERM),
                      KT_KEYBOARD_FREEBSD, I(HOMEEND_FREEBSD));
    ctrl_radiobuttons(s, KT_KEYBOARD_THE_FUNCTION_KEYS_AND_KEYPAD, 'f', 4,
                      HELPCTX(keyboard_funkeys),
                      conf_radiobutton_handler,
                      I(CONF_funky_type),
                      KT_KEYBOARD_ESC_N, I(FUNKY_TILDE),
                      KT_KEYBOARD_LINUX, I(FUNKY_LINUX),
                      KT_KEYBOARD_XTERM_R6, I(FUNKY_XTERM),
                      KT_KEYBOARD_VT400, I(FUNKY_VT400),
                      KT_KEYBOARD_VT100, I(FUNKY_VT100P),
                      KT_KEYBOARD_SCO, I(FUNKY_SCO),
                      KT_KEYBOARD_XTERM_216, I(FUNKY_XTERM_216));
    ctrl_radiobuttons(s, KT_KEYBOARD_SHIFT_CTRL_ALT, 'w', 2,
                      HELPCTX(keyboard_sharrow),
                      conf_radiobutton_handler,
                      I(CONF_sharrow_type),
                      KT_KEYBOARD_CTRL_TOGGLES_APP_MODE, I(SHARROW_APPLICATION),
                      KT_KEYBOARD_XTERM_STYLE_BITMAP, I(SHARROW_BITMAP));
    ctrl_radiobuttons(s, KT_KEYBOARD_WORD_NAVIGATION_LEFT_RIGHT_ARROWS, 'v', 3,
                      HELPCTX(kitty_wordnav),
                      conf_radiobutton_handler,
                      I(CONF_word_nav_modifier),
                      KT_KEYBOARD_ALT, I(WORDNAV_ALT),
                      KT_KEYBOARD_CTRL, I(WORDNAV_CTRL),
                      KT_KEYBOARD_BOTH, I(WORDNAV_BOTH));
    ctrl_checkbox(s, KT_KEYBOARD_ENTER_KEY_SENDS_CR_LF, NO_SHORTCUT,
                  HELPCTX(kitty_crlf), kitty_checkbox_int_handler,
                  I(CONF_enter_sends_crlf));
    ctrl_checkbox(s, KT_KEYBOARD_SHIFT_ENTER_SENDS_LF, NO_SHORTCUT,
                  HELPCTX(kitty_shiftenterlf), kitty_checkbox_int_handler,
                  I(CONF_shift_enter_lf));
#ifdef MOD_DISABLEALTGR
    /* KiTTY: this TURNS AltGr OFF - measured, after the label first shipped
     * claiming the opposite. PuTTY already composes AltGr correctly: the key
     * handler treats a keystroke as Alt only when right-Alt is NOT down
     * (window.c, both the KF_ALTDOWN and the key_down tests), which is what
     * lets AltGr+Q produce "@" out of the box. Clearing the right-Alt state -
     * classic KiTTY's one-line implementation - removes that exemption, so
     * right Alt behaves like left Alt and composition stops.
     *
     * Worth having for anyone who wants Alt shortcuts from EITHER Alt key and
     * never composes; it is not a fix for AltGr, it is the off switch. */
    /* Short on purpose: the long form clipped at the panel's right edge
     * (caught by the documentation screenshots); the text below carries
     * the detail. */
    ctrl_checkbox(s, KT_KEYBOARD_DISABLE_ALTGR_ACTS_AS_PLAIN,
                  NO_SHORTCUT, HELPCTX(kitty_altgr), kitty_checkbox_int_handler,
                  I(CONF_disablealtgr));
    ctrl_text(s, KT_KEYBOARD_OFF_DEFAULT_ALTGR_COMPOSES_CHARACTERS,
              HELPCTX(kitty_altgr));
#endif

    /* KiTTY: the application-keypad pair is its own leaf, which gives the
     * key-mapping block above the room the extra rows need. */
    ctrl_settitle(b, "Terminal/Keyboard/App Keypad & Cursor",
                  KT_KEYBOARD_OPTIONS_CONTROLLING_THE_APPLICATION_KEYPAD);
    s = ctrl_getset(b, "Terminal/Keyboard/App Keypad & Cursor", "appkeypad",
                    KT_KEYBOARD_APPLICATION_KEYPAD_SETTINGS);
    ctrl_radiobuttons(s, KT_KEYBOARD_INITIAL_STATE_OF_CURSOR_KEYS, 'r', 3,
                      HELPCTX(keyboard_appcursor),
                      conf_radiobutton_bool_handler,
                      I(CONF_app_cursor),
                      KT_KEYBOARD_NORMAL, I(0), KT_KEYBOARD_APPLICATION, I(1));
    ctrl_radiobuttons(s, KT_KEYBOARD_INITIAL_STATE_OF_NUMERIC_KEYPAD, 'n', 3,
                      HELPCTX(keyboard_appkeypad),
                      numeric_keypad_handler, P(NULL),
                      KT_KEYBOARD_NORMAL, I(0), KT_KEYBOARD_APPLICATION, I(1), KT_KEYBOARD_NETHACK, I(2));

    /*
     * The Terminal/Bell panel.
     */
    ctrl_settitle(b, "Terminal/Bell",
                  KT_BELL_OPTIONS_CONTROLLING_THE_TERMINAL_BELL);

    s = ctrl_getset(b, "Terminal/Bell", "style", KT_BELL_SET_THE_STYLE_OF_BELL);
    ctrl_radiobuttons(s, KT_BELL_ACTION_TO_HAPPEN_WHEN, 'b', 1,
                      HELPCTX(bell_style),
                      conf_radiobutton_handler, I(CONF_beep),
                      KT_BELL_NONE_BELL_DISABLED, I(BELL_DISABLED),
                      KT_BELL_MAKE_DEFAULT_SYSTEM_ALERT_SOUND, I(BELL_DEFAULT),
                      KT_BELL_VISUAL_BELL_FLASH_WINDOW, I(BELL_VISUAL));
    ctrl_checkbox(s, KT_BELL_PUT_WINDOW_IN_FOREGROUND, NO_SHORTCUT,
                  HELPCTX(kitty_fgbell), conf_checkbox_handler,
                  I(CONF_foreground_on_bell));

    s = ctrl_getset(b, "Terminal/Bell", "overload",
                    KT_BELL_CONTROL_THE_BELL_OVERLOAD_BEHAVIOUR);
    ctrl_checkbox(s, KT_BELL_BELL_IS_TEMPORARILY_DISABLED_WHEN, 'd',
                  HELPCTX(bell_overload),
                  conf_checkbox_handler, I(CONF_bellovl));
    ctrl_editbox(s, KT_BELL_OVER_USE_MEANS_THIS_MANY, 'm', 20,
                 HELPCTX(bell_overload),
                 conf_editbox_handler, I(CONF_bellovl_n), ED_INT);

    static const struct conf_editbox_handler_type conf_editbox_tickspersec = {
        .type = EDIT_FIXEDPOINT, .denominator = TICKSPERSEC};

    ctrl_editbox(s, KT_BELL_IN_THIS_MANY_SECONDS, 't', 20,
                 HELPCTX(bell_overload),
                 conf_editbox_handler, I(CONF_bellovl_t),
                 CP(&conf_editbox_tickspersec));
    ctrl_text(s, KT_BELL_THE_BELL_IS_RE_ENABLED,
              HELPCTX(bell_overload));
    ctrl_editbox(s, KT_BELL_SECONDS_OF_SILENCE_REQUIRED, 's', 20,
                 HELPCTX(bell_overload),
                 conf_editbox_handler, I(CONF_bellovl_s),
                 CP(&conf_editbox_tickspersec));

    /*
     * The Terminal/Features panel.
     */
    ctrl_settitle(b, "Terminal/Features",
                  KT_FEATURES_ENABLING_AND_DISABLING_ADVANCED_TERMINAL);

    s = ctrl_getset(b, "Terminal/Features", "main", NULL);
    /* KiTTY: the answer to CSI c (term_da1_answer), first on the panel */
    ctrl_checkbox(s, KT_FEATURES_REPORT_VT220, NO_SHORTCUT,
                  HELPCTX(kitty_reportvt220), conf_checkbox_handler,
                  I(CONF_report_vt220));
    ctrl_checkbox(s, KT_FEATURES_DISABLE_APPLICATION_CURSOR_KEYS_MODE, 'u',
                  HELPCTX(features_application),
                  conf_checkbox_handler, I(CONF_no_applic_c));
    ctrl_checkbox(s, KT_FEATURES_DISABLE_APPLICATION_KEYPAD_MODE, 'k',
                  HELPCTX(features_application),
                  conf_checkbox_handler, I(CONF_no_applic_k));
    ctrl_checkbox(s, KT_FEATURES_DISABLE_XTERM_STYLE_MOUSE_REPORTING, 'x',
                  HELPCTX(features_mouse),
                  conf_checkbox_handler, I(CONF_no_mouse_rep));
    ctrl_checkbox(s, KT_FEATURES_DISABLE_REMOTE_CONTROLLED_TERMINAL_RESIZING, 's',
                  HELPCTX(features_resize),
                  conf_checkbox_handler,
                  I(CONF_no_remote_resize));
    ctrl_checkbox(s, KT_FEATURES_DISABLE_SWITCHING_TO_ALTERNATE_TERMINAL, 'w',
                  HELPCTX(features_altscreen),
                  conf_checkbox_handler, I(CONF_no_alt_screen));
    ctrl_checkbox(s, KT_FEATURES_DISABLE_REMOTE_CONTROLLED_WINDOW_TITLE, 't',
                  HELPCTX(features_retitle),
                  conf_checkbox_handler,
                  I(CONF_no_remote_wintitle));
    /* KiTTY: "Host-Title" answers the title the host set, "Full
     * Display-Title" the title as shown (terminal.c, CSI 20/21 t). Two
     * columns: four abreast do not fit. */
    ctrl_radiobuttons(s, KT_FEATURES_RESPONSE_TO_REMOTE_TITLE_QUERY, 'q', 2,
                      HELPCTX(features_qtitle),
                      conf_radiobutton_handler,
                      I(CONF_remote_qtitle_action),
                      KT_LOGGING_NONE, I(TITLE_NONE),
                      KT_FEATURES_EMPTY_STRING, I(TITLE_EMPTY),
                      KT_FEATURES_WINDOW_TITLE, I(TITLE_REAL),
                      KT_FEATURES_FULL_DISPLAY_TITLE, I(TITLE_FULL));
    ctrl_checkbox(s, KT_FEATURES_DISABLE_REMOTE_CONTROLLED_CLEARING, 'e',
                  HELPCTX(features_clearscroll),
                  conf_checkbox_handler,
                  I(CONF_no_remote_clearscroll));
    ctrl_checkbox(s, KT_FEATURES_DISABLE_DESTRUCTIVE_BACKSPACE_ON_SERVER,'b',
                  HELPCTX(features_dbackspace),
                  conf_checkbox_handler, I(CONF_no_dbackspace));
    ctrl_checkbox(s, KT_FEATURES_DISABLE_REMOTE_CONTROLLED_CHARACTER_SET,
                  'r', HELPCTX(features_charset), conf_checkbox_handler,
                  I(CONF_no_remote_charset));
    ctrl_checkbox(s, KT_FEATURES_DISABLE_ARABIC_TEXT_SHAPING,
                  'l', HELPCTX(features_arabicshaping), conf_checkbox_handler,
                  I(CONF_no_arabicshaping));
    ctrl_checkbox(s, KT_FEATURES_DISABLE_BIDIRECTIONAL_TEXT_DISPLAY,
                  'd', HELPCTX(features_bidi), conf_checkbox_handler,
                  I(CONF_no_bidi));
    ctrl_checkbox(s, KT_FEATURES_DISABLE_BRACKETED_PASTE_MODE,
                  'p', HELPCTX(features_bracketed_paste), conf_checkbox_handler,
                  I(CONF_no_bracketed_paste));
    ctrl_checkbox(s, KT_FEATURES_DISABLE_FOCUS_REPORTING, NO_SHORTCUT,
                  HELPCTX(kitty_nofocusrep), conf_checkbox_handler,
                  I(CONF_no_focus_rep));
    /* 0 switches the mode off; the upper bound is applied where the
     * value is used (terminal.c), like the other plain number boxes. */
    ctrl_editbox(s, KT_FEATURES_SYNC_OUTPUT_MAX_HOLD, NO_SHORTCUT, 20,
                 HELPCTX(kitty_syncoutput), conf_editbox_handler,
                 I(CONF_sync_output_hold_ms), ED_INT);

    /* What the shell on the host reports about itself: prompt marks
     * (OSC 133) and contexts (OSC 3008), a panel of their own below
     * Terminal, out of Features. OSC 7 stays on Connection >
     * File-Transfer-Settings, paired with the fixed upload directory it
     * excludes; a line here points there. */
    ctrl_settitle(b, "Terminal/Shell Integration",
                  KT_FEATURES_SHELLINT_GROUP);
    s = ctrl_getset(b, "Terminal/Shell Integration", "shellint", NULL);
    ctrl_checkbox(s, KT_FEATURES_FAILED_MARKS, NO_SHORTCUT,
                  HELPCTX(kitty_failedmarks), conf_checkbox_handler,
                  I(CONF_failed_marks));
    ctrl_checkbox(s, KT_FEATURES_CTX_ROOT_FRAME, NO_SHORTCUT,
                  HELPCTX(kitty_ctxrootframe), conf_checkbox_handler,
                  I(CONF_ctx3008_root_frame));
    ctrl_checkbox(s, KT_FEATURES_CTX_ROOT_TINT, NO_SHORTCUT,
                  HELPCTX(kitty_ctxroottint), conf_checkbox_handler,
                  I(CONF_ctx3008_root_tint));
    ctrl_text(s, KT_FEATURES_SHELLINT_OSC7, HELPCTX(kitty_transfers_remote));

    /* Notifications from the host (OSC 9, 777 and 99, a program's status
     * OSC 7501 too, a failed command OSC 3008) and taskbar progress
     * (OSC 9;4): a panel of their own below Terminal, out of Features
     * (kitty/kitty_hostnotify.c). The droplist takes the full width, so
     * its label sits above it and is never cut. */
    ctrl_settitle(b, "Terminal/Notifications",
                  KT_FEATURES_HOSTNOTIFY_GROUP);
    s = ctrl_getset(b, "Terminal/Notifications", "hostnotify", NULL);
    ctrl_droplist(s, KT_FEATURES_HOSTNOTIFY, NO_SHORTCUT, 100,
                  HELPCTX(kitty_hostnotify), kitty_hostnotify_handler,
                  I(CONF_host_notify));
    ctrl_checkbox(s, KT_FEATURES_CTX_FAIL_NOTICE, NO_SHORTCUT,
                  HELPCTX(kitty_ctxfailnotice), conf_checkbox_handler,
                  I(CONF_ctx3008_fail_notice));
    ctrl_checkbox(s, KT_FEATURES_CTX_BREADCRUMB, NO_SHORTCUT,
                  HELPCTX(kitty_ctxbreadcrumb), conf_checkbox_handler,
                  I(CONF_ctx3008_breadcrumb));
    ctrl_checkbox(s, KT_FEATURES_TASKBAR_PROGRESS, NO_SHORTCUT,
                  HELPCTX(kitty_taskbarprogress), conf_checkbox_handler,
                  I(CONF_taskbar_progress));

    /* Inline images, one switch per protocol: a panel of their own below
     * Terminal, out of Features. */
    ctrl_settitle(b, "Terminal/Image Protocols", KT_FEATURES_IMAGES_GROUP);
    s = ctrl_getset(b, "Terminal/Image Protocols", "images", NULL);
    ctrl_checkbox(s, KT_FEATURES_KITTY_GRAPHICS, NO_SHORTCUT,
                  HELPCTX(kitty_kittygraphics), conf_checkbox_handler,
                  I(CONF_kitty_graphics));
    ctrl_checkbox(s, KT_FEATURES_ITERM_IMAGES, NO_SHORTCUT,
                  HELPCTX(kitty_itermimages), conf_checkbox_handler,
                  I(CONF_iterm_images));
    ctrl_checkbox(s, KT_FEATURES_SIXEL_IMAGES, NO_SHORTCUT,
                  HELPCTX(kitty_sixelimages), conf_checkbox_handler,
                  I(CONF_sixel_images));
#ifdef MOD_FAR2L
    /* far2l's pictures, moved here from the Remote clipboard panel:
     * both image switches in one place. */
    ctrl_checkbox(s, KT_REMOTE_CLIPBOARD_SHOW_FAR2L_IMAGES, NO_SHORTCUT,
                  HELPCTX(kitty_far2l_images),
                  conf_checkbox_handler, I(CONF_far2l_images));
#endif
}

/* The Window panel and its Appearance/Behaviour sub-panels, plus the
 * KiTTY Transparency/Hyperlinks/position+icon/Background-image panels. */
/* Window/Hyperlinks: put KiTTY's shipped URL pattern back into the
 * custom-regex field. Confirmed first - the button OVERWRITES whatever the
 * field holds, and a hand-built regex is real work. Written to the conf and
 * then refreshed into the field, so the display and the store agree. */
static void kitty_urlregex_reset_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                         void *data, int event)
{
    extern const char *urlhack_default_regex;   /* kitty/url/urlhack.c */
    Conf *conf = (Conf *)data;
    if (event != EVENT_ACTION)
        return;
    if (!kitty_confirm_box(GetActiveWindow(),
                           KT_CAP_RESET_URL_REGEX,
                           KT_CFG_RESET_URL_REGEX_Q, NULL))
        return;
    conf_set_str(conf, CONF_url_regex, urlhack_default_regex);
    dlg_refresh(NULL, dlg);
}

/* Window/Hyperlinks: the line under the custom-regex field. Blank while the
 * field compiles (an empty field included), the engine's error in red while
 * it does not. Nothing is refused: the field has no Apply, the text stays as
 * typed, and a session started with it falls back to the default pattern
 * (kitty/url/urlhack.c). Built with " ", so it holds one line. */
static dlgcontrol *kitty_urlregex_note = NULL;

static void kitty_urlregex_note_update(dlgparam *dlg, const char *pattern)
{
    const char *err;
    char *line;
    HWND h = kitty_dlg_ctrl_hwnd(dlg, kitty_urlregex_note);
    if (!h)
        return;                         /* not on screen: the next refresh */
    err = kitty_urlregex_error(pattern);
    if (!err) {
        dlg_label_change(kitty_urlregex_note, dlg, " ");
        return;
    }
    line = dupprintf(KT_HYPERLINKS_REGEX_ERROR_FMT, err);
    dlg_label_change(kitty_urlregex_note, dlg, line);
    sfree(line);
    kitty_theme_mark_ink(h, KITTY_INK_BAD);
}

/* The field itself stores as any string field does (conf_editbox_handler);
 * each refresh and each change then checks the stored text. */
static void kitty_urlregex_field_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                         void *data, int event)
{
    conf_editbox_handler(ctrl, dlg, data, event);
    if (event == EVENT_REFRESH || event == EVENT_VALCHANGE)
        kitty_urlregex_note_update(dlg, conf_get_str((Conf *)data,
                                                     CONF_url_regex));
}

/* KiTTY: does the Background leaf (transparency + background image) exist? */
static bool scb_background_leaf_wanted(void)
{
    if (GetTransparencyFlag())
        return true;
#ifdef MOD_BACKGROUNDIMAGE
    if (GetBackgroundImageFlag())
        return true;
#endif
    return false;
}

/*
 * KiTTY: the Window branch of the Category tree, in display order.
 *
 * A leaf appears in the tree where its title set is created, so the order of
 * the whole branch is decided here and nowhere else; the panel functions below
 * only add their control sets to these paths. A path is what the tree shows,
 * component for component; renamed panels keep their old path as an alias
 * (kitty_panel_path.h). A leaf whose feature is switched off is not created
 * at all.
 */
static void scb_window_tree(struct controlbox *b)
{
    char *str;

    str = dupprintf(KT_CFG_APPEARANCE_TITLE_FMT, SCB_TITLE_APPNAME);
    ctrl_settitle(b, "Window/Appearance", str);
    sfree(str);
    ctrl_settitle(b, "Window/Appearance/Position",
                  KT_APPEARANCE_OPTIONS_CONTROLLING_WHERE_THE_WINDOW);
    ctrl_settitle(b, "Window/Appearance/Colours",
                  KT_COLOURS_OPTIONS_CONTROLLING_USE_OF_COLOURS);
    str = dupprintf(KT_CFG_PRECISE_COLOURS_TITLE_FMT, SCB_TITLE_APPNAME);
    ctrl_settitle(b, "Window/Appearance/Colours/Precise colours", str);
    sfree(str);
    if (scb_background_leaf_wanted())
        ctrl_settitle(b, "Window/Appearance/Background", KT_BACKGROUND_TITLE);
    str = dupprintf(KT_CFG_BEHAVIOUR_TITLE_FMT, SCB_TITLE_APPNAME);
    ctrl_settitle(b, "Window/Behaviour", str);
    sfree(str);
    ctrl_settitle(b, "Window/Copy & Paste",
                  KT_SELECTION_OPTIONS_CONTROLLING_COPY_AND_PASTE);
    ctrl_settitle(b, "Window/Copy & Paste/Character classes",
                  KT_COPY_CLASSES_OF_CHARACTER_THAT_GROUP);
    ctrl_settitle(b, "Window/Copy & Paste/Remote clipboard",
                  KT_REMOTE_CLIPBOARD_WHAT_A_REMOTE_HOST_MAY);
    ctrl_settitle(b, "Window/Copy & Paste/Remote clipboard/Limits",
                  KT_LIMITS_BOUNDS_ON_WHAT_A_PERMITTED);
    ctrl_settitle(b, "Window/Copy & Paste/Remote clipboard/Notifications",
                  KT_NOTICES_ABOUT_REMOTE_CLIPBOARD);
    ctrl_settitle(b, "Window/Hyperlinks",
                  KT_HYPERLINKS_OPTIONS_CONTROLLING_CLICKABLE_URL_HYPERLINKS);
    ctrl_settitle(b, "Window/Charset translation",
                  KT_CHARSET_TRANSLATION_OPTIONS_CONTROLLING_CHARACTER_SET_TRANSLATION);
    ctrl_settitle(b, "Window/Title & Icon", KT_TITLE_WINDOW_TITLE_AND_ICON_OPTIONS);
}

/* Window > Behaviour: Windows draws no caption button on a window without
 * WS_SYSMENU, so while the "System menu" box is unticked the three caption
 * boxes below it are greyed. The stock checkbox handler runs first - on
 * VALCHANGE it writes the tick into the Conf, which is then read back - and
 * the dependents are re-decided on every change and when a session is
 * loaded. Only greyed: their ticks are kept and apply again with the menu. */
#define SYSMENU_DEP_CTRLS 3
static dlgcontrol *sysmenu_deps[SYSMENU_DEP_CTRLS];
static int sysmenu_ndeps;

static void sysmenu_handler(dlgcontrol *ctrl, dlgparam *dlg,
                            void *data, int event)
{
    conf_checkbox_handler(ctrl, dlg, data, event);
    if (event == EVENT_REFRESH || event == EVENT_VALCHANGE) {
        bool on = conf_get_bool((Conf *)data, CONF_window_has_sysmenu);
        int i;
        for (i = 0; i < sysmenu_ndeps; i++)
            kitty_dlg_enable(sysmenu_deps[i], dlg, on);
    }
}

void scb_panel_window(struct controlbox *b, bool midsession, int protocol)
{
    const struct BackendVtable *backvt;
    struct controlset *s;
    dlgcontrol *c;
    bool resize_forbidden = false;
    char *str;

    /*
     * The Window panel.
     */
    str = dupprintf(KT_CFG_WINDOW_TITLE_FMT, SCB_TITLE_APPNAME);
    ctrl_settitle(b, "Window", str);
    sfree(str);
    scb_window_tree(b);          /* every Window leaf, in display order */

    backvt = backend_vt_from_proto(protocol);
    if (backvt)
        resize_forbidden = (backvt->flags & BACKEND_RESIZE_FORBIDDEN);

    if (!resize_forbidden || !midsession) {
        s = ctrl_getset(b, "Window", "size", KT_WINDOW_SET_THE_SIZE);
        ctrl_columns(s, 2, 50, 50);
        c = ctrl_editbox(s, KT_WINDOW_COLUMNS, 'm', 100,
                         HELPCTX(window_size),
                         conf_editbox_handler, I(CONF_width), ED_INT);
        c->column = 0;
        c = ctrl_editbox(s, KT_WINDOW_ROWS, 'r', 100,
                         HELPCTX(window_size),
                         conf_editbox_handler, I(CONF_height),ED_INT);
        c->column = 1;
        ctrl_columns(s, 1, 100);
    }

    s = ctrl_getset(b, "Window", "scrollback",
                    KT_WINDOW_CONTROL_THE_SCROLLBACK);
    ctrl_editbox(s, KT_WINDOW_LINES_OF_SCROLLBACK, 's', 50,
                 HELPCTX(window_scrollback),
                 conf_editbox_handler, I(CONF_savelines), ED_INT);
    ctrl_checkbox(s, KT_WINDOW_DISPLAY_SCROLLBAR, 'd',
                  HELPCTX(window_scrollback),
                  conf_checkbox_handler, I(CONF_scrollbar));
    ctrl_editbox(s, KT_WINDOW_LINES_SCROLLED_PER_WHEEL_TURN, NO_SHORTCUT, 50,
                 HELPCTX(kitty_wheel),
                 conf_editbox_handler, I(CONF_scrolllines), ED_INT);
    /* Lines of their own rather than a longer label: an editbox label is a
     * static, laid out once at the width of its first text, so anything
     * longer is simply cut off.
     *
     * TWO controls rather than one that wraps, so the break falls where it
     * reads best - the two special values together, the ordinary case on
     * its own line - instead of wherever the panel width happens to put
     * it. */
    ctrl_text(s, KT_WINDOW_1_HALF_A_SCREEN,
              HELPCTX(kitty_wheel));
    ctrl_text(s, KT_WINDOW_OR_A_POSITIVE_NUMBER, HELPCTX(kitty_wheel));
    ctrl_checkbox(s, KT_WINDOW_RESET_SCROLLBACK_ON_KEYPRESS, 'k',
                  HELPCTX(window_scrollback),
                  conf_checkbox_handler, I(CONF_scroll_on_key));
    ctrl_checkbox(s, KT_WINDOW_RESET_SCROLLBACK_ON_DISPLAY_ACTIVITY, 'p',
                  HELPCTX(window_scrollback),
                  conf_checkbox_handler, I(CONF_scroll_on_disp));
    ctrl_checkbox(s, KT_WINDOW_PUSH_ERASED_TEXT_INTO_SCROLLBACK, 'e',
                  HELPCTX(window_erased),
                  conf_checkbox_handler,
                  I(CONF_erase_to_scrollback));
    /* What the setting is FOR, which the wording does not state: with it on, a
     * screen that was cleared can still be scrolled back to. */
    ctrl_text(s, KT_WINDOW_TURN_OFF_WHERE_A_CLEARED,
              HELPCTX(window_erased));
    ctrl_checkbox(s, KT_WINDOW_REWRAP, NO_SHORTCUT,
                  HELPCTX(kitty_rewrap), conf_checkbox_handler,
                  I(CONF_rewrap_on_resize));

    /*
     * The Window/Appearance panel.
     */
    s = ctrl_getset(b, "Window/Appearance", "cursor",
                    KT_APPEARANCE_ADJUST_THE_USE);
    ctrl_radiobuttons(s, KT_APPEARANCE_CURSOR_APPEARANCE, NO_SHORTCUT, 3,
                      HELPCTX(appearance_cursor),
                      conf_radiobutton_handler,
                      I(CONF_cursor_type),
                      KT_APPEARANCE_BLOCK, 'l', I(CURSOR_BLOCK),
                      KT_APPEARANCE_UNDERLINE, 'u', I(CURSOR_UNDERLINE),
                      KT_APPEARANCE_VERTICAL_LINE, 'v', I(CURSOR_VERTICAL_LINE));
    /* One row: the cursor's blink and how it blinks */
    ctrl_columns(s, 2, 50, 50);
    c = ctrl_checkbox(s, KT_APPEARANCE_CURSOR_BLINKS, 'b',
                      HELPCTX(appearance_cursor),
                      conf_checkbox_handler, I(CONF_blink_cur));
    c->column = 0;
    c = ctrl_checkbox(s, KT_APPEARANCE_EASE_BLINKING, NO_SHORTCUT,
                      HELPCTX(appearance_cursor),
                      conf_checkbox_handler, I(CONF_ease_blink));
    c->column = 1;
    ctrl_columns(s, 1, 100);

    s = ctrl_getset(b, "Window/Appearance", "font",
                    KT_APPEARANCE_FONT_SETTINGS);
    ctrl_fontsel(s, KT_APPEARANCE_FONT_USED_IN_THE_TERMINAL, 'n',
                 HELPCTX(appearance_font),
                 conf_fontsel_handler, I(CONF_font));
    /* KiTTY: line spacing as a percentage of the font's own line height
     * (cyd01/KiTTY#524). 100 leaves the metrics untouched; a percentage rather
     * than pixels so it survives a font change or a different-DPI monitor. */
    /* One row: the Appearance panel is already at its full height, and a
     * paragraph here pushed the icon controls off the bottom of the window.
     * The caveat (line-drawing characters stop joining up above 100) lives
     * in FEATURES.md instead. */
    ctrl_editbox(s, KITTY_LINESPC_LABEL, NO_SHORTCUT,
                 25, HELPCTX(kitty_line_spacing),
                 kitty_linespacing_handler, I(CONF_line_spacing), ED_INT);

    s = ctrl_getset(b, "Window/Appearance", "mouse",
                    KT_APPEARANCE_ADJUST_THE_USE_2);
    ctrl_checkbox(s, KT_APPEARANCE_HIDE_MOUSE_POINTER_WHEN_TYPING, 'p',
                  HELPCTX(appearance_hidemouse),
                  conf_checkbox_handler, I(CONF_hide_mouseptr));

    s = ctrl_getset(b, "Window/Appearance", "border",
                    KT_APPEARANCE_ADJUST_THE_WINDOW_BORDER);
    ctrl_editbox(s, KT_APPEARANCE_GAP_BETWEEN_TEXT_AND_WINDOW, 'e', 20,
                 HELPCTX(appearance_border),
                 conf_editbox_handler,
                 I(CONF_window_border), ED_INT);

    /*
     * The Window/Behaviour panel.
     */
    /* First what the window does when its session ends, then what it
     * remembers - the pair kitty_on_window_closing() acts on - then the
     * Windows-convention switches. "Close window on exit" is stock PuTTY's
     * and used to sit on the Session panel; a dropped link is re-dialled by
     * auto-reconnect before this setting is consulted, so it decides only
     * what happens once the session has ENDED. */
    s = ctrl_getset(b, "Window/Behaviour", "closing",
                    KT_BEHAVIOUR_CLOSING_THE_WINDOW);
    ctrl_radiobuttons(s, KT_SESSION_CLOSE_TERMINAL_WINDOW_ON_EXIT, 'x', 4,
                      HELPCTX(session_coe),
                      conf_radiobutton_handler,
                      I(CONF_close_on_exit),
                      KT_SESSION_ALWAYS, I(FORCE_ON),
                      KT_SESSION_NEVER, I(FORCE_OFF),
                      KT_SESSION_ONLY_ON_CLEAN_EXIT, I(AUTO));
    ctrl_checkbox(s, KT_BEHAVIOUR_WARN_BEFORE_CLOSING_WINDOW, 'w',
                  HELPCTX(behaviour_closewarn),
                  conf_checkbox_handler, I(CONF_warn_on_close));
    s = ctrl_getset(b, "Window/Behaviour", "remember",
                    KT_BEHAVIOUR_REMEMBERING);
    /* KiTTY: "Remember window position and size" used to sit here too; it is on
     * Window > Appearance > Position now, beside the fixed position it
     * combines with (the Window/Appearance/Position leaf below). */
    /* KiTTY: writes this session back when its window closes - the settings
     * as they stand at that moment, so a font or colour changed mid-session
     * survives, plus the window's size, position and maximised state. An
     * unnamed session and "Default Settings" are deliberately never
     * written. */
    ctrl_checkbox(s, KT_SESSION_SAVE_SETTINGS_ON_EXIT, NO_SHORTCUT,
                  HELPCTX(kitty_save_on_exit), conf_checkbox_handler,
                  I(CONF_saveonexit));

    /* The Window/Title & Icon panel: the title group,
     * then the icon group - both are about how the window is distinguished. */
    s = ctrl_getset(b, "Window/Title & Icon", "title",
                    KT_TITLE_ADJUST_THE_BEHAVIOUR);
    ctrl_editbox(s, KT_TITLE_WINDOW_TITLE, 't', 100,
                 HELPCTX(appearance_title),
                 conf_editbox_handler, I(CONF_wintitle), ED_STR);
    /* KiTTY: the title understands placeholders (%%h, %%s, ...). Classic KiTTY
     * printed all eight as static lines here, which is a lot of panel for a
     * reference you need once; this opens a modeless list you can copy from and
     * leave open while typing the title. */
    ctrl_pushbutton(s, KT_TITLE_PLACEHOLDERS_H_S, NO_SHORTCUT,
                    HELPCTX(appearance_title),
                    kitty_title_placeholders_handler, I(0));
    /* KiTTY: the host's title and this one in one caption (terminal.c
     * term_title_compose). The radios refresh the hint below them (context2,
     * kitty_xfer_protocol_handler); the hint shows only while a combination
     * is chosen and remote title changing is off, so no host title can come.
     * The button jumps to the panel where that is switched. */
    {
        dlgcontrol *radio, *hint;
        kitty_conf_register_radio_handler(kitty_xfer_protocol_handler);
        radio = ctrl_radiobuttons(s, KT_TITLE_COMBINE, NO_SHORTCUT, 3,
                                  HELPCTX(kitty_title_combine),
                                  kitty_xfer_protocol_handler,
                                  I(CONF_win_title_combine),
                                  KT_TITLE_COMBINE_OFF,        NO_SHORTCUT, I(0),
                                  KT_TITLE_COMBINE_CFG_FIRST,  NO_SHORTCUT, I(1),
                                  KT_TITLE_COMBINE_HOST_FIRST, NO_SHORTCUT, I(2));
        hint = ctrl_text(s, " ", HELPCTX(kitty_title_combine));
        hint->handler = kitty_title_combine_hint_handler;
        radio->context2.p = hint;
        ctrl_pushbutton(s, KT_TITLE_TERMINAL_FEATURES, NO_SHORTCUT,
                        HELPCTX(kitty_title_combine),
                        kitty_global_jump_handler, P("Terminal/Features"));
        ctrl_editbox(s, KT_TITLE_ICON_TITLE, NO_SHORTCUT, 100,
                     HELPCTX(kitty_title_combine),
                     conf_editbox_handler, I(CONF_win_icon_title), ED_STR);
    }
    ctrl_checkbox(s, KT_TITLE_SEPARATE_WINDOW_AND_ICON_TITLES, 'i',
                  HELPCTX(appearance_title),
                  conf_checkbox_handler,
                  I(CHECKBOX_INVERT | CONF_win_name_always));
    /* KiTTY: where the session's %KITTY_WINDOW% setting went - it lived here
     * before it moved beside the variables that send it. */
    ctrl_text(s, KT_TITLE_WINDOW_NAME_MOVED, HELPCTX(kitty_window_name));

    s = ctrl_getset(b, "Window/Behaviour", "main", NULL);
    /* KiTTY startup window state. All three are honoured in window.c (maximize
     * and fullscreen at the ShowWindow, send-to-tray once the session is up),
     * and all three are saved with the session - but the config-box controls
     * were lost in the 0.84 port, leaving the settings unreachable and existing
     * sessions looking as if they had forgotten them. NO_SHORTCUT: this panel
     * has run out of free accelerator letters. */
    /* All three are INT keys, so they need kitty_checkbox_int_handler:
     * conf_checkbox_handler asserts in conf_get_bool on a non-BOOL key. */
    ctrl_checkbox(s, KT_BEHAVIOUR_SEND_TO_TRAY_ON_STARTUP, NO_SHORTCUT,
                  HELPCTX(kitty_behaviour),
                  kitty_checkbox_int_handler, I(CONF_sendtotray));
    ctrl_checkbox(s, KT_BEHAVIOUR_MAXIMIZE_ON_STARTUP, NO_SHORTCUT,
                  HELPCTX(kitty_behaviour),
                  kitty_checkbox_int_handler, I(CONF_maximize));
    ctrl_checkbox(s, KT_BEHAVIOUR_FULL_SCREEN_ON_STARTUP, NO_SHORTCUT,
                  HELPCTX(kitty_behaviour),
                  kitty_checkbox_int_handler, I(CONF_fullscreen));
    /* KiTTY: Ctrl+Tab between windows. Two gates, as in classic KiTTY:
     * [KiTTY] ctrltab (or -noctrltab) decides whether the feature exists at
     * all, and this per-session box turns it on for a session. Shown
     * always - also while the global switch is off, so sessions can be set
     * up in advance, and mid-session (window.c republishes the window's
     * Ctrl+Tab flag after the change). Classic hid it in both cases. */
    ctrl_checkbox(s, KT_BEHAVIOUR_SWITCH_KITTY_WINDOWS_WITH_CTRL, NO_SHORTCUT,
                  HELPCTX(kitty_behaviour),
                  kitty_checkbox_int_handler, I(CONF_ctrl_tab_switch));

    /*
     * KiTTY (classic parity): which of the window's own buttons exist. A kiosk /
     * embedding feature - KiTTY hosted in another application's tab has no use for
     * a Close button that would strand the host.
     *
     * The system-menu box comes FIRST because Windows will not draw any caption
     * button without WS_SYSMENU. As in classic KiTTY, the other three are greyed
     * while it is unticked (sysmenu_handler, through kitty_dlg_enable) - greyed
     * only: each keeps its tick, and counts again once the system menu is back.
     * The behaviour is Windows' own either way; the grey just shows it.
     */
    s = ctrl_getset(b, "Window/Behaviour", "windowbuttons",
                    KT_BEHAVIOUR_WINDOW_BUTTONS_FOR_KIOSK);
    /* The label still states the dependency, and the grey on the three
     * boxes below shows it as well. */
    ctrl_checkbox(s, KT_BEHAVIOUR_SYSTEM_MENU_OFF_HIDES_ALL,
                  NO_SHORTCUT, HELPCTX(kitty_behaviour),
                  sysmenu_handler, I(CONF_window_has_sysmenu));
    sysmenu_ndeps = 0;
    c = ctrl_checkbox(s, KT_BEHAVIOUR_ALLOW_CLOSING_ALSO_DISABLES,
                      NO_SHORTCUT, HELPCTX(kitty_behaviour),
                      conf_checkbox_handler, I(CONF_window_closable));
    sysmenu_deps[sysmenu_ndeps++] = c;
    c = ctrl_checkbox(s, KT_BEHAVIOUR_MINIMIZE_BUTTON, NO_SHORTCUT, HELPCTX(kitty_behaviour),
                      conf_checkbox_handler, I(CONF_window_minimizable));
    sysmenu_deps[sysmenu_ndeps++] = c;
    c = ctrl_checkbox(s, KT_BEHAVIOUR_MAXIMIZE_BUTTON, NO_SHORTCUT, HELPCTX(kitty_behaviour),
                      conf_checkbox_handler, I(CONF_window_maximizable));
    sysmenu_deps[sysmenu_ndeps++] = c;

    /*
     * KiTTY: which entries the window menu's Tools submenu holds. It decides
     * what the MENU shows, not how a file moves, which is why it is window
     * behaviour and not a transfer setting. Off = the entry is not built
     * (window.c, WM_INITMENUPOPUP) and its [Shortcuts] key does nothing
     * (kitty_shortcuts.c), so the key reaches the terminal instead.
     */
    s = ctrl_getset(b, "Window/Behaviour", "tools", KT_BEHAVIOUR_TOOLS_MENU);
    ctrl_checkbox(s, KT_BEHAVIOUR_TOOLS_SENDFILE, NO_SHORTCUT,
                  HELPCTX(kitty_behaviour),
                  conf_checkbox_handler, I(CONF_tools_sendfile));
    /* F1 on Get File lands on its walk-through, not on this panel. */
    ctrl_checkbox(s, KT_BEHAVIOUR_TOOLS_GETFILE, NO_SHORTCUT,
                  HELPCTX(kitty_behaviour),
                  conf_checkbox_handler, I(CONF_tools_getfile));
    ctrl_checkbox(s, KT_BEHAVIOUR_TOOLS_WINSCP, NO_SHORTCUT,
                  HELPCTX(kitty_behaviour),
                  conf_checkbox_handler, I(CONF_tools_winscp));
    ctrl_checkbox(s, KT_BEHAVIOUR_TOOLS_FILEZILLA, NO_SHORTCUT,
                  HELPCTX(kitty_behaviour),
                  conf_checkbox_handler, I(CONF_tools_filezilla));

    /*
     * The Window/Appearance/Background leaf, first group: transparency (KiTTY).
     */
    if (GetTransparencyFlag()) {
        s = ctrl_getset(b, "Window/Appearance/Background", "bg_transparency",
                        KT_TRANSPARENCY_TRANSPARENCY_SETTING);
        ctrl_editbox(s, KT_TRANSPARENCY_TRANSPARENCY, NO_SHORTCUT, 20,
                     HELPCTX(kitty_transparency),
                     conf_editbox_handler,
                     I(CONF_transparencynumber), ED_INT);
        ctrl_text(s, KT_TRANSPARENCY_FROM_0_VISIBLE_TO_255,
                  HELPCTX(kitty_transparency));
        ctrl_text(s, KT_TRANSPARENCY_1_TO_DISABLE_COMPLETELY, HELPCTX(kitty_transparency));
    }

    /*
     * The Window/Hyperlinks panel (KiTTY).
     */
    s = ctrl_getset(b, "Window/Hyperlinks", "main",
                    KT_HYPERLINKS_HYPERLINK_BEHAVIOUR);
    /* Where links come from: the regular expression over the output
     * (the behaviour before OSC 8) and the links the host declares. */
    ctrl_checkbox(s, KT_HYPERLINKS_SCAN, NO_SHORTCUT,
                  HELPCTX(kitty_hyperlinks), kitty_checkbox_int_handler,
                  I(CONF_url_scan));
    ctrl_checkbox(s, KT_HYPERLINKS_OSC8, NO_SHORTCUT,
                  HELPCTX(kitty_hyperlinks), kitty_checkbox_int_handler,
                  I(CONF_url_osc8));
    ctrl_checkbox(s, KT_HYPERLINKS_PREVIEW, NO_SHORTCUT,
                  HELPCTX(kitty_hyperlinks), kitty_checkbox_int_handler,
                  I(CONF_url_preview));
    /* NO_SHORTCUT: each button carries its own shortcut (triples) */
    ctrl_radiobuttons(s, KT_HYPERLINKS_CONFIRM, NO_SHORTCUT, 1,
                      HELPCTX(kitty_hyperlinks), conf_radiobutton_handler,
                      I(CONF_url_confirm),
                      KT_HYPERLINKS_CONFIRM_ALWAYS, NO_SHORTCUT, I(0),
                      KT_HYPERLINKS_CONFIRM_RISKY,  NO_SHORTCUT, I(1),
                      KT_HYPERLINKS_CONFIRM_NONWEB, NO_SHORTCUT, I(2));
    ctrl_checkbox(s, KT_HYPERLINKS_REQUIRE_CTRL_KEY_TO_CLICK, NO_SHORTCUT,
                  HELPCTX(kitty_hyperlinks), kitty_checkbox_int_handler,
                  I(CONF_url_ctrl_click));
    /* The values keep their old meaning (the checkbox stored 1 / 0):
     * On hover is the new 2 - the link under the pointer, every piece
     * of it (OSC 8 pieces sharing id= and target are one link). */
    ctrl_radiobuttons(s, KT_HYPERLINKS_UNDERLINE_HYPERLINKS, NO_SHORTCUT, 3,
                      HELPCTX(kitty_hyperlinks), conf_radiobutton_handler,
                      I(CONF_url_underline),
                      KT_HYPERLINKS_UNDERLINE_ALWAYS, NO_SHORTCUT, I(1),
                      KT_HYPERLINKS_UNDERLINE_HOVER,  NO_SHORTCUT, I(2),
                      KT_HYPERLINKS_UNDERLINE_NEVER,  NO_SHORTCUT, I(0));
    ctrl_checkbox(s, KT_HYPERLINKS_SHOW_HAND_CURSOR_WHEN_HOVERING, NO_SHORTCUT,
                  HELPCTX(kitty_hyperlinks), kitty_checkbox_int_handler,
                  I(CONF_url_hover_cursor));
    ctrl_checkbox(s, KT_HYPERLINKS_USE_THE_DEFAULT_BROWSER, NO_SHORTCUT,
                  HELPCTX(kitty_hyperlinks), kitty_checkbox_int_handler,
                  I(CONF_url_defbrowser));
    ctrl_filesel(s, KT_HYPERLINKS_OTHER_BROWSER, NO_SHORTCUT,
                 FILTER_ALL_FILES, false, KT_HYPERLINKS_SELECT_BROWSER_EXECUTABLE,
                 HELPCTX(kitty_hyperlinks),
                 conf_filesel_handler, I(CONF_url_browser));
    ctrl_checkbox(s, KT_HYPERLINKS_USE_THE_DEFAULT_REGULAR_EXPRESSION, NO_SHORTCUT,
                  HELPCTX(kitty_hyperlinks), kitty_checkbox_int_handler,
                  I(CONF_url_defregex));
    /* Short label + a wide field: a regex deserves the room. */
    ctrl_editbox(s, KT_HYPERLINKS_CUSTOM_REGEX, NO_SHORTCUT, 75,
                 HELPCTX(kitty_hyperlinks), kitty_urlregex_field_handler,
                 I(CONF_url_regex), ED_STR);
    /* The compile error of the field, red, right under it; blank when
     * it compiles. Laid out here, before the button row, so it never
     * sits over a control below it. */
    kitty_urlregex_note = ctrl_text(s, " ", HELPCTX(kitty_hyperlinks));
    /* Reset the field to KiTTY's shipped pattern - behind a
     * confirmation, because it OVERWRITES whatever is typed there. */
    {
        dlgcontrol *rc;
        ctrl_columns(s, 2, 60, 40);
        rc = ctrl_pushbutton(s, KT_HYPERLINKS_RESET_REGEX, NO_SHORTCUT,
                             HELPCTX(kitty_hyperlinks),
                             kitty_urlregex_reset_handler, I(0));
        rc->column = 1;
        ctrl_columns(s, 1, 100);
    }

    /*
     * The Window/Appearance panel: window icon + remember position (KiTTY).
     */
    /* KiTTY: this PINS the window to typed coordinates - it remembers
     * nothing. It was labelled "Remember window position", the same words
     * as the genuinely-remembering option in Window > Behaviour, in a
     * different panel, doing the opposite thing. The checkbox now also
     * gates the pin: it was ignored entirely, so coordinates >= 0 pinned
     * the window whether or not the box was ticked (window.c). */
    /* Its own leaf: fixed coordinates are a placement concern, not a
     * looks one, and Appearance was full. */
    s = ctrl_getset(b, "Window/Appearance/Position", "position",
                    KT_APPEARANCE_WHERE_THE_WINDOW_OPENS);
    /* KiTTY: the genuinely-remembering option, moved here from Window >
     * Behaviour so the two ways of placing a window sit together. It
     * remembers PER SESSION and per monitor LAYOUT - position and columns
     * x rows - so docking or unplugging a screen restores the window
     * where it belonged on that layout instead of stranding it
     * off-screen; it deliberately does not restore a maximised or
     * minimised state (windows/window.c, kitty/kitty_winpos.c). Top and
     * Left below show this session's entry for the layout the box is on
     * now (the Load path copies it into the conf). */
    ctrl_checkbox(s, KT_APPEARANCE_REMEMBER_WINDOW_POSITION, NO_SHORTCUT,
                  HELPCTX(kitty_winpos_remember), conf_checkbox_handler,
                  I(CONF_remember_winpos));
    ctrl_text(s, KT_APPEARANCE_REMEMBER_NOTE, HELPCTX(kitty_winpos_remember));
    ctrl_checkbox(s, KT_APPEARANCE_OPEN_THE_WINDOW, NO_SHORTCUT,
                  HELPCTX(kitty_winpos), conf_checkbox_handler,
                  I(CONF_set_windowpos));
    ctrl_editbox(s, KT_APPEARANCE_TOP, NO_SHORTCUT, 20, HELPCTX(kitty_winpos),
                 conf_editbox_handler, I(CONF_ypos), ED_INT);
    ctrl_editbox(s, KT_APPEARANCE_LEFT, NO_SHORTCUT, 20, HELPCTX(kitty_winpos),
                 conf_editbox_handler, I(CONF_xpos), ED_INT);
    ctrl_text(s, KT_APPEARANCE_A_FIXED_POSITION_WINS_OVER, HELPCTX(kitty_winpos));

    /* KiTTY: the icon group shares the "Title & Icon" leaf with the
     * window title (appended to Appearance it once pushed that panel
     * past the dialog's command buttons). */
    s = ctrl_getset(b, "Window/Title & Icon", "icon",
                    KT_ICON_DEFINE_THE_WINDOW_ICON);
    {
        /* the number and Choose... beside it (hknet/KiTTY#62) */
        struct icon_pick_ctrls *ipc = (struct icon_pick_ctrls *)
            ctrl_alloc(b, sizeof(struct icon_pick_ctrls));
        dlgcontrol *ec, *bc;
        g_icon_pick = ipc;
        /* first the icon itself, bigger than in the lists */
        ipc->preview = ctrl_image(s, 3, HELPCTX(kitty_icon), icon_preview_image);
        ctrl_columns(s, 2, 75, 25);
        ec = ctrl_editbox(s, KT_ICON_ICON_FROM_INTERNAL_RESOURCES, NO_SHORTCUT, 53,
                          HELPCTX(kitty_icon), icon_num_handler,
                          I(CONF_icone), ED_INT);
        ec->column = 0;
        bc = ctrl_pushbutton(s, KT_ICON_CHOOSE, NO_SHORTCUT, HELPCTX(kitty_icon),
                             icon_pick_handler, P(ipc));
        bc->column = 1;
        bc->align_next_to = ec;
        ctrl_columns(s, 1, 100);
        ipc->num = ec;
        ipc->file = ctrl_filesel(s, KT_ICON_EXTERNAL_ICON_FILE, NO_SHORTCUT,
                                 FILTER_ICON_FILES, false, KT_ICON_SELECT_ICON_FILE,
                                 HELPCTX(kitty_icon),
                                 icon_file_handler, I(CONF_iconefile));
    }

#ifdef MOD_BACKGROUNDIMAGE
    /* The Background leaf's image groups (KiTTY). Engine: kitty_image.c. */
    if (GetBackgroundImageFlag()) {
        s = ctrl_getset(b, "Window/Appearance/Background", "bg_style",
                        KT_BACK_IMAGE_BACKGROUND_SETTINGS);
        ctrl_radiobuttons(s, KT_BACK_IMAGE_BACKGROUND_STYLE, NO_SHORTCUT, 3,
                          HELPCTX(kitty_bgimage),
                          conf_radiobutton_handler, I(CONF_bg_type),
                          KT_BACK_IMAGE_SOLID, NO_SHORTCUT, I(0),
                          KT_BACK_IMAGE_DESKTOP, NO_SHORTCUT, I(1),
                          KT_BACK_IMAGE_IMAGE, NO_SHORTCUT, I(2));

        s = ctrl_getset(b, "Window/Appearance/Background", "bg_wp_img_settings",
                        KT_BACK_IMAGE_DESKTOP_AND_IMAGE_SETTINGS);
        ctrl_editbox(s, KT_BACK_IMAGE_OPACITY_NEGATIVE_WITH_IMAGE,
                     NO_SHORTCUT, 20, HELPCTX(kitty_bgimage), conf_editbox_handler,
                     I(CONF_bg_opacity), ED_INT);
        ctrl_editbox(s, KT_BACK_IMAGE_SLIDESHOW, NO_SHORTCUT, 20,
                     HELPCTX(kitty_bgimage), conf_editbox_handler,
                     I(CONF_bg_slideshow), ED_INT);

        s = ctrl_getset(b, "Window/Appearance/Background", "bg_img_settings",
                        KT_BACK_IMAGE_IMAGE_SETTINGS);
        ctrl_filesel(s, KT_BACK_IMAGE_IMAGE_FILE_OR_RRGGBB, NO_SHORTCUT,
                     FILTER_ALL_FILES, false, KT_BACK_IMAGE_SELECT_BACKGROUND_IMAGE_FILE,
                     HELPCTX(kitty_bgimage),
                     conf_filesel_handler, I(CONF_bg_image_filename));
        ctrl_radiobuttons(s, KT_BACK_IMAGE_IMAGE_PLACEMENT, NO_SHORTCUT, 3,
                          HELPCTX(kitty_bgimage),
                          conf_radiobutton_handler, I(CONF_bg_image_style),
                          KT_BACK_IMAGE_TILE, NO_SHORTCUT, I(0),
                          KT_BACK_IMAGE_CENTER, NO_SHORTCUT, I(1),
                          KT_BACK_IMAGE_STRETCH, NO_SHORTCUT, I(2),
                          KT_BACK_IMAGE_ABSOLUTE_X_Y, NO_SHORTCUT, I(3),
                          KT_BACK_IMAGE_BLANK_BACK, NO_SHORTCUT, I(4),
                          KT_BACK_IMAGE_STRETCH_2, NO_SHORTCUT, I(5));
        ctrl_editbox(s, KT_BACK_IMAGE_ABSOLUTE_LEFT_X, NO_SHORTCUT, 20,
                     HELPCTX(kitty_bgimage), conf_editbox_handler,
                     I(CONF_bg_image_abs_x), ED_INT);
        ctrl_editbox(s, KT_BACK_IMAGE_ABSOLUTE_TOP_Y, NO_SHORTCUT, 20,
                     HELPCTX(kitty_bgimage), conf_editbox_handler,
                     I(CONF_bg_image_abs_y), ED_INT);
        ctrl_radiobuttons(s, KT_BACK_IMAGE_IMAGE_PLACEMENT_IS_RELATIVE, NO_SHORTCUT, 2,
                          HELPCTX(kitty_bgimage),
                          conf_radiobutton_handler, I(CONF_bg_image_abs_fixed),
                          KT_BACK_IMAGE_DESKTOP, NO_SHORTCUT, I(0),
                          KT_BACK_IMAGE_TERMINAL_WINDOW, NO_SHORTCUT, I(1));
    }
#endif
}

/* KiTTY: fields that do nothing in the state the panel shows are greyed;
 * greying never changes a value. The read-grant numbers (Remote clipboard >
 * Limits) do nothing while clipboard reads are Deny. The read radios sit on
 * another leaf, so each field greys itself when it is refreshed - a panel
 * is refreshed every time it is shown (the panel cache, windows/dialog.c).
 * The radios keep conf_radiobutton_handler, which kitty_conf_validate and
 * the session-key table recognise. The seconds the activity marker stays
 * up do nothing while the marker is off. */
static dlgcontrol *clipmark_secs;

static void clipread_field_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                   void *data, int event)
{
    conf_editbox_handler(ctrl, dlg, data, event);
    if (event == EVENT_REFRESH)
        kitty_dlg_enable(ctrl, dlg, conf_get_int((Conf *)data,
                         CONF_osc52_clipboard_read) != OSC52_READ_DENY);
}

/* Connection > SSH > Host keys, "Accept new host keys". The global
 * autostoresshkey=yes (Application > Security > Host Keys > Settings, "Accept
 * new host keys in every session") is on for every session: the checkbox
 * shown checked and greyed. The session's own value stays as stored. */
static void acceptnew_handler(dlgcontrol *ctrl, dlgparam *dlg,
                              void *data, int event)
{
    bool all = kitty_hostkey_accept_new_all();
    if (all && event == EVENT_REFRESH) {
        dlg_checkbox_set(ctrl, dlg, true);
        kitty_dlg_enable(ctrl, dlg, false);
        return;
    }
    if (all && event == EVENT_VALCHANGE)
        return;
    conf_checkbox_handler(ctrl, dlg, data, event);
    if (event == EVENT_REFRESH)
        kitty_dlg_enable(ctrl, dlg, true);
}

static void clipmark_check_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                   void *data, int event)
{
    conf_checkbox_handler(ctrl, dlg, data, event);
    if (event == EVENT_REFRESH || event == EVENT_VALCHANGE)
        kitty_dlg_enable(clipmark_secs, dlg,
                         conf_get_bool((Conf *)data, CONF_clipboard_activity_mark));
}

static void clipmark_secs_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                  void *data, int event)
{
    conf_editbox_handler(ctrl, dlg, data, event);
    if (event == EVENT_REFRESH)
        kitty_dlg_enable(ctrl, dlg,
                         conf_get_bool((Conf *)data, CONF_clipboard_activity_mark));
}

/* The Window/Charset translation, Window/Copy & Paste (with its Character
 * classes and Remote clipboard leaves) and Colours panels. */
void scb_panel_selection(struct controlbox *b)
{
    struct charclass_data *ccd;
    struct colour_data *cd;
    struct controlset *s;
    dlgcontrol *c;
    char *str;

    /*
     * The Window/Charset translation panel.
     */
    s = ctrl_getset(b, "Window/Charset translation", "trans",
                    KT_CHARSET_TRANSLATION_CHARACTER_SET_TRANSLATION);
    ctrl_combobox(s, KT_CHARSET_TRANSLATION_REMOTE_CHARACTER_SET,
                  'r', 100, HELPCTX(translation_codepage),
                  codepage_handler, P(NULL), P(NULL));

    s = ctrl_getset(b, "Window/Charset translation", "tweaks", NULL);
    ctrl_checkbox(s, KT_CHARSET_TRANSLATION_TREAT_CJK_AMBIGUOUS_CHARACTERS, 'w',
                  HELPCTX(translation_cjk_ambig_wide),
                  conf_checkbox_handler, I(CONF_cjk_ambig_wide));

    str = dupprintf(KT_CFG_LINEDRAW_TITLE_FMT, SCB_TITLE_APPNAME);
    s = ctrl_getset(b, "Window/Charset translation", "linedraw", str);
    sfree(str);
    ctrl_radiobuttons(
        s, KT_CHARSET_TRANSLATION_HANDLING_OF_LINE_DRAWING_CHARACTERS, NO_SHORTCUT,1,
        HELPCTX(translation_linedraw),
        conf_radiobutton_handler, I(CONF_vtmode),
        KT_CHARSET_TRANSLATION_USE_UNICODE_LINE_DRAWING_CODE,'u',I(VT_UNICODE),
        KT_CHARSET_TRANSLATION_POOR_MAN_S_LINE_DRAWING,'p',I(VT_POORMAN));
    ctrl_checkbox(s, KT_CHARSET_TRANSLATION_COPY_AND_PASTE_LINE_DRAWING,'d',
                  HELPCTX(selection_linedraw),
                  conf_checkbox_handler, I(CONF_rawcnp));
    ctrl_checkbox(s, KT_CHARSET_TRANSLATION_ENABLE_VT100_LINE_DRAWING_EVEN,'8',
                  HELPCTX(translation_utf8linedraw),
                  conf_checkbox_handler, I(CONF_utf8linedraw));

    /*
     * The Window/Copy & Paste panel.
     */
    s = ctrl_getset(b, "Window/Copy & Paste", "mouse",
                    KT_SELECTION_CONTROL_USE_OF_MOUSE);
    ctrl_checkbox(s, KT_SELECTION_SHIFT_OVERRIDES_APPLICATION_S_USE, 'p',
                  HELPCTX(selection_shiftdrag),
                  conf_checkbox_handler, I(CONF_mouse_override));
    ctrl_radiobuttons(s,
                      KT_SELECTION_DEFAULT_SELECTION_MODE_ALT_DRAG,
                      NO_SHORTCUT, 2,
                      HELPCTX(selection_rect),
                      conf_radiobutton_bool_handler,
                      I(CONF_rect_select),
                      KT_KEYBOARD_NORMAL, 'n', I(false),
                      KT_SELECTION_RECTANGULAR_BLOCK, 'r', I(true));

    s = ctrl_getset(b, "Window/Copy & Paste", "clipboards",
                    KT_SELECTION_ASSIGN_COPY_PASTE_ACTIONS);
    ctrl_checkbox(s, KT_CFG_AUTOCOPY_SELECTED_TEXT_TO
                  CLIPNAME_EXPLICIT_OBJECT,
                  NO_SHORTCUT, HELPCTX(selection_autocopy),
                  conf_checkbox_handler, I(CONF_mouseautocopy));
    clipboard_control(s, KT_CFG_MOUSE_PASTE_ACTION, NO_SHORTCUT, 60,
                      HELPCTX(selection_clipactions),
                      CONF_mousepaste, CONF_mousepaste_custom);
    clipboard_control(s, KT_CFG_CTRL_SHIFT_INS, NO_SHORTCUT, 60,
                      HELPCTX(selection_clipactions),
                      CONF_ctrlshiftins, CONF_ctrlshiftins_custom);
    clipboard_control(s, KT_CFG_CTRL_SHIFT_CV, NO_SHORTCUT, 60,
                      HELPCTX(selection_clipactions),
                      CONF_ctrlshiftcv, CONF_ctrlshiftcv_custom);
    s = ctrl_getset(b, "Window/Copy & Paste", "paste",
                    KT_SELECTION_CONTROL_PASTING_OF_TEXT);
    ctrl_checkbox(s, KT_SELECTION_PERMIT_CONTROL_CHARACTERS_IN_PASTED,
                  NO_SHORTCUT, HELPCTX(selection_pastectrl),
                  conf_checkbox_handler, I(CONF_paste_controls));

    /* "Formatting of copied characters" (the RTF box) is Windows-side, in
     * windows/config.c; the set is made here so it sits above the
     * clipboard-command group instead of at the foot of the panel. */
    ctrl_getset(b, "Window/Copy & Paste", "format",
                KT_COPY_FORMATTING_OF_COPIED_CHARACTERS);

    s = ctrl_getset(b, "Window/Copy & Paste", "runclipcmd",
                    KT_SELECTION_RUNNING_THE_CLIPBOARD);
    ctrl_checkbox(s, KT_SELECTION_CONFIRM_BEFORE_RUNNING_THE_CLIPBOARD,
                  NO_SHORTCUT, HELPCTX(kitty_clipcmd),
                  conf_checkbox_handler, I(CONF_runcmdconfirm));
    ctrl_checkbox(s, KT_SELECTION_SHOW_A_TRAY_NOTIFICATION_AFTER,
                  NO_SHORTCUT, HELPCTX(kitty_clipcmd),
                  conf_checkbox_handler, I(CONF_runcmdnotify));

    /*
     * The Window/Copy & Paste/Remote clipboard panels (KiTTY).
     *
     * These controls were all on Window/Copy & Paste until they outgrew it: the
     * clipboard-read work added eleven settings to a panel that already carried
     * the mouse buttons and the clipboard assignments, and the result ran off
     * the bottom of the dialog with half the labels truncated. Split three ways
     * by the question each answers - may the host do it, how much of it, and do
     * I get notified - which also keeps every label short enough to read.
     */
    s = ctrl_getset(b, "Window/Copy & Paste/Remote clipboard", "policy",
                    KT_REMOTE_CLIPBOARD_PERMISSIONS);
#ifdef MOD_FAR2L
    /* KiTTY (far2l): let a remote far2l session read/write the local clipboard.
     * Triples (label, NO_SHORTCUT, I(val)) - 0.84 ctrl_radiobuttons needs the
     * per-button shortcut slot. */
    /* Deny/Allow/Ask rather than Disabled/Enabled: these grant a permission,
     * they do not switch a feature on. The SHARED_CLIPBOARD_* value names still
     * read DISABLED/ENABLED - stored values are unchanged either way. */
    ctrl_radiobuttons(s, KT_REMOTE_CLIPBOARD_FAR2L_SHARED_CLIPBOARD, NO_SHORTCUT, 3,
                      HELPCTX(kitty_osc52_far2l), conf_radiobutton_handler,
                      I(CONF_shared_clipboard),
                      KT_REMOTE_CLIPBOARD_DENY, NO_SHORTCUT, I(SHARED_CLIPBOARD_DISABLED),
                      KT_REMOTE_CLIPBOARD_ALLOW, NO_SHORTCUT, I(SHARED_CLIPBOARD_ENABLED),
                      KT_REMOTE_CLIPBOARD_ASK, NO_SHORTCUT, I(SHARED_CLIPBOARD_ASK));
    /* KiTTY (far2l): the far2l clients answered "Always allow this far2l"
     * are kept per session (Far2lClientIds) - this takes that back without
     * editing the session store. */
    ctrl_pushbutton(s, KT_REMOTE_CLIPBOARD_FAR2L_FORGET, NO_SHORTCUT,
                    HELPCTX(kitty_osc52_far2l), kitty_far2l_forget_handler, P(NULL));
#endif
    /* KiTTY (OSC 52): let the remote host put text on the local clipboard.
     * Same three-way shape as the far2l control above, on purpose. "Ask"
     * answers latch for the rest of the session. */
    ctrl_radiobuttons(s, KT_REMOTE_CLIPBOARD_WRITES_HOST_SETS_YOUR_CLIPBOARD,
                      NO_SHORTCUT, 3,
                      HELPCTX(kitty_osc52_writes), conf_radiobutton_handler,
                      I(CONF_osc52_clipboard),
                      KT_REMOTE_CLIPBOARD_DENY, NO_SHORTCUT, I(OSC52_CLIPBOARD_DENY),
                      KT_REMOTE_CLIPBOARD_ALLOW, NO_SHORTCUT, I(OSC52_CLIPBOARD_ALLOW),
                      KT_REMOTE_CLIPBOARD_ASK, NO_SHORTCUT, I(OSC52_CLIPBOARD_ASK));
    /* KiTTY (OSC 52 read): the other direction - a host requesting the CONTENTS
     * of the clipboard, which we then send to it. Directly under the write
     * control, so both clipboard permissions are found in one place, with the
     * same three buttons in the same order. Allow is for the sessions whose
     * programs the user trusts (a local WSL shell, an administrator's own
     * hosts). The note under the focus checkbox states its risk. */
    ctrl_radiobuttons(s, KT_REMOTE_CLIPBOARD_READS_HOST_ASKS_FOR_YOUR,
                      NO_SHORTCUT, 3,
                      HELPCTX(kitty_osc52_reads), conf_radiobutton_handler,
                      I(CONF_osc52_clipboard_read),
                      KT_REMOTE_CLIPBOARD_DENY, NO_SHORTCUT, I(OSC52_READ_DENY),
                      KT_REMOTE_CLIPBOARD_ALLOW, NO_SHORTCUT, I(OSC52_READ_ALLOW),
                      KT_REMOTE_CLIPBOARD_ASK, NO_SHORTCUT, I(OSC52_READ_ASK));
    /* Covers OSC 52, OSC 5522 AND far2l, which is why the label lists none of
     * them: a rule with an exception in it is not the rule people remember. */
    ctrl_checkbox(s, KT_REMOTE_CLIPBOARD_ONLY_WHILE_THIS_WINDOW_HAS,
                  NO_SHORTCUT, HELPCTX(kitty_osc52_reads),
                  conf_checkbox_handler, I(CONF_clipboard_require_focus));
    ctrl_text(s, KT_REMOTE_CLIPBOARD_READS_ALLOW_NOTE, HELPCTX(kitty_osc52_reads));

    /*
     * The Window/Copy & Paste/Remote clipboard/Limits panel.
     */
    s = ctrl_getset(b, "Window/Copy & Paste/Remote clipboard/Limits", "size",
                    KT_LIMITS_ANY_PROTOCOL_OSC_52_OSC);
    /* One ceiling for OSC 52 and far2l both. Clamped in code (CLIP_MAX_MB_CAP):
     * lowering it only ever helps, but it must not be possible to type a number
     * here that turns a bounded denial of service into an unbounded one. */
    /* 18, not 25, on every box in this panel: these hold two to four digits, and
     * the 25% the other panels use was starving the labels - "Unanswered prompt
     * gives up after, in seconds (0 = never)" lost its unit off the right edge,
     * which is precisely the word that makes the number mean anything. */
    ctrl_editbox(s, KT_LIMITS_LARGEST_PAYLOAD_IN_MB, NO_SHORTCUT, 18,
                 HELPCTX(kitty_osc52_limits), conf_editbox_handler,
                 I(CONF_clipboard_max_mb), ED_INT);
    /* A cap per second rather than a gap between writes: a gap would make the
     * FIRST write of a burst win, leaving a stale clipboard, which is backwards. */
    ctrl_editbox(s, KT_LIMITS_MOST_WRITES_PER_SECOND_0,
                 NO_SHORTCUT, 18, HELPCTX(kitty_osc52_limits), conf_editbox_handler,
                 I(CONF_clipboard_writes_per_sec), ED_INT);

    /* The numbers behind the read dialog. They are settings because the values
     * shipped are guesses - no other terminal implements a hand-over rate limit
     * to copy from - and because someone who wants a five-minute grant instead of
     * ten should not have to argue with us about it. */
    s = ctrl_getset(b, "Window/Copy & Paste/Remote clipboard/Limits", "read",
                    KT_LIMITS_A_GRANTED_CLIPBOARD_READ);
    ctrl_editbox(s, KT_LIMITS_GRANT_OFFERED_IN_MINUTES, NO_SHORTCUT, 18,
                 HELPCTX(kitty_osc52_limits), clipread_field_handler,
                 I(CONF_osc52_read_minutes), ED_INT);
    ctrl_editbox(s, KT_LIMITS_GRANT_OFFERED_IN_REQUESTS, NO_SHORTCUT, 18,
                 HELPCTX(kitty_osc52_limits), clipread_field_handler,
                 I(CONF_osc52_read_requests), ED_INT);
    ctrl_editbox(s, KT_LIMITS_SHORTEST_GAP_BETWEEN_READS,
                 NO_SHORTCUT, 18, HELPCTX(kitty_osc52_limits), clipread_field_handler,
                 I(CONF_osc52_read_interval), ED_INT);
    ctrl_editbox(s, KT_LIMITS_MOST_READS_PER_WINDOW_0,
                 NO_SHORTCUT, 18, HELPCTX(kitty_osc52_limits), clipread_field_handler,
                 I(CONF_osc52_read_max), ED_INT);
    /* "in seconds" has to survive: without a unit the number is meaningless, and
     * it was the unit that fell off the edge. The "(0 = never)" the longer wording
     * carried is the natural reading of a zero timeout anyway. */
    ctrl_editbox(s, KT_LIMITS_UNANSWERED_PROMPT_EXPIRES_IN_SECONDS,
                 NO_SHORTCUT, 18, HELPCTX(kitty_osc52_limits), clipread_field_handler,
                 I(CONF_osc52_read_timeout), ED_INT);
    ctrl_editbox(s, KT_LIMITS_MOST_PROMPTS_PER_TEN_SECONDS, NO_SHORTCUT, 18,
                 HELPCTX(kitty_osc52_limits), clipread_field_handler,
                 I(CONF_osc52_read_dialogs), ED_INT);
    /* OSC 5522 paste events: a privilege an application arms with one mode
     * switch and a keypress then exercises without a dialog, so it gets a
     * clock; the mode itself outlives the clock, the reads then prompt. */
    ctrl_text(s, KT_LIMITS_PASTE_EVENTS_TEXT, HELPCTX(kitty_osc52_paste));
    ctrl_editbox(s, KT_LIMITS_PASTE_EVENTS_DISARM_MINUTES, NO_SHORTCUT, 18,
                 HELPCTX(kitty_osc52_paste), conf_editbox_handler,
                 I(CONF_osc5522_paste_minutes), ED_INT);
    ctrl_editbox(s, KT_LIMITS_PASTE_TOKEN_SECONDS, NO_SHORTCUT, 18,
                 HELPCTX(kitty_osc52_paste), conf_editbox_handler,
                 I(CONF_osc5522_paste_token_secs), ED_INT);

    /*
     * The Window/Copy & Paste/Remote clipboard/Notifications panel.
     */
    s = ctrl_getset(b, "Window/Copy & Paste/Remote clipboard/Notifications", "title",
                    KT_NOTICES_TITLE_BAR);
    /* The two markers answer different questions: permission shows what COULD
     * happen, activity shows what DID. Icons rather than words - the title bar is
     * shared with the connection name - with the standing one bracketed at the end
     * and the transient one bare at the front. */
    ctrl_checkbox(s, KT_NOTICES_MARK_WHILE_A_PERMISSION,
                  NO_SHORTCUT, HELPCTX(kitty_osc52_notices),
                  conf_checkbox_handler, I(CONF_osc52_title_mark));
    ctrl_checkbox(s, KT_NOTICES_ALSO_MARK_A_STANDING_ALLOW,
                  NO_SHORTCUT, HELPCTX(kitty_osc52_notices),
                  conf_checkbox_handler, I(CONF_clipboard_mark_always));
    ctrl_checkbox(s, KT_NOTICES_MARK_WHEN_THE_HOST_ACTUALLY,
                  NO_SHORTCUT, HELPCTX(kitty_osc52_notices),
                  clipmark_check_handler, I(CONF_clipboard_activity_mark));
    clipmark_secs = ctrl_editbox(s, KT_NOTICES_THAT_MARKER_STAYS_UP,
                 NO_SHORTCUT, 18, HELPCTX(kitty_osc52_notices), clipmark_secs_handler,
                 I(CONF_clipboard_activity_secs), ED_INT);
    /* Windows 11 build 22000+ only; silently does nothing on Windows 10, which
     * is why the title marker above has to carry the meaning by itself. */
    ctrl_checkbox(s, KT_NOTICES_TINT_THE_TITLE_BAR,
                  NO_SHORTCUT, HELPCTX(kitty_osc52_notices),
                  conf_checkbox_handler, I(CONF_osc52_colour_frame));

    s = ctrl_getset(b, "Window/Copy & Paste/Remote clipboard/Notifications", "tray",
                    KT_NOTICES_NOTIFICATION_AREA);
    /* One switch for every remote-clipboard balloon - permission granted or
     * expired, request refused, payload too large - across all three protocols.
     * The balloons are rate-limited and report it, and clicking one opens the
     * Event Log, which is where the events actually all are. */
    ctrl_checkbox(s, KT_NOTICES_SHOW_TRAY_NOTIFICATIONS_FOR_CLIPBOARD,
                  NO_SHORTCUT, HELPCTX(kitty_osc52_notices),
                  conf_checkbox_handler, I(CONF_clipboard_notify));

    /*
     * The Window/Copy & Paste/Character classes panel: the
     * class list alone - the RTF box moved up to the Copy & Paste panel.
     */
    s = ctrl_getset(b, "Window/Copy & Paste/Character classes", "charclass",
                    KT_COPY_CLASSES_OF_CHARACTER_THAT_GROUP);
    ctrl_text(s, KT_COPY_CLASSES_EXPLAIN, HELPCTX(copy_charclasses));
    ccd = (struct charclass_data *)
        ctrl_alloc(b, sizeof(struct charclass_data));
    ccd->listbox = ctrl_listbox(s, KT_COPY_CHARACTER_CLASSES, 'e',
                                HELPCTX(copy_charclasses),
                                charclass_handler, P(ccd));
    ccd->listbox->listbox.multisel = 1;
    ccd->listbox->listbox.ncols = 4;
    ccd->listbox->listbox.percentages = snewn(4, int);
    ccd->listbox->listbox.percentages[0] = 15;
    ccd->listbox->listbox.percentages[1] = 25;
    ccd->listbox->listbox.percentages[2] = 20;
    ccd->listbox->listbox.percentages[3] = 40;
    ctrl_columns(s, 2, 67, 33);
    ccd->editbox = ctrl_editbox(s, KT_COPY_SET_TO_CLASS, 't', 50,
                                HELPCTX(copy_charclasses),
                                charclass_handler, P(ccd), P(NULL));
    ccd->editbox->column = 0;
    ccd->button = ctrl_pushbutton(s, KT_COPY_SET, 's',
                                  HELPCTX(copy_charclasses),
                                  charclass_handler, P(ccd));
    ccd->button->column = 1;
    ctrl_columns(s, 1, 100);

    /*
     * The Window/Colours panel.
     */
    s = ctrl_getset(b, "Window/Appearance/Colours", "general",
                    KT_COLOURS_GENERAL_OPTIONS_FOR_COLOUR_USAGE);
    ctrl_checkbox(s, KT_COLOURS_ALLOW_TERMINAL_TO_SPECIFY_ANSI, 'i',
                  HELPCTX(colours_ansi),
                  conf_checkbox_handler, I(CONF_ansi_colour));
    ctrl_checkbox(s, KT_COLOURS_ALLOW_TERMINAL_TO_USE_XTERM, '2',
                  HELPCTX(colours_xterm256), conf_checkbox_handler,
                  I(CONF_xterm_256_colour));
    ctrl_checkbox(s, KT_COLOURS_ALLOW_TERMINAL_TO_USE_24, '4',
                  HELPCTX(colours_truecolour), conf_checkbox_handler,
                  I(CONF_true_colour));
    ctrl_radiobuttons(s, KT_COLOURS_INDICATE_BOLDED_TEXT_BY_CHANGING, 'b', 3,
                      HELPCTX(colours_bold),
                      conf_radiobutton_handler, I(CONF_bold_style),
                      KT_COLOURS_THE_FONT, I(BOLD_STYLE_FONT),
                      KT_COLOURS_THE_COLOUR, I(BOLD_STYLE_COLOUR),
                      KT_KEYBOARD_BOTH, I(BOLD_STYLE_FONT | BOLD_STYLE_COLOUR));
#ifdef MOD_TUTTYCOLOR
    /* KiTTY (TuTTY): extra colour toggles. The palette gains "Underlined Text",
     * "Selected Text" and "Selected Background" slots (editable in the list
     * below). under_colour colours underlined text; sel_colour rendering is
     * deferred (slots exist + are editable). */
    ctrl_checkbox(s, KT_COLOURS_COLOUR_UNDERLINED_TEXT, NO_SHORTCUT,
                  HELPCTX(kitty_colour_extra), kitty_checkbox_int_handler,
                  I(CONF_under_colour));
    ctrl_checkbox(s, KT_COLOURS_COLOUR_SELECTED_TEXT, NO_SHORTCUT,
                  HELPCTX(kitty_colour_extra), kitty_checkbox_int_handler,
                  I(CONF_sel_colour));
#endif

    /* KiTTY: the adjust block is its own leaf under Colours - the general
     * switches and the palette editor are different errands, and together
     * they made one tall panel. */
    s = ctrl_getset(b, "Window/Appearance/Colours/Precise colours", "adjust",
                    KT_COLOURS_PRECISE_COLOURS);
    ctrl_text(s, KT_COLOURS_SELECT_A_COLOUR,
              HELPCTX(colours_config));
    ctrl_columns(s, 2, 67, 33);
    cd = (struct colour_data *)ctrl_alloc(b, sizeof(struct colour_data));
    cd->listbox = ctrl_listbox(s, KT_COLOURS_SELECT_A_COLOUR_TO_ADJUST, 'u',
                               HELPCTX(colours_config), colour_handler, P(cd));
    cd->listbox->column = 0;
    cd->listbox->listbox.height = 7;
    c = ctrl_text(s, KT_COLOURS_RGB_VALUE, HELPCTX(colours_config));
    c->column = 1;
    cd->redit = ctrl_editbox(s, KT_COLOURS_RED, 'r', 50, HELPCTX(colours_config),
                             colour_handler, P(cd), P(NULL));
    cd->redit->column = 1;
    cd->gedit = ctrl_editbox(s, KT_COLOURS_GREEN, 'n', 50, HELPCTX(colours_config),
                             colour_handler, P(cd), P(NULL));
    cd->gedit->column = 1;
    cd->bedit = ctrl_editbox(s, KT_COLOURS_BLUE, 'e', 50, HELPCTX(colours_config),
                             colour_handler, P(cd), P(NULL));
    cd->bedit->column = 1;
    cd->button = ctrl_pushbutton(s, KT_COLOURS_MODIFY, 'm', HELPCTX(colours_config),
                                 colour_handler, P(cd));
    cd->button->column = 1;
    ctrl_columns(s, 1, 100);
}

/* The Connection panel and Connection/Login sub-panel (network utilities
 * only: the whole body is guarded by protocol >= 0). */
void scb_panel_connection(struct controlbox *b, bool midsession, int protocol)
{
    struct environ_data *ed;
    struct controlset *s;
    dlgcontrol *c;

    /*
     * The Connection panel. This doesn't show up if we're in a
     * non-network utility such as pterm. We detect this by being
     * passed a protocol < 0.
     */
    if (protocol >= 0) {
        ctrl_settitle(b, "Connection", KT_CONNECTION_OPTIONS_CONTROLLING_THE_CONNECTION);

        s = ctrl_getset(b, "Connection", "keepalive",
                        KT_CONNECTION_SENDING_OF_NULL_PACKETS);
        ctrl_editbox(s, KT_CONNECTION_SECONDS_BETWEEN_KEEPALIVES_0, 'k', 20,
                     HELPCTX(connection_keepalive),
                     conf_editbox_handler, I(CONF_ping_interval), ED_INT);
        ctrl_editbox(s, KT_CONNECTION_ANTI_IDLE_STRING, NO_SHORTCUT, 50,
                     HELPCTX(kitty_antiidle), conf_editbox_handler,
                     I(CONF_antiidle), ED_STR);

        if (!midsession) {
            s = ctrl_getset(b, "Connection", "tcp",
                            KT_CONNECTION_LOW_LEVEL_TCP_CONNECTION_OPTIONS);
            ctrl_checkbox(s, KT_CONNECTION_DISABLE_NAGLE_S_ALGORITHM_TCP,
                          'n', HELPCTX(connection_nodelay),
                          conf_checkbox_handler,
                          I(CONF_tcp_nodelay));
            ctrl_checkbox(s, KT_CONNECTION_ENABLE_TCP_KEEPALIVES_SO_KEEPALIVE,
                          'p', HELPCTX(connection_tcpkeepalive),
                          conf_checkbox_handler,
                          I(CONF_tcp_keepalives));
#ifndef NO_IPV6
            s = ctrl_getset(b, "Connection", "ipversion",
                            KT_CONNECTION_INTERNET_PROTOCOL_VERSION);
            ctrl_radiobuttons(s, NULL, NO_SHORTCUT, 3,
                              HELPCTX(connection_ipversion),
                              conf_radiobutton_handler,
                              I(CONF_addressfamily),
                              KT_TERMINAL_AUTO, 'u', I(ADDRTYPE_UNSPEC),
                              KT_CONNECTION_IPV4, '4', I(ADDRTYPE_IPV4),
                              KT_CONNECTION_IPV6, '6', I(ADDRTYPE_IPV6));
#endif

#ifdef MOD_RECONNECT
            /* KiTTY auto-reconnect (INT keys -> kitty_checkbox_int_handler;
             * engine wired separately). Gated by GetAutoreconnectFlag(). */
            s = ctrl_getset(b, "Connection", "reconnect",
                            KT_CONNECTION_RECONNECT_OPTIONS);
            if (GetAutoreconnectFlag()) {
                ctrl_checkbox(s, KT_CONNECTION_ATTEMPT_TO_RECONNECT_ON_SYSTEM,
                              NO_SHORTCUT, HELPCTX(kitty_reconnect),
                              kitty_checkbox_int_handler,
                              I(CONF_wakeup_reconnect));
                ctrl_checkbox(s, KT_CONNECTION_ATTEMPT_TO_RECONNECT_ON_CONNECTION,
                              NO_SHORTCUT, HELPCTX(kitty_reconnect),
                              kitty_checkbox_int_handler,
                              I(CONF_failure_reconnect));
                /* hknet/KiTTY#66: this server's tolerance for failed
                 * logins (a fail2ban bastion vs a lab VM) - the global
                 * table, or no retry where the server saw a login */
                ctrl_droplist(s, KT_RC_SESS_LOGIN, NO_SHORTCUT, 50,
                              HELPCTX(kitty_reconnect),
                              kitty_reconnect_login_handler,
                              I(CONF_reconnect_login));
            } else {
                /* The master switch is off (it is on by default): one
                 * short line stating it and where it is, rather than
                 * leaving the group out and the feature unfindable.
                 * With the switch on, nothing - the boxes speak for
                 * themselves. */
                ctrl_text(s, KT_CONNECTION_RECONNECT_GLOBAL_OFF,
                          HELPCTX(kitty_reconnect));
            }
#endif

            /* One block for the three fields that prepare a connection
             * before it authenticates - three single-field frames each
             * repeating its field's own words were furniture, not
             * structure. */
            s = ctrl_getset(b, "Connection", "authopts",
                            KT_CONNECTION_CONNECTION_PREPARATION);
            {
                const char *label = backend_vt_from_proto(PROT_SSH) ?
                    KT_CFG_LOGHOST_SSH :
                    KT_CFG_LOGHOST;
                ctrl_editbox(s, label, 'm', 100,
                             HELPCTX(connection_loghost),
                             conf_editbox_handler, I(CONF_loghost), ED_STR);
            }
            ctrl_editbox(s, KT_CONNECTION_COMMAND_TO_RUN_BEFORE_CONNECTION, 'b', 100,
                         HELPCTX(connection_pre_hook),
                         conf_editbox_handler, I(CONF_pre_connect_command), ED_STR);

#ifdef MOD_PORTKNOCKING
            /* KiTTY: port-knocking sequence. Sent by kitty/kitty_knock.c,
             * started from start_backend() before the connect. */
            ctrl_editbox(s, KT_CONNECTION_PORT_KNOCKING_SEQUENCE, NO_SHORTCUT, 100,
                         HELPCTX(kitty_knocking), conf_editbox_handler,
                         I(CONF_portknockingoptions), ED_STR);
            ctrl_text(s, KT_CONNECTION_A_COMMA_SEPARATED_LIST, HELPCTX(kitty_knocking));
            ctrl_text(s, KT_CONNECTION_EXAMPLE_2001_TCP_1_S,
                      HELPCTX(kitty_knocking));
#endif
        }

        /*
         * A sub-panel Connection/Login, containing options that
         * decide on data to send to the server.
         */
        if (!midsession) {
            ctrl_settitle(b, "Connection/Login", KT_LOGIN_OPTIONS_CONTROLLING_THE_LOGIN);

            s = ctrl_getset(b, "Connection/Login", "login",
                            KT_DATA_LOGIN_DETAILS);
            ctrl_editbox(s, KT_DATA_AUTO_LOGIN_USERNAME, 'u', 50,
                         HELPCTX(connection_username),
                         conf_editbox_handler, I(CONF_username), ED_STR);
            /* No "Alternate host name (HostAlt)" box here. HostAlt never had a
             * reader: KiTTY wrote the host into it when Inherit New Session
             * cleared CONF_host, and the only code that ever read it back was
             * commented out upstream. This port then gave it an editbox, so
             * users could type into a field that did nothing. The job it was
             * meant to do is now done properly by CONF_host_inherited
             * (cyd01/KiTTY#519). The conf key itself is kept so existing saved
             * sessions still load without complaint. */
            {
                /* We assume the local username is sufficiently stable
                 * to include on the dialog box. */
                char *user = get_username();
                /* KiTTY: in demo-screenshot mode a NEUTRAL name - the real
                 * account name of whoever renders the documentation shots
                 * must not end up in a published image. */
                extern Filename *dialog_box_demo_screenshot_filename;
                char *userlabel = dupprintf(KT_CFG_USE_SYSTEM_USERNAME,
                                            dialog_box_demo_screenshot_filename
                                            ? "user"
                                            : (user ? user : ""));
                sfree(user);
                ctrl_radiobuttons(s, KT_DATA_WHEN_USERNAME_IS_NOT_SPECIFIED, 'n', 4,
                                  HELPCTX(connection_username_from_env),
                                  conf_radiobutton_bool_handler,
                                  I(CONF_username_from_env),
                                  KT_DATA_PROMPT, I(false),
                                  userlabel, I(true));
                sfree(userlabel);
            }

            /* KiTTY auto-command: sent automatically after login. */
            dlgcontrol *cpw;
            cpw = ctrl_editbox(s, KT_DATA_AUTO_LOGIN_PASSWORD, NO_SHORTCUT, 50,
                               HELPCTX(kitty_autologin), kitty_autopw_handler,
                               I(CONF_password), ED_STR);
            cpw->editbox.password = true;
            g_autopw_ctrl = cpw;
            ctrl_checkbox(s, KT_DATA_SHOW_PASSWORD, NO_SHORTCUT,
                          HELPCTX(kitty_autologin), kitty_showpw_handler,
                          P(&g_autopw_ctrl));
            ctrl_editbox(s, KT_DATA_AUTO_COMMAND_AFTER_LOGIN, NO_SHORTCUT,
                         50, HELPCTX(kitty_autologin),
                         conf_editbox_handler,
                         I(CONF_autocommand), ED_STR);
            /*
             * The login script, readable and editable.
             *
             * It used to be a single-line box bound straight to the STORED
             * value, which meant it showed protected gibberish and - worse -
             * writing in it produced a value no decoder could open, so the
             * script silently stopped working. It now shows the script the
             * way it is written in a script file: one entry per line,
             * alternating what to wait for and what to send.
             *
             * The "Login script file:" picker that used to sit above this is
             * GONE. It was bound to CONF_scriptfile, which belongs to the
             * rutty scripting on Session > Scripting - so choosing a file
             * here silently changed THAT setting and did nothing whatever for
             * the login script, which nothing ever read it for. Load a file
             * with -loginscript; edit it here afterwards.
             */
            g_loginscript_ctrl =
                ctrl_editbox_multiline(s, KT_DATA_LOGIN_SCRIPT_WAIT,
                                       NO_SHORTCUT, 8, false,
                                       HELPCTX(kitty_loginscript),
                                       kitty_loginscript_handler,
                                       I(CONF_scriptfilecontent), ED_STR);
            /* Replaces classic's picker, which read a file into the session
             * and cleared itself. This only fills the box - what gets saved
             * is what you can see and edit above. */
            ctrl_pushbutton(s, KT_DATA_LOAD_SCRIPT_FROM_FILE, NO_SHORTCUT,
                            HELPCTX(kitty_loginscript),
                            kitty_loginscript_load_handler, I(0));

            /* KiTTY: terminal identification and the environment block each
             * get a leaf under Data - the login settings alone fill the
             * parent panel. */
            ctrl_settitle(b, "Connection/Login/Terminal details",
                          KT_DATA_TERMINAL_DETAILS_SENT);
            s = ctrl_getset(b, "Connection/Login/Terminal details", "term",
                            KT_DATA_TERMINAL_DETAILS);
            ctrl_editbox(s, KT_DATA_TERMINAL_TYPE_STRING, 't', 50,
                         HELPCTX(connection_termtype),
                         conf_editbox_handler, I(CONF_termtype), ED_STR);
            ctrl_editbox(s, KT_DATA_TERMINAL_SPEEDS, 's', 50,
                         HELPCTX(connection_termspeed),
                         conf_editbox_handler, I(CONF_termspeed), ED_STR);

            ctrl_settitle(b, "Connection/Login/Environment",
                          KT_DATA_ENVIRONMENT_VARIABLES_SENT);
            /* KiTTY: the base of %KITTY_WINDOW% (cyd01/KiTTY#473) - here,
             * above the variables that send it. Each window of the session
             * adds its own number: <base>-1, <base>-2. Not displayed;
             * -winname and "Terminal Name..." name one window instead. */
            s = ctrl_getset(b, "Connection/Login/Environment", "ident",
                            NULL);
            /* 100 = label on its own line: it is too long to share one */
            ctrl_editbox(s, KT_TITLE_WINDOW_NAME, NO_SHORTCUT, 100,
                         HELPCTX(kitty_window_name),
                         conf_editbox_handler, I(CONF_window_name),
                         ED_STR);
            s = ctrl_getset(b, "Connection/Login/Environment", "env",
                            KT_DATA_ENVIRONMENT_VARIABLES);
            ctrl_columns(s, 2, 80, 20);
            ed = (struct environ_data *)
                ctrl_alloc(b, sizeof(struct environ_data));
            ed->varbox = ctrl_editbox(s, KT_DATA_VARIABLE, 'v', 60,
                                      HELPCTX(telnet_environ),
                                      environ_handler, P(ed), P(NULL));
            ed->varbox->column = 0;
            ed->valbox = ctrl_editbox(s, KT_DATA_VALUE, 'l', 60,
                                      HELPCTX(telnet_environ),
                                      environ_handler, P(ed), P(NULL));
            ed->valbox->column = 0;
            ed->addbutton = ctrl_pushbutton(s, KT_DATA_ADD, 'd',
                                            HELPCTX(telnet_environ),
                                            environ_handler, P(ed));
            ed->addbutton->column = 1;
            ed->rembutton = ctrl_pushbutton(s, KT_DATA_REMOVE, 'r',
                                            HELPCTX(telnet_environ),
                                            environ_handler, P(ed));
            ed->rembutton->column = 1;
            ctrl_columns(s, 1, 100);
            /* A header row over the list's two columns, in the columns'
             * own proportions - the listbox control has no header of its
             * own. */
            ctrl_columns(s, 2, 30, 70);
            c = ctrl_text(s, KT_DATA_HEADER_NAME, HELPCTX(telnet_environ));
            c->column = 0;
            c = ctrl_text(s, KT_DATA_HEADER_CONTENT, HELPCTX(telnet_environ));
            c->column = 1;
            ctrl_columns(s, 1, 100);
            ed->listbox = ctrl_listbox(s, NULL, NO_SHORTCUT,
                                       HELPCTX(telnet_environ),
                                       environ_handler, P(ed));
            /* On its own leaf the list is the panel's point: give it real
             * room rather than the three rows it had in Data's corner. */
            ed->listbox->listbox.height = 9;
            ed->listbox->listbox.ncols = 2;
            ed->listbox->listbox.percentages = snewn(2, int);
            ed->listbox->listbox.percentages[0] = 30;
            ed->listbox->listbox.percentages[1] = 70;
        }

    }
}

/* The Connection/Proxy panel (not available mid-session). */
void scb_panel_proxy(struct controlbox *b, bool midsession)
{
    struct controlset *s;
    dlgcontrol *c;

    if (!midsession) {
        /*
         * The Connection/Proxy panel.
         */
        ctrl_settitle(b, "Connection/Proxy",
                      KT_PROXY_OPTIONS_CONTROLLING_PROXY_USAGE);

        /* KiTTY: the named-proxy EDITOR first, because it is where the reusable
         * definitions come from, and the two things below it both consume one.
         * (It used to sit at the foot of the panel, under the session's own
         * fields.) */
        if (kitty_proxy_editor_available()) {
            s = ctrl_getset(b, "Connection/Proxy", "editnamed",
                            KT_PROXY_NAMED_PROXIES_PROXY_TEMPLATES);
            ctrl_pushbutton(s, KT_PROXY_EDIT_NAMED_PROXIES, NO_SHORTCUT,
                            HELPCTX(kitty_proxy_buttons), kitty_proxyedit_handler, P(NULL));
        }
        s = ctrl_getset(b, "Connection/Proxy", "basics",
                        KT_PROXY_THIS_SESSION_S_OWN_PROXY);
        /* KiTTY: the notice used to be a three-line paragraph HERE, added
         * only while the mode was armed. Two things were wrong with it and both
         * came from the same mistake - it was built at panel-construction time:
         *  - it could not change, so switching the mode off left it insisting
         *    the mode was on;
         *  - the three extra lines pushed the workplace box's own button off the
         *    bottom of the config box, behind Open/Cancel.
         * The live state now sits in the workplace box below, on a text control
         * that is relabelled as the state moves. Nothing is shown twice. */
        c = ctrl_droplist(s, KT_PROXY_PROXY_TYPE, 't', 70,
                          HELPCTX(proxy_type), proxy_type_handler, I(0));
        ctrl_columns(s, 2, 80, 20);
        c = ctrl_editbox(s, KT_PROXY_PROXY_HOSTNAME, 'y', 100,
                         HELPCTX(proxy_main),
                         conf_editbox_handler,
                         I(CONF_proxy_host), ED_STR);
        c->column = 0;
        c = ctrl_editbox(s, KT_PROXY_PORT, 'p', 100,
                         HELPCTX(proxy_main),
                         conf_editbox_handler,
                         I(CONF_proxy_port),
                         ED_INT);
        c->column = 1;
        ctrl_columns(s, 1, 100);
        ctrl_editbox(s, KT_PROXY_EXCLUDE_HOSTS_IPS, 'e', 100,
                     HELPCTX(proxy_exclude),
                     conf_editbox_handler,
                     I(CONF_proxy_exclude_list), ED_STR);
        ctrl_checkbox(s, KT_PROXY_CONSIDER_PROXYING_LOCAL_HOST_CONNECTIONS, 'x',
                      HELPCTX(proxy_exclude),
                      conf_checkbox_handler,
                      I(CONF_even_proxy_localhost));
        ctrl_radiobuttons(s, KT_PROXY_DO_DNS_NAME_LOOKUP, 'd', 3,
                          HELPCTX(proxy_dns),
                          conf_radiobutton_handler,
                          I(CONF_proxy_dns),
                          KT_PROXY_NO, I(FORCE_OFF),
                          KT_TERMINAL_AUTO, I(AUTO),
                          KT_PROXY_YES, I(FORCE_ON));
        ctrl_editbox(s, KT_PROXY_USERNAME, 'u', 60,
                     HELPCTX(proxy_auth),
                     conf_editbox_handler,
                     I(CONF_proxy_username), ED_STR);
        c = ctrl_editbox(s, KT_PROXY_PASSWORD, 'w', 60,
                         HELPCTX(proxy_auth),
                         kitty_proxypw_handler,
                         I(CONF_proxy_password), ED_STR);
        c->editbox.password = true;
        g_proxypw_ctrl = c;
        ctrl_checkbox(s, KT_DATA_SHOW_PASSWORD, NO_SHORTCUT,
                      HELPCTX(proxy_auth), kitty_showpw_handler,
                      P(&g_proxypw_ctrl));
        ctrl_editbox(s, KT_PROXY_COMMAND_TO_SEND_TO_PROXY, 'm', 100,
                     HELPCTX(proxy_command),
                     conf_editbox_handler,
                     I(CONF_proxy_telnet_command), ED_STR);

        ctrl_radiobuttons(s, KT_PROXY_PRINT_PROXY_DIAGNOSTICS, 'r', 5,
                          HELPCTX(proxy_logging),
                          conf_radiobutton_handler,
                          I(CONF_proxy_log_to_term),
                          KT_PROXY_NO, I(FORCE_OFF),
                          KT_PROXY_YES, I(FORCE_ON),
                          KT_PROXY_ONLY_UNTIL_SESSION_STARTS, I(AUTO));
        /* KiTTY: the pre-set loader, after the session's own fields. It
         * adopts a template into this session, so it is not one of those
         * fields - it is something the user reaches for on purpose. */
        if (kitty_has_proxy_definitions()) {
            struct pxload_data *pd = (struct pxload_data *)
                ctrl_alloc(b, sizeof(struct pxload_data));
            memset(pd, 0, sizeof(*pd));
            s = ctrl_getset(b, "Connection/Proxy", "loadnamed",
                            KT_PROXY_NAMED_PROXY_PRE_SETS);
            ctrl_columns(s, 2, 75, 25);
            pd->list = ctrl_droplist(s, NULL, NO_SHORTCUT, 100,
                                     HELPCTX(kitty_proxy_buttons),
                                     kitty_pxload_inline_handler, P(pd));
            pd->list->column = 0;
            pd->button = ctrl_pushbutton(s, KT_PROXY_LOAD, NO_SHORTCUT,
                                         HELPCTX(kitty_proxy_buttons),
                                         kitty_pxload_inline_handler, P(pd));
            pd->button->column = 1;
            ctrl_columns(s, 1, 100);
            kitty_pxload_active = pd;
        }
        /* KiTTY: workplace proxy mode, LAST on the panel and in a box of its own.
         * Everything above it is this session's configuration; this is not. It is
         * an application-wide switch that overrides every session at once, and
         * putting it between the preset loader and the session's own fields (where
         * it first sat) read as though it were part of them. */
        /* The leaf is ALWAYS in the tree now. Without a named proxy the
         * controls grey out and the info line under the state reports it -
         * a leaf that appeared and disappeared with the proxy count read as
         * a bug, and gave no hint where the feature had gone. */
        /* An Application leaf, so [ConfigBox] applicationsettings=no
         * takes it away with the rest of that tab. */
        if (GetConfigBoxApplicationSettingsFlag()) {
            struct wpmode_data *wd = (struct wpmode_data *)
                ctrl_alloc(b, sizeof(struct wpmode_data));
            memset(wd, 0, sizeof(*wd));
            kitty_wpmode_active = wd;   /* what the tray-change poll repaints */
            /* KiTTY: its OWN leaf under Proxy. It is an application-wide
             * switch, not a session setting, and sharing the Proxy panel
             * both crowded the panel and made it read like one. */
            ctrl_settitle(b, KCFG_PATH_WORKPLACE,
                          KT_WORKPLACE_PROXY_WORKPLACE_PROXY_MODE_APPLICATION_WIDE);
            s = ctrl_getset(b, KCFG_PATH_WORKPLACE, "workplace",
                            KITTY_WORKPLACE_BOX_TITLE);
            /* The "not a setting of this session" lead is gone: on the
             * Application tab that is what EVERY panel is, so the sentence
             * added nothing here any more. */
            /* The live state, drawn BOLD RED while the mode is on so it is seen
             * rather than read: this is the one line on the panel that shows
             * something is overriding every session right now.
             *
             * WARNING: Relabelled in place (see dlg_label_change), so the two wordings
             * must occupy the same number of lines - the control's height was
             * fixed when the panel was built. Both are one line at this width.
             *
             * WARNING: It states the connection WILL USE the workplace proxy; it does
             * not state "these settings are ignored". That would not be true in
             * every case - a proxy Host matching a saved session still drags that
             * session's configuration in - and the first person to hit a chained
             * case would find the notice lying to them. */
            wd->state = ctrl_text(s, KITTY_WORKPLACE_STATE_OFF, HELPCTX(kitty_workplace));
            ctrl_text(s, KT_WORKPLACE_PROXY_WHILE_IT_IS_ON_EVERY,
                      HELPCTX(kitty_workplace));
            /* Relabelled in place like the state line above, so both wordings
             * must stay one line at panel width. */
            wd->noproxy = ctrl_text(s, kitty_has_proxy_definitions() ? " " :
                                    KT_WORKPLACE_PROXY_NEEDS_NAMED,
                                    HELPCTX(kitty_workplace));
            /* Label kept to the length of "Named proxy settings:" above: at 60%
             * droplist width the label gets the other 40%, and "Proxy for every
             * connection:" was clipped to "Proxy for every" - the same squeeze
             * that once clipped the "Load into this window" button. */
            wd->list = ctrl_droplist(s, KT_WORKPLACE_PROXY_PROXY_FOR_EVERYTHING, NO_SHORTCUT,
                                     60, HELPCTX(kitty_workplace),
                                     kitty_wpmode_handler, P(wd));
            wd->hours = ctrl_droplist(s, KT_WORKPLACE_PROXY_SWITCH_OFF_AFTER, NO_SHORTCUT,
                                      60, HELPCTX(kitty_workplace),
                                      kitty_wpmode_handler, P(wd));
            wd->button = ctrl_pushbutton(s, KT_WORKPLACE_PROXY_SWITCH, NO_SHORTCUT,
                                         HELPCTX(kitty_workplace),
                                         kitty_wpmode_handler, P(wd));
        }
    }
}

/*
 * One protocol and one port per transfer tool (kscp, WinSCP, FileZilla).
 *
 * The port field is per session and empty by default; empty means the
 * standard port of the protocol chosen beside it, which for SFTP/SCP is the
 * session's own port and for kscp the global kscp port before that.
 * kitty_xfer_default_port() is the one place that rule lives, and the field
 * shows its answer as a CUE BANNER, so an empty box always states the port
 * actually in use. A cue banner needs a Unicode edit and comctl32 v6:
 * Windows before Vista show nothing there, and the port still applies.
 *
 * The banner follows a click on the radios because the radio handler
 * refreshes the port control, whose EVENT_REFRESH is the only place that
 * writes it.
 */
#define XFER_TOOL_KSCP      0
#define XFER_TOOL_WINSCP    1
#define XFER_TOOL_FILEZILLA 2

/* ==== The transfer tools' protocol and port rows ======================== */

static int xfer_tool_protocol_key(int tool)
{
    switch (tool) {
      case XFER_TOOL_KSCP:   return CONF_kscp_protocol;
      case XFER_TOOL_WINSCP: return CONF_winscpprot;
      default:               return CONF_filezilla_protocol;
    }
}

/* The EDIT window of a labelled edit box. The control reserves ids for its
 * label too, and the first of them is the label, so the edit is a couple of
 * ids along - found by class name rather than by counting. */
static HWND xfer_port_edit_hwnd(dlgcontrol *ctrl, dlgparam *dlg)
{
    HWND h = kitty_dlg_ctrl_hwnd(dlg, ctrl), parent;
    char cls[16];
    int base, k;

    if (!h)
        return NULL;
    parent = GetParent(h);
    base = GetDlgCtrlID(h);
    for (k = 0; k < 3; k++) {
        HWND c = GetDlgItem(parent, base + k);
        if (c && GetClassNameA(c, cls, sizeof(cls)) && !stricmp(cls, "Edit"))
            return c;
    }
    return NULL;
}

static void xfer_port_hint(dlgcontrol *ctrl, dlgparam *dlg, Conf *conf, int tool)
{
    /* kitty/kitty.h states the rules; kitty_xfer.c applies them. Declared here
     * rather than by including kitty.h, which this file does not. */
    HWND h = xfer_port_edit_hwnd(ctrl, dlg);
    wchar_t hint[24];
    char num[24];
    LONG_PTR style;
    int port;

    if (!h)
        return;
    /* A port is a number: let the control itself refuse the rest. ES_NUMBER
     * works on every Windows this runs on, XP included, and needs no message
     * handling of ours. Five digits is the whole of 1..65535. Setting it here
     * costs nothing when it is already set. */
    style = GetWindowLongPtr(h, GWL_STYLE);
    if (!(style & ES_NUMBER))
        SetWindowLongPtr(h, GWL_STYLE, style | ES_NUMBER);
    SendMessage(h, EM_SETLIMITTEXT, 5, 0);
    port = kitty_xfer_default_port(conf, tool,
                                   conf_get_int(conf, xfer_tool_protocol_key(tool)));
    if (port > 0)
        sprintf(num, "%d", port);
    else
        num[0] = '\0';
    if (MultiByteToWideChar(CP_ACP, 0, num, -1, hint, lenof(hint)))
        SendMessageW(h, EM_SETCUEBANNER, TRUE, (LPARAM)hint);
}

/* context: the port's CONF_ key. context2: the tool. */
static void xfer_port_handler(dlgcontrol *ctrl, dlgparam *dlg,
                              void *data, int event)
{
    Conf *conf = (Conf *)data;
    int key = ctrl->context.i;

    if (event == EVENT_REFRESH) {
        /* This set fires a VALCHANGE that stores the same string back; the
         * hint is written afterwards so the reentry cannot undo it. */
        dlg_editbox_set(ctrl, dlg, conf_get_str(conf, key));
        xfer_port_hint(ctrl, dlg, conf, ctrl->context2.i);
    } else if (event == EVENT_VALCHANGE) {
        /* ES_NUMBER on the control is what keeps the field numeric. This is
         * the safety net for anything that reaches the text another way: what
         * is stored is digits only, at most five, and the control is left
         * alone so the caret does not move under the typist. */
        char *s = dlg_editbox_get(ctrl, dlg);
        char clean[8];
        int i, n = 0;

        for (i = 0; s[i] && n < 5; i++)
            if (s[i] >= '0' && s[i] <= '9')
                clean[n++] = s[i];
        clean[n] = '\0';
        conf_set_str(conf, key, clean);
        sfree(s);
    }
}

/* The tool's protocol radios. context2 holds the port control beside them,
 * so the hint follows the choice. */
static void kitty_xfer_protocol_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                        void *data, int event)
{
    conf_radiobutton_handler(ctrl, dlg, data, event);
    if (event == EVENT_VALCHANGE && ctrl->context2.p)
        dlg_refresh((dlgcontrol *)ctrl->context2.p, dlg);
}

/* Protocol radios + "Port:" for one tool, in that order, wired together. */
static void xfer_protocol_port_controls(struct controlset *s, int tool,
                                        HelpCtx helpctx)
{
    dlgcontrol *radio = NULL, *port;

    /* So the out-of-range sweep in windows/dialog.c covers these radios too:
     * they store their int exactly as conf_radiobutton_handler does. */
    kitty_conf_register_radio_handler(kitty_xfer_protocol_handler);

    switch (tool) {
      case XFER_TOOL_KSCP:
        radio = ctrl_radiobuttons(s, KT_XFER_PROTOCOL, NO_SHORTCUT, 2,
                                  helpctx, kitty_xfer_protocol_handler,
                                  I(CONF_kscp_protocol),
                                  KT_XFER_PROTO_SFTP, NO_SHORTCUT, I(1),
                                  KT_XFER_PROTO_SCP,  NO_SHORTCUT, I(0));
        port = ctrl_editbox(s, KT_XFER_PORT, NO_SHORTCUT, 20, helpctx,
                            xfer_port_handler, I(CONF_kscp_port), I(tool));
        break;
      case XFER_TOOL_WINSCP:
        /* Two abreast: "FTPS (implicit TLS, legacy)" does not fit three. */
        radio = ctrl_radiobuttons(s, KT_XFER_PROTOCOL, NO_SHORTCUT, 2,
                                  helpctx, kitty_xfer_protocol_handler,
                                  I(CONF_winscpprot),
                                  KT_XFER_PROTO_SFTP,  NO_SHORTCUT, I(1),
                                  KT_XFER_PROTO_SCP,   NO_SHORTCUT, I(0),
                                  KT_XFER_PROTO_FTP,   NO_SHORTCUT, I(2),
                                  KT_XFER_PROTO_FTPES, NO_SHORTCUT, I(4),
                                  KT_XFER_PROTO_FTPS,  NO_SHORTCUT, I(3),
                                  KT_XFER_PROTO_HTTP,  NO_SHORTCUT, I(5),
                                  KT_XFER_PROTO_HTTPS, NO_SHORTCUT, I(6));
        port = ctrl_editbox(s, KT_XFER_PORT, NO_SHORTCUT, 20, helpctx,
                            xfer_port_handler, I(CONF_winscp_port), I(tool));
        break;
      default:
        radio = ctrl_radiobuttons(s, KT_XFER_PROTOCOL, NO_SHORTCUT, 2,
                                  helpctx, kitty_xfer_protocol_handler,
                                  I(CONF_filezilla_protocol),
                                  KT_XFER_PROTO_SFTP,  NO_SHORTCUT, I(1),
                                  KT_XFER_PROTO_FTP,   NO_SHORTCUT, I(2),
                                  KT_XFER_PROTO_FTPES, NO_SHORTCUT, I(4),
                                  KT_XFER_PROTO_FTPS,  NO_SHORTCUT, I(3));
        port = ctrl_editbox(s, KT_XFER_PORT, NO_SHORTCUT, 20, helpctx,
                            xfer_port_handler, I(CONF_filezilla_port), I(tool));
        break;
    }
    radio->context2.p = port;
}

/* The Connection/SSH panel tree: SSH core, Kex, Host keys, Cipher, Auth
 * (+Credentials/GSSAPI), TTY, X11, Tunnels, Bugs, and the KiTTY PSCP/WinSCP
 * panel. Upstream's "More bugs" is folded into Bugs as a second group box:
 * that split was its answer to height, and this box scrolls. Kept as one helper so the shared protocol/
 * midsession guard structure stays verbatim. */
void scb_panel_ssh(struct controlbox *b, bool midsession, int protocol, int protcfginfo)
{
    struct ttymodes_data *td;
    struct portfwd_data *pfd;
    struct manual_hostkey_data *mh;
    struct controlset *s;
    dlgcontrol *c;

    if (DISPLAY_RECONFIGURABLE_PROTOCOL(PROT_SSH) ||
        DISPLAY_RECONFIGURABLE_PROTOCOL(PROT_SSHCONN)) {
        /*
         * The Connection/SSH panel.
         */
        ctrl_settitle(b, "Connection/SSH",
                      KT_SSH_OPTIONS_CONTROLLING_SSH_CONNECTIONS);

        /* SSH-1 or connection-sharing downstream */
        if (midsession && (protcfginfo == 1 || protcfginfo == -1)) {
            s = ctrl_getset(b, "Connection/SSH", "disclaimer", NULL);
            ctrl_text(s, KT_SSH_NOTHING_ON_THIS_PANEL_MAY, HELPCTX(kitty_ssh_panel));
        }

        if (!midsession) {

            s = ctrl_getset(b, "Connection/SSH", "data",
                            KT_DATA_DATA_TO_SEND);
            ctrl_editbox(s, KT_SSH_REMOTE_COMMAND, 'r', 100,
                         HELPCTX(ssh_command),
                         conf_editbox_handler, I(CONF_remote_cmd), ED_STR);
            /* cyd01/KiTTY#493: the ssh/mainchan.c dispatch already knows how
             * to start a subsystem instead of a command (CONF_ssh_subsys);
             * this is its only GUI control. The pty for it, if wanted,
             * still comes from the TTY panel's CONF_nopty, unchanged. */
            ctrl_checkbox(s, KT_SSH_REMOTE_COMMAND_IS_SUBSYSTEM, 'b',
                          HELPCTX(ssh_command),
                          conf_checkbox_handler,
                          I(CONF_ssh_subsys));

            s = ctrl_getset(b, "Connection/SSH", "protocol", KT_SSH_PROTOCOL_OPTIONS);
            ctrl_checkbox(s, KT_SSH_DON_T_START_A_SHELL, 'n',
                          HELPCTX(ssh_noshell),
                          conf_checkbox_handler,
                          I(CONF_ssh_no_shell));
        }

        if (!midsession || !(protcfginfo == 1 || protcfginfo == -1)) {
            s = ctrl_getset(b, "Connection/SSH", "protocol", KT_SSH_PROTOCOL_OPTIONS);

            ctrl_checkbox(s, KT_SSH_ENABLE_COMPRESSION, 'e',
                          HELPCTX(ssh_compress),
                          conf_checkbox_handler,
                          I(CONF_compression));
        }

        if (!midsession) {
            /* KiTTY: these two strings mean the OTHER PROCESS in a shared
             * connection, not the PuTTY project - upstream calls it "the
             * upstream PuTTY", which reads here as if it meant our upstream.
             * Keep them reading KiTTY on a rebase. */
            s = ctrl_getset(b, "Connection/SSH", "sharing", KT_SSH_SHARING_AN_SSH_CONNECTION_BETWEEN);

            ctrl_checkbox(s, KT_SSH_SHARE_SSH_CONNECTIONS_IF_POSSIBLE, 's',
                          HELPCTX(ssh_share),
                          conf_checkbox_handler,
                          I(CONF_ssh_connection_sharing));

            ctrl_text(s, KT_SSH_PERMITTED_ROLES_IN_A_SHARED,
                      HELPCTX(ssh_share));
            ctrl_checkbox(s, KT_SSH_UPSTREAM_CONNECTING_TO_THE_REAL, 'u',
                          HELPCTX(ssh_share),
                          conf_checkbox_handler,
                          I(CONF_ssh_connection_sharing_upstream));
            ctrl_checkbox(s, KT_SSH_DOWNSTREAM_CONNECTING_TO_THE_UPSTREAM, 'd',
                          HELPCTX(ssh_share),
                          conf_checkbox_handler,
                          I(CONF_ssh_connection_sharing_downstream));
        }

        if (!midsession) {
            s = ctrl_getset(b, "Connection/SSH", "protocol", KT_SSH_PROTOCOL_OPTIONS);

            ctrl_radiobuttons(s, KT_SSH_SSH_PROTOCOL_VERSION, NO_SHORTCUT, 2,
                              HELPCTX(ssh_protocol),
                              conf_radiobutton_handler,
                              I(CONF_sshprot),
                              KT_SSH_2, '2', I(3),
                              KT_SSH_1_INSECURE, '1', I(0));
        }
        if (!midsession) {

            /*
             * The Connection/SSH/Auth panel.
             */
            ctrl_settitle(b, "Connection/SSH/Auth",
                          KT_AUTH_OPTIONS_CONTROLLING_SSH_AUTHENTICATION);

            s = ctrl_getset(b, "Connection/SSH/Auth", "main", NULL);
            ctrl_checkbox(s, KT_AUTH_DISPLAY_PRE_AUTHENTICATION_BANNER_SSH,
                          'd', HELPCTX(ssh_auth_banner),
                          conf_checkbox_handler,
                          I(CONF_ssh_show_banner));
            ctrl_checkbox(s, KT_AUTH_BYPASS_AUTHENTICATION_ENTIRELY_SSH_2, 'b',
                          HELPCTX(ssh_auth_bypass),
                          conf_checkbox_handler,
                          I(CONF_ssh_no_userauth));
            ctrl_checkbox(s, KT_AUTH_DISCONNECT_IF_AUTHENTICATION_SUCCEEDS_TRIVIALLY,
                          'n', HELPCTX(ssh_no_trivial_userauth),
                          conf_checkbox_handler,
                          I(CONF_ssh_no_trivial_userauth));

            s = ctrl_getset(b, "Connection/SSH/Auth", "methods",
                            KT_AUTH_AUTHENTICATION_METHODS);
            ctrl_checkbox(s, KT_AUTH_ATTEMPT_AUTHENTICATION_USING_KAGEANT, 'p',
                          HELPCTX(ssh_auth_pageant),
                          conf_checkbox_handler,
                          I(CONF_tryagent));
            ctrl_checkbox(s, KT_AUTH_ATTEMPT_TIS_OR_CRYPTOCARD_AUTH, 'm',
                          HELPCTX(ssh_auth_tis),
                          conf_checkbox_handler,
                          I(CONF_try_tis_auth));
            ctrl_checkbox(s, KT_AUTH_ATTEMPT_KEYBOARD_INTERACTIVE_AUTH_SSH,
                          'i', HELPCTX(ssh_auth_ki),
                          conf_checkbox_handler,
                          I(CONF_try_ki_auth));

            s = ctrl_getset(b, "Connection/SSH/Auth", "aux",
                            KT_AUTH_OTHER_AUTHENTICATION_RELATED_OPTIONS);
            ctrl_checkbox(s, KT_AUTH_ALLOW_AGENT_FORWARDING, 'f',
                          HELPCTX(ssh_auth_agentfwd),
                          conf_checkbox_handler, I(CONF_agentfwd));
            ctrl_checkbox(s, KT_AUTH_ALLOW_ATTEMPTED_CHANGES_OF_USERNAME, NO_SHORTCUT,
                          HELPCTX(ssh_auth_changeuser),
                          conf_checkbox_handler,
                          I(CONF_change_username));

            /* KiTTY: the serving-agent warning's off switch, surfaced where
             * agent authentication is configured. Announced the way the
             * WinSCP path and the workplace-proxy box announce it - the
             * shared bold lead line - so it cannot be read as one more
             * session option ([KiTTY] verifyagent; see the handler). */
            /* The unverified-agent warning is on Application > Security now:
             * it is one switch for the whole application, and it used to need
             * a bold "not a session setting" line to state it here. */

            ctrl_settitle(b, "Connection/SSH/Auth/Credentials",
                          KT_CREDENTIALS_CREDENTIALS_TO_AUTHENTICATE);

            s = ctrl_getset(b, "Connection/SSH/Auth/Credentials", "publickey",
                            KT_CREDENTIALS_PUBLIC_KEY_AUTHENTICATION);
            ctrl_filesel(s, KT_CREDENTIALS_PRIVATE_KEY_FILE_FOR_AUTHENTICATION, 'k',
                         FILTER_KEY_OR_PUB_FILES, false, KT_CREDENTIALS_SELECT_PRIVATE_KEY_FILE,
                         HELPCTX(ssh_auth_privkey),
                         conf_filesel_handler, I(CONF_keyfile));
            /* KiTTY: start kittygen, as kageant's "New key..." */
            ctrl_pushbutton(s, KT_CREDENTIALS_CREATE_NEW_KEY, NO_SHORTCUT,
                            HELPCTX(ssh_auth_privkey),
                            kitty_new_key_handler, P(NULL));
            ctrl_filesel(s, KT_CREDENTIALS_CERTIFICATE_TO_USE, 'e',
                         FILTER_ALL_FILES, false, KT_CREDENTIALS_SELECT_CERTIFICATE_FILE,
                         HELPCTX(ssh_auth_cert),
                         conf_filesel_handler, I(CONF_detached_cert));
            /* KiTTY: opt-in pin of the key FILE. Always the key's own
             * fingerprint, never the certificate's - certificates rotate by
             * design and must not break the pin. */
            {
                /* the button refreshes exactly this box after recording */
                dlgcontrol *fpbox = ctrl_editbox(s, KT_CREDENTIALS_PINNED_KEY_FINGERPRINT_EMPTY_NO,
                             NO_SHORTCUT, 100, HELPCTX(kitty_keypin),
                             conf_editbox_handler, I(CONF_publickey_fingerprint),
                             ED_STR);
                ctrl_pushbutton(s, KT_CREDENTIALS_RECORD_FINGERPRINT_OF_THE_KEY,
                                NO_SHORTCUT, HELPCTX(kitty_keypin),
                                kitty_keyfile_pin_record_handler, P(fpbox));
            }

            s = ctrl_getset(b, "Connection/SSH/Auth/Credentials", "plugin",
                            KT_CREDENTIALS_PLUGIN_TO_PROVIDE_AUTHENTICATION_RESPONSES);
            ctrl_editbox(s, KT_CREDENTIALS_PLUGIN_COMMAND_TO_RUN, NO_SHORTCUT, 100,
                         HELPCTX(ssh_auth_plugin),
                         conf_editbox_handler, I(CONF_auth_plugin), ED_STR);
#ifndef NO_GSSAPI
            /*
             * Connection/SSH/Auth/GSSAPI, which sadly won't fit on
             * the main Auth panel.
             */
            ctrl_settitle(b, "Connection/SSH/Auth/GSSAPI",
                          KT_GSSAPI_OPTIONS_CONTROLLING_GSSAPI_AUTHENTICATION);
            s = ctrl_getset(b, "Connection/SSH/Auth/GSSAPI", "gssapi", NULL);

            ctrl_checkbox(s, KT_GSSAPI_ATTEMPT_GSSAPI_AUTHENTICATION_SSH_2,
                          't', HELPCTX(ssh_gssapi),
                          conf_checkbox_handler,
                          I(CONF_try_gssapi_auth));

            ctrl_checkbox(s, KT_GSSAPI_ATTEMPT_GSSAPI_KEY_EXCHANGE_SSH,
                          'k', HELPCTX(ssh_gssapi),
                          conf_checkbox_handler,
                          I(CONF_try_gssapi_kex));

            ctrl_checkbox(s, KT_GSSAPI_ALLOW_GSSAPI_CREDENTIAL_DELEGATION, 'l',
                          HELPCTX(ssh_gssapi_delegation),
                          conf_checkbox_handler,
                          I(CONF_gssapifwd));

            /*
             * GSSAPI library selection.
             */
            if (ngsslibs > 1) {
                c = ctrl_draglist(s, KT_GSSAPI_PREFERENCE_ORDER_FOR_GSSAPI_LIBRARIES,
                                  'p', HELPCTX(ssh_gssapi_libraries),
                                  gsslist_handler, P(NULL));
                c->listbox.height = ngsslibs;

                /*
                 * I currently assume that if more than one GSS
                 * library option is available, then one of them is
                 * 'user-supplied' and so we should present the
                 * following file selector. This is at least half-
                 * reasonable, because if we're using statically
                 * linked GSSAPI then there will only be one option
                 * and no way to load from a user-supplied library,
                 * whereas if we're using dynamic libraries then
                 * there will almost certainly be some default
                 * option in addition to a user-supplied path. If
                 * anyone ever ports PuTTY to a system on which
                 * dynamic-library GSSAPI is available but there is
                 * absolutely no consensus on where to keep the
                 * libraries, there'll need to be a flag alongside
                 * ngsslibs to control whether the file selector is
                 * displayed.
                 */

                ctrl_filesel(s, KT_GSSAPI_USER_SUPPLIED_GSSAPI_LIBRARY_PATH, 's',
                             FILTER_DYNLIB_FILES, false, KT_GSSAPI_SELECT_LIBRARY_FILE,
                             HELPCTX(ssh_gssapi_libraries),
                             conf_filesel_handler,
                             I(CONF_ssh_gss_custom));
            }
#endif
        }


        /*
         * The Connection/SSH/Kex panel. (Owing to repeat key
         * exchange, much of this is meaningful in mid-session _if_
         * we're using SSH-2 and are not a connection-sharing
         * downstream, or haven't decided yet.)
         */
        if (protcfginfo != 1 && protcfginfo != -1) {
            ctrl_settitle(b, "Connection/SSH/Kex",
                          KT_KEX_OPTIONS_CONTROLLING_SSH_KEY_EXCHANGE);

            s = ctrl_getset(b, "Connection/SSH/Kex", "main",
                            KT_KEX_KEY_EXCHANGE_ALGORITHM_OPTIONS);
            c = ctrl_draglist(s, KT_KEX_ALGORITHM_SELECTION_POLICY, 's',
                              HELPCTX(ssh_kexlist),
                              kexlist_handler, P(NULL));
            /* 6 rows at least: the panel's spare height goes into the list
             * (kitty_kex_fill_ctrl). */
            c->listbox.height = 6;
            kitty_kex_list = c;
            if (kitty_algbaseline_on())
                ctrl_text(s, KT_ALGBASELINE_NOTE, HELPCTX(ssh_kexlist));
            ctrl_checkbox(s, KT_KEX_WARN_IF_KEY_EXCHANGE, 'q', HELPCTX(ssh_kexlist),
                          conf_checkbox_handler,
                          I(CONF_ssh_warn_pre_quantum));
#ifndef NO_GSSAPI
            ctrl_checkbox(s, KT_KEX_ATTEMPT_GSSAPI_KEY_EXCHANGE,
                          'k', HELPCTX(kitty_gssapi_kex),
                          conf_checkbox_handler,
                          I(CONF_try_gssapi_kex));
#endif

            s = ctrl_getset(b, "Connection/SSH/Kex", "repeat",
                            KT_KEX_OPTIONS_CONTROLLING_KEY_RE_EXCHANGE);

            ctrl_editbox(s, KT_KEX_MAX_MINUTES_BEFORE_REKEY_0, 't', 20,
                         HELPCTX(ssh_kex_repeat),
                         conf_editbox_handler,
                         I(CONF_ssh_rekey_time),
                         ED_INT);
#ifndef NO_GSSAPI
            ctrl_editbox(s, KT_KEX_MINUTES_BETWEEN_GSS_CHECKS_0, NO_SHORTCUT, 20,
                         HELPCTX(ssh_kex_repeat),
                         conf_editbox_handler,
                         I(CONF_gssapirekey),
                         ED_INT);
#endif
            ctrl_editbox(s, KT_KEX_MAX_DATA_BEFORE_REKEY_0, 'x', 20,
                         HELPCTX(ssh_kex_repeat),
                         conf_editbox_handler,
                         I(CONF_ssh_rekey_data),
                         ED_STR);
            ctrl_text(s, KT_KEX_USE_1M_FOR_1_MEGABYTE,
                      HELPCTX(ssh_kex_repeat));
        }

        /*
         * The 'Connection/SSH/Host keys' panel.
         */
        if (protcfginfo != 1 && protcfginfo != -1) {
            ctrl_settitle(b, "Connection/SSH/Host keys",
                          KT_HOST_KEYS_OPTIONS_CONTROLLING_SSH_HOST_KEYS);

            s = ctrl_getset(b, "Connection/SSH/Host keys", "main",
                            KT_HOST_KEYS_HOST_KEY_ALGORITHM_PREFERENCE);
            c = ctrl_draglist(s, KT_KEX_ALGORITHM_SELECTION_POLICY, 's',
                              HELPCTX(ssh_hklist),
                              hklist_handler, P(NULL));
            c->listbox.height = HK_MAX;    /* tall enough to show every algorithm */
            if (kitty_algbaseline_on())
                ctrl_text(s, KT_ALGBASELINE_NOTE, HELPCTX(ssh_hklist));

            ctrl_checkbox(s, KT_HOST_KEYS_PREFER_ALGORITHMS_FOR_WHICH,
                          'p', HELPCTX(ssh_hk_known), conf_checkbox_handler,
                          I(CONF_ssh_prefer_known_hostkeys));
        }

        /*
         * Manual host key configuration is irrelevant mid-session,
         * as we enforce that the host key for rekeys is the
         * same as that used at the start of the session.
         */
        kitty_manual_hk_list = NULL;   /* none mid-session: no panel fill */
        if (!midsession) {
            s = ctrl_getset(b, "Connection/SSH/Host keys", "hostkeys",
                            KT_HOST_KEYS_MANUALLY_CONFIGURE_HOST_KEYS);

            ctrl_columns(s, 2, 75, 25);
            c = ctrl_text(s, KT_HOST_KEYS_HOST_KEYS_OR_FINGERPRINTS,
                          HELPCTX(ssh_kex_manual_hostkeys));
            c->column = 0;
            /* You want to select from the list, _then_ hit Remove. So
             * tab order should be that way round. */
            mh = (struct manual_hostkey_data *)
                ctrl_alloc(b,sizeof(struct manual_hostkey_data));
            mh->rembutton = ctrl_pushbutton(s, KT_DATA_REMOVE, 'r',
                                            HELPCTX(ssh_kex_manual_hostkeys),
                                            manual_hostkey_handler, P(mh));
            mh->rembutton->column = 1;
            mh->rembutton->delay_taborder = true;
            mh->listbox = ctrl_listbox(s, NULL, NO_SHORTCUT,
                                       HELPCTX(ssh_kex_manual_hostkeys),
                                       manual_hostkey_handler, P(mh));
            /* KiTTY: 2 rows at least. A taller configuration window gives
             * the list the panel's free height (kitty_config.c, the
             * panel's fill control). No horizontal scroll bar: the rows
             * are "<key type>  SHA256:<fingerprint>". */
            mh->listbox->listbox.height = 2;
            mh->listbox->listbox.hscroll = false;
            kitty_manual_hk_list = mh->listbox;   /* refreshed after a Pin from the scan box */
            ctrl_tabdelay(s, mh->rembutton);
            mh->keybox = ctrl_editbox(s, KT_HOST_KEYS_KEY, 'k', 80,
                                      HELPCTX(ssh_kex_manual_hostkeys),
                                      manual_hostkey_handler, P(mh), P(NULL));
            mh->keybox->column = 0;
            mh->addbutton = ctrl_pushbutton(s, KT_HOST_KEYS_ADD_KEY, 'y',
                                            HELPCTX(ssh_kex_manual_hostkeys),
                                            manual_hostkey_handler, P(mh));
            mh->addbutton->column = 1;
            /* Centre it on the FIELD it adds from. Without this the button
             * lines up with the top of the control beside it - which is the
             * "Key" label, not the box - and the row reads as two unrelated
             * things at different heights. */
            mh->addbutton->align_next_to = mh->keybox;
            ctrl_columns(s, 1, 100);

            /* KiTTY: an unknown key stored without a question, a changed one
             * never (ssh/common.c verify_ssh_host_key) */
            s = ctrl_getset(b, "Connection/SSH/Host keys", "acceptnew", NULL);
            ctrl_checkbox(s, KT_HOST_KEYS_ACCEPT_NEW, 'n',
                          HELPCTX(kitty_ssh_acceptnew), acceptnew_handler,
                          I(CONF_ssh_accept_new_hostkeys));
        }

        /*
         * But there's no reason not to forbid access to the host CA
         * configuration box, which is common across sessions in any
         * case.
         */
        s = ctrl_getset(b, "Connection/SSH/Host keys", "ca",
                        KT_HOST_KEYS_CONFIGURE_TRUSTED_CERTIFICATION_AUTHORITIES);
        {
            /* KiTTY: the CA editor lives on the Application tab; the button
             * jumps there. Without that tab (applicationsettings=no) there is
             * nowhere to jump, and the line shows where the setting is. */
            if (GetConfigBoxApplicationSettingsFlag())
                c = ctrl_pushbutton(s, KT_HOST_KEYS_CONFIGURE_HOST_CAS, NO_SHORTCUT,
                                    HELPCTX(ssh_kex_cert),
                                    host_ca_jump_handler, I(0));
            else
                ctrl_text(s, KT_HOST_KEYS_CAS_JUMP, HELPCTX(ssh_kex_cert));
        }

        /* KiTTY: query the host for its keys now and take new ones in - the
         * store's side of this panel (kitty_hostkey_scan_box). */
        s = ctrl_getset(b, "Connection/SSH/Host keys", "scan", KT_HKSCAN_GROUP);
        hkscan_line = ctrl_text(s, " ", HELPCTX(kitty_ssh_hostscan));
        /* one row per stored key, "pinned" on a key a pin of this session
         * matches. Its handler fills the line and the list. */
        hkscan_list = ctrl_listbox(s, NULL, NO_SHORTCUT,
                                   HELPCTX(kitty_ssh_hostscan),
                                   kitty_hkscan_handler, P(NULL));
        hkscan_list->listbox.height = 2;   /* more: kitty_hk_lists_distribute */
        hkscan_list->listbox.hscroll = false;
        ctrl_columns(s, 3, 34, 33, 33);
        c = ctrl_pushbutton(s, KT_HKSCAN_BUTTON, NO_SHORTCUT, HELPCTX(kitty_ssh_hostscan),
                            kitty_hkscan_handler, P(NULL));
        c->column = 2;
        hkscan_button = c;
        ctrl_columns(s, 1, 100);

        if (!midsession || !(protcfginfo == 1 || protcfginfo == -1)) {
            /*
             * The Connection/SSH/Cipher panel.
             */
            ctrl_settitle(b, "Connection/SSH/Cipher",
                          KT_CIPHER_OPTIONS_CONTROLLING_SSH_ENCRYPTION);

            s = ctrl_getset(b, "Connection/SSH/Cipher",
                            "encryption", KT_CIPHER_ENCRYPTION_OPTIONS);
            c = ctrl_draglist(s, KT_CIPHER_ENCRYPTION_CIPHER_SELECTION_POLICY, 's',
                              HELPCTX(ssh_ciphers),
                              cipherlist_handler, P(NULL));
            c->listbox.height = CIPHER_MAX;  /* tall enough to show every cipher */
            if (kitty_algbaseline_on())
                ctrl_text(s, KT_ALGBASELINE_NOTE, HELPCTX(ssh_ciphers));

            ctrl_checkbox(s, KT_CIPHER_ENABLE_LEGACY_USE_OF_SINGLE, 'i',
                          HELPCTX(ssh_ciphers),
                          conf_checkbox_handler,
                          I(CONF_ssh2_des_cbc));

            /* KiTTY: the MAC list, under the cipher list. AES-GCM and
             * ChaCha20-Poly1305 carry their own MAC and ignore it. */
            c = ctrl_draglist(s, KT_CIPHER_MAC_SELECTION_POLICY, NO_SHORTCUT,
                              HELPCTX(ssh_ciphers),
                              maclist_handler, P(NULL));
            c->listbox.height = MAC_MAX;     /* every MAC and the line */
            if (kitty_algbaseline_on())
                ctrl_text(s, KT_ALGBASELINE_NOTE, HELPCTX(ssh_ciphers));
        }

        if (!midsession) {
            /*
             * The Connection/SSH/TTY panel.
             */
            ctrl_settitle(b, "Connection/SSH/TTY", KT_TTY_REMOTE_TERMINAL_SETTINGS);

            s = ctrl_getset(b, "Connection/SSH/TTY", "sshtty", NULL);
            ctrl_checkbox(s, KT_TTY_DON_T_ALLOCATE_A_PSEUDO, 'p',
                          HELPCTX(ssh_nopty),
                          conf_checkbox_handler,
                          I(CONF_nopty));

            s = ctrl_getset(b, "Connection/SSH/TTY", "ttymodes",
                            KT_TTY_TERMINAL_MODES);
            td = (struct ttymodes_data *)
                ctrl_alloc(b, sizeof(struct ttymodes_data));
            ctrl_text(s, KT_TTY_TERMINAL_MODES_TO_SEND, HELPCTX(ssh_ttymodes));
            td->listbox = ctrl_listbox(s, NULL, NO_SHORTCUT,
                                       HELPCTX(ssh_ttymodes),
                                       ttymodes_handler, P(td));
            /* 8 rows at least: the panel's spare height goes into the list
             * (kitty_tty_fill_ctrl). */
            td->listbox->listbox.height = 8;
            kitty_tty_list = td->listbox;
            td->listbox->listbox.ncols = 2;
            td->listbox->listbox.percentages = snewn(2, int);
            td->listbox->listbox.percentages[0] = 40;
            td->listbox->listbox.percentages[1] = 60;
            ctrl_columns(s, 2, 75, 25);
            c = ctrl_text(s, KT_TTY_FOR_SELECTED_MODE_SEND, HELPCTX(ssh_ttymodes));
            c->column = 0;
            td->setbutton = ctrl_pushbutton(s, KT_COPY_SET, 's',
                                            HELPCTX(ssh_ttymodes),
                                            ttymodes_handler, P(td));
            td->setbutton->column = 1;
            td->setbutton->delay_taborder = true;
            ctrl_columns(s, 1, 100);        /* column break */
            /* Bit of a hack to get the value radio buttons and
             * edit-box on the same row. */
            ctrl_columns(s, 2, 75, 25);
            td->valradio = ctrl_radiobuttons(s, NULL, NO_SHORTCUT, 3,
                                             HELPCTX(ssh_ttymodes),
                                             ttymodes_handler, P(td),
                                             KT_TERMINAL_AUTO, NO_SHORTCUT, P(NULL),
                                             KT_TTY_NOTHING, NO_SHORTCUT, P(NULL),
                                             KT_TTY_THIS, NO_SHORTCUT, P(NULL));
            td->valradio->column = 0;
            td->valbox = ctrl_editbox(s, NULL, NO_SHORTCUT, 100,
                                      HELPCTX(ssh_ttymodes),
                                      ttymodes_handler, P(td), P(NULL));
            td->valbox->column = 1;
            td->valbox->align_next_to = td->valradio;
            ctrl_tabdelay(s, td->setbutton);
        }

        if (!midsession) {
            /*
             * The Connection/SSH/X11 panel.
             */
            ctrl_settitle(b, "Connection/SSH/X11",
                          KT_X11_OPTIONS_CONTROLLING_SSH_X11_FORWARDING);

            s = ctrl_getset(b, "Connection/SSH/X11", "x11", KT_X11_X11_FORWARDING);
            ctrl_checkbox(s, KT_X11_ENABLE_X11_FORWARDING, 'e',
                          HELPCTX(ssh_tunnels_x11),
                          conf_checkbox_handler,I(CONF_x11_forward));
            ctrl_editbox(s, KT_X11_X_DISPLAY_LOCATION, 'x', 50,
                         HELPCTX(ssh_tunnels_x11),
                         conf_editbox_handler, I(CONF_x11_display), ED_STR);
            ctrl_radiobuttons(s, KT_X11_REMOTE_X11_AUTHENTICATION_PROTOCOL, 'u', 2,
                              HELPCTX(ssh_tunnels_x11auth),
                              conf_radiobutton_handler,
                              I(CONF_x11_auth),
                              KT_X11_MIT_MAGIC_COOKIE_1, I(X11_MIT),
                              KT_X11_XDM_AUTHORIZATION_1, I(X11_XDM));
        }

        /*
         * The Tunnels panel _is_ still available in mid-session.
         */
        ctrl_settitle(b, "Connection/SSH/Tunnels",
                      KT_TUNNELS_OPTIONS_CONTROLLING_SSH_PORT_FORWARDING);

        s = ctrl_getset(b, "Connection/SSH/Tunnels", "portfwd",
                        KT_TUNNELS_PORT_FORWARDING);
        ctrl_checkbox(s, KT_TUNNELS_LOCAL_PORTS_ACCEPT_CONNECTIONS,'t',
                      HELPCTX(ssh_tunnels_portfwd_localhost),
                      conf_checkbox_handler,
                      I(CONF_lport_acceptall));
        ctrl_checkbox(s, KT_TUNNELS_REMOTE_PORTS_DO_THE_SAME, 'p',
                      HELPCTX(ssh_tunnels_portfwd_localhost),
                      conf_checkbox_handler,
                      I(CONF_rport_acceptall));
        ctrl_checkbox(s, KT_TUNNELS_PRINT_DYNAMIC_PORTS_IN_WINDOW, NO_SHORTCUT,
                      HELPCTX(kitty_dynports), conf_checkbox_handler,
                      I(CONF_ssh_tunnel_print_in_title));
        ctrl_checkbox(s, KT_TUNNELS_FAIL_NOTICE, NO_SHORTCUT,
                      HELPCTX(kitty_portfwd_notice), conf_checkbox_handler,
                      I(CONF_portfwd_fail_notice));

        ctrl_columns(s, 3, 55, 20, 25);
        c = ctrl_text(s, KT_TUNNELS_FORWARDED_PORTS, HELPCTX(ssh_tunnels_portfwd));
        c->column = COLUMN_FIELD(0,2);
        /* You want to select from the list, _then_ hit Remove. So tab order
         * should be that way round. */
        pfd = (struct portfwd_data *)ctrl_alloc(b,sizeof(struct portfwd_data));
        pfd->rembutton = ctrl_pushbutton(s, KT_DATA_REMOVE, 'r',
                                         HELPCTX(ssh_tunnels_portfwd),
                                         portfwd_handler, P(pfd));
        pfd->rembutton->column = 2;
        pfd->rembutton->delay_taborder = true;
        pfd->listbox = ctrl_listbox(s, NULL, NO_SHORTCUT,
                                    HELPCTX(ssh_tunnels_portfwd),
                                    portfwd_handler, P(pfd));
        /* 3 rows at least: the panel's spare height goes into the list
         * (kitty_tunnels_fill_ctrl) */
        pfd->listbox->listbox.height = 3;
        kitty_tunnels_list = pfd->listbox;
        pfd->listbox->listbox.ncols = 2;
        pfd->listbox->listbox.percentages = snewn(2, int);
        pfd->listbox->listbox.percentages[0] = 20;
        pfd->listbox->listbox.percentages[1] = 80;
        ctrl_tabdelay(s, pfd->rembutton);
        ctrl_text(s, KT_TUNNELS_ADD_NEW_FORWARDED_PORT, HELPCTX(ssh_tunnels_portfwd));
        /* You want to enter source, destination and type, _then_ hit Add.
         * Again, we adjust the tab order to reflect this. */
        pfd->addbutton = ctrl_pushbutton(s, KT_DATA_ADD, 'd',
                                         HELPCTX(ssh_tunnels_portfwd),
                                         portfwd_handler, P(pfd));
        pfd->addbutton->column = 2;
        pfd->addbutton->delay_taborder = true;
        pfd->sourcebox = ctrl_editbox(s, KT_TUNNELS_SOURCE_PORT, 's', 40,
                                      HELPCTX(ssh_tunnels_portfwd),
                                      portfwd_handler, P(pfd), P(NULL));
        pfd->sourcebox->column = 0;
        pfd->destbox = ctrl_editbox(s, KT_TUNNELS_DESTINATION, 'i', 67,
                                    HELPCTX(ssh_tunnels_portfwd),
                                    portfwd_handler, P(pfd), P(NULL));
        pfd->direction = ctrl_radiobuttons(s, NULL, NO_SHORTCUT, 3,
                                           HELPCTX(ssh_tunnels_portfwd),
                                           portfwd_handler, P(pfd),
                                           KT_TUNNELS_LOCAL, 'l', P(NULL),
                                           KT_TUNNELS_REMOTE, 'm', P(NULL),
                                           KT_TUNNELS_DYNAMIC, 'y', P(NULL));
#ifndef NO_IPV6
        pfd->addressfamily =
            ctrl_radiobuttons(s, NULL, NO_SHORTCUT, 3,
                              HELPCTX(ssh_tunnels_portfwd_ipversion),
                              portfwd_handler, P(pfd),
                              KT_TERMINAL_AUTO, 'u', I(ADDRTYPE_UNSPEC),
                              KT_CONNECTION_IPV4, '4', I(ADDRTYPE_IPV4),
                              KT_CONNECTION_IPV6, '6', I(ADDRTYPE_IPV6));
#endif
        ctrl_tabdelay(s, pfd->addbutton);
        ctrl_columns(s, 1, 100);

        if (!midsession) {
            /*
             * The Connection/SSH/Bugs panels.
             */
            ctrl_settitle(b, "Connection/SSH/Bugs",
                          KT_BUGS_WORKAROUNDS_FOR_SSH_SERVER_BUGS);

            s = ctrl_getset(b, "Connection/SSH/Bugs", "main",
                            KT_BUGS_DETECTION_OF_KNOWN_BUGS);
            ctrl_droplist(s, KT_BUGS_CHOKES_ON_SSH_2_IGNORE, '2', 20,
                          HELPCTX(ssh_bugs_ignore2),
                          sshbug_handler, I(CONF_sshbug_ignore2));
            ctrl_droplist(s, KT_BUGS_HANDLES_SSH_2_KEY_RE, 'k', 20,
                          HELPCTX(ssh_bugs_rekey2),
                          sshbug_handler, I(CONF_sshbug_rekey2));
            ctrl_droplist(s, KT_BUGS_CHOKES_ON_PUTTY_S_SSH, 'j',
                          20, HELPCTX(ssh_bugs_winadj),
                          sshbug_handler, I(CONF_sshbug_winadj));
            ctrl_droplist(s, KT_BUGS_REPLIES_TO_REQUESTS_ON_CLOSED, 'q', 20,
                          HELPCTX(ssh_bugs_chanreq),
                          sshbug_handler, I(CONF_sshbug_chanreq));
            ctrl_droplist(s, KT_BUGS_IGNORES_SSH_2_MAXIMUM_PACKET, 'x', 20,
                          HELPCTX(ssh_bugs_maxpkt2),
                          sshbug_handler, I(CONF_sshbug_maxpkt2));

            s = ctrl_getset(b, "Connection/SSH/Bugs", "more",
                            KT_BUGS_FURTHER_DETECTION_OF_KNOWN_BUGS);
            ctrl_droplist(s, KT_BUGS_OLD_RSA_SHA2_CERT_ALGORITHM, 'l', 20,
                          HELPCTX(ssh_bugs_rsa_sha2_cert_userauth),
                          sshbug_handler,
                          I(CONF_sshbug_rsa_sha2_cert_userauth));
            ctrl_droplist(s, KT_BUGS_REQUIRES_PADDING_ON_SSH_2, 'u', 20,
                          HELPCTX(ssh_bugs_rsapad2),
                          sshbug_handler, I(CONF_sshbug_rsapad2));
            ctrl_droplist(s, KT_BUGS_ONLY_SUPPORTS_PRE_RFC4419_SSH, 'f', 20,
                          HELPCTX(ssh_bugs_oldgex2),
                          sshbug_handler, I(CONF_sshbug_oldgex2));
            ctrl_droplist(s, KT_BUGS_MISCOMPUTES_SSH_2_HMAC_KEYS, 'm', 20,
                          HELPCTX(ssh_bugs_hmac2),
                          sshbug_handler, I(CONF_sshbug_hmac2));
            ctrl_droplist(s, KT_BUGS_MISUSES_THE_SESSION_ID, 'n', 20,
                          HELPCTX(ssh_bugs_pksessid2),
                          sshbug_handler, I(CONF_sshbug_pksessid2));
            ctrl_droplist(s, KT_BUGS_MISCOMPUTES_SSH_2_ENCRYPTION_KEYS, 'e', 20,
                          HELPCTX(ssh_bugs_derivekey2),
                          sshbug_handler, I(CONF_sshbug_derivekey2));
            ctrl_droplist(s, KT_BUGS_CHOKES_ON_SSH_1_IGNORE, 'i', 20,
                          HELPCTX(ssh_bugs_ignore1),
                          sshbug_handler, I(CONF_sshbug_ignore1));
            ctrl_droplist(s, KT_BUGS_REFUSES_ALL_SSH_1_PASSWORD, 's', 20,
                          HELPCTX(ssh_bugs_plainpw1),
                          sshbug_handler, I(CONF_sshbug_plainpw1));
            ctrl_droplist(s, KT_BUGS_CHOKES_ON_SSH_1_RSA, 'r', 20,
                          HELPCTX(ssh_bugs_rsa1),
                          sshbug_handler, I(CONF_sshbug_rsa1));

            s = ctrl_getset(b, "Connection/SSH/Bugs", "manual",
                            KT_BUGS_MANUALLY_ENABLED_WORKAROUNDS);
            ctrl_droplist(s, KT_BUGS_DISCARDS_DATA_SENT_BEFORE_ITS, 'd', 20,
                          HELPCTX(ssh_bugs_dropstart),
                          sshbug_handler_manual_only,
                          I(CONF_sshbug_dropstart));
            ctrl_droplist(s, KT_BUGS_CHOKES_ON_PUTTY_S_FULL, 'p', 20,
                          HELPCTX(ssh_bugs_filter_kexinit),
                          sshbug_handler_manual_only,
                          I(CONF_sshbug_filter_kexinit));
        }

        /* KiTTY: kscp / WinSCP integration. Backend = StartWinSCP / SendFile.
         * TWO panels, deliberately: together the controls overflowed the
         * panel area into the dialog's command buttons (caught by the
         * documentation screenshots), and the content is genuinely two
         * topics - kscp transfers and the WinSCP hand-off. */
        ctrl_settitle(b, "Connection/SSH/KSCP",
                      KT_KSCP_KSCP_FILE_TRANSFER_INTEGRATION);

        s = ctrl_getset(b, "Connection/SSH/KSCP",
                        "pscp", KT_KSCP_KSCP_INTEGRATION);
        /* What the two kscp Tools menu entries do, with their keys. */
        ctrl_text(s, KT_KSCP_SEND_FILE_LINE, HELPCTX(kitty_winscp));
        ctrl_text(s, KT_KSCP_GET_FILE_LINE, HELPCTX(kitty_winscp));
        /* kscp's own protocol and port (KscpProtocol / KscpPort): SCP
         * runs kscp with -scp, SFTP with -sftp. WinSCP and FileZilla
         * have their own pair on their own panels. */
        xfer_protocol_port_controls(s, XFER_TOOL_KSCP, HELPCTX(kitty_winscp));
        /* Drops on the terminal window. Off unregisters the window for
         * drops, so the cursor shows the no-drop sign before a file is
         * released; the Tools menu entries have their own switches on
         * Window > Behaviour. */
        ctrl_checkbox(s, KT_KSCP_DRAGDROP_UPLOAD, NO_SHORTCUT,
                      HELPCTX(kitty_winscp),
                      conf_checkbox_handler, I(CONF_kscp_dragdrop));
        /* After a drop upload succeeds, its remote paths are typed into
         * the terminal; Shift held at the drop does it for that drop. */
        ctrl_checkbox(s, KT_KSCP_DROP_TYPE_PATH, NO_SHORTCUT,
                      HELPCTX(kitty_winscp),
                      conf_checkbox_handler, I(CONF_kscp_drop_typepath));
        /* The remote directory (OSC 7 / fixed) and the download folder
         * live on Connection > File-Transfer-Settings: they serve ZModem and transfers
         * over the session too, which are not SSH-only. */
        ctrl_text(s, KT_KSCP_DIRS_ON_TRANSFERS, HELPCTX(kitty_winscp));
        ctrl_editbox(s, KT_KSCP_KSCP_OPTIONS, NO_SHORTCUT, 100,
                     HELPCTX(kitty_winscp),
                     conf_editbox_handler, I(CONF_pscpoptions), ED_STR);
        ctrl_text(s, KT_KSCP_FLAGS_PASSED_TO_KSCP_DEFAULT, HELPCTX(kitty_winscp));
        ctrl_checkbox(s, KT_KSCP_KEEP_THE_TRANSFER_WINDOW_OPEN,
                      NO_SHORTCUT, HELPCTX(kitty_winscp),
                      conf_checkbox_handler, I(CONF_pscp_keep_window));
        /* The helper's path and port are application settings (KiTTY++
         * Settings > Transfers & Tools); state that, and offer the way there
         * when the Application tab exists. */
        {
            dlgcontrol *note, *btn;
            s = ctrl_getset(b, "Connection/SSH/KSCP", "global", NULL);
            if (GetConfigBoxApplicationSettingsFlag()) {
                ctrl_columns(s, 2, 55, 45);
                note = ctrl_text(s, KT_KSCP_HELPER_IS_GLOBAL, HELPCTX(kitty_winscp));
                note->column = 0;
                btn = ctrl_pushbutton(s, KT_KSCP_OPEN_GLOBAL_PANEL, NO_SHORTCUT,
                                      HELPCTX(kitty_winscp),
                                      kitty_global_jump_handler, P(KSET_PATH("Transfers & Tools")));
                btn->column = 1;
                ctrl_columns(s, 1, 100);
            } else {
                ctrl_text(s, KT_KSCP_HELPER_IS_GLOBAL, HELPCTX(kitty_winscp));
            }
        }

        ctrl_settitle(b, "Connection/SSH/WinSCP",
                      KT_WINSCP_WINSCP_INTEGRATION);

        s = ctrl_getset(b, "Connection/SSH/WinSCP",
                        "WinSCP", KT_WINSCP_WINSCP_INTEGRATION);
        /* WinSCP's own protocol and port (WinSCPProtocol / WinSCPPort):
         * the whole list WinSCP takes. kscp and FileZilla have their
         * own pair on their own panels. */
        xfer_protocol_port_controls(s, XFER_TOOL_WINSCP,
                                    HELPCTX(kitty_winscp_session));
        /* The executable PATH is on KiTTY++ Settings > Transfers & Tools > WinSCP
         * now. It never belonged here - it is a property of this PC, which
         * is why it needed a bold "not a session setting" note to itself.
         * The target override left too: it serves FileZilla as well, so it
         * cannot live on one of the two leaves (Connection > File-Transfer-Settings,
         * "Remote target"). Everything in this group IS per session and
         * WinSCP's alone. */
        ctrl_editbox(s, KT_WINSCP_WINSCP_ADDITIONAL_OPTIONS, NO_SHORTCUT, 100,
                     HELPCTX(kitty_winscp_session),
                     conf_editbox_handler, I(CONF_winscpoptions), ED_STR);
        ctrl_editbox(s, KT_WINSCP_WINSCP_ADDITIONAL_RAWSETTINGS, NO_SHORTCUT, 100,
                     HELPCTX(kitty_winscp_session),
                     conf_editbox_handler, I(CONF_winscprawsettings), ED_STR);
        ctrl_editbox(s, KT_WINSCP_SHELL_SCP_MODE_ONLY, NO_SHORTCUT, 100,
                     HELPCTX(kitty_winscp_session),
                     conf_editbox_handler, I(CONF_pscpshell), ED_STR);
        /* Where the executable path went, and a way there. Without the
         * Application tab (applicationsettings=no) there is nowhere to
         * jump, so only the note stays. */
        {
            dlgcontrol *note, *btn;
            s = ctrl_getset(b, "Connection/SSH/WinSCP", "global", NULL);
            if (GetConfigBoxApplicationSettingsFlag()) {
                ctrl_columns(s, 2, 62, 38);
                note = ctrl_text(s, KT_WINSCP_PATH_IS_GLOBAL,
                                 HELPCTX(kitty_winscp_session));
                note->column = 0;
                btn = ctrl_pushbutton(s, KT_WINSCP_OPEN_GLOBAL_PANEL, NO_SHORTCUT,
                                      HELPCTX(kitty_winscp_session),
                                      kitty_global_jump_handler, P(KSET_PATH("Transfers & Tools/WinSCP")));
                btn->column = 1;
                ctrl_columns(s, 1, 100);
            } else {
                ctrl_text(s, KT_WINSCP_PATH_IS_GLOBAL, HELPCTX(kitty_winscp_session));
            }
        }

        /* FileZilla beside WinSCP: its own protocol and port
         * (FileZillaProtocol / FileZillaPort), the four FileZilla takes.
         * The target is still the shared setting. What is FileZilla's own
         * besides that is how the password reaches it, a user-facing
         * security choice with each consequence stated (kitty_xfer.c
         * StartFileZilla). */
        ctrl_settitle(b, "Connection/SSH/FileZilla", KT_FZ_INTEGRATION);
        s = ctrl_getset(b, "Connection/SSH/FileZilla", "FileZilla", KT_FZ_INTEGRATION);
        xfer_protocol_port_controls(s, XFER_TOOL_FILEZILLA,
                                    HELPCTX(kitty_filezilla_session));
        ctrl_text(s, KT_FZ_TARGET_NOTE, HELPCTX(kitty_filezilla_session));
        ctrl_editbox(s, KT_FZ_ADDITIONAL_OPTIONS, NO_SHORTCUT, 100,
                     HELPCTX(kitty_filezilla_session),
                     conf_editbox_handler, I(CONF_filezilla_options), ED_STR);
        s = ctrl_getset(b, "Connection/SSH/FileZilla", "password", KT_FZ_PASSWORD_GROUP);
        ctrl_radiobuttons(s, KT_FZ_PASSWORD_HOW, NO_SHORTCUT, 1,
                          HELPCTX(kitty_filezilla_session),
                          conf_radiobutton_handler, I(CONF_filezilla_pwmode),
                          KT_FZ_PW_ASK,     NO_SHORTCUT, I(0),
                          KT_FZ_PW_TEMPCFG, NO_SHORTCUT, I(1));
        ctrl_text(s, KT_FZ_KEY_PREFERRED, HELPCTX(kitty_filezilla_session));
        {
            dlgcontrol *note, *btn;
            s = ctrl_getset(b, "Connection/SSH/FileZilla", "global", NULL);
            if (GetConfigBoxApplicationSettingsFlag()) {
                ctrl_columns(s, 2, 62, 38);
                note = ctrl_text(s, KT_FZ_PATH_IS_GLOBAL, HELPCTX(kitty_filezilla_session));
                note->column = 0;
                btn = ctrl_pushbutton(s, KT_FZ_OPEN_GLOBAL_PANEL, NO_SHORTCUT,
                                      HELPCTX(kitty_filezilla_session),
                                      kitty_global_jump_handler, P(KSET_PATH("Transfers & Tools/FileZilla")));
                btn->column = 1;
                ctrl_columns(s, 1, 100);
            } else {
                ctrl_text(s, KT_FZ_PATH_IS_GLOBAL, HELPCTX(kitty_filezilla_session));
            }
        }
    }
}

/* The Connection/Serial panel. */
void scb_panel_serial(struct controlbox *b, bool midsession, int protocol)
{
    struct controlset *s;

    if (DISPLAY_RECONFIGURABLE_PROTOCOL(PROT_SERIAL)) {
        const BackendVtable *ser_vt = backend_vt_from_proto(PROT_SERIAL);

        /*
         * The Connection/Serial panel.
         */
        ctrl_settitle(b, "Connection/Serial",
                      KT_SERIAL_OPTIONS_CONTROLLING_LOCAL_SERIAL_LINES);

        if (!midsession) {
            /*
             * We don't permit switching to a different serial port in
             * midflight, although we do allow all other
             * reconfiguration.
             */
            s = ctrl_getset(b, "Connection/Serial", "serline",
                            KT_SERIAL_SELECT_A_SERIAL_LINE);
            /* KiTTY: an editable drop-down of the ports detected, filled
             * when it opens (kitty_serialports.c). Typing stays possible. */
            {
                dlgcontrol *c = ctrl_combobox(s, KT_SERIAL_SERIAL_LINE_TO_CONNECT,
                                              'l', 40, HELPCTX(serial_line),
                                              kitty_serline_handler, P(NULL), I(0));
                c->editbox.dropdown = kitty_serline_dropdown;
            }
        }

        s = ctrl_getset(b, "Connection/Serial", "sercfg", KT_SERIAL_CONFIGURE_THE_SERIAL_LINE);
        /* KiTTY: an editable drop-down of the usual speeds (74880 and the
         * like can still be typed) */
        {
            dlgcontrol *c = ctrl_combobox(s, KT_SERIAL_SPEED_BAUD, 's', 40,
                                          HELPCTX(serial_speed),
                                          kitty_serspeed_handler, P(NULL), I(0));
            c->editbox.dropdown = kitty_serspeed_dropdown;
        }
        ctrl_editbox(s, KT_SERIAL_DATA_BITS, 'b', 40,
                     HELPCTX(serial_databits),
                     conf_editbox_handler, I(CONF_serdatabits), ED_INT);
        /*
         * Stop bits come in units of one half.
         */
        static const struct conf_editbox_handler_type conf_editbox_stopbits = {
            .type = EDIT_FIXEDPOINT, .denominator = 2};

        ctrl_editbox(s, KT_SERIAL_STOP_BITS, 't', 40,
                     HELPCTX(serial_stopbits),
                     conf_editbox_handler, I(CONF_serstopbits),
                     CP(&conf_editbox_stopbits));
        ctrl_droplist(s, KT_SERIAL_PARITY, 'p', 40,
                      HELPCTX(serial_parity), serial_parity_handler,
                      I(ser_vt->serial_parity_mask));
        ctrl_droplist(s, KT_SERIAL_FLOW_CONTROL, 'f', 40,
                      HELPCTX(serial_flow), serial_flow_handler,
                      I(ser_vt->serial_flow_mask));
    }

}

/* The Connection/SUPDUP, Rlogin and Telnet panels - the rarely used
 * protocols, so they close the Connection subtree after ZModem. */
void scb_panel_other_protocols(struct controlbox *b, bool midsession, int protocol)
{
    struct controlset *s;

    if (DISPLAY_NON_RECONFIGURABLE_PROTOCOL(PROT_SUPDUP)) {
        /*
         * The Connection/SUPDUP panel.
         */
        ctrl_settitle(b, "Connection/SUPDUP",
                      KT_SUPDUP_OPTIONS_CONTROLLING_SUPDUP_CONNECTIONS);

        /* KiTTY: show what this protocol IS, in one line with the help behind
         * it. The panel is inherited from upstream and sits in the tree beside
         * Telnet and Rlogin, where it reads as something a person might
         * plausibly need - and then every option on it ("Location string",
         * "WAITS", "**MORE** processing") means nothing without knowing it is a
         * 1970s PDP-10 protocol. The manual already answers that (using-supdup),
         * so the line points there rather than repeating it. */
        s = ctrl_getset(b, "Connection/SUPDUP", "what", NULL);
        ctrl_text(s, KT_SUPDUP_WHAT, HELPCTX(kitty_supdup_panel));

        s = ctrl_getset(b, "Connection/SUPDUP", "main", NULL);

        ctrl_editbox(s, KT_SUPDUP_LOCATION_STRING, 'l', 70,
                     HELPCTX(supdup_location),
                     conf_editbox_handler, I(CONF_supdup_location),
                     ED_STR);

        ctrl_radiobuttons(s, KT_SUPDUP_EXTENDED_ASCII_CHARACTER_SET, 'e', 4,
                          HELPCTX(supdup_ascii),
                          conf_radiobutton_handler,
                          I(CONF_supdup_ascii_set),
                          KT_LOGGING_NONE, I(SUPDUP_CHARSET_ASCII),
                          KT_SUPDUP_ITS, I(SUPDUP_CHARSET_ITS),
                          KT_SUPDUP_WAITS, I(SUPDUP_CHARSET_WAITS));

        ctrl_checkbox(s, KT_SUPDUP_MORE_PROCESSING, 'm',
                      HELPCTX(supdup_more),
                      conf_checkbox_handler,
                      I(CONF_supdup_more));

        ctrl_checkbox(s, KT_SUPDUP_TERMINAL_SCROLLING, 's',
                      HELPCTX(supdup_scroll),
                      conf_checkbox_handler,
                      I(CONF_supdup_scroll));
    }
    if (DISPLAY_NON_RECONFIGURABLE_PROTOCOL(PROT_RLOGIN)) {
        /*
         * The Connection/Rlogin panel.
         */
        ctrl_settitle(b, "Connection/Rlogin",
                      KT_RLOGIN_OPTIONS_CONTROLLING_RLOGIN_CONNECTIONS);

        s = ctrl_getset(b, "Connection/Rlogin", "data",
                        KT_DATA_DATA_TO_SEND);
        ctrl_editbox(s, KT_RLOGIN_LOCAL_USERNAME, 'l', 50,
                     HELPCTX(rlogin_localuser),
                     conf_editbox_handler, I(CONF_localusername), ED_STR);

    }

    if (DISPLAY_RECONFIGURABLE_PROTOCOL(PROT_TELNET)) {
        /*
         * The Connection/Telnet panel.
         */
        ctrl_settitle(b, "Connection/Telnet",
                      KT_TELNET_OPTIONS_CONTROLLING_TELNET_CONNECTIONS);

        s = ctrl_getset(b, "Connection/Telnet", "protocol",
                        KT_TELNET_TELNET_PROTOCOL_ADJUSTMENTS);

        if (!midsession) {
            ctrl_radiobuttons(s, KT_TELNET_HANDLING_OF_OLD_ENVIRON_AMBIGUITY,
                              NO_SHORTCUT, 2,
                              HELPCTX(telnet_oldenviron),
                              conf_radiobutton_bool_handler,
                              I(CONF_rfc_environ),
                              KT_TELNET_BSD_COMMONPLACE, 'b', I(false),
                              KT_TELNET_RFC_1408_UNUSUAL, 'f', I(true));
            ctrl_radiobuttons(s, KT_TELNET_TELNET_NEGOTIATION_MODE, 't', 2,
                              HELPCTX(telnet_passive),
                              conf_radiobutton_bool_handler,
                              I(CONF_passive_telnet),
                              KT_TELNET_PASSIVE, I(true), KT_TELNET_ACTIVE, I(false));
        }
        ctrl_checkbox(s, KT_TELNET_KEYBOARD_SENDS_TELNET_SPECIAL_COMMANDS, 'k',
                      HELPCTX(telnet_specialkeys),
                      conf_checkbox_handler,
                      I(CONF_telnet_keyboard));
        ctrl_checkbox(s, KT_TELNET_RETURN_KEY_SENDS_TELNET_NEW,
                      'm', HELPCTX(telnet_newline),
                      conf_checkbox_handler,
                      I(CONF_telnet_newline));
    }

}

/* The settings tree's table-driven handler, defined further down with the
 * KiTTY++ Settings leaves; the ZModem panel borrows it for the global switch. */
struct kset_key;

/* "Locate..." beside the session's local download folder: the folder picker
 * opens on the folder that applies today, the pick is stored like a typed
 * value and the box (the button's context) refreshed. */

/* The session's download folder as a folder row (label, box and Locate...
 * on ONE aligned line - the file-select control with FILTER_FOLDERS), its
 * Filename mapped to the plain string the setting is. */
/* The "Global: ..." line beneath the folder row. Captured so the folder
 * row's EVENT_REFRESH - sent every time the panel is shown - can restate the
 * global folder, which the Transfers & Tools leaf may have changed since the
 * panel was built. */
static dlgcontrol *g_xfer_global_ctrl = NULL;         /* download */
static dlgcontrol *g_xfer_global_upload_ctrl = NULL;  /* upload */

/* ==== Connection > File-Transfer-Settings: the installation-wide lines =============== */

/* The line in full (sfree it). */
static char *xfer_global_line(void)
{
    char *gdir = ReadParameterDup(INIT_SECTION, KI_DOWNLOADDIR);
    char *line = dupprintf(KT_TRANSFERS_GLOBAL_IS,
                           gdir[0] ? gdir : KT_TRANSFERS_GLOBAL_UNSET);
    sfree(gdir);
    return line;
}

static char *xfer_global_upload_line(void)
{
    char *gdir = ReadParameterDup(INIT_SECTION, KI_UPLOADDIR);
    char *line = dupprintf(KT_TRANSFERS_GLOBAL_IS,
                           gdir[0] ? gdir : KT_TRANSFERS_GLOBAL_UPLOAD_UNSET);
    sfree(gdir);
    return line;
}

static void xfer_downloaddir_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                     void *data, int event)
{
    Conf *conf = (Conf *)data;
    if (event == EVENT_REFRESH) {
        Filename *fn = filename_from_str(conf_get_str(conf, CONF_zdownloaddir));
        dlg_filesel_set(ctrl, dlg, fn);
        filename_free(fn);
        if (g_xfer_global_ctrl) {
            char *line = xfer_global_line();
            dlg_label_change(g_xfer_global_ctrl, dlg, line);
            sfree(line);
        }
    } else if (event == EVENT_VALCHANGE) {
        Filename *fn = dlg_filesel_get(ctrl, dlg);
        conf_set_str(conf, CONF_zdownloaddir, filename_to_str(fn));
        filename_free(fn);
    }
}

/* The upload folder row: the download row's twin, on zUploadDir. */
static void xfer_uploaddir_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                   void *data, int event)
{
    Conf *conf = (Conf *)data;
    if (event == EVENT_REFRESH) {
        Filename *fn = filename_from_str(conf_get_str(conf, CONF_zuploaddir));
        dlg_filesel_set(ctrl, dlg, fn);
        filename_free(fn);
        if (g_xfer_global_upload_ctrl) {
            char *line = xfer_global_upload_line();
            dlg_label_change(g_xfer_global_upload_ctrl, dlg, line);
            sfree(line);
        }
    } else if (event == EVENT_VALCHANGE) {
        Filename *fn = dlg_filesel_get(ctrl, dlg);
        conf_set_str(conf, CONF_zuploaddir, filename_to_str(fn));
        filename_free(fn);
    }
}

/* "Max transfer size (MB)": the box shows the session's own value, or
 * nothing while the session follows the global default (-1). An emptied
 * box goes back to the global default; 0 = no limit. */
/* The global "Max transfer size" line beneath the session field: the folder
 * rows' "Global: ..." line for [KiTTY] transfermaxmb (empty = 1024, the
 * default kitty_transfer.c applies; 0 = no limit). */
static dlgcontrol *g_xfer_global_maxmb_ctrl = NULL;

static void xfer_global_maxmb_line(char *buf, size_t len)
{
    char v[64];
    int mb = 1024;
    v[0] = '\0';
    if (ReadParameterN(INIT_SECTION, KI_TRANSFERMAXMB, v, sizeof(v)) && v[0])
        mb = atoi(v);
    if (mb <= 0)
        snprintf(buf, len, "%s", KT_TRANSFERS_GLOBAL_MAX_MB_NONE);
    else
        snprintf(buf, len, KT_TRANSFERS_GLOBAL_MAX_MB, mb);
}

static void xfer_maxmb_handler(dlgcontrol *ctrl, dlgparam *dlg,
                               void *data, int event)
{
    Conf *conf = (Conf *)data;
    if (event == EVENT_REFRESH) {
        char buf[32];
        int v = conf_get_int(conf, CONF_xfer_max_mb);
        if (v < 0)
            buf[0] = '\0';
        else
            sprintf(buf, "%d", v);
        dlg_editbox_set(ctrl, dlg, buf);
        if (g_xfer_global_maxmb_ctrl) {
            char line[128];
            xfer_global_maxmb_line(line, sizeof(line));
            dlg_label_change(g_xfer_global_maxmb_ctrl, dlg, line);
        }
    } else if (event == EVENT_VALCHANGE) {
        char *s = dlg_editbox_get(ctrl, dlg);
        char *p = s;
        while (*p == ' ') p++;
        if (!*p)
            conf_set_int(conf, CONF_xfer_max_mb, -1);
        else {
            int v = atoi(p);
            conf_set_int(conf, CONF_xfer_max_mb, v < 0 ? 0 : v);
        }
        sfree(s);
    }
}
static void xfer_fullpath_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                  void *data, int event)
{
    Conf *conf = (Conf *)data;
    if (event == EVENT_REFRESH) {
        int v = conf_get_int(conf, CONF_xfer_full_path);
        if (v < 0) {
            const struct kset_key *k = kset_find(KI_TRANSFERFULLPATH);
            v = k ? kset_get_int(k) : 0;
        }
        dlg_checkbox_set(ctrl, dlg, v != 0);
    } else if (event == EVENT_VALCHANGE) {
        conf_set_int(conf, CONF_xfer_full_path, dlg_checkbox_get(ctrl, dlg) ? 1 : 0);
    }
}

/* The Connection/Transfers panel (KiTTY++): where received files go and
 * where files are sent from, the remote directory uploads go to, the
 * settings for transfers over the session (OSC 5113, kitten transfer) and
 * which Tools menu entries the session shows. Top level under Connection
 * because ZModem and file transfers over the session work on telnet and
 * serial sessions too - a destination shared by them cannot live under
 * SSH. kscp Get file, Send File, ZModem and kitten transfer all read these
 * values. One help context per group, so F1 lands on the group's own
 * paragraph. */
void scb_panel_transfers(struct controlbox *b)
{
    struct controlset *s;
    char *line, mbline[128];

    ctrl_settitle(b, "Connection/File-Transfer-Settings", KT_TRANSFERS_TITLE);

    /* First, because it sets WHICH HOST the tool-specific matter below is
     * about. Moved off the WinSCP panel: it serves FileZilla too, and a
     * setting for two tools cannot sit on one of their leaves. Stored as
     * SFTPConnect. A port inside the string wins over the tool's Port field
     * (kitty_xfer.c). */
    s = ctrl_getset(b, "Connection/File-Transfer-Settings", "target", KT_TRANSFERS_TARGET_GROUP);
    ctrl_editbox(s, KT_TRANSFERS_TARGET_OVERRIDE, NO_SHORTCUT, 100,
                 HELPCTX(kitty_transfers),
                 conf_editbox_handler, I(CONF_sftpconnect), ED_STR);
    /* Two lines reserved: the note wraps at the narrower panel widths. */
    ctrl_text(s, KT_TRANSFERS_TARGET_NOTE,
              HELPCTX(kitty_transfers))->text.lines = 2;

    s = ctrl_getset(b, "Connection/File-Transfer-Settings", "received", KT_TRANSFERS_RECEIVED);
    kitty_controls_set_dir_picker(kitty_pick_dir_dup);   /* the rows' Locate... */
    ctrl_filesel(s, KT_TRANSFERS_LOCAL_DOWNLOAD_FOLDER, NO_SHORTCUT,
                 FILTER_FOLDERS, false, NULL, HELPCTX(kitty_transfers_folders),
                 xfer_downloaddir_handler, P(NULL));
    /* The global folder, read when the panel is built and again at every
     * EVENT_REFRESH of the folder row above, so the value that already
     * applies is visible before it is overridden and stays current when the
     * panel is shown again. Two lines reserved: the folder set later may be
     * longer than the one the line was built with, and the static wraps
     * only into the height it has. */
    line = xfer_global_line();
    g_xfer_global_ctrl = ctrl_text(s, line, HELPCTX(kitty_transfers_folders));
    sfree(line);
    g_xfer_global_ctrl->text.lines = 2;
    /* The upload folder: where Send File opens and where a name the far end
     * requests to read is looked up. Same shape, same refresh. */
    ctrl_filesel(s, KT_TRANSFERS_UPLOAD_FOLDER, NO_SHORTCUT,
                 FILTER_FOLDERS, false, NULL, HELPCTX(kitty_transfers_folders),
                 xfer_uploaddir_handler, P(NULL));
    line = xfer_global_upload_line();
    g_xfer_global_upload_ctrl = ctrl_text(s, line, HELPCTX(kitty_transfers_folders));
    sfree(line);
    g_xfer_global_upload_ctrl->text.lines = 2;

    /* Moved from the KSCP panel: the two are mutually exclusive, the
     * handlers keep them so through the captured sibling controls. */
    s = ctrl_getset(b, "Connection/File-Transfer-Settings", "remote", KT_TRANSFERS_REMOTE_DIR);
    g_osc7_track_ctrl = ctrl_checkbox(s,
                  KT_KSCP_TRACK_REMOTE_DIRECTORY_OSC_7,
                  NO_SHORTCUT, HELPCTX(kitty_transfers_remote),
                  kitty_osc7_track_handler, P(NULL));
    ctrl_text(s, KT_KSCP_OSC7_NEEDS_SHELL, HELPCTX(kitty_transfers_remote));
    ctrl_text(s, KT_KSCP_DRAG_DROP_UPLOADS_AND_WINSCP, HELPCTX(kitty_transfers_remote));
    g_pscp_remotedir_ctrl = ctrl_editbox(s,
                 KT_KSCP_FIXED_REMOTE_UPLOAD_DIRECTORY, NO_SHORTCUT, 100,
                 HELPCTX(kitty_transfers_remote),
                 kitty_pscp_remotedir_handler, P(NULL), P(NULL));
    ctrl_text(s, KT_KSCP_ALWAYS_UPLOAD_HERE_INSTEAD_MUTUALLY, HELPCTX(kitty_transfers_remote));

    /* Transfers over the session (kitten transfer): the permission, the
     * save dialog, the per-file ceiling for files arriving and the full-path
     * rule for files leaving. The last two default to the OSC 5113 (kitten)
     * leaf under Transfers & Tools. */
    s = ctrl_getset(b, "Connection/File-Transfer-Settings", "kitten", KT_TRANSFERS_KITTEN);
    ctrl_text(s, KT_TRANSFERS_FAR_END_NOTE, HELPCTX(kitty_transfers_kitten));
    /* Two columns: three abreast cut "Ask once per session" at 200%. */
    ctrl_radiobuttons(s, NULL, NO_SHORTCUT, 2,
                      HELPCTX(kitty_transfers_kitten),
                      conf_radiobutton_handler, I(CONF_xfer_permission),
                      KT_TRANSFERS_PERM_ALWAYS, NO_SHORTCUT, I(0),
                      KT_TRANSFERS_PERM_FIRST,  NO_SHORTCUT, I(1),
                      KT_TRANSFERS_PERM_NEVER,  NO_SHORTCUT, I(2));
    /* KiTTY: what the last two choices mean - a request is an escape
     * sequence, any output can carry one */
    ctrl_text(s, KT_TRANSFERS_PERM_NOTE, HELPCTX(kitty_transfers_kitten));
    ctrl_checkbox(s, KT_TRANSFERS_ALWAYS_ASK_DESTINATION, NO_SHORTCUT,
                  HELPCTX(kitty_transfers_kitten),
                  conf_checkbox_handler, I(CONF_xfer_ask_destination));
    ctrl_editbox(s, KT_TRANSFERS_MAX_MB, NO_SHORTCUT, 25,
                 HELPCTX(kitty_transfers_kitten),
                 xfer_maxmb_handler, P(NULL), P(NULL));
    /* The global value, read at build time and at every EVENT_REFRESH of
     * the field above, like the folder rows' lines. */
    xfer_global_maxmb_line(mbline, sizeof(mbline));
    g_xfer_global_maxmb_ctrl = ctrl_text(s, mbline, HELPCTX(kitty_transfers_kitten));
    ctrl_text(s, KT_TRANSFERS_MAX_MB_NOTE, HELPCTX(kitty_transfers_kitten));
    ctrl_checkbox(s, KT_TRANSFERS_FULL_PATH, NO_SHORTCUT,
                  HELPCTX(kitty_transfers_kitten),
                  xfer_fullpath_handler, P(NULL));

}

/* The Connection/ZModem panels (KiTTY). */
void scb_panel_zmodem(struct controlbox *b)
{
#ifdef MOD_ZMODEM
    struct controlset *s;

    /* The panel is ALWAYS there. The installation-wide switch ([KiTTY]
     * zmodem) is an application setting and sits on the application's ZModem
     * leaf; with it off the session settings below are not built - they are
     * declared into the controlbox once - and the panel shows where the
     * switch is, so it is never a dead end. */
    ctrl_settitle(b, "Connection/ZModem",
                  KT_ZMODEM_OPTIONS_CONTROLLING_Z_MODEM_TRANSFERS);
    if (!GetZModemFlag()) {
        s = ctrl_getset(b, "Connection/ZModem", "global", NULL);
        if (GetConfigBoxApplicationSettingsFlag()) {
            /* The note and the way there, as on the KSCP, WinSCP and
             * FileZilla panels. */
            dlgcontrol *note, *btn;
            ctrl_columns(s, 2, 55, 45);
            note = ctrl_text(s, KT_ZMODEM_GLOBAL_OFF_SHORT, HELPCTX(kitty_zmodem));
            note->column = 0;
            note->text.lines = 2;
            btn = ctrl_pushbutton(s, KT_ZMODEM_OPEN_GLOBAL_PANEL, NO_SHORTCUT,
                                  HELPCTX(kitty_zmodem),
                                  kitty_global_jump_handler,
                                  P(KSET_PATH("Transfers & Tools/ZModem")));
            btn->column = 1;
            ctrl_columns(s, 1, 100);
        } else {
            /* No Application tab to jump to: the path in words. */
            ctrl_text(s, KT_ZMODEM_GLOBAL_OFF_NOTE,
                      HELPCTX(kitty_zmodem))->text.lines = 2;
        }
    }

    /* The Connection/ZModem panels (KiTTY). Backend = kitty_zmodem_*. */
    if (GetZModemFlag()) {
        /* The download folder moved to Connection > File-Transfer-Settings, where every
         * receiving feature reads it (same key, zDownloadDir). */
        s = ctrl_getset(b, "Connection/ZModem", "download",
                        KT_ZMODEM_DOWNLOAD_FOLDER);
        {
            /* A session panel, so the jump works with or without the
             * Application tab. */
            dlgcontrol *note, *btn;
            ctrl_columns(s, 2, 55, 45);
            note = ctrl_text(s, KT_ZMODEM_FOLDER_ON_TRANSFERS, HELPCTX(kitty_zmodem));
            note->column = 0;
            note->text.lines = 2;
            btn = ctrl_pushbutton(s, KT_ZMODEM_OPEN_TRANSFERS_PANEL, NO_SHORTCUT,
                                  HELPCTX(kitty_zmodem),
                                  kitty_global_jump_handler,
                                  P("Connection/File-Transfer-Settings"));
            btn->column = 1;
            ctrl_columns(s, 1, 100);
        }

        s = ctrl_getset(b, "Connection/ZModem", "receive",
                        KT_ZMODEM_RECEIVE_COMMAND_RZ);
        ctrl_editbox(s, KT_ZMODEM_OPTIONS, NO_SHORTCUT, 50,
                     HELPCTX(kitty_zmodem),
                     conf_editbox_handler, I(CONF_rzoptions), ED_STR);
        ctrl_text(s, KT_ZMODEM_CTRL_X_TO_QUIT_RZ,
                  HELPCTX(kitty_zmodem));

        s = ctrl_getset(b, "Connection/ZModem", "send",
                        KT_ZMODEM_SEND_COMMAND_SZ);
        ctrl_editbox(s, KT_ZMODEM_OPTIONS, NO_SHORTCUT, 50,
                     HELPCTX(kitty_zmodem),
                     conf_editbox_handler, I(CONF_szoptions), ED_STR);
    }
#else
    (void)b;
#endif
}

/* hknet/KiTTY#61: Session Lockdown. The tick is the window's setting; for a
 * stored session that is loaded it is also written into that session at
 * once and alone (kitty_session_set_lockdown) - unlocking must not need a
 * Save, which the lock refuses, and locking must not save the window's
 * other settings into a stub. Default Settings is never locked. With no
 * stored session loaded the box is greyed out: a tick there would only
 * reach the next Save, which writes a full session, never a stub. The
 * panel is refreshed whenever it is shown, and Load and Save sit on another
 * panel, so the state is always current when the box can be seen. */

/* The stored session the box writes to: the loaded one, mid-session the
 * window's own. NULL for none, Default Settings, or a name not in the store
 * (writing the key would create a session holding only it). */
static const char *kcs_lockdown_target(Conf *conf)
{
    struct sessionsaver_data *ssd = kitty_session_ssd;
    const char *name = ssd ? ssd->loaded_from : NULL;
    if ((!name || !*name) && ssd && ssd->midsession)
        name = conf_get_str(conf, CONF_sessionname);
    if (!name || !*name || !strcmp(name, KITTY_DEFAULT_SESSION) ||
        !kitty_session_exists_own(name))
        return NULL;
    return name;
}

static void kcs_lockdown_handler(dlgcontrol *ctrl, dlgparam *dlg,
                                 void *data, int event)
{
    Conf *conf = (Conf *)data;
    if (event == EVENT_REFRESH) {
        dlg_checkbox_set(ctrl, dlg, conf_get_bool(conf, CONF_session_lockdown));
        /* readonly=yes: the lock is written at once - greyed */
        kitty_dlg_enable(ctrl, dlg, kcs_lockdown_target(conf) != NULL &&
                         !GetReadOnlyFlag());
    } else if (event == EVENT_VALCHANGE) {
        bool on = dlg_checkbox_get(ctrl, dlg);
        const char *name = kcs_lockdown_target(conf);
        conf_set_bool(conf, CONF_session_lockdown, on);
        if (name && !kitty_session_set_lockdown(name, on)) {
            /* not written: the stored session keeps its lock as it was */
            conf_set_bool(conf, CONF_session_lockdown, kitty_session_locked(name));
            dlg_checkbox_set(ctrl, dlg, conf_get_bool(conf, CONF_session_lockdown));
        }
    }
}

/* The Comment panel (KiTTY): a free-text note attached to this session. */
void scb_panel_comment(struct controlbox *b)
{
    struct controlset *s;

    /*
     * The Comment panel (KiTTY): a free-text note attached to this session.
     * The FIRST leaf under Session - the note about a session leads its
     * subtree. (Classic KiTTY had it as a top-level category.)
     */
    ctrl_settitle(b, "Session/Comment & Lock", KT_COMMENT_COMMENT_FOR_THIS_SESSION);
    s = ctrl_getset(b, "Session/Comment & Lock", "main", NULL);
    /* Multiline (~5 lines). Newlines round-trip to storage: REG_SZ holds
     * CRLF directly, and file/dir mode mungestr()-encodes control chars. */
    ctrl_editbox_multiline(s, KT_COMMENT_SESSION_COMMENT, NO_SHORTCUT, 5, false,
                           HELPCTX(kitty_comment), conf_editbox_handler,
                           I(CONF_comment), ED_STR);
    /* Printed into the terminal, framed, once, before the connection
     * starts - see kitty_print_session_comment. */
    ctrl_checkbox(s, KT_COMMENT_NOTIFY, NO_SHORTCUT, HELPCTX(kitty_comment),
                  conf_checkbox_handler, I(CONF_comment_notify));
    /* hknet/KiTTY#61 */
    s = ctrl_getset(b, "Session/Comment & Lock", "lock", KT_SESSION_LOCK_GROUP);
    ctrl_checkbox(s, KT_SESSION_LOCKDOWN, NO_SHORTCUT, HELPCTX(kitty_comment),
                  kcs_lockdown_handler, P(NULL));
    ctrl_text(s, KT_SESSION_LOCKDOWN_NOTE, HELPCTX(kitty_comment));
}
