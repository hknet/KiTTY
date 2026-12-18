/*
 * kitty_kageant_decrypt.c - kageant: the decryption of a stored key (on
 * demand, after its passphrase prompt) in a worker thread. The agent keeps
 * answering other clients meanwhile. Requests for this key wait in the core
 * (pageant.c). A decryption longer than 250 ms shows the notice "kageant:
 * decrypting key" until it ends.
 *
 * A key file added (Add Key, Key List > Decrypt, the startup keys, the
 * command line): the same worker, the caller waits in kkd_load_wait. Agent
 * requests are served meanwhile. The windows of kageant work as beside a
 * message box: move, repaint, minimize. Their controls are greyed. A click
 * or a key beeps. A close waits until the end.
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
#include "kitty_busy_input.h"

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

/* ---- a key file added: the caller waits ---------------------------- */

static int kkd_file_notice_ctx;       /* the notice's identity */
static bool kkd_file_notice_on;

/* the notice of a key file: open across the attempts with the cached
 * passphrases, closed at the end of the last one */
static void kkd_file_notice_close(void)
{
    if (kkd_file_notice_on) {
        kitty_notice_close_ctx(&kkd_file_notice_ctx);
        kkd_file_notice_on = false;
    }
}

static void kkd_file_notice_show(const Filename *fn)
{
    const char *path = filename_to_str(fn);
    const char *base = strrchr(path, '\\');
    char *text = dupprintf(KT_KA_DECRYPT_FILE_FMT, base ? base + 1 : path);
    kageant_trace_notice(KT_KA_DECRYPT_TITLE, text);
    kitty_notice_show_ex(KT_KA_DECRYPT_TITLE, text, KAGEANT_NOTICE_INFO,
                         KKD_NOTICE_SECONDS, kkd_tray, 0, kkd_notice_closed,
                         &kkd_file_notice_ctx);
    kkd_file_notice_on = true;
    sfree(text);
}

static bool kkd_loading;

bool kageant_decrypt_loading(void)
{
    return kkd_loading;
}

/* The worker only for a PPK 3 key file with a passphrase (Argon2), as in
 * kitty.exe: ppk_load_f reports the file format on this thread, a PPK 1
 * file warns in a message box. */
static ssh2_userkey *kkd_load_wait(const Filename *fn, const char *passphrase,
                                   const char **error)
{
    static bool busy;
    unsigned ver = 0;
    bool enc = false, quit = false;
    WPARAM quitcode = 0;
    struct kkd_job *j;
    LoadedFile *lf;
    uintptr_t th;
    DWORD start;
    ssh2_userkey *key;

    if (busy || !ppk_format_f(fn, &ver, &enc) || ver != 3 || !enc) {
        kkd_file_notice_close();
        return ppk_load_f(fn, passphrase, error);
    }
    lf = lf_load_keyfile(fn, error);
    if (!lf) {
        kkd_file_notice_close();
        *error = "can't open file";
        return NULL;
    }
    j = snew(struct kkd_job);
    memset(j, 0, sizeof(*j));
    j->blob = strbuf_dup_nm(make_ptrlen(lf->data, lf->len));
    lf_free(lf);
    j->passphrase = dupstr(passphrase ? passphrase : "");
    j->finished = CreateEvent(NULL, TRUE, FALSE, NULL);
    th = j->finished ?
        _beginthreadex(NULL, 0, kkd_thread, j, 0, NULL) : 0;
    if (!th) {
        if (j->finished)
            CloseHandle(j->finished);
        kkd_job_free(j);
        kkd_file_notice_close();
        return ppk_load_f(fn, passphrase, error);
    }
    CloseHandle((HANDLE)th);

    busy = true;
    kkd_loading = true;
    kitty_busy_input_begin();
    start = GetTickCount();
    while (1) {
        HandleWaitList *hwl = get_handle_wait_list();
        HANDLE hs[MAXIMUM_WAIT_OBJECTS];
        DWORD n = 0, r;
        MSG m;
        int i;
        hs[n++] = j->finished;
        for (i = 0; i < hwl->nhandles && n < MAXIMUM_WAIT_OBJECTS - 1; i++)
            hs[n++] = hwl->handles[i];
        r = MsgWaitForMultipleObjects(n, hs, FALSE, 50, QS_ALLINPUT);
        if (r == WAIT_OBJECT_0) {
            handle_wait_list_free(hwl);
            break;
        }
        if (r > WAIT_OBJECT_0 && r < WAIT_OBJECT_0 + n)
            handle_wait_activate(hwl, (int)(r - WAIT_OBJECT_0 - 1));
        handle_wait_list_free(hwl);
        run_toplevel_callbacks();
        while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) {
                quit = true;
                quitcode = m.wParam;
                break;
            }
            if (kitty_busy_input_held(&m))
                continue;
            TranslateMessage(&m);
            DispatchMessage(&m);
        }
        if (quit)
            break;
        if (!kkd_file_notice_on &&
            GetTickCount() - start >= KKD_NOTICE_DELAY_MS)
            kkd_file_notice_show(fn);
    }
    busy = false;
    kkd_loading = false;
    kitty_busy_input_end();
    if (quit) {
        /* kageant exits: the worker keeps its job, the process ends */
        PostQuitMessage((int)quitcode);
        kkd_file_notice_close();
        *error = "kageant exits";
        return NULL;
    }
    CloseHandle(j->finished);
    key = j->key;
    *error = j->error;
    j->key = NULL;
    kkd_job_free(j);
    if (key != SSH2_WRONG_PASSPHRASE)
        kkd_file_notice_close();
    return key;
}

/* a key file added: also in a second kageant that hands its command
 * line keys to the running one (no tray window, the notice all the same) */
void kageant_decrypt_install_load(void)
{
    kageant_ppk_load_wait_hook = kkd_load_wait;
    kageant_ppk_load_end_hook = kkd_file_notice_close;
}

void kageant_decrypt_install(HWND tray)
{
    kkd_tray = tray;
    kageant_decrypt_async_hook = kkd_start;
    kageant_decrypt_install_load();
}

bool kageant_decrypt_busy(void)
{
    return kkd_running != NULL;
}
