/*
 * kitty_mpw_value.c - parse and compose the stored forms of a
 * master-password value (kitty_mpw_value.h). Pure: no store state, no key,
 * no prompt. The crypto is kitty_mpw.c's, the key handling
 * kitty_secretstore.c's.
 */
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "misc.h"         /* smemclr */
#include "kitty_b64.h"
#include "kitty_mpw_value.h"

static int has_prefix(const char *s, const char *p)
{
    return s && !strncmp(s, p, strlen(p));
}

int kmpw_value_kind(const char *stored)
{
    if (has_prefix(stored, KMPW_MARK2)) return KMPW_V2;
    if (has_prefix(stored, KMPW_MARK1)) return KMPW_V1;
    return KMPW_NONE;
}

static char *m1_from_payload(const char *payload)
{
    size_t n = strlen(KMPW_MARK1) + strlen(payload) + 1;
    char *m1 = malloc(n);
    if (m1)
        snprintf(m1, n, "%s%s", KMPW_MARK1, payload);
    return m1;
}

void kmpw_value_free(kmpw_value *v)
{
    if (!v) return;
    if (v->m1) {
        smemclr(v->m1, strlen(v->m1));
        free(v->m1);
    }
    memset(v, 0, sizeof(*v));
}

int kmpw_value_parse(const char *stored, kmpw_value *v)
{
    const char *p, *dot;
    char *sb;
    unsigned char *salt;
    int sn = 0;

    memset(v, 0, sizeof(*v));
    switch (kmpw_value_kind(stored)) {
      case KMPW_V1:
        v->kind = KMPW_V1;
        v->m1 = m1_from_payload(stored + strlen(KMPW_MARK1));
        if (!v->m1) { kmpw_value_free(v); return -1; }
        return 1;
      case KMPW_V2:
        break;
      default:
        return 0;
    }
    p = stored + strlen(KMPW_MARK2);
    dot = strchr(p, '.');
    if (!dot || dot == p)
        return -1;
    sb = malloc((size_t)(dot - p) + 1);
    if (!sb)
        return -1;
    memcpy(sb, p, dot - p);
    sb[dot - p] = '\0';
    salt = ksec_b64_decode(sb, &sn);
    free(sb);
    if (!salt || sn != KMPW_SALT_LEN) {
        free(salt);
        return -1;
    }
    v->kind = KMPW_V2;
    memcpy(v->salt, salt, KMPW_SALT_LEN);
    free(salt);
    v->m1 = m1_from_payload(dot + 1);
    if (!v->m1) { kmpw_value_free(v); return -1; }
    return 1;
}

char *kmpw_value_compose2(const char *m1blob,
                          const unsigned char salt[KMPW_SALT_LEN])
{
    char *sb, *res = NULL;
    const char *payload;
    size_t n;

    if (kmpw_value_kind(m1blob) != KMPW_V1)
        return NULL;
    sb = ksec_b64_encode(salt, KMPW_SALT_LEN);
    if (!sb)
        return NULL;
    payload = m1blob + strlen(KMPW_MARK1);
    n = strlen(KMPW_MARK2) + strlen(sb) + 1 + strlen(payload) + 1;
    res = malloc(n);
    if (res)
        snprintf(res, n, "%s%s.%s", KMPW_MARK2, sb, payload);
    free(sb);
    return res;
}
