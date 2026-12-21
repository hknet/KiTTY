/*
 * The composite SSH signature algorithms of
 * draft-ietf-sshm-composite-sigs-01:
 *
 *   ssh-mldsa44-ed25519  ML-DSA-44 (FIPS 204) and Ed25519 (RFC 8032)
 *   ssh-mldsa87-p384     ML-DSA-87 and ECDSA on P-384 with SHA-384
 *
 * plus ssh-mldsa44-ed25519@openssh.com, the name OpenSSH 10.4 and 10.5
 * used for the same key and signature format.
 *
 * Both halves sign the same message representative (draft, section
 * 4.2.2):
 *
 *   M' = "CompositeAlgorithmSignatures2025" || Label || len(ctx) || ctx
 *        || SHA512(M)
 *
 * with ctx empty in SSH (section 4.2.1), so len(ctx) is the single byte
 * 0. ML-DSA gets the Label as its own context string as well
 * (ML-DSA.Sign(sk, M', ctx = Label), sections 4.2.2.1 and 4.2.2.2): the
 * two contexts are different things. The ECDSA half hashes M' with
 * SHA-384 (draft-ietf-lamps-pq-composite-sigs-19, section 7:
 * "ecdsa-with-SHA384").
 *
 * A composite signature is valid only if both halves verify (section
 * 4.2.2.4). The halves are computed by crypto/mldsa.c and by PuTTY's own
 * Ed25519 and ECDSA key code (crypto/ecc-ssh.c), which this file drives
 * through the ssh_key interface.
 *
 * Encodings (draft section 4.1):
 *   public  44: byte[1312] mldsa_pk || byte[32] ed25519_pk
 *           87: byte[2592] mldsa_pk || string Q (uncompressed point)
 *   private 44: byte[32] mldsa_seed || byte[32] ed25519_seed
 *           87: byte[32] mldsa_seed || mpint d
 *   signature 44: byte[2420] mldsa_sig || byte[64] ed25519_sig
 *             87: byte[4627] mldsa_sig || mpint r || mpint s
 * Lengths are checked exactly. Trailing bytes are an error.
 *
 * docs/MLDSA.md describes the tests.
 */

#include <assert.h>
#include <string.h>

#include "putty.h"
#include "ssh.h"
#include "mpint.h"
#include "mldsa.h"

struct composite_extra {
    const mldsa_params *(*params)(void);
    const ssh_keyalg *trad;          /* ssh_ecdsa_ed25519 or nistp384 */
    bool ecdsa;                      /* the second half is ECDSA */
    const char *label;               /* draft section 4.2.2.1 / 4.2.2.2 */
    const char *desc;
};

static const mldsa_params *params_44(void) { return &mldsa_params_44; }
static const mldsa_params *params_87(void) { return &mldsa_params_87; }

static const struct composite_extra extra_44 = {
    params_44, &ssh_ecdsa_ed25519, false,
    "COMPSIG-MLDSA44-Ed25519-SHA512", "ML-DSA-44 + Ed25519",
};
static const struct composite_extra extra_87 = {
    params_87, &ssh_ecdsa_nistp384, true,
    "COMPSIG-MLDSA87-ECDSA-P384-SHA512", "ML-DSA-87 + ECDSA P-384",
};

#define COMPOSITE_PREFIX "CompositeAlgorithmSignatures2025"

struct composite_key {
    strbuf *mldsa_pk;        /* raw ML-DSA public key */
    strbuf *mldsa_sk;        /* expanded ML-DSA private key, or NULL */
    unsigned char mldsa_seed[MLDSA_SEED_LEN];
    ssh_key *trad;           /* the Ed25519 or ECDSA half */
    ssh_key sshk;
};

static const struct composite_extra *extra_of(const ssh_keyalg *alg)
{
    return (const struct composite_extra *)alg->extra;
}

static void composite_freekey(ssh_key *key)
{
    struct composite_key *ck = container_of(key, struct composite_key, sshk);
    if (ck->mldsa_pk)
        strbuf_free(ck->mldsa_pk);
    if (ck->mldsa_sk)
        strbuf_free(ck->mldsa_sk);
    if (ck->trad)
        ssh_key_free(ck->trad);
    smemclr(ck, sizeof(*ck));
    sfree(ck);
}

/*
 * The public key of the second half as PuTTY's own key type wants it:
 * for Ed25519 string("ssh-ed25519") || string(pk), for ECDSA
 * string("ecdsa-sha2-nistp384") || string("nistp384") || string(Q).
 */
static ssh_key *trad_from_public(const struct composite_extra *x, ptrlen pk)
{
    strbuf *blob = strbuf_new();
    put_stringz(blob, x->trad->ssh_id);
    if (x->ecdsa)
        put_stringz(blob, "nistp384");
    put_stringpl(blob, pk);
    ssh_key *k = ssh_key_new_pub(x->trad, ptrlen_from_strbuf(blob));
    strbuf_free(blob);
    return k;
}

/* The raw public key of the second half: the 32 Ed25519 bytes, or Q */
static void trad_raw_public(const struct composite_extra *x, ssh_key *trad,
                            BinarySink *bs)
{
    strbuf *blob = strbuf_new();
    ssh_key_public_blob(trad, BinarySink_UPCAST(blob));
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(blob));
    get_string(src);                 /* key type */
    if (x->ecdsa)
        get_string(src);             /* curve name */
    put_datapl(bs, get_string(src));
    strbuf_free(blob);
}

/* new_pub: string key type || string composite_public_key */
static struct composite_key *composite_parse_public(
    const ssh_keyalg *alg, ptrlen cpk)
{
    const struct composite_extra *x = extra_of(alg);
    const mldsa_params *p = x->params();
    size_t mlen = mldsa_pk_len(p);
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, cpk);

    ptrlen mpk = get_data(src, mlen);
    ptrlen tpk;
    if (x->ecdsa)
        tpk = get_string(src);       /* string Q */
    else
        tpk = get_data(src, 32);     /* byte[32] ed25519_pk */
    if (get_err(src) || get_avail(src))
        return NULL;

    ssh_key *trad = trad_from_public(x, tpk);
    if (!trad)
        return NULL;

    struct composite_key *ck = snew(struct composite_key);
    memset(ck, 0, sizeof(*ck));
    ck->sshk.vt = alg;
    ck->mldsa_pk = strbuf_dup(mpk);
    ck->trad = trad;
    return ck;
}

static ssh_key *composite_new_pub(const ssh_keyalg *alg, ptrlen data)
{
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, data);
    get_string(src);                 /* key type, as in the other key types */
    ptrlen cpk = get_string(src);
    if (get_err(src) || get_avail(src))
        return NULL;
    struct composite_key *ck = composite_parse_public(alg, cpk);
    return ck ? &ck->sshk : NULL;
}

/*
 * The private half from composite_private_key. Both halves are derived
 * from their seeds (ML-DSA.KeyGen_internal, the Ed25519 key from its
 * seed, the ECDSA public point d*G) and must give exactly the public key
 * already loaded: a key file whose two parts disagree is refused.
 */
static bool composite_load_private(struct composite_key *ck, ptrlen cpriv)
{
    const struct composite_extra *x = extra_of(ck->sshk.vt);
    const mldsa_params *p = x->params();
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, cpriv);

    ptrlen mseed = get_data(src, MLDSA_SEED_LEN);
    ssh_key *trad = NULL;
    if (x->ecdsa) {
        mp_int *d = get_mp_ssh2(src);
        if (!get_err(src))
            trad = ecdsa_key_from_private(x->trad, d);
        mp_free(d);
    } else {
        ptrlen eseed = get_data(src, 32);
        if (!get_err(src))
            trad = eddsa_key_from_seed(x->trad, eseed);
    }
    if (get_err(src) || get_avail(src) || !trad) {
        if (trad)
            ssh_key_free(trad);
        return false;
    }

    /* the second half must have the public key already loaded */
    strbuf *want = strbuf_new(), *got = strbuf_new();
    ssh_key_public_blob(ck->trad, BinarySink_UPCAST(want));
    ssh_key_public_blob(trad, BinarySink_UPCAST(got));
    bool same = ptrlen_eq_ptrlen(ptrlen_from_strbuf(want),
                                 ptrlen_from_strbuf(got));
    strbuf_free(want);
    strbuf_free(got);

    /* the ML-DSA half: KeyGen_internal from the seed, same public key */
    strbuf *pk = strbuf_new(), *sk = strbuf_new_nm();
    mldsa_keygen_internal(BinarySink_UPCAST(pk), BinarySink_UPCAST(sk),
                          p, mseed.ptr);
    same = same && ptrlen_eq_ptrlen(ptrlen_from_strbuf(pk),
                                    ptrlen_from_strbuf(ck->mldsa_pk));
    strbuf_free(pk);
    if (!same) {
        strbuf_free(sk);
        ssh_key_free(trad);
        return false;
    }

    ssh_key_free(ck->trad);
    ck->trad = trad;
    ck->mldsa_sk = sk;
    memcpy(ck->mldsa_seed, mseed.ptr, MLDSA_SEED_LEN);
    return true;
}

/* new_priv: pub as for new_pub, priv = string composite_private_key */
static ssh_key *composite_new_priv(const ssh_keyalg *alg, ptrlen pub,
                                   ptrlen priv)
{
    ssh_key *k = composite_new_pub(alg, pub);
    if (!k)
        return NULL;
    struct composite_key *ck = container_of(k, struct composite_key, sshk);
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, priv);
    ptrlen cpriv = get_string(src);
    /* bytes after the string are allowed: an encrypted .ppk pads the
     * private blob to the cipher block size (the other key types ignore
     * them too). composite_private_key itself is parsed exactly. */
    if (get_err(src) || !composite_load_private(ck, cpriv)) {
        composite_freekey(k);
        return NULL;
    }
    return k;
}

/*
 * new_priv_openssh: after the key type, string composite_public_key ||
 * string composite_private_key (draft section 4.1.4, the agent format,
 * which OpenSSH also uses in its private key files)
 */
static ssh_key *composite_new_priv_openssh(const ssh_keyalg *alg,
                                           BinarySource *src)
{
    ptrlen cpk = get_string(src);
    ptrlen cpriv = get_string(src);
    if (get_err(src))
        return NULL;
    struct composite_key *ck = composite_parse_public(alg, cpk);
    if (!ck)
        return NULL;
    if (!composite_load_private(ck, cpriv)) {
        composite_freekey(&ck->sshk);
        return NULL;
    }
    return &ck->sshk;
}

/*
 * KiTTY: a new key from its parts, for key generation (keygen/mldsa.c).
 * 'mseed' is the 32-byte seed xi that ML-DSA.KeyGen (FIPS 204,
 * algorithm 1) draws at random before it runs KeyGen_internal. 'trad' is
 * a freshly generated key of this algorithm's second half (Ed25519 or
 * ECDSA P-384). The function takes ownership of 'trad'. The private key
 * written later holds exactly these two parts (draft section 4.1).
 */
ssh_key *mldsa_composite_from_parts(const ssh_keyalg *alg,
                                    const unsigned char *mseed,
                                    ssh_key *trad)
{
    const struct composite_extra *x = extra_of(alg);
    assert(ssh_key_alg(trad) == x->trad);

    struct composite_key *ck = snew(struct composite_key);
    memset(ck, 0, sizeof(*ck));
    ck->sshk.vt = alg;
    ck->mldsa_pk = strbuf_new();
    ck->mldsa_sk = strbuf_new_nm();
    mldsa_keygen_internal(BinarySink_UPCAST(ck->mldsa_pk),
                          BinarySink_UPCAST(ck->mldsa_sk), x->params(),
                          mseed);
    memcpy(ck->mldsa_seed, mseed, MLDSA_SEED_LEN);
    ck->trad = trad;
    return &ck->sshk;
}

static char *composite_invalid(ssh_key *key, unsigned flags)
{
    /* everything was checked when the key was loaded */
    return NULL;
}

static void composite_public_raw(struct composite_key *ck, BinarySink *bs)
{
    const struct composite_extra *x = extra_of(ck->sshk.vt);
    put_datapl(bs, ptrlen_from_strbuf(ck->mldsa_pk));
    if (x->ecdsa) {
        strbuf *q = strbuf_new();
        trad_raw_public(x, ck->trad, BinarySink_UPCAST(q));
        put_stringsb(bs, q);         /* string Q */
    } else {
        trad_raw_public(x, ck->trad, bs);
    }
}

static void composite_private_raw(struct composite_key *ck, BinarySink *bs)
{
    const struct composite_extra *x = extra_of(ck->sshk.vt);
    assert(ck->mldsa_sk);
    put_data(bs, ck->mldsa_seed, MLDSA_SEED_LEN);
    /* the second half's own private blob: Ed25519 gives string(seed),
     * ECDSA gives mpint d */
    strbuf *tp = strbuf_new_nm();
    ssh_key_private_blob(ck->trad, BinarySink_UPCAST(tp));
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(tp));
    if (x->ecdsa)
        put_datapl(bs, ptrlen_from_strbuf(tp));      /* mpint d */
    else
        put_datapl(bs, get_string(src));             /* byte[32] seed */
    strbuf_free(tp);
}

static void composite_public_blob(ssh_key *key, BinarySink *bs)
{
    struct composite_key *ck = container_of(key, struct composite_key, sshk);
    put_stringz(bs, ck->sshk.vt->ssh_id);
    strbuf *c = strbuf_new();
    composite_public_raw(ck, BinarySink_UPCAST(c));
    put_stringsb(bs, c);
}

static void composite_private_blob(ssh_key *key, BinarySink *bs)
{
    struct composite_key *ck = container_of(key, struct composite_key, sshk);
    strbuf *c = strbuf_new_nm();
    composite_private_raw(ck, BinarySink_UPCAST(c));
    put_stringsb(bs, c);
}

static void composite_openssh_blob(ssh_key *key, BinarySink *bs)
{
    struct composite_key *ck = container_of(key, struct composite_key, sshk);
    strbuf *c = strbuf_new();
    composite_public_raw(ck, BinarySink_UPCAST(c));
    put_stringsb(bs, c);
    c = strbuf_new_nm();
    composite_private_raw(ck, BinarySink_UPCAST(c));
    put_stringsb(bs, c);
}

static bool composite_has_private(ssh_key *key)
{
    struct composite_key *ck = container_of(key, struct composite_key, sshk);
    return ck->mldsa_sk != NULL;
}

/* The host key cache string: the composite public key in hex */
static char *composite_cache_str(ssh_key *key)
{
    struct composite_key *ck = container_of(key, struct composite_key, sshk);
    strbuf *c = strbuf_new();
    composite_public_raw(ck, BinarySink_UPCAST(c));
    strbuf *hex = strbuf_new();
    put_datapl(hex, PTRLEN_LITERAL("0x"));
    for (size_t i = 0; i < c->len; i++)
        put_fmt(hex, "%02x", c->u[i]);
    strbuf_free(c);
    return strbuf_to_str(hex);
}

static key_components *composite_components(ssh_key *key)
{
    struct composite_key *ck = container_of(key, struct composite_key, sshk);
    const struct composite_extra *x = extra_of(ck->sshk.vt);
    key_components *kc = key_components_new();
    key_components_add_text(kc, "key_type", x->desc);
    key_components_add_binary(kc, "public_mldsa",
                              ptrlen_from_strbuf(ck->mldsa_pk));
    strbuf *t = strbuf_new();
    trad_raw_public(x, ck->trad, BinarySink_UPCAST(t));
    key_components_add_binary(kc, x->ecdsa ? "public_ecdsa_q" :
                              "public_ed25519", ptrlen_from_strbuf(t));
    strbuf_free(t);
    if (ck->mldsa_sk) {
        key_components_add_binary(kc, "private_mldsa_seed",
                                  make_ptrlen(ck->mldsa_seed,
                                              MLDSA_SEED_LEN));
    }
    return kc;
}

/* M' (draft section 4.2.2) for the message M, with ctx empty */
static strbuf *composite_mprime(const struct composite_extra *x, ptrlen m)
{
    unsigned char h[64];
    hash_simple(&ssh_sha512, m, h);
    strbuf *mp = strbuf_new();
    put_datapl(mp, PTRLEN_LITERAL(COMPOSITE_PREFIX));
    put_datapl(mp, ptrlen_from_asciz(x->label));
    put_byte(mp, 0);                 /* len(ctx): ctx is empty in SSH */
    put_data(mp, h, 64);
    smemclr(h, sizeof(h));
    return mp;
}

static void composite_sign(ssh_key *key, ptrlen data, unsigned flags,
                           BinarySink *bs)
{
    struct composite_key *ck = container_of(key, struct composite_key, sshk);
    const struct composite_extra *x = extra_of(ck->sshk.vt);
    assert(ck->mldsa_sk);

    strbuf *mp = composite_mprime(x, data);
    strbuf *sig = strbuf_new();

    /* mldsa_sig = ML-DSA.Sign(mldsa_sk, M', ctx = Label), hedged. False
     * after 814 attempts (FIPS 204 appendix C, at most 2^-256): again,
     * with a new random value. Was: assert, the program ended. */
    while (!mldsa_sign(BinarySink_UPCAST(sig), x->params(),
                       ptrlen_from_strbuf(ck->mldsa_sk),
                       ptrlen_from_strbuf(mp),
                       ptrlen_from_asciz(x->label)))
        strbuf_clear(sig);

    /* the second half over M': PuTTY's signature is string(type) ||
     * string(raw), the composite takes the raw part (Ed25519: 64 bytes,
     * ECDSA: mpint r || mpint s) */
    strbuf *ts = strbuf_new();
    ssh_key_sign(ck->trad, ptrlen_from_strbuf(mp), 0,
                 BinarySink_UPCAST(ts));
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(ts));
    get_string(src);
    put_datapl(sig, get_string(src));
    strbuf_free(ts);
    strbuf_free(mp);

    put_stringz(bs, ck->sshk.vt->ssh_id);
    put_stringsb(bs, sig);
}

static bool composite_verify(ssh_key *key, ptrlen sig, ptrlen data)
{
    struct composite_key *ck = container_of(key, struct composite_key, sshk);
    const struct composite_extra *x = extra_of(ck->sshk.vt);
    const mldsa_params *p = x->params();

    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, sig);
    ptrlen name = get_string(src);
    ptrlen csig = get_string(src);
    if (get_err(src) || get_avail(src) ||
        !ptrlen_eq_string(name, ck->sshk.vt->ssh_id))
        return false;

    BinarySource cs[1];
    BinarySource_BARE_INIT_PL(cs, csig);
    ptrlen msig = get_data(cs, mldsa_sig_len(p));
    ptrlen tsig;
    if (x->ecdsa) {
        /* mpint r || mpint s: parsed to check the layout, then handed
         * on as they are */
        size_t start = cs->pos;
        get_string(cs);
        get_string(cs);
        tsig = make_ptrlen((const char *)csig.ptr + start, cs->pos - start);
    } else {
        tsig = get_data(cs, 64);
    }
    if (get_err(cs) || get_avail(cs))
        return false;

    strbuf *mp = composite_mprime(x, data);

    /* ML-DSA-xx.Verify(mldsa_pk, M', mldsa_sig, ctx = Label) */
    bool ok_m = mldsa_verify(p, ptrlen_from_strbuf(ck->mldsa_pk),
                             ptrlen_from_strbuf(mp),
                             ptrlen_from_asciz(x->label), msig);

    /* the second half, as PuTTY's own key type verifies it */
    strbuf *ts = strbuf_new();
    put_stringz(ts, x->trad->ssh_id);
    put_stringpl(ts, tsig);
    bool ok_t = ssh_key_verify(ck->trad, ptrlen_from_strbuf(ts),
                               ptrlen_from_strbuf(mp));
    strbuf_free(ts);
    strbuf_free(mp);

    /* both MUST verify (section 4.2.2.4) */
    return ok_m && ok_t;
}

static int composite_pubkey_bits(const ssh_keyalg *self, ptrlen blob)
{
    /* The size shown with the key fingerprint, in bits: the ML-DSA public
     * key (1312 bytes for ML-DSA-44, 2592 for ML-DSA-87) plus the size the
     * classical part shows on its own (255 for Ed25519, 384 for ECDSA
     * P-384). This gives 10751 and 21120.
     *
     * The ML-DSA part follows OpenSSL 3.5: EVP_PKEY_get_bits() of an ML-DSA
     * key is its public key length times 8.
     *
     * ssh-keygen -l prints 512 for ssh-mldsa44-ed25519. OpenSSH 10.6 sets
     * that value in its key type table as the size of the private key: the
     * two 32-byte seeds. It is the same for every key of the type. For a
     * host key it describes a key the client never sees. It also does not
     * grow with the parameter set. The public key size here matches the
     * key the client holds.
     *
     * Neither number is the security strength: ML-DSA-44 is NIST category
     * 2, ML-DSA-87 is category 5. */
    const struct composite_extra *x = extra_of(self);
    return (int)(mldsa_pk_len(x->params()) * 8) + (x->ecdsa ? 384 : 255);
}

static char *composite_alg_desc(const ssh_keyalg *self)
{
    return dupstr(extra_of(self)->desc);
}

#define COMPOSITE_VTABLE(name, id, xtra)                        \
    const ssh_keyalg name = {                                   \
        .new_pub = composite_new_pub,                           \
        .new_priv = composite_new_priv,                         \
        .new_priv_openssh = composite_new_priv_openssh,         \
        .freekey = composite_freekey,                           \
        .invalid = composite_invalid,                           \
        .sign = composite_sign,                                 \
        .verify = composite_verify,                             \
        .public_blob = composite_public_blob,                   \
        .private_blob = composite_private_blob,                 \
        .openssh_blob = composite_openssh_blob,                 \
        .has_private = composite_has_private,                   \
        .cache_str = composite_cache_str,                       \
        .components = composite_components,                     \
        .base_key = nullkey_base_key,                           \
        .pubkey_bits = composite_pubkey_bits,                   \
        .supported_flags = nullkey_supported_flags,             \
        .alternate_ssh_id = nullkey_alternate_ssh_id,           \
        .alg_desc = composite_alg_desc,                         \
        .variable_size = nullkey_variable_size_no,              \
        .ssh_id = id,                                           \
        .cache_id = id,                                         \
        .extra = &xtra,                                         \
    }

COMPOSITE_VTABLE(ssh_mldsa44_ed25519, "ssh-mldsa44-ed25519", extra_44);
COMPOSITE_VTABLE(ssh_mldsa87_p384, "ssh-mldsa87-p384", extra_87);
/* OpenSSH 10.4 and 10.5: the same key and signature under another name */
COMPOSITE_VTABLE(ssh_mldsa44_ed25519_openssh,
                 "ssh-mldsa44-ed25519@openssh.com", extra_44);
