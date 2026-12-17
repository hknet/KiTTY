/*
 * kitty_kageant_audit.c - kageant's audit log: whether it is on, how big and
 * how many files to keep, where it lives, its one-time setup, and the
 * per-request line each mutating agent operation writes through it. Split
 * from kitty_pageant.c; the settings helpers it shares with that file are
 * declared in kitty_pageant_int.h.
 */
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>

#include "putty.h"
#include "pageant.h"

#include <shellapi.h>

#include "kitty_pageant.h"
#include "kitty_pageant_int.h"      /* what kitty_pageant.c and its split-off files share */
#include "kitty_kageant_openssh.h"  /* the Windows OpenSSH client integration */
#include "kitty_notice.h"   /* KiTTY: near-the-clock notice window (not a balloon) */
#include "kitty_inifile.h"
#include "kitty_globalsettings.h"   /* a policy key's value is not written over */

/* KiTTY: notice accents. Kitty's own notices are green (workplace proxy), so
 * kageant uses two distinct colours: an amber WARNING for key-load problems,
 * and a blue INFO for key use - recognisably kageant, not a stray kitty
 * notice, and not confusable with a warning. */
#include "kitty_startup_shortcut.h"
#include "kitty_protkey.h"  /* kitty_protkey_available: the unprotected-memory warning */
#include "kitty_hello.h"    /* Windows Hello presence check (confirm gating) */
#include "kitty_hello_keys.h"  /* Hello-protected keys: the sidecar test */
#include "kitty_auditlog.h" /* the audit log's file sink */
#include "kitty_kageant_dest.h" /* a session-bind destination as the log writes it */
#include "kitty_kageant_rules.h" /* a key's destination rules for event 110 */
#include "kitty_theme.h"    /* KITTY_THEME_* preference values */
#include "ssh.h"

#include "kitty_oldwin.h"   /* APIs newer than the oldest Windows we load on */
#include "kitty_oldwin_reg.h"   /* XP: RegDeleteTree/RegGetValue via oldwin */
#include "kitty_text.h"     /* shared captions */
#include "kitty_inikeys.h"  /* KI_*: the kitty.ini key names */
#include "kitty_gui.h"
#include "kitty_atomicfile.h"  /* kitty_write_file_whole: the Event Viewer view file */
#include "kitty_winkeys.h"   /* Windows' own keys */
int kageant_audit_get(void)
{
    return kageant_bool_get(KI_AGENT_AGENTLOG, "AgentLog", 1);
}
int kageant_audit_set(int on)
{
    int ok;
    /* the change on the record before it takes effect: an anchor in the
     * file and in the Windows Event Log (switching the log off is the last
     * record of that stretch) */
    if ((on ? 1 : 0) != (kageant_audit_get() ? 1 : 0))
        kitty_audit_chain_config(on ? "agentlog=yes" : "agentlog=no");
    ok = kageant_setting_write(KI_AGENT_AGENTLOG, on ? "yes" : "no",
                               "AgentLog", on ? 1 : 0);
    kageant_audit_setup();
    return ok;
}

/* The knobs, for the settings dialog. Same defaults and clamps as the
 * setup below - one source of truth for the ranges would be nicer, but
 * these two sites are three lines apart and use the same numbers. */
int kageant_audit_maxkb_get(void)
{
    return kageant_int_setting(KI_AGENT_AGENTLOGMAXKB, "AgentLogMaxKB",
                               KAGEANT_AGENTLOG_KB_DEFAULT, 16, 1048576);
}
int kageant_audit_keep_get(void)
{
    return kageant_int_setting(KI_AGENT_AGENTLOGKEEP, "AgentLogKeep",
                               KAGEANT_AGENTLOG_KEEP_DEFAULT, 1, 99);
}
int kageant_audit_expire_get(void)
{
    return kageant_int_setting(KI_AGENT_AGENTLOGEXPIREDAYS, "AgentLogExpireDays",
                               KAGEANT_AGENTLOG_DAYS_DEFAULT, 0, 3650);
}
char *kageant_audit_pathsetting_dup(void)
{
    return kageant_setting_str_dup(KI_AGENT_AGENTLOGPATH, "AgentLogPath");
}

/*
 * [Agent] agentlogsink = file | eventlog | both. An explicit value always
 * wins. Without one the sink follows the installation: the system-wide
 * installer registers the KiTTY++_Agent event log, and where it exists
 * the records go to the file AND that log; elsewhere (per-user install,
 * portable copy) to the file only. The probe runs once per process, so the
 * default is decided when kageant starts.
 */
#define KAGEANT_EVENTLOG_KEY \
    "SYSTEM\\CurrentControlSet\\Services\\EventLog\\" KITTY_AUDIT_EVENT_LOG

int kageant_audit_eventlog_exists(void)
{
    static int exists = -1;
    if (exists < 0)
        exists = kitty_winkey_exists(HKEY_LOCAL_MACHINE, KAGEANT_EVENTLOG_KEY, 0);
    return exists;
}

int kageant_audit_sink_explicit(void)
{
    char *buf = kageant_setting_str_dup(KI_AGENT_AGENTLOGSINK, "AgentLogSink");
    int sinks = -1;                          /* unknown text: the default */
    if (!buf)
        return -1;
    if (!stricmp(buf, "file"))
        sinks = KITTY_AUDIT_SINK_FILE;
    else if (!stricmp(buf, "eventlog"))
        sinks = KITTY_AUDIT_SINK_EVENTLOG;
    else if (!stricmp(buf, "both"))
        sinks = KITTY_AUDIT_SINK_FILE | KITTY_AUDIT_SINK_EVENTLOG;
    sfree(buf);
    return sinks;
}

int kageant_audit_sink_get(void)
{
    int s = kageant_audit_sink_explicit();
    if (s > 0)
        return s;
    return kageant_audit_eventlog_exists() ?
        KITTY_AUDIT_SINK_FILE | KITTY_AUDIT_SINK_EVENTLOG :
        KITTY_AUDIT_SINK_FILE;
}

int kageant_audit_sink_set(int sinks)
{
    const char *s =
        sinks == KITTY_AUDIT_SINK_EVENTLOG ? "eventlog" :
        sinks == (KITTY_AUDIT_SINK_FILE | KITTY_AUDIT_SINK_EVENTLOG) ?
                                             "both" : "file";
    int ok;
    if (sinks != kageant_audit_sink_get()) {
        char *v = dupprintf("agentlogsink=%s", s);
        kitty_audit_chain_config(v);
        sfree(v);
    }
    ok = kageant_setting_str_set(KI_AGENT_AGENTLOGSINK, "AgentLogSink", s);
    kageant_audit_setup();
    return ok;
}

/*
 * Event Viewer on a custom view of the agent's events: the source
 * KiTTY++_agent in the KiTTY++_Agent log (only when that log exists - a
 * query naming a missing log fails the whole view) and in the Application
 * log, where the source lands unregistered. The view is a file in the temp
 * folder handed to eventvwr /v: (Vista on); Windows XP's Event Viewer takes
 * no view, so there - or when the view cannot be written or started - the
 * Event Viewer opens plainly.
 */
void kageant_eventviewer_open(HWND owner)
{
    char view[1024];
    char *tmp = kitty_temp_path_dup();
    int len;

    len = snprintf(view, sizeof(view),
        "<ViewerConfig><QueryConfig><QueryParams><UserQuery/></QueryParams>"
        "<QueryNode><Name>" KITTY_AUDIT_EVENT_SOURCE "</Name><QueryList>"
        "<Query Id=\"0\" Path=\"Application\">%s"
        "<Select Path=\"Application\">"
        "*[System[Provider[@Name='" KITTY_AUDIT_EVENT_SOURCE "']]]</Select>"
        "</Query></QueryList></QueryNode></QueryConfig></ViewerConfig>",
        kageant_audit_eventlog_exists() ?
        "<Select Path=\"" KITTY_AUDIT_EVENT_LOG "\">"
        "*[System[Provider[@Name='" KITTY_AUDIT_EVENT_SOURCE "']]]</Select>" :
        "");
    if (LOBYTE(LOWORD(GetVersion())) >= 6 && tmp &&
        len > 0 && len < (int)sizeof(view)) {
        char *path = dupprintf("%sKiTTYpp-agent-events.xml", tmp);
        char *args = dupprintf("/v:\"%s\"", path);
        int shown = kitty_write_file_whole(path, view, (size_t)len) &&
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

void kageant_audit_cfg_set(const char *path, int maxkb, int keep,
                           int expiredays)
{
    char num[16];
    if (maxkb < 16) maxkb = 16;
    if (maxkb > 1048576) maxkb = 1048576;
    if (keep < 1) keep = 1;
    if (keep > 99) keep = 99;
    if (expiredays < 0) expiredays = 0;
    if (expiredays > 3650) expiredays = 3650;
    {
        char *was = kageant_audit_pathsetting_dup();
        if (strcmp(was ? was : "", path ? path : "")) {
            char *v = dupprintf("agentlogpath=%s", path ? path : "");
            kitty_audit_chain_config(v);
            sfree(v);
        }
        sfree(was);
    }
    /* the set's values a policy key holds are left alone: kageant_setting_write
     * refuses them itself (KITTY_POLICY_REFUSED). The path is checked here
     * as either type, kageant_setting_str_set only as a string. */
    if (!kitty_settings_policy_source("AgentLogPath", -1))
        kageant_setting_str_set(KI_AGENT_AGENTLOGPATH, "AgentLogPath",
                                path ? path : "");
    snprintf(num, sizeof(num), "%d", maxkb);
    kageant_setting_write(KI_AGENT_AGENTLOGMAXKB, num, "AgentLogMaxKB", maxkb);
    snprintf(num, sizeof(num), "%d", keep);
    kageant_setting_write(KI_AGENT_AGENTLOGKEEP, num, "AgentLogKeep", keep);
    snprintf(num, sizeof(num), "%d", expiredays);
    kageant_setting_write(KI_AGENT_AGENTLOGEXPIREDAYS, num,
                          "AgentLogExpireDays", expiredays);
    kageant_audit_setup();
}

/* Resolve the log path and (re)configure the sink. Portable installs log
 * beside their kitty.ini; registry-mode installs under
 * %LOCALAPPDATA%\kapper.net\KiTTY; [Agent] auditlogpath overrides both. */
/*
 * Where the log goes when [Agent] agentlogpath is not set. Split out of
 * kageant_audit_setup() so the settings dialog can SHOW this path: the File
 * box is empty in the default case, and an empty box that reads "blank =
 * default" shows nobody where the file actually is.
 *
 * `create` is what separates the two callers. The setup path wants the
 * directory to exist because it is about to write there; the dialog only
 * wants the string, and must not create directories as a side effect of
 * being opened.
 */
/* An environment variable whole, NULL when not set or empty (sfree it). */
static char *kageant_env_dup(const char *name)
{
    DWORD need = GetEnvironmentVariableA(name, NULL, 0), n;
    int tries;
    for (tries = 0; need && tries < 4; tries++) {
        char *buf = snewn(need, char);
        n = GetEnvironmentVariableA(name, buf, need);
        if (n > 0 && n < need)
            return buf;
        sfree(buf);
        need = n;                            /* 0: gone; else it grew */
    }
    return NULL;
}

char *kageant_audit_default_path_dup(int create)
{
    const char *ini;
    char *base;

    /* A portable install logs beside its kitty.ini, so the whole install
     * stays on the stick. */
    if (!kitty_inifile_registry_authoritative() &&
        (ini = kitty_inifile_file()) != NULL) {
        const char *sl = strrchr(ini, '\\');
        if (sl)
            return dupprintf("%.*s\\kageant.log", (int)(sl - ini), ini);
    }
    if ((base = kageant_env_dup("LOCALAPPDATA")) != NULL) {
        char *dir = dupprintf("%s\\kapper.net", base), *out;
        if (create)
            CreateDirectoryA(dir, NULL);
        sfree(dir);
        dir = dupprintf("%s\\kapper.net\\KiTTY", base);
        if (create)
            CreateDirectoryA(dir, NULL);
        out = dupprintf("%s\\kageant.log", dir);
        sfree(dir);
        sfree(base);
        return out;
    }
    return NULL;
}

void kageant_audit_setup(void)
{
    char *path = kageant_audit_pathsetting_dup();
    if (path) {
        /* agentlogpath= may name a folder not made yet: made with its
         * parents, else every record of the file sink is lost */
        char *d = dupstr(path), *sl = strrchr(d, '\\');
        if (sl && sl != d) {
            *sl = '\0';
            kitty_make_folder(d);
        }
        sfree(d);
    } else
        path = kageant_audit_default_path_dup(1);
    /* The on/off switch governs both sinks; a missing path only silences
     * the file (kitty_audit_enabled). */
    kitty_audit_set_sinks(kageant_audit_sink_get());
    kitty_audit_configure(
        path, kageant_audit_get(),
        kageant_audit_maxkb_get(), kageant_audit_keep_get(),
        kageant_audit_expire_get());
    sfree(path);
}

/* Best-effort requester identity for the log: the exe base name AND its
 * full path behind a pid - the base name is what the first-level view
 * shows, the full path is the audit-trail fact ("which ssh.exe?"). */
/* Both NULL when unknown; sfree them. */
static void kageant_req_name(unsigned long pid, char **base_out,
                             char **path_out)
{
    HANDLE h;
    *base_out = *path_out = NULL;
    if (!pid)
        return;
    h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
    if (h) {
        char *path = kitty_process_image_path_dup(h);
        if (path && path[0]) {
            const char *base = strrchr(path, '\\');
            *base_out = dupstr(base ? base + 1 : path);
            *path_out = path;
        } else {
            sfree(path);
        }
        CloseHandle(h);
    }
}

/* kageant_req_path_hook (pageant.h): the program behind a request, for the
 * origin of a rule set over the pipe. NULL when not known. */
char *kageant_req_path_dup(unsigned long pid)
{
    char *base, *path;
    kageant_req_name(pid, &base, &path);
    sfree(base);
    return path;
}

/* Event 152: a key decrypted (result done, failed - a wrong passphrase -
 * or cancelled); trigger first-use (the prompt a signature opened, pid =
 * its requester) or gui (the key list's Decrypt). Never the passphrase. */
void kageant_audit_decrypt(const char *fp, const char *comment,
                           const char *result, const char *trigger,
                           unsigned long pid)
{
    char *req, *reqpath, pidbuf[16];
    kageant_req_name(pid, &req, &reqpath);
    snprintf(pidbuf, sizeof(pidbuf), "%lu", pid);
    kitty_audit("decrypt", "fp", fp, "comment", comment, "result", result,
                "trigger", trigger, "req", req, "reqpath", reqpath,
                "pid", pid ? pidbuf : NULL, (const char *)NULL);
    sfree(req);
    sfree(reqpath);
}

/* A refused request (kageant_refused_hook): ev "request", result
 * "refused", the agent core's reason as written, and on a connection that
 * sent a session-bind its destination. Event ID 103. Under the same
 * switch as every other line (kitty_audit_enabled). */
void kageant_audit_refused(const char *reason, unsigned long pid,
                           const struct kageant_dest *d)
{
    char *dest = NULL, *fwd = NULL;
    if (kitty_audit_enabled())
        kageant_dest_fields(d, &dest, &fwd);
    kageant_audit_use_dest("request", NULL, NULL, "refused", reason, pid,
                           dest, fwd);
    sfree(dest);
    sfree(fwd);
}

/* A session-bind verified and recorded (kageant_bind_hook): ev
 * "session-bind", result "accepted", dest the host key it binds (with a
 * host name when one is found), forwarding yes when the client bound it
 * for agent forwarding. A refused one is a refused request
 * (kageant_audit_refused). Event ID 102. */
void kageant_audit_bind(ptrlen hostkey, bool forwarding, unsigned long pid)
{
    char *req, *reqpath, *dest, pidbuf[16];
    if (!kitty_audit_enabled())
        return;                 /* the host name lookup only for a record */
    dest = kageant_dest_hostkey_text(hostkey);
    kageant_req_name(pid, &req, &reqpath);
    snprintf(pidbuf, sizeof(pidbuf), "%lu", pid);
    kitty_audit("session-bind", "result", "accepted", "dest", dest,
                "forwarding", forwarding ? "yes" : "no",
                "req", req, "reqpath", reqpath,
                "pid", pid ? pidbuf : NULL, (const char *)NULL);
    sfree(dest);
    sfree(req);
    sfree(reqpath);
}

/* Event 104: a request refused because of the key's destination rules
 * (kageant_restricted_hook): result sign-refused or remove-refused, reason
 * the token, the connection's session-binds as dest and fwd, rule the
 * key's rules as text. */
void kageant_audit_restricted(const char *fp, const char *comment,
                              const char *result, const char *reason,
                              unsigned long pid, const struct kageant_dest *d,
                              const char *rule)
{
    char *req, *reqpath, *dest = NULL, *fwd = NULL, pidbuf[16];
    if (!kitty_audit_enabled())
        return;                 /* the host name lookup only for a record */
    kageant_dest_fields(d, &dest, &fwd);
    kageant_req_name(pid, &req, &reqpath);
    snprintf(pidbuf, sizeof(pidbuf), "%lu", pid);
    kitty_audit("restricted", "fp", fp, "comment", comment, "result", result,
                "reason", reason, "req", req, "reqpath", reqpath,
                "pid", pid ? pidbuf : NULL, "dest", dest, "fwd", fwd,
                "rule", rule, (const char *)NULL);
    sfree(dest);
    sfree(fwd);
    sfree(req);
    sfree(reqpath);
}

/* Event 110: a key added - by the window (reason gui), the command line
 * (cmdline) or a program (ipc, pid its process) - with the key's
 * destination rules when it has any (restrict). */
void kageant_audit_add(const char *fp, const char *comment,
                       const char *reason, unsigned long pid,
                       const char *path)
{
    char *req, *reqpath, *rules, pidbuf[16];
    rules = kageant_rules_text_for_fp(fp);
    kageant_req_name(pid, &req, &reqpath);
    snprintf(pidbuf, sizeof(pidbuf), "%lu", pid);
    kitty_audit("add", "fp", fp, "comment", comment, "result", "done",
                "reason", reason, "req", req, "reqpath", reqpath,
                "pid", pid ? pidbuf : NULL, "path", path, "restrict", rules,
                (const char *)NULL);
    sfree(rules);
    sfree(req);
    sfree(reqpath);
}

/* Event 116: a key's destination rules changed or left alone - the rule
 * editor's OK (result changed, reason gui, the program kageant itself), or
 * kageant -R (rules-remove-v00: result removed or refused, reason cli, the
 * program behind the request). restrict = the key's rules now: rules_now,
 * or NULL for what the rule store holds (empty when it holds none). */
void kageant_audit_rules_ex(const char *fp, const char *comment,
                            const char *result, const char *reason,
                            unsigned long pid, const char *rules_now)
{
    char *req, *reqpath, *rules, pidbuf[16];
    rules = rules_now ? dupstr(rules_now) : kageant_rules_text_for_fp(fp);
    kageant_req_name(pid, &req, &reqpath);
    snprintf(pidbuf, sizeof(pidbuf), "%lu", pid);
    kitty_audit("rules", "fp", fp, "comment", comment, "result", result,
                "reason", reason, "req", req, "reqpath", reqpath,
                "pid", pid ? pidbuf : NULL, "restrict", rules ? rules : "",
                (const char *)NULL);
    sfree(rules);
    sfree(req);
    sfree(reqpath);
}

void kageant_audit_rules(const char *fp, const char *comment)
{
    kageant_audit_rules_ex(fp, comment, "changed", "gui",
                           GetCurrentProcessId(), NULL);
}

/* One sign/confirm-shaped audit line; pid 0 drops the requester fields. */
void kageant_audit_use(const char *ev, const char *fp,
                              const char *comment, const char *result,
                              const char *reason, unsigned long pid)
{
    kageant_audit_use_dest(ev, fp, comment, result, reason, pid, NULL, NULL);
}

/* The same with a session-bind's destination (kageant_dest_fields): dest
 * the server the login is for, fwd the agent forwarding hops; NULL leaves
 * the field out. */
void kageant_audit_use_dest(const char *ev, const char *fp,
                            const char *comment, const char *result,
                            const char *reason, unsigned long pid,
                            const char *dest, const char *fwd)
{
    kageant_audit_use_holder(ev, fp, comment, result, reason, pid, dest, fwd,
                             NULL);
}

/* The same for sign and confirm with the agent holding a forwarded key:
 * then the record is forward-sign (165) or forward-confirm (166) with the
 * target and the program serving it. NULL: kageant's own key, sign (100)
 * or confirm (101). */
void kageant_audit_use_holder(const char *ev, const char *fp,
                              const char *comment, const char *result,
                              const char *reason, unsigned long pid,
                              const char *dest, const char *fwd,
                              const struct kageant_holder *h)
{
    char *req, *reqpath, pidbuf[16];
    if (h && h->target)
        ev = !strcmp(ev, "sign") ? "forward-sign" : "forward-confirm";
    else
        h = NULL;
    kageant_req_name(pid, &req, &reqpath);
    snprintf(pidbuf, sizeof(pidbuf), "%lu", pid);
    kitty_audit(ev, "fp", fp, "comment", comment, "result", result,
                "reason", reason, "req", req, "reqpath", reqpath,
                "pid", pid ? pidbuf : NULL, "dest", dest, "fwd", fwd,
                "target", h ? h->target : NULL,
                "program", h ? h->program : NULL, (const char *)NULL);
    sfree(req);
    sfree(reqpath);
}
