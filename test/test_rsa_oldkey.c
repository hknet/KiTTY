/*
 * test_rsa_oldkey.c - unit test for the check of an old RSA host key value
 * (kitty/kitty_rsa_oldkey.h): only two groups of hex digits, each a
 * non-zero multiple of 4 long, are converted.
 *
 * Returns non-zero on any failure.
 */
#include <stdio.h>

#include "../kitty/kitty_rsa_oldkey.h"

static int failures = 0;

static void expect(const char *what, const char *v, bool want)
{
    if (kitty_rsa_oldkey_ok(v) != want) {
        printf("FAIL  %s (\"%s\"): %s expected\n", what, v,
               want ? "accepted" : "refused");
        failures++;
    }
}

int main(void)
{
    expect("two groups of 4", "0023/0001", true);
    expect("8 and 4 digits", "12345678/abcd", true);
    expect("trailing slash", "0023/0001/", true);
    expect("empty", "", false);
    expect("leading slash", "/0001", false);
    expect("one group, no slash", "0023", false);
    expect("second group empty", "0023/", false);
    expect("1 digit", "1/0001", false);
    expect("3 digits", "123/0001", false);
    expect("5 digits", "12345/0001", false);
    expect("second group 6 digits", "0023/123456", false);
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("test_rsa_oldkey: all passed\n");
    return 0;
}
