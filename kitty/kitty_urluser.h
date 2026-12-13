#ifndef KITTY_URLUSER_H
#define KITTY_URLUSER_H

#include <stdbool.h>

/* The user name of an ssh:// link, percent-decoded (cmdline.c): a control
 * character in it (below 0x20, or 0x7F) refuses the user name. The SSH layer
 * prints the user name into the terminal ("Using username"), where an escape
 * sequence from a web page would run. */
static inline bool kitty_url_user_has_ctrl(const char *s)
{
    for (; s && *s; s++)
        if ((unsigned char)*s < 0x20 || (unsigned char)*s == 0x7f)
            return true;
    return false;
}

#endif
