/*
 * kitty_algbaseline.c: the algorithm baseline (kitty_algbaseline.h).
 */
#include "putty.h"
#include "kitty_algbaseline.h"

bool (*kitty_algbaseline_hook)(int key, int *out, int n) = NULL;

#define KAB_N 4
#define KAB_MAXLEN 32                /* more than any of the four lists */

static const struct { int key, n, warn; } kab_lists[KAB_N] = {
    { CONF_ssh_cipherlist, CIPHER_MAX, CIPHER_WARN },
    { CONF_ssh_maclist,    MAC_MAX,    MAC_WARN },
    { CONF_ssh_kexlist,    KEX_MAX,    KEX_WARN },
    { CONF_ssh_hklist,     HK_MAX,     HK_WARN },
};

static bool kab_on = false;
static int kab_list[KAB_N][KAB_MAXLEN];

static int kab_index(int key)
{
    for (int l = 0; l < KAB_N; l++)
        if (kab_lists[l].key == key)
            return l;
    return -1;
}

void kitty_algbaseline_refresh(void)
{
    bool on = kitty_algbaseline_hook != NULL;
    for (int l = 0; l < KAB_N && on; l++)
        on = kitty_algbaseline_hook(kab_lists[l].key, kab_list[l],
                                    kab_lists[l].n);
    kab_on = on;
}

bool kitty_algbaseline_on(void)
{
    return kab_on;
}

/* id below the "warn below here" entry of list l of the baseline */
static bool kab_below(int l, int id)
{
    for (int i = 0; i < kab_lists[l].n; i++) {
        if (kab_list[l][i] == kab_lists[l].warn)
            break;
        if (kab_list[l][i] == id)
            return false;
    }
    return id != kab_lists[l].warn;
}

/* id below the session's own "warn below here" entry in list l */
static bool kab_session_below(Conf *conf, int l, int id)
{
    for (int i = 0; i < kab_lists[l].n; i++) {
        int v = conf_get_int_int(conf, kab_lists[l].key, i);
        if (v == kab_lists[l].warn)
            return true;
        if (v == id)
            return false;
    }
    return true;
}

bool kitty_alglist_forced(Conf *conf, int key, int id)
{
    int l = kab_index(key);
    if (l < 0 || !kab_on || id == kab_lists[l].warn)
        return false;
    return kab_below(l, id) && !kab_session_below(conf, l, id);
}

int kitty_alglist_get(Conf *conf, int key, int i)
{
    int l = kab_index(key), n, warn, pos = 0;
    bool past;

    if (l < 0 || !kab_on)
        return conf_get_int_int(conf, key, i);
    n = kab_lists[l].n;
    warn = kab_lists[l].warn;
    /* above: the session's entries above its line that the baseline
     * keeps above, in the session's order */
    past = false;
    for (int j = 0; j < n; j++) {
        int v = conf_get_int_int(conf, key, j);
        if (v == warn) {
            past = true;
            continue;
        }
        if (past || kab_below(l, v))
            continue;
        if (pos++ == i)
            return v;
    }
    if (pos++ == i)
        return warn;
    /* below: the rest, in the session's order */
    past = false;
    for (int j = 0; j < n; j++) {
        int v = conf_get_int_int(conf, key, j);
        if (v == warn) {
            past = true;
            continue;
        }
        if (!past && !kab_below(l, v))
            continue;
        if (pos++ == i)
            return v;
    }
    return conf_get_int_int(conf, key, i);   /* not reached */
}

const char *kitty_hostkey_type_name(const char *type)
{
    static const struct { const char *id, *name; } names[] = {
        { "ssh-ed25519", "Ed25519" },
        { "ssh-ed448", "Ed448" },
        { "ecdsa-sha2-nistp256", "ECDSA P-256" },
        { "ecdsa-sha2-nistp384", "ECDSA P-384" },
        { "ecdsa-sha2-nistp521", "ECDSA P-521" },
        { "rsa2", "RSA" },
        { "ssh-rsa", "RSA" },
        { "rsa-sha2-256", "RSA" },
        { "rsa-sha2-512", "RSA" },
        { "dss", "DSA" },
        { "ssh-dss", "DSA" },
        { "ssh-mldsa44-ed25519", "ML-DSA-44 + Ed25519" },
        { "ssh-mldsa44-ed25519@openssh.com",
          "ML-DSA-44 + Ed25519 (OpenSSH 10.4/10.5)" },
        { "ssh-mldsa87-p384", "ML-DSA-87 + ECDSA P-384" },
    };
    if (!type)
        return "";
    for (size_t i = 0; i < lenof(names); i++)
        if (!strcmp(type, names[i].id))
            return names[i].name;
    return type;
}

char *kitty_hostkey_fp_named(const char *fp)
{
    size_t n = strcspn(fp, " ");
    char *type = dupprintf("%.*s", (int)n, fp);
    char *out = dupprintf("%s%s", kitty_hostkey_type_name(type), fp + n);
    sfree(type);
    return out;
}
