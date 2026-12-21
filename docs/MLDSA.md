# ML-DSA in KiTTY++

For auditors. This page maps NIST FIPS 204 (ML-DSA, August 2024) to the
code in `crypto/mldsa.c` and lists the tests that prove each part. KiTTY++
needs ML-DSA as one half of the composite SSH signatures
`ssh-mldsa44-ed25519` and `ssh-mldsa87-p384`
([draft-ietf-sshm-composite-sigs](https://datatracker.ietf.org/doc/draft-ietf-sshm-composite-sigs/)).
The code is KiTTY++'s own, written from the text of FIPS 204. Two
constant-time formulas come from the
[CRYSTALS-Dilithium reference implementation](https://github.com/pq-crystals/dilithium)
(public domain under CC0): the rounding of `reduce32()` and the
fixed-point division of `decompose()`. Upstream PuTTY 0.85 has no
ML-DSA.

## Scope

- Parameter sets ML-DSA-44, ML-DSA-65 and ML-DSA-87 (FIPS 204, section 4,
  table 1). SSH uses 44 and 87. 65 is built for the NIST tests.
- Key generation from a 32-byte seed only (`ML-DSA.KeyGen_internal`). The
  composite SSH keys store the seed as the private key (draft, section
  4.1). The caller draws the seed from the random number generator.
- Pure ML-DSA with a context string (`ML-DSA.Sign`, `ML-DSA.Verify`). The
  SSH composite passes its label as the context. HashML-DSA (section 5.4)
  and an external mu are not implemented: SSH uses neither.
- Signing is hedged by default (FIPS 204, section 3.4): 32 random bytes
  `rnd` per signature. The deterministic variant (`rnd` all zero) is
  reachable for the tests only.

## Map from FIPS 204 to the code

| FIPS 204 | Function in `crypto/mldsa.c` |
|---|---|
| Algorithm 2, ML-DSA.Sign | `mldsa_sign()`, `mldsa_sign_rnd()`, `format_mprime()` |
| Algorithm 3, ML-DSA.Verify | `mldsa_verify()`, `format_mprime()` |
| Algorithm 6, ML-DSA.KeyGen_internal | `mldsa_keygen_internal()` |
| Algorithm 7, ML-DSA.Sign_internal | `mldsa_sign_internal()` |
| Algorithm 8, ML-DSA.Verify_internal | `mldsa_verify_internal()` |
| Algorithms 9 to 13, conversions | inside `pack_bits()`, `unpack_bits()` (least significant bit first) |
| Algorithm 14, CoeffFromThreeBytes | `rej_ntt_poly()` |
| Algorithm 15, CoeffFromHalfByte | `rej_bounded_poly()` |
| Algorithms 16 to 19, SimpleBitPack, BitPack, SimpleBitUnpack, BitUnpack | `pack_bits()`, `unpack_bits()`, `bitpack()`, `bitunpack()` |
| Algorithm 20, HintBitPack | end of `mldsa_sign_internal()` |
| Algorithm 21, HintBitUnpack | `mldsa_verify_internal()` |
| Algorithms 22, 23, pkEncode, pkDecode | `mldsa_keygen_internal()`, `mldsa_verify_internal()` |
| Algorithms 24, 25, skEncode, skDecode | `mldsa_keygen_internal()`, `mldsa_sign_internal()` |
| Algorithms 26, 27, sigEncode, sigDecode | `mldsa_sign_internal()`, `mldsa_verify_internal()` |
| Algorithm 28, w1Encode | `w1_encode_poly()` |
| Algorithm 29, SampleInBall | `sample_in_ball()` |
| Algorithm 30, RejNTTPoly | `rej_ntt_poly()` |
| Algorithm 31, RejBoundedPoly | `rej_bounded_poly()` |
| Algorithm 32, ExpandA | `expand_a()` |
| Algorithm 33, ExpandS | `mldsa_keygen_internal()` (two loops over `rej_bounded_poly()`) |
| Algorithm 34, ExpandMask | `expand_mask()` |
| Algorithm 35, Power2Round | `power2round()` |
| Algorithm 36, Decompose | `decompose()` |
| Algorithms 37, 38, HighBits, LowBits | `highbits()`, `lowbits()` |
| Algorithm 39, MakeHint | inside `mldsa_sign_internal()`: the hint is 1 where HighBits(r + ct0) differs from HighBits(r) |
| Algorithm 40, UseHint | `use_hint()` |
| Algorithms 41, 42, NTT, NTT^-1 | `ntt()`, `invntt()` |
| Section 2.5, multiplication in the NTT domain | `pointwise_mont()` |
| Section 3.7, H and G | SHAKE256 and SHAKE128 of `crypto/sha3.c` |
| Appendix C, loop bounds | `MAX_SIGN_ATTEMPTS` = 814. False return: `crypto/mldsa-composite.c` signs again with a new random value |

## Arithmetic

Coefficients are `int32_t`. Products go through Montgomery reduction with
R = 2^32 (`mont_reduce()`): the NTT table holds zeta^brv8(k) * 2^32 mod q,
so a butterfly gives the plain product. `invntt()` ends with a
multiplication by 2^64 / 256 mod q, which removes the 2^-32 of
`pointwise_mont()`: a product formed in the NTT domain comes out as the
plain product. No step divides. Each function states the input and output
range it relies on.

## Side channels

| Part | Running time depends on |
|---|---|
| NTT, reductions, packing, norm checks, hint, Decompose | nothing secret: no branch, table index or division on secret values |
| ExpandA, ExpandS, SampleInBall | nothing, except with a probability below 2^-256 for each parameter set (ExpandS of ML-DSA-65: first block of 1024 half-bytes): more candidates drawn than needed, the accepted ones moved to the front by a constant-time sort (`crypto/ctsort.c`). Too few accepted: one more block of fixed size, repeated until enough are accepted. The time reveals the number of blocks only. The method of PuTTY's development line. Was: one branch per rejected candidate, as in FIPS 204 |
| The signing loop | how many attempts a signature needs. A rejected attempt reveals nothing about the key (FIPS 204, section 3.4) |
| Verification | public values only |

Secret buffers are cleared with `smemclr()` before they are freed: the
work area of every operation, the seeds, mu, rho'' and rnd.

The table above comes from code review. `test/testsc.c` (run under
DynamoRIO) checks two parts on the instruction and memory trace: the
secret arithmetic of one signing attempt (`mldsa_sign_ops`) and the three
sampling steps (`mldsa_expand_a`, `mldsa_expand_s_eta2`,
`mldsa44_sample_in_ball`, `mldsa87_sample_in_ball`).

## Tests

| Test | What it proves |
|---|---|
| `test/cryptsuite.py`, `testMLDSA` (gate row `cryptsuite`) | the NIST ACVP vectors from `test/mldsa-acvp-subset.json`: all 75 keyGen tests, 24 sigGen tests (deterministic and hedged, internal and external interface), 15 sigVer tests (valid, changed message, changed commitment, changed z, changed hint). With `MLDSA_ACVP_DIR` set (the gate row sets it): all 345 pure ML-DSA tests of the full NIST files |
| `test/test_mldsa.c` (gate row `unit`) | every NTT table entry against 1753^brv8(k) * 2^32 mod q. `decompose()` against the definition of FIPS 204 for all 8380417 values and both gamma2. One NIST keyGen answer per parameter set. Sign and verify round trips with a changed message, context, public key, signature byte and length, a 255-byte and a 256-byte context |

The vectors come from
[NIST's ACVP-Server](https://github.com/usnistgov/ACVP-Server),
`gen-val/json-files/ML-DSA-{keyGen,sigGen,sigVer}-FIPS204`. The `commit`
field of `test/mldsa-acvp-subset.json` holds the revision.

## The composite SSH signatures

`crypto/mldsa-composite.c` builds the two SSH key types of
draft-ietf-sshm-composite-sigs-01 on top of ML-DSA:

| Key type | ML-DSA half | Classical half | Label (ML-DSA context) |
|---|---|---|---|
| `ssh-mldsa44-ed25519` | ML-DSA-44 | Ed25519 (RFC 8032) | `COMPSIG-MLDSA44-Ed25519-SHA512` |
| `ssh-mldsa87-p384` | ML-DSA-87 | ECDSA P-384 with SHA-384 | `COMPSIG-MLDSA87-ECDSA-P384-SHA512` |
| `ssh-mldsa44-ed25519@openssh.com` | as `ssh-mldsa44-ed25519` | | the name of OpenSSH 10.4 and 10.5 |

Both halves sign M' = `CompositeAlgorithmSignatures2025` || Label ||
0x00 || SHA-512(M). The byte 0x00 is the length of the composite context,
which SSH leaves empty. ML-DSA gets the Label as its own context string.
A signature verifies only if both halves verify. The classical halves are
PuTTY's own Ed25519 and ECDSA code. Loading a private key derives both
halves from their seeds again and refuses the key if the result differs
from the stored public key.

The SHA-384 of the ECDSA half comes from
draft-ietf-lamps-pq-composite-sigs-19, section 7 ("ecdsa-with-SHA384"),
which the SSH draft cites.

Key generation (`keygen/mldsa.c`, kittygen and kittygen-cli) draws the
32-byte ML-DSA seed from `random_read()`, as ML-DSA.KeyGen (FIPS 204,
algorithm 1) draws it. It derives the ML-DSA key pair with
`mldsa_keygen_internal()`. The classical half is a new key from PuTTY's
own generators: `eddsa_generate()` for Ed25519, `ecdsa_generate()` for
P-384 (d uniform in [1, n-1]). The two halves share no randomness.
`mldsa_composite_from_parts()` in `crypto/mldsa-composite.c` joins them.

| Test | What it proves |
|---|---|
| `test/cryptsuite.py`, `testMLDSAComposite` (gate row `cryptsuite`) | the draft's example keys (its appendix): loading the private key from the seeds gives the draft's public key, byte for byte. The composite signatures of draft-ietf-lamps-pq-composite-sigs-19, appendix E (another implementation) verify. A changed byte in either half, a half taken from another message, a wrong length, a trailing byte and another key type name fail. The `@openssh.com` name signs and verifies with the same key |
| `test/cryptsuite.py`, `testMLDSACompositeGenerate` (gate row `cryptsuite`) | a generated key of each type has the draft's sizes (section 4.1). Loaded again from its own private blob it gives the same public key: the load derives both halves from the seeds. It signs. The reloaded key verifies (both ways). A changed message fails. A second key shares no half with the first. A .ppk round trip keeps both blobs |
| Cross-check with OpenSSH 10.6p2 (KiTTY++'s release tests) | a key made by `ssh-keygen -t mldsa44-ed25519` loads and gives the same public key. A signature of `ssh-keygen -Y sign` verifies. KiTTY++'s signature passes `ssh-keygen -Y verify`. Both refuse a changed message. A key `kittygen-cli -t mldsa44-ed25519` generates: `ssh-keygen` reads its OpenSSH export as the same key, signs with it, verifies KiTTY++'s signature. An OpenSSH 10.6p2 server accepts it for login (interop leg L). ssh-mldsa87-p384: OpenSSH 10.6p2 (the current release) has no such key. The same checks run against OpenSSH's development version (openssh-portable master), including logins by file and through kageant |

## Key files

| Format | Layout |
|---|---|
| OpenSSH private key and public line | as OpenSSH 10.6 writes them: the key type `ssh-mldsa44-ed25519`, composite public key and composite private key (draft section 4.1.4). kittygen reads and writes this format |
| .ppk (version 3, Argon2id and MAC unchanged) | first line `PuTTY-User-Key-File-3: ssh-mldsa44-ed25519-v1@kapper.net` (or `ssh-mldsa87-p384-v1@kapper.net`). The public lines hold the standard public key blob. The private lines hold `string composite_private_key`. The MAC covers the key type line |
| .ppk with a certificate (since 0.85.1.24) | first line `PuTTY-User-Key-File-3: ssh-mldsa44-ed25519-cert-v1@kapper.net` (or `ssh-mldsa87-p384-cert-v1@kapper.net`). The public lines hold the certificate. The private lines hold `string composite_private_key`, as OpenSSH writes the private part of a certified ML-DSA key |
| Certificates | OpenSSH 10.6's names `ssh-mldsa44-ed25519-cert` and `ssh-mldsa87-p384-cert` (no `-v01@openssh.com`). The key field is the composite public key as one string, as in the plain key. Checked against certificates of OpenSSH 10.6p2 and its development version, both ways. OpenSSH 10.4/10.5's `ssh-mldsa44-ed25519-cert-v01@openssh.com` (same layout): host certificates and CA keys, checked against OpenSSH 10.5p1 both ways |

No PuTTY release has a .ppk layout for these keys. The `-v1@kapper.net`
name states whose layout the file has and its version. PuTTY refuses such
a file at its first line. PuTTY's development line writes the plain name
`ssh-mldsa44-ed25519` or `ssh-mldsa87-p384`, private lines
`string(ML-DSA seed) || string(Ed25519 or ECDSA private part)`: KiTTY++
reads that layout (since 0.85.1.25) and writes its own until a PuTTY
release writes the plain name. Certificates under the plain name: refused.
The OpenSSH format is the interoperable export.

## References

- [FIPS 204: Module-Lattice-Based Digital Signature Standard](https://csrc.nist.gov/pubs/fips/204/final)
- [draft-ietf-sshm-composite-sigs: Post-Quantum Composite Signatures in SSH](https://datatracker.ietf.org/doc/draft-ietf-sshm-composite-sigs/)
- [NIST ACVP-Server test vectors](https://github.com/usnistgov/ACVP-Server)
- [draft-ietf-lamps-pq-composite-sigs: Composite ML-DSA for use in X.509 Public Key Infrastructure](https://datatracker.ietf.org/doc/draft-ietf-lamps-pq-composite-sigs/)
