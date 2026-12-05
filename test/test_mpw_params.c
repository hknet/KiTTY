/*
 * The master password's Argon2id cost must stay inside the limits PuTTY
 * enforces for PPK files.
 *
 * A value's tag carries its Argon2 cost, checked at run time against the
 * limits in kitty/kitty_mpw_value.h (kitty_mpw_derive_kdf). The costs KiTTY
 * writes come from compile-time constants: the legacy cost (kitty/kitty_mpw.h)
 * and the cost of a new tag (KMPW_NEW_MEM, at least KMPW_NEW_PASSES_MIN
 * passes). A bad constant would go unnoticed until master passwords stopped
 * working. PuTTY 0.85 added argon2_params_bad(). This test checks OUR
 * numbers and the corners of the accepted range with it, so tuning them fails
 * the build's test run rather than the user's next unlock.
 *
 * It also checks the two nearby assumptions the envelope relies on: the derived
 * material is big enough to be split into an AES-256 key and an HMAC-SHA-256
 * key, and the salt is a sane length.
 */
#include <stdio.h>
#include <string.h>
#include "putty.h"
#include "ssh.h"
#include "kitty/kitty_mpw.h"

const char *appname = "test_mpw_params";

void modalfatalbox(const char *p, ...)
{
    va_list ap;
    fprintf(stderr, "FATAL ERROR: ");
    va_start(ap, p);
    vfprintf(stderr, p, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

static int fails = 0;

static void check_legal(unsigned mem, unsigned passes, const char *what)
{
    char *err = argon2_params_bad(mem, passes, KITTY_MPW_ARGON_PARALLEL,
                                  KITTY_MPW_DERIVED_LEN, /* passphrase */ 16,
                                  KITTY_MPW_SALT_LEN, 0, 0);
    if (err) {
        printf("%-58s FAILED: %s\n", what, err);
        sfree(err);
        fails++;
    } else {
        printf("%-58s ok\n", what);
    }
}

static void check(bool cond, const char *what)
{
    printf("%-58s %s\n", what, cond ? "ok" : "FAILED");
    if (!cond)
        fails++;
}

int main(void)
{
    /*
     * The tag length argon2 is asked for is the whole derived block, and the
     * passphrase/salt lengths are the ones the envelope actually uses: a
     * realistic passphrase and KITTY_MPW_SALT_LEN of salt. The zeroes are the
     * optional secret and associated data, which the master password does not
     * use.
     */
    char *err = argon2_params_bad(KITTY_MPW_ARGON_MEM,
                                  KITTY_MPW_ARGON_PASSES,
                                  KITTY_MPW_ARGON_PARALLEL,
                                  KITTY_MPW_DERIVED_LEN,
                                  /* passphrase */ 16,
                                  KITTY_MPW_SALT_LEN, 0, 0);
    if (err) {
        printf("%-58s FAILED: %s\n",
               "master-password Argon2 parameters are legal", err);
        sfree(err);
        fails++;
    } else {
        printf("%-58s ok\n", "master-password Argon2 parameters are legal");
    }

    /* The same numbers, spelled out, so a failure says WHICH rule broke rather
     * than only that something did. */
    check(KITTY_MPW_ARGON_PARALLEL >= 1, "parallelism is at least 1");
    check(KITTY_MPW_ARGON_PASSES >= 1, "passes is at least 1");
    check(KITTY_MPW_ARGON_MEM >= 8 * KITTY_MPW_ARGON_PARALLEL,
          "memory is at least 8 x parallelism");

    /* What the envelope splits the output into (kitty_mpw.c): AES-256 key and
     * an HMAC-SHA-256 key. */
    check(KITTY_MPW_DERIVED_LEN >= 32 + 32,
          "derived material covers an AES-256 key and a MAC key");
    check(KITTY_MPW_SALT_LEN >= 16, "salt is at least 16 bytes");

    /* The MPW3 costs: a new tag, then the corners a stored tag may hold */
    check_legal(KMPW_NEW_MEM, KMPW_NEW_PASSES_MIN, "a new tag's cost is legal");
    check_legal(KMPW_V3_MEM_MIN, KMPW_V3_PASSES_MIN, "the smallest accepted tag is legal");
    check_legal(KMPW_V3_MEM_MAX, KMPW_V3_PASSES_MAX, "the largest accepted tag is legal");
    check(KMPW_NEW_MEM >= KMPW_V3_MEM_MIN && KMPW_NEW_MEM <= KMPW_V3_MEM_MAX,
          "a new tag's memory is inside the accepted range");
    check(KMPW_NEW_PASSES_MIN >= KMPW_V3_PASSES_MIN &&
          KMPW_NEW_PASSES_MIN <= KMPW_V3_PASSES_MAX,
          "a new tag's minimum passes are inside the accepted range");
    check(KMPW_LEGACY_MEM == KITTY_MPW_ARGON_MEM &&
          KMPW_LEGACY_PASSES == KITTY_MPW_ARGON_PASSES,
          "the legacy cost matches the MPW1 constants");

    if (fails) {
        printf("\n%d check(s) failed\n", fails);
        return 1;
    }
    printf("\nTest suite passed\n");
    return 0;
}
