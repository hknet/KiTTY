/*
 * Unit test for kitty/kitty_hostkey_blob.c with the composite ML-DSA host
 * keys: a stored host key's text (the key's cache string, "0x" and the hex
 * of the raw composite public key: about 2.7 KB for ML-DSA-44, 5.4 KB for
 * ML-DSA-87) must give back the exact public blob, also when the key's
 * first byte is 0x00. A cut, odd-length or non-hex text gives none. The
 * keys are the example keys of draft-ietf-sshm-composite-sigs
 * (test/mldsa-composite-vectors.json, also used by test/cryptsuite.py).
 *
 * Exit status 0 when every check passes.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

#include "putty.h"
#include "ssh.h"
#include "kitty/kitty_hostkey_blob.h"

const char *appname = "test_hostkey_blob";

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

/* sshpubk.c (the fingerprint) needs it */
void old_keyfile_warning(void) {}

/* the composite code links the signing path, which draws from here. No
 * check signs */
void random_read(void *buf, size_t size)
{
    memset(buf, 0, size);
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

static const char pub44[] =
    "000000137373682d6d6c64736134342d656432353531390000054010b6682b47"
    "5b579f5c7bcbb421b7b58b9c5dcd487d7db6d84ed1f007ffe375fa245a6c893e"
    "2561781d6c6c571f7e69052ebc13466a0284e882be3271320cdc964875572d33"
    "43608ea9ce1841d30fbb53b84892013dfed0ce466c86e92497db6c135a89cb1c"
    "9b2739c0dbd449c60cc20333e7fea214cd973f9a3d4426e05c16948a3a33f4c5"
    "f103463a8f0e252e4d1f9efdc916d8806c57300f02149877b75c6269995d659f"
    "289725835e9225dcfaab3d896bda527c8f91106be73827c0b7d453ee867ea9e5"
    "78327d57160eaf22b27319f39b547d7b83cf5deb0fc0e17e7a02df394c4b798c"
    "a0eedd24e297acbd6377ec73fe206ba7891ad7c86338e7bd82ef48649c201c95"
    "614377b2db45f03a1205cb55114891109f61abfba1f6a7b6ea1f6e2bfd51e02a"
    "0c4bfd42fc21ba56be90a114b38dc2e8c94a641a73b04ac80171c5fc766874a7"
    "40d20e861d46da05de739a1ec11968dbcbf1e2d1e0894df91fcc97dbccf6ed44"
    "9ff2764c160ef56f50a3ed3368b3a1966fc9a860cbf7a7e20382c71bf7ed7743"
    "a7b3fd43fcc7b370b1615537505e5d57f8b4a649fbb1f00f48043c2af4abf0de"
    "5aedbda2820bce653c060b49b6dd079ba53e6ef7b11029f25c65d61958ae88eb"
    "2579ae391999cee1ea3260b0c56a7579a45d83e3d27158783ceb0e60add69f06"
    "838cacb0a60771116f81a149b4593b4946bcbb1f86f48bdb02410016f9c51c16"
    "5a89bb2c8e0bf55cc1c2daf976bf039d81a1443bf07ae6338a3f1252cf335679"
    "32df5483873bcf4b10f52ede6cf4fd8e6c65114aaf14dbd5d81e0da83968137a"
    "637de4d5ed60f1e4f07e678506cd7542e2483d773b712fce2cb2ab2d7a820fdc"
    "c788d85ec449901923aead4c77adc02a475e4737a9afe76400dcac0d9bed1fa6"
    "9e13aa243912a5b56ee8dcecd33cb26fc2a00be4d2edbe1d8d2986e0d0d90345"
    "a4825f361e00115d2c38506111a234d25b538ac40fb45363cdf5bd31297b6cdc"
    "7a492bba93bd463c60d9db7fa2c82426f4ca4642c354073955f01f1efcd03258"
    "387de49fd5f40dda9d389c0ae67e5bb0700745b1c0150cc5b957b5ca1b9b7874"
    "a057a1f4435020738d25f75999ccb95f30712d3027fc99cef9e9847df5c0e06b"
    "bbb6d278f24c12bde899e3758b52b4dafc71a70de6f320bc5371c246ee3fb42d"
    "5e3d091e9830ef63f7ce9b3f3efc46e7f7b572cf6e634218e938f4186c11f80e"
    "d46d625204ad8b7d838a8c3ff707f381b624e4f277686c1a307ece8d90548f7b"
    "a34555eb12c398dc3bcbf81d80a8c79c5efad5809491422fbe70278f66f684ac"
    "fbc3497d3e58462f61e2b6ef2f4418e711ad74e64388a20d486d03c09a64cc64"
    "2ec907257f2fd2d384963004cb252ffeed162253b0fd515579be87582cf7c872"
    "2157a6ad37fefae014eee568cf88446bdd3c235ea42009b6e7a151c9a11d0543"
    "b4d0bbe0f99415b96d0c4415f31e01e2d888b7b05771cfb994af838d6f3d804b"
    "b91565ed7a2e521718092eb5b7901593a0c967b99740ab5e4810d369d5fc5a50"
    "dfb7e5427fb9b35a1302e188ca39ed4004c044f52a0a272f9705e87db21a6f9f"
    "cf8693f15c3bc086903d542076d312e8e24688f88718b021a95132c991e96b97"
    "4f39562e04ffcf929fa4479151a488e69ee5b45eedbabcb0ee448ceb5ee8340c"
    "754dbe75d3be7c5c222d59215d21a7c38b8f66189f8b200a349d3e9f66772ae6"
    "299d8f433bb3d767ca5a569116d7ae564ef78e4ebea81eab1f29f27f5067f1df"
    "366c9ca69bf0043f89666241f7925b6ca86985c8643478aeac4d5fd920999d6c"
    "15f31e46b598e67e3197c82698d62c30ccd2acd3bc960d126d5ce0fbe05dba15"
    "f3a8a1171efd5dfce297d15ae47bc0714a25403f4776c7f801e6ee";

static const char pub87[] =
    "000000107373682d6d6c64736138372d7033383400000a85d3d4aa1258b1468e"
    "ce4cc77d40cfb367ee2d20f73ffc217320d0e8ad622ae929b813bf7420b3b802"
    "a6a8e159939f5fd784a9dd93dfc9094c77332158fade5557a54ceeddfa9e7a70"
    "9400da78df2510a7f05472115ac42b18bada6d42df1b6b484c5cf93611602881"
    "f281a55be1f372e20c91c2b72ff37cabd497714debc453db0ee4a6afee49292f"
    "4db200fdcbc3d67977abd76d110d1c14e5044a7b95f6662205aaaecf17fc2e07"
    "cebd176cf9988c19743bae9c3dbcc858f4e663ef47c91f1b7f7a784c7ba9a2a5"
    "dc16453f61ceb04515032e17eb95e856075926ce2b0426bb85f98f1b460736f9"
    "0ef49a5b9a6a77caa130897a04b1abc1c4858e8e0bfc85b672a1700ae4d252c2"
    "15af2eea7b9b9f9e96c287c1f21db8d832052ce48804ca2082d3e6c77e40638f"
    "674a8993be1e766c16f96c156de0daf824cd0533d9a2ada3c296a177eb88d293"
    "49e01f5f459d2813a941129251011939a8a0884ba4ae0bdf18171a1d65475120"
    "d6b65a8b1a94a47707c1ff9a8f295a3f53609ca451cf001e04c5505edb8bf106"
    "06f48d14d006cb6b88ebc71db295708c46048fff6cae5e839e0b2a65e778318c"
    "ef828b79d90fe386a8d133b92be21ed7a5ff8d4e3095c6b79ccb1d8b8c01903c"
    "d3393c92a9278f90b03043a42b2da94c61477fc88b6cafe6d057ad524bfdc5a7"
    "4f1aa54672156b6cef52f03c9fb26491596549707485e40d1a498a5eb10cda2f"
    "5b5788e0370ff4cc58e6b3d35af0690f8200a58b06334d715e5f7ebe5a3f295f"
    "1d96476f402d856377a78a0103aa54de1b5199257e171cf61c15804b13160095"
    "546f56001a5bad6fc68bc13f95c70772c671355d0f7b9c157df2a33d9f1a485e"
    "ce7a7ba2b3b13b6e31c181e032df38f0b294eb701453b8d71640a5e6e36f5e7b"
    "6a349b0a7e37d487293f8cf8ce1b1c533f7adcb48cef76f9b5276653c50cb14e"
    "8fde31afc18d2337aa0ff239e9279c1a787965e5aea2e41c1e8e348ac1207a56"
    "c0e2cb7a5bc549b4c1857e62d7eae667e6e8b9d1f0eb41ba09252a9765c26d1e"
    "1621fb9d79cea48e7393928059507fcf9883bd03e3b7ee844a566cd2f6d777eb"
    "a87f8907dcd6da8e3d67c0872accb975163fc4969532b86511dc067f8d411122"
    "b94773a0f49c0653974c2615f37059f6bcc1269dcbd9e18b02733629d863a7e8"
    "189d717a4d6534f82966bde1ed0d4e56ae6951f1b9cbe469be87c2ef86fdc068"
    "cbd6fd5db60dd4ea2db87939e253b83fbb1339dd130413ea1e1b36b73bd7e6ef"
    "2a00bed907c2a6237b250787fb62c14584aa047f09e4eeecc5a9ebbe8495b65c"
    "7617e577f575d114bb3e48073ba4b38370828e9933cc185391388c87ed69219a"
    "269a8d7b23d215aa0959e23e52827616eb8b8d5ce59ed3c8c5a69b4e230eb7df"
    "5750ccc4e3a672b6cf1deeeff917575e671672c93986ab8dbf4bb2bad60efef4"
    "def44ec4ef4cbe065707d278a73d23d065a3b859659c823d10a3f5f76cf35ffb"
    "782d76d5d4de380ce34107451d5da90e52c0cd86e1ae487ae3c7e9478006a12e"
    "8ec6ddd39c21cc550fe1ad8d9c93d26235264140e86d54afd461d26ad07e9e74"
    "de53120fab97247bfa674503cc619dddcf9c9bc2651fb532535e0b06c3cba1fc"
    "c9dc4cadbea0fc47017d8699c45b926ae4e16b2143dc20a30c0a23ea901cd082"
    "c314d3ccf149a59f96545a65fea28f872ad534b7fedc81219cc48cc598e8d21d"
    "012741ad52ddcce12cdd41da03629dc9d4c67c78176063ec589ae3dc86052717"
    "8af076d9802e9a28711f42fe88acb9addc4c6e0a7318a56b3f6cee33fa0bf0e1"
    "657eaebaf2e072e434da3afb4e332de484e25e7f439c4117ef2d8dc12fbd827f"
    "8f7f020cf2b0a61135f59552bf44f0af7ef9d448fc227774dfec70ba51ef4d84"
    "2af05b7954661a5ec48c6435d0ff75b240d5c44dcaf2bd40291116b9124d0e5f"
    "086fb3ee505ff3cd0336bb3c19faf67f8809787ae4c4f1fa0846ef08d20de672"
    "9b8019c087df614da3fd33131233e70e0d27333f4053309cc233cb8f7bfe36c4"
    "3b28a259116fb155b5ac44dd33c2576dc73361237bcb17acff34c6b3dfe06142"
    "b3b37863afa7bb812f434785d23189c4007b13db8be8f11257f86e2f1123efd9"
    "03086f760092b58a0c7befc32b88c6b4581027c347d341ad82dd4080581443e6"
    "5f06e3454a97c6d2a39fd757eff08317124ce99d473a305c66de124ba9b91780"
    "6786a65faaaa5bbe6ad33e5572557280e13645b39ca891d9108b3b46ff268538"
    "b83235305779ff38089d0ac03d17b2a8857b552c16bd8e7f0f89f2d95f3be622"
    "1c04559c06d75b319c5e478c7b27b3a2d87226ecaa92daaa20fe42463535afe2"
    "984d0297b4d3f3da3caa7e1d1c7e1d3a7e9fdfdf0979dbe982c0c1656573edad"
    "3433fdfdb273cbad880f0310d7f2eb2aac62a73c474751e6edc96625c9ecb5e4"
    "ebe6989f2d553becd582518c5112e589f62f5d39c5b0f4bddc79d17931239b7b"
    "6d12913479224077aa3d7e3a7cf143a6d13a15181d706c69a8594c4db97ab58d"
    "5bb581c85ff7a23bd40480ffeee71148ecdd450d77a8a3dbb232d58b46482430"
    "8a6b1ec0c1cb208932213c278d8e4a606e6b0306829873809b89a5dd39bcab10"
    "031d5c61efcc228558c5bf0140c7a00d6ed612a54f2a6a3aab3fb163a3356802"
    "580c92ff7e4172ed04d4024034071e8a09f404a1c359e034238edb5feb7f3f7e"
    "53ddc51a34aaf63638ac4668409fe2c0969bd9d7c8ee80cc1c9d1f1f729c082d"
    "40565c80af1cd6d2625f38e3bed800eb554ac63b00b622311a95d28daf83ea23"
    "f6bcd89c67ed63740e9b4f5936338833eec6d1b8f76872318dbd3198a186e4f7"
    "74b675942032e349289d0f1d6269ce15c1e1df8182425b20c9e170745b9f2942"
    "610d3feb419bd25227f8f14cbab901517755cad241abe0af1aff8a4402ca5fdc"
    "cf0fc517483e0b2f77dfd99b500ed97d1275a425c4653288a91492f00cba85eb"
    "876a8e4aca7a8701e23a2fa01b81b1e5892b77ea35c6b424e0eaad7aaf10ba25"
    "3228d632cb4771d7e1e4a29a5e0f0d66de1a8a283473c6b3879f0241e8e37de5"
    "df60f4b7a200aebb9b0f2098816395ae285f6ba9f60a8786dd34e03a5ccf5886"
    "4ae0c9a1f7315c10c688735bfd1a0739fbdca59017355a57bc31196afa5ddcd3"
    "3401ff9785b2142a5585dfd045835acc879a5678b4129fbd047b81e3cf8a65b8"
    "5344171cda91a876b275ff0ed42788468feb084bca369d56151ca8a14369d1bd"
    "fbc225010dc48f640889f5f91e11188422c3fb76d0d36b7a478b0705ab0360c2"
    "42d1b7c619a59db01702e18d77a0ddb949ddb510a8f8441ba1bcc04358a794ca"
    "ca7e192bd3f6ea6de4510e52d80e6a1bb41188eb2946ad092d30d5476cfc2b2c"
    "7612b12e9ca71f09965e75eacbf2dea4f6e09d9bbcce658f220306a6c572c0d2"
    "35b91953e1d3914c6363e077908c0f1f57fd7d1ed59b761f5480df4343f49cb7"
    "6a530fe6bbe740186126eb3a7a913b14b72ec500c92cea9b70db258ea03a7c0b"
    "bb4f04a3f42295743b347e8f31507178214fee3979e01532953c2d5b4d0ae6ea"
    "c697285be47ef661976cda6bbaf977fbaaa3d161b16aa236c65ec3fb197c2fe0"
    "7e11792f04a5ff74ab2baccfaf2a5c09165ec6372305a29b0000006104140e8b"
    "240a044886ae4e9704dac6be8c8da605ce96263918668e5a63a112e09b1286f8"
    "2e2679018996c6a7bbcf4e31b86b4808e8a7e95a794ac62d758e3f2bef36d576"
    "dea502968cd5276aa48e4a44e90fef7b3f172af030b8f399a045b22d69";

static strbuf *unhex(const char *h)
{
    strbuf *sb = strbuf_new();
    for (size_t i = 0; h[i] && h[i + 1]; i += 2) {
        unsigned v;
        sscanf(h + i, "%2x", &v);
        put_byte(sb, (unsigned char)v);
    }
    return sb;
}

/* the blob under another name: string name, then the rest unchanged */
static strbuf *rename_blob(ptrlen blob, const char *name)
{
    BinarySource src[1];
    strbuf *sb = strbuf_new();
    BinarySource_BARE_INIT_PL(src, blob);
    get_string(src);
    put_stringz(sb, name);
    put_datapl(sb, get_data(src, get_avail(src)));
    return sb;
}

/* the blob with the first byte of the raw composite key set to 0x00 */
static strbuf *zero_first(ptrlen blob)
{
    BinarySource src[1];
    ptrlen name, raw;
    strbuf *sb = strbuf_new(), *r = strbuf_new();
    BinarySource_BARE_INIT_PL(src, blob);
    name = get_string(src);
    raw = get_string(src);
    put_datapl(r, raw);
    r->u[0] = 0x00;
    put_stringpl(sb, name);
    put_stringsb(sb, r);
    return sb;
}

static bool same(strbuf *a, ptrlen b)
{
    return a && a->len == b.len && !memcmp(a->u, b.ptr, b.len);
}

/* key -> cache string -> blob, compared with the blob it came from. The
 * cache string is returned (caller frees) */
static char *round_trip(const ssh_keyalg *alg, ptrlen blob, const char *what)
{
    ssh_key *k = ssh_key_new_pub(alg, blob);
    char *s;
    strbuf *back;
    check(k != NULL, "%s: the public blob loads", what);
    if (!k)
        return NULL;
    s = ssh_key_cache_str(k);
    ssh_key_free(k);
    back = kitty_hostkey_blob_from_text(alg->cache_id, s);
    check(same(back, blob), "%s: the stored text (%u characters) gives "
          "the blob back", what, (unsigned)strlen(s));
    if (back)
        strbuf_free(back);
    return s;
}

static void bad_texts(const ssh_keyalg *alg, const char *s, const char *what)
{
    size_t n = strlen(s);
    char *t = dupstr(s);
    strbuf *b;

    t[n - 2] = '\0';                 /* one byte short */
    b = kitty_hostkey_blob_from_text(alg->cache_id, t);
    check(!b, "%s: a text one byte short gives no blob", what);
    if (b) strbuf_free(b);

    t[n - 2] = s[n - 2];
    t[n - 1] = '\0';                 /* odd length */
    b = kitty_hostkey_blob_from_text(alg->cache_id, t);
    check(!b, "%s: an odd-length text gives no blob", what);
    if (b) strbuf_free(b);

    strcpy(t, s);
    t[n / 2] = 'g';                  /* not hex */
    b = kitty_hostkey_blob_from_text(alg->cache_id, t);
    check(!b, "%s: a text with a non-hex character gives no blob", what);
    if (b) strbuf_free(b);

    b = kitty_hostkey_blob_from_text(alg->cache_id, s + 2);
    check(!b, "%s: a text without 0x gives no blob", what);
    if (b) strbuf_free(b);

    b = kitty_hostkey_blob_from_text(alg->cache_id, "0x");
    check(!b, "%s: \"0x\" alone gives no blob", what);
    if (b) strbuf_free(b);
    sfree(t);
}

int main(void)
{
    strbuf *b44 = unhex(pub44), *b87 = unhex(pub87);
    strbuf *b44o = rename_blob(ptrlen_from_strbuf(b44),
                               ssh_mldsa44_ed25519_openssh.ssh_id);
    strbuf *z44 = zero_first(ptrlen_from_strbuf(b44));
    strbuf *z87 = zero_first(ptrlen_from_strbuf(b87));
    char *s;

    check(b44->len == 1371 && b87->len == 2717,
          "the example public blobs have their lengths (1371, 2717)");

    s = round_trip(&ssh_mldsa44_ed25519, ptrlen_from_strbuf(b44),
                   "ssh-mldsa44-ed25519");
    if (s) { bad_texts(&ssh_mldsa44_ed25519, s, "ssh-mldsa44-ed25519"); sfree(s); }
    s = round_trip(&ssh_mldsa87_p384, ptrlen_from_strbuf(b87),
                   "ssh-mldsa87-p384");
    if (s) { bad_texts(&ssh_mldsa87_p384, s, "ssh-mldsa87-p384"); sfree(s); }
    s = round_trip(&ssh_mldsa44_ed25519_openssh, ptrlen_from_strbuf(b44o),
                   "ssh-mldsa44-ed25519@openssh.com");
    sfree(s);

    s = round_trip(&ssh_mldsa44_ed25519, ptrlen_from_strbuf(z44),
                   "ssh-mldsa44-ed25519, first byte 0x00");
    check(s && !strncmp(s, "0x00", 4), "the 0x00 key's text keeps its "
          "leading zero byte");
    sfree(s);
    s = round_trip(&ssh_mldsa87_p384, ptrlen_from_strbuf(z87),
                   "ssh-mldsa87-p384, first byte 0x00");
    sfree(s);

    /* a stored ML-DSA-87 text under the ML-DSA-44 id: no blob */
    {
        ssh_key *k = ssh_key_new_pub(&ssh_mldsa87_p384, ptrlen_from_strbuf(b87));
        char *t = k ? ssh_key_cache_str(k) : NULL;
        strbuf *b = t ? kitty_hostkey_blob_from_text(
            ssh_mldsa44_ed25519.cache_id, t) : NULL;
        check(t && !b, "an ML-DSA-87 text under the ML-DSA-44 id gives no blob");
        if (b) strbuf_free(b);
        sfree(t);
        if (k) ssh_key_free(k);
    }

    /* the two names of one key are two fingerprints: the name is in the
     * blob, so the store keeps them apart */
    {
        char *f1 = ssh2_fingerprint_blob(ptrlen_from_strbuf(b44),
                                         SSH_FPTYPE_SHA256);
        char *f2 = ssh2_fingerprint_blob(ptrlen_from_strbuf(b44o),
                                         SSH_FPTYPE_SHA256);
        const char *h1 = f1 ? strrchr(f1, ' ') : NULL;
        const char *h2 = f2 ? strrchr(f2, ' ') : NULL;
        check(h1 && h2 && strcmp(h1, h2), "the standard and the OpenSSH "
              "10.4/10.5 name give different fingerprints");
        sfree(f1);
        sfree(f2);
    }

    strbuf_free(b44); strbuf_free(b87); strbuf_free(b44o);
    strbuf_free(z44); strbuf_free(z87);
    printf("%d passed, %d failed\n", passes, fails);
    return fails ? 1 : 0;
}
