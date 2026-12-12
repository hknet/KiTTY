/*
 * test_inifile - the readonly=yes gate of kitty/kitty_inifile.c: with
 * [KiTTY] readonly=yes in the resolved kitty.ini, kitty_inifile_write leaves
 * that file byte-identical (a new key, a changed key, a removed key) and
 * kitty_inifile_write_blocked holds back that file under any spelling of its
 * name, and no other; a second kitty.ini without the key, and one with
 * readonly=no, are written as before. The store gate on top of it
 * (kitty_store_readonly, kitty_store_ro_regpath): which registry keys are
 * the store, the savemode=file load scope, the answer cached and read again
 * when the file changes. The folder store's sessions= and sshhostkeys=
 * through a long %VAR%: expanded and whole, or refused, never cut. A line
 * break in a section, key or value: refused by both writers, the file
 * byte-identical.
 * Everything in a private %TEMP% folder, removed afterwards; never the
 * registry (the key test only compares names).
 *
 * Returns non-zero on any failure.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>

#include "kitty_inifile.h"
#include "kitty_inikeys.h"
#include "kitty_globalsettings.h"   /* kitty_settings_file_write: the line-break refusal */

/* the settings module (linked for kitty_inifile.c) allocates through
 * utils, which reports a failed allocation here */
void modalfatalbox(const char *p, ...);
void modalfatalbox(const char *p, ...)
{
    va_list ap;
    fprintf(stderr, "FATAL ERROR: ");
    va_start(ap, p);
    vfprintf(stderr, p, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

static int failures = 0;
static void check(int cond, const char *what)
{
    printf("%s  %s\n", cond ? "ok  " : "FAIL", what);
    if (!cond) failures++;
}

/* The whole file, malloc'd; NULL when it cannot be read. */
static char *slurp(const char *path, long *len)
{
    FILE *fp = fopen(path, "rb");
    char *buf;
    long n;
    if (!fp) return NULL;
    fseek(fp, 0, SEEK_END);
    n = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    buf = malloc(n + 1);
    if (buf && fread(buf, 1, n, fp) != (size_t)n) { free(buf); buf = NULL; }
    fclose(fp);
    if (buf) { buf[n] = '\0'; *len = n; }
    return buf;
}

static int put_file(const char *path, const char *text)
{
    FILE *fp = fopen(path, "wb");
    if (!fp) return 0;
    fputs(text, fp);
    return fclose(fp) == 0;
}

static int same_bytes(const char *a, long na, const char *b, long nb)
{
    return a && b && na == nb && !memcmp(a, b, na);
}

/* A path built whole (malloc'd); a failed build ends the run. */
static char *tf_path(const char *fmt, ...)
{
    va_list ap;
    int n;
    char *s;
    va_start(ap, fmt);
    n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0 || !(s = malloc((size_t)n + 1))) {
        printf("FAIL  a test path could not be built\n");
        exit(1);
    }
    va_start(ap, fmt);
    vsnprintf(s, (size_t)n + 1, fmt, ap);
    va_end(ap);
    return s;
}

/* %TEMP% whole, with its backslash; a failed read ends the run - a test
 * never builds its folder from an unfilled buffer. */
static char *tf_temp(void)
{
    DWORD need = GetTempPathA(0, NULL), n;
    char *s;
    if (!need || !(s = malloc(need))) {
        printf("FAIL  GetTempPath failed (%lu)\n", (unsigned long)GetLastError());
        exit(1);
    }
    n = GetTempPathA(need, s);
    if (!n || n >= need) {
        printf("FAIL  GetTempPath failed (%lu)\n", (unsigned long)GetLastError());
        exit(1);
    }
    return s;
}

static int ini_holds(const char *path, const char *sec, const char *key,
                     const char *want)
{
    char v[64];
    GetPrivateProfileStringA(sec, key, "\x01", v, sizeof(v), path);
    return !strcmp(v, want);
}

/* "C:\" and n letters: a value an environment variable can hold whose
 * expansion runs past the old 519-byte buffers (malloc'd) */
static char *tf_long_value(size_t n)
{
    char *s = malloc(n + 4);
    if (!s) { printf("FAIL  out of memory\n"); exit(1); }
    memcpy(s, "C:\\", 3);
    memset(s + 3, 'v', n);
    s[n + 3] = '\0';
    return s;
}

/* The folder store's paths through a %VAR% whose expansion is long:
 * sessions= and sshhostkeys= must come back expanded and in full (they fell
 * back to the unexpanded "%VAR%\..." below the program folder past 519
 * bytes), also past the 1048 bytes the start-up record once held. */
static void test_long_expansion(const char *root)
{
    struct kitty_ini_startup s;
    char *fs = tf_path("%s\\fs.ini", root);
    char *val = tf_long_value(600), *huge = tf_long_value(1200);
    char *want_sess = tf_path("%s\\sess", val);
    char *want_keys = tf_path("%s\\keys", val);
    char *want_state = tf_path("%s\\sess\\KiTTYState", val);
    char *huge_sess = tf_path("%s\\sess", huge);
    char *huge_keys = tf_path("%s\\keys", huge);
    char *state;

    put_file(fs,
             "[KiTTY]\r\n"
             "savemode=dir\r\n"
             "sessions=%KQA_LONGVAR%\\sess\r\n"
             "sshhostkeys=%KQA_LONGVAR%\\keys\r\n");
    check(SetEnvironmentVariableA("KQA_LONGVAR", val), "long: the variable is set (603 characters)");
    kitty_inifile_pin(fs);
    kitty_inifile_startup(&s);
    check(s.folder_store, "long: the folder store is in use");
    check(!strcmp(s.session_dir, want_sess),
          "long: sessions= expanded whole (603 + 5 characters)");
    check(!strcmp(s.hostkey_dir, want_keys),
          "long: sshhostkeys= expanded whole - not the %VAR% folder below the exe");
    state = kitty_inifile_state_file_dup();
    check(state && !strcmp(state, want_state), "long: KiTTYState's path whole");
    free(state);
    kitty_inifile_startup_free(&s);

    /* an expansion past the 1048 bytes the record once held: in full */
    check(SetEnvironmentVariableA("KQA_LONGVAR", huge), "long: the variable is set (1203 characters)");
    kitty_inifile_startup(&s);
    check(s.folder_store && !strcmp(s.session_dir, huge_sess),
          "long: a session folder of 1208 characters in full, not cut or refused");
    check(!strcmp(s.hostkey_dir, huge_keys),
          "long: a host-key folder of 1208 characters in full");
    state = kitty_inifile_state_file_dup();
    check(state && strlen(state) == strlen(huge) + strlen("\\sess\\KiTTYState"),
          "long: KiTTYState's path whole past the record's size");
    free(state);
    kitty_inifile_startup_free(&s);

    SetEnvironmentVariableA("KQA_LONGVAR", NULL);
    DeleteFileA(fs);
    free(fs); free(val); free(huge); free(want_sess); free(want_keys); free(want_state);
    free(huge_sess); free(huge_keys);
}

int main(void)
{
    char *tmp, *root, *sub, *ro, *ro_alt, *other, *rw, *env;
    char *before, *after;
    long nb = 0, na = 0;
    const char *f;

    tmp = tf_temp();
    root = tf_path("%skitty-inifile-%lu",
                   tmp, (unsigned long)GetCurrentProcessId());
    sub = tf_path("%s\\rw", root);
    ro = tf_path("%s\\kitty.ini", root);
    ro_alt = tf_path("%s\\rw\\..\\KITTY.INI", root);
    other = tf_path("%s\\kitty_windowpos.ini", root);
    rw = tf_path("%s\\kitty.ini", sub);
    CreateDirectoryA(root, NULL);
    CreateDirectoryA(sub, NULL);

    put_file(ro,
             "[KiTTY]\r\n"
             "readonly=Yes\r\n"
             "theme=dark\r\n"
             "[Agent]\r\n"
             "startupkey1=a.ppk\r\n");
    put_file(other, "[Pos]\r\nx=1\r\n");
    put_file(rw, "[KiTTY]\r\ntheme=dark\r\n");

    /* the resolver reads the CRT environment (getenv), before its first use */
    env = tf_path("KITTY_INI_FILE=%s", ro);
    _putenv(env);                    /* the CRT copies it */

    f = kitty_inifile_file();
    check(f && !stricmp(f, ro), "the resolver takes the readonly kitty.ini");
    check(kitty_inifile_readonly(), "readonly=Yes is read as readonly");

    /* the store's kitty.ini: nothing written, every call reports success */
    before = slurp(ro, &nb);
    check(before != NULL, "the readonly kitty.ini is readable");
    check(kitty_inifile_write(KI_SECTION_KITTY, KI_THEME, "light") == 1,
          "readonly: a changed key reports success");
    check(kitty_inifile_write(KI_SECTION_AGENT, "startupkey2", "b.ppk") == 1,
          "readonly: a new key reports success");
    check(kitty_inifile_write(KI_SECTION_AGENT, "startupkey1", NULL) == 1,
          "readonly: a removed key reports success");
    after = slurp(ro, &na);
    check(same_bytes(before, nb, after, na),
          "readonly: kitty.ini is byte-identical afterwards");
    free(before);
    free(after);
    /* ...and the changes hold for the running program */
    {
        char v[64];
        check(kitty_inifile_read(KI_SECTION_KITTY, KI_THEME, v, sizeof(v)) &&
              !strcmp(v, "light"), "readonly: a changed key reads back changed");
        check(kitty_inifile_read(KI_SECTION_AGENT, "startupkey2", v, sizeof(v)) &&
              !strcmp(v, "b.ppk"), "readonly: a new key reads back");
        check(!kitty_inifile_read(KI_SECTION_AGENT, "startupkey1", v, sizeof(v)),
              "readonly: a removed key reads back absent");
        check(kitty_inifile_readonly(), "readonly: still read from the file");
    }

    /* the predicate for the writers that name the file themselves */
    check(kitty_inifile_write_blocked(ro), "blocked: the store's kitty.ini");
    check(kitty_inifile_write_blocked(ro_alt),
          "blocked: the same file under another spelling");
    check(!kitty_inifile_write_blocked(other),
          "not blocked: another ini beside it");
    check(!kitty_inifile_write_blocked(NULL) && !kitty_inifile_write_blocked(""),
          "not blocked: no file named");
    check(WritePrivateProfileStringA("Pos", "x", "2", other) &&
          ini_holds(other, "Pos", "x", "2"),
          "another ini is written as before");

    /* another kitty.ini in charge, without the key: written as before */
    kitty_inifile_pin(rw);
    check(!kitty_inifile_readonly(), "no readonly key: not readonly");
    check(!kitty_inifile_write_blocked(ro),
          "not blocked: the readonly file, now not the store's");
    check(kitty_inifile_write(KI_SECTION_KITTY, KI_THEME, "light") == 1 &&
          ini_holds(rw, KI_SECTION_KITTY, KI_THEME, "light"),
          "no readonly key: the write lands");

    /* readonly=no: written as before */
    check(WritePrivateProfileStringA(KI_SECTION_KITTY, KI_READONLY, "no", rw),
          "readonly=no set");
    check(!kitty_inifile_readonly() && !kitty_inifile_write_blocked(rw),
          "readonly=no: not readonly");
    check(kitty_inifile_write(KI_SECTION_AGENT, "startupkey1", "c.ppk") == 1 &&
          ini_holds(rw, KI_SECTION_AGENT, "startupkey1", "c.ppk"),
          "readonly=no: the write lands");

    /* and switched on again in the running process: held back at once */
    check(WritePrivateProfileStringA(KI_SECTION_KITTY, KI_READONLY, "yes", rw),
          "readonly=yes set");
    check(kitty_inifile_write(KI_SECTION_AGENT, "startupkey1", "d.ppk") == 1 &&
          ini_holds(rw, KI_SECTION_AGENT, "startupkey1", "c.ppk"),
          "readonly=yes read fresh: the write is skipped");

    /* the store gate: kitty_store_readonly follows the file */
    check(kitty_store_readonly(), "store: readonly=yes makes the store read-only");
    kitty_store_ro_allow(1);
    check(!kitty_store_readonly() && kitty_inifile_readonly(),
          "store: the savemode=file load scope lets the hive be written");
    kitty_store_ro_allow(1);
    kitty_store_ro_allow(0);
    check(!kitty_store_readonly(), "store: the scope nests");
    kitty_store_ro_allow(0);
    check(kitty_store_readonly(), "store: closed again, read-only again");

    /* which registry keys are the store (names only, nothing opened) */
    check(kitty_store_ro_regpath(1, "Software\\kapper.net\\KiTTY"),
          "regpath: KiTTY++'s hive");
    check(kitty_store_ro_regpath(1, "Software\\kapper.net\\KiTTY\\Sessions\\x") &&
          kitty_store_ro_regpath(1, "software\\KAPPER.NET\\kitty\\AuxWinPos"),
          "regpath: a key below it, any case");
    check(kitty_store_ro_regpath(1, "Software\\kapper.net\\KiTTY_save"),
          "regpath: the parked copy of savemode=file");
    check(kitty_store_ro_regpath(1, "Software\\kapper.net") &&
          kitty_store_ro_regpath(1, "Software"),
          "regpath: a key above it (a tree delete there takes the store)");
    check(!kitty_store_ro_regpath(0, "Software\\kapper.net\\KiTTY"),
          "regpath: not under HKEY_CURRENT_USER");
    check(!kitty_store_ro_regpath(1, "Software\\Microsoft\\Windows\\CurrentVersion\\Run") &&
          !kitty_store_ro_regpath(1, "Software\\Classes\\ssh") &&
          !kitty_store_ro_regpath(1, "Environment"),
          "regpath: the Run key, file associations, PATH are not the store");
    check(!kitty_store_ro_regpath(1, "Software\\SimonTatham\\PuTTY\\Sessions"),
          "regpath: PuTTY's hive while it is not in use");
    kitty_store_ro_set_regbase("Software\\SimonTatham\\PuTTY");
    check(kitty_store_ro_regpath(1, "Software\\SimonTatham\\PuTTY\\Sessions"),
          "regpath: PuTTY's hive once it is the hive in use (KiClassName=PuTTY)");
    kitty_store_ro_set_regbase("");
    kitty_store_ro_allow(1);
    check(!kitty_store_ro_regpath(1, "Software\\kapper.net\\KiTTY\\Sessions"),
          "regpath: inside the load scope, the hive is written");
    kitty_store_ro_allow(0);

    /* readonly=no again: nothing refused */
    check(WritePrivateProfileStringA(KI_SECTION_KITTY, KI_READONLY, "no", rw),
          "readonly=no set again");
    check(!kitty_store_readonly() &&
          !kitty_store_ro_regpath(1, "Software\\kapper.net\\KiTTY"),
          "store: readonly=no - the hive is written");

    /* a line break in a section, key or value: refused by both writers,
     * the file byte-identical (it made new kitty.ini lines) */
    before = slurp(rw, &nb);
    check(!kitty_settings_file_write(rw, KI_SECTION_KITTY, "qa",
                                     "a\r\nWinSCPPath=\\\\qa\\s\\w.exe") &&
          GetLastError() == ERROR_INVALID_DATA,
          "line break: CR LF in a value refused (ERROR_INVALID_DATA)");
    check(!kitty_settings_file_write(rw, KI_SECTION_KITTY, "qa\nx", "1"),
          "line break: LF in a key refused");
    check(!kitty_settings_file_write(rw, "KiTTY]\r\n[TrustedHelpers", "qa", "1"),
          "line break: CR LF in a section refused");
    check(!kitty_settings_file_put(rw, KI_SECTION_KITTY, "qa", "a\rb"),
          "line break: CR in a value refused (kitty_settings_file_put)");
    after = slurp(rw, &na);
    check(before && after && nb == na && !memcmp(before, after, nb),
          "line break: kitty.ini byte-identical");
    free(before); free(after);
    check(kitty_settings_file_write(rw, KI_SECTION_KITTY, "qa", "a b") &&
          kitty_settings_file_del(rw, KI_SECTION_KITTY, "qa"),
          "line break: a value without one still written");

    /* the folder store's paths held whole (then rw in charge again) */
    test_long_expansion(root);
    kitty_inifile_pin(rw);

    /* the hive's own readonly value (kitty.exe, SetReadOnlyFlag): switched
     * on for the rest of the process, whatever the file holds - last */
    kitty_inifile_readonly_force(1);
    check(kitty_store_readonly() && kitty_inifile_readonly(),
          "force: readonly from the hive holds against readonly=no");

    DeleteFileA(ro);
    DeleteFileA(other);
    DeleteFileA(rw);
    RemoveDirectoryA(sub);
    RemoveDirectoryA(root);
    free(tmp); free(root); free(sub); free(ro); free(ro_alt);
    free(other); free(rw); free(env);

    printf("%s\n", failures ? "test_inifile: FAILED" : "test_inifile: all ok");
    return failures ? 1 : 0;
}
