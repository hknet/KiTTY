/*
 * kitty_hello_terminal.c - the terminal's side of Hello-protected key
 * files: implementations for the three hooks in ssh/userauth2-client.c.
 * With several terminals open, the anchor card carries the requesting
 * window's title and opens over it, so the user knows WHICH session
 * wants the authorization. Also the FIDO security key signature, which
 * runs the same way (kht_sk_*).
 */

#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <process.h>   /* _beginthreadex: kht_unlock_async */

#include "putty.h"
#include "ssh.h"
#include "kitty_sk.h"           /* FIDO security keys: kitty_sk_assert */
#include "kitty_sk_testkey.h"   /* test builds: a key file as the device */
#include "kitty_hello.h"
#include "kitty_hello_keys.h"
#include "kitty_text.h"     /* the anchor card's context line */
#include "kitty_buildlabel.h"   /* KITTY_TEST_BUILD_LABEL: the Hello test door */
#include "kitty_gui.h"
#include "kitty_oldwin.h"       /* kitty_module_path_dup */

extern char *(*kitty_hello_keyfile_unlock_hook)(const char *path);
extern char *(*kitty_hello_keyfile_translate_hook)(const char *path,
                                                   const char *typed);
extern int (*kitty_hello_keyfile_protected_hook)(const char *path);
extern int (*kitty_hello_keyfile_unlock_async_hook)(
    const char *path, void (*done)(void *ctx, char *pass), void *ctx,
    void **token);
extern void (*kitty_hello_keyfile_unlock_cancel_hook)(void *token);
extern int (*kitty_sk_sign_start_hook)(ssh_key *key, ptrlen data,
                                       unsigned flags,
                                       void (*done)(void *ctx), void *ctx,
                                       void **token);
extern void (*kitty_sk_sign_finish_hook)(void *token, ssh_key *key,
                                         ptrlen data, unsigned flags,
                                         BinarySink *bs);
extern void (*kitty_sk_sign_cancel_hook)(void *token);

static HWND kht_window;
/* klink, kscp, ksftp (kitty_hello_console_async_init): no window, no
 * message loop. The workers answer through an event the console loop
 * waits on (add_handle_wait) in place of the message-only window. */
static bool kht_console;

/* the anchor card's context line for `path` (line: 220 bytes) */
static void kht_context_line(const char *path, char *line, size_t size)
{
    char title[160];
    const char *base = path, *q;
    title[0] = '\0';
    if (kht_window && IsWindow(kht_window))
        GetWindowTextA(kht_window, title, sizeof(title));
    if (kht_console) {          /* the program's name: klink, kscp, ksftp */
        /* msvcrt.dll of Windows XP has no _get_pgmptr */
        char *exe = kitty_module_path_dup(NULL);
        const char *prog;
        if (exe) {
            prog = exe;
            for (q = exe; *q; q++)
                if (*q == '\\' || *q == '/')
                    prog = q + 1;
            snprintf(title, sizeof(title), "%s", prog);
            sfree(exe);
        }
    }
    for (q = path; *q; q++)
        if (*q == '\\' || *q == '/')
            base = q + 1;
    snprintf(line, size, KT_HELLO_CONTEXT_LINE_FMT,
             title[0] ? title : KT_CAP_KITTY, base);
}

static void kht_set_context(const char *path)
{
    char line[220];
    kht_context_line(path, line, sizeof(line));
    kitty_hello_set_context(line, kht_window);
}

static char *kht_unlock(const char *path)
{
    char *pass = NULL;
    if (!kageant_hello_has_sidecar(path))
        return NULL;
    kht_set_context(path);
    if (kageant_hello_unlock(path, kht_window, &pass, NULL) ==
            KAGEANT_HELLO_OK)
        return pass;
    burnstr(pass);
    kitty_hello_set_context(NULL, NULL);   /* not consumed on failure */
    return NULL;
}

/*
 * The same unlock without stopping the session. The Hello wait pumps only
 * window messages, so on the terminal's thread it held the network and the
 * callbacks for as long as the prompt stood - up to two minutes, inside the
 * server's login grace time - and the PRF path's nested pump ran them from
 * inside the login itself. Here the unlock runs on a worker thread
 * (kitty_hello_on_worker) and its answer comes back to the terminal's thread
 * through a message-only window and a top-level callback. A cancelled job
 * (the login went meanwhile) burns its passphrase unseen.
 */
#define WM_KHT_DONE (WM_APP + 0x3A3)
#define WM_KHT_SK_DONE (WM_APP + 0x3A4)   /* the security key's answer */
static void kht_sk_deliver(void *vctx);
struct kht_job {
    char *path;
    char context[220];       /* the anchor card's line, set by the worker */
    HWND owner;
    char *pass;
    int ret;
    volatile LONG cancelled;
    void (*done)(void *ctx, char *pass);
    void *ctx;
};
static HWND kht_sink;

static void kht_job_free(struct kht_job *j)
{
    if (j->pass)
        burnstr(j->pass);
    sfree(j->path);
    sfree(j);
}

static void kht_deliver(void *vctx)
{
    struct kht_job *j = (struct kht_job *)vctx;
    char *pass = NULL;
    if (!j->cancelled) {
        if (j->ret == KAGEANT_HELLO_OK) {
            pass = j->pass;
            j->pass = NULL;
        }
        j->done(j->ctx, pass);
    }
    kht_job_free(j);
}

/* The console's way back: a list of finished jobs, an event set by the
 * worker, the console loop's handle wait on it. */
struct kht_done {
    void (*deliver)(void *);
    void *job;
    struct kht_done *next;
};
static struct kht_done *kht_done_head, *kht_done_tail;
static CRITICAL_SECTION kht_done_cs;
static HANDLE kht_wake;
static HandleWait *kht_wake_wait;

static void kht_wake_cb(void *unused)
{
    struct kht_done *d;
    (void)unused;
    for (;;) {
        EnterCriticalSection(&kht_done_cs);
        d = kht_done_head;
        if (d) {
            kht_done_head = d->next;
            if (!kht_done_head)
                kht_done_tail = NULL;
        }
        LeaveCriticalSection(&kht_done_cs);
        if (!d)
            break;
        queue_toplevel_callback(d->deliver, d->job);
        sfree(d);
    }
}

/* From a worker: the job's answer to the login's thread */
static void kht_post(UINT msg, void (*deliver)(void *), void *job)
{
    if (kht_console) {
        struct kht_done *d = snew(struct kht_done);
        d->deliver = deliver;
        d->job = job;
        d->next = NULL;
        EnterCriticalSection(&kht_done_cs);
        if (kht_done_tail)
            kht_done_tail->next = d;
        else
            kht_done_head = d;
        kht_done_tail = d;
        LeaveCriticalSection(&kht_done_cs);
        SetEvent(kht_wake);
        return;
    }
    PostMessage(kht_sink, msg, 0, (LPARAM)job);
}

static LRESULT CALLBACK kht_sink_proc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    if (msg == WM_KHT_DONE) {
        /* outside this window's message: the login resumes from there */
        queue_toplevel_callback(kht_deliver, (void *)lp);
        return 0;
    }
    if (msg == WM_KHT_SK_DONE) {
        queue_toplevel_callback(kht_sk_deliver, (void *)lp);
        return 0;
    }
    return DefWindowProc(h, msg, wp, lp);
}

#ifdef KITTY_TEST_BUILD_LABEL
/* Test builds only: KITTY_TEST_HELLO_UNLOCK="<ms>:ok:<passphrase>" or
 * "<ms>:deny" stands in for Windows Hello (which no test lane has) - the
 * worker waits <ms>, then answers so. Unset: the real thing. */
static bool kht_test_door(struct kht_job *j)
{
    char buf[512], *p, *q;
    DWORD n = GetEnvironmentVariableA("KITTY_TEST_HELLO_UNLOCK", buf, sizeof(buf));
    if (n == 0 || n >= sizeof(buf))
        return false;
    p = strchr(buf, ':');
    if (!p)
        return false;
    *p++ = '\0';
    Sleep((DWORD)atoi(buf));
    q = strchr(p, ':');
    if (q)
        *q++ = '\0';
    if (!strcmp(p, "ok") && q) {
        j->pass = dupstr(q);
        j->ret = KAGEANT_HELLO_OK;
    } else {
        j->ret = KAGEANT_HELLO_DENIED;
    }
    return true;
}
/* KITTY_TEST_HELLO_UNLOCK_TRACE=<file>: a line per unlock step, "<step>
 * <tick> <job>", appended */
static void kht_trace(struct kht_job *j, const char *step)
{
    char *path;
    FILE *f;
    DWORD n = GetEnvironmentVariableA("KITTY_TEST_HELLO_UNLOCK_TRACE", NULL, 0);
    if (n == 0)
        return;
    path = snewn(n, char);
    if (GetEnvironmentVariableA("KITTY_TEST_HELLO_UNLOCK_TRACE", path, n) + 1
            == n && (f = fopen(path, "a")) != NULL) {
        fprintf(f, "%s %lu %p\n", step, (unsigned long)GetTickCount(),
                (void *)j);
        fclose(f);
    }
    sfree(path);
}
#endif

/* One unlock at a time per process: the Hello layer keeps its key cache,
 * its detail line and the anchor card's context in process-wide state, the
 * worker path has no other serialisation (khw_run_on_thread runs the call
 * at once there). A second unlock (a restarted session while the first
 * prompt still stands) waits for the first. Created on the terminal's
 * thread before the first worker starts. */
static HANDLE kht_lock;

static unsigned __stdcall kht_thread(void *v)
{
    struct kht_job *j = (struct kht_job *)v;
    kitty_hello_on_worker();
    if (kht_lock)
        WaitForSingleObject(kht_lock, INFINITE);
    /* cancelled while waiting: its login is gone, no prompt for it */
    if (!InterlockedCompareExchange(&j->cancelled, 0, 0)) {
        kitty_hello_set_context(j->context, j->owner);
#ifdef KITTY_TEST_BUILD_LABEL
        kht_trace(j, "start");
        if (!kht_test_door(j))
#endif
            j->ret = kageant_hello_unlock(j->path, j->owner, &j->pass, NULL);
        if (j->ret != KAGEANT_HELLO_OK)
            kitty_hello_set_context(NULL, NULL);   /* not consumed */
#ifdef KITTY_TEST_BUILD_LABEL
        kht_trace(j, "end");
    } else {
        kht_trace(j, "skipped");
#endif
    }
    if (kht_lock)
        ReleaseMutex(kht_lock);
    kht_post(WM_KHT_DONE, kht_deliver, j);
    return 0;
}

/* The message-only window the workers answer through. Also: the lock that
 * keeps one prompt at a time. false: no window, the caller works in place. */
static bool kht_sink_ready(void)
{
    if (kht_console) {
        if (!kht_wake) {
            kht_wake = CreateEvent(NULL, FALSE, FALSE, NULL);
            if (!kht_wake)
                return false;
            kht_wake_wait = add_handle_wait(kht_wake, kht_wake_cb, NULL);
        }
    } else if (!kht_sink) {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = kht_sink_proc;
        wc.hInstance = GetModuleHandle(NULL);
        wc.lpszClassName = "KiTTYHelloSink";
        RegisterClassA(&wc);
        kht_sink = CreateWindowExA(0, "KiTTYHelloSink", "", 0, 0, 0, 0, 0,
                                   HWND_MESSAGE, NULL, GetModuleHandle(NULL),
                                   NULL);
        if (!kht_sink)
            return false;
    }
    if (!kht_lock)
        kht_lock = CreateMutexA(NULL, FALSE, NULL);
    return true;
}

/* Start the unlock of `path`. done(ctx, passphrase or NULL) arrives on this
 * thread later. 0: nothing to unlock this way (no Hello sidecar), go on to
 * the prompt; *token then stays NULL. */
static int kht_unlock_async(const char *path,
                            void (*done)(void *ctx, char *pass), void *ctx,
                            void **token)
{
    struct kht_job *j;
    uintptr_t th;
    *token = NULL;
#ifdef KITTY_TEST_BUILD_LABEL
    if (!GetEnvironmentVariableA("KITTY_TEST_HELLO_UNLOCK", NULL, 0))
#endif
    if (!kageant_hello_has_sidecar(path))
        return 0;
    if (!kht_sink_ready())
        return 0;
    j = snew(struct kht_job);
    memset(j, 0, sizeof(*j));
    j->path = dupstr(path);
    kht_context_line(path, j->context, sizeof(j->context));
    j->owner = kht_window;
    j->ret = KAGEANT_HELLO_ERROR;
    j->done = done;
    j->ctx = ctx;
    th = _beginthreadex(NULL, 0, kht_thread, j, 0, NULL);
    if (!th) {
        kht_job_free(j);
        return 0;
    }
    CloseHandle((HANDLE)th);
    *token = j;
    return 1;
}

/* The requesting login is gone: its done() must not run. */
static void kht_unlock_cancel(void *token)
{
    if (token)
        InterlockedExchange(&((struct kht_job *)token)->cancelled, 1);
}

static char *kht_translate(const char *path, const char *typed)
{
    return kageant_hello_translate(path, typed, NULL);
}

static int kht_protected(const char *path)
{
    return kageant_hello_has_sidecar(path);
}

/*
 * FIDO security key signatures (kitty_sk_sign_*_hook in
 * ssh/userauth2-client.c). The device waits up to a minute for the touch:
 * the request runs on a worker thread as the Hello unlock above, its answer
 * comes back the same way. The key stays on the terminal's thread:
 * ssh_key_sign runs there twice, first with kht_sk_capture as the provider
 * (copies of what the device needs, for the worker), then with
 * kht_sk_replay (the device's answer). A certificate of a FIDO key signs
 * through its base key, the same way.
 */
struct kht_sk_job {
    strbuf *application, *key_handle, *data;
    unsigned key_flags;
    const ssh_keyalg *alg;
    SkAssertion as;            /* the device's answer */
    char err[200];             /* why there is none, "" on success */
    HWND owner;
    bool delivered;            /* done() ran, finish or cancel frees */
    volatile LONG cancelled;
    void (*done)(void *ctx);
    void *ctx;
};
static struct kht_sk_job *kht_sk_current;   /* the capture or replay job */
#ifdef KITTY_TEST_BUILD_LABEL
static bool kht_sk_soft;       /* KITTY_TEST_SK_SOFTKEY: no device */
#endif

static void kht_sk_job_free(struct kht_sk_job *j)
{
    if (j->application)
        strbuf_free(j->application);
    if (j->key_handle)
        strbuf_free(j->key_handle);
    if (j->data)
        strbuf_free(j->data);
    strbuf_free(j->as.auth_data);
    strbuf_free(j->as.signature);
    sfree(j);
}

static const char *kht_sk_capture(ptrlen application, ptrlen key_handle,
                                  unsigned key_flags, const ssh_keyalg *alg,
                                  ptrlen data, SkAssertion *out)
{
    struct kht_sk_job *j = kht_sk_current;
    (void)out;
    j->application = strbuf_dup(application);
    j->key_handle = strbuf_dup(key_handle);
    j->data = strbuf_dup(data);
    j->key_flags = key_flags;
    j->alg = alg;
    return "request handed to the worker";    /* never shown */
}

static const char *kht_sk_replay(ptrlen application, ptrlen key_handle,
                                 unsigned key_flags, const ssh_keyalg *alg,
                                 ptrlen data, SkAssertion *out)
{
    struct kht_sk_job *j = kht_sk_current;
    (void)application; (void)key_handle; (void)key_flags; (void)alg;
    (void)data;
    if (j->err[0])
        return j->err;
    put_datapl(out->auth_data, ptrlen_from_strbuf(j->as.auth_data));
    put_datapl(out->signature, ptrlen_from_strbuf(j->as.signature));
    return NULL;
}

static unsigned __stdcall kht_sk_thread(void *v)
{
    struct kht_sk_job *j = (struct kht_sk_job *)v;
    const char *err = NULL;
    kitty_hello_on_worker();
    if (kht_lock)
        WaitForSingleObject(kht_lock, INFINITE);
    if (InterlockedCompareExchange(&j->cancelled, 0, 0)) {
        err = KT_SK_CANCELLED;      /* its login is gone, no prompt */
#ifdef KITTY_TEST_BUILD_LABEL
    } else if (kht_sk_soft) {
        char ms[16];
        if (GetEnvironmentVariableA("KITTY_TEST_SK_DELAY_MS", ms,
                                    sizeof(ms)) && atoi(ms) > 0)
            Sleep((DWORD)atoi(ms));   /* the touch the test waits for */
        err = kitty_sk_test_soft_sign(
            ptrlen_from_strbuf(j->application),
            ptrlen_from_strbuf(j->key_handle), j->key_flags, j->alg,
            ptrlen_from_strbuf(j->data), &j->as);
#endif
    } else {
        err = kitty_sk_assert(j->owner, ptrlen_from_strbuf(j->application),
                              ptrlen_from_strbuf(j->key_handle),
                              j->key_flags, ptrlen_from_strbuf(j->data),
                              &j->as);
    }
    if (err)    /* kitty_sk_assert's text is static: copied under the lock */
        snprintf(j->err, sizeof(j->err), "%s", err);
    if (kht_lock)
        ReleaseMutex(kht_lock);
    kht_post(WM_KHT_SK_DONE, kht_sk_deliver, j);
    return 0;
}

static void kht_sk_deliver(void *vctx)
{
    struct kht_sk_job *j = (struct kht_sk_job *)vctx;
    if (InterlockedCompareExchange(&j->cancelled, 0, 0)) {
        kht_sk_job_free(j);
        return;
    }
    j->delivered = true;
    j->done(j->ctx);
}

static int kht_sk_sign_start(ssh_key *key, ptrlen data, unsigned flags,
                             void (*done)(void *ctx), void *ctx, void **token)
{
    struct kht_sk_job *j;
    strbuf *none;
    uintptr_t th;
    sk_assert_fn prev;
    *token = NULL;
    if (!kht_sink_ready())
        return 0;
    j = snew(struct kht_sk_job);
    memset(j, 0, sizeof(*j));
    j->as.auth_data = strbuf_new_nm();
    j->as.signature = strbuf_new_nm();
    none = strbuf_new();
    kht_sk_current = j;
    prev = sk_assert_provider;  /* klink, kscp, ksftp: their own, kept */
    sk_assert_provider = kht_sk_capture;
    ssh_key_sign(key, data, flags, BinarySink_UPCAST(none));
    sk_assert_provider = prev;
    kht_sk_current = NULL;
    strbuf_free(none);
    if (!j->application) {      /* no device request: signed in place */
        kht_sk_job_free(j);
        return 0;
    }
    j->owner = kht_window;
    j->done = done;
    j->ctx = ctx;
    th = _beginthreadex(NULL, 0, kht_sk_thread, j, 0, NULL);
    if (!th) {
        kht_sk_job_free(j);
        return 0;
    }
    CloseHandle((HANDLE)th);
    *token = j;
    return 1;
}

static void kht_sk_sign_finish(void *token, ssh_key *key, ptrlen data,
                               unsigned flags, BinarySink *bs)
{
    struct kht_sk_job *j = (struct kht_sk_job *)token;
    sk_assert_fn prev = sk_assert_provider;
    kht_sk_current = j;
    sk_assert_provider = kht_sk_replay;
    ssh_key_sign(key, data, flags, bs);
    sk_assert_provider = prev;
    kht_sk_current = NULL;
    kht_sk_job_free(j);
}

/* The requesting login is gone: before the answer, the answer frees the
 * job unseen. After it (done ran, finish did not): freed here. */
static void kht_sk_sign_cancel(void *token)
{
    struct kht_sk_job *j = (struct kht_sk_job *)token;
    if (!j)
        return;
    if (j->delivered)
        kht_sk_job_free(j);
    else
        InterlockedExchange(&j->cancelled, 1);
}

/* Install the hooks; the window is the terminal's, for the anchor card
 * and its context line. Call once the window exists. */
void kitty_hello_terminal_init(HWND terminal_window)
{
    kht_window = terminal_window;
    kitty_hello_keyfile_unlock_hook = kht_unlock;
    kitty_hello_keyfile_unlock_async_hook = kht_unlock_async;
    kitty_hello_keyfile_unlock_cancel_hook = kht_unlock_cancel;
    kitty_hello_keyfile_translate_hook = kht_translate;
    kitty_hello_keyfile_protected_hook = kht_protected;
    /* FIDO security keys: webauthn.dll loads at the first signature */
    kitty_sk_sign_start_hook = kht_sk_sign_start;
    kitty_sk_sign_finish_hook = kht_sk_sign_finish;
    kitty_sk_sign_cancel_hook = kht_sk_sign_cancel;
#ifdef KITTY_TEST_BUILD_LABEL
    kht_sk_soft = kitty_sk_test_doors();
#endif
}

/* klink, kscp, ksftp: the same asynchronous unlock and signature (the
 * console loop runs on meanwhile, its output in order). Their in-place
 * hooks (kitty_hello_console.c) stay for the rest. */
void kitty_hello_console_async_init(void)
{
    kht_console = true;
    kht_window = NULL;
    InitializeCriticalSection(&kht_done_cs);
    kitty_hello_keyfile_unlock_async_hook = kht_unlock_async;
    kitty_hello_keyfile_unlock_cancel_hook = kht_unlock_cancel;
    kitty_sk_sign_start_hook = kht_sk_sign_start;
    kitty_sk_sign_finish_hook = kht_sk_sign_finish;
    kitty_sk_sign_cancel_hook = kht_sk_sign_cancel;
#ifdef KITTY_TEST_BUILD_LABEL
    kht_sk_soft = kitty_sk_test_doors();
#endif
}
