/*
 * kitty_ppk_async.c - the costly decryption of a PPK 3 key file (Argon2)
 * in a worker thread, for kitty.exe, klink, kscp and ksftp: the session's
 * thread keeps running, the terminal window answers. The worker reports
 * through a handle wait, served by the window's message loop and by
 * cliloop.c. Installs the hooks of ssh/userauth2-client.c from a
 * constructor: this file MUST be listed per target, an archive member
 * with no reference is dropped by the linker.
 */

#include <winsock2.h>
#include <windows.h>
#include <string.h>
#include <process.h>   /* _beginthreadex */

#include "putty.h"
#include "ssh.h"

extern int (*kitty_ppk_load_async_hook)(
    const Filename *keyfile, const char *passphrase,
    void (*done)(void *ctx, ssh2_userkey *key, const char *error),
    void *ctx, void **token);
extern void (*kitty_ppk_load_cancel_hook)(void *token);
extern int (*kitty_decrypt_spinner_hook)(Seat *seat);

struct kpa_job {
    Filename *keyfile;
    char *passphrase;
    ssh2_userkey *key;           /* the worker's result */
    const char *error;           /* a static string */
    HANDLE finished;             /* set by the worker as its last step */
    HandleWait *wait;
    bool cancelled;              /* session thread only */
    void (*done)(void *ctx, ssh2_userkey *key, const char *error);
    void *ctx;
};

static void kpa_key_free(ssh2_userkey *key)
{
    if (key && key != SSH2_WRONG_PASSPHRASE) {
        ssh_key_free(key->key);
        sfree(key->comment);
        sfree(key);
    }
}

static void kpa_job_free(struct kpa_job *j)
{
    if (j->passphrase)
        burnstr(j->passphrase);
    filename_free(j->keyfile);
    sfree(j);
}

/* The worker: the file read and the decryption, nothing else. Not
 * ppk_load_f: its format hook belongs to the session thread. */
static unsigned __stdcall kpa_thread(void *v)
{
    struct kpa_job *j = (struct kpa_job *)v;
    const char *error = NULL;
    LoadedFile *lf = lf_load_keyfile(j->keyfile, &error);
    if (lf) {
        j->key = ppk_load_s(BinarySource_UPCAST(lf), j->passphrase, &error);
        lf_free(lf);
    }
    j->error = error;
    SetEvent(j->finished);
    return 0;
}

/* Outside the handle wait's dispatch: the login resumes from here. */
static void kpa_deliver(void *v)
{
    struct kpa_job *j = (struct kpa_job *)v;
    if (j->cancelled)
        kpa_key_free(j->key);
    else
        j->done(j->ctx, j->key, j->error);
    kpa_job_free(j);
}

static void kpa_finished(void *v)
{
    struct kpa_job *j = (struct kpa_job *)v;
    delete_handle_wait(j->wait);
    CloseHandle(j->finished);
    queue_toplevel_callback(kpa_deliver, j);
}

/* 1: started, done() arrives on this thread later. 0: not a PPK 3 key file
 * with a passphrase (no Argon2), the caller loads it in place. */
static int kpa_load_async(const Filename *keyfile, const char *passphrase,
                          void (*done)(void *ctx, ssh2_userkey *key,
                                       const char *error),
                          void *ctx, void **token)
{
    struct kpa_job *j;
    unsigned ver = 0;
    bool enc = false;
    uintptr_t th;
    *token = NULL;
    if (!ppk_format_f(keyfile, &ver, &enc) || ver != 3 || !enc)
        return 0;
    j = snew(struct kpa_job);
    memset(j, 0, sizeof(*j));
    j->keyfile = filename_copy(keyfile);
    j->passphrase = passphrase ? dupstr(passphrase) : NULL;
    j->done = done;
    j->ctx = ctx;
    j->finished = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (!j->finished) {
        kpa_job_free(j);
        return 0;
    }
    j->wait = add_handle_wait(j->finished, kpa_finished, j);
    th = _beginthreadex(NULL, 0, kpa_thread, j, 0, NULL);
    if (!th) {
        delete_handle_wait(j->wait);
        CloseHandle(j->finished);
        kpa_job_free(j);
        return 0;
    }
    CloseHandle((HANDLE)th);
    *token = j;
    return 1;
}

/* The requesting login is gone: its done() must not run. */
static void kpa_cancel(void *token)
{
    if (token)
        ((struct kpa_job *)token)->cancelled = true;
}

/* The spinner beside "Decrypting the key...": on a console only, the line
 * drawn again after a carriage return (2). Standard error to a file or
 * pipe: no spinner (0). kitty.exe replaces this hook (windows/window.c). */
static int kpa_spinner(Seat *seat)
{
    DWORD mode;
    HANDLE h = GetStdHandle(STD_ERROR_HANDLE);
    (void)seat;
    if (h == NULL || h == INVALID_HANDLE_VALUE || !GetConsoleMode(h, &mode))
        return 0;
    return 2;
}

static void __attribute__((constructor)) kpa_install(void)
{
    kitty_ppk_load_async_hook = kpa_load_async;
    kitty_ppk_load_cancel_hook = kpa_cancel;
    kitty_decrypt_spinner_hook = kpa_spinner;
}
