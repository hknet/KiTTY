/*
 * test_urluser.c - unit test for the user name check of an ssh:// link
 * (kitty/kitty_urluser.h): a control character refuses the user name.
 *
 * Returns non-zero on any failure.
 */
#include <stdio.h>

#include "../kitty/kitty_urluser.h"

static int failures = 0;

static void expect(const char *what, const char *user, bool want)
{
    if (kitty_url_user_has_ctrl(user) != want) {
        printf("FAIL  %s: %s expected\n", what, want ? "refused" : "accepted");
        failures++;
    }
}

int main(void)
{
    expect("plain", "admin", false);
    expect("dot, dash, at", "first.last-x@corp", false);
    expect("UTF-8", "j\xc3\xb6rg", false);
    expect("space", "a b", false);
    expect("empty", "", false);
    expect("ESC (%1B)", "\x1b]0;x\x07", true);
    expect("CR LF", "a\r\nb", true);
    expect("TAB", "a\tb", true);
    expect("DEL", "a\x7f", true);
    expect("BEL at the end", "admin\x07", true);
    if (failures) {
        printf("%d failure(s)\n", failures);
        return 1;
    }
    printf("test_urluser: all passed\n");
    return 0;
}
