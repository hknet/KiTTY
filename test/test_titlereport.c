/*
 * test_titlereport.c - unit test for the title report filter
 * (kitty/kitty_titlereport.h): control characters dropped, text kept.
 *
 * Returns non-zero on any failure.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../kitty/kitty_titlereport.h"

static int failures = 0;

static void expect(const char *what, const char *in, bool utf8,
                   const char *want)
{
    char *out = malloc(strlen(in) + 1);   /* as the caller sizes it */
    size_t n = kitty_title_report_clean(in, out, utf8);
    if (strcmp(out, want) || n != strlen(want)) {
        printf("FAIL  %s: got \"%s\" (%u), expected \"%s\"\n", what, out,
               (unsigned)n, want);
        failures++;
    }
    free(out);
}

int main(void)
{
    expect("plain", "user@host: ~/src", true, "user@host: ~/src");
    expect("empty", "", true, "");
    expect("Ctrl+O runs the line in bash", "rm -rf ~\x0f", true, "rm -rf ~");
    expect("Ctrl+U, TAB, Ctrl+C", "a\x15" "b\tc\x03" "d", true, "abcd");
    expect("DEL", "a\x7f" "b", true, "ab");
    expect("UTF-8 C1 CSI (C2 9B)", "a\xc2\x9b" "31mb", true, "a31mb");
    expect("UTF-8 kept: e acute, euro", "caf\xc3\xa9 \xe2\x82\xac", true,
           "caf\xc3\xa9 \xe2\x82\xac");
    expect("UTF-8 NBSP kept (C2 A0)", "a\xc2\xa0" "b", true, "a\xc2\xa0" "b");
    expect("single-byte charset: 0x80-0x9F kept", "\x80\x9b", false,
           "\x80\x9b");
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("test_titlereport: all passed\n");
    return 0;
}
