/*
 * Backend to run a Windows console session using ConPTY.
 */

#include <stdio.h>
#include <stdlib.h>
#include <limits.h>

#include "putty.h"

#include <windows.h>
#include <consoleapi.h>
#include <tlhelp32.h>
#include "../kitty/kitty_oldwin_reg.h"   /* XP: post-XP APIs via oldwin */
#include "../kitty/kitty_text.h"         /* KiTTY: the Local type's texts */
#include "../kitty/kitty_oldwin.h"        /* KiTTY: kitty_module_path_dup */
#include "../kitty/kitty_selfstart.h"     /* KiTTY: the file identity check */
#include "../kitty/kitty_termenv.h"       /* KiTTY: the session's variables */
#include "../kitty/kitty_envblock.h"      /* KiTTY: the program's environment */

/*
 * KiTTY: this backend is the "Local" connection type of kitty.exe
 * (PROT_CONPTY, Protocol=conpty), built into the kitty targets only.
 */

/* %VAR% expanded once. An unknown %name% stays as typed. */
static wchar_t *conpty_expand_env(const wchar_t *in)
{
    DWORD need = ExpandEnvironmentStringsW(in, NULL, 0);
    wchar_t *out;

    if (!need)
        return dupwcs(in);
    out = snewn(need, wchar_t);
    if (!ExpandEnvironmentStringsW(in, out, need)) {
        sfree(out);
        return dupwcs(in);
    }
    return out;
}

/* KiTTY: the program's environment. kitty.exe's own with the session's
 * variables: Connection > Login > Environment plus COLORTERM /
 * TERM_PROGRAM ([KiTTY] sendtermenv, kitty_termenv.h). Empty value: the
 * variable removed. Each variable set: added to WSLENV with /u. NULL when
 * nothing is set or removed: the program inherits kitty.exe's environment. */
static wchar_t *conpty_env_block(Conf *conf)
{
    KittyTermEnvList *env = kitty_termenv_list_new(conf);
    size_t nraw = 0, nset = 0, ndel = 0, i;
    wchar_t **sn, **sv, **dn, *inherited, *block = NULL;
    char *key, *val;

    for (val = conf_get_str_strs(conf, CONF_environmt, NULL, &key);
         val != NULL;
         val = conf_get_str_strs(conf, CONF_environmt, key, &key))
        nraw++;
    sn = snewn(env->n + 1, wchar_t *);
    sv = snewn(env->n + 1, wchar_t *);
    dn = snewn(nraw + 1, wchar_t *);
    for (i = 0; i < env->n; i++)
        if (*env->values[i]) {
            sn[nset] = dup_mb_to_wc(CP_ACP, env->names[i]);
            sv[nset] = dup_mb_to_wc(CP_ACP, env->values[i]);
            nset++;
        }
    /* the session's empty values, COLORTERM / TERM_PROGRAM included (the
     * merge drops those two from the list) */
    for (val = conf_get_str_strs(conf, CONF_environmt, NULL, &key);
         val != NULL && ndel < nraw;
         val = conf_get_str_strs(conf, CONF_environmt, key, &key))
        if (!*val)
            dn[ndel++] = dup_mb_to_wc(CP_ACP, key);
    kitty_termenv_list_free(env);

    if (nset || ndel) {
        size_t len = 0;
        inherited = GetEnvironmentStringsW();
        block = kitty_envblock_new(inherited,
                                   (const wchar_t *const *)sn,
                                   (const wchar_t *const *)sv, nset,
                                   (const wchar_t *const *)dn, ndel, &len);
        if (inherited)
            FreeEnvironmentStringsW(inherited);
    }
    for (i = 0; i < nset; i++) {
        sfree(sn[i]);
        burnwcs(sv[i]);
    }
    for (i = 0; i < ndel; i++)
        sfree(dn[i]);
    sfree(sn);
    sfree(sv);
    sfree(dn);
    return block;
}

char *conpty_program_name(Conf *conf)
{
    const char *p = conf_get_str_ambi(conf, CONF_local_cmd, NULL);
    const char *start, *end;

    while (*p == ' ' || *p == '\t')
        p++;
    if (!*p)
        return dupstr("cmd.exe");
    if (*p == '"') {
        start = ++p;
        end = strchr(p, '"');
        if (!end)
            end = p + strlen(p);
    } else {
        start = p;
        end = p + strcspn(p, " \t");
    }
    if (end == start)
        return dupstr("cmd.exe");
    return dupprintf("%.*s", (int)(end - start), start);
}

typedef struct ConPTY ConPTY;
struct ConPTY {
    HPCON pseudoconsole;
    HANDLE outpipe, inpipe, hprocess;
    struct handle *out, *in;
    HandleWait *subprocess;
    bool exited;
    bool hungup;                       /* KiTTY: SIGHUP closed the console */
    DWORD pid;                         /* KiTTY: the program, for Break */
    DWORD exitstatus;
    Seat *seat;
    LogContext *logctx;
    int bufsize;
    Backend backend;
};

DECL_WINDOWS_FUNCTION(static, HRESULT, CreatePseudoConsole,
                      (COORD, HANDLE, HANDLE, DWORD, HPCON *));
DECL_WINDOWS_FUNCTION(static, void, ClosePseudoConsole, (HPCON));
DECL_WINDOWS_FUNCTION(static, HRESULT, ResizePseudoConsole, (HPCON, COORD));

static bool init_conpty_api(void)
{
    static bool tried = false;
    if (!tried) {
        tried = true;
        HMODULE kernel32_module = load_system32_dll("kernel32.dll");
        GET_WINDOWS_FUNCTION(kernel32_module, CreatePseudoConsole);
        GET_WINDOWS_FUNCTION(kernel32_module, ClosePseudoConsole);
        GET_WINDOWS_FUNCTION(kernel32_module, ResizePseudoConsole);
    }

    return (p_CreatePseudoConsole != NULL &&
            p_ClosePseudoConsole != NULL &&
            p_ResizePseudoConsole != NULL);
}

static void conpty_terminate(ConPTY *conpty)
{
    if (conpty->out) {
        handle_free(conpty->out);
        conpty->out = NULL;
    }
    if (conpty->outpipe != INVALID_HANDLE_VALUE) {
        CloseHandle(conpty->outpipe);
        conpty->outpipe = INVALID_HANDLE_VALUE;
    }
    if (conpty->in) {
        handle_free(conpty->in);
        conpty->in = NULL;
    }
    if (conpty->inpipe != INVALID_HANDLE_VALUE) {
        CloseHandle(conpty->inpipe);
        conpty->inpipe = INVALID_HANDLE_VALUE;
    }
    if (conpty->subprocess) {
        delete_handle_wait(conpty->subprocess);
        conpty->subprocess = NULL;
        conpty->hprocess = INVALID_HANDLE_VALUE;
    }
    if (conpty->pseudoconsole != INVALID_HANDLE_VALUE) {
        p_ClosePseudoConsole(conpty->pseudoconsole);
        conpty->pseudoconsole = INVALID_HANDLE_VALUE;
    }
}

static void conpty_process_wait_callback(void *vctx)
{
    ConPTY *conpty = (ConPTY *)vctx;

    if (!GetExitCodeProcess(conpty->hprocess, &conpty->exitstatus))
        return;
    conpty->exited = true;

    /*
     * We can stop waiting for the process now.
     */
    if (conpty->subprocess) {
        delete_handle_wait(conpty->subprocess);
        conpty->subprocess = NULL;
        conpty->hprocess = INVALID_HANDLE_VALUE;
    }

    /*
     * Once the contained process exits, close the pseudo-console as
     * well. But don't close the pipes yet, since apparently
     * ClosePseudoConsole can trigger a final bout of terminal output
     * as things clean themselves up.
     */
    if (conpty->pseudoconsole != INVALID_HANDLE_VALUE) {
        p_ClosePseudoConsole(conpty->pseudoconsole);
        conpty->pseudoconsole = INVALID_HANDLE_VALUE;
    }
}

static size_t conpty_gotdata(
    struct handle *h, const void *data, size_t len, int err)
{
    ConPTY *conpty = (ConPTY *)handle_get_privdata(h);
    if (err || len == 0) {
        char *error_msg;

        /* KiTTY: after SIGHUP the end of output is expected. The program
         * gets CTRL_CLOSE_EVENT: its exit code is taken when it has ended
         * within 2 s. */
        if (!err && conpty->hungup && !conpty->exited &&
            conpty->hprocess != INVALID_HANDLE_VALUE &&
            WaitForSingleObject(conpty->hprocess, 2000) == WAIT_OBJECT_0 &&
            GetExitCodeProcess(conpty->hprocess, &conpty->exitstatus))
            conpty->exited = true;

        conpty_terminate(conpty);

        seat_notify_remote_exit(conpty->seat);

        if (!err && (conpty->exited || conpty->hungup)) {
            /*
             * The clean-exit case: our subprocess terminated, we
             * deleted the PseudoConsole ourself, and now we got the
             * expected EOF on the pipe.
             */
            return 0;
        }

        if (err)
            error_msg = dupprintf("Error reading from console pty: %s",
                                  win_strerror(err));
        else
            error_msg = dupprintf(
                "Unexpected end of file reading from console pty");

        logevent(conpty->logctx, error_msg);
        seat_connection_fatal(conpty->seat, "%s", error_msg);
        sfree(error_msg);

        return 0;
    } else {
        return seat_stdout(conpty->seat, data, len);
    }
}

static void conpty_sentdata(struct handle *h, size_t new_backlog, int err,
                            bool close)
{
    ConPTY *conpty = (ConPTY *)handle_get_privdata(h);
    if (err) {
        const char *error_msg = "Error writing to conpty device";

        conpty_terminate(conpty);

        seat_notify_remote_exit(conpty->seat);

        logevent(conpty->logctx, error_msg);

        seat_connection_fatal(conpty->seat, "%s", error_msg);
    } else {
        conpty->bufsize = new_backlog;
    }
}

static char *conpty_init(const BackendVtable *vt, Seat *seat,
                         Backend **backend_handle, LogContext *logctx,
                         Conf *conf, const char *host, int port,
                         char **realhost, bool nodelay, bool keepalive)
{
    ConPTY *conpty;
    char *err = NULL;

    HANDLE in_r = INVALID_HANDLE_VALUE;
    HANDLE in_w = INVALID_HANDLE_VALUE;
    HANDLE out_r = INVALID_HANDLE_VALUE;
    HANDLE out_w = INVALID_HANDLE_VALUE;

    HPCON pcon;
    bool pcon_needs_cleanup = false;

    STARTUPINFOEXW si;
    memset(&si, 0, sizeof(si));

    if (!init_conpty_api()) {
        err = dupprintf("Pseudo-console API is not available on this "
                        "Windows system");
        goto out;
    }

    if (!CreatePipe(&in_r, &in_w, NULL, 0)) {
        err = dupprintf("CreatePipe: %s", win_strerror(GetLastError()));
        goto out;
    }
    if (!CreatePipe(&out_r, &out_w, NULL, 0)) {
        err = dupprintf("CreatePipe: %s", win_strerror(GetLastError()));
        goto out;
    }

    COORD size;
    size.X = conf_get_int(conf, CONF_width);
    size.Y = conf_get_int(conf, CONF_height);

    HRESULT result = p_CreatePseudoConsole(size, in_r, out_w, 0, &pcon);
    if (FAILED(result)) {
        if (HRESULT_FACILITY(result) == FACILITY_WIN32)
            err = dupprintf("CreatePseudoConsole: %s",
                            win_strerror(HRESULT_CODE(result)));
        else
            err = dupprintf("CreatePseudoConsole failed: HRESULT=0x%08x",
                            (unsigned)result);
        goto out;
    }
    pcon_needs_cleanup = true;

    CloseHandle(in_r);
    in_r = INVALID_HANDLE_VALUE;
    CloseHandle(out_w);
    out_w = INVALID_HANDLE_VALUE;

    si.StartupInfo.cb = sizeof(si);

    SIZE_T attrsize = 0;
    InitializeProcThreadAttributeList(NULL, 1, 0, &attrsize);
    si.lpAttributeList = smalloc(attrsize);
    if (!InitializeProcThreadAttributeList(
            si.lpAttributeList, 1, 0, &attrsize)) {
        err = dupprintf("InitializeProcThreadAttributeList: %s",
                        win_strerror(GetLastError()));
        goto out;
    }
    if (!UpdateProcThreadAttribute(
            si.lpAttributeList,
            0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE,
            pcon, sizeof(pcon), NULL, NULL)) {
        err = dupprintf("UpdateProcThreadAttribute: %s",
                        win_strerror(GetLastError()));
        goto out;
    }

    PROCESS_INFORMATION pi;
    memset(&pi, 0, sizeof(pi));

    /* KiTTY: the program line and the start folder are the Local type's
     * own values (LocalCommand, LocalFolder), %VAR% expanded here, at the
     * start, so the stored text keeps its variables. */
    wchar_t *command, *folder = NULL;
    {
        bool utf8;
        const char *conf_cmd = conf_get_str_ambi(conf, CONF_local_cmd, &utf8);
        if (*conf_cmd) {
            wchar_t *typed = dup_mb_to_wc(utf8 ? CP_UTF8 : CP_ACP, conf_cmd);
            command = conpty_expand_env(typed);
            sfree(typed);
        } else {
            char *cmd = dupcat(get_system_dir(), "\\cmd.exe");
            command = dup_mb_to_wc(CP_ACP, cmd);
            sfree(cmd);
        }
        const char *conf_dir = conf_get_str_ambi(conf, CONF_local_folder,
                                                 &utf8);
        if (*conf_dir) {
            wchar_t *typed = dup_mb_to_wc(utf8 ? CP_UTF8 : CP_ACP, conf_dir);
            folder = conpty_expand_env(typed);
            sfree(typed);
        } else {
            /* No start folder: the user's profile folder, as Windows
             * Terminal starts its profiles. kitty.exe's own folder would
             * reach wsl.exe as a drive WSL may not mount ("Failed to
             * translate"). */
            folder = conpty_expand_env(L"%USERPROFILE%");
        }
    }
    wchar_t *envblock = conpty_env_block(conf);
    bool created_ok = CreateProcessW(NULL, command, NULL, NULL,
                                     false, EXTENDED_STARTUPINFO_PRESENT |
                                     (envblock ? CREATE_UNICODE_ENVIRONMENT
                                               : 0),
                                     envblock, folder, &si.StartupInfo, &pi);
    DWORD create_error = created_ok ? 0 : GetLastError();
    kitty_envblock_free(envblock);
    sfree(command);
    if (!created_ok) {
        if (folder && create_error == ERROR_DIRECTORY) {
            char *f = dup_wc_to_mb(CP_UTF8, folder, "?");
            err = dupprintf(KT_CONPTY_FOLDER_FAILED_FMT, f,
                            win_strerror(create_error));
            sfree(f);
        } else {
            err = dupprintf("CreateProcess: %s", win_strerror(create_error));
        }
        sfree(folder);
        goto out;
    }
    sfree(folder);

    /* No local authentication phase in this protocol */
    seat_set_trust_status(seat, false);

    conpty = snew(ConPTY);
    memset(conpty, 0, sizeof(ConPTY));
    conpty->pseudoconsole = pcon;
    pcon_needs_cleanup = false;
    conpty->outpipe = in_w;
    conpty->out = handle_output_new(in_w, conpty_sentdata, conpty, 0);
    in_w = INVALID_HANDLE_VALUE;
    conpty->inpipe = out_r;
    conpty->in = handle_input_new(out_r, conpty_gotdata, conpty, 0);
    out_r = INVALID_HANDLE_VALUE;
    conpty->subprocess = add_handle_wait(
        pi.hProcess, conpty_process_wait_callback, conpty);
    conpty->hprocess = pi.hProcess;
    conpty->pid = pi.dwProcessId;
    CloseHandle(pi.hThread);
    conpty->exited = false;
    conpty->exitstatus = 0;
    conpty->bufsize = 0;
    conpty->backend.vt = vt;
    *backend_handle = &conpty->backend;

    conpty->seat = seat;
    conpty->logctx = logctx;

    /* KiTTY: the title's host part (%%h, "<this> - KiTTY++"): the saved
     * session's name, else the program. What the program sets as its own
     * title arrives as the host title, combined by WinTitleCombine. */
    {
        const char *sn = conf_get_str(conf, CONF_sessionname);
        *realhost = (sn && *sn) ? dupstr(sn) : conpty_program_name(conf);
    }

    /*
     * Specials are always available.
     */
    seat_update_specials_menu(conpty->seat);

  out:
    if (in_r != INVALID_HANDLE_VALUE)
        CloseHandle(in_r);
    if (in_w != INVALID_HANDLE_VALUE)
        CloseHandle(in_w);
    if (out_r != INVALID_HANDLE_VALUE)
        CloseHandle(out_r);
    if (out_w != INVALID_HANDLE_VALUE)
        CloseHandle(out_w);
    if (pcon_needs_cleanup)
        p_ClosePseudoConsole(pcon);
    sfree(si.lpAttributeList);
    return err;
}

static void conpty_free(Backend *be)
{
    ConPTY *conpty = container_of(be, ConPTY, backend);

    conpty_terminate(conpty);
    expire_timer_context(conpty);
    sfree(conpty);
}

static void conpty_reconfig(Backend *be, Conf *conf)
{
}

static void conpty_send(Backend *be, const char *buf, size_t len)
{
    ConPTY *conpty = container_of(be, ConPTY, backend);

    if (conpty->out == NULL)
        return;

    conpty->bufsize = handle_write(conpty->out, buf, len);
}

static size_t conpty_sendbuffer(Backend *be)
{
    ConPTY *conpty = container_of(be, ConPTY, backend);
    return conpty->bufsize;
}

static void conpty_size(Backend *be, int width, int height)
{
    ConPTY *conpty = container_of(be, ConPTY, backend);
    COORD size;
    size.X = width;
    size.Y = height;
    p_ResizePseudoConsole(conpty->pseudoconsole, size);
}

/*
 * KiTTY: Break for a Local session. CTRL_BREAK_EVENT reaches the programs
 * of a console only from a process attached to that console. The
 * attaching process gets the event as well. kitty.exe therefore starts
 * itself as a short helper (-conpty-break <pid>) that attaches, sends the
 * event and ends. The Ctrl+Break key event through the pseudo-console
 * works on Windows 11 only: the Windows 10 console host drops it.
 */
static DWORD conpty_parent_of(DWORD pid)
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 pe;
    DWORD parent = 0;

    if (snap == INVALID_HANDLE_VALUE)
        return 0;
    pe.dwSize = sizeof(pe);
    if (Process32First(snap, &pe)) {
        do {
            if (pe.th32ProcessID == pid) {
                parent = pe.th32ParentProcessID;
                break;
            }
        } while (Process32Next(snap, &pe));
    }
    CloseHandle(snap);
    return parent;
}

static BOOL WINAPI conpty_break_absorb(DWORD type)
{
    return TRUE;                       /* the helper's own copy of Break */
}

/* -conpty-break <pid>: -1 when the command line is something else. The
 * event is sent only to a program started by the kitty.exe that started
 * this helper (both have the same parent). */
int conpty_break_helper(const char *cmdline)
{
    const char *p = cmdline;
    DWORD pid, caller;

    while (*p == ' ' || *p == '\t')
        p++;
    if (strncmp(p, "-conpty-break", 13) || (p[13] != ' ' && p[13] != '\t'))
        return -1;
    pid = strtoul(p + 14, NULL, 10);
    caller = conpty_parent_of(GetCurrentProcessId());
    if (!pid || !caller || conpty_parent_of(pid) != caller)
        return 1;
    FreeConsole();
    if (!AttachConsole(pid))
        return 1;
    SetConsoleCtrlHandler(conpty_break_absorb, TRUE);
    GenerateConsoleCtrlEvent(CTRL_BREAK_EVENT, 0);
    Sleep(200);
    FreeConsole();
    return 0;
}

static void conpty_send_break(ConPTY *conpty)
{
    char *exe, *cmd;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    HANDLE hold;

    if (!conpty->pid || conpty->exited)
        return;
    if ((exe = kitty_module_path_dup(NULL)) == NULL)
        return;
    cmd = dupprintf("\"%s\" -conpty-break %lu", exe,
                    (unsigned long)conpty->pid);
    memset(&si, 0, sizeof(si));
    si.cb = sizeof(si);
    if (!kitty_selfstart_check(exe, cmd, &hold)) {
        logevent(conpty->logctx, KT_CONPTY_BREAK_REFUSED_LOG);
    } else if (CreateProcessA(exe, cmd, NULL, NULL, false, 0, NULL, NULL,
                              &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
    kitty_selfstart_release(hold);
    sfree(cmd);
    sfree(exe);
}

/*
 * KiTTY: special commands of a Local session. A pseudo-console carries
 * characters and key events only: each entry sends the key a user would
 * type. A Linux program in WSL gets the signal from its terminal's
 * control character (Ctrl+C SIGINT, Ctrl+\ SIGQUIT, Ctrl+Z SIGTSTP),
 * a Windows console program a CTRL_C_EVENT. Break: conpty_send_break.
 */
static void conpty_special(Backend *be, SessionSpecialCode code, int arg)
{
    ConPTY *conpty = container_of(be, ConPTY, backend);
    const char *keys = NULL;

    switch (code) {
      case SS_BRK:
        conpty_send_break(conpty);
        return;
      case SS_SIGINT: case SS_IP: keys = "\003"; break;
      case SS_SIGQUIT: keys = "\034"; break;
      case SS_SUSP: keys = "\032"; break;
      case SS_EOF: keys = "\004"; break;
      case SS_EC: keys = "\177"; break;
      case SS_EL: keys = "\025"; break;
      case SS_SIGHUP:
        if (conpty->pseudoconsole != INVALID_HANDLE_VALUE) {
            conpty->hungup = true;
            logevent(conpty->logctx, KT_CONPTY_HANGUP_LOG);
            p_ClosePseudoConsole(conpty->pseudoconsole);
            conpty->pseudoconsole = INVALID_HANDLE_VALUE;
        }
        return;
      default:
        return;
    }
    conpty_send(be, keys, strlen(keys));
}

static const SessionSpecial *conpty_get_specials(Backend *be)
{
    static const SessionSpecial specials[] = {
        {KT_CONPTY_SPECIAL_BREAK, SS_BRK},
        {NULL, SS_SEP},
        {KT_CONPTY_SPECIAL_SIGINT, SS_SIGINT},
        {KT_CONPTY_SPECIAL_SIGQUIT, SS_SIGQUIT},
        {KT_CONPTY_SPECIAL_SUSP, SS_SUSP},
        {KT_CONPTY_SPECIAL_SIGHUP, SS_SIGHUP},
        {NULL, SS_SEP},
        {KT_CONPTY_SPECIAL_EOF, SS_EOF},
        {KT_CONPTY_SPECIAL_EC, SS_EC},
        {KT_CONPTY_SPECIAL_EL, SS_EL},
        {NULL, SS_EXITMENU}
    };
    return specials;
}

static bool conpty_connected(Backend *be)
{
    return true;                       /* always connected */
}

static bool conpty_sendok(Backend *be)
{
    return true;
}

static void conpty_unthrottle(Backend *be, size_t backlog)
{
    ConPTY *conpty = container_of(be, ConPTY, backend);
    if (conpty->in)
        handle_unthrottle(conpty->in, backlog);
}

static bool conpty_ldisc(Backend *be, int option)
{
    return false;
}

static void conpty_provide_ldisc(Backend *be, Ldisc *ldisc)
{
}

static int conpty_exitcode(Backend *be)
{
    ConPTY *conpty = container_of(be, ConPTY, backend);

    if (conpty->exited) {
        /*
         * PuTTY's representation of exit statuses expects them to be
         * non-negative 'int' values. But Windows exit statuses can
         * include all those exception codes like 0xC000001D which
         * convert to negative 32-bit ints.
         *
         * I don't think there's a great deal of use for returning
         * those in full detail, right now. (Though if we ever
         * connected this system up to a Windows version of psusan or
         * Uppity, perhaps there might be?)
         *
         * So we clip them at INT_MAX-1, since INT_MAX is reserved for
         * 'exit so unclean as to inhibit Close On Clean Exit'.
         */
        return (0 <= conpty->exitstatus && conpty->exitstatus < INT_MAX) ?
            conpty->exitstatus : INT_MAX-1;
    } else {
        return -1;
    }
}

static int conpty_cfg_info(Backend *be)
{
    return 0;
}

const BackendVtable conpty_backend = {
    .init = conpty_init,
    .free = conpty_free,
    .reconfig = conpty_reconfig,
    .send = conpty_send,
    .sendbuffer = conpty_sendbuffer,
    .size = conpty_size,
    .special = conpty_special,
    .get_specials = conpty_get_specials,
    .connected = conpty_connected,
    .exitcode = conpty_exitcode,
    .sendok = conpty_sendok,
    .ldisc_option_state = conpty_ldisc,
    .provide_ldisc = conpty_provide_ldisc,
    .unthrottle = conpty_unthrottle,
    .cfg_info = conpty_cfg_info,
    .id = "conpty",
    /* KiTTY: shown as "Local" in the Session panel's "Other:" list. The
     * stored id stays "conpty" (Protocol=conpty, the -conpty switch). */
    .displayname_tc = KT_CFG_PROTO_LOCAL,
    .displayname_lc = KT_CFG_PROTO_LOCAL_LC,
    .protocol = PROT_CONPTY,
};
