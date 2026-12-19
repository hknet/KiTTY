/*
 * test_envblock - the environment block of a Local (ConPTY) session's
 * program (kitty/kitty_envblock.c): kitty.exe's environment with the
 * session's variables set or removed, WSLENV extended, sorted, ending in a
 * double NUL.
 *
 * Returns non-zero on any failure.
 */
#include <stdio.h>
#include <string.h>
#include <wchar.h>

#include "../kitty/kitty_envblock.h"

static int failures = 0;

/* The block as one line, entries joined with '|', for the messages and
 * the compare. */
static void flat(const wchar_t *block, wchar_t *buf, size_t size)
{
    const wchar_t *p;
    size_t at = 0;
    buf[0] = L'\0';
    for (p = block; *p && at + 1 < size; p += wcslen(p) + 1) {
        int n = swprintf(buf + at, size - at, L"%ls%ls", at ? L"|" : L"", p);
        if (n < 0)
            break;
        at += (size_t)n;
    }
}

/* want: entries joined with '|' ("" = an empty block). */
static void check(const char *what, const wchar_t *inherited,
                  const wchar_t *const *sn, const wchar_t *const *sv,
                  size_t nset, const wchar_t *const *dn, size_t ndel,
                  const wchar_t *want)
{
    wchar_t got[1024];
    size_t len = 0, count = 0;
    const wchar_t *p;
    wchar_t *b = kitty_envblock_new(inherited, sn, sv, nset, dn, ndel, &len);

    if (!b) {
        printf("FAIL [%s]: no block\n", what);
        failures++;
        return;
    }
    for (p = b; *p; p += wcslen(p) + 1)
        count++;
    /* the length: every entry with its NUL, plus the final NUL (an empty
     * block: two NULs) */
    if (len < 2 || b[len - 1] != L'\0' || b[len - 2] != L'\0' ||
        (size_t)(p - b) + 1 != (count ? len : len - 1)) {
        printf("FAIL [%s]: length %u, not a double-NUL block\n", what,
               (unsigned)len);
        failures++;
    }
    flat(b, got, 1024);
    if (wcscmp(got, want)) {
        printf("FAIL [%s]:\n  got  %ls\n  want %ls\n", what, got, want);
        failures++;
    }
    kitty_envblock_free(b);
}

int main(void)
{
    static const wchar_t inh[] =
        L"=C:=C:\\work\0Path=C:\\Windows\0TEMP=C:\\t\0COLORTERM=24bit\0\0";

    /* nothing to set, nothing to remove: NULL (the program inherits) */
    {
        size_t len = 7;
        wchar_t *b = kitty_envblock_new(inh, NULL, NULL, 0, NULL, 0, &len);
        if (b || len != 0) {
            printf("FAIL [nothing to apply]: block or length %u\n",
                   (unsigned)len);
            failures++;
            kitty_envblock_free(b);
        }
    }

    /* the defaults: set, the inherited COLORTERM replaced, drive entry
     * kept first, sorted, WSLENV made */
    {
        const wchar_t *sn[] = { L"COLORTERM", L"TERM_PROGRAM" };
        const wchar_t *sv[] = { L"truecolor", L"KiTTY++" };
        check("defaults", inh, sn, sv, 2, NULL, 0,
              L"=C:=C:\\work|COLORTERM=truecolor|Path=C:\\Windows|TEMP=C:\\t|"
              L"TERM_PROGRAM=KiTTY++|WSLENV=COLORTERM/u:TERM_PROGRAM/u");
    }

    /* names case-insensitive: "PATH" replaces "Path", spelt as set */
    {
        const wchar_t *sn[] = { L"PATH" };
        const wchar_t *sv[] = { L"D:\\bin" };
        check("case-insensitive replace", inh, sn, sv, 1, NULL, 0,
              L"=C:=C:\\work|COLORTERM=24bit|PATH=D:\\bin|TEMP=C:\\t|"
              L"WSLENV=PATH/u");
    }

    /* empty value = removed: COLORTERM gone, also from an inherited
     * environment. A name not there: nothing removed. Removed names: not
     * added to WSLENV. */
    {
        const wchar_t *sn[] = { L"TERM_PROGRAM" };
        const wchar_t *sv[] = { L"WezTerm" };
        const wchar_t *dn[] = { L"colorterm", L"NOT_THERE" };
        check("removal", inh, sn, sv, 1, dn, 2,
              L"=C:=C:\\work|Path=C:\\Windows|TEMP=C:\\t|"
              L"TERM_PROGRAM=WezTerm|WSLENV=TERM_PROGRAM/u");
    }

    /* only a removal: a block without it, no WSLENV */
    {
        const wchar_t *dn[] = { L"COLORTERM" };
        check("removal only", inh, NULL, NULL, 0, dn, 1,
              L"=C:=C:\\work|Path=C:\\Windows|TEMP=C:\\t");
    }

    /* an inherited WSLENV: its entries kept, a name with flags not added
     * twice, a name only appended */
    {
        static const wchar_t inw[] =
            L"Path=C:\\Windows\0WSLENV=USERPROFILE/p:COLORTERM/u\0\0";
        const wchar_t *sn[] = { L"COLORTERM", L"LANG" };
        const wchar_t *sv[] = { L"truecolor", L"de_AT.UTF-8" };
        check("inherited WSLENV", inw, sn, sv, 2, NULL, 0,
              L"COLORTERM=truecolor|LANG=de_AT.UTF-8|Path=C:\\Windows|"
              L"WSLENV=USERPROFILE/p:COLORTERM/u:LANG/u");
    }

    /* WSLENV set by the session: its value the base, WSLENV not listed in
     * itself */
    {
        static const wchar_t inw[] = L"WSLENV=OLD/u\0\0";
        const wchar_t *sn[] = { L"WSLENV", L"EDITOR" };
        const wchar_t *sv[] = { L"GOPATH/l", L"vim" };
        check("session WSLENV", inw, sn, sv, 2, NULL, 0,
              L"EDITOR=vim|WSLENV=GOPATH/l:EDITOR/u");
    }

    /* WSLENV removed by the session: no inherited base */
    {
        static const wchar_t inw[] = L"WSLENV=OLD/u\0\0";
        const wchar_t *sn[] = { L"EDITOR" };
        const wchar_t *sv[] = { L"vim" };
        const wchar_t *dn[] = { L"WSLENV" };
        check("WSLENV removed", inw, sn, sv, 1, dn, 1,
              L"EDITOR=vim|WSLENV=EDITOR/u");
    }

    /* names that cannot be variables: skipped in both lists */
    {
        const wchar_t *sn[] = { L"", L"A=B", L"OK" };
        const wchar_t *sv[] = { L"1", L"2", L"3" };
        const wchar_t *dn[] = { L"", L"TEMP=C:\\t" };
        check("invalid names", inh, sn, sv, 3, dn, 2,
              L"=C:=C:\\work|COLORTERM=24bit|OK=3|Path=C:\\Windows|"
              L"TEMP=C:\\t|WSLENV=OK/u");
    }

    /* a name set twice (different case): the last wins, once in WSLENV */
    {
        const wchar_t *sn[] = { L"lang", L"LANG" };
        const wchar_t *sv[] = { L"C", L"de_AT.UTF-8" };
        check("set twice", NULL, sn, sv, 2, NULL, 0,
              L"LANG=de_AT.UTF-8|WSLENV=lang/u");
    }

    /* an empty inherited environment and only a removal: an empty block,
     * two NULs */
    {
        const wchar_t *dn[] = { L"X" };
        check("empty block", NULL, NULL, NULL, 0, dn, 1, L"");
    }

    /* sort order: ordinal, case-insensitive, '_' after letters */
    {
        static const wchar_t ins[] = L"b=2\0A_B=3\0AB=1\0a=0\0\0";
        const wchar_t *dn[] = { L"NONE" };
        check("sort", ins, NULL, NULL, 0, dn, 1, L"a=0|AB=1|A_B=3|b=2");
    }

    if (failures) {
        printf("test_envblock: %d failure(s)\n", failures);
        return 1;
    }
    printf("test_envblock: all passed\n");
    return 0;
}
