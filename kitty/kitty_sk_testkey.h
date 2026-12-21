/*
 * kitty_sk_testkey.h - test builds only: a key file stands in for a FIDO
 * security key (kitty_sk_testkey.c). Needs ssh.h first.
 */
#ifndef KITTY_SK_TESTKEY_H
#define KITTY_SK_TESTKEY_H

#include <stdbool.h>

/* Reads KITTY_TEST_SK_TIMEOUT_MS and KITTY_TEST_SK_SOFTKEY: true while a
 * key file stands in for the device. */
bool kitty_sk_test_doors(void);

/* The device's answer, made by that key file (sk_assert_fn). */
const char *kitty_sk_test_soft_sign(ptrlen application, ptrlen key_handle,
                                    unsigned key_flags, const ssh_keyalg *alg,
                                    ptrlen data, SkAssertion *out);

#endif
