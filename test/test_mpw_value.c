/*
 * The stored forms of a master-password value (kitty/kitty_mpw_value.c):
 * the kind by its marker, parse and compose. A malformed MPW2 value must
 * parse as -1: the store then keeps it untouched (never-wipe) instead of
 * reading it as a plain password.
 */
#include <stdio.h>
#include <string.h>
#include "putty.h"
#include "kitty/kitty_mpw_value.h"

const char *appname = "test_mpw_value";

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

static int fails = 0;

static void check(bool cond, const char *what)
{
    printf("%-62s %s\n", what, cond ? "ok" : "FAILED");
    if (!cond)
        fails++;
}

int main(void)
{
    static const unsigned char salt[KMPW_SALT_LEN] = {
        0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
    kmpw_value v;
    char *c;

    check(kmpw_value_kind(NULL) == KMPW_NONE, "kind: NULL is none");
    check(kmpw_value_kind("") == KMPW_NONE, "kind: empty is none");
    check(kmpw_value_kind("secret") == KMPW_NONE, "kind: plain is none");
    check(kmpw_value_kind("DPAPI1:AAAA") == KMPW_NONE, "kind: DPAPI1 is none");
    check(kmpw_value_kind("MPW1:AAAA") == KMPW_V1, "kind: MPW1");
    check(kmpw_value_kind("MPW2:AAAA.BBBB") == KMPW_V2, "kind: MPW2");
    check(kmpw_value_kind("mpw2:AAAA.BBBB") == KMPW_NONE, "kind: the marker is case-sensitive");

    /* compose, then parse back */
    c = kmpw_value_compose2("MPW1:cGF5bG9hZA==", salt);
    check(c && !strcmp(c, "MPW2:AAECAwQFBgcICQoLDA0ODw==.cGF5bG9hZA=="),
          "compose2: MPW2:<b64 salt>.<payload>");
    check(c && kmpw_value_parse(c, &v) == 1 && v.kind == KMPW_V2 &&
          !memcmp(v.salt, salt, KMPW_SALT_LEN) &&
          !strcmp(v.m1, "MPW1:cGF5bG9hZA=="),
          "parse: the composed MPW2 gives salt and MPW1 payload back");
    if (c) kmpw_value_free(&v);
    free(c);
    check(kmpw_value_compose2("MPW2:x.y", salt) == NULL,
          "compose2: refuses what is not MPW1");
    check(kmpw_value_compose2("cGF5bG9hZA==", salt) == NULL,
          "compose2: refuses an unmarked payload");

    check(kmpw_value_parse("MPW1:cGF5bG9hZA==", &v) == 1 &&
          v.kind == KMPW_V1 && !strcmp(v.m1, "MPW1:cGF5bG9hZA=="),
          "parse: MPW1 keeps its form");
    kmpw_value_free(&v);

    check(kmpw_value_parse("secret", &v) == 0 && v.m1 == NULL,
          "parse: a plain value is 0");
    check(kmpw_value_parse(NULL, &v) == 0, "parse: NULL is 0");

    /* malformed MPW2: -1, never a plain password */
    check(kmpw_value_parse("MPW2:", &v) == -1, "parse: MPW2 with nothing is -1");
    check(kmpw_value_parse("MPW2:AAECAwQFBgcICQoLDA0ODw==", &v) == -1,
          "parse: MPW2 without the dot is -1");
    check(kmpw_value_parse("MPW2:.cGF5bG9hZA==", &v) == -1,
          "parse: MPW2 with an empty salt is -1");
    check(kmpw_value_parse("MPW2:AAECAw==.cGF5bG9hZA==", &v) == -1,
          "parse: MPW2 with a 4-byte salt is -1");
    check(kmpw_value_parse("MPW2:AAECAwQFBgcICQoLDA0ODxA=.cGF5bG9hZA==", &v) == -1,
          "parse: MPW2 with a 17-byte salt is -1");
    check(kmpw_value_parse("MPW2:AAEC*wQFBgcICQoLDA0ODw==.cGF5bG9hZA==", &v) == -1,
          "parse: MPW2 with a salt outside base64 is -1");
    check(v.m1 == NULL && v.kind == 0, "parse: -1 leaves the value empty");

    printf("%s\n", fails ? "FAILED" : "all ok");
    return fails ? 1 : 0;
}
