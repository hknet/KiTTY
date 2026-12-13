#ifndef KITTY_TITLEREPORT_H
#define KITTY_TITLEREPORT_H

#include <stdbool.h>
#include <stddef.h>

/* The title as the title report (CSI 20 t / 21 t) sends it back to the host,
 * where it arrives as typed input: without control characters. The OSC title
 * ends at CR, LF, ESC and BEL, every other control character stays in it -
 * Ctrl+O in a title made bash run the line. Dropped: 0x00-0x1F, 0x7F.
 * With utf8 also: the C1 range as UTF-8 (0xC2 0x80-0x9F). out holds at least
 * strlen(in) + 1 bytes. Returns the length written. */
static inline size_t kitty_title_report_clean(const char *in, char *out,
                                              bool utf8)
{
    const unsigned char *p = (const unsigned char *)in;
    size_t o = 0;
    while (*p) {
        if (*p < 0x20 || *p == 0x7f) {
            p++;
            continue;
        }
        if (utf8 && p[0] == 0xc2 && p[1] >= 0x80 && p[1] <= 0x9f) {
            p += 2;
            continue;
        }
        out[o++] = (char)*p++;
    }
    out[o] = '\0';
    return o;
}

#endif
