/*
 * kitty_keypolicy.c - the policies for key files: parsing, contradictions,
 * the check of one save. No Windows code (test/test_keypolicy.c). The
 * registry reader: kitty_keypolicy_reg.c.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "kitty_keypolicy.h"
#include "kitty_kib.h"
#include "kitty_text.h"

static const char *const kp_names[KP_COUNT] = {
    "PpkVersion", "PpkArgon2", "PpkMemory", "PpkPasses", "PpkTime",
    "PpkParallelism", "KeyRequirePassphrase", "KeyRequireHello",
    "KeyRequireRecoveryCode", "KeyHelloOnly",
};

static const char *const kp_rule_names[KP_COUNT] = {
    NULL, NULL, "PpkMemoryRule", "PpkPassesRule", "PpkTimeRule", NULL,
    NULL, NULL, NULL, NULL,
};

const char *kitty_keypolicy_name(int which)
{
    return which >= 0 && which < KP_COUNT ? kp_names[which] : "";
}

const char *kitty_keypolicy_rule_name(int which)
{
    return which >= 0 && which < KP_COUNT ? kp_rule_names[which] : NULL;
}

const char *kitty_keypolicy_root_text(int root)
{
    switch (root) {
      case KP_ROOT_HKLM:             return KT_KPOL_ROOT_HKLM;
      case KP_ROOT_HKCU:             return KT_KPOL_ROOT_HKCU;
      case KP_ROOT_RECOMMENDED_HKLM: return KT_KPOL_ROOT_REC_HKLM;
      case KP_ROOT_RECOMMENDED_HKCU: return KT_KPOL_ROOT_REC_HKCU;
      default:                       return "";
    }
}

static char *kp_fmt(const char *fmt, ...)
{
    va_list ap;
    int n;
    char *s;
    va_start(ap, fmt);
    n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0 || (s = malloc((size_t)n + 1)) == NULL)
        return NULL;
    va_start(ap, fmt);
    vsnprintf(s, (size_t)n + 1, fmt, ap);
    va_end(ap);
    return s;
}

static void kp_set_invalid(kitty_keypolicy *kp, char *msg)
{
    if (kp->invalid || !msg)
        free(msg);
    else
        kp->invalid = msg;
}

/* A decimal number, digits only (no sign, no space). */
static bool kp_decimal(const char *s, uint32_t *out)
{
    uint64_t v = 0;
    if (!s || !*s)
        return false;
    for (; *s; s++) {
        if (*s < '0' || *s > '9')
            return false;
        v = v * 10 + (uint64_t)(*s - '0');
        if (v > 0xFFFFFFFFu)
            return false;
    }
    *out = (uint32_t)v;
    return true;
}

static bool kp_ieq(const char *a, const char *b)
{
    for (; *a && *b; a++, b++)
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
            return false;
    return !*a && !*b;
}

/* The value of one policy, true when valid. */
static bool kp_parse(int which, const char *text, bool is_dword,
                     uint32_t *out)
{
    uint32_t v = 0;
    switch (which) {
      case KP_PPK_VERSION:
        return kp_decimal(text, &v) && (v == 2 || v == 3) && (*out = v, 1);
      case KP_PPK_ARGON2:
        if (is_dword)
            return false;
        if (kp_ieq(text, "Argon2id")) { *out = KP_ARGON2ID; return true; }
        if (kp_ieq(text, "Argon2i"))  { *out = KP_ARGON2I;  return true; }
        if (kp_ieq(text, "Argon2d"))  { *out = KP_ARGON2D;  return true; }
        return false;
      case KP_PPK_MEMORY:
        if (is_dword ? !kp_decimal(text, &v) : !kitty_kib_parse(text, &v))
            return false;
        return v >= 8 && v <= KP_MEMORY_MAX_KIB && (*out = v, 1);
      case KP_PPK_PASSES:
        return kp_decimal(text, &v) && v >= 1 && v <= KP_PASSES_MAX &&
               (*out = v, 1);
      case KP_PPK_TIME:
        return kp_decimal(text, &v) && v >= 1 && v <= KP_TIME_MAX_MS &&
               (*out = v, 1);
      case KP_PPK_PARALLELISM:
        return kp_decimal(text, &v) && v >= 1 && v <= KP_PARALLELISM_MAX &&
               (*out = v, 1);
      default:                       /* the Key... switches */
        return kp_decimal(text, &v) && v <= 1 && (*out = v, 1);
    }
}

void kitty_keypolicy_put(kitty_keypolicy *kp, int which, int root,
                         const char *text, bool is_dword, const char *rule)
{
    bool rec = root == KP_ROOT_RECOMMENDED_HKLM ||
               root == KP_ROOT_RECOMMENDED_HKCU;
    kitty_kp_value *slot;
    uint32_t v;
    int r = KP_RULE_MINIMUM;

    if (which < 0 || which >= KP_COUNT || !text || !*text)
        return;                       /* absent: rule alone is no policy */
    if (rec && which >= KP_KEY_REQUIRE_PASSPHRASE)
        return;                       /* requirements: no Recommended */
    slot = rec ? &kp->rec[which] : &kp->mand[which];

    if (!kp_parse(which, text, is_dword, &v)) {
        if (!rec)
            kp_set_invalid(kp, kp_fmt(KT_KPOL_INVALID_FMT, kp_names[which],
                                      kitty_keypolicy_root_text(root),
                                      text));
        return;
    }
    if (kp_rule_names[which] && rule && *rule && !rec) {
        if (kp_ieq(rule, "exact"))
            r = KP_RULE_EXACT;
        else if (!kp_ieq(rule, "minimum")) {
            kp_set_invalid(kp, kp_fmt(KT_KPOL_INVALID_FMT,
                                      kp_rule_names[which],
                                      kitty_keypolicy_root_text(root),
                                      rule));
            return;
        }
    }
    if (!kp_rule_names[which])
        r = KP_RULE_EXACT;            /* exact only */
    if (slot->root != KP_ROOT_NONE)
        return;                       /* the first root wins */
    slot->root = root;
    slot->value = v;
    slot->rule = r;
}

static bool kp_on(const kitty_keypolicy *kp, int which)
{
    return kp->mand[which].root != KP_ROOT_NONE && kp->mand[which].value;
}

static bool kp_set(const kitty_keypolicy *kp, int which)
{
    return kp->mand[which].root != KP_ROOT_NONE;
}

bool kitty_keypolicy_on(const kitty_keypolicy *kp, int which)
{
    return !kp->invalid && kp_on(kp, which);
}

void kitty_keypolicy_finish(kitty_keypolicy *kp)
{
    int i;
    if (kp_set(kp, KP_PPK_VERSION) && kp->mand[KP_PPK_VERSION].value == 2)
        for (i = KP_PPK_ARGON2; i <= KP_PPK_PARALLELISM; i++)
            if (kp_set(kp, i))
                kp_set_invalid(kp, kp_fmt(KT_KPOL_V2_ARGON2_FMT,
                                          kp_names[i]));
    if (kp_set(kp, KP_PPK_PASSES) && kp_set(kp, KP_PPK_TIME))
        kp_set_invalid(kp, kp_fmt("%s", KT_KPOL_PASSES_AND_TIME));
    if (kp_on(kp, KP_KEY_HELLO_ONLY) && !kp_on(kp, KP_KEY_REQUIRE_HELLO))
        kp_set_invalid(kp, kp_fmt("%s", KT_KPOL_HELLOONLY_NEEDS_HELLO));
    if (kp_on(kp, KP_KEY_HELLO_ONLY) &&
        kp_on(kp, KP_KEY_REQUIRE_RECOVERY_CODE))
        kp_set_invalid(kp, kp_fmt("%s", KT_KPOL_HELLOONLY_AND_CODE));
}

void kitty_keypolicy_free(kitty_keypolicy *kp)
{
    free(kp->invalid);
    memset(kp, 0, sizeof(*kp));
}

bool kitty_keypolicy_any(const kitty_keypolicy *kp)
{
    int i;
    if (kp->invalid)
        return true;
    for (i = 0; i < KP_COUNT; i++)
        if (kp_set(kp, i))
            return true;
    return false;
}

bool kitty_keypolicy_fixed(const kitty_keypolicy *kp, int which)
{
    if (which < 0 || which >= KP_COUNT || !kp_set(kp, which))
        return false;
    return kp->mand[which].rule == KP_RULE_EXACT;
}

static void kp_apply(const kitty_kp_value *pv, kitty_kp_params *p,
                     bool raise_only)
{
    const kitty_kp_value *v;
    bool lift;
#define KP_NUM(idx, field) \
    v = &pv[idx]; \
    if (v->root != KP_ROOT_NONE) { \
        lift = !raise_only || v->rule == KP_RULE_EXACT || \
               p->field < v->value; \
        if (lift) p->field = v->value; \
    }
    v = &pv[KP_PPK_VERSION];
    if (v->root != KP_ROOT_NONE)
        p->version = v->value;
    v = &pv[KP_PPK_ARGON2];
    if (v->root != KP_ROOT_NONE)
        p->argon2 = (int)v->value;
    KP_NUM(KP_PPK_MEMORY, mem_kib)
    KP_NUM(KP_PPK_PARALLELISM, parallelism)
    v = &pv[KP_PPK_PASSES];
    if (v->root != KP_ROOT_NONE) {
        if (!raise_only || v->rule == KP_RULE_EXACT || p->passes_auto ||
            p->passes < v->value)
            p->passes = v->value;
        p->passes_auto = false;
    }
    v = &pv[KP_PPK_TIME];
    if (v->root != KP_ROOT_NONE) {
        if (!raise_only || v->rule == KP_RULE_EXACT || !p->passes_auto ||
            p->ms < v->value)
            p->ms = v->value;
        p->passes_auto = true;
    }
#undef KP_NUM
}

void kitty_keypolicy_start(const kitty_keypolicy *kp, kitty_kp_params *p,
                           bool mandatory)
{
    if (!mandatory)
        kp_apply(kp->rec, p, false);
    else if (!kp->invalid)
        kp_apply(kp->mand, p, true);
}

static const char *kp_argon2_text(uint32_t a)
{
    return a == KP_ARGON2I ? "Argon2i" : a == KP_ARGON2D ? "Argon2d" :
           "Argon2id";
}

/* "minimum 1G" / "1G": the policy value as shown in a refusal */
static void kp_policy_value(const kitty_keypolicy *kp, int which,
                            char *buf, size_t len)
{
    const kitty_kp_value *v = &kp->mand[which];
    char num[32];
    switch (which) {
      case KP_PPK_ARGON2:
        snprintf(num, sizeof(num), "%s", kp_argon2_text(v->value));
        break;
      case KP_PPK_MEMORY:
        kitty_kib_format(v->value, num, sizeof(num));
        break;
      case KP_PPK_TIME:
        snprintf(num, sizeof(num), "%u ms", (unsigned)v->value);
        break;
      case KP_PPK_VERSION:
      case KP_PPK_PASSES:
      case KP_PPK_PARALLELISM:
        snprintf(num, sizeof(num), "%u", (unsigned)v->value);
        break;
      default:                       /* the Key... switches */
        snprintf(num, sizeof(num), "%s", KT_KPOL_ENABLED);
        break;
    }
    if (kp_rule_names[which])
        snprintf(buf, len, "%s %s", v->rule == KP_RULE_EXACT ?
                 KT_KPOL_RULE_EXACT : KT_KPOL_RULE_MINIMUM, num);
    else
        snprintf(buf, len, "%s", num);
}

static char *kp_refuse(const kitty_keypolicy *kp, int which,
                       const char *what)
{
    char pv[48];
    kp_policy_value(kp, which, pv, sizeof(pv));
    return kp_fmt(KT_KPOL_REFUSED_FMT, kp_names[which],
                  kitty_keypolicy_root_text(kp->mand[which].root), pv, what);
}

/* A number against a minimum/exact policy. */
static bool kp_num_ok(const kitty_kp_value *v, uint32_t have)
{
    if (v->root == KP_ROOT_NONE)
        return true;
    return v->rule == KP_RULE_EXACT ? have == v->value : have >= v->value;
}

char *kitty_keypolicy_check(const kitty_keypolicy *kp,
                            const kitty_kp_save *s)
{
    char what[96];
    int i;

    if (kp->invalid)
        return kp_fmt(KT_KPOL_INVALID_REFUSED_FMT, kp->invalid);

    if (s->format != KP_FMT_PPK) {
        for (i = KP_PPK_VERSION; i <= KP_PPK_PARALLELISM; i++)
            if (kp_set(kp, i))
                return kp_refuse(kp, i, KT_KPOL_WHAT_EXPORT);
        if (kp_on(kp, KP_KEY_REQUIRE_HELLO))
            return kp_refuse(kp, KP_KEY_REQUIRE_HELLO, KT_KPOL_WHAT_EXPORT);
        if (kp_on(kp, KP_KEY_REQUIRE_PASSPHRASE) &&
            (s->format == KP_FMT_TEXT || !s->encrypted))
            return kp_refuse(kp, KP_KEY_REQUIRE_PASSPHRASE,
                             KT_KPOL_WHAT_NO_PASSPHRASE);
        return NULL;
    }

    if (kp_on(kp, KP_KEY_REQUIRE_PASSPHRASE) && !s->encrypted)
        return kp_refuse(kp, KP_KEY_REQUIRE_PASSPHRASE,
                         KT_KPOL_WHAT_NO_PASSPHRASE);
    if (kp_on(kp, KP_KEY_REQUIRE_HELLO) && !s->hello)
        return kp_refuse(kp, KP_KEY_REQUIRE_HELLO, KT_KPOL_WHAT_NO_HELLO);
    if (kp_on(kp, KP_KEY_HELLO_ONLY) &&
        (s->recovery_pass || s->recovery_code || s->printout))
        return kp_refuse(kp, KP_KEY_HELLO_ONLY, KT_KPOL_WHAT_RECOVERY);
    if (kp_on(kp, KP_KEY_REQUIRE_RECOVERY_CODE) && s->hello &&
        !s->recovery_code)
        return kp_refuse(kp, KP_KEY_REQUIRE_RECOVERY_CODE,
                         KT_KPOL_WHAT_PRINTOUT);

    if (!s->encrypted || !s->params)
        return NULL;                  /* point 8: no passphrase, no Argon2 */
    if (!kp_num_ok(&kp->mand[KP_PPK_VERSION], s->params->version)) {
        snprintf(what, sizeof(what), KT_KPOL_WHAT_VERSION_FMT,
                 s->params->version);
        return kp_refuse(kp, KP_PPK_VERSION, what);
    }
    if (s->params->version < 3) {
        /* PPK version 2 has no Argon2: refused under any Argon2 policy */
        for (i = KP_PPK_ARGON2; i <= KP_PPK_PARALLELISM; i++)
            if (kp_set(kp, i))
                return kp_refuse(kp, i, KT_KPOL_WHAT_V2_NO_ARGON2);
        return NULL;
    }
    if (kp_set(kp, KP_PPK_ARGON2) &&
        (uint32_t)s->params->argon2 != kp->mand[KP_PPK_ARGON2].value) {
        snprintf(what, sizeof(what), KT_KPOL_WHAT_ARGON2_FMT,
                 kp_argon2_text((uint32_t)s->params->argon2));
        return kp_refuse(kp, KP_PPK_ARGON2, what);
    }
    if (!kp_num_ok(&kp->mand[KP_PPK_MEMORY], s->params->mem_kib)) {
        char m[24];
        kitty_kib_format(s->params->mem_kib, m, sizeof(m));
        snprintf(what, sizeof(what), KT_KPOL_WHAT_MEMORY_FMT, m);
        return kp_refuse(kp, KP_PPK_MEMORY, what);
    }
    if (kp_set(kp, KP_PPK_PASSES)) {
        if (s->params->passes_auto)
            return kp_refuse(kp, KP_PPK_PASSES, KT_KPOL_WHAT_UNIT_MS);
        if (!kp_num_ok(&kp->mand[KP_PPK_PASSES], s->params->passes)) {
            snprintf(what, sizeof(what), KT_KPOL_WHAT_PASSES_FMT,
                     (unsigned)s->params->passes);
            return kp_refuse(kp, KP_PPK_PASSES, what);
        }
    }
    if (kp_set(kp, KP_PPK_TIME)) {
        if (!s->params->passes_auto)
            return kp_refuse(kp, KP_PPK_TIME, KT_KPOL_WHAT_UNIT_PASSES);
        if (!kp_num_ok(&kp->mand[KP_PPK_TIME], s->params->ms)) {
            snprintf(what, sizeof(what), KT_KPOL_WHAT_TIME_FMT,
                     (unsigned)s->params->ms);
            return kp_refuse(kp, KP_PPK_TIME, what);
        }
    }
    if (!kp_num_ok(&kp->mand[KP_PPK_PARALLELISM], s->params->parallelism)) {
        snprintf(what, sizeof(what), KT_KPOL_WHAT_PARALLELISM_FMT,
                 (unsigned)s->params->parallelism);
        return kp_refuse(kp, KP_PPK_PARALLELISM, what);
    }
    return NULL;
}

#ifndef _WIN32
/* No registry: no policy. */
void kitty_keypolicy_read(kitty_keypolicy *kp)
{
    memset(kp, 0, sizeof(*kp));
}
#endif

void kitty_keypolicy_recovery_cost(const kitty_keypolicy *kp,
                                   uint32_t *mem_kib, uint32_t *passes,
                                   uint32_t *parallelism, uint32_t *time_ms)
{
    const kitty_kp_value *v;
    *time_ms = 0;
    if (kp->invalid)
        return;
    v = &kp->mand[KP_PPK_MEMORY];
    if (v->root != KP_ROOT_NONE &&
        (v->rule == KP_RULE_EXACT || *mem_kib < v->value))
        *mem_kib = v->value;
    v = &kp->mand[KP_PPK_PASSES];
    if (v->root != KP_ROOT_NONE &&
        (v->rule == KP_RULE_EXACT || *passes < v->value))
        *passes = v->value;
    v = &kp->mand[KP_PPK_PARALLELISM];
    if (v->root != KP_ROOT_NONE)
        *parallelism = v->value;
    v = &kp->mand[KP_PPK_TIME];
    if (v->root != KP_ROOT_NONE)
        *time_ms = v->value;
}
