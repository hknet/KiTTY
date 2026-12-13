#ifndef KITTY_RSA_OLDKEY_H
#define KITTY_RSA_OLDKEY_H

#include <stdbool.h>
#include <string.h>

/* The old RSA host key format (windows/storage.c, check_stored_host_key):
 * two groups of hex digits separated by '/'. The conversion reads each group
 * in blocks of four with the index trick j ^ 3: a group of 0 digits, or of a
 * count not a multiple of 4, reads before or past the value. Such a value is
 * no valid old key: it is not converted. */
static inline bool kitty_rsa_oldkey_ok(const char *q)
{
    for (int i = 0; i < 2; i++) {
        size_t n = strcspn(q, "/");
        if (n == 0 || n % 4)
            return false;
        q += n;
        if (*q)
            q++;
    }
    return true;
}

#endif
