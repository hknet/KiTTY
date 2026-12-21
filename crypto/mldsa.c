/*
 * ML-DSA (NIST FIPS 204, August 2024): key generation from a seed,
 * signing and verification, for the parameter sets ML-DSA-44, ML-DSA-65
 * and ML-DSA-87. Pure ML-DSA only: HashML-DSA (FIPS 204, section 5.4)
 * is not used by SSH and not implemented.
 *
 * Written for KiTTY++ from the text of FIPS 204. The comment of every
 * function below cites the FIPS 204 algorithm it implements. Two
 * constant-time formulas come from the CRYSTALS-Dilithium reference
 * implementation (https://github.com/pq-crystals/dilithium, public
 * domain under CC0): the rounding of reduce32() and the fixed-point
 * division of decompose(). Their comments state it. docs/MLDSA.md holds the
 * complete map from the standard to this file and the tests that prove
 * it (the NIST ACVP vectors for keyGen, sigGen and sigVer in
 * test/cryptsuite.py, an exhaustive check of Decompose in
 * test/test_mldsa.c).
 *
 * Side channels. Each function states what its running time depends
 * on. In short: arithmetic on secret values (NTT, reductions, packing,
 * norm checks, hints) uses no secret-dependent branch, table index or
 * division. What is not constant time, as in FIPS 204 itself and every
 * known implementation:
 *  - rejection sampling (ExpandA, ExpandS, SampleInBall): constant time
 *    except with a probability below 2^-256 for each parameter set. Each
 *    draws more candidates than it needs, marks the
 *    rejected ones and moves the accepted ones to the front with a
 *    constant-time sort (ctsort.c). Too few accepted: one more block of
 *    fixed size, repeated until enough are accepted. The time reveals the
 *    number of blocks only.
 *    The method of PuTTY's development line. Was: one branch per rejected
 *    candidate, as in FIPS 204;
 *  - the signing loop: how many attempts a signature needs. Each attempt
 *    uses fresh values, a rejected attempt reveals nothing about the key
 *    (FIPS 204, section 3.4).
 *
 * Representation. A polynomial is 256 coefficients of type int32_t.
 * Values are kept in the range each step states. Products in the NTT
 * domain go through Montgomery reduction (factor R = 2^32), see
 * mont_reduce().
 */

#include <assert.h>
#include <string.h>

#include "putty.h"
#include "ssh.h"
#include "mldsa.h"
#include "ctsort.h"

/* FIPS 204, section 4, table 1: q, d and the ring degree n */
#define Q 8380417
#define D 13
#define N 256

#define KMAX 8   /* largest k (ML-DSA-87) */
#define LMAX 7   /* largest l (ML-DSA-87) */

/*
 * Upper bound on attempts of the signing loop. FIPS 204, appendix C,
 * allows an implementation to stop after a number of attempts and names
 * 814 as the minimum allowable limit: the expected count is 4.25
 * (ML-DSA-44), 5.1 (ML-DSA-65) and 3.85 (ML-DSA-87). The chance to
 * need more than 814 is at most 2^-256. mldsa_sign_internal() then
 * returns false.
 */
#define MAX_SIGN_ATTEMPTS 814

/* The limit in use: MAX_SIGN_ATTEMPTS. Lower only from
 * mldsa_max_sign_attempts_for_test(), for the test of the callers' retry
 * after a false return. */
static unsigned max_sign_attempts = MAX_SIGN_ATTEMPTS;

void mldsa_max_sign_attempts_for_test(unsigned n)
{
    max_sign_attempts = (n && n < MAX_SIGN_ATTEMPTS) ? n : MAX_SIGN_ATTEMPTS;
}

/* FIPS 204, section 4, table 1, plus the bit widths derived from it */
struct mldsa_params {
    int k, l;          /* matrix A is k x l */
    int eta;           /* private key coefficient range [-eta, eta] */
    int tau;           /* number of +-1 in the challenge polynomial c */
    int lambda;        /* collision strength: c~ is lambda/4 bytes */
    int32_t gamma1;    /* range of the mask y */
    int32_t gamma2;    /* low-order rounding range */
    int32_t beta;      /* tau * eta */
    int omega;         /* maximum number of 1s in the hint h */
    int z_bits;        /* 1 + bitlen(gamma1 - 1): width of z in sigEncode */
    int w1_bits;       /* bitlen((q-1)/(2 gamma2) - 1): width in w1Encode */
    int eta_bits;      /* bitlen(2 eta): width of s1, s2 in skEncode */
};

const mldsa_params mldsa_params_44 = {
    .k = 4, .l = 4, .eta = 2, .tau = 39, .lambda = 128,
    .gamma1 = 1 << 17, .gamma2 = (Q - 1) / 88, .beta = 78, .omega = 80,
    .z_bits = 18, .w1_bits = 6, .eta_bits = 3,
};
/*
 * ML-DSA-65: no SSH key type uses it. The SSH draft for Ed25519 +
 * ML-DSA-65 (draft-josefsson-ssh-ed25519mldsa65) expired. Kept: BSI
 * TR-02102-1 (version 2026-01) recommends ML-DSA-65 and ML-DSA-87 only.
 * Also: FIPS 204 complete, its test vectors run the code of ML-DSA-87
 * at other matrix sizes, eta 4 in ExpandS.
 */
const mldsa_params mldsa_params_65 = {
    .k = 6, .l = 5, .eta = 4, .tau = 49, .lambda = 192,
    .gamma1 = 1 << 19, .gamma2 = (Q - 1) / 32, .beta = 196, .omega = 55,
    .z_bits = 20, .w1_bits = 4, .eta_bits = 4,
};
const mldsa_params mldsa_params_87 = {
    .k = 8, .l = 7, .eta = 2, .tau = 60, .lambda = 256,
    .gamma1 = 1 << 19, .gamma2 = (Q - 1) / 32, .beta = 120, .omega = 75,
    .z_bits = 20, .w1_bits = 4, .eta_bits = 3,
};

/* Encoded sizes, FIPS 204 section 4 table 2 and algorithms 22, 24, 26 */
size_t mldsa_pk_len(const mldsa_params *p)
{
    return 32 + 32 * (size_t)p->k * 10;      /* rho, t1 at 10 bits */
}
size_t mldsa_sk_len(const mldsa_params *p)
{
    return 32 + 32 + 64 +                     /* rho, K, tr */
        32 * (size_t)((p->k + p->l) * p->eta_bits + p->k * D);
}
size_t mldsa_sig_len(const mldsa_params *p)
{
    return (size_t)p->lambda / 4 +            /* c~ */
        32 * (size_t)p->l * p->z_bits +       /* z */
        (size_t)p->omega + p->k;              /* h */
}

typedef struct { int32_t c[N]; } poly;

/* ----------------------------------------------------------------------
 * Arithmetic mod q. None of these functions branches on its input.
 * They rely on >> of a negative signed value being an arithmetic shift
 * and on two's complement conversion, which every compiler KiTTY++ is
 * built with (MinGW gcc, clang, MSVC) guarantees.
 */

/* q^-1 mod 2^32, for Montgomery reduction */
#define QINV 58728449

/*
 * Montgomery reduction: for |a| < 2^31 * q, returns r with
 * r = a * 2^-32 (mod q) and -q < r < q.
 */
static inline int32_t mont_reduce(int64_t a)
{
    int32_t t = (int32_t)((uint32_t)a * (uint32_t)QINV);
    return (int32_t)((a - (int64_t)t * Q) >> 32);
}

/*
 * For a <= 2^31 - 2^22 - 1, returns r = a (mod q) with
 * -6283008 <= r <= 6283008 (that is, |r| < q). The formula is the one
 * of the CRYSTALS-Dilithium reference implementation (reduce.c).
 */
static inline int32_t reduce32(int32_t a)
{
    int32_t t = (a + (1 << 22)) >> 23;
    return a - t * Q;
}

/* For -q < a < q, returns a mod q in [0, q) */
static inline int32_t caddq(int32_t a)
{
    return a + ((a >> 31) & Q);
}

/* Any a in the range of reduce32() to [0, q) */
static inline int32_t freeze(int32_t a)
{
    return caddq(reduce32(a));
}

/* For a in [0, q), returns a mod+- q in [-(q-1)/2, (q-1)/2] */
static inline int32_t centre(int32_t a)
{
    return a - ((((Q - 1) / 2) - a) >> 31 & Q);
}

/* |a| for |a| < 2^31 */
static inline int32_t absval(int32_t a)
{
    int32_t m = a >> 31;
    return (a ^ m) - m;
}

/* 1 if a >= bound, else 0, for 0 <= a, bound < 2^31 */
static inline unsigned at_least(int32_t a, int32_t bound)
{
    return 1 & (unsigned)((bound - 1 - a) >> 31);
}

/* ----------------------------------------------------------------------
 * NTT, FIPS 204 algorithms 41 (NTT) and 42 (NTT^-1).
 *
 * zetas[k] = zeta^brv8(k) * 2^32 mod q, centred, with zeta = 1753 the
 * 512th root of unity of FIPS 204, section 7.5 (appendix B lists the
 * plain values in this order). The factor 2^32 makes mont_reduce(zetas[k] * x) the
 * plain product zeta^brv8(k) * x. The table was computed, not typed:
 * test_mldsa.c checks every entry against 1753^brv8(k) mod q.
 */
static const int32_t zetas[N] = {
    -4186625, 25847, -2608894, -518909, 237124, -777960, -876248, 466468,
    1826347, 2353451, -359251, -2091905, 3119733, -2884855, 3111497, 2680103,
    2725464, 1024112, -1079900, 3585928, -549488, -1119584, 2619752, -2108549,
    -2118186, -3859737, -1399561, -3277672, 1757237, -19422, 4010497, 280005,
    2706023, 95776, 3077325, 3530437, -1661693, -3592148, -2537516, 3915439,
    -3861115, -3043716, 3574422, -2867647, 3539968, -300467, 2348700, -539299,
    -1699267, -1643818, 3505694, -3821735, 3507263, -2140649, -1600420, 3699596,
    811944, 531354, 954230, 3881043, 3900724, -2556880, 2071892, -2797779,
    -3930395, -1528703, -3677745, -3041255, -1452451, 3475950, 2176455, -1585221,
    -1257611, 1939314, -4083598, -1000202, -3190144, -3157330, -3632928, 126922,
    3412210, -983419, 2147896, 2715295, -2967645, -3693493, -411027, -2477047,
    -671102, -1228525, -22981, -1308169, -381987, 1349076, 1852771, -1430430,
    -3343383, 264944, 508951, 3097992, 44288, -1100098, 904516, 3958618,
    -3724342, -8578, 1653064, -3249728, 2389356, -210977, 759969, -1316856,
    189548, -3553272, 3159746, -1851402, -2409325, -177440, 1315589, 1341330,
    1285669, -1584928, -812732, -1439742, -3019102, -3881060, -3628969, 3839961,
    2091667, 3407706, 2316500, 3817976, -3342478, 2244091, -2446433, -3562462,
    266997, 2434439, -1235728, 3513181, -3520352, -3759364, -1197226, -3193378,
    900702, 1859098, 909542, 819034, 495491, -1613174, -43260, -522500,
    -655327, -3122442, 2031748, 3207046, -3556995, -525098, -768622, -3595838,
    342297, 286988, -2437823, 4108315, 3437287, -3342277, 1735879, 203044,
    2842341, 2691481, -2590150, 1265009, 4055324, 1247620, 2486353, 1595974,
    -3767016, 1250494, 2635921, -3548272, -2994039, 1869119, 1903435, -1050970,
    -1333058, 1237275, -3318210, -1430225, -451100, 1312455, 3306115, -1962642,
    -1279661, 1917081, -2546312, -1374803, 1500165, 777191, 2235880, 3406031,
    -542412, -2831860, -1671176, -1846953, -2584293, -3724270, 594136, -3776993,
    -2013608, 2432395, 2454455, -164721, 1957272, 3369112, 185531, -1207385,
    -3183426, 162844, 1616392, 3014001, 810149, 1652634, -3694233, -1799107,
    -3038916, 3523897, 3866901, 269760, 2213111, -975884, 1717735, 472078,
    -426683, 1723600, -1803090, 1910376, -1667432, -1104333, -260646, -3833893,
    -2939036, -2235985, -420899, -2286327, 183443, -976891, 1612842, -3545687,
    -554416, 3919660, -48306, -1362209, 3937738, 1400424, -846154, 1976782,
};

int32_t mldsa_zeta_for_test(unsigned k)
{
    return zetas[k & 0xFF];
}

/* 2^64 / 256 mod q, centred: the scaling at the end of NTT^-1 */
#define INVNTT_F 41978

/*
 * NTT (algorithm 41). Input |a| < q, output |a| < 9q. Same order of
 * loops and zeta indices as the standard.
 */
static void ntt(poly *a)
{
    unsigned m = 0;
    for (unsigned len = 128; len > 0; len >>= 1) {
        for (unsigned start = 0; start < N; start += 2 * len) {
            int32_t z = zetas[++m];
            for (unsigned j = start; j < start + len; j++) {
                int32_t t = mont_reduce((int64_t)z * a->c[j + len]);
                a->c[j + len] = a->c[j] - t;
                a->c[j] = a->c[j] + t;
            }
        }
    }
}

/*
 * NTT^-1 (algorithm 42) followed by the scaling with INVNTT_F. Input
 * |a| < 16q. Because the scaling also removes one Montgomery factor
 * 2^-32, a product formed in the NTT domain with pointwise_mont() comes
 * out as the plain product. Output |a| < q.
 */
static void invntt(poly *a)
{
    unsigned m = N;
    for (unsigned len = 1; len < N; len <<= 1) {
        for (unsigned start = 0; start < N; start += 2 * len) {
            int32_t z = -zetas[--m];
            for (unsigned j = start; j < start + len; j++) {
                int32_t t = a->c[j];
                a->c[j] = reduce32(t + a->c[j + len]);
                a->c[j + len] = mont_reduce(
                    (int64_t)z * (t - a->c[j + len]));
            }
        }
    }
    for (unsigned j = 0; j < N; j++)
        a->c[j] = mont_reduce((int64_t)INVNTT_F * a->c[j]);
}

/*
 * Pointwise product in the NTT domain (the circle operator of FIPS 204,
 * section 2.5) with one factor 2^-32. Inputs |a|, |b| < 9q, output
 * |out| < q. 'acc' adds to out instead of overwriting it.
 */
static void pointwise_mont(poly *out, const poly *a, const poly *b,
                           bool acc)
{
    for (unsigned j = 0; j < N; j++) {
        int32_t v = mont_reduce((int64_t)a->c[j] * b->c[j]);
        out->c[j] = acc ? out->c[j] + v : v;
    }
}

/* Each coefficient to [0, q), from the input range of reduce32() */
static void poly_freeze(poly *a)
{
    for (unsigned j = 0; j < N; j++)
        a->c[j] = freeze(a->c[j]);
}

/* ----------------------------------------------------------------------
 * Bit packing, FIPS 204 algorithms 16 (SimpleBitPack), 17 (BitPack),
 * 18 (SimpleBitUnpack), 19 (BitUnpack). Coefficients go out least
 * significant bit first, as IntegerToBits and BitsToBytes define.
 * Callers pass the already offset values (b - w for BitPack). Constant
 * time: no branch on the values.
 */
static void pack_bits(BinarySink *out, const uint32_t *v, unsigned bits)
{
    uint64_t acc = 0;
    unsigned nb = 0;
    for (unsigned i = 0; i < N; i++) {
        acc |= (uint64_t)v[i] << nb;
        nb += bits;
        while (nb >= 8) {
            put_byte(out, (unsigned char)(acc & 0xFF));
            acc >>= 8;
            nb -= 8;
        }
    }
    assert(nb == 0);              /* 256 * bits is a multiple of 8 */
}

static void unpack_bits(const unsigned char *in, uint32_t *v, unsigned bits)
{
    uint64_t acc = 0;
    unsigned nb = 0;
    size_t pos = 0;
    uint32_t mask = ((uint32_t)1 << bits) - 1;
    for (unsigned i = 0; i < N; i++) {
        while (nb < bits) {
            acc |= (uint64_t)in[pos++] << nb;
            nb += 8;
        }
        v[i] = (uint32_t)acc & mask;
        acc >>= bits;
        nb -= bits;
    }
}

/* BitPack(w, a, b) of algorithm 17: packs b - w[i] */
static void bitpack(BinarySink *out, const poly *w, int32_t b, unsigned bits)
{
    uint32_t v[N];
    for (unsigned i = 0; i < N; i++)
        v[i] = (uint32_t)(b - w->c[i]);
    pack_bits(out, v, bits);
    smemclr(v, sizeof(v));
}

/* BitUnpack of algorithm 19: w[i] = b - packed value */
static void bitunpack(const unsigned char *in, poly *w, int32_t b,
                      unsigned bits)
{
    uint32_t v[N];
    unpack_bits(in, v, bits);
    for (unsigned i = 0; i < N; i++)
        w->c[i] = b - (int32_t)v[i];
    smemclr(v, sizeof(v));
}

/* ----------------------------------------------------------------------
 * The hash functions of FIPS 204, section 3.7: H is SHAKE256, G is
 * SHAKE128. Inputs are concatenated in a strbuf first (strbuf_free
 * clears it).
 */
static void shake256_out(const strbuf *in, void *out, size_t len)
{
    ShakeXOF *x = shake256_xof_from_input(ptrlen_from_strbuf((strbuf *)in));
    shake_xof_read(x, out, len);
    shake_xof_free(x);
}

/* ----------------------------------------------------------------------
 * Sampling, FIPS 204 section 7.3.
 */

/* ctsort() comparison functions: 1 when *a > *b, without a branch */
static unsigned u16_misordered(const void *a, const void *b, void *ctx)
{
    uint32_t av = *(const uint16_t *)a, bv = *(const uint16_t *)b;
    return (bv - av) >> 31;
}

static unsigned u32_misordered(const void *a, const void *b, void *ctx)
{
    uint64_t av = *(const uint32_t *)a, bv = *(const uint32_t *)b;
    return (bv - av) >> 63;
}

/* One candidate for rej_ntt_poly: the 23-bit value in bits 0-22, its
 * position in bits 23-31 (the sort keeps the stream order), 0xFFFFFFFF
 * when the value is q or more. */
static inline uint32_t ntt_candidate(ShakeXOF *x, uint32_t pos)
{
    unsigned char b[3];
    shake_xof_read(x, b, 3);
    uint32_t v = ((uint32_t)(b[2] & 0x7F) << 16) |
        ((uint32_t)b[1] << 8) | b[0];
    v |= -(uint32_t)((v + (0x800000 - Q)) >> 23);     /* v >= q: all ones */
    return v | (pos << 23);
}

/*
 * RejNTTPoly (algorithm 30) with CoeffFromThreeBytes (algorithm 14):
 * one entry of A, already in the NTT domain, from the 34-byte seed
 * rho || s || r. 512 candidates, each accepted with probability above
 * 0.999: fewer than 256 accepted is the rare case, then 256 more.
 * Constant time otherwise (rho is public, still: a user's public key
 * travels inside the encrypted connection only).
 * 'first': candidates drawn in the first block, 512 in the programs.
 * Fewer only from mldsa_sample_for_test(): the rest of the first block
 * counts as rejected, the retry path runs, the stream and the result
 * stay those of FIPS 204.
 */
static void rej_ntt_poly(poly *a, const unsigned char *seed34,
                         unsigned first)
{
    ShakeXOF *x = shake128_xof_from_input(make_ptrlen(seed34, 34));
    uint32_t cand[512];

    for (uint32_t j = 0; j < lenof(cand); j++)
        cand[j] = j < first ? ntt_candidate(x, j) : 0xFFFFFFFF;
    ctsort(cand, lenof(cand), sizeof(*cand), u32_misordered, NULL);
    while (cand[N - 1] == 0xFFFFFFFF) {
        /* positions 0-255 again (rejected stay all ones), then 256 new */
        for (uint32_t j = 0; j < N; j++) {
            uint32_t bad = -(uint32_t)(((uint64_t)cand[j] + 1) >> 32);
            cand[j] = (cand[j] & 0x7FFFFF) | (j << 23) | bad;
        }
        for (uint32_t j = N; j < lenof(cand); j++)
            cand[j] = ntt_candidate(x, j);
        ctsort(cand, lenof(cand), sizeof(*cand), u32_misordered, NULL);
    }
    shake_xof_free(x);
    for (unsigned j = 0; j < N; j++)
        a->c[j] = (int32_t)(cand[j] & 0x7FFFFF);
    smemclr(cand, sizeof(cand));
}

/* ExpandA (algorithm 32): A[r][s] from rho || IntegerToBytes(s,1) ||
 * IntegerToBytes(r,1). Note the order: column index s first. */
static void expand_a(poly A[KMAX][LMAX], const mldsa_params *p,
                     const unsigned char *rho)
{
    unsigned char seed[34];
    memcpy(seed, rho, 32);
    for (int r = 0; r < p->k; r++)
        for (int s = 0; s < p->l; s++) {
            seed[32] = (unsigned char)s;
            seed[33] = (unsigned char)r;
            rej_ntt_poly(&A[r][s], seed, 512);
        }
}

/*
 * RejBoundedPoly (algorithm 31) with CoeffFromHalfByte (algorithm 15):
 * a polynomial with coefficients in [-eta, eta] from the 66-byte seed
 * rho' || IntegerToBytes(r, 2). A block of half-bytes, each with its
 * position (bits 4-13) or 0xFFFF when rejected (15 for eta 2, 9 or more
 * for eta 4), sorted: the accepted ones in stream order first. Block:
 * 512 half-bytes for eta 2 (each accepted with probability 15/16), 1024
 * for eta 4 (9/16). Fewer than 256 accepted in the first block: below
 * 2^-256 for both. Then the half-bytes after position 255 are drawn
 * again. The value of an accepted half-byte without a branch or division
 * (b mod 5 for b < 15 as b - 5 * floor(b * 205 / 1024)).
 * 'first': half-bytes drawn in the first block (even), the full block in
 * the programs. Fewer only from mldsa_sample_for_test(), as in
 * rej_ntt_poly().
 */
static void rej_bounded_poly(poly *a, int eta, const unsigned char *rhop,
                             unsigned r, unsigned first)
{
    unsigned char seed[66];
    memcpy(seed, rhop, 64);
    seed[64] = (unsigned char)(r & 0xFF);
    seed[65] = (unsigned char)(r >> 8);
    ShakeXOF *x = shake256_xof_from_input(make_ptrlen(seed, 66));
    smemclr(seed, sizeof(seed));

    unsigned char buf[512];
    uint16_t cand[1024];
    size_t total = (eta == 2) ? 512 : 1024;   /* public: the parameter set */
    uint16_t limit = (eta == 2) ? 15 : 9;     /* public: the parameter set */
    size_t avail = (first && first < total) ? (first & ~1u) : total;
    size_t from = 0;                          /* first half-byte to draw */
    shake_xof_read(x, buf, avail / 2);
    while (true) {
        for (size_t i = from; i < total; i++) {
            if (i >= avail) {                 /* public: not drawn */
                cand[i] = 0xFFFF;
                continue;
            }
            uint16_t b = 0xF & (buf[i >> 1] >> (4 * (i & 1)));
            uint16_t bad = -(uint16_t)((uint16_t)(b + (16 - limit)) >> 4);
            cand[i] = (uint16_t)((i << 4) | b | bad);
        }
        ctsort(cand, total, sizeof(*cand), u16_misordered, NULL);
        if (cand[N - 1] != 0xFFFF)
            break;
        /* positions 0-255 again, rejected stay 0xFFFF. Mask: 1 only
         * for 0xFFFF (computed on 32 bits). */
        for (size_t i = 0; i < N; i++) {
            uint16_t bad = -(uint16_t)(((uint32_t)cand[i] + 1) >> 16);
            cand[i] = (uint16_t)((cand[i] & 0xF) | (i << 4) | bad);
        }
        from = N;
        avail = total;
        shake_xof_read(x, buf + N / 2, (total - N) / 2);
    }
    shake_xof_free(x);

    for (unsigned j = 0; j < N; j++) {
        int32_t b = cand[j] & 0xF;
        if (eta == 2)                         /* public: the parameter set */
            a->c[j] = 2 - (b - 5 * ((b * 205) >> 10));
        else
            a->c[j] = 4 - b;
    }
    smemclr(buf, sizeof(buf));
    smemclr(cand, sizeof(cand));
}

/*
 * ExpandMask (algorithm 34): the mask vector y from rho'' and the
 * counter kappa. Coefficients in (-gamma1, gamma1]. Constant time.
 */
static void expand_mask(poly *y, const mldsa_params *p,
                        const unsigned char *rhopp, unsigned kappa)
{
    unsigned char seed[66];
    unsigned char buf[32 * 20];             /* 32 * z_bits, at most 640 */
    size_t len = 32 * (size_t)p->z_bits;
    memcpy(seed, rhopp, 64);
    for (int r = 0; r < p->l; r++) {
        unsigned n = kappa + (unsigned)r;
        seed[64] = (unsigned char)(n & 0xFF);
        seed[65] = (unsigned char)(n >> 8);
        ShakeXOF *x = shake256_xof_from_input(make_ptrlen(seed, 66));
        shake_xof_read(x, buf, len);
        shake_xof_free(x);
        bitunpack(buf, &y[r], p->gamma1, p->z_bits);
    }
    smemclr(seed, sizeof(seed));
    smemclr(buf, sizeof(buf));
}

/*
 * SampleInBall (algorithm 29): the challenge polynomial c with tau
 * coefficients +-1, from the whole of c~ (lambda/4 bytes). The positions
 * j of the Fisher-Yates steps: 384 bytes drawn, each with its position
 * (bits 8-16) or 0xFFFFFFFF when rejected, sorted: the accepted ones in
 * stream order first. Byte number n of the stream is accepted when it is
 * at most 256 - tau + (bytes accepted before it), as j <= i in the
 * standard. Too few: the bytes after the accepted ones again (below
 * 2^-500 even for tau 64). Each step writes c by a pass over all
 * positions up to i, no index from secret data. Constant time (c~ is
 * public once the signature is out, still: this runs while signing).
 */
static void sample_in_ball(poly *c, const mldsa_params *p,
                           const unsigned char *ctilde, unsigned first)
{
    ShakeXOF *x = shake256_xof_from_input(
        make_ptrlen(ctilde, (size_t)p->lambda / 4));
    unsigned char s[8];
    shake_xof_read(x, s, 8);
    uint64_t signs = GET_64BIT_LSB_FIRST(s);

    unsigned char buf[384];
    uint32_t idx[384];
    uint32_t left = (uint32_t)p->tau - 1;     /* tau - 1 - accepted */
    /* 'first': bytes drawn in the first block, 384 in the programs (as
     * in rej_ntt_poly) */
    size_t avail = (first && first < lenof(buf)) ? first : lenof(buf);
    size_t from = 0;
    shake_xof_read(x, buf, avail);
    while (true) {
        for (size_t n = from; n < lenof(buf); n++) {
            if (n >= avail) {                 /* public: not drawn */
                idx[n] = 0xFFFFFFFF;
                continue;
            }
            uint32_t bad = (buf[n] + left) >> 8;
            bad |= left >> 31;                /* tau accepted already */
            bad &= 1;
            left -= 1 - bad;
            idx[n] = ((uint32_t)n << 8) | buf[n] | -bad;
        }
        ctsort(idx, lenof(idx), sizeof(*idx), u32_misordered, NULL);
        if (left >> 31)
            break;
        for (size_t n = 0; n < (size_t)p->tau; n++) {
            uint32_t bad = -(idx[n] >> 31);
            idx[n] = (idx[n] & 0xFF) | ((uint32_t)n << 8) | bad;
        }
        from = (size_t)p->tau;
        avail = lenof(buf);
        shake_xof_read(x, buf + from, lenof(buf) - from);
    }
    shake_xof_free(x);

    memset(c, 0, sizeof(*c));
    for (unsigned k = 0; k < (unsigned)p->tau; k++) {
        unsigned i = N - (unsigned)p->tau + k;
        uint32_t j = idx[k] & 0xFF;
        int32_t newval = 1 - 2 * (int32_t)(signs & 1);
        signs >>= 1;
        /* c[i] = c[j], then c[j] = newval. i >= j: c[i] still 0 */
        int32_t old_cj = 0;
        for (unsigned m = 0; m <= i; m++) {
            int32_t at_j = -(int32_t)(((uint32_t)(m ^ j) - 1) >> 31);
            old_cj |= c->c[m] & at_j;
            c->c[m] ^= (c->c[m] ^ newval) & at_j;
        }
        c->c[i] |= old_cj;
    }
    smemclr(s, sizeof(s));
    smemclr(buf, sizeof(buf));
    smemclr(idx, sizeof(idx));
    smemclr(&signs, sizeof(signs));
}

/* ----------------------------------------------------------------------
 * Rounding, FIPS 204 section 7.4. All constant time.
 */

/* Power2Round (algorithm 35), r in [0, q): r = r1 * 2^d + r0 with
 * r0 in (-2^(d-1), 2^(d-1)] */
static void power2round(int32_t r, int32_t *r1, int32_t *r0)
{
    *r1 = (r + (1 << (D - 1)) - 1) >> D;
    *r0 = r - (*r1 << D);
}

/*
 * Decompose (algorithm 36), r in [0, q): r = r1 * 2 gamma2 + r0 with r0
 * in (-gamma2, gamma2], except that r1 = (q-1)/(2 gamma2) is folded to
 * r1 = 0, r0 = r0 - 1 (the standard's special case). The division by
 * 2 gamma2 is a multiplication by a fixed-point reciprocal. The special
 * case is a mask. The formulas are those of the CRYSTALS-Dilithium
 * reference implementation (rounding.c). test_mldsa.c compares the result with the standard's
 * definition for every r in [0, q) and both values of gamma2.
 */
static void decompose(int32_t r, int32_t gamma2, int32_t *r1, int32_t *r0)
{
    int32_t t = (r + 127) >> 7;
    if (gamma2 == (Q - 1) / 32) {          /* public: the parameter set */
        t = (t * 1025 + (1 << 21)) >> 22;
        t &= 15;                            /* 16 -> 0 */
    } else {
        t = (t * 11275 + (1 << 23)) >> 24;
        t ^= ((43 - t) >> 31) & t;          /* 44 -> 0 */
    }
    *r0 = r - t * 2 * gamma2;
    *r0 -= ((((Q - 1) / 2) - *r0) >> 31) & Q;
    *r1 = t;
}

void mldsa_decompose_for_test(int32_t r, int32_t gamma2,
                              int32_t *r1, int32_t *r0)
{
    decompose(r, gamma2, r1, r0);
}

void mldsa_sample_for_test(const mldsa_params *params, int which,
                           const unsigned char *seed, unsigned first,
                           int32_t *out)
{
    poly a;
    if (which == 0)
        rej_ntt_poly(&a, seed, first ? first : 512);
    else if (which == 1)
        rej_bounded_poly(&a, params->eta, seed, 0, first);
    else
        sample_in_ball(&a, params, seed, first);
    memcpy(out, a.c, sizeof(a.c));
    smemclr(&a, sizeof(a));
}

static int32_t lowbits(int32_t r, int32_t gamma2);

/*
 * The secret arithmetic of one signing attempt on one polynomial, for
 * testsc.c: NTT(s), the product with c^, NTT^-1, z = y + <<c s>>, the
 * check ||z|| >= gamma1 - beta, r = y - <<c s>> and the check
 * ||LowBits(r)|| >= gamma2 - beta. The same helpers and order as
 * mldsa_sign_internal(). chat is public (c^ is part of the signature).
 */
void mldsa_sign_ops_for_test(const int32_t *s, const int32_t *y,
                             const int32_t *chat, int32_t bound_z,
                             int32_t gamma2, int32_t bound_r,
                             int32_t *z, unsigned *reject)
{
    poly sh, ch, tmp;
    unsigned rej = 0;
    memcpy(sh.c, s, sizeof(sh.c));
    memcpy(ch.c, chat, sizeof(ch.c));
    ntt(&sh);
    pointwise_mont(&tmp, &ch, &sh, false);
    invntt(&tmp);
    for (unsigned j = 0; j < N; j++) {
        int32_t cs = centre(caddq(tmp.c[j]));
        z[j] = y[j] + cs;
        rej |= at_least(absval(z[j]), bound_z);
        int32_t r = freeze(y[j] - cs);
        rej |= at_least(absval(lowbits(r, gamma2)), bound_r);
    }
    *reject = rej;
    smemclr(&sh, sizeof(sh));
    smemclr(&tmp, sizeof(tmp));
}

/* HighBits (algorithm 37), r in [0, q) */
static int32_t highbits(int32_t r, int32_t gamma2)
{
    int32_t r1, r0;
    decompose(r, gamma2, &r1, &r0);
    return r1;
}

/* LowBits (algorithm 38), r in [0, q) */
static int32_t lowbits(int32_t r, int32_t gamma2)
{
    int32_t r1, r0;
    decompose(r, gamma2, &r1, &r0);
    return r0;
}

/*
 * UseHint (algorithm 40), r in [0, q). Used only in verification, on
 * public values: branches are fine here.
 */
static int32_t use_hint(int32_t h, int32_t r, int32_t gamma2)
{
    int32_t m = (Q - 1) / (2 * gamma2);
    int32_t r1, r0;
    decompose(r, gamma2, &r1, &r0);
    if (h == 0)
        return r1;
    if (r0 > 0)
        return r1 + 1 == m ? 0 : r1 + 1;
    return r1 == 0 ? m - 1 : r1 - 1;
}

/* w1Encode (algorithm 28) of one polynomial */
static void w1_encode_poly(BinarySink *out, const poly *w1, unsigned bits)
{
    uint32_t v[N];
    for (unsigned i = 0; i < N; i++)
        v[i] = (uint32_t)w1->c[i];
    pack_bits(out, v, bits);
    smemclr(v, sizeof(v));
}

/* ----------------------------------------------------------------------
 * The work area: every polynomial of one operation, on the heap and
 * cleared before it is freed.
 */
typedef struct {
    poly A[KMAX][LMAX];             /* A in the NTT domain */
    poly s1[LMAX], s2[KMAX];        /* secrets, NTT domain once loaded */
    poly t0[KMAX], t1[KMAX];
    poly y[LMAX], yhat[LMAX];
    poly w[KMAX], w1[KMAX];
    poly z[LMAX];
    poly h[KMAX];
    poly c, chat, tmp;
} mldsa_work;

static mldsa_work *work_new(void)
{
    mldsa_work *wk = snew(mldsa_work);
    memset(wk, 0, sizeof(*wk));
    return wk;
}

static void work_free(mldsa_work *wk)
{
    smemclr(wk, sizeof(*wk));
    sfree(wk);
}

/* out[r] = NTT^-1(sum_s A[r][s] o vhat[s]) for r < k, as plain values in
 * (-q, q) */
static void matrix_vector(poly *out, mldsa_work *wk, const mldsa_params *p,
                          const poly *vhat)
{
    for (int r = 0; r < p->k; r++) {
        for (int s = 0; s < p->l; s++)
            pointwise_mont(&out[r], &wk->A[r][s], &vhat[s], s > 0);
        invntt(&out[r]);
    }
}

/* ----------------------------------------------------------------------
 * ML-DSA.KeyGen_internal (algorithm 6) with pkEncode (algorithm 22) and
 * skEncode (algorithm 24).
 */
void mldsa_keygen_internal(BinarySink *pk, BinarySink *sk,
                           const mldsa_params *p, const void *xi)
{
    mldsa_work *wk = work_new();

    /* (rho, rho', K) = H(xi || IntegerToBytes(k,1) || IntegerToBytes(l,1), 128) */
    unsigned char seeds[128];
    strbuf *in = strbuf_new_nm();
    put_data(in, xi, MLDSA_SEED_LEN);
    put_byte(in, (unsigned char)p->k);
    put_byte(in, (unsigned char)p->l);
    shake256_out(in, seeds, 128);
    strbuf_free(in);
    const unsigned char *rho = seeds, *rhop = seeds + 32, *K = seeds + 96;

    expand_a(wk->A, p, rho);
    /* ExpandS (algorithm 33): s1 from r = 0..l-1, s2 from r = l..l+k-1 */
    for (int r = 0; r < p->l; r++)
        rej_bounded_poly(&wk->s1[r], p->eta, rhop, (unsigned)r, 0);
    for (int r = 0; r < p->k; r++)
        rej_bounded_poly(&wk->s2[r], p->eta, rhop, (unsigned)(p->l + r), 0);

    /* t = NTT^-1(A o NTT(s1)) + s2 */
    for (int s = 0; s < p->l; s++) {
        wk->yhat[s] = wk->s1[s];
        ntt(&wk->yhat[s]);
    }
    matrix_vector(wk->w, wk, p, wk->yhat);
    for (int r = 0; r < p->k; r++)
        for (unsigned j = 0; j < N; j++) {
            int32_t t = freeze(wk->w[r].c[j] + wk->s2[r].c[j]);
            power2round(t, &wk->t1[r].c[j], &wk->t0[r].c[j]);
        }

    /* pk = pkEncode(rho, t1): t1 at bitlen(q-1) - d = 10 bits */
    strbuf *pkbuf = strbuf_new();
    put_data(pkbuf, rho, 32);
    for (int r = 0; r < p->k; r++) {
        uint32_t v[N];
        for (unsigned j = 0; j < N; j++)
            v[j] = (uint32_t)wk->t1[r].c[j];
        pack_bits(BinarySink_UPCAST(pkbuf), v, 10);
    }
    put_datapl(pk, ptrlen_from_strbuf(pkbuf));

    /* tr = H(pk, 64) */
    unsigned char tr[64];
    shake256_out(pkbuf, tr, 64);
    strbuf_free(pkbuf);

    /* sk = skEncode(rho, K, tr, s1, s2, t0) */
    put_data(sk, rho, 32);
    put_data(sk, K, 32);
    put_data(sk, tr, 64);
    for (int r = 0; r < p->l; r++)
        bitpack(sk, &wk->s1[r], p->eta, p->eta_bits);
    for (int r = 0; r < p->k; r++)
        bitpack(sk, &wk->s2[r], p->eta, p->eta_bits);
    for (int r = 0; r < p->k; r++)
        bitpack(sk, &wk->t0[r], 1 << (D - 1), D);

    smemclr(seeds, sizeof(seeds));
    work_free(wk);
}

/* ----------------------------------------------------------------------
 * ML-DSA.Sign_internal (algorithm 7) with skDecode (algorithm 25),
 * MakeHint (algorithm 39) and sigEncode (algorithm 26).
 */
bool mldsa_sign_internal(BinarySink *sig, const mldsa_params *p,
                         ptrlen sk, ptrlen mprime, const void *rnd)
{
    if (sk.len != mldsa_sk_len(p))
        return false;

    mldsa_work *wk = work_new();
    const unsigned char *skp = sk.ptr;
    const unsigned char *rho = skp, *K = skp + 32, *tr = skp + 64;
    const unsigned char *q = skp + 128;
    size_t eta_len = 32 * (size_t)p->eta_bits;

    /* skDecode: s1, s2 = eta - packed, t0 = 2^(d-1) - packed */
    for (int r = 0; r < p->l; r++, q += eta_len)
        bitunpack(q, &wk->s1[r], p->eta, p->eta_bits);
    for (int r = 0; r < p->k; r++, q += eta_len)
        bitunpack(q, &wk->s2[r], p->eta, p->eta_bits);
    for (int r = 0; r < p->k; r++, q += 32 * D)
        bitunpack(q, &wk->t0[r], 1 << (D - 1), D);

    /* s1, s2, t0 to the NTT domain once */
    for (int r = 0; r < p->l; r++)
        ntt(&wk->s1[r]);
    for (int r = 0; r < p->k; r++) {
        ntt(&wk->s2[r]);
        ntt(&wk->t0[r]);
    }
    expand_a(wk->A, p, rho);

    /* mu = H(tr || M', 64) */
    unsigned char mu[64], rhopp[64];
    strbuf *in = strbuf_new_nm();
    put_data(in, tr, 64);
    put_datapl(in, mprime);
    shake256_out(in, mu, 64);
    strbuf_clear(in);

    /* rho'' = H(K || rnd || mu, 64) */
    put_data(in, K, 32);
    put_data(in, rnd, MLDSA_RND_LEN);
    put_data(in, mu, 64);
    shake256_out(in, rhopp, 64);
    strbuf_free(in);

    size_t ctlen = (size_t)p->lambda / 4;
    unsigned char ctilde[64];
    bool done = false;

    for (unsigned attempt = 0, kappa = 0;
         attempt < max_sign_attempts && !done;
         attempt++, kappa += (unsigned)p->l) {
        /* y = ExpandMask(rho'', kappa), then w = NTT^-1(A o NTT(y)) */
        expand_mask(wk->y, p, rhopp, kappa);
        for (int s = 0; s < p->l; s++) {
            wk->yhat[s] = wk->y[s];
            ntt(&wk->yhat[s]);
        }
        matrix_vector(wk->w, wk, p, wk->yhat);

        /* w1 = HighBits(w), then c~ = H(mu || w1Encode(w1), lambda/4) */
        strbuf *cin = strbuf_new_nm();
        put_data(cin, mu, 64);
        for (int r = 0; r < p->k; r++) {
            poly_freeze(&wk->w[r]);
            for (unsigned j = 0; j < N; j++)
                wk->w1[r].c[j] = highbits(wk->w[r].c[j], p->gamma2);
            w1_encode_poly(BinarySink_UPCAST(cin), &wk->w1[r], p->w1_bits);
        }
        shake256_out(cin, ctilde, ctlen);
        strbuf_free(cin);

        /* c = SampleInBall(c~), c^ = NTT(c) */
        sample_in_ball(&wk->c, p, ctilde, 0);
        wk->chat = wk->c;
        ntt(&wk->chat);

        /* z = y + <<c s1>>, then the check ||z|| >= gamma1 - beta */
        unsigned reject = 0;
        for (int s = 0; s < p->l; s++) {
            pointwise_mont(&wk->tmp, &wk->chat, &wk->s1[s], false);
            invntt(&wk->tmp);
            for (unsigned j = 0; j < N; j++) {
                int32_t cs1 = centre(caddq(wk->tmp.c[j]));
                wk->z[s].c[j] = wk->y[s].c[j] + cs1;
                reject |= at_least(absval(wk->z[s].c[j]),
                                   p->gamma1 - p->beta);
            }
        }

        /* r = w - <<c s2>> (kept in w), r0 = LowBits(r), then the
         * check ||r0|| >= gamma2 - beta */
        for (int r = 0; r < p->k; r++) {
            pointwise_mont(&wk->tmp, &wk->chat, &wk->s2[r], false);
            invntt(&wk->tmp);
            for (unsigned j = 0; j < N; j++) {
                wk->w[r].c[j] = freeze(wk->w[r].c[j] - wk->tmp.c[j]);
                reject |= at_least(
                    absval(lowbits(wk->w[r].c[j], p->gamma2)),
                    p->gamma2 - p->beta);
            }
        }

        /* <<c t0>>, the check ||<<c t0>>|| >= gamma2 and the hint
         * h = MakeHint(-<<c t0>>, r + <<c t0>>), which is 1 exactly
         * where HighBits(r + <<c t0>>) != HighBits(r) */
        unsigned ones = 0;
        for (int r = 0; r < p->k; r++) {
            pointwise_mont(&wk->tmp, &wk->chat, &wk->t0[r], false);
            invntt(&wk->tmp);
            for (unsigned j = 0; j < N; j++) {
                int32_t ct0 = centre(caddq(wk->tmp.c[j]));
                reject |= at_least(absval(ct0), p->gamma2);
                int32_t hi_r = highbits(wk->w[r].c[j], p->gamma2);
                int32_t hi_rc = highbits(freeze(wk->w[r].c[j] + ct0),
                                         p->gamma2);
                int32_t diff = hi_r ^ hi_rc;
                /* 1 if diff != 0, without a branch */
                int32_t hbit = (int32_t)(((uint32_t)diff |
                                          (uint32_t)-diff) >> 31);
                wk->h[r].c[j] = hbit;
                ones += (unsigned)hbit;
            }
        }
        reject |= (unsigned)(ones > (unsigned)p->omega);

        if (!reject)
            done = true;
    }

    if (done) {
        /* sigEncode (algorithm 26) with HintBitPack (algorithm 20) */
        put_data(sig, ctilde, ctlen);
        for (int s = 0; s < p->l; s++)
            bitpack(sig, &wk->z[s], p->gamma1, p->z_bits);
        unsigned char y[80 + 4];            /* omega + k, at most 84 */
        memset(y, 0, sizeof(y));
        unsigned idx = 0;
        for (int r = 0; r < p->k; r++) {
            for (unsigned j = 0; j < N; j++)
                if (wk->h[r].c[j])
                    y[idx++] = (unsigned char)j;
            y[p->omega + r] = (unsigned char)idx;
        }
        put_data(sig, y, (size_t)p->omega + p->k);
    }

    smemclr(mu, sizeof(mu));
    smemclr(rhopp, sizeof(rhopp));
    smemclr(ctilde, sizeof(ctilde));
    work_free(wk);
    return done;
}

/* ----------------------------------------------------------------------
 * ML-DSA.Verify_internal (algorithm 8) with pkDecode (algorithm 23),
 * sigDecode (algorithm 27), HintBitUnpack (algorithm 21) and UseHint
 * (algorithm 40). Everything here is public: no constant-time demands.
 */
bool mldsa_verify_internal(const mldsa_params *p, ptrlen pk,
                           ptrlen mprime, ptrlen sig)
{
    if (pk.len != mldsa_pk_len(p) || sig.len != mldsa_sig_len(p))
        return false;

    const unsigned char *pkp = pk.ptr, *sp = sig.ptr;
    size_t ctlen = (size_t)p->lambda / 4;
    bool ok = false;
    mldsa_work *wk = work_new();

    /* pkDecode: rho, t1 at 10 bits */
    for (int r = 0; r < p->k; r++) {
        uint32_t v[N];
        unpack_bits(pkp + 32 + 320 * (size_t)r, v, 10);
        for (unsigned j = 0; j < N; j++)
            wk->t1[r].c[j] = (int32_t)v[j];
    }

    /* sigDecode: c~, z = gamma1 - packed, then the hint */
    const unsigned char *ctilde = sp;
    const unsigned char *zp = sp + ctlen;
    for (int s = 0; s < p->l; s++)
        bitunpack(zp + 32 * (size_t)p->z_bits * s, &wk->z[s],
                  p->gamma1, p->z_bits);
    const unsigned char *yh = zp + 32 * (size_t)p->z_bits * p->l;

    /* HintBitUnpack: returns bottom for a malformed hint */
    unsigned idx = 0;
    for (int r = 0; r < p->k; r++) {
        memset(&wk->h[r], 0, sizeof(poly));
        unsigned end = yh[p->omega + r];
        if (end < idx || end > (unsigned)p->omega)
            goto out;
        unsigned first = idx;
        while (idx < end) {
            if (idx > first && yh[idx - 1] >= yh[idx])
                goto out;
            wk->h[r].c[yh[idx]] = 1;
            idx++;
        }
    }
    for (unsigned i = idx; i < (unsigned)p->omega; i++)
        if (yh[i] != 0)
            goto out;

    /* ||z|| < gamma1 - beta */
    for (int s = 0; s < p->l; s++)
        for (unsigned j = 0; j < N; j++)
            if (absval(wk->z[s].c[j]) >= p->gamma1 - p->beta)
                goto out;

    expand_a(wk->A, p, pkp);

    /* tr = H(pk, 64), then mu = H(tr || M', 64) */
    unsigned char tr[64], mu[64];
    strbuf *in = strbuf_new();
    put_datapl(in, pk);
    shake256_out(in, tr, 64);
    strbuf_clear(in);
    put_data(in, tr, 64);
    put_datapl(in, mprime);
    shake256_out(in, mu, 64);
    strbuf_free(in);

    /* w'approx = NTT^-1(A o NTT(z) - NTT(c) o NTT(t1 * 2^d)) */
    sample_in_ball(&wk->c, p, ctilde, 0);
    wk->chat = wk->c;
    ntt(&wk->chat);
    for (int s = 0; s < p->l; s++) {
        wk->yhat[s] = wk->z[s];
        ntt(&wk->yhat[s]);
    }
    for (int r = 0; r < p->k; r++) {
        for (int s = 0; s < p->l; s++)
            pointwise_mont(&wk->w[r], &wk->A[r][s], &wk->yhat[s], s > 0);
        for (unsigned j = 0; j < N; j++)
            wk->tmp.c[j] = wk->t1[r].c[j] << D;    /* < q */
        ntt(&wk->tmp);
        pointwise_mont(&wk->tmp, &wk->chat, &wk->tmp, false);
        for (unsigned j = 0; j < N; j++)
            wk->w[r].c[j] -= wk->tmp.c[j];
        invntt(&wk->w[r]);
        poly_freeze(&wk->w[r]);
    }

    /* w1' = UseHint(h, w'approx), then
     * c~' = H(mu || w1Encode(w1'), lambda/4) */
    strbuf *cin = strbuf_new();
    put_data(cin, mu, 64);
    for (int r = 0; r < p->k; r++) {
        for (unsigned j = 0; j < N; j++)
            wk->w1[r].c[j] = use_hint(wk->h[r].c[j], wk->w[r].c[j],
                                      p->gamma2);
        w1_encode_poly(BinarySink_UPCAST(cin), &wk->w1[r], p->w1_bits);
    }
    unsigned char ct2[64];
    shake256_out(cin, ct2, ctlen);
    strbuf_free(cin);

    ok = smemeq(ct2, ctilde, ctlen);

  out:
    work_free(wk);
    return ok;
}

/* ----------------------------------------------------------------------
 * ML-DSA.Sign and ML-DSA.Verify (algorithms 2 and 3): pure ML-DSA,
 * M' = IntegerToBytes(0, 1) || IntegerToBytes(|ctx|, 1) || ctx || M.
 */
static strbuf *format_mprime(ptrlen msg, ptrlen ctx)
{
    strbuf *m = strbuf_new_nm();
    put_byte(m, 0);
    put_byte(m, (unsigned char)ctx.len);
    put_datapl(m, ctx);
    put_datapl(m, msg);
    return m;
}

bool mldsa_sign_rnd(BinarySink *sig, const mldsa_params *p, ptrlen sk,
                    ptrlen msg, ptrlen ctx, const void *rnd)
{
    if (ctx.len > 255)
        return false;
    strbuf *m = format_mprime(msg, ctx);
    bool ok = mldsa_sign_internal(sig, p, sk, ptrlen_from_strbuf(m), rnd);
    strbuf_free(m);
    return ok;
}

bool mldsa_sign(BinarySink *sig, const mldsa_params *p, ptrlen sk,
                ptrlen msg, ptrlen ctx)
{
    /* the hedged variant, FIPS 204's default (section 3.4) */
    unsigned char rnd[MLDSA_RND_LEN];
    random_read(rnd, sizeof(rnd));
    bool ok = mldsa_sign_rnd(sig, p, sk, msg, ctx, rnd);
    smemclr(rnd, sizeof(rnd));
    return ok;
}

bool mldsa_verify(const mldsa_params *p, ptrlen pk, ptrlen msg,
                  ptrlen ctx, ptrlen sig)
{
    if (ctx.len > 255)
        return false;
    strbuf *m = format_mprime(msg, ctx);
    bool ok = mldsa_verify_internal(p, pk, ptrlen_from_strbuf(m), sig);
    strbuf_free(m);
    return ok;
}
