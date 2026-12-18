/*
 * kitty_kageant_decrypt.c - kageant: the decryption of a stored key (on
 * demand, after its passphrase prompt) in a worker thread. The agent keeps
 * answering other clients meanwhile. Requests for this key wait in the core
 * (pageant.c). A decryption longer than 250 ms shows the notice "kageant:
 * decrypting key" until it ends.
 */

#include <winsock2.h>
#include <windows.h>
#include <string.h>
#include <process.h>   /* _beginthreadex */

#include "putty.h"
#include "ssh.h"
#include "pageant.h"
#include "kitty_pageant.h"
#include "kitty_notice.h"
#include "kitty_text.h"

#define KKD_NOTICE_DELAY_MS 250
#define KKD_NOTICE_SECONDS  120   /* closed at the end of the decryption */

struct kkd_job {
    strbuf *blob;                /* a copy: removal frees the key's own */
    char *passphrase;
    char *comment;
    ssh2_userkey *key;           /* the worker's result */
    const char *error;           /* a static string */
    HANDLE finished;             /* set by the worker as its last step */
    HandleWait *wait;
    void (*done)(void *ctx, ssh2_userkey *key, const char *error);
    void *ctx;
};

static HWND kkd_tray;
static struct kkd_job *kkd_running;   /* the core runs one at a time */
static UINT_PTR kkd_timer;
static int kkd_notice_ctx;            /* the notice's identity */

static void kkd_job_free(struct kkd_job *j)
{
    if (j->passphrase)
        burnstr(j->passphrase);
    strbuf_free(j->blob);
    sfree(j->comment);
    sfree(j);
}

/* The worker: the decryption, nothing else. */
static unsigned __stdcall kkd_thread(void *v)
{
    struct kkd_job *j = (struct kkd_job *)v;
    const char *error = NULL;
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(j->blob));
    j->key = ppk_load_s(src, j->passphrase, &error);
    j->error = error;
    SetEvent(j->finished);
    return 0;
}

/* the notice's close callback: kitty_notice_close_ctx finds a notice by
 * its callback and context, a notice without one is never closed */
static void kkd_notice_closed(void *ctx, int clicked)
{
    (void)ctx;
    (void)clicked;
}

static VOID CALLBACK kkd_notice_due(HWND hwnd, UINT msg, UINT_PTR id,
                                    DWORD now)
{
    char *text;
    (void)hwnd; (void)msg; (void)now;
    KillTimer(NULL, id);
    if (id != kkd_timer)
        return;
    kkd_timer = 0;
    if (!kkd_running || !kkd_tray)
        return;
    text = dupprintf(KT_KA_DECRYPT_KEY_FMT, kkd_running->comment);
    kageant_trace_notice(KT_KA_DECRYPT_TITLE, text);
    kitty_notice_show_ex(KT_KA_DECRYPT_TITLE, text, KAGEANT_NOTICE_INFO,
                         KKD_NOTICE_SECONDS, kkd_tray, 0, kkd_notice_closed,
                         &kkd_notice_ctx);
    sfree(text);
}

/* Outside the handle wait's dispatch: the core resumes from here. */
static void kkd_deliver(void *v)
{
    struct kkd_job *j = (struct kkd_job *)v;
    if (kkd_timer) {
        KillTimer(NULL, kkd_timer);
        kkd_timer = 0;
    }
    kitty_notice_close_ctx(&kkd_notice_ctx);
    kkd_running = NULL;
    j->done(j->ctx, j->key, j->error);
    kkd_job_free(j);
}

static void kkd_finished(void *v)
{
    struct kkd_job *j = (struct kkd_job *)v;
    delete_handle_wait(j->wait);
    CloseHandle(j->finished);
    queue_toplevel_callback(kkd_deliver, j);
}

/* true: started, done() arrives on this thread later. false: the core
 * decrypts in place. */
static bool kkd_start(ptrlen keyfile, ptrlen passphrase, const char *comment,
                      void (*done)(void *ctx, ssh2_userkey *key,
                                   const char *error),
                      void *ctx)
{
    struct kkd_job *j;
    uintptr_t th;
    if (kkd_running)
        return false;
    j = snew(struct kkd_job);
    memset(j, 0, sizeof(*j));
    j->blob = strbuf_dup_nm(keyfile);
    j->passphrase = mkstr(passphrase);
    j->comment = dupstr(comment ? comment : "");
    j->done = done;
    j->ctx = ctx;
    j->finished = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (!j->finished) {
        kkd_job_free(j);
        return false;
    }
    j->wait = add_handle_wait(j->finished, kkd_finished, j);
    th = _beginthreadex(NULL, 0, kkd_thread, j, 0, NULL);
    if (!th) {
        delete_handle_wait(j->wait);
        CloseHandle(j->finished);
        kkd_job_free(j);
        return false;
    }
    CloseHandle((HANDLE)th);
    kkd_running = j;
    kkd_timer = SetTimer(NULL, 0, KKD_NOTICE_DELAY_MS, kkd_notice_due);
    return true;
}

void kageant_decrypt_install(HWND tray)
{
    kkd_tray = tray;
    kageant_decrypt_async_hook = kkd_start;
}

bool kageant_decrypt_busy(void)
{
    return kkd_running != NULL;
}
