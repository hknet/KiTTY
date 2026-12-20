/*
 * Unit test for crypto/mldsa.c (FIPS 204 ML-DSA). Checks what the NIST
 * vectors in test/cryptsuite.py do not reach cheaply:
 *  - every entry of the NTT table against 1753^brv8(k) * 2^32 mod q;
 *  - Decompose (algorithm 36) against the standard's definition for
 *    every r in [0, q) and both values of gamma2;
 *  - one NIST ACVP keyGen answer per parameter set (SHA-256 of pk, sk);
 *  - ExpandA, ExpandS, SampleInBall against the FIPS 204 loops, 4000
 *    seeds per parameter set, the second-block path of eta 4 included;
 *  - sign / verify round trips, also with each part of the signature,
 *    the message, the context and the lengths changed.
 *
 * Exit status 0 when every check passes.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "putty.h"
#include "ssh.h"
#include "crypto/mldsa.h"

const char *appname = "test_mldsa";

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

/* mldsa_sign() draws rnd here: a counter, so runs are repeatable */
void random_read(void *buf, size_t size)
{
    static unsigned char ctr = 0;
    unsigned char *p = buf;
    for (size_t i = 0; i < size; i++)
        p[i] = ctr++;
}

static int fails = 0, passes = 0;

static void check(bool ok, const char *fmt, ...)
{
    va_list ap;
    if (ok) {
        passes++;
        return;
    }
    fails++;
    printf("FAIL: ");
    va_start(ap, fmt);
    vprintf(fmt, ap);
    va_end(ap);
    printf("\n");
}

#define Q 8380417

static uint32_t powmod(uint64_t b, uint64_t e)
{
    uint64_t r = 1;
    b %= Q;
    while (e) {
        if (e & 1)
            r = r * b % Q;
        b = b * b % Q;
        e >>= 1;
    }
    return (uint32_t)r;
}

static unsigned brv8(unsigned k)
{
    unsigned r = 0;
    for (int i = 0; i < 8; i++)
        if (k & (1u << i))
            r |= 1u << (7 - i);
    return r;
}

static void test_zetas(void)
{
    /* 2^32 mod q */
    uint64_t R = ((uint64_t)1 << 32) % Q;
    for (unsigned k = 0; k < 256; k++) {
        uint64_t want = (uint64_t)powmod(1753, brv8(k)) * R % Q;
        int64_t got = mldsa_zeta_for_test(k);
        int64_t gotmod = ((got % Q) + Q) % Q;
        check((uint64_t)gotmod == want && got > -(Q / 2) - 1 && got <= Q / 2,
              "zetas[%u] = %lld, want %llu (mod q, centred)", k,
              (long long)got, (unsigned long long)want);
    }
}

/* Decompose exactly as FIPS 204, algorithm 36, writes it */
static void decompose_spec(int32_t r, int32_t gamma2, int32_t *r1,
                           int32_t *r0)
{
    int32_t rp = r % Q;
    int32_t m = 2 * gamma2;
    int32_t a0 = rp % m;              /* r+ mod+- 2 gamma2 */
    if (a0 > gamma2)
        a0 -= m;
    if (rp - a0 == Q - 1) {
        *r1 = 0;
        *r0 = a0 - 1;
    } else {
        *r1 = (rp - a0) / m;
        *r0 = a0;
    }
}

static void test_decompose(void)
{
    const int32_t g2s[2] = { (Q - 1) / 88, (Q - 1) / 32 };
    for (int g = 0; g < 2; g++) {
        int bad = 0;
        for (int32_t r = 0; r < Q; r++) {
            int32_t a1, a0, b1, b0;
            mldsa_decompose_for_test(r, g2s[g], &a1, &a0);
            decompose_spec(r, g2s[g], &b1, &b0);
            if (a1 != b1 || a0 != b0) {
                if (bad++ < 5)
                    printf("  decompose(%ld, %ld) = (%ld, %ld), "
                           "want (%ld, %ld)\n", (long)r, (long)g2s[g],
                           (long)a1, (long)a0, (long)b1, (long)b0);
            }
        }
        check(bad == 0, "Decompose differs from FIPS 204 for %d of %d "
              "values (gamma2 = %ld)", bad, Q, (long)g2s[g]);
    }
}

static void unhex(const char *h, unsigned char *out, size_t len)
{
    for (size_t i = 0; i < len; i++) {
        unsigned v;
        sscanf(h + 2 * i, "%2x", &v);
        out[i] = (unsigned char)v;
    }
}

static bool sha256_is(ptrlen data, const char *hex)
{
    unsigned char want[32], got[32];
    unhex(hex, want, 32);
    hash_simple(&ssh_sha256, data, got);
    return !memcmp(want, got, 32);
}

/* NIST ACVP-Server, gen-val/json-files/ML-DSA-keyGen-FIPS204,
 * internalProjection.json (ACVP-Server commit c719d09): the first test
 * of each group, with SHA-256 of the expected pk and sk */
static const struct {
    const char *name;
    const mldsa_params *p;
    const char *seed, *pk_sha256, *sk_sha256;
} keygen_kat[] = {
    { "ML-DSA-44", &mldsa_params_44,
      "0B12FA1C4D28BC2EE27D7973AE400991B26C7D97497B4F4EEF66D2D945BDD22B",
      "a7c7d2055af14cf83f371b775bdc826a1f4c06ff753a141a9e99d15ddf27086b",
      "502286ec7f96bab99160a05371903f64c4d01eff35a2f45fb35c261c7560a029" },
    { "ML-DSA-65", &mldsa_params_65,
      "89FA68C4FB91EF4B99881FEEC9C101B9B58387D20AC49067FCD0948EE63ABDF7",
      "2e1ce7bf4fa9e8fe95222ee73e72656b3fda0c15b5f0fc0f5906f4a20254c9e7",
      "62d32c82bfb6a82dd8f657c3436b52cdc3101fc93df813d15c3ae6fd35508ad8" },
    { "ML-DSA-87", &mldsa_params_87,
      "8998D24AC3C5BC14F7A882DB264AD148BDA19CA0245B5FF3619C23886EAAE8E8",
      "50fd0cb1bdcec5db75098c5acfd140cd0cf09ebae89b761fab699e549b81f8ef",
      "5a4eab3182818d36036fdfc369f8019d136fc404e687f40f65169b5606132ff8" },
};

static void test_keygen_kat(void)
{
    for (size_t i = 0; i < lenof(keygen_kat); i++) {
        unsigned char seed[32];
        unhex(keygen_kat[i].seed, seed, 32);
        strbuf *pk = strbuf_new(), *sk = strbuf_new_nm();
        mldsa_keygen_internal(BinarySink_UPCAST(pk), BinarySink_UPCAST(sk),
                              keygen_kat[i].p, seed);
        check(pk->len == mldsa_pk_len(keygen_kat[i].p) &&
              sk->len == mldsa_sk_len(keygen_kat[i].p),
              "%s: key lengths %lu/%lu", keygen_kat[i].name,
              (unsigned long)pk->len, (unsigned long)sk->len);
        check(sha256_is(ptrlen_from_strbuf(pk), keygen_kat[i].pk_sha256),
              "%s: pk differs from the NIST answer", keygen_kat[i].name);
        check(sha256_is(ptrlen_from_strbuf(sk), keygen_kat[i].sk_sha256),
              "%s: sk differs from the NIST answer", keygen_kat[i].name);
        strbuf_free(pk);
        strbuf_free(sk);
    }
}

static void test_roundtrip(const char *name, const mldsa_params *p)
{
    unsigned char xi[32], rnd[32];
    for (int i = 0; i < 32; i++) {
        xi[i] = (unsigned char)(i * 7 + 1);
        rnd[i] = 0;
    }
    strbuf *pk = strbuf_new(), *sk = strbuf_new_nm();
    mldsa_keygen_internal(BinarySink_UPCAST(pk), BinarySink_UPCAST(sk), p, xi);
    ptrlen msg = PTRLEN_LITERAL("KiTTY++ ML-DSA test message");
    ptrlen ctx = PTRLEN_LITERAL("COMPSIG-MLDSA44-Ed25519-SHA512");

    /* deterministic: the same signature twice */
    strbuf *s1 = strbuf_new(), *s2 = strbuf_new();
    check(mldsa_sign_rnd(BinarySink_UPCAST(s1), p, ptrlen_from_strbuf(sk),
                         msg, ctx, rnd), "%s: deterministic sign", name);
    check(mldsa_sign_rnd(BinarySink_UPCAST(s2), p, ptrlen_from_strbuf(sk),
                         msg, ctx, rnd), "%s: deterministic sign 2", name);
    check(s1->len == mldsa_sig_len(p), "%s: signature length %lu",
          name, (unsigned long)s1->len);
    check(s1->len == s2->len && !memcmp(s1->s, s2->s, s1->len),
          "%s: deterministic signatures differ", name);
    check(mldsa_verify(p, ptrlen_from_strbuf(pk), msg, ctx,
                       ptrlen_from_strbuf(s1)),
          "%s: deterministic signature does not verify", name);

    /* hedged: differs from the deterministic one, verifies */
    strbuf *h = strbuf_new();
    check(mldsa_sign(BinarySink_UPCAST(h), p, ptrlen_from_strbuf(sk),
                     msg, ctx), "%s: hedged sign", name);
    check(h->len == s1->len && memcmp(h->s, s1->s, h->len),
          "%s: hedged signature equals the deterministic one", name);
    check(mldsa_verify(p, ptrlen_from_strbuf(pk), msg, ctx,
                       ptrlen_from_strbuf(h)),
          "%s: hedged signature does not verify", name);

    /* a changed message, context, key */
    check(!mldsa_verify(p, ptrlen_from_strbuf(pk),
                        PTRLEN_LITERAL("KiTTY++ ML-DSA test messagf"), ctx,
                        ptrlen_from_strbuf(s1)),
          "%s: verifies a changed message", name);
    check(!mldsa_verify(p, ptrlen_from_strbuf(pk), msg, PTRLEN_LITERAL(""),
                        ptrlen_from_strbuf(s1)),
          "%s: verifies with another context", name);
    {
        strbuf *pk2 = strbuf_dup(ptrlen_from_strbuf(pk));
        pk2->u[100] ^= 1;
        check(!mldsa_verify(p, ptrlen_from_strbuf(pk2), msg, ctx,
                            ptrlen_from_strbuf(s1)),
              "%s: verifies under a changed public key", name);
        strbuf_free(pk2);
    }

    /* one changed byte in c~, in z, in the hint area */
    /* c~ is at most 64 bytes: byte 72 lies in z for every set */
    size_t offs[3] = { 0, 72, s1->len - 1 };
    for (int i = 0; i < 3; i++) {
        strbuf *t = strbuf_dup(ptrlen_from_strbuf(s1));
        t->u[offs[i]] ^= 0x01;
        check(!mldsa_verify(p, ptrlen_from_strbuf(pk), msg, ctx,
                            ptrlen_from_strbuf(t)),
              "%s: verifies with signature byte %lu changed", name,
              (unsigned long)offs[i]);
        strbuf_free(t);
    }

    /* wrong lengths */
    check(!mldsa_verify(p, ptrlen_from_strbuf(pk), msg, ctx,
                        make_ptrlen(s1->s, s1->len - 1)),
          "%s: verifies a short signature", name);
    check(!mldsa_verify(p, make_ptrlen(pk->s, pk->len - 1), msg, ctx,
                        ptrlen_from_strbuf(s1)),
          "%s: verifies with a short public key", name);
    {
        strbuf *t = strbuf_new();
        check(!mldsa_sign_rnd(BinarySink_UPCAST(t), p,
                              make_ptrlen(sk->s, sk->len - 1), msg, ctx, rnd)
              && t->len == 0, "%s: signs with a short private key", name);
        strbuf_free(t);
    }

    /* a context of 256 bytes is refused, 255 works */
    {
        unsigned char big[256];
        memset(big, 'x', sizeof(big));
        strbuf *t = strbuf_new();
        check(!mldsa_sign_rnd(BinarySink_UPCAST(t), p,
                              ptrlen_from_strbuf(sk), msg,
                              make_ptrlen(big, 256), rnd),
              "%s: signs with a 256-byte context", name);
        check(mldsa_sign_rnd(BinarySink_UPCAST(t), p,
                             ptrlen_from_strbuf(sk), msg,
                             make_ptrlen(big, 255), rnd) &&
              mldsa_verify(p, ptrlen_from_strbuf(pk), msg,
                           make_ptrlen(big, 255), ptrlen_from_strbuf(t)),
              "%s: a 255-byte context fails", name);
        strbuf_free(t);
    }

    strbuf_free(s1);
    strbuf_free(s2);
    strbuf_free(h);
    strbuf_free(pk);
    strbuf_free(sk);
}

/*
 * The three samplers against the loops of FIPS 204 (algorithms 29, 30, 31
 * with 14, 15): one branch per candidate, no sort. 4000 seeds per
 * parameter set, from SHAKE256 of a counter: the same seeds every run.
 * ML-DSA-65 (eta 4) needs a second block of half-bytes for 1 polynomial
 * in 511: the seeds include such cases, counted and required.
 */
static int32_t modq(int32_t x)
{
    x %= Q;
    return x < 0 ? x + Q : x;
}

static void ref_rej_ntt(int32_t *a, const unsigned char *seed34)
{
    ShakeXOF *x = shake128_xof_from_input(make_ptrlen(seed34, 34));
    unsigned j = 0;
    while (j < 256) {
        unsigned char b[3];
        shake_xof_read(x, b, 3);
        int32_t z = b[0] | (b[1] << 8) | ((b[2] & 0x7F) << 16);
        if (z < Q)
            a[j++] = z;
    }
    shake_xof_free(x);
}

static int ref_half_byte(unsigned b, int eta)
{
    if (eta == 2)
        return b < 15 ? 2 - (int)(b % 5) : 99;
    return b < 9 ? 4 - (int)b : 99;
}

/* returns the number accepted in the first 512 half-bytes */
static unsigned ref_rej_bounded(int32_t *a, int eta,
                                const unsigned char *rhop)
{
    unsigned char seed[66];
    memcpy(seed, rhop, 64);
    seed[64] = seed[65] = 0;
    ShakeXOF *x = shake256_xof_from_input(make_ptrlen(seed, 66));
    unsigned j = 0, n = 0, first = 0;
    while (j < 256) {
        unsigned char z;
        shake_xof_read(x, &z, 1);
        int z0 = ref_half_byte(z & 0xF, eta), z1 = ref_half_byte(z >> 4, eta);
        if (z0 != 99) {
            a[j++] = z0;
            first += n < 512;
        }
        n++;
        if (z1 != 99 && j < 256) {
            a[j++] = z1;
            first += n < 512;
        }
        n++;
    }
    shake_xof_free(x);
    return first;
}

static void ref_sample_in_ball(int32_t *c, int tau, const unsigned char *ct,
                               size_t len)
{
    ShakeXOF *x = shake256_xof_from_input(make_ptrlen(ct, len));
    unsigned char s[8];
    shake_xof_read(x, s, 8);
    for (unsigned i = 0; i < 256; i++)
        c[i] = 0;
    for (unsigned i = 256 - tau; i < 256; i++) {
        unsigned char j;
        do {
            shake_xof_read(x, &j, 1);
        } while (j > i);
        unsigned k = i + tau - 256;
        c[i] = c[j];
        c[j] = (s[k >> 3] >> (k & 7)) & 1 ? -1 : 1;
    }
    shake_xof_free(x);
}

static void test_samplers(const char *name, const mldsa_params *p, int eta,
                          int tau, size_t ctlen)
{
    unsigned bad[3] = { 0, 0, 0 }, second = 0;
    for (uint32_t i = 0; i < 4000; i++) {
        unsigned char ctr[4] = { i, i >> 8, i >> 16, i >> 24 }, seed[64];
        ShakeXOF *x = shake256_xof_from_input(make_ptrlen(ctr, 4));
        shake_xof_read(x, seed, 64);
        shake_xof_free(x);

        int32_t got[256], want[256];
        mldsa_sample_for_test(p, 0, seed, got);
        ref_rej_ntt(want, seed);
        for (unsigned k = 0; k < 256; k++)
            bad[0] += modq(got[k]) != modq(want[k]);

        mldsa_sample_for_test(p, 1, seed, got);
        second += ref_rej_bounded(want, eta, seed) < 256;
        for (unsigned k = 0; k < 256; k++)
            bad[1] += modq(got[k]) != modq(want[k]);

        mldsa_sample_for_test(p, 2, seed, got);
        ref_sample_in_ball(want, tau, seed, ctlen);
        for (unsigned k = 0; k < 256; k++)
            bad[2] += modq(got[k]) != modq(want[k]);
    }
    check(bad[0] == 0, "%s: RejNTTPoly differs from FIPS 204 in %u "
          "coefficients", name, bad[0]);
    check(bad[1] == 0, "%s: RejBoundedPoly differs from FIPS 204 in %u "
          "coefficients", name, bad[1]);
    check(bad[2] == 0, "%s: SampleInBall differs from FIPS 204 in %u "
          "coefficients", name, bad[2]);
    if (eta == 4)
        check(second > 0, "%s: no seed needed a second block", name);
    printf("%s: samplers, 4000 seeds, %u with a second ExpandS block\n",
           name, second);
}

int main(void)
{
    test_zetas();
    test_decompose();
    test_keygen_kat();
    test_samplers("ML-DSA-44", &mldsa_params_44, 2, 39, 32);
    test_samplers("ML-DSA-65", &mldsa_params_65, 4, 49, 48);
    test_samplers("ML-DSA-87", &mldsa_params_87, 2, 60, 64);
    test_roundtrip("ML-DSA-44", &mldsa_params_44);
    test_roundtrip("ML-DSA-65", &mldsa_params_65);
    test_roundtrip("ML-DSA-87", &mldsa_params_87);

    printf("%s: %d passed, %d failed\n", fails ? "FAIL" : "PASS",
           passes, fails);
    return fails ? 1 : 0;
}
