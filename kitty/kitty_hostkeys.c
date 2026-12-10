/*
 * kitty_hostkeys.c: the stored SSH host keys, listed and described.
 * See kitty_hostkeys.h.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <winsock2.h>   /* before windows.h: putty.h pulls it in further down */
#include <windows.h>

#include "putty.h"
#include "ssh.h"
#include "mpint.h"
#include "storage.h"
#include "kitty_storage.h"
#include "kitty_inifile.h"   /* kitty_store_readonly: readonly=yes */
#include "kitty_hostkeys.h"
#include "kitty_hostkey_blob.h"   /* kitty_hostkey_blob_from_text */
#include "kitty_hostkeys00.h"
#include "kitty_tools.h"


/* ---- the algorithm behind a store id -------------------------------------- */

/* The host-key algorithms KiTTY negotiates (the same set as
 * ssh2_hostkey_algs[] in ssh/transport2.c, whose header drags the whole SSH
 * layer in), matched by the id the store files them under. */
static const ssh_keyalg *alg_for_cache_id(const char *keytype)
{
    static const ssh_keyalg *const algs[] = {
        &ssh_ecdsa_ed25519, &ssh_ecdsa_ed448,
        &ssh_ecdsa_nistp256, &ssh_ecdsa_nistp384, &ssh_ecdsa_nistp521,
        &ssh_rsa, &ssh_dsa,
        &ssh_mldsa44_ed25519, &ssh_mldsa87_p384,
        &ssh_mldsa44_ed25519_openssh,
    };
    for (size_t i = 0; i < lenof(algs); i++)
        if (!strcmp(algs[i]->cache_id, keytype))
            return algs[i];
    return NULL;
}

/* ---- the stored text -> the public blob: kitty_hostkey_blob.c ----------- */

/* ---- describing one entry -------------------------------------------------- */

/* The last word of a PuTTY fingerprint string, in a fresh buffer; the
 * input is freed. "ssh-rsa 3072 SHA256:abc" -> "SHA256:abc". */
static char *hash_only(char *fp)
{
    const char *sp = strrchr(fp, ' ');
    char *out = dupstr(sp ? sp + 1 : fp);
    sfree(fp);
    return out;
}

static void describe_into(struct kitty_hostkey_entry *e, const char *text)
{
    const ssh_keyalg *alg = alg_for_cache_id(e->keytype);
    strbuf *blob = kitty_hostkey_blob_from_text(e->keytype, text);

    e->type_display = dupstr(alg ? alg->ssh_id : e->keytype);
    e->bits = 0;
    e->sha256 = dupstr("");
    e->md5 = dupstr("");
    if (blob) {
        ptrlen pl = ptrlen_from_strbuf(blob);
        char *fp;
        if (alg) {
            int bits = ssh_key_public_bits(alg, pl);
            /* Edwards keys: PuTTY counts the curve's field bits (255,
             * 448); ssh-keygen counts the encoded point (256, 456). The
             * columns are compared against ssh-keygen, so follow it. */
            if (alg == &ssh_ecdsa_ed25519) bits = 256;
            else if (alg == &ssh_ecdsa_ed448) bits = 456;
            e->bits = bits > 0 ? bits : 0;
        }
        /* PuTTY's fingerprint reads "ssh-rsa 3072 SHA256:...": keep only
         * the hash, the type and bits have their own columns. */
        fp = ssh2_fingerprint_blob(pl, SSH_FPTYPE_SHA256);
        if (fp) { sfree(e->sha256); e->sha256 = hash_only(fp); }
        fp = ssh2_fingerprint_blob(pl, SSH_FPTYPE_MD5);
        if (fp) { sfree(e->md5); e->md5 = hash_only(fp); }
        strbuf_free(blob);
    }
}

const char *const *kitty_hostkey_scan_types(int *n)
{
    static const char *const types[] = {
        "ssh-ed25519", "ecdsa-sha2-nistp256", "ecdsa-sha2-nistp384",
        "ecdsa-sha2-nistp521", "rsa2", "ssh-ed448", "dss",
        "ssh-mldsa44-ed25519", "ssh-mldsa87-p384",
        "ssh-mldsa44-ed25519@openssh.com",
    };
    *n = (int)lenof(types);
    return types;
}

void kitty_hostkey_describe_text(const char *keytype, const char *text,
                                 struct kitty_hostkey_entry *e)
{
    e->keytype = dupstr(keytype);
    describe_into(e, text);
}

char *kitty_hostkey_describe(const struct kitty_hostkey_entry *e)
{
    return dupprintf("%s:%d  %s  %d  %s  %s", e->host, e->port, e->type_display,
                     e->bits, e->sha256[0] ? e->sha256 : "-",
                     e->md5[0] ? e->md5 : "-");
}

char *kitty_hostkey_now_iso(void)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    return dupprintf("%04d-%02d-%02dT%02d:%02d:%02d", st.wYear, st.wMonth,
                     st.wDay, st.wHour, st.wMinute, st.wSecond);
}

/* ---- enumeration ----------------------------------------------------------- */

/* "<keytype>@<port>:<escaped host>" (key 1) or "<keytype>#<n>@<port>:<escaped
 * host>" (key n of the type, kitty_storage.h) -> the pieces. false for
 * anything else (an old-style name without '@', or a stamp). */
static bool parse_store_name(const char *name, char **keytype, int *nth,
                             int *port, char **host)
{
    const char *at = strchr(name, '@'), *colon, *hash;
    size_t tlen;
    strbuf *sb;
    if (!at) return false;
    colon = strchr(at + 1, ':');
    if (!colon) return false;
    {
        /* a stamp name ends in :first / :when - the key's own name does not */
        size_t len = strlen(name);
        if ((len > 6 && !strcmp(name + len - 6, KITTY_HOSTKEY_STAMP_FIRST)) ||
            (len > 5 && !strcmp(name + len - 5, KITTY_HOSTKEY_STAMP_WHEN)))
            return false;
    }
    hash = memchr(name, '#', (size_t)(at - name));
    *nth = 1;
    if (hash) {
        *nth = atoi(hash + 1);
        if (*nth < 2 || *nth > KITTY_HOSTKEY_SLOTS)
            return false;               /* not a name this store writes */
    }
    tlen = hash ? (size_t)(hash - name) : (size_t)(at - name);
    *keytype = snewn(tlen + 1, char);
    memcpy(*keytype, name, tlen);
    (*keytype)[tlen] = '\0';
    *port = atoi(at + 1);
    sb = strbuf_new();
    unescape_registry_key(colon + 1, sb);
    *host = strbuf_to_str(sb);
    return true;
}

static struct kitty_hostkey_entry *list_add(struct kitty_hostkey_list *l)
{
    struct kitty_hostkey_entry *e;
    sgrowarray(l->items, l->alloc, l->n);
    e = &l->items[l->n++];
    memset(e, 0, sizeof(*e));
    return e;
}

/* Each entry's "of": the keys of its type for its host and port. */
static void count_of_type(struct kitty_hostkey_list *l)
{
    for (int i = 0; i < l->n; i++) {
        struct kitty_hostkey_entry *e = &l->items[i];
        e->of = 0;
        for (int j = 0; j < l->n; j++) {
            const struct kitty_hostkey_entry *f = &l->items[j];
            if (f->port == e->port && !strcmp(f->keytype, e->keytype) &&
                !strcmp(f->host, e->host))
                e->of++;
        }
    }
}

static struct kitty_hostkey_list *hostkeys_enumerate(void);

struct kitty_hostkey_list *kitty_hostkeys_enumerate(void)
{
    struct kitty_hostkey_list *l = hostkeys_enumerate();
    count_of_type(l);
    return l;
}

static struct kitty_hostkey_list *hostkeys_enumerate(void)
{
    struct kitty_hostkey_list *l = snew(struct kitty_hostkey_list);
    memset(l, 0, sizeof(*l));

    if (store_is_file()) {
        char *dir = portable_item_path("SshHostKeys", "");
        char *pattern;
        WIN32_FIND_DATAA fd;
        HANDLE h;
        if (!dir) return l;
        pattern = dupcat(dir, "*");
        h = FindFirstFileA(pattern, &fd);
        sfree(pattern);
        if (h != INVALID_HANDLE_VALUE) {
            do {
                char *keytype, *host, *text, *stamp, *raw;
                int port, nth;
                if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
                /* KiTTY (hknet/KiTTY#56): with [KiTTY] hostkeyextension
                 * every host-key file - stamps included - ends in it, and
                 * the readers append it again. A file without it is listed
                 * too (reading it renames it, kitty_storage.c) unless its
                 * twin with the ending is there, which is the one read. */
                {
                    const char *ks = kitty_hostkey_suffix();
                    size_t fl = strlen(fd.cFileName), sl = strlen(ks);
                    if (sl) {
                        if (fl > sl && !stricmp(fd.cFileName + fl - sl, ks)) {
                            fd.cFileName[fl - sl] = '\0';
                        } else {
                            char *twin = dupprintf("%s%s%s", dir, fd.cFileName, ks);
                            DWORD a = GetFileAttributesA(twin);
                            sfree(twin);
                            if (a != INVALID_FILE_ATTRIBUTES)
                                continue;
                        }
                    }
                }
                /* File names are the store names MUNGED (ksf_munge); the
                 * readers munge again, so they take the raw name. */
                raw = ksf_unmunge(fd.cFileName);
                if (!parse_store_name(raw, &keytype, &nth, &port, &host)) { sfree(raw); continue; }
                text = portable_read_text_file("SshHostKeys", raw);
                if (text) {
                    struct kitty_hostkey_entry *e = list_add(l);
                    char *n1 = dupcat(raw, KITTY_HOSTKEY_STAMP_FIRST);
                    char *n2 = dupcat(raw, KITTY_HOSTKEY_STAMP_WHEN);
                    e->host = host; e->port = port; e->keytype = keytype;
                    e->nth = nth;
                    describe_into(e, text);
                    stamp = portable_read_text_file("SshHostKeys", n1);
                    e->first_seen = stamp ? stamp : dupstr("");
                    stamp = portable_read_text_file("SshHostKeys", n2);
                    if (!stamp) {
                        /* No stamp yet: the file's own write time gives it. */
                        FILETIME lt; SYSTEMTIME st;
                        FileTimeToLocalFileTime(&fd.ftLastWriteTime, &lt);
                        FileTimeToSystemTime(&lt, &st);
                        stamp = dupprintf("%04d-%02d-%02dT%02d:%02d:%02d", st.wYear,
                                          st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
                    }
                    e->last_written = stamp;
                    sfree(n1); sfree(n2);
                    sfree(text);
                } else {
                    sfree(keytype); sfree(host);
                }
                sfree(raw);
            } while (FindNextFileA(h, &fd));
            FindClose(h);
        }
        sfree(dir);
        return l;
    }

    {
        HKEY key = open_regkey_ro(HKEY_CURRENT_USER, kitty_reg_hostkeys());
        char name[16384];
        DWORD idx = 0, len;
        if (!key) return l;
        while (1) {
            char *keytype, *host, *text;
            int port, nth;
            len = lenof(name);
            if (RegEnumValueA(key, idx, name, &len, NULL, NULL, NULL, NULL) != ERROR_SUCCESS)
                break;
            idx++;
            if (!parse_store_name(name, &keytype, &nth, &port, &host)) continue;
            text = get_reg_sz(key, name);
            if (text) {
                struct kitty_hostkey_entry *e = list_add(l);
                char *n1 = dupcat(name, KITTY_HOSTKEY_STAMP_FIRST);
                char *n2 = dupcat(name, KITTY_HOSTKEY_STAMP_WHEN);
                char *stamp;
                e->host = host; e->port = port; e->keytype = keytype;
                e->nth = nth;
                describe_into(e, text);
                stamp = get_reg_sz(key, n1);
                e->first_seen = stamp ? stamp : dupstr("");
                stamp = get_reg_sz(key, n2);
                e->last_written = stamp ? stamp : dupstr("");
                sfree(n1); sfree(n2);
                sfree(text);
            } else {
                sfree(keytype); sfree(host);
            }
        }
        close_regkey(key);
    }
    return l;
}

void kitty_hostkeys_free(struct kitty_hostkey_list *l)
{
    if (!l) return;
    for (int i = 0; i < l->n; i++) {
        struct kitty_hostkey_entry *e = &l->items[i];
        sfree(e->host); sfree(e->keytype); sfree(e->type_display);
        sfree(e->sha256); sfree(e->md5); sfree(e->first_seen); sfree(e->last_written);
    }
    sfree(l->items);
    sfree(l);
}

/* ---- deleting -------------------------------------------------------------- */

bool kitty_hostkey_delete(const char *host, int port, const char *keytype)
{
    /* readonly=yes: the keys stay (kitty_hostkey_type_delete) */
    return kitty_hostkey_type_delete(host, port, keytype);
}

bool kitty_hostkey_delete_nth(const char *host, int port, const char *keytype,
                              int nth)
{
    return kitty_hostkey_slot_delete(host, port, keytype, nth);
}

/* ---- the host key update (kitty_hostkeys00.h) ------------------------------ */

static bool hk00_readonly(void)
{
    return kitty_store_readonly() != 0;
}

static int hk00_count(const char *host, int port, const char *keytype)
{
    return kitty_hostkey_slot_count(host, port, keytype);
}

static char *hk00_text(const char *host, int port, const char *keytype, int n)
{
    return kitty_hostkey_slot_read(host, port, keytype, n, "");
}

/* Key n's fingerprint, "ssh-ed25519 255 SHA256:..." as ssh2_fingerprint
 * gives it. NULL when nothing is stored or the text does not parse. */
static char *hk00_fingerprint(const char *host, int port, const char *keytype,
                              int n)
{
    char *text = kitty_hostkey_slot_read(host, port, keytype, n, ""), *fp = NULL;
    if (text) {
        strbuf *blob = kitty_hostkey_blob_from_text(keytype, text);
        if (blob) {
            fp = ssh2_fingerprint_blob(ptrlen_from_strbuf(blob), SSH_FPTYPE_DEFAULT);
            strbuf_free(blob);
        }
        sfree(text);
    }
    return fp;
}

static char *hk00_first_seen(const char *host, int port, const char *keytype,
                             int n)
{
    return kitty_hostkey_slot_read(host, port, keytype, n,
                                   KITTY_HOSTKEY_STAMP_FIRST);
}

static char *hk00_last_written(const char *host, int port, const char *keytype,
                               int n)
{
    return kitty_hostkey_slot_read(host, port, keytype, n,
                                   KITTY_HOSTKEY_STAMP_WHEN);
}

static void hk00_store(const char *host, int port, const char *keytype, int n,
                       const char *key)
{
    kitty_hostkey_slot_write(host, port, keytype, n, key);
}

/* A pin's text (the after-the-last-space part of a fingerprint, as
 * ssh/common.c compares it) against the stored keys of the type. */
static bool hk00_pin_matches_stored(const char *pin, const char *host,
                                    int port, const char *keytype)
{
    static const FingerprintType fptypes[] = {
        SSH_FPTYPE_SHA256, SSH_FPTYPE_MD5,
    };
    int count = kitty_hostkey_slot_count(host, port, keytype);
    bool found = false;
    for (int n = 1; n <= count && !found; n++) {
        char *text = kitty_hostkey_slot_read(host, port, keytype, n, "");
        strbuf *blob = text ? kitty_hostkey_blob_from_text(keytype, text) : NULL;
        for (size_t f = 0; blob && f < lenof(fptypes) && !found; f++) {
            char *fp = ssh2_fingerprint_blob(ptrlen_from_strbuf(blob), fptypes[f]);
            const char *hash = strrchr(fp, ' ');
            hash = hash ? hash + 1 : fp;
            found = !strcmp(hash, pin);
            sfree(fp);
        }
        if (blob) strbuf_free(blob);
        sfree(text);
    }
    return found;
}

/* One manual host key (a pin) is of this type: a full key whose blob
 * carries the type, or a fingerprint of a stored key of the type for host
 * and port. A fingerprint without a stored key: of no type. */
static bool hk00_pin_is(const char *pin, const char *host, int port,
                        const char *keytype)
{
    bool fingerprint = strstartswith(pin, "SHA256:") ||
                       (strlen(pin) == 16*3 - 1 && pin[2] == ':');
    if (!fingerprint) {
        strbuf *blob = base64_decode_sb(ptrlen_from_asciz(pin));
        BinarySource src[1];
        BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(blob));
        ptrlen name = get_string(src);
        const ssh_keyalg *alg = get_err(src) ? NULL : find_pubkey_alg_len(name);
        bool same = alg && alg->cache_id && !strcmp(alg->cache_id, keytype);
        strbuf_free(blob);
        return same;
    }
    return hk00_pin_matches_stored(pin, host, port, keytype);
}

/* The session's manual host keys (CONF_ssh_manual_hostkeys) hold a key of
 * this type (hk00_pin_is). */
static bool hk00_pinned(Conf *conf, const char *host, int port,
                        const char *keytype)
{
    const char *pin;
    for (int i = 0;
         (pin = conf_get_str_nthstrkey(conf, CONF_ssh_manual_hostkeys, i)) != NULL;
         i++)
        if (hk00_pin_is(pin, host, port, keytype))
            return true;
    return false;
}

/* the pin migration (ssh/transport2.c): the saved session read and
 * written as Save does */
static bool hk00_session_load(const char *session, Conf *conf)
{
    return load_settings(session, conf);
}

static char *hk00_session_save(const char *session, Conf *conf)
{
    return save_settings(session, conf);
}

const struct kitty_hk00_store kitty_hostkeys_hk00_store = {
    hk00_readonly, hk00_count, hk00_text, hk00_fingerprint, hk00_first_seen,
    hk00_last_written, hk00_store, kitty_hostkey_delete_nth, hk00_pinned,
    hk00_pin_is, hk00_session_load, hk00_session_save,
};
