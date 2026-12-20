/*
 * Pageant: the PuTTY Authentication Agent.
 */

#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <ctype.h>
#include <assert.h>
#include <tchar.h>

#include "putty.h"
#include "ssh.h"
#include "misc.h"
#include "tree234.h"
#include "security-api.h"
#include "cryptoapi.h"
/* AFTER putty.h: dbt.h needs windows.h, which putty.h is what pulls in here.
 * KiTTY: DBT_DEVICEARRIVAL / DBT_DEVICEREMOVECOMPLETE. */
#include <dbt.h>
/* KiTTY: the key list window is a SysListView32 in report mode. */
#include <commctrl.h>
#include <windowsx.h>   /* KiTTY: GET_X_LPARAM/GET_Y_LPARAM (drag reorder) */
#include "pageant.h"
#include "licence.h"
#include "pageant-rc.h"
#include "../kitty/kitty_pageant.h"  /* KiTTY: the kageant additions (split out of this file) */
#include "../kitty/kitty_busy_input.h"   /* KiTTY: closes delayed past a decryption */
#include "../kitty/kitty_winevent.h"  /* KiTTY: event 902 at the start */
#include "../kitty/kitty_kageant_openssh.h"   /* KiTTY: the Windows OpenSSH client integration */
#include "../kitty/kitty_authenticode.h"  /* KiTTY: shared verify for New key */
#include "../kitty/kitty_foreground.h"  /* KiTTY: one place for the foreground dance */
#include "../kitty/kitty_title.h"     /* KiTTY: shared title-suffix composer */
#include "../kitty/kitty_inifile.h"  /* KiTTY: portable-layout probe */
#include "../kitty/kitty_sessmenu.h"  /* KiTTY: Saved Sessions as the folder tree */
#include "../kitty/kitty_protkey.h"   /* KiTTY: kitty_protkey_available (tray tip) */
#include "../kitty/kitty_hello.h"     /* KiTTY: Windows Hello presence check */
#include "../kitty/kitty_sk.h"        /* KiTTY: FIDO security keys */
#include "../kitty/kitty_hello_keys.h" /* KiTTY: Hello-protected keys */
#include "../kitty/kitty_hello_ui.h"   /* KiTTY: the shared printout window */
#include "../kitty/kitty_auditlog.h"  /* KiTTY: the audit log's file sink */
#include "../kitty/kitty_auditparse.h"  /* KiTTY: reading its lines, old and current form */
#include "../kitty/kitty_auditverify.h" /* KiTTY: -verifylog, the Verify button */
#include "../kitty/kitty_theme.h"     /* KiTTY: dark mode for the dialogs */
#include "../kitty/kitty_theme_pref.h" /* KiTTY: the app-wide theme setting */
#include "../kitty/kitty_anchor.h"    /* KiTTY: edge anchoring for the resizable windows */
#include "../kitty/kitty_oldwin.h"   /* KiTTY: APIs newer than the oldest Windows we load on */
#include "../kitty/kitty_agentfwd.h" /* KiTTY: forwarding to other agents */
#include "../kitty/kitty_text.h"     /* KiTTY: shared captions and menu words */
#include "../kitty/kitty_certinfo.h" /* KiTTY: a key's certificates in the key list */
#include "../kitty/kitty_renameguard.h"  /* KiTTY: refuse a foreign file name */
#include "../kitty/kitty_selfstart.h"    /* KiTTY: the elevated copy is this file */
#include "../kitty/kitty_selfcheck.h"    /* KiTTY: refuse a file changed after release */
#include "../kitty/kitty_trustedagents.h"  /* KiTTY: Pipe clients, -trustclient */
#include <time.h>                        /* KiTTY: the refused list's times */

#include <shellapi.h>

#include <aclapi.h>
/* XP: post-XP APIs via oldwin. NOT inside the DEBUG_IPC block below - the
 * add-after-the-last-include reflex put it there once, where it compiled to
 * nothing and left RegisterApplicationRestart a raw loader-killing import. */
#include "../kitty/kitty_oldwin_reg.h"
#include "../kitty/kitty_notice.h"   /* KiTTY: kitty_notice_show */
#include "../kitty/kitty_dlgbox.h"   /* KiTTY: the shared boxes (kitty_dlgbox.c) */
#include "../kitty/kitty_globalsettings.h"   /* the store's key by KiClassName */
/* the themed message box (kitty_dlgbox.c), called by name: kitty_msgbox.h
 * would reroute every plain MessageBox of this file */
int kitty_message_box(HWND owner, const char *text, const char *caption, unsigned type);
#include "../kitty/kitty_inikeys.h"  /* KI_*: the kitty.ini key names */
#include "kitty_buildlabel.h"   /* the test build's label, if this is one */
#include "../kitty/kitty_update_state.h"   /* KiTTY: the STORED update answer - no network here */
#include "../kitty/kitty_winerr.h"   /* kitty_win_reason: Windows' reason, for the reports */
#include "../kitty/kitty_agentrestrict.h"  /* KiTTY: destination-restricted keys */
#include "../kitty/kitty_kageant_rules.h"  /* KiTTY: their rule file */
#include "../kitty/kitty_kageant_dest.h"   /* KiTTY: host name -> host keys */
#include "../kitty/kitty_knownhosts.h"    /* KiTTY: known_hosts on opt-in */
#ifdef DEBUG_IPC
#define _WIN32_WINNT 0x0500            /* for ConvertSidToStringSid */
#include <sddl.h>
#endif

/* KiTTY: a program kageant starts did not start - report what and why (the
 * kittygen button, Quick Connect and the session menu, the updater, Explorer
 * and the browser did nothing, or showed "Unable to execute KiTTY!" with
 * neither the program nor the reason). Windows' reason from GetLastError,
 * which ShellExecute sets. */
static void kageant_start_failed(HWND hwnd, const char *what)
{
    char *msg = dupprintf(KT_START_FAILED_FMT, what,
                          kitty_win_reason(GetLastError()));
    MessageBox(hwnd, msg, KT_CAP_KA_ERROR, MB_ICONERROR | MB_OK);
    sfree(msg);
}

#define WM_SYSTRAY   (WM_APP + 6)
#define WM_SYSTRAY2  (WM_APP + 7)
/* KiTTY: a deferred-decryption prompt that Windows Hello can answer - posted
 * so the unlock runs OUTSIDE the core's ask_passphrase callback. */
#define KAGEANT_WM_HELLO_UNLOCK (WM_APP + 12)
/* KiTTY: a column drag in the key list ended: store the widths */
#define KAGEANT_WM_KL_COLSAVE (WM_APP + 22)
/* the Forwarding page's list: a column drag ended, store the widths */
#define KAGEANT_WM_FWD_COLSAVE (WM_APP + 23)
/* KiTTY: balloon-click notification; absent from older SDK headers. */
#ifndef NIN_BALLOONUSERCLICK
#define NIN_BALLOONUSERCLICK (WM_USER + 5)
#endif
/* KiTTY: timer id for the delayed single-left-click tray menu */
#define TID_TRAYCLICK 1
#define TID_PASSPHRASE_CACHE 2   /* KiTTY: scrub cached passphrases (see WM_TIMER) */
#define TID_KEY_LIFETIME 3       /* KiTTY: expire ssh-add -t keys (see WM_TIMER) */
#define TID_HELLO_CACHE  4       /* KiTTY: wipe the Hello KEK cache at TTL */
#define TID_KL_RESUME    7       /* KiTTY: key-list Resume-button sync */
#define TID_AUDIT_CHAIN  9       /* KiTTY: the agent log's head anchor (Q3) */
#define TID_CERT_CHECK   10      /* KiTTY: the certificates' validity, soon */
#define TID_CERT_DAILY   11      /* KiTTY: ... and once a day */
#define TID_CERT_NOTE    12      /* KiTTY: the next certificate notice */

#define APPNAME "kageant"

/* Titles and class names for invisible windows. IPCWINTITLE and
 * IPCCLASSNAME are critical to backwards compatibility: WM_COPYDATA
 * based Pageant clients will call FindWindow with those parameters
 * and expect to find the Pageant IPC receiver. */
#define TRAYWINTITLE  "Pageant"
#define TRAYCLASSNAME "PageantSysTray"
#define IPCWINTITLE   "Pageant"
#define IPCCLASSNAME  "Pageant"

static HWND traywindow;

/* KiTTY: a FIDO security key signs on the device, through webauthn.dll
 * (crypto/sk-keys.c requests it. kitty_hello.c calls Windows). */
static const char *kageant_sk_sign(ptrlen application, ptrlen key_handle,
                                   unsigned key_flags, const ssh_keyalg *alg,
                                   ptrlen data, SkAssertion *out)
{
    (void)alg;      /* the device knows the key's algorithm by its handle */
    return kitty_sk_assert(traywindow, application, key_handle, key_flags,
                           data, out);
}

#ifdef KITTY_TEST_BUILD_LABEL
/* Test builds: KITTY_TEST_SK_SOFTKEY=<an unencrypted Ed25519, ECDSA P-256
 * or P-384 PPK file> stands in for the device - that key signs what a
 * security key of the matching type would (ECDSA as DER, as a device
 * answers), so a real sshd can check a whole login.
 * KITTY_TEST_SK_TIMEOUT_MS shortens Windows' wait for a device
 * (a sign with no device ends in seconds). */
static ssh2_userkey *kageant_sk_softkey;
static const char *kageant_sk_soft_sign(ptrlen application, ptrlen key_handle,
                                        unsigned key_flags,
                                        const ssh_keyalg *alg,
                                        ptrlen data, SkAssertion *out)
{
    unsigned char h[32];
    (void)key_handle;
    if (ssh_sk_base_alg(alg) != ssh_key_alg(kageant_sk_softkey->key))
        return "the test stand-in holds a key of another type";
    hash_simple(&ssh_sha256, application, h);
    put_data(out->auth_data, h, 32);
    put_byte(out->auth_data, SSH_SK_USER_PRESENCE_REQD |
             (key_flags & SSH_SK_USER_VERIFICATION_REQD));
    put_uint32(out->auth_data, 1);
    strbuf *msg = strbuf_dup(ptrlen_from_strbuf(out->auth_data));
    hash_simple(&ssh_sha256, data, h);
    put_data(msg, h, 32);
    strbuf *bsig = strbuf_new();
    ssh_key_sign(kageant_sk_softkey->key, ptrlen_from_strbuf(msg), 0,
                 BinarySink_UPCAST(bsig));
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(bsig));
    get_string(src);
    ptrlen inner = get_string(src);
    if (alg == &ssh_sk_ed25519) {
        put_datapl(out->signature, inner);
    } else {
        /* SSH mpint r, s -> DER SEQUENCE { INTEGER r, INTEGER s }: an
         * mpint's bytes are a minimal positive DER integer's */
        BinarySource is[1];
        BinarySource_BARE_INIT_PL(is, inner);
        ptrlen r = get_string(is), s = get_string(is);
        put_byte(out->signature, 0x30);
        put_byte(out->signature, (unsigned char)(4 + r.len + s.len));
        put_byte(out->signature, 0x02);
        put_byte(out->signature, (unsigned char)r.len);
        put_datapl(out->signature, r);
        put_byte(out->signature, 0x02);
        put_byte(out->signature, (unsigned char)s.len);
        put_datapl(out->signature, s);
    }
    strbuf_free(bsig);
    strbuf_free(msg);
    return NULL;
}

static void kageant_sk_test_doors(void)
{
    const char *p = getenv("KITTY_TEST_SK_TIMEOUT_MS");
    if (p && atoi(p) > 0)
        kitty_sk_timeout_ms = atoi(p);
    p = getenv("KITTY_TEST_SK_SOFTKEY");
    if (p && *p) {
        Filename *fn = filename_from_str(p);
        const char *err = NULL;
        ssh2_userkey *uk = ppk_load_f(fn, "", &err);
        filename_free(fn);
        if (uk && uk != SSH2_WRONG_PASSPHRASE && uk->key &&
            (ssh_key_alg(uk->key) == &ssh_ecdsa_ed25519 ||
             ssh_key_alg(uk->key) == &ssh_ecdsa_nistp256 ||
             ssh_key_alg(uk->key) == &ssh_ecdsa_nistp384)) {
            kageant_sk_softkey = uk;
            sk_assert_provider = kageant_sk_soft_sign;
        }
    }
}
#endif
static HWND keylist;
static HWND aboutbox;

/* KiTTY: the one-second heartbeat (TID_KEY_LIFETIME) is armed only while the
 * agent side has something for it to do - a pending ssh-add -t lifetime, a
 * key on the idle re-encrypt list, or the idle policy switched on. Asked
 * after every tick, and by the agent side (kageant_tick_arm_hook) whenever
 * one of those becomes true again; an agent with nothing to time does not
 * wake up once a second. */
static bool kageant_tick_armed = false;
static void kageant_tick_sync(void)
{
    if (!traywindow)
        return;
    if (kageant_tick_wanted()) {
        if (!kageant_tick_armed) {
            SetTimer(traywindow, TID_KEY_LIFETIME, 1000, NULL);
            kageant_tick_armed = true;
        }
    } else if (kageant_tick_armed) {
        KillTimer(traywindow, TID_KEY_LIFETIME);
        kageant_tick_armed = false;
    }
}
static HMENU systray_menu, session_menu;
static bool already_running;
/* KiTTY: [Agent] opensshpipe and the Windows OpenSSH agent service box -
 * defined after wpc, called by the settings dialog and the tray window */
static void kageant_opensshpipe_apply(void);
static int kageant_opensshpipe_try_open(void);
/* KiTTY: [Agent] leavepageantwindow, live (defined with the window's thread) */
static void kageant_ipcwindow_apply(void);
static void kageant_ossh_box(HWND owner);
static void kageant_ossh_done(DWORD code);
/* KiTTY: another program holds the "Pageant" window while no pipe exists - a
 * window-only agent (Pageant before 0.75, KeeAgent). kageant starts beside it
 * without a window of its own (two would split the window-message clients
 * between them), or on Windows XP does not start: there the agent check
 * judges the window's owner in place of the pipe's server. */
static DWORD kageant_foreign_pid = 0;
static char *kageant_foreign_path = NULL;   /* NULL: not readable */

static char *kageant_foreign_path_dup(DWORD pid)
{
    char *path = NULL;
    HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!h)   /* Windows XP: the path lookup reads the process */
        h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE,
                        pid);
    if (h) {
        path = kitty_process_image_path_dup(h);
        CloseHandle(h);
    }
    return path;
}

/* The notice's text for the program (its file name, then its path). */
static char *kageant_foreign_text(const char *fmt)
{
    const char *path = kageant_foreign_path;
    const char *base;
    char *name, *text;
    if (!path) {
        name = dupprintf(KT_KA_FOREIGN_PROCESS_FMT,
                         (unsigned long)kageant_foreign_pid);
        text = dupprintf(fmt, name, name, name);
        sfree(name);
        return text;
    }
    base = strrchr(path, '\\');
    base = base ? base + 1 : path;
    name = dupprintf("%s (%s)", base, path);
    text = dupprintf(fmt, name, base, base);
    sfree(name);
    return text;
}

static void kageant_foreign_record(const char *result)
{
    char pid[16];
    sprintf(pid, "%lu", (unsigned long)kageant_foreign_pid);
    kitty_audit("foreign-window", "program",
                kageant_foreign_path ? kageant_foreign_path : "",
                "ownerpid", pid, "state", result, (const char *)NULL);
}

/* KiTTY: a key added is remembered for startup by the agent itself only.
 * A second instance (kageant key.ppk beside a running kageant) hands
 * the key over and ends: it never loaded the startup list and never ran
 * pageant_init, so its save wrote a list of the one key (2026-06) and
 * then crashed reading the ,confirm flags from its empty key trees
 * (0xC0000005, 2026-08 to 2026-11). */
static void kageant_track_if_agent(const char *path, bool encrypted)
{
    if (!already_running)
        kageant_track_keypath(path, encrypted);
}
static FingerprintType fptype = SSH_FPTYPE_DEFAULT;

static char *putty_path;          /* KiTTY: kitty.exe beside kageant */
static bool restrict_putty_acl = false;

/* KiTTY: gate every tray session launch through the same Authenticode/
 * version check as kittygen (kitty_verify_sibling_why), with the same rule:
 * a kitty.exe not signed by our publisher (signed kageant) is refused
 * outright - a terminal gets the agent's keys. Only the version differs
 * (an update of one of the two, a portable copy beside an installed one):
 * a warning, default No. */
static bool kageant_kitty_launch_allowed(HWND owner)
{
    int why = putty_path ? kitty_verify_sibling_why(putty_path)
                         : KITTY_SIBLING_SIGNATURE;
    if (why == KITTY_SIBLING_OK)
        return true;
    if (why == KITTY_SIBLING_VERSION)
        return MessageBox(owner, KT_KA_LAUNCH_VERSION_Q,
                          KT_CAP_KA_LAUNCH_VERSION,
                          MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
    MessageBox(owner,
               KT_KA_LAUNCH_BLOCKED,
               KT_CAP_KA_LAUNCH_BLOCKED,MB_ICONERROR | MB_OK);
    return false;
}

/* CWD for "add key" file requester. */
static filereq_saved_dir *keypath = NULL;

/* From MSDN: In the WM_SYSCOMMAND message, the four low-order bits of
 * wParam are used by Windows, and should be masked off, so we shouldn't
 * attempt to store information in them. Hence all these identifiers have
 * the low 4 bits clear. Also, identifiers should < 0xF000. */

#define IDM_CLOSE              0x0010
#define IDM_VIEWKEYS           0x0020
#define IDM_ADDKEY             0x0030
#define IDM_ADDKEY_ENCRYPTED   0x0040
#define IDM_REMOVE_ALL         0x0050
#define IDM_REENCRYPT_ALL      0x0060
#define IDM_HELP               0x0070
#define IDM_ABOUT              0x0080
#define IDM_PUTTY              0x0090
#define IDM_OPENSSH_INTEGRATION 0x00A0   /* KiTTY: toggle Windows OpenSSH integration */
#define IDM_LOAD_ON_STARTUP    0x00B0    /* KiTTY: toggle load-keys-on-startup */
#define IDM_NOTIFY_KEYUSE      0x00C0    /* KiTTY: toggle "notify on key use" balloon */
#define IDM_CONFIRM_KEYUSE     0x00D0    /* KiTTY: toggle "confirm every key use" prompt */
#define IDM_SETTINGS           0x00E0    /* KiTTY: open the [Agent] settings dialog */
/* NB: the WM_COMMAND handler masks with ~0xF, so every IDM_ here must be a
 * multiple of 0x10. 0x00B8 silently aliased to IDM_LOAD_ON_STARTUP. */
#define IDM_LOAD_KEYS          0x0100    /* KiTTY: re-add remembered keys */
#define IDM_AUDITLOG           0x0110    /* KiTTY: open the audit-log viewer */
#define IDM_AGENTLOCK          0x0130    /* KiTTY: Lock agent / Unlock agent (0x0120 = IDM_UPDATE) */
#define IDM_RESUME_CONFIRM     0x00F0    /* KiTTY: lift the confirm-suppress latch */
#define IDM_SESSIONS_BASE      0x1000
/* KiTTY: up to the last id below the system commands (SC_* start at 0xF000;
 * WM_SYSCOMMAND shares this switch), 3584 sessions. 0x2000 stopped at 256. */
#define IDM_SESSIONS_MAX       0xEFF0
#define KAGEANT_SESS_MAXIDS    ((IDM_SESSIONS_MAX - IDM_SESSIONS_BASE) / 16 + 1)
/* KiTTY: kageant's session submenu reads the hive where the sessions actually
 * live - which is a RUNTIME question, not a compile-time one.
 *
 * PUTTY_REG_POS is the DEFAULT hive ("Software\\kapper.net\\KiTTY"). When
 * kitty.ini says KiClassName=PuTTY the terminal keeps its sessions in
 * "Software\\SimonTatham\\PuTTY" instead, so a macro pinned at the default
 * left this menu reading an empty key: the agent offered no sessions at all
 * and looked broken, for a setting made somewhere else entirely.
 *
 * kageant cannot call kitty_registry_base(): that lives in kitty_storage.c,
 * part of the `settings` library the terminal links and this binary does not.
 * It can read kitty.ini though - kitty_inifile is exactly the resolver the
 * satellite binaries use - so the same answer is worked out here, once. */
static const char *kageant_sessions_key(void)
{
    static char key[300];
    if (key[0])
        return key;                     /* settled on the first call */
    /* the store's key by kitty.ini's KiClassName (kitty_globalsettings.c) */
    snprintf(key, sizeof(key), "%s\\Sessions",
             kitty_settings_hive(KS_HIVE_INICLASS));
    return key;
}
#define PUTTY_DEFAULT     "Default%20Settings"
static int kageant_registry_rows(char ***ids, char ***folders);
static int initial_menuitems_count;

/*
 * Print a modal (Really Bad) message box and perform a fatal exit.
 */
void modalfatalbox(const char *fmt, ...)
{
    va_list ap;
    char *buf;

    va_start(ap, fmt);
    buf = dupvprintf(fmt, ap);
    va_end(ap);
    MessageBox(traywindow, buf, KT_CAP_KA_FATAL,
               MB_SYSTEMMODAL | MB_ICONERROR | MB_OK);
    sfree(buf);
    exit(1);
}

struct PassphraseProcStruct {
    bool modal;
    const char *help_topic;
    PageantClientDialogId *dlgid;
    char *passphrase;
    const char *comment;
    HWND over;   /* KiTTY: window to centre the prompt over (the requesting
                  * terminal, captured as the foreground window); NULL = desktop */
    char *hello_path;  /* KiTTY: the Hello-protected file this prompt is for
                        * (owned; NULL = an ordinary key). What the user
                        * types is then a recovery passphrase or the printed
                        * secret, translated before the core sees it. */
};

static void kageant_set_window_icon(HWND hwnd);   /* defined below */

/*
 * Dialog-box function for the Licence box.
 */
static INT_PTR CALLBACK LicenceProc(HWND hwnd, UINT msg,
                                    WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
      case WM_INITDIALOG:
        kageant_set_window_icon(hwnd);
        SetDlgItemText(hwnd, IDC_LICENCE_TEXTBOX, LICENCE_TEXT("\r\n\r\n"));
        return 1;
      case WM_COMMAND:
        switch (LOWORD(wParam)) {
          case IDOK:
          case IDCANCEL:
            EndDialog(hwnd, 1);
            return 0;
        }
        return 0;
      case WM_CLOSE:
        EndDialog(hwnd, 1);
        return 0;
    }
    return 0;
}

/* kitty_auxpos.c: DPI/monitor-safe placement + position and size memory. */
#include "../kitty/kitty_auxpos.h"
#include "../kitty/kitty_winkeys.h"  /* KiTTY: Windows' own keys */
int kitty_inifile_registry_authoritative(void);   /* kitty_inifile.c */

/* KiTTY: the KiTTY key generator, sitting next to us - kittygen.exe in a
 * release, puttygen.exe in a dev build. Returns a malloc'd path if present,
 * else NULL (so the New key button can grey itself when it is not around).
 * Mirrors the putty.exe discovery in WinMain. */
static char *find_kittygen(void)
{
    char b[2048], *r, *p, *q;
    static const char *const names[] = { "kittygen.exe", "puttygen.exe" };
    DWORD n = GetModuleFileNameA(NULL, b, sizeof(b) - 32);
    if (!n || n >= sizeof(b) - 32)
        return NULL;
    r = b;
    p = strrchr(b, '\\'); if (p && p >= r) r = p + 1;
    q = strrchr(b, ':');  if (q && q >= r) r = q + 1;
    for (size_t i = 0; i < lenof(names); i++) {
        strcpy(r, names[i]);
        if (GetFileAttributesA(b) != INVALID_FILE_ATTRIBUTES)
            return dupstr(b);
    }
    return NULL;
}

/* KiTTY: give a dialog the kageant title-bar icon. Dialogs created with
 * CreateDialog/DialogBox get no icon of their own and show the generic
 * Windows default; the tray app has one, so use it. LR_SHARED handles are
 * managed by the system - no DestroyIcon needed. */
/* KiTTY: the tray icon sits on the TASKBAR, whose colour follows the system
 * theme (SystemUsesLightTheme), not the app's theme preference - a dark app
 * on a light taskbar still needs the dark glyph. Resource 201 is the dark
 * glyph for a light taskbar, 202 the white glyph for a dark one (the .ico
 * files are named for the taskbar, not for the glyph). Plain RegOpenKeyEx:
 * RegGetValue would kill the process in the loader on old Windows. */
static HICON kageant_tray_icon(void)
{
    DWORD v = 1;
    int dark_taskbar = kitty_winkey_dword(HKEY_CURRENT_USER,
            "Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            "SystemUsesLightTheme", 0, &v) && v == 0;
    return LoadIcon(hinst, MAKEINTRESOURCE(dark_taskbar ? 202 : 201));
}

/* Swap the tray glyph after the taskbar changed colour. */
static void kageant_tray_retheme(HWND hwnd)
{
    NOTIFYICONDATA tnid;
    memset(&tnid, 0, sizeof(tnid));
    tnid.cbSize = sizeof(NOTIFYICONDATA);
    tnid.hWnd = hwnd;
    tnid.uID = 1;
    tnid.uFlags = NIF_ICON;
    tnid.hIcon = kageant_tray_icon();
    Shell_NotifyIcon(NIM_MODIFY, &tnid);
}

static void kageant_set_window_icon(HWND hwnd)
{
    HICON big = (HICON)LoadImage(hinst, MAKEINTRESOURCE(IDI_MAINICON),
                                 IMAGE_ICON, GetSystemMetrics(SM_CXICON),
                                 GetSystemMetrics(SM_CYICON), LR_SHARED);
    HICON small = (HICON)LoadImage(hinst, MAKEINTRESOURCE(IDI_MAINICON),
                                   IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                   GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    if (big)
        SendMessage(hwnd, WM_SETICON, ICON_BIG, (LPARAM)big);
    if (small)
        SendMessage(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)small);
}

/*
 * Dialog-box function for the About box.
 */
static INT_PTR CALLBACK AboutProc(HWND hwnd, UINT msg,
                                  WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
      case WM_INITDIALOG: {
        kageant_set_window_icon(hwnd);
        char *buildinfo_text = buildinfo("\r\n");
#ifdef KITTY_TEST_BUILD_LABEL
        const char *testbuild = "\r\n*** TEST BUILD: " KITTY_TEST_BUILD_LABEL " ***";
#else
        const char *testbuild = "";
#endif
        /* Branded to match the main KiTTY About box (windows/dialog.c): show the
         * kapper.net port holder, not just the upstream PuTTY copyright. UTF-8
         * source for (c) (\xc2\xa9) and em-dash (\xe2\x80\x94), rendered wide so
         * they display on any system codepage. */
        /* KiTTY: the same restricted-ACL note as the main About box - and this
         * is the process that actually holds the private keys, so it is the one
         * worth being certain about. Reports the STATE, not the ini key. */
        const char *aclnote = restricted_acl() ?
            "\r\n\r\nRunning with a restricted process ACL: other programs "
            "under your account cannot open this process." : "";
        char *text = dupprintf(
            "kageant\r\n\r\n%s%s%s\r\n\r\n%s\r\n\r\n%s\r\n\r\n%s\r\n\r\n%s",
            ver, testbuild, aclnote, buildinfo_text,
            "KiTTY++ \xc2\xa9 " SHORT_COPYRIGHT_DETAILS " "
            "\xe2\x80\x94 https://github.com/hknet/KiTTY",
            "KiTTY \xc2\xa9 2007-2013 Cyril Dupont \xe2\x80\x94 https://www.9bis.net/kitty/",
            "Based on PuTTY \xc2\xa9 " PUTTY_COPYRIGHT_DETAILS ". All rights reserved.");
        sfree(buildinfo_text);
        {
            int wn = MultiByteToWideChar(CP_UTF8, 0, text, -1, NULL, 0);
            wchar_t *wtext = snewn(wn > 0 ? wn : 1, wchar_t);
            if (wn > 0 && MultiByteToWideChar(CP_UTF8, 0, text, -1, wtext, wn) > 0)
                SetDlgItemTextW(hwnd, IDC_ABOUT_TEXTBOX, wtext);
            else
                SetDlgItemText(hwnd, IDC_ABOUT_TEXTBOX, text);  /* fallback */
            sfree(wtext);
        }
        MakeDlgItemBorderless(hwnd, IDC_ABOUT_TEXTBOX);
        sfree(text);
        /* KiTTY: tray app - place the About near the notification area (or a
         * remembered spot), DPI/multi-monitor-safe, instead of screen-centre. */
        kitty_auxpos_apply(hwnd, KR_DLGPOS_KA_ABOUT, GetWindow(hwnd, GW_OWNER), 1);
        return 1;
      }
      case WM_COMMAND:
        switch (LOWORD(wParam)) {
          case IDOK:
          case IDCANCEL:
            kitty_auxpos_save(hwnd, KR_DLGPOS_KA_ABOUT);
            aboutbox = NULL;
            DestroyWindow(hwnd);
            return 0;
          case IDC_ABOUT_LICENCE:
            EnableWindow(hwnd, 0);
            DialogBox(hinst, MAKEINTRESOURCE(IDD_LICENCE), hwnd, LicenceProc);
            EnableWindow(hwnd, 1);
            SetActiveWindow(hwnd);
            return 0;
          case IDC_ABOUT_WEBSITE:
            /* Load web browser */
            if ((INT_PTR)ShellExecute(hwnd, "open",
                         "https://www.chiark.greenend.org.uk/~sgtatham/putty/",
                         0, 0, SW_SHOWDEFAULT) <= 32)
                kageant_start_failed(hwnd, "https://www.chiark.greenend.org.uk/~sgtatham/putty/");
            return 0;
        }
        return 0;
      case WM_CLOSE:
        aboutbox = NULL;
        DestroyWindow(hwnd);
        return 0;
    }
    return 0;
}

static HWND modal_passphrase_hwnd = NULL;
static HWND nonmodal_passphrase_hwnd = NULL;

/*
 * KiTTY: force a window to the foreground from a background process. When a
 * client (e.g. a KiTTY terminal) triggers an on-demand passphrase prompt,
 * kageant is NOT the foreground app, so a bare SetForegroundWindow is blocked
 * by the Windows foreground lock and the prompt opens unfocused behind the
 * terminal. Briefly attaching our input thread to the current foreground
 * thread bypasses that lock so the prompt comes up focused and ready to type.
 */
static void pageant_force_foreground(HWND hwnd)
{
    /* The dance itself lives in kitty/kitty_foreground.c now - it was written
     * out three times over. SetFocus stays here: this one wants the keyboard
     * caret in the prompt as well as the window in front. */
    kitty_force_foreground(hwnd);
    SetFocus(hwnd);
}

/*
 * KiTTY: Hello-protected keys - the frontend's shared pieces.
 */

/* The window Windows Hello prompts are owned by. The passkey machinery
 * wants a REAL window of ours (a synthetic hidden host breaks its save
 * flow): our own foreground window if we have one, else the key list,
 * else the tray window. */
static HWND hello_owner_window(void)
{
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    /* a visible window only: after the Add Key file dialog the hidden
     * tray window holds the foreground, a box owned by it lands mid-screen */
    if (fg && IsWindowVisible(fg) && GetWindowThreadProcessId(fg, &pid) &&
        pid == GetCurrentProcessId())
        return fg;
    if (keylist && IsWindowVisible(keylist))
        return keylist;
    return traywindow;
}

/* The agent core's random source (kageant_random_hook): the OS CSPRNG.
 * Writing a protected PPK needs a salt; nothing else in the agent draws
 * random numbers. */
static void kageant_hello_random(void *buf, size_t size)
{
    unsigned char *p = (unsigned char *)buf;
    while (size > 0) {
        unsigned char chunk[KITTY_HELLO_SECRET_LEN];
        size_t n = size < sizeof(chunk) ? size : sizeof(chunk);
        if (!kitty_hello_new_secret(chunk))
            modalfatalbox(KT_KA_RANDOM_FAILED);
        memcpy(p, chunk, n);
        smemclr(chunk, sizeof(chunk));
        p += n;
        size -= n;
    }
}

/* After a recovery passphrase opened a protected key here: offer to add
 * this account+machine as a Hello door, so next time Hello answers. */
static void kageant_hello_offer_enrol(HWND owner, const char *path,
                                      const char *passphrase)
{
    char *msg, *err = NULL;
    int r;
    if (kitty_hello_prf_available() != 1)
        return;
    if (kageant_hello_enrolled_here(path) == 1)
        return;
    msg = dupprintf(KT_KA_HELLO_ENROL_OFFER_FMT, path);
    r = MessageBox(owner, msg, KT_CAP_KA_HELLO_ADD_HERE,
                   MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON1);
    sfree(msg);
    if (r != IDYES)
        return;
    r = kageant_hello_enrol(owner ? owner : hello_owner_window(), path,
                            passphrase, &err);
    kitty_audit("hello-enrol", "path", path, "result",
                r == KAGEANT_HELLO_OK ? "added" :
                r == KAGEANT_HELLO_DENIED ? "denied" : "failed",
                "detail", kitty_hello_last_detail(), (const char *)NULL);
    if (r != KAGEANT_HELLO_OK) {
        msg = dupprintf(KT_KA_HELLO_NOT_ADDED_FMT,
                        err ? err : KT_MSG_UNKNOWN_ERROR);
        MessageBox(owner, msg, KT_CAP_KAGEANT, MB_ICONWARNING | MB_OK);
        sfree(msg);
    }
    sfree(err);
}

/* The add-time "protect this key?" offer is a MODAL box in the agent's
 * message loop, so it may fire ONLY for the user's own Add Key / drag-drop -
 * never for command-line, IPC, startup or Accept adds, which would take the
 * agent off the air (the gate found exactly that). Armed around those two
 * call sites. */
static bool hello_add_offer_armed = false;
static int kageant_hello_add_offer(const char *src, char **newpath_out);

/* Which deferred prompt Hello already answered (or tried to): the core
 * re-asks synchronously on a wrong passphrase, and a second Hello round
 * for the same key would loop prompts at the user. */
static PageantClientDialogId *hello_tried_dlgid = NULL;

/* Windows Hello offered on this computer (protect window, add-key
 * offer). Test builds only: KITTY_TEST_HELLO_OFFERABLE=1 stands in for
 * "offered" (no test lane has Windows Hello): the protect window opens,
 * the key file policy checks before the Windows Hello prompt run as
 * released. Unset: the real answer. */
static int kageant_offerable(void)
{
#ifdef KITTY_TEST_BUILD_LABEL
    char buf[8];
    DWORD n = GetEnvironmentVariableA("KITTY_TEST_HELLO_OFFERABLE", buf,
                                      sizeof(buf));
    if (n > 0 && n < sizeof(buf) && !strcmp(buf, "1"))
        return 1;
#endif
    return kageant_hello_offerable();
}

/* The Windows Hello unlock of a key file. Test builds only:
 * KITTY_TEST_HELLO_UNLOCK="<ms>:ok:<passphrase>" or "<ms>:deny" stands in
 * for Windows Hello (which no test lane has): a wait of <ms>, then that
 * answer. Unset: the real thing. */
static int kageant_hello_unlock_door(const char *path, char **pass,
                                     char **owners)
{
#ifdef KITTY_TEST_BUILD_LABEL
    char buf[512], *p, *q;
    DWORD n = GetEnvironmentVariableA("KITTY_TEST_HELLO_UNLOCK", buf,
                                      sizeof(buf));
    if (n > 0 && n < sizeof(buf) && (p = strchr(buf, ':')) != NULL) {
        *p++ = '\0';
        Sleep((DWORD)atoi(buf));
        q = strchr(p, ':');
        if (q)
            *q++ = '\0';
        if (!strcmp(p, "ok") && q) {
            *pass = dupstr(q);
            return KAGEANT_HELLO_OK;
        }
        return KAGEANT_HELLO_DENIED;
    }
#endif
    return kageant_hello_unlock(path, hello_owner_window(), pass, owners);
}
/* KiTTY: the end of an on-demand decryption in its worker, after a
 * repeated prompt if any */
static void kageant_decrypt_done(PageantClientDialogId *dlgid)
{
    if (hello_tried_dlgid == dlgid)
        hello_tried_dlgid = NULL;
}
/* The file and comment of the prompt posted to the tray window. */
static char *hello_pending_path = NULL;
static char *hello_pending_comment = NULL;
static bool ask_passphrase_dialog(PageantClientDialogId *dlgid,
                                  const char *comment);

static void end_passphrase_dialog(HWND hwnd, INT_PTR result)
{
    struct PassphraseProcStruct *p = (struct PassphraseProcStruct *)
        GetWindowLongPtr(hwnd, GWLP_USERDATA);

    /* KiTTY: for a Hello-protected key the typed text is a door, not the
     * passphrase itself - open it here, modal and non-modal alike. A
     * typed recovery passphrase also earns the offer to add this account
     * as a Hello door (the enrolment path for a second machine/user). */
    if (result && p->hello_path && p->passphrase) {
        int via_recovery = 0;
        char *real = kageant_hello_translate(p->hello_path, p->passphrase,
                                             &via_recovery);
        if (real) {
            burnstr(p->passphrase);
            p->passphrase = real;
            kitty_audit("hello-unlock", "path", p->hello_path, "result",
                        via_recovery ? "recovery-passphrase" :
                                       "printed-secret", (const char *)NULL);
            if (via_recovery)
                kageant_hello_offer_enrol(hwnd, p->hello_path, real);
        }
        /* Otherwise the text goes through as typed: it may well BE the
         * literal passphrase. */
    }

    if (p->modal) {
        EndDialog(hwnd, result);
    } else {
        /*
         * Destroy this passphrase dialog box before passing the
         * results back to the main pageant.c, to avoid re-entrancy
         * issues.
         *
         * If we successfully got a passphrase from the user, but it
         * was _wrong_, then pageant_passphrase_request_success will
         * respond by calling back - synchronously - to our
         * ask_passphrase() implementation, which will expect the
         * previous value of nonmodal_passphrase_hwnd to have already
         * been cleaned up.
         */
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR) NULL);
        DestroyWindow(hwnd);
        nonmodal_passphrase_hwnd = NULL;

        if (result)
            pageant_passphrase_request_success(
                p->dlgid, ptrlen_from_asciz(p->passphrase));
        else
            pageant_passphrase_request_refused(p->dlgid);

        burnstr(p->passphrase);
        sfree(p->hello_path);
        sfree(p);
    }
}

/*
 * Dialog-box function for the passphrase box.
 */
static INT_PTR CALLBACK PassphraseProc(HWND hwnd, UINT msg,
                                       WPARAM wParam, LPARAM lParam)
{
    struct PassphraseProcStruct *p;

    if (msg == WM_INITDIALOG) {
        p = (struct PassphraseProcStruct *) lParam;
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR) p);
    } else {
        p = (struct PassphraseProcStruct *)
            GetWindowLongPtr(hwnd, GWLP_USERDATA);
    }

    switch (msg) {
      case WM_INITDIALOG: {
        kageant_set_window_icon(hwnd);
        if (p->modal)
            modal_passphrase_hwnd = hwnd;

        /*
         * Centre the window.
         */
        RECT rs, rd;
        /* KiTTY: centre over the requesting terminal window if we captured it
         * (p->over = the foreground window at request time); else the desktop.
         *
         * A MINIMISED anchor is unusable: GetWindowRect reports a minimised
         * window at roughly (-32000,-32000), so centring on it parked the
         * prompt far off-screen - listed in the taskbar but impossible to
         * bring into view. That is what a session started minimised (a
         * shortcut set to "Run: minimized") hit. Ignore an iconic anchor, and
         * clamp the final position to the work area of the monitor we land on
         * so no anchor rectangle can push the prompt off-screen again. */
        HWND hw = (p->over && IsWindow(p->over) && !IsIconic(p->over)) ?
            p->over : GetDesktopWindow();
        if (GetWindowRect(hw, &rs) && GetWindowRect(hwnd, &rd)) {
            int w = rd.right - rd.left, h = rd.bottom - rd.top;
            int x = (rs.right + rs.left - w) / 2;
            int y = (rs.bottom + rs.top - h) / 2;
            RECT work;
            POINT centre;
            HMONITOR mon;
            MONITORINFO mi;

            centre.x = x + w / 2;
            centre.y = y + h / 2;
            mon = MonitorFromPoint(centre, MONITOR_DEFAULTTONEAREST);
            mi.cbSize = sizeof(mi);
            if (mon && GetMonitorInfo(mon, &mi))
                work = mi.rcWork;
            else
                SetRect(&work, 0, 0, GetSystemMetrics(SM_CXSCREEN),
                        GetSystemMetrics(SM_CYSCREEN));

            if (x + w > work.right)
                x = work.right - w;
            if (y + h > work.bottom)
                y = work.bottom - h;
            if (x < work.left)
                x = work.left;
            if (y < work.top)
                y = work.top;

            MoveWindow(hwnd, x, y, w, h, true);
        }

        SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        pageant_force_foreground(hwnd);   /* KiTTY: beat the foreground lock so
                                           * the prompt is focused and typable */
        if (p->comment)
            SetDlgItemText(hwnd, IDC_PASSPHRASE_FINGERPRINT, p->comment);
        /* KiTTY: a Hello-protected key's prompt must SAY that the
         * recovery passphrase and the printed secret open it too - the
         * template text talks only of "passphrase". */
        if (p->hello_path) {
            if (p->modal)
                SetDlgItemText(hwnd, IDC_PASSPHRASE_STATIC1,
                               KT_KA_PASS_PROMPT_HELLO_MODAL);
            else
                SetDlgItemText(hwnd, IDC_PASSPHRASE_STATIC3,
                               KT_KA_PASS_PROMPT_HELLO_NONMODAL);
        }
        burnstr(p->passphrase);
        p->passphrase = dupstr("");
        SetDlgItemText(hwnd, IDC_PASSPHRASE_EDITBOX, p->passphrase);
        if (!p->help_topic || !has_help()) {
            HWND item = GetDlgItem(hwnd, IDHELP);
            if (item)
                DestroyWindow(item);
        }
        return 0;
      }
      case WM_COMMAND:
        switch (LOWORD(wParam)) {
          case IDOK:
            if (p->passphrase)
                end_passphrase_dialog(hwnd, 1);
            else
                MessageBeep(0);
            return 0;
          case IDCANCEL:
            end_passphrase_dialog(hwnd, 0);
            return 0;
          case IDHELP:
            if (p->help_topic)
                launch_help(hwnd, p->help_topic);
            return 0;
          case IDC_PASSPHRASE_EDITBOX:
            if ((HIWORD(wParam) == EN_CHANGE) && p->passphrase) {
                burnstr(p->passphrase);
                p->passphrase = GetDlgItemText_alloc(
                    hwnd, IDC_PASSPHRASE_EDITBOX);
            }
            return 0;
        }
        return 0;
      case WM_CLOSE:
        end_passphrase_dialog(hwnd, 0);
        return 0;
    }
    return 0;
}

/*
 * Warn about the obsolescent key file format.
 */
/* KiTTY: the keys named on kageant's command line are being added - before
 * the message loop runs, with nobody at a button, so a modal box here kept
 * the agent from serving its pipe until someone found and answered it. */
static bool kageant_cmdline_loading = false;

void old_keyfile_warning(void)
{
    static const char mbtitle[] = "PuTTY Key File Warning";
    /* KiTTY: during the STARTUP key load nobody clicked anything, and a
     * modal here takes the agent off the air the same way the startup-load
     * failure box did (see the notice above kageant_startup_loading() in
     * win_add_keyfile) - an old-format key in the startup list would pop
     * this at every login. Same sorting as the rest of the audit: a box in
     * answer to a click stays a box; one the agent raises on its own becomes
     * a notice. */
    if (kageant_startup_loading() || kageant_cmdline_loading) {
        if (traywindow)
            kitty_notice_show(
                KT_KA_NOTICE_OLD_FORMAT,
                KT_KA_OLD_FORMAT_TEXT,
                KAGEANT_NOTICE_WARN, kageant_notice_seconds(12),
                traywindow, KAGEANT_WM_NOTICE_CLICK);
        return;
    }
    static const char message[] =
        "You are loading an SSH-2 private key which has an\n"
        "old version of the file format. This means your key\n"
        "file is not fully tamperproof. Future versions of\n"
        "PuTTY may stop supporting this private key format,\n"
        "so we recommend you convert your key to the new\n"
        "format.\n"
        "\n"
        "You can perform this conversion by loading the key\n"
        "into PuTTYgen and then saving it again.";

    MessageBox(NULL, message, mbtitle,MB_ICONINFORMATION | MB_OK);
}

struct keylist_update_ctx {
    HWND hlist;                    /* KiTTY: the ListView being filled */
    int index;                     /* KiTTY: next row to insert */
    bool enable_remove_controls;
    bool enable_reencrypt_controls;
    /* KiTTY: every identity the agent listed, grouped into one row per
     * private key once the list is complete (keylist_insert_groups) */
    struct keylist_display_data **items;
    size_t nitems, itemsize;
};

/* KiTTY: the key list's columns. The last one takes whatever width is left
 * (keylist_fit_last_column). */
enum {
    KL_COL_ALG, KL_COL_BITS, KL_COL_FP, KL_COL_STATE, KL_COL_LIFETIME,
    KL_COL_REENC, KL_COL_PROT, KL_COL_CONFIRM, KL_COL_CERT, KL_COL_COMMENT,
    KL_NCOLS
};
/* Held by: after the others, only while a forwarding target is set
 * (keylist_fwd_column) */
#define KL_COL_HELDBY KL_NCOLS

/* KiTTY: what a row's State column can say. KEYSTATE_ENCRYPTED is a deferred
 * key (no cleartext in the agent yet, passphrase asked at first use);
 * KEYSTATE_REENCRYPTABLE is loaded with an encrypted file to fall back to.
 * The last two are startup entries that are NOT in the agent at all: their
 * file is absent (missing) or present-but-unloadable (failed). */
enum { KEYSTATE_LOADED, KEYSTATE_ENCRYPTED, KEYSTATE_REENCRYPTABLE,
       KEYSTATE_MISSING, KEYSTATE_FAILED,
       /* KiTTY: the file is present and readable but is NOT the key recorded
        * for that path, so it was refused. Not an error like FAILED - it is a
        * question for the user. */
       KEYSTATE_MISMATCH,
       /* KiTTY: the file is present, but no fingerprint is on record for the
        * entry, so it was never loaded. The same question as MISMATCH. */
       KEYSTATE_UNVERIFIED };

/* KiTTY: render a lifetime countdown compactly: "47 s", "12:05", "1:02:33". */
static void kageant_fmt_seconds(unsigned s, char *buf, size_t len)
{
    if (s < 60)
        snprintf(buf, len, "%u s", s);
    else if (s < 3600)
        snprintf(buf, len, "%u:%02u", s / 60, s % 60);
    else
        snprintf(buf, len, "%u:%02u:%02u", s / 3600, (s / 60) % 60, s % 60);
}

/* KiTTY: the Re-encrypt in column - the time left until an unlocked key
 * re-encrypts, "after use" for a key set to "immediately", empty for a key
 * that is encrypted or has no idle time. */
static void keylist_reenc_text(ptrlen blob, int state, char *buf, size_t len)
{
    unsigned rem_s = 0;
    int r = state == KEYSTATE_REENCRYPTABLE ?
        kageant_idle_remaining(blob, &rem_s) : 0;
    if (r == 1)
        kageant_fmt_seconds(rem_s, buf, len);
    else
        snprintf(buf, len, "%s", r == 2 ? KT_KAKEYS_REENC_AFTER_USE : "");
}

struct keylist_display_data {
    strbuf *alg, *bits, *hash, *comment, *info;
    strbuf *expires;  /* KiTTY: the Lifetime column - countdown or "unlimited" */
    strbuf *blob;     /* KiTTY: public blob, to identify this row for reordering */
    int state;        /* KiTTY: KEYSTATE_*, for the State column and details */
    char *fp_full[SSH_N_FPTYPES];  /* KiTTY: every fingerprint form, for the
                                    * details dialog; NULL where inapplicable
                                    * (certificate forms of a plain key) */
    int confirm;      /* KiTTY: per-key confirm-on-use (from the ext flag) */
    int prot;         /* KiTTY: KAGEANT_PROT_*, the Protection column. Windows
                       * Hello: the row's tint */
    int pending;      /* KiTTY: a not-loaded startup entry, not an agent key */
    char *pendpath;   /* KiTTY: its stored file path (pending rows only) */
    int ssh_version;  /* KiTTY: 1 or 2; SSH-1 keys cannot be re-encrypted */
    int restricted;   /* KiTTY: the key has destination rules (every key
                       * while the rule file is damaged): info ink */
    /* KiTTY: one row per private key. The agent lists the plain key and
     * each certificate of it as identities of their own; the row stands for
     * all of them. base is the row's identity (the base key's public blob,
     * empty for a not-loaded entry), ids every identity's blob (blob is one
     * of them: the plain key's, else the first certificate's), fps every
     * fingerprint form of every identity (the key-use tint). */
    strbuf *base;
    strbuf **ids;
    size_t nids, idsize;
    char **fps;
    size_t nfps, fpsize;
    kcert_info *certs;    /* the row's certificates */
    size_t ncerts, certsize;
    char *certcol;        /* the Certificate column */
    int certlevel;        /* its marking: 0 normal, 1 amber, 2 red */
    /* KiTTY: a key another agent holds (the last view of the forwarding
     * targets): shown, never acted on as an agent key. heldby is its Held
     * by column. */
    int forwarded;
    char *heldby;
};

/* KiTTY: a row of a key kageant holds - what every key action needs. Not a
 * not-loaded startup entry, not a forwarded key. */
static bool keylist_own_key(const struct keylist_display_data *d)
{
    return d && !d->pending && !d->forwarded && d->blob->len;
}

/* KiTTY: the forwarded keys. The Key List shows the last view of the
 * targets at once and queries a new one when it opens, after OK on the
 * Forwarding page and after a forwarded signature (keylist_fwd_query): a
 * client's key list is always queried live, this cache is for the display
 * only. */
static struct kageant_fwd_view *keylist_fwd;   /* the last view, NULL none */
static time_t keylist_fwd_when;                 /* its time */
static bool keylist_fwd_busy;                   /* a query is running */
static bool keylist_fwd_col;                    /* the Held by column is in */
/* KiTTY: column widths stored or set by a drag: the fit of the last
 * column takes no width from the others (keylist_fit_last_column) */
static bool keylist_cols_kept;
/* the Comment width stored or set by a drag while Held by followed it: the
 * width Comment returns to when Held by is added (keylist_fwd_column) */
static int keylist_comment_kept;
static bool keylist_fwd_line;                   /* the line under the list
                                                 * shows (fixed at open) */
static int keylist_fwd_colw = -1;               /* its stored width */
static void keylist_fwd_query(void);

static void keylist_update_callback(
    void *vctx, char **fingerprints, const char *comment, uint32_t ext_flags,
    struct pageant_pubkey *key)
{
    struct keylist_update_ctx *ctx = (struct keylist_update_ctx *)vctx;
    FingerprintType this_type = ssh2_pick_fingerprint(fingerprints, fptype);
    ptrlen fingerprint = ptrlen_from_asciz(fingerprints[this_type]);

    struct keylist_display_data *disp = snew(struct keylist_display_data);
    memset(disp, 0, sizeof(*disp));
    disp->alg = strbuf_new();
    disp->bits = strbuf_new();
    disp->hash = strbuf_new();
    disp->comment = strbuf_new();
    disp->info = strbuf_new();
    disp->expires = strbuf_new();
    disp->blob = strbuf_dup(ptrlen_from_strbuf(key->blob));  /* KiTTY: for reordering */
    disp->base = key->ssh_version == 2 ?
        kcert_base_blob(ptrlen_from_strbuf(key->blob)) :
        strbuf_dup(ptrlen_from_strbuf(key->blob));
    /* KiTTY: keep every fingerprint form for the details dialog. */
    for (size_t t = 0; t < SSH_N_FPTYPES; t++)
        disp->fp_full[t] = fingerprints[t] ? dupstr(fingerprints[t]) : NULL;
    /* Mode, not a flag: 0 none, 1 click, 2 Windows Hello (bit 8 rides on
     * top of bit 4, never alone). */
    disp->confirm = (ext_flags & LIST_EXTENDED_FLAG_CONFIRM_ON_USE) ?
                    ((ext_flags & LIST_EXTENDED_FLAG_CONFIRM_HELLO) ? 2 : 1)
                    : 0;
    disp->pending = 0;
    disp->pendpath = NULL;
    disp->prot = kageant_blob_protection(ptrlen_from_strbuf(key->blob));
    disp->ssh_version = key->ssh_version;
    disp->restricted = 0;

    /* There is at least one key, so the controls for removing keys
     * should be enabled */
    ctx->enable_remove_controls = true;

    switch (key->ssh_version) {
      case 1: {
        /*
         * Expect the fingerprint to contain two words: bit count and
         * hash.
         */
        put_dataz(disp->alg, "SSH-1");
        put_datapl(disp->bits, ptrlen_get_word(&fingerprint, " "));
        put_datapl(disp->hash, ptrlen_get_word(&fingerprint, " "));
        break;
      }

      case 2: {
        /*
         * Expect the fingerprint to contain three words: algorithm
         * name, bit count, hash.
         */
        const ssh_keyalg *alg = pubkey_blob_to_alg(
            ptrlen_from_strbuf(key->blob));

        ptrlen keytype_word = ptrlen_get_word(&fingerprint, " ");
        if (alg) {
            /* Use our own human-legible algorithm names if available,
             * because they fit better in the space. (Certificate key
             * algorithm names in particular are terribly long.) */
            char *alg_desc = ssh_keyalg_desc(alg);
            put_dataz(disp->alg, alg_desc);
            sfree(alg_desc);
        } else {
            put_datapl(disp->alg, keytype_word);
        }

        ptrlen bits_word = ptrlen_get_word(&fingerprint, " ");
        if (alg && ssh_keyalg_variable_size(alg))
            put_datapl(disp->bits, bits_word);

        put_datapl(disp->hash, ptrlen_get_word(&fingerprint, " "));
      }
    }

    put_dataz(disp->comment, comment);

    /*
     * KiTTY: the state - is this key usable right now, or will it ask for a
     * passphrase first? - gets a real column. It used to be tacked onto the
     * comment, where a long algorithm name or comment pushed it off the right
     * edge; with a DSA key: an hour spent chasing a key
     * that WAS deferred and did not look it.
     */
    if (ext_flags & LIST_EXTENDED_FLAG_HAS_NO_CLEARTEXT_KEY) {
        disp->state = KEYSTATE_ENCRYPTED;
        put_dataz(disp->info, KT_KAKEYS_STATE_ENCRYPTED);
    } else if (ext_flags & LIST_EXTENDED_FLAG_HAS_ENCRYPTED_KEY_FILE) {
        disp->state = KEYSTATE_REENCRYPTABLE;
        put_dataz(disp->info, KT_KAKEYS_STATE_REENCRYPTABLE);

        /* At least one key can be re-encrypted */
        ctx->enable_reencrypt_controls = true;
    } else {
        disp->state = KEYSTATE_LOADED;
        put_dataz(disp->info, KT_KAKEYS_STATE_LOADED);
    }
    /* KiTTY: the agent is locked - every key reads "locked" while it lasts.
     * Only the TEXT: disp->state stays what the key is, for the Decrypt /
     * Re-encrypt button. */
    if (pageant_lock_flags()) {
        strbuf_clear(disp->info);
        put_dataz(disp->info, KT_KAKEYS_STATE_LOCKED);
    }
    /* KiTTY: a key with destination rules (every key while the rule file
     * is damaged) is marked in the same column */
    if (key->ssh_version == 2 &&
        kageant_rules_key_restricted(ptrlen_from_strbuf(key->blob))) {
        put_dataz(disp->info, KT_KAKEYS_STATE_RESTRICTED_SUFFIX);
        disp->restricted = 1;
    }

    /* KiTTY: the Lifetime column - a countdown for an ssh-add -t key,
     * "unlimited" for everything else. */
    {
        unsigned set_s, rem_s;
        if (kageant_key_lifetime_get(ptrlen_from_strbuf(disp->blob),
                                     &set_s, &rem_s)) {
            char buf[32];
            kageant_fmt_seconds(rem_s, buf, sizeof(buf));
            put_dataz(disp->expires, buf);
        } else {
            put_dataz(disp->expires, KT_KAKEYS_LIFETIME_UNLIMITED);
        }
    }

    /* KiTTY: the rows are made once every identity is in: a key and its
     * certificates are one row (keylist_insert_groups). */
    sgrowarray(ctx->items, ctx->itemsize, ctx->nitems);
    ctx->items[ctx->nitems++] = disp;
}

/* KiTTY: one ListView row; the display struct rides along as the row's
 * lParam, exactly as it used to ride in the listbox item data. */
static void keylist_insert_row(HWND hlist, int index,
                               struct keylist_display_data *disp)
{
    LVITEM lvi;
    memset(&lvi, 0, sizeof(lvi));
    lvi.mask = LVIF_TEXT | LVIF_PARAM;
    lvi.iItem = index;
    lvi.pszText = disp->alg->s;
    lvi.lParam = (LPARAM)disp;
    int row = ListView_InsertItem(hlist, &lvi);
    ListView_SetItemText(hlist, row, KL_COL_BITS, disp->bits->s);
    ListView_SetItemText(hlist, row, KL_COL_FP, disp->hash->s);
    ListView_SetItemText(hlist, row, KL_COL_STATE, disp->info->s);
    ListView_SetItemText(hlist, row, KL_COL_LIFETIME, disp->expires->s);
    {
        char reenc[32] = "";
        if (keylist_own_key(disp))
            keylist_reenc_text(ptrlen_from_strbuf(disp->blob), disp->state,
                               reenc, sizeof(reenc));
        ListView_SetItemText(hlist, row, KL_COL_REENC, reenc);
    }
    ListView_SetItemText(hlist, row, KL_COL_PROT,
                         disp->prot == KAGEANT_PROT_HELLO ? KT_KAKEYS_PROT_HELLO :
                         disp->prot == KAGEANT_PROT_SK ? KT_KAKEYS_PROT_SK :
                         disp->prot == KAGEANT_PROT_SK_PASS ?
                             KT_KAKEYS_PROT_SK_PASS :
                         disp->prot == KAGEANT_PROT_SK_HELLO ?
                             KT_KAKEYS_PROT_SK_HELLO :
                         disp->prot == KAGEANT_PROT_PASSPHRASE ?
                             KT_KAKEYS_PROT_PASSPHRASE :
                         disp->prot == KAGEANT_PROT_NONE ? KT_KAKEYS_PROT_NONE :
                         KT_KAKEYS_PROT_NOFILE);
    ListView_SetItemText(hlist, row, KL_COL_CONFIRM,
                         disp->confirm == 2 ? KT_KAKEYS_CONFIRM_HELLO :
                         disp->confirm     ? KT_KAKEYS_CONFIRM_REQUIRED : "");
    ListView_SetItemText(hlist, row, KL_COL_CERT,
                         disp->certcol ? disp->certcol : "");
    ListView_SetItemText(hlist, row, KL_COL_COMMENT,
                         disp->pending ? disp->pendpath : disp->comment->s);
    if (keylist_fwd_col)
        ListView_SetItemText(hlist, row, KL_COL_HELDBY,
                             disp->heldby ? disp->heldby : "");
}

/* KiTTY: the local time's offset from UTC now, in seconds (daylight saving
 * time included), for the certificates' days to their expiry */
static int64_t kageant_tzoff(void)
{
    FILETIME ft, lft;
    ULARGE_INTEGER u, l;
    GetSystemTimeAsFileTime(&ft);
    if (!FileTimeToLocalFileTime(&ft, &lft))
        return 0;
    u.LowPart = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    l.LowPart = lft.dwLowDateTime;
    l.HighPart = lft.dwHighDateTime;
    return ((int64_t)l.QuadPart - (int64_t)u.QuadPart) / 10000000;
}

/* KiTTY: a certificate's time (seconds since 1970, UTC) as the local date
 * in the Windows short format; ctx non-NULL adds the time (hours and
 * minutes). sfree the result. */
static char *kageant_cert_date(uint64_t t, void *ctx)
{
    FILETIME ft;
    SYSTEMTIME st, lst;
    ULARGE_INTEGER u;
    char d[64], h[32];
    if (t > 253402300799ULL)            /* 9999-12-31 23:59:59 */
        t = 253402300799ULL;
    u.QuadPart = (t + 11644473600ULL) * 10000000ULL;
    ft.dwLowDateTime = u.LowPart;
    ft.dwHighDateTime = u.HighPart;
    if (!FileTimeToSystemTime(&ft, &st))
        return dupstr("?");
    if (!SystemTimeToTzSpecificLocalTime(NULL, &st, &lst))
        lst = st;
    if (!GetDateFormatA(LOCALE_USER_DEFAULT, DATE_SHORTDATE, &lst, NULL,
                        d, sizeof(d)))
        snprintf(d, sizeof(d), "%04u-%02u-%02u", lst.wYear, lst.wMonth,
                 lst.wDay);
    if (!ctx)
        return dupstr(d);
    if (!GetTimeFormatA(LOCALE_USER_DEFAULT, TIME_NOSECONDS, &lst, NULL,
                        h, sizeof(h)))
        snprintf(h, sizeof(h), "%02u:%02u", lst.wHour, lst.wMinute);
    return dupprintf("%s %s", d, h);
}

/* KiTTY: free one row's display struct */
static void keylist_disp_free(struct keylist_display_data *disp)
{
    if (!disp)
        return;
    strbuf_free(disp->alg);
    strbuf_free(disp->bits);
    strbuf_free(disp->hash);
    strbuf_free(disp->comment);
    strbuf_free(disp->info);
    strbuf_free(disp->expires);
    strbuf_free(disp->blob);
    if (disp->base)
        strbuf_free(disp->base);
    for (size_t t = 0; t < SSH_N_FPTYPES; t++)
        sfree(disp->fp_full[t]);
    for (size_t i = 0; i < disp->nids; i++)
        strbuf_free(disp->ids[i]);
    sfree(disp->ids);
    for (size_t i = 0; i < disp->nfps; i++)
        sfree(disp->fps[i]);
    sfree(disp->fps);
    for (size_t i = 0; i < disp->ncerts; i++)
        kcert_info_free(&disp->certs[i]);
    sfree(disp->certs);
    sfree(disp->certcol);
    sfree(disp->pendpath);
    sfree(disp->heldby);
    sfree(disp);
}

/* KiTTY: a certificate identity, not the plain key */
static bool keylist_is_cert(const struct keylist_display_data *d)
{
    return d->ssh_version == 2 && d->base &&
           !ptrlen_eq_ptrlen(ptrlen_from_strbuf(d->base),
                             ptrlen_from_strbuf(d->blob));
}

static bool keylist_same_key(const struct keylist_display_data *a,
                             const struct keylist_display_data *b)
{
    return a->ssh_version == b->ssh_version &&
           ptrlen_eq_ptrlen(ptrlen_from_strbuf(a->base),
                            ptrlen_from_strbuf(b->base));
}

/* KiTTY: the Certificate column of a row, from its certificates now */
static void keylist_cert_column(struct keylist_display_data *disp)
{
    sfree(disp->certcol);
    disp->certcol = kcert_column_text(disp->certs, disp->ncerts,
                                      (uint64_t)time(NULL), kageant_tzoff(),
                                      kageant_cert_date, NULL,
                                      &disp->certlevel);
}

/*
 * KiTTY: one row per private key. The agent lists the plain key and each
 * certificate of it as identities of their own (ssh-add adds both, they
 * sign with the same private key): they are grouped by their base key here.
 * The row shows the plain key, or the first certificate when the plain key
 * is not in the agent, with the base key's algorithm; the certificates go
 * into the Certificate column and Key details. Rows come in the order of
 * each private key's first identity, which is the offer order once Move
 * up/down has kept a private key's identities together
 * (pageant_reorder_priv).
 */
static void keylist_insert_groups(struct keylist_update_ctx *ctx)
{
    struct keylist_display_data **it = ctx->items;
    size_t n = ctx->nitems;
    for (size_t i = 0; i < n; i++) {
        struct keylist_display_data *prim;
        if (!it[i])
            continue;
        prim = it[i];
        for (size_t j = i; j < n; j++)
            if (it[j] && keylist_same_key(it[j], it[i]) &&
                !keylist_is_cert(it[j])) {
                prim = it[j];
                break;
            }
        for (size_t j = i; j < n; j++) {
            struct keylist_display_data *m = it[j];
            kcert_info ci;
            if (!m || !keylist_same_key(m, prim))
                continue;
            sgrowarray(prim->ids, prim->idsize, prim->nids);
            prim->ids[prim->nids++] = strbuf_dup(ptrlen_from_strbuf(m->blob));
            for (size_t t = 0; t < SSH_N_FPTYPES; t++)
                if (m->fp_full[t]) {
                    sgrowarray(prim->fps, prim->fpsize, prim->nfps);
                    prim->fps[prim->nfps++] = dupstr(m->fp_full[t]);
                }
            memset(&ci, 0, sizeof(ci));
            if (m->ssh_version == 2 &&
                kcert_info_get(ptrlen_from_strbuf(m->blob), &ci)) {
                sgrowarray(prim->certs, prim->certsize, prim->ncerts);
                prim->certs[prim->ncerts++] = ci;
            }
            it[j] = NULL;
            if (m != prim)
                keylist_disp_free(m);
        }
        if (keylist_is_cert(prim)) {
            /* no plain key in the agent: the key's own algorithm */
            const ssh_keyalg *a =
                pubkey_blob_to_alg(ptrlen_from_strbuf(prim->base));
            if (a) {
                char *desc = ssh_keyalg_desc(a);
                strbuf_clear(prim->alg);
                put_dataz(prim->alg, desc);
                sfree(desc);
            }
        }
        keylist_cert_column(prim);
        keylist_insert_row(ctx->hlist, ctx->index++, prim);
    }
}

/* KiTTY: fetch the display struct a ListView row carries in its lParam. */
static struct keylist_display_data *keylist_row_data(HWND hlist, int row)
{
    LVITEM lvi;
    memset(&lvi, 0, sizeof(lvi));
    lvi.mask = LVIF_PARAM;
    lvi.iItem = row;
    if (row < 0 || !ListView_GetItem(hlist, &lvi))
        return NULL;
    return (struct keylist_display_data *)lvi.lParam;
}

/* KiTTY: free the display structs the ListView rows point at. Called before
 * every rebuild and once more when the window closes. */
static void keylist_free_display_data(HWND hlist)
{
    int nitems = ListView_GetItemCount(hlist);
    for (int i = 0; i < nitems; i++)
        keylist_disp_free(keylist_row_data(hlist, i));
}

/* KiTTY: tick the Lifetime column in place each second while the key list
 * is open. With more than 5 time-limited keys the per-second redraw is
 * deliberately skipped, so a large list is not repainted every second: the
 * column then keeps the remaining time as of the last full list fill. */
/* The Re-encrypt in column ticks the same way. A cell is set only when its
 * text changed. */
static void keylist_tick_lifetimes(void)
{
    int nlim = kageant_lifetime_count();
    if (!keylist)
        return;
    HWND hlist = GetDlgItem(keylist, IDC_KEYLIST_LISTBOX);
    if (!hlist)
        return;
    int nitems = ListView_GetItemCount(hlist);
    for (int i = 0; i < nitems; i++) {
        struct keylist_display_data *disp = keylist_row_data(hlist, i);
        unsigned set_s, rem_s;
        if (!keylist_own_key(disp))
            continue;
        {
            char now[32], shown[32] = "";
            keylist_reenc_text(ptrlen_from_strbuf(disp->blob), disp->state,
                               now, sizeof(now));
            ListView_GetItemText(hlist, i, KL_COL_REENC, shown, sizeof(shown));
            if (strcmp(now, shown))
                ListView_SetItemText(hlist, i, KL_COL_REENC, now);
        }
        if (nlim == 0 || nlim > 5)
            continue;
        if (kageant_key_lifetime_get(ptrlen_from_strbuf(disp->blob),
                                     &set_s, &rem_s)) {
            char buf[32];
            kageant_fmt_seconds(rem_s, buf, sizeof(buf));
            ListView_SetItemText(hlist, i, KL_COL_LIFETIME, buf);
        }
    }
}

/* KiTTY: is the "Show unavailable keys" toggle on? (The stored name stays
 * showunavailablekeys - the label was reworded, the setting was not.) Persisted like the other
 * kageant settings; default on - the whole point is that these entries were
 * invisible. */
static bool keylist_show_unavail = true;

/* KiTTY: set while keylist_update() tears down and rebuilds the ListView.
 * The teardown frees every row's disp struct before deleting the items, and
 * the deletes/inserts fire LVN_ITEMCHANGED - whose handler must not then read
 * a freed lParam. The post-rebuild button refresh happens explicitly at the
 * end of keylist_update() instead. */
static bool keylist_rebuilding = false;

/*
 * KiTTY: the single, state-sensitive action button (in the Re-encrypt slot).
 *
 * One button beats a Re-encrypt on the list plus a Load-key-now hidden in
 * the details dialog. What it offers depends on the selected key:
 *   - a deferred (encrypted) key whose file is reachable -> DECRYPT it now
 *   - a re-encryptable key (has its own encrypted fallback)   -> RE-ENCRYPT
 *   - a plainly loaded key whose file is reachable            -> RE-ENCRYPT
 *     (kageant kept no encrypted form for a plainly-added key, so we re-read
 *      it from disk to recover one, then drop the cleartext)
 * SSH-1 keys cannot be re-encrypted at all; a key with no reachable file
 * offers nothing.
 */
enum { KLBTN_NONE, KLBTN_DECRYPT, KLBTN_REENCRYPT };

static int keylist_action_for(struct keylist_display_data *disp,
                              char **path_out)
{
    if (path_out)
        *path_out = NULL;
    if (!keylist_own_key(disp))
        return KLBTN_NONE;

    if (disp->state == KEYSTATE_REENCRYPTABLE)
        return KLBTN_REENCRYPT;    /* has its own fallback; no file needed */

    if (disp->ssh_version != 2)
        return KLBTN_NONE;         /* SSH-1: neither decrypt-now nor re-encrypt */

    /* Both remaining actions need the key's file on disk. */
    char *p = kageant_file_of_blob(ptrlen_from_strbuf(disp->blob));
    if (!p || GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES) {
        sfree(p);
        return KLBTN_NONE;
    }
    int action;
    if (disp->state == KEYSTATE_ENCRYPTED) {
        action = KLBTN_DECRYPT;
    } else {
        /* Plainly loaded -> re-encrypt by recovering the encrypted form from
         * the file. That only works if the PPK actually HAS a passphrase; a
         * passphraseless key has nothing to re-encrypt to, and re-adding it
         * would fail ("agent refused"). */
        Filename *fn = filename_from_str(p);
        char *cmt = NULL;
        bool enc = ppk_encrypted_f(fn, &cmt);
        filename_free(fn);
        sfree(cmt);
        if (!enc) {
            sfree(p);
            return KLBTN_NONE;
        }
        action = KLBTN_REENCRYPT;
    }
    if (path_out)
        *path_out = p;
    else
        sfree(p);
    return action;
}

/*
 * KiTTY: does the button's TARGET action apply to this row, and if so what
 * file does it need? The button has ONE meaning (Decrypt or Re-encrypt, from
 * the focused row); clicking it settles every selected key to that state, it
 * does not flip each key on its own:
 *   - a Decrypt target acts only on a still-encrypted key (already-loaded
 *     keys are already there - skip);
 *   - a Re-encrypt target acts only on a loaded SSH-2 key (already-encrypted
 *     keys are already there - skip; SSH-1 cannot re-encrypt).
 * Returns 1 when it applies, with *path_out set to the key file when one is
 * needed (a Decrypt, or re-encrypting a plainly-loaded key).
 */
static int keylist_row_for_target(struct keylist_display_data *disp,
                                  int target, char **path_out)
{
    if (path_out)
        *path_out = NULL;
    if (!keylist_own_key(disp))
        return 0;

    if (target == KLBTN_DECRYPT) {
        if (disp->state != KEYSTATE_ENCRYPTED || disp->ssh_version != 2)
            return 0;
    } else if (target == KLBTN_REENCRYPT) {
        if (disp->state == KEYSTATE_ENCRYPTED)
            return 0;                       /* already encrypted */
        if (disp->state == KEYSTATE_REENCRYPTABLE)
            return 1;                       /* has its own fallback; no file */
        if (disp->ssh_version != 2)
            return 0;                       /* SSH-1 can't re-encrypt */
    } else {
        return 0;
    }

    /* Both remaining cases need the key's file on disk. */
    char *p = kageant_file_of_blob(ptrlen_from_strbuf(disp->blob));
    if (!p || GetFileAttributesA(p) == INVALID_FILE_ATTRIBUTES) {
        sfree(p);
        return 0;
    }
    if (target == KLBTN_REENCRYPT) {
        /* Plainly loaded: re-encryptable only if the PPK has a passphrase
         * (see keylist_action_for). */
        Filename *fn = filename_from_str(p);
        char *cmt = NULL;
        bool enc = ppk_encrypted_f(fn, &cmt);
        filename_free(fn);
        sfree(cmt);
        if (!enc) {
            sfree(p);
            return 0;
        }
    }
    if (path_out)
        *path_out = p;
    else
        sfree(p);
    return 1;
}

/*
 * KiTTY: what the single action button means for the CURRENT selection.
 *
 * The focused row sets the direction when it can act - so the row you land on
 * decides Decrypt vs Re-encrypt. But if the focused row offers nothing (a
 * passphraseless key, SSH-1, a key with no file), the button must not grey
 * while OTHER selected keys are perfectly actionable - which happened when the
 * non-actionable key just happened to be the last one marked. In that case
 * fall back to the first selected key that can act, so the button stays live
 * and consistent regardless of marking order.
 */
static int keylist_button_target(HWND hlist)
{
    int focus = ListView_GetNextItem(hlist, -1, LVNI_FOCUSED | LVNI_SELECTED);
    if (focus >= 0) {
        int a = keylist_action_for(keylist_row_data(hlist, focus), NULL);
        if (a != KLBTN_NONE)
            return a;
    }
    int row = -1;
    while ((row = ListView_GetNextItem(hlist, row, LVNI_SELECTED)) >= 0) {
        int a = keylist_action_for(keylist_row_data(hlist, row), NULL);
        if (a != KLBTN_NONE)
            return a;
    }
    return KLBTN_NONE;
}

/* Retext + enable the action button from the current selection. */
/* KiTTY: the confirm mode is shown in two places - the key list's radios and
 * the tray item's tick - and either can change it. Each change syncs the
 * other, so an open key list does not keep showing the old answer. */
/* KiTTY: a key-use tint appeared or changed - repaint the list and keep a
 * timer running while any tint is live, so the row clears itself. */
#define KEYLIST_FLASH_TIMER 0x4B46
void kageant_keylist_flash_changed(void)
{
    if (!keylist)
        return;
    InvalidateRect(GetDlgItem(keylist, IDC_KEYLIST_LISTBOX), NULL, FALSE);
    SetTimer(keylist, KEYLIST_FLASH_TIMER, 150, NULL);
}

/* KiTTY: a policy key holds the setting of that registry name (a DWORD,
 * kitty_globalsettings.h): its tray item and key-list radios are greyed,
 * a click on them changes nothing. */
static bool ka_policy_holds(const char *regname)
{
    return kitty_settings_policy_source(regname, 1) != KS_SOURCE_NONE;
}

static void keylist_sync_confirm_radios(void)
{
    int m;
    if (!keylist)
        return;
    m = kageant_confirm_mode();
    CheckRadioButton(keylist, IDC_KEYLIST_CONFIRM_YES, IDC_KEYLIST_CONFIRM_NO,
                     m == KAGEANT_CONFIRM_YES ? IDC_KEYLIST_CONFIRM_YES :
                     m == KAGEANT_CONFIRM_NO  ? IDC_KEYLIST_CONFIRM_NO  :
                                                IDC_KEYLIST_CONFIRM_AUTO);
    {
        BOOL live = !ka_policy_holds("ConfirmKeyUse");
        EnableWindow(GetDlgItem(keylist, IDC_KEYLIST_CONFIRM_LABEL), live);
        EnableWindow(GetDlgItem(keylist, IDC_KEYLIST_CONFIRM_YES), live);
        EnableWindow(GetDlgItem(keylist, IDC_KEYLIST_CONFIRM_AUTO), live);
        EnableWindow(GetDlgItem(keylist, IDC_KEYLIST_CONFIRM_NO), live);
    }
}

static void tray_sync_confirm_check(void)
{
    if (systray_menu)
        CheckMenuItem(systray_menu, IDM_CONFIRM_KEYUSE,
                      MF_BYCOMMAND |
                      (kageant_confirm_get() ? MF_CHECKED : MF_UNCHECKED));
}

static void keylist_refresh_actionbtn(HWND dlg)
{
    HWND hlist = GetDlgItem(dlg, IDC_KEYLIST_LISTBOX);
    int mode = keylist_button_target(hlist);
    HWND btn = GetDlgItem(dlg, IDC_KEYLIST_REENCRYPT);
    SetWindowText(btn, mode == KLBTN_DECRYPT ? KT_KAKEYS_BTN_DECRYPT : KT_KAKEYS_BTN_REENCRYPT);
    EnableWindow(btn, mode != KLBTN_NONE);
}

/*
 * Update the visible key list.
 */
/*
 * KiTTY: the validity of the agent's certificates. A certificate that
 * expires within 14 days gets an amber notice (12 s), an expired or a not
 * yet valid one a red notice that stays until it is clicked - servers that
 * trust the CA refuse it. Each certificate gets each of the three once per
 * run. Every one goes into the agent log (event 141 certificate); the
 * expired and the not yet valid one are warnings, in the Windows Event Log
 * too when the agent log writes there. Checked shortly after every change
 * of the keys (the start's startup keys among them), once a day and after
 * a resume from sleep. Several notices at once come one after another.
 */
struct kageant_certnote {
    char *title, *text;
    COLORREF accent;
    int seconds;
};
static struct kageant_certnote *certnotes;
static size_t ncertnotes, certnotesize;
static bool certnote_showing;
static char **cert_seen;            /* "<state> <certificate fingerprint>" */
static size_t ncert_seen, cert_seensize;
static bool cert_checking;          /* the check refreshes the key list */

static void kageant_certnote_next(void);
/* The notice window runs this while it is still the current one: the next
 * notice comes from a timer, on a stack of its own. */
static void kageant_certnote_closed(void *ctx, int clicked)
{
    (void)ctx;
    (void)clicked;
    certnote_showing = false;
    if (ncertnotes && traywindow)
        SetTimer(traywindow, TID_CERT_NOTE, 300, NULL);
}

static char certnote_ctx;            /* our notices' on_close context */
static void kageant_certnote_next(void)
{
    struct kageant_certnote n;
    /* a notice of ours parked by another one and then ended by a later
     * sticky notice never ran its on_close: not on screen means done */
    if (certnote_showing && !kitty_notice_showing(&certnote_ctx) &&
        !kitty_notice_parked(&certnote_ctx))
        certnote_showing = false;
    if (certnote_showing || !ncertnotes || !traywindow)
        return;
    n = certnotes[0];
    memmove(certnotes, certnotes + 1, (ncertnotes - 1) * sizeof(*certnotes));
    ncertnotes--;
    certnote_showing = true;
    kitty_notice_show_ex(n.title, n.text, n.accent, n.seconds, traywindow,
                         KAGEANT_WM_NOTICE_CLICK, kageant_certnote_closed,
                         &certnote_ctx);
    sfree(n.title);
    sfree(n.text);
}

/* a time of a certificate as the agent log writes it: UTC */
static void kageant_cert_utc(strbuf *sb, uint64_t t)
{
    time_t tt = (time_t)t;
    struct tm *g = gmtime(&tt);
    char buf[32];
    if (g && strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", g))
        put_dataz(sb, buf);
    else
        put_fmt(sb, "%llu", (unsigned long long)t);
}

/* event 141's valid field */
static char *kageant_cert_valid_field(const kcert_info *ci)
{
    strbuf *sb = strbuf_new();
    bool from = ci->valid_after != 0, until = ci->valid_before != UINT64_MAX;
    if (from && until) {
        kageant_cert_utc(sb, ci->valid_after);
        put_dataz(sb, " to ");
        kageant_cert_utc(sb, ci->valid_before);
    } else if (from) {
        put_dataz(sb, "from ");
        kageant_cert_utc(sb, ci->valid_after);
    } else if (until) {
        put_dataz(sb, "until ");
        kageant_cert_utc(sb, ci->valid_before);
    } else {
        put_dataz(sb, "always");
    }
    return strbuf_to_str(sb);
}

static void kageant_cert_check_cb(void *vctx, char **fingerprints,
                                  const char *comment, uint32_t ext_flags,
                                  struct pageant_pubkey *key)
{
    kcert_info ci;
    int days, st, kind;
    char *cfp, *seen, *rfp, *valid, *date;
    const char *who, *res;
    struct kageant_certnote n;
    size_t i;
    (void)vctx;
    (void)ext_flags;
    if (key->ssh_version != 2)
        return;
    memset(&ci, 0, sizeof(ci));
    if (!kcert_info_get(ptrlen_from_strbuf(key->blob), &ci))
        return;
    st = kcert_state(&ci, (uint64_t)time(NULL), kageant_tzoff(), &days);
    kind = (st == KCERT_EXPIRING || st == KCERT_EXPIRES_TODAY) ? 1 :
           st == KCERT_EXPIRED ? 2 : st == KCERT_NOT_YET ? 3 : 0;
    if (!kind) {
        kcert_info_free(&ci);
        return;
    }
    /* the certificate's own hash: two certificates of one key are two */
    cfp = fingerprints[SSH_FPTYPE_SHA256_CERT] ?
        dupstr(fingerprints[SSH_FPTYPE_SHA256_CERT]) :
        ssh2_fingerprint_blob(ptrlen_from_strbuf(key->blob),
                              SSH_FPTYPE_SHA256_CERT);
    seen = dupprintf("%d %s", kind, cfp);
    sfree(cfp);
    for (i = 0; i < ncert_seen; i++)
        if (!strcmp(cert_seen[i], seen))
            break;
    if (i < ncert_seen) {
        sfree(seen);
        kcert_info_free(&ci);
        return;
    }
    sgrowarray(cert_seen, cert_seensize, ncert_seen);
    cert_seen[ncert_seen++] = seen;

    res = kind == 1 ? "expiring" : kind == 2 ? "expired" : "not-yet-valid";
    rfp = kageant_record_fp_of_blob(ptrlen_from_strbuf(key->blob));
    valid = kageant_cert_valid_field(&ci);
    kitty_audit("certificate", "fp", rfp, "comment", comment ? comment : "",
                "result", res, "valid", valid, (const char *)NULL);
    sfree(valid);
    sfree(rfp);

    who = comment && *comment ? comment : KT_KA_UNNAMED_KEY;
    date = kageant_cert_date(kind == 3 ? ci.valid_after : ci.valid_before,
                             NULL);
    if (kind == 1) {
        n.title = dupstr(KT_KACERT_NOTICE_SOON);
        n.text = st == KCERT_EXPIRES_TODAY ?
                     dupprintf(KT_KACERT_NOTICE_TODAY_FMT, who, date) :
                 days == 1 ?
                     dupprintf(KT_KACERT_NOTICE_SOON_1DAY_FMT, who, date) :
                     dupprintf(KT_KACERT_NOTICE_SOON_FMT, who, date, days);
        n.accent = KAGEANT_NOTICE_WARN;
        n.seconds = kageant_notice_seconds(12);
    } else {
        n.title = dupstr(kind == 2 ? KT_KACERT_NOTICE_EXPIRED
                                   : KT_KACERT_NOTICE_NOT_YET);
        n.text = dupprintf(kind == 2 ? KT_KACERT_NOTICE_EXPIRED_FMT
                                     : KT_KACERT_NOTICE_NOT_YET_FMT,
                           who, date);
        n.accent = KAGEANT_NOTICE_ERR;
        n.seconds = KITTY_NOTICE_STICKY;
    }
    sfree(date);
    kageant_trace_notice(n.title, n.text);
    sgrowarray(certnotes, certnotesize, ncertnotes);
    certnotes[ncertnotes++] = n;
    kcert_info_free(&ci);
}

/* Check now: the notices, and the key list's Certificate column (its days
 * and its colours change with the date). */
static void kageant_cert_check(void)
{
    char *errmsg = NULL;
    pageant_enum_keys(kageant_cert_check_cb, NULL, &errmsg);
    sfree(errmsg);
    kageant_certnote_next();
    if (keylist) {
        cert_checking = true;
        keylist_update();
        cert_checking = false;
    }
}

/* Check in a moment: a burst of key changes (the startup keys, ssh-add
 * of a key and its certificate) makes one check. */
static void kageant_cert_check_soon(void)
{
    if (traywindow && !cert_checking)
        SetTimer(traywindow, TID_CERT_CHECK, 1500, NULL);
}

/* KiTTY: the key list's title carries the agent's state - this is the
 * process holding the keys, so portable/restricted get answered here. It
 * carries (LOCKED) while the agent lock holds, as the terminal window marks
 * its own states. The lock hook (kageant_lock_changed) sets it again at each change,
 * from the tray, from a program (ssh-add -x / -X) or from Windows locking.
 * Suffixes composed in kitty/kitty_title.c - one place. */
static void keylist_set_title(HWND hwnd)
{
    char *base = dupcat(KT_CAP_KA_KEY_LIST,
                        pageant_lock_flags() ? KT_KA_TITLE_LOCKED : "");
    char *t = kitty_title_compose(base, kitty_inifile_portable(),
                                  restricted_acl(), false);
    SetWindowText(hwnd, t);
    sfree(t);
    sfree(base);
}

/* ---- KiTTY: the forwarded keys in the Key List ---- */

static int keylist_row_of_blob(HWND hlist, ptrlen blob);
static void keylist_fit_last_column(HWND hlist);

static int keylist_fwd_targets(void)
{
    return kageant_fwd_active_hook ? kageant_fwd_active_hook() : 0;
}

/* a forwarded key's Held by: the program and the pipe or the window, a
 * target without an answer marked */
static char *keylist_fwd_heldby(const struct kageant_fwd_view *v, int t)
{
    const char *prog = v->program[t];
    const char *base = prog ? strrchr(prog, '\\') : NULL;
    char *s = dupprintf(KT_KAKEYS_HELDBY_FMT,
                        prog ? (base ? base + 1 : prog) : KT_KAF_HELD_UNKNOWN,
                        strcmp(v->target[t], KAGEANT_FWD_WINDOW) ?
                        v->target[t] : KT_KAF_WINDOW_ROW);
    if (v->state[t] == KFWD_VIEW_NOANSWER) {
        char *n = dupprintf("%s %s", s, KT_KAKEYS_FWD_NOANSWER);
        sfree(s);
        s = n;
    }
    return s;
}

/* A new view: a target without an answer keeps its rows of the last view,
 * the keys in target order. */
static void keylist_fwd_merge(struct kageant_fwd_view *v)
{
    struct kageant_fwd_view *o = keylist_fwd;
    struct kageant_fwd_vkey *keys = NULL;
    size_t ksize = 0, n = 0;
    for (int t = 0; t < v->ntargets; t++) {
        for (int k = 0; k < v->nkeys; k++)
            if (v->keys[k].target == t) {
                sgrowarray(keys, ksize, n);
                keys[n++] = v->keys[k];
            }
        if (v->state[t] != KFWD_VIEW_NOANSWER || !o)
            continue;
        for (int ot = 0; ot < o->ntargets; ot++) {
            if (strcmp(o->target[ot], v->target[t]))
                continue;
            for (int k = 0; k < o->nkeys; k++) {
                bool have = false;
                if (o->keys[k].target != ot)
                    continue;
                for (size_t j = 0; j < n && !have; j++)
                    have = ptrlen_eq_ptrlen(
                        ptrlen_from_strbuf(keys[j].blob),
                        ptrlen_from_strbuf(o->keys[k].blob));
                if (have)
                    continue;
                sgrowarray(keys, ksize, n);
                keys[n].blob = strbuf_dup(ptrlen_from_strbuf(o->keys[k].blob));
                keys[n].comment = dupstr(o->keys[k].comment);
                keys[n].target = t;
                n++;
            }
            break;
        }
    }
    sfree(v->keys);
    v->keys = keys;
    v->nkeys = (int)n;
    v->keysize = ksize;
}

static void keylist_fwd_done(struct kageant_fwd_view *v, void *ctx)
{
    (void)ctx;
    keylist_fwd_busy = false;
    keylist_fwd_merge(v);
    kageant_fwd_view_free(keylist_fwd);
    keylist_fwd = v;
    keylist_fwd_when = time(NULL);
    if (keylist)
        keylist_update();
}

/* a new view of the targets while the Key List is open. None while one
 * runs or the agent is locked (kageant_fwd_view_start). */
static void keylist_fwd_query(void)
{
    if (keylist_fwd_busy || !keylist)
        return;
    if (kageant_fwd_view_start(keylist_fwd_done, NULL))
        keylist_fwd_busy = true;
}

/* kitty_pageant.h: a forwarded signature, OK on the Forwarding page */
void kageant_keylist_fwd_refresh(void)
{
    if (!keylist)
        return;
    keylist_update();
    keylist_fwd_query();
}

/* the Held by column in while a target is set, out without one (the cache
 * then goes too). The last column takes the width left over. */
static void keylist_fwd_column(HWND hlist)
{
    bool want = keylist_fwd_targets() > 0;
    if (!want && keylist_fwd) {
        kageant_fwd_view_free(keylist_fwd);
        keylist_fwd = NULL;
    }
    if (want == keylist_fwd_col)
        return;
    if (want) {
        LVCOLUMN lvc;
        memset(&lvc, 0, sizeof(lvc));
        lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
        lvc.pszText = (char *)KT_KAKEYS_COL_HELDBY;
        lvc.cx = 60;
        lvc.fmt = LVCFMT_LEFT;
        ListView_InsertColumn(hlist, KL_COL_HELDBY, &lvc);
        /* Comment was the last column: it held the width left over. Back
         * to its stored width, at most the room that leaves Held by its
         * heading. */
        if (keylist_cols_kept) {
            RECT rc;
            int others = 0, room, hb;
            GetClientRect(hlist, &rc);
            for (int i = 0; i < KL_COL_COMMENT; i++)
                others += ListView_GetColumnWidth(hlist, i);
            hb = ListView_GetStringWidth(hlist, KT_KAKEYS_COL_HELDBY) + 24;
            room = rc.right - GetSystemMetrics(SM_CXVSCROLL) - others - hb;
            int cw = keylist_comment_kept > 0 ? keylist_comment_kept :
                ListView_GetColumnWidth(hlist, KL_COL_COMMENT);
            if (cw > room)
                cw = room;
            if (cw < 60)
                cw = 60;
            ListView_SetColumnWidth(hlist, KL_COL_COMMENT, cw);
        }
    } else {
        ListView_DeleteColumn(hlist, KL_COL_HELDBY);
    }
    keylist_fwd_col = want;
    keylist_fit_last_column(hlist);
}

/* one row per forwarded key kageant does not hold itself, after its own */
static void keylist_fwd_rows(HWND hlist, struct keylist_update_ctx *ctx)
{
    for (int k = 0; k < keylist_fwd->nkeys; k++) {
        const struct kageant_fwd_vkey *vk = &keylist_fwd->keys[k];
        ptrlen blob = ptrlen_from_strbuf(vk->blob);
        if (keylist_row_of_blob(hlist, blob) >= 0)
            continue;                           /* kageant's own row */
        char **fps = ssh2_all_fingerprints_for_blob(blob);
        ptrlen fpw = ptrlen_from_asciz(fps[ssh2_pick_fingerprint(fps, fptype)]);
        const ssh_keyalg *alg = pubkey_blob_to_alg(blob);
        struct keylist_display_data *disp = snew(struct keylist_display_data);
        memset(disp, 0, sizeof(*disp));
        disp->alg = strbuf_new();
        disp->bits = strbuf_new();
        disp->hash = strbuf_new();
        disp->comment = strbuf_new();
        disp->info = strbuf_new();
        disp->expires = strbuf_new();
        disp->blob = strbuf_dup(blob);
        disp->base = strbuf_dup(blob);
        ptrlen typew = ptrlen_get_word(&fpw, " ");
        if (alg) {
            char *desc = ssh_keyalg_desc(alg);
            put_dataz(disp->alg, desc);
            sfree(desc);
        } else {
            put_datapl(disp->alg, typew);
        }
        ptrlen bitsw = ptrlen_get_word(&fpw, " ");
        if (alg && ssh_keyalg_variable_size(alg))
            put_datapl(disp->bits, bitsw);
        put_datapl(disp->hash, ptrlen_get_word(&fpw, " "));
        put_dataz(disp->comment, vk->comment);
        /* every fingerprint form: the key-use tint finds the row */
        for (size_t t = 0; t < SSH_N_FPTYPES; t++) {
            disp->fp_full[t] = fps[t] ? dupstr(fps[t]) : NULL;
            if (fps[t]) {
                sgrowarray(disp->fps, disp->fpsize, disp->nfps);
                disp->fps[disp->nfps++] = dupstr(fps[t]);
            }
        }
        ssh2_free_all_fingerprints(fps);
        /* a certificate the target holds: for Key details (the list's
         * Certificate cell stays empty for a forwarded key) */
        {
            kcert_info ci;
            memset(&ci, 0, sizeof(ci));
            if (kcert_info_get(blob, &ci)) {
                sgrowarray(disp->certs, disp->certsize, disp->ncerts);
                disp->certs[disp->ncerts++] = ci;
            }
        }
        disp->ssh_version = 2;
        disp->state = KEYSTATE_LOADED;
        disp->forwarded = 1;
        disp->heldby = keylist_fwd_heldby(keylist_fwd, vk->target);
        keylist_insert_row(hlist, ctx->index++, disp);
        ctx->enable_remove_controls = true;   /* it goes at the target */
    }
}

/* Remove on a forwarded row: the record when the target removed it, then
 * the targets queried again */
struct keylist_fwd_rm {
    char *fp, *comment;
};

static void keylist_fwd_removed(int ok, void *vctx)
{
    struct keylist_fwd_rm *rm = (struct keylist_fwd_rm *)vctx;
    if (ok)
        kageant_audit_use("remove", rm->fp, rm->comment, "done", "gui", 0);
    sfree(rm->fp);
    sfree(rm->comment);
    sfree(rm);
    kageant_keylist_fwd_refresh();
}

/* 1 started, 0 not (the agent locked, no target) */
static int keylist_fwd_remove(const struct keylist_display_data *disp)
{
    struct keylist_fwd_rm *rm = snew(struct keylist_fwd_rm);
    ptrlen blob = ptrlen_from_strbuf(disp->blob);
    rm->fp = kageant_record_fp_of_blob(blob);
    rm->comment = dupstr(disp->comment->s);
    if (kageant_fwd_remove_start(blob, rm->fp, keylist_fwd_removed, rm))
        return 1;
    sfree(rm->fp);
    sfree(rm->comment);
    sfree(rm);
    return 0;
}

/* the line under the list: the forwarded keys' time, the settings file of
 * kitty.ini mode */
static void keylist_fwd_line_text(void)
{
    const char *ini = kageant_ini_status();
    char *asof = NULL, *inimsg = NULL, *msg;
    if (!keylist || (!ini && !keylist_fwd_line))
        return;
    if (keylist_fwd_col && keylist_fwd) {
        struct tm *tm = localtime(&keylist_fwd_when);
        char hms[16];
        snprintf(hms, sizeof(hms), "%02d:%02d:%02d",
                 tm ? tm->tm_hour : 0, tm ? tm->tm_min : 0,
                 tm ? tm->tm_sec : 0);
        asof = dupprintf(KT_KAKEYS_FWD_ASOF_FMT, hms);
    }
    if (ini)
        inimsg = dupprintf(KT_KAKEYS_INI_STATUS_FMT, ini);
    msg = asof && inimsg ? dupprintf("%s  %s", asof, inimsg) :
          dupstr(asof ? asof : inimsg ? inimsg : "");
    SetDlgItemText(keylist, IDC_KEYLIST_INISTATUS, msg);
    sfree(msg);
    sfree(asof);
    sfree(inimsg);
}

void keylist_update(void)
{
    /* KiTTY: a key came or went - its certificates' validity */
    kageant_cert_check_soon();
    if (!keylist)
        return;

    HWND hlist = GetDlgItem(keylist, IDC_KEYLIST_LISTBOX);
    keylist_fwd_column(hlist);

    /*
     * KiTTY: this is called at any time - device events and the agent both
     * trigger it while the window is open - so the rebuild must not lose the
     * user's place. Remember which keys were selected (and which had focus)
     * BY BLOB and re-select them afterwards; a row index would name a
     * different key once the list has changed.
     */
    int nsel = 0;
    strbuf **selblobs;
    strbuf *focusblob = NULL;
    {
        int nitems = ListView_GetItemCount(hlist);
        selblobs = snewn(nitems ? nitems : 1, strbuf *);
        for (int i = 0; i < nitems; i++) {
            UINT st = ListView_GetItemState(hlist, i,
                                            LVIS_SELECTED | LVIS_FOCUSED);
            if (!st)
                continue;
            struct keylist_display_data *disp = keylist_row_data(hlist, i);
            /* Pending rows have no blob; an empty blob would cross-match
             * every other pending row after the rebuild, so skip them. */
            if (!disp || !disp->blob->len)
                continue;
            /* the row's base key: the row stays the same when a
             * certificate or the plain key comes or goes */
            if (st & LVIS_SELECTED)
                selblobs[nsel++] = strbuf_dup(ptrlen_from_strbuf(disp->base));
            if (st & LVIS_FOCUSED)
                focusblob = strbuf_dup(ptrlen_from_strbuf(disp->base));
        }
    }

    SendMessage(hlist, WM_SETREDRAW, false, 0);
    keylist_rebuilding = true;   /* LVN_ITEMCHANGED must not read freed rows */

    keylist_free_display_data(hlist);
    ListView_DeleteAllItems(hlist);

    char *errmsg;
    struct keylist_update_ctx ctx[1];
    ctx->hlist = hlist;
    ctx->index = 0;
    ctx->enable_remove_controls = false;
    ctx->enable_reencrypt_controls = false;
    ctx->items = NULL;
    ctx->nitems = ctx->itemsize = 0;
    int status = pageant_enum_keys(keylist_update_callback, ctx, &errmsg);
    assert(status == PAGEANT_ACTION_OK);
    assert(!errmsg);
    keylist_insert_groups(ctx);
    sfree(ctx->items);
    /* KiTTY: the forwarded keys after kageant's own, in the offer order */
    if (keylist_fwd_col && keylist_fwd)
        keylist_fwd_rows(hlist, ctx);

    /*
     * KiTTY: append the startup entries that are NOT in the agent - file
     * absent (missing), present but unloadable (failed), not the key recorded
     * (mismatch) or with no fingerprint on record (unverified) - so "N keys
     * could not be loaded" is answerable, and a dead entry can be Removed, without
     * digging in the registry or the ini. Toggleable, on by default.
     */
    if (keylist_show_unavail) {
        int np = kageant_pending_count();
        for (int i = 0; i < np; i++) {
            const char *path, *fp;
            int enc, failed;
            if (!kageant_pending_get(i, &path, &enc, &fp, &failed))
                continue;
            struct keylist_display_data *disp =
                snew(struct keylist_display_data);
            memset(disp, 0, sizeof(*disp));
            disp->base = strbuf_new();   /* no key in the agent */
            disp->alg = strbuf_new();
            put_dataz(disp->alg, KT_KAKEYS_ALG_NOT_LOADED);
            disp->bits = strbuf_new();
            disp->hash = strbuf_new();
            if (fp && *fp)
                put_dataz(disp->hash, fp);
            disp->comment = strbuf_new();
            disp->info = strbuf_new();
            /* KiTTY: a mismatch outranks the other two - the file IS there and
             * IS readable, it is simply not the key we recorded, and that is
             * the one the user has to act on. */
            int mism = kageant_pending_mismatch(i);
            /* "unverified" the same way: present, but nothing on record to
             * check it by - only Accept resolves it, so it outranks the rest. */
            int unv = kageant_pending_unverified(i);
            /* "mismatch", not "changed!": the notices send the user here to
             * look for that word. Not "fingerprint mismatch" - the State
             * column is 66du and would show "fingerpri...", which says
             * nothing. The details dialog carries the full sentence. */
            put_dataz(disp->info, mism ? KT_KAKEYS_STATE_MISMATCH :
                      unv ? KT_KAKEYS_STATE_UNVERIFIED :
                      failed ? KT_KAKEYS_STATE_FAILED : KT_KAKEYS_STATE_MISSING);
            disp->expires = strbuf_new();  /* not in the agent: no lifetime */
            disp->blob = strbuf_new();
            disp->state = mism ? KEYSTATE_MISMATCH :
                          unv ? KEYSTATE_UNVERIFIED :
                          failed ? KEYSTATE_FAILED : KEYSTATE_MISSING;
            for (size_t t = 0; t < SSH_N_FPTYPES; t++)
                disp->fp_full[t] = NULL;
            disp->confirm = 0;
            disp->pending = 1;
            disp->restricted = 0;
            disp->pendpath = dupstr(path);
            disp->prot = kageant_file_protection(path);
            disp->ssh_version = 0;

            /* The path is the only name these entries have - it goes in the
             * comment column, where the eye looks for "which key is this"
             * (keylist_insert_row). */
            keylist_insert_row(hlist, ctx->index++, disp);
            /* Removing a dead entry is the point of showing them. */
            ctx->enable_remove_controls = true;
        }
    }

    /* Re-select what was selected before the rebuild. */
    if (nsel || focusblob) {
        int nitems = ListView_GetItemCount(hlist);
        for (int i = 0; i < nitems; i++) {
            struct keylist_display_data *disp = keylist_row_data(hlist, i);
            if (!disp || !disp->base->len)
                continue;
            ptrlen blob = ptrlen_from_strbuf(disp->base);
            UINT st = 0;
            for (int j = 0; j < nsel; j++) {
                if (ptrlen_eq_ptrlen(blob, ptrlen_from_strbuf(selblobs[j]))) {
                    st |= LVIS_SELECTED;
                    break;
                }
            }
            if (focusblob &&
                ptrlen_eq_ptrlen(blob, ptrlen_from_strbuf(focusblob)))
                st |= LVIS_FOCUSED;
            if (st)
                ListView_SetItemState(hlist, i, st, st);
        }
    }
    for (int j = 0; j < nsel; j++)
        strbuf_free(selblobs[j]);
    sfree(selblobs);
    if (focusblob)
        strbuf_free(focusblob);

    keylist_rebuilding = false;

    SendMessage(hlist, WM_SETREDRAW, true, 0);
    InvalidateRect(hlist, NULL, false);

    EnableWindow(GetDlgItem(keylist, IDC_KEYLIST_REMOVE),
                 ctx->enable_remove_controls);
    /* KiTTY: the Re-encrypt slot is now a state-sensitive Decrypt/Re-encrypt
     * button; its label and enabled state come from the selected key. */
    keylist_refresh_actionbtn(keylist);
    /* KiTTY: "Retry unavailable keys" only means something while a key is waiting for
     * its file. Rebuilt here because the pending list is exactly what this
     * refresh has just read. */
    EnableWindow(GetDlgItem(keylist, IDC_KEYLIST_RETRY),
                 kageant_pending_count() > 0);
    keylist_fwd_line_text();
}

/*
 * KiTTY: a key file added in an old or weakly protected PPK format, for a key
 * loaded at start and for one added by hand alike; once per file per
 * process. Both go into the agent's log (ev="keyfile-warning", the path and
 * warning="old-format" or "weak-protection"). An encrypted version 2 file
 * protects its passphrase with a weak derivation (SHA-1; version 3,
 * kittygen's default, uses Argon2): also a notice, not a box - it is advice,
 * not an error. The old version 1 format has its own notice or box
 * (old_keyfile_warning above).
 */
static void kageant_keyfile_format_report(const Filename *filename)
{
    static char *seen[32];
    static int nseen = 0;
    const char *path = filename_to_str(filename);
    unsigned ver = 0;
    bool enc = false;
    bool weak;
    char *text;
    int i;

    if (!ppk_format_f(filename, &ver, &enc) || !(ver == 1 || (ver == 2 && enc)))
        return;
    for (i = 0; i < nseen; i++)
        if (!strcmp(seen[i], path))
            return;
    if (nseen < (int)lenof(seen))
        seen[nseen++] = dupstr(path);
    weak = ver == 2;
    kitty_audit("keyfile-warning", "path", path,
                "warning", weak ? "weak-protection" : "old-format",
                (const char *)NULL);
    if (!weak || !traywindow)
        return;
    text = dupprintf(KT_KEYFILE_WEAK_FMT, path);
    kitty_notice_show(KT_KA_NOTICE_WEAK_KEYFILE, text, KAGEANT_NOTICE_WARN,
                      kageant_notice_seconds(12), traywindow,
                      KAGEANT_WM_NOTICE_CLICK);
    sfree(text);
}

/* KiTTY: the last win_add_keyfile ended in its error report (the command
 * line's -h and exit code read it) */
static bool kageant_cli_add_failed = false;

/* KiTTY: the user's own add (Add Key, drag and drop: hello_add_offer_armed)
 * loaded a key with destination rules in the rule store - a notice with
 * them. Not for startup keys, the command line or Accept: the Key List
 * marks such a key "restricted", and the command line reports them. */
static void kageant_gui_add_hint(const Filename *fn)
{
    strbuf *blob = strbuf_new();
    char *comment = NULL, *fp, *hint;
    const char *error = NULL;
    if (ppk_loadpub_f(fn, NULL, BinarySink_UPCAST(blob), &comment, &error)) {
        fp = kar_key_fp(ptrlen_from_strbuf(blob));
        hint = kageant_rules_apply_hint(fp, comment);
        kageant_rules_hint_notice(KT_KA_NOTICE_RULES_APPLY, hint);
        sfree(hint);
        sfree(fp);
    }
    sfree(comment);
    strbuf_free(blob);
}

void win_add_keyfile(Filename *filename, bool encrypted)
{
    char *err;
    int ret;

    /*
     * KiTTY: arm the backstop that scrubs cached passphrases (WM_TIMER,
     * TID_PASSPHRASE_CACHE). Re-armed on every add, so a run of adds keeps
     * pushing it out and an add that is abandoned half-way still ends with the
     * cache cleared instead of held until kageant exits.
     */
    if (traywindow) {
        int secs = kageant_passphrase_ttl();
        if (secs > 0)
            SetTimer(traywindow, TID_PASSPHRASE_CACHE, secs * 1000, NULL);
    }

    /*
     * KiTTY: the add-key moment, decided BEFORE anything is loaded. For the
     * user's own Add Key / drag-drop of a passphraseless, unprotected file,
     * offer Windows Hello protection: Yes writes the protected copy and
     * THAT is what gets added; a protection that was chosen and then
     * fails or is cancelled adds nothing at all (and says so); No loads
     * the file as it is. Never during the startup load, never for IPC.
     * A security key's PPK file holds the key handle: offered as any
     * PPK file. A security key's OpenSSH file: no offer, the protected
     * copy needs a PPK file.
     */
    if (hello_add_offer_armed && !kageant_startup_loading() &&
        (key_type(filename) == SSH_KEYTYPE_SSH2 ||
         !pageant_keyfile_is_sk(filename))) {
        const char *p = filename_to_str(filename);
        char *cmt = NULL;
        bool has_pass = ppk_encrypted_f(filename, &cmt);
        sfree(cmt);
        if (!has_pass && !kageant_hello_has_sidecar(p) &&
            kageant_offerable()) {
            char *np = NULL;
            int r = kageant_hello_add_offer(p, &np);
            if (r > 0) {
                Filename *nf = filename_from_str(np);
                sfree(np);
                win_add_keyfile(nf, encrypted);   /* the protected copy */
                filename_free(nf);
                return;
            }
            if (r < 0)
                return;   /* "do not add": the key list shows the result */
        }
    }

    /*
     * Try loading the key without a passphrase. (Or rather, without a
     * _new_ passphrase; pageant_add_keyfile will take care of trying
     * all the passphrases we've already stored.)
     */
    ret = pageant_add_keyfile(filename, NULL, &err, encrypted);
    if (ret == PAGEANT_ACTION_OK) {
        kageant_track_if_agent(filename_to_str(filename), encrypted);   /* KiTTY startup-keys */
        kageant_keyfile_format_report(filename);
        if (hello_add_offer_armed)
            kageant_gui_add_hint(filename);
        goto done;
    } else if (ret == PAGEANT_ACTION_FAILURE) {
        goto error;
    }

    /*
     * KiTTY: a Hello-protected file answers through Windows Hello first.
     * A refused or cancelled prompt and a sidecar without a door for this
     * account both fall through to the typed prompt, where a recovery
     * passphrase, a recovery code or the printed secret opens it.
     */
    {
        const char *hp = filename_to_str(filename);
        if (kageant_hello_has_sidecar(hp)) {
            char *pass = NULL, *owners = NULL;
            int r = kageant_hello_unlock(hp, hello_owner_window(), &pass,
                                         &owners);
            kitty_audit("hello-unlock", "path", hp, "result",
                        r == KAGEANT_HELLO_OK ?
                            (kitty_hello_last_was_cached() ? "hello-cached"
                                                           : "hello") :
                        r == KAGEANT_HELLO_DENIED ? "denied" :
                        r == KAGEANT_HELLO_NODOOR ? "no-door-here" : "failed",
                        "detail", kitty_hello_last_detail(), (const char *)NULL);
            if (r == KAGEANT_HELLO_OK && !kitty_hello_last_was_cached() &&
                traywindow && kageant_hello_ttl() > 0)
                SetTimer(traywindow, TID_HELLO_CACHE,
                         (kageant_hello_ttl() + 2) * 1000, NULL);
            if (r == KAGEANT_HELLO_OK) {
                sfree(err);
                ret = pageant_add_keyfile(filename, pass, &err, false);
                burnstr(pass);
                if (ret == PAGEANT_ACTION_OK) {
                    kageant_track_if_agent(hp, encrypted);
                    kageant_keyfile_format_report(filename);
                    if (hello_add_offer_armed)
                        kageant_gui_add_hint(filename);
                    goto done;
                } else if (ret == PAGEANT_ACTION_FAILURE) {
                    goto error;
                }
                /* the sidecar no longer matches its file: typed prompt */
            } else if (r == KAGEANT_HELLO_DENIED) {
                /* Cancelled (or refused) Hello: the typed doors remain -
                 * recovery passphrase / printed secret - at the ordinary
                 * prompt below, which says so. */
                char *e2 = dupprintf(KT_KA_HELLO_CANCELLED_PROMPT_FMT, err);
                sfree(err);
                err = e2;
            } else if (r == KAGEANT_HELLO_NODOOR) {
                char *msg = dupprintf(
                    KT_KA_HELLO_ELSEWHERE_ADD_FMT,
                    hp, owners ? owners : KT_KA_UNKNOWN_OWNER);
                /* A modal here during the startup load would take the
                 * agent off the air (see the error path below): notice
                 * instead, box only for the user's own add. */
                if (kageant_startup_loading() && traywindow)
                    kitty_notice_show(KT_KA_NOTICE_HELLO_ELSEWHERE,
                                      msg, KAGEANT_NOTICE_WARN,
                                      kageant_notice_seconds(12), traywindow, 0);
                else
                    MessageBox(hello_owner_window(), msg,
                               KT_CAP_KA_HELLO_ELSEWHERE,
                               MB_ICONINFORMATION | MB_OK);
                sfree(msg);
            }
            sfree(owners);
        }
    }

    /*
     * OK, a passphrase is needed, and we've been given the key
     * comment to use in the passphrase prompt.
     */
    while (1) {
        INT_PTR dlgret;
        struct PassphraseProcStruct pps;
        pps.modal = true;
        pps.help_topic = NULL;         /* this dialog has no help button */
        pps.dlgid = NULL;
        pps.passphrase = NULL;
        pps.comment = err;
        pps.over = GetForegroundWindow();   /* KiTTY: centre over the active window */
        pps.hello_path = kageant_hello_has_sidecar(filename_to_str(filename)) ?
            dupstr(filename_to_str(filename)) : NULL;
        dlgret = DialogBoxParam(
            hinst, MAKEINTRESOURCE(IDD_LOAD_PASSPHRASE),
            NULL, PassphraseProc, (LPARAM) &pps);
        modal_passphrase_hwnd = NULL;

        if (!dlgret) {
            burnstr(pps.passphrase);
            sfree(pps.hello_path);
            goto done;                 /* operation cancelled */
        }

        sfree(err);

        assert(pps.passphrase != NULL);

        ret = pageant_add_keyfile(filename, pps.passphrase, &err, false);
        burnstr(pps.passphrase);
        sfree(pps.hello_path);

        if (ret == PAGEANT_ACTION_OK) {
            kageant_track_if_agent(filename_to_str(filename), encrypted);   /* KiTTY startup-keys */
            kageant_keyfile_format_report(filename);
            if (hello_add_offer_armed)
                kageant_gui_add_hint(filename);
            goto done;
        } else if (ret == PAGEANT_ACTION_FAILURE) {
            goto error;
        }
    }

  error:
    kageant_cli_add_failed = true;
    /*
     * KiTTY: say WHICH file. Upstream's message is the reason alone -
     * "Couldn't load this key (unable to open file)" - which is no help at all
     * when it appears at every start and the user has no idea which key it
     * means (cyd01/KiTTY#522). The path is right here and was simply not used.
     *
     * And when the attempt came from the startup list rather than from someone
     * choosing a file, offer to drop it: that is the case that repeats every
     * single start, and the entry is otherwise only reachable by hand-editing
     * kitty.ini or the registry.
     *
     * NOT under #ifdef MOD_PERSO: this file is built only into the pageant
     * target (packaged as kageant.exe), which does not define it - the build's
     * own coverage check refuses guarded code here, because it would silently
     * vanish. kitty/kitty_pageant.c is in that target's sources, so the
     * kageant_* calls below link.
     */
    {
        const char *path = filename_to_str(filename);
        /* Note there is no "quiet" case here. A key that reaches this point
         * EXISTS and would not load - a broken or wrong-format file - which is
         * something to tell the user about however they have configured
         * missing keys. [Agent] quietmissingkeys covers absent files, which are
         * expected on removable media, and nothing else. */
        if (kageant_startup_loading()) {
            /*
             * A NOTICE, not a message box.
             *
             * This fires while kageant is loading its own remembered keys -
             * nobody clicked anything - and a modal here stops the agent's
             * message loop, so the agent answers no requests at all until
             * somebody dismisses it. Measured: an ssh-add against
             * the pipe hung indefinitely while this box was up at startup, and
             * every ssh/git/scp call would have done the same. An informational
             * dialog must never be able to take the agent off the air.
             *
             * The offer it used to carry ("Remove it from that list?") is not
             * lost: the entry shows in the key list as a not-loaded row, and
             * Remove there drops it from the startup list - the same call this
             * box made. Clicking the notice opens that window.
             */
            char *msg = dupprintf(KT_KA_STARTUP_KEY_FAILED_FMT, err, path);
            if (traywindow)
                kitty_notice_show(KT_KA_NOTICE_STARTUP_KEY_FAILED,
                                  msg, KAGEANT_NOTICE_WARN,
                                  kageant_notice_seconds(12), traywindow,
                                  KAGEANT_WM_NOTICE_CLICK);
            sfree(msg);
        } else {
            char *msg = dupprintf("%s\n\n    %s", err, path);
            message_box(traywindow, msg, APPNAME,MB_ICONERROR | MB_OK, false,
                        HELPCTXID(errors_cantloadkey));
            sfree(msg);
        }
    }
  done:
    sfree(err);
    return;
}

/*
 * Prompt for a key file to add, and add it.
 */
static void prompt_add_keyfile(bool encrypted)
{
    if (!keypath)
        keypath = filereq_saved_dir_new();

    struct request_multi_file_return *rmf = request_multi_file(
        traywindow, "Select Private Key File", NULL, false,
        keypath, true, FILTER_KEY_FILES);

    if (rmf) {
        kitty_hello_batch_begin();   /* one Hello gesture covers the batch */
        for (size_t i = 0; i < rmf->nfilenames; i++) {
            hello_add_offer_armed = true;   /* the user's own add */
            win_add_keyfile(rmf->filenames[i], encrypted);
            hello_add_offer_armed = false;
            /* KiTTY: GUI adds never pass the IPC mutation hook, so they
             * get their own audit line, with the key the file holds. */
            {
                char *afp = kageant_record_fp_of_file(
                    filename_to_str(rmf->filenames[i]));
                kageant_audit_add(afp, NULL, "gui", 0,
                                  filename_to_str(rmf->filenames[i]));
                sfree(afp);
            }
        }
        kitty_hello_batch_end();
        request_multi_file_free(rmf);

        keylist_update();
        pageant_forget_passphrases();
    }
}

/*
 * KiTTY: resizable key-list window.
 *
 * Each control is anchored to the dialog edges: the list stretches both
 * ways, everything below it rides the bottom edge, and Re-encrypt/Remove
 * and the Close button also ride the right edge. Base positions are
 * captured once at the end of WM_INITDIALOG (after the ini-mode rows are
 * collapsed), and WM_SIZE places everything relative to them - so the
 * layout follows the template and does not need touching when a control
 * is added there.
 *
 * Geometry and column widths persist through the [Agent] settings layer
 * (keylistgeometry / keylistcolumns2) rather than the AuxWinPos registry
 * mechanism, so a portable install remembers them in kitty.ini instead of
 * not at all. A remembered position is clamped onto the nearest monitor's
 * work area, the same rule the terminal windows follow, so a monitor that
 * no longer exists cannot strand the window off-screen.
 */
/* The anchor machinery itself is shared - see kitty/kitty_anchor.{c,h}. */

static const struct kl_anchor keylist_anchors[] = {
    {IDC_KEYLIST_LISTBOX,
     KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDC_KEYDETAIL_PROTECT, KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYDETAIL_FORGET,  KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_FPTYPE_STATIC, KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_FPTYPE,        KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_SHOWUNAVAIL,   KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_ADDKEY,        KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_ADDKEY_ENC,    KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_MOVEUP,        KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_MOVEDOWN,      KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_REENCRYPT,     KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_REMOVE,        KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_INISTATUS,
     KL_ANCH_LEFT | KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_CONFIRM_LABEL, KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_CONFIRM_YES,   KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_CONFIRM_AUTO,  KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_CONFIRM_NO,    KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_HELP,          KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_NEWKEY,        KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_SETTINGS,      KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_STOPAGENT,     KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_ABOUT,         KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_RESUMECONFIRM, KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_RETRY,         KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDC_KEYLIST_AUDITLOG,      KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDOK,                      KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
};
static RECT keylist_baserects[lenof(keylist_anchors)];
static SIZE keylist_basesize;      /* client size the base rects refer to */
static SIZE keylist_minsize;       /* window minimum = the template's size */
static bool keylist_layout_ready = false;

#define KL_GEOM_REGVAL "KeyListGeometry"
/*
 * Column widths are stored in PIXELS, so they only mean anything for the font
 * that measured them. The move to Segoe UI 9 made every column too narrow at
 * once - a remembered layout that squeezed the list and put a horizontal
 * scroll bar under it.
 *
 * The name carries a 2 for that reason: the old value is simply not found,
 * the columns size themselves to the new font once, and the new widths are
 * stored under the new name. The old value is left where it is rather than
 * deleted - it costs nothing, and it is what a downgrade would read.
 */
#define KL_COLS_REGVAL "KeyListColumns2"

/*
 * Give the LAST column whatever width is left over.
 *
 * Without this the columns are sized to their content, a full SHA-256
 * fingerprint is wide, and the total overruns any window narrower than the
 * sum - so the list carried a horizontal scroll bar and the rightmost column
 * was cut off, at a width the user never chose.
 *
 * Room for a vertical scroll bar is subtracted whether or not one is there:
 * otherwise adding one row makes the list exactly too wide and a HORIZONTAL
 * bar appears in response, which is a horrible way to find out.
 */
static void keylist_fit_last_column(HWND hlist)
{
    RECT rc;
    int i, used, avail, client, want, guard, ncols;

    if (!hlist)
        return;
    /* ten columns, eleven with Held by (keylist_fwd_column) */
    ncols = Header_GetItemCount(ListView_GetHeader(hlist));
    if (ncols < 2)
        return;
    GetClientRect(hlist, &rc);
    client = rc.right - rc.left;
    if (client <= 0)
        return;

    /* What the comment column should get before anything else is considered
     * to have a fair share: a quarter of the list, and never less than about
     * ten characters' worth. Derived from the font, not a pixel constant -
     * the last one of those was wrong at every scaling factor. */
    want = client / 4;
    {
        HDC dc = GetDC(hlist);
        HFONT f = (HFONT)SendMessage(hlist, WM_GETFONT, 0, 0);
        HFONT of = (dc && f) ? (HFONT)SelectObject(dc, f) : NULL;
        TEXTMETRIC tm;
        if (dc && GetTextMetrics(dc, &tm) && want < tm.tmAveCharWidth * 12)
            want = tm.tmAveCharWidth * 12;
        if (of) SelectObject(dc, of);
        if (dc) ReleaseDC(hlist, dc);
    }

    /*
     * Reclaim from the WIDEST other column when there is not enough left.
     * Auto-sizing to content makes the fingerprint column enormous - a full
     * SHA-256 line - and simply handing the leftover to the last column then
     * gives it nothing, which is a squeezed comment instead of a horizontal
     * scroll bar. Neither is what was asked for. The widest column is the one
     * that can spare it, and it is the one whose text is elided gracefully.
     *
     * `guard` bounds the loop rather than trusting it to converge: widths are
     * set through a control that may clamp them, so "keep taking until it
     * fits" is not a promise this code can make.
     */
    /* KiTTY: widths stored or set by a drag stay. The last column takes
     * what is left. Too little room: the list shows a horizontal scroll
     * bar. */
    if (keylist_cols_kept) {
        used = 0;
        for (i = 0; i < ncols - 1; i++)
            used += ListView_GetColumnWidth(hlist, i);
        avail = client - used - GetSystemMetrics(SM_CXVSCROLL);
        if (avail < 60)
            avail = 60;
        ListView_SetColumnWidth(hlist, ncols - 1, avail);
        return;
    }
    for (guard = 0; guard < ncols; guard++) {
        int widest = -1, widest_w = 0, shortfall;

        used = 0;
        for (i = 0; i < ncols - 1; i++) {
            int w = ListView_GetColumnWidth(hlist, i);
            used += w;
            if (w > widest_w) { widest_w = w; widest = i; }
        }
        avail = client - used - GetSystemMetrics(SM_CXVSCROLL);
        shortfall = want - avail;
        if (shortfall <= 0 || widest < 0)
            break;
        /* Never below a third of what it wanted - past that the fingerprint
         * column stops being readable at all and the scroll bar is kinder. */
        if (widest_w - shortfall < widest_w / 3)
            shortfall = widest_w - widest_w / 3;
        if (shortfall <= 0)
            break;
        ListView_SetColumnWidth(hlist, widest, widest_w - shortfall);
    }

    if (avail < 60)
        avail = 60;    /* narrower than this and it is not a column */
    ListView_SetColumnWidth(hlist, ncols - 1, avail);
}

static void keylist_capture_layout(HWND hwnd)
{
    anchored_capture(hwnd, keylist_anchors, lenof(keylist_anchors),
                     keylist_baserects, &keylist_basesize, &keylist_minsize);
    /* KiTTY: the template height would pin the minimum window at ~10 rows.
     * Lower it by the list's excess so the user can shrink the window until
     * the list shows about 8 rows - everything below the list keeps its
     * height. Header/row metrics are not up yet at capture time, so estimate
     * a row when the real one is unavailable. */
    {
        HWND hlist = GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX);
        if (hlist) {
            RECT lr;
            GetClientRect(hlist, &lr);
            int list_h = lr.bottom - lr.top;
            int hdr_h = 0, row_h = 0;
            HWND hh = ListView_GetHeader(hlist);
            if (hh) { RECT hr; GetClientRect(hh, &hr); hdr_h = hr.bottom - hr.top; }
            RECT ir;
            if (ListView_GetItemCount(hlist) > 0 &&
                ListView_GetItemRect(hlist, 0, &ir, LVIR_BOUNDS))
                row_h = ir.bottom - ir.top;
            if (row_h <= 0) {
                /* No rows to measure, so the height has to come from the
                 * FONT. It used to be a flat 18 - a pixel count from the
                 * 8pt-shell-font era, which is wrong at this font and wrong
                 * again at every scaling factor, and it decides how small the
                 * window may be made. */
                HDC dc = GetDC(hlist);
                HFONT f = (HFONT)SendMessage(hlist, WM_GETFONT, 0, 0);
                HFONT of = (dc && f) ? (HFONT)SelectObject(dc, f) : NULL;
                TEXTMETRIC tm;
                if (dc && GetTextMetrics(dc, &tm))
                    row_h = tm.tmHeight + tm.tmExternalLeading + 4;
                if (of) SelectObject(dc, of);
                if (dc) ReleaseDC(hlist, dc);
                if (row_h <= 0) row_h = 18;
            }
            if (hdr_h <= 0) hdr_h = row_h;
            int want = hdr_h + 8 * row_h + 4;    /* 8 rows + a little slack */
            if (want < list_h)
                keylist_minsize.cy -= (list_h - want);
        }
    }
    keylist_layout_ready = true;
}

static void keylist_relayout(HWND hwnd)
{
    anchored_relayout(hwnd, keylist_anchors, lenof(keylist_anchors),
                      keylist_baserects, keylist_basesize);
    /* After the list has its new width, not before. */
    keylist_fit_last_column(GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX));
}

/* KiTTY: the details dialog resizes too (long fingerprints, long paths).
 * Fields stretch with the right edge; the Destinations list gets the extra
 * height (Loaded from keeps its three lines). The labels without an id sit
 * at the top and stay where the template puts them. Only one details
 * dialog exists at a time (it is modal), so statics. */
static const struct kl_anchor keydetail_anchors[] = {
    {IDC_KEYDETAIL_KEY,     KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT},
    {IDC_KEYDETAIL_STATE,   KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT},
    {IDC_KEYDETAIL_FPS,     KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT},
    {IDC_KEYDETAIL_COMMENT, KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT},
    {IDC_KEYDETAIL_CERTS_LBL, KL_ANCH_LEFT | KL_ANCH_TOP},
    {IDC_KEYDETAIL_CERTS,   KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT},
    {IDC_KEYDETAIL_PATHS,   KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT},
    {IDC_KEYDETAIL_LOCATE,  KL_ANCH_RIGHT | KL_ANCH_TOP},
    {IDC_KEYDETAIL_DEST_LBL, KL_ANCH_LEFT | KL_ANCH_TOP},
    {IDC_KEYDETAIL_DEST,
     KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDC_KEYDETAIL_RESTRICT, KL_ANCH_RIGHT | KL_ANCH_TOP},
    {IDC_KEYDETAIL_LIFETIME_LBL, KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYDETAIL_LIFETIME,
     KL_ANCH_LEFT | KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDC_KEYDETAIL_DEFER,   KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYDETAIL_CONFIRM_LBL, KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYDETAIL_CONFIRM, KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYDETAIL_AUTOENC_LBL, KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYDETAIL_AUTOENC, KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYDETAIL_AUTOENC_NOTE, KL_ANCH_LEFT | KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDC_KEYDETAIL_ACCEPT,  KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYDETAIL_PROTECT, KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KEYDETAIL_FORGET,  KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDOK,                  KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
};
static RECT keydetail_baserects[lenof(keydetail_anchors)];
static SIZE keydetail_basesize, keydetail_minsize;
static bool keydetail_layout_ready = false;

/* KiTTY: the Lifetime line ticks while the (modal, hence single) details
 * dialog is open. The blob is OUR copy: a list rebuild while the dialog is
 * up frees the row data the dialog was opened from. */
static strbuf *keydetail_blob = NULL;
static bool keydetail_had_lifetime = false;
/* KiTTY: the fingerprint RECORDED for a mismatch row, kept for the Accept
 * question - which shows what was recorded next to what the file holds now, so
 * the user is comparing the two things rather than trusting a sentence. */
static char keydetail_stored_fp[160] = "";
/* KiTTY: the row is "unverified" - nothing was recorded, so the Accept
 * question shows only what the file holds. */
static bool keydetail_unverified = false;
#define TID_KEYDETAIL_LIFETIME 1

static void keydetail_show_lifetime(HWND hwnd)
{
    unsigned set_s, rem_s;
    if (!keydetail_blob || !keydetail_blob->len) {
        SetDlgItemText(hwnd, IDC_KEYDETAIL_LIFETIME, KT_KAKEYS_LIFETIME_NOT_LOADED);
    } else if (kageant_key_lifetime_get(ptrlen_from_strbuf(keydetail_blob),
                                        &set_s, &rem_s)) {
        char setbuf[32], rembuf[32], line[96];
        kageant_fmt_seconds(set_s, setbuf, sizeof(setbuf));
        kageant_fmt_seconds(rem_s, rembuf, sizeof(rembuf));
        snprintf(line, sizeof(line), KT_KAKEYS_LIFETIME_SET_FMT,
                 setbuf, rembuf);
        SetDlgItemText(hwnd, IDC_KEYDETAIL_LIFETIME, line);
    } else {
        /* No entry: either never had a lifetime, or it just ran out
         * while this dialog was open and the key is gone. */
        SetDlgItemText(hwnd, IDC_KEYDETAIL_LIFETIME,
                       keydetail_had_lifetime ? KT_KAKEYS_LIFETIME_EXPIRED
                                              : KT_KAKEYS_LIFETIME_UNLIMITED);
    }
}

/* KiTTY: the window's place and size, per monitor layout, through the
 * suite's shared window memory (kitty_auxpos.c: the registry, or
 * kitty_windowpos.ini beside a portable exe); the column widths stay with
 * the [Agent] settings. */
static void keylist_save_geometry(HWND hwnd)
{
    if (IsIconic(hwnd) || IsZoomed(hwnd))
        return;
    kitty_auxpos_save(hwnd, KR_DLGPOS_KA_KEYLIST);
    HWND hlist = GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX);
    if (hlist) {
        char cols[80];
        sprintf(cols, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",
                ListView_GetColumnWidth(hlist, 0),
                ListView_GetColumnWidth(hlist, 1),
                ListView_GetColumnWidth(hlist, 2),
                ListView_GetColumnWidth(hlist, 3),
                ListView_GetColumnWidth(hlist, 4),
                ListView_GetColumnWidth(hlist, 5),
                ListView_GetColumnWidth(hlist, 6),
                ListView_GetColumnWidth(hlist, 7),
                ListView_GetColumnWidth(hlist, 8),
                ListView_GetColumnWidth(hlist, 9));
        kageant_setting_str_set(KI_AGENT_KEYLISTCOLUMNS2, KL_COLS_REGVAL, cols);
        if (keylist_fwd_col)
            keylist_comment_kept =
                ListView_GetColumnWidth(hlist, KL_COL_COMMENT);
    }
}

/* Before 0.85.1.14 one geometry for every monitor layout was kept in the
 * [Agent] settings (inikey / regname): carried over once as this layout's
 * entry under `poskey`, then emptied. */
static void kageant_geometry_carry_over(const char *inikey, const char *regname,
                                        const char *poskey)
{
    char *buf = kageant_setting_str_dup(inikey, regname);
    int x, y, w, h;
    if (!buf)
        return;
    if (sscanf(buf, "%d,%d,%d,%d", &x, &y, &w, &h) == 4)
        kitty_auxpos_seed(poskey, x, y, w, h);
    sfree(buf);
    kageant_setting_str_set(inikey, regname, "");
}

/* Apply the remembered place and size, fully on the nearest monitor's work
 * area. Returns false if nothing is stored, in which case the caller
 * centres the window as it always did. */
static bool keylist_restore_geometry(HWND hwnd)
{
    kageant_geometry_carry_over(KI_AGENT_KEYLISTGEOMETRY, KL_GEOM_REGVAL,
                                KR_DLGPOS_KA_KEYLIST);
    return kitty_auxpos_restore(hwnd, KR_DLGPOS_KA_KEYLIST, 1,
                                keylist_minsize.cx, keylist_minsize.cy) != 0;
}

/*
 * KiTTY: details for one key, on double-click or Enter - a real dialog, not
 * a MessageBox, because the point of looking at a fingerprint is usually to
 * copy it and compare it with one somewhere else: every field is a read-only
 * edit control. Shows ALL fingerprint forms at once, the comment in full,
 * the state, and WHICH FILE(s) the key came from - the list shows a comment,
 * which is whatever was typed when the key was made, and says nothing about
 * which of several similar files is loaded.
 *
 * A deferred key with a known file can be decrypted on the spot with "Load
 * key now": re-adding the unencrypted form is the upstream-supported way to
 * decrypt a key that is present encrypted, so this goes through the same
 * win_add_keyfile path as the Add Key button, passphrase prompt included.
 *
 * Everything is copied OUT of the display struct in WM_INITDIALOG: the key
 * list can rebuild behind this modal dialog (device events keep arriving),
 * and the struct dies with the rebuild.
 */
/*
 * KiTTY: "Protect with Windows Hello..." - the key details' route for a key
 * that is already established. Everything it does is a COPY: the protected
 * PPK plus its .hello sidecar are written beside the original, which is
 * never rewritten; only the startup entry is re-pointed, and only when the
 * user leaves that box ticked.
 */
struct hello_protect_ctx {
    const char *src;        /* the key file being protected */
    int src_encrypted;      /* it has a passphrase (we need it to load) */
    int tracked;            /* it has a startup entry that could be replaced */
    char *dest;             /* out: the protected copy's path */
    char *srcpass;          /* out: the source passphrase (burn) */
    char *recpass;          /* out: a separate recovery passphrase (burn),
                             * NULL = "use the source passphrase" */
    int replace;            /* out: re-point the startup entry */
    int hide_replace;       /* the ADD-time flow: no entry exists yet, so
                             * the box would be forever grey - hide it */
    int hello_only;         /* out: no recovery wrap at all (warned) */
    int sidebound;          /* out: printout = code bound to the sidecar */
    const kitty_keypolicy *kp;   /* the key file policies */
    int policy_hello_only;  /* KeyHelloOnly: no recovery, no printout */
};

static void hello_protect_explain(HWND hwnd, struct hello_protect_ctx *c)
{
    int hello_only = IsDlgButtonChecked(hwnd, IDC_HP_HELLOONLY) == BST_CHECKED;
    char *text;
    if (c->policy_hello_only) {
        text = dupprintf(KT_KA_HP_EXPLAIN_POLICY_HELLOONLY_FMT,
                         c->src_encrypted ? "" : KT_KA_HP_NO_PASSPHRASE);
        SetDlgItemText(hwnd, IDC_HP_WARN, text);
        sfree(text);
        return;
    }
    text = dupprintf(
        KT_KA_HP_EXPLAIN_FMT,
        c->src_encrypted ? "" :
        KT_KA_HP_NO_PASSPHRASE,
        hello_only ?
        KT_KA_HP_HELLO_ONLY_CLAUSE :
        KT_KA_HP_RECOVERY_CLAUSE);
    SetDlgItemText(hwnd, IDC_HP_WARN, text);
    sfree(text);
}

static void hello_protect_sync(HWND hwnd, struct hello_protect_ctx *c)
{
    /* The sidebound choice does not interact with the others; it only
     * changes WHAT the once-shown printout is. */
    int hello_only = IsDlgButtonChecked(hwnd, IDC_HP_HELLOONLY) == BST_CHECKED;
    int use_src = !hello_only && c->src_encrypted &&
        IsDlgButtonChecked(hwnd, IDC_HP_USESRCPASS) == BST_CHECKED;
    int typed = !hello_only && !use_src;
    EnableWindow(GetDlgItem(hwnd, IDC_HP_USESRCPASS), !hello_only);
    EnableWindow(GetDlgItem(hwnd, IDC_HP_RECPASS), typed);
    EnableWindow(GetDlgItem(hwnd, IDC_HP_RECPASS2), typed);
    EnableWindow(GetDlgItem(hwnd, IDC_HP_RECPASS_LBL), typed);
    EnableWindow(GetDlgItem(hwnd, IDC_HP_RECPASS2_LBL), typed);
    hello_protect_explain(hwnd, c);
}

static INT_PTR CALLBACK HelloProtectProc(HWND hwnd, UINT msg,
                                         WPARAM wParam, LPARAM lParam)
{
    struct hello_protect_ctx *c = (struct hello_protect_ctx *)
        GetWindowLongPtr(hwnd, GWLP_USERDATA);

    switch (msg) {
      case WM_INITDIALOG: {
        c = (struct hello_protect_ctx *)lParam;
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)c);
        kageant_set_window_icon(hwnd);
        SetDlgItemText(hwnd, IDC_HP_SRC, c->src);
        {
            char *d = kageant_hello_default_destpath(c->src);
            SetDlgItemText(hwnd, IDC_HP_DEST, d);
            sfree(d);
        }
        EnableWindow(GetDlgItem(hwnd, IDC_HP_SRCPASS), c->src_encrypted);
        EnableWindow(GetDlgItem(hwnd, IDC_HP_SRCPASS_LBL), c->src_encrypted);
        ShowWindow(GetDlgItem(hwnd, IDC_HP_USESRCPASS),
                   c->src_encrypted ? SW_SHOW : SW_HIDE);
        CheckDlgButton(hwnd, IDC_HP_USESRCPASS,
                       c->src_encrypted ? BST_CHECKED : BST_UNCHECKED);
        /* Hidden only when it could never apply: the ADD flow with a path
         * the startup list does not know. Re-adding a TRACKED file keeps
         * the box - re-pointing that entry is exactly what Replace does. */
        if (c->hide_replace && !c->tracked)
            ShowWindow(GetDlgItem(hwnd, IDC_HP_REPLACE), SW_HIDE);
        EnableWindow(GetDlgItem(hwnd, IDC_HP_REPLACE), c->tracked);
        CheckDlgButton(hwnd, IDC_HP_REPLACE,
                       c->tracked ? BST_CHECKED : BST_UNCHECKED);
        /* the key file policies: the choices they fix, greyed out */
        if (c->policy_hello_only) {
            CheckDlgButton(hwnd, IDC_HP_HELLOONLY, BST_CHECKED);
            EnableWindow(GetDlgItem(hwnd, IDC_HP_HELLOONLY), FALSE);
            /* the policy allows no printout */
            SetDlgItemText(hwnd, IDC_HP_HELLOONLY,
                           KT_RC_HELLOPROTECT_HELLOONLY_POLICY);
            CheckDlgButton(hwnd, IDC_HP_SIDEBOUND, BST_UNCHECKED);
            EnableWindow(GetDlgItem(hwnd, IDC_HP_SIDEBOUND), FALSE);
        } else if (kitty_keypolicy_on(c->kp,
                                      KP_KEY_REQUIRE_RECOVERY_CODE)) {
            CheckDlgButton(hwnd, IDC_HP_SIDEBOUND, BST_CHECKED);
            EnableWindow(GetDlgItem(hwnd, IDC_HP_SIDEBOUND), FALSE);
        }
        hello_protect_sync(hwnd, c);
        kitty_auxpos_apply(hwnd, KR_DLGPOS_KA_HELLOPROTECT, GetWindow(hwnd, GW_OWNER), 0);
        return 1;
      }
      case WM_COMMAND:
        switch (LOWORD(wParam)) {
          case IDC_HP_USESRCPASS:
          case IDC_HP_HELLOONLY:
            hello_protect_sync(hwnd, c);
            return 0;
          case IDC_HP_BROWSE: {
            char *cur = GetDlgItemText_alloc(hwnd, IDC_HP_DEST);
            Filename *initial = filename_from_str(cur);
            Filename *fn = request_file(hwnd, KT_KA_HP_SAVE_AS,
                                        initial, true, NULL, false,
                                        FILTER_KEY_FILES);
            filename_free(initial);
            sfree(cur);
            if (fn) {
                SetDlgItemText(hwnd, IDC_HP_DEST, filename_to_str(fn));
                filename_free(fn);
            }
            return 0;
          }
          case IDC_HP_OPENFOLDER: {
            char *arg = dupprintf("/select,\"%s\"", c->src);
            if ((INT_PTR)ShellExecute(hwnd, "open", "explorer.exe", arg, NULL,
                         SW_SHOWNORMAL) <= 32)
                kageant_start_failed(hwnd, c->src);
            sfree(arg);
            return 0;
          }
          case IDOK: {
            char *dest = GetDlgItemText_alloc(hwnd, IDC_HP_DEST);
            char *srcpass = GetDlgItemText_alloc(hwnd, IDC_HP_SRCPASS);
            char *rec = GetDlgItemText_alloc(hwnd, IDC_HP_RECPASS);
            char *rec2 = GetDlgItemText_alloc(hwnd, IDC_HP_RECPASS2);
            int hello_only =
                IsDlgButtonChecked(hwnd, IDC_HP_HELLOONLY) == BST_CHECKED;
            int use_src = !hello_only && c->src_encrypted &&
                IsDlgButtonChecked(hwnd, IDC_HP_USESRCPASS) == BST_CHECKED;
            const char *problem = NULL;

            if (!dest || !*dest)
                problem = KT_KA_HP_NEED_NAME;
            else if (!stricmp(dest, c->src))
                problem = KT_KA_HP_SAME_FILE;
            else if (GetFileAttributesA(dest) != INVALID_FILE_ATTRIBUTES)
                problem = KT_KA_HP_EXISTS;
            else if (c->src_encrypted && (!srcpass || !*srcpass))
                problem = KT_KA_HP_NEED_SRCPASS;
            else if (!hello_only && !use_src && (!rec || !*rec))
                problem = KT_KA_HP_NEED_RECPASS;
            else if (!hello_only && !use_src && strcmp(rec, rec2))
                problem = KT_KA_HP_RECPASS_MISMATCH;
            /* The current passphrase is checked HERE, not after the
             * dialog is gone: a typo must be correctable in place. One
             * real load attempt (an Argon2 run for a v3 PPK - noticeable
             * but honest). */
            if (!problem && c->src_encrypted) {
                Filename *sf = filename_from_str(c->src);
                const char *lerr = NULL;
                ssh2_userkey *k = ppk_load_f(sf, srcpass, &lerr);
                filename_free(sf);
                if (k == SSH2_WRONG_PASSPHRASE) {
                    problem = KT_KA_HP_WRONG_SRCPASS;
                } else if (k) {
                    ssh_key_free(k->key);
                    sfree(k->comment);
                    sfree(k);
                }
                /* NULL (unreadable file) is left for the worker's fuller
                 * error message. */
            }
            if (problem) {
                MessageBox(hwnd, problem, KT_CAP_KAGEANT, MB_ICONWARNING | MB_OK);
                sfree(dest);
                burnstr(srcpass);
                burnstr(rec);
                burnstr(rec2);
                return 0;
            }
            if (hello_only && !c->policy_hello_only &&
                MessageBox(hwnd,
                           KT_HELLO_ONLY_WARN_Q,
                           KT_CAP_KA_HELLO_ONLY,
                           MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2) != IDYES) {
                sfree(dest);
                burnstr(srcpass);
                burnstr(rec);
                burnstr(rec2);
                return 0;
            }
            c->dest = dest;
            c->srcpass = srcpass;
            c->hello_only = hello_only;
            c->recpass = hello_only ? dupstr("") : (use_src ? NULL : rec);
            if (use_src || hello_only)
                burnstr(rec);
            burnstr(rec2);
            c->replace = c->tracked &&
                IsDlgButtonChecked(hwnd, IDC_HP_REPLACE) == BST_CHECKED;
            c->sidebound =
                IsDlgButtonChecked(hwnd, IDC_HP_SIDEBOUND) == BST_CHECKED;
            kitty_auxpos_save(hwnd, KR_DLGPOS_KA_HELLOPROTECT);
            EndDialog(hwnd, 1);
            return 0;
          }
          case IDCANCEL:
            kitty_auxpos_save(hwnd, KR_DLGPOS_KA_HELLOPROTECT);
            EndDialog(hwnd, 0);
            return 0;
        }
        return 0;
      case WM_CLOSE:
        kitty_auxpos_save(hwnd, KR_DLGPOS_KA_HELLOPROTECT);
        EndDialog(hwnd, 0);
        return 0;
    }
    return 0;
}

/* Run the whole protect flow for one key file from a real window. Returns
 * the protected copy's path (caller sfree) when one was written, NULL
 * otherwise; replaced_out says whether the startup entry was re-pointed. */
/* the last protect flow ended in a key file policy refusal: a retry
 * cannot succeed while the policy stays */
static int kageant_hello_policy_refused;

static char *kageant_hello_protect_flow(HWND owner, const char *src,
                                        int *replaced_out)
{
    struct hello_protect_ctx c;
    kitty_keypolicy kp;
    Filename *fn;
    char *cmt = NULL, *printed = NULL, *err = NULL, *result = NULL;
    int r;

    kageant_hello_policy_refused = 0;
    /* the key file policies: an invalid set refuses before the window */
    kitty_keypolicy_read(&kp);
    if (kp.invalid) {
        kageant_hello_policy_refused = 1;
        kitty_kp_save s;
        char *refused, *msg;
        memset(&s, 0, sizeof(s));
        refused = kitty_keypolicy_check(&kp, &s);
        kitty_keypolicy_report("kageant", src,
                               refused ? refused : kp.invalid);
        msg = dupprintf(KT_KA_NOT_PROTECTED_FMT,
                        refused ? refused : kp.invalid);
        kitty_message_box(owner, msg, KT_CAP_KA_NOT_PROTECTED,
                          MB_ICONWARNING | MB_OK);   /* over the owner */
        sfree(msg);
        free(refused);
        kitty_keypolicy_free(&kp);
        return NULL;
    }

    fn = filename_from_str(src);
    memset(&c, 0, sizeof(c));
    c.kp = &kp;
    c.policy_hello_only = kitty_keypolicy_on(&kp, KP_KEY_HELLO_ONLY);
    c.src = src;
    c.src_encrypted = ppk_encrypted_f(fn, &cmt);
    filename_free(fn);
    sfree(cmt);
    c.tracked = kageant_keypath_encrypted(src) >= 0;
    /* No replaced_out = the ADD-time offer: the key is being added right
     * now, its startup entry does not exist yet. */
    c.hide_replace = (replaced_out == NULL);
    if (replaced_out)
        *replaced_out = 0;

    if (!DialogBoxParam(hinst, MAKEINTRESOURCE(IDD_HELLOPROTECT), owner,
                        HelloProtectProc, (LPARAM)&c)) {
        kitty_keypolicy_free(&kp);
        return NULL;
    }

    r = kageant_hello_protect_ex(owner, src, c.srcpass, c.recpass, c.dest,
                                 c.sidebound, &kp, &printed, &err);
    kitty_audit("hello-protect", "path", src, "dest", c.dest, "result",
                r == KAGEANT_HELLO_OK ? "protected" :
                r == KAGEANT_HELLO_DENIED ? "denied" : "failed",
                "detail", kitty_hello_last_detail(), "err", err ? err : "",
                (const char *)NULL);
    if (r == KAGEANT_HELLO_OK) {
        if (!c.policy_hello_only)   /* KeyHelloOnly: no printout */
            kitty_hello_ui_show_printout(owner, APPNAME, printed,
                                         c.sidebound);
        burnstr(printed);
        if (c.replace && kageant_startup_replace_path(src, c.dest, -1) == 1) {
            if (replaced_out)
                *replaced_out = 1;
            kitty_audit("hello-protect", "path", src, "dest", c.dest,
                        "result", "startup-entry-replaced",
                        (const char *)NULL);
        }
        result = c.dest;
        c.dest = NULL;
    } else {
        char *msg = dupprintf(KT_KA_NOT_PROTECTED_FMT,
                              err ? err : KT_MSG_UNKNOWN_ERROR);
        /* a policy refusal of the save (kitty_keypolicy_check) */
        if (err && !strncmp(err, KT_KPOL_NOT_SAVED_PREFIX,
                            strlen(KT_KPOL_NOT_SAVED_PREFIX))) {
            kageant_hello_policy_refused = 1;
            kitty_keypolicy_report("kageant", src, err);
        }
        kitty_message_box(owner, msg, KT_CAP_KA_NOT_PROTECTED,
                          MB_ICONWARNING | MB_OK);   /* over the owner */
        sfree(msg);
    }
    sfree(err);
    sfree(c.dest);
    burnstr(c.srcpass);
    burnstr(c.recpass);
    kitty_keypolicy_free(&kp);
    return result;
}

/* The add-key moment (called from win_add_keyfile BEFORE the load): a passphraseless key
 * just loaded by the user's own action - offer protection now, while the
 * file is still being decided about. 1 = a protected copy was written and
 * *newpath_out names it (caller sfree). */
static int kageant_hello_add_offer(const char *src, char **newpath_out)
{
    char *msg;
    int r;
    *newpath_out = NULL;
    if (!hello_add_offer_armed)
        return 0;
    if (!kageant_offerable())
        return 0;
    msg = dupprintf(KT_KA_PROTECT_OFFER_FMT, src);
    r = kitty_message_box(hello_owner_window(), msg,   /* over the owner */
                          KT_CAP_KA_PROTECT_KEY_Q,
                          MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2);
    sfree(msg);
    if (r != IDYES)
        return 0;
    for (;;) {
        *newpath_out = kageant_hello_protect_flow(hello_owner_window(), src,
                                                  NULL);
        if (*newpath_out)
            return 1;
        /* A policy refusal: load unprotected or do not add, no retry */
        if (kageant_hello_policy_refused) {
            r = kitty_message_box(hello_owner_window(),
                                  KT_KA_PROTECT_POLICY_Q,
                                  KT_CAP_KA_PROTECT_KEY_Q,
                                  MB_ICONQUESTION | MB_YESNO | MB_DEFBUTTON2);
            return r == IDYES ? 0 : -1;
        }
        /* A cancelled or failed protect returns to a CHOICE - it must not
         * silently kill the whole add, nor quietly load the key
         * unprotected. */
        /* the themed three-way box, over the owner: 1 = Yes (retry,
         * default), 2 = No (load unprotected), 0 = Cancel */
        r = kitty_confirm_box3(hello_owner_window(), KT_CAP_KA_PROTECT_KEY_Q,
                               KT_KA_PROTECT_RETRY_Q, KT_KA_BTN_YES,
                               KT_KA_BTN_NO, KT_KITTY_CANCEL);
        if (r == 2)
            return 0;
        if (r != 1)
            return -1;
    }
}

/* The re-encrypt time fields (Settings > Security, a key's details): an
 * editable combo box listing the usual values; anything else may be typed
 * (seconds, 10m / 2h / 1d, 30 s to 7 d). */
static void autoenc_combo_fill(HWND combo)
{
    static const char *const values[] = { "immediately", "10m", "2h", "1d" };
    size_t i;
    if (!combo || SendMessage(combo, CB_GETCOUNT, 0, 0) > 0)
        return;
    for (i = 0; i < lenof(values); i++)
        SendMessageA(combo, CB_ADDSTRING, 0, (LPARAM)values[i]);
    SendMessage(combo, CB_LIMITTEXT, 16, 0);
}

static void keydetail_autoenc_refresh(HWND hwnd, int pending)
{
    char t[24], note[96];
    int mode = kageant_autoenc_mode();
    int own = (keydetail_blob && keydetail_blob->len) ?
              kageant_idle_get_key(ptrlen_from_strbuf(keydetail_blob)) : -1;
    autoenc_combo_fill(GetDlgItem(hwnd, IDC_KEYDETAIL_AUTOENC));
    if (own >= 0) kageant_autoenc_format(own, t, sizeof(t)); else t[0] = '\0';
    SetDlgItemTextA(hwnd, IDC_KEYDETAIL_AUTOENC, t);
    kageant_autoenc_format(kageant_autoenc_seconds(), t, sizeof(t));
    if (mode == 2)
        snprintf(note, sizeof(note), KT_KAKEYS_AUTOENC_ENFORCED_FMT, t);
    else if (mode == 1)
        snprintf(note, sizeof(note), KT_KAKEYS_AUTOENC_DEFAULT_FMT, t);
    else
        snprintf(note, sizeof(note), KT_KAKEYS_AUTOENC_OFF);
    SetDlgItemTextA(hwnd, IDC_KEYDETAIL_AUTOENC_NOTE, note);
    EnableWindow(GetDlgItem(hwnd, IDC_KEYDETAIL_AUTOENC), !pending && mode != 2);
}

/*
 * KiTTY: the destination rule editor (Key details > Restrict...). The rule
 * store (kitty/kitty_agentrestrict.h) as a tree: each key with rules - and
 * the key the dialog was opened for - at the root, its allowed
 * destinations below it, each destination's attributes (user, via host,
 * forwarding, host keys) below that. The selected node's attributes are on
 * the right. A destination is entered by host name and looked up in the
 * KiTTY++ host-key store, known_hosts (while kageant reads it) and the CA
 * store (kageant_dest_lookup); the keys found are shown before OK, and a
 * host without a stored key is refused with a text. A destination of the
 * second kind, "All servers of a host CA", names a CA of the CA store and
 * holds no host key: the CA is read from the CA store at login. Each link
 * keeps its origin (a program over the pipe, this editor, or not
 * recorded). Nothing reaches the agent before OK: the editor works on its
 * own copy, and OK writes the file (kageant_rules_replace) and puts the
 * rules in force.
 */
struct kr_dest {
    char *host;             /* as typed: name, name:port or [name]:port;
                             * the CA's name for KAR_MATCH_CA_STORE */
    char *user;             /* "" = any user */
    char *via;              /* "" = from this computer */
    bool forward;           /* KAR_LINK_FORWARD */
    unsigned match;         /* KAR_MATCH_*: EXACT for a plain host name,
                             * the choice for a pattern, CA_STORE for every
                             * server of a CA of the CA store */
    kar_hop to, from;       /* the keys found (host/user filled at OK) */
    bool looked_up;         /* to/from match host and via as typed */
    kar_origin origin;      /* where the stored link came from */
    bool edited;            /* new or changed here: "Set in the rule editor"
                             * at OK */
    bool ignore_port;       /* KAR_HOP_IGNORE_PORT (a CA destination) */
    HTREEITEM item;
};
struct kr_key {
    char *fp, *comment;
    strbuf *blob;
    bool loaded;
    size_t n, size;
    struct kr_dest *d;
    HTREEITEM item;
};
struct kr_state {
    size_t n, size;
    struct kr_key *k;
    int ck, cd;             /* the selection: key, destination (-1 = the key) */
    bool loading;           /* the fields are being filled, not typed in */
    kar_store *base;        /* the store as it was when the editor opened */
    struct kageant_ca_list cas;   /* the CA store, for the CA kind */
};

static const struct kl_anchor keyrules_anchors[] = {
    {IDC_KR_TREE,    KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_BOTTOM},
    {IDC_KR_ADD,     KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KR_REMOVE,  KL_ANCH_LEFT | KL_ANCH_BOTTOM},
    {IDC_KR_HEAD,    KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT},
    {IDC_KR_HOST,    KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT},
    {IDC_KR_CA,      KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT},
    {IDC_KR_MATCH,   KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT},
    {IDC_KR_MATCH_WARN, KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT},
    {IDC_KR_USER,    KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT},
    {IDC_KR_VIA,     KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT},
    {IDC_KR_FORWARD, KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT},
    {IDC_KR_CA_IGNORE_PORT, KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT},
    {IDC_KR_KEYS,
     KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDC_KR_STATUS,  KL_ANCH_LEFT | KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDOK,           KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDCANCEL,       KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
};
static RECT keyrules_baserects[lenof(keyrules_anchors)];
static SIZE keyrules_basesize, keyrules_minsize;
static bool keyrules_layout_ready = false;

/* What opens the editor: the key of the details dialog. */
struct kr_open {
    ptrlen blob;
    const char *comment;
};

/* The pattern droplist: its entries in order (a KAR_MATCH_* each). */
static const unsigned kr_match_choices[] = {
    KAR_MATCH_STORED_NOW, KAR_MATCH_STORED_LATER,
};

static void kr_dest_free(struct kr_dest *d)
{
    sfree(d->host);
    sfree(d->user);
    sfree(d->via);
    kar_hop_free(&d->to);
    kar_hop_free(&d->from);
    kar_origin_free(&d->origin);
}

static void kr_state_free(struct kr_state *st)
{
    for (size_t i = 0; i < st->n; i++) {
        struct kr_key *k = &st->k[i];
        for (size_t j = 0; j < k->n; j++)
            kr_dest_free(&k->d[j]);
        sfree(k->d);
        sfree(k->fp);
        sfree(k->comment);
        strbuf_free(k->blob);
    }
    sfree(st->k);
    kar_store_free(st->base);
    kageant_ca_list_free(&st->cas);
    sfree(st);
}

static struct kr_key *kr_key_add(struct kr_state *st, const char *fp,
                                 const char *comment, ptrlen blob)
{
    struct kr_key *k;
    for (size_t i = 0; i < st->n; i++)
        if (!strcmp(st->k[i].fp, fp))
            return &st->k[i];
    sgrowarray(st->k, st->size, st->n);
    k = &st->k[st->n++];
    memset(k, 0, sizeof(*k));
    k->fp = dupstr(fp);
    k->comment = dupstr(comment ? comment : "");
    k->blob = strbuf_dup(blob);
    k->loaded = blob.len && pageant_key_present_by_blob(blob);
    return k;
}

static struct kr_dest *kr_dest_add(struct kr_key *k)
{
    struct kr_dest *d;
    sgrowarray(k->d, k->size, k->n);
    d = &k->d[k->n++];
    memset(d, 0, sizeof(*d));
    d->host = dupstr("");
    d->user = dupstr("");
    d->via = dupstr("");
    d->edited = true;
    return d;
}

/* The editor's copy of the store, the opened key first. */
static struct kr_state *kr_state_new(const struct kr_open *op)
{
    struct kr_state *st = snew(struct kr_state);
    kar_store *s;
    memset(st, 0, sizeof(*st));
    st->base = kar_store_new();
    kar_store_copy(st->base, kar_store_get());
    kageant_ca_list(&st->cas);
    s = st->base;
    if (op && op->blob.len) {
        char *fp = kar_key_fp(op->blob);
        kr_key_add(st, fp, op->comment, op->blob);
        sfree(fp);
    }
    for (size_t i = 0; i < s->nkeys; i++)
        if (kar_store_restricted(s, s->keys[i].fp))
            kr_key_add(st, s->keys[i].fp, s->keys[i].comment,
                       ptrlen_from_strbuf(s->keys[i].blob));
    for (size_t i = 0; i < s->nlinks; i++) {
        const kar_dest *sd = kar_store_dest_by_id(s, s->links[i].dest);
        struct kr_key *k;
        struct kr_dest *d;
        if (!sd)
            continue;
        k = kr_key_add(st, s->links[i].fp, NULL, make_ptrlen(NULL, 0));
        d = kr_dest_add(k);
        sfree(d->host);
        sfree(d->user);
        sfree(d->via);
        d->host = dupstr(sd->rule.to.host ? sd->rule.to.host : "");
        d->user = dupstr(sd->rule.to.user ? sd->rule.to.user : "");
        d->via = dupstr(sd->rule.from.host ? sd->rule.from.host : "");
        d->forward = (s->links[i].flags & KAR_LINK_FORWARD) != 0;
        d->match = sd->rule.to.match;
        d->ignore_port = d->match == KAR_MATCH_CA_STORE &&
            (sd->rule.to.flags & KAR_HOP_IGNORE_PORT);
        kar_hop_copy(&d->to, &sd->rule.to);
        kar_hop_copy(&d->from, &sd->rule.from);
        d->looked_up = true;
        kar_origin_copy(&d->origin, &s->links[i].origin);
        d->edited = false;
    }
    st->ck = st->n ? 0 : -1;
    st->cd = -1;
    return st;
}

/* "name", "name:port" or "[name]:port" -> name and port (22 when not
 * given). false for an empty name. sfree *host. */
static bool kr_split_host(const char *text, char **host, int *port)
{
    const char *p = text, *colon;
    size_t len;
    *host = NULL;
    *port = 22;
    while (*p == ' ' || *p == '\t')
        p++;
    len = strlen(p);
    while (len && (p[len - 1] == ' ' || p[len - 1] == '\t'))
        len--;
    if (!len)
        return false;
    if (*p == '[') {
        const char *rb = memchr(p, ']', len);
        if (!rb || rb == p + 1)
            return false;
        *host = dupprintf("%.*s", (int)(rb - p - 1), p + 1);
        if (rb + 1 < p + len && rb[1] == ':')
            *port = atoi(rb + 2);
    } else if ((colon = memchr(p, ':', len)) != NULL &&
               !memchr(colon + 1, ':', len - (colon + 1 - p))) {
        if (colon == p)
            return false;
        *host = dupprintf("%.*s", (int)(colon - p), p);
        *port = atoi(colon + 1);
    } else {
        *host = dupprintf("%.*s", (int)len, p);
    }
    if (*port <= 0 || *port > 65535)
        *port = 22;
    return true;
}

/* A host field as the store keeps it: as typed, the port with it
 * ("web01:2222", "[web01]:2222"), blanks around it dropped. sfree it. */
static char *kr_host_as_typed(const char *text)
{
    const char *p = text;
    size_t len;
    while (*p == ' ' || *p == '\t')
        p++;
    len = strlen(p);
    while (len && (p[len - 1] == ' ' || p[len - 1] == '\t'))
        len--;
    return dupprintf("%.*s", (int)len, p);
}

static char *kr_dest_label(const struct kr_dest *d)
{
    char *ca, *out;
    if (!*d->host)
        return dupstr(KT_KARULES_TREE_NEW_DEST);
    if (d->match != KAR_MATCH_CA_STORE)
        return dupprintf("%s%s%s%s%s", d->via, *d->via ? " > " : "", d->user,
                         *d->user ? "@" : "", d->host);
    /* "CA: <name> (Valid hosts: <expr>)" as the CA store holds it now,
     * ", port ignored for clients that send none" after it when set */
    ca = kar_ca_dest_text(d->host, d->ignore_port);
    out = dupprintf("%s%s%s%s%s", d->via, *d->via ? " > " : "", d->user,
                    *d->user ? "@" : "", ca);
    sfree(ca);
    return out;
}

static char *kr_key_label(const struct kr_key *k)
{
    const char *sp = strrchr(k->fp, ' ');
    return dupprintf(KT_KARULES_TREE_KEY_FMT,
                     *k->comment ? k->comment : KT_KA_NO_COMMENT,
                     sp ? sp + 1 : k->fp,
                     k->loaded ? "" : KT_KARULES_TREE_NOT_LOADED);
}

static HTREEITEM kr_tree_add(HWND tree, HTREEITEM parent, const char *text,
                             LPARAM lp)
{
    TVINSERTSTRUCTA tvi;
    memset(&tvi, 0, sizeof(tvi));
    tvi.hParent = parent;
    tvi.hInsertAfter = TVI_LAST;
    tvi.item.mask = TVIF_TEXT | TVIF_PARAM;
    tvi.item.pszText = (char *)text;
    tvi.item.lParam = lp;
    return (HTREEITEM)SendMessageA(tree, TVM_INSERTITEMA, 0, (LPARAM)&tvi);
}

#define KR_LPARAM(k, d) ((LPARAM)(((k) << 16) | ((d) + 1)))

/* The editor's limit on a pattern destination (kar_pattern_narrow_enough):
 * a pattern with one of the editor's two choices, typed here or loaded from
 * a rule file written before the limit. A pattern that ssh-add -h set
 * (exact match, OpenSSH's semantics) is left as it is (D11b). */
static bool kr_dest_too_broad(const struct kr_dest *d)
{
    return (d->match == KAR_MATCH_STORED_NOW ||
            d->match == KAR_MATCH_STORED_LATER) &&
        !kar_pattern_narrow_enough(d->host);
}

/* A destination's origin as the tree shows it: the stored one, or "Set in
 * the rule editor" once it is new or changed here. sfree it. */
static char *kr_origin_text(const struct kr_dest *d)
{
    kar_origin ed;
    kar_rule r;
    if (d->edited) {
        memset(&ed, 0, sizeof(ed));
        ed.kind = KAR_ORIGIN_EDITOR;
        return kar_origin_text(&ed, NULL);
    }
    /* a shallow rule for the known_hosts comparison of a program's rule */
    memset(&r, 0, sizeof(r));
    r.to = d->to;
    r.to.host = d->host;
    r.to.match = d->match;
    return kar_origin_text(&d->origin, &r);
}

/* The attribute rows under one destination. */
static void kr_tree_attrs(HWND tree, struct kr_dest *d, int ki, int di)
{
    HTREEITEM c;
    char *t;
    while ((c = TreeView_GetChild(tree, d->item)) != NULL)
        TreeView_DeleteItem(tree, c);
    if (*d->user) {
        t = dupprintf(KT_KARULES_ATTR_USER_FMT, d->user);
        kr_tree_add(tree, d->item, t, KR_LPARAM(ki, di));
        sfree(t);
    }
    if (*d->via) {
        t = dupprintf(KT_KARULES_ATTR_VIA_FMT, d->via);
        kr_tree_add(tree, d->item, t, KR_LPARAM(ki, di));
        sfree(t);
    }
    if (d->forward)
        kr_tree_add(tree, d->item, KT_KARULES_ATTR_FORWARD,
                    KR_LPARAM(ki, di));
    if (kr_dest_too_broad(d))
        kr_tree_add(tree, d->item, KT_KARULES_PATTERN_TOO_BROAD,
                    KR_LPARAM(ki, di));
    if (d->match == KAR_MATCH_CA_DROPPED) {
        kr_tree_add(tree, d->item, KT_KARULES_MATCH_DROPPED_ROW,
                    KR_LPARAM(ki, di));
    } else if (d->match == KAR_MATCH_STORED_NOW ||
               d->match == KAR_MATCH_STORED_LATER) {
        t = dupprintf(KT_KARULES_ATTR_MATCH_FMT,
                      d->match == KAR_MATCH_STORED_NOW ? KT_KARULES_MATCH_NOW :
                                                         KT_KARULES_MATCH_LATER);
        kr_tree_add(tree, d->item, t, KR_LPARAM(ki, di));
        sfree(t);
    }
    if (d->match != KAR_MATCH_CA_STORE) {
        if (d->looked_up)
            t = dupprintf(KT_KARULES_ATTR_KEYS_FMT, (int)d->to.nkeys);
        else
            t = dupstr(KT_KARULES_ATTR_KEYS_NONE);
        kr_tree_add(tree, d->item, t, KR_LPARAM(ki, di));
        sfree(t);
    }
    t = kr_origin_text(d);
    kr_tree_add(tree, d->item, t, KR_LPARAM(ki, di));
    sfree(t);
}

static void kr_tree_build(HWND hwnd, struct kr_state *st)
{
    HWND tree = GetDlgItem(hwnd, IDC_KR_TREE);
    HTREEITEM sel = NULL;
    st->loading = true;
    SendMessage(tree, WM_SETREDRAW, FALSE, 0);
    TreeView_DeleteAllItems(tree);
    for (size_t i = 0; i < st->n; i++) {
        struct kr_key *k = &st->k[i];
        char *t = kr_key_label(k);
        k->item = kr_tree_add(tree, TVI_ROOT, t, KR_LPARAM((int)i, -1));
        sfree(t);
        if (st->ck == (int)i && st->cd < 0)
            sel = k->item;
        for (size_t j = 0; j < k->n; j++) {
            struct kr_dest *d = &k->d[j];
            t = kr_dest_label(d);
            d->item = kr_tree_add(tree, k->item, t,
                                  KR_LPARAM((int)i, (int)j));
            sfree(t);
            kr_tree_attrs(tree, d, (int)i, (int)j);
            if (st->ck == (int)i && st->cd == (int)j)
                sel = d->item;
        }
        TreeView_Expand(tree, k->item, TVE_EXPAND);
    }
    SendMessage(tree, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(tree, NULL, TRUE);
    if (sel)
        TreeView_SelectItem(tree, sel);
    st->loading = false;
}

/* The host keys of a destination as the panel lists them, a source after
 * each key when it is known. */
static void kr_keys_text(strbuf *sb, const kar_hop *h,
                         const struct kageant_dest_found *f, size_t nf)
{
    for (size_t i = 0; i < h->nkeys; i++) {
        char *fp = ssh2_fingerprint_blob(ptrlen_from_strbuf(h->keys[i].blob),
                                         SSH_FPTYPE_SHA256);
        const char *src = NULL;
        for (size_t j = 0; j < nf; j++)
            if (f[j].is_ca == h->keys[i].is_ca &&
                ptrlen_eq_ptrlen(ptrlen_from_strbuf(f[j].blob),
                                 ptrlen_from_strbuf(h->keys[i].blob)))
                src = f[j].source;
        if (sb->len)
            put_datapl(sb, PTRLEN_LITERAL("\r\n"));
        put_fmt(sb, "%s%s", h->keys[i].is_ca ? KT_KARULES_KEY_CA : "", fp);
        if (src)
            put_fmt(sb, "   (%s)", src);
        sfree(fp);
    }
}

/* The CA of a CA destination in the editor's copy of the CA store, NULL
 * when it holds none of that name. */
static const struct kageant_ca *kr_ca_find(const struct kr_state *st,
                                           const char *name)
{
    for (size_t i = 0; name && *name && i < st->cas.n; i++)
        if (!strcmp(st->cas.v[i].name, name))
            return &st->cas.v[i];
    return NULL;
}

/* The panel's text for a CA destination: the CA's key, its Valid hosts and
 * how it is matched at login. */
static void kr_ca_keys_text(strbuf *sb, const struct kr_state *st,
                            const struct kr_dest *d)
{
    const struct kageant_ca *ca = kr_ca_find(st, d->host);
    char *fp, *t;
    if (!*d->host) {
        put_dataz(sb, KT_KARULES_CA_PICK);
        return;
    }
    if (!ca) {
        put_fmt(sb, KT_KARULES_CA_GONE_FMT, d->host);
        return;
    }
    fp = ssh2_fingerprint_blob(ptrlen_from_strbuf(ca->pubkey),
                               SSH_FPTYPE_SHA256);
    t = dupprintf(KT_KARULES_CA_SRC_FMT, ca->name);
    put_fmt(sb, "%s%s   (%s)\r\n", KT_KARULES_KEY_CA, fp, t);
    sfree(t);
    sfree(fp);
    put_fmt(sb, KT_KARULES_CA_VALID_FMT, ca->expr);
    put_fmt(sb, "\r\n\r\n%s", KT_KARULES_CA_KEYS_LATER);
}

static void kr_status(HWND hwnd, const char *text, bool bad)
{
    HWND st = GetDlgItem(hwnd, IDC_KR_STATUS);
    SetWindowText(st, text ? text : "");
    kitty_theme_mark_ink(st, bad ? KITTY_INK_BAD : KITTY_INK_NORMAL);
    InvalidateRect(st, NULL, TRUE);
}

/* The rows that depend on the destination's kind: a host name with its
 * pattern choice (enabled for a pattern, the warning line under it for
 * "Checked at each login: any matching host"), or a CA of the CA store with its warning
 * line and, while the CA's Valid hosts has a port condition, the checkbox
 * "Ignore the port for clients that send none" in the pattern row's place. */
static void kr_match_ui(HWND hwnd, const struct kr_state *st,
                        const struct kr_dest *d)
{
    bool ca = d && d->match == KAR_MATCH_CA_STORE;
    bool pat = d && !ca && kar_host_is_pattern(d->host);
    const struct kageant_ca *cafound = ca ? kr_ca_find(st, d->host) : NULL;
    bool port = cafound && cert_expr_has_port(cafound->expr);
    int sel = -1;
    bool warn;

    for (size_t i = 0; d && i < lenof(kr_match_choices); i++)
        if (d->match == kr_match_choices[i])
            sel = (int)i;
    ShowWindow(GetDlgItem(hwnd, IDC_KR_HOST_LBL), ca ? SW_HIDE : SW_SHOW);
    ShowWindow(GetDlgItem(hwnd, IDC_KR_HOST), ca ? SW_HIDE : SW_SHOW);
    ShowWindow(GetDlgItem(hwnd, IDC_KR_CA_LBL), ca ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(hwnd, IDC_KR_CA), ca ? SW_SHOW : SW_HIDE);
    ShowWindow(GetDlgItem(hwnd, IDC_KR_MATCH_LBL), ca ? SW_HIDE : SW_SHOW);
    ShowWindow(GetDlgItem(hwnd, IDC_KR_MATCH), ca ? SW_HIDE : SW_SHOW);
    ShowWindow(GetDlgItem(hwnd, IDC_KR_CA_IGNORE_PORT),
               port ? SW_SHOW : SW_HIDE);
    CheckDlgButton(hwnd, IDC_KR_CA_IGNORE_PORT,
                   port && d->ignore_port ? BST_CHECKED : BST_UNCHECKED);
    SendDlgItemMessage(hwnd, IDC_KR_MATCH, CB_SETCURSEL,
                       pat ? (WPARAM)sel : (WPARAM)-1, 0);
    EnableWindow(GetDlgItem(hwnd, IDC_KR_MATCH), pat);
    EnableWindow(GetDlgItem(hwnd, IDC_KR_MATCH_LBL), pat);
    if (ca) {
        int ci = -1;
        for (size_t i = 0; i < st->cas.n; i++)
            if (!strcmp(st->cas.v[i].name, d->host))
                ci = (int)i;
        SendDlgItemMessage(hwnd, IDC_KR_CA, CB_SETCURSEL, (WPARAM)ci, 0);
    }
    SetDlgItemText(hwnd, IDC_KR_MATCH_WARN,
                   ca ? KT_KARULES_CA_WARN : KT_KARULES_MATCH_WARN);
    warn = ca || (pat && d->match == KAR_MATCH_STORED_LATER);
    ShowWindow(GetDlgItem(hwnd, IDC_KR_MATCH_WARN), warn ? SW_SHOW : SW_HIDE);
    EnableWindow(GetDlgItem(hwnd, IDC_KR_LOOKUP), d != NULL);
}

/* A destination's host name was changed: a pattern takes a choice
 * ("Fixed list: host keys known now" first, it cannot widen), a plain
 * name the exact match. A CA destination keeps its kind, a dropped "Host
 * CA only" stays marked until a choice is picked. */
static void kr_match_follow_host(struct kr_dest *d)
{
    if (d->match == KAR_MATCH_CA_STORE)
        return;
    if (!kar_host_is_pattern(d->host))
        d->match = KAR_MATCH_EXACT;
    else if (d->match == KAR_MATCH_EXACT)
        d->match = KAR_MATCH_STORED_NOW;
}

/* KiTTY: does the agent hold a certificate of the key filed under fp
 * (kar_key_fp: a certificate is filed under its base key)? */
struct kr_certfind { const char *fp; bool found; };
static void kr_certfind_cb(void *vctx, char **fingerprints,
                           const char *comment, uint32_t ext_flags,
                           struct pageant_pubkey *key)
{
    struct kr_certfind *f = (struct kr_certfind *)vctx;
    strbuf *base;
    (void)fingerprints;
    (void)comment;
    (void)ext_flags;
    if (f->found || key->ssh_version != 2)
        return;
    base = kcert_base_blob(ptrlen_from_strbuf(key->blob));
    if (!ptrlen_eq_ptrlen(ptrlen_from_strbuf(base),
                          ptrlen_from_strbuf(key->blob))) {
        char *kfp = kar_key_fp(ptrlen_from_strbuf(key->blob));
        f->found = !strcmp(kfp, f->fp);
        sfree(kfp);
    }
    strbuf_free(base);
}

static bool kr_key_has_cert(const char *fp)
{
    struct kr_certfind f;
    char *errmsg = NULL;
    f.fp = fp;
    f.found = false;
    pageant_enum_keys(kr_certfind_cb, &f, &errmsg);
    sfree(errmsg);
    return f.found;
}

/* The right-hand panel for the selection. */
static void kr_show(HWND hwnd, struct kr_state *st)
{
    static const int dest_ids[] = {
        IDC_KR_HOST, IDC_KR_USER, IDC_KR_VIA, IDC_KR_FORWARD, IDC_KR_LOOKUP,
        IDC_KR_HOST_LBL, IDC_KR_USER_LBL, IDC_KR_VIA_LBL, IDC_KR_CA,
        IDC_KR_CA_LBL, IDC_KR_CA_IGNORE_PORT,
    };
    struct kr_key *k = st->ck >= 0 ? &st->k[st->ck] : NULL;
    struct kr_dest *d = (k && st->cd >= 0) ? &k->d[st->cd] : NULL;
    strbuf *sb = strbuf_new();

    st->loading = true;
    for (size_t i = 0; i < lenof(dest_ids); i++)
        EnableWindow(GetDlgItem(hwnd, dest_ids[i]), d != NULL);
    EnableWindow(GetDlgItem(hwnd, IDC_KR_ADD), k != NULL);
    EnableWindow(GetDlgItem(hwnd, IDC_KR_REMOVE), k && (d || k->n));
    SetDlgItemText(hwnd, IDC_KR_HOST,
                   d && d->match != KAR_MATCH_CA_STORE ? d->host : "");
    SetDlgItemText(hwnd, IDC_KR_USER, d ? d->user : "");
    SetDlgItemText(hwnd, IDC_KR_VIA, d ? d->via : "");
    CheckDlgButton(hwnd, IDC_KR_FORWARD,
                   d && d->forward ? BST_CHECKED : BST_UNCHECKED);
    /* A CA destination opened while its CA's Valid hosts has no port
     * condition: the port flag goes. The checkbox is hidden without one.
     * A flag kept unseen would come back with a later port condition.
     * Destinations not opened keep what is stored. */
    if (d && d->match == KAR_MATCH_CA_STORE && d->ignore_port) {
        const struct kageant_ca *cf = kr_ca_find(st, d->host);
        if (cf && !cert_expr_has_port(cf->expr))
            d->ignore_port = false;
    }
    kr_match_ui(hwnd, st, d);
    if (d) {
        SetDlgItemText(hwnd, IDC_KR_HEAD, KT_KARULES_HEAD_DEST);
        if (d->match == KAR_MATCH_CA_STORE) {
            kr_ca_keys_text(sb, st, d);
        } else if (!d->looked_up) {
            put_dataz(sb, KT_KARULES_KEYS_NOT_LOOKED_UP);
        } else if (!d->to.nkeys) {
            put_dataz(sb, KT_KARULES_KEYS_LATER);
        } else {
            kr_keys_text(sb, &d->to, NULL, 0);
        }
        if (d->looked_up && d->from.nkeys) {
            char *t = dupprintf(KT_KARULES_KEYS_VIA_FMT, d->via);
            put_fmt(sb, "\r\n\r\n%s\r\n", t);
            sfree(t);
            {
                strbuf *vb = strbuf_new();
                kr_keys_text(vb, &d->from, NULL, 0);
                put_datapl(sb, ptrlen_from_strbuf(vb));
                strbuf_free(vb);
            }
        }
    } else if (k) {
        char *t = kr_key_label(k);
        SetDlgItemText(hwnd, IDC_KR_HEAD, t);
        sfree(t);
        put_fmt(sb, "%s\r\n\r\n", k->fp);
        if (!k->n)
            put_dataz(sb, KT_KARULES_KEY_UNRESTRICTED);
        else
            put_fmt(sb, KT_KARULES_KEY_DESTS_FMT, (int)k->n);
        /* KiTTY: once per key, on the key's own panel */
        if (kr_key_has_cert(k->fp))
            put_fmt(sb, "\r\n\r\n%s", KT_KARULES_KEY_CERT_NOTE);
    } else {
        SetDlgItemText(hwnd, IDC_KR_HEAD, "");
    }
    SetDlgItemText(hwnd, IDC_KR_KEYS, sb->s);
    strbuf_free(sb);
    st->loading = false;
}

/* The text of an edit field in full. sfree it. */
static char *kr_field(HWND hwnd, int id)
{
    HWND e = GetDlgItem(hwnd, id);
    int len = GetWindowTextLengthA(e);
    char *buf = snewn((size_t)len + 1, char);
    GetWindowTextA(e, buf, len + 1);
    buf[len] = '\0';
    return buf;
}

/* A CA destination's look-up: its CA is read from the CA store at login,
 * so only a via host's keys are looked up. */
static void kr_lookup_ca(HWND hwnd, struct kr_state *st, struct kr_dest *d)
{
    struct kageant_dest_found *ff = NULL;
    size_t nf = 0;
    char *via = NULL, *msg;
    int vport = 22;

    if (!*d->host) {
        kr_status(hwnd, KT_KARULES_CA_PICK, true);
        SetFocus(GetDlgItem(hwnd, IDC_KR_CA));
        return;
    }
    if (*d->via && (!kr_split_host(d->via, &via, &vport) ||
                    (nf = kageant_dest_lookup(via, vport, &ff)) == 0)) {
        msg = dupprintf(kageant_readknownhosts_get() ?
                        KT_KARULES_NO_KEYS_KH_FMT : KT_KARULES_NO_KEYS_FMT,
                        d->via);
        kr_status(hwnd, msg, true);
        sfree(msg);
        sfree(via);
        return;
    }
    kar_hop_free(&d->from);
    for (size_t i = 0; i < nf; i++)
        kar_hop_add_key(&d->from, ptrlen_from_strbuf(ff[i].blob),
                        ff[i].is_ca);
    d->looked_up = true;
    d->edited = true;
    kr_tree_attrs(GetDlgItem(hwnd, IDC_KR_TREE), d, st->ck, st->cd);
    kr_show(hwnd, st);
    kr_status(hwnd, KT_KARULES_CA_KEYS_LATER, false);
    kageant_dest_found_free(ff, nf);
    sfree(via);
}

/* Look up the selected destination's host keys (and its via host's). */
/* KiTTY: the last report of a known_hosts file not used (a NUL byte in
 * it, kageant_known_hosts_damaged), kept for the rule editor's "Look up
 * host keys". kageant_kh_damage_seen counts every report. */
static char *kageant_kh_damage_path;
static unsigned long kageant_kh_damage_line;
static unsigned long kageant_kh_damage_seen;
static ULONGLONG kageant_kh_damage_size, kageant_kh_damage_time;

static void kr_lookup(HWND hwnd, struct kr_state *st)
{
    struct kr_dest *d;
    struct kageant_dest_found *ft = NULL, *ff = NULL;
    size_t nt = 0, nf = 0;
    unsigned long kh_seen;             /* KiTTY: kageant_kh_damage_seen */
    char *host = NULL, *via = NULL, *msg = NULL;
    int port = 22, vport = 22;
    strbuf *sb;

    if (st->ck < 0 || st->cd < 0)
        return;
    d = &st->k[st->ck].d[st->cd];
    if (d->match == KAR_MATCH_CA_STORE) {
        kr_lookup_ca(hwnd, st, d);
        return;
    }
    if (!kr_split_host(d->host, &host, &port)) {
        kr_status(hwnd, KT_KARULES_HOST_EMPTY, true);
        SetFocus(GetDlgItem(hwnd, IDC_KR_HOST));
        return;
    }
    if (!kar_pattern_narrow_enough(d->host)) {
        /* the editor's limit: a pattern keeps a fixed domain */
        sfree(host);
        kr_status(hwnd, KT_KARULES_PATTERN_TOO_BROAD, true);
        SetFocus(GetDlgItem(hwnd, IDC_KR_HOST));
        return;
    }
    kr_match_follow_host(d);
    if (d->match == KAR_MATCH_CA_DROPPED) {
        sfree(host);
        kr_status(hwnd, KT_KARULES_DROPPED_FIX, true);
        SetFocus(GetDlgItem(hwnd, IDC_KR_MATCH));
        return;
    }
    kh_seen = kageant_kh_damage_seen;   /* KiTTY: known_hosts not used */
    if (d->match == KAR_MATCH_STORED_NOW ||
        d->match == KAR_MATCH_STORED_LATER) {
        /* every key stored now under a name the pattern matches; for
         * "Checked at each login: any matching host" a snapshot that may be empty */
        nt = kageant_dest_lookup_pattern(host, port, &ft);
    } else {
        nt = kageant_dest_lookup(host, port, &ft);
    }
    if (!nt && d->match != KAR_MATCH_STORED_LATER) {
        /* KiTTY: nothing found while known_hosts went unused (a NUL byte
         * in it): that reason in place of the no-keys text */
        if (kageant_kh_damage_seen != kh_seen && kageant_kh_damage_path)
            msg = dupprintf(KT_KARULES_KH_DAMAGED_FMT,
                            kageant_kh_damage_line, kageant_kh_damage_path);
        else
            msg = dupprintf(kageant_readknownhosts_get() ?
                            KT_KARULES_NO_KEYS_KH_FMT :
                            KT_KARULES_NO_KEYS_FMT, d->host);
        goto out;
    }
    if (*d->via) {
        if (!kr_split_host(d->via, &via, &vport) ||
            (nf = kageant_dest_lookup(via, vport, &ff)) == 0) {
            msg = dupprintf(kageant_readknownhosts_get() ?
                            KT_KARULES_NO_KEYS_KH_FMT : KT_KARULES_NO_KEYS_FMT,
                            d->via);
            goto out;
        }
    }
    kar_hop_free(&d->to);
    kar_hop_free(&d->from);
    for (size_t i = 0; i < nt; i++)
        kar_hop_add_key(&d->to, ptrlen_from_strbuf(ft[i].blob), ft[i].is_ca);
    for (size_t i = 0; i < nf; i++)
        kar_hop_add_key(&d->from, ptrlen_from_strbuf(ff[i].blob),
                        ff[i].is_ca);
    d->looked_up = true;
    d->edited = true;
    kr_tree_attrs(GetDlgItem(hwnd, IDC_KR_TREE), d, st->ck, st->cd);
    kr_show(hwnd, st);
    /* the panel again, now with where each key was found */
    sb = strbuf_new();
    kr_keys_text(sb, &d->to, ft, nt);
    if (nf) {
        char *t = dupprintf(KT_KARULES_KEYS_VIA_FMT, d->via);
        put_fmt(sb, "\r\n\r\n%s\r\n", t);
        sfree(t);
        {
            strbuf *vb = strbuf_new();
            kr_keys_text(vb, &d->from, ff, nf);
            put_datapl(sb, ptrlen_from_strbuf(vb));
            strbuf_free(vb);
        }
    }
    if (!nt)
        put_dataz(sb, KT_KARULES_KEYS_LATER);
    SetDlgItemText(hwnd, IDC_KR_KEYS, sb->s);
    strbuf_free(sb);
    msg = nt ? dupprintf(KT_KARULES_FOUND_FMT, (int)nt, d->host)
             : dupprintf(KT_KARULES_LATER_NONE_FMT, d->host);
    kr_status(hwnd, msg, false);
    sfree(msg);
    msg = NULL;
  out:
    if (msg) {
        kr_status(hwnd, msg, true);
        sfree(msg);
    }
    kageant_dest_found_free(ft, nt);
    kageant_dest_found_free(ff, nf);
    sfree(host);
    sfree(via);
}

/* The first destination whose host is a pattern without a fixed domain of
 * two labels (kr_dest_too_broad): false with *bk, *bd set to it. */
static bool kr_patterns_ok(const struct kr_state *st, int *bk, int *bd)
{
    for (size_t i = 0; i < st->n; i++)
        for (size_t j = 0; j < st->k[i].n; j++)
            if (kr_dest_too_broad(&st->k[i].d[j])) {
                *bk = (int)i;
                *bd = (int)j;
                return false;
            }
    return true;
}

/* The first destination that still holds the dropped "Host CA only"
 * choice: false with *bk, *bd set to it. */
static bool kr_dropped_ok(const struct kr_state *st, int *bk, int *bd)
{
    for (size_t i = 0; i < st->n; i++)
        for (size_t j = 0; j < st->k[i].n; j++)
            if (st->k[i].d[j].match == KAR_MATCH_CA_DROPPED) {
                *bk = (int)i;
                *bd = (int)j;
                return false;
            }
    return true;
}

/* The editor's state as a store, on top of the store it was opened from.
 * false with *bk, *bd naming a destination not looked up (a CA
 * destination: no CA picked). A destination new or changed here gets the
 * origin "Set in the rule editor", the others keep theirs. */
static bool kr_to_store(struct kr_state *st, kar_store *out, int *bk,
                        int *bd)
{
    kar_origin ed;
    memset(&ed, 0, sizeof(ed));
    ed.kind = KAR_ORIGIN_EDITOR;
    ed.when = (uint64_t)time(NULL);
    kar_store_copy(out, st->base);
    for (size_t i = 0; i < st->n; i++) {
        struct kr_key *k = &st->k[i];
        kar_store_unlink_key(out, k->fp);
        for (size_t j = 0; j < k->n; j++) {
            struct kr_dest *d = &k->d[j];
            char *host = NULL;
            int port;
            kar_rule r;
            unsigned id;
            bool ca = d->match == KAR_MATCH_CA_STORE;
            kr_match_follow_host(d);
            if (!d->looked_up ||
                (!ca && !d->to.nkeys && d->match != KAR_MATCH_STORED_LATER) ||
                (ca ? !*d->host : !kr_split_host(d->host, &host, &port)) ||
                (*d->via && !d->from.nkeys)) {
                sfree(host);
                *bk = (int)i;
                *bd = (int)j;
                return false;
            }
            memset(&r, 0, sizeof(r));
            if (!ca)
                kar_hop_copy(&r.to, &d->to);
            kar_hop_copy(&r.from, &d->from);
            sfree(r.to.host);
            /* the host as typed, its port kept: the tree, Key details and a
             * later look-up (the editor's, "Look up again") use the port;
             * the login decision stays on the host keys */
            r.to.host = ca ? dupstr(d->host) : kr_host_as_typed(d->host);
            sfree(host);
            sfree(r.to.user);
            r.to.user = *d->user ? dupstr(d->user) : NULL;
            r.to.match = d->match;
            r.to.flags = ca && d->ignore_port ? KAR_HOP_IGNORE_PORT : 0;
            sfree(r.from.user);
            r.from.user = NULL;
            sfree(r.from.host);
            r.from.host = NULL;
            if (*d->via) {
                char *vh = NULL;
                int vp;
                if (kr_split_host(d->via, &vh, &vp))
                    r.from.host = kr_host_as_typed(d->via);
                sfree(vh);
            }
            if (!r.from.host) {
                kar_hop_free(&r.from);
            }
            id = kar_store_dest_for(out, &r);
            kar_hop_free(&r.from);
            kar_hop_free(&r.to);
            if (id)
                kar_store_link_origin(out, k->fp, id,
                                      d->forward ? KAR_LINK_FORWARD : 0,
                                      d->edited ? &ed : &d->origin);
        }
        if (k->n)
            kar_store_note_key(out, k->fp, k->comment,
                               ptrlen_from_strbuf(k->blob));
    }
    return true;
}

/* Are two keys' compiled rules the same (NULL = no rule)? */
static bool kr_rules_same(const kar_rules *a, const kar_rules *b)
{
    size_t na = a ? a->n : 0, nb = b ? b->n : 0;
    if (na != nb)
        return false;
    for (size_t i = 0; i < na; i++)
        if (!kar_rule_equal(&a->v[i], &b->v[i]))
            return false;
    return true;
}

/* One record (event 116) per key whose rules OK changed: the keys of the
 * store after OK, then the keys only the one before held (all their rules
 * removed). An unchanged key gets none. */
static void kr_audit_one(const kar_store *before, const kar_store *after,
                         const char *fp, const char *comment)
{
    kar_rules *a = kar_store_rules(before, fp);
    kar_rules *b = kar_store_rules(after, fp);
    if (!kr_rules_same(a, b))
        kageant_audit_rules(fp, comment);
    kar_rules_free(a);
    kar_rules_free(b);
}

static void kr_audit_changes(const kar_store *before, const kar_store *after)
{
    for (size_t i = 0; i < after->nkeys; i++)
        kr_audit_one(before, after, after->keys[i].fp,
                     after->keys[i].comment);
    for (size_t i = 0; i < before->nkeys; i++)
        if (!kar_store_key(after, before->keys[i].fp))
            kr_audit_one(before, after, before->keys[i].fp,
                         before->keys[i].comment);
}

/* "Add destination": a new destination of either kind on the selected
 * key. CA: refused with a status line when the CA store holds none. */
static void kr_add(HWND hwnd, struct kr_state *st, bool ca)
{
    struct kr_key *k;
    struct kr_dest *d;
    if (st->ck < 0)
        return;
    k = &st->k[st->ck];
    if (k->n >= KAR_MAX_RULES) {
        kr_status(hwnd, KT_KARULES_TOO_MANY, true);
        return;
    }
    if (ca && !st->cas.n) {
        kr_status(hwnd, KT_KARULES_CA_NONE, true);
        return;
    }
    d = kr_dest_add(k);
    if (ca)
        d->match = KAR_MATCH_CA_STORE;
    st->cd = (int)k->n - 1;
    kr_tree_build(hwnd, st);
    kr_show(hwnd, st);
    kr_status(hwnd, ca ? KT_KARULES_CA_PICK : KT_KARULES_EDITOR_HINT, false);
    SetFocus(GetDlgItem(hwnd, ca ? IDC_KR_CA : IDC_KR_HOST));
}

static INT_PTR CALLBACK KeyRulesProc(HWND hwnd, UINT msg, WPARAM wParam,
                                     LPARAM lParam)
{
    struct kr_state *st =
        (struct kr_state *)GetWindowLongPtr(hwnd, GWLP_USERDATA);

    switch (msg) {
      case WM_INITDIALOG: {
        static const struct kitty_theme_row rows[] = {
            {IDC_KR_HOST, {IDC_KR_HOST_LBL, 0}},
            {IDC_KR_CA, {IDC_KR_CA_LBL, 0}},
            {IDC_KR_MATCH, {IDC_KR_MATCH_LBL, 0}},
            {IDC_KR_USER, {IDC_KR_USER_LBL, 0}},
            {IDC_KR_VIA,  {IDC_KR_VIA_LBL, 0}},
        };
        static const char *const matches[] = {   /* kr_match_choices */
            KT_KARULES_MATCH_NOW, KT_KARULES_MATCH_LATER,
        };
        const char *damage = kageant_rules_damage_text();
        char *t;

        kageant_set_window_icon(hwnd);
        t = kitty_title_compose(KT_CAP_KA_KEY_RULES, kitty_inifile_portable(),
                                restricted_acl(), false);
        SetWindowText(hwnd, t);
        sfree(t);
        st = kr_state_new((const struct kr_open *)lParam);
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)st);
        SendDlgItemMessage(hwnd, IDC_KR_USER, EM_LIMITTEXT, KAR_MAX_USER, 0);
        SendDlgItemMessage(hwnd, IDC_KR_HOST, EM_LIMITTEXT, KAR_MAX_HOST, 0);
        SendDlgItemMessage(hwnd, IDC_KR_VIA, EM_LIMITTEXT, KAR_MAX_HOST, 0);
        for (size_t i = 0; i < lenof(matches); i++)
            SendDlgItemMessage(hwnd, IDC_KR_MATCH, CB_ADDSTRING, 0,
                               (LPARAM)matches[i]);
        /* the CAs of the CA store, for "All servers of a host CA" */
        for (size_t i = 0; i < st->cas.n; i++)
            SendDlgItemMessageA(hwnd, IDC_KR_CA, CB_ADDSTRING, 0,
                                (LPARAM)st->cas.v[i].name);
        kitty_theme_mark_ink(GetDlgItem(hwnd, IDC_KR_MATCH_WARN),
                             KITTY_INK_WARN);
        kitty_theme_align_rows(hwnd, rows, lenof(rows));
        kr_tree_build(hwnd, st);
        kr_show(hwnd, st);
        if (damage) {
            t = dupprintf(KT_KARULES_EDITOR_DAMAGED_FMT, damage);
            kr_status(hwnd, t, true);
            sfree(t);
        } else {
            int bk, bd;
            if (!kr_dropped_ok(st, &bk, &bd))
                kr_status(hwnd, KT_KARULES_DROPPED_FIX, true);
            else if (kr_patterns_ok(st, &bk, &bd))
                kr_status(hwnd, KT_KARULES_EDITOR_HINT, false);
            else
                kr_status(hwnd, KT_KARULES_PATTERN_TOO_BROAD, true);
        }
        anchored_capture(hwnd, keyrules_anchors, lenof(keyrules_anchors),
                         keyrules_baserects, &keyrules_basesize,
                         &keyrules_minsize);
        keyrules_layout_ready = true;
        kitty_auxpos_apply(hwnd, KR_DLGPOS_KA_KEYRULES,
                           GetWindow(hwnd, GW_OWNER), 0);
        return 1;
      }
      case WM_SIZE:
        if (keyrules_layout_ready && wParam != SIZE_MINIMIZED)
            anchored_relayout(hwnd, keyrules_anchors,
                              lenof(keyrules_anchors), keyrules_baserects,
                              keyrules_basesize);
        return 0;
      case WM_GETMINMAXINFO:
        if (keyrules_layout_ready && keyrules_minsize.cx) {
            MINMAXINFO *mmi = (MINMAXINFO *)lParam;
            mmi->ptMinTrackSize.x = keyrules_minsize.cx;
            mmi->ptMinTrackSize.y = keyrules_minsize.cy;
        }
        return 0;
      case WM_HELP:
        /* KiTTY: F1 - the manual's section on restricting a key */
        launch_help(hwnd, WINHELP_CTX_pageant_restrict);
        return 1;
      case WM_NOTIFY: {
        LPNMHDR nh = (LPNMHDR)lParam;
        if (!st || nh->idFrom != IDC_KR_TREE)
            return 0;
        if (nh->code == NM_CUSTOMDRAW) {
            /* the selected row stays highlighted while the fields have
             * the focus (dialog.c does the same for the config tree) */
            SetWindowLongPtr(hwnd, DWLP_MSGRESULT,
                             kitty_theme_tree_customdraw(
                                 (LPNMTVCUSTOMDRAW)lParam));
            return 1;
        }
        if (nh->code == TVN_SELCHANGEDA || nh->code == TVN_SELCHANGEDW) {
            LPARAM lp = ((LPNMTREEVIEWA)lParam)->itemNew.lParam;
            int ki = (int)(lp >> 16), di = (int)(lp & 0xFFFF) - 1;
            if (st->loading || (ki == st->ck && di == st->cd))
                return 0;
            st->ck = ki;
            st->cd = di;
            kr_show(hwnd, st);
        }
        return 0;
      }
      case WM_COMMAND:
        if (!st)
            return 0;
        switch (LOWORD(wParam)) {
          case IDC_KR_HOST:
          case IDC_KR_USER:
          case IDC_KR_VIA:
            if (HIWORD(wParam) == EN_CHANGE && !st->loading &&
                st->ck >= 0 && st->cd >= 0) {
                struct kr_dest *d = &st->k[st->ck].d[st->cd];
                char **field = LOWORD(wParam) == IDC_KR_HOST ? &d->host :
                               LOWORD(wParam) == IDC_KR_USER ? &d->user :
                                                               &d->via;
                char *label;
                sfree(*field);
                *field = kr_field(hwnd, LOWORD(wParam));
                d->edited = true;
                if (LOWORD(wParam) == IDC_KR_HOST) {
                    char cur[128];
                    kr_match_follow_host(d);
                    kr_match_ui(hwnd, st, d);
                    GetDlgItemTextA(hwnd, IDC_KR_STATUS, cur, sizeof(cur));
                    if (kr_dest_too_broad(d))
                        kr_status(hwnd, KT_KARULES_PATTERN_TOO_BROAD, true);
                    else if (!strcmp(cur, KT_KARULES_PATTERN_TOO_BROAD))
                        kr_status(hwnd, KT_KARULES_EDITOR_HINT, false);
                }
                if (LOWORD(wParam) != IDC_KR_USER && d->looked_up) {
                    /* the keys were found for the old name (a CA
                     * destination has none of its own: its via host's) */
                    d->looked_up = false;
                    if (d->match != KAR_MATCH_CA_STORE)
                        kar_hop_free(&d->to);
                    kar_hop_free(&d->from);
                    SetDlgItemText(hwnd, IDC_KR_KEYS,
                                   KT_KARULES_KEYS_NOT_LOOKED_UP);
                }
                label = kr_dest_label(d);
                {
                    TVITEMA it;
                    memset(&it, 0, sizeof(it));
                    it.mask = TVIF_TEXT;
                    it.hItem = d->item;
                    it.pszText = label;
                    SendDlgItemMessageA(hwnd, IDC_KR_TREE, TVM_SETITEMA, 0,
                                        (LPARAM)&it);
                }
                sfree(label);
                st->loading = true;
                kr_tree_attrs(GetDlgItem(hwnd, IDC_KR_TREE), d, st->ck,
                              st->cd);
                st->loading = false;
            }
            return 0;
          case IDC_KR_FORWARD:
            if (HIWORD(wParam) == BN_CLICKED && st->ck >= 0 && st->cd >= 0) {
                struct kr_dest *d = &st->k[st->ck].d[st->cd];
                d->forward = IsDlgButtonChecked(hwnd, IDC_KR_FORWARD) ==
                             BST_CHECKED;
                d->edited = true;
                st->loading = true;
                kr_tree_attrs(GetDlgItem(hwnd, IDC_KR_TREE), d, st->ck,
                              st->cd);
                st->loading = false;
            }
            return 0;
          case IDC_KR_CA_IGNORE_PORT:
            /* a CA destination: the port of a client that sends none */
            if (HIWORD(wParam) == BN_CLICKED && !st->loading &&
                st->ck >= 0 && st->cd >= 0) {
                struct kr_dest *d = &st->k[st->ck].d[st->cd];
                char *label;
                TVITEMA it;
                if (d->match != KAR_MATCH_CA_STORE)
                    return 0;
                d->ignore_port = IsDlgButtonChecked(
                    hwnd, IDC_KR_CA_IGNORE_PORT) == BST_CHECKED;
                d->edited = true;
                label = kr_dest_label(d);
                memset(&it, 0, sizeof(it));
                it.mask = TVIF_TEXT;
                it.hItem = d->item;
                it.pszText = label;
                SendDlgItemMessageA(hwnd, IDC_KR_TREE, TVM_SETITEMA, 0,
                                    (LPARAM)&it);
                sfree(label);
                st->loading = true;
                kr_tree_attrs(GetDlgItem(hwnd, IDC_KR_TREE), d, st->ck,
                              st->cd);
                st->loading = false;
            }
            return 0;
          case IDC_KR_MATCH:
            if (HIWORD(wParam) == CBN_SELCHANGE && !st->loading &&
                st->ck >= 0 && st->cd >= 0) {
                struct kr_dest *d = &st->k[st->ck].d[st->cd];
                LRESULT sel = SendDlgItemMessage(hwnd, IDC_KR_MATCH,
                                                 CB_GETCURSEL, 0, 0);
                if (sel >= 0 && sel < (LRESULT)lenof(kr_match_choices) &&
                    d->match != kr_match_choices[sel]) {
                    d->match = kr_match_choices[sel];
                    d->edited = true;
                    /* the keys depend on the choice: look them up again */
                    if (d->looked_up) {
                        d->looked_up = false;
                        kar_hop_free(&d->to);
                        SetDlgItemText(hwnd, IDC_KR_KEYS,
                                       KT_KARULES_KEYS_NOT_LOOKED_UP);
                    }
                    kr_match_ui(hwnd, st, d);
                    st->loading = true;
                    kr_tree_attrs(GetDlgItem(hwnd, IDC_KR_TREE), d, st->ck,
                                  st->cd);
                    st->loading = false;
                }
            }
            return 0;
          case IDC_KR_CA:
            /* a CA of the CA store for a CA destination */
            if (HIWORD(wParam) == CBN_SELCHANGE && !st->loading &&
                st->ck >= 0 && st->cd >= 0) {
                struct kr_dest *d = &st->k[st->ck].d[st->cd];
                LRESULT sel = SendDlgItemMessage(hwnd, IDC_KR_CA,
                                                 CB_GETCURSEL, 0, 0);
                if (d->match == KAR_MATCH_CA_STORE && sel >= 0 &&
                    (size_t)sel < st->cas.n) {
                    char *label;
                    TVITEMA it;
                    /* another CA: its own decision on the port */
                    if (strcmp(d->host, st->cas.v[sel].name))
                        d->ignore_port = false;
                    sfree(d->host);
                    d->host = dupstr(st->cas.v[sel].name);
                    d->looked_up = true;
                    d->edited = true;
                    label = kr_dest_label(d);
                    memset(&it, 0, sizeof(it));
                    it.mask = TVIF_TEXT;
                    it.hItem = d->item;
                    it.pszText = label;
                    SendDlgItemMessageA(hwnd, IDC_KR_TREE, TVM_SETITEMA, 0,
                                        (LPARAM)&it);
                    sfree(label);
                    st->loading = true;
                    kr_tree_attrs(GetDlgItem(hwnd, IDC_KR_TREE), d, st->ck,
                                  st->cd);
                    st->loading = false;
                    kr_show(hwnd, st);
                    kr_status(hwnd, KT_KARULES_EDITOR_HINT, false);
                }
            }
            return 0;
          case IDC_KR_LOOKUP:
            kr_lookup(hwnd, st);
            return 0;
          case IDC_KR_ADD:
            /* the two kinds, in a menu under the button */
            if (st->ck >= 0) {
                HMENU m = CreatePopupMenu();
                RECT br;
                int cmd;
                AppendMenuA(m, MF_STRING, IDC_KR_ADD_HOST,
                            KT_KARULES_KIND_HOST);
                AppendMenuA(m, MF_STRING, IDC_KR_ADD_CA, KT_KARULES_KIND_CA);
                GetWindowRect(GetDlgItem(hwnd, IDC_KR_ADD), &br);
                cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN |
                                     TPM_TOPALIGN | TPM_RIGHTBUTTON,
                                     br.left, br.bottom, 0, hwnd, NULL);
                DestroyMenu(m);
                if (cmd == IDC_KR_ADD_HOST || cmd == IDC_KR_ADD_CA)
                    kr_add(hwnd, st, cmd == IDC_KR_ADD_CA);
            }
            return 0;
          case IDC_KR_ADD_HOST:
          case IDC_KR_ADD_CA:
            /* the menu's commands, also reachable as messages */
            kr_add(hwnd, st, LOWORD(wParam) == IDC_KR_ADD_CA);
            return 0;
          case IDC_KR_REMOVE:
            if (st->ck >= 0) {
                struct kr_key *k = &st->k[st->ck];
                if (st->cd >= 0) {
                    kr_dest_free(&k->d[st->cd]);
                    memmove(&k->d[st->cd], &k->d[st->cd + 1],
                            (k->n - st->cd - 1) * sizeof(*k->d));
                    k->n--;
                } else {
                    /* the key: every destination, so it is unrestricted */
                    for (size_t j = 0; j < k->n; j++)
                        kr_dest_free(&k->d[j]);
                    k->n = 0;
                }
                st->cd = -1;
                kr_tree_build(hwnd, st);
                kr_show(hwnd, st);
            }
            return 0;
          case IDOK: {
            kar_store *ns = kar_store_new();
            int bk = -1, bd = -1;
            char *err, *aside = NULL;
            bool applied = false;
            if (!kr_dropped_ok(st, &bk, &bd)) {
                kar_store_free(ns);
                st->ck = bk;
                st->cd = bd;
                kr_tree_build(hwnd, st);
                kr_show(hwnd, st);
                kr_status(hwnd, KT_KARULES_DROPPED_FIX, true);
                SetFocus(GetDlgItem(hwnd, IDC_KR_MATCH));
                return 0;
            }
            if (!kr_patterns_ok(st, &bk, &bd)) {
                kar_store_free(ns);
                st->ck = bk;
                st->cd = bd;
                kr_tree_build(hwnd, st);
                kr_show(hwnd, st);
                kr_status(hwnd, KT_KARULES_PATTERN_TOO_BROAD, true);
                SetFocus(GetDlgItem(hwnd, IDC_KR_HOST));
                return 0;
            }
            if (!kr_to_store(st, ns, &bk, &bd)) {
                const struct kr_dest *bad = &st->k[bk].d[bd];
                char *t = (bad->match == KAR_MATCH_CA_STORE && !*bad->host) ?
                    dupstr(KT_KARULES_CA_PICK) :
                    dupprintf(KT_KARULES_NOT_LOOKED_UP_FMT,
                              (*bad->via && !bad->from.nkeys) ? bad->via :
                              *bad->host ? bad->host :
                              KT_KARULES_TREE_NEW_DEST);
                kar_store_free(ns);
                st->ck = bk;
                st->cd = bd;
                kr_tree_build(hwnd, st);
                kr_show(hwnd, st);
                kr_status(hwnd, t, true);
                sfree(t);
                return 0;
            }
            /* KiTTY: the store before OK, for the records of the keys whose
             * rules this OK changes (event 116) */
            kar_store *before = kar_store_new();
            kar_store_copy(before, kar_store_get());
            err = kageant_rules_replace(ns, &aside, &applied);
            kar_store_free(ns);
            if (applied)
                kr_audit_changes(before, kar_store_get());
            kar_store_free(before);
            if (aside) {
                char *t = dupprintf(KT_KARULES_KEPT_ASIDE_FMT, aside);
                MessageBox(hwnd, t, KT_CAP_KA_KEY_RULES,
                           MB_ICONINFORMATION | MB_OK);
                sfree(t);
                sfree(aside);
            }
            if (err) {
                MessageBox(hwnd, err, KT_CAP_KA_RULES_NOT_SAVED,
                           MB_ICONWARNING | MB_OK);
                sfree(err);
            }
            if (!applied)
                return 0;             /* the dialog stays: nothing changed */
            keylist_update();
            kitty_auxpos_save(hwnd, KR_DLGPOS_KA_KEYRULES);
            EndDialog(hwnd, 1);
            return 0;
          }
          case IDCANCEL:
            kitty_auxpos_save(hwnd, KR_DLGPOS_KA_KEYRULES);
            EndDialog(hwnd, 0);
            return 0;
        }
        return 0;
      case WM_CLOSE:
        kitty_auxpos_save(hwnd, KR_DLGPOS_KA_KEYRULES);
        EndDialog(hwnd, 0);
        return 0;
      case WM_DESTROY:
        if (st) {
            kr_state_free(st);
            SetWindowLongPtr(hwnd, GWLP_USERDATA, 0);
        }
        keyrules_layout_ready = false;
        return 0;
    }
    return 0;
}

/* Open the editor on a key (blob; empty = only the keys with rules).
 * true when its OK changed the rules. */
static bool keyrules_open(HWND owner, ptrlen blob, const char *comment)
{
    struct kr_open op;
    op.blob = blob;
    op.comment = comment;
    return DialogBoxParam(hinst, MAKEINTRESOURCE(IDD_KEYRULES), owner,
                          KeyRulesProc, (LPARAM)&op) == 1;
}

/* The key details' "Destinations:" list: "any - ...", the count and one
 * line per destination as the rule store holds them, or the damaged
 * file's note. */
static void keydetail_show_dest(HWND hwnd, ptrlen blob, int ssh_version)
{
    char *fp, *lines, *head, *t;
    size_t n = 0;
    if (!blob.len || ssh_version != 2) {
        SetDlgItemText(hwnd, IDC_KEYDETAIL_DEST, KT_KAKEYS_DEST_ANY);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYDETAIL_RESTRICT), FALSE);
        return;
    }
    if (kageant_rules_damage_text()) {
        SetDlgItemText(hwnd, IDC_KEYDETAIL_DEST, KT_KAKEYS_DEST_DAMAGED);
        return;
    }
    fp = kar_key_fp(blob);
    lines = kar_store_dest_lines(kar_store_get(), fp, &n);
    sfree(fp);
    if (!lines) {
        SetDlgItemText(hwnd, IDC_KEYDETAIL_DEST, KT_KAKEYS_DEST_ANY);
        return;
    }
    head = (n == 1) ? dupstr(KT_KAKEYS_DEST_COUNT1)
                    : dupprintf(KT_KAKEYS_DEST_COUNT_FMT, (int)n);
    t = dupprintf("%s\r\n%s", head, lines);
    SetDlgItemText(hwnd, IDC_KEYDETAIL_DEST, t);
    sfree(t);
    sfree(head);
    sfree(lines);
}

/* KiTTY: one line of Key details' Certificates list; level (0 normal, 1
 * amber, 2 red) rides in the row's lParam for the custom draw */
static void keydetail_cert_row(HWND lv, const char *label, const char *value,
                               int level)
{
    LVITEM lvi;
    int row;
    memset(&lvi, 0, sizeof(lvi));
    lvi.mask = LVIF_TEXT | LVIF_PARAM;
    lvi.iItem = ListView_GetItemCount(lv);
    lvi.pszText = (char *)label;
    lvi.lParam = level;
    row = ListView_InsertItem(lv, &lvi);
    ListView_SetItemText(lv, row, 1, (char *)value);
}

/* KiTTY: Key details' Certificates list: one block per certificate of the
 * row's key (the agent's identities of the same private key) - CA,
 * principals, validity, state, critical options - the state marked as in
 * the key list's Certificate column */
static void keydetail_show_certs(HWND hwnd,
                                 const struct keylist_display_data *disp)
{
    HWND lv = GetDlgItem(hwnd, IDC_KEYDETAIL_CERTS);
    uint64_t now = (uint64_t)time(NULL);
    int64_t tz = kageant_tzoff();
    LVCOLUMN col;
    RECT r;
    int w0;

    ListView_SetExtendedListViewStyle(lv, LVS_EX_FULLROWSELECT |
                                      LVS_EX_LABELTIP | LVS_EX_DOUBLEBUFFER);
    r.left = r.top = r.bottom = 0;
    r.right = 64;
    MapDialogRect(hwnd, &r);
    w0 = r.right;
    memset(&col, 0, sizeof(col));
    col.mask = LVCF_WIDTH;
    col.cx = w0;
    ListView_InsertColumn(lv, 0, &col);
    GetClientRect(lv, &r);
    col.cx = r.right - w0 - GetSystemMetrics(SM_CXVSCROLL);
    if (col.cx < 60)
        col.cx = 60;
    ListView_InsertColumn(lv, 1, &col);

    if (!disp->ncerts) {
        keydetail_cert_row(lv, KT_KACERT_NONE, "", 0);
        return;
    }
    for (size_t i = 0; i < disp->ncerts; i++) {
        const kcert_info *ci = &disp->certs[i];
        int days, st = kcert_state(ci, now, tz, &days);
        bool from = ci->valid_after != 0;
        bool until = ci->valid_before != UINT64_MAX;
        char *a = from ? kageant_cert_date(ci->valid_after, hwnd) : NULL;
        char *b = until ? kageant_cert_date(ci->valid_before, hwnd) : NULL;
        char *v = from && until ? dupprintf(KT_KACERT_VALID_RANGE_FMT, a, b) :
                  from ? dupprintf(KT_KACERT_VALID_FROM_FMT, a) :
                  until ? dupprintf(KT_KACERT_VALID_UNTIL_FMT, b) :
                  dupstr(KT_KACERT_VALID_ALWAYS);
        char *s = st == KCERT_VALID ? dupstr(KT_KACERT_STATUS_VALID) :
                  kcert_state_text(ci, st, days, kageant_cert_date, NULL);
        /* a head row only to tell several certificates apart */
        char *h = disp->ncerts == 1 ? NULL :
                  dupprintf(KT_KACERT_DETAIL_HEAD_FMT, (unsigned)(i + 1),
                            (unsigned)disp->ncerts);
        if (h)
            keydetail_cert_row(lv, h, "", 0);
        keydetail_cert_row(lv, KT_KACERT_DETAIL_CA, ci->ca_fp, 0);
        keydetail_cert_row(lv, KT_KACERT_DETAIL_PRINCIPALS,
                           *ci->principals ? ci->principals : KT_KACERT_NONE,
                           0);
        keydetail_cert_row(lv, KT_KACERT_DETAIL_VALID, v, 0);
        keydetail_cert_row(lv, KT_KACERT_DETAIL_STATUS, s,
                           kcert_state_level(st));
        if (*ci->critical)
            keydetail_cert_row(lv, KT_KACERT_DETAIL_CRITICAL, ci->critical, 0);
        sfree(h);
        sfree(s);
        sfree(v);
        sfree(a);
        sfree(b);
    }
}

static INT_PTR CALLBACK KeyDetailsProc(HWND hwnd, UINT msg,
                                       WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
      case WM_INITDIALOG: {
        struct keylist_display_data *disp =
            (struct keylist_display_data *)lParam;

        kageant_set_window_icon(hwnd);
        {
            char *t = kitty_title_compose(KT_CAP_KA_KEY_DETAILS,
                                          kitty_inifile_portable(),
                                          restricted_acl(), false);
            SetWindowText(hwnd, t);
            sfree(t);
        }

        char *key = dupprintf("%.*s%s%.*s%s",
                              (int)disp->alg->len, disp->alg->s,
                              disp->bits->len ? " " : "",
                              (int)disp->bits->len, disp->bits->s,
                              disp->bits->len ? " bits" : "");
        SetDlgItemText(hwnd, IDC_KEYDETAIL_KEY, key);
        sfree(key);

        if (disp->forwarded) {
            /* a key another agent holds: its holder in place of a state */
            char *held = dupprintf(KT_KAKEYS_DETAIL_HELDBY_FMT,
                                   disp->heldby ? disp->heldby : "");
            SetDlgItemText(hwnd, IDC_KEYDETAIL_STATE, held);
            sfree(held);
        } else
        SetDlgItemText(hwnd, IDC_KEYDETAIL_STATE,
                       disp->state == KEYSTATE_ENCRYPTED ?
                           KT_KAKEYS_DETAIL_ENCRYPTED :
                       disp->state == KEYSTATE_REENCRYPTABLE ?
                           KT_KAKEYS_DETAIL_REENCRYPTABLE :
                       disp->state == KEYSTATE_MISSING ?
                           KT_KAKEYS_DETAIL_MISSING :
                       disp->state == KEYSTATE_FAILED ?
                           KT_KAKEYS_DETAIL_FAILED :
                       disp->state == KEYSTATE_MISMATCH ?
                           KT_KAKEYS_DETAIL_MISMATCH :
                       disp->state == KEYSTATE_UNVERIFIED ?
                           KT_KAKEYS_DETAIL_UNVERIFIED :
                           KT_KAKEYS_DETAIL_LOADED);

        {
            /* All fingerprint forms at once, SHA-256 first. A certificate
             * form is shown only when it differs from the plain one, i.e.
             * the key carries a certificate. */
            static const struct {
                FingerprintType t, plain;
                const char *label;
            } fporder[] = {
                {SSH_FPTYPE_SHA256, SSH_FPTYPE_SHA256, KT_KAKEYS_FP_SHA256},
                {SSH_FPTYPE_MD5, SSH_FPTYPE_MD5, KT_KAKEYS_FP_MD5},
                {SSH_FPTYPE_SHA256_CERT, SSH_FPTYPE_SHA256,
                 KT_KAKEYS_FP_SHA256_CERT},
                {SSH_FPTYPE_MD5_CERT, SSH_FPTYPE_MD5, KT_KAKEYS_FP_MD5_CERT},
            };
            strbuf *sb = strbuf_new();
            for (size_t i = 0; i < lenof(fporder); i++) {
                const char *f = disp->fp_full[fporder[i].t];
                const char *pf = disp->fp_full[fporder[i].plain];
                if (!f)
                    continue;
                if (fporder[i].t != fporder[i].plain && pf && !strcmp(f, pf))
                    continue;
                if (sb->len)
                    put_dataz(sb, "\r\n");
                put_dataz(sb, fporder[i].label);
                put_dataz(sb, disp->fp_full[fporder[i].t]);
            }
            /* A not-loaded entry has no live key to fingerprint; show what
             * the startup list recorded when it was last saved, if anything. */
            if (!sb->len && disp->hash->len) {
                put_dataz(sb, KT_KAKEYS_FP_RECORDED);
                put_dataz(sb, disp->hash->s);
            }
            SetDlgItemText(hwnd, IDC_KEYDETAIL_FPS, sb->s);
            strbuf_free(sb);
        }

        SetDlgItemText(hwnd, IDC_KEYDETAIL_COMMENT, disp->comment->s);
        keydetail_show_certs(hwnd, disp);

        if (disp->forwarded) {
            /* no file of kageant's: the other agent holds the key */
            SetDlgItemText(hwnd, IDC_KEYDETAIL_PATHS, "");
        } else if (disp->pending) {
            /* The stored path IS the identity of a not-loaded entry. */
            SetDlgItemText(hwnd, IDC_KEYDETAIL_PATHS, disp->pendpath);
        } else {
            /* kageant_paths_of_blob separates entries with "\n    " for the
             * old MessageBox layout; an edit control wants plain CRLFs. */
            char *paths = disp->blob->len ?
                kageant_paths_of_blob_annotated(ptrlen_from_strbuf(disp->blob))
                : NULL;
            if (paths) {
                strbuf *sb = strbuf_new();
                for (const char *p = paths; *p; p++) {
                    if (*p == '\n') {
                        put_dataz(sb, "\r\n");
                        while (p[1] == ' ')
                            p++;
                    } else {
                        put_byte(sb, *p);
                    }
                }
                SetDlgItemText(hwnd, IDC_KEYDETAIL_PATHS, sb->s);
                strbuf_free(sb);
                sfree(paths);
            } else {
                SetDlgItemText(hwnd, IDC_KEYDETAIL_PATHS,
                               KT_KAKEYS_PATHS_UNKNOWN);
            }
        }

        /* The key's tracked file path, kept in the window's user data for the
         * load-mode checkbox (any tracked key, pending ones included).
         * Decrypt/Re-encrypt now live on the key-list window's single action
         * button, not here. */
        char *keypath = NULL;
        if (disp->forwarded)
            keypath = NULL;                 /* not a key kageant loaded */
        else if (disp->pending)
            keypath = dupstr(disp->pendpath);
        else if (disp->blob->len)
            keypath = kageant_file_of_blob(ptrlen_from_strbuf(disp->blob));
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)keypath);

        /* KiTTY: how this key will be added the NEXT time the startup list
         * loads it. Greyed for keys the startup list does not track, and for
         * a passphraseless key - "deferred" means "passphrase at first use",
         * which is meaningless without a passphrase, so it always loads plain
         * and the box must not suggest otherwise. */
        {
            int mode = keypath ? kageant_startup_mode_get(keypath) : -1;
            bool can_defer = false;
            if (keypath) {
                Filename *fn = filename_from_str(keypath);
                char *cmt = NULL;
                can_defer = ppk_encrypted_f(fn, &cmt);
                filename_free(fn);
                sfree(cmt);
            }
            EnableWindow(GetDlgItem(hwnd, IDC_KEYDETAIL_DEFER),
                         mode >= 0 && can_defer);
            CheckDlgButton(hwnd, IDC_KEYDETAIL_DEFER,
                           (mode == 1 && can_defer) ?
                           BST_CHECKED : BST_UNCHECKED);
        }

        /* KiTTY: per-key confirm-on-use - a live agent-key setting, so it
         * needs a loaded key (pending rows have nothing to flag). Three
         * values (item index == mode 0/1/2), so a droplist: routed through
         * anything boolean the Hello mode would silently become "ask". */
        {
            static const char *const confirm_modes[] = {
                KT_KAKEYS_CONFIRM_NO,
                KT_KAKEYS_CONFIRM_ASK,
                KT_KAKEYS_CONFIRM_ASK_HELLO,
            };
            int cm;
            for (cm = 0; cm < (int)lenof(confirm_modes); cm++)
                SendDlgItemMessage(hwnd, IDC_KEYDETAIL_CONFIRM, CB_ADDSTRING,
                                   0, (LPARAM)confirm_modes[cm]);
            SendDlgItemMessage(hwnd, IDC_KEYDETAIL_CONFIRM, CB_SETCURSEL,
                               (disp->confirm >= 0 && disp->confirm <= 2) ?
                               disp->confirm : 0, 0);
            EnableWindow(GetDlgItem(hwnd, IDC_KEYDETAIL_CONFIRM),
                         !disp->pending && !disp->forwarded);
        }
        /* KiTTY: this key's own idle re-encrypt time. Blank = the agent's
         * default; the note says what that is right now, or that the agent
         * setting is enforced (then the field is greyed and ignored). A
         * forwarded key: greyed as a not-loaded one. */
        keydetail_autoenc_refresh(hwnd, disp->pending || disp->forwarded);

        /* KiTTY: accepting a changed key file, or one with no fingerprint on
         * record. Only ever offered for a row that IS a mismatch or
         * unverified - this is the one place a new fingerprint can be
         * adopted, and it should not be reachable by accident anywhere else. */
        {
            HWND acc = GetDlgItem(hwnd, IDC_KEYDETAIL_ACCEPT);
            int is_mismatch = (disp->state == KEYSTATE_MISMATCH);
            int can_accept = is_mismatch ||
                             disp->state == KEYSTATE_UNVERIFIED;
            ShowWindow(acc, can_accept ? SW_SHOW : SW_HIDE);
            EnableWindow(acc, can_accept);
            keydetail_unverified = (disp->state == KEYSTATE_UNVERIFIED);
            keydetail_stored_fp[0] = '\0';
            if (is_mismatch && disp->hash && disp->hash->len)
                snprintf(keydetail_stored_fp, sizeof(keydetail_stored_fp),
                         "%s", disp->hash->s);
        }

        /* KiTTY: re-pointing a not-loaded entry at a file the user browses
         * to. Absent or unparseable rows ONLY - never a mismatch or an
         * unverified row, where the file's presence is exactly the problem
         * and Accept above is the one sanctioned answer. */
        {
            HWND loc = GetDlgItem(hwnd, IDC_KEYDETAIL_LOCATE);
            int can_locate = disp->pending &&
                (disp->state == KEYSTATE_MISSING ||
                 disp->state == KEYSTATE_FAILED);
            ShowWindow(loc, can_locate ? SW_SHOW : SW_HIDE);
            EnableWindow(loc, can_locate);
        }

        /* KiTTY: Hello-protected keys. Protect needs a loaded key that came
         * from a file without a sidecar and a machine that can offer Hello;
         * Forget needs any tracked path at all. Greyed, never hidden, so the
         * feature is discoverable where it is not (yet) applicable. */
        {
            int can_protect = keypath && !disp->pending &&
                !kageant_hello_has_sidecar(keypath) &&
                kageant_offerable();
            EnableWindow(GetDlgItem(hwnd, IDC_KEYDETAIL_PROTECT), can_protect);
            EnableWindow(GetDlgItem(hwnd, IDC_KEYDETAIL_FORGET),
                         keypath != NULL);
            /* a forwarded key: neither applies at all */
            if (disp->forwarded) {
                ShowWindow(GetDlgItem(hwnd, IDC_KEYDETAIL_PROTECT), SW_HIDE);
                ShowWindow(GetDlgItem(hwnd, IDC_KEYDETAIL_FORGET), SW_HIDE);
            }
        }

        /* KiTTY: the Lifetime line, ticking while the dialog is open. */
        keydetail_blob = strbuf_dup(ptrlen_from_strbuf(disp->blob));
        {
            unsigned set_s, rem_s;
            keydetail_had_lifetime = !disp->pending &&
                kageant_key_lifetime_get(ptrlen_from_strbuf(keydetail_blob),
                                         &set_s, &rem_s);
        }
        keydetail_show_lifetime(hwnd);
        if (disp->forwarded)
            SetDlgItemText(hwnd, IDC_KEYDETAIL_LIFETIME, "");
        if (keydetail_had_lifetime)
            SetTimer(hwnd, TID_KEYDETAIL_LIFETIME, 1000, NULL);

        /* KiTTY: the key's destination rules, and the way to the editor -
         * a loaded SSH-2 key only (an SSH-1 key has no destinations) */
        keydetail_show_dest(hwnd, ptrlen_from_strbuf(keydetail_blob),
                            disp->ssh_version);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYDETAIL_RESTRICT),
                     !disp->pending && keydetail_blob->len &&
                     disp->ssh_version == 2);

        /* Resize baseline (fields captured; the paths box takes the extra
         * height), then the same placement memory the About box uses,
         * anchored to the key list window it was opened from. */
        anchored_capture(hwnd, keydetail_anchors, lenof(keydetail_anchors),
                         keydetail_baserects, &keydetail_basesize,
                         &keydetail_minsize);
        keydetail_layout_ready = true;
        kitty_auxpos_apply(hwnd, KR_DLGPOS_KA_KEYDETAILS,
                           GetWindow(hwnd, GW_OWNER), 0);
        return 1;
      }
      case WM_SIZE:
        if (keydetail_layout_ready && wParam != SIZE_MINIMIZED)
            anchored_relayout(hwnd, keydetail_anchors,
                              lenof(keydetail_anchors), keydetail_baserects,
                              keydetail_basesize);
        return 0;
      case WM_GETMINMAXINFO:
        if (keydetail_layout_ready && keydetail_minsize.cx) {
            MINMAXINFO *mmi = (MINMAXINFO *)lParam;
            mmi->ptMinTrackSize.x = keydetail_minsize.cx;
            mmi->ptMinTrackSize.y = keydetail_minsize.cy;
        }
        return 0;
      case WM_TIMER:
        if (wParam == TID_KEYDETAIL_LIFETIME)
            keydetail_show_lifetime(hwnd);
        return 0;
      case WM_NOTIFY: {
        /* KiTTY: the Status line of a certificate in amber or red. Its row
         * asks for each cell, and each cell starts from the list's own ink,
         * as the colour of the cell before would carry over. */
        NMHDR *nm = (NMHDR *)lParam;
        if (nm->idFrom == IDC_KEYDETAIL_CERTS && nm->code == NM_CUSTOMDRAW) {
            NMLVCUSTOMDRAW *cd = (NMLVCUSTOMDRAW *)lParam;
            LRESULT res = CDRF_DODEFAULT;
            int level = (int)cd->nmcd.lItemlParam;
            if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) {
                res = CDRF_NOTIFYITEMDRAW;
            } else if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
                if (level)
                    res = CDRF_NOTIFYSUBITEMDRAW;
            } else if (cd->nmcd.dwDrawStage ==
                       (CDDS_ITEMPREPAINT | CDDS_SUBITEM)) {
                COLORREF ink = ListView_GetTextColor(nm->hwndFrom);
                cd->clrText = ink == CLR_DEFAULT ?
                    GetSysColor(COLOR_WINDOWTEXT) : ink;
                if (cd->iSubItem == 1 && level)
                    cd->clrText = kitty_theme_ink(
                        kitty_theme_window_dark(hwnd),
                        level == 2 ? KITTY_INK_BAD : KITTY_INK_WARN);
                res = CDRF_NEWFONT;
            }
            SetWindowLongPtr(hwnd, DWLP_MSGRESULT, res);
            return 1;
        }
        return 0;
      }
      case WM_HELP: {
        /* KiTTY: F1 - the Destinations part opens the restriction
         * section, the rest this window's own */
        int id = ((LPHELPINFO)lParam)->iCtrlId;
        launch_help(hwnd, (id == IDC_KEYDETAIL_DEST ||
                           id == IDC_KEYDETAIL_DEST_LBL ||
                           id == IDC_KEYDETAIL_RESTRICT) ?
                    WINHELP_CTX_pageant_restrict :
                    WINHELP_CTX_pageant_keydetails);
        return 1;
      }
      case WM_DESTROY:
        KillTimer(hwnd, TID_KEYDETAIL_LIFETIME);
        if (keydetail_blob) {
            strbuf_free(keydetail_blob);
            keydetail_blob = NULL;
        }
        keydetail_layout_ready = false;
        return 0;
      case WM_COMMAND:
        switch (LOWORD(wParam)) {
          case IDC_KEYDETAIL_DEFER:
            /* KiTTY: flip how this key loads next time; takes effect in the
             * stored startup list immediately, current state untouched. */
            {
                char *keypath = (char *)GetWindowLongPtr(hwnd, GWLP_USERDATA);
                if (keypath)
                    kageant_startup_mode_set(
                        keypath,
                        IsDlgButtonChecked(hwnd, IDC_KEYDETAIL_DEFER) ==
                            BST_CHECKED);
            }
            return 0;
          case IDC_KEYDETAIL_AUTOENC:
            /* KiTTY: the key's own idle re-encrypt time, applied when the
             * field is left or a listed value picked: blank = agent default,
             * garbage = unchanged. On a pick the edit part still holds the
             * old text, so the list entry is read instead. */
            if ((HIWORD(wParam) == CBN_KILLFOCUS || HIWORD(wParam) == CBN_SELCHANGE) &&
                keydetail_blob && keydetail_blob->len &&
                IsWindowEnabled(GetDlgItem(hwnd, IDC_KEYDETAIL_AUTOENC))) {
                char t[32];
                int v;
                LRESULT sel = SendDlgItemMessage(hwnd, IDC_KEYDETAIL_AUTOENC, CB_GETCURSEL, 0, 0);
                if (HIWORD(wParam) == CBN_SELCHANGE && sel != CB_ERR &&
                    SendDlgItemMessage(hwnd, IDC_KEYDETAIL_AUTOENC, CB_GETLBTEXTLEN, sel, 0) < (LRESULT)sizeof(t))
                    SendDlgItemMessageA(hwnd, IDC_KEYDETAIL_AUTOENC, CB_GETLBTEXT, sel, (LPARAM)t);
                else
                    GetDlgItemTextA(hwnd, IDC_KEYDETAIL_AUTOENC, t, sizeof(t));
                v = t[0] ? kageant_autoenc_parse(t) : -1;
                if (t[0] && v < 0) {
                    keydetail_autoenc_refresh(hwnd, 0);   /* put the old one back */
                    return 0;
                }
                kageant_idle_set_key(ptrlen_from_strbuf(keydetail_blob), v);
                if (kageant_startup_active())
                    kageant_save_startup_keys();
                keydetail_autoenc_refresh(hwnd, 0);
            }
            return 0;
          case IDC_KEYDETAIL_CONFIRM:
            /* KiTTY: set the live per-key confirm MODE; the startup list
             * (which persists it as a ,confirm / ,helloconfirm token) is
             * rewritten when this key is tracked there. */
            if (HIWORD(wParam) == CBN_SELCHANGE &&
                keydetail_blob && keydetail_blob->len) {
                int sel = (int)SendDlgItemMessage(
                    hwnd, IDC_KEYDETAIL_CONFIRM, CB_GETCURSEL, 0, 0);
                if (sel >= 0 && sel <= 2) {
                    pageant_set_key_confirm(
                        ptrlen_from_strbuf(keydetail_blob), sel);
                    if (kageant_startup_active())
                        kageant_save_startup_keys();
                    keylist_update();
                }
            }
            return 0;
          case IDC_KEYDETAIL_ACCEPT: {
            /*
             * KiTTY: adopt a changed key file, deliberately - or a key with no
             * fingerprint on record ("unverified").
             *
             * This is the consent that used to be a yes/no box during startup.
             * It asks here because the user came looking - they opened the key
             * list, opened this key, and pressed a button that only exists on a
             * mismatch or unverified row - and because the answer is permanent.
             * For a mismatch both fingerprints are in the question: the one we
             * recorded and the one the file holds now. For an unverified row
             * there is none recorded, so it names the file it will load - on a
             * new drive that is not the stored path - and what it holds.
             */
            char *keypath = (char *)GetWindowLongPtr(hwnd, GWLP_USERDATA);
            char *actual, *msg, *file;
            const char *af;
            int r;

            if (!keypath)
                return 0;
            af = kageant_pending_accept_file(keypath);
            file = dupstr(af ? af : keypath);
            actual = kageant_fp_of_file(file);
            if (!actual) {
                sfree(file);
                MessageBox(hwnd,
                           KT_KAKEYS_CANNOT_READ_FILE,
                           KT_CAP_KA_CANNOT_READ_FILE,
                           MB_ICONWARNING | MB_OK);
                return 0;
            }
            if (keydetail_unverified)
                msg = dupprintf(KT_KAKEYS_ACCEPT_UNVERIFIED_Q_FMT,
                                file, actual);
            else
                msg = dupprintf(
                    KT_KAKEYS_ACCEPT_Q_FMT,
                    file, keydetail_stored_fp[0] ? keydetail_stored_fp :
                                                   KT_KAKEYS_FP_NONE, actual);
            r = MessageBox(hwnd, msg, KT_CAP_KA_ACCEPT_CHANGED_Q,
                           MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2);
            sfree(msg);
            sfree(actual);
            sfree(file);
            if (r != IDYES)
                return 0;

            /* KiTTY: ratifying a changed key file is rare, deliberate and
             * permanent - with [Agent] helloconfirm on, it takes a Windows
             * Hello presence check on top of the Yes. FAIL CLOSED: an
             * unavailable Hello refuses, never downgrades to the click. */
            if (kageant_hello_get() &&
                kitty_hello_verify(hwnd, KT_KAKEYS_ACCEPT_HELLO_Q)
                    != KITTY_HELLO_VERIFIED) {
                MessageBox(hwnd,
                           KT_KAKEYS_ACCEPT_HELLO_FAILED,
                           KT_CAP_KA_NOT_ACCEPTED, MB_ICONWARNING | MB_OK);
                return 0;
            }

            if (!kageant_accept_pending_key(keypath)) {
                MessageBox(hwnd,
                           KT_KAKEYS_ACCEPT_LOAD_FAILED,
                           KT_CAP_KA_NOT_ACCEPTED, MB_ICONWARNING | MB_OK);
                keylist_update();
                return 0;
            }
            keylist_update();
            kitty_auxpos_save(hwnd, KR_DLGPOS_KA_KEYDETAILS);
            sfree(keypath);
            /* cleared, or the IDOK/WM_CLOSE paths free it a second time */
            SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)NULL);
            EndDialog(hwnd, 1);
            return 0;
          }
          case IDC_KEYDETAIL_RESTRICT:
            /* KiTTY: the destination rule editor, opened on this key */
            if (keydetail_blob && keydetail_blob->len) {
                char *cmt = pageant_key_comment_by_blob(
                    ptrlen_from_strbuf(keydetail_blob));
                keyrules_open(hwnd, ptrlen_from_strbuf(keydetail_blob), cmt);
                sfree(cmt);
                keydetail_show_dest(hwnd, ptrlen_from_strbuf(keydetail_blob),
                                    2);
            }
            return 0;
          case IDC_KEYDETAIL_PROTECT: {
            char *keypath = (char *)GetWindowLongPtr(hwnd, GWLP_USERDATA);
            char *newpath;
            int replaced = 0;
            if (!keypath)
                return 0;
            newpath = kageant_hello_protect_flow(hwnd, keypath, &replaced);
            if (newpath) {
                char *msg = dupprintf(
                    KT_KAKEYS_PROTECTED_FMT,
                    newpath, newpath,
                    replaced ? KT_KAKEYS_STARTUP_REPLACED :
                               KT_KAKEYS_STARTUP_UNCHANGED,
                    keypath);
                MessageBox(hwnd, msg, KT_CAP_KA_KEY_PROTECTED,
                           MB_ICONINFORMATION | MB_OK);
                sfree(msg);
                sfree(newpath);
                keylist_update();
                kitty_auxpos_save(hwnd, KR_DLGPOS_KA_KEYDETAILS);
                sfree(keypath);
                SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)NULL);
                EndDialog(hwnd, 1);
            }
            return 0;
          }
          case IDC_KEYDETAIL_FORGET: {
            /*
             * Forget ONE source path of this key - the startup list stops
             * naming that file; the key itself stays loaded. Walks the
             * paths one by one (Yes = forget this one, No = next, Cancel =
             * stop), which is enough for the two or three a key ever has.
             */
            char *keypath = (char *)GetWindowLongPtr(hwnd, GWLP_USERDATA);
            char *paths, *p, *next;
            int done = 0;
            if (!keypath)
                return 0;
            paths = keydetail_blob && keydetail_blob->len ?
                kageant_paths_of_blob(ptrlen_from_strbuf(keydetail_blob)) :
                NULL;
            if (!paths)
                paths = dupstr(keypath);
            {
                int total = 1, idx = 0;
                const char *q;
                for (q = paths; (q = strchr(q, '\n')) != NULL; q++)
                    total++;
                for (p = paths; p && *p && !done; p = next) {
                    char *msg;
                    int r;
                    next = strchr(p, '\n');
                    if (next) {
                        *next++ = '\0';
                        while (*next == ' ')
                            next++;
                    }
                    idx++;
                    msg = dupprintf(
                        KT_KAKEYS_FORGET_Q_FMT, idx, total, p,
                        total == 1 ?
                        KT_KAKEYS_FORGET_ONLY_ENTRY :
                        KT_KAKEYS_FORGET_OTHERS);
                    r = MessageBox(hwnd, msg, KT_CAP_KA_FORGET_PATH,
                                   MB_ICONQUESTION | MB_YESNOCANCEL |
                                   MB_DEFBUTTON2);
                    sfree(msg);
                    if (r == IDCANCEL)
                        break;
                    if (r == IDYES && kageant_startup_forget_path(p)) {
                        kitty_audit("forget-path", "path", p, "result",
                                    "forgotten", (const char *)NULL);
                        done = 1;
                    }
                }
            }
            sfree(paths);
            if (done) {
                keylist_update();
                kitty_auxpos_save(hwnd, KR_DLGPOS_KA_KEYDETAILS);
                sfree(keypath);
                SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)NULL);
                EndDialog(hwnd, 1);
            }
            return 0;
          }
          case IDC_KEYDETAIL_LOCATE: {
            /*
             * KiTTY: browse for the file this entry should point at. The
             * heavy lifting - fingerprint check, in-place rewrite, collapsing
             * other unreachable locations of the same key - is
             * kageant_locate_pending_key(); this is only the file picker and
             * the two refusal messages.
             */
            char *keypath = (char *)GetWindowLongPtr(hwnd, GWLP_USERDATA);
            Filename *fn;
            char *newpath;
            int r;

            if (!keypath)
                return 0;
            fn = request_file(hwnd, KT_KAKEYS_LOCATE_TITLE, NULL, false,
                              NULL, false, FILTER_KEY_FILES);
            if (!fn)
                return 0;
            newpath = dupstr(filename_to_str(fn));
            filename_free(fn);

            r = kageant_locate_pending_key(keypath, newpath);
            if (r == 1) {
                keylist_update();
                kitty_auxpos_save(hwnd, KR_DLGPOS_KA_KEYDETAILS);
                sfree(newpath);
                sfree(keypath);
                /* cleared, or IDOK/WM_CLOSE free it a second time */
                SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)NULL);
                EndDialog(hwnd, 1);
                return 0;
            }
            MessageBox(hwnd,
                       r == 0 ?
                       KT_KAKEYS_LOCATE_DIFFERENT :
                       KT_KAKEYS_LOCATE_UNLOADABLE,
                       KT_CAP_KA_NOT_REPOINTED, MB_ICONWARNING | MB_OK);
            sfree(newpath);
            keylist_update();
            return 0;
          }
          case IDOK:
          case IDCANCEL: {
            kitty_auxpos_save(hwnd, KR_DLGPOS_KA_KEYDETAILS);
            char *loadpath = (char *)GetWindowLongPtr(hwnd, GWLP_USERDATA);
            sfree(loadpath);
            EndDialog(hwnd, 1);
            return 0;
          }
        }
        return 0;
      case WM_CLOSE: {
        kitty_auxpos_save(hwnd, KR_DLGPOS_KA_KEYDETAILS);
        char *loadpath = (char *)GetWindowLongPtr(hwnd, GWLP_USERDATA);
        sfree(loadpath);
        EndDialog(hwnd, 1);
        return 0;
      }
    }
    return 0;
}

/* KiTTY: ssh-add -h changed a key's destination rules
 * (kageant_rules_changed_hook): the file is written at once; when it cannot
 * be, a notice - the rules apply until kageant stops. */
static void kageant_rules_changed(void)
{
    char *err = kageant_rules_save();
    if (err) {
        kageant_trace_notice(KT_KARULES_NOTICE_NOT_SAVED, err);
        kitty_notice_show(KT_KARULES_NOTICE_NOT_SAVED, err,
                          KAGEANT_NOTICE_WARN, kageant_notice_seconds(12),
                          traywindow, KAGEANT_WM_NOTICE_CLICK);
        sfree(err);
    }
}

static void keylist_show_details(HWND hwnd, struct keylist_display_data *disp)
{
    if (!disp)
        return;
    DialogBoxParam(hinst, MAKEINTRESOURCE(IDD_KEYDETAILS), hwnd,
                   KeyDetailsProc, (LPARAM)disp);
}

/*
 * KiTTY: drag-and-drop reordering.
 *
 * The list order IS the offer order, and dragging a row is the direct way
 * to set it; Move Up/Down stay as the keyboard-accessible equivalent. The
 * dragged key is identified by its PUBLIC BLOB, never by its row index: the
 * list can rebuild mid-drag (device events), and the source row is
 * recomputed from the blob at the moment of the drop. The drop goes through
 * pageant_reorder_key() one step at a time and then persists through
 * kageant_save_key_order(), exactly as the buttons do.
 */
static bool keylist_dragging = false;
static strbuf *keylist_dragblob = NULL;

static int keylist_row_of_blob(HWND hlist, ptrlen blob)
{
    int nitems = ListView_GetItemCount(hlist);
    for (int i = 0; i < nitems; i++) {
        struct keylist_display_data *disp = keylist_row_data(hlist, i);
        if (disp && ptrlen_eq_ptrlen(ptrlen_from_strbuf(disp->blob), blob))
            return i;
        /* KiTTY: a certificate of the row's key */
        for (size_t k = 0; disp && k < disp->nids; k++)
            if (ptrlen_eq_ptrlen(ptrlen_from_strbuf(disp->ids[k]), blob))
                return i;
    }
    return -1;
}

static void keylist_drag_cancel(HWND hwnd)
{
    if (!keylist_dragging)
        return;
    keylist_dragging = false;
    if (keylist_dragblob) {
        strbuf_free(keylist_dragblob);
        keylist_dragblob = NULL;
    }
    LVINSERTMARK im;
    im.cbSize = sizeof(im);
    im.dwFlags = 0;
    im.iItem = -1;
    ListView_SetInsertMark(GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX), &im);
}

/* Where would a drop at dialog-client point pt land? Returns the row to
 * insert BEFORE (list length = append at the end), or -1 for nowhere. */
static int keylist_drop_target(HWND hwnd, POINT pt)
{
    HWND hlist = GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX);
    MapWindowPoints(hwnd, hlist, &pt, 1);
    LVINSERTMARK im;
    im.cbSize = sizeof(im);
    im.dwFlags = 0;
    im.iItem = -1;
    if (ListView_InsertMarkHitTest(hlist, &pt, &im) && im.iItem >= 0)
        return im.iItem + ((im.dwFlags & LVIM_AFTER) ? 1 : 0);
    /* Above the first row means "to the front", below the last row (or in
     * the empty space of a short list) means "to the end". */
    RECT r0;
    if (ListView_GetItemCount(hlist) > 0 &&
        ListView_GetItemRect(hlist, 0, &r0, LVIR_BOUNDS) && pt.y < r0.top)
        return 0;
    LVHITTESTINFO ht;
    memset(&ht, 0, sizeof(ht));
    ht.pt = pt;
    if (ListView_HitTest(hlist, &ht) < 0) {
        RECT rc;
        GetClientRect(hlist, &rc);
        if (PtInRect(&rc, pt))
            return ListView_GetItemCount(hlist);
    }
    return -1;
}

/*
 * KiTTY: drop a key file on the window to add it (deferred, like the Add
 * Key (encrypted) button - a drop should never interrupt with a passphrase
 * prompt; the details dialog's "Load key now" decrypts on demand). A drop
 * lands on the deepest window that accepts files and goes no further, so
 * the ListView must accept and forward - it covers most of the dialog.
 */
/*
 * KiTTY: a column divider drag resizes the column live. The list view
 * draws an inverted tracking line instead whenever Windows' "Show window
 * contents while dragging" is off (HDS_FULLDRAG on the header does not
 * change that). A repaint of the list during the drag leaves the line
 * behind. The header's own tracking: refused (HDN_BEGINTRACK answered
 * TRUE). The drag runs here: the header captures the mouse, each move sets
 * the column width, the release stores the widths. The capture starts after
 * the header's own button-down handling: the header releases the mouse
 * after the refusal.
 */
static struct {
    bool pending, on;
    int item, x0, w0;
    HWND list;
    UINT done;          /* posted to the list's parent at the release */
} kl_coldrag;

static LRESULT CALLBACK keylist_hdr_subclass(HWND hwnd, UINT msg,
                                             WPARAM wParam, LPARAM lParam,
                                             UINT_PTR id, DWORD_PTR ref)
{
    if (msg == WM_LBUTTONDOWN || msg == WM_LBUTTONDBLCLK) {
        LRESULT r = DefSubclassProc(hwnd, msg, wParam, lParam);
        if (kl_coldrag.pending) {      /* HDN_BEGINTRACK refused meanwhile */
            kl_coldrag.pending = false;
            kl_coldrag.on = true;
            SetCapture(hwnd);
        }
        return r;
    }
    if (kl_coldrag.on) {
        switch (msg) {
          case WM_MOUSEMOVE: {
            int w = kl_coldrag.w0 + GET_X_LPARAM(lParam) - kl_coldrag.x0;
            ListView_SetColumnWidth(kl_coldrag.list, kl_coldrag.item,
                                    w < 0 ? 0 : w);
            return 0;
          }
          case WM_SETCURSOR:
            SetCursor(LoadCursor(NULL, IDC_SIZEWE));
            return TRUE;
          case WM_LBUTTONUP:
            ReleaseCapture();          /* ends in WM_CAPTURECHANGED */
            return 0;
          case WM_CAPTURECHANGED:
            /* released, or the capture taken away: the width so far is
             * the new width, kept and stored */
            kl_coldrag.on = false;
            if (kl_coldrag.done == KAGEANT_WM_KL_COLSAVE)
                keylist_cols_kept = true;
            PostMessage(GetParent(kl_coldrag.list), kl_coldrag.done, 0, 0);
            return 0;
        }
    }
    if (msg == WM_NCDESTROY)
        RemoveWindowSubclass(hwnd, keylist_hdr_subclass, id);
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

static LRESULT CALLBACK keylist_lv_subclass(HWND hwnd, UINT msg,
                                            WPARAM wParam, LPARAM lParam,
                                            UINT_PTR id, DWORD_PTR ref)
{
    if (msg == WM_DROPFILES)
        return SendMessage(GetParent(hwnd), WM_DROPFILES, wParam, lParam);
    if (msg == WM_NOTIFY) {
        /* KiTTY: the header's notices arrive here first (the list view is
         * its parent): a divider drag starts our own tracking */
        NMHEADER *nh = (NMHEADER *)lParam;
        HWND hh = ListView_GetHeader(hwnd);
        if (nh->hdr.hwndFrom == hh && (nh->hdr.code == HDN_BEGINTRACKA ||
                                       nh->hdr.code == HDN_BEGINTRACKW)) {
            POINT pt;
            GetCursorPos(&pt);
            ScreenToClient(hh, &pt);
            kl_coldrag.list = hwnd;
            kl_coldrag.item = nh->iItem;
            kl_coldrag.x0 = pt.x;
            kl_coldrag.w0 = ListView_GetColumnWidth(hwnd, nh->iItem);
            /* ref: the message for the parent, 0 for the key list's */
            kl_coldrag.done = ref ? (UINT)ref : KAGEANT_WM_KL_COLSAVE;
            kl_coldrag.pending = true; /* the capture: keylist_hdr_subclass */
            return TRUE;               /* no tracking by the header */
        }
    }
    if (msg == WM_NCDESTROY)
        RemoveWindowSubclass(hwnd, keylist_lv_subclass, id);
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

/*
 * KiTTY: the audit-log viewer. Modeless like the key list - a log window
 * is exactly what gets left open for an hour, and a modal one would stop
 * the agent answering (the .75 modal audit). Reads the active file plus
 * the rotated generations, newest first, with a live substring filter
 * across the RAW lines - "we know something happened but not why or when
 * exactly by what" is the use case.
 */
static HWND auditview = NULL;

static char **audit_lines = NULL;
static int *audit_parity = NULL;     /* flow band: events close in time share
                                      * a background, so a confirm and the
                                      * sign it decided read as ONE flow */
static int audit_nlines = 0;
static int audit_repopulating = 0;   /* rows hold line indices: while a
                                      * reload frees and rebuilds them, the
                                      * selection notifications that deletion
                                      * fires must not dereference them */
#define AUDIT_VIEW_MAX 5000
#define AUDIT_NREQS 32
static char audit_reqs[AUDIT_NREQS][64];   /* distinct client apps seen */
static int audit_nreqs = 0;

static void auditview_free_lines(void)
{
    int i;
    for (i = 0; i < audit_nlines; i++)
        sfree(audit_lines[i]);
    sfree(audit_lines);
    sfree(audit_parity);
    audit_lines = NULL;
    audit_parity = NULL;
    audit_nlines = 0;
    audit_nreqs = 0;
}

static int auditview_field(const char *line, const char *key,
                           char *out, size_t outsz);

/* Seconds since some epoch for a log line's UTC stamp, or 0. Only DELTAS
 * between lines matter (the flow grouping), so the epoch is irrelevant. */
static ULONGLONG auditview_stamp(const char *line)
{
    SYSTEMTIME st;
    FILETIME ft;
    int y, mo, d, h, mi, s;
    if (sscanf(line, "ts=%4d-%2d-%2dT%2d:%2d:%2dZ",
               &y, &mo, &d, &h, &mi, &s) != 6)
        return 0;
    memset(&st, 0, sizeof(st));
    st.wYear = (WORD)y; st.wMonth = (WORD)mo; st.wDay = (WORD)d;
    st.wHour = (WORD)h; st.wMinute = (WORD)mi; st.wSecond = (WORD)s;
    if (!SystemTimeToFileTime(&st, &ft))
        return 0;
    return (((ULONGLONG)ft.dwHighDateTime << 32) | ft.dwLowDateTime)
           / 10000000ULL;
}

/* Old lines (backslash-escaped, before 0.85.1.18) are re-quoted the
 * current way as they are read, so the list, the filter and the raw record
 * box know one form only and old paths show single backslashes
 * (kitty_auditparse.c has the per-line rule). */
static void auditview_read_file(const char *path)
{
    FILE *fp = fopen(path, "rb");
    char *buf;
    if (!fp)
        return;
    for (; (buf = fgetline(fp)) != NULL; sfree(buf)) {   /* whole lines */
        size_t n = strlen(buf);
        while (n && (buf[n-1] == '\n' || buf[n-1] == '\r'))
            buf[--n] = '\0';
        if (!n)
            continue;
        if (audit_nlines >= AUDIT_VIEW_MAX) {
            /* keep the NEWEST: drop the oldest collected line */
            sfree(audit_lines[0]);
            memmove(&audit_lines[0], &audit_lines[1],
                    (audit_nlines - 1) * sizeof(*audit_lines));
            audit_nlines--;
        }
        audit_lines = sresize(audit_lines, audit_nlines + 1, char *);
        {
            char *conv = kitty_auditparse_is_old(buf) ?
                kitty_auditparse_from_old(buf) : NULL;
            audit_lines[audit_nlines++] = conv ? conv : dupstr(buf);
        }
    }
    fclose(fp);
}

static void auditview_load(void)
{
    int i;
    auditview_free_lines();
    if (!*kitty_audit_path())
        return;
    for (i = 99; i >= 1; i--) {          /* oldest generations first */
        char *gen = dupprintf("%s.%d", kitty_audit_path(), i);
        if (GetFileAttributesA(gen) != INVALID_FILE_ATTRIBUTES)
            auditview_read_file(gen);
        sfree(gen);
    }
    auditview_read_file(kitty_audit_path());

    /* Flow bands: a new group starts wherever more than 2 s passed since
     * the previous event, so a confirm and the sign it decided - or an
     * agent start and its key loads - share one background. */
    audit_parity = snewn(audit_nlines ? audit_nlines : 1, int);
    {
        ULONGLONG prev = 0;
        int group = 0;
        for (i = 0; i < audit_nlines; i++) {
            ULONGLONG t = auditview_stamp(audit_lines[i]);
            if (i > 0 && (t == 0 || prev == 0 || t < prev || t - prev > 2))
                group++;
            audit_parity[i] = group & 1;
            prev = t;
        }
    }

    /* The distinct client apps, for the App droplist. */
    for (i = 0; i < audit_nlines && audit_nreqs < AUDIT_NREQS; i++) {
        char req[64];
        int j, dup = 0;
        if (!auditview_field(audit_lines[i], "req", req, sizeof(req)) ||
            !req[0])
            continue;
        for (j = 0; j < audit_nreqs && !dup; j++)
            if (!stricmp(audit_reqs[j], req))
                dup = 1;
        if (!dup)
            snprintf(audit_reqs[audit_nreqs++], sizeof(audit_reqs[0]),
                     "%s", req);
    }
}

/* The line's stamp rendered as LOCAL time, the way the Time column shows
 * it - also what the filter matches against, because the user searches the
 * time they SEE, not the UTC form on disk. */
static void auditview_localtime(const char *line, char *out, size_t sz)
{
    SYSTEMTIME utc, loc;
    int y, mo, d, h, mi, s;
    out[0] = '\0';
    if (sscanf(line, "ts=%4d-%2d-%2dT%2d:%2d:%2dZ",
               &y, &mo, &d, &h, &mi, &s) != 6)
        return;
    memset(&utc, 0, sizeof(utc));
    utc.wYear = (WORD)y; utc.wMonth = (WORD)mo; utc.wDay = (WORD)d;
    utc.wHour = (WORD)h; utc.wMinute = (WORD)mi; utc.wSecond = (WORD)s;
    if (SystemTimeToTzSpecificLocalTime(NULL, &utc, &loc))
        snprintf(out, sz, "%04u-%02u-%02u %02u:%02u:%02u",
                 loc.wYear, loc.wMonth, loc.wDay,
                 loc.wHour, loc.wMinute, loc.wSecond);
}

/* One field's value by key (kitty_auditparse.c: a walk over the fields,
 * so a value's content is never taken for a field). 0 if absent. */
static int auditview_field(const char *line, const char *key,
                           char *out, size_t outsz)
{
    return kitty_auditparse_field(line, key, out, outsz);
}

/* One raw line into the list: local-time stamp, event, result, the key's
 * human name (the comment - users do not deal in SHA256 strings), and the
 * rest verbatim. The parse is deliberately shallow - unknown fields ride
 * along in Details, which is the extensibility contract. */
static void auditview_add_row(HWND hlist, int row, int line_index)
{
    const char *line = audit_lines[line_index];
    char timebuf[32], evbuf[48], resbuf[48], keybuf[128];
    char reqbuf[96], pidbuf[16];
    const char *details = line;
    LVITEM lvi;

    timebuf[0] = evbuf[0] = resbuf[0] = keybuf[0] = reqbuf[0] = '\0';
    auditview_localtime(line, timebuf, sizeof(timebuf));
    if (timebuf[0]) {
        details = strchr(line, ' ');
        details = details ? details + 1 : "";
    }
    auditview_field(details, "ev", evbuf, sizeof(evbuf));
    auditview_field(details, "result", resbuf, sizeof(resbuf));
    /* The human name: the comment where there is one; a loadkey line has a
     * path instead, which serves the same purpose. */
    if (!auditview_field(details, "comment", keybuf, sizeof(keybuf)))
        auditview_field(details, "path", keybuf, sizeof(keybuf));
    if (auditview_field(details, "req", reqbuf, sizeof(reqbuf)) &&
        auditview_field(details, "pid", pidbuf, sizeof(pidbuf))) {
        size_t n = strlen(reqbuf);
        snprintf(reqbuf + n, sizeof(reqbuf) - n, " (%s)", pidbuf);
    }

    memset(&lvi, 0, sizeof(lvi));
    lvi.mask = LVIF_TEXT | LVIF_PARAM;
    lvi.iItem = row;
    lvi.pszText = timebuf;
    lvi.lParam = (LPARAM)line_index;   /* index into audit_lines[] */
    ListView_InsertItem(hlist, &lvi);
    ListView_SetItemText(hlist, row, 1, evbuf);
    ListView_SetItemText(hlist, row, 2, resbuf);
    ListView_SetItemText(hlist, row, 3, keybuf);
    ListView_SetItemText(hlist, row, 4, reqbuf);
}

/* ASCII case-blind substring - the filter box's whole engine. */
static int auditview_match(const char *line, const char *needle)
{
    size_t nl;
    if (!needle || !*needle)
        return 1;
    nl = strlen(needle);
    for (; *line; line++)
        if (!strnicmp(line, needle, nl))
            return 1;
    return 0;
}

static void auditview_populate(HWND hwnd)
{
    HWND hlist = GetDlgItem(hwnd, IDC_AUDIT_LIST);
    char filter[128];
    int i, row = 0;
    char reqwant[64];
    int reqsel;
    GetDlgItemText(hwnd, IDC_AUDIT_FILTER, filter, sizeof(filter));
    /* The App droplist: entry 0 is "(all)", the rest are the client apps
     * seen in the log - "what is ssh-add.exe doing" in one click. */
    reqwant[0] = '\0';
    reqsel = (int)SendDlgItemMessage(hwnd, IDC_AUDIT_REQFILTER,
                                     CB_GETCURSEL, 0, 0);
    if (reqsel > 0 && reqsel - 1 < audit_nreqs)
        snprintf(reqwant, sizeof(reqwant), "%s", audit_reqs[reqsel - 1]);
    audit_repopulating = 1;
    SetDlgItemText(hwnd, IDC_AUDIT_DETAIL, "");
    SendMessage(hlist, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(hlist);
    for (i = audit_nlines - 1; i >= 0; i--) {    /* newest first */
        int hit = auditview_match(audit_lines[i], filter);
        if (!hit && filter[0]) {
            /* The Time column shows LOCAL time; a date/time typed into the
             * filter must match what the user sees, not the UTC on disk. */
            char lt[32];
            auditview_localtime(audit_lines[i], lt, sizeof(lt));
            hit = lt[0] && auditview_match(lt, filter);
        }
        if (hit && reqwant[0]) {
            char req[64];
            hit = auditview_field(audit_lines[i], "req", req, sizeof(req)) &&
                  !stricmp(req, reqwant);
        }
        if (hit)
            auditview_add_row(hlist, row++, i);
    }
    SendMessage(hlist, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(hlist, NULL, TRUE);
    audit_repopulating = 0;
}

static const struct kl_anchor auditview_anchors[] = {
    {IDC_AUDIT_FILTER,  KL_ANCH_LEFT | KL_ANCH_TOP},
    {IDC_AUDIT_REQFILTER, KL_ANCH_LEFT | KL_ANCH_TOP},
    {IDC_AUDIT_ENABLE,  KL_ANCH_LEFT | KL_ANCH_TOP},
    {IDC_AUDIT_EVENTVIEWER, KL_ANCH_RIGHT | KL_ANCH_TOP},
    {IDC_AUDIT_VERIFY,  KL_ANCH_RIGHT | KL_ANCH_TOP},
    {IDC_AUDIT_REFRESH, KL_ANCH_RIGHT | KL_ANCH_TOP},
    {IDOK,              KL_ANCH_RIGHT | KL_ANCH_TOP},
    {IDC_AUDIT_LIST,
     KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDC_AUDIT_DETAIL,  KL_ANCH_LEFT | KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDC_AUDIT_PATH,    KL_ANCH_LEFT | KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDC_AUDIT_VERIFYLINE, KL_ANCH_LEFT | KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
};
static RECT auditview_baserects[lenof(auditview_anchors)];
static SIZE auditview_basesize, auditview_minsize;
static bool auditview_layout_ready = false;

/* Geometry + column widths persist like the key list's - through the
 * [Agent] settings layer, clamped back onto a live monitor on restore, so
 * a vanished display can never strand the window. */
#define AV_GEOM_REGVAL "AgentLogGeometry"
/* Pixel widths, measured against the old font - see the note on the key
 * list's KL_COLS_* above. */
#define AV_COLS_REGVAL "AgentLogColumns2"
#define AV_NCOLS 5

static void auditview_save_geometry(HWND hwnd)
{
    HWND hlist;
    if (IsIconic(hwnd) || IsZoomed(hwnd))
        return;
    kitty_auxpos_save(hwnd, KR_DLGPOS_KA_AGENTLOG);
    hlist = GetDlgItem(hwnd, IDC_AUDIT_LIST);
    if (hlist) {
        char cols[80];
        sprintf(cols, "%d,%d,%d,%d,%d",
                ListView_GetColumnWidth(hlist, 0),
                ListView_GetColumnWidth(hlist, 1),
                ListView_GetColumnWidth(hlist, 2),
                ListView_GetColumnWidth(hlist, 3),
                ListView_GetColumnWidth(hlist, 4));
        kageant_setting_str_set(KI_AGENT_AGENTLOGCOLUMNS2, AV_COLS_REGVAL, cols);
    }
}

static bool auditview_restore_geometry(HWND hwnd)
{
    kageant_geometry_carry_over(KI_AGENT_AGENTLOGGEOMETRY, AV_GEOM_REGVAL,
                                KR_DLGPOS_KA_AGENTLOG);
    return kitty_auxpos_restore(hwnd, KR_DLGPOS_KA_AGENTLOG, 1,
                                auditview_minsize.cx, auditview_minsize.cy) != 0;
}

static bool auditview_restore_columns(HWND hlist)
{
    char *buf = kageant_setting_str_dup(KI_AGENT_AGENTLOGCOLUMNS2,
                                        AV_COLS_REGVAL);
    int w[AV_NCOLS], i, nw;
    if (!buf)
        return false;
    nw = sscanf(buf, "%d,%d,%d,%d,%d", &w[0], &w[1], &w[2], &w[3], &w[4]);
    sfree(buf);
    if (nw != AV_NCOLS)
        return false;
    for (i = 0; i < AV_NCOLS; i++)
        if (w[i] >= 20 && w[i] <= 2000)
            ListView_SetColumnWidth(hlist, i, w[i]);
    return true;
}

/* First open, nothing remembered: the three narrow columns take their
 * actual content width, and Key + Requester split whatever is left 50:50. */
static void auditview_default_columns(HWND hlist)
{
    RECT rc;
    int i, used = 0, rest;
    for (i = 0; i < 3; i++) {
        ListView_SetColumnWidth(hlist, i, LVSCW_AUTOSIZE_USEHEADER);
        used += ListView_GetColumnWidth(hlist, i);
    }
    GetClientRect(hlist, &rc);
    rest = (rc.right - rc.left) - used - GetSystemMetrics(SM_CXVSCROLL);
    if (rest < 160) rest = 160;
    ListView_SetColumnWidth(hlist, 3, rest / 2);
    ListView_SetColumnWidth(hlist, 4, rest - rest / 2);
}

/*
 * One record, unfolded: every key=value on its own line, unescaped, in a
 * copyable read-only box. The double-click deep view.
 */
static char *auditview_format_record(const char *line)
{
    strbuf *sb = strbuf_new();
    const char *p = line;
    size_t vsz = strlen(line) + 1;
    char *val = snewn(vsz, char);
    char key[64];
    while (kitty_auditparse_next(&p, key, sizeof(key), val, vsz)) {
        put_dataz(sb, key);
        put_dataz(sb, ":  ");
        put_dataz(sb, val);
        /* The machine tokens stay machine tokens in the FILE; the
         * unfolded view is where they get their sentence. */
        if (!strncmp(val, "fp-refused", 10))
            put_dataz(sb, KT_KALOG_FP_REFUSED_NOTE);
        put_dataz(sb, "\r\n");
    }
    sfree(val);
    return strbuf_to_str(sb);
}

/* The record window is resizable and had nothing that acted on it. One
 * modal instance at a time, so statics, as with the other two. */
static const struct kl_anchor auditdetail_anchors[] = {
    {IDC_AUDITDETAIL_TEXT,
     KL_ANCH_LEFT | KL_ANCH_TOP | KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
    {IDOK, KL_ANCH_RIGHT | KL_ANCH_BOTTOM},
};
static RECT auditdetail_baserects[lenof(auditdetail_anchors)];
static SIZE auditdetail_basesize, auditdetail_minsize;
static bool auditdetail_layout_ready = false;

static INT_PTR CALLBACK AuditDetailProc(HWND hwnd, UINT msg,
                                        WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
      case WM_INITDIALOG:
        kageant_set_window_icon(hwnd);
        SetDlgItemText(hwnd, IDC_AUDITDETAIL_TEXT, (const char *)lParam);
        anchored_capture(hwnd, auditdetail_anchors,
                         lenof(auditdetail_anchors), auditdetail_baserects,
                         &auditdetail_basesize, &auditdetail_minsize);
        auditdetail_layout_ready = true;
        return 1;
      case WM_SIZE:
        if (auditdetail_layout_ready && wParam != SIZE_MINIMIZED)
            anchored_relayout(hwnd, auditdetail_anchors,
                              lenof(auditdetail_anchors),
                              auditdetail_baserects, auditdetail_basesize);
        return 0;
      case WM_GETMINMAXINFO:
        /* The template size is the floor: below it the button and the box
         * start overlapping, which is what "resizable" used to look like. */
        if (auditdetail_layout_ready && auditdetail_minsize.cx) {
            MINMAXINFO *mmi = (MINMAXINFO *)lParam;
            mmi->ptMinTrackSize.x = auditdetail_minsize.cx;
            mmi->ptMinTrackSize.y = auditdetail_minsize.cy;
        }
        return 0;
      case WM_DESTROY:
        auditdetail_layout_ready = false;
        return 0;
      case WM_COMMAND:
        if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL) {
            EndDialog(hwnd, 1);
            return 0;
        }
        return 0;
      case WM_CLOSE:
        EndDialog(hwnd, 1);
        return 0;
    }
    return 0;
}

/*
 * KiTTY: the agent log window's Verify runs on a thread of its own: on a
 * full log (20 MB, tens of thousands of signed lines and events) it takes
 * seconds, and kageant's own thread must go on answering the pipe. The
 * button is off while it runs, the verdict line reads "Checking..."; the
 * report comes back to the window as KAGEANT_WM_VERIFY_DONE (lParam = the
 * strbuf, the window frees it). A window closed meanwhile: the thread frees
 * it itself. A window closed with the report still in its queue: freed at
 * WM_DESTROY. The one-check flag is cleared by the thread at its end, not by
 * the window: a report dropped with its window left the flag set, every
 * later Verify did nothing.
 */
#define KAGEANT_WM_VERIFY_DONE  (WM_APP + 14)
static volatile LONG auditview_verifying = 0;

struct auditview_verify_job {
    HWND hwnd;
    char *path, *run;
};

static DWORD WINAPI auditview_verify_thread(LPVOID arg)
{
    struct auditview_verify_job *j = (struct auditview_verify_job *)arg;
    strbuf *rep = strbuf_new();
    kitty_auditverify(j->path, NULL, j->run, rep);
    if (!PostMessage(j->hwnd, KAGEANT_WM_VERIFY_DONE, 0, (LPARAM)rep))
        strbuf_free(rep);
    sfree(j->path);
    sfree(j->run);
    sfree(j);
    InterlockedExchange(&auditview_verifying, 0);
    return 0;
}

/* The report into the window: the whole of it in the record box, the
 * verdict (its last line) under the list. */
static void auditview_verify_show(HWND hwnd, strbuf *rep)
{
    const char *last;
    while (rep->len >= 2 && rep->s[rep->len - 1] == '\n')
        strbuf_shrink_by(rep, 2);
    last = strrchr(rep->s, '\n');
    SetDlgItemText(hwnd, IDC_AUDIT_VERIFYLINE, last ? last + 1 : rep->s);
    SetDlgItemText(hwnd, IDC_AUDIT_DETAIL, rep->s);
}

static INT_PTR CALLBACK AuditViewProc(HWND hwnd, UINT msg,
                                      WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
      case KAGEANT_WM_VERIFY_DONE: {
        strbuf *rep = (strbuf *)lParam;
        auditview_verify_show(hwnd, rep);
        strbuf_free(rep);
        EnableWindow(GetDlgItem(hwnd, IDC_AUDIT_VERIFY), TRUE);
        return 0;
      }
      case WM_INITDIALOG: {
        HWND hlist = GetDlgItem(hwnd, IDC_AUDIT_LIST);
        LVCOLUMN col;
        kageant_set_window_icon(hwnd);
        {
            char *t = kitty_title_compose(KT_CAP_KA_AGENT_LOG,
                                          kitty_inifile_portable(),
                                          restricted_acl(), false);
            SetWindowText(hwnd, t);
            sfree(t);
        }
        ListView_SetExtendedListViewStyle(
            hlist, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
        memset(&col, 0, sizeof(col));
        col.mask = LVCF_TEXT | LVCF_WIDTH;
        col.pszText = KT_KALOG_COL_TIME;    col.cx = 125;
        ListView_InsertColumn(hlist, 0, &col);
        col.pszText = KT_KALOG_COL_EVENT;   col.cx = 70;
        ListView_InsertColumn(hlist, 1, &col);
        col.pszText = KT_KALOG_COL_RESULT;  col.cx = 75;
        ListView_InsertColumn(hlist, 2, &col);
        col.pszText = KT_KALOG_COL_KEY;       col.cx = 170;
        ListView_InsertColumn(hlist, 3, &col);
        col.pszText = KT_KALOG_COL_REQUESTER; col.cx = 130;
        ListView_InsertColumn(hlist, 4, &col);

        CheckDlgButton(hwnd, IDC_AUDIT_ENABLE,
                       kageant_audit_get() ? BST_CHECKED : BST_UNCHECKED);
        SetDlgItemText(hwnd, IDC_AUDIT_PATH,
                       *kitty_audit_path() ? kitty_audit_path()
                                           : KT_KALOG_NO_PATH);
        auditview_load();
        {
            int i;
            SendDlgItemMessage(hwnd, IDC_AUDIT_REQFILTER, CB_ADDSTRING, 0,
                               (LPARAM)KT_KALOG_ALL_APPS);
            for (i = 0; i < audit_nreqs; i++)
                SendDlgItemMessage(hwnd, IDC_AUDIT_REQFILTER, CB_ADDSTRING,
                                   0, (LPARAM)audit_reqs[i]);
            SendDlgItemMessage(hwnd, IDC_AUDIT_REQFILTER, CB_SETCURSEL,
                               0, 0);
        }
        /*
         * THE ROW-ALIGNER. Dialog units round differently per control
         * class, a closed combo sizes itself from the font regardless of
         * its template height, and a single-line edit top-anchors its
         * text inside whatever height it is given - so no template can
         * make this row line up exactly, and screenshots kept proving it.
         * Instead: the combo's natural height IS the row, and every other
         * control in the row is snapped to that top and height, to the
         * pixel. Labels carry SS_CENTERIMAGE so their text centres on the
         * same line; buttons and the checkbox centre their content
         * anyway.
         */
        {
            static const int row_ids[] = {
                IDC_AUDIT_FILTER_LBL, IDC_AUDIT_FILTER, IDC_AUDIT_APP_LBL,
                IDC_AUDIT_ENABLE, IDC_AUDIT_EVENTVIEWER, IDC_AUDIT_VERIFY,
                IDC_AUDIT_REFRESH, IDOK, 0
            };
            kitty_theme_align_row(hwnd, IDC_AUDIT_REQFILTER, row_ids);
        }
        {
            bool have_cols = auditview_restore_columns(hlist);
            auditview_populate(hwnd);
            if (!have_cols)
                auditview_default_columns(hlist);   /* content-sized, after
                                                     * the rows exist */
        }

        anchored_capture(hwnd, auditview_anchors, lenof(auditview_anchors),
                         auditview_baserects, &auditview_basesize,
                         &auditview_minsize);
        auditview_layout_ready = true;
        if (!auditview_restore_geometry(hwnd))
            kitty_auxpos_apply(hwnd, KR_DLGPOS_KA_AGENTLOG,
                               GetWindow(hwnd, GW_OWNER), 0);
        return 1;
      }
      case WM_SIZE:
        if (auditview_layout_ready && wParam != SIZE_MINIMIZED)
            anchored_relayout(hwnd, auditview_anchors,
                              lenof(auditview_anchors), auditview_baserects,
                              auditview_basesize);
        return 0;
      case WM_GETMINMAXINFO:
        if (auditview_layout_ready && auditview_minsize.cx) {
            MINMAXINFO *mmi = (MINMAXINFO *)lParam;
            mmi->ptMinTrackSize.x = auditview_minsize.cx;
            mmi->ptMinTrackSize.y = auditview_minsize.cy;
        }
        return 0;
      case WM_NOTIFY: {
        NMHDR *hdr = (NMHDR *)lParam;
        if (hdr->idFrom != IDC_AUDIT_LIST)
            return 0;
        /* Selecting a row fills the drill-down box with its FULL raw
         * record - fingerprints, requester path, everything, copyable. */
        if (hdr->code == LVN_ITEMCHANGED && !audit_repopulating) {
            NMLISTVIEW *nm = (NMLISTVIEW *)lParam;
            int idx = (int)nm->lParam;
            if ((nm->uNewState & LVIS_SELECTED) &&
                !(nm->uOldState & LVIS_SELECTED) &&
                idx >= 0 && idx < audit_nlines)
                SetDlgItemText(hwnd, IDC_AUDIT_DETAIL, audit_lines[idx]);
        }
        /* Double-click: the record unfolded, one field per line. */
        if (hdr->code == NM_DBLCLK && !audit_repopulating) {
            NMITEMACTIVATE *ia = (NMITEMACTIVATE *)lParam;
            if (ia->iItem >= 0) {
                LVITEM lvi;
                memset(&lvi, 0, sizeof(lvi));
                lvi.mask = LVIF_PARAM;
                lvi.iItem = ia->iItem;
                if (ListView_GetItem(hdr->hwndFrom, &lvi) &&
                    lvi.lParam >= 0 && lvi.lParam < audit_nlines) {
                    char *text = auditview_format_record(
                        audit_lines[lvi.lParam]);
                    DialogBoxParam(hinst, MAKEINTRESOURCE(IDD_AUDITDETAIL),
                                   hwnd, AuditDetailProc, (LPARAM)text);
                    sfree(text);
                }
            }
        }
        /* Colours: outcome decides the TEXT (green allowed, red refused,
         * amber warnings, blue infrastructure), the flow band decides the
         * BACKGROUND, so events that belong together read as one. High
         * contrast is left to the system, same as the key list. */
        if (hdr->code == NM_CUSTOMDRAW) {
            NMLVCUSTOMDRAW *cd = (NMLVCUSTOMDRAW *)lParam;
            LRESULT res = CDRF_DODEFAULT;
            if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) {
                res = CDRF_NOTIFYITEMDRAW;
            } else if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT) {
                HIGHCONTRASTA hc;
                hc.cbSize = sizeof(hc);
                if (!SystemParametersInfoA(SPI_GETHIGHCONTRAST,
                                           sizeof(hc), &hc, 0))
                    hc.dwFlags = 0;
                if (!(hc.dwFlags & HCF_HIGHCONTRASTON) &&
                    cd->nmcd.lItemlParam >= 0 &&
                    cd->nmcd.lItemlParam < audit_nlines) {
                    /* The MEANING of the line picks the colour; the theme
                     * decides what that meaning looks like. Literal RGBs here
                     * are what left this log painting dark green on white
                     * inside a dark window. */
                    bool dk = kitty_theme_window_dark(hwnd);
                    const char *l = audit_lines[cd->nmcd.lItemlParam];
                    /* A SELECTED row is painted in the system highlight
                     * colour, and a semantic ink chosen to sit on the log's
                     * own background is close to unreadable on it - dark
                     * green on selection blue. The selected row gives up its
                     * colour coding and takes the highlight's own pair, which
                     * is the one combination guaranteed to be legible.
                     *
                     * The control is ASKED whether the row is selected.
                     * cd->nmcd.uItemState looks like the obvious source and
                     * is not: at CDDS_ITEMPREPAINT its selection bit does not
                     * track the list, and reading it painted almost every row
                     * as selected - measured on a screenshot. */
                    if (ListView_GetItemState(cd->nmcd.hdr.hwndFrom,
                                              (int)cd->nmcd.dwItemSpec,
                                              LVIS_SELECTED) &
                        LVIS_SELECTED) {
                        cd->clrText = GetSysColor(COLOR_HIGHLIGHTTEXT);
                        cd->clrTextBk = GetSysColor(COLOR_HIGHLIGHT);
                        SetWindowLongPtr(hwnd, DWLP_MSGRESULT, CDRF_NEWFONT);
                        return 1;
                    }
                    char result[48], kind[48];
                    if (!auditview_field(l, "result", result, sizeof(result)))
                        result[0] = '\0';
                    if (!auditview_field(l, "ev", kind, sizeof(kind)))
                        kind[0] = '\0';
                    /* the same rule that makes an Event Log record a
                     * warning: refusals, failures, key file warnings */
                    if (kitty_audit_is_warning(kind, result))
                        cd->clrText = kitty_theme_ink(dk, KITTY_INK_BAD);
                    else if (strstr(l, "unavailable") ||
                             strstr(l, "error") ||
                             strstr(l, "ev=\"logrotate\""))
                        cd->clrText = kitty_theme_ink(dk, KITTY_INK_WARN);
                    else if (strstr(l, "ev=\"agent\"") ||
                             strstr(l, "ev=\"retry\""))
                        cd->clrText = kitty_theme_ink(dk, KITTY_INK_INFO);
                    else if (strstr(l, "result=\"allowed\"") ||
                             strstr(l, "result=\"loaded\"") ||
                             strstr(l, "result=\"done\""))
                        cd->clrText = kitty_theme_ink(dk, KITTY_INK_GOOD);
                    else
                        cd->clrText = kitty_theme_ink(dk, KITTY_INK_NORMAL);
                    cd->clrTextBk = kitty_theme_row_colour(
                        dk, audit_parity[cd->nmcd.lItemlParam] != 0);
                    /* CDRF_NEWFONT, or every colour above is discarded -
                     * the ListView custom-draw gotcha. */
                    res = CDRF_NEWFONT;
                }
            }
            SetWindowLongPtr(hwnd, DWLP_MSGRESULT, res);
            return 1;
        }
        return 0;
      }
      case WM_COMMAND:
        switch (LOWORD(wParam)) {
          case IDC_AUDIT_FILTER:
            if (HIWORD(wParam) == EN_CHANGE)
                auditview_populate(hwnd);
            return 0;
          case IDC_AUDIT_ENABLE:
            kageant_audit_set(
                IsDlgButtonChecked(hwnd, IDC_AUDIT_ENABLE) == BST_CHECKED);
            SetDlgItemText(hwnd, IDC_AUDIT_PATH,
                           *kitty_audit_path() ? kitty_audit_path()
                                               : KT_KALOG_NO_PATH);
            return 0;
          case IDC_AUDIT_REQFILTER:
            if (HIWORD(wParam) == CBN_SELCHANGE)
                auditview_populate(hwnd);
            return 0;
          case IDC_AUDIT_EVENTVIEWER:
            kageant_eventviewer_open(hwnd);
            return 0;
          case IDC_AUDIT_VERIFY: {
            /* The chain of the file this kageant writes, against the
             * anchors in the Windows Event Log, on a thread of its own
             * (auditview_verify_thread). The run writing the log now is
             * this one. */
            struct auditview_verify_job *j;
            HANDLE th;
            if (!*kitty_audit_path()) {
                strbuf *rep = strbuf_new();
                put_dataz(rep, KT_KALOG_NO_PATH);
                auditview_verify_show(hwnd, rep);
                strbuf_free(rep);
                return 0;
            }
            if (InterlockedExchange(&auditview_verifying, 1))
                return 0;                  /* one check at a time */
            j = snew(struct auditview_verify_job);
            j->hwnd = hwnd;
            j->path = dupstr(kitty_audit_path());
            j->run = kitty_audit_run_id() ? dupstr(kitty_audit_run_id()) : NULL;
            EnableWindow(GetDlgItem(hwnd, IDC_AUDIT_VERIFY), FALSE);
            SetDlgItemText(hwnd, IDC_AUDIT_VERIFYLINE, KT_KALOG_VERIFY_BUSY);
            th = CreateThread(NULL, 0, auditview_verify_thread, j, 0, NULL);
            if (th) {
                CloseHandle(th);
#ifdef KITTY_TEST_BUILD_LABEL
                /* KITTY_TEST_AUDITVERIFY_HOLD_MS=<ms>: this window's thread
                 * busy that long after the check started, so a close posted
                 * meanwhile lands before the check's report. */
                {
                    char ms[16];
                    DWORD n = GetEnvironmentVariableA(
                        "KITTY_TEST_AUDITVERIFY_HOLD_MS", ms, sizeof(ms));
                    if (n > 0 && n < sizeof(ms))
                        Sleep((DWORD)atoi(ms));
                }
#endif
            } else {
                /* no thread: the check here, as before */
                strbuf *rep = strbuf_new();
                kitty_auditverify(j->path, NULL, j->run, rep);
                auditview_verify_show(hwnd, rep);
                strbuf_free(rep);
                EnableWindow(GetDlgItem(hwnd, IDC_AUDIT_VERIFY), TRUE);
                InterlockedExchange(&auditview_verifying, 0);
                sfree(j->path);
                sfree(j->run);
                sfree(j);
            }
            return 0;
          }
          case IDC_AUDIT_REFRESH: {
            /* Reload re-derives the App list; keep the current slice if
             * the app is still present. */
            char cur[64];
            cur[0] = '\0';
            GetDlgItemText(hwnd, IDC_AUDIT_REQFILTER, cur, sizeof(cur));
            auditview_load();
            {
                int i, sel = 0;
                SendDlgItemMessage(hwnd, IDC_AUDIT_REQFILTER,
                                   CB_RESETCONTENT, 0, 0);
                SendDlgItemMessage(hwnd, IDC_AUDIT_REQFILTER, CB_ADDSTRING,
                                   0, (LPARAM)KT_KALOG_ALL_APPS);
                for (i = 0; i < audit_nreqs; i++) {
                    SendDlgItemMessage(hwnd, IDC_AUDIT_REQFILTER,
                                       CB_ADDSTRING, 0,
                                       (LPARAM)audit_reqs[i]);
                    if (!stricmp(audit_reqs[i], cur))
                        sel = i + 1;
                }
                SendDlgItemMessage(hwnd, IDC_AUDIT_REQFILTER, CB_SETCURSEL,
                                   sel, 0);
            }
            auditview_populate(hwnd);
            return 0;
          }
          case IDOK:
          case IDCANCEL:
            auditview_save_geometry(hwnd);
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;
      case WM_CLOSE:
        auditview_save_geometry(hwnd);
        DestroyWindow(hwnd);
        return 0;
      case WM_DESTROY: {
        MSG m;
        /* a check's report still queued for this window: freed here */
        while (PeekMessage(&m, hwnd, KAGEANT_WM_VERIFY_DONE,
                           KAGEANT_WM_VERIFY_DONE, PM_REMOVE))
            strbuf_free((strbuf *)m.lParam);
        auditview_free_lines();
        auditview_layout_ready = false;
        auditview = NULL;
        return 0;
      }
    }
    return 0;
}

/*
 * KiTTY: the [Agent] settings dialog, opened from the key list's Settings
 * button. It gathers the [Agent] options that are NOT already on the key
 * list window (confirm-key-use stays as the inline radios).
 *
 * The two side-effectful settings - OpenSSH integration and load-on-startup
 * - are routed through the existing tray-menu handlers when actually
 * changed, rather than reimplemented here: those handlers edit ~/.ssh files,
 * install autostart shortcuts and run conflict prompts, and there must be
 * exactly one copy of that logic. The removable-media options are honoured
 * only from kitty.ini, so they are greyed in a registry-authoritative
 * install.
 */
/*
 * The six pages, as lists of control IDs. One flat template holds every
 * control (see the note on IDD_KEYSETTINGS in pageant.rc); switching page is
 * showing one list and hiding the other five.
 *
 * A control that is missing from every list would be shown once and then
 * never hidden, so the tables are the definition of the layout, not a
 * shortcut - adding a control means adding it here in the same edit.
 */
/* KiTTY: the page the next opening of the settings shows instead of the
 * one it was left on (-1: that one) - set by a notice's click */
static int keysettings_open_page = -1;

static const int keysettings_page_agent[] = {
    IDC_SET_OPENSSH, IDC_SET_OPENSSHPIPE, IDC_SET_OSSHSERVICE,
    IDC_SET_L_EXTRAPIPE, IDC_SET_EXTRAPIPE, IDC_SET_SSHAUTHSOCK, IDC_SET_KNOWNHOSTS,
    IDC_SET_STARTUP,
    IDC_SET_LOADKEYS,
    IDC_SET_NOTIFY, IDC_SET_ARRIVAL,
    IDC_SET_L_NOTICE, IDC_SET_NOTICESECS, IDC_SET_L_NOTICEHINT,
    IDC_SET_L_THEME, IDC_SET_THEME, IDC_SET_L_THEMEHINT,
};
static const int keysettings_page_security[] = {
    IDC_SET_BLOCKADD, IDC_SET_BLOCKREMOVE, IDC_SET_ALLOWIPCLOCK,
    IDC_SET_BLOCKFWD, IDC_SET_ALLOWWMCD, IDC_SET_LEAVEWINDOW, IDC_SET_HELLO,
    IDC_SET_L_TTL, IDC_SET_TTL, IDC_SET_L_TTLHINT,
    IDC_SET_L_HELLOTTL, IDC_SET_HELLOTTL, IDC_SET_L_HELLOTTLHINT,
    IDC_SET_L_AUTOENC, IDC_SET_AUTOENCMODE, IDC_SET_AUTOENC, IDC_SET_L_AUTOENCHINT,
    IDC_SET_L_WINLOCK, IDC_SET_WINLOCK,
};
static const int keysettings_page_media[] = {
    IDC_SET_L_RETRY, IDC_SET_RETRY, IDC_SET_UNLOAD, IDC_SET_QUIET,
};
static const int keysettings_page_log[] = {
    IDC_SET_AGENTLOG, IDC_SET_L_LOGCHAINHINT,
    IDC_SET_L_LOGPATH, IDC_SET_AGENTLOGPATH,
    IDC_SET_L_LOGKB, IDC_SET_AGENTLOGKB,
    IDC_SET_L_LOGKEEP, IDC_SET_AGENTLOGKEEP,
    IDC_SET_L_LOGDAYS, IDC_SET_AGENTLOGDAYS,
    IDC_SET_L_LOGDEFAULT,
    IDC_SET_L_LOGSINK, IDC_SET_AGENTLOGSINK, IDC_SET_EVENTVIEWER,
    IDC_SET_L_LOGSINKHINT,
    IDC_SET_L_LOGNOTE,
};
static const int keysettings_page_clients[] = {
    IDC_SET_L_PIPECLIENTS, IDC_SET_PIPECLIENTS, IDC_SET_PIPECLIENTS_CHG,
    IDC_SET_L_PIPEPOLICY, IDC_SET_L_REFUSED, IDC_SET_REFUSED,
    IDC_SET_TRUSTCLIENT, IDC_SET_L_CLIENTSNOTE, IDC_SET_TAPANEL,
};
#define KEYSETTINGS_PAGE_CLIENTS 4   /* its index below */
static const int keysettings_page_forwarding[] = {
    IDC_SET_L_FWDLIST, IDC_SET_FWDLIST, IDC_SET_FWDADDPIPE, IDC_SET_FWDADDWIN,
    IDC_SET_FWDREMOVE, IDC_SET_FWDUP, IDC_SET_FWDDOWN, IDC_SET_FWDTRUST,
    IDC_SET_L_FWDHOLDERS, IDC_SET_FWDTRUSTED, IDC_SET_FWDANY,
    IDC_SET_FWDSHIELD, IDC_SET_L_FWDLISTWAIT, IDC_SET_FWDLISTWAIT,
    IDC_SET_L_FWDLISTHINT, IDC_SET_L_FWDSIGNWAIT, IDC_SET_FWDSIGNWAIT,
    IDC_SET_L_FWDSIGNHINT, IDC_SET_L_FWDNOTE,
};
#define KEYSETTINGS_PAGE_FORWARDING 5

static const struct keysettings_page {
    const char *title;
    const int *ids;
    int nids;
} keysettings_pages[] = {
    {KT_KASET_TAB_AGENT, keysettings_page_agent, lenof(keysettings_page_agent)},
    {KT_KASET_TAB_SECURITY, keysettings_page_security, lenof(keysettings_page_security)},
    {KT_KASET_TAB_MEDIA, keysettings_page_media, lenof(keysettings_page_media)},
    {KT_KASET_TAB_LOG, keysettings_page_log, lenof(keysettings_page_log)},
    {KT_KASET_TAB_CLIENTS, keysettings_page_clients, lenof(keysettings_page_clients)},
    {KT_KASET_TAB_FORWARDING, keysettings_page_forwarding, lenof(keysettings_page_forwarding)},
};

/*
 * Show one page and hide the rest. Hiding also takes the controls out of the
 * tab order, which is the whole reason this is ShowWindow rather than moving
 * them off-screen: an invisible control that still answers Tab would let the
 * keyboard walk onto a page nobody can see.
 */
static void keysettings_show_page(HWND hwnd, int page)
{
    size_t p;
    int i;

    for (p = 0; p < lenof(keysettings_pages); p++) {
        int show = ((int)p == page) ? SW_SHOW : SW_HIDE;
        for (i = 0; i < keysettings_pages[p].nids; i++) {
            HWND c = GetDlgItem(hwnd, keysettings_pages[p].ids[i]);
            if (c)
                ShowWindow(c, show);
        }
    }
}

/*
 * KiTTY: the Clients page - "Pipe clients" and the programs refused since
 * kageant started (kageant_accept_client below fills the list). The mode
 * and the trusted list live in the machine key or a policy key; this page
 * writes neither itself: Change... and Trust... start kageant elevated
 * (-pipeclients, -trustclient), which asks again, No the default. The
 * elevated copy runs on a thread of its own: ShellExecuteEx waits while
 * UAC asks, and the agent must answer meanwhile.
 */
#define KAC_MAX 16                /* rows of the refused list */
static struct kac_refused {
    char *path;                   /* NULL: the program could not be read */
    unsigned long pid;
    char *signer;                 /* the Signer column's text */
    time_t when;
} kac_refused[KAC_MAX];
static int kac_nrefused;
static HWND keysettings_dlg;      /* the open settings dialog, or NULL */
static volatile LONG kac_elev_busy;   /* an elevated copy runs */
static DWORD kac_elev_err;        /* ShellExecuteEx's error (code KAC_EXIT_LAUNCH) */
#define KAC_EXIT_LAUNCH 1000      /* the elevated copy did not start */
static char *kac_trust_path;      /* the program of the running -trustclient */
enum { KAGEANT_ELEV_MODE, KAGEANT_ELEV_TRUST,
       KAGEANT_ELEV_FWDMODE, KAGEANT_ELEV_FWDTRUST };
static void keysettings_fwd_buttons(HWND hwnd);   /* the Forwarding page */
static void keysettings_fwd_mode(HWND hwnd);
static void kaf_probe_start(HWND hwnd);

/* Whether this Windows reports a pipe client's process: Windows XP has no
 * GetNamedPipeClientProcessId (handle-socket.c finds no client pid), so
 * "trusted" cannot judge anyone there. Then it is not offered, an elevated
 * -pipeclients trusted is refused, and a value already set (machine key,
 * policy) is not applied: every program is served, with one record and one
 * notice per run. */
static bool kac_can_judge(void)
{
    static int known = -1;
    if (known < 0)
        known = GetProcAddress(GetModuleHandleA("kernel32.dll"),
                               "GetNamedPipeClientProcessId") != NULL;
    return known;
}

/* The row's Program text (sfree it) and its Time text into `when`. */
static char *kac_row_text(const struct kac_refused *r, char *when, size_t wsz)
{
    struct tm *tm;
    time_t now = time(NULL);
    struct tm today = *localtime(&now);
    char *prog = r->path ? dupstr(r->path)
                         : dupprintf(KT_KAC_PROGRAM_UNKNOWN_FMT, r->pid);
    tm = localtime(&r->when);
    if (!tm)
        when[0] = '\0';
    else if (tm->tm_year == today.tm_year && tm->tm_yday == today.tm_yday)
        strftime(when, wsz, "%H:%M:%S", tm);
    else
        strftime(when, wsz, "%Y-%m-%d %H:%M", tm);
    return prog;
}

/* The selected row with a program file, -1 for none. */
static int kac_selected(HWND hwnd)
{
    int i = ListView_GetNextItem(GetDlgItem(hwnd, IDC_SET_REFUSED), -1,
                                 LVNI_SELECTED);
    return (i >= 0 && i < kac_nrefused && kac_refused[i].path) ? i : -1;
}

/* The buttons: Change... unless a policy sets the mode, Trust... with a
 * row selected; neither while an elevated copy runs. */
static void keysettings_clients_buttons(HWND hwnd)
{
    int src;
    int busy = kac_elev_busy != 0;
    (void)kageant_pipeclients_get(&src);
    EnableWindow(GetDlgItem(hwnd, IDC_SET_PIPECLIENTS_CHG),
                 !busy && kac_can_judge() && src != KS_SOURCE_MACHINE_POLICY &&
                 src != KS_SOURCE_USER_POLICY);
    EnableWindow(GetDlgItem(hwnd, IDC_SET_TRUSTCLIENT),
                 !busy && kac_selected(hwnd) >= 0);
}

static void keysettings_clients_fill(HWND hwnd)
{
    HWND lv = GetDlgItem(hwnd, IDC_SET_REFUSED);
    int src, on = kageant_pipeclients_get(&src), i;
    int judge = kac_can_judge();
    SetDlgItemText(hwnd, IDC_SET_PIPECLIENTS,
                   on && judge ? KT_KAC_MODE_TRUSTED : KT_KAC_MODE_ALL);
    /* the policy line is text, not shown or hidden: page switching owns
     * the visibility. On Windows XP it holds why the mode is not there. */
    SetDlgItemText(hwnd, IDC_SET_L_PIPEPOLICY,
                   !judge ? KT_KAC_XP_NA :
                   (src == KS_SOURCE_MACHINE_POLICY ||
                    src == KS_SOURCE_USER_POLICY) ? KT_KAC_BY_POLICY : "");
    ListView_DeleteAllItems(lv);
    for (i = 0; i < kac_nrefused; i++) {
        char when[32];
        LVITEMA it;
        char *prog = kac_row_text(&kac_refused[i], when, sizeof(when));
        memset(&it, 0, sizeof(it));
        it.mask = LVIF_TEXT;
        it.iItem = i;
        it.pszText = prog;
        SendMessageA(lv, LVM_INSERTITEMA, 0, (LPARAM)&it);
        ListView_SetItemText(lv, i, 1, kac_refused[i].signer);
        ListView_SetItemText(lv, i, 2, when);
        sfree(prog);
    }
    keysettings_clients_buttons(hwnd);
}

static void keysettings_clients_init(HWND hwnd)
{
    static const char *const cols[] = {
        KT_KAC_COL_PROGRAM, KT_KAC_COL_SIGNER, KT_KAC_COL_TIME,
    };
    static const int widths[] = { 130, 72, 54 };   /* dialog units */
    HWND lv = GetDlgItem(hwnd, IDC_SET_REFUSED);
    size_t c;
    ListView_SetExtendedListViewStyle(lv, LVS_EX_FULLROWSELECT |
                                      LVS_EX_LABELTIP | LVS_EX_DOUBLEBUFFER);
    for (c = 0; c < lenof(cols); c++) {
        LVCOLUMNA col;
        RECT r = { 0, 0, widths[c], 0 };
        MapDialogRect(hwnd, &r);
        memset(&col, 0, sizeof(col));
        col.mask = LVCF_TEXT | LVCF_WIDTH;
        col.pszText = (char *)cols[c];
        col.cx = r.right;
        SendMessageA(lv, LVM_INSERTCOLUMNA, c, (LPARAM)&col);
    }
    SendDlgItemMessage(hwnd, IDC_SET_PIPECLIENTS_CHG, 0x160C /* BCM_SETSHIELD */,
                       0, TRUE);
    SendDlgItemMessage(hwnd, IDC_SET_TRUSTCLIENT, 0x160C /* BCM_SETSHIELD */,
                       0, TRUE);
    keysettings_clients_fill(hwnd);
}

struct kac_elev { HWND dlg; int which; char *args; };
static DWORD WINAPI kac_elev_thread(void *arg)
{
    struct kac_elev *e = (struct kac_elev *)arg;
    SHELLEXECUTEINFOA sei;
    char *exe = kitty_module_path_dup(NULL);
    DWORD code = KAC_EXIT_LAUNCH;
    HANDLE hold = INVALID_HANDLE_VALUE;
    BOOL ok = FALSE;
    HRESULT co = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED |
                                      COINIT_DISABLE_OLE1DDE);
    memset(&sei, 0, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC;
    sei.hwnd = e->dlg;
    sei.lpVerb = "runas";
    sei.lpFile = exe;
    sei.lpParameters = e->args;
    sei.nShow = SW_SHOWNORMAL;
    if (exe) {
        /* the elevated copy must be this file or one signed by the
         * publisher: refused, event 900 with check self-start */
        ok = kitty_selfstart_check(exe, NULL, &hold) && ShellExecuteExA(&sei);
        kitty_selfstart_release(hold);
    }
    if (ok) {
        code = 1;
        if (sei.hProcess) {
            /* the elevated copy asks first: no time limit */
            WaitForSingleObject(sei.hProcess, INFINITE);
            if (!GetExitCodeProcess(sei.hProcess, &code))
                code = 1;
            CloseHandle(sei.hProcess);
        }
    } else {
        kac_elev_err = exe ? GetLastError() : ERROR_FILE_NOT_FOUND;
    }
    if (SUCCEEDED(co))
        CoUninitialize();
    sfree(exe);
    InterlockedExchange(&kac_elev_busy, 0);
    PostMessage(e->dlg, KAGEANT_WM_ELEV_DONE, (WPARAM)code, (LPARAM)e->which);
    sfree(e->args);
    sfree(e);
    return 0;
}

/* kageant elevated with `args` (sfree'd here); the result arrives as
 * KAGEANT_WM_ELEV_DONE on the dialog. */
static void kac_elevate(HWND hwnd, int which, char *args)
{
    struct kac_elev *e;
    HANDLE t;
    if (InterlockedCompareExchange(&kac_elev_busy, 1, 0) != 0) {
        sfree(args);
        return;
    }
    e = snew(struct kac_elev);
    e->dlg = hwnd;
    e->which = which;
    e->args = args;
    t = CreateThread(NULL, 0, kac_elev_thread, e, 0, NULL);
    if (!t) {
        InterlockedExchange(&kac_elev_busy, 0);
        sfree(e->args);
        sfree(e);
        return;
    }
    CloseHandle(t);
    keysettings_clients_buttons(hwnd);
    keysettings_fwd_buttons(hwnd);
}

/* The elevated copy ended: a declined question or a cancelled UAC prompt
 * changes nothing and says nothing; a failure is shown. */
static void kac_elev_done(HWND hwnd, DWORD code, int which, const char *path)
{
    char *msg = NULL;
    bool fwd = which == KAGEANT_ELEV_FWDMODE || which == KAGEANT_ELEV_FWDTRUST;
    if (fwd) {
        /* the radios from the store: a declined question puts them back */
        keysettings_fwd_mode(hwnd);
        keysettings_fwd_buttons(hwnd);
        if (code == 0 && which == KAGEANT_ELEV_FWDTRUST)
            kaf_probe_start(hwnd);
    }
    if (code == 0 && fwd) {
        /* done: nothing more to show */
    } else if (code == 0 && which == KAGEANT_ELEV_TRUST && path) {
        int i, j;
        for (i = j = 0; i < kac_nrefused; i++) {
            if (kac_refused[i].path && !stricmp(kac_refused[i].path, path)) {
                sfree(kac_refused[i].path);
                sfree(kac_refused[i].signer);
                continue;
            }
            kac_refused[j++] = kac_refused[i];
        }
        kac_nrefused = j;
    } else if (code == 3) {
        msg = dupstr(KT_TA_NOT_TRUSTABLE);
    } else if (code == KAC_EXIT_LAUNCH &&
               kac_elev_err == ERROR_INVALID_IMAGE_HASH) {
        msg = dupstr(KT_KAC_SELFSTART_REFUSED);
    } else if (code == KAC_EXIT_LAUNCH && kac_elev_err != ERROR_CANCELLED) {
        msg = dupprintf(KT_SEC_HARD_FAILED_FMT, kitty_win_reason(kac_elev_err));
    } else if (code == 1) {
        msg = dupprintf(KT_SEC_HARD_FAILED_FMT,
                        kitty_win_reason(ERROR_ACCESS_DENIED));
    }
    keysettings_clients_fill(hwnd);
    if (msg) {
        kitty_message_box(hwnd, msg, fwd ? KT_CAP_KA_FORWARDING
                                         : KT_CAP_KA_PIPECLIENTS,
                          MB_ICONWARNING | MB_OK);
        sfree(msg);
    }
}

/* Change...: the other mode, through the elevated copy */
static void kac_change_mode(HWND hwnd)
{
    kac_elevate(hwnd, KAGEANT_ELEV_MODE,
                dupstr(kageant_pipeclients_get(NULL) ? "-pipeclients all"
                                                     : "-pipeclients trusted"));
}

/* Trust...: the selected row's program, role client */
static void kac_trust(HWND hwnd)
{
    int i = kac_selected(hwnd);
    if (i < 0 || kac_elev_busy)
        return;
    sfree(kac_trust_path);
    kac_trust_path = dupstr(kac_refused[i].path);
    kac_elevate(hwnd, KAGEANT_ELEV_TRUST,
                dupprintf("-trustclient \"%s\"", kac_refused[i].path));
}

/* a radio clicked: "Targets" through the elevated copy */
static void kaf_change_mode(HWND hwnd, bool any)
{
    if (!!kageant_fwd_any_get(NULL) == any)
        return;
    if (kac_elev_busy) {
        keysettings_fwd_mode(hwnd);   /* the radios back: nothing started */
        return;
    }
    kac_elevate(hwnd, KAGEANT_ELEV_FWDMODE,
                dupstr(any ? "-forwardholders any"
                           : "-forwardholders trusted"));
}

/*
 * KiTTY: the Forwarding page (kitty_agentfwd.c).
 * The target list is the user's: the page edits a copy, OK stores it. The
 * columns Held by and Signer come from a probe on a thread of its own (it
 * reads each holder's signature): a probe started for an older list is
 * dropped. "Targets" lives in the machine key or a policy: the radios
 * start kageant elevated (-forwardholders), Trust... too (-trustagent,
 * role agent). A policy's target list greys the list buttons, Windows XP
 * the whole page.
 */
struct kaf_row {
    char *target;
    char *held;                   /* the Held by column, NULL: not probed */
    char *signer;
    char *program;                /* the holder's file, for Trust... */
    bool untrusted;               /* held by a program Trust... can add */
};
static struct kaf_row kaf_rows[KAGEANT_FWD_MAX_TARGETS];
static int kaf_n;
static bool kaf_changed;          /* the list differs from the store */
static LONG kaf_gen;              /* raised by every change of the list */

struct kaf_probe {
    HWND dlg;
    LONG gen;
    int n;
    char *target[KAGEANT_FWD_MAX_TARGETS];
    int state[KAGEANT_FWD_MAX_TARGETS];
    char *program[KAGEANT_FWD_MAX_TARGETS];
    char *signer[KAGEANT_FWD_MAX_TARGETS];
    int trusted[KAGEANT_FWD_MAX_TARGETS];
};

/* Test builds, KITTY_TEST_FWD_PROBE_TRACE=<file>: each probe of the
 * Forwarding page's holders, one line at its start, one at its end. */
static void kaf_probe_trace(const char *what)
{
#ifdef KITTY_TEST_BUILD_LABEL
    const char *path = getenv("KITTY_TEST_FWD_PROBE_TRACE");
    FILE *fp;
    if (path && *path && (fp = fopen(path, "a")) != NULL) {
        fprintf(fp, "probe %s\n", what);
        fclose(fp);
    }
#else
    (void)what;
#endif
}

static void kaf_probe_free(struct kaf_probe *p)
{
    int i;
    for (i = 0; i < p->n; i++) {
        sfree(p->target[i]);
        sfree(p->program[i]);
        sfree(p->signer[i]);
    }
    sfree(p);
}

static DWORD WINAPI kaf_probe_thread(void *arg)
{
    struct kaf_probe *p = (struct kaf_probe *)arg;
    int i;
    for (i = 0; i < p->n; i++)
        p->state[i] = kageant_fwd_probe(p->target[i], &p->program[i],
                                        &p->signer[i], &p->trusted[i]);
    if (!PostMessage(p->dlg, KAGEANT_WM_FWD_PROBED, 0, (LPARAM)p)) {
        kaf_probe_trace("freed: dialog gone");
        kaf_probe_free(p);        /* the dialog is gone */
    }
    return 0;
}

static void kaf_probe_start(HWND hwnd)
{
    struct kaf_probe *p;
    HANDLE t;
    int i;
    if (!kageant_fwd_supported() || !kaf_n)
        return;
    p = snew(struct kaf_probe);
    memset(p, 0, sizeof(*p));
    p->dlg = hwnd;
    p->gen = kaf_gen;
    p->n = kaf_n;
    for (i = 0; i < kaf_n; i++)
        p->target[i] = dupstr(kaf_rows[i].target);
    kaf_probe_trace("start");
    t = CreateThread(NULL, 0, kaf_probe_thread, p, 0, NULL);
    if (t) {
        CloseHandle(t);
    } else {
        kaf_probe_trace("freed: no thread");
        kaf_probe_free(p);
    }
}

static void kaf_rows_clear(void)
{
    int i;
    for (i = 0; i < kaf_n; i++) {
        sfree(kaf_rows[i].target);
        sfree(kaf_rows[i].held);
        sfree(kaf_rows[i].signer);
        sfree(kaf_rows[i].program);
    }
    memset(kaf_rows, 0, sizeof(kaf_rows));
    kaf_n = 0;
}

static int kaf_selected(HWND hwnd)
{
    int i = ListView_GetNextItem(GetDlgItem(hwnd, IDC_SET_FWDLIST), -1,
                                 LVNI_SELECTED);
    return (i >= 0 && i < kaf_n) ? i : -1;
}

/* The buttons and radios: the list's buttons unless a policy sets the
 * list, Trust... for a row held by a program not trusted, the radios
 * unless a policy sets "Targets". Nothing on Windows XP or while an
 * elevated copy runs. */
static void keysettings_fwd_buttons(HWND hwnd)
{
    int sel = kaf_selected(hwnd), src;
    bool ok = kageant_fwd_supported();
    bool list = ok && !kageant_fwd_targets_policy();
    bool busy = kac_elev_busy != 0;
    (void)kageant_fwd_any_get(&src);
    EnableWindow(GetDlgItem(hwnd, IDC_SET_FWDADDPIPE),
                 list && kaf_n < KAGEANT_FWD_MAX_TARGETS);
    EnableWindow(GetDlgItem(hwnd, IDC_SET_FWDADDWIN),
                 list && kaf_n < KAGEANT_FWD_MAX_TARGETS);
    EnableWindow(GetDlgItem(hwnd, IDC_SET_FWDREMOVE), list && sel >= 0);
    EnableWindow(GetDlgItem(hwnd, IDC_SET_FWDUP), list && sel > 0);
    EnableWindow(GetDlgItem(hwnd, IDC_SET_FWDDOWN),
                 list && sel >= 0 && sel < kaf_n - 1);
    EnableWindow(GetDlgItem(hwnd, IDC_SET_FWDTRUST),
                 ok && !busy && sel >= 0 && kaf_rows[sel].untrusted &&
                 kaf_rows[sel].program);
    ok = ok && !busy && src != KS_SOURCE_MACHINE_POLICY &&
        src != KS_SOURCE_USER_POLICY;
    EnableWindow(GetDlgItem(hwnd, IDC_SET_FWDTRUSTED), ok);
    EnableWindow(GetDlgItem(hwnd, IDC_SET_FWDANY), ok);
}

static void keysettings_fwd_fit(HWND hwnd);

/* The list control from kaf_rows, the selection kept at sel */
static void keysettings_fwd_show(HWND hwnd, int sel)
{
    HWND lv = GetDlgItem(hwnd, IDC_SET_FWDLIST);
    int i;
    ListView_DeleteAllItems(lv);
    for (i = 0; i < kaf_n; i++) {
        LVITEMA it;
        bool win = !strcmp(kaf_rows[i].target, KAGEANT_FWD_WINDOW);
        memset(&it, 0, sizeof(it));
        it.mask = LVIF_TEXT;
        it.iItem = i;
        it.pszText = win ? (char *)KT_KAF_WINDOW_ROW : kaf_rows[i].target;
        SendMessageA(lv, LVM_INSERTITEMA, 0, (LPARAM)&it);
        ListView_SetItemText(lv, i, 1,
                             kaf_rows[i].held ? kaf_rows[i].held : "");
        ListView_SetItemText(lv, i, 2,
                             kaf_rows[i].signer ? kaf_rows[i].signer : "");
    }
    if (sel >= 0 && sel < kaf_n)
        ListView_SetItemState(lv, sel, LVIS_SELECTED | LVIS_FOCUSED,
                              LVIS_SELECTED | LVIS_FOCUSED);
    keysettings_fwd_fit(hwnd);
    keysettings_fwd_buttons(hwnd);
}

/* the radios and the note from the stores */
static void keysettings_fwd_mode(HWND hwnd)
{
    int src, any = kageant_fwd_any_get(&src);
    bool pol = src == KS_SOURCE_MACHINE_POLICY ||
        src == KS_SOURCE_USER_POLICY || kageant_fwd_targets_policy();
    char *note;
    CheckRadioButton(hwnd, IDC_SET_FWDTRUSTED, IDC_SET_FWDANY,
                     any ? IDC_SET_FWDANY : IDC_SET_FWDTRUSTED);
    if (!kageant_fwd_supported())
        note = dupstr(KT_KAF_XP_NA);
    else if (pol)
        note = dupprintf("%s %s", KT_KAC_BY_POLICY,
                         KT_RC_KEYSETTINGS_FWD_NOTE);
    else
        note = dupstr(KT_RC_KEYSETTINGS_FWD_NOTE);
    SetDlgItemText(hwnd, IDC_SET_L_FWDNOTE, note);
    sfree(note);
}

/*
 * The Forwarding page's list columns. Not set by a drag: each column fits
 * its longest text or its heading, the last one also fills the list. Set by
 * a drag (stored in [Agent] forwardlistcolumns): the stored widths, the
 * last column at least up to the list's right edge. The drag: live, as in
 * the key list (keylist_lv_subclass).
 */
static bool kaf_cols_kept;
static int kaf_cols[3];

static void keysettings_fwd_fit(HWND hwnd)
{
    HWND lv = GetDlgItem(hwnd, IDC_SET_FWDLIST);
    RECT rc;
    int c, used = 0;
    if (!kaf_cols_kept) {
        for (c = 0; c < 3; c++)
            ListView_SetColumnWidth(lv, c, LVSCW_AUTOSIZE_USEHEADER);
        return;
    }
    for (c = 0; c < 2; c++) {
        ListView_SetColumnWidth(lv, c, kaf_cols[c]);
        used += kaf_cols[c];
    }
    GetClientRect(lv, &rc);
    ListView_SetColumnWidth(lv, 2, kaf_cols[2] > rc.right - used ?
                            kaf_cols[2] : rc.right - used);
}

static void keysettings_fwd_cols_save(HWND hwnd)
{
    HWND lv = GetDlgItem(hwnd, IDC_SET_FWDLIST);
    char s[40];
    int c;
    for (c = 0; c < 3; c++)
        kaf_cols[c] = ListView_GetColumnWidth(lv, c);
    kaf_cols_kept = true;
    sprintf(s, "%d,%d,%d", kaf_cols[0], kaf_cols[1], kaf_cols[2]);
    kageant_setting_str_set(KI_AGENT_FORWARDLISTCOLUMNS, "ForwardListColumns",
                            s);
}

static void keysettings_fwd_init(HWND hwnd)
{
    static const char *const cols[] = {
        KT_KAF_COL_TARGET, KT_KAF_COL_HELDBY, KT_KAF_COL_SIGNER,
    };
    static const int widths[] = { 112, 70, 74 };   /* dialog units */
    HWND lv = GetDlgItem(hwnd, IDC_SET_FWDLIST);
    char **list = NULL;
    size_t c;
    int i, n;
    HICON shield = NULL;

    ListView_SetExtendedListViewStyle(lv, LVS_EX_FULLROWSELECT |
                                      LVS_EX_LABELTIP | LVS_EX_DOUBLEBUFFER);
    for (c = 0; c < lenof(cols); c++) {
        LVCOLUMNA col;
        RECT r = { 0, 0, widths[c], 0 };
        MapDialogRect(hwnd, &r);
        memset(&col, 0, sizeof(col));
        col.mask = LVCF_TEXT | LVCF_WIDTH;
        col.pszText = (char *)cols[c];
        col.cx = r.right;
        SendMessageA(lv, LVM_INSERTCOLUMNA, c, (LPARAM)&col);
    }
    /* stored widths: three numbers above 0, else the fit */
    {
        char *s = kageant_setting_str_dup(KI_AGENT_FORWARDLISTCOLUMNS,
                                          "ForwardListColumns");
        kaf_cols_kept = s && sscanf(s, "%d,%d,%d", &kaf_cols[0],
                                    &kaf_cols[1], &kaf_cols[2]) == 3 &&
            kaf_cols[0] > 0 && kaf_cols[1] > 0 && kaf_cols[2] > 0;
        sfree(s);
    }
    {
        HWND hh = ListView_GetHeader(lv);
        SetWindowSubclass(lv, keylist_lv_subclass, 1,
                          (DWORD_PTR)KAGEANT_WM_FWD_COLSAVE);
        if (hh)
            SetWindowSubclass(hh, keylist_hdr_subclass, 1, 0);
    }
    SendDlgItemMessage(hwnd, IDC_SET_FWDTRUST, 0x160C /* BCM_SETSHIELD */,
                       0, TRUE);
    /* the shield beside the radios: IDI_SHIELD (Windows Vista and later) */
    shield = (HICON)LoadImage(NULL, MAKEINTRESOURCE(32518), IMAGE_ICON,
                              GetSystemMetrics(SM_CXSMICON),
                              GetSystemMetrics(SM_CYSMICON), LR_SHARED);
    if (shield)
        SendDlgItemMessage(hwnd, IDC_SET_FWDSHIELD, STM_SETICON,
                           (WPARAM)shield, 0);
    kaf_rows_clear();
    n = kageant_fwd_targets_get(&list);
    for (i = 0; i < n; i++) {
        if (kaf_n < KAGEANT_FWD_MAX_TARGETS)
            kaf_rows[kaf_n++].target = list[i];
        else
            sfree(list[i]);
    }
    sfree(list);
    kaf_changed = false;
    InterlockedIncrement(&kaf_gen);
    keysettings_fwd_mode(hwnd);
    keysettings_fwd_show(hwnd, -1);
    if (!kageant_fwd_supported()) {
        static const int ids[] = {
            IDC_SET_L_FWDLIST, IDC_SET_FWDLIST, IDC_SET_FWDADDPIPE,
            IDC_SET_FWDADDWIN, IDC_SET_FWDREMOVE, IDC_SET_FWDUP,
            IDC_SET_FWDDOWN, IDC_SET_FWDTRUST, IDC_SET_L_FWDHOLDERS,
            IDC_SET_FWDTRUSTED, IDC_SET_FWDANY, IDC_SET_L_FWDLISTWAIT,
            IDC_SET_FWDLISTWAIT, IDC_SET_L_FWDLISTHINT,
            IDC_SET_L_FWDSIGNWAIT, IDC_SET_FWDSIGNWAIT, IDC_SET_L_FWDSIGNHINT,
        };
        for (c = 0; c < lenof(ids); c++)
            EnableWindow(GetDlgItem(hwnd, ids[c]), FALSE);
        return;
    }
    kaf_probe_start(hwnd);
}

/* the probe's answer: taken only for the list it was started for */
static void keysettings_fwd_probed(HWND hwnd, struct kaf_probe *p)
{
    int i;
    if (p->gen != kaf_gen || p->n != kaf_n) {
        kaf_probe_free(p);
        return;
    }
    for (i = 0; i < kaf_n; i++) {
        struct kaf_row *r = &kaf_rows[i];
        const char *base;
        sfree(r->held);
        sfree(r->signer);
        sfree(r->program);
        r->held = r->signer = r->program = NULL;
        r->untrusted = false;
        switch (p->state[i]) {
          case KFWD_PROBE_HELD:
            base = strrchr(p->program[i], '\\');
            r->held = p->trusted[i]
                ? dupstr(base ? base + 1 : p->program[i])
                : dupprintf("%s %s", base ? base + 1 : p->program[i],
                            KT_KAF_HELD_UNTRUSTED);
            r->signer = p->signer[i];
            p->signer[i] = NULL;
            r->program = p->program[i];
            p->program[i] = NULL;
            r->untrusted = !p->trusted[i];
            break;
          case KFWD_PROBE_SELF:
            r->held = dupstr(KT_KAF_HELD_SELF);
            break;
          case KFWD_PROBE_UNKNOWN:
            r->held = dupstr(KT_KAF_HELD_UNKNOWN);
            break;
          default:
            r->held = dupstr(KT_KAF_HELD_NONE);
            break;
        }
    }
    kaf_probe_free(p);
    keysettings_fwd_show(hwnd, kaf_selected(hwnd));
}

/* a new target at the end of the list, unless it is there already */
static void keysettings_fwd_add(HWND hwnd, const char *target)
{
    int i;
    for (i = 0; i < kaf_n; i++)
        if (!stricmp(kaf_rows[i].target, target)) {
            kitty_message_box(hwnd, KT_KAF_DUPLICATE, KT_CAP_KA_FORWARDING,
                              MB_ICONINFORMATION | MB_OK);
            return;
        }
    if (kaf_n >= KAGEANT_FWD_MAX_TARGETS) {
        char *m = dupprintf(KT_KAF_FULL_FMT, KAGEANT_FWD_MAX_TARGETS);
        kitty_message_box(hwnd, m, KT_CAP_KA_FORWARDING,
                          MB_ICONINFORMATION | MB_OK);
        sfree(m);
        return;
    }
    memset(&kaf_rows[kaf_n], 0, sizeof(kaf_rows[kaf_n]));
    kaf_rows[kaf_n++].target = dupstr(target);
    kaf_changed = true;
    InterlockedIncrement(&kaf_gen);
    keysettings_fwd_show(hwnd, kaf_n - 1);
    kaf_probe_start(hwnd);
}

/* Add pipe...: the full pipe path the box returns (EndDialog 1) */
static char kaf_pipe_path[224];

/* Test builds, KITTY_TEST_HELP_TRACE=<file>: the topic each F1 opens, one
 * line each, so a harness can check it without the help viewer. */
static void kageant_help_trace(const char *topic)
{
#ifdef KITTY_TEST_BUILD_LABEL
    const char *path = getenv("KITTY_TEST_HELP_TRACE");
    FILE *fp;
    if (path && *path && (fp = fopen(path, "a")) != NULL) {
        fprintf(fp, "%s\n", topic);
        fclose(fp);
    }
#else
    (void)topic;
#endif
}

/* The Clients page's Trusted Agents...: the kitty.exe beside kageant on that
 * panel, after the check every tray launch passes. */
static void kageant_open_trusted_agents(HWND hwnd)
{
    char *args;
    if (!kageant_kitty_launch_allowed(hwnd))
        return;
    args = dupprintf("%s-cfgpanel \"Application/Security/Trusted Agents\"",
                     restrict_putty_acl ? "-restrict-acl " : "");
    if ((INT_PTR)ShellExecute(hwnd, NULL, putty_path, args, _T(""),
                              SW_SHOW) <= 32)
        kageant_start_failed(hwnd, putty_path);
    sfree(args);
}

/* A forwarding target of that path in the Forwarding page's list */
static bool kaf_has_target(const char *path)
{
    int i;
    for (i = 0; i < kaf_n; i++)
        if (kaf_rows[i].target && !stricmp(kaf_rows[i].target, path))
            return true;
    return false;
}

/* A pipe of that path exists now. WaitNamedPipe: no connection made, the
 * holder sees nothing. */
static bool kaf_pipe_exists(const char *path)
{
    DWORD err;
    if (WaitNamedPipeA(path, 1))
        return true;
    err = GetLastError();
    return err != ERROR_FILE_NOT_FOUND && err != ERROR_BAD_PATHNAME;
}

static INT_PTR CALLBACK FwdPipeProc(HWND hwnd, UINT msg, WPARAM wParam,
                                    LPARAM lParam)
{
    (void)lParam;
    switch (msg) {
      case WM_INITDIALOG:
        kageant_set_window_icon(hwnd);
        SendDlgItemMessage(hwnd, IDC_FWDPIPE_NAME, EM_SETLIMITTEXT, 200, 0);
        /* KiTTY: the Windows OpenSSH agent's pipe (Bitwarden, KeePassXC,
         * KeeAgent serve it too), unless a target already */
        if (!kaf_has_target("\\\\.\\pipe\\openssh-ssh-agent")) {
            SetDlgItemTextA(hwnd, IDC_FWDPIPE_NAME, "openssh-ssh-agent");
            SendDlgItemMessage(hwnd, IDC_FWDPIPE_NAME, EM_SETSEL, 0, -1);
        }
        kitty_theme_preview(hwnd, kitty_theme_pref_get());
        SetFocus(GetDlgItem(hwnd, IDC_FWDPIPE_NAME));
        return 0;
      case WM_HELP:
        kageant_help_trace(WINHELP_CTX_pageant_forwarding);
        launch_help(hwnd, WINHELP_CTX_pageant_forwarding);
        return 0;
      case WM_COMMAND:
        switch (LOWORD(wParam)) {
          case IDOK: {
            char name[208];
            GetDlgItemTextA(hwnd, IDC_FWDPIPE_NAME, name, sizeof(name));
            /* KiTTY: the name rule only. Was: the extra pipe's rule,
             * openssh-ssh-agent and pageant.* refused */
            if (!kageant_pipename_valid(name)) {
                kitty_message_box(hwnd, KT_KAF_PIPE_INVALID,
                                  KT_CAP_KA_FORWARDING, MB_ICONERROR | MB_OK);
                SetFocus(GetDlgItem(hwnd, IDC_FWDPIPE_NAME));
                return 0;
            }
            snprintf(kaf_pipe_path, sizeof(kaf_pipe_path),
                     "\\\\.\\pipe\\%s", name);
            /* KiTTY: a pipe nobody holds now (a typing error, the agent
             * not started): added only on Yes */
            if (!kaf_pipe_exists(kaf_pipe_path)) {
                char *q = dupprintf(KT_KAF_PIPE_ABSENT, kaf_pipe_path);
                int a = kitty_message_box(hwnd, q, KT_CAP_KA_FORWARDING,
                                          MB_ICONWARNING | MB_YESNO |
                                          MB_DEFBUTTON2);
                sfree(q);
                if (a != IDYES) {
                    kaf_pipe_path[0] = '\0';
                    SetFocus(GetDlgItem(hwnd, IDC_FWDPIPE_NAME));
                    SendDlgItemMessage(hwnd, IDC_FWDPIPE_NAME, EM_SETSEL,
                                       0, -1);
                    return 0;
                }
            }
            EndDialog(hwnd, 1);
            return 0;
          }
          case IDCANCEL:
            EndDialog(hwnd, 0);
            return 0;
        }
        return 0;
      case WM_CLOSE:
        EndDialog(hwnd, 0);
        return 0;
    }
    return 0;
}

static void kaf_add_pipe(HWND hwnd)
{
    kaf_pipe_path[0] = '\0';
    if (DialogBox(hinst, MAKEINTRESOURCE(IDD_FWDPIPE), hwnd, FwdPipeProc) == 1 &&
        kaf_pipe_path[0])
        keysettings_fwd_add(hwnd, kaf_pipe_path);
}

static void kaf_remove(HWND hwnd)
{
    int i = kaf_selected(hwnd);
    if (i < 0)
        return;
    sfree(kaf_rows[i].target);
    sfree(kaf_rows[i].held);
    sfree(kaf_rows[i].signer);
    sfree(kaf_rows[i].program);
    memmove(&kaf_rows[i], &kaf_rows[i + 1],
            (kaf_n - i - 1) * sizeof(kaf_rows[0]));
    kaf_n--;
    memset(&kaf_rows[kaf_n], 0, sizeof(kaf_rows[0]));
    kaf_changed = true;
    InterlockedIncrement(&kaf_gen);
    keysettings_fwd_show(hwnd, i < kaf_n ? i : kaf_n - 1);
}

/* Up (-1) or Down (+1): the order decides which target signs */
static void kaf_move(HWND hwnd, int dir)
{
    int i = kaf_selected(hwnd), j = i + dir;
    struct kaf_row t;
    if (i < 0 || j < 0 || j >= kaf_n)
        return;
    t = kaf_rows[i];
    kaf_rows[i] = kaf_rows[j];
    kaf_rows[j] = t;
    kaf_changed = true;
    InterlockedIncrement(&kaf_gen);
    keysettings_fwd_show(hwnd, j);
    kaf_probe_start(hwnd);
}

/* Trust...: the selected row's holder, role agent */
static void kaf_trust(HWND hwnd)
{
    int i = kaf_selected(hwnd);
    if (i < 0 || kac_elev_busy || !kaf_rows[i].program)
        return;
    kac_elevate(hwnd, KAGEANT_ELEV_FWDTRUST,
                dupprintf("-trustagent \"%s\"", kaf_rows[i].program));
}

/* OK: the list, when it was changed here and no policy sets it */
static void keysettings_fwd_store(void)
{
    char *t[KAGEANT_FWD_MAX_TARGETS];
    int i;
    if (!kaf_changed || !kageant_fwd_supported() ||
        kageant_fwd_targets_policy())
        return;
    for (i = 0; i < kaf_n; i++)
        t[i] = kaf_rows[i].target;
    kageant_fwd_targets_set(t, kaf_n);
    kaf_changed = false;
    kageant_keylist_fwd_refresh();   /* an open Key List: the new targets */
}

/*
 * Repaint the dialog in the colours the current selection asks for. Called
 * once at WM_INITDIALOG and again whenever the theme droplist changes, so the
 * choice can be seen before it is saved.
 */
static void keysettings_apply_theme(HWND hwnd)
{
    int sel = (int)SendDlgItemMessage(hwnd, IDC_SET_THEME, CB_GETCURSEL, 0, 0);
    if (sel < KITTY_THEME_SYSTEM || sel > KITTY_THEME_DARK)
        sel = kitty_theme_pref_get();
    /* as this dialog's own, unsaved choice: a system theme switch and an
     * activation must not put the stored theme back over it */
    kitty_theme_preview(hwnd, sel);
}

/*
 * ONE rule for every number on this dialog: an EMPTY box means "put the
 * documented default back". Not "leave whatever is stored alone", which is
 * what it used to mean and which made clearing a box a silent no-op - the old
 * number came straight back on reopen, and a field labelled "blank = default"
 * was simply lying.
 *
 * GetDlgItemInt cannot tell an empty box from an unparseable one, which is
 * how the two came to be treated the same; the text is read first so they can
 * be told apart. Text that is present but not a number is the one case that
 * still leaves the setting alone - there is no way to know what was meant,
 * and discarding a real setting over a typo would be worse.
 */
static int keysettings_number(HWND hwnd, int id, int deflt, int current)
{
    char buf[16];
    BOOL ok = FALSE;
    UINT v;

    GetDlgItemText(hwnd, id, buf, sizeof(buf));
    if (!buf[0])
        return deflt;
    v = GetDlgItemInt(hwnd, id, &ok, FALSE);
    return ok ? (int)v : current;
}

/*
 * Everything the dialog has to put away, wherever it is leaving from. There
 * are three exits (OK, Cancel, the close box) and each of them owes all three
 * of these, which is exactly the shape that ends up with one of them missing
 * a line.
 */
static void keysettings_leave(HWND hwnd)
{
    kitty_auxpos_save(hwnd, KR_DLGPOS_KA_SETTINGS);
    keysettings_dlg = NULL;
    kageant_settings_tab_set(
        (int)SendDlgItemMessage(hwnd, IDC_SET_TABS, TCM_GETCURSEL, 0, 0));
    /* The theme state is dropped by the subclass on WM_NCDESTROY, along with
     * every other themed window's - it is not this dialog's business. */
}

/* The settings pages' label-and-field rows - all four pages at once,
 * hidden pages' controls being real windows (kitty_theme_align_rows). */
static void keysettings_align_rows(HWND hwnd)
{
    static const struct kitty_theme_row rows[] = {
        { IDC_SET_NOTICESECS,   { IDC_SET_L_NOTICE, 0 } },
        { IDC_SET_THEME,        { IDC_SET_L_THEME, 0 } },
        { IDC_SET_TTL,          { IDC_SET_L_TTL, 0 } },
        { IDC_SET_HELLOTTL,     { IDC_SET_L_HELLOTTL, 0 } },
        { IDC_SET_AUTOENCMODE,  { IDC_SET_L_AUTOENC, IDC_SET_AUTOENC, 0 } },
        { IDC_SET_WINLOCK,      { IDC_SET_L_WINLOCK, 0 } },
        { IDC_SET_AGENTLOGPATH, { IDC_SET_L_LOGPATH, 0 } },
        { IDC_SET_AGENTLOGKB,   { IDC_SET_L_LOGKB, 0 } },
        { IDC_SET_AGENTLOGKEEP, { IDC_SET_L_LOGKEEP, 0 } },
        { IDC_SET_AGENTLOGDAYS, { IDC_SET_L_LOGDAYS, 0 } },
        { IDC_SET_AGENTLOGSINK, { IDC_SET_L_LOGSINK, IDC_SET_EVENTVIEWER, 0 } },
    };
    kitty_theme_align_rows(hwnd, rows, lenof(rows));
}

/*
 * readonly=yes: one line above the tab strip (KT_KASET_READONLY). The
 * template has no row for it, so every control moves down by the line's
 * height and the dialog grows by the same; the line is made after the move,
 * with the dialog's font, and the theme reaches it with the rest.
 */
static void keysettings_top_line(HWND hwnd, const char *text)
{
    RECT step = { 0, 0, 0, 14 };       /* the line's row, dialog units */
    RECT line = { 6, 5, 294, 15 };
    RECT r;
    HWND c, st;
    int dy;

    MapDialogRect(hwnd, &step);
    MapDialogRect(hwnd, &line);
    dy = step.bottom;
    for (c = GetWindow(hwnd, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
        if (!GetWindowRect(c, &r))
            continue;
        MapWindowPoints(NULL, hwnd, (POINT *)&r, 2);
        SetWindowPos(c, NULL, r.left, r.top + dy, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
    if (GetWindowRect(hwnd, &r))
        SetWindowPos(hwnd, NULL, 0, 0, r.right - r.left,
                     r.bottom - r.top + dy,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    st = CreateWindowExA(0, "STATIC", text,
                         WS_CHILD | WS_VISIBLE | SS_LEFT | SS_NOPREFIX,
                         line.left, line.top, line.right - line.left,
                         line.bottom - line.top, hwnd, (HMENU)(INT_PTR)-1,
                         hinst, NULL);
    if (st)
        SendMessage(st, WM_SETFONT, SendMessage(hwnd, WM_GETFONT, 0, 0),
                    MAKELPARAM(TRUE, 0));
}

/* The Destination item the dialog opened with (index), so OK can tell a
 * choice from an untouched default. One settings dialog at a time. */
static int keysettings_sink_shown = -1;

/* KiTTY: the box of the known_hosts check below, with a Help button
 * (MB_HELP) when the manual is there: Help opens its known_hosts section
 * and closes nothing. Returns the button pressed. */
static HWND kh_box_owner = NULL;
static void CALLBACK kh_box_help(LPHELPINFO hi)
{
    (void)hi;
    launch_help(kh_box_owner, WINHELP_CTX_pageant_knownhosts);
}

static int kh_box(HWND owner, const char *text, UINT type)
{
    MSGBOXPARAMSA mb;
    memset(&mb, 0, sizeof(mb));
    mb.cbSize = sizeof(mb);
    mb.hwndOwner = owner;
    mb.lpszText = text;
    mb.lpszCaption = KT_CAP_KA_KNOWNHOSTS;
    mb.dwStyle = type;
    if (has_help()) {
        mb.dwStyle |= MB_HELP;
        mb.lpfnMsgBoxCallback = kh_box_help;
        kh_box_owner = owner;
    }
    return MessageBoxIndirectA(&mb);
}

/* KiTTY: the "Fixed list: host keys known now" destinations looked up
 * again, now with known_hosts: keys found are added to each, none removed
 * (kar_hop_add_key_new). A pattern wider than the editor takes
 * (kar_pattern_narrow_enough) is left as it is. The rule file is written the
 * way the editor's OK writes it (kageant_rules_replace). Each key whose
 * destinations changed gets an agent log record: event 104, result
 * keys-added, reason known_hosts, its rules as they are now. */
static void keysettings_recollect(HWND hwnd)
{
    kar_store *t = kar_store_new();
    bool *changed;
    int keys = 0, dests = 0;
    char *err, *aside = NULL, *msg;
    bool applied = false;

    kar_store_copy(t, kar_store_get());
    changed = snewn(t->ndest + 1, bool);
    for (size_t i = 0; i < t->ndest; i++) {
        kar_hop *to = &t->dest[i].rule.to;
        struct kageant_dest_found *f = NULL;
        size_t nf;
        char *host = NULL;
        int port = 22, added = 0;

        changed[i] = false;
        if (to->match != KAR_MATCH_STORED_NOW || !to->host ||
            !kar_pattern_narrow_enough(to->host) ||
            !kr_split_host(to->host, &host, &port))
            continue;
        nf = kageant_dest_lookup_pattern(host, port, &f);
        for (size_t j = 0; j < nf; j++)
            if (kar_hop_add_key_new(to, ptrlen_from_strbuf(f[j].blob),
                                    f[j].is_ca))
                added++;
        kageant_dest_found_free(f, nf);
        sfree(host);
        if (added) {
            changed[i] = true;
            keys += added;
            dests++;
        }
    }
    if (!keys) {
        MessageBox(hwnd, KT_KA_KH_RECOLLECT_NONE, KT_CAP_KA_KNOWNHOSTS,
                   MB_ICONINFORMATION | MB_OK);
        sfree(changed);
        kar_store_free(t);
        return;
    }
    err = kageant_rules_replace(t, &aside, &applied);
    sfree(aside);               /* only a damaged store is set aside */
    if (err) {
        MessageBox(hwnd, err, KT_CAP_KA_RULES_NOT_SAVED,
                   MB_ICONWARNING | MB_OK);
        sfree(err);
    }
    if (applied) {
        /* one record per key with a changed destination */
        for (size_t i = 0; i < t->nlinks; i++) {
            const kar_dest *d = kar_store_dest_by_id(t, t->links[i].dest);
            const kar_skey *k;
            char *rules;
            bool seen = false;
            if (!d || !changed[d - t->dest])
                continue;
            for (size_t j = 0; j < i && !seen; j++) {
                const kar_dest *e = kar_store_dest_by_id(t, t->links[j].dest);
                seen = e && changed[e - t->dest] &&
                    !strcmp(t->links[j].fp, t->links[i].fp);
            }
            if (seen)
                continue;
            k = kar_store_key(t, t->links[i].fp);
            rules = kageant_rules_text_for_fp(t->links[i].fp);
            kitty_audit("restricted", "fp", t->links[i].fp,
                        "comment", k ? k->comment : NULL,
                        "result", "keys-added", "reason", "known_hosts",
                        "rule", rules, (const char *)NULL);
            sfree(rules);
        }
        keylist_update();
        msg = dupprintf(KT_KA_KH_RECOLLECT_DONE_FMT, keys, dests);
        MessageBox(hwnd, msg, KT_CAP_KA_KNOWNHOSTS, MB_ICONINFORMATION | MB_OK);
        sfree(msg);
    }
    sfree(changed);
    kar_store_free(t);
}

/* KiTTY: "Read the OpenSSH known_hosts file" was turned on by
 * this OK (off before): the file is checked at once and the result shown in
 * one box - not there (normal before ssh.exe stored a host key), not
 * readable (with Windows' reason), or read with its count of host entries
 * and of hashed ones (a hashed entry holds no name: a pattern destination
 * never matches it). With "Fixed list: host keys known now"
 * destinations in the rule store and the file read, the box offers to look
 * their host keys up again (keysettings_recollect). That widens those
 * rules: it is never done without a Yes. No is the default. */
static void keysettings_knownhosts_on(HWND hwnd)
{
    char *path = kageant_known_hosts_path();
    /* the box shows the path in this form: always short, so Windows never
     * breaks it inside a word (a profile path can be long) */
    static const char shown[] = "%USERPROFILE%\\.ssh\\known_hosts";
    const kar_store *st = kar_store_get();
    strbuf *sb = strbuf_new();
    size_t total = 0, hashed = 0;
    int nnow = 0;
    bool file_read = false, warn = false;
    UINT type;

    if (!path) {
        put_fmt(sb, KT_KA_KH_MISSING_FMT, shown);
    } else {
        HANDLE h = CreateFileA(path, GENERIC_READ,
                               FILE_SHARE_READ | FILE_SHARE_WRITE |
                               FILE_SHARE_DELETE, NULL, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, NULL);
        DWORD err = 0;
        if (h == INVALID_HANDLE_VALUE)
            err = GetLastError();
        else
            CloseHandle(h);
        if (err == ERROR_FILE_NOT_FOUND || err == ERROR_PATH_NOT_FOUND) {
            put_fmt(sb, KT_KA_KH_MISSING_FMT, shown);
        } else if (err) {
            put_fmt(sb, KT_KA_KH_UNREADABLE_FMT, shown, kitty_win_reason(err));
            warn = true;
        } else if (!kkh_count(&total, &hashed)) {
            err = GetLastError();
            put_fmt(sb, KT_KA_KH_UNREADABLE_FMT, shown,
                    kitty_win_reason(err ? err : ERROR_READ_FAULT));
            warn = true;
        } else {
            file_read = true;
            put_fmt(sb, KT_KA_KH_READ_FMT, shown, (int)total);
            if (hashed) {
                put_fmt(sb, KT_KA_KH_HASHED_FMT, (int)hashed);
                if (has_help())
                    put_dataz(sb, KT_KA_KH_HASHED_HELP);
                warn = true;
            }
        }
    }
    if (file_read && !st->damaged)
        for (size_t i = 0; i < st->ndest; i++)
            if (st->dest[i].rule.to.match == KAR_MATCH_STORED_NOW &&
                st->dest[i].rule.to.host &&
                kar_pattern_narrow_enough(st->dest[i].rule.to.host))
                nnow++;   /* the ones keysettings_recollect takes */
    if (nnow) {
        put_fmt(sb, KT_KA_KH_RECOLLECT_Q_FMT, nnow);
        type = MB_YESNO | MB_DEFBUTTON2 |
            (warn ? MB_ICONWARNING : MB_ICONQUESTION);
    } else {
        type = MB_OK | (warn ? MB_ICONWARNING : MB_ICONINFORMATION);
    }
    if (kh_box(hwnd, sb->s, type) == IDYES && nnow)
        keysettings_recollect(hwnd);
    strbuf_free(sb);
    sfree(path);
}

/*
 * KiTTY: the settings whose control shows one stored value and stores it
 * back, one row each - filled at WM_INITDIALOG and collected at OK by the
 * same two loops (keysettings_fill, keysettings_collect). A row without a
 * setter is only filled here: OK stores it by hand (the agent log's numbers
 * go in as one set, its switch after them, the load-keys switch through the
 * tray handler). The controls with more to them - OpenSSH integration,
 * autostart, Hello, the idle re-encrypt row, the theme, the pipe name, the
 * log file and destination - stay written out in KeySettingsProc.
 */
enum kas_kind { KAS_BOOL, KAS_NUMBER, KAS_CHOICE };
struct kas_row {
    int id;
    enum kas_kind kind;
    int (*get)(void);
    int (*set)(int);
    int deflt;                  /* KAS_NUMBER: what an empty box stores */
    int limit;                  /* KAS_NUMBER: characters, 0 = no limit */
    bool blank_zero;            /* KAS_NUMBER: 0 shown as an empty box */
    const char *const *items;   /* KAS_CHOICE: the item index is the value */
    int nitems;
    int fallback;               /* KAS_CHOICE: shown for a value out of
                                 * range, -1 = the value as it is */
};

/* Retry is THREE-valued (item index == stored value 0/1/2), so it is a
 * droplist, not a checkbox - and it must never travel through anything
 * boolean on the way to the store, or the third state collapses to "yes"
 * silently. */
static const char *const kas_retry_items[] = {
    KT_KASET_RETRY_NEVER, KT_KASET_RETRY_DRIVE, KT_KASET_RETRY_ANYDRIVE,
};
/* Action when Windows is locked - the list index is the stored value */
static const char *const kas_winlock_items[] = {
    KT_KASET_WINLOCK_KEEP, KT_KASET_WINLOCK_LOCK, KT_KASET_WINLOCK_REENCRYPT,
};

static const struct kas_row kas_rows[] = {
    { .id = IDC_SET_KNOWNHOSTS, .kind = KAS_BOOL,
      .get = kageant_readknownhosts_get, .set = kageant_readknownhosts_set },
    { .id = IDC_SET_LOADKEYS, .kind = KAS_BOOL, .get = kageant_startup_get },
    { .id = IDC_SET_NOTIFY, .kind = KAS_BOOL,
      .get = kageant_notify_get, .set = kageant_notify_set },
    { .id = IDC_SET_ARRIVAL, .kind = KAS_BOOL,
      .get = kageant_arrival_notice_get, .set = kageant_arrival_notice_set },
    { .id = IDC_SET_RETRY, .kind = KAS_CHOICE,
      .get = kageant_retry_keys, .set = kageant_retry_keys_set,
      .items = kas_retry_items, .nitems = lenof(kas_retry_items),
      .fallback = 1 },
    { .id = IDC_SET_UNLOAD, .kind = KAS_BOOL,
      .get = kageant_unload_on_remove, .set = kageant_unload_on_remove_set },
    { .id = IDC_SET_QUIET, .kind = KAS_BOOL,
      .get = kageant_quiet_missing, .set = kageant_quiet_missing_set },
    { .id = IDC_SET_TTL, .kind = KAS_NUMBER,
      .get = kageant_passphrase_ttl, .set = kageant_passphrase_ttl_set,
      .deflt = KAGEANT_TTL_DEFAULT, .limit = 3 },
    { .id = IDC_SET_HELLOTTL, .kind = KAS_NUMBER,
      .get = kageant_hello_ttl, .set = kageant_hello_ttl_set,
      .deflt = KAGEANT_TTL_DEFAULT, .limit = 3 },
    { .id = IDC_SET_BLOCKADD, .kind = KAS_BOOL,
      .get = kageant_blockadd_get, .set = kageant_blockadd_set },
    { .id = IDC_SET_BLOCKREMOVE, .kind = KAS_BOOL,
      .get = kageant_blockremove_get, .set = kageant_blockremove_set },
    { .id = IDC_SET_ALLOWIPCLOCK, .kind = KAS_BOOL,
      .get = kageant_allowipclock_get, .set = kageant_allowipclock_set },
    { .id = IDC_SET_BLOCKFWD, .kind = KAS_BOOL,
      .get = kageant_blockforwarded_get, .set = kageant_blockforwarded_set },
    { .id = IDC_SET_ALLOWWMCD, .kind = KAS_BOOL,
      .get = kageant_allowwmcopydata_get, .set = kageant_allowwmcopydata_set },
    { .id = IDC_SET_LEAVEWINDOW, .kind = KAS_BOOL,
      .get = kageant_leavewindow_get, .set = kageant_leavewindow_set },
    { .id = IDC_SET_OPENSSHPIPE, .kind = KAS_BOOL,
      .get = kageant_opensshpipe_get, .set = kageant_opensshpipe_set },
    { .id = IDC_SET_SSHAUTHSOCK, .kind = KAS_BOOL,
      .get = kageant_setsshauthsock_get, .set = kageant_setsshauthsock_set },
    { .id = IDC_SET_WINLOCK, .kind = KAS_CHOICE,
      .get = kageant_winlock_mode, .set = kageant_winlock_mode_set,
      .items = kas_winlock_items, .nitems = lenof(kas_winlock_items),
      .fallback = -1 },
    /* This field's default IS 0 - "each notice's own timing" - and 0 is
     * displayed as an empty box, so it round-trips. */
    { .id = IDC_SET_NOTICESECS, .kind = KAS_NUMBER,
      .get = kageant_notice_timeout_get, .set = kageant_notice_timeout_set,
      .deflt = KAGEANT_NOTICESECS_DEFAULT, .limit = 3, .blank_zero = true },
    { .id = IDC_SET_AGENTLOG, .kind = KAS_BOOL, .get = kageant_audit_get },
    { .id = IDC_SET_AGENTLOGKB, .kind = KAS_NUMBER,
      .get = kageant_audit_maxkb_get, .deflt = KAGEANT_AGENTLOG_KB_DEFAULT },
    { .id = IDC_SET_AGENTLOGKEEP, .kind = KAS_NUMBER,
      .get = kageant_audit_keep_get, .deflt = KAGEANT_AGENTLOG_KEEP_DEFAULT },
    { .id = IDC_SET_AGENTLOGDAYS, .kind = KAS_NUMBER,
      .get = kageant_audit_expire_get, .deflt = KAGEANT_AGENTLOG_DAYS_DEFAULT },
    /* the Forwarding page's waits (the setters clamp) */
    { .id = IDC_SET_FWDLISTWAIT, .kind = KAS_NUMBER,
      .get = kageant_fwd_listwait_get, .set = kageant_fwd_listwait_set,
      .deflt = 2, .limit = 2 },
    { .id = IDC_SET_FWDSIGNWAIT, .kind = KAS_NUMBER,
      .get = kageant_fwd_signwait_get, .set = kageant_fwd_signwait_set,
      .deflt = 60, .limit = 3 },
};

/*
 * KiTTY: every setting control of the dialog with its registry name - a
 * policy key holding the name (kitty_globalsettings.h) greys the control
 * with its labels. OK leaves it alone: its value is the policy's, a write
 * of it would be refused. dword: the name's reader (a number or a
 * text).
 */
static const struct kas_lock {
    int id;
    const char *reg;
    bool dword;
    int labels[3];
} kas_locks[] = {
    { IDC_SET_KNOWNHOSTS,   "ReadKnownHosts",         true,  { 0 } },
    { IDC_SET_LOADKEYS,     "LoadKeysOnStartup",      true,  { 0 } },
    { IDC_SET_NOTIFY,       "NotifyOnKeyUse",         true,  { 0 } },
    { IDC_SET_ARRIVAL,      "NotifyOnKeyArrival",     true,  { 0 } },
    { IDC_SET_RETRY,        "RetryKeys",              true,  { IDC_SET_L_RETRY, 0 } },
    { IDC_SET_UNLOAD,       "UnloadOnRemove",         true,  { 0 } },
    { IDC_SET_QUIET,        "QuietMissingKeys",       true,  { 0 } },
    { IDC_SET_TTL,          "PassphraseCacheSeconds", true,  { IDC_SET_L_TTL, IDC_SET_L_TTLHINT, 0 } },
    { IDC_SET_HELLOTTL,     "HelloCacheSeconds",      true,  { IDC_SET_L_HELLOTTL, IDC_SET_L_HELLOTTLHINT, 0 } },
    { IDC_SET_BLOCKADD,     "BlockIpcAdd",            true,  { 0 } },
    { IDC_SET_BLOCKREMOVE,  "BlockIpcRemove",         true,  { 0 } },
    { IDC_SET_ALLOWIPCLOCK, "AllowIpcLock",           true,  { 0 } },
    { IDC_SET_BLOCKFWD,     "BlockForwardedChanges",  true,  { 0 } },
    { IDC_SET_ALLOWWMCD,    "AllowWmCopyData",        true,  { 0 } },
    { IDC_SET_LEAVEWINDOW,  "LeavePageantWindow",     true,  { 0 } },
    { IDC_SET_OPENSSHPIPE,  "OpenSSHPipe",            true,  { 0 } },
    { IDC_SET_SSHAUTHSOCK,  "SetSshAuthSock",         true,  { 0 } },
    { IDC_SET_WINLOCK,      "LockWithWindows",        true,  { IDC_SET_L_WINLOCK, 0 } },
    { IDC_SET_NOTICESECS,   "NoticeTimeout",          true,  { IDC_SET_L_NOTICE, IDC_SET_L_NOTICEHINT, 0 } },
    { IDC_SET_AGENTLOG,     "AgentLog",               true,  { 0 } },
    { IDC_SET_AGENTLOGKB,   "AgentLogMaxKB",          true,  { IDC_SET_L_LOGKB, 0 } },
    { IDC_SET_AGENTLOGKEEP, "AgentLogKeep",           true,  { IDC_SET_L_LOGKEEP, 0 } },
    { IDC_SET_AGENTLOGDAYS, "AgentLogExpireDays",     true,  { IDC_SET_L_LOGDAYS, 0 } },
    { IDC_SET_HELLO,        "HelloConfirm",           true,  { 0 } },
    { IDC_SET_AUTOENCMODE,  "AutoEncryptMode",        true,  { IDC_SET_L_AUTOENC, 0 } },
    { IDC_SET_AUTOENC,      "AutoEncryptSeconds",     true,  { IDC_SET_L_AUTOENCHINT, 0 } },
    { IDC_SET_EXTRAPIPE,    "ExtraPipe",              false, { IDC_SET_L_EXTRAPIPE, 0 } },
    { IDC_SET_AGENTLOGPATH, "AgentLogPath",           false, { IDC_SET_L_LOGPATH, 0 } },
    { IDC_SET_AGENTLOGSINK, "AgentLogSink",           false, { IDC_SET_L_LOGSINK, IDC_SET_L_LOGSINKHINT, 0 } },
    { IDC_SET_THEME,        KI_THEME,                 false, { IDC_SET_L_THEME, 0 } },
    { IDC_SET_FWDLISTWAIT,  "ForwardListWait",        true,  { IDC_SET_L_FWDLISTWAIT, IDC_SET_L_FWDLISTHINT, 0 } },
    { IDC_SET_FWDSIGNWAIT,  "ForwardSignWait",        true,  { IDC_SET_L_FWDSIGNWAIT, IDC_SET_L_FWDSIGNHINT, 0 } },
};

/* A policy key holds the control's setting. */
static bool keysettings_held(int id)
{
    for (size_t i = 0; i < lenof(kas_locks); i++)
        if (kas_locks[i].id == id)
            return kitty_settings_policy_source(kas_locks[i].reg,
                                                kas_locks[i].dword ? 1 : -1)
                   != KS_SOURCE_NONE;
    return false;
}

/* Every held control greyed, its labels too. Returns how many. */
static int keysettings_policy_grey(HWND hwnd)
{
    int n = 0;
    for (size_t i = 0; i < lenof(kas_locks); i++) {
        if (!keysettings_held(kas_locks[i].id))
            continue;
        EnableWindow(GetDlgItem(hwnd, kas_locks[i].id), FALSE);
        for (int j = 0; j < 3 && kas_locks[i].labels[j]; j++)
            EnableWindow(GetDlgItem(hwnd, kas_locks[i].labels[j]), FALSE);
        n++;
    }
    return n;
}

/* The row of a control, NULL when it has none. */
static const struct kas_row *kas_row_of(int id)
{
    for (size_t i = 0; i < lenof(kas_rows); i++)
        if (kas_rows[i].id == id)
            return &kas_rows[i];
    return NULL;
}

/* A number row's box as OK reads it (keysettings_number). */
static int kas_number(HWND hwnd, int id)
{
    const struct kas_row *r = kas_row_of(id);
    return r ? keysettings_number(hwnd, id, r->deflt, r->get()) : 0;
}

static void keysettings_fill(HWND hwnd)
{
    for (size_t i = 0; i < lenof(kas_rows); i++) {
        const struct kas_row *r = &kas_rows[i];
        int v = r->get();
        switch (r->kind) {
          case KAS_BOOL:
            CheckDlgButton(hwnd, r->id, v ? BST_CHECKED : BST_UNCHECKED);
            break;
          case KAS_NUMBER:
            if (!r->blank_zero || v > 0)
                SetDlgItemInt(hwnd, r->id, v, FALSE);
            if (r->limit)
                SendDlgItemMessage(hwnd, r->id, EM_SETLIMITTEXT, r->limit, 0);
            break;
          case KAS_CHOICE:
            for (int j = 0; j < r->nitems; j++)
                SendDlgItemMessage(hwnd, r->id, CB_ADDSTRING, 0,
                                   (LPARAM)r->items[j]);
            if (r->fallback >= 0 && (v < 0 || v >= r->nitems))
                v = r->fallback;
            SendDlgItemMessage(hwnd, r->id, CB_SETCURSEL, v, 0);
            break;
        }
    }
}

/* OK: every row with a setter, from its control. A droplist with nothing
 * selected stores nothing. */
static void keysettings_collect(HWND hwnd)
{
    for (size_t i = 0; i < lenof(kas_rows); i++) {
        const struct kas_row *r = &kas_rows[i];
        if (!r->set || keysettings_held(r->id))
            continue;
        switch (r->kind) {
          case KAS_BOOL:
            r->set(IsDlgButtonChecked(hwnd, r->id) == BST_CHECKED);
            break;
          case KAS_NUMBER:
            /* Blank puts the default back, the setters clamp. */
            r->set(kas_number(hwnd, r->id));
            break;
          case KAS_CHOICE: {
            int sel = (int)SendDlgItemMessage(hwnd, r->id, CB_GETCURSEL, 0, 0);
            if (sel >= 0 && sel < r->nitems)
                r->set(sel);
            break;
          }
        }
    }
}

/* KiTTY: no Pageant window, no window messages - "Allow requests by window
 * messages" greyed while "Leave the Pageant window" is ticked. That row is
 * greyed on Windows XP, where it has no effect (kageant_leavewindow_on). It
 * keeps its stored state for a later Windows. */
static void keysettings_leavewindow_grey(HWND hwnd)
{
    if (!GetProcAddress(GetModuleHandleA("kernel32.dll"),
                        "GetNamedPipeServerProcessId"))
        EnableWindow(GetDlgItem(hwnd, IDC_SET_LEAVEWINDOW), FALSE);
    EnableWindow(GetDlgItem(hwnd, IDC_SET_ALLOWWMCD),
                 IsDlgButtonChecked(hwnd, IDC_SET_LEAVEWINDOW) != BST_CHECKED &&
                 !keysettings_held(IDC_SET_ALLOWWMCD));
}

static INT_PTR CALLBACK KeySettingsProc(HWND hwnd, UINT msg,
                                        WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
      case KAGEANT_WM_FWD_COLSAVE:     /* a column drag in the Forwarding list */
        keysettings_fwd_cols_save(hwnd);
        return TRUE;
      case WM_INITDIALOG:
        kageant_set_window_icon(hwnd);
        {
            char *t = kitty_title_compose(KT_CAP_KA_SETTINGS,
                                          kitty_inifile_portable(),
                                          restricted_acl(), false);
            SetWindowText(hwnd, t);
            sfree(t);
        }
        CheckDlgButton(hwnd, IDC_SET_OPENSSH,
            kageant_openssh_get() ? BST_CHECKED : BST_UNCHECKED);
        CheckDlgButton(hwnd, IDC_SET_STARTUP,
            kageant_autostart_active() ? BST_CHECKED : BST_UNCHECKED);
        keysettings_fill(hwnd);       /* every row of kas_rows */
        /* Re-encrypt idle keys: mode + time. The time field is live
         * only while a mode uses it. */
        {
            static const char *const modes[] = {
                KT_KASET_AUTOENC_OFF,
                KT_KASET_AUTOENC_DEFAULT,
                KT_KASET_AUTOENC_ENFORCED,
            };
            char t[24];
            int m, mode = kageant_autoenc_mode();
            for (m = 0; m < (int)lenof(modes); m++)
                SendDlgItemMessage(hwnd, IDC_SET_AUTOENCMODE, CB_ADDSTRING,
                                   0, (LPARAM)modes[m]);
            SendDlgItemMessage(hwnd, IDC_SET_AUTOENCMODE, CB_SETCURSEL, mode, 0);
            /* The closed box is as wide as the row allows; the OPEN list is
             * widened to its longest entry, so nothing is cut off. */
            {
                HWND cb = GetDlgItem(hwnd, IDC_SET_AUTOENCMODE);
                HDC dc = GetDC(cb);
                HFONT f = (HFONT)SendMessage(cb, WM_GETFONT, 0, 0);
                HGDIOBJ old = f ? SelectObject(dc, f) : NULL;
                int widest = 0;
                for (m = 0; m < (int)lenof(modes); m++) {
                    SIZE sz;
                    if (GetTextExtentPoint32A(dc, modes[m], (int)strlen(modes[m]), &sz) &&
                        sz.cx > widest)
                        widest = sz.cx;
                }
                if (old) SelectObject(dc, old);
                ReleaseDC(cb, dc);
                SendMessage(cb, CB_SETDROPPEDWIDTH,
                            widest + GetSystemMetrics(SM_CXVSCROLL) + 12, 0);
            }
            autoenc_combo_fill(GetDlgItem(hwnd, IDC_SET_AUTOENC));
            kageant_autoenc_format(kageant_autoenc_seconds(), t, sizeof(t));
            SetDlgItemTextA(hwnd, IDC_SET_AUTOENC, t);
            EnableWindow(GetDlgItem(hwnd, IDC_SET_AUTOENC), mode != 0);
        }
        /* Hello gating: greyed (and shown unticked) when Windows Hello has
         * no credential to check against - the availability probe is the
         * system's own answer. A remembered "yes" is preserved in the
         * store; only the control is disabled. */
        {
            int avail = kitty_hello_available();
            CheckDlgButton(hwnd, IDC_SET_HELLO,
                (avail == 1 && kageant_hello_get()) ? BST_CHECKED
                                                    : BST_UNCHECKED);
            EnableWindow(GetDlgItem(hwnd, IDC_SET_HELLO), avail == 1);
            if (avail != 1)
                SetDlgItemText(hwnd, IDC_SET_HELLO,
                               KT_KASET_HELLO_UNAVAILABLE);
        }
        {
            char *xp = kageant_extrapipe_dup();
            SetDlgItemText(hwnd, IDC_SET_EXTRAPIPE, xp ? xp : "");
            sfree(xp);
            SendDlgItemMessage(hwnd, IDC_SET_EXTRAPIPE, EM_SETLIMITTEXT, 200, 0);
        }
        /* KiTTY: the agent log's file (its switch and numbers are rows) */
        {
            char *lp = kageant_audit_pathsetting_dup();
            SetDlgItemText(hwnd, IDC_SET_AGENTLOGPATH, lp ? lp : "");
            sfree(lp);
        }
        /* Name the file a blank File box means. Resolved live, not written
         * into the template, because it differs between a portable install
         * (beside kitty.ini) and a registry one (under %LOCALAPPDATA%). */
        {
            char *dp = kageant_audit_default_path_dup(0);
            if (dp) {
                char *line = dupprintf(KT_KASET_LOG_DEFAULT_FMT, dp);
                SetDlgItemText(hwnd, IDC_SET_L_LOGDEFAULT, line);
                sfree(line);
                sfree(dp);
            }
        }
        /* Destination: the item index + 1 is the KITTY_AUDIT_SINK_* value
         * (file 1, Event Log 2, both 3). It shows the sink in force, the
         * default included; OK stores it only when it was changed here, so
         * an untouched dialog leaves the default following the
         * installation. */
        {
            static const char *const sinks[] = {
                KT_RC_KEYSETTINGS_LOGSINK_FILE,
                KT_RC_KEYSETTINGS_LOGSINK_EVENTLOG,
                KT_RC_KEYSETTINGS_LOGSINK_BOTH,
            };
            size_t i;
            for (i = 0; i < lenof(sinks); i++)
                SendDlgItemMessage(hwnd, IDC_SET_AGENTLOGSINK, CB_ADDSTRING,
                                   0, (LPARAM)sinks[i]);
            keysettings_sink_shown = kageant_audit_sink_get() - 1;
            SendDlgItemMessage(hwnd, IDC_SET_AGENTLOGSINK, CB_SETCURSEL,
                               keysettings_sink_shown, 0);
        }
        keysettings_align_rows(hwnd);
        /* KiTTY: the Clients page */
        keysettings_dlg = hwnd;
        keysettings_clients_init(hwnd);
        keysettings_fwd_init(hwnd);     /* KiTTY: the Forwarding page */
        /* The tab strip, then the page it selects. Built here rather than in
         * the template because a tab control carries no items of its own. */
        {
            size_t p;
            for (p = 0; p < lenof(keysettings_pages); p++) {
                TCITEMA ti;
                memset(&ti, 0, sizeof(ti));
                ti.mask = TCIF_TEXT;
                ti.pszText = (char *)keysettings_pages[p].title;
                SendDlgItemMessage(hwnd, IDC_SET_TABS, TCM_INSERTITEMA,
                                   (WPARAM)p, (LPARAM)&ti);
            }
            /* Reopen on the page it was left on. Out-of-range (the page count
             * changed since it was stored) falls back to the first. */
            int page = kageant_settings_tab_get();
            /* KiTTY: a notice's click asks for a page (the Security page
             * for the window-messages notice) */
            if (keysettings_open_page >= 0) {
                page = keysettings_open_page;
                keysettings_open_page = -1;
            }
            if (page < 0 || page >= (int)lenof(keysettings_pages))
                page = 0;
            SendDlgItemMessage(hwnd, IDC_SET_TABS, TCM_SETCURSEL,
                               (WPARAM)page, 0);
            keysettings_show_page(hwnd, page);
        }
        /* Colour theme. The droplist index IS the stored value, as with the
         * retry droplist above. Where dark mode cannot work at all - anything
         * before Windows 10 1809 - the control is greyed rather than offering
         * a choice that would do nothing. */
        {
            static const char *const theme_names[] = {
                KT_KASET_THEME_SYSTEM,
                KT_KASET_THEME_LIGHT,
                KT_KASET_THEME_DARK,
            };
            size_t t;
            int cur = kitty_theme_pref_get();
            for (t = 0; t < lenof(theme_names); t++)
                SendDlgItemMessage(hwnd, IDC_SET_THEME, CB_ADDSTRING, 0,
                                   (LPARAM)theme_names[t]);
            SendDlgItemMessage(hwnd, IDC_SET_THEME, CB_SETCURSEL, cur, 0);
            if (!kitty_theme_available()) {
                EnableWindow(GetDlgItem(hwnd, IDC_SET_THEME), FALSE);
                SetDlgItemText(hwnd, IDC_SET_L_THEMEHINT,
                               KT_KASET_THEME_UNAVAILABLE);
            }
        }
        keysettings_leavewindow_grey(hwnd);
        /* A policy key's settings greyed, after every other greying. The
         * lines above the tabs: readonly=yes on top, then the policy's */
        if (keysettings_policy_grey(hwnd) > 0)
            keysettings_top_line(hwnd, KT_KASET_POLICY_HELD);
        if (kitty_store_readonly())
            keysettings_top_line(hwnd, kitty_store_ro_by_policy()
                                     ? KT_KASET_READONLY_POLICY
                                     : KT_KASET_READONLY);
        keysettings_apply_theme(hwnd);
        kitty_auxpos_apply(hwnd, KR_DLGPOS_KA_SETTINGS,
                           GetWindow(hwnd, GW_OWNER), 0);
        return 1;
      case WM_NOTIFY: {
        NMHDR *nm = (NMHDR *)lParam;
        if (nm && nm->idFrom == IDC_SET_TABS && nm->code == TCN_SELCHANGE) {
            keysettings_show_page(
                hwnd, (int)SendDlgItemMessage(hwnd, IDC_SET_TABS,
                                              TCM_GETCURSEL, 0, 0));
            /* The pages overlap, so the area the outgoing page occupied still
             * carries its pixels until something repaints it. */
            InvalidateRect(hwnd, NULL, TRUE);
            return 0;
        }
        if (nm && nm->idFrom == IDC_SET_REFUSED && nm->code == LVN_ITEMCHANGED)
            keysettings_clients_buttons(hwnd);
        if (nm && nm->idFrom == IDC_SET_FWDLIST && nm->code == LVN_ITEMCHANGED)
            keysettings_fwd_buttons(hwnd);
        return 0;
      }
      case KAGEANT_WM_FWD_PROBED:
        /* KiTTY: the Forwarding page's holders */
        kaf_probe_trace("read");
        keysettings_fwd_probed(hwnd, (struct kaf_probe *)lParam);
        return 0;
      case KAGEANT_WM_ELEV_DONE:
        /* KiTTY: an elevated -pipeclients or -trustclient ended */
        kac_elev_done(hwnd, (DWORD)wParam, (int)lParam, kac_trust_path);
        return 0;
      case WM_HELP: {
        /* F1: a setting with a section of its own opens that section, any
         * other control the section of the page in front. */
        static const char *const page_topic[] = {
            WINHELP_CTX_pageant_set_agent, WINHELP_CTX_pageant_set_security,
            WINHELP_CTX_pageant_set_media, WINHELP_CTX_pageant_set_log,
            WINHELP_CTX_pageant_clients, WINHELP_CTX_pageant_forwarding,
        };
        int id = ((LPHELPINFO)lParam)->iCtrlId;
        int page = (int)SendDlgItemMessage(hwnd, IDC_SET_TABS, TCM_GETCURSEL,
                                           0, 0);
        const char *topic;
        if (id == IDC_SET_AUTOENC || id == IDC_SET_AUTOENCMODE ||
            id == IDC_SET_L_AUTOENC || id == IDC_SET_L_AUTOENCHINT)
            topic = WINHELP_CTX_pageant_autoencrypt;
        else if (id == IDC_SET_KNOWNHOSTS)
            topic = WINHELP_CTX_pageant_knownhosts;
        else if (id == IDC_SET_ALLOWWMCD)
            topic = WINHELP_CTX_pageant_wmcopydata;
        else if (id == IDC_SET_LEAVEWINDOW)
            topic = WINHELP_CTX_pageant_leavewindow;
        else if (id == IDC_SET_BLOCKFWD)
            topic = WINHELP_CTX_pageant_forward_changes;
        else if (page >= 0 && page < (int)lenof(page_topic))
            topic = page_topic[page];
        else
            topic = WINHELP_CTX_pageant_settings;
        kageant_help_trace(topic);
        launch_help(hwnd, topic);
        return 0;
      }
      case WM_SETTINGCHANGE:
        /* Windows announces a light/dark switch this way. It only matters
         * while the preference is "follow the system", and applying it again
         * when it is not costs one repaint. */
        if (kitty_theme_is_system_switch(hwnd, lParam))
            keysettings_apply_theme(hwnd);
        return 0;
      case WM_COMMAND:
        switch (LOWORD(wParam)) {
          case IDC_SET_AUTOENCMODE:
            if (HIWORD(wParam) == CBN_SELCHANGE)
                EnableWindow(GetDlgItem(hwnd, IDC_SET_AUTOENC),
                             SendDlgItemMessage(hwnd, IDC_SET_AUTOENCMODE,
                                                CB_GETCURSEL, 0, 0) != 0 &&
                             !keysettings_held(IDC_SET_AUTOENC));
            return 0;
          case IDC_SET_LEAVEWINDOW:
            if (HIWORD(wParam) == BN_CLICKED)
                keysettings_leavewindow_grey(hwnd);
            return 0;
          case IDC_SET_EVENTVIEWER:
            kageant_eventviewer_open(hwnd);
            return 0;
          case IDC_SET_OSSHSERVICE:
            /* KiTTY: the Windows OpenSSH agent service box, also without
             * the notice */
            kageant_ossh_box(hwnd);
            return 0;
          case IDC_SET_PIPECLIENTS_CHG:
            kac_change_mode(hwnd);
            return 0;
          case IDC_SET_TRUSTCLIENT:
            kac_trust(hwnd);
            return 0;
          case IDC_SET_TAPANEL:
            kageant_open_trusted_agents(hwnd);
            return 0;
          /* KiTTY: the Forwarding page */
          case IDC_SET_FWDADDPIPE:
            kaf_add_pipe(hwnd);
            return 0;
          case IDC_SET_FWDADDWIN:
            keysettings_fwd_add(hwnd, KAGEANT_FWD_WINDOW);
            return 0;
          case IDC_SET_FWDREMOVE:
            kaf_remove(hwnd);
            return 0;
          case IDC_SET_FWDUP:
            kaf_move(hwnd, -1);
            return 0;
          case IDC_SET_FWDDOWN:
            kaf_move(hwnd, +1);
            return 0;
          case IDC_SET_FWDTRUST:
            kaf_trust(hwnd);
            return 0;
          case IDC_SET_FWDTRUSTED:
          case IDC_SET_FWDANY:
            if (HIWORD(wParam) == BN_CLICKED)
                kaf_change_mode(hwnd, LOWORD(wParam) == IDC_SET_FWDANY);
            return 0;
          case IDC_SET_THEME:
            /* Repaint as soon as the droplist changes, so the choice is
             * visible before OK writes it. Cancel therefore has to put the
             * old one back - see IDCANCEL. */
            if (HIWORD(wParam) == CBN_SELCHANGE)
                keysettings_apply_theme(hwnd);
            return 0;
          case IDOK: {
            /* KiTTY: [Agent] extrapipe - a name kageant accepts, or none;
             * anything else keeps the dialog open with nothing stored */
            {
                char xp[208];
                GetDlgItemTextA(hwnd, IDC_SET_EXTRAPIPE, xp, sizeof(xp));
                if (xp[0] && !kageant_extrapipe_valid(xp) &&
                    !keysettings_held(IDC_SET_EXTRAPIPE)) {
                    kitty_message_box(hwnd, KT_KA_EXTRAPIPE_BAD, KT_CAP_KA_ERROR,
                                      MB_ICONERROR | MB_OK);
                    SetFocus(GetDlgItem(hwnd, IDC_SET_EXTRAPIPE));
                    return 0;
                }
            }
            /* off before, on now: the file is checked once OK has stored
             * everything (keysettings_knownhosts_on below) - a plain OK
             * with the box already ticked does not repeat it */
            bool kh_turned_on = !kageant_readknownhosts_get();
            /* Every agent setting goes to the store in charge, so these
             * apply in either mode - no kitty.ini gate. */
            keysettings_collect(hwnd);    /* every row of kas_rows with a setter */
            kitty_hello_cache_ttl_set(kageant_hello_ttl());
            kh_turned_on = kh_turned_on && kageant_readknownhosts_get();
            /* Only writable while the control is live: on a Windows with no
             * dark mode the droplist is greyed at "Follow the system", and
             * writing that would overwrite a preference set elsewhere. */
            if (IsWindowEnabled(GetDlgItem(hwnd, IDC_SET_THEME))) {
                int sel = (int)SendDlgItemMessage(hwnd, IDC_SET_THEME,
                                                  CB_GETCURSEL, 0, 0);
                if (sel >= KITTY_THEME_SYSTEM && sel <= KITTY_THEME_DARK) {
                    kageant_set_note(kitty_theme_pref_set(sel), KI_THEME);
                    kitty_theme_app_mode(sel);   /* the tray menu follows */
                    /* ...and every open KiTTY++ window, kageant's own
                     * included: the same announcement the configuration
                     * window makes. */
                    kitty_theme_announce_change();
                }
            }
            {
                char t[32];
                int mode = (int)SendDlgItemMessage(hwnd, IDC_SET_AUTOENCMODE,
                                                   CB_GETCURSEL, 0, 0);
                int v;
                GetDlgItemTextA(hwnd, IDC_SET_AUTOENC, t, sizeof(t));
                v = kageant_autoenc_parse(t);
                /* Garbage keeps the old value; blank means the default. */
                if (v < 0) v = t[0] ? kageant_autoenc_seconds() : 600;
                if (v == 0) v = kageant_autoenc_seconds();   /* "off" is the mode's job */
                if (!keysettings_held(IDC_SET_AUTOENC))
                    kageant_autoenc_seconds_set(v);
                if (!keysettings_held(IDC_SET_AUTOENCMODE))
                    kageant_autoenc_mode_set(mode >= 0 && mode <= 2 ? mode : 0);
            }
            /* KiTTY: IPC access control + notice timeout work in either store,
             * so they are always applied (not gated on a kitty.ini). */
            /* Only writable while the control is live - a greyed checkbox
             * must not overwrite the stored value with its display state. */
            if (IsWindowEnabled(GetDlgItem(hwnd, IDC_SET_HELLO)))
                kageant_hello_set(
                    IsDlgButtonChecked(hwnd, IDC_SET_HELLO) == BST_CHECKED);
            {
                char xp[208];
                GetDlgItemTextA(hwnd, IDC_SET_EXTRAPIPE, xp, sizeof(xp));
                if (!keysettings_held(IDC_SET_EXTRAPIPE))
                    kageant_extrapipe_set(xp);
            }
            kageant_opensshpipe_apply();   /* KiTTY: live, on or off */
            kageant_ipcwindow_apply();     /* KiTTY: the Pageant window, live */
            keysettings_fwd_store();       /* KiTTY: the forwarding targets */
            /* KiTTY: the agent log's knobs - written as a set (the setter
             * clamps and re-arms the sink), then the on/off switch. */
            {
                /* the box whole: it has no length limit */
                int lplen = GetWindowTextLength(
                    GetDlgItem(hwnd, IDC_SET_AGENTLOGPATH));
                char *lp = snewn(lplen + 1, char);
                lp[0] = '\0';
                GetDlgItemText(hwnd, IDC_SET_AGENTLOGPATH, lp, lplen + 1);
                kageant_audit_cfg_set(
                    lp,
                    kas_number(hwnd, IDC_SET_AGENTLOGKB),
                    kas_number(hwnd, IDC_SET_AGENTLOGKEEP),
                    kas_number(hwnd, IDC_SET_AGENTLOGDAYS));
                sfree(lp);
                if (!keysettings_held(IDC_SET_AGENTLOG))
                    kageant_audit_set(
                        IsDlgButtonChecked(hwnd, IDC_SET_AGENTLOG)
                            == BST_CHECKED);
            }
            {
                int sel = (int)SendDlgItemMessage(hwnd, IDC_SET_AGENTLOGSINK,
                                                  CB_GETCURSEL, 0, 0);
                if (sel >= 0 && sel <= 2 && sel != keysettings_sink_shown)
                    kageant_audit_sink_set(sel + 1);
            }
            kageant_setting_failure_box(hwnd);
            if (kh_turned_on)
                keysettings_knownhosts_on(hwnd);
            /* Side-effectful toggles: fire the tray handler only on a real
             * change (it may prompt or refuse, and it is the authority). */
            int want = IsDlgButtonChecked(hwnd, IDC_SET_OPENSSH) == BST_CHECKED;
            if (want != (kageant_openssh_get() ? 1 : 0))
                SendMessage(traywindow, WM_COMMAND,
                            IDM_OPENSSH_INTEGRATION, 0);
            want = IsDlgButtonChecked(hwnd, IDC_SET_STARTUP) == BST_CHECKED;
            if (want != (kageant_autostart_active() ? 1 : 0))
                SendMessage(traywindow, WM_COMMAND, IDM_LOAD_ON_STARTUP, 0);
            want = IsDlgButtonChecked(hwnd, IDC_SET_LOADKEYS) == BST_CHECKED;
            if (want != (kageant_startup_get() ? 1 : 0))
                SendMessage(traywindow, WM_COMMAND, IDM_LOAD_KEYS, 0);
            keysettings_leave(hwnd);
            EndDialog(hwnd, 1);
            return 0;
          }
          case IDCANCEL:
#ifdef KITTY_TEST_BUILD_LABEL
            /* KITTY_TEST_FWD_PROBE_CLOSE_HOLD_MS=<ms>: Cancel starts one
             * more probe of the holders, then holds this thread that long:
             * the probe's report lands in the queue before the end. */
            {
                char ms[16];
                DWORD n = GetEnvironmentVariableA(
                    "KITTY_TEST_FWD_PROBE_CLOSE_HOLD_MS", ms, sizeof(ms));
                if (n > 0 && n < sizeof(ms)) {
                    kaf_probe_start(hwnd);
                    Sleep((DWORD)atoi(ms));
                }
            }
#endif
            keysettings_leave(hwnd);
            EndDialog(hwnd, 0);
            return 0;
        }
        return 0;
      case WM_CLOSE:
        keysettings_leave(hwnd);
        EndDialog(hwnd, 0);
        return 0;
      case WM_DESTROY: {
        MSG m;
        /* a probe report of the holders still queued for this dialog:
         * freed here, the dialog's end drops its queue */
        while (PeekMessage(&m, hwnd, KAGEANT_WM_FWD_PROBED,
                           KAGEANT_WM_FWD_PROBED, PM_REMOVE)) {
            kaf_probe_trace("freed at close");
            kaf_probe_free((struct kaf_probe *)m.lParam);
        }
        return 0;
      }
    }
    return 0;
}

/*
 * Dialog-box function for the key list box.
 */
static INT_PTR CALLBACK KeyListProc(HWND hwnd, UINT msg,
                                    WPARAM wParam, LPARAM lParam)
{
    static const struct {
        const char *name;
        FingerprintType value;
    } fptypes[] = {
        {"SHA256", SSH_FPTYPE_SHA256},
        {"MD5", SSH_FPTYPE_MD5},
        {"SHA256 including certificate", SSH_FPTYPE_SHA256_CERT},
        {"MD5 including certificate", SSH_FPTYPE_MD5_CERT},
    };

    switch (msg) {
      case WM_INITDIALOG: {
        kageant_set_window_icon(hwnd);
        /* KiTTY: opening the key list lifts any confirm-suppress latch the
         * user set during a prompt storm - they are attending to the agent. */
        kageant_confirm_resume();
        /* The Resume button shows only while blocked; a 1s timer re-syncs it
         * if a storm re-engages the latch while this window stays open. */
        EnableWindow(GetDlgItem(hwnd, IDC_KEYLIST_RESUMECONFIRM),
                     kageant_confirm_suppressed());
        SetTimer(hwnd, TID_KL_RESUME, 1000, NULL);
        keylist_set_title(hwnd);
        /* KiTTY: the confirm-mode radios are shown in BOTH stores' modes now
         * (registry gained the third state), so nothing is hidden here. */
        /* KiTTY: the layout baseline for resizing - captured now, after the
         * ini-mode rows above may have shrunk the template. */
        /*
         * THE ROW-ALIGNER, exactly as in the audit-log window: a closed
         * combo sizes itself from the font whatever the template says, and
         * the template's 14-DLU row only happens to equal that at 96 DPI.
         * At 200% the combo comes out shorter than the row and top-anchored,
         * ~9px above the label and checkbox beside it. So here too the
         * combo's natural height IS the row and everything else on it is
         * snapped to that top and height. It MUST run before
         * keylist_capture_layout: the anchors replay captured rects on
         * every resize, so rects captured before the snap would scatter
         * the row again the first time the window is resized - which is
         * exactly what happened before this snap existed.
         */
        {
            static const int row_ids[] = {
                IDC_KEYLIST_FPTYPE_STATIC, IDC_KEYLIST_SHOWUNAVAIL,
                IDC_KEYLIST_RETRY, 0
            };
            kitty_theme_align_row(hwnd, IDC_KEYLIST_FPTYPE, row_ids);
        }

        /* The ini-path row exists only in kitty.ini mode or while a
         * forwarding target is set (the forwarded keys' time). Otherwise
         * the list grows over it. Before the capture, so the anchors keep
         * it. Fixed for the window's life: a target set while it is open
         * shows the line at the next opening. */
        keylist_fwd_line = keylist_fwd_targets() > 0;
        /* a new ListView: no Held by column yet (keylist_fwd_column) */
        keylist_fwd_col = false;
        if (!kageant_ini_status() && !keylist_fwd_line) {
            HWND st = GetDlgItem(hwnd, IDC_KEYLIST_INISTATUS);
            HWND lv = GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX);
            RECT rs, rl;
            GetWindowRect(st, &rs);
            GetWindowRect(lv, &rl);
            MapWindowPoints(NULL, hwnd, (POINT *)&rs, 2);
            MapWindowPoints(NULL, hwnd, (POINT *)&rl, 2);
            ShowWindow(st, SW_HIDE);
            SetWindowPos(lv, NULL, 0, 0, rl.right - rl.left,
                         rs.bottom - rl.top, SWP_NOMOVE | SWP_NOZORDER);
        }

        keylist_capture_layout(hwnd);

        /*
         * Centre the window - unless a remembered geometry applies.
         */
        if (!keylist_restore_geometry(hwnd)) {
            RECT rs, rd;
            HWND hw;

            hw = GetDesktopWindow();
            if (GetWindowRect(hw, &rs) && GetWindowRect(hwnd, &rd))
                MoveWindow(hwnd,
                           (rs.right + rs.left + rd.left - rd.right) / 2,
                           (rs.bottom + rs.top + rd.top - rd.bottom) / 2,
                           rd.right - rd.left, rd.bottom - rd.top, true);
        }

        if (has_help())
            SetWindowLongPtr(hwnd, GWL_EXSTYLE,
                             GetWindowLongPtr(hwnd, GWL_EXSTYLE) |
                             WS_EX_CONTEXTHELP);
        else {
            HWND item = GetDlgItem(hwnd, IDC_KEYLIST_HELP);
            if (item)
                DestroyWindow(item);
        }

        keylist = hwnd;

        /* KiTTY: New key launches kittygen - grey it if kittygen is not
         * beside us (e.g. a standalone kageant). */
        {
            char *g = find_kittygen();
            EnableWindow(GetDlgItem(hwnd, IDC_KEYLIST_NEWKEY), g != NULL);
            sfree(g);
        }

        /*
         * KiTTY: set up the ListView. Full-row select and grid lines are
         * extended styles, settable only at runtime; the column widths here
         * are first-open defaults in dialog units (so they scale with the
         * dialog font/DPI) - the user can drag the header dividers.
         */
        {
            static const struct { const char *title; int du; int fmt; }
            cols[] = {
                {KT_KAKEYS_COL_ALGORITHM, 62, LVCFMT_LEFT},
                {KT_KAKEYS_COL_BITS, 24, LVCFMT_RIGHT},
                {KT_KAKEYS_COL_FINGERPRINT, 154, LVCFMT_LEFT},
                /* KiTTY: wide enough for "mismatch" and "unverified" - the
                 * fingerprint beside it is elided anyway, this word is the
                 * one to read. */
                {KT_KAKEYS_COL_STATE, 66, LVCFMT_LEFT},
                {KT_KAKEYS_COL_LIFETIME, 40, LVCFMT_RIGHT},
                {KT_KAKEYS_COL_REENCRYPT, 48, LVCFMT_RIGHT},
                {KT_KAKEYS_COL_PROTECTION, 56, LVCFMT_LEFT},
                {KT_KAKEYS_COL_CONFIRM, 44, LVCFMT_LEFT},
                /* KiTTY: "EXPIRED since <date> (+1)" is the long one */
                {KT_KAKEYS_COL_CERTIFICATE, 70, LVCFMT_LEFT},
                {KT_KAKEYS_COL_COMMENT, 104, LVCFMT_LEFT},
            };
            HWND hlist = GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX);
            ListView_SetExtendedListViewStyle(
                hlist, LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES |
                LVS_EX_LABELTIP | LVS_EX_DOUBLEBUFFER);
            for (size_t i = 0; i < lenof(cols); i++) {
                RECT r;
                r.left = r.top = r.bottom = 0;
                r.right = cols[i].du;
                MapDialogRect(hwnd, &r);
                LVCOLUMN lvc;
                memset(&lvc, 0, sizeof(lvc));
                lvc.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
                lvc.pszText = (char *)cols[i].title;
                lvc.cx = r.right;
                lvc.fmt = cols[i].fmt;
                ListView_InsertColumn(hlist, (int)i, &lvc);
            }

            /* KiTTY: accept key files dropped anywhere on the window. */
            DragAcceptFiles(hwnd, true);
            DragAcceptFiles(hlist, true);
            SetWindowSubclass(hlist, keylist_lv_subclass, 1, 0);

            /* KiTTY: a divider drag resizes the column live (see
             * keylist_hdr_subclass) */
            {
                HWND hh = ListView_GetHeader(hlist);
                if (hh)
                    SetWindowSubclass(hh, keylist_hdr_subclass, 1, 0);
            }
            keylist_cols_kept = false;
            keylist_comment_kept = 0;
            /* Remembered column widths, if any, override the defaults. */
            char *colstr = kageant_setting_str_dup(KI_AGENT_KEYLISTCOLUMNS2,
                                                   KL_COLS_REGVAL);
            if (colstr) {
                int cw[KL_NCOLS], in[KL_NCOLS];
                int got = sscanf(colstr, "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",
                                 &in[0], &in[1], &in[2], &in[3], &in[4],
                                 &in[5], &in[6], &in[7], &in[8], &in[9]);
                /* Older stores: 9 widths before the Protection column
                 * (..., Lifetime, Re-encrypt in, Confirm, Certificate,
                 * Comment), 8 before Re-encrypt in (..., Lifetime, Confirm,
                 * Certificate, Comment), 7 before Certificate (...,
                 * Lifetime, Confirm, Comment). A column the store does not
                 * hold keeps its default (0: not set). */
                if (got >= 7 && got <= KL_NCOLS) {
                    int k = 0;
                    for (int i = 0; i < KL_NCOLS; i++)
                        cw[i] = 0;
                    cw[KL_COL_ALG] = in[k++];
                    cw[KL_COL_BITS] = in[k++];
                    cw[KL_COL_FP] = in[k++];
                    cw[KL_COL_STATE] = in[k++];
                    cw[KL_COL_LIFETIME] = in[k++];
                    if (got >= 9)
                        cw[KL_COL_REENC] = in[k++];
                    if (got >= 10)
                        cw[KL_COL_PROT] = in[k++];
                    cw[KL_COL_CONFIRM] = in[k++];
                    if (got >= 8)
                        cw[KL_COL_CERT] = in[k++];
                    cw[KL_COL_COMMENT] = in[k++];
                    got = KL_NCOLS;
                }
                if (got == KL_NCOLS) {
                    for (int i = 0; i < KL_NCOLS; i++)
                        if (cw[i] >= 8)
                            ListView_SetColumnWidth(hlist, i, cw[i]);
                    keylist_cols_kept = true;
                    keylist_comment_kept = cw[KL_COL_COMMENT];
                }
                sfree(colstr);
            }
            /* Last, after both the defaults and any remembered widths: the
             * trailing column is not a remembered width, it is whatever is
             * left. */
            keylist_fit_last_column(hlist);
        }

        /* KiTTY: the show-unavailable toggle, persisted like the rest. */
        {
            char *b = kageant_setting_str_dup(KI_AGENT_SHOWUNAVAILABLEKEYS,
                                              "ShowUnavailableKeys");
            keylist_show_unavail = !(b && !stricmp(b, "no"));
            sfree(b);
            CheckDlgButton(hwnd, IDC_KEYLIST_SHOWUNAVAIL,
                           keylist_show_unavail ? BST_CHECKED : BST_UNCHECKED);
        }

        int selection = 0;
        for (size_t i = 0; i < lenof(fptypes); i++) {
            SendDlgItemMessage(hwnd, IDC_KEYLIST_FPTYPE, CB_ADDSTRING,
                               0, (LPARAM)fptypes[i].name);
            if (fptype == fptypes[i].value)
                selection = (int)i;
        }
        SendDlgItemMessage(hwnd, IDC_KEYLIST_FPTYPE,
                           CB_SETCURSEL, 0, selection);

        keylist_update();

        /* KiTTY: the confirm radios always reflect the live mode; the ini-path
         * line is filled only when the ini is the authoritative store. */
        {
            int m = kageant_confirm_mode();
            BOOL live = !ka_policy_holds("ConfirmKeyUse");
            CheckRadioButton(hwnd, IDC_KEYLIST_CONFIRM_YES,
                IDC_KEYLIST_CONFIRM_NO,
                m == KAGEANT_CONFIRM_YES ? IDC_KEYLIST_CONFIRM_YES :
                m == KAGEANT_CONFIRM_NO  ? IDC_KEYLIST_CONFIRM_NO  :
                                           IDC_KEYLIST_CONFIRM_AUTO);
            /* a policy key's mode: greyed */
            EnableWindow(GetDlgItem(hwnd, IDC_KEYLIST_CONFIRM_LABEL), live);
            EnableWindow(GetDlgItem(hwnd, IDC_KEYLIST_CONFIRM_YES), live);
            EnableWindow(GetDlgItem(hwnd, IDC_KEYLIST_CONFIRM_AUTO), live);
            EnableWindow(GetDlgItem(hwnd, IDC_KEYLIST_CONFIRM_NO), live);
        }
        /* the line under the list (keylist_fwd_line_text), then the
         * forwarding targets queried for the forwarded keys */
        keylist_fwd_line_text();
        keylist_fwd_query();
        return 0;
      }
      case WM_SIZE:
        /* KiTTY: re-place every control against its anchors. */
        if (keylist_layout_ready && wParam != SIZE_MINIMIZED)
            keylist_relayout(hwnd);
        return 0;
      case WM_GETMINMAXINFO:
        /* KiTTY: the template size is the minimum - every control stays
         * reachable. (Arrives before WM_INITDIALOG too; 0 = not known yet.) */
        if (keylist_minsize.cx) {
            MINMAXINFO *mmi = (MINMAXINFO *)lParam;
            mmi->ptMinTrackSize.x = keylist_minsize.cx;
            mmi->ptMinTrackSize.y = keylist_minsize.cy;
        }
        return 0;
      case WM_EXITSIZEMOVE:
        /* KiTTY: persist geometry as soon as a move/resize ends, not only at
         * close - a tray Exit can end the process with this window open. */
        keylist_save_geometry(hwnd);
        return 0;
      case KAGEANT_WM_KL_COLSAVE:
        keylist_fit_last_column(GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX));
        keylist_save_geometry(hwnd);
        return 0;
      case WM_CONTEXTMENU: {
        /* KiTTY: the key list's right-click menu - the actions on ALL keys
         * that used to sit in the tray menu. The tray's own handlers run
         * them, so there is one place each happens. */
        HWND hlist = GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX);
        POINT pt;
        HMENU m;
        UINT cmd;
        if ((HWND)wParam != hlist)
            break;
        pt.x = GET_X_LPARAM(lParam);
        pt.y = GET_Y_LPARAM(lParam);
        if (lParam == -1) {            /* the menu key: at the list's corner */
            RECT r;
            GetWindowRect(hlist, &r);
            pt.x = r.left + 8;
            pt.y = r.top + 8;
        }
        m = CreatePopupMenu();
        AppendMenu(m, MF_ENABLED, IDM_REMOVE_ALL, KT_KAKEYS_MENU_REMOVE_ALL);
        AppendMenu(m, MF_ENABLED, IDM_REENCRYPT_ALL, KT_KAKEYS_MENU_REENCRYPT_ALL);
        cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                             pt.x, pt.y, 0, hwnd, NULL);
        DestroyMenu(m);
        if (cmd && traywindow)
            SendMessage(traywindow, WM_COMMAND, cmd, 0);
        return 1;
      }
      case WM_NOTIFY: {
        /* KiTTY: ListView notifications. Double-click activates a row ->
         * details. (Enter arrives as IDOK instead - see WM_COMMAND.) */
        NMHDR *nm = (NMHDR *)lParam;
        /* KiTTY: a column width set by a drag or a divider double-click:
         * kept from now on, stored once the header has applied it */
        if (nm->hwndFrom == ListView_GetHeader(
                GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX)) &&
            (nm->code == HDN_ENDTRACKA || nm->code == HDN_ENDTRACKW ||
             nm->code == HDN_DIVIDERDBLCLICKA ||
             nm->code == HDN_DIVIDERDBLCLICKW)) {
            keylist_cols_kept = true;
            PostMessage(hwnd, KAGEANT_WM_KL_COLSAVE, 0, 0);
        }
        if (nm->idFrom == IDC_KEYLIST_LISTBOX &&
            nm->code == LVN_ITEMACTIVATE) {
            NMITEMACTIVATE *ia = (NMITEMACTIVATE *)lParam;
            HWND hlist = GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX);
            keylist_show_details(hwnd, keylist_row_data(hlist, ia->iItem));
        }
        if (nm->idFrom == IDC_KEYLIST_LISTBOX && nm->code == NM_CUSTOMDRAW) {
            /* KiTTY: see keylist_flash_paint below for the key-use tint. */
            /* KiTTY: paint the not-loaded rows grey - they are startup
             * entries, not keys the agent holds. */
            NMLVCUSTOMDRAW *cd = (NMLVCUSTOMDRAW *)lParam;
            LRESULT res = CDRF_DODEFAULT;
            /* KiTTY: a row with an amber or red Certificate cell asks for
             * each cell: every cell then starts from the list's own ink,
             * as the colour of the cell before would carry over */
            bool cell = cd->nmcd.dwDrawStage ==
                        (CDDS_ITEMPREPAINT | CDDS_SUBITEM);
            if (cd->nmcd.dwDrawStage == CDDS_PREPAINT) {
                res = CDRF_NOTIFYITEMDRAW;
            } else if (cd->nmcd.dwDrawStage == CDDS_ITEMPREPAINT || cell) {
                struct keylist_display_data *disp =
                    (struct keylist_display_data *)cd->nmcd.lItemlParam;
                if (cell) {
                    COLORREF ink = ListView_GetTextColor(nm->hwndFrom);
                    cd->clrText = ink == CLR_DEFAULT ?
                        GetSysColor(COLOR_WINDOWTEXT) : ink;
                }
                /* Any colour we set here is only honoured if we say we changed
                 * something: CDRF_DODEFAULT means "nothing to see", and the
                 * control then paints in its own colours. */
                if (disp && disp->pending) {
                    cd->clrText = GetSysColor(COLOR_GRAYTEXT);
                    res = CDRF_NEWFONT;
                }
                /* KiTTY: this key was just used - the whole row takes the
                 * accent the notice windows use, amber for refused and blue
                 * for signed, with white text on it as they have. Left alone
                 * in a high-contrast theme, where the system owns the
                 * colours. (Both colours only stick because this branch
                 * returns CDRF_NEWFONT; with CDRF_DODEFAULT the control keeps
                 * its own and the row paints as if nothing was set.) */
                HIGHCONTRASTA hc;
                hc.cbSize = sizeof(hc);
                if (!SystemParametersInfoA(SPI_GETHIGHCONTRAST,
                                           sizeof(hc), &hc, 0))
                    hc.dwFlags = 0;
                if (disp && !(hc.dwFlags & HCF_HIGHCONTRASTON)) {
                    int allowed = 1, hit = 0;
                    size_t t;
                    /* Any form the row holds: the core reports one of them and
                     * which index a key's fingerprints land under is not ours
                     * to assume. */
                    for (t = 0; t < SSH_N_FPTYPES && !hit; t++)
                        if (disp->fp_full[t] &&
                            kageant_flash_get(disp->fp_full[t], &allowed))
                            hit = 1;
                    /* KiTTY: a signature through a certificate of the key */
                    for (t = 0; t < disp->nfps && !hit; t++)
                        if (kageant_flash_get(disp->fps[t], &allowed))
                            hit = 1;
                    if (!hit && !disp->pending && disp->restricted) {
                        /* KiTTY: a key with destination rules: its text in
                         * the theme's info ink. Grey (not loaded) and the
                         * key-use tint come first. A selected row keeps the
                         * system's selection colours. */
                        cd->clrText = kitty_theme_ink(
                            kitty_theme_window_dark(hwnd), KITTY_INK_INFO);
                        res = CDRF_NEWFONT;
                    }
                    if (!hit && (disp->prot == KAGEANT_PROT_HELLO ||
                                 disp->prot == KAGEANT_PROT_SK_HELLO)) {
                        /* KiTTY: a key file protected with Windows Hello:
                         * the row on a blue tint. The key-use tint comes
                         * first. A selected row keeps the system's
                         * selection colours. */
                        cd->clrTextBk = kitty_theme_window_dark(hwnd) ?
                            KAGEANT_HELLO_TINT_DARK : KAGEANT_HELLO_TINT;
                        res = CDRF_NEWFONT;
                    }
                    if (hit) {
                        cd->clrTextBk = allowed ? KAGEANT_NOTICE_INFO
                                                : KAGEANT_NOTICE_WARN;
                        cd->clrText = RGB(255, 255, 255);
                        /* A SELECTED row is painted in the system selection
                         * colours and ignores clrTextBk/clrText entirely -
                         * which hid the tint on precisely the row the user had
                         * just clicked, Move Up/Down leaving it selected. Drop
                         * the selection bits for this paint so our colours are
                         * the ones that get used; the selection itself is
                         * untouched and reappears when the tint expires. */
                        cd->nmcd.uItemState &= ~(CDIS_SELECTED | CDIS_FOCUS);
                        res = CDRF_NEWFONT;
                    }
                    /* KiTTY: the Certificate cell: amber for a certificate
                     * that expires within 14 days, red for an expired or a
                     * not yet valid one (kcert_state_level). The key-use
                     * tint keeps its white. */
                    if (cell && !hit && cd->iSubItem == KL_COL_CERT &&
                        disp->certlevel)
                        cd->clrText = kitty_theme_ink(
                            kitty_theme_window_dark(hwnd),
                            disp->certlevel == 2 ? KITTY_INK_BAD
                                                 : KITTY_INK_WARN);
                    if (!cell && disp->certlevel)
                        res |= CDRF_NOTIFYSUBITEMDRAW;
                }
                if (cell)
                    res = CDRF_NEWFONT;
            }
            SetWindowLongPtr(hwnd, DWLP_MSGRESULT, res);
            return 1;
        }
        if (nm->idFrom == IDC_KEYLIST_LISTBOX && nm->code == LVN_BEGINDRAG) {
            /* Start reordering by drag: remember WHICH KEY (by blob), not
             * which row, and capture the mouse; the drop lands in
             * WM_LBUTTONUP below. */
            NMLISTVIEW *nml = (NMLISTVIEW *)lParam;
            HWND hlist = GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX);
            struct keylist_display_data *disp =
                keylist_row_data(hlist, nml->iItem);
            /* a forwarded key's place is the target list's: not moved */
            if (disp && disp->blob->len && !disp->forwarded) {
                keylist_drag_cancel(hwnd);   /* stale state, just in case */
                keylist_dragblob =
                    strbuf_dup(ptrlen_from_strbuf(disp->blob));
                keylist_dragging = true;
                ListView_SetItemState(hlist, nml->iItem,
                                      LVIS_SELECTED | LVIS_FOCUSED,
                                      LVIS_SELECTED | LVIS_FOCUSED);
                SetCapture(hwnd);
            }
        }
        if (nm->idFrom == IDC_KEYLIST_LISTBOX &&
            nm->code == LVN_ITEMCHANGED && !keylist_rebuilding) {
            /* Selection moved: retext Decrypt/Re-encrypt for the new key.
             * Suppressed during a rebuild, when the rows are being freed. */
            keylist_refresh_actionbtn(hwnd);
        }
        return 0;
      }
      case WM_MOUSEMOVE:
        if (keylist_dragging) {
            /* Show where the drop would land. */
            POINT pt;
            pt.x = GET_X_LPARAM(lParam);
            pt.y = GET_Y_LPARAM(lParam);
            HWND hlist = GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX);
            int dst = keylist_drop_target(hwnd, pt);
            LVINSERTMARK im;
            im.cbSize = sizeof(im);
            im.dwFlags = 0;
            im.iItem = -1;
            if (dst >= 0) {
                int nitems = ListView_GetItemCount(hlist);
                if (dst >= nitems) {
                    im.iItem = nitems - 1;
                    im.dwFlags = LVIM_AFTER;
                } else {
                    im.iItem = dst;
                }
            }
            ListView_SetInsertMark(hlist, &im);
            SetCursor(LoadCursor(NULL, IDC_SIZENS));
        }
        return 0;
      case WM_LBUTTONUP:
        if (keylist_dragging) {
            POINT pt;
            pt.x = GET_X_LPARAM(lParam);
            pt.y = GET_Y_LPARAM(lParam);
            HWND hlist = GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX);
            /* Copy what the drop needs BEFORE cancelling clears it. */
            strbuf *blob = strbuf_dup(ptrlen_from_strbuf(keylist_dragblob));
            ReleaseCapture();              /* -> WM_CAPTURECHANGED cancels */
            keylist_drag_cancel(hwnd);     /* no-op if capture already did */
            int dst = keylist_drop_target(hwnd, pt);
            /* Recompute the source row NOW - the list can have rebuilt
             * since the drag began, so only the blob can be trusted. */
            int src = keylist_row_of_blob(hlist, ptrlen_from_strbuf(blob));
            if (src >= 0 && dst >= 0) {
                if (dst > src)
                    dst--;                 /* removing src shifts the rest up */
                int dir = (dst > src) ? 1 : -1;
                int steps = (dst > src) ? dst - src : src - dst;
                bool moved = false;
                while (steps-- > 0 &&
                       pageant_reorder_priv(ptrlen_from_strbuf(blob), dir))
                    moved = true;
                if (moved) {
                    kageant_save_key_order();
                    keylist_update();
                    kageant_setting_failure_box(hwnd);
                }
            }
            strbuf_free(blob);
        }
        return 0;
      case WM_CAPTURECHANGED:
        /* Capture lost to someone else mid-drag: abandon the drag. */
        keylist_drag_cancel(hwnd);
        return 0;
      case WM_DROPFILES: {
        /* KiTTY: files dropped on the window are offered to the same path
         * as Add Key (encrypted) - several at once work, and a file that
         * is not a key is refused by the loader with a box naming it. */
        HDROP drop = (HDROP)wParam;
        if (modal_passphrase_hwnd) {
            MessageBeep(MB_ICONERROR);
            SetForegroundWindow(modal_passphrase_hwnd);
            DragFinish(drop);
            return 0;
        }
        UINT nfiles = DragQueryFile(drop, 0xFFFFFFFF, NULL, 0);
        /* the drag source (Explorer) holds the foreground: the key list to
         * the front first, the protect questions open in front of it */
        kitty_force_foreground(hwnd);
        kitty_hello_batch_begin();   /* one Hello gesture covers the batch */
        for (UINT i = 0; i < nfiles; i++) {
            UINT len = DragQueryFile(drop, i, NULL, 0);
            char *path = snewn((size_t)len + 2, char);
            if (DragQueryFile(drop, i, path, len + 1)) {
                Filename *fn = filename_from_str(path);
                hello_add_offer_armed = true;   /* the user's own add */
                win_add_keyfile(fn, true);   /* deferred, like Add Key
                                              * (encrypted) */
                hello_add_offer_armed = false;
                /* KiTTY: its audit line, as Add Key writes it */
                {
                    char *afp = kageant_record_fp_of_file(path);
                    kageant_audit_add(afp, NULL, "gui", 0, path);
                    sfree(afp);
                }
                filename_free(fn);
            }
            if (i == nfiles - 1)
                kitty_hello_batch_end();
            sfree(path);
        }
        DragFinish(drop);
        keylist_update();
        pageant_forget_passphrases();
        SetForegroundWindow(hwnd);
        return 0;
      }
      case WM_COMMAND:
        switch (LOWORD(wParam)) {
          case IDOK:
            /* KiTTY: Enter with the list focused means "show details".
             * Closing the window because IDOK happens to be the default
             * button was a booby trap; Escape and the Close button still
             * close. */
            {
                HWND hlist = GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX);
                if (GetFocus() == hlist) {
                    keylist_show_details(
                        hwnd, keylist_row_data(
                            hlist, ListView_GetNextItem(hlist, -1,
                                                        LVNI_FOCUSED)));
                    return 0;
                }
            }
            /* fall through */
          case IDCANCEL:
            keylist = NULL;
            DestroyWindow(hwnd);
            return 0;
          case IDC_KEYLIST_ADDKEY:
          case IDC_KEYLIST_ADDKEY_ENC:
            if (HIWORD(wParam) == BN_CLICKED ||
                HIWORD(wParam) == BN_DOUBLECLICKED) {
                if (modal_passphrase_hwnd) {
                    MessageBeep(MB_ICONERROR);
                    SetForegroundWindow(modal_passphrase_hwnd);
                    break;
                }
                prompt_add_keyfile(LOWORD(wParam) == IDC_KEYLIST_ADDKEY_ENC);
            }
            return 0;
          case IDC_KEYLIST_SHOWUNAVAIL:
            /* KiTTY: toggle the not-loaded rows; remembered. */
            keylist_show_unavail =
                IsDlgButtonChecked(hwnd, IDC_KEYLIST_SHOWUNAVAIL) ==
                BST_CHECKED;
            kageant_setting_str_set(KI_AGENT_SHOWUNAVAILABLEKEYS,
                                    "ShowUnavailableKeys",
                                    keylist_show_unavail ? "yes" : "no");
            kageant_setting_failure_box(hwnd);
            keylist_update();
            return 0;
          case IDC_KEYLIST_CONFIRM_YES:
            if (ka_policy_holds("ConfirmKeyUse")) {   /* greyed */
                keylist_sync_confirm_radios();
                return 0;
            }
            kageant_confirm_set_mode(KAGEANT_CONFIRM_YES);
            kageant_setting_failure_box(hwnd);
            keylist_sync_confirm_radios();   /* back to what is stored */
            tray_sync_confirm_check();
            return 0;
          case IDC_KEYLIST_CONFIRM_AUTO:
            if (ka_policy_holds("ConfirmKeyUse")) {
                keylist_sync_confirm_radios();
                return 0;
            }
            kageant_confirm_set_mode(KAGEANT_CONFIRM_AUTO);
            kageant_setting_failure_box(hwnd);
            keylist_sync_confirm_radios();
            tray_sync_confirm_check();
            return 0;
          case IDC_KEYLIST_CONFIRM_NO:
            if (ka_policy_holds("ConfirmKeyUse")) {
                keylist_sync_confirm_radios();
                return 0;
            }
            kageant_confirm_set_mode(KAGEANT_CONFIRM_NO);
            kageant_setting_failure_box(hwnd);
            keylist_sync_confirm_radios();
            tray_sync_confirm_check();
            return 0;
          case IDC_KEYLIST_MOVEUP:
          case IDC_KEYLIST_MOVEDOWN:
            /* KiTTY: reorder the offer order. Acts on a single selected key;
             * persists the new order. The moved key stays selected at its new
             * row because keylist_update() re-selects by blob. */
            if (HIWORD(wParam) == BN_CLICKED ||
                HIWORD(wParam) == BN_DOUBLECLICKED) {
                HWND hlist = GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX);
                if (ListView_GetSelectedCount(hlist) != 1) {
                    MessageBeep(0);            /* one key at a time */
                    break;
                }
                struct keylist_display_data *disp = keylist_row_data(
                    hlist, ListView_GetNextItem(hlist, -1, LVNI_SELECTED));
                if (!disp)
                    break;
                if (disp->forwarded) {
                    MessageBeep(0);            /* the target list's order */
                    break;
                }
                int dir = (LOWORD(wParam) == IDC_KEYLIST_MOVEUP) ? -1 : 1;
                if (pageant_reorder_priv(ptrlen_from_strbuf(disp->blob), dir)) {
                    kageant_save_key_order();
                    keylist_update();
                    kageant_setting_failure_box(hwnd);
                }
            }
            return 0;
          case IDC_KEYLIST_REMOVE:
            if (HIWORD(wParam) == BN_CLICKED ||
                HIWORD(wParam) == BN_DOUBLECLICKED) {
                HWND hlist = GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX);
                int numSelected = 0, numFwd = 0;
                const struct keylist_display_data *fwd1 = NULL;
                /* KiTTY: a forwarded key goes at the agent holding it */
                for (int r = -1; (r = ListView_GetNextItem(
                                      hlist, r, LVNI_SELECTED)) >= 0;) {
                    struct keylist_display_data *rd =
                        keylist_row_data(hlist, r);
                    if (!rd)
                        continue;
                    numSelected++;
                    if (rd->forwarded) {
                        numFwd++;
                        fwd1 = rd;
                    }
                }

                /* none selected? that was silly */
                if (numSelected == 0) {
                    MessageBeep(0);
                    break;
                }

                /*
                 * KiTTY: ask before removing.
                 *
                 * Remove used to act instantly. It now does more than unload:
                 * the key stops being loaded at startup, and its place in the
                 * offer order is lost too - so a mis-click costs a
                 * configuration change, not just a reload.
                 */
                {
                    char *msg =
                        numFwd && numSelected == 1 ?
                        dupprintf(KT_KAKEYS_REMOVE_FWD_ONE_Q_FMT,
                                  fwd1->heldby ? fwd1->heldby : "") :
                        numFwd ?
                        dupprintf(KT_KAKEYS_REMOVE_FWD_MANY_Q_FMT,
                                  numSelected) :
                        dupprintf(numSelected == 1 ?
                                  KT_KAKEYS_REMOVE_ONE_Q :
                                  KT_KAKEYS_REMOVE_MANY_Q_FMT,
                                  numSelected);
                    int r = MessageBox(hwnd, msg, APPNAME,
                                       MB_YESNO | MB_ICONQUESTION |
                                       MB_DEFBUTTON2);
                    sfree(msg);
                    if (r != IDYES)
                        break;
                }

                /*
                 * KiTTY: act on each selected row's PUBLIC BLOB, never on a
                 * list position: the displayed order and the agent's own
                 * order are different things (an RSA
                 * key selected, the DSA key below it removed). Only an SSH-1
                 * key, which the by-blob calls do not cover, falls back to
                 * its position: SSH-1 keys enumerate first, so its row index
                 * IS its index among them. Rows are walked backwards so that
                 * positional fallback survives earlier deletions. Neither
                 * delete rebuilds the list, so iterating it here is safe.
                 */
                for (int row = ListView_GetItemCount(hlist) - 1; row >= 0;
                     row--) {
                    if (!(ListView_GetItemState(hlist, row, LVIS_SELECTED) &
                          LVIS_SELECTED))
                        continue;
                    struct keylist_display_data *disp =
                        keylist_row_data(hlist, row);
                    if (!disp)
                        continue;
                    if (disp->forwarded) {
                        /* at the target, the list queried again after */
                        if (!keylist_fwd_remove(disp))
                            MessageBeep(0);     /* locked: nothing goes */
                        continue;
                    }
                    /* A not-loaded startup entry has nothing in the agent:
                     * Remove drops it from the startup list (memory AND
                     * store). */
                    if (disp->pending) {
                        kageant_drop_pending(disp->pendpath);
                        continue;
                    }
                    /* KiTTY: the row is the private key - the plain key
                     * and every certificate of it go. A certificate left
                     * behind would sign on, out of the list's sight. */
                    size_t nid = disp->nids ? disp->nids : 1;
                    for (size_t k = 0; k < nid; k++) {
                        ptrlen blob = disp->nids ?
                            ptrlen_from_strbuf(disp->ids[k]) :
                            ptrlen_from_strbuf(disp->blob);
                        /* KiTTY: the record names the key; read before the
                         * delete (disp stays valid: Remove rebuilds
                         * nothing) */
                        char *rfp = kageant_record_fp_of_blob(blob);
                        bool removed = false;
                        if (blob.len &&
                            pageant_delete_ssh2_key_by_blob(blob)) {
                            /* and stop loading it at every start - the
                             * startup list is otherwise only written when
                             * a key is ADDED, so a removed key came back. */
                            kageant_forget_loaded_by_blob(blob);
                            removed = true;
                        } else if (k == 0 &&
                                   row < pageant_count_ssh1_keys()) {
                            removed = pageant_delete_nth_ssh1_key(row);
                        }
                        if (removed)
                            kageant_audit_use("remove", rfp,
                                              disp->comment->s, "done",
                                              "gui", 0);
                        /* KiTTY: its rules stay in the rule store - the
                         * hint, once for the private key */
                        if (removed && blob.len && k == 0) {
                            char *kfp = kar_key_fp(blob);
                            kageant_rules_kept_add(kfp, disp->comment->s);
                            sfree(kfp);
                        }
                        sfree(rfp);
                    }
                }
                {
                    char *kept = kageant_rules_kept_take();
                    kageant_rules_hint_notice(KT_KA_NOTICE_RULES_KEPT, kept);
                    sfree(kept);
                }
                keylist_update();
            }
            return 0;
          case IDC_KEYLIST_REENCRYPT:
            /*
             * KiTTY: the single state-sensitive action button. It has ONE
             * meaning - Decrypt or Re-encrypt, decided by the focused row and
             * shown on the button - and clicking it settles EVERY selected key
             * to that state. It does not flip each key on its own: with a
             * mixed selection and the button reading "Decrypt", every selected
             * key ends up decrypted (the encrypted ones load; the ones already
             * loaded are left alone), and vice-versa for "Re-encrypt".
             *
             * Unlike Remove, these actions re-add a key, which loops back into
             * the agent and rebuilds the ListView synchronously - so we must
             * NOT touch a row's disp struct after the first one. Gather each
             * matching key's blob COPY and file path FIRST; then act.
             */
            if (HIWORD(wParam) == BN_CLICKED ||
                HIWORD(wParam) == BN_DOUBLECLICKED) {
                HWND hlist = GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX);
                /* The button's meaning = exactly what the label shows
                 * (keylist_button_target: focused row, else the first
                 * actionable selected key). */
                int target = keylist_button_target(hlist);
                if (target == KLBTN_NONE) {
                    MessageBeep(0);
                    return 0;
                }

                int nitems = ListView_GetItemCount(hlist);
                struct keyaction { strbuf *blob; char *path; };
                struct keyaction *jobs =
                    snewn(nitems ? nitems : 1, struct keyaction);
                int njobs = 0;
                for (int row = 0; row < nitems; row++) {
                    if (!(ListView_GetItemState(hlist, row, LVIS_SELECTED) &
                          LVIS_SELECTED))
                        continue;
                    struct keylist_display_data *disp =
                        keylist_row_data(hlist, row);
                    char *path = NULL;
                    if (!keylist_row_for_target(disp, target, &path))
                        continue;           /* already in the target state */
                    jobs[njobs].blob =
                        strbuf_dup(ptrlen_from_strbuf(disp->blob));
                    jobs[njobs].path = path;   /* owned; may be NULL */
                    njobs++;
                }
                for (int j = 0; j < njobs; j++) {
                    ptrlen blob = ptrlen_from_strbuf(jobs[j].blob);
                    if (target == KLBTN_DECRYPT) {
                        if (modal_passphrase_hwnd) {
                            MessageBeep(MB_ICONERROR);
                            SetForegroundWindow(modal_passphrase_hwnd);
                        } else if (jobs[j].path) {
                            Filename *fn = filename_from_str(jobs[j].path);
                            win_add_keyfile(fn, false);   /* decrypt now */
                            filename_free(fn);
                            /* KiTTY: event 152 - decrypted, or the prompt
                             * was left without the passphrase */
                            {
                                char *dfp = kageant_record_fp_of_blob(blob);
                                char *dcm = pageant_key_comment_by_blob(blob);
                                kageant_audit_decrypt(
                                    dfp, dcm,
                                    pageant_key_decrypted_by_blob(blob) ?
                                    "done" : "cancelled", "gui", 0);
                                sfree(dfp);
                                sfree(dcm);
                            }
                        }
                    } else {   /* KLBTN_REENCRYPT */
                        /* A plainly-loaded key has no encrypted fallback;
                         * re-add it encrypted from its file to attach one
                         * (silent - an encrypted add never prompts), then
                         * drop the cleartext. A key that already has a
                         * fallback has no path and skips straight to that. */
                        if (jobs[j].path) {
                            Filename *fn = filename_from_str(jobs[j].path);
                            win_add_keyfile(fn, true);
                            filename_free(fn);
                        }
                        kageant_audit_keyset(
                            "reencrypt", blob,
                            pageant_reencrypt_ssh2_key_by_blob(blob) ?
                            "done" : "failed", "gui");
                    }
                    strbuf_free(jobs[j].blob);
                    sfree(jobs[j].path);
                }
                sfree(jobs);
                pageant_forget_passphrases();
                keylist_update();
            }
            return 0;
          case IDC_KEYLIST_HELP:
            if (HIWORD(wParam) == BN_CLICKED ||
                HIWORD(wParam) == BN_DOUBLECLICKED) {
                launch_help(hwnd, WINHELP_CTX_pageant_general);
            }
            return 0;
          case IDC_KEYLIST_NEWKEY:
            /* KiTTY: make a new key - launch kittygen (it is beside us; the
             * button is greyed at init when it is not).
             *
             * SECURITY GATE: only launch a kittygen that is genuinely ours -
             * the same publisher signature the updater checks, and the exact
             * same version as this kageant (kitty_verify_sibling). Refuse a
             * planted or mismatched binary rather than run it. A dev/test
             * build of kageant is itself unsigned, so the signature leg is
             * skipped there and only the version must match - see
             * kitty_authenticode.c. */
            if (HIWORD(wParam) == BN_CLICKED ||
                HIWORD(wParam) == BN_DOUBLECLICKED) {
                char *g = find_kittygen();
                if (!g) {
                    MessageBox(hwnd,
                        KT_KA_KITTYGEN_MISSING, APPNAME,
                       MB_ICONINFORMATION | MB_OK);
                } else {
                    /* The rule of the tray session launch: a kittygen not
                     * signed by our publisher (signed kageant) is refused -
                     * a new private key and its passphrase pass through it.
                     * Only the version differs: a warning, default No, so a
                     * careless Enter does not start it. */
                    int go = 1;
                    int why = kitty_verify_sibling_why(g);
                    if (why == KITTY_SIBLING_SIGNATURE) {
                        MessageBox(hwnd, KT_KA_KITTYGEN_BLOCKED,
                                   KT_CAP_KA_KEYGEN_BLOCKED,
                                   MB_ICONERROR | MB_OK);
                        go = 0;
                    } else if (why == KITTY_SIBLING_VERSION) {
                        int r = MessageBox(hwnd,
                            KT_KA_KITTYGEN_UNVERIFIED_Q,
                            KT_CAP_KA_KEYGEN_UNVERIFIED,
                            MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
                        go = (r == IDYES);
                    }
                    if (go)
                        /* KiTTY: a restricted agent must launch a restricted
                         * key generator - the new private key would otherwise
                         * sit in an unrestricted process. */
                        if ((INT_PTR)ShellExecute(hwnd, NULL, g,
                                     restricted_acl() ? "-restrict-acl" : NULL,
                                     NULL, SW_SHOWNORMAL) <= 32)
                            kageant_start_failed(hwnd, g);
                    sfree(g);
                }
            }
            return 0;
          case IDC_KEYLIST_SETTINGS:
            /* KiTTY: the [Agent] settings dialog. */
            if (HIWORD(wParam) == BN_CLICKED ||
                HIWORD(wParam) == BN_DOUBLECLICKED) {
                DialogBox(hinst, MAKEINTRESOURCE(IDD_KEYSETTINGS), hwnd,
                          KeySettingsProc);
            }
            return 0;
          case IDC_KEYLIST_AUDITLOG:
            /* KiTTY: straight into the audit-log viewer - one mechanism,
             * two entry points (the tray item is the other). */
            if (HIWORD(wParam) == BN_CLICKED ||
                HIWORD(wParam) == BN_DOUBLECLICKED)
                SendMessage(traywindow, WM_COMMAND, IDM_AUDITLOG, 0);
            return 0;
          case IDC_KEYLIST_STOPAGENT:
            /* KiTTY: quit kageant from the window that is already open,
             * rather than hunting for the tray icon. Confirm first - it
             * unloads every key and cuts off anything using the agent. */
            if (HIWORD(wParam) == BN_CLICKED ||
                HIWORD(wParam) == BN_DOUBLECLICKED) {
                if (MessageBox(hwnd,
                        KT_KA_STOP_AGENT_Q,
                        APPNAME, MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2)
                    == IDYES) {
                    /* Drive the same exit path as the tray menu's Exit. */
                    PostMessage(traywindow, WM_COMMAND, IDM_CLOSE, 0);
                }
            }
            return 0;
          case IDC_KEYLIST_ABOUT:
            /* KiTTY: About was tray-only; drive the same handler. */
            if (HIWORD(wParam) == BN_CLICKED ||
                HIWORD(wParam) == BN_DOUBLECLICKED)
                PostMessage(traywindow, WM_COMMAND, IDM_ABOUT, 0);
            return 0;
          case IDC_KEYLIST_RESUMECONFIRM:
            /* KiTTY: lift the confirm-suppress latch and hide the button. */
            if (HIWORD(wParam) == BN_CLICKED ||
                HIWORD(wParam) == BN_DOUBLECLICKED) {
                kageant_confirm_resume();
                EnableWindow(GetDlgItem(hwnd, IDC_KEYLIST_RESUMECONFIRM),
                             FALSE);
            }
            return 0;
          case IDC_KEYLIST_RETRY:
            /*
             * KiTTY: try the keys whose file was not there. Otherwise they
             * wait for a device event, and a file that came back over the
             * network, or a stick that was already in when kageant started,
             * never produces one.
             *
             * No guard on "is anything pending" here: the button is disabled
             * when nothing is, but a WM_COMMAND can arrive with it disabled
             * (that is how the test harness drives this), and the retry
             * answers that case itself rather than doing nothing silently.
             */
            if (HIWORD(wParam) == BN_CLICKED ||
                HIWORD(wParam) == BN_DOUBLECLICKED) {
                kageant_retry_pending_keys_now();
                keylist_update();     /* states and the button both changed */
            }
            return 0;
          case IDC_KEYLIST_FPTYPE:
            if (HIWORD(wParam) == CBN_SELCHANGE) {
                int selection = SendDlgItemMessage(
                    hwnd, IDC_KEYLIST_FPTYPE, CB_GETCURSEL, 0, 0);
                if (selection >= 0 && (size_t)selection < lenof(fptypes)) {
                    fptype = fptypes[selection].value;
                    keylist_update();
                }
            }
            return 0;
        }
        return 0;
      case WM_HELP: {
        int id = ((LPHELPINFO)lParam)->iCtrlId;
        const char *topic = NULL;
        switch (id) {
          case IDC_KEYLIST_LISTBOX:
          case IDC_KEYLIST_FPTYPE:
          case IDC_KEYLIST_FPTYPE_STATIC:
            topic = WINHELP_CTX_pageant_keylist; break;
          case IDC_KEYLIST_ADDKEY: topic = WINHELP_CTX_pageant_addkey; break;
          case IDC_KEYLIST_REMOVE: topic = WINHELP_CTX_pageant_remkey; break;
          case IDC_KEYLIST_ADDKEY_ENC:
          case IDC_KEYLIST_REENCRYPT:
            topic = WINHELP_CTX_pageant_deferred; break;
        }
        if (topic) {
            launch_help(hwnd, topic);
        } else {
            MessageBeep(0);
        }
        break;
      }
      case WM_TIMER:
        /* KiTTY: expire the key-use tints; stop asking once none are live. */
        if (wParam == KEYLIST_FLASH_TIMER) {
            InvalidateRect(GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX), NULL, FALSE);
            if (!kageant_flash_any())
                KillTimer(hwnd, KEYLIST_FLASH_TIMER);
            return 0;
        }
        if (wParam == TID_KL_RESUME)
            EnableWindow(GetDlgItem(hwnd, IDC_KEYLIST_RESUMECONFIRM),
                         kageant_confirm_suppressed());
        return 0;
      case WM_CLOSE:
        keylist = NULL;
        DestroyWindow(hwnd);
        return 0;
      case WM_DESTROY:
        KillTimer(hwnd, TID_KL_RESUME);   /* KiTTY: Resume-button sync timer */
        /* KiTTY: every close path funnels through here - the Close button,
         * Escape, and the window menu. Save the geometry and free the
         * display structs the rows still point at (the ListView children
         * are destroyed after their parent gets WM_DESTROY, so the rows
         * are still readable). */
        keylist_save_geometry(hwnd);
        keylist_free_display_data(GetDlgItem(hwnd, IDC_KEYLIST_LISTBOX));
        keylist_layout_ready = false;
        return 0;
    }
    return 0;
}

/* Set up a system tray icon */
static BOOL AddTrayIcon(HWND hwnd)
{
    BOOL res;
    NOTIFYICONDATA tnid;
    HICON hicon;

#ifdef NIM_SETVERSION
    tnid.uVersion = 0;
    res = Shell_NotifyIcon(NIM_SETVERSION, &tnid);
#endif

    tnid.cbSize = sizeof(NOTIFYICONDATA);
    tnid.hWnd = hwnd;
    tnid.uID = 1;              /* unique within this systray use */
    tnid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    tnid.uCallbackMessage = WM_SYSTRAY;
    tnid.hIcon = hicon = kageant_tray_icon();
    /* KiTTY: extra tooltip lines for the agent's state - ini store,
     * portable layout, restricted ACL. The agent holds the keys, so "is the
     * agent locked?" is worth answering without opening anything.
     * Composed in kitty/kitty_title.c; szTip is 128 chars, all lines fit. */
    {
        char *tip = kitty_title_compose_sep(
            kageant_ini_status()
                ? KT_KA_TIP_INI
                : KT_KA_TIP,
            "\r\n", kitty_inifile_portable(), restricted_acl(), false);
        strncpy(tnid.szTip, tip, sizeof(tnid.szTip) - 1);
        tnid.szTip[sizeof(tnid.szTip) - 1] = '\0';
        sfree(tip);
    }

    res = Shell_NotifyIcon(NIM_ADD, &tnid);

    if (hicon) DestroyIcon(hicon);

    return res;
}

/* KiTTY: the session each menu command starts - IDM_SESSIONS_BASE + 16*i
 * starts kageant_sess_ids[i], a session identity ("Linux\web\srv01" or a
 * bare name). The menu shows only the name, so the command carries the
 * identity, not the item text. Rebuilt with the menu. */
static char **kageant_sess_ids;
static int kageant_sess_nids;

/* Test builds only (kitty_testdoor_settings.c): the session menu's rows -
 * the folder store's or the registry's, as the menu takes them - as
 * "id|folder" lines (sfree it). */
char *kageant_testdoor_sessions_dup(void)
{
#ifdef KITTY_TEST_BUILD_LABEL
    struct kitty_ini_startup ini;
    char **ids = NULL, **folders = NULL;
    int n, i;
    strbuf *sb = strbuf_new();
    memset(&ini, 0, sizeof(ini));
    kitty_inifile_startup(&ini);
    if (ini.folder_store)
        n = ksm_folder_store_rows(ini.session_dir, ini.session_suffix,
                                  &ids, &folders);
    else
        n = kageant_registry_rows(&ids, &folders);
    kitty_inifile_startup_free(&ini);
    for (i = 0; i < n; i++)
        put_fmt(sb, "%s%s|%s", i ? ";" : "", ids[i],
                folders[i] ? folders[i] : "<none>");
    ksm_rows_free(ids, folders, n);
    return strbuf_to_str(sb);
#else
    return NULL;
#endif
}

/* The registry store's sessions: the rows the session menu builds from
 * (kitty_sessmenu.c ksm_registry_rows), under the key this kageant reads. */
static int kageant_registry_rows(char ***ids, char ***folders)
{
    return ksm_registry_rows(kageant_sessions_key(), ids, folders);
}

/* A name as menu text: '&' doubled, so it is shown, not taken for an
 * accelerator. */
static char *kageant_menu_label(const char *s)
{
    strbuf *sb = strbuf_new();
    for (; *s; s++) {
        if (*s == '&')
            put_byte(sb, '&');
        put_byte(sb, *s);
    }
    return strbuf_to_str(sb);
}

/* Update the saved-sessions menu. KiTTY: one submenu per session folder,
 * nested as the folder tree, from whichever store kitty.exe uses - the
 * folder store when kitty.ini says savemode=dir, else the registry. Built
 * when the tray menu opens; the folder store is walked by the terminal's own
 * rules (ksp_walk_store), whose content check reads only files that are new
 * or changed since the last walk. */
static void update_sessions(void)
{
    static struct kitty_ini_startup ini;   /* its strings freed on the next call */
    char **ids = NULL, **folders = NULL;
    int n, ne, i, toppos = 0, depth = 0;
    struct ksm_entry *e;
    HMENU *stack = NULL;
    size_t stacksize = 0;

    if (!putty_path)
        return;

    /* DeleteMenu, not RemoveMenu: it destroys the folder submenus too. */
    while (GetMenuItemCount(session_menu) > initial_menuitems_count)
        if (!DeleteMenu(session_menu, 0, MF_BYPOSITION))
            break;
    for (i = 0; i < kageant_sess_nids; i++)
        sfree(kageant_sess_ids[i]);
    sfree(kageant_sess_ids);
    kageant_sess_ids = NULL;
    kageant_sess_nids = 0;

    kitty_inifile_startup_free(&ini);
    kitty_inifile_startup(&ini);
    if (ini.folder_store)
        n = ksm_folder_store_rows(ini.session_dir, ini.session_suffix,
                                  &ids, &folders);
    else
        n = kageant_registry_rows(&ids, &folders);

    e = ksm_build(ids, folders, n, &ne);
    kageant_sess_ids = snewn(KAGEANT_SESS_MAXIDS, char *);
    sgrowarray(stack, stacksize, 0);
    stack[0] = session_menu;
    for (i = 0; i < ne; i++) {
        char *label = e[i].label ? kageant_menu_label(e[i].label) : NULL;
        HMENU into = stack[depth];
        if (e[i].kind == KSM_FOLDER_OPEN) {
            HMENU sub = CreatePopupMenu();
            if (depth == 0)
                InsertMenu(into, toppos++, MF_BYPOSITION | MF_POPUP | MF_STRING,
                           (UINT_PTR)sub, label);
            else
                AppendMenu(into, MF_POPUP | MF_STRING, (UINT_PTR)sub, label);
            depth++;
            sgrowarray(stack, stacksize, depth);
            stack[depth] = sub;
        } else if (e[i].kind == KSM_FOLDER_CLOSE) {
            if (depth > 0)
                depth--;
        } else if (kageant_sess_nids < KAGEANT_SESS_MAXIDS) {
            UINT id = IDM_SESSIONS_BASE + 16 * kageant_sess_nids;
            kageant_sess_ids[kageant_sess_nids++] = dupstr(ids[e[i].idx]);
            if (depth == 0)
                InsertMenu(into, toppos++, MF_BYPOSITION | MF_STRING, id, label);
            else
                AppendMenu(into, MF_STRING, id, label);
        }
        sfree(label);
    }
    sfree(stack);
    ksm_free(e, ne);
    ksm_rows_free(ids, folders, n);

    if (toppos == 0) {
        MENUITEMINFO mii;
        int index_menu = 0;
        memset(&mii, 0, sizeof(mii));
        mii.cbSize = sizeof(mii);
        mii.fMask = MIIM_TYPE | MIIM_STATE;
        mii.fType = MFT_STRING;
        mii.fState = MFS_GRAYED;
        mii.dwTypeData = _T("(No sessions)");
        InsertMenuItem(session_menu, index_menu, true, &mii);
    }
}

/*
 * Versions of Pageant prior to 0.61 expected this SID on incoming
 * communications. For backwards compatibility, and more particularly
 * for compatibility with derived works of PuTTY still using the old
 * Pageant client code, we accept it as an alternative to the one
 * returned from get_user_sid().
 */
PSID get_default_sid(void)
{
    HANDLE proc = NULL;
    DWORD sidlen;
    PSECURITY_DESCRIPTOR psd = NULL;
    PSID sid = NULL, copy = NULL, ret = NULL;

    if ((proc = OpenProcess(MAXIMUM_ALLOWED, false,
                            GetCurrentProcessId())) == NULL)
        goto cleanup;

    if (p_GetSecurityInfo(proc, SE_KERNEL_OBJECT, OWNER_SECURITY_INFORMATION,
                          &sid, NULL, NULL, NULL, &psd) != ERROR_SUCCESS)
        goto cleanup;

    sidlen = GetLengthSid(sid);

    copy = (PSID)smalloc(sidlen);

    if (!CopySid(sidlen, copy, sid))
        goto cleanup;

    /* Success. Move sid into the return value slot, and null it out
     * to stop the cleanup code freeing it. */
    ret = copy;
    copy = NULL;

  cleanup:
    if (proc != NULL)
        CloseHandle(proc);
    if (psd != NULL)
        LocalFree(psd);
    if (copy != NULL)
        sfree(copy);

    return ret;
}

struct WmCopydataTransaction {
    char *length, *body;
    size_t bodysize, bodylen;
    HANDLE ev_msg_ready, ev_reply_ready;
} wmct;

static struct PageantClient wmcpc;

static void wm_copydata_got_response(
    PageantClient *pc, PageantClientRequestId *reqid, ptrlen response);

static void wm_copydata_got_msg(void *vctx)
{
    /* KiTTY: requests by window messages (PuTTY before 0.75): a notice once
     * per program, and refused - SSH_AGENT_FAILURE, a record with reason
     * window-messages - while kageant's setting is off */
    if (!kageant_wmcopydata_request()) {
        static const unsigned char refused[] = { SSH_AGENT_FAILURE };
        wm_copydata_got_response(&wmcpc, NULL,
                                 make_ptrlen(refused, lenof(refused)));
        return;
    }
    /* KiTTY: WM_COPYDATA is an external transport - see the pipe path. Its
     * sender cannot be identified: the window handle in wParam is the
     * sender's own choice, so any program could pass another's window. The
     * pid stays 0 (unknown): it never matches a key reservation
     * (hknet/KiTTY#66), and notices and records show "a program using
     * window messages" (pageant_external_wmcd) instead of a program. */
    pageant_external_request = true;
    pageant_external_pid = 0;
    pageant_external_wmcd = true;
    pageant_handle_msg(&wmcpc, NULL, make_ptrlen(wmct.body, wmct.bodylen));
    pageant_external_request = false;
    pageant_external_pid = 0;
    pageant_external_wmcd = false;
}

static void wm_copydata_got_response(
    PageantClient *pc, PageantClientRequestId *reqid, ptrlen response)
{
    if (response.len > wmct.bodysize) {
        /* Output would overflow message buffer. Replace with a
         * failure message. */
        static const unsigned char failure[] = { SSH_AGENT_FAILURE };
        response = make_ptrlen(failure, lenof(failure));
        assert(response.len <= wmct.bodysize);
    }

    PUT_32BIT_MSB_FIRST(wmct.length, response.len);
    memcpy(wmct.body, response.ptr, response.len);

    SetEvent(wmct.ev_reply_ready);
}

static bool ask_passphrase_common(PageantClientDialogId *dlgid,
                                  const char *comment)
{
    /* Pageant core should be serialising requests, so we never expect
     * a passphrase prompt to exist already at this point */
    assert(!nonmodal_passphrase_hwnd);

    /* KiTTY: a Hello-protected key answers through Windows Hello, not a
     * typed passphrase - ONCE per request. The unlock is posted to the
     * tray window: the core sets its in-progress state only after this
     * returns, so the answer must arrive asynchronously. On a wrong
     * result (a sidecar that no longer matches its file) the core re-asks
     * here synchronously, and then the typed prompt below takes over. */
    {
        char *hpath = kageant_hello_file_of_blob(pageant_dlgid_pubblob(dlgid));
        if (hpath && hello_tried_dlgid != dlgid) {
            hello_tried_dlgid = dlgid;
            sfree(hello_pending_path);
            hello_pending_path = hpath;
            sfree(hello_pending_comment);
            hello_pending_comment = dupstr(comment);
            PostMessage(traywindow, KAGEANT_WM_HELLO_UNLOCK, 0, (LPARAM)dlgid);
            return true;
        }
        sfree(hpath);
    }

    return ask_passphrase_dialog(dlgid, comment);
}

/* The typed prompt itself - the ordinary deferred-decryption dialog, with
 * door translation when the key is Hello-protected. */
static bool ask_passphrase_dialog(PageantClientDialogId *dlgid,
                                  const char *comment)
{

    struct PassphraseProcStruct *pps = snew(struct PassphraseProcStruct);
    pps->modal = false;
    pps->help_topic = WINHELP_CTX_pageant_deferred;
    pps->dlgid = dlgid;
    pps->passphrase = NULL;
    pps->comment = comment;
    /* KiTTY: capture the foreground window NOW (the terminal that just requested
     * the key) so the on-demand passphrase prompt opens centred over it. */
    pps->over = GetForegroundWindow();
    pps->hello_path = kageant_hello_file_of_blob(pageant_dlgid_pubblob(dlgid));

    nonmodal_passphrase_hwnd = CreateDialogParam(
        hinst, MAKEINTRESOURCE(IDD_ONDEMAND_PASSPHRASE),
        NULL, PassphraseProc, (LPARAM)pps);

    /*
     * Try to put this passphrase prompt into the foreground.
     *
     * This will probably not succeed in giving it the actual keyboard
     * focus, because Windows is quite opposed to applications being
     * able to suddenly steal the focus on their own initiative.
     *
     * That makes sense in a lot of situations, as a defensive
     * measure. If you were about to type a password or other secret
     * data into the window you already had focused, and some
     * malicious app stole the focus, it might manage to trick you
     * into typing your secrets into _it_ instead.
     *
     * In this case it's possible to regard the same defensive measure
     * as counterproductive, because the effect if we _do_ steal focus
     * is that you type something into our passphrase prompt that
     * isn't the passphrase, and we fail to decrypt the key, and no
     * harm is done. Whereas the effect of the user wrongly _assuming_
     * the new passphrase prompt has the focus is much worse: now you
     * type your highly secret passphrase into some other window you
     * didn't mean to trust with that information - such as the
     * agent-forwarded PuTTY in which you just ran an ssh command,
     * which the _whole point_ was to avoid telling your passphrase to!
     *
     * On the other hand, I'm sure _every_ application author can come
     * up with an argument for why they think _they_ should be allowed
     * to steal the focus. Probably most of them include the claim
     * that no harm is done if their application receives data
     * intended for something else, and of course that's not always
     * true!
     *
     * In any case, I don't know of anything I can do about it, or
     * anything I _should_ do about it if I could. If anyone thinks
     * they can improve on all this, patches are welcome.
     */
    pageant_force_foreground(nonmodal_passphrase_hwnd);  /* KiTTY: beat fg lock */

    return true;
}

static bool wm_copydata_ask_passphrase(
    PageantClient *pc, PageantClientDialogId *dlgid, const char *comment)
{
    return ask_passphrase_common(dlgid, comment);
}

static const PageantClientVtable wmcpc_vtable = {
    .log = NULL, /* no logging in this client */
    .got_response = wm_copydata_got_response,
    .ask_passphrase = wm_copydata_ask_passphrase,
};

static char *answer_filemapping_message(const char *mapname)
{
    HANDLE maphandle = INVALID_HANDLE_VALUE;
    void *mapaddr = NULL;
    char *err = NULL;
    size_t mapsize;
    unsigned msglen;

    PSID mapsid = NULL;
    PSID expectedsid = NULL;
    PSID expectedsid_bc = NULL;
    PSECURITY_DESCRIPTOR psd = NULL;

    wmct.length = wmct.body = NULL;

#ifdef DEBUG_IPC
    debug("mapname = \"%s\"\n", mapname);
#endif

    maphandle = OpenFileMapping(FILE_MAP_ALL_ACCESS, false, mapname);
    if (maphandle == NULL || maphandle == INVALID_HANDLE_VALUE) {
        err = dupprintf("OpenFileMapping(\"%s\"): %s",
                        mapname, win_strerror(GetLastError()));
        goto cleanup;
    }

#ifdef DEBUG_IPC
    debug("maphandle = %p\n", maphandle);
#endif

    if (should_have_security()) {
        DWORD retd;

        if ((expectedsid = get_user_sid()) == NULL) {
            err = dupstr("unable to get user SID");
            goto cleanup;
        }

        if ((expectedsid_bc = get_default_sid()) == NULL) {
            err = dupstr("unable to get default SID");
            goto cleanup;
        }

        if ((retd = p_GetSecurityInfo(
                 maphandle, SE_KERNEL_OBJECT, OWNER_SECURITY_INFORMATION,
                 &mapsid, NULL, NULL, NULL, &psd) != ERROR_SUCCESS)) {
            err = dupprintf("unable to get owner of file mapping: "
                            "GetSecurityInfo returned: %s",
                            win_strerror(retd));
            goto cleanup;
        }

#ifdef DEBUG_IPC
        {
            LPTSTR ours, ours2, theirs;
            ConvertSidToStringSid(mapsid, &theirs);
            ConvertSidToStringSid(expectedsid, &ours);
            ConvertSidToStringSid(expectedsid_bc, &ours2);
            debug("got sids:\n  oursnew=%s\n  oursold=%s\n"
                  "  theirs=%s\n", ours, ours2, theirs);
            LocalFree(ours);
            LocalFree(ours2);
            LocalFree(theirs);
        }
#endif

        if (!EqualSid(mapsid, expectedsid) &&
            !EqualSid(mapsid, expectedsid_bc)) {
            err = dupstr("wrong owning SID of file mapping");
            goto cleanup;
        }
    } else {
#ifdef DEBUG_IPC
        debug("security APIs not present\n");
#endif
    }

    mapaddr = MapViewOfFile(maphandle, FILE_MAP_WRITE, 0, 0, 0);
    if (!mapaddr) {
        err = dupprintf("unable to obtain view of file mapping: %s",
                        win_strerror(GetLastError()));
        goto cleanup;
    }

#ifdef DEBUG_IPC
    debug("mapped address = %p\n", mapaddr);
#endif

    {
        MEMORY_BASIC_INFORMATION mbi;
        size_t mbiSize = VirtualQuery(mapaddr, &mbi, sizeof(mbi));
        if (mbiSize == 0) {
            err = dupprintf("unable to query view of file mapping: %s",
                            win_strerror(GetLastError()));
            goto cleanup;
        }
        if (mbiSize < (offsetof(MEMORY_BASIC_INFORMATION, RegionSize) +
                       sizeof(mbi.RegionSize))) {
            err = dupstr("VirtualQuery returned too little data to get "
                         "region size");
            goto cleanup;
        }

        mapsize = mbi.RegionSize;
    }
#ifdef DEBUG_IPC
    debug("region size = %"SIZEu"\n", mapsize);
#endif
    if (mapsize < 5) {
        err = dupstr("mapping smaller than smallest possible request");
        goto cleanup;
    }

    wmct.length = (char *)mapaddr;
    msglen = GET_32BIT_MSB_FIRST(wmct.length);

#ifdef DEBUG_IPC
    debug("msg length=%08x, msg type=%02x\n",
          msglen, (unsigned)((unsigned char *) mapaddr)[4]);
#endif

    wmct.body = wmct.length + 4;
    wmct.bodysize = mapsize - 4;

    if (msglen > wmct.bodysize) {
        /* Incoming length field is too large. Emit a failure response
         * without even trying to handle the request.
         *
         * (We know this must fit, because we checked mapsize >= 5
         * above.) */
        PUT_32BIT_MSB_FIRST(wmct.length, 1);
        *wmct.body = SSH_AGENT_FAILURE;
    } else {
        wmct.bodylen = msglen;
        SetEvent(wmct.ev_msg_ready);
        WaitForSingleObject(wmct.ev_reply_ready, INFINITE);
    }

  cleanup:
    /* expectedsid has the lifetime of the program, so we don't free it */
    sfree(expectedsid_bc);
    if (psd)
        LocalFree(psd);
    if (mapaddr)
        UnmapViewOfFile(mapaddr);
    if (maphandle != NULL && maphandle != INVALID_HANDLE_VALUE)
        CloseHandle(maphandle);
    return err;
}

static void create_keylist_window(void)
{
    if (keylist)
        return;

    keylist = CreateDialog(hinst, MAKEINTRESOURCE(IDD_KEYLIST),
                           NULL, KeyListProc);
    ShowWindow(keylist, SW_SHOWNORMAL);
}

/* ------------------------------------------------------------------ *
 * KiTTY: the kageant additions (Windows OpenSSH client integration,   *
 * load-keys-on-startup, key-use notify/confirm, persistent key offer  *
 * order) live in kitty/kitty_pageant.c. This accessor gives that file *
 * access to the tray window without exporting the static.             *
 * ------------------------------------------------------------------ */
HWND kageant_traywindow(void)
{
    return traywindow;
}

/* KiTTY: is the key list on screen? The held-back nudge stays quiet while it
 * is - the user is already looking at the thing it would point them to. */
int kageant_keylist_open(void)
{
    return keylist != NULL;
}

/*
 * KiTTY: a newer KiTTY++ release, told by an agent that asks no network.
 *
 * kageant holds the private keys, so it has no update check of its own and
 * gets none. kitty.exe and the launcher ask for the latest release and STORE
 * the answer; once a day (and shortly after its start) kageant reads that
 * answer and compares it with its own version (kitty_update_state.c). A newer
 * one is announced once per release in a notice, stays in the tray tip, and
 * adds a menu entry - and "install" starts the kitty.exe beside us with
 * -update, which opens the suite's updater. No kitty.exe there: the notice and
 * the tip line, nothing to click. "Check for updates" off: none of it.
 */
#define IDM_UPDATE               0x0120
#define TID_UPDATE_LOOK          8
#define KAGEANT_WM_UPDATE_CLICK  (WM_APP + 13)
#define KAGEANT_UPDATE_FIRST_MS  10000u                        /* after the start */
#define KITTY_TEST_KAGEANT_UPDATE_LOOK_MS   (24u * 60u * 60u * 1000u)     /* then once a day */
static char kageant_update_latest[64];       /* "" = nothing newer is known */
static char kageant_update_announced[64];    /* the release the notice last named */
static int kageant_update_beta;

/* the suite's main program beside us - kitty.exe in a release, putty.exe in a
 * dev build. A malloc'd path, or NULL. */
static char *find_kitty_exe(void)
{
    char b[2048], *r, *p, *q;
    static const char *const names[] = { "kitty.exe", "putty.exe" };
    DWORD n = GetModuleFileNameA(NULL, b, sizeof(b) - 32);
    if (!n || n >= sizeof(b) - 32)
        return NULL;
    r = b;
    p = strrchr(b, '\\'); if (p && p >= r) r = p + 1;
    q = strrchr(b, ':');  if (q && q >= r) r = q + 1;
    for (size_t i = 0; i < lenof(names); i++) {
        strcpy(r, names[i]);
        if (GetFileAttributesA(b) != INVALID_FILE_ATTRIBUTES)
            return dupstr(b);
    }
    return NULL;
}

void kageant_refresh_tray_tip(void);

static void kageant_update_menu(bool have_kitty)
{
    char item[160];
    if (!systray_menu)
        return;
    /* one entry at the top, with its separator: rebuilt rather than edited */
    if (GetMenuState(systray_menu, IDM_UPDATE, MF_BYCOMMAND) != (UINT)-1) {
        DeleteMenu(systray_menu, 1, MF_BYPOSITION);          /* its separator */
        DeleteMenu(systray_menu, IDM_UPDATE, MF_BYCOMMAND);
    }
    if (!kageant_update_latest[0] || !have_kitty)
        return;
    snprintf(item, sizeof(item), KT_KA_MENU_UPDATE_FMT, kageant_update_latest,
             kageant_update_beta ? KT_UPD_BETA_SUFFIX : "");
    InsertMenu(systray_menu, 0, MF_BYPOSITION | MF_SEPARATOR, 0, NULL);
    InsertMenu(systray_menu, 0, MF_BYPOSITION | MF_STRING | MF_ENABLED,
               IDM_UPDATE, item);
}

static void kageant_update_look(void)
{
    char latest[64] = "", *kitty;
    int beta = 0;
    bool newer = kitty_update_state_enabled() &&
                 kitty_update_state_newer(latest, sizeof(latest), &beta);

    if (!newer)
        latest[0] = '\0';
    if (!strcmp(latest, kageant_update_latest) && beta == kageant_update_beta)
        return;                              /* nothing changed since the last look */
    strcpy(kageant_update_latest, latest);
    kageant_update_beta = beta;

    kitty = find_kitty_exe();
    kageant_update_menu(kitty != NULL);
    kageant_refresh_tray_tip();
    if (latest[0] && strcmp(latest, kageant_update_announced)) {
        char text[200];
        strcpy(kageant_update_announced, latest);
        snprintf(text, sizeof(text),
                 kitty ? KT_KA_NOTICE_UPDATE_TEXT_FMT : KT_KA_NOTICE_UPDATE_NOKITTY_FMT,
                 latest, beta ? KT_UPD_BETA_SUFFIX : "");
        kitty_notice_show(KT_KA_NOTICE_UPDATE, text, KAGEANT_NOTICE_INFO,
                          kageant_notice_seconds(15),
                          kitty ? traywindow : NULL,
                          kitty ? KAGEANT_WM_UPDATE_CLICK : 0);
    }
    sfree(kitty);
}

/* "install": the kitty.exe beside us runs the updater. The same gate as the
 * key generator's - our publisher's signature and our exact version, with the
 * same overridable warning, default No. */
static void kageant_update_run(HWND hwnd)
{
    char *kitty = find_kitty_exe();
    int go = 1;
    if (!kitty) {
        /* it returned without a word */
        MessageBox(hwnd, KT_KA_UPDATER_NO_KITTY, KT_CAP_KA_ERROR, MB_ICONERROR | MB_OK);
        return;
    }
    if (!kitty_verify_sibling(kitty)) {
        int r = MessageBox(hwnd, KT_KA_UPDATER_UNVERIFIED_Q,
                           KT_CAP_KA_UPDATER_UNVERIFIED,
                           MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
        go = (r == IDYES);
    }
    if (go && (INT_PTR)ShellExecute(hwnd, NULL, kitty, "-update", NULL, SW_SHOWNORMAL) <= 32)
        kageant_start_failed(hwnd, kitty);
    sfree(kitty);
}

/*
 * KiTTY: re-compose the tray tooltip.
 *
 * The tooltip carries the state that is ALWAYS true, which is what answers
 * "why did my login stop working?" hours after a balloon came and went. So a
 * key being held back has to appear here, and has to disappear again when it
 * is resolved - hence NIM_MODIFY rather than composing it once at startup.
 */
void kageant_refresh_tray_tip(void)
{
    NOTIFYICONDATA tnid;
    char *tip;
    int held;

    if (!traywindow)
        return;

    memset(&tnid, 0, sizeof(tnid));
    tnid.cbSize = sizeof(tnid);
    tnid.hWnd = traywindow;
    tnid.uID = 1;
    tnid.uFlags = NIF_TIP;

    tip = kitty_title_compose_sep(
        kageant_ini_status()
            ? KT_KA_TIP_INI
            : KT_KA_TIP,
        "\r\n", kitty_inifile_portable(), restricted_acl(), false);

    /*
     * The existing lines - kitty.ini mode, portable, restricted ACL - all stay:
     * this ADDS a line, it does not replace the state that was already there.
     *
     * It goes SECOND, straight after the name, rather than at the end. szTip is
     * 128 characters, and a portable + restricted + kitty.ini install already
     * spends most of them, so a line appended last is the one Windows cuts off.
     * Of everything in here, "a key is not loaded" is the line someone is
     * actually looking for.
     */
    /* KiTTY: when the in-memory protection is not working, the tip carries
     * that permanently - the startup notice comes and goes, and this is the
     * condition a user should be able to re-check any time. Composed into
     * the SAME second-line slot as the mismatch line (both can be present;
     * the mismatch stays first, it is the actionable one). */
    /* KiTTY: a newer release, for as long as it is one. Merged in FIRST, so
     * every line below - each more urgent than an update - lands above it. */
    if (kageant_update_latest[0]) {
        const char *rest = strstr(tip, "\r\n");
        char merged[256];
        snprintf(merged, sizeof(merged), KT_KA_TIP_UPDATE_FMT,
                 rest ? (int)(rest - tip) : (int)strlen(tip), tip,
                 kageant_update_latest, rest ? rest : "");
        sfree(tip);
        tip = dupstr(merged);
    }
    if (!kitty_protkey_available()) {
        const char *rest = strstr(tip, "\r\n");
        char merged[256];
        snprintf(merged, sizeof(merged), KT_KA_TIP_UNPROTECTED_FMT,
                 rest ? (int)(rest - tip) : (int)strlen(tip), tip,
                 rest ? rest : "");
        sfree(tip);
        tip = dupstr(merged);
    }
    /* KiTTY: an enforced idle re-encrypt is a hard policy - visible here
     * like the other ones, so a greyed field in key details has its answer. */
    if (kageant_autoenc_mode() == 2) {
        const char *rest = strstr(tip, "\r\n");
        char merged[256], t[24];
        kageant_autoenc_format(kageant_autoenc_seconds(), t, sizeof(t));
        snprintf(merged, sizeof(merged), KT_KA_TIP_AUTOENC_FMT,
                 rest ? (int)(rest - tip) : (int)strlen(tip), tip, t,
                 rest ? rest : "");
        sfree(tip);
        tip = dupstr(merged);
    }
    /* KiTTY: the agent lock - merged after the policy lines so it lands
     * above them: while it lasts, no key is offered at all. */
    if (pageant_lock_flags()) {
        const char *rest = strstr(tip, "\r\n");
        char merged[256];
        snprintf(merged, sizeof(merged), KT_KA_TIP_LOCKED_FMT,
                 rest ? (int)(rest - tip) : (int)strlen(tip), tip,
                 rest ? rest : "");
        sfree(tip);
        tip = dupstr(merged);
    }
    /* KiTTY: keys refused as "unverified" - merged before the mismatch line
     * so the mismatch one, when both are there, lands above it. */
    {
        int unv = kageant_unverified_count();
        if (unv > 0) {
            char line[64], merged[256];
            const char *rest = strstr(tip, "\r\n");
            snprintf(line, sizeof(line),
                     unv == 1 ? KT_KA_TIP_UNVERIFIED_ONE
                              : KT_KA_TIP_UNVERIFIED_MANY_FMT,
                     unv);
            snprintf(merged, sizeof(merged), "%.*s\r\n%s%s",
                     rest ? (int)(rest - tip) : (int)strlen(tip), tip,
                     line, rest ? rest : "");
            sfree(tip);
            tip = dupstr(merged);
        }
    }
    held = kageant_mismatch_count();
    if (held > 0) {
        char line[64];
        const char *rest = strstr(tip, "\r\n");
        snprintf(line, sizeof(line),
                 held == 1 ? KT_KA_TIP_MISMATCH_ONE
                           : KT_KA_TIP_MISMATCH_MANY_FMT,
                 held);
        snprintf(tnid.szTip, sizeof(tnid.szTip), "%.*s\r\n%s%s",
                 rest ? (int)(rest - tip) : (int)strlen(tip), tip,
                 line, rest ? rest : "");
    } else {
        strncpy(tnid.szTip, tip, sizeof(tnid.szTip) - 1);
        tnid.szTip[sizeof(tnid.szTip) - 1] = '\0';
    }
    sfree(tip);

    Shell_NotifyIcon(NIM_MODIFY, &tnid);
}

/*
 * KiTTY: the agent lock's tray side. The lock state changed (pageant.h
 * kageant_lock_changed_hook): the tray tip and the key list follow.
 */
static void kageant_lock_changed(void)
{
    kageant_refresh_tray_tip();
    if (keylist)
        keylist_set_title(keylist);
    keylist_update();
}

/* "Action when Windows is locked": the Windows session notifications, for
 * the tray window. wtsapi32 is loaded at run time - a static import of a DLL
 * an old Windows lacks stops the program in the loader. */
#ifndef WM_WTSSESSION_CHANGE
#define WM_WTSSESSION_CHANGE 0x02B1
#endif
#define KAGEANT_WTS_CONSOLE_DISCONNECT 0x2
#define KAGEANT_WTS_REMOTE_DISCONNECT  0x4
#define KAGEANT_WTS_SESSION_LOCK       0x7
#define KAGEANT_WTS_SESSION_UNLOCK     0x8
static HMODULE kageant_wtsapi = NULL;
static void kageant_wts_register(HWND hwnd, bool on)
{
    typedef BOOL (WINAPI *pfn_reg)(HWND, DWORD);
    typedef BOOL (WINAPI *pfn_unreg)(HWND);
    if (!kageant_wtsapi)
        kageant_wtsapi = load_system32_dll("wtsapi32.dll");
    if (!kageant_wtsapi)
        return;
    if (on) {
        pfn_reg reg = (pfn_reg)GetProcAddress(kageant_wtsapi,
                                              "WTSRegisterSessionNotification");
        if (reg)
            reg(hwnd, 0 /* NOTIFY_FOR_THIS_SESSION */);
    } else {
        pfn_unreg unreg = (pfn_unreg)GetProcAddress(kageant_wtsapi,
                                                    "WTSUnRegisterSessionNotification");
        if (unreg)
            unreg(hwnd);
    }
}

static LRESULT CALLBACK TrayWndProc(HWND hwnd, UINT message,
                                    WPARAM wParam, LPARAM lParam)
{
    static bool menuinprogress;
    static UINT msgTaskbarCreated = 0;
    /* KiTTY: cursor position captured at the single left click, used
     * when the delayed menu timer fires */
    static POINT trayclickpos;
    /* KiTTY: a double click arrives as down/up/dblclk/up - swallow the
     * trailing button-up so it doesn't re-arm the single-click timer */
    static bool trayignoreup;

    /* KiTTY: the Appearance setting was stored, by kageant or by another
     * KiTTY++ program (kitty_theme_announce_change). This hidden window is
     * the one that is always there, so the tray menu's app mode is re-read
     * here, from this copy's store; the dialogs re-read in the dialog hook.
     * The tray glyph is not the setting's business: it follows the
     * taskbar's colour, which only the system switch changes. */
    if (kitty_theme_is_change_message(message)) {
        kitty_theme_app_mode(kitty_theme_pref_get());
        kitty_theme_follow_store();   /* the dialogs kageant has open */
        return 0;
    }

    switch (message) {
      case WM_SETTINGCHANGE:
        /* The taskbar switched colour: the glyph on it must follow. */
        if (kitty_theme_is_system_switch(hwnd, lParam))
            kageant_tray_retheme(hwnd);
        break;
      case WM_CREATE:
        msgTaskbarCreated = RegisterWindowMessage(_T("TaskbarCreated"));
        kageant_wts_register(hwnd, true);   /* KiTTY: session lock events */
        break;
      case WM_WTSSESSION_CHANGE:
        /* KiTTY: Action when Windows is locked. A locked session and a
         * disconnected remote desktop both mean nobody is at this desktop.
         * Only the UNLOCK releases the lock - a reconnect is announced
         * before anyone has authenticated on a remote desktop without NLA;
         * if an unlock never comes, the tray's Unlock agent clears it. */
        if (wParam == KAGEANT_WTS_SESSION_LOCK ||
            wParam == KAGEANT_WTS_REMOTE_DISCONNECT ||
            wParam == KAGEANT_WTS_CONSOLE_DISCONNECT)
            kageant_winlock_session(1);
        else if (wParam == KAGEANT_WTS_SESSION_UNLOCK)
            kageant_winlock_session(0);
        break;
      default:
        if (message==msgTaskbarCreated) {
            /*
             * Explorer has been restarted, so the tray icon will
             * have been lost.
             */
            AddTrayIcon(hwnd);
            kageant_refresh_tray_tip();   /* explorer restarted: state too */
        }
        break;

      case WM_SYSTRAY:
        /* KiTTY: no tray menu during the decryption of a key file added
         * (kitty/kitty_kageant_decrypt.c) */
        if (kageant_decrypt_loading()) {
            if (lParam == WM_LBUTTONUP || lParam == WM_RBUTTONUP)
                MessageBeep(MB_OK);
            break;
        }
        if (lParam == WM_RBUTTONUP) {
            POINT cursorpos;
            GetCursorPos(&cursorpos);
            PostMessage(hwnd, WM_SYSTRAY2, cursorpos.x, cursorpos.y);
        } else if (lParam == WM_LBUTTONUP) {
            /* KiTTY: a plain left click opens the tray menu too, but
             * delayed by the double-click time: the menu pops up
             * bottom-right-aligned at the cursor, so opening it on the
             * first click of a double click would put the second click
             * on the bottom menu item. */
            if (trayignoreup) {
                trayignoreup = false;
            } else {
                GetCursorPos(&trayclickpos);
                SetTimer(hwnd, TID_TRAYCLICK, GetDoubleClickTime(), NULL);
            }
        } else if (lParam == WM_LBUTTONDBLCLK) {
            /* Run the default menu item. */
            UINT menuitem = GetMenuDefaultItem(systray_menu, false, 0);
            /* KiTTY: cancel the pending single-click menu and swallow
             * the button-up that follows the double click */
            KillTimer(hwnd, TID_TRAYCLICK);
            trayignoreup = true;
            if (menuitem != -1)
                PostMessage(hwnd, WM_COMMAND, menuitem, 0);
        } else if (lParam == NIN_BALLOONUSERCLICK) {
            /* KiTTY: clicking a balloon - "N keys not loaded", "key used" -
             * opens the window that answers it, instead of doing nothing. */
            PostMessage(hwnd, WM_COMMAND, IDM_VIEWKEYS, 0);
        }
        break;
      case KAGEANT_WM_UPDATE_CLICK:
        /* KiTTY: the update notice was clicked */
        kageant_update_run(hwnd);
        break;
      case KAGEANT_WM_HELLO_UNLOCK: {
        /* KiTTY: answer a deferred-decryption prompt through Windows Hello
         * (posted from ask_passphrase_common). Exactly one of success /
         * refused / the typed dialog must follow, or the core's request
         * queue stays blocked. */
        PageantClientDialogId *dlgid = (PageantClientDialogId *)lParam;
        char *path = hello_pending_path, *comment = hello_pending_comment;
        char *pass = NULL, *owners = NULL;
        int r;
        hello_pending_path = NULL;
        hello_pending_comment = NULL;
        r = path ? kageant_hello_unlock_door(path, &pass, &owners)
                 : KAGEANT_HELLO_ERROR;
        kitty_audit("hello-unlock", "path", path ? path : "", "result",
                    r == KAGEANT_HELLO_OK ?
                        (kitty_hello_last_was_cached() ? "hello-cached"
                                                       : "hello") :
                    r == KAGEANT_HELLO_DENIED ? "denied" :
                    r == KAGEANT_HELLO_NODOOR ? "no-door-here" : "failed",
                    "detail", kitty_hello_last_detail(), (const char *)NULL);
        if (r == KAGEANT_HELLO_OK && !kitty_hello_last_was_cached() &&
            traywindow && kageant_hello_ttl() > 0)
            SetTimer(traywindow, TID_HELLO_CACHE,
                     (kageant_hello_ttl() + 2) * 1000, NULL);
        if (r == KAGEANT_HELLO_OK) {
            pageant_passphrase_request_success(dlgid, ptrlen_from_asciz(pass));
            burnstr(pass);
        } else {
            /* DENIED (cancelled/refused Hello) and NODOOR/ERROR all end at
             * the typed prompt: recovery passphrase or printed secret. */
            if (r == KAGEANT_HELLO_NODOOR && traywindow) {
                char *msg = dupprintf(
                    KT_KA_HELLO_ELSEWHERE_USE_FMT,
                    path, owners ? owners : KT_KA_UNKNOWN_OWNER);
                kitty_notice_show(KT_KA_NOTICE_HELLO_ELSEWHERE,
                                  msg, KAGEANT_NOTICE_WARN,
                                  kageant_notice_seconds(12), traywindow, 0);
                sfree(msg);
            }
            {
                char *c2 = dupprintf(
                    r == KAGEANT_HELLO_DENIED ?
                    KT_KA_HELLO_CANCELLED_USE_FMT :
                    KT_KA_HELLO_RECOVERY_USE_FMT,
                    comment ? comment : "");
                if (!ask_passphrase_dialog(dlgid, c2))
                    pageant_passphrase_request_refused(dlgid);
                sfree(c2);
            }
        }
        /* A later request for the same key gets its Hello round again.
         * The decryption in a worker: the mark stays until its end
         * (kageant_decrypt_done), a wrong passphrase opens the typed
         * prompt. */
        if (!kageant_decrypt_busy())
            hello_tried_dlgid = NULL;
        sfree(path);
        sfree(comment);
        sfree(owners);
        break;
      }
      case KAGEANT_WM_NOTICE_OSSH:
        /* KiTTY: the OpenSSH pipe notice - the service box */
        kageant_ossh_box(hwnd);
        break;
      case KAGEANT_WM_OSSH_DONE:
        kageant_ossh_done((DWORD)wParam);
        break;
      case KAGEANT_WM_NOTICE_SECURITY:
        /* KiTTY: the window-messages notice - the settings on the
         * Security page, where its checkbox is */
        keysettings_open_page = 1;
        PostMessage(hwnd, WM_COMMAND, IDM_SETTINGS, 0);
        break;
      case KAGEANT_WM_NOTICE_FORWARD:
        /* KiTTY: the forwarding-target notice - the Forwarding page, where
         * the refused holder can be trusted */
        if (keysettings_dlg) {
            SendDlgItemMessage(keysettings_dlg, IDC_SET_TABS, TCM_SETCURSEL,
                               KEYSETTINGS_PAGE_FORWARDING, 0);
            keysettings_show_page(keysettings_dlg,
                                  KEYSETTINGS_PAGE_FORWARDING);
            InvalidateRect(keysettings_dlg, NULL, TRUE);
            SetForegroundWindow(keysettings_dlg);
            break;
        }
        keysettings_open_page = KEYSETTINGS_PAGE_FORWARDING;
        PostMessage(hwnd, WM_COMMAND, IDM_SETTINGS, 0);
        break;
      case KAGEANT_WM_NOTICE_CLIENTS:
        /* KiTTY: the pipe-client notice - the Clients page, where the
         * refused program can be trusted */
        if (keysettings_dlg) {
            SendDlgItemMessage(keysettings_dlg, IDC_SET_TABS, TCM_SETCURSEL,
                               KEYSETTINGS_PAGE_CLIENTS, 0);
            keysettings_show_page(keysettings_dlg, KEYSETTINGS_PAGE_CLIENTS);
            InvalidateRect(keysettings_dlg, NULL, TRUE);
            SetForegroundWindow(keysettings_dlg);
            break;
        }
        keysettings_open_page = KEYSETTINGS_PAGE_CLIENTS;
        PostMessage(hwnd, WM_COMMAND, IDM_SETTINGS, 0);
        break;
      case KAGEANT_WM_NOTICE_CLICK:
        /* KiTTY: a kageant notice window was clicked - open View Keys, the
         * window that answers "which keys?" for both the key-used and the
         * startup-keys-missing notices. Also lift any confirm-suppress latch
         * (a no-op when not suppressed), so clicking the "confirmations
         * blocked" notice resumes even when the key list is already open. */
        kageant_confirm_resume();
        PostMessage(hwnd, WM_COMMAND, IDM_VIEWKEYS, 0);
        break;
      case WM_DEVICECHANGE:
        /*
         * KiTTY: keys on removable media.
         *
         * A key on a USB stick or a network share is absent at login and
         * present later. Windows tells us when that changes, so there is no
         * polling and no "retry on every agent request": DBT_DEVICEARRIVAL is
         * the moment to try the startup keys that were not there, and
         * DBT_DEVICEREMOVECOMPLETE the moment their media has gone.
         *
         * Both halves are opt-out/opt-in through [Agent] retrykeys and
         * unloadonremove, and both are no-ops unless a startup key is actually
         * on media that comes and goes.
         */
        if (wParam == DBT_DEVICEARRIVAL) {
            /*
             * Which letter(s) arrived, when the broadcast says. A volume
             * arrival carries a DEV_BROADCAST_VOLUME whose dbcv_unitmask
             * names the letters (bit 0 = A:) - `subst` sends one too, with
             * DBTF_NET set. Retry mode (c) tries the pending keys' stored
             * paths on exactly those letters; an arrival with no volume
             * mask (mask 0) probes nothing beyond the stored paths.
             */
            unsigned long mask = 0;
            DEV_BROADCAST_HDR *hdr = (DEV_BROADCAST_HDR *)lParam;
            if (hdr && hdr->dbch_devicetype == DBT_DEVTYP_VOLUME)
                mask = ((DEV_BROADCAST_VOLUME *)hdr)->dbcv_unitmask;
            kageant_retry_pending_keys(mask);
        } else if (wParam == DBT_DEVICEREMOVECOMPLETE)
            kageant_media_gone();
        if (wParam == DBT_DEVICEARRIVAL || wParam == DBT_DEVICEREMOVECOMPLETE)
            keylist_update();          /* the View Keys window, if it is open */
        break;
      case WM_POWERBROADCAST:
        /* KiTTY: back from sleep - the certificates' validity again, the
         * daily check counted from now */
        if (wParam == PBT_APMRESUMEAUTOMATIC ||
            wParam == PBT_APMRESUMESUSPEND) {
            SetTimer(hwnd, TID_CERT_DAILY, 24 * 3600 * 1000, NULL);
            kageant_cert_check_soon();
        }
        break;
      case WM_TIMER:
        /* KiTTY: the certificates' validity (kageant_cert_check) */
        if (wParam == TID_CERT_NOTE) {
            KillTimer(hwnd, TID_CERT_NOTE);
            kageant_certnote_next();
            break;
        }
        if (wParam == TID_CERT_CHECK || wParam == TID_CERT_DAILY) {
            if (wParam == TID_CERT_CHECK)
                KillTimer(hwnd, TID_CERT_CHECK);
            kageant_cert_check();
            break;
        }
        /* KiTTY: no double click arrived - deliver the left-click menu */
        if (wParam == TID_TRAYCLICK) {
            KillTimer(hwnd, TID_TRAYCLICK);
            if (!kageant_decrypt_loading())   /* KiTTY: as WM_SYSTRAY */
                PostMessage(hwnd, WM_SYSTRAY2, trayclickpos.x,
                            trayclickpos.y);
        }
        /*
         * KiTTY: backstop for the passphrase cache.
         *
         * Passphrases typed while adding keys are kept in plain memory so that
         * adding several keys at once only asks once, and are scrubbed when the
         * add finishes (see the pageant_forget_passphrases() calls). "When the
         * add finishes" is doing a lot of work there: an add left half-done -
         * the file dialog still open, a passphrase prompt abandoned - never
         * finishes, and the typed passphrases stay until kageant exits.
         *
         * So the add also arms this, and it scrubs them regardless. The default
         * is a minute, which is far longer than any add that is actually being
         * attended to.
         */
        if (wParam == TID_PASSPHRASE_CACHE) {
            KillTimer(hwnd, TID_PASSPHRASE_CACHE);
            pageant_forget_passphrases();
        }
        /* KiTTY: look at the stored update answer - shortly after the start,
         * then once a day. A TEST BUILD takes the interval in ms from
         * KITTY_TEST_KAGEANT_UPDATE_LOOK_MS so a harness need not wait a day. */
        if (wParam == TID_UPDATE_LOOK) {
            UINT again = KITTY_TEST_KAGEANT_UPDATE_LOOK_MS;
#ifdef KITTY_TEST_BUILD_LABEL
            { const char *ms = getenv("KITTY_TEST_KAGEANT_UPDATE_LOOK_MS");
              if (ms && atoi(ms) >= 1000) again = (UINT)atoi(ms); }
#endif
            SetTimer(hwnd, TID_UPDATE_LOOK, again, NULL);
            kageant_update_look();
        }
        /* KiTTY: the Hello KEK cache expires lazily on use; this timer is
         * the hygiene half - the KEK must not sit in memory past its TTL
         * just because nothing asked again. */
        if (wParam == TID_HELLO_CACHE) {
            KillTimer(hwnd, TID_HELLO_CACHE);
            kitty_hello_cache_wipe();
        }
        /* KiTTY: the agent log's head anchor and the summary of repeats,
         * when they are due */
        if (wParam == TID_AUDIT_CHAIN)
            kitty_audit_chain_tick();
        /* KiTTY: remove any ssh-add -t keys whose lifetime has run out. */
        if (wParam == TID_KEY_LIFETIME) {
            int changed = kageant_expire_due_keys();
            changed += kageant_idle_tick();    /* re-encrypt idle keys */
            if (changed)
                keylist_update();          /* refresh the window if it is open */
            else
                keylist_tick_lifetimes();  /* live countdown column */
            kageant_tick_sync();           /* nothing left to time: stop */
        }
        break;
      case WM_SYSTRAY2:
        if (!menuinprogress && !kageant_decrypt_loading()) {
            menuinprogress = true;
            update_sessions();
            /* KiTTY: the menu is built once at startup, but the ini-backed
             * settings can change behind our back (kitty.ini edits, store
             * switches between registry and ini mode) - re-sync the
             * checkmarks with the live store every time the menu opens. */
            CheckMenuItem(systray_menu, IDM_NOTIFY_KEYUSE, MF_BYCOMMAND |
                          (kageant_notify_get() ? MF_CHECKED : MF_UNCHECKED));
            CheckMenuItem(systray_menu, IDM_CONFIRM_KEYUSE, MF_BYCOMMAND |
                          (kageant_confirm_get() ? MF_CHECKED : MF_UNCHECKED));
            CheckMenuItem(systray_menu, IDM_LOAD_ON_STARTUP, MF_BYCOMMAND |
                          (kageant_autostart_active() ? MF_CHECKED : MF_UNCHECKED));
            CheckMenuItem(systray_menu, IDM_OPENSSH_INTEGRATION, MF_BYCOMMAND |
                          (kageant_openssh_get() ? MF_CHECKED : MF_UNCHECKED));
            EnableMenuItem(systray_menu, IDM_RESUME_CONFIRM, MF_BYCOMMAND |
                           (kageant_confirm_suppressed() ? MF_ENABLED
                                                         : MF_GRAYED));
            /* KiTTY: a setting a policy key holds: its item greyed */
            CheckMenuItem(systray_menu, IDM_LOAD_KEYS, MF_BYCOMMAND |
                          (kageant_startup_get() ? MF_CHECKED : MF_UNCHECKED));
            EnableMenuItem(systray_menu, IDM_NOTIFY_KEYUSE, MF_BYCOMMAND |
                           (ka_policy_holds("NotifyOnKeyUse") ? MF_GRAYED : MF_ENABLED));
            EnableMenuItem(systray_menu, IDM_CONFIRM_KEYUSE, MF_BYCOMMAND |
                           (ka_policy_holds("ConfirmKeyUse") ? MF_GRAYED : MF_ENABLED));
            EnableMenuItem(systray_menu, IDM_LOAD_KEYS, MF_BYCOMMAND |
                           (ka_policy_holds("LoadKeysOnStartup") ? MF_GRAYED : MF_ENABLED));
            /* KiTTY: Lock agent / Unlock agent, after the state. A Windows
             * lock still set here means its unlock was never announced (a
             * remote desktop reconnect can do that): Unlock clears it too. */
            ModifyMenu(systray_menu, IDM_AGENTLOCK, MF_BYCOMMAND | MF_STRING,
                       IDM_AGENTLOCK,
                       pageant_lock_flags() ? KT_KA_MENU_UNLOCK : KT_KA_MENU_LOCK);
            /* KiTTY: the menu's colours come from the process-wide app mode,
             * set at start. The theme can change in the configuration box
             * while kageant runs for days (the key list follows it on its
             * next activation), so it is read again before every menu, as
             * the launcher does; nothing happens while it is unchanged. */
            kitty_theme_app_mode(kitty_theme_pref_get());
            SetForegroundWindow(hwnd);
            TrackPopupMenu(systray_menu,
                           TPM_RIGHTALIGN | TPM_BOTTOMALIGN |
                           TPM_RIGHTBUTTON,
                           wParam, lParam, 0, hwnd, NULL);
            menuinprogress = false;
        }
        break;
      case WM_COMMAND:
      case WM_SYSCOMMAND: {
        unsigned command = wParam & ~0xF; /* low 4 bits reserved to Windows */
        switch (command) {
          case IDM_PUTTY: {
            /* KiTTY: "Quick Connect" - the configuration box on Default
             * Settings in quick-connect mode (-quickconnect), not on
             * whatever session was used last. */
            TCHAR cmdline[48];
            if (!kageant_kitty_launch_allowed(hwnd))
                break;
            cmdline[0] = '\0';
            /* the switch form: the "&R" prefix is only read directly before
             * the end of the line, '@' or '&' */
            if (restrict_putty_acl)
                strcat(cmdline, "-restrict-acl ");
            strcat(cmdline, "-quickconnect");

            if ((INT_PTR)ShellExecute(hwnd, NULL, putty_path, cmdline,
                                      _T(""), SW_SHOW) <= 32)
                kageant_start_failed(NULL, putty_path);
            break;
          }
          case IDM_CLOSE:
            if (modal_passphrase_hwnd)
                SendMessage(modal_passphrase_hwnd, WM_CLOSE, 0, 0);
            SendMessage(hwnd, WM_CLOSE, 0, 0);
            break;
          case IDM_VIEWKEYS:
            create_keylist_window();
            /*
             * Sometimes the window comes up minimised / hidden for
             * no obvious reason. Prevent this. This also brings it
             * to the front if it's already present (the user
             * selected View Keys because they wanted to _see_ the
             * thing).
             */
            SetForegroundWindow(keylist);
            SetWindowPos(keylist, HWND_TOP, 0, 0, 0, 0,
                         SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
            break;
          case IDM_ADDKEY:
          case IDM_ADDKEY_ENCRYPTED:
            if (modal_passphrase_hwnd) {
                MessageBeep(MB_ICONERROR);
                SetForegroundWindow(modal_passphrase_hwnd);
                break;
            }
            prompt_add_keyfile(command == IDM_ADDKEY_ENCRYPTED);
            break;
          case IDM_REMOVE_ALL:
            kageant_rules_kept_held();     /* KiTTY: the hint, counted first */
            pageant_delete_all();
            kageant_audit_use("remove-all", NULL, NULL, "done", "gui", 0);
            {
                char *kept = kageant_rules_kept_take();
                kageant_rules_hint_notice(KT_KA_NOTICE_RULES_KEPT, kept);
                sfree(kept);
            }
            keylist_update();
            break;
          case IDM_REENCRYPT_ALL:
            pageant_reencrypt_all();
            kageant_audit_use("reencrypt-all", NULL, NULL, "done", "gui", 0);
            keylist_update();
            break;
          case IDM_AGENTLOCK:
            /* KiTTY: the tray's lock - no passphrase. Unlock clears every
             * lock: a program's (ssh-add -x), because whoever sits at the
             * console could restart the agent anyway, and a Windows lock whose
             * unlock was never announced - the menu is open, so the session
             * is unlocked - including its re-encrypted keys' prompts. */
            if (pageant_lock_flags()) {
                pageant_lock_set(PAGEANT_LOCK_PROGRAM, false);
                pageant_lock_set(PAGEANT_LOCK_TRAY, false);
                kageant_audit_use("unlock", NULL, NULL, "done", "tray", 0);
                if (pageant_lock_flags() & PAGEANT_LOCK_WINDOWS)
                    kageant_winlock_session(0);
            } else {
                pageant_lock_set(PAGEANT_LOCK_TRAY, true);
                kageant_audit_use("lock", NULL, NULL, "done", "tray", 0);
            }
            break;
          case IDM_ABOUT:
            if (!aboutbox) {
                aboutbox = CreateDialog(hinst, MAKEINTRESOURCE(IDD_ABOUT),
                                        NULL, AboutProc);
                ShowWindow(aboutbox, SW_SHOWNORMAL);
                /*
                 * Sometimes the window comes up minimised / hidden
                 * for no obvious reason. Prevent this.
                 */
                SetForegroundWindow(aboutbox);
                SetWindowPos(aboutbox, HWND_TOP, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
            }
            break;
          case IDM_UPDATE:
            /* KiTTY: "Update available ... install" - kitty.exe runs it */
            kageant_update_run(hwnd);
            break;
          case IDM_SETTINGS:
            /* KiTTY: the [Agent] settings dialog, straight from the tray.
             * Modal, no owner window here - auxpos anchors to the foreground
             * window / notification area. */
            DialogBox(hinst, MAKEINTRESOURCE(IDD_KEYSETTINGS), NULL,
                      KeySettingsProc);
            break;
          case IDM_AUDITLOG:
            /* KiTTY: the audit-log viewer - MODELESS, like the key list. */
            if (auditview && IsWindow(auditview)) {
                SetForegroundWindow(auditview);
            } else {
                auditview = CreateDialog(hinst,
                                         MAKEINTRESOURCE(IDD_AUDITVIEW),
                                         NULL, AuditViewProc);
                if (auditview)
                    ShowWindow(auditview, SW_SHOW);
            }
            break;
          case IDM_HELP:
            launch_help(hwnd, WINHELP_CTX_pageant_general);
            break;
          case IDM_OPENSSH_INTEGRATION: {
            /* KiTTY: toggle Windows OpenSSH integration. The click is the
             * consent; we only ever touch our own managed block. */
            int on = !kageant_openssh_get();
            if (on && !should_have_security()) {
                MessageBox(NULL, KT_KA_OPENSSH_NO_PIPE,
                           KT_CAP_KAGEANT, MB_ICONERROR | MB_OK);
                break;
            }
            {
                /* the switch flips only once the files are written: a failure
                 * leaves both the setting and ~/.ssh/config as they were */
                char oerr[1024];
                int bak = 0;
                if (!kageant_openssh_apply(on, &bak, oerr, sizeof(oerr))) {
                    char *msg = dupprintf(on ? KT_KA_OPENSSH_ON_FAILED_FMT
                                             : KT_KA_OPENSSH_OFF_FAILED_FMT, oerr);
                    MessageBox(NULL, msg, KT_CAP_KA_ERROR, MB_ICONERROR | MB_OK);
                    sfree(msg);
                    break;
                }
                kageant_openssh_set(on);
                kageant_setting_failure_box(NULL);
                CheckMenuItem(systray_menu, IDM_OPENSSH_INTEGRATION,
                              MF_BYCOMMAND | (on ? MF_CHECKED : MF_UNCHECKED));
                if (on) {
                    char *cfg = kageant_ssh_path("config");
                    const char *c = cfg ? cfg : "~/.ssh/config";
                    char *msg = bak ? dupprintf(KT_KA_OPENSSH_REGISTERED_FMT, c, c)
                                    : dupprintf(KT_KA_OPENSSH_REGISTERED_NEW_FMT, c);
                    if (!kageant_readknownhosts_get()) {
                        /* a pattern destination matches through the names
                         * stored for a host key, never through a name a
                         * client sends: ssh.exe stores its host keys in
                         * known_hosts only */
                        char *m2 = dupcat(msg, KT_KA_OPENSSH_KH_HINT);
                        sfree(msg);
                        msg = m2;
                    }
                    MessageBox(NULL, msg, KT_CAP_KAGEANT, MB_ICONINFORMATION | MB_OK);
                    sfree(msg); sfree(cfg);
                }
            }
            break;
          }
          case IDM_LOAD_ON_STARTUP: {
            /* KiTTY: toggle load-keys-on-startup. Enabling snapshots the
             * currently-loaded keys and installs an autostart Run entry. */
            /* Base the toggle on the real autostart artifact, not just the
             * saved flag, so a hand-deleted shortcut re-syncs correctly. */
            int on = !kageant_autostart_active();
            int portable = !kitty_inifile_registry_authoritative();

            /* Pre-flight: when enabling, if another agent is already set to
             * start at login, ASK before adding ours - do not silently create
             * a second autostart and the race that comes with it. Default No. */
            if (on) {
                char *cdesc = kageant_autostart_conflict();
                if (cdesc) {
                    char *w = dupprintf(KT_KA_AUTOSTART_CONFLICT_FMT, cdesc);
                    int r = MessageBox(NULL, w, KT_CAP_KA_AUTOSTART_CONFLICT,
                                       MB_ICONWARNING | MB_YESNO | MB_DEFBUTTON2);
                    sfree(w);
                    sfree(cdesc);
                    if (r != IDYES)
                        break;              /* aborted: nothing changed */
                }
            }

            /* Autostart at login: a registry-free Startup-folder shortcut in
             * portable mode, the HKCU ...\Run entry otherwise. Either way it is
             * machine-local (an absolute path) and does not travel, but that is
             * what unattended/fixed installs want; disabling removes it. */
            /* the tick and the "added" box only when the entry really
             * changed - both followed regardless before */
            if (!kageant_set_autostart(on) || kageant_autostart_active() != on) {
                char *msg = dupprintf(on ? KT_KA_AUTOSTART_ON_FAILED_FMT
                                         : KT_KA_AUTOSTART_OFF_FAILED_FMT,
                                      kitty_win_reason((int)GetLastError()));
                MessageBox(NULL, msg, KT_CAP_KA_ERROR, MB_ICONERROR | MB_OK);
                sfree(msg);
                CheckMenuItem(systray_menu, IDM_LOAD_ON_STARTUP,
                              MF_BYCOMMAND | (kageant_autostart_active() ? MF_CHECKED : MF_UNCHECKED));
                break;
            }
            CheckMenuItem(systray_menu, IDM_LOAD_ON_STARTUP,
                          MF_BYCOMMAND | (on ? MF_CHECKED : MF_UNCHECKED));
            if (on) {
                char *msg = portable ? dupprintf(
                    KT_KA_AUTOSTART_PORTABLE_FMT,
                    kageant_nloaded())
                  : dupprintf(
                    KT_KA_AUTOSTART_REGISTRY_FMT,
                    kageant_nloaded(), KAGEANT_RUN_NAME);
                MessageBox(NULL, msg, KT_CAP_KAGEANT, MB_ICONINFORMATION | MB_OK);
                sfree(msg);
            }
            break;
          }
          case IDM_LOAD_KEYS: {
            /* KiTTY: remember the loaded keys and re-add them next start. Only
             * the flag and the snapshot - starting kageant itself is the other
             * item. Key FILE PATHS are stored, never passphrases or key
             * material, and they come back encrypted (deferred). */
            int on = !kageant_startup_get();
            if (ka_policy_holds("LoadKeysOnStartup"))
                break;                       /* greyed: the policy's value */
            if (!kageant_startup_set(on)) {
                kageant_setting_failure_box(NULL);
                break;
            }
            /* Snapshot the current key set - but ONLY if there is one. Turning
             * this on means "remember what I have loaded"; with nothing loaded
             * it must not mean "forget what you remembered". Disable, restart
             * (so nothing is re-added), re-enable, and an empty snapshot used
             * to overwrite the stored list. Removing keys still empties it -
             * that path snapshots after an explicit removal. */
            if (on && kageant_nloaded() > 0)
                kageant_save_startup_keys();
            CheckMenuItem(systray_menu, IDM_LOAD_KEYS,
                          MF_BYCOMMAND | (on ? MF_CHECKED : MF_UNCHECKED));
            break;
          }
          case IDM_NOTIFY_KEYUSE: {
            /* KiTTY: toggle the "a key was used to authenticate" tray balloon. */
            int on = !kageant_notify_get();
            if (ka_policy_holds("NotifyOnKeyUse"))
                break;                       /* greyed: the policy's value */
            if (!kageant_notify_set(on)) {
                kageant_setting_failure_box(NULL);
                break;
            }
            CheckMenuItem(systray_menu, IDM_NOTIFY_KEYUSE,
                          MF_BYCOMMAND | (on ? MF_CHECKED : MF_UNCHECKED));
            break;
          }
          case IDM_CONFIRM_KEYUSE: {
            /* KiTTY: toggle the confirm-before-every-key-use prompt. */
            int on = !kageant_confirm_get();
            if (ka_policy_holds("ConfirmKeyUse"))
                break;                       /* greyed: the policy's value */
            if (!kageant_confirm_set(on)) {
                kageant_setting_failure_box(NULL);
                break;
            }
            CheckMenuItem(systray_menu, IDM_CONFIRM_KEYUSE,
                          MF_BYCOMMAND | (on ? MF_CHECKED : MF_UNCHECKED));
            keylist_sync_confirm_radios();   /* an open key list, too */
            break;
          }
          case IDM_RESUME_CONFIRM:
            /* KiTTY: lift the confirm-suppress latch from the tray, reachable
             * whether or not the key list is open. */
            kageant_confirm_resume();
            break;
          default: {
            if (command >= IDM_SESSIONS_BASE && command <= IDM_SESSIONS_MAX) {
                /* KiTTY: the session's identity from the menu's table - the
                 * item shows only its name, the folder path is the menu.
                 * kitty.exe resolves "@Linux\web\srv01" as -load does. */
                int k = (int)((command - IDM_SESSIONS_BASE) / 16);
                char *param;
                if (k >= kageant_sess_nids || !kageant_sess_ids[k])
                    break;
                if (!kageant_kitty_launch_allowed(hwnd))
                    break;
                param = dupcat(restrict_putty_acl ? "&R" : "", "@",
                               kageant_sess_ids[k]);
                if ((INT_PTR)ShellExecute(hwnd, NULL, putty_path, param,
                                          _T(""), SW_SHOW) <= 32)
                    kageant_start_failed(NULL, putty_path);
                sfree(param);
            }
            break;
          }
        }
        break;
      }
      case WM_NETEVENT:
      case WM_DONE_WITH_SOCKET:
        winselgui_response(message, wParam, lParam);
        return 0;
      case WM_DESTROY:
        quit_help(hwnd);
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProc(hwnd, message, wParam, lParam);
}

static LRESULT CALLBACK wm_copydata_WndProc(HWND hwnd, UINT message,
                                            WPARAM wParam, LPARAM lParam)
{
    switch (message) {
      case WM_COPYDATA: {
        COPYDATASTRUCT *cds;
        char *mapname, *err;

        cds = (COPYDATASTRUCT *) lParam;
        if (cds->dwData != AGENT_COPYDATA_ID)
            return 0;              /* not our message, mate */
        mapname = (char *) cds->lpData;
        if (!mapname || cds->cbData == 0)
            return 0;              /* KiTTY: reject empty/NULL before indexing */
        if (mapname[cds->cbData - 1] != '\0')
            return 0;              /* failure to be ASCIZ! */
        err = answer_filemapping_message(mapname);
        if (err) {
#ifdef DEBUG_IPC
            debug("IPC failed: %s\n", err);
#endif
            sfree(err);
            return 0;
        }
        return 1;
      }
      case WM_DESTROY:
        /* KiTTY: [Agent] leavepageantwindow turned on: the window closes
         * (kageant_ipcwindow_apply), its thread ends with it */
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProc(hwnd, message, wParam, lParam);
}

/* KiTTY: the Pageant window while its thread runs, else NULL. Set and
 * cleared by that thread, read by kageant_ipcwindow_apply. */
static HWND volatile ipc_hwnd = NULL;

static DWORD WINAPI wm_copydata_threadfunc(void *param)
{
    HINSTANCE inst = *(HINSTANCE *)param;

    HWND ipchwnd = CreateWindow(IPCCLASSNAME, IPCWINTITLE,
                                WS_OVERLAPPEDWINDOW | WS_VSCROLL,
                                CW_USEDEFAULT, CW_USEDEFAULT,
                                100, 100, NULL, NULL, inst, NULL);
    ShowWindow(ipchwnd, SW_HIDE);
    ipc_hwnd = ipchwnd;

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0) == 1) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    ipc_hwnd = NULL;
    return 0;
}

/* KiTTY: the Pageant window started: its class, the client the core serves
 * window-message requests through and its events once, then the thread. */
static HINSTANCE ipc_inst;
static bool ipc_class_done = false, ipc_client_done = false;

static void kageant_ipcwindow_start(void)
{
    if (!ipc_class_done) {
        WNDCLASS wndclass;
        memset(&wndclass, 0, sizeof(wndclass));
        wndclass.lpfnWndProc = wm_copydata_WndProc;
        wndclass.hInstance = ipc_inst;
        wndclass.lpszClassName = IPCCLASSNAME;
        RegisterClass(&wndclass);
        ipc_class_done = true;
    }
    if (!ipc_client_done) {
        wmcpc.vt = &wmcpc_vtable;
        wmcpc.suppress_logging = true;
        pageant_register_client(&wmcpc);
        wmct.ev_msg_ready = CreateEvent(NULL, false, false, NULL);
        wmct.ev_reply_ready = CreateEvent(NULL, false, false, NULL);
        add_handle_wait(wmct.ev_msg_ready, wm_copydata_got_msg, NULL);
        ipc_client_done = true;
    }
    DWORD wm_copydata_threadid;
    HANDLE hThread = CreateThread(NULL, 0, wm_copydata_threadfunc,
                                  &ipc_inst, 0, &wm_copydata_threadid);
    if (hThread)
        CloseHandle(hThread); /* we don't need the thread handle */
}

/* KiTTY: [Agent] leavepageantwindow counts on Windows Vista and later only:
 * Windows XP cannot read a pipe's server, so our clients judge the window's
 * owner there (as kageant's start does beside another program's window). */
static bool kageant_leavewindow_on(void)
{
    return GetProcAddress(GetModuleHandleA("kernel32.dll"),
                          "GetNamedPipeServerProcessId") &&
        kageant_leavewindow_get();
}

/* KiTTY: the setting live, after the settings' OK. On: the window closes, a
 * program started later takes it (KeeAgent looks for it once, when KeePass
 * loads it). Off: kageant creates it again, unless another program holds it
 * by then - that program named in a notice, as at kageant's start. */
static void kageant_ipcwindow_apply(void)
{
    if (kageant_leavewindow_on()) {
        HWND h = ipc_hwnd;
        if (h)
            PostMessage(h, WM_CLOSE, 0, 0);
        return;
    }
    if (ipc_hwnd)
        return;
    HWND fw = FindWindow(IPCCLASSNAME, IPCWINTITLE);
    if (fw) {
        DWORD pid = 0;
        GetWindowThreadProcessId(fw, &pid);
        if (pid == GetCurrentProcessId())
            return;                /* ours, its thread still starting */
        kageant_foreign_pid = pid;
        sfree(kageant_foreign_path);
        kageant_foreign_path = kageant_foreign_path_dup(pid);
        kageant_foreign_record("started-beside");
        char *text = kageant_foreign_text(KT_KA_FOREIGN_BESIDE_FMT);
        kitty_notice_show(KT_KA_FOREIGN_TITLE, text, KAGEANT_NOTICE_WARN,
                          kageant_notice_seconds(15), traywindow, 0);
        sfree(text);
        return;
    }
    kageant_foreign_pid = 0;
    sfree(kageant_foreign_path);
    kageant_foreign_path = NULL;
    kageant_ipcwindow_start();
}

/*
 * Fork and Exec the command in cmdline. [DBW]
 */
void spawn_cmd(const char *cmdline, const char *args, int show)
{
    if (ShellExecute(NULL, _T("open"), cmdline,
                     args, NULL, show) <= (HINSTANCE) 32) {
        char *msg;
        msg = dupprintf("Failed to run \"%s\": %s", cmdline,
                        win_strerror(GetLastError()));
        MessageBox(NULL, msg, APPNAME,MB_ICONEXCLAMATION | MB_OK);
        sfree(msg);
    }
}

void noise_ultralight(NoiseSourceId id, unsigned long data)
{
    /* Pageant doesn't use random numbers, so we ignore this */
}

void cleanup_exit(int code)
{
    shutdown_help();
    exit(code);
}

static bool winpgnt_listener_ask_passphrase(
    PageantListenerClient *plc, PageantClientDialogId *dlgid,
    const char *comment)
{
    return ask_passphrase_common(dlgid, comment);
}

struct winpgnt_client {
    PageantListenerClient plc;
};
static const PageantListenerClientVtable winpgnt_vtable = {
    .log = NULL, /* no logging */
    .ask_passphrase = winpgnt_listener_ask_passphrase,
};

static struct winpgnt_client wpc[1];

/* KiTTY: [Agent] opensshpipe - a second listener on the Windows OpenSSH
 * agent's pipe, for ssh.exe, ssh-add and KeePassXC's "Use OpenSSH": the same
 * keys, rules and agent log as kageant's own pipe, made by the same code
 * (first instance, the user-only access list). Opened and closed live. Held
 * by another program (the Windows service, Bitwarden, gpg-agent): kageant
 * serves its own pipe only and shows who holds it. */
#define KAGEANT_OPENSSH_PIPE "\\\\.\\pipe\\openssh-ssh-agent"
static struct pageant_listen_state *opensshpipe_pl = NULL;

static void kageant_opensshpipe_apply(void);
static void kageant_pipe_record(const char *pipe, const char *state,
                                const char *program)
{
    kitty_audit("agent-pipe", "pipe", pipe, "program", program ? program : "",
                "state", state, (const char *)NULL);
}
static void kageant_opensshpipe_record(const char *state, const char *program)
{
    kageant_pipe_record(KAGEANT_OPENSSH_PIPE, state, program);
}

/* The program serving the pipe now: its path, or NULL (a service or another
 * user's process this one cannot open). */
static char *kageant_pipe_holder_dup(const char *pipe);
static char *kageant_opensshpipe_holder_dup(void)
{
    return kageant_pipe_holder_dup(KAGEANT_OPENSSH_PIPE);
}

/* ---- the Windows OpenSSH agent service: its state. The box that stops
 * and disables it or turns it back on (elevated, the user's consent through
 * UAC), or shows the commands to run oneself. Reached from the "held" notice
 * and from Settings > Agent. The shared boxes (kitty/kitty_dlgbox.c). */
#define KAGEANT_OSSH_SERVICE "ssh-agent"
enum { OSSH_ABSENT, OSSH_RUNNING, OSSH_STOPPED };
static int kageant_ossh_state(DWORD *start)
{
    SC_HANDLE scm, svc;
    SERVICE_STATUS st;
    int state = OSSH_ABSENT;
    *start = 0;
    scm = OpenSCManagerA(NULL, NULL, SC_MANAGER_CONNECT);
    if (!scm)
        return OSSH_ABSENT;
    svc = OpenServiceA(scm, KAGEANT_OSSH_SERVICE,
                       SERVICE_QUERY_STATUS | SERVICE_QUERY_CONFIG);
    if (svc) {
        DWORD need = 0;
        QUERY_SERVICE_CONFIGA *cfg;
        state = (QueryServiceStatus(svc, &st) &&
                 st.dwCurrentState != SERVICE_STOPPED) ? OSSH_RUNNING : OSSH_STOPPED;
        QueryServiceConfigA(svc, NULL, 0, &need);
        if (need && (cfg = (QUERY_SERVICE_CONFIGA *)snewn(need, char)) != NULL) {
            if (QueryServiceConfigA(svc, cfg, need, &need))
                *start = cfg->dwStartType;
            sfree(cfg);
        }
        CloseServiceHandle(svc);
    }
    CloseServiceHandle(scm);
    return state;
}

static int kageant_ossh_action;   /* 1 stop (and disable), 2 back on */

static void kageant_ossh_copy(const char *cmds)
{
    size_t n = strlen(cmds) + 1;
    HGLOBAL g;
    if (!OpenClipboard(traywindow))
        return;
    EmptyClipboard();
    g = GlobalAlloc(GMEM_MOVEABLE, n);
    if (g) {
        memcpy(GlobalLock(g), cmds, n);
        GlobalUnlock(g);
        if (!SetClipboardData(CF_TEXT, g))
            GlobalFree(g);
    }
    CloseClipboard();
    kitty_notice_show(KT_KA_OSSH_TITLE, KT_KA_OSSH_COPIED, KAGEANT_NOTICE_INFO,
                      kageant_notice_seconds(8), traywindow, 0);
}

struct kageant_ossh_wait { HANDLE proc; };
static DWORD WINAPI kageant_ossh_wait_thread(void *arg)
{
    struct kageant_ossh_wait *w = (struct kageant_ossh_wait *)arg;
    DWORD code = 1;
    WaitForSingleObject(w->proc, 120000);
    if (!GetExitCodeProcess(w->proc, &code) || code == STILL_ACTIVE)
        code = 1;
    CloseHandle(w->proc);
    sfree(w);
    PostMessage(traywindow, KAGEANT_WM_OSSH_DONE, (WPARAM)code, 0);
    return 0;
}

/* Run the commands in an elevated PowerShell, no window: Windows requests
 * the administrator's consent. Declined: nothing happens. */
static void kageant_ossh_run_elevated(const char *cmds)
{
    char *one = dupstr(cmds), *p, *args;
    for (p = one; *p; p++)      /* one command line: the lines joined with ';' */
        if (*p == '\r') *p = ' ';
        else if (*p == '\n') *p = ';';
    args = dupprintf("-NoProfile -ExecutionPolicy Bypass -Command \"%s\"", one);
    sfree(one);
    SHELLEXECUTEINFOA sei;
    memset(&sei, 0, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.hwnd = traywindow;
    sei.lpVerb = "runas";
    sei.lpFile = "powershell.exe";
    sei.lpParameters = args;
    sei.nShow = SW_HIDE;
    if (ShellExecuteExA(&sei) && sei.hProcess) {
        struct kageant_ossh_wait *w = snew(struct kageant_ossh_wait);
        HANDLE t;
        w->proc = sei.hProcess;
        t = CreateThread(NULL, 0, kageant_ossh_wait_thread, w, 0, NULL);
        if (t) CloseHandle(t);
        else { CloseHandle(sei.hProcess); sfree(w); }
    }
    sfree(args);
}

static char *kageant_ossh_cmds = NULL;   /* the commands of the open box */

static void kageant_ossh_box_done(int answer, void *ctx)
{
    (void)ctx;
    if (answer == 1 && kageant_ossh_cmds) {
        if (kageant_ossh_action == 2 && opensshpipe_pl) {
            /* the service needs the pipe: kageant lets it go first */
            kageant_opensshpipe_set(0);
            kageant_opensshpipe_apply();
        }
        kageant_ossh_run_elevated(kageant_ossh_cmds);
    } else if (answer == 2 && kageant_ossh_cmds) {
        kageant_ossh_copy(kageant_ossh_cmds);
    }
    sfree(kageant_ossh_cmds);
    kageant_ossh_cmds = NULL;
}

static const char *kageant_ossh_start_word(DWORD start)
{
    return start == SERVICE_AUTO_START ? KT_KA_OSSH_START_AUTO :
           start == SERVICE_DEMAND_START ? KT_KA_OSSH_START_MANUAL :
           start == SERVICE_DISABLED ? KT_KA_OSSH_START_DISABLED : KT_KA_OSSH_START_OTHER;
}

/* The box: the service's state and the action that fits it. */
static void kageant_ossh_box(HWND owner)
{
    DWORD start;
    int state = kageant_ossh_state(&start);
    char *text, *q;
    const char *pipe;
    char *holder = NULL;
    if (opensshpipe_pl)
        pipe = KT_KA_OSSH_PIPE_KAGEANT;
    else if ((holder = kageant_opensshpipe_holder_dup()) != NULL)
        pipe = holder;
    else
        pipe = state == OSSH_RUNNING ? KT_KA_OSSH_PIPE_SERVICE : KT_KA_OSSH_PIPE_FREE;
    sfree(kageant_ossh_cmds);
    kageant_ossh_cmds = NULL;
    if (state == OSSH_ABSENT) {
        text = dupprintf(KT_KA_OSSH_ABSENT_FMT, pipe);
        kitty_info_modeless(owner, KT_KA_OSSH_TITLE, text, NULL, NULL);
        sfree(text);
        sfree(holder);
        return;
    }
    if (state == OSSH_RUNNING || start == SERVICE_AUTO_START ||
        (start == SERVICE_DEMAND_START && kageant_autostart_active())) {
        int disable = kageant_autostart_active() || start == SERVICE_AUTO_START;
        kageant_ossh_action = 1;
        if (disable && (start == SERVICE_AUTO_START || start == SERVICE_DEMAND_START))
            kageant_opensshservice_start_set(start == SERVICE_AUTO_START ? 2 : 3);
        kageant_ossh_cmds = dupstr(disable ?
            "Stop-Service ssh-agent\r\nSet-Service ssh-agent -StartupType Disabled" :
            "Stop-Service ssh-agent");
        q = disable ? KT_KA_OSSH_Q_DISABLE : KT_KA_OSSH_Q_STOP;
    } else {
        int back = kageant_opensshservice_start_get();
        kageant_ossh_action = 2;
        kageant_ossh_cmds = dupprintf(
            "Set-Service ssh-agent -StartupType %s\r\nStart-Service ssh-agent",
            back == 2 ? "Automatic" : "Manual");
        q = KT_KA_OSSH_Q_BACK;
    }
    text = dupprintf(KT_KA_OSSH_STATE_FMT, state == OSSH_RUNNING ?
                     KT_KA_OSSH_RUNNING : KT_KA_OSSH_STOPPED,
                     kageant_ossh_start_word(start), pipe, q);
    if (!kitty_confirm_modeless3(owner, KT_KA_OSSH_TITLE, text, kageant_ossh_cmds,
                                 KT_KA_OSSH_B_RUN, KT_KA_OSSH_B_COPY, KT_KA_OSSH_B_CLOSE,
                                 kageant_ossh_box_done, NULL)) {
        sfree(kageant_ossh_cmds);
        kageant_ossh_cmds = NULL;
    }
    sfree(text);
    sfree(holder);
}

/* The elevated commands ended: what changed. The pipe is taken again. */
static void kageant_ossh_done(DWORD code)
{
    DWORD start;
    int state = kageant_ossh_state(&start);
    char *text = NULL;
    int failed;
    if (kageant_ossh_action == 1) {
        if (state == OSSH_STOPPED) {
            int i;
            kageant_opensshpipe_record("service-off", NULL);
            if (!kageant_opensshpipe_get())
                kageant_opensshpipe_set(1);
            /* the stopped service's pipe outlives it for a moment (its
             * instances still closing): the listener tried again for 5 s,
             * quietly, before a "held" is reported */
            for (i = 0; i < 25 && !opensshpipe_pl; i++) {
                if (kageant_opensshpipe_try_open())
                    break;
                Sleep(200);
            }
            kageant_opensshpipe_apply();
            if (opensshpipe_pl)
                text = dupstr(KT_KA_OSSH_DONE_OPENED);
        }
    } else if (kageant_ossh_action == 2 && state == OSSH_RUNNING) {
        kageant_opensshpipe_record("service-on", NULL);
        text = dupstr(KT_KA_OSSH_DONE_ON);
    }
    failed = (text == NULL);
    if (!text)
        text = dupprintf(KT_KA_OSSH_DONE_FAILED_FMT, (unsigned long)code,
                         state == OSSH_RUNNING ? KT_KA_OSSH_RUNNING : KT_KA_OSSH_STOPPED,
                         kageant_ossh_start_word(start));
    kitty_notice_show(KT_KA_OSSH_TITLE, text,
                      failed ? KAGEANT_NOTICE_WARN : KAGEANT_NOTICE_INFO,
                      kageant_notice_seconds(15), traywindow, 0);
    sfree(text);
}

static void kageant_opensshpipe_held(void)
{
    char *path = kageant_opensshpipe_holder_dup();
    char *text;
    const char *base;
    if (path && (base = strrchr(path, '\\')) != NULL &&
        !stricmp(base + 1, "ssh-agent.exe")) {
        /* the Windows service: with "Start at login" on it must also stay
         * off at the next boot, or it takes the pipe before kageant */
        text = dupstr(kageant_autostart_active() ?
                      KT_KA_OSSHPIPE_SERVICE_DISABLE : KT_KA_OSSHPIPE_SERVICE_STOP);
    } else if (path) {
        base = strrchr(path, '\\');
        text = dupprintf(KT_KA_OSSHPIPE_HELD_FMT, base ? base + 1 : path, path,
                         base ? base + 1 : path);
    } else {
        text = dupstr(KT_KA_OSSHPIPE_HELD_UNKNOWN);
    }
    kageant_opensshpipe_record("held", path);
    if (traywindow)
        kitty_notice_show(KT_KA_OSSHPIPE_TITLE, text, KAGEANT_NOTICE_WARN,
                          kageant_notice_seconds(20), traywindow,
                          KAGEANT_WM_NOTICE_OSSH);
    sfree(text);
    sfree(path);
}

/* ---- [Agent] extrapipe and setsshauthsock --------------------------------- */
static struct pageant_listen_state *extrapipe_pl = NULL;
static char *extrapipe_path = NULL;   /* \\.\pipe\<name> while served */

/* The server of a pipe now: its path, or NULL (none, a service, another
 * user). */
static char *kageant_pipe_holder_dup(const char *pipe)
{
    HANDLE h = CreateFileA(pipe, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, 0, NULL);
    ULONG pid = 0;
    char *path = NULL;
    if (h == INVALID_HANDLE_VALUE)
        return NULL;
    if (GetNamedPipeServerProcessId(h, &pid) && pid)
        path = kageant_foreign_path_dup(pid);
    CloseHandle(h);
    return path;
}

/* SSH_AUTH_SOCK of the Windows user (HKCU\Environment): set to the extra
 * pipe while kageant serves it and the setting is on, removed again when
 * not - only ever the value kageant wrote itself (sshauthsockvalue). A value
 * someone else set stays, with a notice. Windows is told (WM_SETTINGCHANGE
 * "Environment"): programs started afterwards see it. */
static void kageant_sshauthsock_apply(void)
{
    char *cur = NULL, *raw;
    char *mine = kageant_sshauthsock_value_dup();
    const char *want = (kageant_setsshauthsock_get() && extrapipe_path) ? extrapipe_path : NULL;
    int changed = 0;
    if (!kitty_winkey_exists(HKEY_CURRENT_USER, "Environment", 0)) {
        sfree(mine);
        return;
    }
    /* the value in full (kitty_winkeys.c) */
    raw = kitty_winkey_str_dup(HKEY_CURRENT_USER, "Environment", "SSH_AUTH_SOCK", 0, NULL);
    cur = dupstr(raw ? raw : "");
    free(raw);
    if (want) {
        if (!stricmp(cur, want)) {
            /* already so */
        } else if (!cur[0] || (mine && *mine && !stricmp(cur, mine))) {
            if (kitty_winkey_set_str(HKEY_CURRENT_USER, "Environment",
                                     "SSH_AUTH_SOCK", 0, want)) {
                kageant_sshauthsock_value_set(want);
                kageant_pipe_record(want, "sshauthsock-set", NULL);
                changed = 1;
            }
        } else {
            char *text = dupprintf(KT_KA_SSHAUTHSOCK_KEPT_FMT, cur, want);
            kageant_pipe_record(want, "sshauthsock-kept", NULL);
            if (traywindow)
                kitty_notice_show(KT_KA_SSHAUTHSOCK_TITLE, text, KAGEANT_NOTICE_WARN,
                                  kageant_notice_seconds(20), traywindow, 0);
            sfree(text);
        }
    } else if (mine && *mine && cur[0] && !stricmp(cur, mine)) {
        if (kitty_winkey_delete_value(HKEY_CURRENT_USER, "Environment",
                                      "SSH_AUTH_SOCK", 0)) {
            kageant_pipe_record(mine, "sshauthsock-removed", NULL);
            kageant_sshauthsock_value_set("");
            changed = 1;
        }
    }
    sfree(mine);
    sfree(cur);
    if (changed) {
        DWORD_PTR r;
        SendMessageTimeoutA(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM)"Environment",
                            SMTO_ABORTIFHUNG, 2000, &r);
    }
}

static void kageant_extrapipe_apply(void)
{
    char *name = kageant_extrapipe_dup();
    char *want = (name && *name && kageant_extrapipe_valid(name)) ?
                 dupprintf("\\\\.\\pipe\\%s", name) : NULL;
    sfree(name);
    if (extrapipe_pl && (!want || stricmp(want, extrapipe_path))) {
        pageant_listener_free(extrapipe_pl);
        extrapipe_pl = NULL;
        kageant_pipe_record(extrapipe_path, "closed", NULL);
        sfree(extrapipe_path);
        extrapipe_path = NULL;
    }
    if (want && !extrapipe_pl) {
        Plug *pl_plug;
        struct pageant_listen_state *pl = pageant_listener_new(&pl_plug, &wpc->plc);
        Socket *sock = new_named_pipe_listener_threaded(want, pl_plug);
        if (sk_socket_error(sock)) {
            char *path = kageant_pipe_holder_dup(want);
            char *text = path ? dupprintf(KT_KA_EXTRAPIPE_HELD_FMT, path, want)
                              : dupprintf(KT_KA_EXTRAPIPE_HELD_UNKNOWN_FMT, want);
            sk_close(sock);
            pageant_listener_free(pl);
            kageant_pipe_record(want, "held", path);
            if (traywindow)
                kitty_notice_show(KT_KA_EXTRAPIPE_TITLE, text, KAGEANT_NOTICE_WARN,
                                  kageant_notice_seconds(20), traywindow, 0);
            sfree(text);
            sfree(path);
        } else {
            pageant_listener_got_socket(pl, sock);
            extrapipe_pl = pl;
            extrapipe_path = want;
            want = NULL;
            kageant_pipe_record(extrapipe_path, "opened", NULL);
        }
    }
    sfree(want);
    kageant_sshauthsock_apply();
}

/*
 * KiTTY: "Pipe clients" (kageant_accept_hook, pageant.h). Under "KiTTY++
 * programs and trusted programs only" a new connection on any listener -
 * kageant's pipe, the OpenSSH pipe, the extra pipe, the -unix socket - is
 * served when its program is ours (kitty_program_is_ours) or matches an
 * entry with the role client; anything else is closed before a request,
 * also a program whose pid or file cannot be read (Windows XP gives no
 * client pid: every client there). Requests by window messages have their
 * own setting (allowwmcopydata). The program's reading is cached by path,
 * file time and size: a signature check per connection would hold up the
 * agent. The entries are read on every connection, so a new one counts at
 * once. At most KAC_CACHE programs, each allocated at its first connection,
 * the oldest replaced first.
 */
#define KAC_CACHE 32
struct kac_cached {
    char *path;
    FILETIME written;
    DWORD size_hi, size_lo;
    int ours;                     /* kitty_program_is_ours */
    int idok;                     /* id read */
    struct kitty_program_id id;   /* its SHA-256 filled on demand, kept */
};
static struct kac_cached *kac_cache[KAC_CACHE];
static int kac_cache_n, kac_cache_next;

/* Test builds, KITTY_TEST_KAC_TRACE=<file>: one line per new entry */
static void kac_trace_new(const char *path)
{
#ifdef KITTY_TEST_BUILD_LABEL
    const char *tp = getenv("KITTY_TEST_KAC_TRACE");
    FILE *fp;
    if (tp && *tp && (fp = fopen(tp, "a")) != NULL) {
        fprintf(fp, "kac new %s\n", path);
        fclose(fp);
    }
#else
    (void)path;
#endif
}
static const void *kac_unix_pl;   /* the -unix listener, and its path */
static const char *kac_unix_path;

static struct kac_cached *kac_lookup(const char *path)
{
    WIN32_FILE_ATTRIBUTE_DATA fa;
    struct kac_cached *c;
    int i;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fa))
        return NULL;
    for (i = 0; i < kac_cache_n; i++) {
        c = kac_cache[i];
        if (!stricmp(c->path, path) &&
            !CompareFileTime(&c->written, &fa.ftLastWriteTime) &&
            c->size_hi == fa.nFileSizeHigh && c->size_lo == fa.nFileSizeLow)
            return c;
    }
    if (kac_cache_n < KAC_CACHE) {
        c = snew(struct kac_cached);
        kac_cache[kac_cache_n++] = c;
    } else {
        /* full: the oldest entry replaced */
        c = kac_cache[kac_cache_next];
        kac_cache_next = (kac_cache_next + 1) % KAC_CACHE;
        sfree(c->path);
    }
    memset(c, 0, sizeof(*c));
    kac_trace_new(path);
    c->path = dupstr(path);
    c->written = fa.ftLastWriteTime;
    c->size_hi = fa.nFileSizeHigh;
    c->size_lo = fa.nFileSizeLow;
    c->ours = kitty_program_is_ours(path);
    if (!c->ours)
        c->idok = kitty_program_identify(path, 0, &c->id);
    return c;
}

static char *kac_signer_text(const struct kac_cached *c)
{
    if (!c || !c->idok)
        return dupstr("");
    switch (c->id.reading) {
      case KG_SIG_OTHER:    return dupstr(c->id.signer);
      case KG_SIG_MODIFIED: return dupstr(KT_KAC_SIGNER_MODIFIED);
      case KG_SIG_CANNOT:   return dupstr(KT_KAC_SIGNER_CANNOT);
      default:              return dupstr(KT_KAC_SIGNER_NONE);
    }
}

/* A refusal: a row of the refused list, newest first. The record (event
 * 163) and the notice only for a program not in the list yet: a client
 * that retries is one row, one record, one notice per run. */
static void kac_refuse(unsigned long pid, const void *listener,
                       const char *path, const struct kac_cached *c)
{
    char pidbuf[16], *pipe = NULL;
    const char *pipename;
    int i;
    for (i = 0; i < kac_nrefused; i++) {
        struct kac_refused *r = &kac_refused[i];
        if (path ? (r->path && !stricmp(r->path, path))
                 : (!r->path && r->pid == pid)) {
            struct kac_refused keep = *r;
            keep.when = time(NULL);
            keep.pid = pid;
            memmove(&kac_refused[1], &kac_refused[0], i * sizeof(*r));
            kac_refused[0] = keep;
            if (keysettings_dlg)
                keysettings_clients_fill(keysettings_dlg);
            return;
        }
    }
    if (kac_nrefused == KAC_MAX) {
        kac_nrefused--;
        sfree(kac_refused[kac_nrefused].path);
        sfree(kac_refused[kac_nrefused].signer);
    }
    memmove(&kac_refused[1], &kac_refused[0],
            kac_nrefused * sizeof(kac_refused[0]));
    kac_refused[0].path = path ? dupstr(path) : NULL;
    kac_refused[0].pid = pid;
    kac_refused[0].signer = kac_signer_text(c);
    kac_refused[0].when = time(NULL);
    kac_nrefused++;
    if (keysettings_dlg)
        keysettings_clients_fill(keysettings_dlg);

    if (listener == opensshpipe_pl)
        pipename = KAGEANT_OPENSSH_PIPE;
    else if (listener == extrapipe_pl && extrapipe_path)
        pipename = extrapipe_path;
    else if (listener == kac_unix_pl && kac_unix_path)
        pipename = kac_unix_path;
    else
        pipename = pipe = agent_named_pipe_name();
    snprintf(pidbuf, sizeof(pidbuf), "%lu", pid);
    kitty_audit("pipe-client", "pipe", pipename, "program", path ? path : "",
                "pid", pid ? pidbuf : NULL, "result", "refused",
                "reason", path ? "not-trusted" : "unknown-program",
                (const char *)NULL);
    sfree(pipe);
    if (kageant_notify_get() && traywindow) {
        char *text;
        if (path) {
            const char *base = strrchr(path, '\\');
            text = dupprintf(KT_KA_PIPECLIENT_FMT, base ? base + 1 : path);
        } else {
            text = dupprintf(KT_KA_PIPECLIENT_UNKNOWN_FMT, pid);
        }
        kageant_trace_notice(KT_KA_PIPECLIENT_TITLE, text);
        kitty_notice_show(KT_KA_PIPECLIENT_TITLE, text, KAGEANT_NOTICE_WARN,
                          kageant_notice_seconds(12), traywindow,
                          KAGEANT_WM_NOTICE_CLIENTS);
        sfree(text);
    }
}

/* KiTTY: a forwarding target held by a program not trusted: the notice at
 * each request to it, at most once per target every 60 s (record 164:
 * once per target and program per run, kitty_agentfwd.c). Its click opens
 * the Forwarding page. */
#define KAF_NOTICE_GAP_MS 60000
static void kageant_fwd_refused_notice(const char *target,
                                       const char *program)
{
    static struct { char *target; DWORD tick; } last[16];
    static int nlast;
    const char *base = strrchr(program, '\\');
    char *text;
    DWORD now = GetTickCount();
    int i, slot = -1;
    if (!kageant_notify_get() || !traywindow)
        return;
    for (i = 0; i < nlast; i++)
        if (!strcmp(last[i].target, target)) {
            if (now - last[i].tick < KAF_NOTICE_GAP_MS)
                return;
            slot = i;
            break;
        }
    if (slot < 0) {
        if (nlast < (int)lenof(last)) {
            slot = nlast++;
        } else {                /* full: the oldest entry reused */
            slot = 0;
            for (i = 1; i < nlast; i++)
                if (now - last[i].tick > now - last[slot].tick)
                    slot = i;
            sfree(last[slot].target);
        }
        last[slot].target = dupstr(target);
    }
    last[slot].tick = now;
    text = dupprintf(KT_KA_FWDTARGET_FMT, base ? base + 1 : program,
                     strcmp(target, KAGEANT_FWD_WINDOW) ? target
                                                        : KT_KAF_WINDOW_ROW);
    kageant_trace_notice(KT_KA_FWDTARGET_TITLE, text);
    kitty_notice_show(KT_KA_FWDTARGET_TITLE, text, KAGEANT_NOTICE_WARN,
                      kageant_notice_seconds(12), traywindow,
                      KAGEANT_WM_NOTICE_FORWARD);
    sfree(text);
}

static bool kageant_accept_client(unsigned long pid, const void *listener)
{
    char *path;
    struct kac_cached *c;
    bool ok;
    if (!kageant_pipeclients_get(NULL) || pid == GetCurrentProcessId())
        return true;
    if (!kac_can_judge()) {
        /* Windows XP: "trusted" set, nobody can be judged - every program
         * is served; the record and the notice once per run */
        static bool told;
        if (!told) {
            told = true;
            kitty_audit("pipe-client", "pipe", "", "program", "",
                        "pid", NULL, "result", "served",
                        "reason", "not-on-xp", (const char *)NULL);
            if (kageant_notify_get() && traywindow) {
                kageant_trace_notice(KT_KA_PIPECLIENT_XP_TITLE,
                                     KT_KA_PIPECLIENT_XP);
                kitty_notice_show(KT_KA_PIPECLIENT_XP_TITLE,
                                  KT_KA_PIPECLIENT_XP, KAGEANT_NOTICE_WARN,
                                  kageant_notice_seconds(12), traywindow,
                                  KAGEANT_WM_NOTICE_CLIENTS);
            }
        }
        return true;
    }
    path = pid ? kageant_req_path_dup(pid) : NULL;
    c = path ? kac_lookup(path) : NULL;
    ok = c && (c->ours ||
               (c->idok && kitty_trust_match(&c->id, path,
                                             KITTY_TRUST_ROLE_CLIENT,
                                             NULL, NULL)));
    if (!ok)
        kac_refuse(pid, listener, c ? path : NULL, c);
    sfree(path);
    return ok;
}

/* The listener on the OpenSSH pipe, nothing reported: 1 opened. */
static int kageant_opensshpipe_try_open(void)
{
    Plug *pl_plug;
    struct pageant_listen_state *pl = pageant_listener_new(&pl_plug, &wpc->plc);
    Socket *sock = new_named_pipe_listener_threaded(KAGEANT_OPENSSH_PIPE, pl_plug);
    if (sk_socket_error(sock)) {
        sk_close(sock);
        pageant_listener_free(pl);
        return 0;
    }
    pageant_listener_got_socket(pl, sock);
    opensshpipe_pl = pl;
    kageant_opensshpipe_record("opened", NULL);
    return 1;
}

static void kageant_opensshpipe_apply(void)
{
    int want = kageant_opensshpipe_get();
    kageant_extrapipe_apply();   /* the extra pipe and SSH_AUTH_SOCK alike */
    if (want && !opensshpipe_pl) {
        if (!kageant_opensshpipe_try_open())
            kageant_opensshpipe_held();
    } else if (!want && opensshpipe_pl) {
        pageant_listener_free(opensshpipe_pl);
        opensshpipe_pl = NULL;
        kageant_opensshpipe_record("closed", NULL);
    }
}

HINSTANCE hinst;

/* KiTTY: a command-line report (the help, an error, the result of -d, -D
 * or -h). If the caller has a console (cmd, PowerShell) or a redirected
 * stdout, the text goes there - a GUI-subsystem exe is not attached to a
 * console by default, so it attaches explicitly. Started with no console
 * (the Run box, a shortcut): a message box with caption and icon, or
 * nothing when icon is 0 (a result nobody waits for). true when the text
 * went to the console or the file. */
static bool kageant_cli_report(const char *text, const char *caption,
                               UINT icon)
{
    /* A redirected stdout (`kageant -help > file`, a pipe) is inherited
     * even by a GUI-subsystem exe - and it must be looked at BEFORE any
     * AttachConsole, which would replace the std handles with the
     * console's and send the text to the screen instead of the file. */
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    bool attached = false, opened = false;
    if (h == NULL || h == INVALID_HANDLE_VALUE) {
        /* No redirection. If the caller has a console, print on it. */
        if (kitty_attach_parent_console()) {
            attached = true;
            h = CreateFile("CONOUT$", GENERIC_WRITE, FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, 0, NULL);
            opened = (h != INVALID_HANDLE_VALUE);
        }
    }
    if (h != NULL && h != INVALID_HANDLE_VALUE) {
        DWORD written;
        size_t len = strlen(text);
        if (attached)   /* the shell's prompt is already mid-line */
            WriteFile(h, "\r\n", 2, &written, NULL);
        WriteFile(h, text, (DWORD)len, &written, NULL);
        if (len && text[len - 1] != '\n')
            WriteFile(h, "\r\n", 2, &written, NULL);
        if (opened)
            CloseHandle(h);
        if (attached)
            FreeConsole();
        return true;
    }
    if (attached)
        FreeConsole();

    if (icon)
        MessageBox(NULL, text, caption, icon | MB_OK);
    return false;
}

static NORETURN void opt_error(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char *msg = dupvprintf(fmt, ap);
    va_end(ap);

    kageant_cli_report(msg, KT_CAP_KA_CMDLINE_ERROR, MB_ICONERROR);

    exit(1);
}

/* KiTTY: -help / --help, on the console or in a message box. */
static void show_cmdline_help(void)
{
    kageant_cli_report(KT_KA_CLI_HELP, KT_CAP_KA_CMDLINE, MB_ICONINFORMATION);
}

/* KiTTY: a key -d names - a key file (its public part, no passphrase:
 * PPK, SSH-1, a public key file) or a SHA256 fingerprint as the key list
 * shows it - found among the keys of the running agent. 1 found (*out
 * filled), 0 not held, -1 neither a key file nor a fingerprint (*err set,
 * a new string). */
struct kageant_cli_find {
    const char *fp;                 /* "SHA256:..." looked for, or NULL */
    ptrlen blob;                    /* the file's public blob, or empty */
    struct pageant_pubkey *found;
};

static void kageant_cli_find_cb(void *vctx, char **fingerprints,
                                const char *comment, uint32_t ext_flags,
                                struct pageant_pubkey *key)
{
    struct kageant_cli_find *ctx = (struct kageant_cli_find *)vctx;
    (void)comment;
    (void)ext_flags;
    if (ctx->found)
        return;
    if (ctx->fp) {
        const char *f = fingerprints[SSH_FPTYPE_SHA256];
        const char *s = f ? strstr(f, "SHA256:") : NULL;
        if (!s || strcmp(s, ctx->fp))
            return;
    } else if (!ptrlen_eq_ptrlen(ptrlen_from_strbuf(key->blob), ctx->blob)) {
        return;
    }
    ctx->found = pageant_pubkey_copy(key);
}

static int kageant_cli_find_key(const char *arg, struct pageant_pubkey **out,
                                char **err)
{
    struct kageant_cli_find ctx;
    strbuf *blob = NULL;
    char *retstr = NULL;
    int type;

    *out = NULL;
    *err = NULL;
    memset(&ctx, 0, sizeof(ctx));
    if (!strncmp(arg, "SHA256:", 7)) {
        ctx.fp = arg;
    } else {
        Filename *fn = filename_from_str(arg);
        const char *error = NULL;
        bool ok = false;
        blob = strbuf_new();
        type = key_type(fn);
        if (type == SSH_KEYTYPE_SSH1 || type == SSH_KEYTYPE_SSH1_PUBLIC)
            ok = rsa1_loadpub_f(fn, BinarySink_UPCAST(blob), NULL, &error);
        else if (type == SSH_KEYTYPE_SSH2 ||
                 type == SSH_KEYTYPE_SSH2_PUBLIC_RFC4716 ||
                 type == SSH_KEYTYPE_SSH2_PUBLIC_OPENSSH)
            ok = ppk_loadpub_f(fn, NULL, BinarySink_UPCAST(blob), NULL,
                               &error);
        else
            error = key_type_to_str(type);
        filename_free(fn);
        if (!ok) {
            *err = dupprintf(KT_KA_CLI_D_UNREADABLE_FMT, arg,
                             error ? error : "");
            strbuf_free(blob);
            return -1;
        }
        ctx.blob = ptrlen_from_strbuf(blob);
    }
    if (pageant_enum_keys(kageant_cli_find_cb, &ctx, &retstr) !=
        PAGEANT_ACTION_OK) {
        *err = dupprintf(KT_KA_CLI_LIST_FAILED_FMT,
                         retstr ? retstr : "");
        sfree(retstr);
        if (blob)
            strbuf_free(blob);
        return -1;
    }
    sfree(retstr);
    if (blob)
        strbuf_free(blob);
    *out = ctx.found;
    return ctx.found ? 1 : 0;
}

/* KiTTY: -h on the agent this process IS (the first instance): the key
 * just added gets the destinations straight in the rule store, as the
 * rule editor puts them there - "Fixed list" for a pattern, the host kept
 * with its port - with this program as the origin. false when the key is
 * not in the agent (its add failed or was cancelled). */
static bool kageant_cli_apply_rules(const char *path, const kar_rules *r)
{
    Filename *fn = filename_from_str(path);
    strbuf *blob = strbuf_new();
    char *comment = NULL, *fp;
    const char *error = NULL;
    kar_origin origin;
    bool ok = ppk_loadpub_f(fn, NULL, BinarySink_UPCAST(blob), &comment,
                            &error) &&
        pageant_key_present_by_blob(ptrlen_from_strbuf(blob));
    filename_free(fn);
    if (ok) {
        fp = kar_key_fp(ptrlen_from_strbuf(blob));
        memset(&origin, 0, sizeof(origin));
        origin.kind = KAR_ORIGIN_PROGRAM;
        origin.program = kageant_req_path_dup(GetCurrentProcessId());
        origin.when = (uint64_t)time(NULL);
        kar_store_set_key_rules(kar_store_get(), fp, comment,
                                ptrlen_from_strbuf(blob), r, &origin);
        kar_origin_free(&origin);
        sfree(fp);
        kageant_rules_changed();
    }
    sfree(comment);
    strbuf_free(blob);
    return ok;
}

/* KiTTY: the reply type of a request with no answer at all (the
 * connection closed, pageant_client_op_query): a refused pipe client or an
 * agent that ended. A damaged rule file or an older kageant answers with
 * SSH_AGENT_FAILURE. */
#define KAGEANT_CLI_NO_ANSWER 256

/* KiTTY: one key of rules-list-v00@kapper.net's answer (or of the rule
 * file read directly): its fingerprint as the rule store files it, its
 * comment, loaded or not, its rules as Key details lists them ("" = none). */
struct kageant_cli_rk {
    char *fp, *comment, *rules;
    bool loaded;
};
static void kageant_cli_rk_free(struct kageant_cli_rk *v, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        sfree(v[i].fp);
        sfree(v[i].comment);
        sfree(v[i].rules);
    }
    sfree(v);
}

/* The running agent's answer (this agent's own, in process, when it is
 * the first instance). false when it refused or did not understand. */
static bool kageant_cli_rules_query(struct kageant_cli_rk **out, size_t *n,
                                    unsigned *reply_type)
{
    unsigned rt;
    strbuf *rep = pageant_kapper_ext_query("rules-list-v00@kapper.net",
                                           make_ptrlen("", 0), &rt);
    BinarySource src[1];
    if (reply_type)
        *reply_type = rt;
    unsigned long cnt;
    struct kageant_cli_rk *v = NULL;
    size_t nv = 0, size = 0;
    *out = NULL;
    *n = 0;
    if (!rep)
        return false;
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(rep));
    cnt = get_uint32(src);
    for (unsigned long i = 0; i < cnt && !get_err(src); i++) {
        ptrlen f = get_string(src), c = get_string(src);
        unsigned char ld = get_byte(src);
        ptrlen r = get_string(src);
        if (get_err(src))
            break;
        sgrowarray(v, size, nv);
        v[nv].fp = mkstr(f);
        v[nv].comment = mkstr(c);
        v[nv].loaded = ld != 0;
        v[nv].rules = mkstr(r);
        nv++;
    }
    strbuf_free(rep);
    *out = v;
    *n = nv;
    return true;
}

/* The same from the rule file itself, no kageant running (kageant -l):
 * every key with rules, none of them loaded. false when the file is
 * damaged. */
static bool kageant_cli_rules_file(struct kageant_cli_rk **out, size_t *n)
{
    kar_store *st = kar_store_get();
    struct kageant_cli_rk *v = NULL;
    size_t nv = 0, size = 0;
    *out = NULL;
    *n = 0;
    if (!kageant_rules_load() || st->damaged)
        return false;
    for (size_t i = 0; i < st->nkeys; i++) {
        size_t cnt = 0;
        char *lines = kar_store_dest_lines(st, st->keys[i].fp, &cnt);
        if (!lines)
            continue;
        sgrowarray(v, size, nv);
        v[nv].fp = dupstr(st->keys[i].fp);
        v[nv].comment = dupstr(st->keys[i].comment ? st->keys[i].comment : "");
        v[nv].loaded = false;
        v[nv].rules = lines;
        nv++;
    }
    *out = v;
    *n = nv;
    return true;
}

/* kageant -l: one block per key - comment and fingerprint, loaded or not,
 * its rules with their origin lines (or "any - ..."), a blank line between */
static void kageant_cli_print_rules(const struct kageant_cli_rk *v, size_t n)
{
    strbuf *sb = strbuf_new();
    if (!n)
        put_dataz(sb, KT_KA_CLI_L_NONE);
    for (size_t i = 0; i < n; i++) {
        const char *sha = strstr(v[i].fp, "SHA256:");
        if (i)
            put_dataz(sb, "\r\n");
        put_fmt(sb, KT_KA_CLI_L_KEY_FMT,
                *v[i].comment ? v[i].comment : KT_KA_NO_COMMENT,
                sha ? sha : v[i].fp,
                v[i].loaded ? KT_KA_CLI_L_LOADED : KT_KA_CLI_L_NOT_LOADED);
        put_dataz(sb, "\r\n");
        if (!*v[i].rules) {
            put_fmt(sb, "  %s\r\n", KT_KAKEYS_DEST_ANY);
        } else {
            const char *p = v[i].rules;
            while (*p) {
                const char *e = strstr(p, "\r\n");
                size_t len = e ? (size_t)(e - p) : strlen(p);
                put_fmt(sb, "  %.*s\r\n", (int)len, p);
                if (!e)
                    break;
                p = e + 2;
            }
        }
    }
    kageant_cli_report(sb->s, KT_CAP_KA_CMDLINE, MB_ICONINFORMATION);
    strbuf_free(sb);
}

/* The keys the command line added: for each the destination rules the
 * rule store now holds for it (read through the agent), one report each
 * (nothing for a key without rules). nh: -h's destination count, for the
 * report when the rules cannot be read back. */
static void kageant_cli_report_rules(char *const *paths, size_t np, int nh)
{
    struct kageant_cli_rk *v = NULL;
    size_t nv = 0;
    bool have = kageant_cli_rules_query(&v, &nv, NULL);
    for (size_t i = 0; i < np; i++) {
        Filename *fn = filename_from_str(paths[i]);
        strbuf *blob = strbuf_new();
        char *comment = NULL, *fp = NULL;
        const char *error = NULL, *rules = NULL;
        if (ppk_loadpub_f(fn, NULL, BinarySink_UPCAST(blob), &comment,
                          &error)) {
            fp = kar_key_fp(ptrlen_from_strbuf(blob));
            for (size_t j = 0; have && j < nv && !rules; j++)
                if (!strcmp(v[j].fp, fp) && *v[j].rules)
                    rules = v[j].rules;
        }
        if (rules) {
            const char *base = strrchr(paths[i], '\\');
            char *m = dupprintf(KT_KA_CLI_RULES_FMT,
                                comment && *comment ? comment :
                                (base ? base + 1 : paths[i]), rules);
            kageant_cli_report(m, KT_CAP_KA_CMDLINE, 0);
            sfree(m);
        } else if (nh) {
            char *m = dupprintf(KT_KA_CLI_H_ADDED_FMT, nh, paths[i]);
            kageant_cli_report(m, KT_CAP_KA_CMDLINE, 0);
            sfree(m);
        }
        sfree(fp);
        sfree(comment);
        strbuf_free(blob);
        filename_free(fn);
    }
    kageant_cli_rk_free(v, nv);
}

/* kageant -R <key file | SHA256:...>: rules-remove-v00@kapper.net to the
 * running agent (this one, in process, as the first instance), which puts
 * up its confirmation. Its answer reported; false when the rules stay
 * because of a refusal or no confirmation. */
static bool kageant_cli_remove_rules(const char *arg)
{
    strbuf *data = strbuf_new(), *rep;
    unsigned rt;
    char *m = NULL;
    bool ok = false;
    if (!strncmp(arg, "SHA256:", 7)) {
        put_stringz(data, arg);
    } else {
        Filename *fn = filename_from_str(arg);
        strbuf *blob = strbuf_new();
        const char *error = NULL;
        int type = key_type(fn);
        bool got = (type == SSH_KEYTYPE_SSH2 ||
                    type == SSH_KEYTYPE_SSH2_PUBLIC_RFC4716 ||
                    type == SSH_KEYTYPE_SSH2_PUBLIC_OPENSSH) &&
            ppk_loadpub_f(fn, NULL, BinarySink_UPCAST(blob), NULL, &error);
        filename_free(fn);
        if (!got) {
            m = dupprintf(KT_KA_CLI_R_UNREADABLE_FMT, arg,
                          error ? error : key_type_to_str(type));
            kageant_cli_report(m, KT_CAP_KA_CMDLINE_ERROR, MB_ICONERROR);
            sfree(m);
            strbuf_free(blob);
            strbuf_free(data);
            return false;
        }
        put_stringsb(data, blob);
    }
    rep = pageant_kapper_ext_query("rules-remove-v00@kapper.net",
                                   ptrlen_from_strbuf(data), &rt);
    strbuf_free(data);
    if (!rep && rt == KAGEANT_CLI_NO_ANSWER) {
        m = dupprintf(KT_KA_CLI_NO_ANSWER_FMT, "-R");
        kageant_cli_report(m, KT_CAP_KA_CMDLINE_ERROR, MB_ICONERROR);
        sfree(m);
    } else if (!rep || rep->len < 4) {
        kageant_cli_report(KT_KA_CLI_R_REFUSED, KT_CAP_KA_CMDLINE_ERROR,
                           MB_ICONERROR);
    } else {
        unsigned long res = GET_32BIT_MSB_FIRST(rep->u);
        if (res == 0) {
            m = dupprintf(KT_KA_CLI_R_REMOVED_FMT, arg);
            ok = true;
        } else if (res == 2) {
            m = dupprintf(KT_KA_CLI_R_NONE_FMT, arg);
            ok = true;
        } else if (res == 3) {
            m = dupprintf(KT_KA_CLI_R_UNKNOWN_FMT, arg);
        } else if (res == 4) {
            m = dupstr(KT_KA_CLI_R_NODESK);
        } else {
            m = dupstr(KT_KA_CLI_R_KEPT);
        }
        kageant_cli_report(m, ok ? KT_CAP_KA_CMDLINE : KT_CAP_KA_CMDLINE_ERROR,
                           ok ? 0 : MB_ICONERROR);
        sfree(m);
    }
    if (rep)
        strbuf_free(rep);
    return ok;
}

#ifdef LEGACY_WINDOWS
BOOL sw_PeekMessage(LPMSG msg, HWND hwnd, UINT min, UINT max, UINT remove)
{
    static bool unicode_unavailable = false;
    if (!unicode_unavailable) {
        BOOL ret = PeekMessageW(msg, hwnd, min, max, remove);
        if (!ret && GetLastError() == ERROR_CALL_NOT_IMPLEMENTED)
            unicode_unavailable = true; /* don't try again */
        else
            return ret;
    }
    return PeekMessageA(msg, hwnd, min, max, remove);
}
#else
#define sw_PeekMessage PeekMessageW
#endif

/*
 * KiTTY: requests are answered while a modal loop runs. The pipe and the
 * window-message requests are served by the main loop below (its handle
 * waits). A message whose handling opens a modal window - the settings, a
 * message box, a file dialog, the tray menu - runs that window's own loop
 * instead. Every request waited until it closed: a terminal using
 * window messages hung in SendMessage that long. So while the main loop
 * dispatches a message, a thread timer is armed. A modal loop started
 * inside dispatches it. Its tick serves the handles that are ready and
 * the pending callbacks. A dispatch that opens no modal loop kills the
 * timer before it fires. A modal window opened while a handle or a callback
 * is being served (not a dispatched message) is left as it was.
 */
#define KAGEANT_MODAL_SERVICE_MS 10
static UINT_PTR kageant_modal_timer;
static bool kageant_modal_serving;

static VOID CALLBACK kageant_modal_service(HWND hwnd, UINT msg, UINT_PTR id,
                                           DWORD now)
{
    (void)hwnd; (void)msg; (void)id; (void)now;
    if (kageant_modal_serving)
        return;   /* a window opened by what this tick serves: not nested */
    kageant_modal_serving = true;
    for (int round = 0; round < 64; round++) {
        HandleWaitList *hwl = get_handle_wait_list();
        DWORD n = hwl->nhandles ?
            WaitForMultipleObjects(hwl->nhandles, hwl->handles, false, 0) :
            WAIT_TIMEOUT;
        bool ready = n - WAIT_OBJECT_0 < (DWORD)hwl->nhandles;
        if (ready)
            handle_wait_activate(hwl, n - WAIT_OBJECT_0);
        handle_wait_list_free(hwl);
        if (!ready)
            break;
    }
    run_toplevel_callbacks();
    kageant_modal_serving = false;
}

/* Around the whole handling of one message: the modeless windows' own
 * IsDialogMessage too, whose buttons open modal windows (Add Key's file
 * dialog, the key details). */
static void kageant_modal_watch(bool on)
{
    if (on) {
        kageant_modal_timer = SetTimer(NULL, 0, KAGEANT_MODAL_SERVICE_MS,
                                       kageant_modal_service);
    } else if (kageant_modal_timer) {
        KillTimer(NULL, kageant_modal_timer);
        kageant_modal_timer = 0;
    }
}

/* KiTTY: a key on a @revoked line of known_hosts left out of a destination
 * (kkh_lookup): a warning in the agent log (event 142). */
static void kageant_known_hosts_revoked(const char *host, ptrlen blob)
{
    char *fp = ssh2_fingerprint_blob(blob, SSH_FPTYPE_SHA256);
    char *path = kageant_known_hosts_path();
    kitty_audit("knownhosts-revoked", "host", host, "fp", fp,
                "path", path, (const char *)NULL);
    sfree(path);
    sfree(fp);
}

/* KiTTY: the known_hosts file not used, a NUL byte in it (kkh_open): a
 * warning in the agent log (event 143), once per state of the file - the
 * same path, size and last write time write no second record. */
static void kageant_known_hosts_damaged(const char *path, unsigned long line)
{
    WIN32_FILE_ATTRIBUTE_DATA fa;
    ULONGLONG size = 0, wtime = 0;
    char lb[24];

    kageant_kh_damage_seen++;
    if (GetFileAttributesExA(path, GetFileExInfoStandard, &fa)) {
        size = ((ULONGLONG)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
        wtime = ((ULONGLONG)fa.ftLastWriteTime.dwHighDateTime << 32) |
            fa.ftLastWriteTime.dwLowDateTime;
    }
    if (kageant_kh_damage_path && !strcmp(kageant_kh_damage_path, path) &&
        kageant_kh_damage_line == line && kageant_kh_damage_size == size &&
        kageant_kh_damage_time == wtime)
        return;
    sfree(kageant_kh_damage_path);
    kageant_kh_damage_path = dupstr(path);
    kageant_kh_damage_line = line;
    kageant_kh_damage_size = size;
    kageant_kh_damage_time = wtime;
    snprintf(lb, sizeof(lb), "%lu", line);
    kitty_audit("knownhosts-damaged", "path", path, "line", lb,
                (const char *)NULL);
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmdline, int show)
{
    MSG msg;
    const char *command = NULL;
    const char *unixsocket = NULL;
    bool show_keylist_on_startup = false;
    Filename *openssh_config_file = NULL;

    typedef struct CommandLineKey {
        Filename *fn;
        bool add_encrypted;
    } CommandLineKey;

    CommandLineKey *clkeys = NULL;
    size_t nclkeys = 0, clkeysize = 0;
    /* KiTTY: -h (destinations for every key file of the call, as ssh-add
     * -h), -d (keys to remove from the running agent), -D (all of them) */
    strbuf *cli_dests = NULL;
    char **cli_del = NULL;
    size_t ncli_del = 0, cli_delsize = 0;
    bool cli_del_all = false;
    kar_rules *cli_rules = NULL;
    int cli_exit = 0;
    /* KiTTY: -R (a key's destination rules removed, on a person's word at
     * the desktop) and -l (every key with its rules) */
    char **cli_rmrules = NULL;
    size_t ncli_rmrules = 0, cli_rmrulessize = 0;
    bool cli_list = false;
    /* KiTTY: -verifylog (the agent log's chain checked) and -anchors (an
     * exported log to take the anchors from) */
    char *cli_verifylog = NULL, *cli_anchors = NULL;
    /* KiTTY: -pipeclients all|trusted and -trustclient <program>, run
     * elevated by the Clients page */
    char *cli_pipeclients = NULL, *cli_trustclient = NULL;
    char *cli_forwardholders = NULL, *cli_trustagent = NULL;
    /* the keys the command line added, for the report of their rules */
    char **cli_added = NULL;
    size_t ncli_added = 0, cli_addedsize = 0;

    dll_hijacking_protection();
    enable_dit();

    /* KiTTY: the rename guard, before any window, ini or registry access and
     * before a single key is loaded. This binary ships as kageant.exe and is
     * built as pageant.exe. */
    {
        static const char *const names[] = { "kageant", "pageant" };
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
    /* KiTTY: the identity of this file, for the elevated copies the
     * settings start (kitty_selfstart.h) */
    kitty_selfstart_init();
    /* KiTTY: KITTYPP_DIR, this program's folder (windows/utils/defaults.c) */
    kitty_publish_kittypp_dir();

    /* KiTTY: a portable copy (its kitty.ini has savemode=file/dir, or a
     * portable layout) remembers its windows in kitty_windowpos.ini beside
     * the exe, never in the registry. */
    if (!kitty_inifile_registry_authoritative())
        kitty_auxpos_set_file_beside_exe();
    /* KiTTY: test builds only - the global settings as read here, then
     * exit (KITTY_TEST_SETTINGS_DUMP). A release build calls an empty
     * function */
    { extern void kitty_testdoor_settings_kageant(void);
      kitty_testdoor_settings_kageant(); }

    hinst = inst;

    /* KiTTY: the key list window uses a SysListView32. The Common Controls 6
     * manifest alone does not register the class - without this call the
     * dialog silently fails to create. */
    {
        INITCOMMONCONTROLSEX icc;
        icc.dwSize = sizeof(icc);
        icc.dwICC = ICC_LISTVIEW_CLASSES | ICC_TAB_CLASSES;
        InitCommonControlsEx(&icc);
    }

    /* KiTTY: from here on every dialog kageant opens - the key list, the key
     * details, the agent log, the settings, and the modal message boxes -
     * paints in the chosen theme. Installed before the first window exists,
     * because it works by catching them as they appear. */
    kitty_theme_hook_dialogs(kitty_theme_pref_dark);
    /* ...re-read when any KiTTY++ window announces that the Appearance setting
     * was stored (kitty_theme_announce_change); the store keeps no cache. */
    kitty_theme_hook_pref(kitty_theme_pref_get, NULL);
    /* ...and the tray menu and every other popup menu: Windows draws them from
     * the process-wide app mode, set here before the first one exists. */
    kitty_theme_app_mode(kitty_theme_pref_get());

    /*
     * KiTTY: [KiTTY] restrictacl=yes in kitty.ini hardens kageant too.
     *
     * This is the process that actually holds private key material, so a user
     * who turns the setting on expects the agent covered - not just the
     * terminal windows. Done here, at the top of WinMain, so the ACL is in
     * place before any key is loaded.
     *
     * Read through kitty_inifile (the satellite-binary resolver, keyed off
     * OUR exe's folder) and deliberately WITHOUT consulting
     * kitty_inifile_registry_authoritative(): that rule decides whether the
     * ini or the registry owns a *setting*, and for this one the ini is the
     * only place it is ever honoured - in kitty.exe too, where the key is
     * read with readINI rather than the registry-first ReadParameterN. See
     * SetRestrictAclFlag in kitty/kitty.c for why registry-first would fail
     * open here.
     *
     * -restrict-acl on the command line (below) remains independent; applying
     * both is harmless.
     */
    {
        /* a policy key, then the machine key ("Lock for all users"), then
         * kitty.ini - never the user's registry */
        char b[16] = "";
        char *h = kitty_settings_hardening_dup(KI_RESTRICTACL, NULL);
        int on;
        if (!h && !kitty_inifile_read(KI_SECTION_KITTY, KI_RESTRICTACL, b, sizeof(b)))
            h = kitty_settings_recommended_text_dup(NULL, KI_RESTRICTACL);   /* recommended */
        on = h ? !stricmp(h, "yes") : !stricmp(b, "yes");
        free(h);
        if (on)
            restrict_process_acl();
    }

    if (should_have_security()) {
        /*
         * Attempt to get the security API we need.
         */
        if (!got_advapi()) {
            MessageBox(NULL,
                       "Unable to access security APIs. kageant will\n"
                       "not run, in case it causes a security breach.",
                       KT_CAP_KA_FATAL, MB_ICONERROR | MB_OK);
            return 1;
        }
    }

    /*
     * See if we can find our Help file.
     */
    init_help();

    /*
     * Look for the PuTTY binary (we will enable the saved session
     * submenu if we find it).
     */
    {
        char b[2048], *p, *q, *r;
        FILE *fp;
        GetModuleFileName(NULL, b, sizeof(b) - 16);
        r = b;
        p = strrchr(b, '\\');
        if (p && p >= r) r = p+1;
        q = strrchr(b, ':');
        if (q && q >= r) r = q+1;
        strcpy(r, "kitty.exe");   /* KiTTY: we launch our own terminal */
        if ( (fp = fopen(b, "r")) != NULL) {
            putty_path = dupstr(b);
            fclose(fp);
        } else
            putty_path = NULL;
    }

    /*
     * Process the command line, handling anything that can be done
     * immediately, but deferring adding keys until after we've
     * started up the main agent. Details of keys to be added are
     * stored in the 'clkeys' array.
     */
    bool add_keys_encrypted = false;
    AuxMatchOpt amo = aux_match_opt_init(opt_error);
    while (!aux_match_done(&amo)) {
        CmdlineArg *valarg;
        #define match_opt(...) aux_match_opt( \
            &amo, NULL, __VA_ARGS__, (const char *)NULL)
        #define match_optval(...) aux_match_opt( \
            &amo, &valarg, __VA_ARGS__, (const char *)NULL)

        /* KiTTY: -h and -d without their value (the end of the line, or
         * another option where the value belongs): their own text, not the
         * matcher's */
        if (amo.doing_opts) {
            const char *cur =
                cmdline_arg_to_utf8(amo.arglist->args[amo.index]);
            CmdlineArg *nx = amo.arglist->args[amo.index + 1];
            const char *nxs = nx ? cmdline_arg_to_utf8(nx) : NULL;
            if (cur && (!strcmp(cur, "-h") || !strcmp(cur, "-d") ||
                        !strcmp(cur, "-R") || !strcmp(cur, "-verifylog")) &&
                (!nxs || nxs[0] == '-'))
                opt_error(!strcmp(cur, "-h") ? KT_KA_CLI_H_NEEDS_DEST :
                          !strcmp(cur, "-d") ? KT_KA_CLI_D_NEEDS_KEY :
                          !strcmp(cur, "-R") ? KT_KA_CLI_R_NEEDS_KEY :
                                               KT_KA_CLI_VERIFY_NEEDS_FILE);
        }

        if (aux_match_arg(&amo, &valarg)) {
            /*
             * Non-option arguments are expected to be key files, and
             * added to clkeys.
             */
            sgrowarray(clkeys, clkeysize, nclkeys);
            CommandLineKey *clkey = &clkeys[nclkeys++];
            clkey->fn = cmdline_arg_to_filename(valarg);
            clkey->add_encrypted = add_keys_encrypted;
        } else if (match_opt("-pgpfp")) {
            pgp_fingerprints_msgbox(NULL);
            return 0;
        } else if (match_opt("-help")) {
            /* --help arrives here too: the matcher folds a GNU-style
             * double dash onto the single-dash form. -h is not help any
             * more: it is ssh-add's -h, below. */
            show_cmdline_help();
            return 0;
        } else if (match_optval("-h")) {
            /* KiTTY: a destination, as ssh-add -h (one per -h; commas
             * separate several in one) */
            if (!cli_dests)
                cli_dests = strbuf_new();
            if (cli_dests->len)
                put_dataz(cli_dests, ", ");
            put_dataz(cli_dests, cmdline_arg_to_utf8(valarg));
        } else if (match_optval("-d")) {
            /* KiTTY: a key to remove from the running agent */
            sgrowarray(cli_del, cli_delsize, ncli_del);
            cli_del[ncli_del++] = dupstr(cmdline_arg_to_utf8(valarg));
        } else if (match_opt("-D")) {
            /* KiTTY: every key removed from the running agent */
            cli_del_all = true;
        } else if (match_optval("-R")) {
            /* KiTTY: every destination rule of a key removed */
            sgrowarray(cli_rmrules, cli_rmrulessize, ncli_rmrules);
            cli_rmrules[ncli_rmrules++] = dupstr(cmdline_arg_to_utf8(valarg));
        } else if (match_opt("-l")) {
            /* KiTTY: every key with its destination rules */
            cli_list = true;
        } else if (match_optval("-verifylog")) {
            /* KiTTY: the agent log's chain checked, nothing started */
            sfree(cli_verifylog);
            cli_verifylog = dupstr(cmdline_arg_to_str(valarg));
        } else if (match_optval("-anchors")) {
            sfree(cli_anchors);
            cli_anchors = dupstr(cmdline_arg_to_str(valarg));
        } else if (match_optval("-pipeclients")) {
            sfree(cli_pipeclients);
            cli_pipeclients = dupstr(cmdline_arg_to_str(valarg));
        } else if (match_optval("-trustclient")) {
            sfree(cli_trustclient);
            cli_trustclient = dupstr(cmdline_arg_to_str(valarg));
        } else if (match_optval("-forwardholders")) {
            sfree(cli_forwardholders);
            cli_forwardholders = dupstr(cmdline_arg_to_str(valarg));
        } else if (match_optval("-trustagent")) {
            sfree(cli_trustagent);
            cli_trustagent = dupstr(cmdline_arg_to_str(valarg));
        } else if (match_opt("-restrict-acl", "-restrict_acl",
                             "-restrictacl")) {
            restrict_process_acl();
        } else if (match_opt("-restrict-putty-acl", "-restrict_putty_acl")) {
            restrict_putty_acl = true;
        } else if (match_opt("-no-decrypt", "-no_decrypt",
                             "-nodecrypt", "-encrypted")) {
            add_keys_encrypted = true;
        } else if (match_opt("-keylist")) {
            show_keylist_on_startup = true;
        } else if (match_opt("-noload", "-no-load", "-clean")) {
            /* Clean slate: ignore the stored startup keys (no loads, no
             * passphrase prompts) and leave the stored list untouched. */
            kageant_noload_set();
        } else if (match_optval("-openssh-config", "-openssh_config")) {
            openssh_config_file = cmdline_arg_to_filename(valarg);
        } else if (match_optval("-unix")) {
            /* UNICODE: should this be a Unicode filename? Is there a
             * Unicode version of connect() that lets you give a
             * Unicode pathname when making an AF_UNIX socket? */
            unixsocket = cmdline_arg_to_str(valarg);
        } else if (match_opt("-c")) {
            /*
             * If we see `-c', then the rest of the command line
             * should be treated as a command to be spawned.
             */
            if (amo.arglist->args[amo.index]) {
                /* UNICODE: should use the UTF-8 or wide version, and
                 * CreateProcessW, to pass through arbitrary command lines */
                command = cmdline_arg_remainder_acp(
                    amo.arglist->args[amo.index]);
            } else {
                command = "";
            }
            break;
        } else {
            opt_error("unrecognised option '%s'\n",
                      cmdline_arg_to_str(amo.arglist->args[amo.index]));
        }
    }

    /*
     * KiTTY: -verifylog checks the agent log's chain and ends: exit code 0
     * intact, 1 broken, 2 cannot verify. No agent starts, no mutex is
     * taken, nothing is written. The last run of the file is reported as
     * still writing when a kageant runs (its run cannot be told from
     * here).
     */
    /*
     * KiTTY: the Clients page starts these elevated; nothing else runs, no
     * agent starts, no mutex is taken. -pipeclients trusted|all: the mode
     * into the machine key after the question (all removes the value).
     * -trustclient <program>: kitty_trust_confirm_store with the role
     * client. Exit 0 done, 1 failed, 2 declined, 3 the program cannot be
     * trusted (-trustclient) or the value is neither (-pipeclients).
     */
    if (cli_pipeclients) {
        int trusted = !stricmp(cli_pipeclients, "trusted");
        int rc;
        if (!trusted && stricmp(cli_pipeclients, "all"))
            rc = 3;
        else if (trusted && !kac_can_judge()) {
            /* Windows XP: the mode cannot judge anyone (kac_can_judge) */
            kageant_cli_report(KT_KAC_XP_REFUSED, KT_CAP_KA_PIPECLIENTS,
                               MB_ICONERROR);
            rc = 1;
        } else if (!kitty_trust_ask(trusted ? KT_KAC_Q_TRUSTED : KT_KAC_Q_ALL,
                                  KT_CAP_KA_PIPECLIENTS))
            rc = 2;
        else
            rc = kitty_settings_machine_set(KS_PIPECLIENTS,
                                            trusted ? "trusted" : NULL) ? 0 : 1;
        sfree(cli_pipeclients);
        return rc;
    }
    if (cli_trustclient) {
        int rc = kitty_trust_confirm_store(cli_trustclient,
                                           KITTY_TRUST_ROLE_CLIENT);
        sfree(cli_trustclient);
        return rc;
    }
    /* KiTTY: the Forwarding page's, the same way: -forwardholders
     * any|trusted into the machine key after the question (trusted removes
     * the value), -trustagent <program> with the role agent. */
    if (cli_forwardholders) {
        int any = !stricmp(cli_forwardholders, "any");
        int rc;
        if (!any && stricmp(cli_forwardholders, "trusted"))
            rc = 3;
        else if (!kitty_trust_ask(any ? KT_KAF_Q_ANY : KT_KAF_Q_TRUSTED,
                                  KT_CAP_KA_FORWARDING))
            rc = 2;
        else
            rc = kitty_settings_machine_set(KS_FORWARDHOLDERS,
                                            any ? "any" : NULL) ? 0 : 1;
        sfree(cli_forwardholders);
        return rc;
    }
    if (cli_trustagent) {
        int rc = kitty_trust_confirm_store(cli_trustagent,
                                           KITTY_TRUST_ROLE_AGENT);
        sfree(cli_trustagent);
        return rc;
    }

    if (cli_anchors && !cli_verifylog)
        opt_error(KT_KA_CLI_ANCHORS_NEEDS_VERIFY);
    if (cli_verifylog) {
        strbuf *rep = strbuf_new();
        int rc = kitty_auditverify(cli_verifylog, cli_anchors,
                                   agent_exists() ? "*" : NULL, rep);
        kageant_cli_report(rep->s, rc == 1 ? KT_CAP_KA_CMDLINE_ERROR :
                           KT_CAP_KA_CMDLINE,
                           rc == 0 ? MB_ICONINFORMATION : MB_ICONWARNING);
        strbuf_free(rep);
        sfree(cli_verifylog);
        sfree(cli_anchors);
        return rc;
    }

    /*
     * KiTTY: -h's destinations looked up NOW, before anything is added or
     * started: a destination refused, or a host without a host key, adds
     * nothing and ends with exit code 1.
     */
    if (cli_dests) {
        char *err = NULL;
        if (!nclkeys)
            opt_error(KT_KA_CLI_H_NO_KEYS);
        /* destinations are SSH-2's: an SSH-1 key, or a file that is no
         * key, would be added without them */
        for (size_t i = 0; i < nclkeys; i++)
            if (key_type(clkeys[i].fn) != SSH_KEYTYPE_SSH2)
                opt_error(KT_KA_CLI_H_SSH2_ONLY_FMT,
                          filename_to_str(clkeys[i].fn));
        cli_rules = kageant_dest_rules_from_list(cli_dests->s, &err);
        if (!cli_rules) {
            char *m = dupprintf(KT_KA_CLI_H_FAILED_FMT, err ? err : "");
            sfree(err);
            opt_error("%s", m);
        }
    }

    /*
     * Create and lock an interprocess mutex while we figure out
     * whether we're going to be the Pageant server or a client. That
     * way, two Pageant processes started up simultaneously will be
     * able to agree on which one becomes the server without a race
     * condition.
     */
    HANDLE mutex;
    {
        char *err;
        char *mutexname = agent_mutex_name();
        mutex = lock_interprocess_mutex(mutexname, &err);
        sfree(mutexname);
        if (!mutex) {
            MessageBox(NULL, err, KT_CAP_KA_ERROR, MB_ICONERROR | MB_OK);
            return 1;
        }
    }

    /*
     * Find out if Pageant is already running.
     */
    /* KiTTY: only a pipe means an agent runs here. agent_exists() also
     * counts a "Pageant" window, which a window-only agent holds: kageant
     * used to take that for itself and end silently, handing keys of its
     * command line to that program. */
    already_running = agent_pipe_exists();
    if (!already_running) {
        HWND fw = FindWindow(IPCCLASSNAME, IPCWINTITLE);
        if (fw) {
            GetWindowThreadProcessId(fw, &kageant_foreign_pid);
            kageant_foreign_path = kageant_foreign_path_dup(kageant_foreign_pid);
            /* Windows XP cannot read a pipe's server: the agent check
             * judges the window's owner instead, so kageant must not serve
             * the pipe beside another program's window there */
            if (!GetProcAddress(GetModuleHandleA("kernel32.dll"),
                                "GetNamedPipeServerProcessId")) {
                char *text = kageant_foreign_text(KT_KA_FOREIGN_XP_FMT);
                kageant_random_hook = kageant_hello_random;
                kitty_audit_set_random(kageant_hello_random);
                kageant_audit_setup();
                kageant_foreign_record("not-started");
                kitty_audit_chain_end();
                unlock_interprocess_mutex(mutex);
                MessageBox(NULL, text, KT_KA_FOREIGN_TITLE,
                           MB_ICONWARNING | MB_OK);
                sfree(text);
                return 3;
            }
        }
    }

    /* KiTTY: -d and -D act on a running agent only; -h with -encrypted
     * cannot reach one (add-ppk carries no destinations) */
    if (!already_running && (ncli_del || cli_del_all)) {
        unlock_interprocess_mutex(mutex);
        opt_error(KT_KA_CLI_NOT_RUNNING_FMT, cli_del_all ? "-D" : "-d");
    }
    if (already_running && cli_rules) {
        for (size_t i = 0; i < nclkeys; i++)
            if (clkeys[i].add_encrypted) {
                unlock_interprocess_mutex(mutex);
                opt_error(KT_KA_CLI_H_ENCRYPTED);
            }
    }
    /* KiTTY: the texts of the rules name CA destinations and compare a
     * program's rule with known_hosts: the same look-ups as the agent's */
    kar_ca_lookup = kageant_ca_by_name;
    kkh_path_hook = kageant_known_hosts_path;
    /* KiTTY: -l alone, no kageant running: the rule file read directly,
     * no agent started */
    if (!already_running && cli_list && !nclkeys && !ncli_rmrules &&
        !command) {
        struct kageant_cli_rk *lv = NULL;
        size_t ln = 0;
        unlock_interprocess_mutex(mutex);
        if (!kageant_cli_rules_file(&lv, &ln)) {
            kageant_cli_report(KT_KA_CLI_L_FAILED, KT_CAP_KA_CMDLINE_ERROR,
                               MB_ICONERROR);
            return 1;
        }
        kageant_cli_print_rules(lv, ln);
        kageant_cli_rk_free(lv, ln);
        return 0;
    }

    /*
     * If it isn't, we're going to be the primary Pageant that stays
     * running, so set up all the machinery to answer requests.
     */
    if (!already_running) {
        /* KiTTY: ask the MSI Restart Manager to relaunch us (kageant.exe, no
         * args) after an in-place upgrade closes us; we reload startup keys on
         * our own. Without this, RM closes the tray agent and never brings it
         * back. (Only the primary instance registers.) */
        RegisterApplicationRestart(L"", 0);
        /*
         * Set up the window class for the hidden window that receives
         * all the messages to do with our presence in the system tray.
         */

        if (!prev) {
            WNDCLASS wndclass;

            memset(&wndclass, 0, sizeof(wndclass));
            wndclass.lpfnWndProc = TrayWndProc;
            wndclass.hInstance = inst;
            wndclass.hIcon = LoadIcon(inst, MAKEINTRESOURCE(IDI_MAINICON));
            wndclass.lpszClassName = TRAYCLASSNAME;

            RegisterClass(&wndclass);
        }

        keylist = NULL;

        traywindow = CreateWindow(TRAYCLASSNAME, TRAYWINTITLE,
                                  WS_OVERLAPPEDWINDOW | WS_VSCROLL,
                                  CW_USEDEFAULT, CW_USEDEFAULT,
                                  100, 100, NULL, NULL, inst, NULL);
        winselgui_set_hwnd(traywindow);

        /*
         * Initialise the cross-platform Pageant code.
         */
        pageant_init();

        /* KiTTY: enable private-key usage confirmation for keys whose comment
         * requests it (see kageant_do_confirm). */
        /* KiTTY: the audit log comes up BEFORE the hooks and the startup
         * keys, so the very first loads are already on the record. */
        /* KiTTY: the OS CSPRNG, for writing protected PPKs and for the
         * agent log's run key - which must exist before the first record,
         * so both come before the log is set up. */
        kageant_random_hook = kageant_hello_random;
        kitty_audit_set_random(kageant_hello_random);
        kageant_audit_setup();
        kitty_audit("agent", "result", "start", (const char *)NULL);
        if (kageant_foreign_pid)   /* KiTTY: beside another program's window */
            kageant_foreign_record("started-beside");
        kitty_wev_missing_features();   /* KiTTY: event 902 at every start */
        /* KiTTY: a head anchor every 15 minutes with new records, and the
         * summary of a record's repeats a minute after the first: looked
         * at every 10 seconds, or at the shorter interval of a test build */
        SetTimer(traywindow, TID_AUDIT_CHAIN,
                 kitty_audit_chain_head_ms() < 10000 ?
                 (UINT)kitty_audit_chain_head_ms() : 10000, NULL);
        kitty_hello_cache_ttl_set(kageant_hello_ttl());  /* KiTTY: KEK cache */
        kageant_confirm_hook = kageant_do_confirm;
        if (kitty_sk_available())       /* KiTTY: FIDO security keys */
            sk_assert_provider = kageant_sk_sign;
#ifdef KITTY_TEST_BUILD_LABEL
        kageant_sk_test_doors();
#endif
        kageant_refused_hook = kageant_audit_refused;   /* KiTTY: refusals in the audit log */
        kageant_accept_hook = kageant_accept_client;    /* KiTTY: Pipe clients */
        kageant_bind_hook = kageant_audit_bind;         /* KiTTY: session-binds in the audit log */
        kageant_comment_confirm_hook = kageant_comment_wants_confirm;
        kageant_mutation_notice_hook = kageant_do_mutation_notice;
        kageant_lockdown_retire();   /* before the first request (0.85.1.22) */
        kageant_ipc_blocked_hook = kageant_ipc_blocked;
        kageant_fwd_blocked_hook = kageant_fwd_blocked;   /* forwarded agents */
        /* the keys with rules a program's remove-all takes out (the hint) */
        kageant_before_remove_all_hook = kageant_rules_kept_held;
        /* kageant -R: a person's word before a key's rules go */
        kageant_rules_remove_hook = kageant_rules_remove_confirm;
        /* rules-list: kageant -l only, by its program file */
        kageant_requester_is_self_hook = kageant_requester_is_self;
        kageant_decrypt_audit_hook = kageant_do_decrypt_audit;
        kageant_notify_hook = kageant_do_notify;
        kageant_keyuse_hook = kageant_note_keyuse;
        /* KiTTY: speak up about held-back keys when a client asks for the
         * identity list - see kageant_do_identities_asked for the rate limit. */
        kageant_identities_asked_hook = kageant_do_identities_asked;
        kageant_key_lifetime_hook = kageant_key_set_lifetime;   /* ssh-add -t */
        /* KiTTY: the agent lock (pageant.h) */
        kageant_ipc_lock_allowed_hook = kageant_ipc_lock_allowed;
        kageant_lock_event_hook = kageant_do_lock_event;
        kageant_lock_changed_hook = kageant_lock_changed;
        /* KiTTY: destination-restricted keys - the refusals' record, ssh-add
         * -h writing the rule file, and the file itself, loaded in full
         * before any key is added: a startup key is restricted from its
         * first request on. A damaged file refuses every key and says so. */
        kageant_restricted_hook = kageant_audit_restricted;
        /* a key list sent out empty because of the rules: event 104 and
         * a notice (kageant_do_nokey) */
        kageant_nokey_hook = kageant_do_nokey;
        kageant_rules_changed_hook = kageant_rules_changed;
        /* the names of a bound host key, for a pattern rule's "Checked
         * at each login" */
        kar_hostkey_names = kageant_dest_names;
        kar_ca_lookup = kageant_ca_by_name;           /* CA destinations */
        kkh_path_hook = kageant_known_hosts_path;     /* known_hosts opt-in */
        kkh_revoked_hook = kageant_known_hosts_revoked; /* event 142 */
        kkh_damaged_hook = kageant_known_hosts_damaged; /* event 143 */
        kageant_req_path_hook = kageant_req_path_dup; /* a rule's origin */
        /* forwarding to other agents: the hooks and the event that
         * brings finished jobs back (Windows XP: none, forwarding off) */
        kageant_fwd_init();
        kageant_fwd_refused_hook = kageant_fwd_refused_notice;
        kageant_decrypt_install(traywindow);
        kageant_decrypt_done_hook = kageant_decrypt_done;
        if (!kageant_rules_load()) {
            char *t = dupprintf(KT_KARULES_DAMAGED_NOTICE_FMT,
                                kageant_rules_damage_text());
            kitty_notice_show(KT_KARULES_NOTICE_DAMAGED, t,
                              KAGEANT_NOTICE_WARN, KITTY_NOTICE_STICKY,
                              traywindow, KAGEANT_WM_NOTICE_CLICK);
            sfree(t);
        }

        /*
         * Set up a named-pipe listener.
         */
        wpc->plc.vt = &winpgnt_vtable;
        wpc->plc.suppress_logging = true;
        if (should_have_security()) {
            Plug *pl_plug;
            struct pageant_listen_state *pl =
                pageant_listener_new(&pl_plug, &wpc->plc);
            char *pipename = agent_named_pipe_name();
            Socket *sock = new_named_pipe_listener_threaded(pipename, pl_plug);
            if (sk_socket_error(sock)) {
                char *err = dupprintf("Unable to open named pipe at %s "
                                      "for SSH agent:\n%s", pipename,
                                      sk_socket_error(sock));
                MessageBox(NULL, err, KT_CAP_KA_ERROR, MB_ICONERROR | MB_OK);
                return 1;
            }
            pageant_listener_got_socket(pl, sock);

            /*
             * If we've been asked to write out an OpenSSH config file
             * pointing at the named pipe, do so.
             */
            if (openssh_config_file) {
                FILE *fp = f_open(openssh_config_file, "w", true);
                if (!fp) {
                    char *err = dupprintf(
                        "Unable to write OpenSSH config file to %s",
                        filename_to_str(openssh_config_file));
                    MessageBox(NULL, err, KT_CAP_KA_ERROR,
                               MB_ICONERROR | MB_OK);
                    return 1;
                }
                kageant_write_identityagent(fp, pipename);
                fclose(fp);
            }

            sfree(pipename);

            /* KiTTY: if the user has enabled OpenSSH integration (tray
             * toggle, default off), refresh ~/.ssh/kageant.conf + the managed
             * Include now that the pipe listener is up. */
            if (kageant_openssh_get()) {
                char oerr[1024];
                if (!kageant_openssh_apply(1, NULL, oerr, sizeof(oerr)) && traywindow) {
                    char *msg = dupprintf(KT_KA_OPENSSH_ON_FAILED_FMT, oerr);
                    kitty_notice_show(KT_KA_NOTICE_OPENSSH_FAILED, msg,
                                      KAGEANT_NOTICE_WARN,
                                      kageant_notice_seconds(12), traywindow,
                                      KAGEANT_WM_NOTICE_CLICK);
                    sfree(msg);
                }
            }
        }

        /*
         * Set up an AF_UNIX listener too, if we were asked to.
         */
        if (unixsocket) {
            sk_init();

            /* FIXME: diagnose any error except file-not-found. Also,
             * check the file type if possible? */
            remove(unixsocket);

            Plug *pl_plug;
            struct pageant_listen_state *pl =
                pageant_listener_new(&pl_plug, &wpc->plc);
            Socket *sock = sk_newlistener_unix(unixsocket, pl_plug);
            if (sk_socket_error(sock)) {
                char *err = dupprintf("Unable to open AF_UNIX socket at %s "
                                      "for SSH agent:\n%s", unixsocket,
                                      sk_socket_error(sock));
                MessageBox(NULL, err, KT_CAP_KA_ERROR, MB_ICONERROR | MB_OK);
                return 1;
            }
            pageant_listener_got_socket(pl, sock);
            kac_unix_pl = pl;              /* KiTTY: its name in event 163 */
            kac_unix_path = unixsocket;
        }

        /*
         * Set up the window class for the hidden window that receives
         * the WM_COPYDATA message used by the old-style Pageant IPC
         * system.
         */
        /*
         * And launch the subthread which will open that hidden window and
         * handle WM_COPYDATA messages on it.
         */
        /* KiTTY: none beside another program's window, none while
         * [Agent] leavepageantwindow is on (kageant_ipcwindow_apply turns
         * it on and off later). The class comes with the window. */
        (void)prev;
        ipc_inst = inst;
        if (!kageant_foreign_pid && !kageant_leavewindow_on())
            kageant_ipcwindow_start();
    }

    /*
     * Now we're either a fully set up Pageant server, or we know one
     * is running somewhere else. Either way, now it's safe to unlock
     * the mutex.
     */
    unlock_interprocess_mutex(mutex);

    /*
     * KiTTY: -d and -D on the running agent, before any key of the call is
     * added. Over the pipe as REMOVE_IDENTITY / REMOVE_ALL_IDENTITIES, so
     * its policy (blockipcremove, the agent lock, a forwarded
     * connection) decides as for any program. Each result on the console.
     */
    if (already_running) {
        for (size_t i = 0; i < ncli_del; i++) {
            struct pageant_pubkey *key = NULL;
            char *err = NULL, *retstr = NULL, *m;
            int r = kageant_cli_find_key(cli_del[i], &key, &err);
            if (r < 0) {
                kageant_cli_report(err, KT_CAP_KA_CMDLINE_ERROR,
                                   MB_ICONERROR);
                cli_exit = 1;
            } else if (r == 0) {
                m = dupprintf(KT_KA_CLI_D_NOT_HELD_FMT, cli_del[i]);
                kageant_cli_report(m, KT_CAP_KA_CMDLINE_ERROR, MB_ICONERROR);
                sfree(m);
                cli_exit = 1;
            } else if (pageant_delete_key(key, &retstr) !=
                       PAGEANT_ACTION_OK) {
                m = dupprintf(KT_KA_CLI_D_REFUSED_FMT, cli_del[i]);
                kageant_cli_report(m, KT_CAP_KA_CMDLINE_ERROR, MB_ICONERROR);
                sfree(m);
                cli_exit = 1;
            } else {
                m = dupprintf(KT_KA_CLI_D_REMOVED_FMT, cli_del[i],
                              key->comment && *key->comment ?
                              key->comment : KT_KA_NO_COMMENT);
                kageant_cli_report(m, KT_CAP_KA_CMDLINE, 0);
                sfree(m);
            }
            sfree(err);
            sfree(retstr);
            if (key)
                pageant_pubkey_free(key);
        }
        if (cli_del_all) {
            char *retstr = NULL;
            if (pageant_delete_all_keys(&retstr) != PAGEANT_ACTION_OK) {
                kageant_cli_report(KT_KA_CLI_DD_REFUSED,
                                   KT_CAP_KA_CMDLINE_ERROR, MB_ICONERROR);
                cli_exit = 1;
            } else {
                kageant_cli_report(KT_KA_CLI_DD_REMOVED, KT_CAP_KA_CMDLINE, 0);
            }
            sfree(retstr);
        }
    }
    for (size_t i = 0; i < ncli_del; i++)
        sfree(cli_del[i]);
    sfree(cli_del);

    /* KiTTY: -h on this agent itself needs its rule file readable: a
     * damaged one is replaced in the rule editor, never written over */
    if (cli_rules && !already_running && kar_store_get()->damaged) {
        kageant_cli_report(KT_KA_CLI_H_DAMAGED, KT_CAP_KA_CMDLINE_ERROR,
                           MB_ICONERROR);
        return 1;
    }
    /* KiTTY: -h on a running agent: the destinations go with each add
     * (restrict-destination-v00@openssh.com), as ssh-add -h sends them */
    if (cli_rules && already_running)
        pageant_set_add_dest(cli_rules);

    /* KiTTY: if "load keys on startup" is enabled, re-add the remembered keys
     * (encrypted/deferred). Primary instance only - a second invocation just
     * forwards to the running agent and exits.
     *
     * kageant_startup_active() and not the plain getter: -noload is a
     * property of this RUN. The getter answered it as the stored setting: the
     * settings dialog and the tray checkmark showed the option off while the
     * stored value was on.
     *
     * Before the keys on the command line: each key added saves the startup
     * list from the keys loaded at that moment. A command-line key added
     * first replaced the stored list with that one key. */
    if (!already_running && kageant_startup_active()) {
        kageant_load_startup_keys();
        pageant_forget_passphrases();
        kageant_apply_saved_order();   /* restore the user's offer order */
    }

    /*
     * Add any keys provided on the command line.
     */
    kageant_cmdline_loading = true;
    if (already_running)
        kageant_decrypt_install_load();   /* KiTTY: the decryption notice */
    for (size_t i = 0; i < nclkeys; i++) {
        CommandLineKey *clkey = &clkeys[i];
        kageant_cli_add_failed = false;
        win_add_keyfile(clkey->fn, clkey->add_encrypted);
        /* KiTTY: -h - this agent: the rules straight in its store, before
         * the add's record below, which carries them. A running agent: the
         * add above carried them. Each key added is reported with the
         * rules the rule store holds for it, after the loop. */
        {
            bool added = !kageant_cli_add_failed;
            if (added && cli_rules && !already_running)
                added = kageant_cli_apply_rules(filename_to_str(clkey->fn),
                                                cli_rules);
            if (added) {
                sgrowarray(cli_added, cli_addedsize, ncli_added);
                cli_added[ncli_added++] =
                    dupstr(filename_to_str(clkey->fn));
            } else {
                cli_exit = 1;
            }
        }
        /* KiTTY: its audit line (this agent's own add, not over IPC) */
        {
            char *afp = kageant_record_fp_of_file(filename_to_str(clkey->fn));
            kageant_audit_add(afp, NULL, "cmdline", 0,
                              filename_to_str(clkey->fn));
            sfree(afp);
        }
        filename_free(clkey->fn);
    }
    kageant_cmdline_loading = false;
    sfree(clkeys);
    pageant_set_add_dest(NULL);
    /* KiTTY: the destination rules the added keys carry now (stored rules
     * apply to a plain add too), then -R and -l */
    if (ncli_added)
        kageant_cli_report_rules(cli_added, ncli_added,
                                 cli_rules ? (int)cli_rules->n : 0);
    for (size_t i = 0; i < ncli_added; i++)
        sfree(cli_added[i]);
    sfree(cli_added);
    for (size_t i = 0; i < ncli_rmrules; i++) {
        if (!kageant_cli_remove_rules(cli_rmrules[i]))
            cli_exit = 1;
        sfree(cli_rmrules[i]);
    }
    sfree(cli_rmrules);
    if (cli_list) {
        struct kageant_cli_rk *lv = NULL;
        size_t ln = 0;
        unsigned lrt = 0;
        if (kageant_cli_rules_query(&lv, &ln, &lrt)) {
            kageant_cli_print_rules(lv, ln);
        } else if (lrt == KAGEANT_CLI_NO_ANSWER) {
            char *m = dupprintf(KT_KA_CLI_NO_ANSWER_FMT, "-l");
            kageant_cli_report(m, KT_CAP_KA_CMDLINE_ERROR, MB_ICONERROR);
            sfree(m);
            cli_exit = 1;
        } else {
            kageant_cli_report(KT_KA_CLI_L_FAILED, KT_CAP_KA_CMDLINE_ERROR,
                               MB_ICONERROR);
            cli_exit = 1;
        }
        kageant_cli_rk_free(lv, ln);
    }
    if (cli_rules) {
        kar_rules_free(cli_rules);
        cli_rules = NULL;
    }
    if (cli_dests) {
        strbuf_free(cli_dests);
        cli_dests = NULL;
    }
    /* And forget any passphrases we stashed during that loop. */
    pageant_forget_passphrases();

    /* KiTTY: the certificates' validity once a day; the start's own check
     * comes with the startup keys (keylist_update) */
    if (!already_running && traywindow) {
        SetTimer(traywindow, TID_CERT_DAILY, 24 * 3600 * 1000, NULL);
        kageant_cert_check_soon();
    }

    /*
     * Now our keys are present, spawn a command, if we were asked to.
     */
    if (command) {
        char *args;
        if (command[0] == '"')
            args = strchr(++command, '"');
        else
            args = strchr(command, ' ');
        if (args) {
            *args++ = 0;
            while (*args && isspace((unsigned char)*args)) args++;
        }
        spawn_cmd(command, args, show);
    }

    /*
     * If Pageant was already running, we leave now. If we haven't
     * even taken any auxiliary action (spawned a command or added
     * keys), complain.
     */
    if (already_running) {
        /* KiTTY: -keylist beside a running agent means "show me the RUNNING
         * agent's key list", not nothing - post it the same command its
         * tray menu sends, and hand over this process's foreground rights
         * so the window can actually come to the front. */
        if (show_keylist_on_startup) {
            HWND tray = FindWindowA(TRAYCLASSNAME, NULL);
            if (tray) {
                DWORD tpid = 0;
                GetWindowThreadProcessId(tray, &tpid);
                if (tpid)
                    AllowSetForegroundWindow(tpid);
                PostMessageA(tray, WM_COMMAND, IDM_VIEWKEYS, 0);
            }
        }
        /* A BARE second instance exits SILENTLY now. The old "kageant is
         * already running" box treated it as a user error, but a bare
         * duplicate is an EXPECTED event on this fork: the MSI's Restart
         * Manager relaunches kageant.exe with no arguments after an upgrade,
         * and Windows' own restart-apps machinery does the same at login -
         * both while the autostart entry starts one too, so every upgrade or
         * restart popped the box at whoever logged in next. Keys or a
         * command on the line were always handed to the running agent and
         * exited quietly (that is the path above); the bare start now gets
         * the same quiet exit - the tray icon of the running agent is the
         * answer to "did it start?". KiTTY: 1 when an -h add, a -d or a
         * -D of the call failed. */
        return cli_exit;
    }

    /* Set up a system tray icon */
    AddTrayIcon(traywindow);
    /* KiTTY: [Agent] opensshpipe - the second listener, now that the tray
     * (for a "held" notice) and the agent log exist */
    kageant_opensshpipe_apply();
    /* KiTTY: running beside another program's "Pageant" window: name the
     * program - not when [Agent] leavepageantwindow wants exactly that
     * (the agent log's record 161 stays) */
    if (kageant_foreign_pid && !kageant_leavewindow_on()) {
        char *text = kageant_foreign_text(KT_KA_FOREIGN_BESIDE_FMT);
        kitty_notice_show(KT_KA_FOREIGN_TITLE, text, KAGEANT_NOTICE_WARN,
                          kageant_notice_seconds(15), traywindow, 0);
        sfree(text);
    }
    /* KiTTY: the startup load ran BEFORE this icon existed, so anything it
     * refused could not reach the tooltip then. Compose it once here, or a key
     * held back at login would be missing from the one surface that is meant to
     * still be true hours later. */
    kageant_refresh_tray_tip();
    kageant_notify_startup_missing();
    /* KiTTY: if the in-memory key protection is not working, say so NOW,
     * once - and the tray tip above carries it for as long as it holds. */
    kageant_warn_unprotected_memory();
    /* KiTTY: the 1-second heartbeat that expires ssh-add -t keys and
     * re-encrypts idle ones. Only the primary instance (which owns
     * traywindow) runs it, and only while there is something to time - see
     * kageant_tick_sync. */
    kageant_tick_arm_hook = kageant_tick_sync;
    kageant_tick_sync();
    kageant_idle_install();      /* the idle re-encrypt rides the same tick */

    /* Accelerators used: qdktoslncugax. KiTTY: adding keys, removing and
     * re-encrypting them all live in the key window (its buttons and its
     * right-click menu), help too - the tray keeps what is reached without
     * opening it. */
    systray_menu = CreatePopupMenu();
    if (putty_path) {
        session_menu = CreateMenu();
        AppendMenu(systray_menu, MF_ENABLED, IDM_PUTTY, KT_KA_MENU_QUICK_CONNECT);
        AppendMenu(systray_menu, MF_POPUP | MF_ENABLED,
                   (UINT_PTR) session_menu, "Save&d Sessions");
        AppendMenu(systray_menu, MF_SEPARATOR, 0, 0);
    }
    AppendMenu(systray_menu, MF_ENABLED, IDM_VIEWKEYS, KT_KA_MENU_AGENT_KEYS);
    AppendMenu(systray_menu, MF_SEPARATOR, 0, 0);
    /* KiTTY: the agent lock - its text is set each time the menu opens */
    AppendMenu(systray_menu, MF_ENABLED, IDM_AGENTLOCK, KT_KA_MENU_LOCK);
    AppendMenu(systray_menu, MF_SEPARATOR, 0, 0);
    /* KiTTY: opt-in Windows OpenSSH integration (default off). */
    AppendMenu(systray_menu, MF_ENABLED |
               (kageant_openssh_get() ? MF_CHECKED : MF_UNCHECKED),
               IDM_OPENSSH_INTEGRATION, KT_KA_MENU_OPENSSH);
    /* KiTTY: two separate things, one each. "Start at login" is an artifact
     * (Run entry or Startup shortcut, verified to be THIS kageant); "load
     * remembered keys" is a stored flag. They used to share one command, so
     * neither could be had without the other. */
    AppendMenu(systray_menu, MF_ENABLED |
               (kageant_autostart_active() ? MF_CHECKED : MF_UNCHECKED),
               IDM_LOAD_ON_STARTUP, KT_KA_MENU_START_AT_LOGIN);
    AppendMenu(systray_menu, MF_ENABLED |
               (kageant_startup_get() ? MF_CHECKED : MF_UNCHECKED),
               IDM_LOAD_KEYS, KT_KA_MENU_LOAD_KEYS);
    /* KiTTY: opt-in (default on) tray balloon when a key is used to sign. */
    AppendMenu(systray_menu, MF_ENABLED |
               (kageant_notify_get() ? MF_CHECKED : MF_UNCHECKED),
               IDM_NOTIFY_KEYUSE, KT_KA_MENU_NOTIFY);
    /* KiTTY: opt-in (default off) yes/no prompt before any key may sign
     * (classic [Agent] askconfirmation; per-key comment opt-in still works). */
    AppendMenu(systray_menu, MF_ENABLED |
               (kageant_confirm_get() ? MF_CHECKED : MF_UNCHECKED),
               IDM_CONFIRM_KEYUSE, KT_KA_MENU_CONFIRM);
    AppendMenu(systray_menu, MF_ENABLED,
               IDM_RESUME_CONFIRM, KT_KA_MENU_RESUME);
    /* KiTTY: the same [Agent] settings dialog the key list window opens,
     * reachable straight from the tray. */
    AppendMenu(systray_menu, MF_ENABLED, IDM_SETTINGS, KT_KA_MENU_SETTINGS);
    AppendMenu(systray_menu, MF_ENABLED, IDM_AUDITLOG, KT_KA_MENU_AGENT_LOG);
    AppendMenu(systray_menu, MF_SEPARATOR, 0, 0);
    AppendMenu(systray_menu, MF_ENABLED, IDM_ABOUT, KT_MENU_ABOUT);
    AppendMenu(systray_menu, MF_SEPARATOR, 0, 0);
    AppendMenu(systray_menu, MF_ENABLED, IDM_CLOSE, KT_MENU_EXIT);
    initial_menuitems_count = GetMenuItemCount(session_menu);

    /* Set the default menu item. */
    SetMenuDefaultItem(systray_menu, IDM_VIEWKEYS, false);

    ShowWindow(traywindow, SW_HIDE);

    /* KiTTY: land the user on the key list when there is nothing to work
     * with yet - started with -noload, or a fresh agent with no keys loaded
     * and none waiting on absent media (a new install). Beats hunting for the
     * tray icon to add the first key. */
    if (!already_running && !show_keylist_on_startup &&
        (kageant_noload() ||
         (pageant_count_ssh1_keys() + pageant_count_ssh2_keys() == 0 &&
          kageant_pending_count() == 0)))
        show_keylist_on_startup = true;

    /* Open the visible key list window, if we've been asked to. */
    if (show_keylist_on_startup)
        create_keylist_window();

    /* KiTTY: the first look at the stored update answer, a moment after the
     * start (its own notices come first); the timer re-arms itself daily. */
    if (traywindow)
        SetTimer(traywindow, TID_UPDATE_LOOK, KAGEANT_UPDATE_FIRST_MS, NULL);

    /*
     * Main message loop.
     */
    while (true) {
        int n;

        HandleWaitList *hwl = get_handle_wait_list();

        DWORD timeout = toplevel_callback_pending() ? 0 : INFINITE;
        n = MsgWaitForMultipleObjects(hwl->nhandles, hwl->handles, false,
                                      timeout, QS_ALLINPUT);

        if ((unsigned)(n - WAIT_OBJECT_0) < (unsigned)hwl->nhandles)
            handle_wait_activate(hwl, n - WAIT_OBJECT_0);
        handle_wait_list_free(hwl);

        while (sw_PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT)
                goto finished;         /* two-level break */

            kageant_modal_watch(true);   /* KiTTY: requests served in a modal loop */
            bool dialog_msg =
                (IsWindow(keylist) && IsDialogMessage(keylist, &msg)) ||
                (IsWindow(aboutbox) && IsDialogMessage(aboutbox, &msg)) ||
                (IsWindow(auditview) && IsDialogMessage(auditview, &msg)) ||
                (IsWindow(nonmodal_passphrase_hwnd) &&
                 IsDialogMessage(nonmodal_passphrase_hwnd, &msg));
            if (!dialog_msg) {
                TranslateMessage(&msg);
                DispatchMessage(&msg);
            }
            kageant_modal_watch(false);
        }

        run_toplevel_callbacks();
        /* KiTTY: a window closed during a key file decryption: closed here,
         * every handler and prompt of that job ended */
        kitty_busy_input_post_closes();
    }
  finished:

    /* KiTTY: the agent going DOWN is an audit event too - every graceful
     * exit path funnels through here. (A force-kill cannot log, by nature;
     * the next start line brackets the gap.) */
    kitty_audit("agent", "result", "stop", (const char *)NULL);
    kitty_audit_chain_end();   /* KiTTY: the stop anchor, the run key wiped */
    if (traywindow)
        kageant_wts_register(traywindow, false);   /* KiTTY: session lock events */

    /* Clean up the system tray icon */
    {
        NOTIFYICONDATA tnid;

        tnid.cbSize = sizeof(NOTIFYICONDATA);
        tnid.hWnd = traywindow;
        tnid.uID = 1;

        Shell_NotifyIcon(NIM_DELETE, &tnid);

        DestroyMenu(systray_menu);
    }

    if (keypath)
        filereq_saved_dir_free(keypath);

    if (openssh_config_file) {
        /*
         * Leave this file around, but empty it, so that it doesn't
         * refer to a pipe we aren't listening on any more.
         */
        FILE *fp = f_open(openssh_config_file, "w", true);
        if (fp)
            fclose(fp);
    }

    /* KiTTY: same for the toggle-managed kageant.conf - empty it on exit so a
     * lingering Include doesn't point ssh at a pipe we no longer serve. */
    if (kageant_openssh_get()) {
        char *kc = kageant_ssh_path("kageant.conf");
        if (kc) {
            FILE *fp = fopen(kc, "wb");
            if (fp) fclose(fp);
            sfree(kc);
        }
    }

    cleanup_exit(msg.wParam);
    return msg.wParam;                 /* just in case optimiser complains */
}
