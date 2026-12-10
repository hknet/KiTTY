/*
 * sk-keys.c - KiTTY: FIDO security keys in SSH (OpenSSH's
 * sk-ssh-ed25519@openssh.com, sk-ecdsa-sha2-nistp256@openssh.com and
 * sk-ecdsa-sha2-nistp384@openssh.com, PROTOCOL.u2f).
 *
 * Such a key is an ordinary Ed25519, NIST p256 or p384 public key plus an
 * application string ("ssh:"); the "private key" holds no secret, only
 * the flags and the key handle the device needs to find its own secret.
 * The device signs
 *
 *     SHA256(application) || flags || counter || SHA256(message)
 *
 * which is exactly a WebAuthn authenticatorData of 37 bytes followed by a
 * client-data hash, when the client data handed to the authenticator is
 * the message itself. Each key here wraps the plain key of its curve for
 * the public half and for verification; signing goes to the provider the
 * program holding the key has set (kageant: webauthn.dll). Without one,
 * signing fails with a reason (sk_sign_error).
 */

#include <string.h>

#include "ssh.h"
#include "putty.h"

/* One FIDO key type: everything that differs between them. A new type is
 * one more of these and one more ssh_keyalg below. */
struct sk_extra {
    const ssh_keyalg *base;     /* the plain key type of the same curve */
    bool ecdsa;
    const char *desc;
    int cose_alg;               /* requested from the device: -8 EdDSA, -7 ES256,
                                 * -35 ES384 (COSE, RFC 9053) */
    int cose_crv;               /* its public key's curve: 6 Ed25519,
                                 * 1 P-256, 2 P-384 */
    size_t coord_len;           /* bytes per coordinate of that key */
    const char *curve;          /* ECDSA: the curve name in the key blob */
    int bits;
};

typedef struct sk_key {
    ssh_key *base;              /* the public key as its plain type */
    strbuf *application;
    unsigned char flags;
    strbuf *key_handle;         /* NULL on a public-only key */
    strbuf *reserved;
    ssh_key sshk;
} sk_key;

sk_assert_fn sk_assert_provider = NULL;

static char *sk_last_error = NULL;

const char *sk_sign_error(void)
{
    return sk_last_error ? sk_last_error : "";
}

static void sk_set_error(const char *text)
{
    sfree(sk_last_error);
    sk_last_error = text ? dupstr(text) : NULL;
}

static ssh_key *sk_new_pub(const ssh_keyalg *alg, ptrlen data);

/* Every FIDO type shares this file's functions, so the constructor
 * separates them from every other key type. */
bool ssh_keyalg_is_sk(const ssh_keyalg *alg)
{
    return alg && alg->new_pub == sk_new_pub;
}

/* A FIDO type, or a certificate of one (agent and signing decisions treat
 * both alike: the device signs). */
bool ssh_keyalg_is_sk_based(const ssh_keyalg *alg)
{
    return ssh_keyalg_is_sk(alg) ||
        (alg && alg->is_certificate && ssh_keyalg_is_sk(alg->base_alg));
}

static const struct sk_extra *sk_extra_of(const ssh_keyalg *alg)
{
    return (const struct sk_extra *)alg->extra;
}

int ssh_sk_cose_alg(const ssh_keyalg *alg)
{
    return ssh_keyalg_is_sk(alg) ? sk_extra_of(alg)->cose_alg : 0;
}

/* The plain key type a security key type signs with (Ed25519, P-256,
 * P-384), or NULL. */
const ssh_keyalg *ssh_sk_base_alg(const ssh_keyalg *alg)
{
    return ssh_keyalg_is_sk(alg) ? sk_extra_of(alg)->base : NULL;
}

/*
 * Read the public half that follows the type string: the curve's own
 * fields (ed25519: the point; ecdsa: the curve name and the point), then
 * the application. Returns a key with no handle, or NULL.
 */
static sk_key *sk_read_public(const ssh_keyalg *alg, BinarySource *src)
{
    const struct sk_extra *extra = sk_extra_of(alg);
    strbuf *baseblob = strbuf_new();

    put_stringz(baseblob, extra->base->ssh_id);
    if (extra->ecdsa) {
        ptrlen curve = get_string(src);
        ptrlen point = get_string(src);
        put_stringpl(baseblob, curve);
        put_stringpl(baseblob, point);
    } else {
        ptrlen point = get_string(src);
        put_stringpl(baseblob, point);
    }
    ptrlen application = get_string(src);
    if (get_err(src)) {
        strbuf_free(baseblob);
        return NULL;
    }

    ssh_key *base = ssh_key_new_pub(extra->base,
                                    ptrlen_from_strbuf(baseblob));
    strbuf_free(baseblob);
    if (!base)
        return NULL;

    sk_key *sk = snew(sk_key);
    sk->sshk.vt = alg;
    sk->base = base;
    sk->application = strbuf_dup(application);
    sk->flags = 0;
    sk->key_handle = NULL;
    sk->reserved = NULL;
    return sk;
}

static void sk_freekey(ssh_key *key)
{
    sk_key *sk = container_of(key, sk_key, sshk);
    if (sk->base)
        ssh_key_free(sk->base);
    strbuf_free(sk->application);
    if (sk->key_handle)
        strbuf_free(sk->key_handle);
    if (sk->reserved)
        strbuf_free(sk->reserved);
    sfree(sk);
}

/* A private security key (key file, agent add) only for an SSH application
 * ("ssh:" prefix, as OpenSSH requires): another application string makes
 * the device sign a web site's WebAuthn assertion. */
static bool sk_application_ok(sk_key *sk)
{
    return ptrlen_startswith(ptrlen_from_strbuf(sk->application),
                             PTRLEN_LITERAL("ssh:"), NULL);
}

static ssh_key *sk_new_pub(const ssh_keyalg *alg, ptrlen data)
{
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, data);
    if (!ptrlen_eq_string(get_string(src), alg->ssh_id))
        return NULL;
    sk_key *sk = sk_read_public(alg, src);
    if (!sk)
        return NULL;
    if (get_avail(src)) {
        sk_freekey(&sk->sshk);
        return NULL;
    }
    return &sk->sshk;
}

/* The PPK form (KiTTY's, PuTTY has none): the public blob as for every
 * key, the private blob holds what OpenSSH's private form adds after the
 * application - flags, key handle, reserved. No secret in either. */
static ssh_key *sk_new_priv(const ssh_keyalg *alg, ptrlen pub, ptrlen priv)
{
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, pub);
    if (!ptrlen_eq_string(get_string(src), alg->ssh_id))
        return NULL;
    sk_key *sk = sk_read_public(alg, src);
    if (!sk)
        return NULL;
    if (get_avail(src) || !sk_application_ok(sk)) {
        sk_freekey(&sk->sshk);
        return NULL;
    }
    BinarySource_BARE_INIT_PL(src, priv);
    unsigned char flags = get_byte(src);
    ptrlen handle = get_string(src);
    ptrlen reserved = get_string(src);
    /* trailing bytes allowed: an encrypted PPK pads this to the cipher's
     * block size */
    if (get_err(src) || handle.len == 0) {
        sk_freekey(&sk->sshk);
        return NULL;
    }
    sk->flags = flags;
    sk->key_handle = strbuf_dup(handle);
    sk->reserved = strbuf_dup(reserved);
    return &sk->sshk;
}

/* OpenSSH's private form, after the type string: the public fields, the
 * application, flags, key handle, reserved (PROTOCOL.u2f). This is also
 * the body of an agent ADD_IDENTITY. */
static ssh_key *sk_new_priv_openssh(const ssh_keyalg *alg, BinarySource *src)
{
    sk_key *sk = sk_read_public(alg, src);
    if (!sk)
        return NULL;
    unsigned char flags = get_byte(src);
    ptrlen handle = get_string(src);
    ptrlen reserved = get_string(src);
    if (get_err(src) || handle.len == 0 || !sk_application_ok(sk)) {
        sk_freekey(&sk->sshk);
        return NULL;
    }
    sk->flags = flags;
    sk->key_handle = strbuf_dup(handle);
    sk->reserved = strbuf_dup(reserved);
    return &sk->sshk;
}

static char *sk_invalid(ssh_key *key, unsigned flags)
{
    (void)key; (void)flags;
    return NULL;
}

/* The base key's public blob without its type string: the fields both
 * forms share. */
static void sk_put_base_fields(sk_key *sk, BinarySink *bs)
{
    strbuf *blob = strbuf_new();
    ssh_key_public_blob(sk->base, BinarySink_UPCAST(blob));
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(blob));
    get_string(src);
    put_datapl(bs, get_data(src, get_avail(src)));
    strbuf_free(blob);
}

static void sk_public_blob(ssh_key *key, BinarySink *bs)
{
    sk_key *sk = container_of(key, sk_key, sshk);
    put_stringz(bs, sk->sshk.vt->ssh_id);
    sk_put_base_fields(sk, bs);
    put_stringpl(bs, ptrlen_from_strbuf(sk->application));
}

static void sk_private_blob(ssh_key *key, BinarySink *bs)
{
    sk_key *sk = container_of(key, sk_key, sshk);
    put_byte(bs, sk->flags);
    put_stringpl(bs, sk->key_handle ? ptrlen_from_strbuf(sk->key_handle) :
                 PTRLEN_LITERAL(""));
    put_stringpl(bs, sk->reserved ? ptrlen_from_strbuf(sk->reserved) :
                 PTRLEN_LITERAL(""));
}

static void sk_openssh_blob(ssh_key *key, BinarySink *bs)
{
    sk_key *sk = container_of(key, sk_key, sshk);
    sk_put_base_fields(sk, bs);
    put_stringpl(bs, ptrlen_from_strbuf(sk->application));
    put_byte(bs, sk->flags);
    put_stringpl(bs, sk->key_handle ? ptrlen_from_strbuf(sk->key_handle) :
                 PTRLEN_LITERAL(""));
    put_stringpl(bs, sk->reserved ? ptrlen_from_strbuf(sk->reserved) :
                 PTRLEN_LITERAL(""));
}

static bool sk_has_private(ssh_key *key)
{
    sk_key *sk = container_of(key, sk_key, sshk);
    return sk->key_handle != NULL;
}

static char *sk_cache_str(ssh_key *key)
{
    sk_key *sk = container_of(key, sk_key, sshk);
    return ssh_key_cache_str(sk->base);
}

static key_components *sk_components(ssh_key *key)
{
    sk_key *sk = container_of(key, sk_key, sshk);
    key_components *kc = ssh_key_components(sk->base);
    key_components_add_text_pl(kc, "application",
                               ptrlen_from_strbuf(sk->application));
    key_components_add_uint(kc, "flags", sk->flags);
    return kc;
}

/* What the device signed: SHA256(application) || flags || counter ||
 * SHA256(data). */
static void sk_signed_data(BinarySink *bs, ptrlen application,
                           unsigned char flags, uint32_t counter, ptrlen data)
{
    unsigned char h[32];
    hash_simple(&ssh_sha256, application, h);
    put_data(bs, h, 32);
    put_byte(bs, flags);
    put_uint32(bs, counter);
    hash_simple(&ssh_sha256, data, h);
    put_data(bs, h, 32);
    smemclr(h, sizeof(h));
}

static bool sk_verify(ssh_key *key, ptrlen sig, ptrlen data)
{
    sk_key *sk = container_of(key, sk_key, sshk);
    const struct sk_extra *extra = sk_extra_of(sk->sshk.vt);

    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, sig);
    if (!ptrlen_eq_string(get_string(src), sk->sshk.vt->ssh_id))
        return false;
    ptrlen inner = get_string(src);
    unsigned char flags = get_byte(src);
    uint32_t counter = get_uint32(src);
    if (get_err(src) || get_avail(src))
        return false;
    if (!(flags & SSH_SK_USER_PRESENCE_REQD) &&
        (sk->flags & SSH_SK_USER_PRESENCE_REQD))
        return false;          /* no touch, though the key demands one */
    if (!(flags & SSH_SK_USER_VERIFICATION_REQD) &&
        (sk->flags & SSH_SK_USER_VERIFICATION_REQD))
        return false;          /* no PIN, though the key demands one */

    strbuf *msg = strbuf_new();
    sk_signed_data(BinarySink_UPCAST(msg), ptrlen_from_strbuf(sk->application),
                   flags, counter, data);
    strbuf *basesig = strbuf_new();
    put_stringz(basesig, extra->base->ssh_id);
    put_stringpl(basesig, inner);
    bool ok = ssh_key_verify(sk->base, ptrlen_from_strbuf(basesig),
                             ptrlen_from_strbuf(msg));
    strbuf_free(basesig);
    strbuf_free(msg);
    return ok;
}

/* One DER INTEGER, minimal and positive: its content bytes are already an
 * SSH mpint's (RFC 4251 5). At most coord_len + 1 bytes: the curve's size
 * plus the zero byte that keeps a high first bit positive. */
static bool sk_der_integer(BinarySource *src, size_t coord_len, ptrlen *out)
{
    unsigned char tag = get_byte(src);
    unsigned char len = get_byte(src);
    if (get_err(src) || tag != 0x02 || len == 0 || len > coord_len + 1)
        return false;
    *out = get_data(src, len);
    if (get_err(src) || (((const unsigned char *)out->ptr)[0] & 0x80))
        return false;          /* short, or negative */
    return true;
}

/* DER SEQUENCE { r, s }. The one-byte length form is enough: P-384 needs
 * at most 2 + 49 + 2 + 49 = 102 bytes, below 128. */
static bool sk_der_to_mpints(ptrlen der, size_t coord_len, BinarySink *bs)
{
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, der);
    unsigned char tag = get_byte(src);
    unsigned char len = get_byte(src);
    ptrlen r, s;
    if (get_err(src) || tag != 0x30 || len >= 0x80 || len != get_avail(src))
        return false;
    if (!sk_der_integer(src, coord_len, &r) ||
        !sk_der_integer(src, coord_len, &s) || get_avail(src))
        return false;
    put_stringpl(bs, r);
    put_stringpl(bs, s);
    return true;
}

/*
 * Build the SSH signature from what the device returned. Shared with the
 * test so the parsing of authenticatorData and the DER signature is the
 * one in use. NULL on success, else the reason.
 */
const char *sk_signature_from_assertion(const ssh_keyalg *alg,
                                        ptrlen application,
                                        ptrlen auth_data, ptrlen dev_sig,
                                        BinarySink *bs)
{
    const struct sk_extra *extra = sk_extra_of(alg);
    unsigned char h[32];

    /* 32 bytes RP ID hash, flags, counter - and nothing more: extensions
     * would sit between counter and the data hash, outside this format */
    if (auth_data.len != 37)
        return "unexpected response from the security key";
    const unsigned char *ad = auth_data.ptr;
    hash_simple(&ssh_sha256, application, h);
    if (memcmp(ad, h, 32))
        return "security key response for another application";
    unsigned char flags = ad[32];
    if (flags & 0x80)
        return "unexpected response from the security key";

    strbuf *inner = strbuf_new();
    if (extra->ecdsa) {
        if (!sk_der_to_mpints(dev_sig, extra->coord_len,
                              BinarySink_UPCAST(inner))) {
            strbuf_free(inner);
            return "malformed signature from the security key";
        }
    } else {
        if (dev_sig.len != 64) {
            strbuf_free(inner);
            return "malformed signature from the security key";
        }
        put_datapl(inner, dev_sig);
    }

    put_stringz(bs, alg->ssh_id);
    put_stringsb(bs, inner);
    put_byte(bs, flags);
    put_data(bs, ad + 33, 4);   /* the counter, big-endian as stored */
    return NULL;
}

/*
 * A registration (WebAuthn MakeCredential). Its authenticatorData is the
 * RP ID hash, flags, counter, then the attested credential data: AAGUID,
 * credential id length and id, then the public key as a COSE key - a CBOR
 * map. Only the CBOR a COSE key uses is read: integers, byte strings, one
 * map.
 */
static bool sk_cbor_head(BinarySource *src, unsigned *major, uint64_t *val)
{
    unsigned char b = get_byte(src);
    unsigned ai = b & 31;
    *major = b >> 5;
    if (ai < 24)
        *val = ai;
    else if (ai == 24)
        *val = get_byte(src);
    else if (ai == 25)
        *val = get_uint16(src);
    else if (ai == 26)
        *val = get_uint32(src);
    else if (ai == 27)
        *val = get_uint64(src);
    else
        return false;
    return !get_err(src);
}

/* A CBOR integer (major type 0 or 1) as a signed value. */
static bool sk_cbor_int(unsigned major, uint64_t val, int64_t *out)
{
    if (val > 0x7FFFFFFF)
        return false;
    if (major == 0)
        *out = (int64_t)val;
    else if (major == 1)
        *out = -1 - (int64_t)val;
    else
        return false;
    return true;
}

#define SK_COSE_KTY  1
#define SK_COSE_ALG  3
#define SK_COSE_CRV  (-1)
#define SK_COSE_X    (-2)
#define SK_COSE_Y    (-3)

ssh_key *sk_key_from_registration(const ssh_keyalg *alg, ptrlen application,
                                  unsigned char flags, ptrlen auth_data,
                                  ptrlen cred_id, const char **err)
{
    const struct sk_extra *extra = sk_extra_of(alg);
    BinarySource src[1];
    unsigned char h[32];
    int64_t kty = 0, calg = 0, crv = 0;
    ptrlen x = PTRLEN_LITERAL(""), y = PTRLEN_LITERAL("");
    unsigned major;
    uint64_t n, i;

    *err = "unexpected response from the security key";
    BinarySource_BARE_INIT_PL(src, auth_data);
    ptrlen rphash = get_data(src, 32);
    unsigned char adflags = get_byte(src);
    get_uint32(src);                         /* counter */
    get_data(src, 16);                       /* AAGUID */
    ptrlen id = get_data(src, get_uint16(src));
    if (get_err(src) || !(adflags & 0x40))   /* AT: credential data present */
        return NULL;
    hash_simple(&ssh_sha256, application, h);
    if (memcmp(rphash.ptr, h, 32)) {
        *err = "security key response for another application";
        return NULL;
    }
    if (cred_id.len == 0)
        cred_id = id;                        /* the id is in both places */
    if (cred_id.len == 0)
        return NULL;

    if (!sk_cbor_head(src, &major, &n) || major != 5 || n > 16)
        return NULL;
    for (i = 0; i < n; i++) {
        int64_t key, ival;
        uint64_t v;
        if (!sk_cbor_head(src, &major, &v) || !sk_cbor_int(major, v, &key))
            return NULL;
        if (!sk_cbor_head(src, &major, &v))
            return NULL;
        if (major == 2) {
            ptrlen bytes = get_data(src, (size_t)v);
            if (get_err(src))
                return NULL;
            if (key == SK_COSE_X)
                x = bytes;
            else if (key == SK_COSE_Y)
                y = bytes;
        } else if (sk_cbor_int(major, v, &ival)) {
            if (key == SK_COSE_KTY)
                kty = ival;
            else if (key == SK_COSE_ALG)
                calg = ival;
            else if (key == SK_COSE_CRV)
                crv = ival;
        } else {
            return NULL;
        }
    }

    /* after the type string: OpenSSH's private form (sk_new_priv_openssh) */
    strbuf *priv = strbuf_new();
    if (extra->ecdsa) {
        /* EC2 (kty 2), the type's algorithm, curve and coordinate size */
        if (kty != 2 || calg != extra->cose_alg || crv != extra->cose_crv ||
            x.len != extra->coord_len || y.len != extra->coord_len) {
            strbuf_free(priv);
            return NULL;
        }
        strbuf *point = strbuf_new();
        put_byte(point, 0x04);
        put_datapl(point, x);
        put_datapl(point, y);
        put_stringz(priv, extra->curve);
        put_stringsb(priv, point);
    } else {
        /* OKP (kty 1), EdDSA, Ed25519 */
        if (kty != 1 || calg != extra->cose_alg || crv != extra->cose_crv ||
            x.len != extra->coord_len) {
            strbuf_free(priv);
            return NULL;
        }
        put_stringpl(priv, x);
    }
    put_stringpl(priv, application);
    put_byte(priv, flags);
    put_stringpl(priv, cred_id);
    put_stringz(priv, "");                   /* reserved */

    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(priv));
    ssh_key *key = ssh_key_new_priv_openssh(alg, src);
    strbuf_free(priv);
    if (key)
        *err = NULL;
    return key;
}

static void sk_sign(ssh_key *key, ptrlen data, unsigned flags, BinarySink *bs)
{
    sk_key *sk = container_of(key, sk_key, sshk);
    (void)flags;

    if (!sk->key_handle) {
        sk_set_error("key file without key handle");
        return;
    }
    if (!sk_assert_provider) {
        sk_set_error("security keys not supported by this program");
        return;
    }

    SkAssertion as;
    as.auth_data = strbuf_new();
    as.signature = strbuf_new();
    const char *err = sk_assert_provider(
        ptrlen_from_strbuf(sk->application),
        ptrlen_from_strbuf(sk->key_handle), sk->flags, sk->sshk.vt,
        data, &as);
    if (!err)
        err = sk_signature_from_assertion(
            sk->sshk.vt, ptrlen_from_strbuf(sk->application),
            ptrlen_from_strbuf(as.auth_data),
            ptrlen_from_strbuf(as.signature), bs);
    sk_set_error(err);
    strbuf_free(as.auth_data);
    strbuf_free(as.signature);
}

static int sk_pubkey_bits(const ssh_keyalg *alg, ptrlen blob)
{
    (void)blob;
    return sk_extra_of(alg)->bits;
}

static char *sk_alg_desc(const ssh_keyalg *alg)
{
    return dupstr(sk_extra_of(alg)->desc);
}

static const struct sk_extra sk_extra_ed25519 = {
    .base = &ssh_ecdsa_ed25519, .ecdsa = false,
    .desc = "Ed25519 security key",
    .cose_alg = -8, .cose_crv = 6, .coord_len = 32, .curve = NULL,
    .bits = 255,
};
const ssh_keyalg ssh_sk_ed25519 = {
    .new_pub = sk_new_pub,
    .new_priv = sk_new_priv,
    .new_priv_openssh = sk_new_priv_openssh,
    .freekey = sk_freekey,
    .invalid = sk_invalid,
    .sign = sk_sign,
    .verify = sk_verify,
    .public_blob = sk_public_blob,
    .private_blob = sk_private_blob,
    .openssh_blob = sk_openssh_blob,
    .has_private = sk_has_private,
    .cache_str = sk_cache_str,
    .components = sk_components,
    .base_key = nullkey_base_key,
    .pubkey_bits = sk_pubkey_bits,
    .supported_flags = nullkey_supported_flags,
    .alternate_ssh_id = nullkey_alternate_ssh_id,
    .alg_desc = sk_alg_desc,
    .variable_size = nullkey_variable_size_no,
    .ssh_id = "sk-ssh-ed25519@openssh.com",
    .cache_id = "sk-ssh-ed25519@openssh.com",
    .extra = &sk_extra_ed25519,
};

static const struct sk_extra sk_extra_nistp256 = {
    .base = &ssh_ecdsa_nistp256, .ecdsa = true,
    .desc = "NIST p256 security key",
    .cose_alg = -7, .cose_crv = 1, .coord_len = 32, .curve = "nistp256",
    .bits = 256,
};
const ssh_keyalg ssh_sk_ecdsa_nistp256 = {
    .new_pub = sk_new_pub,
    .new_priv = sk_new_priv,
    .new_priv_openssh = sk_new_priv_openssh,
    .freekey = sk_freekey,
    .invalid = sk_invalid,
    .sign = sk_sign,
    .verify = sk_verify,
    .public_blob = sk_public_blob,
    .private_blob = sk_private_blob,
    .openssh_blob = sk_openssh_blob,
    .has_private = sk_has_private,
    .cache_str = sk_cache_str,
    .components = sk_components,
    .base_key = nullkey_base_key,
    .pubkey_bits = sk_pubkey_bits,
    .supported_flags = nullkey_supported_flags,
    .alternate_ssh_id = nullkey_alternate_ssh_id,
    .alg_desc = sk_alg_desc,
    .variable_size = nullkey_variable_size_no,
    .ssh_id = "sk-ecdsa-sha2-nistp256@openssh.com",
    .cache_id = "sk-ecdsa-sha2-nistp256@openssh.com",
    .extra = &sk_extra_nistp256,
};

/* ES384 (OpenSSH 67e5abf85, after 10.6p2). The device still signs
 * SHA-256 hashes of the application and the data (CTAP2). The ECDSA
 * signature over that is SHA-384, which the P-384 base key's verify uses
 * (PROTOCOL.u2f). */
static const struct sk_extra sk_extra_nistp384 = {
    .base = &ssh_ecdsa_nistp384, .ecdsa = true,
    .desc = "NIST p384 security key",
    .cose_alg = -35, .cose_crv = 2, .coord_len = 48, .curve = "nistp384",
    .bits = 384,
};
const ssh_keyalg ssh_sk_ecdsa_nistp384 = {
    .new_pub = sk_new_pub,
    .new_priv = sk_new_priv,
    .new_priv_openssh = sk_new_priv_openssh,
    .freekey = sk_freekey,
    .invalid = sk_invalid,
    .sign = sk_sign,
    .verify = sk_verify,
    .public_blob = sk_public_blob,
    .private_blob = sk_private_blob,
    .openssh_blob = sk_openssh_blob,
    .has_private = sk_has_private,
    .cache_str = sk_cache_str,
    .components = sk_components,
    .base_key = nullkey_base_key,
    .pubkey_bits = sk_pubkey_bits,
    .supported_flags = nullkey_supported_flags,
    .alternate_ssh_id = nullkey_alternate_ssh_id,
    .alg_desc = sk_alg_desc,
    .variable_size = nullkey_variable_size_no,
    .ssh_id = "sk-ecdsa-sha2-nistp384@openssh.com",
    .cache_id = "sk-ecdsa-sha2-nistp384@openssh.com",
    .extra = &sk_extra_nistp384,
};
