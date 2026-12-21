/*
 * kitty_hello_console.c - Windows Hello protected key files and FIDO
 * security keys in klink, kscp and ksftp (kitty.exe:
 * kitty_hello_terminal.c). Both wait in place, as in kittygen-cli: a
 * console tool runs no window messages, so the wait stops the login only
 * (at most the device's 60 s, within a server's login grace time). Owner:
 * kitty_hello.c's anchor window.
 *
 * Installed by a constructor: this file MUST be listed per target, an
 * archive member with nothing referencing it is dropped by the linker.
 */

#include <winsock2.h>
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "putty.h"
#include "ssh.h"
#include "kitty_sk.h"
#include "kitty_sk_testkey.h"   /* test builds: a key file as the device */
#include "kitty_hello.h"
#include "kitty_hello_keys.h"
#include "kitty_text.h"
#include "kitty_buildlabel.h"
#include "kitty_oldwin.h"       /* kitty_module_path_dup */

extern char *(*kitty_hello_keyfile_unlock_hook)(const char *path);
extern char *(*kitty_hello_keyfile_translate_hook)(const char *path,
                                                   const char *typed);
extern int (*kitty_hello_keyfile_protected_hook)(const char *path);

/* the anchor card's context line: program and key file name */
static void khc_set_context(const char *path)
{
    char line[220];
    char *exe = kitty_module_path_dup(NULL);  /* msvcrt.dll of Windows XP
                                               * has no _get_pgmptr */
    const char *prog = "klink", *base = path, *q;
    if (exe)
        for (prog = exe, q = exe; *q; q++)
            if (*q == '\\' || *q == '/')
                prog = q + 1;
    for (q = path; *q; q++)
        if (*q == '\\' || *q == '/')
            base = q + 1;
    snprintf(line, sizeof(line), KT_HELLO_CONTEXT_LINE_FMT, prog, base);
    sfree(exe);
    kitty_hello_set_context(line, NULL);
}

#ifdef KITTY_TEST_BUILD_LABEL
/* Test builds only: KITTY_TEST_HELLO_UNLOCK="<ms>:ok:<passphrase>" or
 * "<ms>:deny" stands in for Windows Hello (which no test lane has): waits
 * <ms>, then answers so. Unset: the real thing. */
static bool khc_test_door(char **pass)
{
    char *buf, *p, *q;
    DWORD n = GetEnvironmentVariableA("KITTY_TEST_HELLO_UNLOCK", NULL, 0);
    if (n == 0)
        return false;
    buf = snewn(n, char);
    if (GetEnvironmentVariableA("KITTY_TEST_HELLO_UNLOCK", buf, n) != n - 1 ||
        !(p = strchr(buf, ':'))) {
        sfree(buf);
        return false;
    }
    *p++ = '\0';
    Sleep((DWORD)atoi(buf));
    q = strchr(p, ':');
    if (q)
        *q++ = '\0';
    *pass = (!strcmp(p, "ok") && q) ? dupstr(q) : NULL;
    burnstr(buf);
    return true;
}
#endif

static char *khc_unlock(const char *path)
{
    char *pass = NULL;
#ifdef KITTY_TEST_BUILD_LABEL
    if (khc_test_door(&pass))
        return pass;
#endif
    if (!kageant_hello_has_sidecar(path))
        return NULL;
    khc_set_context(path);
    if (kageant_hello_unlock(path, NULL, &pass, NULL) == KAGEANT_HELLO_OK)
        return pass;
    burnstr(pass);
    kitty_hello_set_context(NULL, NULL);   /* not consumed on failure */
    return NULL;
}

static char *khc_translate(const char *path, const char *typed)
{
    return kageant_hello_translate(path, typed, NULL);
}

static int khc_protected(const char *path)
{
    return kageant_hello_has_sidecar(path);
}

/* FIDO: the device signs, Windows prompts for the touch (and the PIN) */
static const char *khc_sk_sign(ptrlen application, ptrlen key_handle,
                               unsigned key_flags, const ssh_keyalg *alg,
                               ptrlen data, SkAssertion *out)
{
#ifdef KITTY_TEST_BUILD_LABEL
    if (kitty_sk_test_doors()) {
        char ms[16];
        if (GetEnvironmentVariableA("KITTY_TEST_SK_DELAY_MS", ms,
                                    sizeof(ms)) && atoi(ms) > 0)
            Sleep((DWORD)atoi(ms));   /* the touch the test waits for */
        return kitty_sk_test_soft_sign(application, key_handle, key_flags,
                                       alg, data, out);
    }
#endif
    (void)alg;      /* the device knows the key's algorithm by its handle */
    return kitty_sk_assert(NULL, application, key_handle, key_flags, data,
                           out);
}

static void __attribute__((constructor)) khc_install(void)
{
    kitty_hello_keyfile_unlock_hook = khc_unlock;
    kitty_hello_keyfile_translate_hook = khc_translate;
    kitty_hello_keyfile_protected_hook = khc_protected;
    /* webauthn.dll loads at the first signature */
    sk_assert_provider = khc_sk_sign;
    /* the unlock and the signature on a worker, the console loop runs on
     * (kitty_hello_terminal.c). The hooks above: the in-place fallback. */
    kitty_hello_console_async_init();
}
