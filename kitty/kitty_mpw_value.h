/*
 * kitty_mpw_value.h - the stored form of a master-password value, read and
 * written in one place (kitty_mpw_value.c).
 *
 *   MPW1:<payload>                the store's KDF (Security folder)
 *   MPW2:<b64 tag>.<payload>      the KDF in the value itself
 *
 * <payload> is base64(IV || ciphertext || MAC) of kitty_mpw.c. The tag
 * holds the Argon2id derivation of the key:
 *
 *   16 bytes   the salt, at the cost of 0.85.1.23 and before
 *              (KMPW_LEGACY_MEM KiB, KMPW_LEGACY_PASSES passes)
 *   25 bytes   KMPW_TAG_V3, memory in KiB and passes (each uint32
 *              big-endian), the salt
 *
 * Builds up to 0.85.1.23 read an MPW2 value whose tag is not 16 bytes as
 * locked and keep it: the tag grows, the marker stays. A new marker would
 * reach those builds as a plain password.
 *
 * Every reader and writer of these forms goes through this module.
 */
#ifndef KITTY_MPW_VALUE_H
#define KITTY_MPW_VALUE_H

#define KMPW_MARK1          "MPW1:"
#define KMPW_MARK2          "MPW2:"
#define KMPW_MARK2_MUNGED   "MPW2%3A"   /* as a .ktx writer munges it */
#define KMPW_SALT_LEN       16

#define KMPW_TAG_V3         0x03
#define KMPW_TAG_V3_LEN     25
#define KMPW_TAG_MAX        KMPW_TAG_V3_LEN

/* the cost of a 16-byte tag: kitty_mpw.h KITTY_MPW_ARGON_* (test_mpw_value
 * checks that they agree) */
#define KMPW_LEGACY_MEM     8192
#define KMPW_LEGACY_PASSES  13

/* A tag read from a file is untrusted: its cost is bounded before Argon2
 * runs. Read limit = the largest value the setting writes (64 GiB).
 * 0.85.1.24 read up to 256 MiB. A value Argon2 has no memory for is
 * refused, the process goes on (argon2_try). */
#define KMPW_V3_MEM_MIN     8192        /* KiB */
#define KMPW_V3_MEM_MAX     67108864    /* KiB = 64 GiB */
#define KMPW_V3_PASSES_MIN  1
#define KMPW_V3_PASSES_MAX  256

/* Export bundles: 64 MiB, the passes measured to about 500 ms, fixed.
 * Also the cost of the move of a store from 0.85.1.23 and before. */
#define KMPW_NEW_MEM        65536
#define KMPW_NEW_MS         500
/* The passes of a new tag: measured to the time per unlock, at least 3 up
 * to 64 MiB (RFC 9106, second option), at least 1 above. */
#define KMPW_NEW_PASSES_MIN 3
#define KMPW_PASSES_MIN(mem) ((mem) <= KMPW_NEW_MEM ? KMPW_NEW_PASSES_MIN : 1)

/* The master password setting ([KiTTY] masterpasswordmemory in KiB,
 * masterpasswordtime in ms): the cost of a new folder store and of a
 * store move. Default: 1 GiB, 1 s on 64-bit. 64 MiB, 0.5 s on 32-bit
 * (2 GiB address space). */
#define KMPW_SET_MEM_MIN    65536       /* KiB = 64 MiB */
#if defined(_WIN64) || defined(__x86_64__) || defined(__aarch64__)
#define KMPW_SET_MEM_MAX    KMPW_V3_MEM_MAX        /* 64 GiB */
#define KMPW_SET_MEM_DEFAULT 1048576               /* 1 GiB */
#define KMPW_SET_MS_DEFAULT 1000
#else
#define KMPW_SET_MEM_MAX    1572864                /* 1.5 GiB */
#define KMPW_SET_MEM_DEFAULT KMPW_NEW_MEM          /* 64 MiB */
#define KMPW_SET_MS_DEFAULT KMPW_NEW_MS
#endif
#define KMPW_SET_MS_MIN     100
#define KMPW_SET_MS_MAX     10000

/* Why the last derivation or new tag failed (kmpw_error). */
enum { KMPW_ERR_NONE = 0, KMPW_ERR_RANGE = 1, KMPW_ERR_NOMEM = 2 };
void kmpw_set_error(int err, unsigned mem);
/* KMPW_ERR_*. *mem (may be NULL): the memory in KiB that failed. */
int kmpw_error(unsigned *mem);

typedef struct {
    int v3;                              /* 0: a 16-byte tag */
    unsigned mem, passes;                /* KiB, passes */
    unsigned char salt[KMPW_SALT_LEN];
} kmpw_kdf;

enum { KMPW_NONE = 0, KMPW_V1 = 1, KMPW_V2 = 2 };

typedef struct {
    int kind;        /* KMPW_V1 or KMPW_V2 */
    kmpw_kdf kdf;    /* KMPW_V2: the KDF the value names */
    char *m1;        /* malloc'd "MPW1:<payload>", the form
                      * kitty_mpw_unprotect takes, for both kinds */
} kmpw_value;

/* A tag (16 or 25 bytes) -> *k. 1 ok, 0 malformed or out of bounds. */
int kmpw_kdf_from_tag(const unsigned char *tag, int len, kmpw_kdf *k);
/* *k -> tag. Returns its length (16 or 25). */
int kmpw_kdf_to_tag(const kmpw_kdf *k, unsigned char tag[KMPW_TAG_MAX]);
/* base64 of the tag and back. */
char *kmpw_kdf_to_b64(const kmpw_kdf *k);                /* malloc'd */
int kmpw_kdf_from_b64(const char *b64, kmpw_kdf *k);     /* 1 ok */
/* A legacy KDF with the given 16-byte salt. */
void kmpw_kdf_legacy(kmpw_kdf *k, const unsigned char salt[KMPW_SALT_LEN]);
/* 1 when both name the same derivation. */
int kmpw_kdf_equal(const kmpw_kdf *a, const kmpw_kdf *b);

/* The kind by the marker alone: KMPW_NONE, KMPW_V1 or KMPW_V2. */
int kmpw_value_kind(const char *stored);

/* 1: parsed into *v (free with kmpw_value_free). 0: no master-password
 * value. -1: an MPW2 marker with a malformed rest or a tag out of bounds.
 * *v is empty unless 1. */
int kmpw_value_parse(const char *stored, kmpw_value *v);
void kmpw_value_free(kmpw_value *v);

/* "MPW1:<payload>" and its KDF -> malloc'd "MPW2:<b64 tag>.<payload>",
 * or NULL. */
char *kmpw_value_compose2(const char *m1blob, const kmpw_kdf *k);

#endif
