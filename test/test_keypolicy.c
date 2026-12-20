/*
 * test_keypolicy - the key file policies in kitty/kitty_keypolicy.c:
 * parsing of each policy value and rule, the first root wins, invalid
 * values and contradictions refuse every save, the check of one save
 * (export, passphrase, Windows Hello entries, PPK values), the start
 * values, the recovery entry cost, KeyTypes and KeyRequireSecurityKeyPin
 * at key generation.
 *
 * Returns non-zero on any failure.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../kitty/kitty_keypolicy.h"

static int failures = 0;

#define HKLM KP_ROOT_HKLM
#define HKCU KP_ROOT_HKCU
#define RECM KP_ROOT_RECOMMENDED_HKLM

static void put(kitty_keypolicy *kp, int which, int root, const char *v,
                const char *rule)
{
    kitty_keypolicy_put(kp, which, root, v, false, rule);
}

static void putdw(kitty_keypolicy *kp, int which, int root, const char *v)
{
    kitty_keypolicy_put(kp, which, root, v, true, NULL);
}

static void expect(const char *what, char *got, const char *want_part)
{
    if (!want_part) {
        if (got) {
            printf("FAIL [%s]: refused: %s\n", what, got);
            failures++;
        }
    } else if (!got || !strstr(got, want_part)) {
        printf("FAIL [%s]: got %s, want text with \"%s\"\n", what,
               got ? got : "(allowed)", want_part);
        failures++;
    }
    free(got);
}

static void expect_true(const char *what, int ok)
{
    if (!ok) {
        printf("FAIL [%s]\n", what);
        failures++;
    }
}

static kitty_kp_params std_params(void)
{
    kitty_kp_params p;
    memset(&p, 0, sizeof(p));
    p.version = 3;
    p.argon2 = KP_ARGON2ID;
    p.mem_kib = 8192;
    p.passes_auto = true;
    p.ms = 500;
    p.parallelism = 1;
    return p;
}

static kitty_kp_save ppk(const kitty_kp_params *p)
{
    kitty_kp_save s;
    memset(&s, 0, sizeof(s));
    s.format = KP_FMT_PPK;
    s.encrypted = true;
    s.params = p;
    return s;
}

int main(void)
{
    kitty_keypolicy kp;
    kitty_kp_params p;
    kitty_kp_save s;
    uint32_t mem, passes, par, ms;

    /* no policy: everything allowed */
    memset(&kp, 0, sizeof(kp));
    kitty_keypolicy_finish(&kp);
    p = std_params();
    s = ppk(&p);
    s.encrypted = false;
    expect("no policy, no passphrase", kitty_keypolicy_check(&kp, &s), NULL);
    s.format = KP_FMT_TEXT;
    expect("no policy, -O text", kitty_keypolicy_check(&kp, &s), NULL);
    expect_true("no policy: none", !kitty_keypolicy_any(&kp));
    kitty_keypolicy_free(&kp);

    /* memory: text with unit, REG_DWORD in KiB, minimum and exact */
    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_PPK_MEMORY, HKLM, "1G", NULL);
    kitty_keypolicy_finish(&kp);
    p = std_params();
    s = ppk(&p);
    expect("memory minimum 1G, 8M", kitty_keypolicy_check(&kp, &s),
           "Key file not saved. Policy PpkMemory (computer policy): "
           "minimum 1G. Key file: Argon2 memory 8M.");
    p.mem_kib = 2097152;
    expect("memory minimum 1G, 2G", kitty_keypolicy_check(&kp, &s), NULL);
    expect_true("memory minimum: not fixed",
                !kitty_keypolicy_fixed(&kp, KP_PPK_MEMORY));
    kitty_keypolicy_free(&kp);

    memset(&kp, 0, sizeof(kp));
    putdw(&kp, KP_PPK_MEMORY, HKCU, "65536");
    kitty_keypolicy_put(&kp, KP_PPK_MEMORY, HKCU, NULL, false, "exact");
    kitty_keypolicy_finish(&kp);
    expect_true("rule without value: no policy",
                !kitty_keypolicy_fixed(&kp, KP_PPK_MEMORY));
    kitty_keypolicy_free(&kp);

    memset(&kp, 0, sizeof(kp));
    kitty_keypolicy_put(&kp, KP_PPK_MEMORY, HKCU, "65536", true, "Exact");
    kitty_keypolicy_finish(&kp);
    p = std_params();
    p.mem_kib = 131072;
    s = ppk(&p);
    expect("memory exact 64M (DWORD KiB), 128M",
           kitty_keypolicy_check(&kp, &s),
           "Key file not saved. Policy PpkMemory (user policy): exact 64M. "
           "Key file: Argon2 memory 128M.");
    p.mem_kib = 65536;
    expect("memory exact 64M, 64M", kitty_keypolicy_check(&kp, &s), NULL);
    expect_true("memory exact: fixed",
                kitty_keypolicy_fixed(&kp, KP_PPK_MEMORY));
    kitty_keypolicy_free(&kp);

    /* the first root wins, value and rule as one unit */
    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_PPK_MEMORY, HKLM, "256M", NULL);
    put(&kp, KP_PPK_MEMORY, HKCU, "64M", "exact");
    kitty_keypolicy_finish(&kp);
    p = std_params();
    p.mem_kib = 524288;
    s = ppk(&p);
    expect("HKLM 256M minimum over HKCU 64M exact: 512M allowed",
           kitty_keypolicy_check(&kp, &s), NULL);
    kitty_keypolicy_free(&kp);

    /* invalid values: every save refused, also without passphrase */
    {
        static const struct { int which; const char *v; const char *r; }
        bad[] = {
            { KP_PPK_MEMORY, "-1", NULL },
            { KP_PPK_MEMORY, "4G", NULL },
            { KP_PPK_MEMORY, "lots", NULL },
            { KP_PPK_MEMORY, "64M", "exakt" },
            { KP_PPK_PASSES, "17", NULL },
            { KP_PPK_PASSES, "0", NULL },
            { KP_PPK_PARALLELISM, "0", NULL },
            { KP_PPK_VERSION, "4", NULL },
            { KP_PPK_ARGON2, "scrypt", NULL },
            { KP_KEY_REQUIRE_HELLO, "2", NULL },
            { KP_KEY_REQUIRE_PASSPHRASE, "yes", NULL },
        };
        size_t i;
        for (i = 0; i < sizeof(bad) / sizeof(*bad); i++) {
            char what[80];
            memset(&kp, 0, sizeof(kp));
            put(&kp, bad[i].which, HKCU, bad[i].v, bad[i].r);
            kitty_keypolicy_finish(&kp);
            p = std_params();
            s = ppk(&p);
            s.encrypted = false;
            snprintf(what, sizeof(what), "invalid %s=%s%s%s",
                     kitty_keypolicy_name(bad[i].which), bad[i].v,
                     bad[i].r ? " rule " : "", bad[i].r ? bad[i].r : "");
            expect(what, kitty_keypolicy_check(&kp, &s),
                   "Key file not saved. Policy ");
            kitty_keypolicy_free(&kp);
        }
    }

    /* an invalid HKCU value refuses, also under a valid HKLM value */
    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_PPK_PASSES, HKLM, "8", NULL);
    put(&kp, KP_PPK_PASSES, HKCU, "x", NULL);
    kitty_keypolicy_finish(&kp);
    p = std_params();
    s = ppk(&p);
    expect("invalid HKCU under valid HKLM", kitty_keypolicy_check(&kp, &s),
           "PpkPasses (user policy): value \"x\" invalid");
    kitty_keypolicy_free(&kp);

    /* an invalid Recommended value: ignored */
    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_PPK_MEMORY, RECM, "lots", NULL);
    kitty_keypolicy_finish(&kp);
    p = std_params();
    s = ppk(&p);
    expect("invalid Recommended ignored", kitty_keypolicy_check(&kp, &s),
           NULL);
    kitty_keypolicy_free(&kp);

    /* contradictions */
    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_PPK_VERSION, HKLM, "2", NULL);
    put(&kp, KP_PPK_MEMORY, HKCU, "64M", NULL);
    kitty_keypolicy_finish(&kp);
    p = std_params();
    s = ppk(&p);
    expect("PpkVersion 2 with PpkMemory", kitty_keypolicy_check(&kp, &s),
           "Key file not saved. Policy conflict: PpkVersion 2 and "
           "PpkMemory set. PPK version 2: no Argon2.");
    kitty_keypolicy_free(&kp);

    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_PPK_PASSES, HKLM, "8", NULL);
    put(&kp, KP_PPK_TIME, HKCU, "500", NULL);
    kitty_keypolicy_finish(&kp);
    s = ppk(&p);
    expect("PpkPasses and PpkTime", kitty_keypolicy_check(&kp, &s),
           "Key file not saved. Policy conflict: PpkPasses and PpkTime "
           "both set.");
    kitty_keypolicy_free(&kp);

    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_KEY_HELLO_ONLY, HKLM, "1", NULL);
    kitty_keypolicy_finish(&kp);
    s = ppk(&p);
    expect("KeyHelloOnly without KeyRequireHello",
           kitty_keypolicy_check(&kp, &s), "Policy conflict: KeyHelloOnly set without KeyRequireHello.");
    kitty_keypolicy_free(&kp);

    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_KEY_REQUIRE_HELLO, HKLM, "1", NULL);
    put(&kp, KP_KEY_HELLO_ONLY, HKLM, "1", NULL);
    put(&kp, KP_KEY_REQUIRE_RECOVERY_CODE, HKCU, "1", NULL);
    kitty_keypolicy_finish(&kp);
    s = ppk(&p);
    expect("KeyHelloOnly and KeyRequireRecoveryCode",
           kitty_keypolicy_check(&kp, &s),
           "KeyHelloOnly and KeyRequireRecoveryCode both set");
    kitty_keypolicy_free(&kp);

    /* passes and time: the unit */
    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_PPK_PASSES, HKLM, "8", NULL);
    kitty_keypolicy_finish(&kp);
    p = std_params();
    s = ppk(&p);
    expect("PpkPasses, save in ms", kitty_keypolicy_check(&kp, &s),
           "Policy PpkPasses (computer policy): minimum 8. Key file: "
           "Argon2 time in milliseconds.");
    p.passes_auto = false;
    p.passes = 7;
    expect("PpkPasses minimum 8, 7", kitty_keypolicy_check(&kp, &s),
           "minimum 8. Key file: 7 passes.");
    p.passes = 9;
    expect("PpkPasses minimum 8, 9", kitty_keypolicy_check(&kp, &s), NULL);
    kitty_keypolicy_free(&kp);

    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_PPK_TIME, HKLM, "1000", NULL);
    kitty_keypolicy_finish(&kp);
    p = std_params();
    p.passes_auto = false;
    p.passes = 30;
    s = ppk(&p);
    expect("PpkTime, save in passes", kitty_keypolicy_check(&kp, &s),
           "Key file: Argon2 time in passes.");
    p.passes_auto = true;
    p.ms = 500;
    expect("PpkTime minimum 1000, 500 ms", kitty_keypolicy_check(&kp, &s),
           "minimum 1000 ms. Key file: 500 ms.");
    kitty_keypolicy_free(&kp);

    /* exact only: version, Argon2 type, parallelism */
    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_PPK_ARGON2, HKLM, "argon2id", NULL);
    put(&kp, KP_PPK_PARALLELISM, HKLM, "1", "minimum");
    kitty_keypolicy_finish(&kp);
    p = std_params();
    p.argon2 = KP_ARGON2I;
    s = ppk(&p);
    expect("PpkArgon2 Argon2id, Argon2i", kitty_keypolicy_check(&kp, &s),
           "Key file not saved. Policy PpkArgon2 (computer policy): "
           "Argon2id. Key file: Argon2i.");
    p.argon2 = KP_ARGON2ID;
    p.parallelism = 4;
    expect("PpkParallelism 1 exact only, 4", kitty_keypolicy_check(&kp, &s),
           "(computer policy): 1. Key file: parallelism 4.");
    expect_true("PpkParallelism: fixed",
                kitty_keypolicy_fixed(&kp, KP_PPK_PARALLELISM));
    kitty_keypolicy_free(&kp);

    /* point 8: PPK policies alone allow a save without passphrase */
    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_PPK_MEMORY, HKLM, "1G", NULL);
    kitty_keypolicy_finish(&kp);
    p = std_params();
    s = ppk(&p);
    s.encrypted = false;
    expect("PpkMemory, no passphrase", kitty_keypolicy_check(&kp, &s), NULL);
    /* point 1: export refused under a PPK policy */
    s.format = KP_FMT_OPENSSH;
    s.encrypted = true;
    expect("PpkMemory, OpenSSH export", kitty_keypolicy_check(&kp, &s),
           "Policy PpkMemory (computer policy): minimum 1G. Key file: "
           "format other than PPK.");
    kitty_keypolicy_free(&kp);

    /* KeyRequirePassphrase */
    memset(&kp, 0, sizeof(kp));
    putdw(&kp, KP_KEY_REQUIRE_PASSPHRASE, HKLM, "1");
    kitty_keypolicy_finish(&kp);
    p = std_params();
    s = ppk(&p);
    s.encrypted = false;
    expect("KeyRequirePassphrase, no passphrase",
           kitty_keypolicy_check(&kp, &s),
           "Key file not saved. Policy KeyRequirePassphrase (computer "
           "policy): enabled. Key file: no passphrase.");
    s.encrypted = true;
    expect("KeyRequirePassphrase, passphrase",
           kitty_keypolicy_check(&kp, &s), NULL);
    s.hello = true;
    expect("KeyRequirePassphrase, Windows Hello",
           kitty_keypolicy_check(&kp, &s), NULL);
    s.hello = false;
    s.format = KP_FMT_OPENSSH;
    expect("KeyRequirePassphrase, OpenSSH with passphrase",
           kitty_keypolicy_check(&kp, &s), NULL);
    s.format = KP_FMT_TEXT;
    expect("KeyRequirePassphrase, -O text", kitty_keypolicy_check(&kp, &s),
           "Policy KeyRequirePassphrase");
    s.format = KP_FMT_SSH1;
    s.encrypted = false;
    expect("KeyRequirePassphrase, SSH-1 without passphrase",
           kitty_keypolicy_check(&kp, &s),
           "Policy KeyRequirePassphrase");
    kitty_keypolicy_free(&kp);

    /* KeyRequirePassphrase 0: present, no requirement */
    memset(&kp, 0, sizeof(kp));
    putdw(&kp, KP_KEY_REQUIRE_PASSPHRASE, HKLM, "0");
    kitty_keypolicy_finish(&kp);
    s = ppk(&p);
    s.encrypted = false;
    expect("KeyRequirePassphrase 0", kitty_keypolicy_check(&kp, &s), NULL);
    kitty_keypolicy_free(&kp);

    /* KeyRequireHello, KeyRequireRecoveryCode, KeyHelloOnly */
    memset(&kp, 0, sizeof(kp));
    putdw(&kp, KP_KEY_REQUIRE_HELLO, HKLM, "1");
    putdw(&kp, KP_KEY_REQUIRE_RECOVERY_CODE, HKLM, "1");
    kitty_keypolicy_finish(&kp);
    p = std_params();
    s = ppk(&p);
    expect("KeyRequireHello, passphrase only",
           kitty_keypolicy_check(&kp, &s),
           "KeyRequireHello (computer policy): enabled. Key file: no "
           "Windows Hello protection.");
    s.hello = true;
    s.recovery_pass = true;
    s.printout = true;
    expect("KeyRequireRecoveryCode, printed secret",
           kitty_keypolicy_check(&kp, &s),
           "Key file: printout of the key file passphrase.");
    s.recovery_code = true;
    expect("KeyRequireRecoveryCode, recovery code",
           kitty_keypolicy_check(&kp, &s), NULL);
    s.format = KP_FMT_OPENSSH;
    expect("KeyRequireHello, OpenSSH export",
           kitty_keypolicy_check(&kp, &s), "Policy KeyRequireHello");
    kitty_keypolicy_free(&kp);

    memset(&kp, 0, sizeof(kp));
    putdw(&kp, KP_KEY_REQUIRE_HELLO, HKLM, "1");
    putdw(&kp, KP_KEY_HELLO_ONLY, HKCU, "1");
    kitty_keypolicy_finish(&kp);
    p = std_params();
    s = ppk(&p);
    s.hello = true;
    expect("KeyHelloOnly, Windows Hello entry only",
           kitty_keypolicy_check(&kp, &s), NULL);
    s.recovery_pass = true;
    expect("KeyHelloOnly, recovery passphrase",
           kitty_keypolicy_check(&kp, &s), "Policy KeyHelloOnly (");
    s.recovery_pass = false;
    s.printout = true;
    expect("KeyHelloOnly, printout", kitty_keypolicy_check(&kp, &s),
           "Policy KeyHelloOnly (");
    kitty_keypolicy_free(&kp);

    /* PPK version 2 under an Argon2 policy without PpkVersion */
    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_PPK_MEMORY, HKLM, "64M", NULL);
    kitty_keypolicy_finish(&kp);
    p = std_params();
    p.version = 2;
    s = ppk(&p);
    expect("PpkMemory, PPK version 2", kitty_keypolicy_check(&kp, &s),
           "Key file: PPK version 2, no Argon2.");
    s.encrypted = false;
    expect("PpkMemory, PPK version 2 unencrypted",
           kitty_keypolicy_check(&kp, &s), NULL);
    kitty_keypolicy_free(&kp);

    /* recovery passphrase entry alone counts as a passphrase */
    memset(&kp, 0, sizeof(kp));
    putdw(&kp, KP_KEY_REQUIRE_PASSPHRASE, HKLM, "1");
    kitty_keypolicy_finish(&kp);
    p = std_params();
    s = ppk(&p);
    s.recovery_pass = true;
    s.printout = true;
    expect("KeyRequirePassphrase, recovery passphrase entry only",
           kitty_keypolicy_check(&kp, &s), NULL);
    kitty_keypolicy_free(&kp);

    /* start values: Recommended, command line, mandatory minimum/exact */
    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_PPK_MEMORY, RECM, "256M", NULL);
    put(&kp, KP_PPK_PASSES, RECM, "6", NULL);
    put(&kp, KP_PPK_MEMORY, HKLM, "128M", NULL);
    put(&kp, KP_PPK_PARALLELISM, HKCU, "2", NULL);
    kitty_keypolicy_finish(&kp);
    p = std_params();
    kitty_keypolicy_start(&kp, &p, false);
    expect_true("Recommended memory 256M", p.mem_kib == 262144);
    expect_true("Recommended passes 6", !p.passes_auto && p.passes == 6);
    p.mem_kib = 65536;                 /* the command line */
    kitty_keypolicy_start(&kp, &p, true);
    expect_true("mandatory minimum raises 64M to 128M", p.mem_kib == 131072);
    expect_true("mandatory parallelism 2", p.parallelism == 2);
    kitty_keypolicy_free(&kp);

    /* recovery entry cost */
    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_PPK_MEMORY, HKLM, "1G", NULL);
    put(&kp, KP_PPK_PASSES, HKLM, "5", NULL);
    put(&kp, KP_PPK_PARALLELISM, HKLM, "1", NULL);
    kitty_keypolicy_finish(&kp);
    mem = 65536; passes = 3; par = 4;
    kitty_keypolicy_recovery_cost(&kp, &mem, &passes, &par, &ms);
    expect_true("recovery entry 1G, 5 passes, parallelism 1",
                mem == 1048576 && passes == 5 && par == 1 && ms == 0);
    kitty_keypolicy_free(&kp);

    /* KeyTypes: generation only */
    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_KEY_TYPES, HKLM, "ed25519, rsa:3072,ecdsa:384 ecdsa-sk",
        NULL);
    put(&kp, KP_KEY_TYPES, HKCU, "rsa", NULL);       /* HKLM wins */
    kitty_keypolicy_finish(&kp);
    {   /* the minimum lookup behind the kittygen greying */
        static const struct { int fam; uint32_t min; } tm[] = {
            { KP_KT_EDDSA, 255 }, { KP_KT_RSA, 3072 }, { KP_KT_ECDSA, 384 },
            { KP_KT_SK_ECDSA, 256 }, { KP_KT_DSA, 0xFFFFFFFFu },
            { KP_KT_MLDSA87, 0xFFFFFFFFu }, { KP_KT_SK_ED25519, 0xFFFFFFFFu },
        };
        for (size_t i = 0; i < sizeof(tm) / sizeof(*tm); i++)
            if (kitty_keypolicy_type_min(&kp, tm[i].fam) != tm[i].min) {
                printf("FAIL [KeyTypes type_min %d]: %u\n", tm[i].fam,
                       (unsigned)kitty_keypolicy_type_min(&kp, tm[i].fam));
                failures++;
            }
    }
    expect("KeyTypes, ed25519", kitty_keypolicy_check_gen(&kp, KP_KT_EDDSA,
           255, false), NULL);
    expect("KeyTypes, ed448 (ed25519 minimum 255)",
           kitty_keypolicy_check_gen(&kp, KP_KT_EDDSA, 448, false), NULL);
    expect("KeyTypes, rsa 4096", kitty_keypolicy_check_gen(&kp, KP_KT_RSA,
           4096, false), NULL);
    expect("KeyTypes, rsa 2048", kitty_keypolicy_check_gen(&kp, KP_KT_RSA,
           2048, false),
           "Key not generated. Policy KeyTypes (computer policy): ed25519, "
           "rsa:3072, ecdsa:384, ecdsa-sk. Key: rsa:2048.");
    expect("KeyTypes, ecdsa 256", kitty_keypolicy_check_gen(&kp,
           KP_KT_ECDSA, 256, false), "Key: ecdsa:256.");
    expect("KeyTypes, ecdsa 521", kitty_keypolicy_check_gen(&kp,
           KP_KT_ECDSA, 521, false), NULL);
    expect("KeyTypes, dsa", kitty_keypolicy_check_gen(&kp, KP_KT_DSA,
           2048, false), "Key: dsa:2048.");
    expect("KeyTypes, ecdsa384-sk (ecdsa-sk minimum 256)",
           kitty_keypolicy_check_gen(&kp, KP_KT_SK_ECDSA, 384, false), NULL);
    expect("KeyTypes, ed25519-sk", kitty_keypolicy_check_gen(&kp,
           KP_KT_SK_ED25519, 255, false), "Key: ed25519-sk.");
    expect("KeyTypes, mldsa87-p384", kitty_keypolicy_check_gen(&kp,
           KP_KT_MLDSA87, 640, false), "Key: mldsa87-p384.");
    s = ppk(&p);
    expect("KeyTypes, save of an existing key", kitty_keypolicy_check(&kp,
           &s), NULL);
    expect_true("KeyTypes: no PPK field fixed",
                !kitty_keypolicy_any_fixed(&kp));
    kitty_keypolicy_free(&kp);

    {
        static const char *const bad[] = {
            "rsa:100", "ecdsa:300", "ed25519:255", "foo", "rsa:", ":3072",
            "", "ecdsa-sk:256",
        };
        size_t i;
        for (i = 0; i < sizeof(bad) / sizeof(*bad); i++) {
            char what[64];
            memset(&kp, 0, sizeof(kp));
            put(&kp, KP_KEY_TYPES, HKCU, "ed25519", NULL);
            put(&kp, KP_KEY_TYPES, HKLM, bad[i], NULL);
            kitty_keypolicy_finish(&kp);
            snprintf(what, sizeof(what), "KeyTypes \"%s\"", bad[i]);
            s = ppk(&p);
            if (*bad[i])
                expect(what, kitty_keypolicy_check(&kp, &s),
                       "Key file not saved. Policy KeyTypes ");
            else
                expect(what, kitty_keypolicy_check(&kp, &s), NULL);
            expect(what, kitty_keypolicy_check_gen(&kp, KP_KT_EDDSA,
                   255, false), NULL);   /* the save check refuses */
            if (kitty_keypolicy_type_min(&kp, KP_KT_RSA) !=
                (*bad[i] ? 0 : 0xFFFFFFFFu)) {   /* "": HKCU ed25519 */
                printf("FAIL [%s]: type_min not 0\n", what);
                failures++;
            }
            kitty_keypolicy_free(&kp);
        }
    }
    memset(&kp, 0, sizeof(kp));
    putdw(&kp, KP_KEY_TYPES, HKLM, "1");
    kitty_keypolicy_finish(&kp);
    s = ppk(&p);
    expect("KeyTypes REG_DWORD: invalid, every save refused",
           kitty_keypolicy_check(&kp, &s),
           "Key file not saved. Policy KeyTypes (computer policy): value "
           "\"1\" invalid.");
    kitty_keypolicy_free(&kp);
    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_KEY_TYPES, RECM, "ed25519", NULL);
    kitty_keypolicy_finish(&kp);
    expect("KeyTypes Recommended: ignored", kitty_keypolicy_check_gen(&kp,
           KP_KT_RSA, 1024, false), NULL);
    kitty_keypolicy_free(&kp);

    /* KeyRequireSecurityKeyPin */
    memset(&kp, 0, sizeof(kp));
    put(&kp, KP_KEY_REQUIRE_SK_PIN, HKCU, "1", NULL);
    kitty_keypolicy_finish(&kp);
    expect("KeyRequireSecurityKeyPin, security key without PIN",
           kitty_keypolicy_check_gen(&kp, KP_KT_SK_ED25519, 255, false),
           "Key not generated. Policy KeyRequireSecurityKeyPin (user "
           "policy): enabled. Key: security key without PIN.");
    expect("KeyRequireSecurityKeyPin, security key with PIN",
           kitty_keypolicy_check_gen(&kp, KP_KT_SK_ECDSA, 256, true), NULL);
    expect("KeyRequireSecurityKeyPin, ed25519",
           kitty_keypolicy_check_gen(&kp, KP_KT_EDDSA, 255, false), NULL);
    kitty_keypolicy_free(&kp);

    if (failures)
        printf("test_keypolicy: %d failure(s)\n", failures);
    else
        printf("test_keypolicy: all passed\n");
    return failures ? 1 : 0;
}
