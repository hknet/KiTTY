/*
 * kitty_kib.h - the Argon2 memory of a PPK 3 key file in KiB, typed and
 * shown with K, M or G (binary: 1M = 1024 KiB, 1G = 1048576 KiB). kittygen
 * (PPK Parameters, "Loaded file:" line, --ppk-param) and kittygen-cli
 * (--ppk-param memory=). The PPK file keeps KiB.
 */
#ifndef KITTY_KIB_H
#define KITTY_KIB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* "65536", "65536K", "64M", "1.5G": true, *out the KiB. No letter: KiB.
 * A fraction only where the result is whole KiB. Spaces around allowed.
 * false: not such a number, or above 4294967295 KiB. */
static inline bool kitty_kib_parse(const char *s, uint32_t *out)
{
    uint64_t whole = 0, frac = 0, scale = 1, mult = 1, kib;
    int digits = 0;

    while (*s == ' ')
        s++;
    for (; *s >= '0' && *s <= '9'; s++, digits++) {
        whole = whole * 10 + (uint64_t)(*s - '0');
        if (whole > 0xFFFFFFFFu)
            return false;
    }
    if (*s == '.') {
        for (s++; *s >= '0' && *s <= '9'; s++, digits++) {
            if (scale >= 1000000000u)
                return false;
            frac = frac * 10 + (uint64_t)(*s - '0');
            scale *= 10;
        }
    }
    if (!digits)
        return false;
    if (*s == 'k' || *s == 'K') {
        s++;
    } else if (*s == 'm' || *s == 'M') {
        mult = 1024;
        s++;
    } else if (*s == 'g' || *s == 'G') {
        mult = 1048576;
        s++;
    }
    while (*s == ' ')
        s++;
    if (*s || (frac * mult) % scale)
        return false;
    kib = whole * mult + frac * mult / scale;
    if (kib > 0xFFFFFFFFu)
        return false;
    *out = (uint32_t)kib;
    return true;
}

/* 65536 -> "64M", 2097152 -> "2G", 1572865 -> "1572865K" */
static inline void kitty_kib_format(uint32_t kib, char *buf, size_t len)
{
    if (kib && kib % 1048576u == 0)
        snprintf(buf, len, "%uG", (unsigned)(kib / 1048576u));
    else if (kib && kib % 1024u == 0)
        snprintf(buf, len, "%uM", (unsigned)(kib / 1024u));
    else
        snprintf(buf, len, "%uK", (unsigned)kib);
}

#endif
