/*
 * kitty_sk_testkey.c - test builds only: a key file stands in for a FIDO
 * security key, no test lane has a device. kageant and the terminal.
 *
 * KITTY_TEST_SK_SOFTKEY=<an unencrypted Ed25519, ECDSA P-256 or P-384 PPK
 * file>: that key signs what a security key of the matching type would
 * (ECDSA as DER, as a device answers), so a real sshd can check a whole
 * login. KITTY_TEST_SK_TIMEOUT_MS shortens Windows' wait for a device (a
 * sign with no device ends in seconds).
 */

#include <winsock2.h>
#include <windows.h>
#include <stdlib.h>

#include "putty.h"
#include "ssh.h"
#include "kitty_sk.h"
#include "kitty_sk_testkey.h"
#include "kitty_buildlabel.h"

#ifdef KITTY_TEST_BUILD_LABEL

static ssh2_userkey *softkey;   /* the device stand-in */

const char *kitty_sk_test_soft_sign(ptrlen application, ptrlen key_handle,
                                    unsigned key_flags, const ssh_keyalg *alg,
                                    ptrlen data, SkAssertion *out)
{
    unsigned char h[32];
    (void)key_handle;
    if (ssh_sk_base_alg(alg) != ssh_key_alg(softkey->key))
        return "the test stand-in holds a key of another type";
    hash_simple(&ssh_sha256, application, h);
    put_data(out->auth_data, h, 32);
    put_byte(out->auth_data, SSH_SK_USER_PRESENCE_REQD |
             (key_flags & SSH_SK_USER_VERIFICATION_REQD));
    put_uint32(out->auth_data, 1);
    strbuf *msg = strbuf_dup(ptrlen_from_strbuf(out->auth_data));
    hash_simple(&ssh_sha256, data, h);
    put_data(msg, h, 32);
    strbuf *bsig = strbuf_new();
    ssh_key_sign(softkey->key, ptrlen_from_strbuf(msg), 0,
                 BinarySink_UPCAST(bsig));
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(bsig));
    get_string(src);
    ptrlen inner = get_string(src);
    if (alg == &ssh_sk_ed25519) {
        put_datapl(out->signature, inner);
    } else {
        /* SSH mpint r, s -> DER SEQUENCE { INTEGER r, INTEGER s }: an
         * mpint's bytes are a minimal positive DER integer's */
        BinarySource is[1];
        BinarySource_BARE_INIT_PL(is, inner);
        ptrlen r = get_string(is), s = get_string(is);
        put_byte(out->signature, 0x30);
        put_byte(out->signature, (unsigned char)(4 + r.len + s.len));
        put_byte(out->signature, 0x02);
        put_byte(out->signature, (unsigned char)r.len);
        put_datapl(out->signature, r);
        put_byte(out->signature, 0x02);
        put_byte(out->signature, (unsigned char)s.len);
        put_datapl(out->signature, s);
    }
    strbuf_free(bsig);
    strbuf_free(msg);
    return NULL;
}

bool kitty_sk_test_doors(void)
{
    const char *p = getenv("KITTY_TEST_SK_TIMEOUT_MS");
    if (p && atoi(p) > 0)
        kitty_sk_timeout_ms = atoi(p);
    p = getenv("KITTY_TEST_SK_SOFTKEY");
    if (!softkey && p && *p) {
        Filename *fn = filename_from_str(p);
        const char *err = NULL;
        ssh2_userkey *uk = ppk_load_f(fn, "", &err);
        filename_free(fn);
        if (uk && uk != SSH2_WRONG_PASSPHRASE && uk->key &&
            (ssh_key_alg(uk->key) == &ssh_ecdsa_ed25519 ||
             ssh_key_alg(uk->key) == &ssh_ecdsa_nistp256 ||
             ssh_key_alg(uk->key) == &ssh_ecdsa_nistp384))
            softkey = uk;
    }
    return softkey != NULL;
}

#else
typedef int kitty_sk_testkey_release_build;   /* no door in a release */
#endif
