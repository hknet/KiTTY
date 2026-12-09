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

/* id below the warning line of list l of the baseline */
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

/* id below the session's own warning line in list l */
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
