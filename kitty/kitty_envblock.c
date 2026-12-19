/*
 * kitty_envblock.c - see kitty_envblock.h.
 */
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

#include "kitty_envblock.h"

#define KEB_WSLENV L"WSLENV"

typedef struct keb_entry {
    const wchar_t *name;      /* points into a source string */
    size_t namelen;
    const wchar_t *value;     /* NUL-terminated, NULL = no '=' */
} keb_entry;

/* Case-insensitive, ordinal: the order Windows expects in a block. An own
 * compare, no CompareStringOrdinal: the 32-bit kitty.exe starts on XP. */
static int keb_cmp_n(const wchar_t *a, size_t alen,
                     const wchar_t *b, size_t blen)
{
    size_t i;
    for (i = 0; i < alen && i < blen; i++) {
        wint_t ca = towupper(a[i]), cb = towupper(b[i]);
        if (ca != cb)
            return ca < cb ? -1 : 1;
    }
    return alen == blen ? 0 : alen < blen ? -1 : 1;
}

static int keb_same(const wchar_t *a, size_t alen, const wchar_t *b)
{
    return keb_cmp_n(a, alen, b, wcslen(b)) == 0;
}

static int keb_entry_cmp(const void *pa, const void *pb)
{
    const keb_entry *a = (const keb_entry *)pa, *b = (const keb_entry *)pb;
    return keb_cmp_n(a->name, a->namelen, b->name, b->namelen);
}

static int keb_valid_name(const wchar_t *n)
{
    return n && *n && !wcschr(n, L'=');
}

/* The name of an inherited entry: up to the first '=' after its first
 * character ("=C:=C:\x" is the entry of drive C:, name "=C:"). */
static size_t keb_name_len(const wchar_t *entry)
{
    const wchar_t *eq = *entry ? wcschr(entry + 1, L'=') : NULL;
    return eq ? (size_t)(eq - entry) : wcslen(entry);
}

/* Is name (len) in WSLENV's list ("A/u:B:C/p")? */
static int keb_wslenv_has(const wchar_t *list, const wchar_t *name)
{
    const wchar_t *p = list;
    size_t nlen = wcslen(name);
    while (p && *p) {
        const wchar_t *end = wcschr(p, L':');
        size_t len = end ? (size_t)(end - p) : wcslen(p);
        const wchar_t *slash = p;
        size_t elen = 0;
        while (elen < len && slash[elen] != L'/')
            elen++;
        if (keb_cmp_n(p, elen, name, nlen) == 0)
            return 1;
        p = end ? end + 1 : NULL;
    }
    return 0;
}

static int keb_listed(const wchar_t *name, size_t namelen,
                      const wchar_t *const *names, size_t n)
{
    size_t i;
    for (i = 0; i < n; i++)
        if (keb_valid_name(names[i]) && keb_same(name, namelen, names[i]))
            return 1;
    return 0;
}

wchar_t *kitty_envblock_new(const wchar_t *inherited,
                            const wchar_t *const *set_names,
                            const wchar_t *const *set_values, size_t nset,
                            const wchar_t *const *del_names, size_t ndel,
                            size_t *len_out)
{
    const wchar_t *p, *wsl_base = NULL;
    size_t ninh = 0, nout = 0, i, total = 0, wsl_extra = 0;
    keb_entry *out = NULL;
    wchar_t *wslenv = NULL, *block = NULL, *w;
    int session_wsl = 0, any_set = 0;

    if (len_out)
        *len_out = 0;
    if (nset == 0 && ndel == 0)
        return NULL;

    for (p = inherited; p && *p; p += wcslen(p) + 1)
        ninh++;

    /* WSLENV: the session's own, else the inherited one */
    for (i = 0; i < nset; i++)
        if (keb_valid_name(set_names[i]) &&
            keb_same(KEB_WSLENV, wcslen(KEB_WSLENV), set_names[i])) {
            wsl_base = set_values[i] ? set_values[i] : L"";
            session_wsl = 1;
        }
    /* a session that removes WSLENV: no inherited base */
    if (!session_wsl &&
        !keb_listed(KEB_WSLENV, wcslen(KEB_WSLENV), del_names, ndel))
        for (p = inherited; p && *p; p += wcslen(p) + 1) {
            size_t nl = keb_name_len(p);
            if (keb_same(p, nl, KEB_WSLENV) && p[nl] == L'=')
                wsl_base = p + nl + 1;
        }
    for (i = 0; i < nset; i++) {
        if (!keb_valid_name(set_names[i]) ||
            keb_same(set_names[i], wcslen(set_names[i]), KEB_WSLENV))
            continue;
        any_set = 1;
        if (!keb_wslenv_has(wsl_base, set_names[i]))
            wsl_extra += wcslen(set_names[i]) + 3;   /* ":" "/u" */
    }
    if (any_set || session_wsl) {
        size_t baselen = wsl_base ? wcslen(wsl_base) : 0;
        wslenv = (wchar_t *)malloc((baselen + wsl_extra + 1) *
                                   sizeof(wchar_t));
        if (!wslenv)
            return NULL;
        w = wslenv;
        if (baselen) {
            memcpy(w, wsl_base, baselen * sizeof(wchar_t));
            w += baselen;
        }
        for (i = 0; i < nset; i++) {
            size_t nl, j;
            if (!keb_valid_name(set_names[i]) ||
                keb_same(set_names[i], wcslen(set_names[i]), KEB_WSLENV))
                continue;
            *w = L'\0';
            if (keb_wslenv_has(wslenv, set_names[i]))
                continue;                       /* there, or set twice */
            if (w > wslenv)
                *w++ = L':';
            nl = wcslen(set_names[i]);
            for (j = 0; j < nl; j++)
                *w++ = set_names[i][j];
            *w++ = L'/';
            *w++ = L'u';
        }
        *w = L'\0';
    }

    out = (keb_entry *)calloc(ninh + nset + 1, sizeof(keb_entry));
    if (!out) {
        free(wslenv);
        return NULL;
    }
    /* inherited entries, minus the ones set or removed (and WSLENV, which
     * is rebuilt above) */
    for (p = inherited; p && *p; p += wcslen(p) + 1) {
        size_t nl = keb_name_len(p);
        if (keb_listed(p, nl, set_names, nset) ||
            keb_listed(p, nl, del_names, ndel))
            continue;
        if (wslenv && keb_same(p, nl, KEB_WSLENV))
            continue;
        out[nout].name = p;
        out[nout].namelen = nl;
        out[nout].value = p[nl] == L'=' ? p + nl + 1 : NULL;
        nout++;
    }
    /* the set variables: the last of a name wins, WSLENV as rebuilt */
    for (i = 0; i < nset; i++) {
        size_t j, nl;
        int later = 0;
        if (!keb_valid_name(set_names[i]))
            continue;
        nl = wcslen(set_names[i]);
        if (keb_same(set_names[i], nl, KEB_WSLENV))
            continue;
        for (j = i + 1; j < nset; j++)
            if (keb_valid_name(set_names[j]) &&
                keb_same(set_names[i], nl, set_names[j]))
                later = 1;
        if (later)
            continue;
        out[nout].name = set_names[i];
        out[nout].namelen = nl;
        out[nout].value = set_values[i] ? set_values[i] : L"";
        nout++;
    }
    if (wslenv) {
        out[nout].name = KEB_WSLENV;
        out[nout].namelen = wcslen(KEB_WSLENV);
        out[nout].value = wslenv;
        nout++;
    }
    qsort(out, nout, sizeof(keb_entry), keb_entry_cmp);

    for (i = 0; i < nout; i++)
        total += out[i].namelen + 1 + (out[i].value ? wcslen(out[i].value) : 0)
                 + 1;
    total += 1;                       /* the block's final NUL */
    if (total < 2)
        total = 2;                    /* an empty block: two NULs */
    block = (wchar_t *)malloc(total * sizeof(wchar_t));
    if (block) {
        w = block;
        for (i = 0; i < nout; i++) {
            memcpy(w, out[i].name, out[i].namelen * sizeof(wchar_t));
            w += out[i].namelen;
            *w++ = L'=';
            if (out[i].value) {
                size_t vl = wcslen(out[i].value);
                memcpy(w, out[i].value, vl * sizeof(wchar_t));
                w += vl;
            }
            *w++ = L'\0';
        }
        *w++ = L'\0';
        if (w - block < 2)
            *w++ = L'\0';
        if (len_out)
            *len_out = (size_t)(w - block);
    }
    free(out);
    free(wslenv);
    return block;
}

void kitty_envblock_free(wchar_t *block)
{
    free(block);
}
