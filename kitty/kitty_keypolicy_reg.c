/*
 * kitty_keypolicy_reg.c - the key file policies from the registry:
 * HKLM, then HKCU, Software\Policies\kapper.net\KiTTY++ (mandatory) and
 * its Recommended subkey (start values), read through the settings module
 * (kitty_settings_policy_value_dup). Each policy is one unit: value and
 * rule from the first root holding the value (kitty_keypolicy.c). Also
 * the Windows Event Log record 909 of a refusal (kitty_keypolicy_report).
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "kitty_keypolicy.h"
#include "kitty_globalsettings.h"
#include "kitty_winevent.h"   /* kitty_wev_suite: a refusal (909) */

void kitty_keypolicy_report(const char *program, const char *path,
                            const char *refusal)
{
    const char *vals[3];
    vals[0] = program ? program : "";
    vals[1] = path ? path : "";
    vals[2] = refusal ? refusal : "";
    kitty_wev_suite(KITTY_EV_KEY_POLICY_REFUSED, EVENTLOG_WARNING_TYPE,
                    "program path reason", vals, 3);
}

/* The value as text (REG_DWORD: its decimal number). NULL: absent or an
 * empty REG_SZ. Another type: "(registry type N)", which no policy
 * accepts. */
static char *kp_reg_text(int user, int recommended, const char *name,
                         bool *is_dword)
{
    unsigned long type = 0, len = 0;
    char *v = kitty_settings_policy_value_dup(user, recommended, name,
                                              &type, &len);
    char *buf;
    *is_dword = false;
    if (!v)
        return NULL;
    if (type == REG_DWORD && len == sizeof(DWORD)) {
        DWORD d = 0;
        memcpy(&d, v, sizeof(d));
        free(v);
        buf = malloc(16);
        if (buf)
            snprintf(buf, 16, "%lu", (unsigned long)d);
        *is_dword = true;
        return buf;
    }
    if (type != REG_SZ) {
        free(v);
        buf = malloc(32);
        if (buf)
            snprintf(buf, 32, "(registry type %lu)", type);
        return buf;
    }
    if (!v[0]) {
        free(v);
        return NULL;
    }
    return v;
}

static void kp_reg_root(kitty_keypolicy *kp, int user, int recommended,
                        int kproot)
{
    int i;
    for (i = 0; i < KP_COUNT; i++) {
        bool dw = false, rdw = false;
        const char *rn = kitty_keypolicy_rule_name(i);
        char *v = kp_reg_text(user, recommended, kitty_keypolicy_name(i),
                              &dw);
        char *r = rn ? kp_reg_text(user, recommended, rn, &rdw) : NULL;
        kitty_keypolicy_put(kp, i, kproot, v, dw, r);
        free(v);
        free(r);
    }
}

void kitty_keypolicy_read(kitty_keypolicy *kp)
{
    memset(kp, 0, sizeof(*kp));
    kp_reg_root(kp, 0, 0, KP_ROOT_HKLM);
    kp_reg_root(kp, 1, 0, KP_ROOT_HKCU);
    kp_reg_root(kp, 0, 1, KP_ROOT_RECOMMENDED_HKLM);
    kp_reg_root(kp, 1, 1, KP_ROOT_RECOMMENDED_HKCU);
    kitty_keypolicy_finish(kp);
}
