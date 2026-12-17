/*
 * KiTTY storage at-rest crypto round-trip regression test.
 *
 * Exercises the real settings API (open/write/read/close/del) through both
 * backends so the behaviour can be compared before/after storage.c
 * refactoring:
 *   - registry backend: Password is stored DPAPI1-wrapped, round-trips to
 *     plaintext, unmarked legacy values pass through verbatim;
 *   - portable file backend: Password is stored MPW2-wrapped under the master
 *     password, wrong-passphrase reads come back empty and the never-wipe
 *     guard re-persists the original blob on the next save;
 *   - a refused wrap (DPAPI failing, injected; the master password locked)
 *     keeps what is stored and reports it, never the plaintext or DPAPI.
 *
 * Touches only a zz-* scratch session in the live hive (deleted afterwards)
 * and a private %TEMP% portable tree (deleted afterwards). The portable test
 * seeds its own Security\ salt+verifier so it never falls through to the real
 * hive's MPW state (mpw_state_get reads the registry when the portable file
 * is absent).
 *
 * readonly=yes (kitty.ini in charge, kitty_inifile.c): every store write -
 * a session save and delete, a host key, the jump list, the state values
 * (kitty_dword_store and the rest), KITTY.RND - leaves a %TEMP% folder store
 * byte-identical, and in registry mode creates nothing below a throwaway
 * base key (Software\KiTTYpp-selftest-ro-<pid>, never the live hive). The
 * kitty.ini in charge is pinned for the whole run: a file of the test's own,
 * or none - never the machine's.
 */

#include <stdio.h>
#include <string.h>

#include "putty.h"   /* pulls in windows.h (winsock2-first) via platform.h */
#include "storage.h"
#include "../kitty/kitty_b64.h"
#include "../kitty/kitty_mpw.h"
#include "../kitty/kitty_oldwin_reg.h"   /* XP: post-XP APIs via oldwin */
#include "../kitty/kitty_pwmem.h"        /* passwords wrapped in memory */
#include "../kitty/kitty_storage.h"
#include "../kitty/kitty_secretstore.h"
#include "../kitty/kitty.h"
#include "../kitty/kitty_inifile.h"   /* readonly=yes: the pin and the gate */
#include "../kitty/kitty_oldwin.h"    /* kitty_temp_path_dup: %TEMP% whole */
#include "../kitty/kitty_crypt.h"     /* cryptpassword: classic KiTTY's stored form */
#include "../kitty/kitty_common.h"    /* mungestr, unmungestr and their _dup forms */
#include "../kitty/kitty_tools.h"
#include "../kitty/kitty_text.h"      /* KT_MPW_*: the refusal messages */
#include <stdint.h>                   /* SIZE_MAX: the 32-bit cases */
#include "../../kitty/kitty_atomicfile.h"   /* kitty_make_folder */

/* KiTTY storage API surface (fork style: declared extern by callers) */

/* app-level error sinks the linked objects expect (console-app style) */
void modalfatalbox(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "FATAL: ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
    exit(2);
}
void nonfatal(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    fprintf(stderr, "nonfatal: ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
}

/*
 * Stubs for the .ktx reader's environment (design doc 8.17).
 *
 * kitty_settings_load.c is application code and reaches for the registry, the ini
 * file and the backend table. None of that is on the path a .ktx parse takes, so
 * these stand in for it - but each one matches the REAL declaration exactly,
 * because a stub with a convenient signature links happily and then lies about
 * what the tested code does.
 *
 * If any of these ever starts being called for real by this test, it should fail
 * loudly rather than return something plausible; that is why the two lookups
 * return "not found" rather than an empty string.
 */

const struct BackendVtable *const backends[] = { NULL };
const int be_default_protocol = 0;
const struct keyvalwhere gsslibkeywords[] = { { "", 0, -1, -1 } };
const int ngsslibs = 0;
Conf *conf = NULL;                  /* the app's active-seat global */
bool conf_launchable(Conf *c) { return true; }
char *get_username(void) { return dupstr("selftest"); }
void burnwcs(wchar_t *s) { if (s) { while (*s) *s++ = 0; } }
int readINI(const char *f, const char *sec, const char *key, char *p, size_t n)
{ return 0; }                       /* "no such ini key" */
/* Deliberately LOUD rather than silent. The .ktx test fixture is not encrypted, so
 * this should never fire - but if someone later adds an encrypted fixture, a quiet
 * stub would swallow the deprecation notice and the test would pass while telling
 * nobody. Printing means it shows up in the run. */
void KittyCliReport(const char *title, const char *text, int warn)
{ printf("  [KittyCliReport] %s\n", title ? title : "(no title)"); }

/* str_rtrim comes from kitty/kitty_tools.c, linked into this test */

static int failures = 0;
static void check(int cond, const char *what)
{
    printf("%s  %s\n", cond ? "ok  " : "FAIL", what);
    if (!cond) failures++;
}

/* ---------- the at-rest base64 (kitty/kitty_b64.c) ---------- */

/* ksec_b64_* is PuTTY's codec behind a malloc'd interface. Every stored
 * DPAPI blob and master-password salt was written by the codec it replaced,
 * so the encoding must be the RFC 4648 one byte for byte, with no line
 * breaks. The decoder must still refuse what is not a whole, clean base64
 * string: a damaged stored secret is caught, never half decoded. */
static void test_b64_codec(void)
{
    static const struct { const char *raw, *b64; } v[] = {
        { "f", "Zg==" }, { "fo", "Zm8=" }, { "foo", "Zm9v" },
        { "foob", "Zm9vYg==" }, { "fooba", "Zm9vYmE=" }, { "foobar", "Zm9vYmFy" },
    };
    static const char *const bad[] = {
        "", "Zg", "Zg=", "Zm9", "Zm9vY",         /* not whole groups of four */
        "Zm9v\n", "Zm9v\r\nZm9v", "Zm\n9v",       /* line breaks */
        "Zm9*", "Zm9v Zm9v", "Zm9v-_==",          /* outside the alphabet */
        "Z===", "====", "Zg==Zg==", "Zm=v",       /* '=' where it cannot be */
    };
    unsigned char all[256], *d;
    char *e, what[96];
    int i, n;

    for (i = 0; i < (int)(sizeof(v) / sizeof(v[0])); i++) {
        e = ksec_b64_encode((const unsigned char *)v[i].raw, (int)strlen(v[i].raw));
        snprintf(what, sizeof(what), "b64 encode \"%s\" -> %s", v[i].raw, v[i].b64);
        check(e && !strcmp(e, v[i].b64), what);
        free(e);
        n = -1;
        d = ksec_b64_decode(v[i].b64, &n);
        snprintf(what, sizeof(what), "b64 decode %s -> \"%s\"", v[i].b64, v[i].raw);
        check(d && n == (int)strlen(v[i].raw) && !memcmp(d, v[i].raw, n), what);
        free(d);
    }
    for (i = 0; i < 256; i++)
        all[i] = (unsigned char)i;
    e = ksec_b64_encode(all, 256);
    check(e && strlen(e) == 344 && !strpbrk(e, "\r\n"),
          "b64 encode of 256 bytes: 344 characters, no line break");
    n = -1;
    d = e ? ksec_b64_decode(e, &n) : NULL;
    check(d && n == 256 && !memcmp(d, all, 256), "b64 round trip of all 256 byte values");
    free(d);
    free(e);
    for (i = 0; i < (int)(sizeof(bad) / sizeof(bad[0])); i++) {
        n = -1;
        d = ksec_b64_decode(bad[i], &n);
        snprintf(what, sizeof(what), "b64 decode refuses \"%s\"", bad[i]);
        check(d == NULL, what);
        free(d);
    }
}

/* ---------- registry backend (DPAPI) ---------- */

#define RSESS   "zz-kitty-selftest-storage"
#define RSECRET "s3cretRegistry123"

static void test_registry(void)
{
    char *err = NULL;
    settings_w *w = open_settings_w(RSESS, &err);
    check(w != NULL, "registry: open_settings_w");
    if (!w) return;
    write_setting_s(w, "HostName", "selftest.example");
    write_setting_s(w, "Password", RSECRET);
    close_settings_w(w);

    char path[600];
    snprintf(path, sizeof(path), "%s\\Sessions\\%s",
             kitty_registry_base(), RSESS);
    char raw[4096]; DWORD sz = sizeof(raw);
    LONG rc = RegGetValueA(HKEY_CURRENT_USER, path, "Password",
                           RRF_RT_REG_SZ, NULL, raw, &sz);
    check(rc == ERROR_SUCCESS, "registry: stored Password value exists");
    check(rc == ERROR_SUCCESS && strncmp(raw, "DPAPI1:", 7) == 0,
          "registry: stored form is DPAPI1-wrapped");
    check(rc == ERROR_SUCCESS && strstr(raw, RSECRET) == NULL,
          "registry: stored form is not plaintext");

    settings_r *r = open_settings_r(RSESS);
    check(r != NULL, "registry: open_settings_r");
    if (r) {
        char *pw = read_setting_s(r, "Password");
        check(pw && !strcmp(pw, RSECRET), "registry: password round-trips");
        if (pw) sfree(pw);
        char *hn = read_setting_s(r, "HostName");
        check(hn && !strcmp(hn, "selftest.example"),
              "registry: hostname round-trips");
        if (hn) sfree(hn);
        close_settings_r(r);
    }

    /* unmarked (legacy) stored value must pass through verbatim */
    HKEY hk;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, path, 0, NULL, 0, KEY_SET_VALUE,
                        NULL, &hk, NULL) == ERROR_SUCCESS) {
        static const char legacy[] = "legacy-plain-pw";
        RegSetValueExA(hk, "Password", 0, REG_SZ,
                       (const BYTE *)legacy, sizeof(legacy));
        RegCloseKey(hk);
        r = open_settings_r(RSESS);
        char *pw = r ? read_setting_s(r, "Password") : NULL;
        check(pw && !strcmp(pw, legacy),
              "registry: unmarked legacy value passes through verbatim");
        if (pw) sfree(pw);
        if (r) close_settings_r(r);
    }

    del_settings(RSESS);
    sz = sizeof(raw);
    rc = RegGetValueA(HKEY_CURRENT_USER, path, "Password",
                      RRF_RT_REG_SZ, NULL, raw, &sz);
    check(rc != ERROR_SUCCESS, "registry: del_settings removed scratch session");
}

/* ---------- portable file backend (master password / MPW2) ---------- */

#define PSESS   "zz-portable-selftest"
#define PSECRET "s3cretPortable123"
#define PPASS   "selftest-master-pw"

/* Every path of this run is built whole (dupprintf) and kept here until
 * the run ends: a test that returns early leaks nothing, none is ever cut,
 * and a %TEMP% that cannot be read ends the run instead of naming a folder
 * from an unfilled buffer. */
static char **st_kept = NULL;
static size_t st_nkept = 0, st_kept_size = 0;

static char *st_keep(char *s)
{
    sgrowarray(st_kept, st_kept_size, st_nkept);
    st_kept[st_nkept++] = s;
    return s;
}

static char *st_path(const char *fmt, ...)
{
    va_list ap;
    char *s;
    va_start(ap, fmt);
    s = dupvprintf(fmt, ap);
    va_end(ap);
    return st_keep(s);
}

static char *st_temp(void)
{
    char *t = kitty_temp_path_dup();
    if (!t) {
        printf("FAIL  GetTempPath failed (%lu)\n",
               (unsigned long)GetLastError());
        exit(1);
    }
    return st_keep(t);
}

static void st_paths_free(void)
{
    while (st_nkept)
        sfree(st_kept[--st_nkept]);
    sfree(st_kept);
    st_kept = NULL;
    st_kept_size = 0;
}

static int write_text(const char *dir, const char *name, const char *val)
{
    char *path;
    path = st_path("%s\\%s", dir, name);
    FILE *fp = fopen(path, "wb");
    if (!fp) return 0;
    fputs(val, fp);
    fputc('\n', fp);
    return fclose(fp) == 0;
}

/* The "Password=..." line of a session file's text, malloc'd, or NULL. */
static char *password_line(const char *buf)
{
    const char *p = buf;
    while (p && *p) {
        if (!strncmp(p, "Password=", 9)) {
            size_t n = strcspn(p, "\r\n");
            char *l = malloc(n + 1);
            if (l) { memcpy(l, p, n); l[n] = '\0'; }
            return l;
        }
        p = strchr(p, '\n');
        if (p) p++;
    }
    return NULL;
}

static char *read_whole_file(const char *path)   /* malloc'd or NULL */
{
    FILE *fp = fopen(path, "rb");
    long len;
    char *buf = NULL;
    if (!fp) return NULL;
    if (!fseek(fp, 0, SEEK_END) && (len = ftell(fp)) >= 0 &&
        !fseek(fp, 0, SEEK_SET)) {
        buf = malloc(len + 1);
        if (buf) {
            if (fread(buf, 1, len, fp) == (size_t)len) buf[len] = '\0';
            else { free(buf); buf = NULL; }
        }
    }
    fclose(fp);
    return buf;
}

static char *file_value(const char *buf, const char *key);   /* below */
static void test_portable(void)
{
    char *tmp, *root, *sess, *sec;
    tmp = st_temp();
    root = st_path("%skitty-selftest-%lu",
             tmp, (unsigned long)GetCurrentProcessId());
    sess = st_path("%s\\Sessions", root);
    sec = st_path("%s\\Security", root);
    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sess, NULL);
    CreateDirectoryA(sec, NULL);

    /* Seed Security\ deterministically with the same primitives the store
     * uses, so this run is independent of the machine's real MPW state. */
    unsigned char salt[KITTY_MPW_SALT_LEN];
    for (int i = 0; i < KITTY_MPW_SALT_LEN; i++)
        salt[i] = (unsigned char)(0x40 + i);
    unsigned char key[KITTY_MPW_DERIVED_LEN];
    kitty_mpw_derive(PPASS, salt, sizeof(salt), key);
    char *ver = kitty_mpw_protect("KiTTY-MPW-verify", key);
    char *saltb64 = ksec_b64_encode(salt, sizeof(salt));
    check(ver && saltb64, "portable: seed salt+verifier built");
    if (!ver || !saltb64) return;
    check(write_text(sec, "MasterPwSalt", saltb64) &&
          write_text(sec, "MasterPwVerifier", ver),
          "portable: Security store seeded");
    free(saltb64);
    sfree(ver);

    kitty_set_session_dir(sess);
    kitty_set_storage_mode(1);
    kitty_set_master_passphrase(PPASS);

    char *err = NULL;
    settings_w *w = open_settings_w(PSESS, &err);
    check(w != NULL, "portable: open_settings_w");
    if (!w) { kitty_set_storage_mode(0); return; }
    write_setting_s(w, "HostName", "portable.example");
    write_setting_s(w, "Password", PSECRET);
    close_settings_w(w);

    char *fpath;
    fpath = st_path("%s\\%s", sess, PSESS);
    char *fbuf = read_whole_file(fpath);
    check(fbuf != NULL, "portable: session file written");
    check(fbuf && strstr(fbuf, "MPW2") != NULL,
          "portable: stored form is MPW2-wrapped");
    check(fbuf && strstr(fbuf, PSECRET) == NULL,
          "portable: stored form is not plaintext");
    {
        /* the seeded store has the cost of 0.85.1.23: a save writes under
         * the store's KDF and does not move the store (only the unlock at
         * start does, test_mpw3_migration) */
        char *pv = fbuf ? file_value(fbuf, "Password") : NULL;
        kmpw_value v;
        int good = pv && kmpw_value_parse(pv, &v) == 1 && !v.kdf.v3 &&
                   !memcmp(v.kdf.salt, salt, KITTY_MPW_SALT_LEN);
        if (pv && good) kmpw_value_free(&v);
        check(good, "portable: a save writes under the store's KDF (16-byte tag)");
        free(pv);
    }
    {
        char *vb = read_whole_file(st_path("%s\\MasterPwVerifier", sec));
        check(vb && !strncmp(vb, "MPW1:", 5),
              "portable: a save does not move the store (the verifier stays)");
        free(vb);
    }
    if (fbuf) free(fbuf);

    /* Wrong master password: reads back empty, never plaintext/garbage.
     * MUST run before any successful MPW2 read in this process: a successful
     * decrypt primes the foreign-key cache (g_mpw_fkey), which deliberately
     * survives kitty_set_master_passphrase and would keep decrypting. */
    kitty_set_master_passphrase("wrong-master-pw");
    settings_r *r = open_settings_r(PSESS);
    check(r != NULL, "portable: open_settings_r");
    if (r) {
        char *pw = read_setting_s(r, "Password");
        check(pw && !pw[0], "portable: wrong master pw reads back empty");
        if (pw) sfree(pw);
        close_settings_r(r);
    }

    /* never-wipe: saving the (empty) in-memory value after a failed decrypt
     * must re-persist the original blob, not clobber it */
    w = open_settings_w(PSESS, &err);
    if (w) {
        write_setting_s(w, "Password", "");
        close_settings_w(w);
    }
    fbuf = read_whole_file(fpath);
    check(fbuf && strstr(fbuf, "MPW2") != NULL,
          "portable: never-wipe kept the undecryptable blob");

    /* A CHANGED password saved while the master password is locked (the
     * supplied one is wrong): the stored line stays as it was, and is never
     * replaced by a DPAPI1 value (it used to be: the save fell back to DPAPI
     * and changed the password's protection without a word). */
    {
        char *before = fbuf ? password_line(fbuf) : NULL;
        char *after = NULL, *fb2;
        w = open_settings_w(PSESS, &err);
        if (w) {
            write_setting_s(w, "Password", "changed-while-locked");
            close_settings_w(w);
        }
        fb2 = read_whole_file(fpath);
        if (fb2) after = password_line(fb2);
        check(before && after && !strcmp(before, after),
              "portable: a password changed while locked keeps the stored line");
        check(fb2 && !strstr(fb2, "DPAPI1:") && !strstr(fb2, "changed-while-locked"),
              "portable: ...and is neither DPAPI1 nor plain");
        free(before); free(after); free(fb2);
    }
    if (fbuf) free(fbuf);

    /* right password: fresh re-derive + verify against the seeded verifier,
     * and proves the never-wipe save above preserved a decryptable blob */
    kitty_set_master_passphrase(PPASS);
    r = open_settings_r(PSESS);
    if (r) {
        char *pw = read_setting_s(r, "Password");
        check(pw && !strcmp(pw, PSECRET),
              "portable: password round-trips after never-wipe save");
        if (pw) sfree(pw);
        close_settings_r(r);
    }

    /* the .ktx / named-proxy wrap helpers use the same backend policy */
    char *blob = kitty_secret_wrap_current_backend("ktx-secret-42");
    char *out = NULL;
    int rv = blob ? kitty_secret_unwrap(blob, &out) : 0;
    check(rv == 1 && out && !strcmp(out, "ktx-secret-42"),
          "portable: wrap/unwrap helper round-trips");
    if (blob) free(blob);
    if (out) free(out);

    /* The unlocked key is kept wrapped in memory (CryptProtectMemory, this
     * process) and unwrapped for each use: every use opens what the others
     * wrapped. */
    {
        static const char *const vals[] = { "k-one", "k-two-longer", "k3" };
        int good = 1;
        for (int i = 0; i < 3; i++) {
            char *b = kitty_secret_wrap_current_backend(vals[i]);
            char *o = NULL;
            int r2 = b ? kitty_secret_unwrap(b, &o) : 0;
            if (!(r2 == 1 && o && !strcmp(o, vals[i]))) good = 0;
            free(b); free(o);
        }
        check(good, "portable: the key kept wrapped in memory opens every value it wrapped");
    }
    /* The hand-off to a child (the key of a running window to the window it
     * starts) carries the derived key itself, wrapped for this logon - not
     * the in-process wrapping, which the child could not open. */
    {
        char tok[80];
        HANDLE fm = kitty_mpw_export_inherit_blob("", tok, sizeof(tok));
        int same = 0;
        check(fm != NULL, "portable: the unlocked key is handed off");
        if (fm) {
            struct {
                unsigned magic, version, wrapped;
                kmpw_kdf kdf;
                unsigned char key[KITTY_MPW_DERIVED_LEN];
            } hb;
            void *v = MapViewOfFile(fm, FILE_MAP_READ, 0, 0, sizeof(hb));
            if (v) {
                memcpy(&hb, v, sizeof(hb));
                UnmapViewOfFile(v);
                if (hb.wrapped) {
                    HMODULE c = LoadLibraryA("crypt32.dll");
                    BOOL (WINAPI *unprot)(LPVOID, DWORD, DWORD) = c
                        ? (BOOL (WINAPI *)(LPVOID, DWORD, DWORD))
                              GetProcAddress(c, "CryptUnprotectMemory")
                        : NULL;
                    if (!unprot || !unprot(hb.key, sizeof(hb.key), 0x02))   /* SAME_LOGON */
                        hb.wrapped = 2;
                }
                /* version 2 (0.85.1.24): the store's KDF travels with
                 * the key - the store moved to the current cost at its
                 * first unlock, so the key is the one the KDF derives
                 * from the passphrase */
                {
                    unsigned char k2[KITTY_MPW_DERIVED_LEN];
                    same = hb.wrapped != 2 && hb.version == 2 &&
                           kitty_mpw_derive_kdf(PPASS, &hb.kdf, k2) &&
                           !memcmp(hb.key, k2, sizeof(k2));
                    smemclr(k2, sizeof(k2));
                }
                smemclr(&hb, sizeof(hb));
            }
            CloseHandle(fm);
        }
        check(same, "portable: the handed-off key is the derived key (version 2, with its KDF)");
    }
    smemclr(key, sizeof(key));

    kitty_set_storage_mode(0);

    /* cleanup the temp tree (known file names only) */
    DeleteFileA(fpath);
    char *p;
    p = st_path("%s\\MasterPwSalt", sec);     DeleteFileA(p);
    p = st_path("%s\\MasterPwVerifier", sec); DeleteFileA(p);
    RemoveDirectoryA(sess);
    RemoveDirectoryA(sec);
    RemoveDirectoryA(root);
}

/* ---------- long settings values (cyd01/KiTTY#541) ----------
 *
 * That report is a session whose Tunnels list covers a whole network - ssh,
 * rdp and vnc per host - which KiTTY then loses: the list comes back blank.
 * PortForwardings is stored as ONE value holding the entire map, so a /24
 * times three protocols is about 19 KB in a single setting. Anything on the
 * path that assumes a "reasonable" line or value length silently truncates
 * it, and a truncated map reads back as no forwardings at all.
 *
 * Both backends are checked with exactly that shape. */
#define LSESS "zz-kitty-selftest-longvalue"

static char *build_big_portfwd(int hosts, int *entries_out)
{
    strbuf *sb = strbuf_new();
    int n = 0;
    for (int h = 1; h <= hosts; h++) {
        put_fmt(sb, "%sL%d=192.168.7.%d:22", n ? "," : "", 10000 + n, h); n++;
        put_fmt(sb, ",L%d=192.168.7.%d:3389", 10000 + n, h); n++;
        put_fmt(sb, ",L%d=192.168.7.%d:5900", 10000 + n, h); n++;
    }
    if (entries_out) *entries_out = n;
    return strbuf_to_str(sb);
}

/* The Proxies folder of the folder store is in the configuration directory
 * (kitty.ini configdir), not in the store root, when the two part - the
 * place kitty_proxy.c reads and writes. The master-password scan went to
 * the store root and missed MPW values there. */
static void test_proxies_dir(void)
{
    char *d;
    kitty_set_session_dir("C:\\qa-store\\elsewhere\\mysess");
    kitty_set_storage_mode(1);
    kitty_set_config_dir("C:\\qa-store\\cfg");
    d = portable_proxies_dir();
    check(d && !strcmp(d, "C:\\qa-store\\cfg\\Proxies"),
          "proxies dir: in the configuration directory when sessions= points elsewhere");
    sfree(d);
    d = portable_config_subdir("Launcher");
    check(d && !strcmp(d, "C:\\qa-store\\cfg\\Launcher"),
          "launcher dir: in the configuration directory, where the launcher writes it");
    sfree(d);
    kitty_set_config_dir("");
    d = portable_proxies_dir();
    check(d && !strcmp(d, "C:\\qa-store\\elsewhere\\mysess\\Proxies"),
          "proxies dir: the store root when no configuration directory is set (tools)");
    sfree(d);
    kitty_set_storage_mode(0);
    kitty_set_session_dir("");
}

static void test_long_values(void)
{
    int entries = 0;
    char *big = build_big_portfwd(254, &entries);
    char *err = NULL;
    char what[160];

    snprintf(what, sizeof(what),
             "long value is %d entries / %d bytes (a /24 of ssh+rdp+vnc)",
             entries, (int)strlen(big));
    check(strlen(big) > 8192, what);

    /* registry backend */
    settings_w *w = open_settings_w(LSESS, &err);
    check(w != NULL, "registry: open_settings_w (long value)");
    if (w) {
        write_setting_s(w, "PortForwardings", big);
        close_settings_w(w);
        settings_r *r = open_settings_r(LSESS);
        char *got = r ? read_setting_s(r, "PortForwardings") : NULL;
        check(got && !strcmp(got, big),
              "registry: full PortForwardings map round-trips");
        if (got && strcmp(got, big))
            printf("      (wrote %d bytes, read back %d)\n",
                   (int)strlen(big), (int)strlen(got));
        if (got) sfree(got);
        if (r) close_settings_r(r);
        del_settings(LSESS);
    }

    /* portable file backend, in its own temp tree */
    {
        char *tmp, *root, *sess, *fpath;
        tmp = st_temp();
        root = st_path("%skitty-selftest-long-%lu",
                 tmp, (unsigned long)GetCurrentProcessId());
        sess = st_path("%s\\Sessions", root);
        CreateDirectoryA(root, NULL);
        CreateDirectoryA(sess, NULL);
        kitty_set_session_dir(sess);
        kitty_set_storage_mode(1);

        settings_w *pw = open_settings_w(LSESS, &err);
        check(pw != NULL, "portable: open_settings_w (long value)");
        if (pw) {
            write_setting_s(pw, "PortForwardings", big);
            close_settings_w(pw);
            settings_r *pr = open_settings_r(LSESS);
            char *got = pr ? read_setting_s(pr, "PortForwardings") : NULL;
            check(got && !strcmp(got, big),
                  "portable: full PortForwardings map round-trips");
            if (got && strcmp(got, big))
                printf("      (wrote %d bytes, read back %d - TRUNCATED)\n",
                       (int)strlen(big), (int)strlen(got));
            if (got) sfree(got);
            if (pr) close_settings_r(pr);
        }
        kitty_set_storage_mode(0);
        fpath = st_path("%s\\%s", sess, LSESS);
        DeleteFileA(fpath);
        RemoveDirectoryA(sess);
        RemoveDirectoryA(root);
    }
    sfree(big);
}

/* ---------- renamed-setting migration (SaveWindowPos -> SetWindowPos) ----
 *
 * The old name must still be READ, and must be GONE once the session is saved
 * again - migrating on save, never on load. Checked on the registry backend,
 * which is the one that keeps values nobody rewrote. */
#define MSESS "zz-kitty-selftest-rename"

static void test_renamed_key(void)
{
    char path[600];
    char *err = NULL;
    HKEY hk;
    DWORD v = 1, sz = sizeof(v), type = 0;

    snprintf(path, sizeof(path), "%s\\Sessions\\%s", kitty_registry_base(), MSESS);

    /* a session as an older KiTTY left it: only the legacy name */
    settings_w *w = open_settings_w(MSESS, &err);
    check(w != NULL, "rename: open_settings_w");
    if (!w) return;
    write_setting_s(w, "HostName", "rename.example");
    close_settings_w(w);
    if (RegCreateKeyExA(HKEY_CURRENT_USER, path, 0, NULL, 0, KEY_SET_VALUE,
                        NULL, &hk, NULL) == ERROR_SUCCESS) {
        RegSetValueExA(hk, "SaveWindowPos", 0, REG_DWORD, (const BYTE *)&v, sizeof(v));
        RegCloseKey(hk);
    }
    check(RegGetValueA(HKEY_CURRENT_USER, path, "SaveWindowPos", RRF_RT_REG_DWORD,
                       &type, &v, &sz) == ERROR_SUCCESS,
          "rename: legacy SaveWindowPos seeded");

    /* Any later save of that session retires the legacy key. (This drives the
     * storage layer directly - the settings layer that maps CONF_set_windowpos
     * onto the new keyword lives in settings.c, which this test does not
     * link; the read-fallback half is exercised by loading a session in the
     * application.) */
    w = open_settings_w(MSESS, &err);
    check(w != NULL, "rename: reopen for save");
    if (w) {
        write_setting_s(w, "HostName", "rename.example");
        write_setting_i(w, "SetWindowPos", 1);
        close_settings_w(w);
    }
    sz = sizeof(v);
    check(RegGetValueA(HKEY_CURRENT_USER, path, "SetWindowPos", RRF_RT_REG_DWORD,
                       &type, &v, &sz) == ERROR_SUCCESS && v == 1,
          "rename: new SetWindowPos present after save");
    sz = sizeof(v);
    check(RegGetValueA(HKEY_CURRENT_USER, path, "SaveWindowPos", RRF_RT_REG_DWORD,
                       &type, &v, &sz) != ERROR_SUCCESS,
          "rename: legacy SaveWindowPos removed on save");

    del_settings(MSESS);
}

/* ---------- reading a session out of the OLD 9bis KiTTY hive (section 8.10) ----------
 *
 * Sessions written by classic KiTTY live under Software\9bis.com\KiTTY, and we
 * still read them: precedence is our own base, then that hive, then stock PuTTY's.
 * This was on the owed-live-tests list as "legacy read", but the DECODER is
 * already covered transitively - what was never checked is the PLUMBING, i.e. that
 * a session which exists ONLY in the old hive is found at all, and that its values
 * come back intact. That part needs no human, so it should not have been on a
 * hands-on list.
 *
 * Deliberately uses a cleartext password: the legacy-encrypted form is the same
 * decoder tested elsewhere, and mixing the two would test the decoder twice while
 * still not testing the lookup.
 */
#define OSESS   "zz-kitty-selftest-oldhive"
#define OSECRET "old-hive-plain-pw"

static void test_old_kitty_hive(void)
{
    char path[600];
    HKEY hk;
    settings_r *r;

    snprintf(path, sizeof(path), "Software\\9bis.com\\KiTTY\\Sessions\\%s", OSESS);

    /* make sure our own hive does NOT have it, or we would be testing that */
    del_settings(OSESS);

    if (RegCreateKeyExA(HKEY_CURRENT_USER, path, 0, NULL, 0, KEY_SET_VALUE,
                        NULL, &hk, NULL) != ERROR_SUCCESS) {
        check(0, "old hive: could not seed a session (skipped)");
        return;
    }
    RegSetValueExA(hk, "HostName", 0, REG_SZ,
                   (const BYTE *)"oldhive.example", 16);
    RegSetValueExA(hk, "Password", 0, REG_SZ,
                   (const BYTE *)OSECRET, sizeof(OSECRET));
    RegCloseKey(hk);

    /* Loading by name follows "show foreign sessions" (the list always did).
     * The switch is pinned in the base key by kitty_set_show_foreign_sessions,
     * so any existing value is saved here and put back at the end. */
    DWORD saved_show = 0, saved_sz = sizeof(saved_show);
    int had_show = (RegGetValueA(HKEY_CURRENT_USER, kitty_registry_base(),
                                 "ShowForeignSessions", RRF_RT_REG_DWORD, NULL,
                                 &saved_show, &saved_sz) == ERROR_SUCCESS);

    kitty_set_show_foreign_sessions(0);
    r = open_settings_r(OSESS);
    check(r == NULL, "old hive: with the old stores hidden, the session is NOT found by name");
    if (r) close_settings_r(r);

    kitty_set_show_foreign_sessions(1);
    r = open_settings_r(OSESS);
    check(r != NULL, "old hive: a session only in the 9bis hive is found");
    if (r) {
        char *hn = read_setting_s(r, "HostName");
        check(hn && !strcmp(hn, "oldhive.example"),
              "old hive: hostname reads back");
        if (hn) sfree(hn);
        char *pw = read_setting_s(r, "Password");
        check(pw && !strcmp(pw, OSECRET),
              "old hive: password reads back");
        if (pw) sfree(pw);
        close_settings_r(r);
    }

    /* our own hive must win when both exist - precedence, not merely fallback */
    {
        char *err = NULL;
        settings_w *w = open_settings_w(OSESS, &err);
        if (w) {
            write_setting_s(w, "HostName", "ourhive.example");
            close_settings_w(w);
        }
        r = open_settings_r(OSESS);
        char *hn = r ? read_setting_s(r, "HostName") : NULL;
        check(hn && !strcmp(hn, "ourhive.example"),
              "old hive: our own hive takes precedence over it");
        if (hn) sfree(hn);
        if (r) close_settings_r(r);
        del_settings(OSESS);
    }

    RegDeleteKeyA(HKEY_CURRENT_USER, path);

    /* put the previous switch value back (or remove ours) */
    {
        HKEY bk;
        if (RegOpenKeyExA(HKEY_CURRENT_USER, kitty_registry_base(), 0,
                          KEY_SET_VALUE, &bk) == ERROR_SUCCESS) {
            if (had_show)
                RegSetValueExA(bk, "ShowForeignSessions", 0, REG_DWORD,
                               (const BYTE *)&saved_show, sizeof(saved_show));
            else
                RegDeleteValueA(bk, "ShowForeignSessions");
            RegCloseKey(bk);
        }
    }
}

/* ---------- reading an old .ktx export (section 8.17) ----------
 *
 * A .ktx is KiTTY's exported-session file: "Key\value\" lines, optionally with the
 * whole file encrypted. Same reasoning as the old-hive test above - the crypto is
 * covered elsewhere, the PARSER is what was never exercised - so this drives
 * load_open_settings_forced() over a file written by hand in the old shape, which
 * is exactly what an old KiTTY would have produced.
 */
#define KSESS_HOST "ktx.example"

static void test_old_ktx(void)
{
    char *dir, *path;
    FILE *fp;
    Conf *conf;

    if (!(dir = kitty_temp_path_dup())) {
        check(0, "ktx: no temp dir (skipped)");
        return;
    }
    st_keep(dir);
    path = st_path("%szz-kitty-selftest.ktx", dir);
    fp = fopen(path, "wb");
    if (!fp) {
        check(0, "ktx: could not write a scratch .ktx (skipped)");
        return;
    }
    /* the old shape, including a key we retired (SaveWindowPos) and one with an
     * escaped separator, both of which a real old export could contain */
    fprintf(fp, "HostName\\%s\\\n", KSESS_HOST);
    fprintf(fp, "PortNumber\\2222\\\n");
    fprintf(fp, "Password\\PLAIN:ktx-secret\\\n");
    fprintf(fp, "SaveWindowPos\\1\\\n");
    fprintf(fp, "TerminalType\\xterm\\\n");
    fclose(fp);

    /*
     * NOTE on the port, found while writing this: load_open_settings_forced()
     * reads PortNumber only INSIDE the "did Protocol name a backend we have?"
     * branch, so a .ktx whose Protocol line is missing - or whose protocol this
     * binary was not built with - loads with port 0 rather than a default. Real
     * exports always carry a Protocol line, so this is not a bug in practice, but
     * it does mean the port cannot be asserted in this harness: the backend table
     * here is a deliberate stub, so no protocol ever resolves. Asserting it would
     * mean linking the real backends to test a parser, which is the wrong trade.
     */

    conf = conf_new();
    do_defaults(NULL, conf);
    load_open_settings_forced(path, conf);

    check(!strcmp(conf_get_str(conf, CONF_host), KSESS_HOST),
          "ktx: hostname parsed from an old export");
    check(!strcmp(conf_get_str(conf, CONF_termtype), "xterm"),
          "ktx: terminal type parsed from an old export");
    /* PLAIN: means "this is the password, do not try to decode it" - the marker
     * that stopped cleartext in an imported .ktx being mangled by the legacy
     * decoder. Read through kitty_pw_get: the loader leaves the password
     * WRAPPED in the Conf (kitty/kitty_pwmem.c), so the raw string is a blob. */
    {
        char pw[KITTY_PW_MAX + 1];
        kitty_pw_get(conf, CONF_password, pw, sizeof(pw));
        check(!strcmp(pw, "ktx-secret"),
              "ktx: PLAIN: cleartext password imports verbatim");
        /* Where the protection is available the Conf must not hold the
         * password itself; where it is not, keeping it is the documented
         * fallback and there is nothing to assert. */
        if (kitty_pw_is_wrapped(conf_get_str(conf, CONF_password)))
            check(strcmp(conf_get_str(conf, CONF_password), "ktx-secret") != 0,
                  "ktx: the loaded password is wrapped, not left in the clear");
        smemclr(pw, sizeof(pw));
    }

    conf_free(conf);
    DeleteFileA(path);
}

/* TMP and TEMP set for one case, and put back after it */
static char *env_tmp_saved = NULL, *env_temp_saved = NULL;
static void env_temp_set(const char *v)
{
    env_tmp_saved = kitty_getenv_dup("TMP");
    env_temp_saved = kitty_getenv_dup("TEMP");
    SetEnvironmentVariableA("TMP", v);
    SetEnvironmentVariableA("TEMP", v);
}
static void env_temp_restore(void)
{
    /* NULL removes a variable that was not set before */
    SetEnvironmentVariableA("TMP", env_tmp_saved);
    SetEnvironmentVariableA("TEMP", env_temp_saved);
    sfree(env_tmp_saved);
    sfree(env_temp_saved);
    env_tmp_saved = env_temp_saved = NULL;
}

/* n copies of c (kept until the run ends) */
static char *st_fill(char c, size_t n)
{
    char *s = st_keep(snewn(n + 1, char));
    memset(s, c, n);
    s[n] = '\0';
    return s;
}

/* A folder of 300 characters below tmp that does not exist, in parts of
 * at most 99 characters (longer when tmp itself is that long) */
static char *long_temp_value(const char *tmp)
{
    char *v = st_path("%skitty-selftest-longtmp-%lu",
                      tmp, (unsigned long)GetCurrentProcessId());
    size_t len;
    while ((len = strlen(v)) < 300) {
        size_t left = 300 - len;
        if (left == 1)
            v = st_path("%st", v);
        else
            v = st_path("%s\\%s", v, st_fill('t', left - 1 > 99 ? 99 : left - 1));
    }
    return v;
}

/* the ktx*.tmp files in dir (dir ends with its backslash) */
static int ktx_tmp_count(const char *dir)
{
    char *pat = dupprintf("%sktx*.tmp", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    int n = 0;
    sfree(pat);
    if (h == INVALID_HANDLE_VALUE)
        return 0;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
            n++;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return n;
}

/* An encrypted .ktx under a TMP and TEMP of 300 characters: the scratch
 * copy of the decoded lines cannot be made there, so ktx_load_items
 * answers NULL, ktx_load_temp_failed() reports why (the box then reports
 * the temporary folder, not a missing file) and no ktx*.tmp is left in the
 * real %TEMP%. Called
 * directly: load_open_settings_forced would show its box. */
static void test_ktx_long_tmp(void)
{
    char *dir = st_temp(), *path, *lt, *got;
    FILE *fp;
    struct ksf_item *items = NULL;
    int before, ran = 0;

    path = st_path("%szz-kitty-selftest-enc-%lu.ktx",
                   dir, (unsigned long)GetCurrentProcessId());
    fp = fopen(path, "wb");
    if (!fp) {
        check(0, "ktx, long TMP: a scratch .ktx is written");
        return;
    }
    /* the second line is neither key=value nor key\value\: the encrypted
     * form, which takes the scratch copy */
    fprintf(fp, "HostName\\%s\\\n", KSESS_HOST);
    fprintf(fp, "NotAKeyValueLine\n");
    fclose(fp);
    before = ktx_tmp_count(dir);
    lt = long_temp_value(dir);
    env_temp_set(lt);
    got = kitty_temp_path_dup();
    /* another folder in its place would take the scratch copy: not run */
    if (!got || !strncmp(got, lt, strlen(lt))) {
        items = ktx_load_items(path);
        ran = 1;
    }
    env_temp_restore();
    if (ran) {
        check(items == NULL, "ktx, long TMP: an encrypted .ktx is not loaded (NULL)");
        check(ktx_load_temp_failed(),
              "ktx, long TMP: the failure is the temporary copy, not the file");
    }
    else
        printf("SKIP  ktx, long TMP: GetTempPath answered another folder (%s): not run\n",
               got);
    if (items)
        ksf_list_free(items);
    sfree(got);
    check(ktx_tmp_count(dir) <= before,
          "ktx, long TMP: no ktx*.tmp left in the real %TEMP%");
    DeleteFileA(path);
}

/* ---------- the login script is protected like a password ----------
 *
 * CONF_scriptfilecontent holds the inlined login script, in the same session
 * record as CONF_password. It used to be scrambled with the constant compiled
 * into every build; it is now wrapped by the same at-rest protection the password
 * gets. What is checked here is the STORAGE property, not ReadInitScript's file
 * parsing: that the wrapped form survives a round trip, that it is not stored in
 * the clear, and - the part that matters for a two-phase migration - that a value
 * carrying NO marker is still returned verbatim so the legacy decoder downstream
 * can have it.
 *
 * base64 first is the reason this is worth a test at all: the script is
 * NUL-separated, and handing the raw blob to a chokepoint that takes C strings
 * would store only up to the first NUL and lose the rest in silence.
 */
#define SCRIPTSESS "zz-kitty-selftest-script"

static void test_script_protection(void)
{
    /* a NUL-separated blob, exactly the shape ScriptFileContent has:
     * "login:\0user\0password:\0s3cret\0\0" */
    static const char blob[] = "login:\0user\0password:\0s3cret\0";
    const int bloblen = (int)sizeof(blob);          /* includes the trailing NUL */
    char *b64, *wrapped, *err = NULL;

    b64 = ksec_b64_encode((const unsigned char *)blob, bloblen);
    check(b64 != NULL, "script: blob base64-encodes");
    if (!b64) return;
    /* base64 of a NUL-containing blob must be longer than the first segment -
     * catches the "silently truncated at the first NUL" failure directly */
    check(strlen(b64) > 12, "script: base64 covers the whole blob, not just the first string");

    wrapped = kitty_secret_wrap_current_backend(b64);
    check(wrapped != NULL, "script: wraps for the active backend");
    if (!wrapped) { sfree(b64); return; }
    check(strstr(wrapped, "s3cret") == NULL,
          "script: the wrapped form is not plaintext");

    /* store it in a real session and read it back the way KiTTY would */
    settings_w *w = open_settings_w(SCRIPTSESS, &err);
    if (w) {
        write_setting_s(w, "ScriptfileContent", wrapped);
        close_settings_w(w);
    }
    settings_r *r = open_settings_r(SCRIPTSESS);
    char *got = r ? read_setting_s(r, "ScriptfileContent") : NULL;
    if (r) close_settings_r(r);

    if (got) {
        char *plain = NULL;
        int rc = ksec_unprotect(got, &plain);
        check(rc > 0 && plain, "script: stored value unprotects");
        if (rc > 0 && plain) {
            int blen = 0;
            unsigned char *raw = ksec_b64_decode(plain, &blen);
            check(raw && blen == bloblen,
                  "script: round-trips to the original length, NULs and all");
            check(raw && blen == bloblen && !memcmp(raw, blob, bloblen),
                  "script: round-trips byte for byte");
            if (raw) sfree(raw);
        }
        if (plain) sfree(plain);
        sfree(got);
    } else {
        check(0, "script: could not read the value back");
    }

    /*
     * The trap that a login script must not fall into, pinned exactly.
     *
     * ksec_unprotect returns 1 for an UNMARKED value and hands it back verbatim -
     * "unmarked legacy == plaintext". So a caller that decides "protected or
     * legacy?" by looking at the RETURN VALUE gets 1 for both and sends every
     * pre-existing scrambled script down the base64 path, where it decodes to
     * rubbish. The right question is whether the value carries a marker, which is
     * what ksec_stored_is_legacy answers.
     *
     * Asserted as an equality, not an "either is fine": the first version of this
     * test accepted rc <= 0 OR verbatim, which passed while the caller was wrong.
     */
    {
        static const char legacy[] = "some-legacy-scrambled-value";
        char *plain = NULL;
        int rc = ksec_unprotect(legacy, &plain);
        check(rc == 1 && plain && !strcmp(plain, legacy),
              "script: an unmarked value comes back VERBATIM with rc==1");
        check(ksec_stored_is_legacy(legacy) == 1,
              "script: ...and is identified as legacy by the marker test");
        check(ksec_stored_is_legacy(wrapped) == 0,
              "script: a wrapped value is NOT identified as legacy");
        if (plain) sfree(plain);
    }

    del_settings(SCRIPTSESS);
    sfree(wrapped);
    sfree(b64);
}

/* ---------- the login script's readable form ----------
 *
 * The config box shows the script as one entry per line and stores it as a
 * NUL-separated blob. This is where a mistake silently eats somebody's login
 * script, which is why the conversion lives apart from the crypto that wraps it -
 * so it can be tested at all.
 */
static void test_script_lines(void)
{
    static const unsigned char blob[] = "login:\0user\0password:\0s3cret\0";
    const int bloblen = (int)sizeof(blob);
    char *text;
    unsigned char *back;
    int backlen = 0;

    text = kitty_loginscript_blob_to_lines(blob, bloblen);
    check(text && !strcmp(text, "login:\r\nuser\r\npassword:\r\ns3cret"),
          "lines: blob shows as one entry per line");

    back = kitty_loginscript_lines_to_blob(text ? text : "", &backlen);
    check(back && backlen == bloblen && !memcmp(back, blob, bloblen),
          "lines: and converts back byte for byte");
    if (back) sfree(back);
    if (text) sfree(text);

    /* Blank lines are dropped rather than becoming an entry. An empty wait-for
     * string would match ANY output, firing the next send-text immediately -
     * so a stray blank line in the box must not become one. */
    back = kitty_loginscript_lines_to_blob("a\r\n\r\n\r\nb\r\n", &backlen);
    check(back && backlen == 5 && !memcmp(back, "a\0b\0", 5),
          "lines: blank lines are dropped, not turned into match-anything entries");
    if (back) sfree(back);

    /* Bare LF as well as CRLF - anything pasted from a Unix-side file. */
    back = kitty_loginscript_lines_to_blob("a\nb", &backlen);
    check(back && backlen == 5 && !memcmp(back, "a\0b\0", 5),
          "lines: bare LF is accepted too");
    if (back) sfree(back);

    /* Empty input must produce a well-formed empty blob, not a null one. */
    back = kitty_loginscript_lines_to_blob("", &backlen);
    check(back && backlen == 1 && back[0] == 0,
          "lines: empty text gives a terminated empty blob");
    if (back) sfree(back);

    /* A blob with no terminator must not be walked off the end. */
    {
        static const unsigned char trunc[] = { 'a','b','c' };
        char *t = kitty_loginscript_blob_to_lines(trunc, (int)sizeof(trunc));
        check(t && !strcmp(t, "abc"),
              "lines: an unterminated blob is read to its length, not past it");
        if (t) sfree(t);
    }
}

/* ---------- save only non-default settings ----------
 *
 * kitty.ini saveonlynondefaultsettings: with Inherit Default Settings on, a
 * session save writes only what differs from Default Settings, and "Comment
 * out defaults" does that once for every session. The folder store runs in a
 * %TEMP% tree with its own Default Settings; the registry leg uses zz-*
 * scratch keys, a scratch session standing in for Default Settings (the real
 * one is never written), and the button's per-session step on that key only
 * (the whole-store walk would reach the real sessions). */
#define NDDEF  "zz-kitty-selftest-nd-defaults"
#define NDSESS "zz-kitty-selftest-nd"

static int nd_write(const char *dir, const char *name, const char *text)
{
    char *path;
    FILE *fp;
    path = st_path("%s\\%s", dir, name);
    fp = fopen(path, "wb");
    if (!fp) return 0;
    fputs(text, fp);
    return fclose(fp) == 0;
}

static int nd_file_is(const char *dir, const char *name, const char *want)
{
    char *path;
    char *got;
    int ok;
    path = st_path("%s\\%s", dir, name);
    got = read_whole_file(path);
    ok = got && !strcmp(got, want);
    if (!ok)
        printf("      got:\n%s      want:\n%s", got ? got : "(none)\n", want);
    free(got);
    return ok;
}

static void test_nondefault_file(void)
{
    static const char *const names[] = {
        "Default Settings", "nd-gate", "nd-new", "nd-old", "nd-locked" };
    static const char deftext[] =
        "HostName=\nProtocol=ssh\nTermWidth=80\nTermHeight=24\n"
        "RememberWindowPos\\0\\\nFolder=Default\n";
    static const char lockedtext[] =
        "HostName=lock.example\nTermWidth=80\nSessionLockdown=1\n";
    char *tmp, *root, *sess, *p;
    char *err = NULL, *v;
    settings_w *w;
    settings_r *r;
    int n, failed = -1;
    size_t i;

    tmp = st_temp();
    root = st_path("%skitty-selftest-nd-%lu",
             tmp, (unsigned long)GetCurrentProcessId());
    sess = st_path("%s\\Sessions", root);
    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sess, NULL);
    kitty_set_session_dir(sess);
    kitty_set_storage_mode(1);

    check(nd_write(sess, "Default Settings", deftext) &&
          nd_write(sess, "nd-locked", lockedtext) &&
          nd_write(sess, "nd-old",
                   "HostName=old.example\nTermWidth=80\nRememberWindowPos\\1\n"
                   "; TermType=vt100\n# TermHeight=40\n#TermWidth=99\n"),
          "nondefault: folder store seeded");

    /* the reader: a line starting with # or ; is a comment, whatever it holds */
    p = st_path("%s\\nd-old", sess);
    r = kitty_open_settings_r_file(p);
    check(r && read_setting_i(r, "TermHeight", -7) == -7 &&
          read_setting_i(r, "TermWidth", -7) == 80,
          "nondefault: '# Key=value' is a comment, not a setting");
    v = r ? read_setting_s(r, "TermType") : NULL;
    check(r && !v, "nondefault: '; Key=value' is a comment, not a setting");
    sfree(v);
    v = r ? read_setting_s(r, "# TermHeight") : NULL;
    check(r && !v, "nondefault: no key '# TermHeight' is read");
    sfree(v);
    if (r) close_settings_r(r);

    /* without Inherit the switch does nothing: written whole */
    kitty_set_save_only_nondefault(1);
    kitty_set_inherit_default_settings(0);
    w = open_settings_w("nd-gate", &err);
    check(w != NULL, "nondefault: open nd-gate");
    if (w) {
        kitty_settings_w_save_rules(w, "nd-gate");
        write_setting_s(w, "HostName", "gate.example");
        write_setting_i(w, "TermWidth", 80);
        close_settings_w(w);
    }
    check(nd_file_is(sess, "nd-gate", "HostName=gate.example\nTermWidth=80\n"),
          "nondefault: Inherit off - the session is written whole");
    kitty_set_inherit_default_settings(1);

    /* a new file stays short */
    w = open_settings_w("nd-new", &err);
    check(w != NULL, "nondefault: open nd-new");
    if (w) {
        kitty_settings_w_save_rules(w, "nd-new");
        write_setting_s(w, "HostName", "");       /* marks a session file */
        write_setting_s(w, "Protocol", "ssh");    /* idem */
        write_setting_i(w, "TermWidth", 80);      /* the default */
        write_setting_i(w, "TermHeight", 30);
        write_setting_i(w, "RememberWindowPos", 0);   /* the default */
        write_setting_s(w, "Folder", "Default");  /* not a setting */
        write_setting_s(w, "TermType", "vt100");  /* Default Settings lacks it */
        close_settings_w(w);
    }
    check(nd_file_is(sess, "nd-new",
                     "HostName=\nProtocol=ssh\nTermHeight=30\nFolder=Default\n"
                     "TermType=vt100\n"),
          "nondefault: a new file holds only what differs from Default Settings");

    /* an existing file: unchanged lines stay, a value set back to the
     * default is commented out in its own form, a new value goes onto its
     * commented-out line */
    w = open_settings_w("nd-old", &err);
    check(w != NULL, "nondefault: open nd-old");
    if (w) {
        kitty_settings_w_save_rules(w, "nd-old");
        write_setting_s(w, "HostName", "old.example");
        write_setting_i(w, "TermWidth", 80);          /* unchanged, = default */
        write_setting_i(w, "RememberWindowPos", 0);   /* back to the default */
        write_setting_i(w, "TermHeight", 50);         /* was commented out */
        close_settings_w(w);
    }
    check(nd_file_is(sess, "nd-old",
                     "HostName=old.example\nTermWidth=80\n# RememberWindowPos\\0\n"
                     "; TermType=vt100\nTermHeight=50\n#TermWidth=99\n"),
          "nondefault: unchanged lines stay, default commented out, new value uncommented in place");
    w = open_settings_w("nd-old", &err);
    if (w) {
        kitty_settings_w_save_rules(w, "nd-old");
        write_setting_i(w, "TermHeight", 24);         /* back to the default */
        close_settings_w(w);
    }
    check(nd_file_is(sess, "nd-old",
                     "HostName=old.example\nTermWidth=80\n# RememberWindowPos\\0\n"
                     "; TermType=vt100\n# TermHeight=24\n#TermWidth=99\n"),
          "nondefault: a key=value line set back to the default is '# Key=value'");

    /* Default Settings is never shortened: no rule on it */
    w = open_settings_w("Default Settings", &err);
    if (w) {
        kitty_settings_w_save_rules(w, "Default Settings");
        write_setting_i(w, "TermWidth", 80);
        close_settings_w(w);
    }
    check(nd_file_is(sess, "Default Settings", deftext),
          "nondefault: Default Settings stays whole");

    /* Comment out defaults: every session once, Default Settings and a
     * locked session left, idempotent. The count for the question first:
     * the same two sessions, nothing written (the pass below still finds
     * both). */
    check(kitty_store_count_defaults("Default Settings") == 2,
          "nondefault: the question counts nd-gate and nd-old");
    n = kitty_store_comment_out_defaults("Default Settings", &failed);
    check(n == 2 && failed == 0,
          "nondefault: Comment out defaults changed nd-gate and nd-old");
    check(nd_file_is(sess, "nd-old",
                     "HostName=old.example\n# TermWidth=80\n# RememberWindowPos\\0\n"
                     "; TermType=vt100\n# TermHeight=24\n#TermWidth=99\n") &&
          nd_file_is(sess, "nd-gate", "HostName=gate.example\n# TermWidth=80\n") &&
          nd_file_is(sess, "nd-new",
                     "HostName=\nProtocol=ssh\nTermHeight=30\nFolder=Default\n"
                     "TermType=vt100\n"),
          "nondefault: each line equal to Default Settings is '# <line>', HostName/Protocol/Folder kept");
    check(nd_file_is(sess, "Default Settings", deftext) &&
          nd_file_is(sess, "nd-locked", lockedtext),
          "nondefault: Default Settings and a locked session untouched");
    n = kitty_store_comment_out_defaults("Default Settings", &failed);
    check(n == 0 && failed == 0, "nondefault: Comment out defaults is idempotent");
    check(kitty_store_count_defaults("Default Settings") == 0,
          "nondefault: the question counts none after the pass");

    kitty_set_save_only_nondefault(0);
    kitty_set_inherit_default_settings(0);
    kitty_set_storage_mode(0);
    kitty_set_session_dir("");
    for (i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
        p = st_path("%s\\%s", sess, names[i]);
        DeleteFileA(p);
    }
    RemoveDirectoryA(sess);
    RemoveDirectoryA(root);
}

static void test_nondefault_registry(void)
{
    char path[600], dpath[600], sbuf[64];
    char *err = NULL;
    settings_w *w;
    HKEY k, dk;
    DWORD v, sz, type;

    snprintf(path, sizeof(path), "%s\\Sessions\\%s", kitty_registry_base(), NDSESS);
    snprintf(dpath, sizeof(dpath), "%s\\Sessions\\%s", kitty_registry_base(), NDDEF);

    w = open_settings_w(NDDEF, &err);
    check(w != NULL, "nondefault registry: open the scratch defaults");
    if (!w) return;
    write_setting_i(w, "TermWidth", 80);
    write_setting_i(w, "TermHeight", 24);
    write_setting_i(w, "Beep", 1);
    write_setting_s(w, "TermType", "xterm");
    close_settings_w(w);

    /* the session as a full save left it */
    w = open_settings_w(NDSESS, &err);
    check(w != NULL, "nondefault registry: open the scratch session");
    if (w) {
        write_setting_s(w, "HostName", "nd.example");
        write_setting_i(w, "TermWidth", 100);
        write_setting_i(w, "TermHeight", 24);
        write_setting_s(w, "TermType", "vt100");
        close_settings_w(w);
    }
    /* saved again under the rule */
    w = open_settings_w(NDSESS, &err);
    if (w) {
        kitty_settings_w_nondefault(w, NDDEF);
        write_setting_s(w, "HostName", "nd.example");
        write_setting_i(w, "TermWidth", 80);       /* back to the default */
        write_setting_i(w, "TermHeight", 24);      /* unchanged, = default */
        write_setting_s(w, "TermType", "vt100");   /* unchanged */
        write_setting_i(w, "Beep", 1);             /* the default, no value */
        close_settings_w(w);
    }
    sz = sizeof(v);
    check(RegGetValueA(HKEY_CURRENT_USER, path, "TermWidth", RRF_RT_REG_DWORD,
                       &type, &v, &sz) != ERROR_SUCCESS,
          "nondefault registry: a value set back to the default is deleted");
    sz = sizeof(v);
    check(RegGetValueA(HKEY_CURRENT_USER, path, "Beep", RRF_RT_REG_DWORD,
                       &type, &v, &sz) != ERROR_SUCCESS,
          "nondefault registry: a default never stored is not written");
    sz = sizeof(v);
    check(RegGetValueA(HKEY_CURRENT_USER, path, "TermHeight", RRF_RT_REG_DWORD,
                       &type, &v, &sz) == ERROR_SUCCESS && v == 24,
          "nondefault registry: an unchanged value equal to the default stays");
    sz = sizeof(sbuf);
    check(RegGetValueA(HKEY_CURRENT_USER, path, "TermType", RRF_RT_REG_SZ,
                       &type, sbuf, &sz) == ERROR_SUCCESS && !strcmp(sbuf, "vt100"),
          "nondefault registry: a non-default value stays");

    /* the button's step on this session: the default values are deleted */
    if (RegOpenKeyExA(HKEY_CURRENT_USER, path, 0, KEY_READ | KEY_SET_VALUE, &k) == ERROR_SUCCESS) {
        if (RegOpenKeyExA(HKEY_CURRENT_USER, dpath, 0, KEY_READ, &dk) == ERROR_SUCCESS) {
            check(kitty_reg_delete_defaults(k, dk) == 1,
                  "nondefault registry: Comment out defaults deletes the one default value");
            check(kitty_reg_delete_defaults(k, dk) == 0,
                  "nondefault registry: and is idempotent");
            RegCloseKey(dk);
        }
        RegCloseKey(k);
    }
    sz = sizeof(v);
    check(RegGetValueA(HKEY_CURRENT_USER, path, "TermHeight", RRF_RT_REG_DWORD,
                       &type, &v, &sz) != ERROR_SUCCESS,
          "nondefault registry: TermHeight (= default) gone");
    sz = sizeof(sbuf);
    check(RegGetValueA(HKEY_CURRENT_USER, path, "HostName", RRF_RT_REG_SZ,
                       &type, sbuf, &sz) == ERROR_SUCCESS,
          "nondefault registry: HostName kept");

    del_settings(NDSESS);
    del_settings(NDDEF);
}

/* ---------- readonly=yes: the store is not written ---------- */

/* Every file and folder below dir, with each file's bytes, into out (the
 * walk's order is the file system's, the same for both snapshots). */
static void ro_snap(const char *dir, const char *rel, strbuf *out)
{
    char *pat = dupprintf("%s\\*", dir), *full, *sub;
    WIN32_FIND_DATAA fd;
    HANDLE h;
    h = FindFirstFileA(pat, &fd);
    sfree(pat);
    if (h == INVALID_HANDLE_VALUE)
        return;
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, ".."))
            continue;
        full = dupprintf("%s\\%s", dir, fd.cFileName);
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            put_fmt(out, "D %s%s\n", rel, fd.cFileName);
            sub = dupprintf("%s%s\\", rel, fd.cFileName);
            ro_snap(full, sub, out);
            sfree(sub);
        } else {
            FILE *fp = fopen(full, "rb");
            char buf[4096];
            size_t n;
            put_fmt(out, "F %s%s\n", rel, fd.cFileName);
            if (fp) {
                while ((n = fread(buf, 1, sizeof(buf), fp)) > 0)
                    put_data(out, buf, n);
                fclose(fp);
            }
            put_byte(out, '\n');
        }
        sfree(full);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
}

/* The test's own folders only: everything below dir, then dir. */
static void ro_rmtree(const char *dir)
{
    char *pat = dupprintf("%s\\*", dir), *full;
    WIN32_FIND_DATAA fd;
    HANDLE h;
    h = FindFirstFileA(pat, &fd);
    sfree(pat);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, ".."))
                continue;
            full = dupprintf("%s\\%s", dir, fd.cFileName);
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
                ro_rmtree(full);
            else
                DeleteFileA(full);
            sfree(full);
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryA(dir);
}

/* The calls of the automatic and the explicit writers, under readonly=yes. */
static void ro_try_writes(const char *what, int folder)
{
    char *err = (char *)"unset";
    char seed[32];
    char msg[160];
    int nfailed = -1;
    settings_w *w;

    w = open_settings_w("zz-ro-session", &err);
    snprintf(msg, sizeof(msg), "%s: saving a session is refused, no message", what);
    check(w == NULL && err == NULL, msg);
    if (w) {                               /* the gate failed: still close it */
        write_setting_s(w, "HostName", "changed.example");
        close_settings_w(w);
    }
    err = (char *)"unset";
    w = open_settings_w("zz-ro-new", &err);
    snprintf(msg, sizeof(msg), "%s: a new session is refused, no message", what);
    check(w == NULL && err == NULL, msg);
    if (w) {
        write_setting_s(w, "HostName", "new.example");
        close_settings_w(w);
    }
    del_settings("zz-ro-session");
    store_host_key(NULL, "ro.example", 22, "ssh-ed25519", "0xchanged");
    store_host_key(NULL, "ro-new.example", 2222, "ssh-ed25519", "0xnew");
    add_to_jumplist_registry("zz-ro-new");
    remove_from_jumplist_registry("zz-ro-session");
    kitty_set_show_foreign_sessions(1);          /* kitty_dword_store */
    kitty_arrange_offer_made();                  /* kitty_dword_store */
    kitty_set_last_session("zz-ro-other");
    kitty_set_last_folder("zz-ro-folder");
    kitty_state_set_string("ManageSession", "zz-ro-other");
    /* KITTY.RND only where it is the store's: in registry mode it lives in
     * %LOCALAPPDATA%, outside the store, and is written as ever */
    if (folder) {
        memset(seed, 0x5a, sizeof(seed));
        write_random_seed(seed, sizeof(seed));
    }
    host_ca_delete("zz-ro-ca");
    snprintf(msg, sizeof(msg), "%s: Comment out defaults changes nothing", what);
    check(kitty_store_comment_out_defaults("Default Settings", &nfailed) == 0 &&
          nfailed == 0, msg);
}

static void test_readonly_folder(const char *roini, const char *noini)
{
    char *tmp, *root, *sess;
    char *err = NULL;
    settings_w *w;
    strbuf *before, *after;
    char seed[32];

    tmp = st_temp();
    root = st_path("%skitty-selftest-ro-%lu",
             tmp, (unsigned long)GetCurrentProcessId());
    sess = st_path("%s\\Sessions", root);
    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sess, NULL);
    kitty_set_session_dir(sess);
    kitty_set_storage_mode(1);

    /* the store as a writable run leaves it */
    kitty_inifile_pin(noini);
    check(!kitty_store_readonly(), "readonly folder: writable without a readonly kitty.ini");
    w = open_settings_w("zz-ro-session", &err);
    check(w != NULL, "readonly folder: seed session written");
    if (w) {
        write_setting_s(w, "HostName", "ro.example");
        close_settings_w(w);
    }
    store_host_key(NULL, "ro.example", 22, "ssh-ed25519", "0xseed");
    add_to_jumplist_registry("zz-ro-session");
    kitty_set_last_session("zz-ro-session");
    memset(seed, 0x33, sizeof(seed));
    write_random_seed(seed, sizeof(seed));

    /* readonly=yes from here */
    kitty_inifile_pin(roini);
    check(kitty_store_readonly() && kitty_inifile_readonly(),
          "readonly folder: kitty.ini readonly=yes is in force");
    before = strbuf_new();
    ro_snap(root, "", before);
    check(strstr(before->s, "zz-ro-session") && strstr(before->s, "KiTTYState") &&
          strstr(before->s, "KITTY.RND") && strstr(before->s, "SshHostKeys"),
          "readonly folder: the seeded store holds a session, state, seed and a host key");

    ro_try_writes("readonly folder", 1);
    check(portable_write_text_file("SshHostKeys", "zz-ro", "x") == KITTY_RO_REFUSED,
          "readonly folder: portable_write_text_file answers KITTY_RO_REFUSED");
    check(kitty_portable_store_state_string("zz-ro", "x") == KITTY_RO_REFUSED,
          "readonly folder: the state writer answers KITTY_RO_REFUSED");

    after = strbuf_new();
    ro_snap(root, "", after);
    check(before->len == after->len && !memcmp(before->s, after->s, before->len),
          "readonly folder: the folder store is byte-identical");
    strbuf_free(before);
    strbuf_free(after);

    kitty_inifile_pin(noini);
    kitty_set_storage_mode(0);
    kitty_set_session_dir("");
    ro_rmtree(root);
}

/* The seed file name: KITTY.RND. PUTTY.RND of a folder store (older
 * version): read, renamed to KITTY.RND - under readonly=yes read under its
 * old name, not renamed. */
static strbuf *seed_got;
static void seed_take(void *data, int len)
{
    put_data(seed_got, data, len);
}

static bool seed_file_is(const char *path, unsigned char byte, size_t len)
{
    unsigned char buf[64];
    size_t n, i;
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    n = fread(buf, 1, sizeof(buf), fp);
    fclose(fp);
    if (n != len) return false;
    for (i = 0; i < n; i++)
        if (buf[i] != byte) return false;
    return true;
}

static bool seed_got_is(unsigned char byte, size_t len)
{
    size_t i;
    if (seed_got->len != len) return false;
    for (i = 0; i < len; i++)
        if ((unsigned char)seed_got->s[i] != byte) return false;
    return true;
}

static void test_seed_file_name(const char *roini, const char *noini)
{
    char *tmp, *root, *sess, *knew, *kold;
    char seed[32];
    FILE *fp;

    tmp = st_temp();
    root = st_path("%skitty-selftest-rnd-%lu",
             tmp, (unsigned long)GetCurrentProcessId());
    sess = st_path("%s\\Sessions", root);
    knew = st_path("%s\\KITTY.RND", root);
    kold = st_path("%s\\PUTTY.RND", root);
    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sess, NULL);
    kitty_set_session_dir(sess);
    kitty_set_storage_mode(1);
    seed_got = strbuf_new();

    /* PUTTY.RND written by an older version */
    if ((fp = fopen(kold, "wb")) != NULL) {
        memset(seed, 0x42, 16);
        fwrite(seed, 1, 16, fp);
        fclose(fp);
    }

    kitty_inifile_pin(roini);
    read_random_seed(seed_take);
    check(seed_got_is(0x42, 16),
          "seed file: readonly=yes, PUTTY.RND read");
    check(GetFileAttributesA(knew) == INVALID_FILE_ATTRIBUTES &&
          seed_file_is(kold, 0x42, 16),
          "seed file: readonly=yes, PUTTY.RND not renamed");

    kitty_inifile_pin(noini);
    seed_got->len = 0;
    read_random_seed(seed_take);
    check(seed_got_is(0x42, 16), "seed file: PUTTY.RND read");
    check(GetFileAttributesA(kold) == INVALID_FILE_ATTRIBUTES &&
          seed_file_is(knew, 0x42, 16),
          "seed file: PUTTY.RND renamed to KITTY.RND");

    memset(seed, 0x33, sizeof(seed));
    write_random_seed(seed, sizeof(seed));
    check(seed_file_is(knew, 0x33, sizeof(seed)) &&
          GetFileAttributesA(kold) == INVALID_FILE_ATTRIBUTES,
          "seed file: written as KITTY.RND, no PUTTY.RND");

    /* both files: KITTY.RND read, PUTTY.RND left as it is */
    if ((fp = fopen(kold, "wb")) != NULL) {
        memset(seed, 0x42, 16);
        fwrite(seed, 1, 16, fp);
        fclose(fp);
    }
    seed_got->len = 0;
    read_random_seed(seed_take);
    check(seed_got_is(0x33, 32) && seed_file_is(kold, 0x42, 16),
          "seed file: both present, KITTY.RND read, PUTTY.RND unchanged");

    strbuf_free(seed_got);
    seed_got = NULL;
    kitty_set_storage_mode(0);
    kitty_set_session_dir("");
    ro_rmtree(root);
}

static void test_readonly_registry(const char *roini, const char *noini)
{
    char base[128];
    HKEY k;
    int made;

    /* a throwaway base: under readonly nothing may appear there */
    snprintf(base, sizeof(base), "Software\\KiTTYpp-selftest-ro-%lu",
             (unsigned long)GetCurrentProcessId());
    kitty_set_registry_base(base);
    kitty_set_storage_mode(0);
    kitty_inifile_pin(roini);
    check(kitty_store_ro_regpath(1, base) &&
          kitty_store_ro_regpath(1, kitty_reg_sessions()),
          "readonly registry: the base in use is the store");
    check(!kitty_store_ro_regpath(1, "Software\\Microsoft\\Windows\\CurrentVersion\\Run"),
          "readonly registry: the Run key is not");

    ro_try_writes("readonly registry", 0);


    made = RegOpenKeyExA(HKEY_CURRENT_USER, base, 0, KEY_READ, &k) == ERROR_SUCCESS;
    check(!made, "readonly registry: nothing created below the base");
    if (made) {                         /* the gate failed: the test's own key goes */
        RegCloseKey(k);
        RegDeleteTreeA(HKEY_CURRENT_USER, base);
    }

    kitty_inifile_pin(noini);
    kitty_set_registry_root(0);
}

/* ---------- a master password setup whose salt cannot be stored ----------
 *
 * The first password saved under the master-password policy sets the master
 * password up (here supplied, as -masterpwfile does, so no prompt). The
 * Security\ of this tree is a FILE, so the salt cannot be written: the store
 * failure is reported once and the save keeps nothing. That save reports
 * nothing more - the failure report states that the password was not saved;
 * it used to be followed by "The master password is locked: ..." - and a
 * later save of the same run reports that no master password was set up,
 * never that it is locked: there is none. */
#define FSESS1 "zz-kitty-selftest-mpwfail-1"
#define FSESS2 "zz-kitty-selftest-mpwfail-2"

static int fail_store_reports = 0, fail_kept_reports = 0;
static char fail_kept_text[512];
static void fail_store_failed(const char *reason)
{
    fail_store_reports++;
}
static void fail_locked_save(const char *cap, const char *msg)
{
    fail_kept_reports++;
    snprintf(fail_kept_text, sizeof(fail_kept_text), "%s", msg ? msg : "");
}

/* One session saved with a password; 1 when the save opened. */
static int fail_save(const char *name, const char *pw)
{
    char *err = NULL;
    settings_w *w = open_settings_w(name, &err);
    if (!w)
        return 0;
    write_setting_s(w, "HostName", "mpwfail.example");
    write_setting_s(w, "Password", pw);
    close_settings_w(w);
    return 1;
}

static void test_mpw_setup_store_failed(void)
{
    char *tmp, *root, *sess, *blocker;
    char *fpath, *fbuf, *line;
    int kept0 = kitty_mpw_kept_count(), nosetup0 = kitty_mpw_kept_nosetup_count();
    DWORD attr;

    tmp = st_temp();
    root = st_path("%skitty-selftest-mpwfail-%lu",
             tmp, (unsigned long)GetCurrentProcessId());
    sess = st_path("%s\\Sessions", root);
    blocker = st_path("%s\\Security", root);
    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sess, NULL);
    check(write_text(root, "Security", "not a folder"),
          "mpw setup failed: Security\\ is a file");
    kitty_set_session_dir(sess);
    kitty_set_storage_mode(1);
    kitty_set_master_pw_store_failed(fail_store_failed);
    kitty_set_master_pw_locked_save(fail_locked_save);
    kitty_set_master_passphrase("selftest-setup-pw");

    check(fail_save(FSESS1, "not-stored-1"),
          "mpw setup failed: open_settings_w");
    check(fail_store_reports == 1,
          "mpw setup failed: the store failure is reported once");
    check(fail_kept_reports == 0,
          "mpw setup failed: no further report for that save (no \"is locked\")");
    check(kitty_mpw_kept_count() - kept0 == 1 &&
          kitty_mpw_kept_nosetup_count() - nosetup0 == 1,
          "mpw setup failed: the kept password counts as not set up");
    fpath = st_path("%s\\%s", sess, FSESS1);
    fbuf = read_whole_file(fpath);
    line = fbuf ? password_line(fbuf) : NULL;
    check(fbuf && (!line || !strcmp(line, "Password=")) &&
          !strstr(fbuf, "not-stored-1") && !strstr(fbuf, "DPAPI1:"),
          "mpw setup failed: the session stores no password");
    free(line);
    free(fbuf);
    attr = GetFileAttributesA(blocker);
    check(attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY),
          "mpw setup failed: Security\\ is still the file");

    check(fail_save(FSESS2, "not-stored-2"),
          "mpw setup failed: a second session saved");
    check(fail_store_reports == 1,
          "mpw setup failed: no second setup in the same run");
    check(fail_kept_reports == 1 &&
          !strncmp(fail_kept_text, "No master password was set up:", 30) &&
          !strstr(fail_kept_text, "is locked"),
          "mpw setup failed: a later save reports no master password set up, "
          "not locked");

    kitty_set_master_pw_store_failed(NULL);
    kitty_set_master_pw_locked_save(NULL);
    kitty_set_master_passphrase(NULL);
    kitty_set_storage_mode(0);
    kitty_set_session_dir("");
    ro_rmtree(root);
}

/* ---------- the login script in memory ----------
 *
 * For the length of a connection the script (kitty.c ScriptFileContent) is
 * held wrapped with CryptProtectMemory for this process; the matcher opens
 * it into a copy for one compare, and a pair that ran leaves the rest of the
 * script, wrapped again (kitty_loginscript_mem_*). */
static int bytes_contain(const unsigned char *hay, size_t n, const char *needle)
{
    size_t k = strlen(needle);
    for (size_t i = 0; k && i + k <= n; i++)
        if (!memcmp(hay + i, needle, k))
            return 1;
    return 0;
}

static void test_script_in_memory(void)
{
    static const unsigned char blob[] =
        "login:\0user-mk7Q\0password:\0s3cret-mk7Q\0";   /* + NUL: the end entry */
    static const unsigned char plainheld[] = "a:\0b\0";
    char *held, *held2, *held3;
    unsigned char *open1 = NULL, *open2 = NULL, *dec = NULL;
    size_t n1 = 0, n2 = 0;
    int dn = 0, leak = 1;

    held = kitty_loginscript_mem_wrap(blob, sizeof(blob));
    check(held && kitty_pw_is_wrapped(held),
          "script in memory: held wrapped ({kpw1})");
    if (held && kitty_pw_is_wrapped(held)) {
        dec = ksec_b64_decode(held + strlen("{kpw1}"), &dn);
        leak = bytes_contain((const unsigned char *)held, strlen(held), "s3cret-mk7Q") ||
               bytes_contain((const unsigned char *)held, strlen(held), "user-mk7Q") ||
               !dec ||
               bytes_contain(dec, (size_t)dn, "s3cret-mk7Q") ||
               bytes_contain(dec, (size_t)dn, "user-mk7Q") ||
               bytes_contain(dec, (size_t)dn, "password:");
        if (dec) { smemclr(dec, dn); sfree(dec); }
    }
    check(!leak, "script in memory: the held form carries none of the plaintext bytes");

    open1 = kitty_loginscript_mem_open(held, &n1);
    check(open1 && n1 == sizeof(blob) && !memcmp(open1, blob, sizeof(blob)) &&
          open1[n1] == 0 && open1[n1 + 1] == 0,
          "script in memory: opens to the blob, NULs and all, two zero bytes after");

    held2 = open1 ? kitty_loginscript_mem_next(open1, n1) : NULL;
    open2 = held2 ? kitty_loginscript_mem_open(held2, &n2) : NULL;
    check(held2 && kitty_pw_is_wrapped(held2) && open2 &&
          !strcmp((char *)open2, "password:") &&
          !strcmp((char *)open2 + strlen("password:") + 1, "s3cret-mk7Q") &&
          n2 == sizeof(blob) - strlen("login:") - strlen("user-mk7Q") - 2,
          "script in memory: a pair that ran leaves the next pair, wrapped again");
    held3 = open2 ? kitty_loginscript_mem_next(open2, n2) : (char *)1;
    check(held3 == NULL, "script in memory: after the last pair nothing is held");

    {
        static const unsigned char empty[] = "";
        char *h = kitty_loginscript_mem_wrap(empty, sizeof(empty));
        check(h == NULL, "script in memory: an empty script holds nothing");
    }
    /* where the protection is unavailable the plain blob is held, as before:
     * the reader takes it */
    {
        char *h = snewn(sizeof(plainheld) + 1, char);
        unsigned char *o;
        size_t on = 0;
        memcpy(h, plainheld, sizeof(plainheld));
        h[sizeof(plainheld)] = '\0';
        o = kitty_loginscript_mem_open(h, &on);
        check(o && on == sizeof(plainheld) && !memcmp(o, plainheld, on),
              "script in memory: a plain held blob (no protection) opens as is");
        if (o) { smemclr(o, on + 2); sfree(o); }
        kitty_loginscript_mem_free(h);
    }

    if (open1) { smemclr(open1, n1 + 2); sfree(open1); }
    if (open2) { smemclr(open2, n2 + 2); sfree(open2); }
    kitty_loginscript_mem_free(held);
    kitty_loginscript_mem_free(held2);
}

/* ---------- a refused wrap: DPAPI failing, the master password locked ----------
 *
 * A save whose DPAPI wrap fails stores nothing for that secret: what is
 * stored stays as it was, never the plaintext, and the save is reported
 * (caption and text of kitty_text.h KT_DPAPI_KEPT_*) and counted as kept.
 * The failure is injected through kitty_selftest_dpapi_fail, compiled into
 * this test's own copy of kitty_secretstore.c only (KITTY_SELFTEST_HOOKS).
 * Under the master-password policy a locked master password refuses the
 * named-proxy, login-script and .ktx wraps exactly like the session save -
 * no DPAPI value in their place. SaveProxyInfo, ReadInitScript and the .ktx
 * writer are not linked here: their wraps are driven directly, and their
 * reports through ksec_report_locked_save as those callers make them. */
#define DSESS1 "zz-kitty-selftest-dpapifail-1"
#define DSESS2 "zz-kitty-selftest-dpapifail-2"
#define DSESS3 "zz-kitty-selftest-dpapifail-p"
#define DP_ERR ERROR_ACCESS_DENIED          /* "... (error 5)" */
#define DP_HEAD_PW     "Windows could not encrypt the password (DPAPI: "
#define DP_HEAD_SCRIPT "Windows could not encrypt the login script (DPAPI: "

static int dp_reports = 0;
static char dp_cap[128], dp_text[1024];
static void dp_kept(const char *cap, const char *msg)
{
    dp_reports++;
    snprintf(dp_cap, sizeof(dp_cap), "%s", cap ? cap : "");
    snprintf(dp_text, sizeof(dp_text), "%s", msg ? msg : "");
}
/* the last report: head, Windows' reason (its text is in the system's
 * language; only the number is fixed) and tail */
static int dp_text_is(const char *head, const char *tail)
{
    size_t n = strlen(dp_text), hl = strlen(head), tl = strlen(tail);
    return n > hl + tl && !strncmp(dp_text, head, hl) &&
        !strcmp(dp_text + n - tl, tail);
}
static char *reg_raw(const char *sess, const char *name)   /* malloc'd or NULL */
{
    char path[600], raw[4096];
    DWORD sz = sizeof(raw);
    snprintf(path, sizeof(path), "%s\\Sessions\\%s", kitty_registry_base(), sess);
    if (RegGetValueA(HKEY_CURRENT_USER, path, name, RRF_RT_REG_SZ, NULL,
                     raw, &sz) != ERROR_SUCCESS)
        return NULL;
    return _strdup(raw);
}
static void dp_save(const char *sess, const char *pw, const char *pxpw)
{
    char *err = NULL;
    settings_w *w = open_settings_w(sess, &err);
    if (!w)
        return;
    write_setting_s(w, "HostName", "dpapifail.example");
    write_setting_s(w, "Password", pw);
    if (pxpw)
        write_setting_s(w, "ProxyPassword", pxpw);
    close_settings_w(w);
}

static void test_dpapi_fail_registry(void)
{
    char *pw0, *px0, *pw1, *px1, *line;
    int kept0 = kitty_mpw_kept_count(), dp0 = kitty_mpw_kept_dpapi_count();

    kitty_set_master_pw_locked_save(dp_kept);
    dp_reports = 0;
    dp_save(DSESS1, "dp-first", "dp-px-first");
    pw0 = reg_raw(DSESS1, "Password");
    px0 = reg_raw(DSESS1, "ProxyPassword");
    check(pw0 && !strncmp(pw0, "DPAPI1:", 7) && px0 && !strncmp(px0, "DPAPI1:", 7),
          "dpapi fail, registry: the first save is DPAPI1");

    kitty_selftest_dpapi_fail(DP_ERR);
    dp_save(DSESS1, "dp-second", "dp-px-second");
    pw1 = reg_raw(DSESS1, "Password");
    px1 = reg_raw(DSESS1, "ProxyPassword");
    check(pw0 && pw1 && !strcmp(pw0, pw1) && px0 && px1 && !strcmp(px0, px1),
          "dpapi fail, registry: a changed password keeps the stored value");
    check(pw1 && !strstr(pw1, "dp-second") && px1 && !strstr(px1, "dp-px-second"),
          "dpapi fail, registry: ...never the plaintext");
    check(dp_reports == 1,
          "dpapi fail, registry: Password + ProxyPassword of one save report once");
    check(!strcmp(dp_cap, "KiTTY++ password encryption") &&
          dp_text_is(DP_HEAD_PW, "(error 5)): the password of session '"
                     DSESS1 "' was not saved."),
          "dpapi fail, registry: the report names Windows' reason and the session");
    check(kitty_mpw_kept_count() - kept0 == 1 &&
          kitty_mpw_kept_dpapi_count() - dp0 == 1,
          "dpapi fail, registry: counted as kept (and as a DPAPI refusal)");

    /* a session that had no password: none is stored */
    del_settings(DSESS2);
    dp_save(DSESS2, "dp-new", NULL);
    line = reg_raw(DSESS2, "Password");
    check(line == NULL, "dpapi fail, registry: a new password stores no value at all");
    check(dp_reports == 2, "dpapi fail, registry: ...and is reported");
    free(line);

    line = kitty_secret_wrap_current_backend("dp-wrap");
    check(line == NULL, "dpapi fail, registry: the backend wrap refuses (no plaintext)");
    free(line);
    /* the -pwfile line for a helper is no stored secret: it keeps its plain
     * fallback, the format -pwfile has always taken */
    line = kitty_pwfile_line("dp-pwfile");
    check(line && !strcmp(line, "dp-pwfile") && !kitty_pwfile_line_is_protected(line),
          "dpapi fail: the helper's password file keeps its plain fallback");
    free(line);

    kitty_selftest_dpapi_fail(0);
    dp_save(DSESS1, "dp-third", NULL);
    pw1 = (free(pw1), reg_raw(DSESS1, "Password"));
    check(pw1 && !strncmp(pw1, "DPAPI1:", 7) && pw0 && strcmp(pw0, pw1),
          "dpapi fail, registry: DPAPI back, the next save stores again");
    free(pw0); free(px0); free(pw1); free(px1);
    del_settings(DSESS1);
    del_settings(DSESS2);
    kitty_set_master_pw_locked_save(NULL);
}

static void test_dpapi_fail_portable(void)
{
    char *tmp, *root, *sess, *fpath;
    char *fb, *before, *after, *w;
    int lk, sk;
    int kept0 = kitty_mpw_kept_count();

    tmp = st_temp();
    root = st_path("%skitty-selftest-dpapifail-%lu",
             tmp, (unsigned long)GetCurrentProcessId());
    sess = st_path("%s\\Sessions", root);
    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sess, NULL);
    kitty_set_session_dir(sess);
    kitty_set_storage_mode(1);
    kitty_set_portable_password_protection("dpapi");
    kitty_set_master_pw_locked_save(dp_kept);
    dp_reports = 0;

    dp_save(DSESS3, "dpp-first", NULL);
    fpath = st_path("%s\\%s", sess, DSESS3);
    fb = read_whole_file(fpath);
    before = fb ? password_line(fb) : NULL;
    /* the folder store escapes the marker's ':' as %3A (folderstore.but) */
    check(before && (!strncmp(before, "Password=DPAPI1:", 16) ||
                     !strncmp(before, "Password=DPAPI1%3A", 18)),
          "dpapi fail, portable dpapi: the first save is DPAPI1");
    free(fb);

    kitty_selftest_dpapi_fail(DP_ERR);
    dp_save(DSESS3, "dpp-second", NULL);
    fb = read_whole_file(fpath);
    after = fb ? password_line(fb) : NULL;
    check(before && after && !strcmp(before, after),
          "dpapi fail, portable dpapi: a changed password keeps the stored line");
    check(fb && !strstr(fb, "dpp-second"),
          "dpapi fail, portable dpapi: ...never the plaintext");
    check(dp_reports == 1 && !strcmp(dp_cap, "KiTTY++ password encryption") &&
          dp_text_is(DP_HEAD_PW, "(error 5)): the password of session '"
                     DSESS3 "' was not saved."),
          "dpapi fail, portable dpapi: reported with the session's file");
    free(fb); free(before); free(after);

    /* the named proxy, the login script and a .ktx under the same policy */
    w = kitty_secret_wrap_current_backend_kept("dpp-proxy", &lk);
    check(w == NULL && lk == 1, "dpapi fail, portable dpapi: a named proxy's wrap refuses");
    ksec_report_locked_save(KSEC_KEPT_PROXY, "dp-proxy");
    check(dp_text_is(DP_HEAD_PW, "(error 5)): the password of named proxy 'dp-proxy' was not saved."),
          "dpapi fail, portable dpapi: ...reported for the named proxy");
    w = kitty_secret_wrap_current_backend_kept("bG9naW46AHVzZXIA", &lk);
    check(w == NULL && lk == 1, "dpapi fail, portable dpapi: a login script's wrap refuses");
    ksec_report_locked_save(KSEC_KEPT_SCRIPT, "dp-script");
    check(dp_text_is(DP_HEAD_SCRIPT, "(error 5)): the login script of session 'dp-script' was not saved."),
          "dpapi fail, portable dpapi: ...reported for the login script");
    w = kitty_secret_wrap_export("dpp-export", KSEC_EXPORT_SESSION_PW, "dp-export",
                                 &lk, &sk);
    check(w == NULL && lk == 1 && sk == 0, "dpapi fail, portable dpapi: a .ktx export's wrap refuses");
    ksec_report_locked_save(KSEC_KEPT_EXPORT, "C:\\dp\\out.ktx");
    check(dp_text_is(DP_HEAD_PW, "(error 5)): no password was written to 'C:\\dp\\out.ktx'."),
          "dpapi fail, portable dpapi: ...reported for the export file");
    check(dp_reports == 4 && kitty_mpw_kept_count() - kept0 == 4,
          "dpapi fail, portable dpapi: every refusal reported and counted");
    w = kitty_secret_wrap_current_backend("dpp-plainwrap");
    check(w == NULL, "dpapi fail, portable dpapi: the backend wrap refuses (no plaintext)");
    free(w);

    /* legacy stays the user's explicit plain choice */
    kitty_set_portable_password_protection("legacy");
    w = kitty_secret_wrap_current_backend_kept("dpp-legacy", &lk);
    check(w && !strcmp(w, "dpp-legacy") && lk == 0,
          "dpapi fail, portable legacy: plain as chosen, no refusal");
    free(w);

    kitty_selftest_dpapi_fail(0);
    kitty_set_portable_password_protection("master");
    kitty_set_master_pw_locked_save(NULL);
    kitty_set_storage_mode(0);
    kitty_set_session_dir("");
    ro_rmtree(root);
}

static void test_mpw_locked_refuses(void)
{
    char *tmp, *root, *sess, *sec;
    unsigned char salt[KITTY_MPW_SALT_LEN], key[KITTY_MPW_DERIVED_LEN];
    char *ver, *saltb64, *w;
    int lk, sk;

    tmp = st_temp();
    root = st_path("%skitty-selftest-mpwlocked-%lu",
             tmp, (unsigned long)GetCurrentProcessId());
    sess = st_path("%s\\Sessions", root);
    sec = st_path("%s\\Security", root);
    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sess, NULL);
    CreateDirectoryA(sec, NULL);
    /* a salt of its own: test_portable's key is cached for its salt and
     * would unlock this store without a passphrase */
    for (int i = 0; i < KITTY_MPW_SALT_LEN; i++)
        salt[i] = (unsigned char)(0x60 + i);
    kitty_mpw_derive(PPASS, salt, sizeof(salt), key);
    ver = kitty_mpw_protect("KiTTY-MPW-verify", key);
    saltb64 = ksec_b64_encode(salt, sizeof(salt));
    smemclr(key, sizeof(key));
    check(ver && saltb64 && write_text(sec, "MasterPwSalt", saltb64) &&
          write_text(sec, "MasterPwVerifier", ver),
          "mpw locked: store seeded");
    free(saltb64);
    sfree(ver);
    kitty_set_session_dir(sess);
    kitty_set_storage_mode(1);
    kitty_set_portable_password_protection("master");
    kitty_set_master_passphrase("wrong-master-pw");   /* locked */
    kitty_set_master_pw_locked_save(dp_kept);
    dp_reports = 0;

    w = kitty_secret_wrap_current_backend_kept("mpl-proxy", &lk);
    check(w == NULL && lk == 1, "mpw locked: a named proxy's wrap refuses, no DPAPI");
    free(w);
    ksec_report_locked_save(KSEC_KEPT_PROXY, "mpl-proxy");
    check(!strcmp(dp_cap, "KiTTY++ master password") &&
          !strcmp(dp_text, "The master password is locked: the password of named proxy 'mpl-proxy' was not saved."),
          "mpw locked: ...reported as locked (not as DPAPI)");
    w = kitty_secret_wrap_current_backend_kept("bG9naW46AHVzZXIA", &lk);
    check(w == NULL && lk == 1, "mpw locked: a login script's wrap refuses, no DPAPI");
    free(w);
    ksec_report_locked_save(KSEC_KEPT_SCRIPT, "mpl-script");
    check(!strcmp(dp_text, "The master password is locked: the login script of session 'mpl-script' was not saved."),
          "mpw locked: ...reported for the login script");
    w = kitty_secret_wrap_export("mpl-export", KSEC_EXPORT_SESSION_PW, "mpl-export",
                                 &lk, &sk);
    check(w == NULL && lk == 1 && sk == 0, "mpw locked: a .ktx export's wrap refuses, no DPAPI");
    free(w);
    ksec_report_locked_save(KSEC_KEPT_EXPORT, "C:\\mpl\\out.ktx");
    check(!strcmp(dp_text, "The master password is locked: no password was written to 'C:\\mpl\\out.ktx'."),
          "mpw locked: ...reported for the export file");
    w = kitty_secret_wrap_current_backend("mpl-plainwrap");
    check(w == NULL, "mpw locked: the non-kept backend wrap refuses too (its DPAPI fallback is gone)");
    free(w);
    check(dp_reports == 3, "mpw locked: one report per refused save");

    kitty_set_master_pw_locked_save(NULL);
    kitty_set_master_passphrase(NULL);
    kitty_set_storage_mode(0);
    kitty_set_session_dir("");
    ro_rmtree(root);
}

/* Two reports within two seconds whose files differ only after their
 * first 300 characters are two reports, each with its file in full. The
 * repeat was judged on a key cut at 267 characters, which made the second
 * one a repeat of the first. */
static void test_locked_save_long_where(void)
{
    char *common = st_fill('w', 300);
    char *w1 = st_path("C:\\%s%s", common, st_fill('a', 297));
    char *w2 = st_path("C:\\%s%s", common, st_fill('b', 297));

    kitty_set_master_pw_locked_save(dp_kept);
    dp_reports = 0;
    ksec_report_locked_save(KSEC_KEPT_EXPORT, w1);
    check(strlen(w1) == 600 && dp_reports == 1 && strstr(dp_text, w1) != NULL,
          "long file name: the report names its 600-character file in full");
    ksec_report_locked_save(KSEC_KEPT_EXPORT, w2);
    check(dp_reports == 2,
          "long file name: a second file sharing the first 300 characters is reported too");
    check(strstr(dp_text, w2) != NULL,
          "long file name: ...naming the second file in full");
    ksec_report_locked_save(KSEC_KEPT_EXPORT, w2);
    check(dp_reports == 2,
          "long file name: the same file again within two seconds is not reported again");
    kitty_set_master_pw_locked_save(NULL);
}

/* ---------- values longer than the old fixed buffers ----------
 *
 * Each case gives a value past the length the code used to cut at. It
 * must come back in full or be refused: never a shorter value
 * that names something else. Folders deeper than the ANSI calls reach are
 * made with the wide calls and a \\?\ prefix. */

/* "\\?\" and path in wide characters (sfree it), NULL when not converted */
static wchar_t *lp_wide(const char *path)
{
    wchar_t *w = kitty_acp_to_wide_dup(path), *r;
    size_t n;
    if (!w)
        return NULL;
    n = wcslen(w);
    r = snewn(n + 5, wchar_t);
    wcscpy(r, L"\\\\?\\");
    wcscpy(r + 4, w);
    sfree(w);
    return r;
}
static int lp_mkdir(const char *path)
{
    wchar_t *w = lp_wide(path);
    int ok = w && CreateDirectoryW(w, NULL);
    sfree(w);
    return ok;
}
static void lp_rmdir(const char *path)
{
    wchar_t *w = lp_wide(path);
    if (w)
        RemoveDirectoryW(w);
    sfree(w);
}
/* The short (8.3) or the long form of a \\?\ path, its prefix taken off,
 * in the ANSI code page (sfree it), NULL when Windows gave none */
static char *lp_name(const wchar_t *w, int want_long)
{
    DWORD need = want_long ? GetLongPathNameW(w, NULL, 0) :
                             GetShortPathNameW(w, NULL, 0);
    DWORD n;
    wchar_t *buf;
    char *r = NULL;
    if (!need)
        return NULL;
    buf = snewn(need + 1, wchar_t);
    n = want_long ? GetLongPathNameW(w, buf, need + 1) :
                    GetShortPathNameW(w, buf, need + 1);
    if (n && n < need + 1)
        r = kitty_wide_to_acp_dup(wcsncmp(buf, L"\\\\?\\", 4) ? buf : buf + 4);
    sfree(buf);
    return r;
}

/* The host CA names the folder store lists; *first gets the first one
 * (sfree it), -1 when no list was opened */
static int ca_count(char **first)
{
    host_ca_enum *e = enum_host_ca_start();
    int n = 0;
    *first = NULL;
    if (!e)
        return -1;
    for (;;) {
        strbuf *sb = strbuf_new();
        if (!enum_host_ca_next(e, sb)) {
            strbuf_free(sb);
            break;
        }
        if (!*first)
            *first = dupstr(sb->s);
        strbuf_free(sb);
        n++;
    }
    enum_host_ca_finish(e);
    return n;
}

/* The host CA list of a folder store whose root has 250 characters:
 * <root>\SshHostCAs\* is longer than FindFirstFileA takes, so nothing is
 * listed. Its cut at 259 characters, <root>\SshHostC, is a file put
 * there, which the old fixed pattern buffer listed as a CA. A short root
 * with one CA file is the control. */
static void test_host_ca_long_root(void)
{
    char *tmp = st_temp(), *croot, *cdir, *base, *root, *decoy, *d;
    char *first = NULL;
    unsigned long pid = (unsigned long)GetCurrentProcessId();
    size_t pad;
    int n;
    FILE *fp;

    croot = st_path("%skitty-selftest-ca-%lu", tmp, pid);
    cdir = st_path("%s\\SshHostCAs", croot);
    CreateDirectoryA(croot, NULL);
    CreateDirectoryA(cdir, NULL);
    kitty_set_session_dir(st_path("%s\\Sessions", croot));
    kitty_set_storage_mode(1);
    check(write_text(cdir, "ca-one", "x"), "host CA, short root: a CA file is there");
    n = ca_count(&first);
    check(n == 1 && first && !strcmp(first, "ca-one"),
          "host CA, short root: the CA file is listed");
    sfree(first);
    ro_rmtree(croot);

    base = st_path("%skitty-selftest-cacut-%lu", tmp, pid);
    if (strlen(base) + 2 > 250) {
        printf("SKIP  host CA, 250-character root: %%TEMP%% is too long for it (not run)\n");
    } else {
        pad = 250 - strlen(base) - 1;
        root = st_path("%s\\%s", base, st_fill('r', pad));
        decoy = st_path("%s\\SshHostC", root);
        CreateDirectoryA(base, NULL);
        check(strlen(root) == 250 && lp_mkdir(root),
              "host CA, 250-character root: the root is made");
        if ((fp = fopen(decoy, "wb")) != NULL) {
            fputs("decoy\n", fp);
            fclose(fp);
        }
        check(strlen(decoy) == 259 && GetFileAttributesA(decoy) != INVALID_FILE_ATTRIBUTES,
              "host CA, 250-character root: a file at the 259-character cut <root>\\SshHostC");
        kitty_set_session_dir(st_path("%s\\Sessions", root));
        d = portable_subdir_path("SshHostCAs");
        check(d && !strcmp(d, st_path("%s\\SshHostCAs", root)),
              "host CA, 250-character root: the CA folder is <root>\\SshHostCAs");
        sfree(d);
        n = ca_count(&first);
        check(n == 0,
              "host CA, 250-character root: nothing is listed (the file at the cut is no CA)");
        if (n > 0)
            printf("      listed first: '%s'\n", first ? first : "");
        sfree(first);
        DeleteFileA(decoy);
        lp_rmdir(root);
        RemoveDirectoryA(base);
    }
    kitty_set_storage_mode(0);
    kitty_set_session_dir("");
}

/* The three folder setters of kitty_storage.c hold 1500 characters in
 * full: each was a 1024-byte array. */
static void test_folder_setters(void)
{
    char *s = st_path("C:\\%s", st_fill('s', 1497));
    char *c = st_path("C:\\%s", st_fill('c', 1497));
    char *h = st_path("C:\\%s", st_fill('h', 1497));
    char *got;

    kitty_set_session_dir(s);
    check(strlen(s) == 1500 && !strcmp(kitty_session_dir(), s),
          "folder setters: the session folder reads back in full");
    kitty_set_storage_mode(1);
    kitty_set_config_dir(c);
    got = portable_config_subdir("Launcher");
    check(got && !strcmp(got, st_path("%s\\Launcher", c)),
          "folder setters: the configuration folder reads back in full");
    sfree(got);
    kitty_set_hostkey_dir(h);
    check(!strcmp(kitty_hostkey_dir(), h),
          "folder setters: the host-key folder reads back in full");
    got = portable_subdir_path("SshHostKeys");
    check(got && !strcmp(got, h),
          "folder setters: ...and is the host-key folder the store uses");
    sfree(got);
    kitty_set_hostkey_dir("");
    kitty_set_config_dir("");
    kitty_set_storage_mode(0);
    kitty_set_session_dir("");
}

/* .sav text values (kitty_regbackup.c loader): \\ and \" decoded once.
 * Was: every run of backslashes cut to one - a UNC path lost its leading
 * backslash, a quote kept its backslash. */
static void test_reg_sz_unescape(void)
{
    static const struct { const char *in, *want, *what; } c[] = {
        { "C:\\\\keys\\\\a.ppk", "C:\\keys\\a.ppk", "a drive path" },
        { "\\\\\\\\srv\\\\share\\\\a.ppk", "\\\\srv\\share\\a.ppk", "a UNC path keeps both leading backslashes" },
        { "run \\\"x\\\"", "run \"x\"", "an escaped double quote" },
        { "a\\\\\\\\\\\\b", "a\\\\\\b", "three backslashes in a row" },
        { "tab\\t", "tab\\t", "another character after a backslash: kept" },
        { "", "", "an empty value" },
    };
    for (size_t i = 0; i < sizeof(c) / sizeof(c[0]); i++) {
        char *v = dupstr(c[i].in);
        kitty_reg_sz_unescape(v);
        check(strcmp(v, c[i].want) == 0, c[i].what);
        if (strcmp(v, c[i].want) != 0)
            printf("      got '%s', want '%s'\n", v, c[i].want);
        sfree(v);
    }
}

/* Session folder names (CleanFolderName): '/' to '\', no blanks around a
 * '\'. A blank byte placed before the name: left untouched. Was: blanks
 * before the first '\' read and shifted past the start of the name. */
static void test_clean_folder_name(void)
{
    static const struct { const char *in, *want, *what; } c[] = {
        { " \\x", "\\x", "one blank before the first backslash" },
        { "  \\x", "\\x", "two blanks before the first backslash" },
        { "a / b", "a\\b", "slash with blanks around it" },
        { "a\\  b", "a\\b", "blanks after a backslash" },
        { "plain", "plain", "a name without a backslash" },
    };
    for (size_t i = 0; i < sizeof(c) / sizeof(c[0]); i++) {
        char *buf = dupprintf(" %s", c[i].in);   /* buf[0]: the guard byte */
        CleanFolderName(buf + 1);
        check(strcmp(buf + 1, c[i].want) == 0 && buf[0] == ' ', c[i].what);
        if (strcmp(buf + 1, c[i].want) != 0 || buf[0] != ' ')
            printf("      got '%s' (guard '%c'), want '%s'\n", buf + 1,
                   buf[0], c[i].want);
        sfree(buf);
    }
}

/* sshhostkeys= with a folder with missing parents: made in full at the
 * first host key, the key stored */
static void test_hostkey_dir_missing(void)
{
    char *tmp = st_temp();
    char *root = st_path("%skitty-selftest-hkdir-%lu", tmp,
                         (unsigned long)GetCurrentProcessId());
    char *sess = st_path("%s\\Sessions", root);
    char *hk = st_path("%s\\keys\\a\\b", root);
    WIN32_FIND_DATAA fd;
    HANDLE h;
    int n = 0;

    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sess, NULL);
    kitty_set_session_dir(sess);
    kitty_set_storage_mode(1);
    kitty_set_hostkey_dir(hk);
    store_host_key(NULL, "hkdir.example", 22, "ssh-ed25519", "0xhkdir");
    h = FindFirstFileA(st_path("%s\\*", hk), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
                n++;
                DeleteFileA(st_path("%s\\%s", hk, fd.cFileName));
            }
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
    printf("      host-key folder: %d file(s) (the key and its stamps)\n", n);
    check(n >= 1, "host-key folder with missing parents: made, the key stored");
    kitty_set_hostkey_dir("");
    kitty_set_storage_mode(0);
    kitty_set_session_dir("");
    RemoveDirectoryA(hk);
    RemoveDirectoryA(st_path("%s\\keys\\a", root));
    RemoveDirectoryA(st_path("%s\\keys", root));
    RemoveDirectoryA(sess);
    RemoveDirectoryA(root);
}

/* The helpers of kitty_oldwin.c read a value past MAX_PATH in full, or
 * answer NULL: never a cut one. */
static void test_full_reads(void)
{
    char *tmp = st_temp(), *lt, *got, *want, *big;
    unsigned long pid = (unsigned long)GetCurrentProcessId();

    /* kitty_temp_path_dup under a TMP and TEMP of 300 characters */
    lt = long_temp_value(tmp);
    env_temp_set(lt);
    got = kitty_temp_path_dup();
    env_temp_restore();
    want = st_path("%s\\", lt);
    /* a cut one is a start of want, shorter than it and longer than the
     * real %TEMP% it was built on. Windows' own fallback for an unusable
     * TMP (the profile folder) is shorter than that: another folder, no cut */
    check(!got || strlen(got) >= strlen(want) || strlen(got) <= strlen(tmp) ||
          strncmp(got, want, strlen(got)),
          "kitty_temp_path_dup: a 300-character %TEMP% in full, or NULL, never cut");
    if (got && strcmp(got, want))
        printf("NOTE  kitty_temp_path_dup answered another folder: %s\n", got);
    sfree(got);

    /* kitty_expand_env_strict_dup: 600 characters, and 40000 (past the
     * 32K ExpandEnvironmentStrings works in) */
    big = st_fill('v', 600);
    SetEnvironmentVariableA("KITTY_SELFTEST_LONGVAR", big);
    got = kitty_expand_env_strict_dup("%KITTY_SELFTEST_LONGVAR%\\x");
    check(got && !strcmp(got, st_path("%s\\x", big)),
          "kitty_expand_env_strict_dup: a 600-character variable in full");
    sfree(got);
    big = st_fill('V', 20000);
    SetEnvironmentVariableA("KITTY_SELFTEST_LONGVAR", big);
    got = kitty_expand_env_strict_dup("%KITTY_SELFTEST_LONGVAR%%KITTY_SELFTEST_LONGVAR%");
    want = st_path("%s%s", big, big);
    check(!got || !strcmp(got, want),
          "kitty_expand_env_strict_dup: 40000 characters in full, or NULL");
    if (got && strcmp(got, want))
        printf("      got %u characters\n", (unsigned)strlen(got));
    sfree(got);
    SetEnvironmentVariableA("KITTY_SELFTEST_LONGVAR", NULL);

    /* kitty_long_path_dup: the 8.3 form (under 260) of a folder whose
     * long form is past 260 */
    {
        char *root = st_path("%skitty-selftest-lp-%lu", tmp, pid);
        char *c1 = st_path("%s\\%s", root, st_fill('L', 130));
        char *c2 = st_path("%s\\%s", c1, st_fill('M', 130));
        char *lform, *shortp;
        wchar_t *w2;
        int made;

        CreateDirectoryA(root, NULL);
        made = lp_mkdir(c1) && lp_mkdir(c2);
        w2 = lp_wide(c2);
        lform = w2 ? lp_name(w2, 1) : NULL;
        shortp = w2 ? lp_name(w2, 0) : NULL;
        if (!made || !lform || !shortp) {
            check(0, "kitty_long_path_dup: the deep folder and its names are made");
        } else if (!strchr(shortp, '~') || strlen(shortp) >= MAX_PATH) {
            printf("SKIP  kitty_long_path_dup: no 8.3 name under 260 characters"
                   " on this volume (not run)\n");
        } else {
            got = kitty_long_path_dup(shortp);
            check(strlen(lform) > 259 && (!got || !strcmp(got, lform)),
                  "kitty_long_path_dup: the long form past 260 in full, or NULL");
            if (got && strcmp(got, lform))
                printf("      got: %s\n", got);
            else
                printf("      %s\n", got ? "answered in full" : "answered NULL");
            sfree(got);
        }
        sfree(lform);
        sfree(shortp);
        sfree(w2);
        lp_rmdir(c2);
        lp_rmdir(c1);
        RemoveDirectoryA(root);
    }
}

/* unmungestr writes at most outlen bytes, the last of them a NUL. The
 * bytes after them stay as they were. It used to stop at outlen without
 * a NUL. With outlen 0 it did not stop at all. want NULL: nothing
 * written. */
static int um_case(const char *in, int outlen, const char *want)
{
    char buf[16];
    int i, ok = 1;
    memset(buf, 'G', sizeof(buf));
    unmungestr(in, buf, outlen);
    if (want)
        ok = !memcmp(buf, want, strlen(want) + 1);
    for (i = outlen; i < (int)sizeof(buf); i++)
        if (buf[i] != 'G')
            ok = 0;
    return ok;
}

static void test_munge_bounds(void)
{
    size_t n = 6000, i, guard = 8;
    char *in = st_keep(snewn(n + 1, char));
    char *out = st_keep(snewn(3 * n + 1 + guard, char));
    char *dup, *back;
    int ok;

    check(um_case("abc", 0, NULL), "unmungestr: outlen 0 writes nothing");
    check(um_case("abc", 1, ""), "unmungestr: outlen 1 is an empty string, nothing after it");
    check(um_case("abcdef", 4, "abc"), "unmungestr: outlen 4 holds three bytes and the NUL");
    check(um_case("abc", 4, "abc"), "unmungestr: an exact fit");
    check(um_case("%41%42", 2, "A"), "unmungestr: \"%41%42\" into 2 is \"A\"");
    check(um_case("%41%42", 3, "AB"), "unmungestr: \"%41%42\" into 3 is \"AB\"");

    /* 6000 bytes that each escape to three characters */
    for (i = 0; i < n; i++)
        in[i] = " \\:%"[i % 4];
    in[n] = '\0';
    memset(out, 'G', 3 * n + 1 + guard);
    mungestr(in, out);
    ok = out[3 * n] == '\0' && strlen(out) == 3 * n;
    for (i = 3 * n + 1; i < 3 * n + 1 + guard; i++)
        if (out[i] != 'G')
            ok = 0;
    check(ok, "mungestr: 6000 escaped bytes are 18000 characters, nothing written after them");
    dup = mungestr_dup(in);
    check(dup && !strcmp(dup, out), "mungestr_dup: the same 18000 characters");
    back = dup ? unmungestr_dup(dup) : NULL;
    check(back && !strcmp(back, in), "unmungestr_dup: the 6000 bytes back in full");
    sfree(dup);
    sfree(back);
}

/* nothing in dir but . and .. */
static int dir_is_empty(const char *dir)
{
    char *pat = dupprintf("%s\\*", dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pat, &fd);
    int empty = 1;
    sfree(pat);
    if (h == INVALID_HANDLE_VALUE)
        return 1;
    do {
        if (strcmp(fd.cFileName, ".") && strcmp(fd.cFileName, ".."))
            empty = 0;
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    return empty;
}

/* kitty_make_folder (the store folders): a path too long for Windows is
 * refused (0) and makes no folder. A short path is made. */
static void test_makedir_long(void)
{
    char *tmp = st_temp();
    char *base = st_path("%skitty-selftest-mkdir-%lu",
                         tmp, (unsigned long)GetCurrentProcessId());
    char *p17000, *p16381, *ctl;
    DWORD a;

    CreateDirectoryA(base, NULL);
    p17000 = st_path("%s\\%s", base, st_fill('x', 17000 - strlen(base) - 1));
    p16381 = st_path("%s\\%s", base, st_fill('y', 16381 - strlen(base) - 1));
    check(strlen(p17000) == 17000 && kitty_make_folder(p17000) == 0,
          "kitty_make_folder: a 17000-character path is refused (no crash)");
    check(strlen(p16381) == 16381 && kitty_make_folder(p16381) == 0,
          "kitty_make_folder: a 16381-character path is refused");
    check(dir_is_empty(base), "kitty_make_folder: ...and no folder is made for either");
    ctl = st_path("%s\\a\\b", base);
    check(kitty_make_folder(ctl) == 1, "kitty_make_folder: a short path is made");
    a = GetFileAttributesA(ctl);
    check(a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY),
          "kitty_make_folder: ...and is a folder");
    ro_rmtree(base);
}

/* ---------- classic KiTTY's stored forms, protected by every save ----------
 *
 * A session classic KiTTY wrote keeps its three at-rest-protected settings in
 * classic forms: the Password bcrypt-encoded (keyed on the host name, the
 * terminal type and "KiTTY"), the ProxyPassword in clear, the login script
 * (ScriptfileContent) scrambled with the built-in key. Every save stores
 * them protected, also when it does not change them and with "save only
 * non-default settings" on; PortablePasswordProtection=legacy writes the
 * obfuscated ones in clear; a refused protection keeps the stored value and
 * reports it; a write of a few values (a folder move, the Session Lockdown
 * switch) leaves all three as stored. The folder store (a classic
 * "Key\value\" file) and the registry store (classic KiTTY's hive copied
 * value for value into ours) alike.
 */
#define CHOST     "classic.example"
#define CSECRET   "Classic-pw-2026"
#define CPROXY    "Classic-proxy-2026"
#define CSCRIPT   "login: send-this-2026"

/* A password in classic KiTTY's stored form, kept until the run ends.
 * Encoded in place: room for bcrypt's base64 form, under 4n + 64. */
static char *classic_form(const char *pw, const char *host)
{
    char *enc = st_keep(snewn(4 * strlen(pw) + 64, char));
    strcpy(enc, pw);
    cryptpassword(0, enc, host, "xterm");
    return enc;
}
/* A login script in classic KiTTY's stored form (the built-in key). */
static char *classic_script_form(const char *text)
{
    char *enc = st_keep(snewn(4 * strlen(text) + 64, char));
    strcpy(enc, text);
    cryptstring(0, enc, MASTER_PASSWORD);
    return enc;
}
/* kitty.exe's decoder of that form, as it hands it to the store */
static unsigned char *classic_script_decode(const char *stored, int *len)
{
    char *buf = dupstr(stored);
    int l = decryptstring(0, buf, MASTER_PASSWORD);
    if (l <= 0) {
        sfree(buf);
        return NULL;
    }
    *len = l;
    return (unsigned char *)buf;
}

/* The value of "<key>=" in a session file's text, malloc'd; NULL = none. */
static char *file_value(const char *buf, const char *key)
{
    size_t kl = strlen(key);
    const char *p = buf;
    while (p && *p) {
        if (!strncmp(p, key, kl) && p[kl] == '=') {
            /* unmunged: the file escapes ':' and others as %HH */
            size_t n = strcspn(p + kl + 1, "\r\n"), i, o = 0;
            const char *s = p + kl + 1;
            char *v = malloc(n + 1);
            if (!v)
                return NULL;
            for (i = 0; i < n; i++) {
                unsigned hv;
                if (s[i] == '%' && i + 2 < n && sscanf(s + i + 1, "%2x", &hv) == 1) {
                    v[o++] = (char)hv;
                    i += 2;
                } else {
                    v[o++] = s[i];
                }
            }
            v[o] = '\0';
            return v;
        }
        p = strchr(p, '\n');
        if (p) p++;
    }
    return NULL;
}

/* The login script a stored value holds: protected, opened, the text. */
static int script_reads_back(const char *stored)
{
    char *b64 = NULL;
    unsigned char *raw = NULL;
    int n = 0, ok;
    if (!stored || !kitty_secret_is_marked(stored) ||
        strncmp(stored, "PLAIN:", 6) == 0)
        return 0;
    if (kitty_secret_unwrap(stored, &b64) != 1 || !b64)
        return 0;
    raw = ksec_b64_decode(b64, &n);
    ok = raw && n == (int)strlen(CSCRIPT) && !memcmp(raw, CSCRIPT, n);
    free(raw);
    free(b64);
    return ok;
}

static int classic_reports = 0;
static void classic_kept(const char *cap, const char *msg)
{
    classic_reports++;
}

#define CW_PW 1
#define CW_PX 2
#define CW_SC 4

/* A session file as classic KiTTY writes it, with the settings in `what`;
 * the forms written are kept in cl_pw / cl_sc. */
static const char *cl_pw = "", *cl_sc = "";
static int classic_file(const char *path, int what)
{
    FILE *fp = fopen(path, "wb");
    if (!fp)
        return 0;
    cl_pw = classic_form(CSECRET, CHOST);
    cl_sc = classic_script_form(CSCRIPT);
    fprintf(fp, "HostName\\%s\\\nTerminalType\\xterm\\\nProtocol\\ssh\\\n", CHOST);
    if (what & CW_PW)
        fprintf(fp, "Password\\%s\\\n", cl_pw);
    if (what & CW_PX)
        fprintf(fp, "ProxyPassword\\%s\\\n", CPROXY);
    if (what & CW_SC)
        fprintf(fp, "ScriptfileContent\\%s\\\n", cl_sc);
    return fclose(fp) == 0;
}
/* The classic lines of the three, as written by classic_file, all there. */
static int classic_lines_kept(const char *buf, int what)
{
    char *l;
    int ok = buf != NULL;
    if (ok && (what & CW_PW)) {
        l = dupprintf("Password\\%s\\", cl_pw);
        ok = strstr(buf, l) != NULL;
        sfree(l);
    }
    if (ok && (what & CW_PX))
        ok = strstr(buf, "ProxyPassword\\" CPROXY "\\") != NULL;
    if (ok && (what & CW_SC)) {
        l = dupprintf("ScriptfileContent\\%s\\", cl_sc);
        ok = strstr(buf, l) != NULL;
        sfree(l);
    }
    return ok;
}

/* A real save that changes nothing: the session loaded and saved as a
 * whole (load_settings, save_settings - what Save in the box does). nd:
 * "save only non-default settings", with Inherit Default Settings. */
static void real_save(const char *sess, int nd)
{
    Conf *c = conf_new();
    char *err;
    if (nd) {
        kitty_set_inherit_default_settings(1);
        kitty_set_save_only_nondefault(1);
    }
    load_settings(sess, c);
    err = save_settings(sess, c);
    if (err) {
        printf("  save_settings(%s): %s\n", sess, err);
        sfree(err);
    }
    conf_free(c);
    if (nd) {
        kitty_set_inherit_default_settings(0);
        kitty_set_save_only_nondefault(0);
    }
}

/* A write of one value only, as a folder move writes Folder. */
static void folder_write(const char *sess, const char *folder)
{
    char *err = NULL;
    settings_w *w = open_settings_w(sess, &err);
    if (!w)
        return;
    write_setting_s(w, "Folder", folder);
    close_settings_w(w);
}

static int classic_prompts = 0;
static char *classic_prompt(int creating)
{
    classic_prompts++;
    return NULL;                        /* cancelled */
}

/* The settings in `what` are stored protected (DPAPI1) and read back. */
static void check_protected_file(const char *label, const char *sess,
                                 const char *fpath, int what)
{
    char *fbuf = read_whole_file(fpath), *v;
    settings_r *r;
    char msg[160];
    if (what & CW_PW) {
        v = fbuf ? file_value(fbuf, "Password") : NULL;
        snprintf(msg, sizeof(msg), "%s: Password stored DPAPI1 (got %.12s)",
                 label, v ? v : "(none)");
        check(v && !strncmp(v, "DPAPI1:", 7), msg);
        free(v);
    }
    if (what & CW_PX) {
        v = fbuf ? file_value(fbuf, "ProxyPassword") : NULL;
        snprintf(msg, sizeof(msg), "%s: ProxyPassword stored DPAPI1 (got %.12s)",
                 label, v ? v : "(none)");
        check(v && !strncmp(v, "DPAPI1:", 7), msg);
        free(v);
    }
    if (what & CW_SC) {
        v = fbuf ? file_value(fbuf, "ScriptfileContent") : NULL;
        snprintf(msg, sizeof(msg), "%s: login script stored protected and reads back (got %.12s)",
                 label, v ? v : "(none)");
        check(script_reads_back(v), msg);
        free(v);
    }
    snprintf(msg, sizeof(msg), "%s: no classic form, no clear text left", label);
    check(fbuf && !strstr(fbuf, "Password\\") && !strstr(fbuf, CSECRET) &&
          !strstr(fbuf, CPROXY) && !strstr(fbuf, "ScriptfileContent\\"), msg);
    if (fbuf) free(fbuf);
    r = open_settings_r(sess);
    if (what & CW_PW) {
        char *pw = r ? read_setting_s(r, "Password") : NULL;
        snprintf(msg, sizeof(msg), "%s: Password reads back", label);
        check(pw && !strcmp(pw, CSECRET), msg);
        if (pw) sfree(pw);
    }
    if (what & CW_PX) {
        char *px = r ? read_setting_s(r, "ProxyPassword") : NULL;
        snprintf(msg, sizeof(msg), "%s: ProxyPassword reads back", label);
        check(px && !strcmp(px, CPROXY), msg);
        if (px) sfree(px);
    }
    if (r) close_settings_r(r);
}

static void test_classic_forms_folder(void)
{
    static const struct { const char *name; int what; int nd; } cases[] = {
        { "zz-cl-pw", CW_PW, 0 },
        { "zz-cl-px", CW_PX, 0 },
        { "zz-cl-sc", CW_SC, 0 },
        { "zz-cl-all", CW_PW | CW_PX | CW_SC, 0 },
        { "zz-cl-all-nd", CW_PW | CW_PX | CW_SC, 1 },
    };
    char *tmp, *root, *sess, *dpath, *fpath;
    size_t i;
    FILE *fp;

    tmp = st_temp();
    root = st_path("%skitty-selftest-classic-%lu",
                   tmp, (unsigned long)GetCurrentProcessId());
    sess = st_path("%s\\Sessions", root);
    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sess, NULL);
    /* Default Settings holding the same three, for the nd case */
    dpath = st_path("%s\\Default Settings", sess);
    fp = fopen(dpath, "wb");
    if (fp) {
        fprintf(fp, "HostName=%s\nPassword=%s\nProxyPassword=%s\nScriptfileContent=%s\n",
                CHOST, CSECRET, CPROXY, classic_script_form(CSCRIPT));
        fclose(fp);
    }

    kitty_set_session_dir(sess);
    kitty_set_storage_mode(1);
    kitty_set_portable_password_protection("dpapi");
    kitty_set_script_classic_decoder(classic_script_decode);

    for (i = 0; i < lenof(cases); i++) {
        char label[64];
        fpath = st_path("%s\\%s", sess, cases[i].name);
        snprintf(label, sizeof(label), "classic file %s", cases[i].name);
        if (!classic_file(fpath, cases[i].what)) {
            check(0, "classic file: could not write the session file (skipped)");
            continue;
        }
        real_save(cases[i].name, cases[i].nd);
        check_protected_file(label, cases[i].name, fpath, cases[i].what);
        DeleteFileA(fpath);
    }

    /* legacy: clear text on purpose - the obfuscated forms written in clear */
    kitty_set_portable_password_protection("legacy");
    fpath = st_path("%s\\zz-cl-legacy", sess);
    if (classic_file(fpath, CW_PW | CW_PX | CW_SC)) {
        char *after, *pw, *px, *sc;
        settings_r *r;
        real_save("zz-cl-legacy", 0);
        after = read_whole_file(fpath);
        pw = after ? file_value(after, "Password") : NULL;
        px = after ? file_value(after, "ProxyPassword") : NULL;
        sc = after ? file_value(after, "ScriptfileContent") : NULL;
        check(pw && !strcmp(pw, CSECRET),
              "classic file, legacy: the Password stored in clear");
        /* clear already: its line stays as read (classic syntax) */
        check((px && !strcmp(px, CPROXY)) || classic_lines_kept(after, CW_PX),
              "classic file, legacy: the ProxyPassword stays in clear");
        check(sc && !strncmp(sc, "PLAIN:", 6) && script_reads_back(sc) == 0,
              "classic file, legacy: the login script stored as legacy stores it (PLAIN:)");
        {
            int n = 0;
            unsigned char *raw = sc ? ksec_b64_decode(sc + 6, &n) : NULL;
            check(raw && n == (int)strlen(CSCRIPT) && !memcmp(raw, CSCRIPT, n),
                  "classic file, legacy: ...holding the script's text");
            free(raw);
        }
        check(after && !classic_lines_kept(after, CW_PW) &&
              !classic_lines_kept(after, CW_SC),
              "classic file, legacy: no classic form left");
        r = open_settings_r("zz-cl-legacy");
        {
            char *rp = r ? read_setting_s(r, "Password") : NULL;
            check(rp && !strcmp(rp, CSECRET), "classic file, legacy: Password reads back");
            if (rp) sfree(rp);
        }
        if (r) close_settings_r(r);
        free(pw);
        free(px);
        free(sc);
        free(after);
        DeleteFileA(fpath);
    }

    /* refused: DPAPI failing - every stored value kept, the refusal reported */
    kitty_set_portable_password_protection("dpapi");
    kitty_set_master_pw_locked_save(classic_kept);
    kitty_selftest_dpapi_fail(ERROR_ACCESS_DENIED);
    fpath = st_path("%s\\zz-cl-refused", sess);
    if (classic_file(fpath, CW_PW | CW_PX | CW_SC)) {
        char *after;
        classic_reports = 0;
        real_save("zz-cl-refused", 0);
        after = read_whole_file(fpath);
        check(classic_lines_kept(after, CW_PW | CW_PX | CW_SC) &&
              !strstr(after, "Password=" CSECRET) && !strstr(after, "DPAPI1"),
              "classic file, the protection refused: every stored value kept");
        check(classic_reports > 0, "classic file, the protection refused: reported");
        free(after);
        DeleteFileA(fpath);
    }
    kitty_selftest_dpapi_fail(0);
    kitty_set_master_pw_locked_save(NULL);

    /* a write of a few values - a folder move, the Session Lockdown switch -
     * leaves the three as stored, under the master-password policy with no
     * master password unlocked: no prompt; the next real save protects them */
    kitty_set_portable_password_protection("");
    kitty_set_master_passphrase(NULL);
    kitty_set_master_pw_prompt(classic_prompt);
    fpath = st_path("%s\\zz-cl-partial", sess);
    if (classic_file(fpath, CW_PW | CW_PX | CW_SC)) {
        char *after;
        classic_prompts = 0;
        folder_write("zz-cl-partial", "Moved");
        kitty_session_set_lockdown("zz-cl-partial", 1);
        kitty_session_set_lockdown("zz-cl-partial", 0);
        after = read_whole_file(fpath);
        check(classic_prompts == 0, "classic file, a folder move and the Lockdown switch: no master-password prompt");
        check(classic_lines_kept(after, CW_PW | CW_PX | CW_SC),
              "classic file, a folder move and the Lockdown switch: the three stored as they were");
        check(after && strstr(after, "Folder=Moved") != NULL,
              "classic file, the folder move: Folder written");
        free(after);

        /* the "always" answers of a running window: one value each */
        classic_prompts = 0;
        check(kitty_session_write_value("zz-cl-partial", "OSC52ClipboardRead", NULL, 2) &&
              kitty_session_write_value("zz-cl-partial", "Far2lClientIds", "qa-far2l-id", 0),
              "classic file, the OSC 52 and far2l \"always\" answers: written");
        after = read_whole_file(fpath);
        check(classic_prompts == 0, "classic file, the \"always\" answers: no master-password prompt");
        check(classic_lines_kept(after, CW_PW | CW_PX | CW_SC),
              "classic file, the \"always\" answers: the three stored as they were");
        check(after && strstr(after, "OSC52ClipboardRead=2") &&
              strstr(after, "Far2lClientIds=qa-far2l-id"),
              "classic file, the \"always\" answers: each answer in the file");
        free(after);
        kitty_set_master_pw_prompt(NULL);
        kitty_set_portable_password_protection("dpapi");
        real_save("zz-cl-partial", 0);
        check_protected_file("classic file, the next real save", "zz-cl-partial",
                             fpath, CW_PW | CW_PX | CW_SC);
        DeleteFileA(fpath);
    }
    kitty_set_master_pw_prompt(NULL);

    kitty_set_script_classic_decoder(NULL);
    kitty_set_portable_password_protection("");
    kitty_set_storage_mode(0);
    kitty_set_session_dir("");
    DeleteFileA(dpath);
    RemoveDirectoryA(sess);
    RemoveDirectoryA(root);
}

/* The registry: classic KiTTY's hive copied value for value into ours (the
 * first start, MigrateOldKittyHive). The old hive and ours are throwaway
 * keys here. */
static void classic_reg_copy(const char *old, const char *dst, int what)
{
    HKEY src = NULL, to = NULL;
    DWORD i, maxname = 0, maxdata = 0;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, old, 0, NULL, 0,
                        KEY_SET_VALUE | KEY_QUERY_VALUE, NULL, &src,
                        NULL) != ERROR_SUCCESS)
        return;
    RegSetValueExA(src, "HostName", 0, REG_SZ, (const BYTE *)CHOST, sizeof(CHOST));
    RegSetValueExA(src, "TerminalType", 0, REG_SZ, (const BYTE *)"xterm", 6);
    if (what & CW_PW) {
        const char *enc = classic_form(CSECRET, CHOST);
        RegSetValueExA(src, "Password", 0, REG_SZ, (const BYTE *)enc,
                       (DWORD)strlen(enc) + 1);
    }
    if (what & CW_PX)
        RegSetValueExA(src, "ProxyPassword", 0, REG_SZ, (const BYTE *)CPROXY,
                       sizeof(CPROXY));
    if (what & CW_SC) {
        const char *enc = classic_script_form(CSCRIPT);
        RegSetValueExA(src, "ScriptfileContent", 0, REG_SZ, (const BYTE *)enc,
                       (DWORD)strlen(enc) + 1);
    }
    RegQueryInfoKeyA(src, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
                     &maxname, &maxdata, NULL, NULL);
    if (RegCreateKeyExA(HKEY_CURRENT_USER, dst, 0, NULL, 0, KEY_SET_VALUE,
                        NULL, &to, NULL) == ERROR_SUCCESS) {
        char *name = snewn(maxname + 1, char);
        BYTE *data = snewn(maxdata + 1, BYTE);
        for (i = 0;; i++) {
            DWORD nl = maxname + 1, dl = maxdata + 1, type;
            if (RegEnumValueA(src, i, name, &nl, NULL, &type, data, &dl) !=
                ERROR_SUCCESS)
                break;
            RegSetValueExA(to, name, 0, type, data, dl);
        }
        sfree(name);
        sfree(data);
        RegCloseKey(to);
    }
    RegCloseKey(src);
}

static void test_classic_forms_registry(void)
{
    static const struct { const char *name; int what; int nd; } cases[] = {
        { "zz-rg-pw", CW_PW, 0 },
        { "zz-rg-px", CW_PX, 0 },
        { "zz-rg-sc", CW_SC, 0 },
        { "zz-rg-all", CW_PW | CW_PX | CW_SC, 0 },
        { "zz-rg-all-nd", CW_PW | CW_PX | CW_SC, 1 },
    };
    char *base, *oldbase;
    size_t i;

    base = st_path("Software\\KiTTYpp-selftest-mig-%lu",
                   (unsigned long)GetCurrentProcessId());
    oldbase = st_path("%s-old", base);
    kitty_set_registry_base(base);
    kitty_set_storage_mode(0);
    kitty_set_script_classic_decoder(classic_script_decode);
    /* Default Settings holding the same three, for the nd case */
    {
        char *dk = st_path("%s\\Default%%20Settings", kitty_reg_sessions());
        HKEY k;
        if (RegCreateKeyExA(HKEY_CURRENT_USER, dk, 0, NULL, 0, KEY_SET_VALUE,
                            NULL, &k, NULL) == ERROR_SUCCESS) {
            const char *sc = classic_script_form(CSCRIPT);
            RegSetValueExA(k, "Password", 0, REG_SZ, (const BYTE *)CSECRET, sizeof(CSECRET));
            RegSetValueExA(k, "ProxyPassword", 0, REG_SZ, (const BYTE *)CPROXY, sizeof(CPROXY));
            RegSetValueExA(k, "ScriptfileContent", 0, REG_SZ, (const BYTE *)sc,
                           (DWORD)strlen(sc) + 1);
            RegCloseKey(k);
        }
    }

    for (i = 0; i < lenof(cases); i++) {
        char *old = st_path("%s\\Sessions\\%s", oldbase, cases[i].name);
        char *dst = st_path("%s\\%s", kitty_reg_sessions(), cases[i].name);
        char *raw;
        char msg[160];
        settings_r *r;
        classic_reg_copy(old, dst, cases[i].what);

        r = open_settings_r(cases[i].name);
        if (cases[i].what & CW_PW) {
            char *pw = r ? read_setting_s(r, "Password") : NULL;
            snprintf(msg, sizeof(msg), "registry %s: the copied classic password loads decoded",
                     cases[i].name);
            check(pw && !strcmp(pw, CSECRET), msg);
            if (pw) sfree(pw);
        }
        if (r) close_settings_r(r);

        /* the Lockdown switch writes one value: the three stay as stored */
        kitty_session_set_lockdown(cases[i].name, 1);
        kitty_session_set_lockdown(cases[i].name, 0);
        {
            char *p1 = reg_raw(cases[i].name, "Password");
            char *p2 = reg_raw(cases[i].name, "ProxyPassword");
            char *p3 = reg_raw(cases[i].name, "ScriptfileContent");
            snprintf(msg, sizeof(msg), "registry %s: the Lockdown switch leaves the three as stored",
                     cases[i].name);
            check((!(cases[i].what & CW_PW) || (p1 && !kitty_secret_is_marked(p1))) &&
                  (!(cases[i].what & CW_PX) || (p2 && !strcmp(p2, CPROXY))) &&
                  (!(cases[i].what & CW_SC) || (p3 && !kitty_secret_is_marked(p3))), msg);
            free(p1);
            free(p2);
            free(p3);
        }
        real_save(cases[i].name, cases[i].nd);

        if (cases[i].what & CW_PW) {
            raw = reg_raw(cases[i].name, "Password");
            snprintf(msg, sizeof(msg), "registry %s: Password stored DPAPI1", cases[i].name);
            check(raw && !strncmp(raw, "DPAPI1:", 7), msg);
            free(raw);
        }
        if (cases[i].what & CW_PX) {
            raw = reg_raw(cases[i].name, "ProxyPassword");
            snprintf(msg, sizeof(msg), "registry %s: ProxyPassword stored DPAPI1", cases[i].name);
            check(raw && !strncmp(raw, "DPAPI1:", 7), msg);
            free(raw);
        }
        if (cases[i].what & CW_SC) {
            raw = reg_raw(cases[i].name, "ScriptfileContent");
            snprintf(msg, sizeof(msg), "registry %s: login script stored protected and reads back",
                     cases[i].name);
            check(script_reads_back(raw), msg);
            free(raw);
        }
        r = open_settings_r(cases[i].name);
        if (cases[i].what & CW_PW) {
            char *pw = r ? read_setting_s(r, "Password") : NULL;
            snprintf(msg, sizeof(msg), "registry %s: Password reads back", cases[i].name);
            check(pw && !strcmp(pw, CSECRET), msg);
            if (pw) sfree(pw);
        }
        if (cases[i].what & CW_PX) {
            char *px = r ? read_setting_s(r, "ProxyPassword") : NULL;
            snprintf(msg, sizeof(msg), "registry %s: ProxyPassword reads back", cases[i].name);
            check(px && !strcmp(px, CPROXY), msg);
            if (px) sfree(px);
        }
        if (r) close_settings_r(r);
    }

    /* refused: DPAPI failing - the stored values kept, the refusal reported */
    {
        char *old = st_path("%s\\Sessions\\zz-rg-refused", oldbase);
        char *dst = st_path("%s\\zz-rg-refused", kitty_reg_sessions());
        char *pw, *px, *sc;
        classic_reg_copy(old, dst, CW_PW | CW_PX | CW_SC);
        kitty_set_master_pw_locked_save(classic_kept);
        kitty_selftest_dpapi_fail(ERROR_ACCESS_DENIED);
        classic_reports = 0;
        real_save("zz-rg-refused", 0);
        kitty_selftest_dpapi_fail(0);
        kitty_set_master_pw_locked_save(NULL);
        pw = reg_raw("zz-rg-refused", "Password");
        px = reg_raw("zz-rg-refused", "ProxyPassword");
        sc = reg_raw("zz-rg-refused", "ScriptfileContent");
        check(pw && pw[0] && !kitty_secret_is_marked(pw) &&
              px && !strcmp(px, CPROXY) &&
              sc && sc[0] && !kitty_secret_is_marked(sc),
              "registry, the protection refused: every stored value kept");
        check(classic_reports > 0, "registry, the protection refused: reported");
        free(pw);
        free(px);
        free(sc);
    }

    kitty_set_script_classic_decoder(NULL);
    RegDeleteTreeA(HKEY_CURRENT_USER, base);
    RegDeleteTreeA(HKEY_CURRENT_USER, oldbase);
    kitty_set_registry_root(0);
}

/* ---------- a store at the cost of 0.85.1.23 moves to MPW3 ----------
 * A store whose state is a 16-byte salt and an MPW1 verifier (8 MiB, 13
 * passes, no cost recorded) moves at its first unlock with the passphrase:
 * every value under its old KDF is written under a new one, then the
 * verifier is replaced. Values of another KDF stay as they are. A value
 * under the old KDF that cannot be opened stops the switch: the old
 * state stays. */
#define MSESS1 "zz-mpw3-legacy-mpw2"
#define MSESS2 "zz-mpw3-legacy-mpw1"
#define MSESS3 "zz-mpw3-foreign"
#define MSESS4 "zz-mpw3-broken"

/* plaintext under the legacy KDF of salt: MPW1 (v1) or MPW2. malloc'd. */
static char *legacy_value(const unsigned char *salt, const char *pass,
                          const char *pt, int v1)
{
    unsigned char key[KITTY_MPW_DERIVED_LEN];
    kmpw_kdf k;
    char *m1, *res;
    kitty_mpw_derive(pass, salt, KITTY_MPW_SALT_LEN, key);
    m1 = kitty_mpw_protect(pt, key);
    smemclr(key, sizeof(key));
    if (!m1)
        return NULL;
    if (v1) {
        res = malloc(strlen(m1) + 1);
        if (res) strcpy(res, m1);
    } else {
        kmpw_kdf_legacy(&k, salt);
        res = kmpw_value_compose2(m1, &k);
    }
    sfree(m1);
    return res;
}

static int write_session(const char *dir, const char *name, const char *pw)
{
    char *m = ksf_munge(pw);
    char *text = dupprintf("HostName=mpw3.example\nPassword=%s", m);
    int ok = write_text(dir, name, text);
    sfree(m);
    sfree(text);
    return ok;
}

static char *read_pw(const char *sess)    /* snewn'd or NULL */
{
    settings_r *r = open_settings_r(sess);
    char *pw = r ? read_setting_s(r, "Password") : NULL;
    if (r) close_settings_r(r);
    return pw;
}

/* A legacy store in a fresh temp tree: salt 0x50.., verifier under PPASS. */
static void mig_seed(const char *sec, unsigned char *salt, int base)
{
    unsigned char key[KITTY_MPW_DERIVED_LEN];
    char *ver, *sb;
    for (int i = 0; i < KITTY_MPW_SALT_LEN; i++)
        salt[i] = (unsigned char)(base + i);
    kitty_mpw_derive(PPASS, salt, KITTY_MPW_SALT_LEN, key);
    ver = kitty_mpw_protect("KiTTY-MPW-verify", key);
    sb = ksec_b64_encode(salt, KITTY_MPW_SALT_LEN);
    check(ver && sb && write_text(sec, "MasterPwSalt", sb) &&
          write_text(sec, "MasterPwVerifier", ver),
          "mpw3: a store at the old cost is seeded");
    smemclr(key, sizeof(key));
    if (ver) sfree(ver);
    free(sb);
}

static void mig_cleanup(const char *root, const char *sess, const char *sec)
{
    static const char *const names[] = { MSESS1, MSESS2, MSESS3, MSESS4 };
    for (unsigned i = 0; i < lenof(names); i++)
        DeleteFileA(st_path("%s\\%s", sess, names[i]));
    DeleteFileA(st_path("%s\\MasterPwSalt", sec));
    DeleteFileA(st_path("%s\\MasterPwVerifier", sec));
    RemoveDirectoryA(sess);
    RemoveDirectoryA(sec);
    RemoveDirectoryA(root);
}

static void test_mpw3_migration(void)
{
    unsigned char salt[KITTY_MPW_SALT_LEN], fsalt[KITTY_MPW_SALT_LEN];
    char *tmp = st_temp();
    char *root = st_path("%skitty-selftest-mpw3-%lu", tmp,
                         (unsigned long)GetCurrentProcessId());
    char *sess = st_path("%s\\Sessions", root);
    char *sec = st_path("%s\\Security", root);
    char *v1, *v2, *v3, *f3before, *f3after, *f1, *f2, *vb, *sb;
    kmpw_kdf store;
    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sess, NULL);
    CreateDirectoryA(sec, NULL);
    mig_seed(sec, salt, 0x50);   /* a salt of its own per store */

    for (int i = 0; i < KITTY_MPW_SALT_LEN; i++)
        fsalt[i] = (unsigned char)(0x60 + i);
    v1 = legacy_value(salt, PPASS, "pw-mpw2-legacy", 0);
    v2 = legacy_value(salt, PPASS, "pw-mpw1-legacy", 1);
    v3 = legacy_value(fsalt, "another-store-pw", "pw-foreign", 0);
    check(v1 && v2 && v3 && write_session(sess, MSESS1, v1) &&
          write_session(sess, MSESS2, v2) && write_session(sess, MSESS3, v3),
          "mpw3: three sessions at the old cost are written");
    f3before = read_whole_file(st_path("%s\\%s", sess, MSESS3));

    kitty_set_session_dir(sess);
    kitty_set_storage_mode(1);
    kitty_set_master_passphrase(PPASS);
    check(kitty_mpw_startup_unlock() == 1, "mpw3: the store unlocks with its passphrase");

    vb = read_whole_file(st_path("%s\\MasterPwVerifier", sec));
    sb = read_whole_file(st_path("%s\\MasterPwSalt", sec));
    if (sb) sb[strcspn(sb, "\r\n")] = '\0';
    check(vb && !strncmp(vb, "MPW2:Aw", 7), "mpw3: the verifier is replaced, self-contained");
    check(sb && kmpw_kdf_from_b64(sb, &store) && store.v3,
          "mpw3: MasterPwSalt holds the new tag");
    {
        char *ob = read_whole_file(st_path("%s\\MasterPwSaltV1", sec));
        char *ov = read_whole_file(st_path("%s\\MasterPwVerifierV1", sec));
        char *want = ksec_b64_encode(salt, KITTY_MPW_SALT_LEN);
        if (ob) ob[strcspn(ob, "\r\n")] = '\0';
        check(ob && want && !strcmp(ob, want) && ov && !strncmp(ov, "MPW1:", 5),
              "mpw3: the old salt and verifier are archived (MasterPwSaltV1)");
        check(GetFileAttributesA(st_path("%s\\MasterPwPending", sec)) ==
              INVALID_FILE_ATTRIBUTES,
              "mpw3: MasterPwPending is gone after the move");
        free(ob); free(ov); free(want);
    }
    {
        /* what a build up to 0.85.1.23 does with the new verifier: it
         * derives with the old cost and opens MPW1 only - the text comes
         * back as it is and is not the token, a wrong master password */
        unsigned char ok[KITTY_MPW_DERIVED_LEN];
        char *o = NULL;
        kitty_mpw_derive(PPASS, salt, KITTY_MPW_SALT_LEN, ok);
        check(vb && kitty_mpw_unprotect(vb, ok, &o) == 1 && o &&
              strcmp(o, "KiTTY-MPW-verify") != 0,
              "mpw3: an older build reads the new verifier as a wrong master password");
        if (o) sfree(o);
        smemclr(ok, sizeof(ok));
    }

    f1 = read_whole_file(st_path("%s\\%s", sess, MSESS1));
    f2 = read_whole_file(st_path("%s\\%s", sess, MSESS2));
    for (int i = 0; i < 2; i++) {
        char *pv = file_value(i ? f2 : f1, "Password");
        kmpw_value v;
        int good = pv && kmpw_value_parse(pv, &v) == 1 && v.kind == KMPW_V2 &&
                   kmpw_kdf_equal(&v.kdf, &store);
        if (pv && good) kmpw_value_free(&v);
        check(good, i ? "mpw3: the MPW1 value is moved to the store's new KDF"
                      : "mpw3: the old MPW2 value is moved to the store's new KDF");
        free(pv);
    }
    check(f1 && strstr(f1, "HostName=mpw3.example"),
          "mpw3: the other lines of a moved file stay");
    f3after = read_whole_file(st_path("%s\\%s", sess, MSESS3));
    check(f3before && f3after && !strcmp(f3before, f3after),
          "mpw3: a value of another KDF is left as it is");
    {
        char *p1 = read_pw(MSESS1), *p2 = read_pw(MSESS2);
        check(p1 && !strcmp(p1, "pw-mpw2-legacy") && p2 && !strcmp(p2, "pw-mpw1-legacy"),
              "mpw3: the moved values read back");
        if (p1) sfree(p1);
        if (p2) sfree(p2);
    }

    /* an MPW1 value the move did not reach (a file restored from a backup)
     * opens with the archived salt */
    {
        char *p5;
        check(write_session(sess, MSESS4, v2), "mpw3: an MPW1 file is restored after the move");
        kitty_set_master_passphrase(PPASS);
        p5 = read_pw(MSESS4);
        check(p5 && !strcmp(p5, "pw-mpw1-legacy"),
              "mpw3: ...it opens with the archived salt");
        if (p5) sfree(p5);
    }

    /* a second unlock: the store is at the current cost, nothing moves */
    {
        char *g1;
        kitty_set_master_passphrase(PPASS);
        check(kitty_mpw_startup_unlock() == 1, "mpw3: the moved store unlocks again");
        g1 = read_whole_file(st_path("%s\\%s", sess, MSESS1));
        check(f1 && g1 && !strcmp(f1, g1), "mpw3: a second unlock moves nothing");
        free(g1);
    }
    free(f1); free(f2); free(f3before); free(f3after); free(vb); free(sb);
    kitty_set_storage_mode(0);
    mig_cleanup(root, sess, sec);

    /* A value under the old KDF that the old key does not open is left as
     * it is and does not stop the move. A file held by another program
     * does: the old state stays, the new KDF waits in MasterPwPending. Then
     * the next start takes the same KDF and finishes. */
    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sess, NULL);
    CreateDirectoryA(sec, NULL);
    mig_seed(sec, salt, 0x70);   /* a salt of its own per store */
    free(v1); free(v2);   /* the values of this store's salt */
    v1 = legacy_value(salt, PPASS, "pw-mpw2-legacy", 0);
    v2 = legacy_value(salt, PPASS, "pw-mpw1-legacy", 1);
    {
        char *bad = legacy_value(salt, PPASS, "pw-broken", 0);
        size_t n = bad ? strlen(bad) : 0;
        if (n > 8)
            bad[n - 6] = bad[n - 6] == 'A' ? 'B' : 'A';   /* the MAC fails */
        check(bad && write_session(sess, MSESS3, bad) &&
              write_session(sess, MSESS2, v2) && write_session(sess, MSESS1, v1),
              "mpw3: a broken value, an MPW1 and an MPW2 value are written");
        free(bad);
    }
    {
        HANDLE held = CreateFileA(st_path("%s\\%s", sess, MSESS1), GENERIC_READ,
                                  0, NULL, OPEN_EXISTING, 0, NULL);
        char *pend, *f2a, *f2b, *f3a = read_whole_file(st_path("%s\\%s", sess, MSESS3));
        kmpw_kdf pk, sk2;
        check(held != INVALID_HANDLE_VALUE, "mpw3: another program holds one file");
        kitty_set_session_dir(sess);
        kitty_set_storage_mode(1);
        kitty_set_master_passphrase(PPASS);
        check(kitty_mpw_startup_unlock() == 1, "mpw3: the store unlocks");
        vb = read_whole_file(st_path("%s\\MasterPwVerifier", sec));
        pend = read_whole_file(st_path("%s\\MasterPwPending", sec));
        check(vb && !strncmp(vb, "MPW1:", 5),
              "mpw3: a file that cannot be read keeps the old verifier");
        check(pend && !strncmp(pend, "MPW2:Aw", 7),
              "mpw3: ...the new KDF waits in MasterPwPending");
        {
            char *p2 = read_pw(MSESS2);
            check(p2 && !strcmp(p2, "pw-mpw1-legacy"),
                  "mpw3: ...and the values open meanwhile");
            if (p2) sfree(p2);
        }
        f2a = read_whole_file(st_path("%s\\%s", sess, MSESS2));
        if (held != INVALID_HANDLE_VALUE) CloseHandle(held);
        free(vb);

        kitty_set_master_passphrase(PPASS);
        check(kitty_mpw_startup_unlock() == 1, "mpw3: the next start unlocks");
        vb = read_whole_file(st_path("%s\\MasterPwVerifier", sec));
        sb = read_whole_file(st_path("%s\\MasterPwSalt", sec));
        if (sb) sb[strcspn(sb, "\r\n")] = '\0';
        check(vb && !strncmp(vb, "MPW2:Aw", 7),
              "mpw3: ...and finishes the move");
        {
            kmpw_value pv;
            int got = pend && kmpw_value_parse(pend, &pv) == 1;
            if (got) { pk = pv.kdf; kmpw_value_free(&pv); }
            check(got && sb && kmpw_kdf_from_b64(sb, &sk2) && kmpw_kdf_equal(&pk, &sk2),
                  "mpw3: ...with the KDF from MasterPwPending");
        }
        f2b = read_whole_file(st_path("%s\\%s", sess, MSESS2));
        check(f2a && f2b && !strcmp(f2a, f2b),
              "mpw3: a value moved in the first run is not written again");
        {
            char *f3b = read_whole_file(st_path("%s\\%s", sess, MSESS3));
            check(f3a && f3b && !strcmp(f3a, f3b),
                  "mpw3: the value the old key does not open is left as it is");
            free(f3b);
        }
        {
            char *p1 = read_pw(MSESS1);
            check(p1 && !strcmp(p1, "pw-mpw2-legacy"),
                  "mpw3: the held file is moved by the second run");
            if (p1) sfree(p1);
        }
        free(pend); free(f2a); free(f2b); free(f3a); free(vb); free(sb);
    }
    kitty_set_storage_mode(0);
    kitty_set_master_passphrase(NULL);
    mig_cleanup(root, sess, sec);

    /* A save under a store at the old cost (the store is not moved by a
     * save): the other secret of the session keeps its value. */
    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sess, NULL);
    CreateDirectoryA(sec, NULL);
    mig_seed(sec, salt, 0x90);   /* a salt of its own per store */
    free(v1); free(v2);   /* the values of this store's salt */
    v1 = legacy_value(salt, PPASS, "pw-mpw2-legacy", 0);
    v2 = legacy_value(salt, PPASS, "pw-mpw1-legacy", 1);
    {
        char *m = ksf_munge(v2);
        char *text = dupprintf("HostName=mpw3.example\nPassword=%s\nProxyPassword=%s", m, m);
        settings_w *w;
        char *err = NULL;
        check(write_text(sess, MSESS2, text), "mpw3: a session with two MPW1 secrets");
        sfree(m); sfree(text);
        kitty_set_session_dir(sess);
        kitty_set_storage_mode(1);
        kitty_set_master_passphrase(PPASS);
        w = open_settings_w(MSESS2, &err);
        if (w) {
            write_setting_s(w, "Password", "pw-changed");
            close_settings_w(w);
        }
        {
            settings_r *r = open_settings_r(MSESS2);
            char *pp = r ? read_setting_s(r, "ProxyPassword") : NULL;
            char *pw = r ? read_setting_s(r, "Password") : NULL;
            if (r) close_settings_r(r);
            check(pw && !strcmp(pw, "pw-changed") && pp && !strcmp(pp, "pw-mpw1-legacy"),
                  "mpw3: a save changes its secret, the other one keeps its value");
            if (pw) sfree(pw);
            if (pp) sfree(pp);
        }
    }
    kitty_set_storage_mode(0);
    kitty_set_master_passphrase(NULL);
    mig_cleanup(root, sess, sec);
    free(v1); free(v2); free(v3);
}

/* ---------- no move without the right master password ----------
 * A store at the cost of 0.85.1.23 stays byte-identical when the start
 * gets a wrong master password (supplied, or typed at every try) or the
 * prompt is cancelled. The right one then still moves it. */
static int mig_prompts;
static char *mig_prompt_cancel(int creating)
{
    mig_prompts++;
    return NULL;                        /* cancelled */
}
static char *mig_prompt_wrong(int creating)
{
    char *p = malloc(16);
    mig_prompts++;
    if (p) strcpy(p, "wrong-master");
    return p;
}

#define MIG_NFILES 4
static void mig_snapshot(const char *sess, const char *sec,
                         char *snap[MIG_NFILES])
{
    snap[0] = read_whole_file(st_path("%s\\MasterPwSalt", sec));
    snap[1] = read_whole_file(st_path("%s\\MasterPwVerifier", sec));
    snap[2] = read_whole_file(st_path("%s\\%s", sess, MSESS1));
    snap[3] = read_whole_file(st_path("%s\\%s", sess, MSESS2));
}
static int mig_unchanged(const char *sess, const char *sec,
                         char *const before[MIG_NFILES])
{
    char *now[MIG_NFILES];
    int same = 1;
    mig_snapshot(sess, sec, now);
    for (int i = 0; i < MIG_NFILES; i++) {
        if (!before[i] || !now[i] || strcmp(before[i], now[i]))
            same = 0;
        free(now[i]);
    }
    return same &&
        GetFileAttributesA(st_path("%s\\MasterPwPending", sec)) ==
            INVALID_FILE_ATTRIBUTES &&
        GetFileAttributesA(st_path("%s\\MasterPwSaltV1", sec)) ==
            INVALID_FILE_ATTRIBUTES;
}

static void test_mpw3_no_move_without_unlock(void)
{
    unsigned char salt[KITTY_MPW_SALT_LEN];
    char *tmp = st_temp();
    char *root = st_path("%skitty-selftest-mpw3n-%lu", tmp,
                         (unsigned long)GetCurrentProcessId());
    char *sess = st_path("%s\\Sessions", root);
    char *sec = st_path("%s\\Security", root);
    char *v1, *v2, *before[MIG_NFILES], *vb;
    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sess, NULL);
    CreateDirectoryA(sec, NULL);
    mig_seed(sec, salt, 0x90);
    v1 = legacy_value(salt, PPASS, "pw-mpw2-legacy", 0);
    v2 = legacy_value(salt, PPASS, "pw-mpw1-legacy", 1);
    check(v1 && v2 && write_session(sess, MSESS1, v1) &&
          write_session(sess, MSESS2, v2),
          "mpw3 no move: two sessions at the old cost are written");
    mig_snapshot(sess, sec, before);
    kitty_set_session_dir(sess);
    kitty_set_storage_mode(1);

    kitty_set_master_passphrase("wrong-master");
    check(kitty_mpw_startup_unlock() != 1,
          "mpw3 no move: a wrong supplied master password does not unlock");
    check(mig_unchanged(sess, sec, before),
          "mpw3 no move: ...every file stays byte-identical");

    kitty_set_master_passphrase(NULL);
    kitty_set_master_pw_prompt(mig_prompt_cancel);
    mig_prompts = 0;
    check(kitty_mpw_startup_unlock() != 1 && mig_prompts == 1,
          "mpw3 no move: the prompt cancelled, not unlocked");
    check(mig_unchanged(sess, sec, before),
          "mpw3 no move: ...every file stays byte-identical");

    kitty_set_master_passphrase(NULL);   /* clears the cancel latch */
    kitty_set_master_pw_prompt(mig_prompt_wrong);
    mig_prompts = 0;
    check(kitty_mpw_startup_unlock() != 1 && mig_prompts >= 1,
          "mpw3 no move: a wrong master password at every try, not unlocked");
    check(mig_unchanged(sess, sec, before),
          "mpw3 no move: ...every file stays byte-identical");
    kitty_set_master_pw_prompt(NULL);

    kitty_set_master_passphrase(PPASS);
    check(kitty_mpw_startup_unlock() == 1,
          "mpw3 no move: the right master password then unlocks");
    vb = read_whole_file(st_path("%s\\MasterPwVerifier", sec));
    check(vb && !strncmp(vb, "MPW2:Aw", 7),
          "mpw3 no move: ...and moves the store");
    {
        char *p1 = read_pw(MSESS1), *p2 = read_pw(MSESS2);
        check(p1 && !strcmp(p1, "pw-mpw2-legacy") &&
              p2 && !strcmp(p2, "pw-mpw1-legacy"),
              "mpw3 no move: ...the values read back unchanged");
        if (p1) sfree(p1);
        if (p2) sfree(p2);
    }
    free(vb);
    for (int i = 0; i < MIG_NFILES; i++)
        free(before[i]);
    kitty_set_storage_mode(0);
    kitty_set_master_passphrase(NULL);
    DeleteFileA(st_path("%s\\MasterPwSaltV1", sec));
    DeleteFileA(st_path("%s\\MasterPwVerifierV1", sec));
    mig_cleanup(root, sess, sec);
    free(v1); free(v2);
}

/* ---------- the master password setting: a store moves between values ----
 * [KiTTY] masterpasswordmemory / masterpasswordtime (kitty_set_master_pw_cost).
 * A new KDF here is at the test cost (kitty_mpw_selftest_new_cost): the
 * store records the value of the setting (MasterPwTarget), the
 * trigger compares with it. */
#define CSESS1 "zz-mpwcost-a"
#define CSESS2 "zz-mpwcost-b"
static int cost_refused_n, cost_wrong_n;
static char *cost_refused_msg = NULL;     /* the last message */
static void cost_refused(const char *m)
{
    cost_refused_n++;
    sfree(cost_refused_msg);
    cost_refused_msg = dupstr(m ? m : "");
}
static void cost_wrong(int supplied)
{
    (void)supplied;
    cost_wrong_n++;
}

static char *cost_value(const kmpw_kdf *k, const unsigned char *key,
                        const char *pt)
{
    char *m1 = kitty_mpw_protect(pt, key), *res;
    if (!m1)
        return NULL;
    res = kmpw_value_compose2(m1, k);
    sfree(m1);
    return res;
}

/* a store as 0.85.1.24 writes it: MPW2 verifier, MasterPwSalt, no
 * MasterPwTarget */
static int cost_seed(const char *sec, kmpw_kdf *k, unsigned char *key)
{
    char *ver, *sb;
    int ok;
    if (!kitty_mpw_new_kdf(PPASS, KMPW_NEW_MEM, KMPW_NEW_MS, k, key))
        return 0;
    ver = cost_value(k, key, "KiTTY-MPW-verify");
    sb = kmpw_kdf_to_b64(k);
    ok = ver && sb && write_text(sec, "MasterPwVerifier", ver) &&
         write_text(sec, "MasterPwSalt", sb);
    free(ver);
    free(sb);
    return ok;
}

static int cost_store_kdf(const char *sec, kmpw_kdf *k)
{
    char *vb = read_whole_file(st_path("%s\\MasterPwVerifier", sec));
    kmpw_value v;
    int ok = vb && kmpw_value_parse(vb, &v) == 1 && v.kind == KMPW_V2;
    if (ok) {
        *k = v.kdf;
        kmpw_value_free(&v);
    }
    free(vb);
    return ok;
}

static int cost_target_is(const char *sec, const char *want)
{
    char *t = read_whole_file(st_path("%s\\MasterPwTarget", sec));
    int ok;
    if (t) t[strcspn(t, "\r\n")] = '\0';
    ok = t && !strcmp(t, want);
    free(t);
    return ok;
}

static int cost_pw_kdf(const char *sess, const char *name, const kmpw_kdf *k)
{
    char *f = read_whole_file(st_path("%s\\%s", sess, name));
    char *pv = f ? file_value(f, "Password") : NULL;
    kmpw_value v;
    int ok = pv && kmpw_value_parse(pv, &v) == 1 && v.kind == KMPW_V2;
    if (ok) {
        ok = kmpw_kdf_equal(&v.kdf, k);
        kmpw_value_free(&v);
    }
    free(pv);
    free(f);
    return ok;
}

static void test_mpw_cost_move(void)
{
    char *tmp = st_temp();
    char *root = st_path("%skitty-selftest-mpwcost-%lu", tmp,
                         (unsigned long)GetCurrentProcessId());
    char *sess = st_path("%s\\Sessions", root);
    char *sec = st_path("%s\\Security", root);
    unsigned char key[KITTY_MPW_DERIVED_LEN];
    kmpw_kdf k0, k1, k2, k3;
    char *v1, *v2, *f1, *g1, *vb0, *v1arch, *archsalt;

    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sess, NULL);
    CreateDirectoryA(sec, NULL);
    check(cost_seed(sec, &k0, key), "mpw cost: a store as 0.85.1.24 writes it");
    v1 = cost_value(&k0, key, "pw-cost-a");
    v2 = cost_value(&k0, key, "pw-cost-b");
    smemclr(key, sizeof(key));
    /* the archive of an earlier move from 0.85.1.23: it stays */
    archsalt = "AAECAwQFBgcICQoLDA0ODw==";
    check(v1 && v2 && write_session(sess, CSESS1, v1) &&
          write_session(sess, CSESS2, v2) &&
          write_text(sec, "MasterPwSaltV1", archsalt) &&
          write_text(sec, "MasterPwVerifierV1", "MPW1:archived"),
          "mpw cost: two sessions, an archive of an earlier move");
    f1 = read_whole_file(st_path("%s\\%s", sess, CSESS1));
    vb0 = read_whole_file(st_path("%s\\MasterPwVerifier", sec));
    kitty_set_session_dir(sess);
    kitty_set_storage_mode(1);
    kitty_set_master_pw_refused(cost_refused);
    kitty_set_master_pw_wrong(cost_wrong);
    cost_refused_n = cost_wrong_n = 0;

    /* no key in kitty.ini: the store keeps its value */
    kitty_set_master_pw_cost(0, 0);
    kitty_set_master_passphrase(PPASS);
    check(kitty_mpw_startup_unlock() == 1, "mpw cost: no setting, the store unlocks");
    g1 = read_whole_file(st_path("%s\\%s", sess, CSESS1));
    {
        char *vb1 = read_whole_file(st_path("%s\\MasterPwVerifier", sec));
        check(f1 && g1 && !strcmp(f1, g1) && vb0 && vb1 && !strcmp(vb0, vb1),
              "mpw cost: ...no move, every file as it was");
        free(vb1);
    }
    free(g1);

    /* the setting differs from the store's value (no MasterPwTarget: its
     * memory, 500 ms) */
    kitty_set_master_pw_cost(1048576, 1000);
    kitty_set_master_passphrase(PPASS);
    check(kitty_mpw_startup_unlock() == 1, "mpw cost: setting 1 GiB, 1 s, the store unlocks");
    check(cost_store_kdf(sec, &k1) && !kmpw_kdf_equal(&k0, &k1),
          "mpw cost: ...the store moves to a new KDF");
    check(cost_target_is(sec, "1048576,1000"),
          "mpw cost: ...MasterPwTarget holds the setting");
    check(cost_pw_kdf(sess, CSESS1, &k1) && cost_pw_kdf(sess, CSESS2, &k1),
          "mpw cost: ...both values moved to the new KDF");
    v1arch = read_whole_file(st_path("%s\\MasterPwSaltV1", sec));
    if (v1arch) v1arch[strcspn(v1arch, "\r\n")] = '\0';
    check(v1arch && !strcmp(v1arch, archsalt),
          "mpw cost: ...the archive of the earlier move is not overwritten");
    free(v1arch);
    check(GetFileAttributesA(st_path("%s\\MasterPwPending", sec)) ==
          INVALID_FILE_ATTRIBUTES &&
          GetFileAttributesA(st_path("%s\\MasterPwPendingTarget", sec)) ==
          INVALID_FILE_ATTRIBUTES,
          "mpw cost: ...MasterPwPending and MasterPwPendingTarget are gone");
    {
        char *p1 = read_pw(CSESS1), *p2 = read_pw(CSESS2);
        check(p1 && !strcmp(p1, "pw-cost-a") && p2 && !strcmp(p2, "pw-cost-b"),
              "mpw cost: ...the values read back");
        if (p1) sfree(p1);
        if (p2) sfree(p2);
    }

    /* the same setting again: no second move (the passes this PC measures
     * do not count) */
    f1 = (free(f1), read_whole_file(st_path("%s\\%s", sess, CSESS1)));
    kitty_set_master_passphrase(PPASS);
    check(kitty_mpw_startup_unlock() == 1 && cost_store_kdf(sec, &k2) &&
          kmpw_kdf_equal(&k1, &k2),
          "mpw cost: the same setting again, no second move");
    g1 = read_whole_file(st_path("%s\\%s", sess, CSESS1));
    check(f1 && g1 && !strcmp(f1, g1), "mpw cost: ...the session file as it was");
    free(g1);

    /* a value from a backup, under the first KDF: opens with the master
     * password (the KDF is in the value) */
    check(write_session(sess, CSESS2, v2), "mpw cost: a value from a backup is restored");
    kitty_set_master_passphrase(PPASS);
    {
        char *p2 = read_pw(CSESS2);
        check(p2 && !strcmp(p2, "pw-cost-b"), "mpw cost: ...it opens");
        if (p2) sfree(p2);
    }

    /* a move that did not finish, then the setting changes: the unfinished
     * move is finished first, at its own value */
    {
        HANDLE held = CreateFileA(st_path("%s\\%s", sess, CSESS1), GENERIC_READ,
                                  0, NULL, OPEN_EXISTING, 0, NULL);
        check(held != INVALID_HANDLE_VALUE, "mpw cost: another program holds one file");
        kitty_set_master_pw_cost(262144, 1000);
        kitty_set_master_passphrase(PPASS);
        check(kitty_mpw_startup_unlock() == 1, "mpw cost: setting 256 MiB, the store unlocks");
        check(cost_store_kdf(sec, &k2) && kmpw_kdf_equal(&k1, &k2) &&
              GetFileAttributesA(st_path("%s\\MasterPwPending", sec)) !=
              INVALID_FILE_ATTRIBUTES &&
              cost_target_is(sec, "1048576,1000"),
              "mpw cost: ...a held file: the store stays, MasterPwPending waits");
        if (held != INVALID_HANDLE_VALUE) CloseHandle(held);
        kitty_set_master_pw_cost(1572864, 2000);
        kitty_set_master_passphrase(PPASS);
        check(kitty_mpw_startup_unlock() == 1 && cost_store_kdf(sec, &k3) &&
              !kmpw_kdf_equal(&k1, &k3) && cost_target_is(sec, "262144,1000"),
              "mpw cost: setting changed to 1.5 GiB: the 256 MiB move is finished first");
        check(cost_pw_kdf(sess, CSESS1, &k3),
              "mpw cost: ...the held file is moved to that KDF");
        kitty_set_master_passphrase(PPASS);
        check(kitty_mpw_startup_unlock() == 1 && cost_store_kdf(sec, &k2) &&
              !kmpw_kdf_equal(&k2, &k3) && cost_target_is(sec, "1572864,2000"),
              "mpw cost: the next start moves to 1.5 GiB");
    }

    /* a verifier this build cannot read (64 GiB + 1 KiB): locked, a
     * message, never a set-up prompt, no file changed */
    {
        unsigned char tag[KMPW_TAG_MAX];
        char *tb, *bad, *before, *after;
        kmpw_kdf kb = k2;
        int n;
        kb.mem = 0;                   /* placed below, past the bound check */
        n = kmpw_kdf_to_tag(&kb, tag);
        tag[1] = 0x04; tag[2] = 0; tag[3] = 0; tag[4] = 1;   /* 64 GiB + 1 KiB */
        tb = ksec_b64_encode(tag, n);
        bad = dupprintf("MPW2:%s.cGF5bG9hZA==", tb ? tb : "");
        check(tb && write_text(sec, "MasterPwVerifier", bad),
              "mpw cost: a verifier out of range is written");
        before = read_whole_file(st_path("%s\\MasterPwVerifier", sec));
        kitty_set_master_pw_cost(0, 0);
        kitty_set_master_passphrase(PPASS);
        cost_refused_n = cost_wrong_n = 0;
        check(kitty_mpw_startup_unlock() != 1, "mpw cost: ...not unlocked");
        check(cost_refused_n == 1 && cost_refused_msg && !strcmp(cost_refused_msg, KT_MPW_RANGE) &&
              cost_wrong_n == 0,
              "mpw cost: ...\"Argon2 values out of range\", no wrong-password count");
        check(ksec_protect_portable("pw-new") == NULL,
              "mpw cost: ...a save stores nothing (no set-up)");
        after = read_whole_file(st_path("%s\\MasterPwVerifier", sec));
        check(before && after && !strcmp(before, after),
              "mpw cost: ...the verifier is not replaced");
        free(before); free(after); free(tb); sfree(bad);
    }

#if SIZE_MAX <= 0xFFFFFFFFu
    /* 32-bit: no memory for 2 GiB (2 GiB address space) */
    {
        char *ver, *before, *after;
        unsigned char k2key[KITTY_MPW_DERIVED_LEN];
        kmpw_kdf kn = k2;
        kn.mem = 2097152;
        memset(k2key, 0x11, sizeof(k2key));
        ver = cost_value(&kn, k2key, "KiTTY-MPW-verify");
        check(ver && write_text(sec, "MasterPwVerifier", ver),
              "mpw cost 32-bit: a verifier at 2 GiB is written");
        kitty_set_master_passphrase(PPASS);
        cost_refused_n = cost_wrong_n = 0;
        check(kitty_mpw_startup_unlock() != 1, "mpw cost 32-bit: ...not unlocked");
        {
            char *want = dupprintf(KT_MPW_NOMEM_FMT, 2097152u);
            check(cost_refused_n == 1 && cost_refused_msg && !strcmp(cost_refused_msg, want) &&
                  cost_wrong_n == 0,
                  "mpw cost 32-bit: ...\"not enough memory\", no wrong-password count, "
                  "process goes on");
            sfree(want);
        }
        free(ver);

        /* a move to 2 GiB: no memory for the new key, nothing written */
        check(cost_seed(sec, &k0, key), "mpw cost 32-bit: a 64 MiB store again");
        DeleteFileA(st_path("%s\\MasterPwTarget", sec));
        v1 = (free(v1), cost_value(&k0, key, "pw-cost-a"));
        smemclr(key, sizeof(key));
        check(v1 && write_session(sess, CSESS1, v1), "mpw cost 32-bit: a session at 64 MiB");
        before = read_whole_file(st_path("%s\\%s", sess, CSESS1));
        kitty_mpw_selftest_new_cost(2097152, 1);
        kitty_set_master_pw_cost(1572864, 1000);
        kitty_set_master_passphrase(PPASS);
        cost_refused_n = 0;
        check(kitty_mpw_startup_unlock() == 1, "mpw cost 32-bit: the store unlocks");
        kitty_mpw_selftest_new_cost(8192, 1);
        after = read_whole_file(st_path("%s\\%s", sess, CSESS1));
        check(cost_store_kdf(sec, &k1) && kmpw_kdf_equal(&k0, &k1) &&
              before && after && !strcmp(before, after) &&
              GetFileAttributesA(st_path("%s\\MasterPwPending", sec)) ==
              INVALID_FILE_ATTRIBUTES,
              "mpw cost 32-bit: ...move without memory: nothing written");
        {
            char *want = dupprintf(KT_MPW_MOVE_NOMEM_FMT, 2097152u, k0.mem);
            check(cost_refused_n == 1 && cost_refused_msg && !strcmp(cost_refused_msg, want),
                  "mpw cost 32-bit: ...\"Master password hash not changed\"");
            sfree(want);
        }
        free(before); free(after);
    }
#endif

    kitty_set_master_pw_cost(0, 0);
    kitty_set_master_pw_refused(NULL);
    kitty_set_master_pw_wrong(NULL);
    sfree(cost_refused_msg);
    cost_refused_msg = NULL;
    kitty_set_master_passphrase(NULL);
    kitty_set_storage_mode(0);
    kitty_set_session_dir("");
    free(f1); free(vb0); free(v1); free(v2);
    ro_rmtree(root);
}

/* ---------- a store written by the released 0.85.1.23 ----------
 * Written by the published 0.85.1.23-beta kitty.exe (MSI):
 * -exportall of a plain-text session, then -importdir into a portable
 * store with PortablePasswordProtection=master and -masterpwfile. Test
 * secrets only. The files as that binary wrote them, each with its LF. */
#define REL23_MASTER "Fixture-Master-1"
#define REL23_PLAIN  "Fixture-Pw-0851023"
#define REL23_SALT   "+FJ+ApgfOnAcnmRK5h2BHQ=="
#define REL23_VERIFIER "MPW1:UIELa8a8WE/GQWDpJHFE0v828FT7Zno9vvKZGt9qLoIl" \
    "6rUSOvjDUyJhL+bWLBb2ApJBbP55UeBmIHS2s8BNlaU3+H9aOCtXbPrOo6lRNK4="
#define REL23_SESSION "HostName=fixture.example\nPassword=MPW2%3A" \
    "+FJ+ApgfOnAcnmRK5h2BHQ==.LA1+q8fol8aoTkdCsyXCLXcHY7NWqOj0E0xMN5V5MIpcp1" \
    "nYa6BEovSyT46LclNFaZctkRSb+5WQkZVXFc1FkWzviA8DNgzK3h0poQ0C7Ck="
#define REL23_SESS "zz-mpw3-rel0851023"

static void test_mpw3_released_store(void)
{
    char *tmp = st_temp();
    char *root = st_path("%skitty-selftest-mpw3r-%lu", tmp,
                         (unsigned long)GetCurrentProcessId());
    char *sess = st_path("%s\\Sessions", root);
    char *sec = st_path("%s\\Security", root);
    char *vb, *f, *pv;
    kmpw_kdf store;
    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sess, NULL);
    CreateDirectoryA(sec, NULL);
    check(write_text(sec, "MasterPwSalt", REL23_SALT) &&
          write_text(sec, "MasterPwVerifier", REL23_VERIFIER) &&
          write_text(sess, REL23_SESS, REL23_SESSION),
          "0.85.1.23 store: the files of the released binary are written");
    kitty_set_session_dir(sess);
    kitty_set_storage_mode(1);
    kitty_set_master_passphrase(REL23_MASTER);
    check(kitty_mpw_startup_unlock() == 1,
          "0.85.1.23 store: unlocks with its master password");
    vb = read_whole_file(st_path("%s\\MasterPwVerifier", sec));
    check(vb && !strncmp(vb, "MPW2:Aw", 7),
          "0.85.1.23 store: the verifier is moved to the current cost");
    {
        char *sb = read_whole_file(st_path("%s\\MasterPwSalt", sec));
        if (sb) sb[strcspn(sb, "\r\n")] = '\0';
        check(sb && kmpw_kdf_from_b64(sb, &store) && store.v3,
              "0.85.1.23 store: MasterPwSalt holds the new tag");
        free(sb);
    }
    f = read_whole_file(st_path("%s\\%s", sess, REL23_SESS));
    pv = file_value(f, "Password");
    {
        kmpw_value v;
        int good = pv && kmpw_value_parse(pv, &v) == 1 &&
                   v.kind == KMPW_V2 && kmpw_kdf_equal(&v.kdf, &store);
        if (pv && good) kmpw_value_free(&v);
        check(good, "0.85.1.23 store: the password is moved to the new KDF");
    }
    check(f && strstr(f, "HostName=fixture.example"),
          "0.85.1.23 store: the other lines of the session stay");
    {
        char *p = read_pw(REL23_SESS);
        check(p && !strcmp(p, REL23_PLAIN),
              "0.85.1.23 store: the password reads back unchanged");
        if (p) sfree(p);
    }
    free(vb); free(f); free(pv);
    kitty_set_storage_mode(0);
    kitty_set_master_passphrase(NULL);
    DeleteFileA(st_path("%s\\%s", sess, REL23_SESS));
    DeleteFileA(st_path("%s\\MasterPwSaltV1", sec));
    DeleteFileA(st_path("%s\\MasterPwVerifierV1", sec));
    mig_cleanup(root, sess, sec);
}

/* ---------- --cost-paths DIR: the master password paths at the default
 * value of this build (no test cost), for the runs at Windows' minimum
 * memory. DIR: an empty folder, made into a folder store. One line per
 * path: "path: <name> ok|FAIL ms=<n> <detail>". Exit 0 = every path ok. */
static int cp_fail;
static void cp_line(const char *name, int ok, DWORD t0, const char *detail)
{
    printf("path: %s %s ms=%lu %s\n", name, ok ? "ok" : "FAIL",
           (unsigned long)(GetTickCount() - t0), detail ? detail : "");
    fflush(stdout);
    if (!ok) cp_fail++;
}

static int cost_paths(const char *root)
{
    char *sess = st_path("%s\\Sessions", root);
    char *sec = st_path("%s\\Security", root);
    unsigned dmem = 0, dms = 0, smem = 0, sms = 0;
    unsigned char key[KITTY_MPW_DERIVED_LEN];
    kmpw_kdf k0, k1;
    char *v1 = NULL, *pw = NULL, *want;
    DWORD t0;
    int ok;

    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sess, NULL);
    CreateDirectoryA(sec, NULL);
    kitty_set_session_dir(sess);
    kitty_set_storage_mode(1);
    kitty_set_master_pw_refused(cost_refused);
    kitty_set_master_pw_wrong(cost_wrong);
    kitty_set_master_pw_cost(0, 0);
    kitty_mpw_new_store_cost(&dmem, &dms);
    printf("default: %u KiB, %u ms\n", dmem, dms);
    want = dupprintf("%u,%u", dmem, dms);

    /* 1. new store: the first save sets the master password up */
    kitty_set_master_passphrase(PPASS);
    t0 = GetTickCount();
    ok = fail_save(CSESS1, "pw-cost-paths");
    ok = ok && cost_store_kdf(sec, &k0) && k0.mem == dmem &&
         cost_target_is(sec, want);
    cp_line("setup", ok, t0, cost_refused_msg);

    /* 2. unlock: a new run, the master password supplied, a value read */
    kitty_set_master_passphrase(NULL);
    kitty_set_master_passphrase(PPASS);
    t0 = GetTickCount();
    pw = read_pw(CSESS1);
    ok = pw && !strcmp(pw, "pw-cost-paths");
    cp_line("unlock", ok, t0, cost_refused_msg);
    if (pw) sfree(pw);

    /* 3. a store at 64 MiB, 0.5 s (0.85.1.24), setting = the default:
     * moved at the next start */
    kitty_set_master_passphrase(NULL);
    DeleteFileA(st_path("%s\\%s", sess, CSESS1));
    DeleteFileA(st_path("%s\\MasterPwTarget", sec));
    ok = cost_seed(sec, &k0, key);
    v1 = ok ? cost_value(&k0, key, "pw-cost-move") : NULL;
    smemclr(key, sizeof(key));
    ok = v1 && write_session(sess, CSESS2, v1);
    kitty_set_master_pw_cost(dmem, dms);
    kitty_set_master_passphrase(PPASS);
    t0 = GetTickCount();
    ok = ok && kitty_mpw_startup_unlock() == 1 && cost_store_kdf(sec, &k1) &&
         k1.mem == dmem && cost_pw_kdf(sess, CSESS2, &k1);
    if (dmem == KMPW_NEW_MEM && dms == KMPW_NEW_MS) {
        /* the default is the store's value (32-bit): no move */
        cp_line("64 MiB store, default 64 MiB: no move",
                ok && kmpw_kdf_equal(&k0, &k1), t0, cost_refused_msg);
    } else {
        cp_line("move 64 MiB -> default", ok && cost_target_is(sec, want),
                t0, cost_refused_msg);
    }
    pw = read_pw(CSESS2);
    cp_line("move: value reads back", pw && !strcmp(pw, "pw-cost-move"),
            GetTickCount(), NULL);
    if (pw) sfree(pw);

    /* 4. the store value as the configuration window shows it */
    t0 = GetTickCount();
    ok = kitty_mpw_store_value(&smem, &sms) == 1 && smem == dmem && sms == dms;
    cp_line("store value", ok, t0, NULL);

    kitty_set_master_passphrase(NULL);
    kitty_set_storage_mode(0);
    printf("refused messages: %d, wrong-password count: %d\n",
           cost_refused_n, cost_wrong_n);
    free(v1);
    sfree(want);
    return cp_fail ? 1 : 0;
}

/* --cost-unlock DIR PASSPHRASE: a folder store (a portable copy) unlocked,
 * every session's password read. Exit 0 = unlocked. */
static int cost_unlock(const char *root, const char *pass)
{
    char *sess = st_path("%s\\Sessions", root);
    unsigned mem = 0, ms = 0;
    DWORD t0;
    int r;
    kitty_set_session_dir(sess);
    kitty_set_storage_mode(1);
    kitty_set_master_pw_refused(cost_refused);
    kitty_set_master_pw_wrong(cost_wrong);
    r = kitty_mpw_store_value(&mem, &ms);
    printf("store value: %d, %u KiB, %u ms\n", r, mem, ms);
    kitty_set_master_passphrase(pass);
    t0 = GetTickCount();
    r = kitty_mpw_startup_unlock();
    cp_line("unlock copy", r == 1, t0, cost_refused_msg);
    kitty_set_master_passphrase(NULL);
    kitty_set_storage_mode(0);
    return cp_fail ? 1 : 0;
}

int main(int argc, char **argv)
{
    char *rotmp, *rodir, *roini, *noini;
    FILE *rofp;
    /* --wrap PASSPHRASE PLAINTEXT: print the self-contained MPW2 value, and
     * nothing else (no hive, no files) - a fixed test value for the console
     * tools' master-password tests is made this way */
    if (argc == 4 && !strcmp(argv[1], "--wrap")) {
        char *w = ksec_wrap_with_passphrase(argv[3], argv[2]);
        if (!w)
            return 1;
        printf("%s\n", w);
        free(w);
        return 0;
    }
    /* --unwrap PASSPHRASE VALUE: the cost in the value's tag, the time the
     * key took and the plaintext (the 32-bit lanes run a value at the real
     * cost this way). Exit 0 = opened, 1 = not. */
    if (argc == 4 && !strcmp(argv[1], "--unwrap")) {
        kmpw_value v;
        char *pt = NULL;
        DWORD t0;
        int ok;
        if (kmpw_value_parse(argv[3], &v) != 1 || v.kind != KMPW_V2) {
            printf("unwrap: not an MPW2 value\n");
            return 1;
        }
        printf("cost: v3=%d mem=%u KiB passes=%u\n",
               v.kdf.v3, v.kdf.mem, v.kdf.passes);
        kmpw_value_free(&v);
        t0 = GetTickCount();
        ok = ksec_unwrap_with_passphrase(argv[3], argv[2], &pt);
        printf("ms: %lu\n", (unsigned long)(GetTickCount() - t0));
        printf("plaintext: %s\n", ok && pt ? pt : "(none)");
        if (pt) free(pt);
        return ok ? 0 : 1;
    }
    if (argc == 3 && !strcmp(argv[1], "--cost-paths"))
        return cost_paths(argv[2]);
    if (argc == 4 && !strcmp(argv[1], "--cost-unlock"))
        return cost_unlock(argv[2], argv[3]);
    /* A new KDF at the test cost: 8 MiB, the minimum passes (a store test
     * derives dozens of keys; 64 MiB at 500 ms each would take minutes) */
    kitty_mpw_selftest_new_cost(8192, 1);
    /* The kitty.ini in charge: none (a name nothing creates) for every test,
     * the readonly one below for the readonly tests. The machine's own
     * kitty.ini (beside the exe, %APPDATA%) is never consulted. */
    rotmp = st_temp();
    rodir = st_path("%skitty-selftest-roini-%lu",
             rotmp, (unsigned long)GetCurrentProcessId());
    roini = st_path("%s\\kitty.ini", rodir);
    noini = st_path("%s\\none\\kitty.ini", rodir);
    CreateDirectoryA(rodir, NULL);
    if ((rofp = fopen(roini, "wb")) != NULL) {
        fputs("[KiTTY]\r\nreadonly=yes\r\n", rofp);
        fclose(rofp);
    }
    kitty_inifile_pin(noini);

    printf("== the at-rest base64 (PuTTY's codec) ==\n");
    test_b64_codec();
    printf("== registry backend (DPAPI) ==\n");
    test_registry();
    printf("== portable backend (master password) ==\n");
    test_portable();
    printf("== a store at the old cost moves to MPW3 ==\n");
    test_mpw3_migration();
    test_mpw3_no_move_without_unlock();
    test_mpw3_released_store();
    printf("== the master password setting: a store moves between values ==\n");
    test_mpw_cost_move();
    printf("== long settings values (cyd01/KiTTY#541) ==\n");
    test_long_values();
    test_proxies_dir();
    printf("== renamed setting migrates on save ==\n");
    test_renamed_key();
    printf("== old 9bis KiTTY hive is still read (design doc 8.10) ==\n");
    test_old_kitty_hive();
    printf("== classic KiTTY's stored forms: protected by every save ==\n");
    test_classic_forms_folder();
    test_classic_forms_registry();
    printf("== old .ktx export is still read (design doc 8.17) ==\n");
    test_old_ktx();
    test_ktx_long_tmp();
    printf("== login script protected like a password ==\n");
    test_script_protection();
    printf("== login script readable form ==\n");
    test_script_lines();
    printf("== login script in memory ==\n");
    test_script_in_memory();
    printf("== save only non-default settings ==\n");
    test_nondefault_file();
    test_nondefault_registry();
    printf("== readonly=yes: the store is not written ==\n");
    test_readonly_folder(roini, noini);
    test_readonly_registry(roini, noini);
    printf("== the seed file: KITTY.RND, PUTTY.RND renamed ==\n");
    test_seed_file_name(roini, noini);
    printf("== a refused wrap: DPAPI failing, the master password locked ==\n");
    test_dpapi_fail_registry();
    test_dpapi_fail_portable();
    test_mpw_locked_refuses();
    test_locked_save_long_where();
    printf("== master password setup whose salt cannot be stored ==\n");
    test_mpw_setup_store_failed();
    printf("== values longer than the old fixed buffers ==\n");
    test_host_ca_long_root();
    test_folder_setters();
    test_hostkey_dir_missing();
    test_reg_sz_unescape();
    test_clean_folder_name();
    test_full_reads();
    test_munge_bounds();
    test_makedir_long();
    DeleteFileA(roini);
    RemoveDirectoryA(rodir);
    st_paths_free();
    printf("%s (%d failure%s)\n", failures ? "FAILED" : "PASSED",
           failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
