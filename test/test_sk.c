/*
 * test_sk.c - FIDO security keys in SSH (crypto/sk-keys.c): OpenSSH's own
 * test vectors (regress/unittests/sshkey and sshsig, openssh-portable)
 * parse, keep their fingerprints and verify; private key files load; a
 * signature is built from what a device returns, through the provider,
 * and every refusal path gives its reason. No device is needed. The key
 * files as kageant reads them (stage 4): the public key without the
 * passphrase, a passphrase-protected file, a wrong passphrase. Stage 6:
 * kittygen's new key from a device's registration (the COSE key) plus the
 * PPK form it is saved in. ES384 (sk-ecdsa-sha2-nistp384@openssh.com):
 * the same tests, OpenSSH's ecdsa384_sk vectors. FIDO user certificates:
 * OpenSSH's *-cert.pub fixtures, the agent form, signing through one.
 */
#include <winsock2.h>   /* before windows.h: putty.h pulls it in further down */
#include <windows.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "putty.h"
#include "ssh.h"
#include "mpint.h"

const char *appname = "test_sk";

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

/* Linked for the key code; nothing here makes a key: Ed25519 and ECDSA
 * (RFC 6979) sign deterministically. The one caller of random_read is the
 * key file writer (test_file_protected: the bcrypt salt and the check
 * value), which a fixed pattern serves. */
void old_keyfile_warning(void) {}
void random_read(void *buf, size_t size)
{
    static unsigned char next = 0x5a;
    unsigned char *p = buf;
    for (size_t i = 0; i < size; i++)
        p[i] = next++;
}

static int fails = 0;

static void expect(const char *what, bool got, bool want)
{
    if (got != want) {
        printf("FAIL %s\n", what);
        fails++;
    } else {
        printf("ok   %s\n", what);
    }
}

static void expect_str(const char *what, const char *got, const char *want)
{
    if (!got || strcmp(got, want)) {
        printf("FAIL %s: got \"%s\", want \"%s\"\n", what,
               got ? got : "(null)", want);
        fails++;
    } else {
        printf("ok   %s\n", what);
    }
}

static strbuf *b64(const char *s)
{
    return base64_decode_sb(ptrlen_from_asciz(s));
}

/* ---- OpenSSH's vectors (regress/unittests/sshkey/testdata) ---- */

static const char ED_PUB[] =
    "AAAAGnNrLXNzaC1lZDI1NTE5QG9wZW5zc2guY29tAAAAICFo/k5LU8863u66YC9eUO2170Q"
    "duohPURkQnbLa/dczAAAABHNzaDo=";
static const char ED_FP[] = "SHA256:6WZVJ44bqhAWLVP4Ns0TDkoSQSsZo/h2K+mEvOaNFbw";
static const char EC_PUB[] =
    "AAAAInNrLWVjZHNhLXNoYTItbmlzdHAyNTZAb3BlbnNzaC5jb20AAAAIbmlzdHAyNTYAAAB"
    "BBGdVPkKOLUMZ7b6rZfS8BOHotic4NX4MmuyEmiuvkaeKlbb1F+5oNezRYHpcF6P104trNV"
    "EONCu1XX1CA7px+QUAAAAEc3NoOg==";
static const char EC_FP[] = "SHA256:Go7HO0CVPYG+BSDSk9ZUJBKGSrtBExp6obTa9iqzIUo";

static const char ED_FILE[] =
    "-----BEGIN OPENSSH PRIVATE KEY-----\n"
    "b3BlbnNzaC1rZXktdjEAAAAABG5vbmUAAAAEbm9uZQAAAAAAAAABAAAASgAAABpzay1zc2\n"
    "gtZWQyNTUxOUBvcGVuc3NoLmNvbQAAACAhaP5OS1PPOt7uumAvXlDtte9EHbqIT1EZEJ2y\n"
    "2v3XMwAAAARzc2g6AAAAuBocY6UaHGOlAAAAGnNrLXNzaC1lZDI1NTE5QG9wZW5zc2guY2\n"
    "9tAAAAICFo/k5LU8863u66YC9eUO2170QduohPURkQnbLa/dczAAAABHNzaDoBAAAAQJYq\n"
    "lGHhFoA25/q8X/rdTqDAb7dhqs4ehhd/w8x99CwiIWj+TktTzzre7rpgL15Q7bXvRB26iE\n"
    "9RGRCdstr91zMAAAAAAAAAFkVEMjU1MTktU0sgdGVzdCBrZXkgIzEBAgM=\n"
    "-----END OPENSSH PRIVATE KEY-----\n";
static const char EC_FILE[] =
    "-----BEGIN OPENSSH PRIVATE KEY-----\n"
    "b3BlbnNzaC1rZXktdjEAAAAABG5vbmUAAAAEbm9uZQAAAAAAAAABAAAAfwAAACJzay1lY2\n"
    "RzYS1zaGEyLW5pc3RwMjU2QG9wZW5zc2guY29tAAAACG5pc3RwMjU2AAAAQQRnVT5Cji1D\n"
    "Ge2+q2X0vATh6LYnODV+DJrshJorr5GnipW29RfuaDXs0WB6XBej9dOLazVRDjQrtV19Qg\n"
    "O6cfkFAAAABHNzaDoAAAGQuPdnP7j3Zz8AAAAic2stZWNkc2Etc2hhMi1uaXN0cDI1NkBv\n"
    "cGVuc3NoLmNvbQAAAAhuaXN0cDI1NgAAAEEEZ1U+Qo4tQxntvqtl9LwE4ei2Jzg1fgya7I\n"
    "SaK6+Rp4qVtvUX7mg17NFgelwXo/XTi2s1UQ40K7VdfUIDunH5BQAAAARzc2g6AQAAAOMt\n"
    "LS0tLUJFR0lOIEVDIFBSSVZBVEUgS0VZLS0tLS0KTUhjQ0FRRUVJRURmVFB4YzA0alN5Zk\n"
    "Z5NlhoV1pTVlpzcnU5ZFlaSVpTOWhjeVFhcDlVT29Bb0dDQ3FHU000OQpBd0VIb1VRRFFn\n"
    "QUVaMVUrUW80dFF4bnR2cXRsOUx3RTRlaTJKemcxZmd5YTdJU2FLNitScDRxVnR2VVg3bW\n"
    "cxCjdORmdlbHdYby9YVGkyczFVUTQwSzdWZGZVSUR1bkg1QlE9PQotLS0tLUVORCBFQyBQ\n"
    "UklWQVRFIEtFWS0tLS0tCgAAAAAAAAAURUNEU0EtU0sgdGVzdCBrZXkgIzEBAgMEBQ==\n"
    "-----END OPENSSH PRIVATE KEY-----\n";

/* ---- regress/unittests/sshsig/testdata: signatures over signed-data in
 * namespace "unittest", made by real security-key code ---- */

static const char SIGNED_DATA[] = "This is a test, this is only a test";
static const char ED_SSHSIG[] =
    "U1NIU0lHAAAAAQAAAEoAAAAac2stc3NoLWVkMjU1MTlAb3BlbnNzaC5jb20AAAAgmxoNhd"
    "Biu5zpuKUJgMgrhhI54b7OatE7Yz23Tf//sscAAAAEc3NoOgAAAAh1bml0dGVzdAAAAAAA"
    "AAAGc2hhNTEyAAAAZwAAABpzay1zc2gtZWQyNTUxOUBvcGVuc3NoLmNvbQAAAEAi+7eTjW"
    "/+LQ2M+sCD+KFtH1n7VFFJon/SZFsxODyV8cWTlFKj617Ys1Ur5TV6uaEXQhck8rBA2oQI"
    "HTPANLIPARI0Vng=";
static const char EC_SSHSIG[] =
    "U1NIU0lHAAAAAQAAAH8AAAAic2stZWNkc2Etc2hhMi1uaXN0cDI1NkBvcGVuc3NoLmNvbQ"
    "AAAAhuaXN0cDI1NgAAAEEEoNVrmNFxPlXsTrKybBWLsclaHunkP6F5ss9qRBymcPZqMlno"
    "b/hbO6GVhadyVZjrcmykOnb31GWGrkBPzr+DwAAAAARzc2g6AAAACHVuaXR0ZXN0AAAAAA"
    "AAAAZzaGE1MTIAAAB3AAAAInNrLWVjZHNhLXNoYTItbmlzdHAyNTZAb3BlbnNzaC5jb20A"
    "AABIAAAAIHohGwyy8iKT3zwd1TYA9V/Ioo7h/3zCJUtyq/Qigt/HAAAAIGzidTwq7D/kFa"
    "7Xjcp/KkdbIs4MfQpfAW/0OciajlpzARI0Vng=";

/* ES384 (OpenSSH 67e5abf85): ecdsa384_sk1, sshsig ecdsa384_sk */
static const char EC384_PUB[] =
    "AAAAInNrLWVjZHNhLXNoYTItbmlzdHAzODRAb3BlbnNzaC5jb20AAAAIbmlzdHAzODQAAABh"
    "BBjsGoEZSZNFncriPKXyVcH+kEWztu2XM9pmMMbOebGBQ53C02cE4d2MaV3Z6GcDLAFb/7Pt"
    "2bm8GQ3xxwIwfv9vSyfT3JaaqqIbNS/RxulsHkTpGIaQPVV3nsmJ4Rt4pQAAAARzc2g6";
static const char EC384_FP[] = "SHA256:5bOPIZt8mDQq1kn1opvCLd6gS372BeBv9UjTBewwRMs";
static const char EC384_FILE[] =
    "-----BEGIN OPENSSH PRIVATE KEY-----\n"
    "b3BlbnNzaC1rZXktdjEAAAAABG5vbmUAAAAEbm9uZQAAAAAAAAABAAAAnwAAACJzay1lY2\n"
    "RzYS1zaGEyLW5pc3RwMzg0QG9wZW5zc2guY29tAAAACG5pc3RwMzg0AAAAYQQY7BqBGUmT\n"
    "RZ3K4jyl8lXB/pBFs7btlzPaZjDGznmxgUOdwtNnBOHdjGld2ehnAywBW/+z7dm5vBkN8c\n"
    "cCMH7/b0sn09yWmqqiGzUv0cbpbB5E6RiGkD1Vd57JieEbeKUAAAAEc3NoOgAAAfDarckh\n"
    "2q3JIQAAACJzay1lY2RzYS1zaGEyLW5pc3RwMzg0QG9wZW5zc2guY29tAAAACG5pc3RwMz\n"
    "g0AAAAYQQY7BqBGUmTRZ3K4jyl8lXB/pBFs7btlzPaZjDGznmxgUOdwtNnBOHdjGld2ehn\n"
    "AywBW/+z7dm5vBkN8ccCMH7/b0sn09yWmqqiGzUv0cbpbB5E6RiGkD1Vd57JieEbeKUAAA\n"
    "AEc3NoOgEAAAEgLS0tLS1CRUdJTiBFQyBQUklWQVRFIEtFWS0tLS0tCk1JR2tBZ0VCQkRC\n"
    "OCtld1BWblVJclJrZUEvNjhaRUx6NHNqTEd1NkdZWGVBMUNqbE5aNDV6ckM4L3BmU2JNeD\n"
    "YKSGRVSDh1R1dzUHFnQndZRks0RUVBQ0toWkFOaUFBUVk3QnFCR1VtVFJaM0s0anlsOGxY\n"
    "Qi9wQkZzN2J0bHpQYQpaakRHem5teGdVT2R3dE5uQk9IZGpHbGQyZWhuQXl3QlcvK3o3ZG\n"
    "01dkJrTjhjY0NNSDcvYjBzbjA5eVdtcXFpCkd6VXYwY2JwYkI1RTZSaUdrRDFWZDU3Smll\n"
    "RWJlS1U9Ci0tLS0tRU5EIEVDIFBSSVZBVEUgS0VZLS0tLS0KAAAAAAAAABdFQ0RTQTM4NC\n"
    "1TSyB0ZXN0IGtleSAjMQECAwQF\n"
    "-----END OPENSSH PRIVATE KEY-----\n";
static const char EC384_SSHSIG[] =
    "U1NIU0lHAAAAAQAAAJ8AAAAic2stZWNkc2Etc2hhMi1uaXN0cDM4NEBvcGVuc3NoLmNvbQ"
    "AAAAhuaXN0cDM4NAAAAGEEN/0K/p+/kUKjc6i13a93KGnXrAM6h/VDON6nSzueNSkKlN9N"
    "NbHWkoAin8bUzAdcVMZwxvivVPpknkkOH4f+dw/VGxmnNe1qqHpwqtlwpC+zFqpbRjhfyt"
    "08nBV6gQ2pAAAABHNzaDoAAAAIdW5pdHRlc3QAAAAAAAAABnNoYTUxMgAAAJgAAAAic2st"
    "ZWNkc2Etc2hhMi1uaXN0cDM4NEBvcGVuc3NoLmNvbQAAAGkAAAAxAOovlBlnbKp/LOGjMC"
    "zf7Cw6rbdWxGc9+4C6egr1g4xeQFDNYCX5rlvevZgKmf7O5wAAADArRhewARs25uo1nPW/"
    "5lq/ZKufx/304U9emVA4O2vXaqZpn6LTn3t9Z0xM8aYf2s4BEjRWeA==";

/* sshkey testdata *-cert.pub: host certificates (role 2), principals host1
 * and host2, valid 1999-2010, application "ssh:". CA Ed25519 (ed25519_sk1)
 * or ECDSA P-256 (the two ECDSA ones). */
static const char ED_CERT[] =
    "AAAAI3NrLXNzaC1lZDI1NTE5LWNlcnQtdjAxQG9wZW5zc2guY29tAAAAIJr7CuMntQKvHoUs"
    "hx374fJLFEkyxKsEOBA1H6hk5scoAAAAICFo/k5LU8863u66YC9eUO2170QduohPURkQnbLa"
    "/dczAAAABHNzaDoAAAAAAAAACAAAAAIAAAAGanVsaXVzAAAAEgAAAAVob3N0MQAAAAVob3N0"
    "MgAAAAA2i4NgAAAAAE0d4eAAAAAAAAAAAAAAAAAAAAAzAAAAC3NzaC1lZDI1NTE5AAAAIOo/"
    "0xneV3iM2qWEo5RUwvUYa2bjff292T5vvuXRomGQAAAAUwAAAAtzc2gtZWQyNTUxOQAAAECg"
    "sRGLDh1SI3m66MRp9D2iLP4wabQ0OrDgGidk7LsVn2XZHV5jBZN1RtNfe6PBMeVzfRtGUzOg"
    "18sO7H7uU+EC";
static const char EC_CERT[] =
    "AAAAK3NrLWVjZHNhLXNoYTItbmlzdHAyNTYtY2VydC12MDFAb3BlbnNzaC5jb20AAAAgE012"
    "YoSBE9hEC2FRzblcSx784JNo2A4g611A7I75YMMAAAAIbmlzdHAyNTYAAABBBGdVPkKOLUMZ"
    "7b6rZfS8BOHotic4NX4MmuyEmiuvkaeKlbb1F+5oNezRYHpcF6P104trNVEONCu1XX1CA7px"
    "+QUAAAAEc3NoOgAAAAAAAAAHAAAAAgAAAAZqdWxpdXMAAAASAAAABWhvc3QxAAAABWhvc3Qy"
    "AAAAADaLg2AAAAAATR3h4AAAAAAAAAAAAAAAAAAAAGgAAAATZWNkc2Etc2hhMi1uaXN0cDI1"
    "NgAAAAhuaXN0cDI1NgAAAEEEAlTtPiWUHubBeCys4Xp0QF91dYARpkyqtCnzg10HRS+ZDgkM"
    "rSUvPPG+Ge8iqtnB951MBxDq9FqDFIkhQBYXDAAAAGQAAAATZWNkc2Etc2hhMi1uaXN0cDI1"
    "NgAAAEkAAAAhALY+eXRJjVGnMk38Sm5S+H5CloNq757ypsoxt+WYoadtAAAAIA42/mAhUfLi"
    "j1GY7wl+OFrI+icB/t4tGiEUZmhx6Foo";
static const char EC384_CERT[] =
    "AAAAK3NrLWVjZHNhLXNoYTItbmlzdHAzODQtY2VydC12MDFAb3BlbnNzaC5jb20AAAAgQK1f"
    "FV/2FUnEDFvuAqeMKTj4BunMN+RhmlOVSATKdYkAAAAIbmlzdHAzODQAAABhBBjsGoEZSZNF"
    "ncriPKXyVcH+kEWztu2XM9pmMMbOebGBQ53C02cE4d2MaV3Z6GcDLAFb/7Pt2bm8GQ3xxwIw"
    "fv9vSyfT3JaaqqIbNS/RxulsHkTpGIaQPVV3nsmJ4Rt4pQAAAARzc2g6AAAAAAAAAAcAAAAC"
    "AAAABmp1bGl1cwAAABIAAAAFaG9zdDEAAAAFaG9zdDIAAAAANot1UAAAAABNHdPQAAAAAAAA"
    "AAAAAAAAAAAAaAAAABNlY2RzYS1zaGEyLW5pc3RwMjU2AAAACG5pc3RwMjU2AAAAQQSkNjMO"
    "VhSNKZ1YoG8NT1rs11BIY+JfPtlzbOQ7p6ieKbWhC37V76Nbi8D/XLEuXJqKCZN+4iE9TIO9"
    "6msQz+rYAAAAZAAAABNlY2RzYS1zaGEyLW5pc3RwMjU2AAAASQAAACEA0nn/jH1ngYULydBm"
    "6Pm7xIPdWMpWDwT+ftw+zx8i4l0AAAAgCvEkUN2IidakH1NQvENzL+CQ9OwL7aO7BMnarLA8"
    "FdM=";

static void test_public(const char *name, const char *pub,
                        const ssh_keyalg *alg, const char *fp)
{
    char what[128];
    strbuf *blob = b64(pub);
    ssh_key *k = ssh_key_new_pub(alg, ptrlen_from_strbuf(blob));

    snprintf(what, sizeof(what), "%s: the public key parses", name);
    expect(what, k != NULL, true);
    snprintf(what, sizeof(what), "%s: its type is found by name", name);
    expect(what, pubkey_blob_to_alg(ptrlen_from_strbuf(blob)) == alg, true);
    if (k) {
        strbuf *again = strbuf_new();
        ssh_key_public_blob(k, BinarySink_UPCAST(again));
        snprintf(what, sizeof(what), "%s: the public blob comes back as read",
                 name);
        expect(what, ptrlen_eq_ptrlen(ptrlen_from_strbuf(again),
                                      ptrlen_from_strbuf(blob)), true);
        strbuf_free(again);
        snprintf(what, sizeof(what), "%s: a public key cannot sign", name);
        expect(what, ssh_key_has_private(k), false);
        ssh_key_free(k);
    }
    char *f = ssh2_fingerprint_blob(ptrlen_from_strbuf(blob),
                                    SSH_FPTYPE_SHA256);
    const char *tail = strrchr(f, ' ');
    snprintf(what, sizeof(what), "%s: OpenSSH's fingerprint", name);
    expect_str(what, tail ? tail + 1 : f, fp);
    sfree(f);

    /* the same blob with one byte too many is not a key */
    put_byte(blob, 0);
    k = ssh_key_new_pub(alg, ptrlen_from_strbuf(blob));
    snprintf(what, sizeof(what), "%s: trailing bytes are refused", name);
    expect(what, k == NULL, true);
    if (k)
        ssh_key_free(k);
    strbuf_free(blob);
}

static void test_file(const char *name, const char *file, const char *pub,
                      const ssh_keyalg *alg, const char *comment,
                      unsigned char flags)
{
    char what[128];
    const char *err = NULL;
    BinarySource src[1];
    BinarySource_BARE_INIT(src, file, strlen(file));
    ssh2_userkey *uk = import_ssh2_s(src, SSH_KEYTYPE_OPENSSH_NEW, "", &err);

    snprintf(what, sizeof(what), "%s: the private key file loads", name);
    expect(what, uk && uk != SSH2_WRONG_PASSPHRASE && uk->key, true);
    if (!uk || uk == SSH2_WRONG_PASSPHRASE || !uk->key) {
        printf("     (%s)\n", err ? err : "no reason");
        return;
    }
    snprintf(what, sizeof(what), "%s: as a security key", name);
    expect(what, ssh_key_alg(uk->key) == alg && ssh_keyalg_is_sk(alg), true);
    snprintf(what, sizeof(what), "%s: with its comment", name);
    expect_str(what, uk->comment, comment);
    snprintf(what, sizeof(what), "%s: holding a key handle", name);
    expect(what, ssh_key_has_private(uk->key), true);

    strbuf *pb = strbuf_new(), *want = b64(pub);
    ssh_key_public_blob(uk->key, BinarySink_UPCAST(pb));
    snprintf(what, sizeof(what), "%s: its public half is the .pub file's",
             name);
    expect(what, ptrlen_eq_ptrlen(ptrlen_from_strbuf(pb),
                                  ptrlen_from_strbuf(want)), true);

    /* kageant's first look at the file (pageant_sk_keyfile_pub): the
     * public key read without loading the key */
    {
        strbuf *fb = strbuf_new();
        BinarySource fsrc[1];
        BinarySource_BARE_INIT(fsrc, file, strlen(file));
        bool got = import_openssh_new_pub_s(fsrc, BinarySink_UPCAST(fb),
                                            NULL);
        snprintf(what, sizeof(what),
                 "%s: the public key read from the key file alone", name);
        expect(what, got && ptrlen_eq_ptrlen(ptrlen_from_strbuf(fb),
                                             ptrlen_from_strbuf(want)),
               true);
        strbuf_free(fb);
    }

    /* the agent form (ADD_IDENTITY body, kageant's protected copy): out
     * and in again, the same key with the same flags */
    strbuf *ob = strbuf_new();
    ssh_key_openssh_blob(uk->key, BinarySink_UPCAST(ob));
    BinarySource osrc[1];
    BinarySource_BARE_INIT_PL(osrc, ptrlen_from_strbuf(ob));
    ssh_key *k2 = ssh_key_new_priv_openssh(alg, osrc);
    snprintf(what, sizeof(what), "%s: the agent form reads back", name);
    expect(what, k2 && !get_avail(osrc), true);
    if (k2) {
        strbuf *ob2 = strbuf_new();
        ssh_key_openssh_blob(k2, BinarySink_UPCAST(ob2));
        snprintf(what, sizeof(what), "%s: ... unchanged", name);
        expect(what, ptrlen_eq_ptrlen(ptrlen_from_strbuf(ob),
                                      ptrlen_from_strbuf(ob2)), true);
        key_components *kc = ssh_key_components(k2);
        bool found = false;
        for (size_t i = 0; i < kc->ncomponents; i++)
            if (!strcmp(kc->components[i].name, "flags") &&
                kc->components[i].type == KCT_MPINT &&
                mp_get_integer(kc->components[i].mp) == flags)
                found = true;
        snprintf(what, sizeof(what), "%s: flags 0x%02x kept", name, flags);
        expect(what, found, true);
        key_components_free(kc);
        strbuf_free(ob2);
        ssh_key_free(k2);
    }
    strbuf_free(ob);
    strbuf_free(pb);
    strbuf_free(want);
    ssh_key_free(uk->key);
    sfree(uk->comment);
    sfree(uk);
}

/* A passphrase-protected key file, as ssh-keygen writes one when a
 * passphrase is given: written here by the OpenSSH exporter, then read as
 * kageant reads it. The public key needs no passphrase. A wrong one fails
 * with "decryption check failed" - the text pageant_add_keyfile takes as
 * "prompt again". */
static void test_file_protected(const char *name, const char *file,
                                const char *pub, const ssh_keyalg *alg)
{
    char what[128], *path, *dir = NULL;
    const char *err = NULL;
    BinarySource src[1];
    BinarySource_BARE_INIT(src, file, strlen(file));
    ssh2_userkey *uk = import_ssh2_s(src, SSH_KEYTYPE_OPENSSH_NEW, "", &err);
    if (!uk || uk == SSH2_WRONG_PASSPHRASE) {
        snprintf(what, sizeof(what), "%s: protected file - the key loads",
                 name);
        expect(what, false, true);
        return;
    }

    DWORD n = GetTempPathA(0, NULL);
    if (n) {
        dir = snewn(n + 1, char);
        if (!GetTempPathA(n + 1, dir))
            dir[0] = '\0';
    }
    path = dupprintf("%stest_sk_%s_%lu", dir ? dir : "", name,
                     (unsigned long)GetCurrentProcessId());
    sfree(dir);
    Filename *fn = filename_from_str(path);
    char pass[] = "correct horse";
    snprintf(what, sizeof(what), "%s: protected file - written", name);
    expect(what, export_ssh2(fn, SSH_KEYTYPE_OPENSSH_NEW, uk, pass), true);
    ssh_key_free(uk->key);
    sfree(uk->comment);
    sfree(uk);

    char *cmt = NULL;
    snprintf(what, sizeof(what), "%s: protected file - is encrypted", name);
    expect(what, import_encrypted(fn, SSH_KEYTYPE_OPENSSH_NEW, &cmt), true);
    sfree(cmt);

    strbuf *fb = strbuf_new(), *want = b64(pub);
    snprintf(what, sizeof(what),
             "%s: protected file - public key read without the passphrase",
             name);
    expect(what, import_openssh_new_pub(fn, BinarySink_UPCAST(fb), NULL) &&
           ptrlen_eq_ptrlen(ptrlen_from_strbuf(fb), ptrlen_from_strbuf(want)),
           true);

    char wrong[] = "wrong horse";
    err = NULL;
    ssh2_userkey *bad = import_ssh2(fn, SSH_KEYTYPE_OPENSSH_NEW, wrong, &err);
    snprintf(what, sizeof(what),
             "%s: protected file - a wrong passphrase gives "
             "\"decryption check failed\"", name);
    expect(what, !bad && err && !strcmp(err, "decryption check failed"),
           true);

    err = NULL;
    ssh2_userkey *good = import_ssh2(fn, SSH_KEYTYPE_OPENSSH_NEW, pass, &err);
    snprintf(what, sizeof(what),
             "%s: protected file - the right passphrase loads the security "
             "key", name);
    expect(what, good && good != SSH2_WRONG_PASSPHRASE &&
           ssh_key_alg(good->key) == alg, true);
    if (good && good != SSH2_WRONG_PASSPHRASE) {
        ssh_key_free(good->key);
        sfree(good->comment);
        sfree(good);
    }
    strbuf_free(fb);
    strbuf_free(want);
    DeleteFileA(path);
    sfree(path);
    filename_free(fn);
}

/* An SSHSIG (PROTOCOL.sshsig) carries the key and its signature over
 * "SSHSIG" || namespace || reserved || hash algorithm || H(message). */
static void test_sshsig(const char *name, const char *armour,
                        const ssh_keyalg *alg)
{
    char what[128];
    strbuf *sig = b64(armour);
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(sig));
    ptrlen magic = get_data(src, 6);
    get_uint32(src);
    ptrlen pub = get_string(src), ns = get_string(src);
    ptrlen reserved = get_string(src), hashalg = get_string(src);
    ptrlen sigblob = get_string(src);
    snprintf(what, sizeof(what), "%s: the SSHSIG fixture reads", name);
    expect(what, !get_err(src) && ptrlen_eq_string(magic, "SSHSIG") &&
           ptrlen_eq_string(hashalg, "sha512"), true);

    ssh_key *k = ssh_key_new_pub(alg, pub);
    snprintf(what, sizeof(what), "%s: its key parses", name);
    expect(what, k != NULL, true);
    if (!k) {
        strbuf_free(sig);
        return;
    }

    unsigned char h[64];
    hash_simple(&ssh_sha512, ptrlen_from_asciz(SIGNED_DATA), h);
    strbuf *signed_data = strbuf_new();
    put_data(signed_data, "SSHSIG", 6);
    put_stringpl(signed_data, ns);
    put_stringpl(signed_data, reserved);
    put_stringpl(signed_data, hashalg);
    put_string(signed_data, h, 64);
    snprintf(what, sizeof(what), "%s: OpenSSH's signature verifies", name);
    expect(what, ssh_key_verify(k, sigblob, ptrlen_from_strbuf(signed_data)),
           true);

    /* one bit of the data, the counter, or the flags changed: refused */
    strbuf *bad = strbuf_dup(ptrlen_from_strbuf(signed_data));
    bad->u[bad->len - 1] ^= 1;
    snprintf(what, sizeof(what), "%s: changed data is refused", name);
    expect(what, ssh_key_verify(k, sigblob, ptrlen_from_strbuf(bad)), false);
    strbuf_free(bad);
    strbuf *badsig = strbuf_dup(sigblob);
    badsig->u[badsig->len - 1] ^= 1;             /* the counter's last byte */
    snprintf(what, sizeof(what), "%s: a changed counter is refused", name);
    expect(what, ssh_key_verify(k, ptrlen_from_strbuf(badsig),
                                ptrlen_from_strbuf(signed_data)), false);
    strbuf_free(badsig);

    strbuf_free(signed_data);
    ssh_key_free(k);
    strbuf_free(sig);
}

/* ---- a device stand-in: the plain key of the same curve signs what the
 * device would, and the answer comes back as webauthn.dll gives it ---- */

static ssh_key *dev_key;            /* the device's secret */
static unsigned char dev_flags;     /* what the device reports */
static size_t dev_authlen = 37;     /* 38: an extension byte appended */
static const char *dev_app = NULL;  /* answers for another application */
static const char *dev_refuse = NULL;
static const ssh_keyalg *dev_last_alg;  /* the type the provider got */

static void put_der_int(strbuf *out, ptrlen v)
{
    put_byte(out, 0x02);
    put_byte(out, (unsigned char)v.len);
    put_datapl(out, v);
}

static const char *fake_device(ptrlen application, ptrlen key_handle,
                               unsigned key_flags, const ssh_keyalg *alg,
                               ptrlen data, SkAssertion *out)
{
    unsigned char h[32];
    bool ecdsa = alg != &ssh_sk_ed25519;     /* ECDSA devices answer DER */
    dev_last_alg = alg;
    (void)key_handle;
    (void)key_flags;
    if (dev_refuse)
        return dev_refuse;

    strbuf *ad = strbuf_new();
    hash_simple(&ssh_sha256, dev_app ? ptrlen_from_asciz(dev_app)
                                     : application, h);
    put_data(ad, h, 32);
    put_byte(ad, dev_flags);
    put_uint32(ad, 7);                       /* the counter */
    while (ad->len < dev_authlen)
        put_byte(ad, 0xA0);

    strbuf *msg = strbuf_dup(ptrlen_from_strbuf(ad));
    hash_simple(&ssh_sha256, data, h);
    put_data(msg, h, 32);
    strbuf *bsig = strbuf_new();
    ssh_key_sign(dev_key, ptrlen_from_strbuf(msg), 0,
                 BinarySink_UPCAST(bsig));    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(bsig));
    get_string(src);                         /* the plain type */
    ptrlen inner = get_string(src);
    if (ecdsa) {
        BinarySource isrc[1];
        BinarySource_BARE_INIT_PL(isrc, inner);
        ptrlen r = get_string(isrc), s = get_string(isrc);
        strbuf *seq = strbuf_new();
        put_der_int(seq, r);
        put_der_int(seq, s);
        put_byte(out->signature, 0x30);
        put_byte(out->signature, (unsigned char)seq->len);
        put_datapl(out->signature, ptrlen_from_strbuf(seq));
        strbuf_free(seq);
    } else {
        put_datapl(out->signature, inner);
    }
    put_datapl(out->auth_data, ptrlen_from_strbuf(ad));
    strbuf_free(bsig);
    strbuf_free(msg);
    strbuf_free(ad);
    return NULL;
}

/* RFC 8032 7.1 test 1 */
static const unsigned char ED_SECRET[32] = {
    0x9d,0x61,0xb1,0x9d,0xef,0xfd,0x5a,0x60,0xba,0x84,0x4a,0xf4,0x92,0xec,
    0x2c,0xc4,0x44,0x49,0xc5,0x69,0x7b,0x32,0x69,0x19,0x70,0x3b,0xac,0x03,
    0x1c,0xae,0x7f,0x60 };
static const unsigned char ED_PUBLIC[32] = {
    0xd7,0x5a,0x98,0x01,0x82,0xb1,0x0a,0xb7,0xd5,0x4b,0xfe,0xd3,0xc9,0x64,
    0x07,0x3a,0x0e,0xe1,0x72,0xf3,0xda,0xa6,0x23,0x25,0xaf,0x02,0x1a,0x68,
    0xf7,0x07,0x51,0x1a };
/* RFC 6979 A.2.5 (P-256) */
static const char P256_X[] =
    "C9AFA9D845BA75166B5C215767B1D6934E50C3DB36E89B127B8A622B120F6721";
static const char P256_UX[] =
    "60FED4BA255A9D31C961EB74C6356D68C049B8923B61FA6CE669622E60F29FB6";
static const char P256_UY[] =
    "7903FE1008B8BC99A41AE9E95628BC64F2F1B20C2D7E9F5177A3C294D4462299";
/* RFC 6979 A.2.6 (P-384). Q = x*G checked with plain integer
 * arithmetic. */
static const char P384_X[] =
    "6B9D3DAD2E1B8C1C05B19875B6659F4DE23C3B667BF297BA9AA47740787137D8"
    "96D5724E4C70A825F872C9EA60D2EDF5";
static const char P384_UX[] =
    "EC3A4E415B4E19A4568618029F427FA5DA9A8BC4AE92E02E06AAE5286B300C64"
    "DEF8F0EA9055866064A254515480BC13";
static const char P384_UY[] =
    "8015D9B72D7D57244EA8EF9AC0C621896708A59367F9DFB9F54CA84B3F1C9DB1"
    "288B231C3AE0D4FE7344FD2533264720";

static void put_hex(strbuf *sb, const char *hex)
{
    for (size_t i = 0; hex[i] && hex[i+1]; i += 2) {
        unsigned v;
        sscanf(hex + i, "%2x", &v);
        put_byte(sb, (unsigned char)v);
    }
}

static const ssh_keyalg *sk_cert_alg(const ssh_keyalg *alg);

static void test_device(const char *name, const ssh_keyalg *alg)
{
    char what[160];
    bool ecdsa = alg != &ssh_sk_ed25519;
    bool p384 = alg == &ssh_sk_ecdsa_nistp384;
    const char *curve = p384 ? "nistp384" : "nistp256";
    strbuf *point = strbuf_new(), *priv = strbuf_new();

    if (ecdsa) {
        put_byte(point, 0x04);
        put_hex(point, p384 ? P384_UX : P256_UX);
        put_hex(point, p384 ? P384_UY : P256_UY);
        put_stringz(priv, curve);
        put_stringpl(priv, ptrlen_from_strbuf(point));
        strbuf *x = strbuf_new();
        const char *xhex = p384 ? P384_X : P256_X;
        /* a minimal mpint: a zero byte only before a high first bit
         * (P-256's C9...). get_mp_ssh2 reads a redundant one as 0. */
        if (strchr("89ABCDEF", xhex[0]))
            put_byte(x, 0);
        put_hex(x, xhex);
        put_stringpl(priv, ptrlen_from_strbuf(x));
        strbuf_free(x);
        BinarySource s[1];
        BinarySource_BARE_INIT_PL(s, ptrlen_from_strbuf(priv));
        dev_key = ssh_key_new_priv_openssh(
            p384 ? &ssh_ecdsa_nistp384 : &ssh_ecdsa_nistp256, s);
    } else {
        put_data(point, ED_PUBLIC, 32);
        put_string(priv, ED_PUBLIC, 32);
        put_uint32(priv, 64);
        put_data(priv, ED_SECRET, 32);
        put_data(priv, ED_PUBLIC, 32);
        BinarySource s[1];
        BinarySource_BARE_INIT_PL(s, ptrlen_from_strbuf(priv));
        dev_key = ssh_key_new_priv_openssh(&ssh_ecdsa_ed25519, s);
    }
    snprintf(what, sizeof(what), "%s: the device stand-in's key", name);
    expect(what, dev_key != NULL, true);
    if (!dev_key)
        return;

    /* the agent's copy: public fields, "ssh:", flags touch + PIN, handle */
    strbuf *body = strbuf_new();
    if (ecdsa)
        put_stringz(body, curve);
    put_stringpl(body, ptrlen_from_strbuf(point));
    put_stringz(body, "ssh:");
    put_byte(body, SSH_SK_USER_PRESENCE_REQD | SSH_SK_USER_VERIFICATION_REQD);
    put_stringz(body, "key-handle");
    put_stringz(body, "");
    BinarySource bs[1];
    BinarySource_BARE_INIT_PL(bs, ptrlen_from_strbuf(body));
    ssh_key *k = ssh_key_new_priv_openssh(alg, bs);
    snprintf(what, sizeof(what), "%s: the agent form of a key loads", name);
    expect(what, k != NULL, true);
    if (!k)
        return;

    ptrlen data = PTRLEN_LITERAL("session id and userauth request");
    strbuf *sig = strbuf_new();

    sk_assert_provider = NULL;
    ssh_key_sign(k, data, 0, BinarySink_UPCAST(sig));
    snprintf(what, sizeof(what), "%s: no provider - no signature", name);
    expect(what, sig->len == 0, true);
    snprintf(what, sizeof(what), "%s: ... and the reason", name);
    expect_str(what, sk_sign_error(), "security keys not supported by this program");

    sk_assert_provider = fake_device;
    dev_flags = SSH_SK_USER_PRESENCE_REQD | SSH_SK_USER_VERIFICATION_REQD;
    ssh_key_sign(k, data, 0, BinarySink_UPCAST(sig));
    snprintf(what, sizeof(what), "%s: the device's answer becomes a "
             "signature", name);
    expect(what, sig->len > 0 && !*sk_sign_error(), true);
    snprintf(what, sizeof(what), "%s: ... that verifies", name);
    expect(what, ssh_key_verify(k, ptrlen_from_strbuf(sig), data), true);
    snprintf(what, sizeof(what), "%s: ... over this data only", name);
    expect(what, ssh_key_verify(k, ptrlen_from_strbuf(sig),
                                PTRLEN_LITERAL("other data")), false);
    {
        BinarySource ss[1];
        BinarySource_BARE_INIT_PL(ss, ptrlen_from_strbuf(sig));
        ptrlen t = get_string(ss);
        get_string(ss);
        unsigned char f = get_byte(ss);
        uint32_t c = get_uint32(ss);
        snprintf(what, sizeof(what), "%s: ... with type, flags and counter",
                 name);
        expect(what, ptrlen_eq_string(t, alg->ssh_id) && f == dev_flags &&
               c == 7 && !get_avail(ss) && !get_err(ss), true);
    }

    /* the device reports no PIN for a key that demands one */
    strbuf_clear(sig);
    dev_flags = SSH_SK_USER_PRESENCE_REQD;
    ssh_key_sign(k, data, 0, BinarySink_UPCAST(sig));
    snprintf(what, sizeof(what), "%s: no PIN reported - the signature does "
             "not verify", name);
    expect(what, sig->len > 0 &&
           !ssh_key_verify(k, ptrlen_from_strbuf(sig), data), true);
    dev_flags = SSH_SK_USER_PRESENCE_REQD | SSH_SK_USER_VERIFICATION_REQD;

    strbuf_clear(sig);
    dev_authlen = 38;
    ssh_key_sign(k, data, 0, BinarySink_UPCAST(sig));
    snprintf(what, sizeof(what), "%s: authenticatorData with extensions "
             "refused", name);
    expect(what, sig->len == 0, true);
    expect_str("     reason", sk_sign_error(),
               "unexpected response from the security key");
    dev_authlen = 37;

    dev_app = "other:";
    ssh_key_sign(k, data, 0, BinarySink_UPCAST(sig));
    snprintf(what, sizeof(what), "%s: an answer for another application "
             "refused", name);
    expect(what, sig->len == 0, true);
    expect_str("     reason", sk_sign_error(),
               "security key response for another application");
    dev_app = NULL;

    dev_refuse = "cancelled or timed out";
    ssh_key_sign(k, data, 0, BinarySink_UPCAST(sig));
    snprintf(what, sizeof(what), "%s: the provider's refusal passes through",
             name);
    expect(what, sig->len == 0, true);
    expect_str("     reason", sk_sign_error(), dev_refuse);
    dev_refuse = NULL;

    /* a certificate of this key (CA fields empty: signing does not look
     * at them) signs through the provider with the plain sk type */
    {
        const ssh_keyalg *calg = sk_cert_alg(alg);
        strbuf *cb = strbuf_new(), *ossh = strbuf_new();
        put_stringz(cb, calg->ssh_id);
        put_stringz(cb, "nonce");
        if (ecdsa)
            put_stringz(cb, curve);
        put_stringpl(cb, ptrlen_from_strbuf(point));
        put_stringz(cb, "ssh:");
        put_uint64(cb, 1);
        put_uint32(cb, 1);                           /* user */
        put_stringz(cb, "id");
        put_stringz(cb, "");
        put_uint64(cb, 0);
        put_uint64(cb, (uint64_t)-1);
        put_stringz(cb, "");
        put_stringz(cb, "");
        put_stringz(cb, "");
        put_stringz(cb, "");
        put_stringz(cb, "");
        put_stringsb(ossh, cb);
        if (!ecdsa)
            put_stringpl(ossh, ptrlen_from_strbuf(point));
        put_stringz(ossh, "ssh:");
        put_byte(ossh, SSH_SK_USER_PRESENCE_REQD |
                 SSH_SK_USER_VERIFICATION_REQD);
        put_stringz(ossh, "key-handle");
        put_stringz(ossh, "");
        BinarySource cs[1];
        BinarySource_BARE_INIT_PL(cs, ptrlen_from_strbuf(ossh));
        ssh_key *ck = ssh_key_new_priv_openssh(calg, cs);
        snprintf(what, sizeof(what), "%s cert: a certificate of the key "
                 "loads", name);
        expect(what, ck != NULL, true);
        if (ck) {
            strbuf_clear(sig);
            dev_last_alg = NULL;
            ssh_key_sign(ck, data, 0, BinarySink_UPCAST(sig));
            BinarySource ss[1];
            BinarySource_BARE_INIT_PL(ss, ptrlen_from_strbuf(sig));
            ptrlen st = get_string(ss);
            snprintf(what, sizeof(what), "%s cert: it signs through the "
                     "provider as %s and verifies", name, alg->ssh_id);
            expect(what, dev_last_alg == alg &&
                   ptrlen_eq_string(st, alg->ssh_id) &&
                   ssh_key_verify(ck, ptrlen_from_strbuf(sig), data), true);
            ssh_key_free(ck);
        }
        strbuf_free(ossh);
    }

    sk_assert_provider = NULL;
    strbuf_free(sig);
    strbuf_free(body);
    strbuf_free(point);
    strbuf_free(priv);
    ssh_key_free(k);
    ssh_key_free(dev_key);
    dev_key = NULL;
}

static void test_der(void)
{
    unsigned char ad[37];
    strbuf *out = strbuf_new();
    memset(ad, 0, sizeof(ad));
    hash_simple(&ssh_sha256, PTRLEN_LITERAL("ssh:"), ad);
    ad[32] = 1;
    /* SEQUENCE { INTEGER 0x80 (negative), INTEGER 1 } */
    static const unsigned char neg[] = { 0x30, 6, 2, 1, 0x80, 2, 1, 1 };
    const char *err = sk_signature_from_assertion(
        &ssh_sk_ecdsa_nistp256, PTRLEN_LITERAL("ssh:"),
        make_ptrlen(ad, 37), make_ptrlen(neg, sizeof(neg)),
        BinarySink_UPCAST(out));
    expect_str("p256: a negative DER integer is a malformed signature",
               err, "malformed signature from the security key");
    static const unsigned char shortseq[] = { 0x30, 7, 2, 1, 0x7f, 2, 1, 1 };
    err = sk_signature_from_assertion(
        &ssh_sk_ecdsa_nistp256, PTRLEN_LITERAL("ssh:"),
        make_ptrlen(ad, 37), make_ptrlen(shortseq, sizeof(shortseq)),
        BinarySink_UPCAST(out));
    expect_str("p256: a short DER sequence is a malformed signature",
               err, "malformed signature from the security key");
    static const unsigned char ok[] = { 0x30, 6, 2, 1, 0x7f, 2, 1, 1 };
    err = sk_signature_from_assertion(
        &ssh_sk_ecdsa_nistp256, PTRLEN_LITERAL("ssh:"),
        make_ptrlen(ad, 37), make_ptrlen(ok, sizeof(ok)),
        BinarySink_UPCAST(out));
    expect("p256: a well-formed DER signature is taken", err == NULL, true);
    err = sk_signature_from_assertion(
        &ssh_sk_ed25519, PTRLEN_LITERAL("ssh:"),
        make_ptrlen(ad, 37), make_ptrlen(ok, sizeof(ok)),
        BinarySink_UPCAST(out));
    expect_str("ed25519: a signature of the wrong length is damaged",
               err, "malformed signature from the security key");
    strbuf_free(out);
}

/* ---- stage 6: FIDO user certificates (crypto/openssh-certs.c) ---- */

static const ssh_keyalg *sk_cert_alg(const ssh_keyalg *alg)
{
    return alg == &ssh_sk_ed25519 ? &opensshcert_ssh_sk_ed25519 :
        alg == &ssh_sk_ecdsa_nistp256 ? &opensshcert_ssh_sk_ecdsa_nistp256 :
        &opensshcert_ssh_sk_ecdsa_nistp384;
}

/* The private part OpenSSH writes after an sk certificate: sk-ed25519
 * repeats the point, sk-ecdsa does not. Then application, flags (one
 * byte), key handle, reserved. */
static void put_sk_cert_private(strbuf *sb, const ssh_keyalg *alg,
                                ptrlen point, const char *app)
{
    if (alg == &ssh_sk_ed25519)
        put_stringpl(sb, point);
    put_stringz(sb, app);
    put_byte(sb, SSH_SK_USER_PRESENCE_REQD);
    put_stringz(sb, "key-handle");
    put_stringz(sb, "");
}

/* OpenSSH's certificate fixtures: type, base key, CA signature, validity,
 * the agent form round trip and its refusals. */
static void test_cert(const char *name, const char *cert, const char *pub,
                      const ssh_keyalg *alg)
{
    char what[160];
    const ssh_keyalg *calg = sk_cert_alg(alg);
    strbuf *blob = b64(cert), *want = b64(pub);
    snprintf(what, sizeof(what), "%s cert: its type is found by name", name);
    expect(what, pubkey_blob_to_alg(ptrlen_from_strbuf(blob)) == calg, true);
    snprintf(what, sizeof(what), "%s cert: an sk-based type, not an sk "
             "type", name);
    expect(what, ssh_keyalg_is_sk_based(calg) && !ssh_keyalg_is_sk(calg) &&
           ssh_sk_cose_alg(calg) == 0, true);
    ssh_key *k = ssh_key_new_pub(calg, ptrlen_from_strbuf(blob));
    snprintf(what, sizeof(what), "%s cert: the certificate parses", name);
    expect(what, k != NULL, true);
    if (!k) {
        strbuf_free(blob);
        strbuf_free(want);
        return;
    }
    strbuf *again = strbuf_new(), *base = strbuf_new();
    ssh_key_public_blob(k, BinarySink_UPCAST(again));
    ssh_key_public_blob(ssh_key_base_key(k), BinarySink_UPCAST(base));
    snprintf(what, sizeof(what), "%s cert: the blob comes back as read, the "
             "certified key is the plain fixture's", name);
    expect(what, ptrlen_eq_ptrlen(ptrlen_from_strbuf(again),
                                  ptrlen_from_strbuf(blob)) &&
           ptrlen_eq_ptrlen(ptrlen_from_strbuf(base),
                            ptrlen_from_strbuf(want)), true);

    ca_options opts;
    memset(&opts, 0, sizeof(opts));
    strbuf *err = strbuf_new();
    bool in = ssh_key_check_cert(k, true, PTRLEN_LITERAL("host1"),
                                 1000000000, &opts, BinarySink_UPCAST(err));
    snprintf(what, sizeof(what), "%s cert: the CA signature verifies (host1, "
             "2001)", name);
    expect(what, in, true);
    if (!in)
        printf("     (%s)\n", err->s);
    strbuf_clear(err);
    snprintf(what, sizeof(what), "%s cert: refused after its validity, for "
             "another host, as a user certificate", name);
    expect(what, ssh_key_check_cert(k, true, PTRLEN_LITERAL("host1"),
                                    2000000000, &opts,
                                    BinarySink_UPCAST(err)) ||
           ssh_key_check_cert(k, true, PTRLEN_LITERAL("host3"), 1000000000,
                              &opts, BinarySink_UPCAST(err)) ||
           ssh_key_check_cert(k, false, PTRLEN_LITERAL("host1"), 1000000000,
                              &opts, BinarySink_UPCAST(err)), false);

    /* the agent form: string certificate, the private part, then a
     * string of the next field, which must be left unread */
    BinarySource ps[1];
    BinarySource_BARE_INIT_PL(ps, ptrlen_from_strbuf(want));
    get_string(ps);
    if (alg != &ssh_sk_ed25519)
        get_string(ps);                              /* the curve */
    ptrlen point = get_string(ps);
    for (int bad = 0; bad < 3; bad++) {
        strbuf *ossh = strbuf_new();
        put_stringsb(ossh, strbuf_dup(ptrlen_from_strbuf(blob)));
        put_sk_cert_private(ossh, alg, point, bad == 1 ? "ssh:x" : "ssh:");
        size_t formlen = ossh->len;
        if (bad == 2)
            strbuf_shrink_by(ossh, 2);               /* reserved cut */
        else
            put_stringz(ossh, "next");
        BinarySource os[1];
        BinarySource_BARE_INIT_PL(os, ptrlen_from_strbuf(ossh));
        ssh_key *pk = ssh_key_new_priv_openssh(calg, os);
        if (bad == 0) {
            snprintf(what, sizeof(what), "%s cert: the agent form loads, "
                     "stops at its end", name);
            expect(what, pk && ssh_key_has_private(pk) &&
                   ptrlen_eq_string(get_string(os), "next"), true);
            if (pk) {
                strbuf *out = strbuf_new();
                ssh_key_openssh_blob(pk, BinarySink_UPCAST(out));
                snprintf(what, sizeof(what), "%s cert: ... and is written "
                         "back byte for byte", name);
                expect(what, out->len == formlen &&
                       !memcmp(out->u, ossh->u, formlen), true);
                strbuf_free(out);
            }
        } else {
            snprintf(what, sizeof(what), "%s cert: an agent form %s is "
                     "refused", name, bad == 1 ?
                     "with another application" : "cut short");
            expect(what, pk == NULL, true);
        }
        if (pk)
            ssh_key_free(pk);
        strbuf_free(ossh);
    }
    strbuf_free(err);
    strbuf_free(again);
    strbuf_free(base);
    ssh_key_free(k);
    strbuf_free(blob);
    strbuf_free(want);
}

/* ---- stage 6: kittygen's new key from a registration, its PPK ---- */

/* The authenticatorData a device returns for a new key: RP ID hash of
 * app, flags, counter, AAGUID, credential id, the COSE key of the public
 * key in pub (an OpenSSH sk public blob), or on purpose in another form:
 * COSE_AS_ED25519 / COSE_AS_P256 (the first 32 bytes of each coordinate). */
enum { COSE_NATIVE, COSE_AS_ED25519, COSE_AS_P256 };
static strbuf *make_registration(const char *pub, ptrlen app,
                                 unsigned char adflags, ptrlen cred_id,
                                 int cose_as)
{
    strbuf *blob = b64(pub), *ad = strbuf_new();
    unsigned char h[32];
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(blob));
    ptrlen type = get_string(src);
    bool p384 = ptrlen_eq_string(type, ssh_sk_ecdsa_nistp384.ssh_id);
    bool ecdsa = p384 ||
        ptrlen_eq_string(type, ssh_sk_ecdsa_nistp256.ssh_id);
    size_t clen = p384 ? 48 : 32;
    ptrlen x, y = PTRLEN_LITERAL("");
    if (ecdsa) {
        get_string(src);                         /* the curve name */
        ptrlen point = get_string(src);          /* 04 || x || y */
        x = make_ptrlen((const char *)point.ptr + 1, clen);
        y = make_ptrlen((const char *)point.ptr + 1 + clen, clen);
    } else {
        x = get_string(src);
    }
    if (cose_as == COSE_AS_P256 && p384) {
        p384 = false;
        x.len = y.len = clen = 32;
    }

    hash_simple(&ssh_sha256, app, h);
    put_data(ad, h, 32);
    put_byte(ad, adflags);
    put_uint32(ad, 0);
    put_padding(ad, 16, 0);
    put_uint16(ad, cred_id.len);
    put_datapl(ad, cred_id);
    if (cose_as != COSE_AS_ED25519 && ecdsa) {
        /* { 1: 2 (EC2), 3: -7 (ES256) / -35 (ES384), -1: 1 (P-256) /
         *   2 (P-384), -2: x, -3: y } */
        put_byte(ad, 0xA5);
        put_byte(ad, 0x01); put_byte(ad, 0x02);
        put_byte(ad, 0x03);
        if (p384) {
            put_byte(ad, 0x38); put_byte(ad, 0x22);
        } else {
            put_byte(ad, 0x26);
        }
        put_byte(ad, 0x20); put_byte(ad, p384 ? 0x02 : 0x01);
        put_byte(ad, 0x21); put_byte(ad, 0x58); put_byte(ad, (unsigned char)clen);
        put_datapl(ad, x);
        put_byte(ad, 0x22); put_byte(ad, 0x58); put_byte(ad, (unsigned char)clen);
        put_datapl(ad, y);
    } else {
        /* { 1: 1 (OKP), 3: -8 (EdDSA), -1: 6 (Ed25519), -2: x } */
        put_byte(ad, 0xA4);
        put_byte(ad, 0x01); put_byte(ad, 0x01);
        put_byte(ad, 0x03); put_byte(ad, 0x27);
        put_byte(ad, 0x20); put_byte(ad, 0x06);
        put_byte(ad, 0x21); put_byte(ad, 0x58); put_byte(ad, 32);
        put_datapl(ad, x);
    }
    strbuf_free(blob);
    return ad;
}

static void test_registration(const char *name, const char *pub,
                              const ssh_keyalg *alg)
{
    char what[128];
    const char *err = NULL;
    ptrlen app = PTRLEN_LITERAL("ssh:"), id = PTRLEN_LITERAL("handle-1");
    strbuf *ad = make_registration(pub, app, 0x45, id, COSE_NATIVE);
    ssh_key *k = sk_key_from_registration(alg, app, 0x05,
                                          ptrlen_from_strbuf(ad), id, &err);
    snprintf(what, sizeof(what), "%s: a new key from the registration", name);
    expect(what, k != NULL && err == NULL, true);
    if (k) {
        strbuf *pb = strbuf_new(), *want = b64(pub), *ob = strbuf_new();
        ssh_key_public_blob(k, BinarySink_UPCAST(pb));
        snprintf(what, sizeof(what), "%s: ... its public key is the COSE "
                 "key's", name);
        expect(what, ptrlen_eq_ptrlen(ptrlen_from_strbuf(pb),
                                      ptrlen_from_strbuf(want)), true);
        ssh_key_openssh_blob(k, BinarySink_UPCAST(ob));
        BinarySource src[1];
        BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(ob));
        if (alg != &ssh_sk_ed25519)
            get_string(src);                     /* curve name */
        get_string(src);                         /* point */
        get_string(src);                         /* application */
        unsigned char fl = get_byte(src);
        ptrlen h = get_string(src);
        snprintf(what, sizeof(what), "%s: ... flags 0x05 (touch, PIN) and "
                 "the credential id as the key handle", name);
        expect(what, !get_err(src) && fl == 0x05 && ptrlen_eq_ptrlen(h, id),
               true);
        strbuf_free(pb);
        strbuf_free(want);
        strbuf_free(ob);
        ssh_key_free(k);
    }
    strbuf_free(ad);

    ad = make_registration(pub, PTRLEN_LITERAL("ssh:other"), 0x41, id,
                           COSE_NATIVE);
    k = sk_key_from_registration(alg, app, 0x01, ptrlen_from_strbuf(ad), id,
                                 &err);
    snprintf(what, sizeof(what), "%s: a registration for another "
             "application is refused", name);
    expect_str(what, k ? "(a key)" : err,
               "security key response for another application");
    if (k)
        ssh_key_free(k);
    strbuf_free(ad);

    ad = make_registration(pub, app, 0x01, id, COSE_NATIVE); /* no AT */
    k = sk_key_from_registration(alg, app, 0x01, ptrlen_from_strbuf(ad), id,
                                 &err);
    snprintf(what, sizeof(what), "%s: a registration without credential "
             "data is refused", name);
    expect_str(what, k ? "(a key)" : err,
               "unexpected response from the security key");
    if (k)
        ssh_key_free(k);
    strbuf_free(ad);

    /* a COSE key of another type than the requested one */
    for (int as = COSE_AS_ED25519; as <= COSE_AS_P256; as++) {
        if (alg == &ssh_sk_ed25519 ||
            (as == COSE_AS_P256 && alg != &ssh_sk_ecdsa_nistp384))
            continue;
        ad = make_registration(pub, app, 0x41, id, as);
        k = sk_key_from_registration(alg, app, 0x01, ptrlen_from_strbuf(ad),
                                     id, &err);
        snprintf(what, sizeof(what), "%s: a%s COSE key is refused", name,
                 as == COSE_AS_P256 ? " P-256" : "n Ed25519");
        expect_str(what, k ? "(a key)" : err,
                   "unexpected response from the security key");
        if (k)
            ssh_key_free(k);
        strbuf_free(ad);
    }
}

/* Save private key in kittygen: the PPK form, without and with a
 * passphrase, back as the same key. */
static void test_ppk(const char *name, const char *file,
                     const ssh_keyalg *alg)
{
    char what[128];
    const char *err = NULL;
    BinarySource src[1];
    BinarySource_BARE_INIT(src, file, strlen(file));
    ssh2_userkey *uk = import_ssh2_s(src, SSH_KEYTYPE_OPENSSH_NEW, "", &err);
    if (!uk || uk == SSH2_WRONG_PASSPHRASE || !uk->key) {
        snprintf(what, sizeof(what), "%s: the key for the PPK test loads",
                 name);
        expect(what, false, true);
        return;
    }
    strbuf *want = strbuf_new();
    ssh_key_openssh_blob(uk->key, BinarySink_UPCAST(want));

    for (int pass = 0; pass < 2; pass++) {
        const char *pp = pass ? "pp-test" : NULL;
        strbuf *ppk = ppk_save_sb(uk, pp, &ppk_save_default_parameters);
        BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(ppk));
        ssh2_userkey *back = ppk_load_s(src, pp, &err);
        snprintf(what, sizeof(what), "%s: saved as PPK%s, loads again", name,
                 pass ? " with a passphrase" : "");
        expect(what, back && back != SSH2_WRONG_PASSPHRASE && back->key &&
               ssh_key_alg(back->key) == alg, true);
        if (!back || back == SSH2_WRONG_PASSPHRASE)
            printf("     (%s)\n", back ? "wrong passphrase" :
                   err ? err : "no reason");
        if (back && back != SSH2_WRONG_PASSPHRASE && back->key) {
            strbuf *got = strbuf_new();
            ssh_key_openssh_blob(back->key, BinarySink_UPCAST(got));
            snprintf(what, sizeof(what), "%s: ... the same key, flags and "
                     "key handle", name);
            expect(what, ptrlen_eq_ptrlen(ptrlen_from_strbuf(got),
                                          ptrlen_from_strbuf(want)), true);
            strbuf_free(got);
            ssh_key_free(back->key);
            sfree(back->comment);
            sfree(back);
        }
        if (pass) {
            BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(ppk));
            back = ppk_load_s(src, "wrong", &err);
            snprintf(what, sizeof(what), "%s: ... not with a wrong "
                     "passphrase", name);
            expect(what, back == SSH2_WRONG_PASSPHRASE, true);
        }
        strbuf_free(ppk);
    }
    /* ...and through the file writer, as kittygen and kittygen-cli save
     * (it once refused security keys) */
    {
        const char *tmp = getenv("TEMP");
        char *path = dupprintf("%s\\test_sk_%s.ppk", tmp ? tmp : ".", name);
        Filename *fn = filename_from_str(path);
        bool saved = ppk_save_f(fn, uk, NULL, &ppk_save_default_parameters);
        ssh2_userkey *back = saved ? ppk_load_f(fn, NULL, &err) : NULL;
        snprintf(what, sizeof(what), "%s: written to a PPK file and read "
                 "back", name);
        expect(what, saved && back && back != SSH2_WRONG_PASSPHRASE &&
               back->key && ssh_key_alg(back->key) == alg, true);
        if (back && back != SSH2_WRONG_PASSPHRASE) {
            if (back->key)
                ssh_key_free(back->key);
            sfree(back->comment);
            sfree(back);
        }
        remove(path);
        sfree(path);
        filename_free(fn);
    }
    strbuf_free(want);
    ssh_key_free(uk->key);
    sfree(uk->comment);
    sfree(uk);
}

int main(void)
{
    test_public("ed25519-sk", ED_PUB, &ssh_sk_ed25519, ED_FP);
    test_public("ecdsa-sk", EC_PUB, &ssh_sk_ecdsa_nistp256, EC_FP);
    test_public("ecdsa384-sk", EC384_PUB, &ssh_sk_ecdsa_nistp384, EC384_FP);
    test_file("ed25519-sk", ED_FILE, ED_PUB, &ssh_sk_ed25519,
              "ED25519-SK test key #1", 1);
    test_file("ecdsa-sk", EC_FILE, EC_PUB, &ssh_sk_ecdsa_nistp256,
              "ECDSA-SK test key #1", 1);
    test_file("ecdsa384-sk", EC384_FILE, EC384_PUB, &ssh_sk_ecdsa_nistp384,
              "ECDSA384-SK test key #1", 1);
    test_file_protected("ed25519-sk", ED_FILE, ED_PUB, &ssh_sk_ed25519);
    test_file_protected("ecdsa-sk", EC_FILE, EC_PUB, &ssh_sk_ecdsa_nistp256);
    test_file_protected("ecdsa384-sk", EC384_FILE, EC384_PUB,
                        &ssh_sk_ecdsa_nistp384);
    test_sshsig("ed25519-sk", ED_SSHSIG, &ssh_sk_ed25519);
    test_sshsig("ecdsa-sk", EC_SSHSIG, &ssh_sk_ecdsa_nistp256);
    test_sshsig("ecdsa384-sk", EC384_SSHSIG, &ssh_sk_ecdsa_nistp384);
    test_device("ed25519-sk", &ssh_sk_ed25519);
    test_device("ecdsa-sk", &ssh_sk_ecdsa_nistp256);
    test_device("ecdsa384-sk", &ssh_sk_ecdsa_nistp384);
    test_der();
    test_registration("ed25519-sk", ED_PUB, &ssh_sk_ed25519);
    test_registration("ecdsa-sk", EC_PUB, &ssh_sk_ecdsa_nistp256);
    test_registration("ecdsa384-sk", EC384_PUB, &ssh_sk_ecdsa_nistp384);
    test_ppk("ed25519-sk", ED_FILE, &ssh_sk_ed25519);
    test_ppk("ecdsa-sk", EC_FILE, &ssh_sk_ecdsa_nistp256);
    test_ppk("ecdsa384-sk", EC384_FILE, &ssh_sk_ecdsa_nistp384);
    test_cert("ed25519-sk", ED_CERT, ED_PUB, &ssh_sk_ed25519);
    test_cert("ecdsa-sk", EC_CERT, EC_PUB, &ssh_sk_ecdsa_nistp256);
    test_cert("ecdsa384-sk", EC384_CERT, EC384_PUB, &ssh_sk_ecdsa_nistp384);
    expect("the sk types are not plain-key types",
           !ssh_keyalg_is_sk(&ssh_ecdsa_ed25519) &&
           !ssh_keyalg_is_sk(&ssh_ecdsa_nistp256) &&
           !ssh_keyalg_is_sk(&ssh_ecdsa_nistp384), true);
    expect("COSE algorithms: -8, -7, -35; 0 for a plain key",
           ssh_sk_cose_alg(&ssh_sk_ed25519) == -8 &&
           ssh_sk_cose_alg(&ssh_sk_ecdsa_nistp256) == -7 &&
           ssh_sk_cose_alg(&ssh_sk_ecdsa_nistp384) == -35 &&
           ssh_sk_cose_alg(&ssh_ecdsa_nistp384) == 0, true);

    printf("%s: %d failure(s)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
