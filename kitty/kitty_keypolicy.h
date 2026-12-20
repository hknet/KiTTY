/*
 * kitty_keypolicy.h - the policies for key files written by kittygen,
 * kittygen-cli and kageant (Software\Policies\kapper.net\KiTTY++, the
 * Recommended subkey for start values).
 *
 * One policy set, one check for every writer: a key file is written only
 * when kitty_keypolicy_check() returns NULL. Load is never restricted.
 *
 * The parsing and the check have no Windows code (native unit test
 * test/test_keypolicy.c). kitty_keypolicy_read() reads the registry
 * (Windows only, kitty_keypolicy_reg.c).
 */
#ifndef KITTY_KEYPOLICY_H
#define KITTY_KEYPOLICY_H

#include <stdbool.h>
#include <stdint.h>

/* Where a policy value comes from. */
enum {
    KP_ROOT_NONE = 0,
    KP_ROOT_HKLM,                 /* computer policy */
    KP_ROOT_HKCU,                 /* user policy */
    KP_ROOT_RECOMMENDED_HKLM,     /* Recommended, computer */
    KP_ROOT_RECOMMENDED_HKCU      /* Recommended, user */
};

enum { KP_RULE_MINIMUM = 0, KP_RULE_EXACT = 1 };

/* The policies, in this order (kp_names[]). */
enum {
    KP_PPK_VERSION,
    KP_PPK_ARGON2,
    KP_PPK_MEMORY,
    KP_PPK_PASSES,
    KP_PPK_TIME,
    KP_PPK_PARALLELISM,
    KP_KEY_REQUIRE_PASSPHRASE,
    KP_KEY_REQUIRE_HELLO,
    KP_KEY_REQUIRE_RECOVERY_CODE,
    KP_KEY_HELLO_ONLY,
    KP_KEY_REQUIRE_SK_PIN,        /* KeyRequireSecurityKeyPin */
    KP_KEY_TYPES,                 /* KeyTypes: a list, see types[] */
    KP_COUNT
};

/* Key type families of KeyTypes (the kittygen-cli -t names). */
enum {
    KP_KT_RSA, KP_KT_RSA1, KP_KT_DSA, KP_KT_ECDSA, KP_KT_EDDSA,
    KP_KT_MLDSA44, KP_KT_MLDSA87, KP_KT_SK_ED25519, KP_KT_SK_ECDSA,
    KP_KT_COUNT
};
#define KP_TYPES_MAX 24

typedef struct kitty_kp_type {
    int family;                   /* KP_KT_* */
    uint32_t min_bits;            /* 0 = any length */
} kitty_kp_type;

/* Argon2 types as in ssh.h (Argon2Flavour). */
enum { KP_ARGON2D = 0, KP_ARGON2I = 1, KP_ARGON2ID = 2 };

/* Limits a policy value must keep: the recovery passphrase entry of a
 * .hello file carries the same cost (kitty_hello_container.c). */
#define KP_MEMORY_MAX_KIB    2097152u   /* 2G */
#define KP_PASSES_MAX        16u
#define KP_PARALLELISM_MAX   16u
#define KP_TIME_MAX_MS       60000u

typedef struct kitty_kp_value {
    int root;                     /* KP_ROOT_*, NONE = not set */
    uint32_t value;               /* number, Argon2 type, 0/1 */
    int rule;                     /* KP_RULE_*, the PPK numbers only */
} kitty_kp_value;

typedef struct kitty_keypolicy {
    kitty_kp_value mand[KP_COUNT];   /* mandatory (HKLM before HKCU) */
    kitty_kp_value rec[KP_COUNT];    /* Recommended (PPK only) */
    char *invalid;    /* first invalid value or contradiction, NULL = none
                       * (malloc'd, kitty_keypolicy_free) */
    kitty_kp_type types[KP_TYPES_MAX];   /* KeyTypes, mand[KP_KEY_TYPES] */
    int ntypes;
    char types_text[200];         /* KeyTypes as shown in a refusal */
} kitty_keypolicy;

/* The registry value name of a policy, its rule value name (NULL: exact
 * only) */
const char *kitty_keypolicy_name(int which);
const char *kitty_keypolicy_rule_name(int which);

/* One registry value into the set. root: KP_ROOT_*. text: the value as
 * text (a REG_DWORD as its decimal number), NULL = absent. rule: the
 * rule value as text, NULL = absent. A value of a root already set is
 * not replaced (call HKLM first). An invalid value or rule makes the set
 * invalid, Recommended excepted: ignored. */
void kitty_keypolicy_put(kitty_keypolicy *kp, int which, int root,
                         const char *text, bool is_dword,
                         const char *rule);

/* After the last put: contradictions between policies. */
void kitty_keypolicy_finish(kitty_keypolicy *kp);

void kitty_keypolicy_free(kitty_keypolicy *kp);

/* Windows: the set from the registry. Other systems: an empty set. */
void kitty_keypolicy_read(kitty_keypolicy *kp);

/* A mandatory switch policy (KP_KEY_*) set to 1. */
bool kitty_keypolicy_on(const kitty_keypolicy *kp, int which);

/* Any mandatory policy set (for the GUI information line). */
bool kitty_keypolicy_any(const kitty_keypolicy *kp);

/* The PPK values of a save. */
typedef struct kitty_kp_params {
    unsigned version;             /* 2 or 3 */
    int argon2;                   /* KP_ARGON2* */
    uint32_t mem_kib;
    bool passes_auto;             /* true: ms below, false: passes */
    uint32_t passes;
    uint32_t ms;
    uint32_t parallelism;
} kitty_kp_params;

/* Start values: Recommended over the given defaults, then the mandatory
 * values (minimum: raised to it, exact: set). Point 12: a command line
 * value is applied by the caller between the two (kitty_keypolicy_start
 * with mandatory=false, the command line, then mandatory=true). */
void kitty_keypolicy_start(const kitty_keypolicy *kp, kitty_kp_params *p,
                           bool mandatory);

/* Is this field fixed by an exact policy (GUI: greyed out)? which:
 * KP_PPK_*. The unit drop-down: KP_PPK_PASSES or KP_PPK_TIME set as
 * mandatory fixes it. */
bool kitty_keypolicy_fixed(const kitty_keypolicy *kp, int which);

/* The output formats of a private key file. */
enum {
    KP_FMT_PPK,
    KP_FMT_OPENSSH,               /* OpenSSH PEM and new format */
    KP_FMT_SSHCOM,
    KP_FMT_TEXT,                  /* kittygen-cli -O text */
    KP_FMT_SSH1
};

typedef struct kitty_kp_save {
    int format;                   /* KP_FMT_* */
    bool encrypted;               /* a passphrase or Windows Hello */
    bool hello;                   /* a Windows Hello entry */
    bool recovery_pass;           /* a recovery passphrase entry */
    bool recovery_code;           /* the printout is a recovery code */
    bool printout;                /* a printout is shown or printed */
    const kitty_kp_params *params; /* PPK 3 encrypted: the values */
} kitty_kp_save;

/* NULL: the save is allowed. Else the refusal (malloc'd, free()): the
 * policy, its root and value. */
char *kitty_keypolicy_check(const kitty_keypolicy *kp,
                            const kitty_kp_save *s);

/* The recovery passphrase entry of a .hello file: memory, passes and
 * parallelism from the mandatory policies, over the given defaults. A
 * PpkTime policy: *time_ms its value (0 = none), the caller measures the
 * passes and caps them at KP_PASSES_MAX. */
void kitty_keypolicy_recovery_cost(const kitty_keypolicy *kp,
                                   uint32_t *mem_kib, uint32_t *passes,
                                   uint32_t *parallelism,
                                   uint32_t *time_ms);

/* A key to generate: KeyTypes and KeyRequireSecurityKeyPin (new keys
 * only). An invalid set: NULL, kitty_keypolicy_check refuses the save.
 * family: KP_KT_*. bits: RSA/DSA length, ECDSA/EdDSA curve bits,
 * security key curve bits. sk_pin: a security key with "PIN required".
 * NULL: allowed. Else the refusal (malloc'd, free()). */
char *kitty_keypolicy_check_gen(const kitty_keypolicy *kp, int family,
                                uint32_t bits, bool sk_pin);

/* KeyTypes: the lowest length allowed for a family (0: any length),
 * UINT32_MAX: the family is not in the list. No KeyTypes or an invalid
 * set or an empty value: 0. */
uint32_t kitty_keypolicy_type_min(const kitty_keypolicy *kp, int family);

/* Any PPK field fixed by an exact policy (the GUI information line). */
bool kitty_keypolicy_any_fixed(const kitty_keypolicy *kp);

/* "computer policy" / "user policy" */
const char *kitty_keypolicy_root_text(int root);

/* Windows Event Log record 909 key-policy-refused (Application log,
 * source KiTTY++, always written): program kittygen, kittygen-cli or
 * kageant, path the key file (NULL or "" before a file is chosen),
 * refusal the text the program shows. Windows only
 * (kitty_keypolicy_reg.c). */
void kitty_keypolicy_report(const char *program, const char *path,
                            const char *refusal);

#endif
