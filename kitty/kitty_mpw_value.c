/*
 * kitty_mpw_value.c - parse and compose the stored forms of a
 * master-password value and its KDF tag (kitty_mpw_value.h). Pure: no
 * store state, no key, no prompt. The crypto is kitty_mpw.c's, the key
 * handling kitty_secretstore.c's.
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

static unsigned get_be32(const unsigned char *p)
{
    return ((unsigned)p[0] << 24) | ((unsigned)p[1] << 16) |
           ((unsigned)p[2] << 8) | (unsigned)p[3];
}

static void put_be32(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

static int g_kmpw_err = KMPW_ERR_NONE;
static unsigned g_kmpw_err_mem = 0;

void kmpw_set_error(int err, unsigned mem)
{
    g_kmpw_err = err;
    g_kmpw_err_mem = mem;
}

int kmpw_error(unsigned *mem)
{
    if (mem)
        *mem = g_kmpw_err_mem;
    return g_kmpw_err;
}

void kmpw_kdf_legacy(kmpw_kdf *k, const unsigned char salt[KMPW_SALT_LEN])
{
    memset(k, 0, sizeof(*k));
    k->v3 = 0;
    k->mem = KMPW_LEGACY_MEM;
    k->passes = KMPW_LEGACY_PASSES;
    memcpy(k->salt, salt, KMPW_SALT_LEN);
}

int kmpw_kdf_from_tag(const unsigned char *tag, int len, kmpw_kdf *k)
{
    unsigned mem, passes;

    memset(k, 0, sizeof(*k));
    if (!tag)
        return 0;
    if (len == KMPW_SALT_LEN) {
        kmpw_kdf_legacy(k, tag);
        return 1;
    }
    if (len != KMPW_TAG_V3_LEN || tag[0] != KMPW_TAG_V3)
        return 0;
    mem = get_be32(tag + 1);
    passes = get_be32(tag + 5);
    if (mem < KMPW_V3_MEM_MIN || mem > KMPW_V3_MEM_MAX ||
        passes < KMPW_V3_PASSES_MIN || passes > KMPW_V3_PASSES_MAX)
        return 0;
    k->v3 = 1;
    k->mem = mem;
    k->passes = passes;
    memcpy(k->salt, tag + 9, KMPW_SALT_LEN);
    return 1;
}

int kmpw_kdf_to_tag(const kmpw_kdf *k, unsigned char tag[KMPW_TAG_MAX])
{
    if (!k->v3) {
        memcpy(tag, k->salt, KMPW_SALT_LEN);
        return KMPW_SALT_LEN;
    }
    tag[0] = KMPW_TAG_V3;
    put_be32(tag + 1, k->mem);
    put_be32(tag + 5, k->passes);
    memcpy(tag + 9, k->salt, KMPW_SALT_LEN);
    return KMPW_TAG_V3_LEN;
}

char *kmpw_kdf_to_b64(const kmpw_kdf *k)
{
    unsigned char tag[KMPW_TAG_MAX];
    int n = kmpw_kdf_to_tag(k, tag);
    return ksec_b64_encode(tag, n);
}

int kmpw_kdf_from_b64(const char *b64, kmpw_kdf *k)
{
    int n = 0, ok;
    unsigned char *tag;

    memset(k, 0, sizeof(*k));
    if (!b64)
        return 0;
    tag = ksec_b64_decode(b64, &n);
    ok = tag && kmpw_kdf_from_tag(tag, n, k);
    free(tag);
    return ok;
}

int kmpw_kdf_equal(const kmpw_kdf *a, const kmpw_kdf *b)
{
    return a->v3 == b->v3 && a->mem == b->mem && a->passes == b->passes &&
        !memcmp(a->salt, b->salt, KMPW_SALT_LEN);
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
    int ok;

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
    ok = kmpw_kdf_from_b64(sb, &v->kdf);
    free(sb);
    if (!ok) {
        memset(v, 0, sizeof(*v));
        return -1;
    }
    v->kind = KMPW_V2;
    v->m1 = m1_from_payload(dot + 1);
    if (!v->m1) { kmpw_value_free(v); return -1; }
    return 1;
}

char *kmpw_value_compose2(const char *m1blob, const kmpw_kdf *k)
{
    char *sb, *res = NULL;
    const char *payload;
    size_t n;

    if (kmpw_value_kind(m1blob) != KMPW_V1)
        return NULL;
    sb = kmpw_kdf_to_b64(k);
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
