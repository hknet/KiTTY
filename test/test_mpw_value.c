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
#include "kitty/kitty_mpw.h"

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

static void setmp(unsigned char *tag, unsigned mem, unsigned passes)
{
    tag[1] = (unsigned char)(mem >> 24); tag[2] = (unsigned char)(mem >> 16);
    tag[3] = (unsigned char)(mem >> 8); tag[4] = (unsigned char)mem;
    tag[5] = (unsigned char)(passes >> 24); tag[6] = (unsigned char)(passes >> 16);
    tag[7] = (unsigned char)(passes >> 8); tag[8] = (unsigned char)passes;
}

int main(void)
{
    static const unsigned char salt[KMPW_SALT_LEN] = {
        0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
    kmpw_value v;
    kmpw_kdf k, k2;
    unsigned char tag[KMPW_TAG_MAX];
    char *c;

    kmpw_kdf_legacy(&k, salt);

    check(kmpw_value_kind(NULL) == KMPW_NONE, "kind: NULL is none");
    check(kmpw_value_kind("") == KMPW_NONE, "kind: empty is none");
    check(kmpw_value_kind("secret") == KMPW_NONE, "kind: plain is none");
    check(kmpw_value_kind("DPAPI1:AAAA") == KMPW_NONE, "kind: DPAPI1 is none");
    check(kmpw_value_kind("MPW1:AAAA") == KMPW_V1, "kind: MPW1");
    check(kmpw_value_kind("MPW2:AAAA.BBBB") == KMPW_V2, "kind: MPW2");
    check(kmpw_value_kind("mpw2:AAAA.BBBB") == KMPW_NONE, "kind: the marker is case-sensitive");

    /* compose, then parse back */
    c = kmpw_value_compose2("MPW1:cGF5bG9hZA==", &k);
    check(c && !strcmp(c, "MPW2:AAECAwQFBgcICQoLDA0ODw==.cGF5bG9hZA=="),
          "compose2: MPW2:<b64 salt>.<payload>");
    check(c && kmpw_value_parse(c, &v) == 1 && v.kind == KMPW_V2 &&
          !v.kdf.v3 && !memcmp(v.kdf.salt, salt, KMPW_SALT_LEN) &&
          v.kdf.mem == KMPW_LEGACY_MEM && v.kdf.passes == KMPW_LEGACY_PASSES &&
          !strcmp(v.m1, "MPW1:cGF5bG9hZA=="),
          "parse: the composed MPW2 gives salt and MPW1 payload back");
    if (c) kmpw_value_free(&v);
    free(c);
    check(kmpw_value_compose2("MPW2:x.y", &k) == NULL,
          "compose2: refuses what is not MPW1");
    check(kmpw_value_compose2("cGF5bG9hZA==", &k) == NULL,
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

    /* the legacy cost is the one kitty_mpw.h derives a 16-byte tag with */
    check(KMPW_LEGACY_MEM == KITTY_MPW_ARGON_MEM &&
          KMPW_LEGACY_PASSES == KITTY_MPW_ARGON_PASSES &&
          KITTY_MPW_ARGON_PARALLEL == 1,
          "legacy cost: kitty_mpw_value.h agrees with kitty_mpw.h");

    /* the 25-byte tag (0.85.1.24) */
    memset(&k2, 0, sizeof(k2));
    k2.v3 = 1; k2.mem = KMPW_NEW_MEM; k2.passes = 7;
    memcpy(k2.salt, salt, KMPW_SALT_LEN);
    check(kmpw_kdf_to_tag(&k2, tag) == KMPW_TAG_V3_LEN && tag[0] == KMPW_TAG_V3 &&
          tag[1] == 0 && tag[2] == 1 && tag[3] == 0 && tag[4] == 0 &&
          tag[8] == 7 && tag[9] == 0 && tag[24] == 15,
          "tag v3: 0x03, memory and passes big-endian, the salt");
    c = kmpw_value_compose2("MPW1:cGF5bG9hZA==", &k2);
    check(c && !strncmp(c, "MPW2:AwABAAAAAAAHAAECAwQFBgcICQoLDA0ODw==.",
                        strlen("MPW2:AwABAAAAAAAHAAECAwQFBgcICQoLDA0ODw==.")),
          "compose2 v3: MPW2:<b64 of 25 bytes>.<payload>");
    check(c && kmpw_value_parse(c, &v) == 1 && kmpw_kdf_equal(&v.kdf, &k2) &&
          !strcmp(v.m1, "MPW1:cGF5bG9hZA=="),
          "parse v3: the KDF and the payload come back");
    if (c) kmpw_value_free(&v);
    free(c);
    check(!kmpw_kdf_equal(&k, &k2), "equal: legacy and v3 with one salt differ");

    /* bounds: a tag read from a file is untrusted */
    tag[0] = KMPW_TAG_V3;
    setmp(tag, KMPW_V3_MEM_MAX, KMPW_V3_PASSES_MAX);
    check(kmpw_kdf_from_tag(tag, KMPW_TAG_V3_LEN, &k2) == 1,
          "bounds: 64 GiB and 256 passes are taken");
    setmp(tag, KMPW_V3_MEM_MAX + 1, 3);
    check(kmpw_kdf_from_tag(tag, KMPW_TAG_V3_LEN, &k2) == 0,
          "bounds: 64 GiB + 1 KiB is refused");
    check(KMPW_V3_MEM_MAX == 67108864u,
          "bounds: read limit 64 GiB, the largest value the setting writes");
    check(KMPW_SET_MEM_MAX <= KMPW_V3_MEM_MAX && KMPW_SET_MEM_MIN >= KMPW_V3_MEM_MIN &&
          KMPW_SET_MEM_DEFAULT >= KMPW_SET_MEM_MIN &&
          KMPW_SET_MEM_DEFAULT <= KMPW_SET_MEM_MAX,
          "setting: range and default inside the read limit");
    check(KMPW_PASSES_MIN(KMPW_NEW_MEM) == 3 && KMPW_PASSES_MIN(KMPW_NEW_MEM + 1) == 1,
          "passes: at least 3 up to 64 MiB, at least 1 above");
    setmp(tag, KMPW_V3_MEM_MIN - 1, 3);
    check(kmpw_kdf_from_tag(tag, KMPW_TAG_V3_LEN, &k2) == 0,
          "bounds: less than 8 MiB is refused");
    setmp(tag, KMPW_NEW_MEM, 0);
    check(kmpw_kdf_from_tag(tag, KMPW_TAG_V3_LEN, &k2) == 0,
          "bounds: 0 passes are refused");
    setmp(tag, KMPW_NEW_MEM, KMPW_V3_PASSES_MAX + 1);
    check(kmpw_kdf_from_tag(tag, KMPW_TAG_V3_LEN, &k2) == 0,
          "bounds: more than 256 passes are refused");
    setmp(tag, 0xFFFFFFFFu, 3);
    check(kmpw_kdf_from_tag(tag, KMPW_TAG_V3_LEN, &k2) == 0,
          "bounds: 4 TiB is refused");
    setmp(tag, KMPW_NEW_MEM, 3);
    tag[0] = 0x04;
    check(kmpw_kdf_from_tag(tag, KMPW_TAG_V3_LEN, &k2) == 0,
          "tag: an unknown version is refused");
    tag[0] = KMPW_TAG_V3;
    check(kmpw_kdf_from_tag(tag, 24, &k2) == 0 &&
          kmpw_kdf_from_tag(tag, 26, &k2) == 0,
          "tag: 24 or 26 bytes are refused");
    check(kmpw_value_parse("MPW2:AwQAAAEAAAADAAECAwQFBgcICQoLDA0ODw==.cGF5bG9hZA==",
                           &v) == -1,
          "parse: an MPW2 value with 64 GiB + 1 KiB is -1");

    printf("%s\n", fails ? "FAILED" : "all ok");
    return fails ? 1 : 0;
}
