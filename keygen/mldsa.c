/*
 * KiTTY: generation of the composite ML-DSA keys ssh-mldsa44-ed25519 and
 * ssh-mldsa87-p384 (crypto/mldsa-composite.c).
 *
 * A composite private key is two independent private keys
 * (draft-ietf-sshm-composite-sigs-01, section 4.1):
 *
 *   ML-DSA   the 32-byte seed xi. ML-DSA.KeyGen (FIPS 204, algorithm 1)
 *            draws xi from an approved random source and derives the key
 *            pair with KeyGen_internal. random_read() is that source here,
 *            as for every other key type kittygen makes.
 *   Ed25519  a new key from eddsa_generate(), the generator kittygen uses
 *            for plain Ed25519 keys.
 *   P-384    a new key from ecdsa_generate(): d uniform in [1, n-1].
 *
 * The two halves share no randomness.
 */

#include <assert.h>

#include "ssh.h"
#include "sshkeygen.h"
#include "crypto/mldsa.h"

ssh_key *mldsa_generate(const ssh_keyalg *alg)
{
    ssh_key *trad;

    if (alg == &ssh_mldsa87_p384) {
        struct ecdsa_key *ek = snew(struct ecdsa_key);
        if (!ecdsa_generate(ek, 384)) {
            sfree(ek);
            return NULL;
        }
        trad = &ek->sshk;
    } else {
        assert(alg == &ssh_mldsa44_ed25519);
        struct eddsa_key *ek = snew(struct eddsa_key);
        if (!eddsa_generate(ek, 255)) {
            sfree(ek);
            return NULL;
        }
        trad = &ek->sshk;
    }

    unsigned char xi[MLDSA_SEED_LEN];
    random_read(xi, sizeof(xi));
    ssh_key *key = mldsa_composite_from_parts(alg, xi, trad);
    smemclr(xi, sizeof(xi));
    return key;
}
