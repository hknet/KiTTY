/*
 * ML-DSA, the Module-Lattice-Based Digital Signature Algorithm of
 * NIST FIPS 204 (August 2024).
 *
 * KiTTY++ needs it as one half of the composite SSH signatures
 * ssh-mldsa44-ed25519 and ssh-mldsa87-p384 (draft-ietf-sshm-composite-
 * sigs). This header is meant for mldsa.c, the composite key code and
 * test programs only.
 *
 * docs/MLDSA.md maps every algorithm of FIPS 204 to the function that
 * implements it, with its constant-time properties.
 */

#ifndef PUTTY_CRYPTO_MLDSA_H
#define PUTTY_CRYPTO_MLDSA_H

typedef struct mldsa_params mldsa_params;

/* The three parameter sets of FIPS 204, section 4, table 1 */
extern const mldsa_params mldsa_params_44;
extern const mldsa_params mldsa_params_65;
extern const mldsa_params mldsa_params_87;

/* FIPS 204, section 4, table 2: the sizes of the encoded keys and the
 * signature in bytes (1312/2560/2420, 1952/4032/3309, 2592/4896/4627) */
size_t mldsa_pk_len(const mldsa_params *params);
size_t mldsa_sk_len(const mldsa_params *params);
size_t mldsa_sig_len(const mldsa_params *params);

/* Length of the key generation seed xi and of the signing randomness rnd */
#define MLDSA_SEED_LEN 32
#define MLDSA_RND_LEN 32

/*
 * ML-DSA.KeyGen_internal (FIPS 204, algorithm 6): the key pair from the
 * 32-byte seed xi. The composite SSH keys store xi as the private key
 * (draft-ietf-sshm-composite-sigs, section 4.1), so this is the only
 * key generation entry: the caller draws xi from random_read().
 *
 * Writes pkEncode(rho, t1) to 'pk' and skEncode(...) to 'sk'.
 */
void mldsa_keygen_internal(BinarySink *pk, BinarySink *sk,
                           const mldsa_params *params, const void *xi);

/*
 * ML-DSA.Sign_internal (FIPS 204, algorithm 7). 'sk' is an encoded
 * private key of mldsa_sk_len() bytes (else the function returns false
 * and writes nothing). 'mprime' is the formatted message M'. 'rnd' is
 * 32 bytes: random for the hedged variant, all zero for the
 * deterministic one. Writes the encoded signature to 'sig'.
 */
bool mldsa_sign_internal(BinarySink *sig, const mldsa_params *params,
                         ptrlen sk, ptrlen mprime, const void *rnd);

/*
 * ML-DSA.Verify_internal (FIPS 204, algorithm 8). Returns true only if
 * 'pk' and 'sig' have exactly the encoded lengths and the signature is
 * valid for M' = 'mprime'.
 */
bool mldsa_verify_internal(const mldsa_params *params, ptrlen pk,
                           ptrlen mprime, ptrlen sig);

/*
 * ML-DSA.Sign and ML-DSA.Verify (FIPS 204, algorithms 2 and 3): the
 * "pure" variants with a context string of at most 255 bytes. They
 * build M' = 0 || len(ctx) || ctx || M and call the internal functions.
 *
 * mldsa_sign() is hedged (rnd from random_read(), FIPS 204's default):
 * a composite SSH signature is made with it. It returns false for a
 * context longer than 255 bytes or a malformed 'sk'.
 */
bool mldsa_sign(BinarySink *sig, const mldsa_params *params, ptrlen sk,
                ptrlen msg, ptrlen ctx);
bool mldsa_verify(const mldsa_params *params, ptrlen pk, ptrlen msg,
                  ptrlen ctx, ptrlen sig);

/* The same with the caller's rnd, for the NIST test vectors */
bool mldsa_sign_rnd(BinarySink *sig, const mldsa_params *params, ptrlen sk,
                    ptrlen msg, ptrlen ctx, const void *rnd);

/*
 * Decompose (FIPS 204, algorithm 36) as used inside mldsa.c, exposed
 * for test_mldsa.c, which compares it with the spec's definition for
 * every r in [0, q). gamma2 is (q-1)/88 or (q-1)/32.
 */
void mldsa_decompose_for_test(int32_t r, int32_t gamma2,
                              int32_t *r1, int32_t *r0);

/* The secret arithmetic of one signing attempt on one polynomial (N =
 * 256 coefficients each), for testsc.c's constant-time check */
void mldsa_sign_ops_for_test(const int32_t *s, const int32_t *y,
                             const int32_t *chat, int32_t bound_z,
                             int32_t gamma2, int32_t bound_r,
                             int32_t *z, unsigned *reject);

/* The three sampling steps, for testsc.c's constant-time check and
 * test_mldsa.c. which: 0 RejNTTPoly (seed 34 bytes), 1 RejBoundedPoly with
 * the eta of params (seed 64 bytes, index 0), 2 SampleInBall (seed
 * lambda/4 bytes). first: candidates drawn in the first block, 0 = the
 * full block of the programs. Fewer: the retry path runs (RejNTTPoly and
 * SampleInBall: candidates, RejBoundedPoly: half-bytes, even). out: 256
 * coefficients. */
void mldsa_sample_for_test(const mldsa_params *params, int which,
                           const unsigned char *seed, unsigned first,
                           int32_t *out);

/* The attempt limit of the signing loop, for the tests of a false return:
 * n attempts (1 to 813), 0 = MAX_SIGN_ATTEMPTS (814, FIPS 204 appendix C) */
void mldsa_max_sign_attempts_for_test(unsigned n);

/* Entry k of the NTT table, for test_mldsa.c's check of the table */
int32_t mldsa_zeta_for_test(unsigned k);

#endif /* PUTTY_CRYPTO_MLDSA_H */
