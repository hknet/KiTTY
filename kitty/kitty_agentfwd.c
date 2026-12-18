/*
 * kitty_agentfwd.c - kageant forwards to other agents: the front end of the
 * agent core's forwarding jobs (pageant.h, kageant_fwd_job).
 *
 * Targets: [Agent] forwardtargetN (kageant_fwd_targets_get), each a pipe
 * path \\.\pipe\<name> or "window" (KAGEANT_FWD_WINDOW: the "Pageant"
 * window of another program, kfwd_window_exchange), in the order the user
 * set. A job runs on a thread
 * of its own, so a slow or hung target never holds up kageant's windows or
 * its other clients. Each target gets a connection of its own per step:
 *
 *   - the pipe is opened at identification level only (the server cannot
 *     act as the user), then GetNamedPipeServerProcessId on that same
 *     handle gives the program the request goes to;
 *   - the loop guard: kageant itself or any kageant.exe receives nothing;
 *   - a target pipe that does not exist: one record per target per run
 *     (result absent), the request goes on without it;
 *   - "trusted agents only" (the default, KS_FORWARDHOLDERS): the program
 *     must be ours or match a trusted agents entry with the role "agent"
 *     (kitty_trustedagents.h); "any holder" serves any program and writes
 *     a record per request to one that is neither;
 *   - the key list waits per target (forwardlistwait, 1-30 s), a signature
 *     and a removal wait forwardsignwait (5-300 s);
 *   - every answer is checked for its length and form before the core gets
 *     it;
 *   - a pipe target gets the client's session-binds first, on the same
 *     connection, each answered before the next: a target that enforces
 *     destination rules (KeeAgent) checks the request as kageant does. A
 *     target without the extension refuses them and gets the request
 *     unbound. A window target gets none: every window message is a
 *     connection of its own. None either after a server with an RSA host
 *     key (pageant.c fwdop_new).
 *
 * The thread touches no state of kageant: it works on a copy of the
 * settings taken when the job starts. Finished jobs go to a queue. One
 * event wakes kageant's message loop (add_handle_wait), which writes the
 * records (event 164, forward-target) and hands each job back to the core
 * on the main thread.
 *
 * Threads: a pool of KFWD_POOL, started on first use. Jobs wait in a
 * queue, first in, first out, at most KFWD_WAIT_MAX. A key list request
 * with the same targets and the same session-binds as a key list waiting
 * or running gets that job's answer (at most KFWD_FOLLOW_MAX such
 * requests): a flood of key lists costs one job. Destination rules stay
 * per request: the core filters each answer with its own client's
 * bindings. Above either limit the job is answered at once without the
 * targets (the path of a pool that cannot start), one record per run of
 * refusals (forward-target, reason busy).
 *
 * Windows XP has no GetNamedPipeServerProcessId: nobody can be judged
 * there, so forwarding stays off (kageant_fwd_active).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "putty.h"
#include "ssh.h"
#include "pageant.h"
#include "kitty_agentfwd.h"
#include "kitty_auditlog.h"
#include "kitty_buildlabel.h"   /* KITTY_TEST_BUILD_LABEL: the check delay */
#include "kitty_globalsettings.h"
#include "kitty_oldwin.h"
#include "kitty_pageant.h"
#include "kitty_renameguard.h"
#include "kitty_text.h"
#include "kitty_trustedagents.h"
#include "security-api.h"

#define KFWD_MAX_KEYS    1024   /* per target answer */

enum {
    KFWD_ST_NONE,        /* not reached (the job ended before it) */
    KFWD_ST_ABSENT,      /* no such pipe now (a window: none held) */
    KFWD_ST_OK,          /* answered */
    KFWD_ST_UNTRUSTED,   /* answered: "any holder" served an untrusted one */
    KFWD_ST_REFUSED,     /* neither ours nor trusted */
    KFWD_ST_UNKNOWN,     /* its process or file could not be read */
    KFWD_ST_LOOP,        /* kageant */
    KFWD_ST_TIMEOUT,     /* no answer in time */
    KFWD_ST_BROKEN,      /* an answer that is no agent message */
};

struct kfwd_result {
    int state;
    bool sign_wait;          /* the timeout was the sign or removal wait */
    unsigned long pid;
    char *program;
};

typedef struct kfwd_work kfwd_work;
struct kfwd_work {
    kageant_fwd_job *job;
    int ntargets;
    char *targets[KAGEANT_FWD_MAX_TARGETS];
    int any;                 /* "any program holding the pipe" */
    DWORD list_ms, sign_ms;
    DWORD self_pid;
    struct kfwd_result res[KAGEANT_FWD_MAX_TARGETS];
    kfwd_work *next;
    /* the main thread's only: a key list job others merged into */
    kfwd_work *followers;    /* requests waiting for this job's answer */
    kfwd_work *fnext;        /* in the leader's followers */
    kfwd_work *lnext;        /* in kfwd_lists */
    bool ran;                /* run by a worker (not refused) */
};

#define KFWD_POOL        8      /* worker threads */
#define KFWD_WAIT_MAX    256    /* jobs waiting for a worker */
#define KFWD_FOLLOW_MAX  1024   /* key list requests merged, all jobs */

static CRITICAL_SECTION kfwd_cs;     /* the queues (main thread and workers) */
/* the program cache: workers only. The checks under it take up to seconds
 * (signature, SHA-256): kageant's main thread never waits on it. */
static CRITICAL_SECTION kfwd_cache_cs;
static HANDLE kfwd_event;
static kfwd_work *kfwd_queue;        /* finished, newest first */
static bool kfwd_ready;
/* the pool: jobs waiting (first in, first out), a semaphore per job */
static kfwd_work *kfwd_wait_head, *kfwd_wait_tail;
static int kfwd_nwait;
static HANDLE kfwd_sem;
static int kfwd_workers;             /* started */
/* the main thread's only */
static kfwd_work *kfwd_lists;        /* key list jobs waiting or running */
static int kfwd_nfollow;             /* requests merged into them */
static bool kfwd_full_noted;         /* a refusal recorded this run */

/* ---- the program behind a pipe ---- */

#define KFWD_CACHE 8
static struct kfwd_cached {
    char *path;
    FILETIME written;
    DWORD size_hi, size_lo;
    int ours;                     /* kitty_program_is_ours */
    int idok;                     /* id read */
    struct kitty_program_id id;   /* its SHA-256 filled on demand, kept */
} *kfwd_cache[KFWD_CACHE];       /* allocated when first used */
static int kfwd_cache_next;

/* Ours, or a trusted agents entry with the role "agent": 1 yes, 0 no, -1
 * the file cannot be read. A signature check per request would hold up
 * every login, so the program's reading is kept per file (path, time,
 * size), as kageant's Pipe clients keep theirs. The entries are read at
 * every request: a new or removed entry counts at once. */
static int kfwd_trusted(const char *path)
{
    WIN32_FILE_ATTRIBUTE_DATA fa;
    struct kfwd_cached *c = NULL;
    int i, trusted;
    if (!GetFileAttributesExA(path, GetFileExInfoStandard, &fa))
        return -1;
    EnterCriticalSection(&kfwd_cache_cs);
    for (i = 0; i < KFWD_CACHE; i++) {
        struct kfwd_cached *k = kfwd_cache[i];
        if (k && k->path && !stricmp(k->path, path) &&
            !CompareFileTime(&k->written, &fa.ftLastWriteTime) &&
            k->size_hi == fa.nFileSizeHigh && k->size_lo == fa.nFileSizeLow) {
            c = k;
            break;
        }
    }
    if (!c) {
        c = kfwd_cache[kfwd_cache_next];
        if (!c)
            c = kfwd_cache[kfwd_cache_next] = snew(struct kfwd_cached);
        else
            sfree(c->path);
        kfwd_cache_next = (kfwd_cache_next + 1) % KFWD_CACHE;
        memset(c, 0, sizeof(*c));
        c->path = dupstr(path);
        c->written = fa.ftLastWriteTime;
        c->size_hi = fa.nFileSizeHigh;
        c->size_lo = fa.nFileSizeLow;
#ifdef KITTY_TEST_BUILD_LABEL
        {   /* KITTY_TEST_FWD_CHECK_DELAY_MS: a slow check (slow disk) */
            char ms[16];
            DWORD n = GetEnvironmentVariableA("KITTY_TEST_FWD_CHECK_DELAY_MS",
                                              ms, sizeof(ms));
            if (n > 0 && n < sizeof(ms))
                Sleep((DWORD)atoi(ms));
        }
#endif
        c->ours = kitty_program_is_ours(path);
        if (!c->ours)
            c->idok = kitty_program_identify(path, 0, &c->id);
    }
    trusted = c->ours ||
        (c->idok && kitty_trust_match(&c->id, path, KITTY_TRUST_ROLE_AGENT,
                                      NULL, NULL));
    LeaveCriticalSection(&kfwd_cache_cs);
    return trusted;
}

/* the process holding a target: KFWD_ST_OK, _UNTRUSTED (served under "any
 * holder"), _REFUSED, _UNKNOWN or _LOOP */
static int kfwd_judge_pid(kfwd_work *w, DWORD pid, struct kfwd_result *r)
{
    const char *base;
    int t;
    if (!pid)
        return KFWD_ST_UNKNOWN;
    r->pid = pid;
    if (pid == w->self_pid)
        return KFWD_ST_LOOP;
    sfree(r->program);
    r->program = kageant_req_path_dup(pid);
    if (!r->program)
        return KFWD_ST_UNKNOWN;
    base = strrchr(r->program, '\\');
    base = base ? base + 1 : r->program;
    if (!stricmp(base, "kageant.exe"))
        return KFWD_ST_LOOP;
    t = kfwd_trusted(r->program);
    if (t < 0)
        return KFWD_ST_UNKNOWN;
    if (t)
        return KFWD_ST_OK;
    return w->any ? KFWD_ST_UNTRUSTED : KFWD_ST_REFUSED;
}

/* the server of an open pipe */
static int kfwd_judge(kfwd_work *w, HANDLE h, struct kfwd_result *r)
{
    ULONG pid = 0;
    if (!kitty_oldwin_GetNamedPipeServerProcessId(h, &pid))
        return KFWD_ST_UNKNOWN;
    return kfwd_judge_pid(w, pid, r);
}

/* ---- one exchange with a target ---- */

static DWORD kfwd_left(DWORD start, DWORD ms)
{
    DWORD gone = GetTickCount() - start;
    return gone >= ms ? 0 : ms - gone;
}

/* len bytes written or read before the deadline: KFWD_ST_OK, _TIMEOUT or
 * _BROKEN (the pipe closed, an error) */
static int kfwd_io(HANDLE h, bool writing, void *buf, DWORD len,
                   DWORD start, DWORD ms)
{
    OVERLAPPED ov;
    DWORD done = 0, got;
    int st = KFWD_ST_OK;
    memset(&ov, 0, sizeof(ov));
    ov.hEvent = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (!ov.hEvent)
        return KFWD_ST_BROKEN;
    while (done < len) {
        BOOL ok;
        ResetEvent(ov.hEvent);
        if (writing)
            ok = WriteFile(h, (char *)buf + done, len - done, NULL, &ov);
        else
            ok = ReadFile(h, (char *)buf + done, len - done, NULL, &ov);
        if (!ok && GetLastError() != ERROR_IO_PENDING) {
            st = KFWD_ST_BROKEN;
            break;
        }
        if (WaitForSingleObject(ov.hEvent, kfwd_left(start, ms)) !=
            WAIT_OBJECT_0) {
            CancelIo(h);
            GetOverlappedResult(h, &ov, &got, TRUE);
            st = KFWD_ST_TIMEOUT;
            break;
        }
        if (!GetOverlappedResult(h, &ov, &got, FALSE) || !got) {
            st = KFWD_ST_BROKEN;
            break;
        }
        done += got;
    }
    CloseHandle(ov.hEvent);
    return st;
}

/* The "Pageant" window of another program: the request goes into a file
 * mapping owned by the user, WM_COPYDATA carries its name, the answer comes
 * back in the same mapping (the protocol of PuTTY's agent client). While
 * kageant holds the window itself the target is skipped: ABSENT, nothing
 * recorded. The window's owner comes from the kernel. */
static int kfwd_window_exchange(kfwd_work *w, struct kfwd_result *r,
                                ptrlen req, DWORD ms, strbuf **reply,
                                int *judged)
{
    HWND hwnd;
    DWORD pid = 0, n;
    DWORD_PTR id = 0;
    char *mapname;
    HANDLE filemap;
    unsigned char *p;
    COPYDATASTRUCT cds;
    SECURITY_ATTRIBUTES sa, *psa = NULL;
    PSECURITY_DESCRIPTOR psd = NULL;
    PSID usersid;
    int st;

    hwnd = FindWindowA("Pageant", "Pageant");
    if (!hwnd)
        return KFWD_ST_ABSENT;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == w->self_pid)
        return KFWD_ST_ABSENT;
    *judged = kfwd_judge_pid(w, pid, r);
    if (*judged != KFWD_ST_OK && *judged != KFWD_ST_UNTRUSTED)
        return *judged;
    if (req.len + 4 > AGENT_MAX_MSGLEN)
        return KFWD_ST_BROKEN;

    if (got_advapi() && (usersid = get_user_sid()) != NULL) {
        psd = (PSECURITY_DESCRIPTOR)LocalAlloc(LPTR,
                                               SECURITY_DESCRIPTOR_MIN_LENGTH);
        if (psd && p_InitializeSecurityDescriptor(
                psd, SECURITY_DESCRIPTOR_REVISION) &&
            p_SetSecurityDescriptorOwner(psd, usersid, false)) {
            sa.nLength = sizeof(sa);
            sa.bInheritHandle = false;
            sa.lpSecurityDescriptor = psd;
            psa = &sa;
        }
    }
    mapname = dupprintf("PageantRequest%08x", (unsigned)GetCurrentThreadId());
    filemap = CreateFileMappingA(INVALID_HANDLE_VALUE, psa, PAGE_READWRITE,
                                 0, AGENT_MAX_MSGLEN, mapname);
    if (!filemap) {
        st = KFWD_ST_BROKEN;
        goto out;
    }
    p = MapViewOfFile(filemap, FILE_MAP_WRITE, 0, 0, 0);
    if (!p) {
        CloseHandle(filemap);
        st = KFWD_ST_BROKEN;
        goto out;
    }
    PUT_32BIT_MSB_FIRST(p, req.len);
    memcpy(p + 4, req.ptr, req.len);
    cds.dwData = AGENT_COPYDATA_ID;
    cds.cbData = (DWORD)strlen(mapname) + 1;
    cds.lpData = mapname;
    if (!SendMessageTimeoutA(hwnd, WM_COPYDATA, 0, (LPARAM)&cds,
                             SMTO_BLOCK | SMTO_ABORTIFHUNG, ms ? ms : 1,
                             &id)) {
        st = GetLastError() == ERROR_TIMEOUT ? KFWD_ST_TIMEOUT
                                              : KFWD_ST_BROKEN;
    } else if (!id) {
        st = KFWD_ST_BROKEN;      /* the program refused the request */
    } else {
        n = GET_32BIT_MSB_FIRST(p);
        if (!n || n > AGENT_MAX_MSGLEN - 4) {
            st = KFWD_ST_BROKEN;
        } else {
            strbuf *sb = strbuf_new_nm();
            memcpy(strbuf_append(sb, n), p + 4, n);
            *reply = sb;
            st = KFWD_ST_OK;
        }
    }
    UnmapViewOfFile(p);
    CloseHandle(filemap);
  out:
    sfree(mapname);
    if (psd)
        LocalFree(psd);
    return st;
}

/* One message on an open pipe and its answer (*reply, set only for
 * KFWD_ST_OK) before the deadline */
static int kfwd_roundtrip(HANDLE h, ptrlen req, DWORD start, DWORD ms,
                          strbuf **reply)
{
    unsigned char len4[4];
    DWORD n;
    int st;

    *reply = NULL;
    PUT_32BIT_MSB_FIRST(len4, req.len);
    if ((st = kfwd_io(h, true, len4, 4, start, ms)) != KFWD_ST_OK ||
        (st = kfwd_io(h, true, (void *)req.ptr, (DWORD)req.len, start,
                      ms)) != KFWD_ST_OK ||
        (st = kfwd_io(h, false, len4, 4, start, ms)) != KFWD_ST_OK)
        return st;
    n = GET_32BIT_MSB_FIRST(len4);
    if (!n || n > AGENT_MAX_MSGLEN)
        return KFWD_ST_BROKEN;
    {
        strbuf *sb = strbuf_new_nm();
        void *p = strbuf_append(sb, n);
        st = kfwd_io(h, false, p, n, start, ms);
        if (st == KFWD_ST_OK)
            *reply = sb;
        else
            strbuf_free(sb);
    }
    return st;
}

/* The request to target t and its answer (*reply, NULL unless the result
 * is KFWD_ST_OK or _UNTRUSTED). ms: the wait for the whole exchange. The
 * target's result keeps the worst state of the job. */
static int kfwd_exchange(kfwd_work *w, int t, ptrlen req, DWORD ms,
                         bool sign_wait, strbuf **reply)
{
    struct kfwd_result *r = &w->res[t];
    const char *name = w->targets[t];
    DWORD start = GetTickCount(), n;
    HANDLE h;
    int judged = KFWD_ST_OK, st = KFWD_ST_OK;

    *reply = NULL;
    if (!strcmp(name, KAGEANT_FWD_WINDOW)) {
        st = kfwd_window_exchange(w, r, req, ms, reply, &judged);
        if (st == KFWD_ST_OK)
            st = judged;
        goto out;
    }
    for (;;) {
        h = CreateFileA(name, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                        OPEN_EXISTING,
                        FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT |
                        SECURITY_IDENTIFICATION, NULL);
        if (h != INVALID_HANDLE_VALUE)
            break;
        if (GetLastError() != ERROR_PIPE_BUSY) {
            st = KFWD_ST_ABSENT;
            goto out;
        }
        n = kfwd_left(start, ms);
        if (!n) {
            st = KFWD_ST_TIMEOUT;
            goto out;
        }
        WaitNamedPipeA(name, n < 1000 ? n : 1000);
    }
    judged = kfwd_judge(w, h, r);
    if (judged != KFWD_ST_OK && judged != KFWD_ST_UNTRUSTED) {
        CloseHandle(h);
        st = judged;
        goto out;
    }
    if (w->job->binds) {
        BinarySource src[1];
        BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(w->job->binds));
        while (st == KFWD_ST_OK && get_avail(src)) {
            ptrlen bind = get_string(src);
            strbuf *ans;
            if (get_err(src))
                break;
            /* any answer will do: a refusal leaves the request unbound */
            st = kfwd_roundtrip(h, bind, start, ms, &ans);
            if (st == KFWD_ST_OK)
                strbuf_free(ans);
        }
    }
    if (st == KFWD_ST_OK)
        st = kfwd_roundtrip(h, req, start, ms, reply);
    CloseHandle(h);
    if (st == KFWD_ST_OK)
        st = judged;
  out:
    if (st == KFWD_ST_TIMEOUT)
        r->sign_wait = sign_wait;
    /* a step's result over an earlier one, unless that was a refusal */
    if (r->state < KFWD_ST_REFUSED || st >= KFWD_ST_REFUSED)
        r->state = st;
    return st;
}

static bool kfwd_answered(int st)
{
    return st == KFWD_ST_OK || st == KFWD_ST_UNTRUSTED;
}

/* A target's key list: its entries (string blob + string comment) appended
 * to out unless out already holds the blob. Returns the number added. A list that
 * does not parse is BROKEN and adds nothing. With want set, *found is set
 * when it lists that blob, its comment to *comment. */
static unsigned kfwd_list_parse(struct kfwd_result *r, strbuf *reply,
                                strbuf *out, ptrlen want, bool *found,
                                char **comment)
{
    BinarySource src[1], seen[1];
    unsigned long n, i;
    unsigned added = 0;
    strbuf *mine = strbuf_new_nm();

    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(reply));
    if (get_byte(src) != SSH2_AGENT_IDENTITIES_ANSWER) {
        r->state = KFWD_ST_BROKEN;
        strbuf_free(mine);
        return 0;
    }
    n = get_uint32(src);
    if (get_err(src) || n > KFWD_MAX_KEYS) {
        r->state = KFWD_ST_BROKEN;
        strbuf_free(mine);
        return 0;
    }
    for (i = 0; i < n; i++) {
        ptrlen blob = get_string(src), cmt = get_string(src);
        if (get_err(src))
            break;
        put_stringpl(mine, blob);
        put_stringpl(mine, cmt);
    }
    if (get_err(src) || get_avail(src)) {
        r->state = KFWD_ST_BROKEN;
        strbuf_free(mine);
        return 0;
    }
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(mine));
    for (i = 0; i < n; i++) {
        ptrlen blob = get_string(src), cmt = get_string(src);
        bool dup = false;
        if (want.len && found && !*found && ptrlen_eq_ptrlen(blob, want)) {
            *found = true;
            if (comment)
                *comment = mkstr(cmt);
        }
        if (!out)
            continue;
        BinarySource_BARE_INIT_PL(seen, ptrlen_from_strbuf(out));
        while (get_avail(seen) && !get_err(seen)) {
            ptrlen b = get_string(seen);
            get_string(seen);
            if (!get_err(seen) && ptrlen_eq_ptrlen(b, blob)) {
                dup = true;
                break;
            }
        }
        if (!dup) {
            put_stringpl(out, blob);
            put_stringpl(out, cmt);
            added++;
        }
    }
    strbuf_free(mine);
    return added;
}

static char *kfwd_holder_text(kfwd_work *w, int t)
{
    const char *prog = w->res[t].program;
    const char *base = prog ? strrchr(prog, '\\') : NULL;
    return dupprintf("%s (%s)", w->targets[t],
                     prog ? (base ? base + 1 : prog) : "?");
}

/* the job's holder: the text for the client log, target and program
 * apart for the records, the confirmation and the notice */
static void kfwd_set_holder(kfwd_work *w, kageant_fwd_job *job, int t)
{
    sfree(job->holder);
    sfree(job->holder_target);
    sfree(job->holder_program);
    job->holder = kfwd_holder_text(w, t);
    job->holder_target = dupstr(w->targets[t]);
    job->holder_program = w->res[t].program ? dupstr(w->res[t].program)
                                            : NULL;
}

/* The first target that lists the job's key, from first, with its comment.
 * -1 none. */
static int kfwd_find(kfwd_work *w, char **comment)
{
    static const unsigned char list_req[] = { SSH2_AGENTC_REQUEST_IDENTITIES };
    kageant_fwd_job *job = w->job;
    int t;
    for (t = 0; t < w->ntargets; t++) {
        strbuf *reply;
        bool found = false;
        if (!kfwd_answered(kfwd_exchange(w, t, make_ptrlen(list_req, 1),
                                         w->list_ms, false, &reply)))
            continue;
        kfwd_list_parse(&w->res[t], reply, NULL,
                        ptrlen_from_strbuf(job->key), &found, comment);
        strbuf_free(reply);
        if (found)
            return t;
    }
    return -1;
}

/* the Key List's view (kageant_fwd_view_start): the job's front-end part */
struct kfwd_view_fe {
    struct kageant_fwd_view *view;
    void (*done)(struct kageant_fwd_view *v, void *ctx);
    void *ctx;
};

static int kfwd_view_state(int st)
{
    switch (st) {
      case KFWD_ST_OK:
      case KFWD_ST_UNTRUSTED:
        return KFWD_VIEW_OK;
      case KFWD_ST_REFUSED:
      case KFWD_ST_UNKNOWN:
      case KFWD_ST_LOOP:
        return KFWD_VIEW_REFUSED;
      case KFWD_ST_TIMEOUT:
      case KFWD_ST_BROKEN:
        return KFWD_VIEW_NOANSWER;
      default:
        return KFWD_VIEW_NONE;
    }
}

/* every target's key list into the view, each key with its target */
static void kfwd_view_fill(kfwd_work *w, struct kageant_fwd_view *v)
{
    static const unsigned char list_req[] = { SSH2_AGENTC_REQUEST_IDENTITIES };
    strbuf *all = strbuf_new_nm(), *reply;
    BinarySource src[1];
    int *from = NULL, t, i;
    size_t fromsize = 0, total = 0;

    v->ntargets = w->ntargets;
    for (t = 0; t < w->ntargets; t++) {
        unsigned added = 0;
        if (kfwd_answered(kfwd_exchange(w, t, make_ptrlen(list_req, 1),
                                        w->list_ms, false, &reply))) {
            added = kfwd_list_parse(&w->res[t], reply, all,
                                    make_ptrlen(NULL, 0), NULL, NULL);
            strbuf_free(reply);
        }
        v->target[t] = dupstr(w->targets[t]);
        v->program[t] = w->res[t].program ? dupstr(w->res[t].program)
                                          : NULL;
        v->state[t] = kfwd_view_state(w->res[t].state);
        for (; added; added--) {
            sgrowarray(from, fromsize, total);
            from[total++] = t;
        }
    }
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(all));
    for (i = 0; i < (int)total; i++) {
        ptrlen blob = get_string(src), cmt = get_string(src);
        if (get_err(src))
            break;
        sgrowarray(v->keys, v->keysize, v->nkeys);
        v->keys[v->nkeys].blob = strbuf_dup(blob);
        v->keys[v->nkeys].comment = mkstr(cmt);
        v->keys[v->nkeys].target = from[i];
        v->nkeys++;
    }
    sfree(from);
    strbuf_free(all);
}

static void kfwd_run(kfwd_work *w)
{
    static const unsigned char list_req[] = { SSH2_AGENTC_REQUEST_IDENTITIES };
    static const unsigned char rmall_req[] = { SSH2_AGENTC_REMOVE_ALL_IDENTITIES };
    kageant_fwd_job *job = w->job;
    strbuf *reply;
    int t;

    switch (job->kind) {
      case KAGEANT_FWD_LIST:
        job->keys = strbuf_new_nm();
        for (t = 0; t < w->ntargets; t++) {
            if (!kfwd_answered(kfwd_exchange(w, t, make_ptrlen(list_req, 1),
                                             w->list_ms, false, &reply)))
                continue;
            job->nkeys += kfwd_list_parse(&w->res[t], reply, job->keys,
                                          make_ptrlen(NULL, 0), NULL, NULL);
            strbuf_free(reply);
        }
        break;
      case KAGEANT_FWD_FIND:
        job->found = kfwd_find(w, &job->comment);
        if (job->found >= 0)
            kfwd_set_holder(w, job, job->found);
        break;
      case KAGEANT_FWD_SIGN:
        t = job->target;
        if (t >= 0 && t < w->ntargets &&
            kfwd_answered(kfwd_exchange(w, t,
                                        ptrlen_from_strbuf(job->request),
                                        w->sign_ms, true, &reply)))
            job->reply = reply;
        if (t >= 0 && t < w->ntargets)
            kfwd_set_holder(w, job, t);
        break;
      case KAGEANT_FWD_REMOVE:
        job->found = kfwd_find(w, &job->comment);
        if (job->found >= 0) {
            strbuf *req = strbuf_new_nm();
            put_byte(req, SSH2_AGENTC_REMOVE_IDENTITY);
            put_stringpl(req, ptrlen_from_strbuf(job->key));
            t = job->found;
            if (kfwd_answered(kfwd_exchange(w, t, ptrlen_from_strbuf(req),
                                            w->sign_ms, true, &reply)))
                job->reply = reply;
            strbuf_free(req);
            kfwd_set_holder(w, job, t);
        }
        break;
      case KAGEANT_FWD_REMOVE_ALL:
        for (t = 0; t < w->ntargets; t++) {
            if (kfwd_answered(kfwd_exchange(w, t, make_ptrlen(rmall_req, 1),
                                            w->list_ms, false, &reply)))
                strbuf_free(reply);
        }
        break;
      case KAGEANT_FWD_VIEW:
        kfwd_view_fill(w, ((struct kfwd_view_fe *)job->fe)->view);
        break;
    }
}

/* a finished job (or one never run) to the main thread */
static void kfwd_done_post(kfwd_work *w)
{
    EnterCriticalSection(&kfwd_cs);
    w->next = kfwd_queue;
    kfwd_queue = w;
    LeaveCriticalSection(&kfwd_cs);
    SetEvent(kfwd_event);
}

/* a worker of the pool: one job at a time, oldest first */
static DWORD WINAPI kfwd_thread(void *param)
{
    (void)param;
    for (;;) {
        kfwd_work *w;
        WaitForSingleObject(kfwd_sem, INFINITE);
        EnterCriticalSection(&kfwd_cs);
        w = kfwd_wait_head;
        if (w) {
            kfwd_wait_head = w->next;
            if (!kfwd_wait_head)
                kfwd_wait_tail = NULL;
            kfwd_nwait--;
        }
        LeaveCriticalSection(&kfwd_cs);
        if (!w)
            continue;
        w->next = NULL;
        kfwd_run(w);
        w->ran = true;
        kfwd_done_post(w);
    }
    return 0;
}

/* ---- the main thread: settings, records, the hand-back ---- */

/* refusals and list timeouts once per target and program per run */
#define KFWD_NOTED 32
static struct { char *target, *program; int state; } kfwd_noted[KFWD_NOTED];
static int kfwd_nnoted;

static bool kfwd_note_once(const char *target, const char *program,
                           int state)
{
    int i;
    for (i = 0; i < kfwd_nnoted; i++)
        if (kfwd_noted[i].state == state &&
            !strcmp(kfwd_noted[i].target, target) &&
            !strcmp(kfwd_noted[i].program, program ? program : ""))
            return false;
    if (kfwd_nnoted == KFWD_NOTED)
        return true;            /* full: recorded every time from now on */
    kfwd_noted[kfwd_nnoted].target = dupstr(target);
    kfwd_noted[kfwd_nnoted].program = dupstr(program ? program : "");
    kfwd_noted[kfwd_nnoted].state = state;
    kfwd_nnoted++;
    return true;
}

static void kfwd_record(kfwd_work *w, int t)
{
    struct kfwd_result *r = &w->res[t];
    const char *result = NULL, *reason = NULL, *fp = NULL;
    char pidbuf[16];
    bool once = true;

    switch (r->state) {
      case KFWD_ST_REFUSED:
        result = "refused"; reason = "not-trusted";
        break;
      case KFWD_ST_UNKNOWN:
        result = "refused"; reason = "unknown-program";
        break;
      case KFWD_ST_LOOP:
        result = "refused"; reason = "loop";
        break;
      case KFWD_ST_UNTRUSTED:
        if (w->job->kind == KAGEANT_FWD_VIEW)
            return;             /* the Key List: kageant is the requester */
        result = "served"; reason = "not-trusted";
        once = false;
        break;
      case KFWD_ST_ABSENT:
        /* a pipe only: a window target without a holder is the normal
         * state while kageant holds the Pageant window */
        if (w->job->kind == KAGEANT_FWD_VIEW ||
            !strcmp(w->targets[t], KAGEANT_FWD_WINDOW))
            return;
        result = "absent"; reason = "no-such-pipe";
        break;
      case KFWD_ST_TIMEOUT:
        result = "timeout";
        if (r->sign_wait) {
            reason = "sign";
            fp = w->job->keyfp;
            once = false;
        } else {
            reason = "list";
        }
        break;
      default:
        return;
    }
    /* the record once per target, program and state per run. The notice
     * of a refused target at each request (its 60 s limit: pageant.c) */
    if (!once || kfwd_note_once(w->targets[t], r->program, r->state)) {
        snprintf(pidbuf, sizeof(pidbuf), "%lu", r->pid);
        kitty_audit("forward-target", "target", w->targets[t],
                    "program", r->program ? r->program : "",
                    "pid", r->pid ? pidbuf : NULL, "fp", fp,
                    "result", result, "reason", reason, (const char *)NULL);
    }
    if (r->state == KFWD_ST_REFUSED && r->program && kageant_fwd_refused_hook)
        kageant_fwd_refused_hook(w->targets[t], r->program);
}

void (*kageant_fwd_refused_hook)(const char *target, const char *program);

int kageant_fwd_supported(void)
{
    static int known = -1;
    if (known < 0)
        known = GetProcAddress(GetModuleHandleA("kernel32.dll"),
                               "GetNamedPipeServerProcessId") != NULL;
    return known;
}

int kageant_fwd_probe(const char *target, char **program, char **signer,
                      int *trusted)
{
    struct kitty_program_id id;
    DWORD pid = 0;
    const char *base;
    int ours, idok;

    *program = *signer = NULL;
    *trusted = 0;
    if (!strcmp(target, KAGEANT_FWD_WINDOW)) {
        HWND hwnd = FindWindowA("Pageant", "Pageant");
        if (!hwnd)
            return KFWD_PROBE_NONE;
        GetWindowThreadProcessId(hwnd, &pid);
    } else {
        HANDLE h = INVALID_HANDLE_VALUE;
        ULONG spid = 0;
        DWORD err = 0;
        int tries;
        for (tries = 0; tries < 2; tries++) {
            h = CreateFileA(target, GENERIC_READ | GENERIC_WRITE, 0, NULL,
                            OPEN_EXISTING, SECURITY_SQOS_PRESENT |
                            SECURITY_IDENTIFICATION, NULL);
            if (h != INVALID_HANDLE_VALUE)
                break;
            err = GetLastError();
            if (err != ERROR_PIPE_BUSY)
                break;
            WaitNamedPipeA(target, 500);
        }
        if (h == INVALID_HANDLE_VALUE)
            return err == ERROR_PIPE_BUSY ? KFWD_PROBE_UNKNOWN
                                          : KFWD_PROBE_NONE;
        if (!kitty_oldwin_GetNamedPipeServerProcessId(h, &spid))
            spid = 0;
        CloseHandle(h);
        pid = spid;
    }
    if (!pid)
        return KFWD_PROBE_UNKNOWN;
    if (pid == GetCurrentProcessId())
        return KFWD_PROBE_SELF;
    *program = kageant_req_path_dup(pid);
    if (!*program)
        return KFWD_PROBE_UNKNOWN;
    base = strrchr(*program, '\\');
    base = base ? base + 1 : *program;
    if (!stricmp(base, "kageant.exe"))
        return KFWD_PROBE_SELF;      /* another kageant: the loop guard */
    ours = kitty_program_is_ours(*program);
    idok = kitty_program_identify(*program, 0, &id);
    if (!idok)
        *signer = dupstr("");
    else if (id.reading == KG_SIG_OTHER || id.reading == KG_SIG_OURS)
        *signer = dupstr(id.signer);
    else if (id.reading == KG_SIG_MODIFIED)
        *signer = dupstr(KT_KAC_SIGNER_MODIFIED);
    else if (id.reading == KG_SIG_CANNOT)
        *signer = dupstr(KT_KAC_SIGNER_CANNOT);
    else
        *signer = dupstr(KT_KAC_SIGNER_NONE);
    *trusted = ours ||
        (idok && kitty_trust_match(&id, *program, KITTY_TRUST_ROLE_AGENT,
                                   NULL, NULL));
    return KFWD_PROBE_HELD;
}

static void kfwd_work_free(kfwd_work *w)
{
    int t;
    for (t = 0; t < w->ntargets; t++) {
        sfree(w->targets[t]);
        sfree(w->res[t].program);
    }
    sfree(w);
}

static void kfwd_finish(kfwd_work *w)
{
    int t;
    if (w->ran)
        kfwd_full_noted = false;    /* room again: the next refusal noted */
    /* a key list never run: an empty answer, not a missing one */
    if (w->job->kind == KAGEANT_FWD_LIST && !w->job->keys)
        w->job->keys = strbuf_new_nm();
    for (t = 0; t < w->ntargets; t++)
        kfwd_record(w, t);
    w->job->done(w->job);
    kfwd_work_free(w);
}

/* a key list job and the requests merged into it: each request gets a copy
 * of the answer and of the targets' results, then its own records */
static void kfwd_finish_list(kfwd_work *w)
{
    kfwd_work **pp, *f;
    for (pp = &kfwd_lists; *pp; pp = &(*pp)->lnext)
        if (*pp == w) {
            *pp = w->lnext;
            break;
        }
    while ((f = w->followers) != NULL) {
        int t;
        w->followers = f->fnext;
        kfwd_nfollow--;
        f->job->keys = strbuf_dup_nm(ptrlen_from_strbuf(w->job->keys));
        f->job->nkeys = w->job->nkeys;
        for (t = 0; t < f->ntargets && t < w->ntargets; t++) {
            f->res[t] = w->res[t];
            f->res[t].program = w->res[t].program ?
                dupstr(w->res[t].program) : NULL;
        }
        f->ran = true;
        kfwd_finish(f);
    }
    kfwd_finish(w);
}

/* the event: every finished job, oldest first */
static void kfwd_drain(void *ctx)
{
    kfwd_work *list, *rev = NULL;
    (void)ctx;
    EnterCriticalSection(&kfwd_cs);
    list = kfwd_queue;
    kfwd_queue = NULL;
    LeaveCriticalSection(&kfwd_cs);
    while (list) {
        kfwd_work *next = list->next;
        list->next = rev;
        rev = list;
        list = next;
    }
    while (rev) {
        kfwd_work *next = rev->next;
        if (rev->job->kind == KAGEANT_FWD_LIST)
            kfwd_finish_list(rev);
        else
            kfwd_finish(rev);
        rev = next;
    }
}

/* kageant_fwd_active_hook: the number of targets; 0 on Windows XP (no
 * program can be judged) and before kageant_fwd_init */
static int kfwd_active(void)
{
    char **targets;
    int n, i;
    if (!kfwd_ready)
        return 0;
    n = kageant_fwd_targets_get(&targets);
    for (i = 0; i < n; i++)
        sfree(targets[i]);
    sfree(targets);
    return n;
}

/* the same session-binds (both none, or the same bytes) */
static bool kfwd_same_binds(strbuf *a, strbuf *b)
{
    if (!a || !b)
        return !a && !b;
    return a->len == b->len && !memcmp(a->u, b->u, a->len);
}

/* the same targets in the same order, the same "any holder" setting: the
 * results copy over target by target */
static bool kfwd_same_targets(kfwd_work *a, kfwd_work *b)
{
    int t;
    if (a->ntargets != b->ntargets || a->any != b->any)
        return false;
    for (t = 0; t < a->ntargets; t++)
        if (strcmp(a->targets[t], b->targets[t]))
            return false;
    return true;
}

/* a refusal: one record per run of refusals, the next after a job ended */
static void kfwd_refuse(kfwd_work *w)
{
    if (!kfwd_full_noted) {
        kfwd_full_noted = true;
        kitty_audit("forward-target", "result", "refused", "reason", "busy",
                    (const char *)NULL);
    }
    kfwd_done_post(w);
}

/* kageant_fwd_start_hook: the settings copied, the job queued for the
 * pool. A pool that cannot start leaves the job unanswered by every
 * target: it goes to the finished queue at once. */
static void kfwd_start(kageant_fwd_job *job)
{
    kfwd_work *w = snew(kfwd_work);
    char **targets;
    int n, i;
    memset(w, 0, sizeof(*w));
    w->job = job;
    n = kageant_fwd_targets_get(&targets);
    for (i = 0; i < n; i++) {
        if (w->ntargets < KAGEANT_FWD_MAX_TARGETS)
            w->targets[w->ntargets++] = targets[i];
        else
            sfree(targets[i]);
    }
    sfree(targets);
    w->any = kageant_fwd_any_get(NULL);
    w->list_ms = (DWORD)kageant_fwd_listwait_get() * 1000;
    w->sign_ms = (DWORD)kageant_fwd_signwait_get() * 1000;
    w->self_pid = GetCurrentProcessId();

    /* a key list: merged into one waiting or running with the same binds */
    if (job->kind == KAGEANT_FWD_LIST) {
        kfwd_work *l;
        for (l = kfwd_lists; l; l = l->lnext)
            if (kfwd_same_binds(l->job->binds, job->binds) &&
                kfwd_same_targets(l, w))
                break;
        if (l) {
            if (kfwd_nfollow >= KFWD_FOLLOW_MAX) {
                kfwd_refuse(w);
                return;
            }
            w->fnext = l->followers;
            l->followers = w;
            kfwd_nfollow++;
            return;
        }
    }

    if (!kfwd_sem)
        kfwd_sem = CreateSemaphoreA(NULL, 0, 0x7fffffff, NULL);
    while (kfwd_sem && kfwd_workers < KFWD_POOL) {
        HANDLE th = CreateThread(NULL, 0, kfwd_thread, NULL, 0, NULL);
        if (!th)
            break;
        CloseHandle(th);
        kfwd_workers++;
    }
    if (!kfwd_workers) {
        kfwd_done_post(w);       /* no pool: unanswered by every target */
        return;
    }

    EnterCriticalSection(&kfwd_cs);
    if (kfwd_nwait >= KFWD_WAIT_MAX) {
        LeaveCriticalSection(&kfwd_cs);
        kfwd_refuse(w);
        return;
    }
    w->next = NULL;
    if (kfwd_wait_tail)
        kfwd_wait_tail->next = w;
    else
        kfwd_wait_head = w;
    kfwd_wait_tail = w;
    kfwd_nwait++;
    LeaveCriticalSection(&kfwd_cs);
    if (job->kind == KAGEANT_FWD_LIST) {
        w->lnext = kfwd_lists;
        kfwd_lists = w;
    }
    ReleaseSemaphore(kfwd_sem, 1, NULL);
}

static void kfwd_view_done(kageant_fwd_job *job)
{
    struct kfwd_view_fe *fe = (struct kfwd_view_fe *)job->fe;
    job->fe = NULL;
    kageant_fwd_job_free(job);
    fe->done(fe->view, fe->ctx);
    sfree(fe);
}

int kageant_fwd_view_start(void (*done)(struct kageant_fwd_view *v,
                                        void *ctx), void *ctx)
{
    kageant_fwd_job *job;
    struct kfwd_view_fe *fe;
    if (!kfwd_ready || kfwd_active() <= 0 || pageant_lock_flags())
        return 0;
    fe = snew(struct kfwd_view_fe);
    fe->view = snew(struct kageant_fwd_view);
    memset(fe->view, 0, sizeof(*fe->view));
    fe->done = done;
    fe->ctx = ctx;
    job = snew(kageant_fwd_job);
    memset(job, 0, sizeof(*job));
    job->kind = KAGEANT_FWD_VIEW;
    job->found = job->target = -1;
    job->fe = fe;
    job->op = fe;
    job->done = kfwd_view_done;
    kfwd_start(job);
    return 1;
}

/* the Key List's removal: the job's front-end part */
struct kfwd_remove_fe {
    void (*done)(int ok, void *ctx);
    void *ctx;
};

static void kfwd_remove_done(kageant_fwd_job *job)
{
    struct kfwd_remove_fe *fe = (struct kfwd_remove_fe *)job->fe;
    int ok = job->found >= 0 && job->reply && job->reply->len == 1 &&
        job->reply->u[0] == SSH_AGENT_SUCCESS;
    job->fe = NULL;
    kageant_fwd_job_free(job);
    fe->done(ok, fe->ctx);
    sfree(fe);
}

int kageant_fwd_remove_start(ptrlen blob, const char *keyfp,
                             void (*done)(int ok, void *ctx), void *ctx)
{
    kageant_fwd_job *job;
    struct kfwd_remove_fe *fe;
    if (!kfwd_ready || kfwd_active() <= 0 || pageant_lock_flags())
        return 0;
    fe = snew(struct kfwd_remove_fe);
    fe->done = done;
    fe->ctx = ctx;
    job = snew(kageant_fwd_job);
    memset(job, 0, sizeof(*job));
    job->kind = KAGEANT_FWD_REMOVE;
    job->found = job->target = -1;
    job->key = strbuf_dup(blob);
    job->keyfp = keyfp ? dupstr(keyfp) : NULL;
    job->fe = fe;
    job->op = fe;
    job->done = kfwd_remove_done;
    kfwd_start(job);
    return 1;
}

void kageant_fwd_view_free(struct kageant_fwd_view *v)
{
    int i;
    if (!v)
        return;
    for (i = 0; i < v->ntargets; i++) {
        sfree(v->target[i]);
        sfree(v->program[i]);
    }
    for (i = 0; i < v->nkeys; i++) {
        strbuf_free(v->keys[i].blob);
        sfree(v->keys[i].comment);
    }
    sfree(v->keys);
    sfree(v);
}

void kageant_fwd_init(void)
{
    if (kfwd_ready)
        return;
    /* Windows XP: GetNamedPipeServerProcessId missing, nobody judged */
    if (!GetProcAddress(GetModuleHandleA("kernel32.dll"),
                        "GetNamedPipeServerProcessId"))
        return;
    InitializeCriticalSection(&kfwd_cs);
    InitializeCriticalSection(&kfwd_cache_cs);
    kfwd_event = CreateEvent(NULL, FALSE, FALSE, NULL);
    if (!kfwd_event)
        return;
    add_handle_wait(kfwd_event, kfwd_drain, NULL);
    kageant_fwd_active_hook = kfwd_active;
    kageant_fwd_start_hook = kfwd_start;
    kfwd_ready = true;
}
