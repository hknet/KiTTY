/*
 * kitty_mpw_value.h - the stored form of a master-password value, read and
 * written in one place (kitty_mpw_value.c).
 *
 *   MPW1:<payload>                the salt in the store (Security folder)
 *   MPW2:<b64 salt>.<payload>     the salt in the value itself
 *
 * <payload> is base64(IV || ciphertext || MAC) of kitty_mpw.c. Every
 * reader and writer of these forms goes through this module, so a new
 * form changes this file and the code that derives its key, nothing else.
 */
#ifndef KITTY_MPW_VALUE_H
#define KITTY_MPW_VALUE_H

#define KMPW_MARK1          "MPW1:"
#define KMPW_MARK2          "MPW2:"
#define KMPW_MARK2_MUNGED   "MPW2%3A"   /* as a .ktx writer munges it */
#define KMPW_SALT_LEN       16

enum { KMPW_NONE = 0, KMPW_V1 = 1, KMPW_V2 = 2 };

typedef struct {
    int kind;                            /* KMPW_V1 or KMPW_V2 */
    unsigned char salt[KMPW_SALT_LEN];   /* KMPW_V2: the embedded salt */
    char *m1;    /* malloc'd "MPW1:<payload>", the form kitty_mpw_unprotect
                  * takes, for both kinds */
} kmpw_value;

/* The kind by the marker alone: KMPW_NONE, KMPW_V1 or KMPW_V2. */
int kmpw_value_kind(const char *stored);

/* 1: parsed into *v (free with kmpw_value_free). 0: no master-password
 * value. -1: an MPW2 marker with a malformed rest. *v is empty unless 1. */
int kmpw_value_parse(const char *stored, kmpw_value *v);
void kmpw_value_free(kmpw_value *v);

/* "MPW1:<payload>" and its salt -> malloc'd "MPW2:<b64 salt>.<payload>",
 * or NULL. */
char *kmpw_value_compose2(const char *m1blob,
                          const unsigned char salt[KMPW_SALT_LEN]);

#endif
