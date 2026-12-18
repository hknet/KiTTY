/*
 * Terminal emulator.
 */

#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <limits.h>
#include <wchar.h>

#include <time.h>
#include <assert.h>
#include "putty.h"
#include "terminal.h"
#include "kitty_perf.h"
/* KiTTY: the title report without control characters (not fenced) */
#include "../kitty/kitty_titlereport.h"
#ifdef MOD_PERSO
#include "../kitty/kitty_text.h"   /* KiTTY: shared captions */
#include "../kitty/kitty_termenv.h" /* KiTTY: XTGETTCAP TN = the type sent */
#include "unicode/version.h"       /* KiTTY: Uw of OSC 1337 Capabilities */
#include "kitty_term_int.h"        /* KiTTY: shared with kitty_osc.c, kitty_clipboard.c */
#include "kitty_buildlabel.h"      /* KiTTY: KITTY_TEST_BUILD_LABEL, the redraw trace */

/* KiTTY OSC 5113 file transfer (kitty/kitty_transfer.c); test builds of this
 * file stub the two entry points (test/test_osc52.c). */
#include "../kitty/kitty_transfer.h"
/* KiTTY desktop notifications from the host and taskbar progress (OSC 9, 777,
 * 99; kitty/kitty_hostnotify.c); stubbed by the test builds of this file. */
#include "../kitty/kitty_hostnotify.h"
/* KiTTY: the shell's prompt marks (OSC 133), parsed by kitty_progstatus.c. */
#include "../kitty/kitty_progstatus.h"
/* KiTTY: the kitty keyboard protocol's flags (the encoding is the window's). */
#include "../kitty/kitty_kittykeys.h"
/* KiTTY: the failed-command line list for the mark strip (defined with the
 * prompt marks, used by scroll, term_size and term_clrsb above them). */
static void fm_add_abs(Terminal *term, int absno);
static void fm_sb_pushed(Terminal *term, int idx, unsigned lattr);
static void fm_sb_evicted(Terminal *term);
static void fm_clear(Terminal *term);
#endif
#if defined(MOD_PERSO) || defined(MOD_FAR2L)
/* Send bytes down to the host. A seam rather than an ldisc_send() here so that the
 * one thing in this file that must never happen by accident - the clipboard
 * actually leaving the machine - is a single call the tests can count. Used by
 * OSC 52, OSC 5522 and far2l alike, each of which builds its own complete
 * sequence. */
#endif
#ifdef MOD_FAR2L
#include "cdecode.h"
#include "cencode.h"
#include "../kitty/kitty_text.h"   /* KiTTY: the far2l clipboard prompt's words */
#include "../kitty/kitty_winevent.h"   /* KiTTY: event 230, a refused far2l request */
/* KiTTY: the platform seams of the far2l extensions (clipboard, permission
 * box, window size); the test targets stub them. */
#include "../kitty/kitty_far2l.h"
#include "../kitty/kitty_far2l_image_term.h"   /* KiTTY: far2l images */
#include "../kitty/kitty_gfx_term.h"           /* KiTTY: kitty graphics (APC _G) */
#ifdef MOD_PERSO
/* KiTTY: the iTerm2 and Sixel pictures belong to their cells: every cell
 * written into or erased is reported (screen rows y0..y1, columns x0..x1,
 * inclusive); one test while no such picture exists (kitty_gfx_term.h) */
#include "../kitty/kitty_gfx.h"
#define GFX_CELLS(y0, y1, x0, x1) KITTY_GFX_CELLS(term, y0, y1, x0, x1)
#endif
/* Drop everything a far2l activation holds: the open box, the requests held
 * behind it, a chunked upload, the open clipboard. Declared here because
 * term_free() sits earlier in the file. */
static void far2l_reset_state(Terminal *term);
#ifdef MOD_PERSO
#include "kitty/kitty.h"
#include "kitty/kitty_osc52.h"
#include "kitty/kitty_reply.h"   /* KiTTY: kitty_term_send_reply, the reply seam */
#include "windows/kitty_gui.h"
#endif
#endif

#define VT52_PLUS

#define CL_ANSIMIN      0x0001         /* Codes in all ANSI like terminals. */
#define CL_VT100        0x0002         /* VT100 */
#define CL_VT100AVO     0x0004         /* VT100 +AVO; 132x24 (not 132x14) & attrs */
#define CL_VT102        0x0008         /* VT102 */
#define CL_VT220        0x0010         /* VT220 */
#define CL_VT320        0x0020         /* VT320 */
#define CL_VT420        0x0040         /* VT420 */
#define CL_VT510        0x0080         /* VT510, NB VT510 includes ANSI */
#define CL_VT340TEXT    0x0100         /* VT340 extensions that appear in the VT420 */
#define CL_SCOANSI      0x1000         /* SCOANSI not in ANSIMIN. */
#define CL_ANSI         0x2000         /* ANSI ECMA-48 not in the VT100..VT420 */
#define CL_OTHER        0x4000         /* Others, Xterm, linux, putty, dunno, etc */

#define TM_VT100        (CL_ANSIMIN|CL_VT100)
#define TM_VT100AVO     (TM_VT100|CL_VT100AVO)
#define TM_VT102        (TM_VT100AVO|CL_VT102)
#define TM_VT220        (TM_VT102|CL_VT220)
#define TM_VTXXX        (TM_VT220|CL_VT340TEXT|CL_VT510|CL_VT420|CL_VT320)
#define TM_SCOANSI      (CL_ANSIMIN|CL_SCOANSI)

#define TM_PUTTY        (0xFFFF)

#define UPDATE_DELAY    ((TICKSPERSEC+49)/50)/* ticks to defer window update */
#define TBLINK_DELAY    ((TICKSPERSEC*9+19)/20)/* ticks between text blinks*/
#define CBLINK_DELAY    (CURSORBLINK) /* ticks between cursor blinks */
#define VBELL_DELAY     (VBELL_TIMEOUT) /* visual bell timeout in ticks */

#define compatibility(x) \
    if ( ((CL_##x)&term->compatibility_level) == 0 ) {  \
       term->termstate=TOPLEVEL;                        \
       break;                                           \
    }
#define compatibility2(x,y) \
    if ( ((CL_##x|CL_##y)&term->compatibility_level) == 0 ) { \
       term->termstate=TOPLEVEL;                        \
       break;                                           \
    }

#define has_compat(x) ( ((CL_##x)&term->compatibility_level) != 0 )

static const char *const EMPTY_WINDOW_TITLE = "";

static const char sco2ansicolour[] = { 0, 4, 2, 6, 1, 5, 3, 7 };

#define sel_nl_sz  (sizeof(sel_nl)/sizeof(wchar_t))
static const wchar_t sel_nl[] = SEL_NL;

/* forward declaration */
static void term_userpass_state_free(struct term_userpass_state *s);

/*
 * Fetch the character at a particular position in a line array,
 * for purposes of `wordtype'. The reason this isn't just a simple
 * array reference is that if the character we find is UCSWIDE,
 * then we must look one space further to the left.
 */
#define UCSGET(a, x) \
    ( (x)>0 && (a)[(x)].chr == UCSWIDE ? (a)[(x)-1].chr : (a)[(x)].chr )

/*
 * Detect the various aliases of U+0020 SPACE.
 */
#define IS_SPACE_CHR(chr) \
        ((chr) == 0x20 || (DIRECT_CHAR(chr) && ((chr) & 0xFF) == 0x20))

/*
 * Spot magic CSETs.
 */
#define CSET_OF(chr) (DIRECT_CHAR(chr)||DIRECT_FONT(chr) ? (chr)&CSET_MASK : 0)

/*
 * Internal prototypes.
 */
#ifndef GFX_CELLS
#define GFX_CELLS(y0, y1, x0, x1) ((void)0)   /* KiTTY: no picture store */
#endif
static void resizeline(Terminal *, termline *, int);
static termline *lineptr(Terminal *, int, int);
static void check_line_size(Terminal *, termline *);
static void do_paint(Terminal *);
static void erase_lots(Terminal *, bool, bool, bool);
static int find_last_nonempty_line(Terminal *, tree234 *);
static void swap_screen(Terminal *, int, bool, bool);
static void update_sbar(Terminal *);
static void deselect(Terminal *);
static void term_print_finish(Terminal *);
static void scroll(Terminal *, int, int, int, bool);
static void parse_optionalrgb(optionalrgb *out, unsigned *values);
#ifdef MOD_PERSO
static void term_cursor_row_redraw(Terminal *term);
static void term_set_cursor_style(Terminal *term, unsigned ps);
static bool term_sgr_subparams(Terminal *term, int *ip);
#endif
static void term_added_data(Terminal *term, bool);
static void term_update_raw_mouse_mode(Terminal *term);
static void term_out_cb(void *);

static termline *newtermline(Terminal *term, int cols, bool bce)
{
    termline *line;
    int j;

    line = snew(termline);
    line->chars = snewn(cols, termchar);
    for (j = 0; j < cols; j++)
        line->chars[j] = (bce ? term->erase_char : term->basic_erase_char);
    line->cols = line->size = cols;
    line->lattr = LATTR_NORM;
    line->trusted = false;
    line->temporary = false;
    line->cc_free = 0;

    return line;
}

static void freetermline(termline *line)
{
    if (line) {
        sfree(line->chars);
        sfree(line);
    }
}

void term_release_line(termline *line)
{
    if (line->temporary)
        freetermline(line);
}

const int colour_indices_conf_to_oscp[CONF_NCOLOURS] = {
    #define COLOUR_ENTRY(id,name) OSCP_COLOUR_##id,
    CONF_COLOUR_LIST(COLOUR_ENTRY)
    #undef COLOUR_ENTRY
};

const int colour_indices_conf_to_osc4[CONF_NCOLOURS] = {
    #define COLOUR_ENTRY(id,name) OSC4_COLOUR_##id,
    CONF_COLOUR_LIST(COLOUR_ENTRY)
    #undef COLOUR_ENTRY
};

const int colour_indices_oscp_to_osc4[OSCP_NCOLOURS] = {
    #define COLOUR_ENTRY(id) OSC4_COLOUR_##id,
    OSCP_COLOUR_LIST(COLOUR_ENTRY)
    #undef COLOUR_ENTRY
};

#ifdef TERM_CC_DIAGS
/*
 * Diagnostic function: verify that a termline has a correct
 * combining character structure.
 *
 * This is a performance-intensive check, so it's no longer enabled
 * by default.
 */
static void cc_check(termline *line)
{
    unsigned char *flags;
    int i, j;

    assert(line->size >= line->cols);

    flags = snewn(line->size, unsigned char);

    for (i = 0; i < line->size; i++)
        flags[i] = (i < line->cols);

    for (i = 0; i < line->cols; i++) {
        j = i;
        while (line->chars[j].cc_next) {
            j += line->chars[j].cc_next;
            assert(j >= line->cols && j < line->size);
            assert(!flags[j]);
            flags[j] = true;
        }
    }

    j = line->cc_free;
    if (j) {
        while (1) {
            assert(j >= line->cols && j < line->size);
            assert(!flags[j]);
            flags[j] = true;
            if (line->chars[j].cc_next)
                j += line->chars[j].cc_next;
            else
                break;
        }
    }

    j = 0;
    for (i = 0; i < line->size; i++)
        j += (flags[i] != 0);

    assert(j == line->size);

    sfree(flags);
}
#endif

static void clear_cc(termline *line, int col);

/*
 * Add a combining character to a character cell.
 */
static void add_cc(termline *line, int col, unsigned long chr)
{
    int newcc;

    assert(col >= 0 && col < line->cols);

    /*
     * Don't add combining characters at all to U+FFFD REPLACEMENT
     * CHARACTER. (Partly it's a slightly incoherent idea in the first
     * place; mostly, U+FFFD is what we generate if a cell already has
     * too many ccs, in which case we want it to be a fixed point when
     * further ccs are added.)
     */
    if (line->chars[col].chr == 0xFFFD)
        return;

    /*
     * Walk the cc list of the cell in question to find its current
     * end point.
     */
    size_t ncc = 0;
    int origcol = col;
    while (line->chars[col].cc_next) {
        col += line->chars[col].cc_next;
        if (++ncc >= CC_LIMIT) {
            /*
             * There are already too many combining characters in this
             * character cell. Change strategy: throw out the entire
             * chain and replace the main character with U+FFFD.
             *
             * (Rationale: extrapolating from UTR #36 section 3.6.2
             * suggests the principle that it's better to substitute
             * U+FFFD than to _ignore_ input completely. Also, if the
             * user copies and pastes an overcombined character cell,
             * this way it will clearly indicate that we haven't
             * reproduced the writer's original intentions, instead of
             * looking as if it was the _writer's_ fault that the 33rd
             * cc is missing.)
             *
             * Per the code above, this will also prevent any further
             * ccs from being added to this cell.
             */
            clear_cc(line, origcol);
            line->chars[origcol].chr = 0xFFFD;
            return;
        }
    }

    /*
     * Extend the cols array if the free list is empty.
     */
    if (!line->cc_free) {
        int n = line->size;

        size_t tmpsize = line->size;
        sgrowarray(line->chars, tmpsize, tmpsize);
        assert(tmpsize <= INT_MAX);
        line->size = tmpsize;

        line->cc_free = n;
        while (n < line->size) {
            if (n+1 < line->size)
                line->chars[n].cc_next = 1;
            else
                line->chars[n].cc_next = 0;
            n++;
        }
    }

    /*
     * `col' now points at the last cc currently in this cell; so
     * we simply add another one.
     */
    newcc = line->cc_free;
    if (line->chars[newcc].cc_next)
        line->cc_free = newcc + line->chars[newcc].cc_next;
    else
        line->cc_free = 0;
    line->chars[newcc].cc_next = 0;
    line->chars[newcc].chr = chr;
    line->chars[col].cc_next = newcc - col;

#ifdef TERM_CC_DIAGS
    cc_check(line);
#endif
}

/*
 * Clear the combining character list in a character cell.
 */
static void clear_cc(termline *line, int col)
{
    int oldfree, origcol = col;

    assert(col >= 0 && col < line->cols);

    if (!line->chars[col].cc_next)
        return;                        /* nothing needs doing */

    oldfree = line->cc_free;
    line->cc_free = col + line->chars[col].cc_next;
    while (line->chars[col].cc_next)
        col += line->chars[col].cc_next;
    if (oldfree)
        line->chars[col].cc_next = oldfree - col;
    else
        line->chars[col].cc_next = 0;

    line->chars[origcol].cc_next = 0;

#ifdef TERM_CC_DIAGS
    cc_check(line);
#endif
}

/*
 * Compare two character cells for equality. Special case required
 * in do_paint() where we override what we expect the chr and attr
 * fields to be.
 */
static bool termchars_equal_override(termchar *a, termchar *b,
                                     unsigned long bchr, unsigned long battr)
{
    /* FULL-TERMCHAR */
    if (!truecolour_equal(a->truecolour, b->truecolour))
        return false;
    if (a->chr != bchr)
        return false;
    if ((a->attr &~ DATTR_MASK) != (battr &~ DATTR_MASK))
        return false;
#ifdef MOD_PERSO
    if (a->link != b->link)            /* KiTTY OSC 8: same text, other link */
        return false;
#endif
    while (a->cc_next || b->cc_next) {
        if (!a->cc_next || !b->cc_next)
            return false;              /* one cc-list ends, other does not */
        a += a->cc_next;
        b += b->cc_next;
        if (a->chr != b->chr)
            return false;
    }
    return true;
}

static bool termchars_equal(termchar *a, termchar *b)
{
    return termchars_equal_override(a, b, b->chr, b->attr);
}

/*
 * Copy a character cell. (Requires a pointer to the destination
 * termline, so as to access its free list.)
 */
static void copy_termchar(termline *destline, int x, termchar *src)
{
    clear_cc(destline, x);

    destline->chars[x] = *src;         /* copy everything except cc-list */
    destline->chars[x].cc_next = 0;    /* and make sure this is zero */

    while (src->cc_next) {
        src += src->cc_next;
        add_cc(destline, x, src->chr);
    }

#ifdef TERM_CC_DIAGS
    cc_check(destline);
#endif
}

/*
 * Move a character cell within its termline.
 */
static void move_termchar(termline *line, termchar *dest, termchar *src)
{
    /* First clear the cc list from the original char, just in case. */
    clear_cc(line, dest - line->chars);

    /* Move the character cell and adjust its cc_next. */
    *dest = *src;                      /* copy everything except cc-list */
    if (src->cc_next)
        dest->cc_next = src->cc_next - (dest-src);

    /* Ensure the original cell doesn't have a cc list. */
    src->cc_next = 0;

#ifdef TERM_CC_DIAGS
    cc_check(line);
#endif
}

#ifndef NO_SCROLLBACK_COMPRESSION

/*
 * Compress and decompress a termline into an RLE-based format for
 * storing in scrollback. (Since scrollback almost never needs to
 * be modified and exists in huge quantities, this is a sensible
 * tradeoff, particularly since it allows us to continue adding
 * features to the main termchar structure without proportionally
 * bloating the terminal emulator's memory footprint unless those
 * features are in constant use.)
 */
static void makerle(strbuf *b, termline *ldata,
                    void (*makeliteral)(strbuf *b, termchar *c,
                                        unsigned long *state))
{
    int hdrpos, hdrsize, n, prevlen, prevpos, thislen, thispos;
    bool prev2;
    termchar *c = ldata->chars;
    unsigned long state = 0, oldstate;

    n = ldata->cols;

    hdrpos = b->len;
    hdrsize = 0;
    put_byte(b, 0);
    prevlen = prevpos = 0;
    prev2 = false;

    while (n-- > 0) {
        thispos = b->len;
        makeliteral(b, c++, &state);
        thislen = b->len - thispos;
        if (thislen == prevlen &&
            !memcmp(b->u + prevpos, b->u + thispos, thislen)) {
            /*
             * This literal precisely matches the previous one.
             * Turn it into a run if it's worthwhile.
             *
             * With one-byte literals, it costs us two bytes to
             * encode a run, plus another byte to write the header
             * to resume normal output; so a three-element run is
             * neutral, and anything beyond that is unconditionally
             * worthwhile. With two-byte literals or more, even a
             * 2-run is a win.
             */
            if (thislen > 1 || prev2) {
                int runpos, runlen;

                /*
                 * It's worth encoding a run. Start at prevpos,
                 * unless hdrsize==0 in which case we can back up
                 * another one and start by overwriting hdrpos.
                 */

                hdrsize--;             /* remove the literal at prevpos */
                if (prev2) {
                    assert(hdrsize > 0);
                    hdrsize--;
                    prevpos -= prevlen;/* and possibly another one */
                }

                if (hdrsize == 0) {
                    assert(prevpos == hdrpos + 1);
                    runpos = hdrpos;
                    strbuf_shrink_to(b, prevpos+prevlen);
                } else {
                    memmove(b->u + prevpos+1, b->u + prevpos, prevlen);
                    runpos = prevpos;
                    strbuf_shrink_to(b, prevpos+prevlen+1);
                    /*
                     * Terminate the previous run of ordinary
                     * literals.
                     */
                    assert(hdrsize >= 1 && hdrsize <= 128);
                    b->u[hdrpos] = hdrsize - 1;
                }

                runlen = prev2 ? 3 : 2;

                while (n > 0 && runlen < 129) {
                    int tmppos, tmplen;
                    tmppos = b->len;
                    oldstate = state;
                    makeliteral(b, c, &state);
                    tmplen = b->len - tmppos;
                    bool match = tmplen == thislen &&
                        !memcmp(b->u + runpos+1, b->u + tmppos, tmplen);
                    strbuf_shrink_to(b, tmppos);
                    if (!match) {
                        state = oldstate;
                        break;         /* run over */
                    }
                    n--, c++, runlen++;
                }

                assert(runlen >= 2 && runlen <= 129);
                b->u[runpos] = runlen + 0x80 - 2;

                hdrpos = b->len;
                hdrsize = 0;
                put_byte(b, 0);
                /* And ensure this run doesn't interfere with the next. */
                prevlen = prevpos = 0;
                prev2 = false;

                continue;
            } else {
                /*
                 * Just flag that the previous two literals were
                 * identical, in case we find a third identical one
                 * we want to turn into a run.
                 */
                prev2 = true;
                prevlen = thislen;
                prevpos = thispos;
            }
        } else {
            prev2 = false;
            prevlen = thislen;
            prevpos = thispos;
        }

        /*
         * This character isn't (yet) part of a run. Add it to
         * hdrsize.
         */
        hdrsize++;
        if (hdrsize == 128) {
            b->u[hdrpos] = hdrsize - 1;
            hdrpos = b->len;
            hdrsize = 0;
            put_byte(b, 0);
            prevlen = prevpos = 0;
            prev2 = false;
        }
    }

    /*
     * Clean up.
     */
    if (hdrsize > 0) {
        assert(hdrsize <= 128);
        b->u[hdrpos] = hdrsize - 1;
    } else {
        strbuf_shrink_to(b, hdrpos);
    }
}
static void makeliteral_chr(strbuf *b, termchar *c, unsigned long *state)
{
    /*
     * My encoding for characters is UTF-8-like, in that it stores
     * 7-bit ASCII in one byte and uses high-bit-set bytes as
     * introducers to indicate a longer sequence. However, it's
     * unlike UTF-8 in that it doesn't need to be able to
     * resynchronise, and therefore I don't want to waste two bits
     * per byte on having recognisable continuation characters.
     * Also I don't want to rule out the possibility that I may one
     * day use values 0x80000000-0xFFFFFFFF for interesting
     * purposes, so unlike UTF-8 I need a full 32-bit range.
     * Accordingly, here is my encoding:
     *
     * 00000000-0000007F: 0xxxxxxx (but see below)
     * 00000080-00003FFF: 10xxxxxx xxxxxxxx
     * 00004000-001FFFFF: 110xxxxx xxxxxxxx xxxxxxxx
     * 00200000-0FFFFFFF: 1110xxxx xxxxxxxx xxxxxxxx xxxxxxxx
     * 10000000-FFFFFFFF: 11110ZZZ xxxxxxxx xxxxxxxx xxxxxxxx xxxxxxxx
     *
     * (`Z' is like `x' but is always going to be zero since the
     * values I'm encoding don't go above 2^32. In principle the
     * five-byte form of the encoding could extend to 2^35, and
     * there could be six-, seven-, eight- and nine-byte forms as
     * well to allow up to 64-bit values to be encoded. But that's
     * completely unnecessary for these purposes!)
     *
     * The encoding as written above would be very simple, except
     * that 7-bit ASCII can occur in several different ways in the
     * terminal data; sometimes it crops up in the D800 page
     * (CSET_ASCII) but at other times it's in the 0000 page (real
     * Unicode). Therefore, this encoding is actually _stateful_:
     * the one-byte encoding of 00-7F actually indicates `reuse the
     * upper three bytes of the last character', and to encode an
     * absolute value of 00-7F you need to use the two-byte form
     * instead.
     */
    if ((c->chr & ~0x7F) == *state) {
        put_byte(b, (unsigned char)(c->chr & 0x7F));
    } else if (c->chr < 0x4000) {
        put_byte(b, (unsigned char)(((c->chr >> 8) & 0x3F) | 0x80));
        put_byte(b, (unsigned char)(c->chr & 0xFF));
    } else if (c->chr < 0x200000) {
        put_byte(b, (unsigned char)(((c->chr >> 16) & 0x1F) | 0xC0));
        put_uint16(b, c->chr & 0xFFFF);
    } else if (c->chr < 0x10000000) {
        put_byte(b, (unsigned char)(((c->chr >> 24) & 0x0F) | 0xE0));
        put_byte(b, (unsigned char)((c->chr >> 16) & 0xFF));
        put_uint16(b, c->chr & 0xFFFF);
    } else {
        put_byte(b, 0xF0);
        put_uint32(b, c->chr);
    }
    *state = c->chr & ~0xFF;
}
static void makeliteral_attr(strbuf *b, termchar *c, unsigned long *state)
{
    /*
     * My encoding for attributes is 16-bit-granular and assumes
     * that the top bit of the word is never required. I either
     * store a two-byte value with the top bit clear (indicating
     * just that value), or a four-byte value with the top bit set
     * (indicating the same value with its top bit clear).
     *
     * However, first I permute the bits of the attribute value, so
     * that the eight bits of colour (four in each of fg and bg)
     * which are never non-zero unless xterm 256-colour mode is in
     * use are placed higher up the word than everything else. This
     * ensures that attribute values remain 16-bit _unless_ the
     * user uses extended colour.
     */
    unsigned attr, colourbits;

    attr = c->attr;

    assert(ATTR_BGSHIFT > ATTR_FGSHIFT);

    colourbits = (attr >> (ATTR_BGSHIFT + 4)) & 0xF;
    colourbits <<= 4;
    colourbits |= (attr >> (ATTR_FGSHIFT + 4)) & 0xF;

    attr = (((attr >> (ATTR_BGSHIFT + 8)) << (ATTR_BGSHIFT + 4)) |
            (attr & ((1 << (ATTR_BGSHIFT + 4))-1)));
    attr = (((attr >> (ATTR_FGSHIFT + 8)) << (ATTR_FGSHIFT + 4)) |
            (attr & ((1 << (ATTR_FGSHIFT + 4))-1)));

    attr |= (colourbits << (32-9));

    if (attr < 0x8000) {
        put_byte(b, (unsigned char)((attr >> 8) & 0xFF));
        put_byte(b, (unsigned char)(attr & 0xFF));
    } else {
        put_byte(b, (unsigned char)(((attr >> 24) & 0x7F) | 0x80));
        put_byte(b, (unsigned char)((attr >> 16) & 0xFF));
        put_byte(b, (unsigned char)((attr >> 8) & 0xFF));
        put_byte(b, (unsigned char)(attr & 0xFF));
    }
}
static void makeliteral_truecolour(strbuf *b, termchar *c, unsigned long *state)
{
    /*
     * Put the used parts of the colour info into the buffer.
     */
    /* KiTTY: bit 4 = an underline style or colour follows (4 bytes); a
     * plain underline - the zero ulattr - costs nothing */
    bool ul = !ulattr_equal(c->truecolour.ul, ulattr_none);
    put_byte(b, ((c->truecolour.fg.enabled ? 1 : 0) |
                 (c->truecolour.bg.enabled ? 2 : 0) |
                 (ul ? 4 : 0)));
    if (c->truecolour.fg.enabled) {
        put_byte(b, c->truecolour.fg.r);
        put_byte(b, c->truecolour.fg.g);
        put_byte(b, c->truecolour.fg.b);
    }
    if (c->truecolour.bg.enabled) {
        put_byte(b, c->truecolour.bg.r);
        put_byte(b, c->truecolour.bg.g);
        put_byte(b, c->truecolour.bg.b);
    }
    if (ul) {
        put_byte(b, c->truecolour.ul.mode);
        put_byte(b, c->truecolour.ul.r);
        put_byte(b, c->truecolour.ul.g);
        put_byte(b, c->truecolour.ul.b);
    }
}
#ifdef MOD_PERSO
/* KiTTY OSC 8: the cell's link handle - one zero byte for the usual no link,
 * else a marker and the handle; a link covers a run, which makerle folds. */
static void makeliteral_link(strbuf *b, termchar *c, unsigned long *state)
{
    if (!c->link) {
        put_byte(b, 0);
    } else {
        put_byte(b, 1);
        put_uint32(b, c->link);
    }
}
#endif
static void makeliteral_cc(strbuf *b, termchar *c, unsigned long *state)
{
    /*
     * For combining characters, I just encode a bunch of ordinary
     * chars using makeliteral_chr, and terminate with a \0
     * character (which I know won't come up as a combining char
     * itself).
     *
     * I don't use the stateful encoding in makeliteral_chr.
     */
    unsigned long zstate;
    termchar z;

    while (c->cc_next) {
        c += c->cc_next;

        assert(c->chr != 0);

        zstate = 0;
        makeliteral_chr(b, c, &zstate);
    }

    z.chr = 0;
    zstate = 0;
    makeliteral_chr(b, &z, &zstate);
}

typedef struct compressed_scrollback_line {
    size_t len;
    /* compressed data follows after this */
} compressed_scrollback_line;

#ifdef MOD_PERSO
/*
 * KiTTY: a scrollback entry that is not compressed yet - the scrolled-off
 * line itself behind a header whose length is SB_RAW_TAG. See
 * term_sb_compact() for when it is compressed; decompressline_no_free(),
 * decompressline_and_free() and free_compressed_line() take either kind, so
 * nothing that reads the scrollback needs to know.
 */
#define KITTY_SB_DEFER
#define SB_RAW_TAG ((size_t)-1)
typedef struct sb_raw_line {
    compressed_scrollback_line hdr;
    termline *line;
} sb_raw_line;
static inline bool sb_is_raw(compressed_scrollback_line *c)
{
    return c->len == SB_RAW_TAG;
}
#endif

static termline *decompressline_no_free(compressed_scrollback_line *line);

static compressed_scrollback_line *compressline_no_free(termline *ldata)
{
    strbuf *b = strbuf_new();

    /* Leave space for the header structure */
    strbuf_append(b, sizeof(compressed_scrollback_line));

    /*
     * First, store the column count, 7 bits at a time, least
     * significant `digit' first, with the high bit set on all but
     * the last.
     */
    {
        int n = ldata->cols;
        while (n >= 128) {
            put_byte(b, (unsigned char)((n & 0x7F) | 0x80));
            n >>= 7;
        }
        put_byte(b, (unsigned char)(n));
    }

    /*
     * Next store the lattrs; same principle. We add one extra bit to
     * this to indicate the trust state of the line.
     */
    {
        int n = ldata->lattr | (ldata->trusted ? 0x10000 : 0);
        while (n >= 128) {
            put_byte(b, (unsigned char)((n & 0x7F) | 0x80));
            n >>= 7;
        }
        put_byte(b, (unsigned char)(n));
    }

    /*
     * Now we store a sequence of separate run-length encoded
     * fragments, each containing exactly as many symbols as there
     * are columns in the ldata.
     *
     * All of these have a common basic format:
     *
     *  - a byte 00-7F indicates that X+1 literals follow it
     *  - a byte 80-FF indicates that a single literal follows it
     *    and expects to be repeated (X-0x80)+2 times.
     *
     * The format of the `literals' varies between the fragments.
     */
    makerle(b, ldata, makeliteral_chr);
    makerle(b, ldata, makeliteral_attr);
    makerle(b, ldata, makeliteral_truecolour);
#ifdef MOD_PERSO
    makerle(b, ldata, makeliteral_link);
#endif
    makerle(b, ldata, makeliteral_cc);

    size_t linelen = b->len - sizeof(compressed_scrollback_line);
    compressed_scrollback_line *line =
        (compressed_scrollback_line *)strbuf_to_str(b);
    line->len = linelen;

    /*
     * Diagnostics: ensure that the compressed data really does
     * decompress to the right thing.
     *
     * This is a bit performance-heavy for production code.
     */
#ifdef TERM_CC_DIAGS
#ifndef CHECK_SB_COMPRESSION
    {
        termline *dcl;
        int i;

#ifdef DIAGNOSTIC_SB_COMPRESSION
        for (i = 0; i < b->len; i++) {
            printf(" %02x ", b->data[i]);
        }
        printf("\n");
#endif

        dcl = decompressline_no_free(line);
        assert(ldata->cols == dcl->cols);
        assert(ldata->lattr == dcl->lattr);
        for (i = 0; i < ldata->cols; i++)
            assert(termchars_equal(&ldata->chars[i], &dcl->chars[i]));

#ifdef DIAGNOSTIC_SB_COMPRESSION
        printf("%d cols (%d bytes) -> %d bytes (factor of %g)\n",
               ldata->cols, 4 * ldata->cols, dused,
               (double)dused / (4 * ldata->cols));
#endif

        freetermline(dcl);
    }
#endif
#endif /* TERM_CC_DIAGS */

    return line;
}

static compressed_scrollback_line *compressline_and_free(termline *ldata)
{
    compressed_scrollback_line *cline = compressline_no_free(ldata);
    freetermline(ldata);
    return cline;
}

static void readrle(BinarySource *bs, termline *ldata,
                    void (*readliteral)(BinarySource *bs, termchar *c,
                                        termline *ldata, unsigned long *state))
{
    int n = 0;
    unsigned long state = 0;

    while (n < ldata->cols) {
        int hdr = get_byte(bs);

        if (hdr >= 0x80) {
            /* A run. */

            size_t pos = bs->pos, count = hdr + 2 - 0x80;
            while (count--) {
                assert(n < ldata->cols);
                bs->pos = pos;
                readliteral(bs, ldata->chars + n, ldata, &state);
                n++;
            }
        } else {
            /* Just a sequence of consecutive literals. */

            int count = hdr + 1;
            while (count--) {
                assert(n < ldata->cols);
                readliteral(bs, ldata->chars + n, ldata, &state);
                n++;
            }
        }
    }

    assert(n == ldata->cols);
}
static void readliteral_chr(BinarySource *bs, termchar *c, termline *ldata,
                            unsigned long *state)
{
    int byte;

    /*
     * 00000000-0000007F: 0xxxxxxx
     * 00000080-00003FFF: 10xxxxxx xxxxxxxx
     * 00004000-001FFFFF: 110xxxxx xxxxxxxx xxxxxxxx
     * 00200000-0FFFFFFF: 1110xxxx xxxxxxxx xxxxxxxx xxxxxxxx
     * 10000000-FFFFFFFF: 11110ZZZ xxxxxxxx xxxxxxxx xxxxxxxx xxxxxxxx
     */

    byte = get_byte(bs);
    if (byte < 0x80) {
        c->chr = byte | *state;
    } else if (byte < 0xC0) {
        c->chr = (byte &~ 0xC0) << 8;
        c->chr |= get_byte(bs);
    } else if (byte < 0xE0) {
        c->chr = (byte &~ 0xE0) << 16;
        c->chr |= get_uint16(bs);
    } else if (byte < 0xF0) {
        c->chr = (byte &~ 0xF0) << 24;
        c->chr |= get_byte(bs) << 16;
        c->chr |= get_uint16(bs);
    } else {
        assert(byte == 0xF0);
        c->chr = get_uint32(bs);
    }
    *state = c->chr & ~0xFF;
}
static void readliteral_attr(BinarySource *bs, termchar *c, termline *ldata,
                             unsigned long *state)
{
    unsigned val, attr, colourbits;

    val = get_uint16(bs);

    if (val >= 0x8000) {
        val &= ~0x8000;
        val <<= 16;
        val |= get_uint16(bs);
    }

    colourbits = (val >> (32-9)) & 0xFF;
    attr = (val & ((1<<(32-9))-1));

    attr = (((attr >> (ATTR_FGSHIFT + 4)) << (ATTR_FGSHIFT + 8)) |
            (attr & ((1 << (ATTR_FGSHIFT + 4))-1)));
    attr = (((attr >> (ATTR_BGSHIFT + 4)) << (ATTR_BGSHIFT + 8)) |
            (attr & ((1 << (ATTR_BGSHIFT + 4))-1)));

    attr |= (colourbits >> 4) << (ATTR_BGSHIFT + 4);
    attr |= (colourbits & 0xF) << (ATTR_FGSHIFT + 4);

    c->attr = attr;
}
static void readliteral_truecolour(
    BinarySource *bs, termchar *c, termline *ldata, unsigned long *state)
{
    int flags = get_byte(bs);

    if (flags & 1) {
        c->truecolour.fg.enabled = true;
        c->truecolour.fg.r = get_byte(bs);
        c->truecolour.fg.g = get_byte(bs);
        c->truecolour.fg.b = get_byte(bs);
    } else {
        c->truecolour.fg = optionalrgb_none;
    }

    if (flags & 2) {
        c->truecolour.bg.enabled = true;
        c->truecolour.bg.r = get_byte(bs);
        c->truecolour.bg.g = get_byte(bs);
        c->truecolour.bg.b = get_byte(bs);
    } else {
        c->truecolour.bg = optionalrgb_none;
    }

    if (flags & 4) {   /* KiTTY: the underline's style and colour */
        c->truecolour.ul.mode = get_byte(bs);
        c->truecolour.ul.r = get_byte(bs);
        c->truecolour.ul.g = get_byte(bs);
        c->truecolour.ul.b = get_byte(bs);
    } else {
        c->truecolour.ul = ulattr_none;
    }
}
#ifdef MOD_PERSO
static void readliteral_link(BinarySource *bs, termchar *c, termline *ldata,
                             unsigned long *state)
{
    c->link = get_byte(bs) ? (unsigned int)get_uint32(bs) : 0;
}
#endif
static void readliteral_cc(BinarySource *bs, termchar *c, termline *ldata,
                           unsigned long *state)
{
    termchar n;
    unsigned long zstate;
    int x = c - ldata->chars;

    c->cc_next = 0;

    while (1) {
        zstate = 0;
        readliteral_chr(bs, &n, ldata, &zstate);
        if (!n.chr)
            break;
        add_cc(ldata, x, n.chr);
    }
}

static termline *decompressline_no_free(compressed_scrollback_line *line)
{
    int ncols, byte, shift;
    BinarySource bs[1];
    termline *ldata;

#ifdef KITTY_SB_DEFER
    /* the stored line itself, not temporary, so releasing it frees nothing -
     * as in the NO_SCROLLBACK_COMPRESSION variant below */
    if (sb_is_raw(line))
        return ((sb_raw_line *)line)->line;
#endif

    BinarySource_BARE_INIT(bs, line+1, line->len);

    /*
     * First read in the column count.
     */
    ncols = shift = 0;
    do {
        byte = get_byte(bs);
        ncols |= (byte & 0x7F) << shift;
        shift += 7;
    } while (byte & 0x80);

    /*
     * Now create the output termline.
     */
    ldata = snew(termline);
    ldata->chars = snewn(ncols, termchar);
    ldata->cols = ldata->size = ncols;
    ldata->temporary = true;
    ldata->cc_free = 0;

    /*
     * We must set all the cc pointers in ldata->chars to 0 right
     * now, so that cc diagnostics that verify the integrity of the
     * whole line will make sense while we're in the middle of
     * building it up.
     */
    {
        int i;
        for (i = 0; i < ldata->cols; i++)
            ldata->chars[i].cc_next = 0;
    }

    /*
     * Now read in the lattr.
     */
    int lattr = shift = 0;
    do {
        byte = get_byte(bs);
        lattr |= (byte & 0x7F) << shift;
        shift += 7;
    } while (byte & 0x80);
    ldata->lattr = lattr & 0xFFFF;
    ldata->trusted = (lattr & 0x10000) != 0;

    /*
     * Now we read in each of the RLE streams in turn.
     */
    readrle(bs, ldata, readliteral_chr);
    readrle(bs, ldata, readliteral_attr);
    readrle(bs, ldata, readliteral_truecolour);
#ifdef MOD_PERSO
    readrle(bs, ldata, readliteral_link);
#else
    {
        int i;
        for (i = 0; i < ldata->cols; i++)
            ldata->chars[i].link = 0;
    }
#endif
    readrle(bs, ldata, readliteral_cc);

    /* And we always expect that we ended up exactly at the end of the
     * compressed data. */
    assert(!get_err(bs));
    assert(get_avail(bs) == 0);

    return ldata;
}

static inline void free_compressed_line(compressed_scrollback_line *cline)
{
#ifdef KITTY_SB_DEFER
    if (sb_is_raw(cline))
        freetermline(((sb_raw_line *)cline)->line);
#endif
    sfree(cline);
}

static termline *decompressline_and_free(compressed_scrollback_line *cline)
{
#ifdef KITTY_SB_DEFER
    if (sb_is_raw(cline)) {
        termline *ldata = ((sb_raw_line *)cline)->line;
        sfree(cline);
        return ldata;
    }
#endif
    termline *ldata = decompressline_no_free(cline);
    free_compressed_line(cline);
    return ldata;
}

#else /* NO_SCROLLBACK_COMPRESSION */

static termline *duptermline(termline *oldline)
{
    termline *newline = snew(termline);
    *newline = *oldline;               /* copy the POD structure fields */
    newline->chars = snewn(newline->size, termchar);
    for (int j = 0; j < newline->size; j++)
        newline->chars[j] = oldline->chars[j];
    return newline;
}

typedef termline compressed_scrollback_line;

static inline compressed_scrollback_line *compressline_and_free(
    termline *ldata)
{
    return ldata;
}

static inline compressed_scrollback_line *compressline_no_free(termline *ldata)
{
    return duptermline(ldata);
}

static inline termline *decompressline_no_free(
    compressed_scrollback_line *line)
{
    /* This will return a line without the 'temporary' flag, which
     * means that unlineptr() is already set up to avoid freeing it */
    return line;
}

static inline termline *decompressline_and_free(
    compressed_scrollback_line *line)
{
    /* Same as decompressline_no_free, because the caller will free
     * our returned termline, and that does all the freeing necessary */
    return line;
}

static inline void free_compressed_line(compressed_scrollback_line *line)
{
    freetermline(line);
}

#endif /* NO_SCROLLBACK_COMPRESSION */

#ifdef MOD_PERSO
/*
 * KiTTY: a scrollback line's lattr, read without decompressing the line -
 * the prompt marks (OSC 133) are looked for across the whole scrollback. The
 * compressed form starts with the column count and then the lattr, each a
 * 7-bit varint (compressline_no_free).
 */
static unsigned sb_peek_lattr(compressed_scrollback_line *c)
{
#ifndef NO_SCROLLBACK_COMPRESSION
    const unsigned char *p = (const unsigned char *)(c + 1);
    size_t i = 0, n;
    unsigned v = 0;
    int shift = 0;

#ifdef KITTY_SB_DEFER
    if (sb_is_raw(c))
        return ((sb_raw_line *)c)->line->lattr;
#endif
    n = c->len;
    while (i < n && (p[i] & 0x80))
        i++;                           /* the column count */
    i++;
    while (i < n && shift < 28) {
        v |= (unsigned)(p[i] & 0x7F) << shift;
        shift += 7;
        if (!(p[i++] & 0x80))
            break;
    }
    return v & 0xFFFF;
#else
    return c->lattr;
#endif
}

/* Sets (on) or clears lattr bits on scrollback entry idx: a compressed line
 * is decompressed, changed and compressed again in its place. */
static void sb_set_lattr_bits(Terminal *term, int idx, unsigned bits, bool on)
{
    compressed_scrollback_line *c = index234(term->scrollback, idx);
    termline *line;

    if (!c)
        return;
#if !defined NO_SCROLLBACK_COMPRESSION && defined KITTY_SB_DEFER
    if (sb_is_raw(c)) {
        line = ((sb_raw_line *)c)->line;
        line->lattr = on ? (line->lattr | bits) : (line->lattr & ~bits);
        return;
    }
#endif
#ifndef NO_SCROLLBACK_COMPRESSION
    line = decompressline_no_free(c);
    line->lattr = on ? (line->lattr | bits) : (line->lattr & ~bits);
    delpos234(term->scrollback, idx);
    addpos234(term->scrollback, compressline_no_free(line), idx);
    freetermline(line);
    sfree(c);
#else
    c->lattr = on ? (c->lattr | bits) : (c->lattr & ~bits);
#endif
}
#endif

/*
 * Resize a line to make it `cols' columns wide.
 */
static void resizeline(Terminal *term, termline *line, int cols)
{
    int i, oldcols;

    if (line->cols != cols) {

        oldcols = line->cols;

        /*
         * This line is the wrong length, which probably means it
         * hasn't been accessed since a resize. Resize it now.
         *
         * First, go through all the characters that will be thrown
         * out in the resize (if we're shrinking the line) and
         * return their cc lists to the cc free list.
         */
        for (i = cols; i < oldcols; i++)
            clear_cc(line, i);

        /*
         * If we're shrinking the line, we now bodily move the
         * entire cc section from where it started to where it now
         * needs to be. (We have to do this before the resize, so
         * that the data we're copying is still there. However, if
         * we're expanding, we have to wait until _after_ the
         * resize so that the space we're copying into is there.)
         */
        if (cols < oldcols)
            memmove(line->chars + cols, line->chars + oldcols,
                    (line->size - line->cols) * TSIZE);

        /*
         * Now do the actual resize, leaving the _same_ amount of
         * cc space as there was to begin with.
         */
        line->size += cols - oldcols;
        line->chars = sresize(line->chars, line->size, TTYPE);
        line->cols = cols;

        /*
         * If we're expanding the line, _now_ we move the cc
         * section.
         */
        if (cols > oldcols)
            memmove(line->chars + cols, line->chars + oldcols,
                    (line->size - line->cols) * TSIZE);

        /*
         * Go through what's left of the original line, and adjust
         * the first cc_next pointer in each list. (All the
         * subsequent ones are still valid because they are
         * relative offsets within the cc block.) Also do the same
         * to the head of the cc_free list.
         */
        for (i = 0; i < oldcols && i < cols; i++)
            if (line->chars[i].cc_next)
                line->chars[i].cc_next += cols - oldcols;
        if (line->cc_free)
            line->cc_free += cols - oldcols;

        /*
         * And finally fill in the new space with erase chars. (We
         * don't have to worry about cc lists here, because we
         * _know_ the erase char doesn't have one.)
         */
        for (i = oldcols; i < cols; i++)
            line->chars[i] = term->basic_erase_char;

#ifdef TERM_CC_DIAGS
        cc_check(line);
#endif
    }
}

/*
 * Get the number of lines in the scrollback.
 */
static int sblines(Terminal *term)
{
    int sblines = count234(term->scrollback);
    if (term->erase_to_scrollback &&
        term->alt_which && term->alt_screen) {
        sblines += term->alt_sblines;
    }
    return sblines;
}

static void null_line_error(Terminal *term, int y, int lineno,
                            tree234 *whichtree, int treeindex,
                            const char *varname)
{
    modalfatalbox("%s==NULL in terminal.c\n"
                  "lineno=%d y=%d w=%d h=%d\n"
                  "count(scrollback=%p)=%d\n"
                  "count(screen=%p)=%d\n"
                  "count(alt=%p)=%d alt_sblines=%d\n"
                  "whichtree=%p treeindex=%d\n"
                  "commitid=%s\n\n"
                  "Please contact <putty@projects.tartarus.org> "
                  "and pass on the above information.",
                  varname, lineno, y, term->cols, term->rows,
                  term->scrollback, count234(term->scrollback),
                  term->screen, count234(term->screen),
                  term->alt_screen, count234(term->alt_screen),
                  term->alt_sblines, whichtree, treeindex, commitid);
}

static inline int checkscr(int y, int lineno)
{
    if (y < 0)
        modalfatalbox("screen line %d < 0 in terminal.c:%d", y, lineno);
    return y;
}

#ifdef MOD_PERSO
/*
 * KiTTY: redraw what changed.
 *
 * do_paint walked every cell of every row on every update - output, a
 * cursor-blink tick, anything - comparing it with what it drew last. It now
 * walks only the rows marked here and skips the rest.
 *
 * The marks:
 *  - every screen line the terminal fetches through lineptr while it is NOT
 *    painting (kd_quiet == 0): the one door all writers go through, so no
 *    write site can be missed. A reader marks too, which costs a walk only;
 *  - scroll(): the marks move with the rows (kitty_kd_scroll) and the rows
 *    that come in are marked. When the frame then does not move the pixels
 *    (kitty_shift_apply), every row is walked;
 *  - every row: a resize, a reset, the other screen, term_invalidate, a
 *    reconfiguration, and whatever else a frame depends on changing since
 *    the last paint (kitty_kd_frame: the view scrolled back, the selection,
 *    reverse video and the visual bell, focus, text blink, IME text);
 *  - the cursor's row and the row it was drawn on, always. A cursor that
 *    stayed in its cell marks that cell only (kitty_kd_cols): a blink or
 *    an Ease step then walks one cell, not the row;
 *  - term_paint (WM_PAINT): the rows of its rectangle.
 * The plain-text writer (term_text_run) knows the columns it wrote and marks
 * only those (kitty_kd_cols); do_paint then walks from the start of the run
 * the last frame drew there to its end.
 */
static void kitty_kd_size(Terminal *term)
{
    int n = term->rows > 0 ? term->rows : 0;
    if (term->kd_rows != n) {
        sfree(term->kd_full);
        sfree(term->kd_blink);
        sfree(term->kd_x0);
        sfree(term->kd_x1);
        term->kd_full = n ? snewn(n, unsigned char) : NULL;
        term->kd_blink = n ? snewn(n, unsigned char) : NULL;
        term->kd_x0 = n ? snewn(n, int) : NULL;
        term->kd_x1 = n ? snewn(n, int) : NULL;
        if (n) {
            memset(term->kd_full, 0, n);
            memset(term->kd_blink, 0, n);
            memset(term->kd_x0, 0, n * sizeof(int));
            memset(term->kd_x1, 0, n * sizeof(int));
        }
        term->kd_rows = n;
    }
    term->kd_all = true;
}

static inline void kitty_kd_row(Terminal *term, int y)
{
    if (y >= 0 && y < term->kd_rows)
        term->kd_full[y] = 1;
}

/* Columns x0 .. x1-1 of row y written by the plain-text writer; a row
 * already marked whole stays whole. */
static void kitty_kd_cols(Terminal *term, int y, int x0, int x1)
{
    if (y < 0 || y >= term->kd_rows || term->kd_full[y] || x1 <= x0)
        return;
    if (term->kd_x1[y] > term->kd_x0[y]) {
        if (x0 < term->kd_x0[y]) term->kd_x0[y] = x0;
        if (x1 > term->kd_x1[y]) term->kd_x1[y] = x1;
    } else {
        term->kd_x0[y] = x0;
        term->kd_x1[y] = x1;
    }
}

/* scroll(): rows top..bot moved by n (positive = up). The marks move with
 * them, as do_paint's shift moves their pixels and disptext. */
static void kitty_kd_scroll(Terminal *term, int top, int bot, int n)
{
    int band = bot - top + 1, i;
    if (!n || top < 0 || bot >= term->kd_rows || band < 1)
        return;
    /* the cursor the last frame drew moves with the pixels too, or out */
    if (term->kd_cursy >= top && term->kd_cursy <= bot) {
        term->kd_cursy -= n;
        if (term->kd_cursy < top || term->kd_cursy > bot)
            term->kd_cursy = -1;
    }
    if (n >= band || -n >= band) {
        for (i = top; i <= bot; i++)
            kitty_kd_row(term, i);
        return;
    }
    if (n > 0) {
        memmove(term->kd_full + top, term->kd_full + top + n, band - n);
        memmove(term->kd_blink + top, term->kd_blink + top + n, band - n);
        memmove(term->kd_x0 + top, term->kd_x0 + top + n,
                (band - n) * sizeof(int));
        memmove(term->kd_x1 + top, term->kd_x1 + top + n,
                (band - n) * sizeof(int));
        for (i = bot - n + 1; i <= bot; i++)
            kitty_kd_row(term, i);
    } else {
        n = -n;
        memmove(term->kd_full + top + n, term->kd_full + top, band - n);
        memmove(term->kd_blink + top + n, term->kd_blink + top, band - n);
        memmove(term->kd_x0 + top + n, term->kd_x0 + top,
                (band - n) * sizeof(int));
        memmove(term->kd_x1 + top + n, term->kd_x1 + top,
                (band - n) * sizeof(int));
        for (i = top; i < top + n; i++)
            kitty_kd_row(term, i);
    }
}

/* do_paint, before the rows: what else the frame depends on, against the
 * last paint. Any of it changed = every row; the cursor's rows always. */
static void kitty_kd_frame(Terminal *term, int curs_y, int curs_x)
{
    bool rv = !term->rvideo ^ !term->in_vbell;
    bool preedit = term->preedit_termline != NULL;
    if (term->kd_rows != term->rows)
        kitty_kd_size(term);
    if (!term->kd_valid || term->disptop != 0 ||
        term->kd_disptop != term->disptop ||
        term->kd_selstate != (int)term->selstate ||
        term->kd_seltype != (int)term->seltype ||
        !poseq(term->kd_selstart, term->selstart) ||
        !poseq(term->kd_selend, term->selend) ||
        term->kd_rv != rv || term->kd_focus != term->has_focus ||
        preedit || term->kd_preedit != preedit)
        term->kd_all = true;
    /* plain text blinking: the switch redraws the rows that show blinking
     * text, not the whole screen */
    if (term->kd_tblinker != term->tblinker && !term->kd_all) {
        int y;
        if (!term->kd_blink)
            term->kd_all = true;
        else
            for (y = 0; y < term->kd_rows; y++)
                if (term->kd_blink[y])
                    kitty_kd_row(term, y);
    }
    term->kd_disptop = term->disptop;
    term->kd_selstate = (int)term->selstate;
    term->kd_seltype = (int)term->seltype;
    term->kd_selstart = term->selstart;
    term->kd_selend = term->selend;
    term->kd_rv = rv;
    term->kd_tblinker = term->tblinker;
    term->kd_focus = term->has_focus;
    term->kd_preedit = preedit;
    /* Ease blinking: a new text level redraws the rows that show blinking
     * text, not the whole screen */
    if (term->tfade != term->tfade_drawn && !term->kd_all && term->kd_blink) {
        int y;
        for (y = 0; y < term->kd_rows; y++)
            if (term->kd_blink[y])
                kitty_kd_row(term, y);
    }
    /* the cursor where it stayed: its cell (two for a wide character) */
    if (curs_y == term->kd_cursy && curs_x == term->kd_cursx && curs_x >= 0) {
        kitty_kd_cols(term, curs_y, curs_x, curs_x + 2);
    } else {
        kitty_kd_row(term, curs_y);
        kitty_kd_row(term, term->kd_cursy);
    }
    term->kd_cursy = curs_y;
    term->kd_cursx = curs_x;
    term->kd_valid = true;
}

/* do_paint, per row: walk it? x0 .. x1-1 are the columns (all of them for a
 * row marked whole). The marks of a row that is walked are spent. */
static bool kitty_kd_due(Terminal *term, int y, int *x0, int *x1)
{
    *x0 = 0;
    *x1 = term->cols;
    if (term->kd_all || y >= term->kd_rows)
        return true;
    if (term->kd_full[y]) {
        term->kd_full[y] = 0;
        term->kd_x0[y] = term->kd_x1[y] = 0;
        return true;
    }
    if (term->kd_x1[y] > term->kd_x0[y]) {
        *x0 = term->kd_x0[y];
        *x1 = term->kd_x1[y] < term->cols ? term->kd_x1[y] : term->cols;
        term->kd_x0[y] = term->kd_x1[y] = 0;
        return true;
    }
    return false;
}

/* After do_paint's rows: every mark is spent. */
static void kitty_kd_spent(Terminal *term)
{
    if (term->kd_all && term->kd_rows) {
        memset(term->kd_full, 0, term->kd_rows);
        memset(term->kd_x0, 0, term->kd_rows * sizeof(int));
        memset(term->kd_x1, 0, term->kd_rows * sizeof(int));
    }
    term->kd_all = false;
}
#endif

/*
 * Retrieve a line of the screen or of the scrollback, according to
 * whether the y coordinate is non-negative or negative
 * (respectively).
 */
static termline *lineptr(Terminal *term, int y, int lineno)
{
    termline *line;
    tree234 *whichtree;
    int treeindex;

    if (y >= 0) {
        whichtree = term->screen;
        treeindex = y;
    } else {
        int altlines = 0;

        if (term->erase_to_scrollback &&
            term->alt_which && term->alt_screen) {
            altlines = term->alt_sblines;
        }
        if (y < -altlines) {
            whichtree = term->scrollback;
            treeindex = y + altlines + count234(term->scrollback);
        } else {
            whichtree = term->alt_screen;
            treeindex = y + term->alt_sblines;
            /* treeindex = y + count234(term->alt_screen); */
        }
    }
    if (whichtree == term->scrollback) {
        compressed_scrollback_line *cline = index234(whichtree, treeindex);
        if (!cline)
            null_line_error(term, y, lineno, whichtree, treeindex, "cline");
        line = decompressline_no_free(cline);
    } else {
        line = index234(whichtree, treeindex);
    }

    /* We assume that we don't screw up and retrieve something out of range. */
    if (line == NULL)
        null_line_error(term, y, lineno, whichtree, treeindex, "line");
    assert(line != NULL);

    /*
     * Here we resize lines to _at least_ the right length, but we
     * don't truncate them. Truncation is done as a side effect of
     * modifying the line.
     *
     * The point of this policy is to try to arrange that resizing the
     * terminal window repeatedly - e.g. successive steps in an X11
     * opaque window-resize drag, or resizing as a side effect of
     * retiling by tiling WMs such as xmonad - does not throw away
     * data gratuitously. Specifically, we want a sequence of resize
     * operations with no terminal output between them to have the
     * same effect as a single resize to the ultimate terminal size,
     * and also (for the case in which xmonad narrows a window that's
     * scrolling things) we want scrolling up new text at the bottom
     * of a narrowed window to avoid truncating lines further up when
     * the window is re-widened.
     */
    if (term->cols > line->cols)
        resizeline(term, line, term->cols);

#ifdef MOD_PERSO
    /* KiTTY redraw what changed: a screen line fetched outside do_paint may
     * be written - its row is walked at the next paint (kitty_kd_*) */
    if (y >= 0 && !term->kd_quiet)
        kitty_kd_row(term, y);
#endif
    return line;
}

/*
 * Macro wrappers for lineptr. The distinction between lineptr and
 * scrlineptr is that lineptr can retrieve any line, from the screen
 * _or_ from scrollback, and in return, you have to call unlineptr
 * when you're done with it, in case it was a dynamically allocated
 * line decompressed from scrollback that needs freeing. But
 * scrlineptr will only retrieve lines from the active screen (and
 * enforces this by an assertion), which means it's always just
 * returning a pointer to an existing unpacked termline, and you don't
 * have to call unlineptr afterwards. So drawing code (which might
 * need the scrollback) will have to call lineptr/unlineptr, but
 * update code during term_out can call scrlineptr.
 *
 * The 'assertion' in scrlineptr is done using a helper function that
 * returns the input column number, which allows this macro to avoid
 * double-evaluating its argument.
 */
#define lineptr(x) (lineptr)(term,x,__LINE__)
#ifdef MOD_PERSO
/* KiTTY: lineptr for terminal/kitty_search.c (kitty_term_int.h); release
 * with term_release_line. */
termline *kitty_term_lineptr(Terminal *term, int y)
{
    return lineptr(y);
}
#endif
#define scrlineptr(x) (lineptr)(term,checkscr(x,__LINE__),__LINE__)
#define unlineptr(line) term_release_line(line)

/* Wrapper for external use (e.g. tests), without the __LINE__ parameter */
#ifdef MOD_PERSO
/* KiTTY: the front end only reads (the URL scan, every paint): no marks */
termline *term_get_line(Terminal *term, int y)
{
    termline *l;
    term->kd_quiet++;
    l = lineptr(y);
    term->kd_quiet--;
    return l;
}
#else
termline *term_get_line(Terminal *term, int y) { return lineptr(y); }
#endif

/*
 * Coerce a termline to the terminal's current width. Unlike the
 * optional resize in lineptr() above, this is potentially destructive
 * of text, since it can shrink as well as grow the line.
 *
 * We call this whenever a termline is actually going to be modified.
 * Helpfully, putting a single call to this function in check_boundary
 * deals with _nearly_ all such cases, leaving only a few things like
 * bulk erase and ESC#8 to handle separately.
 */
static void check_line_size(Terminal *term, termline *line)
{
    if (term->cols != line->cols)      /* trivial optimisation */
        resizeline(term, line, term->cols);
}

static void term_schedule_tblink(Terminal *term);
static void term_schedule_cblink(Terminal *term);
#ifdef MOD_PERSO
static bool term_fade_step(Terminal *term);
static void term_schedule_fade(Terminal *term);
#endif
static void term_update_callback(void *ctx);
#ifdef KITTY_SB_DEFER
static void term_sb_compact(Terminal *term, bool all);
#endif

static void term_timer(void *ctx, unsigned long now)
{
    Terminal *term = (Terminal *)ctx;

    if (term->tblink_pending && now == term->next_tblink) {
        term->tblinker = !term->tblinker;
        term->tblink_pending = false;
        term_schedule_tblink(term);
        term->window_update_pending = true;
    }

    if (term->cblink_pending && now == term->next_cblink
#ifdef MOD_PERSO
        && !term->cfade_run            /* KiTTY: the fade has no on/off timer */
        && !term->clayer_run           /* nor the window's cursor layer */
#endif
        ) {
        term->cblinker = !term->cblinker;
        term->cblink_pending = false;
        term_schedule_cblink(term);
        term->window_update_pending = true;
    }

#ifdef MOD_PERSO
    /* KiTTY: Ease blinking, one step of the fade */
    if (term->fade_pending && now == term->next_fade) {
        term->fade_pending = false;
        if (term_fade_step(term))
            term->window_update_pending = true;
        term_schedule_fade(term);
    }
#endif

    if (term->in_vbell && now == term->vbell_end) {
        term->in_vbell = false;
        term->window_update_pending = true;
    }

#ifdef MOD_PERSO
    /* KiTTY: the paste-events token clock. On the timer rather than only checked
     * at the next paste, so the title marker changes when the privilege does. */
    if (term->osc5522_paste_expiry_pending && now == term->osc5522_paste_expiry_tick) {
        term->osc5522_paste_expiry_pending = false;
        if (term->osc5522_paste_events)
            (void)term_osc5522_paste_tokens(term);  /* logs, refreshes the marker */
    }

    /* KiTTY: synchronized output's limit - a hold never outlasts it. */
    if (term->sync_hold && now == term->sync_end)
        term_sync_release(term);
#endif
#ifdef KITTY_SB_DEFER
    /* KiTTY: compress the scrollback that waited for quiet output. */
    if (term->sb_compact_pending && now == term->sb_compact_end) {
        term->sb_compact_pending = false;
        term_sb_compact(term, false);
    }
#endif

    if (term->window_update_cooldown &&
        now == term->window_update_cooldown_end) {
        term->window_update_cooldown = false;
    }

    if (term->window_update_pending)
        term_update_callback(term);
}

#ifdef MOD_PERSO
/* KiTTY: term_timer for the code moved out of this file, which schedules
 * it too (kitty_clipboard.c); the same function, so timing.c still merges
 * the entries. */
timer_fn_t kitty_term_timer_fn(void)
{
    return term_timer;
}
#endif

#ifdef MOD_PERSO
/*
 * KiTTY frame pacing. A window update is followed by a cooldown during
 * which further output does not trigger another; the terminal asks
 * windows/kitty_pace.c how long that cooldown is - the [KiTTY] framepace
 * setting, the power state and the display's refresh timing all live
 * there - and schedules it. The timing module fires it when asked
 * (windows/utils/gui-timing.c: a high-resolution waitable timer where
 * Windows has one), so nothing here needs to poll.
 */
static double kitty_fine_ms(void)
{
    static double per_ms = 0;
    LARGE_INTEGER c;
    if (per_ms == 0) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        per_ms = f.QuadPart / 1000.0;
    }
    QueryPerformanceCounter(&c);
    return c.QuadPart / per_ms;
}

/* The display is ready for the next frame (Direct2D): end the cooldown and
 * paint if there is anything to paint - unless the cooldown's floor (the
 * duty rule, or a framepace cap above the refresh rate) has not passed
 * yet, in which case the timer already scheduled takes it from here. */
static void term_frame_ready(void *ctx)
{
    Terminal *term = (Terminal *)ctx;
    if (!term->window_update_cooldown)
        return;
    if (!kitty_pace_signal_allowed(kitty_fine_ms()))
        return;
    term->window_update_cooldown = false;
    if (term->window_update_pending)
        term_update_callback(term);
}

/* The window was restored from minimised (windows/window.c): whatever
 * cooldown a hidden window was holding is over; WM_PAINT has already drawn
 * the current model, and the next output paints on the normal pace. */
void term_kitty_shown(Terminal *term)
{
    if (!term->window_update_cooldown)
        return;
    term->window_update_cooldown = false;
    if (term->window_update_pending)
        term_update_callback(term);
}
#endif

static void term_update_callback(void *ctx)
{
    Terminal *term = (Terminal *)ctx;
    if (!term->window_update_pending)
        return;
    if (!term->window_update_cooldown) {
#ifdef MOD_PERSO
        double t0, t1;
        unsigned long cd;
        if (term->sync_hold) {
            /* Nothing is drawn during a hold, so there is no frame to pace:
             * no cooldown. The release then paints at once, unless the last
             * frame actually drawn is still within its own cooldown - so a
             * program that ends a hold per line cannot outrun the pace. */
            term_update(term);
            return;
        }
        t0 = kitty_fine_ms();
        term_update(term);
        t1 = kitty_fine_ms();
        term->window_update_cooldown = true;
        cd = kitty_pace_cooldown_ms(t1, t1 - t0);
        /* The timer is the pace (GDI) or the cap and the backstop (Direct2D:
         * the display signal ends the cooldown at each refresh it is
         * allowed to; a hidden window's compositor never asks, and the
         * 1 s cooldown for it comes from kitty_pace_cooldown_ms). */
        kitty_pace_wait_frame(term_frame_ready, term);
        term->window_update_cooldown_end = schedule_timer(cd, term_timer, term);
#else
        term_update(term);
        term->window_update_cooldown = true;
        term->window_update_cooldown_end = schedule_timer(
            UPDATE_DELAY, term_timer, term);
#endif
    }
}

static void term_schedule_update(Terminal *term)
{
    if (!term->window_update_pending) {
        term->window_update_pending = true;
        queue_toplevel_callback(term_update_callback, term);
    }
}

void term_title_marker_changed(Terminal *term)
{
    term->win_title_marker_pending = true;
    term_schedule_update(term);
}

void term_taskbar_changed(Terminal *term)
{
    term->win_taskbar_pending = true;
    term_schedule_update(term);
}

void term_panel_changed(Terminal *term)
{
    term->win_panel_pending = true;
    term_schedule_update(term);
}

void term_crumb_changed(Terminal *term)
{
    term->win_crumb_pending = true;
    term_schedule_update(term);
}

void term_user_changed(Terminal *term)
{
    term->win_user_pending = true;
    term_schedule_update(term);
}

#ifdef MOD_PERSO
/*
 * KiTTY synchronized output (private mode 2026). A program wraps a redraw in
 * CSI ? 2026 h ... CSI ? 2026 l; in between, term_update() skips the drawing
 * and do_paint() later diffs the live screen against the last frame SHOWN, so
 * everything the hold accumulated goes out in one update. The hold ends on
 * the reset, on the per-session limit armed at the set (CONF_sync_output_
 * hold_ms, term_timer), on a resize (the old frame no longer fits) and on a
 * terminal reset. A limit of 0 turns the mode off. A WM_PAINT during a hold
 * (term_paint) draws the live screen: a half-drawn frame for at most the
 * limit, only when the window is uncovered at that moment.
 */
#define SYNC_HOLD_MAX_MS 5000

/* The session's limit in ms, 0 = the mode is off. */
int term_sync_hold_ms(Terminal *term)
{
    int ms = conf_get_int(term->conf, CONF_sync_output_hold_ms);
    if (ms <= 0)
        return 0;
    return ms > SYNC_HOLD_MAX_MS ? SYNC_HOLD_MAX_MS : ms;
}

void term_sync_release(Terminal *term)
{
    if (!term->sync_hold)
        return;
    term->sync_hold = false;
    term_schedule_update(term);
}

/* Start the hold of mode 2026 for at most ms (the session's limit caps it);
 * a hold already running is not re-armed. */
void term_sync_begin(Terminal *term, long ms)
{
    int limit = term_sync_hold_ms(term);
    if (term->sync_hold || !limit)
        return;
    if (ms < 0 || ms > limit)
        ms = limit;
    if (!ms)
        return;
    term->sync_hold = true;
    term->sync_end = schedule_timer(ms * TICKSPERSEC / 1000, term_timer, term);
}
#endif

#ifdef KITTY_SB_DEFER
/*
 * KiTTY: deferred scrollback compression. Upstream compresses every line as
 * it scrolls off, and during a burst most of those lines fall out of the top
 * of a full scrollback again before anyone looks: 40 000 lines through the
 * default 2 000-line scrollback compress 38 000 lines for nothing, and that
 * was the largest single cost of streaming output. So a scrolled-off line
 * goes into the scrollback as it is (an sb_raw_line), and is compressed once
 * output has been quiet for SB_QUIET_MS, SB_COMPACT_STEP lines per timer
 * firing; a line evicted before then is never compressed at all. Bounded:
 * past SB_RAW_MAX_CELLS uncompressed cells (about 12 MB) a new line is
 * compressed at once, as before.
 */
#define SB_QUIET_MS 200
#define SB_COMPACT_STEP 256
#define SB_RAW_MAX_CELLS (512 * 1024)
#ifdef KITTY_TEST_HOOKS
bool term_sbdefer_off = false;         /* test/test_textrun.c switches it */
#else
#define term_sbdefer_off false         /* a constant everywhere else */
#endif

static void sb_arm(Terminal *term, int ms)
{
    if (!term->sb_compact_pending) {
        term->sb_compact_pending = true;
        term->sb_compact_end = schedule_timer(
            (long)ms * TICKSPERSEC / 1000, term_timer, term);
    }
}

/* An entry leaves the scrollback: keep the uncompressed count right. */
static void sb_forget(Terminal *term, compressed_scrollback_line *c)
{
    if (sb_is_raw(c)) {
        term->sb_raw_lines--;
        term->sb_raw_cells -= ((sb_raw_line *)c)->line->cols;
    }
}

/* The scrollback entry for a line scrolling off the screen. When it is kept
 * uncompressed, the entry takes the line itself and *taken says so: the
 * caller then needs another line for the screen. */
static compressed_scrollback_line *sb_entry_for(
    Terminal *term, termline *line, bool *taken)
{
    sb_raw_line *r;

    if (term_sbdefer_off ||
        term->sb_raw_cells + line->cols > SB_RAW_MAX_CELLS) {
        *taken = false;
        return compressline_no_free(line);
    }
    r = snew(sb_raw_line);
    r->hdr.len = SB_RAW_TAG;
    r->line = line;
    term->sb_raw_lines++;
    term->sb_raw_cells += line->cols;
    term->sb_last_scroll = GETTICKCOUNT();
    sb_arm(term, SB_QUIET_MS);
    *taken = true;
    return &r->hdr;
}

/* Compress the entries still waiting, newest first. Not while output is
 * streaming (unless all): then it only re-arms. */
static void term_sb_compact(Terminal *term, bool all)
{
    int i, budget = SB_COMPACT_STEP;

    if (!all && GETTICKCOUNT() - term->sb_last_scroll <
        (unsigned long)SB_QUIET_MS * TICKSPERSEC / 1000) {
        sb_arm(term, SB_QUIET_MS);
        return;
    }
    for (i = count234(term->scrollback) - 1;
         i >= 0 && term->sb_raw_lines > 0; i--) {
        compressed_scrollback_line *c = index234(term->scrollback, i);
        termline *line;
        if (!sb_is_raw(c))
            continue;
        if (!all && budget-- == 0) {
            sb_arm(term, 10);          /* more next time, a moment later */
            return;
        }
        line = ((sb_raw_line *)c)->line;
        delpos234(term->scrollback, i);
        addpos234(term->scrollback, compressline_no_free(line), i);
        sb_forget(term, c);
        freetermline(line);
        sfree(c);
    }
    if (i < 0)                         /* a full pass: nothing can be left */
        term->sb_raw_lines = term->sb_raw_cells = 0;
}

#ifdef KITTY_TEST_HOOKS
void term_sb_compact_now(Terminal *term)
{
    term_sb_compact(term, true);
}
#endif
#elif defined(MOD_PERSO) && defined(KITTY_TEST_HOOKS)
bool term_sbdefer_off = true;          /* no compression to defer */
void term_sb_compact_now(Terminal *term) { (void)term; }
#endif

#ifdef MOD_PERSO
/*
 * KiTTY: the line store's tools for terminal/kitty_reflow.c
 * (kitty_term_int.h). A scrollback entry is passed as void *: compressed or
 * kept as it is (KITTY_SB_DEFER), each of these takes either.
 */
termline *kitty_tl_new(Terminal *term, int cols)
{
    return newtermline(term, cols, false);
}

void kitty_tl_free(termline *line)
{
    freetermline(line);
}

void kitty_tl_copychar(termline *dst, int x, termchar *src)
{
    copy_termchar(dst, x, src);
}

/* The entry's column count, line attributes and trust, without unpacking
 * it: the compressed form starts with them (compressline_no_free). */
void kitty_sb_peek(void *entry, int *cols, unsigned *lattr, bool *trusted)
{
    compressed_scrollback_line *c = entry;
    const unsigned char *p = (const unsigned char *)(c + 1);
    size_t i = 0;
    unsigned v[2] = { 0, 0 };
    int k, shift;

#ifdef KITTY_SB_DEFER
    if (sb_is_raw(c)) {
        termline *line = ((sb_raw_line *)c)->line;
        *cols = line->cols;
        *lattr = line->lattr;
        *trusted = line->trusted;
        return;
    }
#endif
    for (k = 0; k < 2; k++)            /* the column count, then the lattr */
        for (shift = 0; i < c->len && shift < 28; shift += 7) {
            v[k] |= (unsigned)(p[i] & 0x7F) << shift;
            if (!(p[i++] & 0x80))
                break;
        }
    *cols = (int)v[0];
    *lattr = v[1] & 0xFFFF;
    *trusted = (v[1] & 0x10000) != 0;
}

/* The entry's line to read; release it with term_release_line. */
termline *kitty_sb_view(void *entry)
{
    return decompressline_no_free(entry);
}

/* The entry's line to keep (a screen row now); the entry is gone. */
termline *kitty_sb_take(Terminal *term, void *entry)
{
    termline *line;
#ifdef KITTY_SB_DEFER
    sb_forget(term, entry);
#endif
    line = decompressline_and_free(entry);
    line->temporary = false;
    return line;
}

/* A scrollback entry made of line, which is gone. */
void *kitty_sb_make(Terminal *term, termline *line)
{
    (void)term;
    return compressline_and_free(line);
}

void kitty_term_rows_moved(Terminal *term, int y)
{
    int sblen;

    /* more rows than the scrollback holds: the oldest go, as with output */
    while ((sblen = count234(term->scrollback)) > term->savelines) {
        compressed_scrollback_line *c = delpos234(term->scrollback, 0);
        fm_sb_evicted(term);
        kitty_search_sb_evicted(term);
        term->gfx_sb_base++;
        sb_forget(term, c);
        free_compressed_line(c);
    }
    kitty_gfx_sb_trimmed(term);
    if (term->tempsblines > sblen)
        term->tempsblines = sblen;
    if (term->disptop < -sblen)
        term->disptop = -sblen;
    if (term->selstate != NO_SELECTION && term->selstart.y < y)
        deselect(term);
    term->fm_rebuild = true;           /* the marks' line numbers */
    term->im_count = 0;                /* the command columns */
    term->prompt_rec = TERM_PROMPT_UNKNOWN;   /* the recorded prompt */
    kitty_search_relaid(term);
    term->kd_all = true;
    term->win_scrollbar_update_pending = true;
    term_schedule_update(term);
}

void kitty_sb_drop(Terminal *term, void *entry)
{
#ifdef KITTY_SB_DEFER
    sb_forget(term, entry);
#endif
    free_compressed_line(entry);
}
#endif

/*
 * Call this whenever the terminal window state changes, to queue an
 * update. This also resets the phase of cursor blinking, so that the
 * cursor remains visible as it moves with the output, and sets a flag
 * to indicate that if we have the 'reset scrollback on display
 * activity' setting enabled, then we should activate it.
 */
static void seen_disp_event(Terminal *term)
{
#ifdef MOD_PERSO
    kitty_search_output(term);         /* KiTTY: the search's tail, or its end */
#endif
    if (term->scroll_on_disp) {
#ifdef MOD_PERSO
        /* Output within one second of a resize is the remote side redrawing
         * for the new size; it must not undo the view term_size() kept. The
         * tick difference is unsigned, so the test survives tick wraparound. */
        if (term->resize_grace &&
            GETTICKCOUNT() - term->resize_grace_since >= TICKSPERSEC)
            term->resize_grace = false;
        if (!term->resize_grace)
            term->disptop = 0;
#else
        term->disptop = 0;
#endif
        term->win_scrollbar_update_pending = true;
    }
    term->cblinker = true;
    term->cblink_pending = false;
    term_schedule_cblink(term);
    term_schedule_update(term);
}

/*
 * Call when the terminal's blinking-text settings change, or when
 * a text blink has just occurred.
 */
static void term_schedule_tblink(Terminal *term)
{
#ifdef MOD_PERSO
    /* KiTTY: Ease blinking - no on/off timer. do_paint starts the fade
     * (tfade_run) once blinking text is on the screen. */
    if (term->ease_blink) {
        term->tblinker = true;
        term->tblink_pending = false;
        term_schedule_fade(term);
        return;
    }
    term->tfade_run = false;
    term->tfade = 255;
#endif
    if (term->blink_is_real) {
        if (!term->tblink_pending)
            term->next_tblink = schedule_timer(TBLINK_DELAY, term_timer, term);
        term->tblink_pending = true;
    } else {
        term->tblinker = true;         /* reset when not in use */
        term->tblink_pending = false;
    }
}

#ifdef MOD_PERSO
/* KiTTY: the window's cursor layer (term_set_cursor_layer): the window
 * blinks it, half = one blink period in ms with a new cycle from now
 * (shown, or opaque for Ease), 0 = steady. */
void (*kitty_cursor_blink_hook)(TermWin *win, int half, bool ease);

static void term_clayer_tell(Terminal *term, int half)
{
    term->clayer_run = half > 0;
    term->clayer_ease = term->ease_blink;
    if (kitty_cursor_blink_hook)
        kitty_cursor_blink_hook(term->win, half, term->ease_blink);
}
#endif

/*
 * Likewise with cursor blinks.
 */
static void term_schedule_cblink(Terminal *term)
{
    /* The blink period is cached in term->cblink_delay (term_update re-reads
     * it while the cursor blinks): on Windows reading it is a USER32
     * syscall. A window with a steady cursor, without focus or minimised
     * needs no timer at all (a minimised window can keep the focus). */
    int delay;
    if (!term->blink_cur || !term->has_focus
#ifdef MOD_PERSO
        || term->minimised
#endif
        ) {
        term->cblinker = true;         /* reset when not in use */
        term->cblink_pending = false;
#ifdef MOD_PERSO
        term->cfade_run = false;
        term->cfade = 255;
        if (term->clayer_run)
            term_clayer_tell(term, 0);
#endif
        return;
    }
    delay = term->cblink_delay;
#ifdef MOD_PERSO
    /* KiTTY: the window blinks the cursor on its layer, plain or eased:
     * the terminal draws it steady and runs no timer. A restart
     * (cblink_pending cleared: output, focus) begins a new cycle there. */
    if (term->cursor_layer) {
        term->cblinker = true;
        term->cfade_run = false;
        term->cfade = 255;
        if (delay <= 0) {
            term->cblink_pending = false;
            if (term->clayer_run)
                term_clayer_tell(term, 0);
        } else if (!term->cblink_pending || !term->clayer_run ||
                   term->clayer_ease != term->ease_blink) {   /* reconfigured */
            term->cblink_pending = true;
            term_clayer_tell(term, delay);
        }
        return;
    }
    if (term->clayer_run)              /* the layer went: no blink there */
        term_clayer_tell(term, 0);
    /* KiTTY: Ease blinking - no on/off timer, the fade timer steps the
     * cursor's level. A restart (cblink_pending cleared: output, focus)
     * begins a new cycle, opaque. */
    if (term->ease_blink && delay > 0) {
        if (!term->cblink_pending || !term->cfade_run) {
            term->cfade_t0 = GETTICKCOUNT();
            term->cfade = 255;
        }
        term->cblinker = true;
        term->cblink_pending = true;
        term->cfade_run = true;
        term_schedule_fade(term);
        return;
    }
    if (term->cfade_run) {             /* easing just ended: no timer runs */
        term->cfade_run = false;
        term->cfade = 255;
        term->cblink_pending = false;
    }
#endif
    if (delay > 0) {
        if (!term->cblink_pending)
            term->next_cblink = schedule_timer(delay, term_timer, term);
        term->cblink_pending = true;
    } else {
        term->cblinker = true;         /* reset when not in use */
        term->cblink_pending = false;
    }
}

#ifdef MOD_PERSO
/*
 * KiTTY: Ease blinking. One blink cycle is two blink periods: over the
 * first the level falls from 255 to 0, over the second it rises back, both
 * along the smoothstep curve 3u^2 - 2u^3 (slow at the ends, fast in the
 * middle). The cursor's period is the system caret blink time, the text's
 * TBLINK_DELAY, as without easing. One timer steps both, 30 times a second
 * unless the renderer asks for fewer (term_set_fade_rate), and only while
 * one of them fades: a window without focus, a steady cursor, or a screen
 * without blinking text runs no timer at all.
 */
#define KITTY_FADE_STEP (TICKSPERSEC / 30)

/* Every step is a frame: GDI's frames cost the most CPU outside the
 * terminal, so it takes 15 a second (window.c). */
void term_set_fade_rate(Terminal *term, int per_second)
{
    term->fade_step = per_second > 0 ? TICKSPERSEC / per_second : 0;
}

/* The window can blink the cursor itself (kitty_cursor_blink_hook): every
 * cell drawn again, the blink started over in the new way. */
void term_set_cursor_layer(Terminal *term, bool on)
{
    if (term->cursor_layer == on)
        return;
    term->cursor_layer = on;
    term->cblink_pending = false;
    term_schedule_cblink(term);
    term_invalidate(term);
}

static int kitty_fade_level(unsigned long elapsed, int half)
{
    unsigned long t = elapsed % (2UL * (unsigned long)half);
    bool rising = t >= (unsigned long)half;
    long u, e;
    if (rising)
        t -= half;
    u = (long)((t << 8) / (unsigned long)half);          /* 0 .. 255 */
    e = (u * u * (3 * 256 - 2 * u)) >> 16;               /* 0 .. 255 */
    if (e > 255)
        e = 255;
    return rising ? (int)e : 255 - (int)e;
}

/* The levels for now. True when one changed. */
static bool term_fade_step(Terminal *term)
{
    unsigned long now = GETTICKCOUNT();
    int c = 255, t = 255;
    bool changed;
    if (term->cfade_run && term->cblink_delay > 0)
        c = kitty_fade_level(now - term->cfade_t0, term->cblink_delay);
    if (term->tfade_run)
        t = kitty_fade_level(now - term->tfade_t0, TBLINK_DELAY);
    changed = c != term->cfade || t != term->tfade;
    term->cfade = c;
    term->tfade = t;
    return changed;
}

/* Start the step timer if something fades and it is not running. A hidden
 * cursor (DECTCEM off) has nothing to fade; do_paint calls this again when
 * it comes back. */
static void term_schedule_fade(Terminal *term)
{
    if (((term->cfade_run && term->cursor_on) || term->tfade_run) &&
        !term->fade_pending) {
        term->next_fade = schedule_timer(
            term->fade_step > 0 ? term->fade_step : KITTY_FADE_STEP,
            term_timer, term);
        term->fade_pending = true;
    }
}
#endif

/*
 * Call to begin a visual bell.
 */
static void term_schedule_vbell(Terminal *term, bool already_started,
                                long startpoint)
{
    long ticks_already_gone;

    if (already_started)
        ticks_already_gone = GETTICKCOUNT() - startpoint;
    else
        ticks_already_gone = 0;

    if (ticks_already_gone < VBELL_DELAY) {
        term->in_vbell = true;
        term->vbell_end = schedule_timer(VBELL_DELAY - ticks_already_gone,
                                         term_timer, term);
    } else {
        term->in_vbell = false;
    }
}

/*
 * Set up power-on settings for the terminal.
 * If 'clear' is false, don't actually clear the primary screen, and
 * position the cursor below the last non-blank line (scrolling if
 * necessary).
 */
static void power_on(Terminal *term, bool clear)
{
    term->alt_x = term->alt_y = 0;
    term->savecurs.x = term->savecurs.y = 0;
    term->alt_savecurs.x = term->alt_savecurs.y = 0;
    term->alt_t = term->marg_t = 0;
    if (term->rows != -1)
        term->alt_b = term->marg_b = term->rows - 1;
    else
        term->alt_b = term->marg_b = 0;
    if (term->cols != -1) {
        int i;
        for (i = 0; i < term->cols; i++)
            term->tabs[i] = (i % 8 == 0 ? true : false);
    }
    term->alt_om = term->dec_om = conf_get_bool(term->conf, CONF_dec_om);
    term->alt_ins = false;
    term->insert = false;
    term->alt_wnext = false;
    term->wrapnext = false;
    term->save_wnext = false;
    term->alt_save_wnext = false;
    term->alt_wrap = term->wrap = conf_get_bool(term->conf, CONF_wrap_mode);
    term->alt_cset = term->cset = term->save_cset = term->alt_save_cset = 0;
    term->alt_utf = false;
    term->utf = false;
    term->save_utf = false;
    term->alt_save_utf = false;
    term->utf8.state = 0;
    term->alt_sco_acs = term->sco_acs =
        term->save_sco_acs = term->alt_save_sco_acs = 0;
    term->cset_attr[0] = term->cset_attr[1] =
        term->save_csattr = term->alt_save_csattr = CSET_ASCII;
    term->rvideo = false;
    term->in_vbell = false;
    term->cursor_on = true;
    term->big_cursor = false;
#ifdef MOD_PERSO
    term->kd_all = true;               /* KiTTY: a reset, every row walked */
    /* KiTTY: DECSCUSR, back to the session's cursor shape and blink */
    if (term->decscusr)
        term_cursor_row_redraw(term);
    term->decscusr = 0;
    term->blink_cur = term->conf_blink_cur;
#endif
    term->default_attr = term->save_attr =
        term->alt_save_attr = term->curr_attr = ATTR_DEFAULT;
    term->curr_truecolour.fg = term->curr_truecolour.bg = optionalrgb_none;
    term->curr_truecolour.ul = ulattr_none;
    term->save_truecolour = term->alt_save_truecolour = term->curr_truecolour;
#ifdef MOD_PERSO
    /* KiTTY OSC 8: a reset ends an open link. The table stays: the
     * scrollback may still point into it. */
    term->curr_link = 0;
#endif
    term->app_cursor_keys = conf_get_bool(term->conf, CONF_app_cursor);
    term->app_keypad_keys = conf_get_bool(term->conf, CONF_app_keypad);
    term->use_bce = conf_get_bool(term->conf, CONF_bce);
    term->blink_is_real = conf_get_bool(term->conf, CONF_blinktext);
    term->sel_colour = conf_get_int(term->conf, CONF_sel_colour);
    term->erase_char = term->basic_erase_char;
    term->alt_which = 0;
    term_print_finish(term);
#ifdef MOD_PERSO
    /* KiTTY: the Event Log's cause, term_pwron sets it for its two callers */
    if (term->xterm_mouse)
        strcpy(term->mouse_cause, "ESC c, a reset from the host");
#endif
    term->xterm_mouse = 0;
    term->xterm_extended_mouse = false;
    term->urxvt_extended_mouse = false;
    term->raw_mouse_reported_x = 0;
    term->raw_mouse_reported_y = 0;
    win_set_raw_mouse_mode(term->win, false);
    term->win_pointer_shape_pending = true;
    term->win_pointer_shape_raw = false;
    term->bracketed_paste = false;
#ifdef MOD_PERSO
    term->focus_reports = false;       /* KiTTY: DECSET 1004 */
    /* KiTTY: a reset clears paste-events mode like every other mode. */
    if (term->osc5522_paste_events)
        osc5522_paste_disarm(term, false);
    term->esc_dollar = false;
    term->sync_hold = false;   /* the update scheduled below draws the screen */
    term->modify_other_keys = 0;       /* KiTTY: XTMODKEYS, back to xterm's default */
    /* KiTTY: kitty keyboard protocol, both screens' stacks emptied */
    term->kkp_depth[0] = term->kkp_depth[1] = 0;
    term->kkp_flags[0] = term->kkp_flags[1] = 0;
    term->colour_scheme_reports = false; /* KiTTY: DECSET 2031 */
    /* KiTTY: Sixel - pictures at the cursor that scroll, the cursor on
     * their last row (xterm) until a program sets or resets ?7730 (not
     * ?8452: chafa sends ?8452 l and expects xterm's rule), private
     * registers (DECSDM, ?8452, ?1070 as in xterm, ?7730 as in mintty) */
    term->sixel_decsdm = false;
    term->sixel_scrolls_right = false;
    term->sixel_cursor_line_start = false;
    term->sixel_7730_seen = false;
    term->gfx_no_scroll = false;       /* KiTTY: mintty's ?7780 */
    term->sixel_shared_regs = false;
#endif
#ifdef MOD_FAR2L
    /* KiTTY far2l: a reset (or a restarted session) ends the extensions. A
     * far2l that died without sending far2l0 would otherwise leave every key
     * going out as a far2l event to whatever runs next. */
    term->far2l_ext = 0;
    term->far2l_features = 0;
    term->far2l_paste_gesture_seen = false;
    term->far2l_events_armed = false;
    term->far2l_input_gen++;
    kitty_far2l_events_changed(term);
    /* KiTTY far2l clipboard: and so does what it held - the box, the requests
     * behind it, a chunked upload, the open clipboard. */
    far2l_reset_state(term);
    /* KiTTY far2l images: a reset removes every image (the store stays
     * allocated, empty). */
    kitty_far2l_images_reset(term);
#endif
#ifdef MOD_PERSO
    kitty_gfx_reset(term);     /* KiTTY: kitty graphics - images, placements, upload */
#endif
    term->srm_echo = false;
    {
        int i;
        for (i = 0; i < 256; i++)
            term->wordness[i] = conf_get_int_int(term->conf, CONF_wordness, i);
    }
    if (term->screen) {
        swap_screen(term, 1, false, false);
        erase_lots(term, false, true, true);
        swap_screen(term, 0, false, false);
        if (clear)
            erase_lots(term, false, true, true);
        term->curs.y = find_last_nonempty_line(term, term->screen) + 1;
        if (term->curs.y == term->rows) {
            term->curs.y--;
            scroll(term, 0, term->rows - 1, 1, true);
        }
    } else {
        term->curs.y = 0;
    }
    term->curs.x = 0;
    term->cblink_delay = CBLINK_DELAY;
    term_schedule_tblink(term);
    term_schedule_cblink(term);
    term_schedule_update(term);
}

/*
 * Force a screen update.
 */
void term_update(Terminal *term)
{
    KP_T0;
    KP_UPDATE_BEGIN;
    term->window_update_pending = false;

    if (term->win_move_pending) {
        win_move(term->win, term->win_move_pending_x,
                 term->win_move_pending_y);
        term->win_move_pending = false;
    }
    if (term->win_resize_pending == WIN_RESIZE_NEED_SEND) {
        term->win_resize_pending = WIN_RESIZE_AWAIT_REPLY;
        win_request_resize(term->win, term->win_resize_pending_w,
                           term->win_resize_pending_h);
    }
    if (term->win_zorder_pending) {
        win_set_zorder(term->win, term->win_zorder_top);
        term->win_zorder_pending = false;
    }
    if (term->win_minimise_pending) {
        win_set_minimised(term->win, term->win_minimise_enable);
        term->win_minimise_pending = false;
    }
    if (term->win_maximise_pending) {
        win_set_maximised(term->win, term->win_maximise_enable);
        term->win_maximise_pending = false;
    }
    if (term->win_title_pending) {
        win_set_title(term->win, term->window_title,
                      term->wintitle_codepage);
        term->win_title_pending = false;
    }
#ifdef MOD_PERSO
    if (term->win_title_marker_pending) {
        term->win_title_marker_pending = false;
        kitty_hostnotify_title_refresh();
    }
    if (term->win_taskbar_pending) {
        term->win_taskbar_pending = false;
        kitty_hostnotify_taskbar_refresh();
    }
    if (term->win_panel_pending) {
        term->win_panel_pending = false;
        kitty_hostnotify_panel_refresh();
    }
    if (term->win_user_pending) {
        term->win_user_pending = false;
        kitty_ctx3008_user_changed(term);
    }
    if (term->win_crumb_pending) {
        term->win_crumb_pending = false;
        kitty_ctx3008_chain_changed(term);
    }
#endif
    if (term->win_icon_title_pending) {
        win_set_icon_title(term->win, term->icon_title,
                           term->icontitle_codepage);
        term->win_icon_title_pending = false;
    }
    if (term->win_pointer_shape_pending) {
        win_set_raw_mouse_mode_pointer(term->win, term->win_pointer_shape_raw);
        term->win_pointer_shape_pending = false;
#ifdef MOD_PERSO
        {
            /* KiTTY: one Event Log line when a program takes the mouse or
             * gives it back. Here, after the whole output chunk: tmux clears
             * every mode and sets one again, which nets no change. */
            static const int modes[] = { 0, 1000, 1002, 1003 };
            int now = term->xterm_mouse_forbidden ? 0 : term->xterm_mouse;
            if (now < 0 || now > 3)
                now = 0;
            if (now != term->mouse_mode_logged) {
                char *msg;
                const char *cause = term->mouse_cause[0] ?
                    term->mouse_cause : "?";
                const char *coords = term->xterm_extended_mouse ?
                    KT_TERM_LOG_MOUSE_SGR : term->urxvt_extended_mouse ?
                    KT_TERM_LOG_MOUSE_URXVT : KT_TERM_LOG_MOUSE_CLASSIC;
                if (now == 0)
                    msg = dupprintf(KT_TERM_LOG_MOUSE_RELEASED, cause);
                else
                    msg = dupprintf(term->mouse_override ?
                                    KT_TERM_LOG_MOUSE_TAKEN_SHIFT :
                                    KT_TERM_LOG_MOUSE_TAKEN, modes[now],
                                    cause, coords);
                logevent(term->logctx, msg);
                sfree(msg);
                term->mouse_mode_logged = now;
            }
        }
#endif
    }
    if (term->win_refresh_pending) {
        win_refresh(term->win);
        term->win_refresh_pending = false;
    }
    if (term->win_palette_pending) {
        unsigned start = term->win_palette_pending_min;
        unsigned ncolours = term->win_palette_pending_limit - start;
        win_palette_set(term->win, start, ncolours, term->palette + start);
        term->win_palette_pending = false;
    }

#ifdef MOD_PERSO
    /* KiTTY synchronized output: while held, only the scrollbar follows the
     * model; the frame, and the caret placed on it, wait for the release. */
    if (term->sync_hold) {
        if (term->win_scrollbar_update_pending) {
            term->win_scrollbar_update_pending = false;
            update_sbar(term);
        }
    } else
#endif
    if (win_setup_draw_ctx(term->win)) {
        if (term->win_scrollbar_update_pending) {
            term->win_scrollbar_update_pending = false;
            update_sbar(term);
        }
        do_paint(term);
        win_set_cursor_pos(
            term->win, term->curs.x, term->curs.y - term->disptop);
        win_free_draw_ctx(term->win);
    }

    /* If the cursor is currently blinking, re-check the system blink
     * delay, in case it's been changed in OS configuration. */
    if (term->blink_cur) {
        int old_delay = term->cblink_delay;
        term->cblink_delay = CBLINK_DELAY;
        /* If blinking was just turned on, schedule a blink to start. */
        if (term->cblink_delay != old_delay && !term->cblink_pending)
            term_schedule_cblink(term);
    }
    KP_UPDATE_END;
    KP_T1(KP_UPDATE);
}

/*
 * Called from front end when a keypress occurs, to trigger
 * anything magical that needs to happen in that situation.
 */
void term_seen_key_event(Terminal *term)
{
    /*
     * On any keypress, clear the bell overload mechanism
     * completely, on the grounds that large numbers of
     * beeps coming from deliberate key action are likely
     * to be intended (e.g. beeps from filename completion
     * blocking repeatedly).
     */
    term->beep_overloaded = false;
    while (term->beephead) {
        struct beeptime *tmp = term->beephead;
        term->beephead = tmp->next;
        sfree(tmp);
    }
    term->beeptail = NULL;
    term->nbeeps = 0;

    /*
     * Reset the scrollback on keypress, if we're doing that.
     */
    if (term->scroll_on_key && term->disptop != 0) {
        term->disptop = 0;
        term->win_scrollbar_update_pending = true;
        term_schedule_update(term);
    }
}

/*
 * Same as power_on(), but an external function.
 */
#ifdef MOD_PERSO
/*
 * KiTTY: the rows a shrinking resize kept below the cursor (term_size) are
 * only right as long as nothing changed the screen meanwhile: any output,
 * a reset, a cleared scrollback, a width change or the alternate screen
 * drops them, and the grow adds blank rows as upstream does.
 */
static void kitty_below_drop(Terminal *term)
{
    while (term->kitty_nbelow > 0)
        freetermline(term->kitty_below[--term->kitty_nbelow]);
}
#endif

void term_pwron(Terminal *term, bool clear)
{
#ifdef MOD_PERSO
    bool had_mouse = term->xterm_mouse != 0;
    kitty_below_drop(term);            /* KiTTY: a reset forgets them */
#endif
    power_on(term, clear);
#ifdef MOD_PERSO
    /* KiTTY: window.c calls this for Reset terminal (clear) and for a
     * session restart (no clear) */
    if (had_mouse)
        strcpy(term->mouse_cause, clear ? "Reset terminal in the menu" :
                                          "the session restarted");
#endif
    if (term->ldisc)                   /* cause ldisc to notice changes */
        ldisc_echoedit_update(term->ldisc);
    term->disptop = 0;
    deselect(term);
    term_update(term);
}

static void set_erase_char(Terminal *term)
{
    term->erase_char = term->basic_erase_char;
    if (term->use_bce) {
        term->erase_char.attr = (term->curr_attr &
                                 (ATTR_FGMASK | ATTR_BGMASK));
        term->erase_char.truecolour.bg = term->curr_truecolour.bg;
    }
}

/*
 * We copy a bunch of stuff out of the Conf structure into local
 * fields in the Terminal structure, to avoid the repeated tree234
 * lookups which would be involved in fetching them from the former
 * every time.
 */
static void term_copy_stuff_from_conf(Terminal *term)
{
    term->ansi_colour = conf_get_bool(term->conf, CONF_ansi_colour);
    term->no_arabicshaping = conf_get_bool(term->conf, CONF_no_arabicshaping);
    term->beep = conf_get_int(term->conf, CONF_beep);
    term->bellovl = conf_get_bool(term->conf, CONF_bellovl);
    term->bellovl_n = conf_get_int(term->conf, CONF_bellovl_n);
    term->bellovl_s = conf_get_int(term->conf, CONF_bellovl_s);
    term->bellovl_t = conf_get_int(term->conf, CONF_bellovl_t);
    term->no_bidi = conf_get_bool(term->conf, CONF_no_bidi);
    term->no_bracketed_paste = conf_get_bool(term->conf, CONF_no_bracketed_paste);
    term->bksp_is_delete = conf_get_bool(term->conf, CONF_bksp_is_delete);
    term->blink_cur = conf_get_bool(term->conf, CONF_blink_cur);
#ifdef MOD_PERSO
    /* KiTTY: the session's blink, kept apart from the one in force: a
     * program's DECSCUSR outlives Change Settings, until CSI 0 SP q or a
     * reset gives the cursor back to the session. */
    term->conf_blink_cur = term->blink_cur;
    if (term->decscusr)
        term->blink_cur = (term->decscusr & 1) != 0;
    /* KiTTY: Ease blinking. The callers reschedule both blinks after this. */
    term->ease_blink = conf_get_bool(term->conf, CONF_ease_blink);
#endif
    term->blinktext = conf_get_bool(term->conf, CONF_blinktext);
    term->cjk_ambig_wide = conf_get_bool(term->conf, CONF_cjk_ambig_wide);
    term->conf_height = conf_get_int(term->conf, CONF_height);
    term->conf_width = conf_get_int(term->conf, CONF_width);
    term->crhaslf = conf_get_bool(term->conf, CONF_crhaslf);
#ifdef MOD_PERSO
    /* KiTTY "Force CR/LF on Enter" option: when set, the Return key sends CR LF.
     * Bridges CONF_enter_sends_crlf into the cr_lf_return flag the VK_RETURN
     * handler reads (stock PuTTY sets it only from the LNM escape, mode 20). */
    if (conf_get_int(term->conf, CONF_enter_sends_crlf))
        term->cr_lf_return = true;
    /* KiTTY OSC 52 clipboard policy. Re-seeded on reconfigure, which also
     * releases an "ask" answer latched earlier in this session - deliberate:
     * the user has just been through the config box, so a fresh decision is the
     * honest behaviour, and only the user can cause this to happen. */
    term->osc52_allowed = conf_get_int(term->conf, CONF_osc52_clipboard);
#endif
    term->erase_to_scrollback = conf_get_bool(term->conf, CONF_erase_to_scrollback);
#ifdef MOD_PERSO
    term->rewrap = conf_get_bool(term->conf, CONF_rewrap_on_resize);
#endif
    term->funky_type = conf_get_int(term->conf, CONF_funky_type);
    term->sharrow_type = conf_get_int(term->conf, CONF_sharrow_type);
    term->lfhascr = conf_get_bool(term->conf, CONF_lfhascr);
    term->logflush = conf_get_bool(term->conf, CONF_logflush);
    term->logtype = conf_get_int(term->conf, CONF_logtype);
    term->mouse_override = conf_get_bool(term->conf, CONF_mouse_override);
    term->nethack_keypad = conf_get_bool(term->conf, CONF_nethack_keypad);
    term->no_alt_screen = conf_get_bool(term->conf, CONF_no_alt_screen);
    term->no_applic_c = conf_get_bool(term->conf, CONF_no_applic_c);
    term->no_applic_k = conf_get_bool(term->conf, CONF_no_applic_k);
    term->no_dbackspace = conf_get_bool(term->conf, CONF_no_dbackspace);
    term->no_mouse_rep = conf_get_bool(term->conf, CONF_no_mouse_rep);
    term->no_remote_charset = conf_get_bool(term->conf, CONF_no_remote_charset);
    term->no_remote_resize = conf_get_bool(term->conf, CONF_no_remote_resize);
    term->no_remote_wintitle = conf_get_bool(term->conf, CONF_no_remote_wintitle);
    term->no_remote_clearscroll = conf_get_bool(term->conf, CONF_no_remote_clearscroll);
    term->rawcnp = conf_get_bool(term->conf, CONF_rawcnp);
    term->utf8linedraw = conf_get_bool(term->conf, CONF_utf8linedraw);
    term->rect_select = conf_get_bool(term->conf, CONF_rect_select);
    term->remote_qtitle_action = conf_get_int(term->conf, CONF_remote_qtitle_action);
    term->rxvt_homeend = conf_get_int(term->conf, CONF_rxvt_homeend);
    term->scroll_on_disp = conf_get_bool(term->conf, CONF_scroll_on_disp);
#ifdef MOD_PERSO
    kitty_search_reconfig(term);       /* KiTTY: pinned while searching */
#endif
    term->scroll_on_key = conf_get_bool(term->conf, CONF_scroll_on_key);
    term->xterm_mouse_forbidden = conf_get_bool(term->conf, CONF_no_mouse_rep);
    term->xterm_256_colour = conf_get_bool(term->conf, CONF_xterm_256_colour);
    term->true_colour = conf_get_bool(term->conf, CONF_true_colour);

    /*
     * Parse the control-character escapes in the configured
     * answerback string.
     */
    {
        char *answerback = conf_get_str(term->conf, CONF_answerback);

        strbuf_clear(term->answerback);

        while (*answerback) {
            char *n;
            char c = ctrlparse(answerback, &n);
            if (n) {
                put_byte(term->answerback, c);
                answerback = n;
            } else {
                put_byte(term->answerback, *answerback++);
            }
        }
    }
}

#ifdef MOD_PERSO
/*
 * KiTTY: the window title. The configured title, the host's title and the
 * shown title are kept apart (terminal.h); only term_titles_compute() sets
 * the shown ones, so nothing that saves the session can find the host's
 * title or an expanded placeholder where the configured title belongs.
 */
#define KITTY_HOST_TITLE_CUT 120     /* characters of a combined host title */

/* A DEFAULT_CODEPAGE title as UTF-8. */
static char *term_title_cfg_utf8(const char *s)
{
    wchar_t *w = dup_mb_to_wc(DEFAULT_CODEPAGE, s);
    char *u = dup_wc_to_mb(CP_UTF8, w, "?");
    sfree(w);
    return u;
}

/* The host's part of a combined title, as UTF-8: cut after
 * KITTY_HOST_TITLE_CUT characters, with "..." (never half a surrogate pair). */
static char *term_title_host_part(const char *s, int cp)
{
    wchar_t *w = dup_mb_to_wc(cp, s);
    size_t n = wcslen(w);
    char *u;
    if (n > KITTY_HOST_TITLE_CUT) {
        size_t keep = KITTY_HOST_TITLE_CUT;
        wchar_t *c;
        if (w[keep - 1] >= 0xD800 && w[keep - 1] <= 0xDBFF)
            keep--;
        c = snewn(keep + 4, wchar_t);
        memcpy(c, w, keep * sizeof(wchar_t));
        c[keep] = c[keep + 1] = c[keep + 2] = L'.';
        c[keep + 3] = L'\0';
        sfree(w);
        w = c;
    }
    u = dup_wc_to_mb(CP_UTF8, w, "?");
    sfree(w);
    return u;
}

/*
 * One shown title from its configured part `cfg` (DEFAULT_CODEPAGE) and the
 * host's part `host` (codepage `host_cp`; NULL = none set yet), by
 * CONF_win_title_combine:
 *   0  the host's title replaces the configured one (upstream's way)
 *   1  "configured | host"
 *   2  "host | configured"
 * Remote title changing off, or no host title yet: the configured title. In
 * modes 1 and 2 an empty host title leaves the configured title alone, an
 * empty configured title the host's, and the host's is cut at
 * KITTY_HOST_TITLE_CUT. A combined title is UTF-8 (two codepages in one
 * string otherwise). Returns a new string, its codepage in *cp.
 */
static char *term_title_compose(Terminal *term, const char *cfg,
                                const char *host, int host_cp, int *cp)
{
    int mode = conf_get_int(term->conf, CONF_win_title_combine);
    char *a, *b, *out;

    if (term->no_remote_wintitle || !host) {
        *cp = DEFAULT_CODEPAGE;
        return dupstr(cfg);
    }
    if (mode != 1 && mode != 2) {      /* 0, and an unknown value */
        *cp = host_cp;
        return dupstr(host);
    }
    if (!*host) {
        *cp = DEFAULT_CODEPAGE;
        return dupstr(cfg);
    }
    *cp = CP_UTF8;
    b = term_title_host_part(host, host_cp);
    if (!*cfg)
        return b;
    a = term_title_cfg_utf8(cfg);
    out = (mode == 1) ? dupcat(a, " | ", b) : dupcat(b, " | ", a);
    sfree(a);
    sfree(b);
    return out;
}

/* Compute the shown title and icon title; a changed one (or every one, with
 * `force`) goes to the window. */
static void term_titles_compute(Terminal *term, bool force)
{
    char *t;
    int cp;

    t = term_title_compose(term, term->cfg_title, term->host_title,
                           term->host_title_codepage, &cp);
    if (force || strcmp(t, term->window_title) ||
        cp != term->wintitle_codepage) {
        sfree(term->window_title);
        term->window_title = t;
        term->wintitle_codepage = cp;
        term->win_title_pending = true;
        term_schedule_update(term);
    } else
        sfree(t);

    t = term_title_compose(term, term->cfg_icon_title, term->host_icon_title,
                           term->host_icon_title_codepage, &cp);
    if (force || strcmp(t, term->icon_title) ||
        cp != term->icontitle_codepage) {
        sfree(term->icon_title);
        term->icon_title = t;
        term->icontitle_codepage = cp;
        term->win_icon_title_pending = true;
        term_schedule_update(term);
    } else
        sfree(t);
}

/* A configured title expanded; empty is "<host> - <appname>". */
static char *term_title_expand_one(Terminal *term, const char *tmpl)
{
    const char *h = term->title_hostname;
    if (*tmpl)
        return kitty_expand_wintitle(tmpl, h, term->conf);
    if (h && *h)
        return dupcat(h, " - ", appname);
    return dupstr(appname);
}

/* The configured title (the window-only one in its place when set) and the
 * configured icon title (the configured title when empty), expanded. */
static void term_titles_expand(Terminal *term)
{
    const char *tmpl = (term->wonly_title && *term->wonly_title) ?
        term->wonly_title : conf_get_str(term->conf, CONF_wintitle);
    const char *itmpl = conf_get_str(term->conf, CONF_win_icon_title);

    sfree(term->cfg_title);
    term->cfg_title = term_title_expand_one(term, tmpl);
    sfree(term->cfg_icon_title);
    term->cfg_icon_title = (itmpl && *itmpl) ?
        kitty_expand_wintitle(itmpl, term->title_hostname, term->conf) :
        dupstr(term->cfg_title);
}

void term_set_window_only_title(Terminal *term, const char *title)
{
    sfree(term->wonly_title);
    term->wonly_title = (title && *title) ? dupstr(title) : NULL;
    term_titles_expand(term);
    term_titles_compute(term, false);
}

const char *term_host_title(Terminal *term, int *codepage)
{
    if (codepage)
        *codepage = term->host_title_codepage;
    return term->host_title;
}
#endif

void term_pre_reconfig(Terminal *term, Conf *conf)
{
#ifdef MOD_PERSO
    /*
     * KiTTY: nothing. Upstream copies the shown title into the
     * configuration here, so that an untouched title field keeps it; every
     * save path (Save settings on exit, /save, Save in Change Settings) then
     * wrote the host's title, or the expanded placeholders, as the
     * session's title. The conf keeps the configured title, and
     * term_reconfig() keeps the host's title across the change.
     */
    (void)term; (void)conf;
#else
    /*
     * Copy the current window title into the stored previous
     * configuration, so that doing nothing to the window title field
     * in the config box doesn't reset the title to its startup state.
     */
    conf_set_str(conf, CONF_wintitle, term->window_title);
#endif
}

/*
 * When the user reconfigures us, we need to check the forbidden-
 * alternate-screen config option, disable raw mouse mode if the
 * user has disabled mouse reporting, and abandon a print job if
 * the user has disabled printing.
 */
void term_reconfig(Terminal *term, Conf *conf)
{
    /*
     * Before adopting the new config, check all those terminal
     * settings which control power-on defaults; and if they've
     * changed, we will modify the current state as well as the
     * default one. The full list is: Auto wrap mode, DEC Origin
     * Mode, BCE, blinking text, character classes.
     */
    bool reset_wrap, reset_decom, reset_bce, reset_tblink, reset_charclass;
    bool palette_changed = false;
    int i;

    reset_wrap = (conf_get_bool(term->conf, CONF_wrap_mode) !=
                  conf_get_bool(conf, CONF_wrap_mode));
    reset_decom = (conf_get_bool(term->conf, CONF_dec_om) !=
                   conf_get_bool(conf, CONF_dec_om));
    reset_bce = (conf_get_bool(term->conf, CONF_bce) !=
                 conf_get_bool(conf, CONF_bce));
    reset_tblink = (conf_get_bool(term->conf, CONF_blinktext) !=
                    conf_get_bool(conf, CONF_blinktext));
#ifdef MOD_PERSO
    term->kd_all = true;               /* KiTTY: new settings, every row walked */
#endif
    reset_charclass = false;
    for (i = 0; i < 256; i++)
        if (conf_get_int_int(term->conf, CONF_wordness, i) !=
            conf_get_int_int(conf, CONF_wordness, i))
            reset_charclass = true;

    /*
     * If the bidi or shaping settings have changed, flush the bidi
     * cache completely.
     */
    if (conf_get_bool(term->conf, CONF_no_arabicshaping) !=
        conf_get_bool(conf, CONF_no_arabicshaping) ||
        conf_get_bool(term->conf, CONF_no_bidi) !=
        conf_get_bool(conf, CONF_no_bidi)) {
        for (i = 0; i < term->bidi_cache_size; i++) {
            sfree(term->pre_bidi_cache[i].chars);
            sfree(term->post_bidi_cache[i].chars);
            term->pre_bidi_cache[i].width = -1;
            term->pre_bidi_cache[i].chars = NULL;
            term->post_bidi_cache[i].width = -1;
            term->post_bidi_cache[i].chars = NULL;
        }
    }

#ifdef MOD_PERSO
    /* KiTTY: a configured title edited in Change Settings replaces the
     * window-only one (-title, /title). The titles are expanded again once
     * the new conf is in (term_titles_expand, below): the placeholders'
     * values (host, user, port, folder, forwards) may have changed while
     * the template did not. */
    if (strcmp(conf_get_str(term->conf, CONF_wintitle),
               conf_get_str(conf, CONF_wintitle))) {
        sfree(term->wonly_title);
        term->wonly_title = NULL;
    }
#else
    {
        const char *old_title = conf_get_str(term->conf, CONF_wintitle);
        const char *new_title = conf_get_str(conf, CONF_wintitle);
        bool title_needs_update = strcmp(old_title, new_title);
        if (title_needs_update) {
            sfree(term->window_title);
            term->window_title = dupstr(new_title);
            term->wintitle_codepage = DEFAULT_CODEPAGE;
            term->win_title_pending = true;
            term_schedule_update(term);
        }
    }
#endif

    /*
     * Just setting conf is sufficient to cause colour setting changes
     * to appear on the next ESC]R palette reset. But we should also
     * check whether any colour settings have been changed, so that
     * they can be updated immediately if they haven't been overridden
     * by some escape sequence.
     */
    {
        int i, j;
        for (i = 0; i < CONF_NCOLOURS; i++) {
            for (j = 0; j < 3; j++)
                if (conf_get_int_int(term->conf, CONF_colours, i*3+j) !=
                    conf_get_int_int(conf, CONF_colours, i*3+j))
                    break;
            if (j < 3) {
                /* Actually enacting the change has to be deferred 
                 * until the new conf is installed. */
                palette_changed = true;
                break;
            }
        }
    }

    conf_free(term->conf);
    term->conf = conf_copy(conf);

    if (reset_wrap) {
        term->alt_wrap = term->wrap = conf_get_bool(term->conf, CONF_wrap_mode);
        if (!term->wrap)
            term->wrapnext = false;
        if (!term->alt_wrap)
            term->alt_wnext = false;
    }
    if (reset_decom)
        term->alt_om = term->dec_om = conf_get_bool(term->conf, CONF_dec_om);
    if (reset_bce) {
        term->use_bce = conf_get_bool(term->conf, CONF_bce);
        set_erase_char(term);
    }
    term->sel_colour = conf_get_int(term->conf, CONF_sel_colour);
    if (reset_tblink) {
        term->blink_is_real = conf_get_bool(term->conf, CONF_blinktext);
    }
    if (reset_charclass)
        for (i = 0; i < 256; i++)
            term->wordness[i] = conf_get_int_int(term->conf, CONF_wordness, i);

    if (conf_get_bool(term->conf, CONF_no_alt_screen))
        swap_screen(term, 0, false, false);
    if (conf_get_bool(term->conf, CONF_no_remote_charset)) {
        term->cset_attr[0] = term->cset_attr[1] = CSET_ASCII;
        term->sco_acs = term->alt_sco_acs = 0;
        term->utf = false;
    }
    if (!conf_get_str(term->conf, CONF_printer)) {
        term_print_finish(term);
    }
    if (palette_changed)
        term_notify_palette_changed(term);
    term->cblink_delay = CBLINK_DELAY;
    term_copy_stuff_from_conf(term);
#ifdef MOD_PERSO
    /* the host's titles kept; the configured ones and the combination
     * follow the new settings */
    term_titles_expand(term);
    term_titles_compute(term, false);
#endif
    term_schedule_tblink(term);
    term_schedule_cblink(term);
    term_update_raw_mouse_mode(term);
}

/*
 * Clear the scrollback.
 */
void term_clrsb(Terminal *term)
{
    unsigned char *line;
    int i;

    /*
     * Scroll forward to the current screen, if we were back in the
     * scrollback somewhere until now.
     */
    term->disptop = 0;
#ifdef MOD_PERSO
    kitty_below_drop(term);            /* KiTTY: the kept rows go as well */
#endif

    /*
     * Clear the actual scrollback.
     */
#ifdef MOD_PERSO
    /* KiTTY: kitty graphics - the screen keeps its line numbers, the
     * placements that were in the scrollback go */
    kitty_gfx_sb_cleared(term, count234(term->scrollback));
#endif
    while ((line = delpos234(term->scrollback, 0)) != NULL) {
#ifdef KITTY_SB_DEFER
        /* KiTTY: an entry may be an uncompressed line (see sb_forget) */
        free_compressed_line((compressed_scrollback_line *)line);
#else
        sfree(line);            /* this is compressed data, not a termline */
#endif
    }
#ifdef KITTY_SB_DEFER
    term->sb_raw_lines = term->sb_raw_cells = 0;
#endif
#ifdef MOD_PERSO
    fm_clear(term);                    /* KiTTY: no scrollback, no marks */
    kitty_search_relaid(term);         /* KiTTY: the search starts over */
#endif

    /*
     * When clearing the scrollback, we also truncate any termlines on
     * the current screen which have remembered data from a previous
     * larger window size. Rationale: clearing the scrollback is
     * sometimes done to protect privacy, so the user intention is
     * specifically that we should not retain evidence of what
     * previously happened in the terminal, and that ought to include
     * evidence to the right as well as evidence above.
     */
    for (i = 0; i < term->rows; i++)
        check_line_size(term, scrlineptr(i));

    /*
     * That operation has invalidated the selection, if it overlapped
     * the scrollback at all.
     */
    if (term->selstate != NO_SELECTION && term->selstart.y < 0)
        deselect(term);

    /*
     * There are now no lines of real scrollback which can be pulled
     * back into the screen by a resize, and no lines of the alternate
     * screen which should be displayed as if part of the scrollback.
     */
    term->tempsblines = 0;
    term->alt_sblines = 0;

    /*
     * The scrollbar will need updating to reflect the new state of
     * the world.
     */
    term->win_scrollbar_update_pending = true;
    term_schedule_update(term);
}

const optionalrgb optionalrgb_none = {0, 0, 0, 0};
const ulattr ulattr_none = {0, 0, 0, 0};   /* KiTTY: plain underline, text colour */

void term_setup_window_titles(Terminal *term, const char *title_hostname)
{
#ifdef MOD_PERSO
    /* A connection (re)starts: the host's titles of the last one are gone,
     * the window-only title stays. */
    sfree(term->title_hostname);
    term->title_hostname = title_hostname ? dupstr(title_hostname) : NULL;
    sfree(term->host_title);
    term->host_title = NULL;
    sfree(term->host_icon_title);
    term->host_icon_title = NULL;
    term_titles_expand(term);
    term_titles_compute(term, true);
#else
    const char *conf_title = conf_get_str(term->conf, CONF_wintitle);
    sfree(term->window_title);
    sfree(term->icon_title);
    if (*conf_title) {
#ifdef MOD_PERSO
        term->window_title = kitty_expand_wintitle(conf_title, title_hostname,
                                                   term->conf);
#else
        term->window_title = dupstr(conf_title);
#endif
        term->icon_title = dupstr(term->window_title);
    } else {
        if (title_hostname && *title_hostname)
            term->window_title = dupcat(title_hostname, " - ", appname);
        else
            term->window_title = dupstr(appname);
        term->icon_title = dupstr(term->window_title);
    }
    term->wintitle_codepage = term->icontitle_codepage = DEFAULT_CODEPAGE;
    term->win_title_pending = true;
    term->win_icon_title_pending = true;
#endif
}

#ifdef MOD_PERSO
/* KiTTY colour-scheme reports (private mode 2031): is the default
 * background dark? The perceptual weighting kitty_theme.c uses, below
 * mid-grey. */
static bool term_bg_is_dark(Terminal *term)
{
    rgb c = term->palette[OSC4_COLOUR_bg];
    return (c.r * 299 + c.g * 587 + c.b * 114) / 1000 < 128;
}

/* CSI ? 997 ; 1 n (dark) or ; 2 n (light): the answer to CSI ? 996 n, and
 * the unsolicited report while mode 2031 is set. Straight to the backend
 * like the other KiTTY replies, see kitty_term_send_reply(). */
static void term_colour_scheme_report(Terminal *term)
{
    char rep[24];
    snprintf(rep, sizeof(rep), "\033[?997;%dn", term_bg_is_dark(term) ? 1 : 2);
    kitty_term_send_reply(term, rep, strlen(rep));
}
#endif

static void palette_rebuild(Terminal *term)
{
    unsigned min_changed = OSC4_NCOLOURS, max_changed = 0;

    if (term->win_palette_pending) {
        /* Possibly extend existing range. */
        min_changed = term->win_palette_pending_min;
        max_changed = term->win_palette_pending_limit - 1;
    } else {
        /* Start with empty range. */
        min_changed = OSC4_NCOLOURS;
        max_changed = 0;
    }

    for (unsigned i = 0; i < OSC4_NCOLOURS; i++) {
        rgb new_value;
        bool found = false;

        for (unsigned j = lenof(term->subpalettes); j-- > 0 ;) {
            if (term->subpalettes[j].present[i]) {
                new_value = term->subpalettes[j].values[i];
                found = true;
                break;
            }
        }

        assert(found);    /* we expect SUBPAL_CONF to always be set */

        if (new_value.r != term->palette[i].r ||
            new_value.g != term->palette[i].g ||
            new_value.b != term->palette[i].b) {
            term->palette[i] = new_value;
            if (min_changed > i)
                min_changed = i;
            if (max_changed < i)
                max_changed = i;
        }
    }

    if (min_changed <= max_changed) {
        /*
         * At least one colour changed (or we had an update scheduled
         * already). Schedule a redraw event to pass the result back
         * to the TermWin. This also requires invalidating the rest
         * of the window, because usually all the text will need
         * redrawing in the new colours.
         * (If there was an update pending and this palette rebuild
         * didn't actually change anything, we'll harmlessly reinforce
         * the existing update request.)
         */
        term->win_palette_pending = true;
        term->win_palette_pending_min = min_changed;
        term->win_palette_pending_limit = max_changed + 1;
        term_invalidate(term);
    }

#ifdef MOD_PERSO
    /* KiTTY: every palette change (Change Settings, the platform's
     * overrides, OSC P) ends here. The verdict is kept whatever the mode,
     * and reported only when it flips while mode 2031 is set. */
    {
        int dark = term_bg_is_dark(term) ? 1 : 0;
        bool flipped = term->bg_dark >= 0 && term->bg_dark != dark;
        term->bg_dark = dark;
        if (flipped && term->colour_scheme_reports)
            term_colour_scheme_report(term);
    }
#endif
}

/*
 * Rebuild the palette from configuration and platform colours.
 * If 'keep_overrides' set, any escape-sequence-specified overrides will
 * remain in place.
 */
static void palette_reset(Terminal *term, bool keep_overrides)
{
    for (unsigned i = 0; i < OSC4_NCOLOURS; i++)
        term->subpalettes[SUBPAL_CONF].present[i] = true;

    /*
     * Copy all the palette information out of the Conf.
     */
    for (unsigned i = 0; i < CONF_NCOLOURS; i++) {
        rgb *col = &term->subpalettes[SUBPAL_CONF].values[
            colour_indices_conf_to_osc4[i]];
        col->r = conf_get_int_int(term->conf, CONF_colours, i*3+0);
        col->g = conf_get_int_int(term->conf, CONF_colours, i*3+1);
        col->b = conf_get_int_int(term->conf, CONF_colours, i*3+2);
    }

    /*
     * Directly invent the rest of the xterm-256 colours.
     */
    for (unsigned i = 0; i < 216; i++) {
        rgb *col = &term->subpalettes[SUBPAL_CONF].values[i + 16];
        int r = i / 36, g = (i / 6) % 6, b = i % 6;
        col->r = r ? r * 40 + 55 : 0;
        col->g = g ? g * 40 + 55 : 0;
        col->b = b ? b * 40 + 55 : 0;
    }
    for (unsigned i = 0; i < 24; i++) {
        rgb *col = &term->subpalettes[SUBPAL_CONF].values[i + 232];
        int shade = i * 10 + 8;
        col->r = col->g = col->b = shade;
    }

    /*
     * Re-fetch any OS-local overrides.
     */
    for (unsigned i = 0; i < OSC4_NCOLOURS; i++)
        term->subpalettes[SUBPAL_PLATFORM].present[i] = false;
    win_palette_get_overrides(term->win, term);

    if (!keep_overrides) {
        /*
         * Get rid of all escape-sequence configuration.
         */
        for (unsigned i = 0; i < OSC4_NCOLOURS; i++)
            term->subpalettes[SUBPAL_SESSION].present[i] = false;
    }

    /*
     * Rebuild the composite palette.
     */
    palette_rebuild(term);
}

void term_palette_override(Terminal *term, unsigned osc4_index, rgb rgb)
{
    /*
     * We never expect to be called except as re-entry from our own
     * call to win_palette_get_overrides above, so we need not mess
     * about calling palette_rebuild.
     */
    term->subpalettes[SUBPAL_PLATFORM].present[osc4_index] = true;
    term->subpalettes[SUBPAL_PLATFORM].values[osc4_index] = rgb;
}

/*
 * Initialise the terminal.
 */
Terminal *term_init(Conf *myconf, struct unicode_data *ucsdata, TermWin *win)
{
    Terminal *term;

    /*
     * Allocate a new Terminal structure and initialise the fields
     * that need it.
     */
    term = snew(Terminal);
    memset(term, 0, sizeof(Terminal));
    term->win = win;
    term->ucsdata = ucsdata;
    term->conf = conf_copy(myconf);
    term->compatibility_level = TM_PUTTY;
    strcpy(term->id_string, "\033[?6c");
    bufchain_init(&term->inbuf);
    bufchain_init(&term->printer_buf);
    term->has_focus = true;
    term->termstate = TOPLEVEL;
    term->selstate = NO_SELECTION;
    term->answerback = strbuf_new();

    /* KiTTY: the OSC accumulation buffer is heap-allocated and grows on demand
     * (see terminal.h). Start at the size upstream uses as its fixed maximum;
     * the +1 is the room a terminating NUL always has. */
    term->osc_strsize = OSC_STR_MAX + 1;
    term->osc_string = snewn(term->osc_strsize, char);
    term->osc_str_limit = OSC_STR_MAX;

    term_copy_stuff_from_conf(term);

    deselect(term);
    term->rows = term->cols = -1;
    power_on(term, true);
    term->attr_mask = 0xffffffff;

    /* FULL-TERMCHAR */
    term->basic_erase_char.chr = CSET_ASCII | ' ';
    term->basic_erase_char.attr = ATTR_DEFAULT;
    term->basic_erase_char.truecolour.fg = optionalrgb_none;
    term->basic_erase_char.truecolour.bg = optionalrgb_none;
    term->basic_erase_char.truecolour.ul = ulattr_none;
    term->basic_erase_char.link = 0;   /* KiTTY OSC 8: erasing links nothing */
    term->erase_char = term->basic_erase_char;

    /* TermWin implementations will typically extend these with
     * clipboard ids they know about */
    term->mouse_select_clipboards[0] = CLIP_LOCAL;
    term->n_mouse_select_clipboards = 1;
    term->mouse_paste_clipboard = CLIP_NULL;

    term->trusted = true;

    term->window_title = dupstr("");
    term->icon_title = dupstr("");
    term->wintitle_codepage = term->icontitle_codepage = DEFAULT_CODEPAGE;
#ifdef MOD_PERSO
    term->cfg_title = dupstr("");
    term->cfg_icon_title = dupstr("");
    term->host_title = term->host_icon_title = NULL;
    term->host_title_codepage = term->host_icon_title_codepage =
        DEFAULT_CODEPAGE;
    term->wonly_title = NULL;
    term->title_hostname = NULL;
#endif

    term->win_resize_pending = WIN_RESIZE_NO;
#ifdef MOD_PERSO
    term->resize_grace = false;
    term->resize_grace_since = 0;
#endif

    term->bidi_ctx = bidi_new_context();

#ifdef MOD_PERSO
    term->bg_dark = -1;                /* KiTTY: the first palette only judges */
#endif
    palette_reset(term, false);

    return term;
}

void term_free(Terminal *term)
{
    compressed_scrollback_line *cline;
    termline *line;
    struct beeptime *beep;
    int i;

#ifdef MOD_FAR2L
    kitty_far2l_images_free(term);     /* KiTTY: far2l images */
#endif
#ifdef MOD_PERSO
    kitty_gfx_free(term);              /* KiTTY: kitty graphics */
    kitty_search_destroy(term);        /* KiTTY: the scrollback search */
#endif
    while ((cline = delpos234(term->scrollback, 0)) != NULL)
        free_compressed_line(cline);
    freetree234(term->scrollback);
    while ((line = delpos234(term->screen, 0)) != NULL)
        freetermline(line);
    freetree234(term->screen);
    while ((line = delpos234(term->alt_screen, 0)) != NULL)
        freetermline(line);
    freetree234(term->alt_screen);
    if (term->disptext) {
        for (i = 0; i < term->rows; i++)
            freetermline(term->disptext[i]);
    }
    sfree(term->disptext);
#ifdef MOD_PERSO
    kitty_below_drop(term);            /* KiTTY: the rows a shrink kept */
    sfree(term->kitty_below);
    sfree(term->fm_lines);             /* KiTTY: the mark strip's list */
    sfree(term->im_marks);             /* KiTTY: the command columns */
#endif
    while (term->beephead) {
        beep = term->beephead;
        term->beephead = beep->next;
        sfree(beep);
    }
    bufchain_clear(&term->inbuf);
    if (term->print_job)
        printer_finish_job(term->print_job);
    bufchain_clear(&term->printer_buf);
    sfree(term->paste_buffer);
    sfree(term->ltemp);
    sfree(term->wcFrom);
    sfree(term->wcTo);
    sfree(term->osc_string);
#ifdef MOD_PERSO
    kitty_links_free(term);
    kitty_ctx3008_free(term);   /* OSC 3008 contexts */
    sfree(term->kd_full);
    sfree(term->kd_blink);
    sfree(term->kd_x0);
    sfree(term->kd_x1);
    /* KiTTY: the OSC 5522 approvals table. The passwords are wiped rather than
     * merely freed - they are the token a program is recognised by. */
    for (i = 0; i < OSC5522_MAX_APPROVALS; i++) {
        if (term->osc5522_pw[i]) {
            smemclr(term->osc5522_pw[i], strlen(term->osc5522_pw[i]));
            sfree(term->osc5522_pw[i]);
        }
        sfree(term->osc5522_pw_name[i]);
    }
    /* KiTTY: an open write confirmation box closes as No, and the writes and
     * the read that waited for it are wiped. */
    kitty_osc52_write_confirm_end(term);
    osc52_write_held_drop(term);
    /* the read box the same way */
    kitty_osc52_read_confirm_end(term);
    osc52_read_wait_drop(term);
    osc5522_write_reset(term);
    if (term->osc5522_paste_pw) {
        smemclr(term->osc5522_paste_pw, strlen(term->osc5522_paste_pw));
        sfree(term->osc5522_paste_pw);
    }
    /* KiTTY: OSC 5113 file-transfer sessions (partial files are deleted). */
    kitty_transfer_free(term);
    /* KiTTY: notifications from the host (a pending notice, its timer). */
    kitty_hostnotify_term_free(term);
#endif
#ifdef MOD_FAR2L
    /* KiTTY: an open far2l permission box closes unanswered; what waited for
     * it and a half-done chunked upload are wiped. */
    far2l_reset_state(term);
#endif
    strbuf_free(term->answerback);

    for (i = 0; i < term->bidi_cache_size; i++) {
        sfree(term->pre_bidi_cache[i].chars);
        sfree(term->post_bidi_cache[i].chars);
        sfree(term->post_bidi_cache[i].forward);
        sfree(term->post_bidi_cache[i].backward);
    }
    sfree(term->pre_bidi_cache);
    sfree(term->post_bidi_cache);

    sfree(term->tabs);

    expire_timer_context(term);
    delete_callbacks_for_context(term);

    conf_free(term->conf);

    sfree(term->last_selected_text);
    sfree(term->last_selected_attr);
    sfree(term->last_selected_tc);

    sfree(term->window_title);
    sfree(term->icon_title);
#ifdef MOD_PERSO
    sfree(term->cfg_title);
    sfree(term->cfg_icon_title);
    sfree(term->host_title);
    sfree(term->host_icon_title);
    sfree(term->wonly_title);
    sfree(term->title_hostname);
#endif

    bidi_free_context(term->bidi_ctx);

    /* In case a term_userpass_state is still around */
    if (term->userpass_state)
        term_userpass_state_free(term->userpass_state);

    freetermline(term->preedit_termline);

    sfree(term);
}

void term_set_trust_status(Terminal *term, bool trusted)
{
    term->trusted = trusted;
}

void term_get_cursor_position(Terminal *term, int *x, int *y)
{
    *x = term->curs.x;
    *y = term->curs.y;
}

/*
 * Set up the terminal for a given size.
 */
void term_size(Terminal *term, int newrows, int newcols, int newsavelines)
{
    tree234 *newalt;
    termline **newdisp, *line;
    int i, j, oldrows = term->rows;
    int sblen;
    int save_alt_which = term->alt_which;
#ifdef MOD_PERSO
    bool keepview;
    int viewtop = 0;
    term->shift_state = 0;             /* a shift noted before is for the old grid */
    term->kd_all = true;               /* every row walked (kitty_kd_frame sizes) */
#endif

    if (newrows == term->rows && newcols == term->cols &&
        newsavelines == term->savelines)
        return;                        /* nothing to do */

    /* Behave sensibly if we're given zero (or negative) rows/cols */

    if (newrows < 1) newrows = 1;
    if (newcols < 1) newcols = 1;

#ifdef MOD_PERSO
    /* Synchronized output: the held frame no longer fits the new size. */
    term_sync_release(term);

    /* A view scrolled back on the main screen must keep showing the same
     * top line. Remember that line's index in the combined scrollback +
     * screen list before swap_screen, whose display event resets disptop
     * when "reset scrollback on display activity" is on. The loops below
     * only move lines between screen and scrollback, so the index survives
     * apart from lines dropped off the front. A view at the bottom (disptop
     * 0) keeps following the bottom; the alternate screen is not tracked
     * because it is rebuilt below anyway. */
    keepview = (term->disptop != 0 && !save_alt_which && term->rows != -1);
    if (keepview)
        viewtop = count234(term->scrollback) + term->disptop;
#endif

#ifdef MOD_PERSO
    /* KiTTY: rows kept below the cursor by an earlier shrink belong to this
     * width and to the main screen in front: otherwise they go */
    if (save_alt_which || newcols != term->cols)
        kitty_below_drop(term);
#endif
    deselect(term);
    swap_screen(term, 0, false, false);

    term->alt_t = term->marg_t = 0;
    term->alt_b = term->marg_b = newrows - 1;

    if (term->rows == -1) {
        term->scrollback = newtree234(NULL);
        term->screen = newtree234(NULL);
        term->tempsblines = 0;
        term->rows = 0;
    }
#ifdef MOD_PERSO
    /* KiTTY: a new width joins the wrapped rows and cuts them again
     * (kitty_reflow.c), at the old row count; the rows are then moved
     * below as before. The remembered top line moves with its text. */
    if (term->rewrap && newcols != term->cols && term->cols > 0 &&
        term->rows > 0)
        kitty_reflow(term, newcols, keepview ? &viewtop : NULL);
#endif

    /*
     * Resize the screen and scrollback. We only need to shift
     * lines around within our data structures, because lineptr()
     * will take care of resizing each individual line if
     * necessary. So:
     *
     *  - If the new screen is longer, we shunt lines in from temporary
     *    scrollback if possible, otherwise we add new blank lines at
     *    the bottom.
     *
     *  - If the new screen is shorter, we remove any blank lines at
     *    the bottom if possible, otherwise shunt lines above the cursor
     *    to scrollback if possible, otherwise delete lines below the
     *    cursor.
     *
     *  - Then, if the new scrollback length is less than the
     *    amount of scrollback we actually have, we must throw some
     *    away.
     */
    sblen = count234(term->scrollback);
    /* Do this loop to expand the screen if newrows > rows */
    assert(term->rows == count234(term->screen));
    while (term->rows < newrows) {
        if (term->tempsblines > 0) {
            compressed_scrollback_line *cline;
            /* Insert a line from the scrollback at the top of the screen. */
            assert(sblen >= term->tempsblines);
            cline = delpos234(term->scrollback, --sblen);
#ifdef KITTY_SB_DEFER
            sb_forget(term, cline);
#endif
            line = decompressline_and_free(cline);
            line->temporary = false;   /* reconstituted line is now real */
            term->tempsblines -= 1;
            addpos234(term->screen, line, 0);
            term->curs.y += 1;
            term->savecurs.y += 1;
            term->alt_y += 1;
            term->alt_savecurs.y += 1;
        } else {
#ifdef MOD_PERSO
            /* KiTTY: a row an earlier shrink kept below the cursor comes
             * back first (lineptr fits its width as for any line) */
            if (term->kitty_nbelow > 0)
                line = term->kitty_below[--term->kitty_nbelow];
            else
#endif
            /* Add a new blank line at the bottom of the screen. */
            line = newtermline(term, newcols, false);
            addpos234(term->screen, line, count234(term->screen));
        }
        term->rows += 1;
    }
    /* Do this loop to shrink the screen if newrows < rows */
    while (term->rows > newrows) {
        if (term->curs.y < term->rows - 1) {
            /* delete bottom row, unless it contains the cursor */
            line = delpos234(term->screen, term->rows - 1);
#ifdef MOD_PERSO
            /* KiTTY: kept, not freed - the grow puts it back. Upstream
             * PuTTY frees it, so a window made small and large again lost
             * every row below the cursor. */
            if (!save_alt_which) {
                sgrowarray(term->kitty_below, term->kitty_belowsize,
                           term->kitty_nbelow);
                term->kitty_below[term->kitty_nbelow++] = line;
            } else
#endif
            freetermline(line);
#ifdef MOD_PERSO
            /* KiTTY: kitty graphics on the deleted row are deleted with it */
            kitty_gfx_row_deleted(term, term->gfx_sb_base + sblen +
                                  term->rows - 1);
#endif
        } else {
            /* push top row to scrollback */
            line = delpos234(term->screen, 0);
            addpos234(term->scrollback, compressline_and_free(line), sblen++);
            term->tempsblines += 1;
            term->curs.y -= 1;
            term->savecurs.y -= 1;
            term->alt_y -= 1;
            term->alt_savecurs.y -= 1;
        }
        term->rows -= 1;
    }
    assert(term->rows == newrows);
    assert(count234(term->screen) == newrows);

    /* Delete any excess lines from the scrollback. */
    while (sblen > newsavelines) {
#ifdef KITTY_SB_DEFER
        /* KiTTY: an entry may be an uncompressed line (see sb_forget) */
        compressed_scrollback_line *c = delpos234(term->scrollback, 0);
        sb_forget(term, c);
        free_compressed_line(c);
#else
        line = delpos234(term->scrollback, 0);
        sfree(line);
#endif
        sblen--;
#ifdef MOD_PERSO
        viewtop--;
        term->gfx_sb_base++;           /* KiTTY: kitty graphics - entry 0 went */
#endif
    }
    if (sblen < term->tempsblines)
        term->tempsblines = sblen;
    assert(count234(term->scrollback) <= newsavelines);
    assert(count234(term->scrollback) >= term->tempsblines);
#ifdef MOD_PERSO
    term->fm_rebuild = true;           /* KiTTY: lines moved, rescan the marks */
    term->im_count = 0;                /* KiTTY: the command columns are stale */
    term->prompt_rec = TERM_PROMPT_UNKNOWN;   /* KiTTY: the recorded prompt too */
    /* KiTTY: kitty graphics - the screen rows that moved to or from the
     * scrollback kept their absolute numbers (row 0 is the base plus the
     * scrollback count), so only what fell off the top goes; the alternate
     * screen is rebuilt blank below. */
    kitty_gfx_sb_trimmed(term);
    kitty_gfx_alt_cleared(term, false);
#endif
    term->disptop = 0;

    /* Make a new displayed text buffer. */
    newdisp = snewn(newrows, termline *);
    for (i = 0; i < newrows; i++) {
        newdisp[i] = newtermline(term, newcols, false);
        for (j = 0; j < newcols; j++)
            newdisp[i]->chars[j].attr = ATTR_INVALID;
    }
    if (term->disptext) {
        for (i = 0; i < oldrows; i++)
            freetermline(term->disptext[i]);
    }
    sfree(term->disptext);
    term->disptext = newdisp;

    /* Make a new alternate screen. */
    newalt = newtree234(NULL);
    for (i = 0; i < newrows; i++) {
        line = newtermline(term, newcols, true);
        addpos234(newalt, line, i);
    }
    if (term->alt_screen) {
        while (NULL != (line = delpos234(term->alt_screen, 0)))
            freetermline(line);
        freetree234(term->alt_screen);
    }
    term->alt_screen = newalt;
    term->alt_sblines = 0;

    term->tabs = sresize(term->tabs, newcols, unsigned char);
    {
        int i;
        for (i = (term->cols > 0 ? term->cols : 0); i < newcols; i++)
            term->tabs[i] = (i % 8 == 0 ? true : false);
    }

    /* Check that the cursor positions are still valid. */
    if (term->savecurs.y < 0)
        term->savecurs.y = 0;
    if (term->savecurs.y >= newrows)
        term->savecurs.y = newrows - 1;
    if (term->savecurs.x >= newcols)
        term->savecurs.x = newcols - 1;
    if (term->alt_savecurs.y < 0)
        term->alt_savecurs.y = 0;
    if (term->alt_savecurs.y >= newrows)
        term->alt_savecurs.y = newrows - 1;
    if (term->alt_savecurs.x >= newcols)
        term->alt_savecurs.x = newcols - 1;
    if (term->curs.y < 0)
        term->curs.y = 0;
    if (term->curs.y >= newrows)
        term->curs.y = newrows - 1;
    if (term->curs.x >= newcols)
        term->curs.x = newcols - 1;
    if (term->alt_y < 0)
        term->alt_y = 0;
    if (term->alt_y >= newrows)
        term->alt_y = newrows - 1;
    if (term->alt_x >= newcols)
        term->alt_x = newcols - 1;
    term->alt_x = term->alt_y = 0;
    term->wrapnext = false;
    term->alt_wnext = false;

    term->rows = newrows;
    term->cols = newcols;
    term->savelines = newsavelines;
#ifdef MOD_PERSO
    /* KiTTY: the search's hits again - only here, with the display
     * buffer rebuilt: its repaint walks disptext with term->rows, which
     * the loops above already grew. */
    kitty_search_relaid(term);
#endif

    swap_screen(term, save_alt_which, false, false);

#ifdef MOD_PERSO
    /* Restore the remembered top line, after the swap_screen above has
     * had its display event. */
    if (keepview) {
        term->disptop = viewtop - sblen;
        if (term->disptop < -sblen)
            term->disptop = -sblen;
        if (term->disptop > 0)
            term->disptop = 0;
    }
    /* Start the grace period during which display activity leaves the
     * view alone (see seen_disp_event). */
    term->resize_grace = true;
    term->resize_grace_since = GETTICKCOUNT();
#endif

    term->win_scrollbar_update_pending = true;
    term_schedule_update(term);
    if (term->backend)
        backend_size(term->backend, term->cols, term->rows);
}

void term_resize_request_completed(Terminal *term)
{
    assert(term->win_resize_pending == WIN_RESIZE_AWAIT_REPLY);
    term->win_resize_pending = WIN_RESIZE_NO;
    queue_toplevel_callback(term_out_cb, term);
}

/*
 * Hand a backend to the terminal, so it can be notified of resizes.
 */
void term_provide_backend(Terminal *term, Backend *backend)
{
    term->backend = backend;
    if (term->userpass_state)
        term_userpass_state_free(term->userpass_state);
    if (term->backend && term->cols > 0 && term->rows > 0)
        backend_size(term->backend, term->cols, term->rows);
}

/* Find the bottom line on the screen that has any content.
 * If only the top line has content, returns 0.
 * If no lines have content, return -1.
 */
static int find_last_nonempty_line(Terminal *term, tree234 *screen)
{
    int i;
    for (i = count234(screen) - 1; i >= 0; i--) {
        termline *line = index234(screen, i);
        int j;
        for (j = 0; j < line->cols; j++)
            if (!termchars_equal(&line->chars[j], &term->erase_char))
                break;
        if (j != line->cols) break;
    }
    return i;
}

/*
 * Swap screens. If `reset' is true and we have been asked to
 * switch to the alternate screen, we must bring most of its
 * configuration from the main screen and erase the contents of the
 * alternate screen completely. (This is even true if we're already
 * on it! Blame xterm.)
 */
static void swap_screen(Terminal *term, int which,
                        bool reset, bool keep_cur_pos)
{
    int t;
    bool bt;
    pos tp;
    truecolour ttc;
    tree234 *ttr;

    if (!which)
        reset = false;                 /* do no weird resetting if which==0 */
#ifdef MOD_PERSO
    term->kd_all = true;               /* KiTTY: the other screen, every row */
    if (!which)
        kitty_search_relaid(term);     /* KiTTY: the main screen's hits again */
#endif

    if (which != term->alt_which) {
        if (term->erase_to_scrollback && term->alt_screen &&
            term->alt_which && term->disptop < 0) {
            /*
             * We're swapping away from the alternate screen, so some
             * lines are about to vanish from the virtual scrollback.
             * Adjust disptop by that much, so that (if we're not
             * resetting the scrollback anyway on a display event) the
             * current scroll position still ends up pointing at the
             * same text.
             */
            term->disptop += term->alt_sblines;
            if (term->disptop > 0)
                term->disptop = 0;
        }

#ifdef MOD_PERSO
        /* KiTTY: kitty graphics - the alternate screen's placements live
         * only while it is shown: entering it starts blank, leaving it
         * takes them away (the main screen's keep their anchors). */
        kitty_gfx_alt_cleared(term, true);
#endif
        term->alt_which = which;
#ifdef MOD_PERSO
        term_ctx3008_screen_swapped(term);  /* KiTTY: the breadcrumb hides on it */
#endif

        ttr = term->alt_screen;
        term->alt_screen = term->screen;
        term->screen = ttr;
        term->alt_sblines = (
            term->alt_screen ?
            find_last_nonempty_line(term, term->alt_screen) + 1 : 0);
        t = term->curs.x;
        if (!reset && !keep_cur_pos)
            term->curs.x = term->alt_x;
        term->alt_x = t;
        t = term->curs.y;
        if (!reset && !keep_cur_pos)
            term->curs.y = term->alt_y;
        term->alt_y = t;
        t = term->marg_t;
        if (!reset) term->marg_t = term->alt_t;
        term->alt_t = t;
        t = term->marg_b;
        if (!reset) term->marg_b = term->alt_b;
        term->alt_b = t;
        bt = term->dec_om;
        if (!reset) term->dec_om = term->alt_om;
        term->alt_om = bt;
        bt = term->wrap;
        if (!reset) term->wrap = term->alt_wrap;
        term->alt_wrap = bt;
        bt = term->wrapnext;
        if (!reset) term->wrapnext = term->alt_wnext;
        term->alt_wnext = bt;
        bt = term->insert;
        if (!reset) term->insert = term->alt_ins;
        term->alt_ins = bt;
        t = term->cset;
        if (!reset) term->cset = term->alt_cset;
        term->alt_cset = t;
        bt = term->utf;
        if (!reset) term->utf = term->alt_utf;
        term->alt_utf = bt;
        t = term->sco_acs;
        if (!reset) term->sco_acs = term->alt_sco_acs;
        term->alt_sco_acs = t;

        tp = term->savecurs;
        if (!reset)
            term->savecurs = term->alt_savecurs;
        term->alt_savecurs = tp;
        t = term->save_cset;
        if (!reset)
            term->save_cset = term->alt_save_cset;
        term->alt_save_cset = t;
        t = term->save_csattr;
        if (!reset)
            term->save_csattr = term->alt_save_csattr;
        term->alt_save_csattr = t;
        t = term->save_attr;
        if (!reset)
            term->save_attr = term->alt_save_attr;
        term->alt_save_attr = t;
        ttc = term->save_truecolour;
        if (!reset)
            term->save_truecolour = term->alt_save_truecolour;
        term->alt_save_truecolour = ttc;
        bt = term->save_utf;
        if (!reset)
            term->save_utf = term->alt_save_utf;
        term->alt_save_utf = bt;
        bt = term->save_wnext;
        if (!reset)
            term->save_wnext = term->alt_save_wnext;
        term->alt_save_wnext = bt;
        t = term->save_sco_acs;
        if (!reset)
            term->save_sco_acs = term->alt_save_sco_acs;
        term->alt_save_sco_acs = t;

        if (term->erase_to_scrollback && term->alt_screen &&
            term->alt_which && term->disptop < 0) {
            /*
             * Inverse of the adjustment at the top of this function.
             * This time, we're swapping _to_ the alternate screen, so
             * some lines are about to _appear_ in the virtual
             * scrollback, and we adjust disptop in the other
             * direction.
             *
             * Both these adjustments depend on the value stored in
             * term->alt_sblines while the alt screen is selected,
             * which is why we had to do one _before_ switching away
             * from it and the other _after_ switching to it.
             */
            term->disptop -= term->alt_sblines;
            int limit = -sblines(term);
            if (term->disptop < limit)
                term->disptop = limit;
        }
    }

    if (reset && term->screen) {
        /*
         * Yes, this _is_ supposed to honour background-colour-erase.
         */
        erase_lots(term, false, true, true);
    }

    seen_disp_event(term);
}

/*
 * Update the scroll bar.
 */
static void update_sbar(Terminal *term)
{
    int nscroll = sblines(term);
    win_set_scrollbar(term->win, nscroll + term->rows,
                      nscroll + term->disptop, term->rows);
}

/*
 * Check whether the region bounded by the two pointers intersects
 * the scroll region, and de-select the on-screen selection if so.
 */
static void check_selection(Terminal *term, pos from, pos to)
{
    if (poslt(from, term->selend) && poslt(term->selstart, to))
        deselect(term);
}

static void clear_line(Terminal *term, termline *line)
{
    resizeline(term, line, term->cols);
    for (int i = 0; i < term->cols; i++)
        copy_termchar(line, i, &term->erase_char);
    line->lattr = LATTR_NORM;
}

static void check_trust_status(Terminal *term, termline *line)
{
    if (line->trusted != term->trusted) {
        /*
         * If we're displaying trusted output on a previously
         * untrusted line, or vice versa, we need to switch the
         * 'trusted' attribute on this terminal line, and also clear
         * all its previous contents.
         */
        clear_line(term, line);
        line->trusted = term->trusted;
    }
}

/*
 * Scroll the screen. (`lines' is +ve for scrolling forward, -ve
 * for backward.) `sb' is true if the scrolling is permitted to
 * affect the scrollback buffer.
 */
#ifdef MOD_PERSO
/*
 * KiTTY: scroll by moving pixels. scroll() notes how far one band of the
 * visible screen moved since the last frame; do_paint then asks the window
 * to move that band's pixels (kitty_term_scroll_hook) and rotates disptext
 * the same way, so the comparison redraws only the rows that came in. Only
 * with the view at the bottom (disptop 0: screen rows = display rows), one
 * band, one direction; anything else = "unusable", the ordinary full
 * comparison. The hook is NULL where no window moves pixels.
 */
bool (*kitty_term_scroll_hook)(TermWin *win, int top, int bot, int lines);

static void kitty_shift_note(Terminal *term, int top, int bot, int lines)
{
    if (lines == 0 || term->shift_state < 0)
        return;
    if (term->disptop != 0) {
        term->shift_state = -1;
        return;
    }
    if (term->shift_state == 0) {
        term->shift_state = 1;
        term->shift_top = top;
        term->shift_bot = bot;
        term->shift_lines = lines;
    } else if (term->shift_top == top && term->shift_bot == bot &&
               (term->shift_lines > 0) == (lines > 0)) {
        term->shift_lines += lines;
    } else
        term->shift_state = -1;
}

/* At the top of do_paint: move the pixels, then disptext. */
static void kitty_shift_apply(Terminal *term)
{
    int top = term->shift_top, bot = term->shift_bot, n = term->shift_lines;
    int band = bot - top + 1, i, j, k;
    bool usable = term->shift_state == 1;
    bool moved = term->shift_state != 0;
    term->shift_state = 0;
    if (!usable || !kitty_term_scroll_hook || top < 0 || bot >= term->rows ||
        band < 2 || n == 0 || n >= band || -n >= band ||
        !kitty_term_scroll_hook(term->win, top, bot, n)) {
        /* rows moved and their pixels did not: every row is compared, not
         * only the marked ones (kitty_kd_*) */
        if (moved)
            term->kd_all = true;
        return;
    }
    if (n > 0) {
        /* content moved up: row r shows what row r + n showed */
        for (k = 0; k < n; k++) {
            termline *first = term->disptext[top];
            for (i = top; i < bot; i++)
                term->disptext[i] = term->disptext[i + 1];
            term->disptext[bot] = first;
        }
        for (i = bot - n + 1; i <= bot; i++)
            for (j = 0; j < term->cols; j++)
                term->disptext[i]->chars[j].attr |= ATTR_INVALID;
    } else {
        for (k = 0; k < -n; k++) {
            termline *last = term->disptext[bot];
            for (i = bot; i > top; i--)
                term->disptext[i] = term->disptext[i - 1];
            term->disptext[top] = last;
        }
        for (i = top; i < top - n; i++)
            for (j = 0; j < term->cols; j++)
                term->disptext[i]->chars[j].attr |= ATTR_INVALID;
    }
}
#endif

static void scroll(Terminal *term, int topline, int botline,
                   int lines, bool sb)
{
    termline *line;
    int seltop, scrollwinsize;
#ifdef MOD_PERSO
    /* KiTTY: kitty graphics - the top row's number and the move asked for,
     * read before the loops change either (kitty_gfx_scrolled at the end) */
    long gfx_before = term->gfx ? kitty_gfx_top_abs(term) : 0;
    int gfx_lines = lines;
#endif

    if (topline != 0 || term->alt_which != 0)
        sb = false;

    scrollwinsize = botline - topline + 1;
#ifdef MOD_PERSO
    kitty_shift_note(term, topline, botline, lines);
    kitty_kd_scroll(term, topline, botline, lines);
#endif

    if (lines < 0) {
        lines = -lines;
        if (lines > scrollwinsize)
            lines = scrollwinsize;
        while (lines-- > 0) {
            line = delpos234(term->screen, botline);
            resizeline(term, line, term->cols);
            clear_line(term, line);
            addpos234(term->screen, line, topline);

            if (term->selstart.y >= topline && term->selstart.y <= botline) {
                term->selstart.y++;
                if (term->selstart.y > botline) {
                    term->selstart.y = botline + 1;
                    term->selstart.x = 0;
                }
            }
            if (term->selend.y >= topline && term->selend.y <= botline) {
                term->selend.y++;
                if (term->selend.y > botline) {
                    term->selend.y = botline + 1;
                    term->selend.x = 0;
                }
            }
        }
    } else {
        if (lines > scrollwinsize)
            lines = scrollwinsize;
        while (lines-- > 0) {
            line = delpos234(term->screen, topline);
#ifdef TERM_CC_DIAGS
            cc_check(line);
#endif
            if (sb && term->savelines > 0) {
                int sblen = count234(term->scrollback);
#ifdef KITTY_SB_DEFER
                termline *spare = NULL;
                bool taken;
#endif
                /*
                 * We must add this line to the scrollback. We'll
                 * remove a line from the top of the scrollback if
                 * the scrollback is full.
                 */
                if (sblen == term->savelines) {
                    compressed_scrollback_line *cline;

                    sblen--;
                    cline = delpos234(term->scrollback, 0);
#ifdef MOD_PERSO
                    fm_sb_evicted(term);   /* KiTTY: the mark strip's list */
                    kitty_search_sb_evicted(term);   /* KiTTY: the search's hits */
                    term->gfx_sb_base++;   /* KiTTY: kitty graphics - entry 0 went */
#endif
#ifdef KITTY_SB_DEFER
                    /* KiTTY: an evicted line that was never compressed
                     * becomes the new bottom line (see below) */
                    sb_forget(term, cline);
                    if (sb_is_raw(cline)) {
                        spare = ((sb_raw_line *)cline)->line;
                        sfree(cline);
                    } else
#endif
                    free_compressed_line(cline);
                } else
                    term->tempsblines += 1;

#ifdef MOD_PERSO
                /* KiTTY: a failed command's line enters the scrollback */
                fm_sb_pushed(term, sblen, line->lattr);
#endif
#ifdef KITTY_SB_DEFER
                /* KiTTY: kept uncompressed, the line itself goes to the
                 * scrollback, and the screen gets another one */
                addpos234(term->scrollback, sb_entry_for(term, line, &taken),
                          sblen);
                if (taken) {
                    line = spare ? spare : newtermline(term, term->cols, false);
                    spare = NULL;
                }
                if (spare)
                    freetermline(spare);
#else
                addpos234(term->scrollback, compressline_no_free(line), sblen);
#endif

                /* now `line' itself can be reused as the bottom line */

                /*
                 * If the user is currently looking at part of the
                 * scrollback, and they haven't enabled any options
                 * that are going to reset the scrollback as a
                 * result of this movement, then the chances are
                 * they'd like to keep looking at the same line. So
                 * we move their viewpoint at the same rate as the
                 * scroll, at least until their viewpoint hits the
                 * top end of the scrollback buffer, at which point
                 * we don't have the choice any more.
                 *
                 * Thanks to Jan Holmen Holsten for the idea and
                 * initial implementation.
                 */
                if (term->disptop > -term->savelines && term->disptop < 0)
                    term->disptop--;

                /*
                 * We've just modified the data that the terminal's
                 * scrollbar is based on, so remember to update it.
                 */
                term->win_scrollbar_update_pending = true;
            }
            resizeline(term, line, term->cols);
            clear_line(term, line);
            line->trusted = false;
            addpos234(term->screen, line, botline);

            /*
             * If the selection endpoints move into the scrollback,
             * we keep them moving until they hit the top. However,
             * of course, if the line _hasn't_ moved into the
             * scrollback then we don't do this, and cut them off
             * at the top of the scroll region.
             *
             * This applies to selstart and selend (for an existing
             * selection), and also selanchor (for one being
             * selected as we speak).
             */
            seltop = sb ? -term->savelines : topline;

            if (term->selstate != NO_SELECTION) {
                if (term->selstart.y >= seltop &&
                    term->selstart.y <= botline) {
                    term->selstart.y--;
                    if (term->selstart.y < seltop) {
                        term->selstart.y = seltop;
                        term->selstart.x = 0;
                    }
                }
                if (term->selend.y >= seltop && term->selend.y <= botline) {
                    term->selend.y--;
                    if (term->selend.y < seltop) {
                        term->selend.y = seltop;
                        term->selend.x = 0;
                    }
                }
                if (term->selanchor.y >= seltop &&
                    term->selanchor.y <= botline) {
                    term->selanchor.y--;
                    if (term->selanchor.y < seltop) {
                        term->selanchor.y = seltop;
                        term->selanchor.x = 0;
                    }
                }
            }
        }
    }

#ifdef MOD_PERSO
    if (term->gfx)                     /* KiTTY: kitty graphics follow the rows */
        kitty_gfx_scrolled(term, topline, botline, gfx_lines, gfx_before);
#endif
    seen_disp_event(term);
}

/*
 * Move the cursor to a given position, clipping at boundaries. We
 * may or may not want to clip at the scroll margin: marg_clip is 0
 * not to, 1 to disallow _passing_ the margins, and 2 to disallow
 * even _being_ outside the margins.
 */
static void move(Terminal *term, int x, int y, int marg_clip)
{
    if (x < 0)
        x = 0;
    if (x >= term->cols)
        x = term->cols - 1;
    if (marg_clip) {
        if ((term->curs.y >= term->marg_t || marg_clip == 2) &&
            y < term->marg_t)
            y = term->marg_t;
        if ((term->curs.y <= term->marg_b || marg_clip == 2) &&
            y > term->marg_b)
            y = term->marg_b;
    }
    if (y < 0)
        y = 0;
    if (y >= term->rows)
        y = term->rows - 1;
    term->curs.x = x;
    term->curs.y = y;
    term->wrapnext = false;
    seen_disp_event(term);
}

/*
 * Save or restore the cursor and SGR mode.
 */
static void save_cursor(Terminal *term, bool save)
{
    if (save) {
        term->savecurs = term->curs;
        term->save_attr = term->curr_attr;
        term->save_truecolour = term->curr_truecolour;
        term->save_cset = term->cset;
        term->save_utf = term->utf;
        term->save_wnext = term->wrapnext;
        term->save_csattr = term->cset_attr[term->cset];
        term->save_sco_acs = term->sco_acs;
    } else {
        term->curs = term->savecurs;
        /* Make sure the window hasn't shrunk since the save */
        if (term->curs.x >= term->cols)
            term->curs.x = term->cols - 1;
        if (term->curs.y >= term->rows)
            term->curs.y = term->rows - 1;

        term->curr_attr = term->save_attr;
        term->curr_truecolour = term->save_truecolour;
        term->cset = term->save_cset;
        term->utf = term->save_utf;
        term->wrapnext = term->save_wnext;
        /*
         * wrapnext might reset to False if the x position is no
         * longer at the rightmost edge.
         */
        if (term->wrapnext && term->curs.x < term->cols-1)
            term->wrapnext = false;
        term->cset_attr[term->cset] = term->save_csattr;
        term->sco_acs = term->save_sco_acs;
        set_erase_char(term);
        seen_disp_event(term);
    }
}

/*
 * This function is called before doing _anything_ which affects
 * only part of a line of text. It is used to mark the boundary
 * between two character positions, and it indicates that some sort
 * of effect is going to happen on only one side of that boundary.
 *
 * The effect of this function is to check whether a CJK
 * double-width character is straddling the boundary, and to remove
 * it and replace it with two spaces if so. (Of course, one or
 * other of those spaces is then likely to be replaced with
 * something else again, as a result of whatever happens next.)
 *
 * Also, if the boundary is at the right-hand _edge_ of the screen,
 * it implies something deliberate is being done to the rightmost
 * column position; hence we must clear LATTR_WRAPPED2.
 *
 * The input to the function is the coordinates of the _second_
 * character of the pair.
 */
static void check_boundary(Terminal *term, int x, int y)
{
    termline *ldata;

    /* Validate input coordinates, just in case. */
    if (x <= 0 || x > term->cols)
        return;

    ldata = scrlineptr(y);
    check_trust_status(term, ldata);
    check_line_size(term, ldata);
    if (x == term->cols) {
        ldata->lattr &= ~LATTR_WRAPPED2;
    } else {
        if (ldata->chars[x].chr == UCSWIDE) {
            clear_cc(ldata, x-1);
            clear_cc(ldata, x);
            ldata->chars[x-1].chr = ' ' | CSET_ASCII;
            ldata->chars[x] = ldata->chars[x-1];
            GFX_CELLS(y, y, x-1, x);   /* KiTTY: both halves changed */
        }
    }
}

/*
 * Erase a large portion of the screen: the whole screen, or the
 * whole line, or parts thereof.
 */
static void erase_lots(Terminal *term,
                       bool line_only, bool from_begin, bool to_end)
{
    pos start, end;
    bool erase_lattr;
    bool erasing_lines_from_top = false;

    if (line_only) {
        start.y = term->curs.y;
        start.x = 0;
        end.y = term->curs.y + 1;
        end.x = 0;
        erase_lattr = false;
    } else {
        start.y = 0;
        start.x = 0;
        end.y = term->rows;
        end.x = 0;
        erase_lattr = true;
    }

    /* This is the endpoint of the clearing operation that is not
     * either the start or end of the line / screen. */
    pos boundary = term->curs;

    if (!from_begin) {
        /*
         * If we're erasing from the current char to the end of
         * line/screen, then we take account of wrapnext, so as to
         * maintain the invariant that writing a printing character
         * followed by ESC[K should not overwrite the character you
         * _just wrote_. That is, when wrapnext says the cursor is
         * 'logically' at the very rightmost edge of the screen
         * instead of just before the last printing char, ESC[K should
         * do nothing at all, and ESC[J should clear the next line but
         * leave this one unchanged.
         *
         * This adjusted position will also be the position we use for
         * check_boundary (i.e. the thing we ensure isn't in the
         * middle of a double-width printing char).
         */
        if (term->wrapnext)
            incpos(boundary);

        start = boundary;
    }
    if (!to_end) {
        /*
         * If we're erasing from the start of (at least) the line _to_
         * the current position, then that is taken to mean 'inclusive
         * of the cell under the cursor', which means we don't
         * consider wrapnext at all: whether it's set or not, we still
         * clear the cell under the cursor.
         *
         * Again, that incremented boundary position is where we
         * should be careful of a straddling wide character.
         */
        incpos(boundary);
        end = boundary;
    }
    if (!from_begin || !to_end)
        check_boundary(term, boundary.x, boundary.y);
    check_selection(term, start, end);

    /* Clear screen also forces a full window redraw, just in case. */
    if (start.y == 0 && start.x == 0 && end.y == term->rows) {
        term_invalidate(term);
#ifdef MOD_PERSO
        /* KiTTY: kitty graphics - ED 2 takes the screen's images with it,
         * whether the lines are then erased or scrolled into the scrollback */
        kitty_gfx_clear_screen(term);
#endif
    }

    /* Lines scrolled away shouldn't be brought back on if the terminal
     * resizes. */
    if (start.y == 0 && start.x == 0 && end.x == 0 && erase_lattr)
        erasing_lines_from_top = true;

    if (term->erase_to_scrollback && erasing_lines_from_top) {
        /* If it's a whole number of lines, starting at the top, and
         * we're fully erasing them, erase by scrolling and keep the
         * lines in the scrollback. */
        int scrolllines = end.y;
        if (end.y == term->rows) {
            /* Shrink until we find a non-empty row.*/
            scrolllines = find_last_nonempty_line(term, term->screen) + 1;
        }
        if (scrolllines > 0)
            scroll(term, 0, scrolllines - 1, scrolllines, true);
    } else {
        termline *ldata;
#ifdef MOD_PERSO
        /* KiTTY: the cells erased, row by row: the first from start.x, the
         * last up to end.x (exclusive), those in between whole */
        if (term->gfx && term->gfx->n_cellbound > 0) {
            int y;
            for (y = start.y; y <= end.y && y < term->rows; y++) {
                int x0 = y == start.y ? start.x : 0;
                int x1 = y == end.y ? end.x - 1 : term->cols - 1;
                if (x1 > term->cols - 1)
                    x1 = term->cols - 1;
                if (x0 <= x1)
                    GFX_CELLS(y, y, x0, x1);
            }
        }
#endif
        ldata = scrlineptr(start.y);
        check_trust_status(term, ldata);
        while (poslt(start, end)) {
            check_line_size(term, ldata);
            if (start.x == term->cols) {
                if (!erase_lattr)
                    ldata->lattr &= ~(LATTR_WRAPPED | LATTR_WRAPPED2);
                else
                    ldata->lattr = LATTR_NORM;
            } else {
                copy_termchar(ldata, start.x, &term->erase_char);
            }
            if (incpos(start) && start.y < term->rows) {
                ldata = scrlineptr(start.y);
                check_trust_status(term, ldata);
            }
        }
    }

    /* After an erase of lines from the top of the screen, we shouldn't
     * bring the lines back again if the terminal enlarges (since the user or
     * application has explicitly thrown them away). */
    if (erasing_lines_from_top && !(term->alt_which))
        term->tempsblines = 0;

    seen_disp_event(term);
}

/*
 * Insert or delete characters within the current line. n is +ve if
 * insertion is desired, and -ve for deletion.
 */
static void insch(Terminal *term, int n)
{
    int dir = (n < 0 ? -1 : +1);
    int m, j;
    pos eol;
    termline *ldata;

    n = (n < 0 ? -n : n);
    if (n > term->cols - term->curs.x)
        n = term->cols - term->curs.x;
    m = term->cols - term->curs.x - n;

    /*
     * We must de-highlight the selection if it overlaps any part of
     * the region affected by this operation, i.e. the region from the
     * current cursor position to end-of-line, _unless_ the entirety
     * of the selection is going to be moved to the left or right by
     * this operation but otherwise unchanged, in which case we can
     * simply move the highlight with the text.
     */
    eol.y = term->curs.y;
    eol.x = term->cols;
    if (poslt(term->curs, term->selend) && poslt(term->selstart, eol)) {
        pos okstart = term->curs;
        pos okend = eol;
        if (dir > 0) {
            /* Insertion: n characters at EOL will be splatted. */
            okend.x -= n;
        } else {
            /* Deletion: n characters at cursor position will be splatted. */
            okstart.x += n;
        }
        if (posle(okstart, term->selstart) && posle(term->selend, okend)) {
            /* Selection is contained entirely in the interval
             * [okstart,okend), so we need only adjust the selection
             * bounds. */
            term->selstart.x += dir * n;
            term->selend.x += dir * n;
            assert(term->selstart.x >= term->curs.x);
            assert(term->selstart.x < term->cols);
            assert(term->selend.x > term->curs.x);
            assert(term->selend.x <= term->cols);
        } else {
            /* Selection is not wholly contained in that interval, so
             * we must unhighlight it. */
            deselect(term);
        }
    }

    check_boundary(term, term->curs.x, term->curs.y);
    if (dir < 0)
        check_boundary(term, term->curs.x + n, term->curs.y);
    ldata = scrlineptr(term->curs.y);
    check_trust_status(term, ldata);
    /* KiTTY: every cell from the cursor to the end of the line changes
     * (moved or erased): a picture's cells there are cut out - xterm would
     * shift that part of it, a picture is not split here */
    if (n > 0)
        GFX_CELLS(term->curs.y, term->curs.y, term->curs.x, term->cols - 1);
    if (dir < 0) {
        for (j = 0; j < m; j++)
            move_termchar(ldata,
                          ldata->chars + term->curs.x + j,
                          ldata->chars + term->curs.x + j + n);
        while (n--)
            copy_termchar(ldata, term->curs.x + m++, &term->erase_char);
    } else {
        for (j = m; j-- ;)
            move_termchar(ldata,
                          ldata->chars + term->curs.x + j + n,
                          ldata->chars + term->curs.x + j);
        while (n--)
            copy_termchar(ldata, term->curs.x + n, &term->erase_char);
    }
}

static void term_update_raw_mouse_mode(Terminal *term)
{
    bool want_raw = (term->xterm_mouse != 0 && !term->xterm_mouse_forbidden);
    win_set_raw_mouse_mode(term->win, want_raw);
    term->win_pointer_shape_pending = true;
    term->win_pointer_shape_raw = want_raw;
    term_schedule_update(term);
}

static void term_request_resize(Terminal *term, int cols, int rows)
{
    if (term->cols == cols && term->rows == rows)
        return;                        /* don't need to do anything */

    term->win_resize_pending = WIN_RESIZE_NEED_SEND;
    term->win_resize_pending_w = cols;
    term->win_resize_pending_h = rows;
    term_schedule_update(term);
}

/*
 * Toggle terminal mode `mode' to state `state'. (`query' indicates
 * whether the mode is a DEC private one or a normal one.)
 */
static void toggle_mode(Terminal *term, int mode, int query, bool state)
{
    if (query == 1) {
        switch (mode) {
          case 1:                      /* DECCKM: application cursor keys */
            term->app_cursor_keys = state;
            break;
          case 2:                      /* DECANM: VT52 mode */
            term->vt52_mode = !state;
            if (term->vt52_mode) {
                term->blink_is_real = false;
                term->vt52_bold = false;
            } else {
                term->blink_is_real = term->blinktext;
            }
            term_schedule_tblink(term);
            break;
          case 3:                      /* DECCOLM: 80/132 columns */
            deselect(term);
            if (!term->no_remote_resize)
                term_request_resize(term, state ? 132 : 80, term->rows);
            term->reset_132 = state;
            term->alt_t = term->marg_t = 0;
            term->alt_b = term->marg_b = term->rows - 1;
            move(term, 0, 0, 0);
            erase_lots(term, false, true, true);
            break;
          case 5:                      /* DECSCNM: reverse video */
            /*
             * Toggle reverse video. If we receive an OFF within the
             * visual bell timeout period after an ON, we trigger an
             * effective visual bell, so that ESC[?5hESC[?5l will
             * always be an actually _visible_ visual bell.
             */
            if (term->rvideo && !state) {
                /* This is an OFF, so set up a vbell */
                term_schedule_vbell(term, true, term->rvbell_startpoint);
            } else if (!term->rvideo && state) {
                /* This is an ON, so we notice the time and save it. */
                term->rvbell_startpoint = GETTICKCOUNT();
            }
            term->rvideo = state;
            seen_disp_event(term);
            break;
          case 6:                      /* DECOM: DEC origin mode */
            term->dec_om = state;
            break;
          case 7:                      /* DECAWM: auto wrap */
            term->wrap = state;
            if (!term->wrap)
                term->wrapnext = false;
            break;
          case 8:                      /* DECARM: auto key repeat */
            term->repeat_off = !state;
            break;
          case 25:                     /* DECTCEM: enable/disable cursor */
            compatibility2(OTHER, VT220);
            term->cursor_on = state;
            seen_disp_event(term);
            break;
          case 47:                     /* alternate screen */
            compatibility(OTHER);
            deselect(term);
            swap_screen(term, term->no_alt_screen ? 0 : state, false, false);
            if (term->scroll_on_disp)
                term->disptop = 0;
            break;
          case 1000:                   /* xterm mouse 1 (normal) */
          case 1002:                   /* xterm mouse 2 (inc. button drags) */
          case 1003:                   /* xterm mouse any-event tracking */
            {
                int m = !state ? 0 : mode == 1000 ? 1 : mode == 1002 ? 2 : 3;
#ifdef MOD_PERSO
                /* KiTTY: the sequence the Event Log shows (term_update) */
                if (m != term->xterm_mouse)
                    snprintf(term->mouse_cause, sizeof(term->mouse_cause),
                             "CSI ?%d %c", mode, state ? 'h' : 'l');
#endif
                term->xterm_mouse = m;
                term_update_raw_mouse_mode(term);
            }
            break;
          case 1006:                   /* xterm extended mouse */
            term->xterm_extended_mouse = state;
            break;
          case 1015:                   /* urxvt extended mouse */
            term->urxvt_extended_mouse = state;
            break;
          case 1047:                   /* alternate screen */
            compatibility(OTHER);
            deselect(term);
            swap_screen(term, term->no_alt_screen ? 0 : state, true, true);
            if (term->scroll_on_disp)
                term->disptop = 0;
            break;
          case 1048:                   /* save/restore cursor */
            if (!term->no_alt_screen)
                save_cursor(term, state);
            if (!state) seen_disp_event(term);
            break;
          case 1049:                   /* cursor & alternate screen */
            if (state && !term->no_alt_screen)
                save_cursor(term, state);
            if (!state) seen_disp_event(term);
            compatibility(OTHER);
            deselect(term);
            swap_screen(term, term->no_alt_screen ? 0 : state, true, false);
            if (!state && !term->no_alt_screen)
                save_cursor(term, state);
            if (term->scroll_on_disp)
                term->disptop = 0;
            break;
          case 2004:                   /* xterm bracketed paste */
            term->bracketed_paste = state ? true : false;
            break;
#ifdef MOD_PERSO
          case 1004:
            /* KiTTY: xterm focus reports - ESC [ I when the window gains the
             * keyboard focus, ESC [ O when it loses it (term_set_focus).
             * far2l asks for them to know when to show a notification.
             * With the session's NoFocusReporting on (the default, as in old
             * KiTTY) the request is ignored. */
            term->focus_reports = state &&
                !conf_get_bool(term->conf, CONF_no_focus_rep);
            break;
          case 5522:
            /* KiTTY: kitty's clipboard-protocol paste events. See
             * osc5522_paste_set() for what the mode does and what bounds it. */
            osc5522_paste_set(term, state);
            break;
          case 2026:
            /* KiTTY: synchronized output, see term_sync_release(). A second
             * set during a hold does not re-arm the limit: a program that
             * never resets the mode cannot keep the screen frozen. */
            if (state) {
                term_sync_begin(term, -1);
            } else {
                term_sync_release(term);
            }
            break;
          case 2031:
            /* KiTTY: colour-scheme reports - CSI ? 997 ; 1|2 n whenever the
             * default background turns dark or light (palette_rebuild). */
            term->colour_scheme_reports = state;
            break;
          case 80:
            /* KiTTY: DECSDM, Sixel display mode: set, a picture goes to
             * the top-left of the screen and nothing scrolls */
            term->sixel_decsdm = state;
            break;
          case 1070:
            /* KiTTY: xterm, each Sixel picture its own colour registers
             * (set, the default); reset, they are shared */
            term->sixel_shared_regs = !state;
            break;
          case 8452:
            /* KiTTY: xterm, the cursor right of a Sixel picture. Not a
             * sign of mintty's rules: chafa sends ?8452 l before every
             * picture and means xterm's (the cursor on its last row) */
            term->sixel_scrolls_right = state;
            break;
          case 7730:
            /* KiTTY: mintty, the cursor below a Sixel picture at the start
             * of the line (set) or at the picture's left column (reset,
             * the default); ?8452 set wins. Either way the program expects
             * mintty's rules (timg sends ?8452 l ?7730 h) */
            term->sixel_cursor_line_start = state;
            term->sixel_7730_seen = true;
            break;
          case 7780:
            /* KiTTY: mintty, an iTerm2 or Sixel picture does not scroll:
             * cut at the bottom margin, the cursor stays (set); scrolls
             * so the picture fits (reset, the default). Not the kitty
             * protocol, which has C=1 of its own. */
            term->gfx_no_scroll = state;
            break;
#endif
        }
    } else if (query == 0) {
        switch (mode) {
          case 4:                      /* IRM: set insert mode */
            compatibility(VT102);
            term->insert = state;
            break;
          case 12:                     /* SRM: set echo mode */
            term->srm_echo = !state;
            break;
          case 20:                     /* LNM: Return sends ... */
            term->cr_lf_return = state;
            break;
          case 34:                     /* WYULCURM: Make cursor BIG */
            compatibility2(OTHER, VT220);
            term->big_cursor = !state;
        }
    }
}

#ifdef MOD_PERSO
/*
 * KiTTY: DECRQM, the state of one mode for CSI ? Ps $ p (dec) or CSI Ps $ p:
 * 1 set, 2 reset, 4 permanently reset - the mode exists but a session
 * setting keeps it from doing anything, whatever a program sets - and 0 for
 * a mode this terminal does not implement. Read from the live state on
 * every query, one case for each mode toggle_mode() handles. Mode 2026 off
 * (a hold limit of 0) answers 0, as it always has: programs take 0 there to
 * mean "no synchronized output".
 */
static int term_mode_state(Terminal *term, bool dec, unsigned mode)
{
#define MODE_BOOL(b) ((b) ? 1 : 2)
    if (dec) {
        switch (mode) {
          case 1:                      /* DECCKM; the keys ignore it while
                                        * application cursor keys are off */
            return term->no_applic_c ? 4 : MODE_BOOL(term->app_cursor_keys);
          case 2:                      /* DECANM: set = ANSI, reset = VT52 */
            return MODE_BOOL(!term->vt52_mode);
          case 3:                      /* DECCOLM; no 132 columns without
                                        * remote resizing */
            return term->no_remote_resize ? 4 : MODE_BOOL(term->reset_132);
          case 5:                      /* DECSCNM */
            return MODE_BOOL(term->rvideo);
          case 6:                      /* DECOM */
            return MODE_BOOL(term->dec_om);
          case 7:                      /* DECAWM */
            return MODE_BOOL(term->wrap);
          case 8:                      /* DECARM */
            return MODE_BOOL(!term->repeat_off);
          case 25:                     /* DECTCEM */
            return MODE_BOOL(term->cursor_on);
          case 47:
          case 1047:
          case 1049:                   /* the alternate screen */
            return term->no_alt_screen ? 4 : MODE_BOOL(term->alt_which != 0);
          case 1048:
            /* save/restore cursor is an action, never a state that stays
             * set: mintty's answer */
            return 4;
          case 1000:                   /* xterm mouse tracking, one level */
            return term->xterm_mouse_forbidden ? 4 :
                MODE_BOOL(term->xterm_mouse == 1);
          case 1002:
            return term->xterm_mouse_forbidden ? 4 :
                MODE_BOOL(term->xterm_mouse == 2);
          case 1003:
            return term->xterm_mouse_forbidden ? 4 :
                MODE_BOOL(term->xterm_mouse == 3);
          case 1006:
            return term->xterm_mouse_forbidden ? 4 :
                MODE_BOOL(term->xterm_extended_mouse);
          case 1015:
            return term->xterm_mouse_forbidden ? 4 :
                MODE_BOOL(term->urxvt_extended_mouse);
          case 2004:
            return term->no_bracketed_paste ? 4 :
                MODE_BOOL(term->bracketed_paste);
          case 1004:
            return conf_get_bool(term->conf, CONF_no_focus_rep) ? 4 :
                MODE_BOOL(term->focus_reports);
          case 5522:
            (void)term_osc5522_paste_events(term);  /* retire if due */
            return MODE_BOOL(term->osc5522_paste_events);
          case 2026:
            return !term_sync_hold_ms(term) ? 0 : MODE_BOOL(term->sync_hold);
          case 2031:
            return MODE_BOOL(term->colour_scheme_reports);
          case 80:                     /* the Sixel modes need Sixel on */
            return !conf_get_bool(term->conf, CONF_sixel_images) ? 4 :
                MODE_BOOL(term->sixel_decsdm);
          case 1070:
            return !conf_get_bool(term->conf, CONF_sixel_images) ? 4 :
                MODE_BOOL(!term->sixel_shared_regs);
          case 8452:
            return !conf_get_bool(term->conf, CONF_sixel_images) ? 4 :
                MODE_BOOL(term->sixel_scrolls_right);
          case 7730:
            return !conf_get_bool(term->conf, CONF_sixel_images) ? 4 :
                MODE_BOOL(term->sixel_cursor_line_start);
          case 7780:                   /* Sixel and iTerm2 pictures */
            return !conf_get_bool(term->conf, CONF_sixel_images) &&
                !conf_get_bool(term->conf, CONF_iterm_images) ? 4 :
                MODE_BOOL(term->gfx_no_scroll);
        }
    } else {
        switch (mode) {
          case 4:                      /* IRM */
            return MODE_BOOL(term->insert);
          case 12:                     /* SRM: set = local echo off */
            return MODE_BOOL(!term->srm_echo);
          case 20:                     /* LNM */
            return MODE_BOOL(term->cr_lf_return);
          case 34:                     /* WYULCURM: reset = the big cursor */
            return MODE_BOOL(!term->big_cursor);
        }
    }
    return 0;
#undef MODE_BOOL
}

/* KiTTY: the DECRQM answer, through the reply seam as the other KiTTY
 * replies (kitty_term_send_reply). */
static void term_decrqm(Terminal *term, bool dec, unsigned mode)
{
    char rep[48];
    if (mode == ARG_DEFAULT)
        mode = 0;
    snprintf(rep, sizeof(rep), "\033[%s%u;%d$y", dec ? "?" : "", mode,
             mode ? term_mode_state(term, dec, mode) : 0);
    kitty_term_send_reply(term, rep, strlen(rep));
}
#endif

#ifdef MOD_FAR2L
/*
 * KiTTY far2l terminal extensions: requests arrive as
 * "\x1b_far2l:<base64>\x07", replies leave as "\x1b_far2l<base64>\x07". The
 * payload is a stack read from its END: the request ID on top, then the
 * command letter, then the arguments (kitty/far2l/far2l_proto.h). Every
 * request with a non-zero ID gets a reply - far2l waits for it without a
 * timeout - and a request with ID 0 never does.
 *
 * The Windows clipboard, the permission box and the window size are reached
 * through the seams in kitty/kitty_far2l.h, so the test targets that compile
 * this file never touch the real clipboard.
 */
size_t clip_ceiling_bytes(Terminal *term);

static void far2l_send_reply(Terminal *term, const unsigned char *reply, int reply_size)
{
    base64_encodestate es;
    char *out;
    int count, outsize;
    strbuf *sb;
    if (reply_size <= 0) return;
    base64_init_encodestate(&es);
    outsize = reply_size * 2 + 8;
    out = snewn(outsize, char);
    count = base64_encode_block((const char *)reply, reply_size, out, &es);
    count += base64_encode_blockend(out + count, &es);
    /* Through the same seam as the OSC 52 and OSC 5522 replies, rather than three
     * ldisc_send() calls of its own: one place where clipboard data leaves the
     * machine is easier to audit than three, and it is what lets the tests observe
     * far2l's replies at all - they have no ldisc, so direct sends vanished. */
    sb = strbuf_new_nm();
    put_dataz(sb, "\x1b_far2l");
    put_data(sb, out, count);
    put_byte(sb, '\x07');
    kitty_term_send_reply(term, sb->s, sb->len);
    strbuf_free(sb);
    smemclr(out, outsize);             /* a get reply carries the clipboard */
    sfree(out);
}

/* Finish a reply: the request ID goes on top, and nothing is sent at all for
 * ID 0. Frees the reply either way. */
static void far2l_reply(Terminal *term, F2lOut *o, unsigned char id)
{
    if (id) {
        f2l_push_u8(o, id);
        far2l_send_reply(term, o->data, (int)o->len);
    }
    f2l_out_free(o);
}

/* The bare acknowledgement: the ID alone. What an unknown command, a request
 * too short to read and a command without return values get - an empty reply
 * is "nothing to say", where silence would leave far2l waiting. */
static void far2l_reply_empty(Terminal *term, unsigned char id)
{
    F2lOut o;
    f2l_out_init(&o);
    far2l_reply(term, &o, id);
}

/*
 * The clipboard permission actually in force for THIS request: the session's
 * far2l clipboard policy (0 deny, 1 allow, 2 ask; latched by the box for the
 * activation), but zero while the window has no keyboard focus. far2l was once
 * the one clipboard path that ignored the focus rule; zero rather than a flag
 * so every check below covers it, and the refusals still answer.
 */
static int far2l_clip_perm(Terminal *term)
{
    int eff = term->clip_allowed;
#ifdef MOD_PERSO
    if (conf_get_bool(term->conf, CONF_clipboard_require_focus) && !term->has_focus)
        eff = 0;
#endif
    return eff;
}

/* May a clipboard request other than open be served? An authorised client
 * holds the (logical) clipboard open, and the permission is still in force. */
static bool far2l_clip_usable(Terminal *term)
{
    return term->far2l_clip_open && far2l_clip_perm(term) == 1;
}

/* CLIP_OPEN reply: the status, and below it the clipboard features this side
 * has (sent whatever the status, as far2l's own server does). Status 1 open,
 * 0 failed (the client may retry), -1 refused: use your own clipboard. */
static void far2l_clip_open_reply(Terminal *term, unsigned char id, int status)
{
    F2lOut o;
    f2l_out_init(&o);
    f2l_push_u64(&o, F2L_FEATCLIP_DATA_ID | F2L_FEATCLIP_CHUNKED_SET);
    f2l_push_u8(&o, (uint8_t)(int8_t)status);
    far2l_reply(term, &o, id);
}

static void far2l_clip_grant(Terminal *term)
{
    term->far2l_clip_open = true;
    /* the first set of the transaction replaces the clipboard, the others
     * add their formats to it */
    term->far2l_clip_need_empty = true;
    f2l_chunks_clear(&term->far2l_chunks);
}

/*
 * Every served read: an Event Log line and the clipboard activity mark, as an
 * OSC 52 read has. A refused read: a line too, rate-limited, because the host
 * decides how often it asks.
 */
static void far2l_log_read(Terminal *term, size_t bytes)
{
    char *msg = dupprintf(KT_CLIP_FAR2L_LOG_READ, (int)bytes);
    logevent(term->logctx, msg);
    sfree(msg);
#ifdef MOD_PERSO
    clip_note_activity(term, CLIP_ACT_READ);
#endif
}

#define FAR2L_REFUSED_LOG_GAP 5        /* seconds between "refused" lines */

static void far2l_log_refused(Terminal *term)
{
    unsigned long now = (unsigned long)time(NULL);
    if (term->far2l_refused_logged != 0 &&
        now - term->far2l_refused_logged < FAR2L_REFUSED_LOG_GAP)
        return;
    term->far2l_refused_logged = now;
    logevent(term->logctx, KT_CLIP_FAR2L_LOG_REFUSED);
    kitty_wev_farend_refused("far2l-clipboard", KT_CLIP_FAR2L_LOG_REFUSED, "");
}

/* KiTTY: event 230 for a refused far2l clipboard open (the setting, the
 * focus, the box's Deny), at most one per FAR2L_REFUSED_LOG_GAP: the host
 * decides how often it asks. One terminal per process. */
static void far2l_wev_open_refused(const char *why)
{
    static unsigned long last;
    unsigned long now = (unsigned long)time(NULL);
    if (!kitty_wev_enabled() ||
        (last != 0 && now - last < FAR2L_REFUSED_LOG_GAP))
        return;
    last = now;
    kitty_wev_farend_refused("far2l-clipboard", why, "open");
}

/* A served data-ID query: no data leaves, but it tells the host whether the
 * clipboard changed, so it is logged too - rate-limited like a refusal. */
static void far2l_log_dataid(Terminal *term)
{
    unsigned long now = (unsigned long)time(NULL);
    if (term->far2l_id_logged != 0 &&
        now - term->far2l_id_logged < FAR2L_REFUSED_LOG_GAP)
        return;
    term->far2l_id_logged = now;
    logevent(term->logctx, KT_CLIP_FAR2L_LOG_DATAID);
}

/*
 * The notification request ('n'): the single place a far2l notification is
 * handed to the desktop notice window - the same entry point, setting
 * (HostNotify), limits, cleaning and flood rule as OSC 9/777/99. Title and
 * text are UTF-8 from the host, not NUL-terminated: each is copied with a NUL
 * (an embedded NUL ends it there) and cut well above the notice's own limits
 * first, so a huge request costs no huge copy; the notice cuts them again on
 * a character boundary and drops a partial character at the end.
 */
#define FAR2L_NOTICE_COPY_MAX 8192

static void far2l_notification(Terminal *term,
                               const unsigned char *title, size_t title_len,
                               const unsigned char *text, size_t text_len)
{
    char *t, *b;
    if (title_len > FAR2L_NOTICE_COPY_MAX)
        title_len = FAR2L_NOTICE_COPY_MAX;
    if (text_len > FAR2L_NOTICE_COPY_MAX)
        text_len = FAR2L_NOTICE_COPY_MAX;
    t = dupprintf("%.*s", (int)title_len, (const char *)title);
    b = dupprintf("%.*s", (int)text_len, (const char *)text);
#ifdef MOD_PERSO
    kitty_host_notice(term, t, b);
#else
    (void)term;
#endif
    sfree(t);
    sfree(b);
}

/* Is a read inside the gate? The gesture comes from the terminal's paste
 * stamp (term_far2l_paste_gesture: KiTTY's own paste paths, and the paste
 * keys and middle button forwarded to far2l as events); the gate adds the
 * 5 seconds and the prolongs. */
static bool far2l_gate_check(Terminal *term, uint32_t now)
{
    f2l_gate_sync(&term->far2l_gate, term->far2l_paste_gesture_seen,
                  term->far2l_paste_gesture_count,
                  (uint32_t)term->far2l_paste_gesture_tick);
    return f2l_gate_open(&term->far2l_gate, now);
}

/*
 * May a permission box be raised now? far2l1, a terminal reset and the open
 * request are all host output, so a host - or a `cat` of a hostile file -
 * could otherwise raise box after box while the user types, and one misclick
 * would hand over the clipboard. The first box of a window is free (far2l
 * opens the clipboard on a copy too, without a paste); every later one needs
 * a real paste gesture since the last box was raised. Kept per window, across
 * far2l1 and resets.
 */
#define FAR2L_BOX_GESTURE_MS 30000     /* a paste this recent backs an Allow */
#define FAR2L_REGISTER_MAX   64        /* formats registered per activation */

static bool far2l_box_allowed(Terminal *term)
{
    if (!term->far2l_box_shown)
        return true;
    if (!term->far2l_paste_gesture_seen)
        return false;
    return !term->far2l_box_tick_seen ||
        term->far2l_paste_gesture_count != term->far2l_box_tick;
}

/* The clipboard sub-commands ('c'). */
static void far2l_clipboard(Terminal *term, F2lStack *st, unsigned char id)
{
    uint8_t sub;
    F2lOut o;

    f2l_out_init(&o);
    if (!f2l_pop_u8(st, &sub)) {
        far2l_reply_empty(term, id);
        return;
    }

    switch (sub) {
      case 'o': {                          /* CLIP_OPEN */
        const unsigned char *cid = NULL;
        size_t cidlen = 0;
        /* An open without any client ID is the older form of the request:
         * it is still asked, but "always allow" has nothing to remember. A
         * client ID that is there but malformed is refused outright, as the
         * protocol has it. */
        bool has_cid = st->len > 0;
        int eff = far2l_clip_perm(term);

        f2l_chunks_clear(&term->far2l_chunks);
        if (has_cid && (!f2l_pop_str(st, &cid, &cidlen) ||
                        !f2l_client_id_valid(cid, cidlen))) {
            far2l_clip_open_reply(term, id, 0);
            return;
        }
        if (eff == 2 && has_cid &&
            f2l_client_ids_contains(conf_get_str(term->conf,
                                                 CONF_far2l_client_ids),
                                    cid, cidlen)) {
            /* "Always allow this far2l" was answered for this client before.
             * Latched for the activation like an answer in the box. */
            term->clip_allowed = 1;
            eff = 1;
        }
        if (eff == 2 && !far2l_box_allowed(term)) {
            /* No box at the host's will: after the first one, only a real
             * paste since the last box earns another. Until then a refusal
             * stands (-1) and anything else is "try later" (0). */
            far2l_clip_open_reply(term, id, term->far2l_denied ? -1 : 0);
            return;
        }
        if (eff == 2) {
            /* Ask: the reply waits for the box, and every later request is
             * held behind it (far2l_process_payload) until the answer. */
            uint32_t now = (uint32_t)GETTICKCOUNT();
            term->far2l_box_shown = true;
            term->far2l_box_tick_seen = term->far2l_paste_gesture_seen;
            term->far2l_box_tick = term->far2l_paste_gesture_count;
            /* Allow may open the read gate only on the back of a real paste
             * shortly before the question, never on the click alone. */
            term->far2l_wait_gesture = term->far2l_paste_gesture_seen &&
                (uint32_t)(now - (uint32_t)term->far2l_paste_gesture_tick) <
                FAR2L_BOX_GESTURE_MS;
            term->far2l_wait = true;
            term->far2l_wait_id = id;
            sfree(term->far2l_wait_cid);
            term->far2l_wait_cid = has_cid ?
                dupprintf("%.*s", (int)cidlen, (const char *)cid) : NULL;
            kitty_far2l_confirm(term, has_cid);
            return;
        }
        if (eff == 1) {
            far2l_clip_grant(term);
            far2l_clip_open_reply(term, id, 1);
        } else {
            term->far2l_clip_open = false;
            far2l_clip_open_reply(term, id, -1);
            far2l_wev_open_refused(term->clip_allowed == 0 ?
                                   KT_CLIP_WHY_DENY_SETTING :
                                   KT_CLIP_WHY_NO_FOCUS);
        }
        return;
      }
      case 'c': {                          /* CLIP_CLOSE */
        int8_t status = term->far2l_clip_open ? 1 : -1;
        term->far2l_clip_open = false;
        f2l_chunks_clear(&term->far2l_chunks);
        f2l_push_u8(&o, (uint8_t)status);
        break;
      }
      case 'e': {                          /* CLIP_EMPTY */
        int8_t status = -1;
        if (far2l_clip_usable(term)) {
            status = kitty_far2l_clip_empty() ? 1 : 0;
            if (status == 1)
                term->far2l_clip_need_empty = false;
        }
        f2l_push_u8(&o, (uint8_t)status);
        break;
      }
      case 'a': {                          /* CLIP_ISAVAIL */
        uint32_t fmt;
        uint8_t avail = 0;
        if (!f2l_pop_u32(st, &fmt))
            break;                         /* too short: the ID alone */
        if (far2l_clip_usable(term))
            avail = kitty_far2l_clip_available(fmt) ? 1 : 0;
        f2l_push_u8(&o, avail);
        break;
      }
      case 'r': {                          /* CLIP_REGISTER_FORMAT */
        const unsigned char *name;
        size_t n;
        uint32_t fmt = 0;
        if (!f2l_pop_str(st, &name, &n))
            break;
        /* Only for an authorised open, and a bounded number per activation:
         * a registered format is a session-wide atom Windows never frees,
         * so a host must not be able to register at will. */
        if (far2l_clip_usable(term) && n > 0 && n < 256 &&
            term->far2l_registered < FAR2L_REGISTER_MAX) {
            fmt = kitty_far2l_clip_register((const char *)name, n);
            if (fmt)
                term->far2l_registered++;
        }
        f2l_push_u32(&o, fmt);
        break;
      }
      case 'S': {                          /* CLIP_SETDATACHUNK */
        /* No return values: the ID alone, and only every 16th chunk of
         * far2l's carries one. Bounded by the clipboard ceiling; past it the
         * closing set fails rather than set a part. */
        if (far2l_clip_usable(term)) {
            f2l_chunks_add(&term->far2l_chunks, st,
                           clip_ceiling_bytes(term));
        } else {
            /* refused (focus gone, not open): the upload has a hole now, so
             * the closing set must fail rather than set what is left */
            f2l_chunks_clear(&term->far2l_chunks);
            term->far2l_chunks.overflow = true;
        }
        break;
      }
      case 's': {                          /* CLIP_SETDATA */
        uint32_t fmt, len;
        const unsigned char *p;
        int8_t status = -1;
        uint64_t data_id = 0;
        if (!f2l_pop_u32(st, &fmt) || !f2l_pop_u32(st, &len) ||
            !(p = f2l_pop_bytes(st, len))) {
            f2l_chunks_clear(&term->far2l_chunks);
            break;
        }
        if (far2l_clip_usable(term)) {
            F2lChunks *ch = &term->far2l_chunks;
            size_t total = ch->len + len;
            status = 0;
#ifdef MOD_PERSO
            /* Same rate cap as OSC 52, sharing its budget: far2l is the other
             * way a host can overwrite the clipboard. */
            if (!clip_write_allowed(term))
                total = 0;
#endif
            if (!ch->overflow && total > 0) {
                unsigned char *buf = NULL;
                const unsigned char *all = p;
                if (ch->len) {         /* the chunks first, then this part */
                    buf = snewn(total, unsigned char);
                    memcpy(buf, ch->data, ch->len);
                    if (len)
                        memcpy(buf + ch->len, p, len);
                    all = buf;
                }
                if (kitty_far2l_clip_set(fmt, all, total,
                                         term->far2l_clip_need_empty)) {
                    status = 1;
                    term->far2l_clip_need_empty = false;
                    data_id = f2l_data_id(fmt, all, total);
#ifdef MOD_PERSO
                    clip_note_activity(term, CLIP_ACT_WRITE);
#endif
                }
                if (buf) {
                    smemclr(buf, total);
                    sfree(buf);
                }
            }
        }
        f2l_chunks_clear(&term->far2l_chunks);
        if (status == 1)
            f2l_push_u64(&o, data_id);     /* below the status, on success only */
        f2l_push_u8(&o, (uint8_t)status);
        break;
      }
      case 'g': {                          /* CLIP_GETDATA */
        uint32_t fmt;
        uint32_t now;
        unsigned char *data;
        size_t n = 0;
        if (!f2l_pop_u32(st, &fmt))
            break;
        if (!far2l_clip_usable(term)) {
            f2l_push_u32(&o, 0xFFFFFFFFU); /* "not open": the size alone */
            break;
        }
        now = (uint32_t)GETTICKCOUNT();
        if (!far2l_gate_check(term, now)) {
            /* no paste gesture: answered exactly like an empty clipboard */
            far2l_log_refused(term);
            f2l_push_u64(&o, 0);
            f2l_push_u32(&o, 0);
            break;
        }
        data = kitty_far2l_clip_get(fmt, &n);
        if (!data || n > 0xFFFFFFFFU)
            n = 0;
        f2l_push_u64(&o, n ? f2l_data_id(fmt, data, n) : 0);
        if (n)
            f2l_push_bytes(&o, data, n);
        f2l_push_u32(&o, (uint32_t)n);
        if (data) {
            smemclr(data, n);
            sfree(data);
        }
        f2l_gate_served(&term->far2l_gate, now);
        if (n)
            far2l_log_read(term, n);
        break;
      }
      case 'i': {                          /* CLIP_GETDATAID */
        uint32_t fmt;
        uint64_t data_id = 0;
        if (!f2l_pop_u32(st, &fmt))
            break;
        /* needs the gesture like a read, and counts like one: it uses up an
         * extension of the gate and is logged */
        if (far2l_clip_usable(term)) {
            uint32_t now = (uint32_t)GETTICKCOUNT();
            if (far2l_gate_check(term, now)) {
                size_t n = 0;
                unsigned char *data = kitty_far2l_clip_get(fmt, &n);
                if (data && n)
                    data_id = f2l_data_id(fmt, data, n);
                if (data) {
                    smemclr(data, n);
                    sfree(data);
                }
                f2l_gate_served(&term->far2l_gate, now);
                far2l_log_dataid(term);
            } else {
                far2l_log_refused(term);
            }
        }
        f2l_push_u64(&o, data_id);
        break;
      }
      default:
        break;                             /* unknown: the ID alone */
    }
    far2l_reply(term, &o, id);
}

/* One request: the stack as decoded, top byte last. */
static void far2l_dispatch(Terminal *term, const unsigned char *data, size_t len)
{
    F2lStack st;
    uint8_t id, cmd;
    F2lOut o;

    st.data = data;
    st.len = len;
    if (!f2l_pop_u8(&st, &id))
        return;
    if (!f2l_pop_u8(&st, &cmd)) {
        far2l_reply_empty(term, id);
        return;
    }
    f2l_out_init(&o);

    switch (cmd) {
      case 'c':                            /* CLIPBOARD */
        far2l_clipboard(term, &st, id);
        return;
      case 'x': {                          /* CHOOSE_EXTRA_FEATURES */
        /* A uint64 under the command letter; it REPLACES the set (the low
         * 32 bits - none above are defined). A short stack chooses nothing.
         * No return values: the ID alone. */
        uint64_t feat = 0;
        f2l_pop_u64(&st, &feat);
        term->far2l_features = (unsigned)feat;
        /* The client's own request after the handshake: from here on keys
         * and the mouse go to it as events (the window, far2l_events_on). */
        if (!term->far2l_events_armed) {
            term->far2l_events_armed = true;
            term->far2l_input_gen++;
            kitty_far2l_events_changed(term);
        }
        break;
      }
      case 'p':                            /* GET_COLOR_PALETTE: 24-bit */
        f2l_push_u8(&o, 0);                /* reserved, popped second */
        f2l_push_u8(&o, 24);
        break;
      case 'w': {                          /* GET_WINDOW_MAXSIZE */
        /* The real largest size, so far2l's "toggle window size" works.
         * Never 0 x 0: far2l keeps the first answer for its whole run. */
        int rows = 0, cols = 0;
        if (!kitty_far2l_max_cells(term, &rows, &cols) || rows <= 0 || cols <= 0) {
            rows = term->rows;
            cols = term->cols;
        }
        if (rows > 0x7FFF) rows = 0x7FFF;
        if (cols > 0x7FFF) cols = 0x7FFF;
        f2l_push_u16(&o, (uint16_t)cols);  /* width below */
        f2l_push_u16(&o, (uint16_t)rows);  /* height on top */
        break;
      }
      case 'M':                            /* WINDOW_MAXIMIZE */
      case 'm':                            /* WINDOW_RESTORE */
        /* The same path as CSI 9 t, and the same switch that stops a host
         * resizing the window at all. */
        if (!term->no_remote_resize) {
            term->win_maximise_pending = true;
            term->win_maximise_enable = (cmd == 'M');
            term_schedule_update(term);
        }
        break;
      case 'n': {                          /* DESKTOP_NOTIFICATION */
        const unsigned char *title, *text;
        size_t title_len, text_len;
        if (f2l_pop_str(&st, &title, &title_len) &&
            f2l_pop_str(&st, &text, &text_len))
            far2l_notification(term, title, title_len, text, text_len);
        break;
      }
      case 'f':                            /* SET_FKEY_TITLES */
        f2l_push_u8(&o, 0);                /* no place to show them */
        break;
      case 'i': {                          /* IMAGE: kitty_far2l_image_term.c */
        /* The image module answers with its last byte left free for the
         * ID, which far2l_reply puts on top; 1 byte = the ID alone. */
        int rs = 0;
        char *r = kitty_far2l_image_request(term, (const char *)st.data,
                                            (int)st.len,
                                            clip_ceiling_bytes(term) / 4 * 3,
                                            &rs);
        if (rs > 1)
            f2l_push_bytes(&o, r, (size_t)rs - 1);
        sfree(r);
        break;
      }
      default:                             /* e, h and anything unknown */
        break;
    }
    far2l_reply(term, &o, id);
}

/* A request held behind the permission box: the decoded stack, as it came. */
struct far2l_held {
    struct far2l_held *next;
    unsigned char *data;
    size_t len;
};

#define FAR2L_HELD_MAX 256             /* requests held behind the box, at most */

static void far2l_held_drop(Terminal *term)
{
    struct far2l_held *h;
    while ((h = term->far2l_held_head) != NULL) {
        term->far2l_held_head = h->next;
        smemclr(h->data, h->len);
        sfree(h->data);
        sfree(h);
    }
    term->far2l_held_tail = NULL;
    term->far2l_held_n = 0;
    term->far2l_held_bytes = 0;
}

static void far2l_reset_state(Terminal *term)
{
    if (term->far2l_wait) {
        kitty_far2l_confirm_end(term);
        term->far2l_denied = true;     /* closed unanswered: a refusal */
    }
    term->far2l_registered = 0;
    term->far2l_wait = false;
    sfree(term->far2l_wait_cid);
    term->far2l_wait_cid = NULL;
    far2l_held_drop(term);
    f2l_chunks_clear(&term->far2l_chunks);
    term->far2l_clip_open = false;
    f2l_gate_reset(&term->far2l_gate);
    term->far2l_paste_gesture_seen = false;   /* a paste before this activation grants nothing */
}

/*
 * The box answered. Reply to the open that asked, then serve what waited for
 * it, in order, until the queue is empty or another box is up.
 */
void term_far2l_open_answer(Terminal *term, bool allow, bool always)
{
    unsigned char id;

    if (!term->far2l_wait)
        return;                            /* nothing asked, or far2l left */
    term->far2l_wait = false;
    id = term->far2l_wait_id;
    term->clip_allowed = allow ? 1 : 0;    /* latched for the activation */
    if (allow) {
        if (always && term->far2l_wait_cid) {
            /* "Always allow this far2l": this client ID opens the clipboard
             * without the question from now on, in this session. Saved when
             * the session has a name; kept for this window otherwise. */
            char *list = f2l_client_ids_add(
                conf_get_str(term->conf, CONF_far2l_client_ids),
                (const unsigned char *)term->far2l_wait_cid,
                strlen(term->far2l_wait_cid));
            conf_set_str(term->conf, CONF_far2l_client_ids, list);
            sfree(list);
            kitty_far2l_save_client_ids(term);
        }
        far2l_clip_grant(term);
        term->far2l_denied = false;
        /* Allow on the back of a real paste just before the question counts
         * as that paste again: by the time the box is answered the paste is
         * usually more than 5 seconds old, and the first paste after Allow
         * would come back empty. Allow alone - a box the host raised without
         * a paste - opens the clipboard, never the read gate. */
        if (term->far2l_wait_gesture) {
            term_far2l_paste_gesture(term);
            /* ...but not a new gesture for the box rule */
            term->far2l_box_tick_seen = true;
            term->far2l_box_tick = term->far2l_paste_gesture_count;
        }
        far2l_clip_open_reply(term, id, 1);
    } else {
        term->far2l_denied = true;     /* no new box until a real paste */
        term->far2l_clip_open = false;
        far2l_clip_open_reply(term, id, -1);
        far2l_wev_open_refused(KT_CLIP_WHY_USER_NO);
    }
    term->far2l_wait_gesture = false;
    sfree(term->far2l_wait_cid);
    term->far2l_wait_cid = NULL;

    while (!term->far2l_wait && term->far2l_held_head) {
        struct far2l_held *h = term->far2l_held_head;
        term->far2l_held_head = h->next;
        if (!term->far2l_held_head)
            term->far2l_held_tail = NULL;
        term->far2l_held_n--;
        term->far2l_held_bytes -= h->len;
        far2l_dispatch(term, h->data, h->len);
        smemclr(h->data, h->len);
        sfree(h->data);
        sfree(h);
    }
}

/*
 * The user blocked clipboard writes from the tray balloon: far2l loses the
 * clipboard at once. An open box closes, the open waiting for it is refused
 * and what waited behind it is answered as refused too - an Allow clicked
 * afterwards must not give the permission back.
 */
void term_far2l_block(Terminal *term)
{
    term->clip_allowed = 0;
    if (term->far2l_wait) {
        kitty_far2l_confirm_end(term);
        term_far2l_open_answer(term, false, false);
    }
    term->clip_allowed = 0;
    /* the terminal's own copy of the setting too, so a new far2l1 does not
     * seed Ask again from it (0 = SHARED_CLIPBOARD_DISABLED) */
    conf_set_int(term->conf, CONF_shared_clipboard, 0);
    term->far2l_clip_open = false;
    f2l_chunks_clear(&term->far2l_chunks);
}

/* A character of the base64 alphabet (padding included): what the decoder
 * reads; anything else it skips. */
static bool f2l_b64_char(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
        (c >= '0' && c <= '9') || c == '+' || c == '/' || c == '=';
}

/*
 * A payload over the ceiling was dropped whole, but far2l waits for every
 * answer without a timeout, so it is still answered - as a failure. The top
 * of the stack (request ID, command, sub-command) is the END of the stream:
 * decode its last base64 characters, from a group boundary counted from the
 * payload's start, out of the buffer's end and the characters kept past the
 * ceiling (osc_addchar). A set (clipboard or image) answers status 0, a
 * clipboard chunk breaks the upload so the closing set fails, anything else
 * gets the ID alone.
 */
#define FAR2L_TAIL_CHARS 8             /* two groups: at least 4 bytes */

static void far2l_overflow_answer(Terminal *term)
{
    char tail[FAR2L_TAIL_CHARS + 4];
    unsigned char dec[sizeof(tail)];
    size_t total, want, ntail, i, from_buf;
    const unsigned char *s = (const unsigned char *)term->osc_string;
    base64_decodestate ds;
    int n;
    unsigned char id, cmd, sub;
    F2lOut o;

    /* every alphabet character of the payload, kept or dropped */
    total = term->far2l_tail_n;
    for (i = FAR2L_DATA_PREFIX_LEN; i < (size_t)term->osc_strlen; i++)
        if (f2l_b64_char(s[i]))
            total++;
    want = FAR2L_TAIL_CHARS + total % 4;   /* starts on a group boundary */
    if (want > total)
        want = total;
    ntail = term->far2l_tail_n < want ? term->far2l_tail_n : want;
    if (ntail > FAR2L_TAIL_RING)
        ntail = FAR2L_TAIL_RING;           /* not reached: want <= 11 */
    from_buf = want - ntail;

    /* the buffer's last alphabet characters, then the ring's, in order */
    n = 0;
    if (from_buf) {
        size_t got = 0;
        i = (size_t)term->osc_strlen;
        while (i > FAR2L_DATA_PREFIX_LEN && got < from_buf)
            if (f2l_b64_char(s[--i]))
                got++;
        for (; i < (size_t)term->osc_strlen; i++)
            if (f2l_b64_char(s[i]))
                tail[n++] = (char)s[i];
    }
    for (i = term->far2l_tail_n - ntail; i < term->far2l_tail_n; i++)
        tail[n++] = term->far2l_tail[i % FAR2L_TAIL_RING];

    base64_init_decodestate(&ds);
    n = base64_decode_block(tail, n, (char *)dec, &ds);
    if (n < 2)
        return;                            /* no ID to answer */
    id = dec[n - 1];
    cmd = dec[n - 2];
    sub = n >= 3 ? dec[n - 3] : 0;

    f2l_out_init(&o);
    if (cmd == 'c' && sub == 's') {        /* CLIP_SETDATA: failed */
        f2l_chunks_clear(&term->far2l_chunks);
        f2l_push_u8(&o, 0);
    } else if (cmd == 'c' && sub == 'S') { /* a chunk: the upload is broken */
        f2l_chunks_clear(&term->far2l_chunks);
        term->far2l_chunks.overflow = true;
    } else if (cmd == 'i' && sub == 's') { /* IMAGE set: not shown */
        f2l_push_u8(&o, 0);
    }
    far2l_reply(term, &o, id);
}

/*
 * Decode a far2l payload and serve it. Requests before the handshake (or after
 * far2l0) are ignored without a reply, as the protocol has it. Payloads that
 * did not fit the accumulation ceiling are dropped whole, and answered as a
 * failure (far2l_overflow_answer).
 */
static void far2l_process_payload(Terminal *term)
{
    base64_decodestate ds;
    char *d_out;
    int d_count;
    size_t d_size;

    if (!term->far2l_ext) return;
    if (term->osc_strlen <= FAR2L_DATA_PREFIX_LEN) return;
    /*
     * A payload that did not fit is refused WHOLE, never acted on in part - the
     * same rule as OSC 52, and for the same reason: half a clipboard looks like
     * success. osc_str_overflow is set only when the ceiling for THIS sequence
     * was actually exceeded.
     */
    if (term->osc_str_overflow) {
#ifdef MOD_PERSO
        /* Rate-limited and shared with the OSC paths: a host that keeps sending
         * oversize payloads must not be able to fill the Event Log with our own
         * writing, which the first version of this line allowed. */
        clip_payload_dropped(term, KT_CLIP_WHAT_FAR2L,
                             term->clip_allowed != 0);
#endif
        far2l_overflow_answer(term);
        return;
    }

    base64_init_decodestate(&ds);
    d_size = term->osc_strlen;
    d_out = snewn(d_size, char);
    d_count = base64_decode_block(term->osc_string + FAR2L_DATA_PREFIX_LEN,
                                  term->osc_strlen - FAR2L_DATA_PREFIX_LEN,
                                  d_out, &ds);
    if (d_count < 1) {
        sfree(d_out);
        return;
    }

    if (term->far2l_wait) {
        /* The permission box is open: hold this behind the open it waits
         * for, so the requests are still served in the order they came. */
        unsigned char id = (unsigned char)d_out[d_count - 1];
        if (term->far2l_held_n >= FAR2L_HELD_MAX ||
            term->far2l_held_bytes + (size_t)d_count > clip_ceiling_bytes(term)) {
            far2l_reply_empty(term, id);   /* fail it rather than drop it */
        } else {
            struct far2l_held *h = snew(struct far2l_held);
            h->next = NULL;
            h->len = (size_t)d_count;
            h->data = snewn(h->len, unsigned char);
            memcpy(h->data, d_out, h->len);
            if (term->far2l_held_tail)
                term->far2l_held_tail->next = h;
            else
                term->far2l_held_head = h;
            term->far2l_held_tail = h;
            term->far2l_held_n++;
            term->far2l_held_bytes += h->len;
        }
    } else {
        far2l_dispatch(term, (const unsigned char *)d_out, (size_t)d_count);
    }
    smemclr(d_out, d_size);
    sfree(d_out);
}
#endif /* MOD_FAR2L */

#ifdef MOD_FAR2L
/*
 * KiTTY far2l key and mouse events: the window has just sent far2l a paste
 * gesture as an event. far2l pastes by reading the clipboard over the
 * extensions, so in event mode this - not KiTTY's own paste path - is the
 * user action that a read of the far2l clipboard follows.
 */
void term_far2l_paste_gesture(Terminal *term)
{
    term->far2l_paste_gesture_tick = GETTICKCOUNT();
    term->far2l_paste_gesture_seen = true;
    term->far2l_paste_gesture_count++;   /* KiTTY: far2l clipboard gate */
}
#endif

/*
 * KiTTY: begin accumulating a new OSC-like string, with the ceiling that applies
 * to this particular sequence (see terminal.h). Also drops the buffer back to
 * its base size, so a window that once received a large OSC 52 payload does not
 * sit on that allocation for the rest of the session.
 */
static void osc_start(Terminal *term, size_t limit)
{
#ifdef KITTY_SIXEL
    kitty_gfx_sixel_abort(term);       /* KiTTY: an abandoned Sixel */
#endif
    term->osc_strlen = 0;
    term->osc_str_limit = limit;
    term->osc_str_overflow = false;
    term->far2l_tail_n = 0;
    if (term->osc_strsize > OSC_STR_MAX + 1) {
        term->osc_strsize = OSC_STR_MAX + 1;
        term->osc_string = sresize(term->osc_string, term->osc_strsize, char);
    }
}

/*
 * KiTTY: append one byte, growing the buffer up to this sequence's ceiling.
 * Beyond the ceiling the byte is dropped and osc_str_overflow is set, so a
 * consumer that must not act on half a payload - OSC 52 - can refuse the lot.
 * The sequences that were silently truncated before the buffer grew at all
 * still are, because their ceiling is the size the array used to have.
 */
#if defined(MOD_PERSO) || defined(MOD_FAR2L)
/*
 * KiTTY: the ceiling for a clipboard payload, in bytes, from ClipboardMaxMB.
 *
 * Clamped rather than trusted. Lowering it only ever helps - it shrinks what a
 * hostile host can make this window hold - but raising it without a bound would
 * let a settings box turn a bounded denial of service into an unbounded one. A
 * value of 0 or nonsense falls back to the default rather than to "no limit",
 * because the failure mode of the other reading is memory exhaustion.
 */
size_t clip_ceiling_bytes(Terminal *term)
{
    int mb = term->conf ? conf_get_int(term->conf, CONF_clipboard_max_mb)
                        : CLIP_MAX_MB_DEFAULT;
    if (mb <= 0)
        mb = CLIP_MAX_MB_DEFAULT;
    if (mb > CLIP_MAX_MB_CAP)
        mb = CLIP_MAX_MB_CAP;
    /* No lower clamp is needed: the unit is megabytes, so 1 is the smallest a
     * user can ask for and anything <= 0 has already become the default. */
    return (size_t)mb * 1024 * 1024;
}
#endif

#ifdef KITTY_SIXEL
/*
 * KiTTY: a DCS whose string so far is at most three numeric parameters and
 * a final 'q' is Sixel (DCS P1 ; P2 ; P3 q): with the setting on, the
 * decoder starts and every later byte goes to it as it arrives - the
 * picture is never held in osc_string, whose ceiling stays OSC_STR_MAX for
 * every other DCS. Anything else before the 'q' ("$q" DECRQSS, "+q"
 * XTGETTCAP) is not Sixel.
 */
static void sixel_detect(Terminal *term)
{
    unsigned params[3] = { 0, 0, 0 };
    int n = 0, i, len = term->osc_strlen;
    const char *s = term->osc_string;

    if (term->osc_type != OSCLIKE_DCS || len < 1 || len > 32 ||
        s[len - 1] != 'q' || !conf_get_bool(term->conf, CONF_sixel_images))
        return;
    for (i = 0; i < len - 1; i++) {
        if (s[i] == ';') {
            if (++n > 2)
                return;
        } else if (s[i] >= '0' && s[i] <= '9') {
            if (params[n] < 100000)
                params[n] = params[n] * 10 + (unsigned)(s[i] - '0');
        } else {
            return;
        }
    }
    kitty_gfx_sixel_start(term, params, n + 1);
    term->osc_strlen = 0;
}
#endif

static void osc_addchar(Terminal *term, unsigned char c)
{
#ifdef KITTY_SIXEL
    if (term->sixel) {                 /* KiTTY: Sixel data, streamed */
        kitty_gfx_sixel_feed(term, c);
        return;
    }
#endif
    if ((size_t)term->osc_strlen >= term->osc_str_limit) {
        term->osc_str_overflow = true;
#ifdef MOD_FAR2L
        /* KiTTY: a far2l payload past its ceiling keeps its last base64
         * characters, so it can still be answered (far2l_overflow_answer) */
        if (term->osc_type == OSCLIKE_APC &&
            term->osc_strlen >= FAR2L_DATA_PREFIX_LEN &&
            !memcmp(term->osc_string, FAR2L_DATA_PREFIX, FAR2L_DATA_PREFIX_LEN) &&
            f2l_b64_char(c)) {
            term->far2l_tail[term->far2l_tail_n % FAR2L_TAIL_RING] = (char)c;
            term->far2l_tail_n++;
        }
#endif
        return;
    }
    /* +2 rather than +1: room for this byte AND for the terminating NUL that
     * do_osc writes at osc_string[osc_strlen]. */
    if ((size_t)term->osc_strlen + 2 > term->osc_strsize) {
        size_t newsize = term->osc_strsize * 2;
        if (newsize > term->osc_str_limit + 1)
            newsize = term->osc_str_limit + 1;
        term->osc_string = sresize(term->osc_string, newsize, char);
        term->osc_strsize = newsize;
    }
    term->osc_string[term->osc_strlen++] = (char)c;

#ifdef MOD_FAR2L
    /*
     * KiTTY: a far2l clipboard payload has just identified itself, so raise this
     * sequence's ceiling.
     *
     * It has to happen here rather than at osc_start(), because an APC sequence
     * gives no clue what it is until its first few bytes have arrived - there is
     * no numeric argument to switch on the way OSC 52 has. Six bytes in, "far2l:"
     * is unambiguous.
     *
     * This is the bug that made far2l clipboard SET fail silently for anything
     * over ~2 KB: the payload shares the OSC accumulation buffer, whose APC
     * ceiling was OSC_STR_MAX, so a real copied selection was truncated by the
     * parser and then dropped by the guard in far2l_process_payload - no message,
     * nothing pasted. It is also why the far2l hands-on test never convinced
     * anybody.
     *
     * Only the DATA prefix "far2l:" is grown. The handshake sequences ("far2l1",
     * "far2l0") are a few bytes and keep the ordinary ceiling, so announcing
     * far2l support does not by itself buy a host a large buffer.
     */
    if (term->osc_strlen == FAR2L_DATA_PREFIX_LEN &&
        term->osc_type == OSCLIKE_APC &&
        term->osc_str_limit == OSC_STR_MAX &&
        !memcmp(term->osc_string, FAR2L_DATA_PREFIX, FAR2L_DATA_PREFIX_LEN))
        term->osc_str_limit = clip_ceiling_bytes(term);
#endif
#ifdef MOD_PERSO
    /* KiTTY: an APC whose first byte is 'G' is the kitty graphics protocol;
     * its ceiling is raised the same way, only with the setting on - off,
     * the sequence stays at the ordinary ceiling and is ignored in do_osc. */
    if (term->osc_strlen == 1 && c == 'G' &&
        term->osc_type == OSCLIKE_APC &&
        term->osc_str_limit == OSC_STR_MAX &&
        conf_get_bool(term->conf, CONF_kitty_graphics))
        term->osc_str_limit = OSC_STR_MAX_GFX;
    /* KiTTY: OSC 1337 File= / FilePart= carry an iTerm2 inline image; the
     * other 1337 commands (and MultipartFile=, only arguments) keep the
     * ordinary ceiling */
    if ((term->osc_strlen == 5 || term->osc_strlen == 9) &&
        term->osc_type == OSCLIKE_OSC && term->esc_args[0] == 1337 &&
        term->osc_str_limit == OSC_STR_MAX &&
        (term->osc_strlen == 5 ? !memcmp(term->osc_string, "File=", 5)
                               : !memcmp(term->osc_string, "FilePart=", 9)) &&
        conf_get_bool(term->conf, CONF_iterm_images))
        term->osc_str_limit = OSC_STR_MAX_ITERM;
#endif
#ifdef KITTY_SIXEL
    if (c == 'q' && term->osc_type == OSCLIKE_DCS)
        sixel_detect(term);
#endif
}

#ifdef MOD_PERSO

/*
 * KiTTY: the kitty keyboard protocol's flag stacks, one per screen (the
 * specification wants the alternate screen's program to leave the main
 * screen's mode alone). The current flags are the top entry, or 0 with the
 * stack empty; a push of a full stack drops the oldest entry; a set without
 * a stack entry changes the current flags alone, so the next pop still
 * returns to 0. A reset (power_on) empties both.
 */
unsigned term_kkp_flags(Terminal *term)
{
    return term ? term->kkp_flags[term->alt_which ? 1 : 0] : 0;
}

static void kkp_push(Terminal *term, unsigned flags)
{
    int s = term->alt_which ? 1 : 0;

    if (term->kkp_depth[s] == KKP_STACK_MAX) {
        memmove(term->kkp_stack[s], term->kkp_stack[s] + 1,
                (KKP_STACK_MAX - 1) * sizeof(term->kkp_stack[s][0]));
        term->kkp_depth[s]--;
    }
    term->kkp_stack[s][term->kkp_depth[s]++] = flags & KKP_ALL_FLAGS;
    term->kkp_flags[s] = flags & KKP_ALL_FLAGS;
}

static void kkp_pop(Terminal *term, unsigned n)
{
    int s = term->alt_which ? 1 : 0;

    if (n >= (unsigned)term->kkp_depth[s])
        term->kkp_depth[s] = 0;
    else
        term->kkp_depth[s] -= (int)n;
    term->kkp_flags[s] = term->kkp_depth[s] ?
        term->kkp_stack[s][term->kkp_depth[s] - 1] : 0;
}

static void kkp_set(Terminal *term, unsigned flags, unsigned mode)
{
    int s = term->alt_which ? 1 : 0;
    unsigned cur = term->kkp_flags[s];

    flags &= KKP_ALL_FLAGS;
    switch (mode) {
      case 2: cur |= flags; break;
      case 3: cur &= ~flags; break;
      default: cur = flags; break;
    }
    term->kkp_flags[s] = cur;
    if (term->kkp_depth[s])
        term->kkp_stack[s][term->kkp_depth[s] - 1] = cur;
}
#endif /* MOD_PERSO */

#ifdef KITTY_SIXEL
/*
 * KiTTY: XTSMGRAPHICS, CSI ? Pi ; Pa ; Pv S, answered as xterm answers it
 * (charproc.c, CASE_GRAPHICS_ATTRIBUTES): exactly three parameters or no
 * answer; CSI ? Pi ; status [; value [; value]] S. Pi 1: the colour
 * registers, read (Pa 1), reset (2) and read-maximum (4) answer 256; Pi 2:
 * the Sixel geometry, read answers the screen in pixels capped at the
 * largest picture, read-maximum the largest picture. The values are fixed,
 * so a set (Pa 3) - and for the geometry a reset - is answered status 3
 * (failure); an unknown Pa status 2, an unknown Pi (ReGIS, 3, too) status 1.
 */
#define SIXEL_GEOMETRY_MAX 4096        /* 4096 x 4096: the store's 16 Mpx */
static void sixel_xtsmgraphics(Terminal *term)
{
    char rep[64];
    unsigned pi = term->esc_args[0], pa = term->esc_args[1];
    int status, v1 = 0, v2 = 0;

    if (term->esc_nargs != 3)
        return;
    if (pi == 1) {
        status = pa == 1 || pa == 2 || pa == 4 ? 0 : pa == 3 ? 3 : 2;
        v1 = 256;
    } else if (pi == 2) {
        status = pa == 1 || pa == 4 ? 0 : pa == 2 || pa == 3 ? 3 : 2;
        v1 = v2 = SIXEL_GEOMETRY_MAX;
        if (pa == 1 && term->cellpix_x > 0 && term->cellpix_y > 0) {
            if (term->cols * term->cellpix_x < v1)
                v1 = term->cols * term->cellpix_x;
            if (term->rows * term->cellpix_y < v2)
                v2 = term->rows * term->cellpix_y;
        }
    } else {
        status = 1;
    }
    if (status != 0)
        snprintf(rep, sizeof(rep), "\033[?%u;%dS", pi, status);
    else if (pi == 1)
        snprintf(rep, sizeof(rep), "\033[?1;0;%dS", v1);
    else
        snprintf(rep, sizeof(rep), "\033[?2;0;%d;%dS", v1, v2);
    kitty_term_send_reply(term, rep, strlen(rep));
}
#endif

#ifdef MOD_PERSO
/*
 * KiTTY: the DA1 attributes this session really has, ';'-separated in
 * ascending order, without the class: 1 132 columns (DECCOLM, not with
 * remote resizing off), 2 printer port (a printer is set for the session,
 * MC prints to it), 4 Sixel (SixelImages), 22 ANSI colour (not with ANSI
 * colour off), 52 OSC 52 clipboard (writes not set to Deny). The rest of
 * xterm's and mintty's list (selective erase, user-defined keys, national
 * character sets, rectangular editing, ...) is not implemented here and
 * never claimed. Built on every call.
 */
void term_da1_attributes(Terminal *term, char *buf, size_t size)
{
    strbuf *sb = strbuf_new();
    if (!term->no_remote_resize)
        put_dataz(sb, ";1");
    if (*conf_get_str(term->conf, CONF_printer))
        put_dataz(sb, ";2");
#ifdef KITTY_SIXEL
    if (conf_get_bool(term->conf, CONF_sixel_images))
        put_dataz(sb, ";4");
#endif
    if (term->ansi_colour)
        put_dataz(sb, ";22");
    if (term->osc52_allowed != OSC52_CLIPBOARD_DENY)
        put_dataz(sb, ";52");
    if (size)
        snprintf(buf, size, "%s", sb->len ? sb->s + 1 : "");
    strbuf_free(sb);
}
#endif

/*
 * KiTTY: the answer to DA1 (CSI c) and DECID (ESC Z). One set by CSI 50 ...
 * c is sent as it is. Otherwise, with ReportVT220 on (the default), a
 * VT220 with the attributes this session has at the time of the query,
 * ESC [ ? 62 ; <term_da1_attributes> c; off, the VT102 answer, id_string
 * (ESC [ ? 6 c).
 */
const char *term_da1_answer(Terminal *term)
{
#ifdef MOD_PERSO
    if (!term->da1_custom && conf_get_bool(term->conf, CONF_report_vt220)) {
        char attrs[48];
        term_da1_attributes(term, attrs, sizeof(attrs));
        snprintf(term->da1_buf, sizeof(term->da1_buf), "\033[?62%s%sc",
                 *attrs ? ";" : "", attrs);
        return term->da1_buf;
    }
#endif
    return term->id_string;
}

#ifdef MOD_PERSO
/* KiTTY: the cursor's row is drawn again whole at the next update, for a
 * cursor that changed shape or blink where it stands: its cell alone would
 * compare equal and keep the old cursor's pixels. */
static void term_cursor_row_redraw(Terminal *term)
{
    int y = term->curs.y - term->disptop;
    if (term->disptext && y >= 0 && y < term->rows) {
        for (int j = 0; j < term->cols; j++)
            term->disptext[y]->chars[j].attr |= ATTR_INVALID;
        kitty_kd_row(term, y);
    }
    term_schedule_update(term);
}

/*
 * KiTTY: DECSCUSR, CSI Ps SP q, as xterm: 1 blinking block, 2 steady block,
 * 3 blinking underline, 4 steady underline, 5 blinking bar, 6 steady bar.
 * 0 (or no Ps) gives the cursor back to the session's shape and blink
 * (Window > Appearance) - xterm's 0 is a blinking block, but here the
 * user's choice is the default. A Ps above 6 is ignored. The program's
 * choice stays until 0 or a reset (RIS, Reset terminal; power_on); Change
 * Settings keeps it (term_copy_stuff_from_conf). The front end reads the
 * shape through term_cursor_type(); WYULCURM's big cursor still wins.
 */
static void term_set_cursor_style(Terminal *term, unsigned ps)
{
    if (ps > 6)
        return;
    term->decscusr = ps;
    term->blink_cur = ps ? (ps & 1) != 0 : term->conf_blink_cur;
    term->cblinker = true;             /* a new shape starts visible */
    term_schedule_cblink(term);
    term_cursor_row_redraw(term);
}

/*
 * KiTTY: a colour in ':' sub-parameters (ITU T.416), the values after the
 * 38 / 48: "5:n" a palette index (0-255), "2:<cs>:r:g:b" true colour with
 * the colour-space id (empty in the common 38:2::r:g:b; ITU's unused and
 * tolerance fields after b are allowed and ignored), "2:r:g:b" xterm's form
 * without the id. Returns 5 with *index, 2 with *rgb, 0 for anything else.
 * SGR 58 (underline colour) is to read its colour through this as well.
 */
static int term_sgr_sub_colour(unsigned *sub, int n, unsigned *index,
                               optionalrgb *rgb)
{
    if (n == 2 && sub[0] == 5 && sub[1] < 256) {
        *index = sub[1];
        return 5;
    }
    if (sub[0] == 2 && n == 4) {
        parse_optionalrgb(rgb, sub + 1);
        return 2;
    }
    if (sub[0] == 2 && n >= 5 && n <= 8) {
        parse_optionalrgb(rgb, sub + 2);
        return 2;
    }
    return 0;
}

/*
 * KiTTY: SGR, one parameter at *ip of a sequence with sub-parameters. A
 * plain one (none follow it) returns false for the ordinary switch. One
 * with sub-parameters is taken whole and *ip moved past them: 38 and 48
 * set the colour, 58 the underline colour, 4:n the underline style (0 none,
 * 1 single, 2 double, 3 curly, 4 dotted, 5 dashed); anything else - a
 * malformed list, an unknown style - is ignored without touching the
 * parameters around it. A stray sub-parameter (after a parameter the switch
 * took with its ';' arguments) is skipped.
 */
static bool term_sgr_subparams(Terminal *term, int *ip)
{
    int i = *ip, n = 0, kind;
    unsigned index = 0;
    optionalrgb rgb = optionalrgb_none;

    if (term->esc_sub[i])
        return true;
    while (i + 1 + n < term->esc_nargs && term->esc_sub[i + 1 + n])
        n++;
    if (!n)
        return false;
    *ip = i + n;
    if (term->esc_args[i] == 4) {
        static const unsigned char styles[] = {
            0, UL_STYLE_SINGLE, UL_STYLE_DOUBLE, UL_STYLE_CURLY,
            UL_STYLE_DOTTED, UL_STYLE_DASHED };
        unsigned s = term->esc_args[i + 1];
        if (n != 1 || s >= lenof(styles))
            return true;
        if (s == 0)
            term->curr_attr &= ~ATTR_UNDER;
        else
            term->curr_attr |= ATTR_UNDER;
        term->curr_truecolour.ul.mode =
            (term->curr_truecolour.ul.mode & ~UL_STYLE_MASK) | styles[s];
        return true;
    }
    kind = term_sgr_sub_colour(term->esc_args + i + 1, n, &index, &rgb);
    if (!kind)
        return true;
    switch (term->esc_args[i]) {
      case 38:
        if (kind == 5) {
            term->curr_attr &= ~ATTR_FGMASK;
            term->curr_attr |= index << ATTR_FGSHIFT;
            term->curr_truecolour.fg = optionalrgb_none;
        } else
            term->curr_truecolour.fg = rgb;
        break;
      case 48:
        if (kind == 5) {
            term->curr_attr &= ~ATTR_BGMASK;
            term->curr_attr |= index << ATTR_BGSHIFT;
            term->curr_truecolour.bg = optionalrgb_none;
        } else
            term->curr_truecolour.bg = rgb;
        break;
      case 58:
        term->curr_truecolour.ul.mode =
            (term->curr_truecolour.ul.mode & UL_STYLE_MASK) |
            (kind == 5 ? UL_COLOUR_INDEX : UL_COLOUR_RGB);
        if (kind == 5) {
            term->curr_truecolour.ul.r = (unsigned char)index;
            term->curr_truecolour.ul.g = term->curr_truecolour.ul.b = 0;
        } else {
            term->curr_truecolour.ul.r = rgb.r;
            term->curr_truecolour.ul.g = rgb.g;
            term->curr_truecolour.ul.b = rgb.b;
        }
        break;
    }
    return true;
}
#endif

#ifdef MOD_PERSO
/*
 * KiTTY: the cursor after an image placement (kitty APC _G, iTerm2 OSC 1337)
 * moves dy rows down and dx columns right. The rows go as line feeds, so an
 * image placed near the bottom scrolls the screen (into the scrollback) and
 * is seen whole, as in kitty and WezTerm, rather than cut off at the last
 * row; the columns are then clamped to the line like any cursor move.
 */
void gfx_cursor_advance(Terminal *term, int dx, int dy)
{
    if (!dx && !dy)
        return;
    /* the picture at the cursor climbs with a region scroll its own line
     * feeds cause, even where it hangs below the bottom margin */
    kitty_gfx_carry_begin(term);
    while (dy-- > 0) {
        if (term->curs.y == term->marg_b)
            scroll(term, term->marg_t, term->marg_b, 1, true);
        else if (term->curs.y < term->rows - 1)
            term->curs.y++;
    }
    kitty_gfx_carry_end(term);
    move(term, term->curs.x + dx, term->curs.y, 0);
    seen_disp_event(term);
}
#endif

/*
 * Process an OSC or similar sequence, with a whole embedded string,
 * like setting the window title or icon name.
 */
static void do_osc(Terminal *term)
{
#ifdef MOD_PERSO
    /* KiTTY: the DCS strings it answers (kitty_osc_dcs) */
    if (kitty_osc_dcs(term))
        return;
#endif
#ifdef KITTY_SIXEL
    /* KiTTY: the ST of a Sixel picture: placed, the cursor moved as xterm
     * moves it (kitty_gfx_sixel_end) */
    if (term->sixel) {
        int dx, dy;
        kitty_gfx_sixel_end(term, &dx, &dy);
        gfx_cursor_advance(term, dx, dy);
        return;
    }
#endif
#ifdef MOD_FAR2L
    /*
     * KiTTY far2l terminal extensions (APC-based).  far2l announces itself with
     * an APC sequence \x1b_far2l1\x07 (enable) / \x1b_far2l0\x07 (disable) and
     * sends base64 payloads as \x1b_far2l:...\x07.  We recognise the handshake
     * and reply \x1b_far2lok\x07 so far2l knows extensions are supported, then
     * decode the base64 payloads and serve the clipboard-sync protocol (real
     * get/set against the Windows clipboard, gated by CONF_shared_clipboard).
     * Ported from putty4far2l (PuTTY 0.78.5 far2l branch).
     */
    if (term->osc_type == OSCLIKE_APC) {
        term->osc_string[term->osc_strlen] = '\0';
#ifdef MOD_PERSO
        /* KiTTY: the kitty graphics protocol, APC _G (kitty_gfx_term.c).
         * The reply goes through the raw seam; the cursor moves past the
         * placement (gfx_cursor_advance). */
        if (term->osc_strlen >= 1 && term->osc_string[0] == 'G' &&
            conf_get_bool(term->conf, CONF_kitty_graphics)) {
            int dx, dy;
            kitty_gfx_apc(term, term->osc_string + 1, term->osc_strlen - 1,
                          term->osc_str_overflow, &dx, &dy);
            gfx_cursor_advance(term, dx, dy);
            return;
        }
#endif
        if (strncmp(term->osc_string, "far2l", 5) == 0) {
            const char *arg = term->osc_string + 5;
            if (arg[0] == '1') {
                /* KiTTY: a new activation waits for the client's 'x' before
                 * keys become events; a repeated far2l1 keeps the state. */
                if (!term->far2l_ext) {
                    term->far2l_events_armed = false;
                    term->far2l_input_gen++;
                    kitty_far2l_events_changed(term);
                }
                term->far2l_ext = 1;
                /* seed clipboard permission from config for this session */
                term->clip_allowed = conf_get_int(term->conf, CONF_shared_clipboard);
                /* a new activation starts closed: no open clipboard, no box,
                 * and no read before the next paste */
                far2l_reset_state(term);
                {
                    /* Through the same seam as every other far2l and OSC 52
                     * reply, NOT ldisc_send(): ldisc feeds the local line
                     * editor, so with local line editing on (the default for
                     * Raw) this acknowledgement is appended to whatever the user
                     * is typing and leaves only when they press Return. far2l
                     * would sit waiting for a handshake that had already been
                     * "sent". Exactly the bug fixed in the clipboard replies -
                     * this one survived because it is the one far2l message that
                     * was not going through the seam. */
                    static const char ok[] = "\x1b_far2lok\x07";
                    kitty_term_send_reply(term, ok, sizeof(ok) - 1);
                }
            } else if (arg[0] == '0') {
                term->far2l_ext = 0;
                term->far2l_features = 0;   /* KiTTY: negotiated features end too */
                term->far2l_events_armed = false;
                term->far2l_input_gen++;
                kitty_far2l_events_changed(term);
                kitty_far2l_images_reset(term);   /* KiTTY: its images are dropped */
                term->clip_allowed = conf_get_int(term->conf, CONF_shared_clipboard);
                far2l_reset_state(term);   /* far2l left: drop what it held */
            } else if (arg[0] == ':') {
                far2l_process_payload(term);
            }
            return;
        }
        /* non-far2l APC: fall through to the normal (no-op) handling below */
    }
#endif
    switch (term->osc_type) {
      case OSCLIKE_OSC_W:
        while (term->osc_strlen--)
            term->wordness[(unsigned char)term->osc_string[term->osc_strlen]] =
                term->esc_args[0];
        break;
      case OSCLIKE_OSC:
        term->osc_string[term->osc_strlen] = '\0';
#ifdef MOD_PERSO
        /* KiTTY: the OSC numbers it adds or answers (kitty_osc_dispatch) */
        if (kitty_osc_dispatch(term))
            break;
#endif
        switch (term->esc_args[0]) {
          case 0:
          case 1:
            if (!term->no_remote_wintitle) {
#ifdef MOD_PERSO
                /* KiTTY: the host's icon title; the shown one is computed */
                sfree(term->host_icon_title);
                term->host_icon_title = dupstr(term->osc_string);
                term->host_icon_title_codepage = term->ucsdata->line_codepage;
                term_titles_compute(term, false);
#else
                sfree(term->icon_title);
                term->icon_title = dupstr(term->osc_string);
                term->icontitle_codepage = term->ucsdata->line_codepage;
                term->win_icon_title_pending = true;
                term_schedule_update(term);
#endif
            }
            if (term->esc_args[0] == 1)
                break;
            /* fall through: parameter 0 means set both */
          case 2:
          case 21:
#ifdef MOD_PERSO
            /* KiTTY: a title "user@host: ~/dir" names the shell's host,
             * shown or not (term_hostsig_title) */
            term_hostsig_title(term, term->osc_string);
#endif
            if (!term->no_remote_wintitle) {
#ifdef MOD_PERSO
                /* KiTTY: the host's title; the shown one is computed */
                sfree(term->host_title);
                term->host_title = dupstr(term->osc_string);
                term->host_title_codepage = term->ucsdata->line_codepage;
                term_titles_compute(term, false);
#else
                sfree(term->window_title);
                term->window_title = dupstr(term->osc_string);
                term->wintitle_codepage = term->ucsdata->line_codepage;
                term->win_title_pending = true;
                term_schedule_update(term);
#endif
            }
            break;
          case 4:
            if (term->ldisc && !strcmp(term->osc_string, "?")) {
                unsigned index = term->esc_args[1];
                if (index < OSC4_NCOLOURS) {
                    rgb colour = term->palette[index];
                    char *reply_buf = dupprintf(
                        "\033]4;%u;rgb:%04x/%04x/%04x\007", index,
                        (unsigned)colour.r * 0x0101,
                        (unsigned)colour.g * 0x0101,
                        (unsigned)colour.b * 0x0101);
                    ldisc_send(term->ldisc, reply_buf, strlen(reply_buf),
                               false);
                    sfree(reply_buf);
                }
            }
            break;
        }
        break;
      default:
        /* DCS, APC, SOS and PM are recognised as control sequences but
         * ignored. PuTTY implements no support for any of them. */
        break;
    }
}

/*
 * ANSI printing routines.
 */
static void term_print_setup(Terminal *term, char *printer)
{
    bufchain_clear(&term->printer_buf);
    term->print_job = printer_start_job(printer);
}
static void term_print_flush(Terminal *term)
{
    size_t size;
    while ((size = bufchain_size(&term->printer_buf)) > 5) {
        ptrlen data = bufchain_prefix(&term->printer_buf);
        if (data.len > size-5)
            data.len = size-5;
        printer_job_data(term->print_job, data.ptr, data.len);
        bufchain_consume(&term->printer_buf, data.len);
    }
}
static void term_print_finish(Terminal *term)
{
    size_t size;
    char c;

    if (!term->printing && !term->only_printing)
        return;                        /* we need do nothing */

    term_print_flush(term);
    while ((size = bufchain_size(&term->printer_buf)) > 0) {
        ptrlen data = bufchain_prefix(&term->printer_buf);
        c = *(char *)data.ptr;
        if (c == '\033' || c == '\233') {
            bufchain_consume(&term->printer_buf, size);
            break;
        } else {
            printer_job_data(term->print_job, &c, 1);
            bufchain_consume(&term->printer_buf, 1);
        }
    }
#ifdef _WINDOWS
    /* KiTTY: hand the clipboard printer the session's line code page so it
     * can convert the wire bytes instead of dumping them onto the clipboard
     * under the ANSI code page (cyd01/KiTTY#494). A real printer ignores
     * the code page. */
    printer_finish_job_cp(term->print_job, term->ucsdata->line_codepage);
#else
    printer_finish_job(term->print_job);
#endif
    term->print_job = NULL;
    term->printing = term->only_printing = false;
}

static void term_display_graphic_char(Terminal *term, unsigned long c)
{
    termline *cline = scrlineptr(term->curs.y);
    int width = 0;
    if (DIRECT_CHAR(c))
        width = 1;
    if (!width)
        width = term_char_width(term, c);

    if (term->wrapnext && term->wrap && width > 0) {
        cline->lattr |= LATTR_WRAPPED;
        if (term->curs.y == term->marg_b)
            scroll(term, term->marg_t, term->marg_b, 1, true);
        else if (term->curs.y < term->rows - 1)
            term->curs.y++;
        term->curs.x = 0;
        term->wrapnext = false;
        cline = scrlineptr(term->curs.y);
    }
    if (term->insert && width > 0)
        insch(term, width);
    if (term->selstate != NO_SELECTION) {
        pos cursplus = term->curs;
        incpos(cursplus);
        check_selection(term, term->curs, cursplus);
    }
#ifdef MOD_PERSO
    /* KiTTY: no call into the log for every character when the session
     * logs no printable output - logtraffic() would only return. */
    if (term->logtype == LGTYP_ASCII && term->logctx &&
        ((c & CSET_MASK) == CSET_ASCII || (c & CSET_MASK) == 0))
        logtraffic(term->logctx, (unsigned char) c, LGTYP_ASCII);
#else
    if (((c & CSET_MASK) == CSET_ASCII ||
         (c & CSET_MASK) == 0) && term->logctx)
        logtraffic(term->logctx, (unsigned char) c, LGTYP_ASCII);
#endif

    check_trust_status(term, cline);

    int linecols = term->cols;
    if (cline->trusted)
        linecols -= TRUST_SIGIL_WIDTH;

    /*
     * Before we switch on the character width, do a preliminary check for
     * cases where we might have no room at all to display a double-width
     * character. Our fallback is to substitute REPLACEMENT CHARACTER,
     * which is single-width, and it's easiest to do that _before_ having
     * to 'goto' from one switch case to another.
     */
    if (width == 2 && term->curs.x >= linecols-1) {
        /*
         * If we're in wrapping mode and the terminal is at least 2 cells
         * wide, it's OK, we have a fallback. But otherwise, substitute.
         */
        if (linecols < 2 || !term->wrap) {
            width = 1;
            c = 0xFFFD;
        }
    }

    switch (width) {
      case 2:
        /*
         * If we're about to display a double-width character starting in
         * the rightmost column (and we're in wrapping mode - the other
         * case was disposed of above), then we do something special
         * instead. We must print a space in the last column of the screen,
         * then wrap; and we also set LATTR_WRAPPED2 which instructs
         * subsequent cut-and-pasting not only to splice this line to the
         * one after it, but to ignore the space in the last character
         * position as well. (Because what was actually output to the
         * terminal was presumably just a sequence of CJK characters, and
         * we don't want a space to be pasted in the middle of those just
         * because they had the misfortune to start in the wrong parity
         * column. xterm concurs.)
         */
        check_boundary(term, term->curs.x, term->curs.y);
        check_boundary(term, term->curs.x+2, term->curs.y);
        if (term->curs.x >= linecols-1) {
            assert(term->wrap);    /* we handled the non-wrapping case above */
            copy_termchar(cline, term->curs.x,
                          &term->erase_char);
            GFX_CELLS(term->curs.y, term->curs.y,   /* KiTTY: erased */
                      term->curs.x, term->curs.x);
            cline->lattr |= LATTR_WRAPPED | LATTR_WRAPPED2;
            if (term->curs.y == term->marg_b)
                scroll(term, term->marg_t, term->marg_b,
                       1, true);
            else if (term->curs.y < term->rows - 1)
                term->curs.y++;
            term->curs.x = 0;
            cline = scrlineptr(term->curs.y);
            /* Now we must check_boundary again, of course. */
            check_boundary(term, term->curs.x, term->curs.y);
            check_boundary(term, term->curs.x+2, term->curs.y);
        }

        /* FULL-TERMCHAR */
        clear_cc(cline, term->curs.x);
        cline->chars[term->curs.x].chr = c;
        cline->chars[term->curs.x].attr = term->curr_attr;
        cline->chars[term->curs.x].truecolour =
            term->curr_truecolour;
#ifdef MOD_PERSO
        cline->chars[term->curs.x].link = term->curr_link;
#endif

        term->curs.x++;

        /* FULL-TERMCHAR */
        clear_cc(cline, term->curs.x);
        cline->chars[term->curs.x].chr = UCSWIDE;
        cline->chars[term->curs.x].attr = term->curr_attr;
        cline->chars[term->curs.x].truecolour =
            term->curr_truecolour;
#ifdef MOD_PERSO
        cline->chars[term->curs.x].link = term->curr_link;
#endif
        /* KiTTY: both cells written */
        GFX_CELLS(term->curs.y, term->curs.y, term->curs.x - 1, term->curs.x);

        break;
      case 1:
        check_boundary(term, term->curs.x, term->curs.y);
        check_boundary(term, term->curs.x+1, term->curs.y);

        /* FULL-TERMCHAR */
        clear_cc(cline, term->curs.x);
        cline->chars[term->curs.x].chr = c;
        cline->chars[term->curs.x].attr = term->curr_attr;
        cline->chars[term->curs.x].truecolour =
            term->curr_truecolour;
#ifdef MOD_PERSO
        cline->chars[term->curs.x].link = term->curr_link;
#endif
        /* KiTTY: the cell written */
        GFX_CELLS(term->curs.y, term->curs.y, term->curs.x, term->curs.x);

        break;
      case 0:
        if (term->curs.x > 0) {
            int x = term->curs.x - 1;

            /* If we're in wrapnext state, the character to combine
             * with is _here_, not to our left. */
            if (term->wrapnext)
                x++;

            /*
             * If the previous character is UCSWIDE, back up another
             * one.
             */
            if (cline->chars[x].chr == UCSWIDE) {
                assert(x > 0);
                x--;
            }

            add_cc(cline, x, c);
            seen_disp_event(term);
        }
        return;
      default:
        return;
    }
    term->curs.x++;
    if (term->curs.x >= linecols) {
        term->curs.x = linecols - 1;

        if (term->wrap) {
            if (!term->vt52_mode) {
                /* Set the wrapnext flag, so that the next character
                 * wraps, but this one doesn't. */
                term->wrapnext = true;
            } else {
                /* VT52 mode expects simpler handling, and we just
                 * wrap straight away. */
                cline->lattr |= LATTR_WRAPPED;
                if (term->curs.y == term->marg_b)
                    scroll(term, term->marg_t, term->marg_b, 1, true);
                else if (term->curs.y < term->rows - 1)
                    term->curs.y++;
                term->curs.x = 0;
                term->wrapnext = false;
            }
        }
    }
    seen_disp_event(term);
}

#ifdef MOD_PERSO
/*
 * KiTTY: a run of plain text in one pass. term_out() hands every byte to the
 * whole state machine and term_display_graphic_char() treats every character
 * as a one-off: three line lookups, two boundary checks, a trust check and a
 * "screen changed" signal each. For a run of printable characters written at
 * the cursor all of that is the same for every character of the run, so it is
 * done once per line segment here and the cells are written in a loop.
 *
 * What takes this road: printable ASCII and well-formed UTF-8 of width 1, in
 * UTF-8 mode, at top level, with nothing pending. Everything else - controls,
 * escapes, wide and combining characters, a wrap at the margin, insert mode,
 * VT52, line drawing, printer and debug logging, a malformed or incomplete
 * UTF-8 sequence - ends the run and goes through the ordinary path unchanged,
 * which is also what term_textrun_off selects (test/test_textrun.c compares
 * the two, cell for cell).
 *
 * Returns the number of bytes consumed, 0 when nothing could be taken.
 */
#if defined(KITTY_TEST_HOOKS)
bool term_textrun_off = false;   /* test/test_textrun.c switches it */
#elif defined(KITTY_TEXTRUN_OFF)
#define term_textrun_off true    /* a measurement build: the ordinary path only */
#else
#define term_textrun_off false   /* a constant everywhere else */
#endif

/* One character of a run, decoded from p[0..n): its value as
 * term_translate() would give it, its width (1 or 2 cells), the bytes it
 * takes; 0 if it cannot be part of a run. */
static size_t term_textrun_char(Terminal *term, const unsigned char *p,
                                size_t n, unsigned long *out, int *width)
{
    unsigned char b = p[0];
    unsigned long t;
    size_t len, i;
    int w;

    if (b >= 0x20 && b < 0x7F) {
        if (term->ucsdata->unitab_ctrl[b] != 0xFF)
            return 0;
        *out = b | CSET_ASCII;
        *width = 1;
        return 1;
    }
    if ((b & 0xE0) == 0xC0)      { len = 2; t = b & 0x1F; }
    else if ((b & 0xF0) == 0xE0) { len = 3; t = b & 0x0F; }
    else if ((b & 0xF8) == 0xF0) { len = 4; t = b & 0x07; }
    else return 0;
    if (len > n)
        return 0;                  /* the rest is in the next chunk */
    for (i = 1; i < len; i++) {
        if ((p[i] & 0xC0) != 0x80)
            return 0;
        t = (t << 6) | (p[i] & 0x3F);
    }
    /* term_translate()'s rejections and special cases all go the ordinary
     * way: overlong forms, C1, the line/paragraph separators, surrogates,
     * beyond U+10FFFF, U+FEFF, U+FFFE/FFFF. */
    if ((len == 2 && t < 0x80) || (len == 3 && t < 0x800) ||
        (len == 4 && t < 0x10000))
        return 0;
    if (t < 0xA0 || t == 0x2028 || t == 0x2029 ||
        (t >= 0xD800 && t < 0xE000) || t > 0x10FFFF ||
        t == 0xFEFF || t == 0xFFFE || t == 0xFFFF)
        return 0;
    /* combining (0) and unprintable (-1) characters go the ordinary way */
    w = term_char_width(term, t);
    if (w != 1 && w != 2)
        return 0;
    *out = t;
    *width = w;
    return len;
}

static size_t term_text_run(Terminal *term, const unsigned char *p, size_t n)
{
    size_t used = 0;

    if (term_textrun_off || term->termstate != TOPLEVEL ||
        term->utf8.state != 0 || term->printing ||
        term->logtype == LGTYP_DEBUG || !in_utf(term) ||
        term->insert || term->vt52_mode ||
        (term->utf8linedraw && term->cset_attr[term->cset] == CSET_LINEDRW))
        return 0;

    while (used < n && !term->wrapnext) {
        unsigned long seg[256], ch, lastc = 0;
        size_t segbytes = 0;
        int k = 0, room, x0, i, w;
        termline *cline;
        int linecols;

        /* Nothing touches the line unless a character will be written to
         * it: check_trust_status() may clear it with the erase character
         * of this moment, which is exactly when the ordinary path would. */
        if (!term_textrun_char(term, p + used, n - used, &ch, &w))
            break;
        /* this writer knows the columns it writes (kitty_kd_cols below): its
         * own fetches mark nothing, unless the line is cleared for a change
         * of trust - then the whole row */
        term->kd_quiet++;
        cline = scrlineptr(term->curs.y);
        term->kd_quiet--;
        if (cline->trusted != term->trusted)
            kitty_kd_row(term, term->curs.y);
        check_trust_status(term, cline);
        linecols = term->cols - (cline->trusted ? TRUST_SIGIL_WIDTH : 0);
        room = linecols - term->curs.x;
        if (room > (int)lenof(seg))
            room = lenof(seg);
        /* seg[] holds cells: a double-width character is itself followed by
         * UCSWIDE, as the ordinary path writes it; one that does not fit
         * before the margin ends the run (the ordinary path wraps it) */
        while (k < room && used + segbytes < n) {
            size_t len = term_textrun_char(term, p + used + segbytes,
                                           n - used - segbytes, &ch, &w);
            if (!len || k + w > room)
                break;
            seg[k++] = ch;
            if (w == 2)
                seg[k++] = UCSWIDE;
            lastc = ch;
            segbytes += len;
        }
        if (k == 0)
            break;

        /* The two ends only: every cell in between is overwritten, so a wide
         * character split inside the segment disappears with it. */
        x0 = term->curs.x;
        term->kd_quiet++;              /* the same row, columns x0-1 .. x0+k */
        check_boundary(term, x0, term->curs.y);
        check_boundary(term, x0 + k, term->curs.y);
        term->kd_quiet--;
        for (i = 0; i < k; i++) {
            /* FULL-TERMCHAR; the array after check_boundary(), which may
             * have resized the line */
            clear_cc(cline, x0 + i);
            cline->chars[x0 + i].chr = seg[i];
            cline->chars[x0 + i].attr = term->curr_attr;
            cline->chars[x0 + i].truecolour = term->curr_truecolour;
            cline->chars[x0 + i].link = term->curr_link;
        }
        kitty_kd_cols(term, term->curs.y, x0 > 0 ? x0 - 1 : 0, x0 + k + 1);
        GFX_CELLS(term->curs.y, term->curs.y, x0, x0 + k - 1);
        /* exactly what the ordinary path logs: ASCII and code points below
         * U+0100, a byte each */
        if (term->logtype == LGTYP_ASCII && term->logctx)
            for (i = 0; i < k; i++)
                if ((seg[i] & CSET_MASK) == CSET_ASCII ||
                    (seg[i] & CSET_MASK) == 0)
                    logtraffic(term->logctx, (unsigned char) seg[i],
                               LGTYP_ASCII);

        term->curs.x = x0 + k;
        if (term->curs.x >= linecols) {
            term->curs.x = linecols - 1;
            if (term->wrap)
                term->wrapnext = true;
        }
        /* The selection checks the ordinary path makes, per character and in
         * the same cells: the character's first cell before it is written,
         * the cursor's cell after it moved. Only while a selection exists. */
        for (i = 0; i < k && term->selstate != NO_SELECTION; i++) {
            pos a, b;
            int nx;
            if (seg[i] == UCSWIDE)
                continue;
            nx = x0 + i + ((i + 1 < k && seg[i + 1] == UCSWIDE) ? 2 : 1);
            if (nx >= linecols)
                nx = linecols - 1;
            a.y = b.y = term->curs.y;
            a.x = b.x = x0 + i;
            incpos(b);
            check_selection(term, a, b);
            a.x = b.x = nx;
            incpos(b);
            check_selection(term, a, b);
        }
        term->last_graphic_char = lastc;
        seen_disp_event(term);
        used += segbytes;
        if (k < room && used < n)
            break;                     /* stopped at a byte the run cannot take */
    }
    return used;
}
#endif

static strbuf *term_input_data_from_unicode(
    Terminal *term, const wchar_t *widebuf, size_t len)
{
    strbuf *buf = strbuf_new();

    if (in_utf(term)) {
        /*
         * Translate input wide characters into UTF-8 to go in the
         * terminal's input data queue.
         */
        for (size_t i = 0; i < len; i++) {
            unsigned long ch = widebuf[i];

            if (IS_SURROGATE(ch)) {
#ifdef PLATFORM_IS_UTF16
                if (i+1 < len) {
                    unsigned long ch2 = widebuf[i+1];
                    if (IS_SURROGATE_PAIR(ch, ch2)) {
                        ch = FROM_SURROGATES(ch, ch2);
                        i++;
                    }
                } else
#endif
                {
                    /* Unrecognised UTF-16 sequence */
                    ch = '.';
                }
            }

            put_utf8_char(buf, ch);
        }
    } else {
        /*
         * Call to the character-set subsystem to translate into
         * whatever charset the terminal is currently configured in.
         *
         * Since the terminal doesn't currently support any multibyte
         * character set other than UTF-8, we can assume here that
         * there will be at most one output byte per input wchar_t.
         * (But also we must allow space for the trailing NUL that
         * wc_to_mb will write.)
         */
        put_wc_to_mb(buf, term->ucsdata->line_codepage, widebuf, len, "");
    }

    return buf;
}

/*
 * KiTTY: write a wide (Unicode) string to the terminal DISPLAY, encoded in the
 * terminal's current charset (UTF-8, or its configured line codepage) exactly
 * as term_data() will decode it. Lets locally-injected messages use Unicode
 * without risking mojibake on a non-UTF-8 session (a non-representable
 * character degrades to the codepage's default rather than corrupting bytes).
 */
size_t term_data_wide(Terminal *term, const wchar_t *widebuf, size_t len)
{
    strbuf *buf = term_input_data_from_unicode(term, widebuf, len);
    size_t ret = term_data(term, buf->s, buf->len);
    strbuf_free(buf);
    return ret;
}

static strbuf *term_input_data_from_charset(
    Terminal *term, int codepage, const char *str, size_t len)
{
    if (codepage < 0) {
        strbuf *buf = strbuf_new();
        put_data(buf, str, len);
        return buf;
    } else {
        strbuf *wide = strbuf_new();
        put_mb_to_wc(wide, codepage, str, len);
        strbuf *buf = term_input_data_from_unicode(
            term, (const wchar_t *)wide->s, wide->len / sizeof(wchar_t));
        strbuf_free(wide);
        return buf;
    }

}

static inline void term_bracketed_paste_start(Terminal *term)
{
    ptrlen seq = PTRLEN_LITERAL("\033[200~");
    if (term->ldisc)
        ldisc_send(term->ldisc, seq.ptr, seq.len, false);
    term->bracketed_paste_active = true;
}

static inline void term_bracketed_paste_stop(Terminal *term)
{
    if (!term->bracketed_paste_active)
        return;

    ptrlen seq = PTRLEN_LITERAL("\033[201~");
    if (term->ldisc)
        ldisc_send(term->ldisc, seq.ptr, seq.len, false);
    term->bracketed_paste_active = false;
}

static inline void term_keyinput_internal(
    Terminal *term, const void *buf, int len, bool interactive)
{
    if (term->srm_echo) {
        /*
         * Implement the terminal-level local echo behaviour that
         * ECMA-48 specifies when terminal mode 12 is configured off
         * (ESC[12l). In this mode, data input to the terminal via the
         * keyboard is also added to the output buffer. But this
         * doesn't apply to escape sequences generated as session
         * input _within_ the terminal, e.g. in response to terminal
         * query sequences, or the bracketing sequences of bracketed
         * paste mode. Those will be sent directly via
         * ldisc_send(term->ldisc, ...) and won't go through this
         * function.
         */

        /* Mimic the special case of negative length in ldisc_send */
        int true_len = len >= 0 ? len : strlen(buf);

        bufchain_add(&term->inbuf, buf, true_len);
        term_added_data(term, false);
    }
    if (interactive)
        term_bracketed_paste_stop(term);
    if (term->ldisc)
        ldisc_send(term->ldisc, buf, len, interactive);
    term_seen_key_event(term);
}

unsigned long term_translate(
    Terminal *term, struct term_utf8_decode *utf8, unsigned char c)
{
    if (in_utf(term)) {
        switch (utf8->state) {
          case 0:
            if (c < 0x80) {
                /* UTF-8 must be stateless so we ignore iso2022. */
                if (term->ucsdata->unitab_ctrl[c] != 0xFF)  {
                    return term->ucsdata->unitab_ctrl[c];
                } else if ((term->utf8linedraw) &&
                           (term->cset_attr[term->cset] == CSET_LINEDRW)) {
                    /* Linedraw characters are explicitly enabled */
                    return c | CSET_LINEDRW;
                } else {
                    return c | CSET_ASCII;
                }
            } else if ((c & 0xe0) == 0xc0) {
                utf8->size = utf8->state = 1;
                utf8->chr = (c & 0x1f);
            } else if ((c & 0xf0) == 0xe0) {
                utf8->size = utf8->state = 2;
                utf8->chr = (c & 0x0f);
            } else if ((c & 0xf8) == 0xf0) {
                utf8->size = utf8->state = 3;
                utf8->chr = (c & 0x07);
            } else if ((c & 0xfc) == 0xf8) {
                utf8->size = utf8->state = 4;
                utf8->chr = (c & 0x03);
            } else if ((c & 0xfe) == 0xfc) {
                utf8->size = utf8->state = 5;
                utf8->chr = (c & 0x01);
            } else {
                return UCSINVALID;
            }
            return UCSINCOMPLETE;
          case 1:
          case 2:
          case 3:
          case 4:
          case 5:
            if ((c & 0xC0) != 0x80) {
                utf8->state = 0;
                return UCSTRUNCATED;   /* caller will then give us the
                                        * same byte again */
            }
            utf8->chr = (utf8->chr << 6) | (c & 0x3f);
            if (--utf8->state)
                return UCSINCOMPLETE;

            unsigned long t = utf8->chr;

            /* Is somebody trying to be evil! */
            if (t < 0x80 ||
                (t < 0x800 && utf8->size >= 2) ||
                (t < 0x10000 && utf8->size >= 3) ||
                (t < 0x200000 && utf8->size >= 4) ||
                (t < 0x4000000 && utf8->size >= 5))
                return UCSINVALID;

            /* High controls are probably a Baaad idea too. */
            if (t < 0xA0)
                return 0xFFFD;

            /* The UTF-16 surrogates are not nice either. */
            /*       The standard give the option of decoding these:
             *       I don't want to! */
            if (t >= 0xD800 && t < 0xE000)
                return UCSINVALID;

            /* ISO 10646 characters now limited to UTF-16 range. */
            if (t > 0x10FFFF)
                return UCSINVALID;

            /* U+FEFF is best seen as a null. */
            if (t == 0xFEFF)
                return UCSINCOMPLETE;
            /* But U+FFFE is an error. */
            if (t == 0xFFFE || t == 0xFFFF)
                return UCSINVALID;

            return t;
        }
    } else if (term->sco_acs &&
               (c!='\033' && c!='\012' && c!='\015' && c!='\b')) {
        /* Are we in the nasty ACS mode? Note: no sco in utf mode. */
        if (term->sco_acs == 2)
            c |= 0x80;

        return c | CSET_SCOACS;
    } else {
        switch (term->cset_attr[term->cset]) {
            /*
             * Linedraw characters are different from 'ESC ( B'
             * only for a small range. For ones outside that
             * range, make sure we use the same font as well as
             * the same encoding.
             */
          case CSET_LINEDRW:
            if (term->ucsdata->unitab_ctrl[c] != 0xFF)
                return term->ucsdata->unitab_ctrl[c];
            else
                return c | CSET_LINEDRW;
            break;

          case CSET_GBCHR:
            /* If UK-ASCII, make the '#' a LineDraw Pound */
            if (c == '#')
                return '}' | CSET_LINEDRW;
            /* fall through */

          case CSET_ASCII:
            if (term->ucsdata->unitab_ctrl[c] != 0xFF)
                return term->ucsdata->unitab_ctrl[c];
            else
                return c | CSET_ASCII;
            break;
          case CSET_SCOACS:
            if (c >= ' ')
                return c | CSET_SCOACS;
            break;
        }
    }
    return c;
}

/*
 * Remove everything currently in `inbuf' and stick it up on the
 * in-memory display. There's a big state machine in here to
 * process escape sequences...
 */
static void term_out(Terminal *term, bool called_from_term_data)
{
    unsigned long c;
    int unget;
    const unsigned char *chars;
    size_t nchars_got = 0, nchars_used = 0;

    /*
     * During drag-selects, we do not process terminal input, because
     * the user will want the screen to hold still to be selected.
     */
    if (term->selstate == DRAGGING)
        return;

    unget = -1;

    chars = NULL;                      /* placate compiler warnings */
    while (nchars_got < nchars_used ||
           unget != -1 ||
           bufchain_size(&term->inbuf) > 0) {
        if (unget != -1) {
            /*
             * Handle a character we left in 'unget' the last time
             * round this loop. This happens if a UTF-8 sequence is
             * aborted early, by containing fewer continuation bytes
             * than its introducer expected: the non-continuation byte
             * that interrupted the sequence must now be processed
             * as a fresh piece of input in its own right.
             */
            c = unget;
            unget = -1;
        } else {
            /*
             * If we're waiting for a terminal resize triggered by an
             * escape sequence, we defer processing the terminal
             * output until we receive acknowledgment from the front
             * end that the resize has happened, so that further
             * output will be processed in the context of the new
             * size.
             *
             * This test goes inside the main while-loop, so that we
             * exit early if we encounter a resize escape sequence
             * part way through term->inbuf.
             *
             * It's also in the branch of this if statement that
             * doesn't deal with a character left in 'unget' by the
             * previous loop iteration, because if we break out of
             * this loop with an ungot character still pending, we'll
             * lose it. (And in any case, if the previous thing that
             * happened was a truncated UTF-8 sequence, then it won't
             * have scheduled a pending resize.)
             */
            if (term->win_resize_pending != WIN_RESIZE_NO)
                break;

            if (nchars_got == nchars_used) {
                /* Delete the previous chunk from the bufchain */
                bufchain_consume(&term->inbuf, nchars_used);
                nchars_used = 0;

                if (bufchain_size(&term->inbuf) == 0)
                    break;             /* no more data */

                ptrlen data = bufchain_prefix(&term->inbuf);
                chars = data.ptr;
                nchars_got = data.len;
                assert(chars != NULL);
                assert(nchars_used < nchars_got);
            }
#ifdef MOD_PERSO
            /* KiTTY: plain text in runs, see term_text_run() */
            {
                size_t run = term_text_run(term, chars + nchars_used,
                                           nchars_got - nchars_used);
                if (run) {
                    nchars_used += run;
                    continue;
                }
            }
#endif
            c = chars[nchars_used++];

            /*
             * Optionally log the session traffic to a file. Useful for
             * debugging and possibly also useful for actual logging.
             */
            if (term->logtype == LGTYP_DEBUG && term->logctx)
                logtraffic(term->logctx, (unsigned char) c, LGTYP_DEBUG);
        }

        /* Note only VT220+ are 8-bit VT102 is seven bit, it shouldn't even
         * be able to display 8-bit characters, but I'll let that go 'cause
         * of i18n.
         */

        /*
         * If we're printing, add the character to the printer
         * buffer.
         */
        if (term->printing) {
            bufchain_add(&term->printer_buf, &c, 1);

            /*
             * If we're in print-only mode, we use a much simpler
             * state machine designed only to recognise the ESC[4i
             * termination sequence.
             */
            if (term->only_printing) {
                if (c == '\033')
                    term->print_state = 1;
                else if (c == (unsigned char)'\233')
                    term->print_state = 2;
                else if (c == '[' && term->print_state == 1)
                    term->print_state = 2;
                else if (c == '4' && term->print_state == 2)
                    term->print_state = 3;
                else if (c == 'i' && term->print_state == 3)
                    term->print_state = 4;
                else
                    term->print_state = 0;
                if (term->print_state == 4) {
                    term_print_finish(term);
                }
                continue;
            }
        }

        /* Do character-set translation. */
        if (term->termstate == TOPLEVEL) {
            unsigned long t = term_translate(term, &term->utf8, c);
            switch (t) {
              case UCSINCOMPLETE:
                continue;       /* didn't complete a multibyte char */
              case UCSTRUNCATED:
                unget = c;
                /* fall through */
              case UCSINVALID:
                c = UCSERR;
                break;
              default:
                c = t;
                break;
            }
        }

        /*
         * How about C1 controls?
         * Explicitly ignore SCI (0x9a), which we don't translate to DECID.
         */
        if ((c & -32) == 0x80 && term->termstate < DO_CTRLS &&
            !term->vt52_mode && has_compat(VT220)) {
            if (c == 0x9a)
                c = 0;
            else {
                term->termstate = SEEN_ESC;
                term->esc_query = 0;
                c = '@' + (c & 0x1F);
            }
        }

        /* Or the GL control. */
        if (c == '\177' && term->termstate < DO_CTRLS && has_compat(OTHER)) {
            if (term->curs.x && !term->wrapnext)
                term->curs.x--;
            term->wrapnext = false;
            /* destructive backspace might be disabled */
            if (!term->no_dbackspace) {
                check_boundary(term, term->curs.x, term->curs.y);
                check_boundary(term, term->curs.x+1, term->curs.y);
                copy_termchar(scrlineptr(term->curs.y),
                              term->curs.x, &term->erase_char);
                GFX_CELLS(term->curs.y, term->curs.y,   /* KiTTY: erased */
                          term->curs.x, term->curs.x);
            }
            seen_disp_event(term);
        } else
        /* Or normal C0 controls. */
        if ((c & ~0x1F) == 0 && term->termstate < DO_CTRLS) {
            switch (c) {
              case '\005':             /* ENQ: terminal type query */
                /*
                 * Strictly speaking this is VT100 but a VT100 defaults to
                 * no response. Other terminals respond at their option.
                 *
                 * Don't put a CR in the default string as this tends to
                 * upset some weird software.
                 */
                compatibility(ANSIMIN);
                if (term->ldisc) {
                    strbuf *buf = term_input_data_from_charset(
                        term, DEFAULT_CODEPAGE,
                        term->answerback->s, term->answerback->len);
                    ldisc_send(term->ldisc, buf->s, buf->len, false);
                    strbuf_free(buf);
                }
                break;
              case '\007': {            /* BEL: Bell */
                if (term->termstate == SEEN_OSC ||
                    term->termstate == SEEN_OSC_W) {
                    /*
                     * In an OSC context, BEL is one of the ways to terminate
                     * the whole sequence. We process it as such even if we
                     * haven't got into the final OSC_STRING state yet, so that
                     * OSC sequences without a string will be handled cleanly.
                     */
                    do_osc(term);
                    term->termstate = TOPLEVEL;
                    break;
                }

                struct beeptime *newbeep;
                unsigned long ticks;

                ticks = GETTICKCOUNT();

                if (!term->beep_overloaded) {
                    newbeep = snew(struct beeptime);
                    newbeep->ticks = ticks;
                    newbeep->next = NULL;
                    if (!term->beephead)
                        term->beephead = newbeep;
                    else
                        term->beeptail->next = newbeep;
                    term->beeptail = newbeep;
                    term->nbeeps++;
                }

                /*
                 * Throw out any beeps that happened more than
                 * t seconds ago.
                 */
                while (term->beephead &&
                       term->beephead->ticks < ticks - term->bellovl_t) {
                    struct beeptime *tmp = term->beephead;
                    term->beephead = tmp->next;
                    sfree(tmp);
                    if (!term->beephead)
                        term->beeptail = NULL;
                    term->nbeeps--;
                }

                if (term->bellovl && term->beep_overloaded &&
                    ticks - term->lastbeep >= (unsigned)term->bellovl_s) {
                    /*
                     * If we're currently overloaded and the
                     * last beep was more than s seconds ago,
                     * leave overload mode.
                     */
                    term->beep_overloaded = false;
                } else if (term->bellovl && !term->beep_overloaded &&
                           term->nbeeps >= term->bellovl_n) {
                    /*
                     * Now, if we have n or more beeps
                     * remaining in the queue, go into overload
                     * mode.
                     */
                    term->beep_overloaded = true;
                }
                term->lastbeep = ticks;

                /*
                 * Perform an actual beep if we're not overloaded.
                 */
                if (!term->bellovl || !term->beep_overloaded) {
                    win_bell(term->win, term->beep);

                    if (term->beep == BELL_VISUAL) {
                        term_schedule_vbell(term, false, 0);
                    }
                }
                seen_disp_event(term);
                break;
              }
              case '\b':              /* BS: Back space */
                if (term->wrapnext) {
                    term->wrapnext = false;
                } else if (term->curs.x == 0 &&
                           (term->curs.y == 0 || !term->wrap)) {
                    /* do nothing */
                } else if (term->curs.x == 0 && term->curs.y > 0) {
                    term->curs.x = term->cols - 1, term->curs.y--;

                    /*
                     * If the line we've just wrapped back on to had the
                     * LATTR_WRAPPED2 flag set, it means that the line wrapped
                     * because a double-width character was printed with the
                     * cursor in the rightmost column, and the best handling
                     * available was to leave that column empty and move the
                     * whole character to the next line. In that situation,
                     * backspacing needs to put the cursor on the previous
                     * _logical_ character, i.e. skip the empty space left by
                     * the wrapping. This arranges that if an application
                     * unaware of the terminal width or cursor position prints
                     * a number of printing characters and then tries to return
                     * to a particular one of them by emitting the right number
                     * of backspaces, it's still the right number even if a
                     * line break appeared in a maximally awkward position.
                     */
                    termline *ldata = scrlineptr(term->curs.y);
                    if (term->curs.x > 0 && (ldata->lattr & LATTR_WRAPPED2))
                        term->curs.x--;
                } else {
                    term->curs.x--;
                }
                seen_disp_event(term);
                break;
              case '\016':            /* LS1: Locking-shift one */
                compatibility(VT100);
                term->cset = 1;
                break;
              case '\017':            /* LS0: Locking-shift zero */
                compatibility(VT100);
                term->cset = 0;
                break;
              case '\033':            /* ESC: Escape */
                if (term->vt52_mode)
                    term->termstate = VT52_ESC;
                else if (term->termstate == SEEN_OSC ||
                         term->termstate == SEEN_OSC_W) {
                    /* Be prepared to terminate an OSC early */
                    term->termstate = OSC_MAYBE_ST;
                } else {
                    compatibility(ANSIMIN);
                    term->termstate = SEEN_ESC;
                    term->esc_query = 0;
                }
                break;
              case '\015':            /* CR: Carriage return */
                term->curs.x = 0;
                term->wrapnext = false;
                seen_disp_event(term);

                if (term->crhaslf) {
                    if (term->curs.y == term->marg_b)
                        scroll(term, term->marg_t, term->marg_b, 1, true);
                    else if (term->curs.y < term->rows - 1)
                        term->curs.y++;
                }
                if (term->logctx)
                    logtraffic(term->logctx, (unsigned char) c, LGTYP_ASCII);
                break;
              case '\014':            /* FF: Form feed */
                if (has_compat(SCOANSI)) {
                    move(term, 0, 0, 0);
                    erase_lots(term, false, false, true);
                    if (term->scroll_on_disp)
                        term->disptop = 0;
                    term->wrapnext = false;
                    seen_disp_event(term);
                    break;
                }
              case '\013':            /* VT: Line tabulation */
                compatibility(VT100);
              case '\012':            /* LF: Line feed */
                if (term->curs.y == term->marg_b)
                    scroll(term, term->marg_t, term->marg_b, 1, true);
                else if (term->curs.y < term->rows - 1)
                    term->curs.y++;
                if (term->lfhascr)
                    term->curs.x = 0;
                term->wrapnext = false;
                seen_disp_event(term);
                if (term->logctx)
                    logtraffic(term->logctx, (unsigned char) c, LGTYP_ASCII);
                break;
              case '\t': {              /* HT: Character tabulation */
                pos old_curs = term->curs;
                termline *ldata = scrlineptr(term->curs.y);

                do {
                    term->curs.x++;
                } while (term->curs.x < term->cols - 1 &&
                         !term->tabs[term->curs.x]);

                if ((ldata->lattr & LATTR_MODE) != LATTR_NORM) {
                    if (term->curs.x >= term->cols / 2)
                        term->curs.x = term->cols / 2 - 1;
                } else {
                    if (term->curs.x >= term->cols)
                        term->curs.x = term->cols - 1;
                }

                check_selection(term, old_curs, term->curs);
                seen_disp_event(term);
                break;
              }
            }
        } else
            switch (term->termstate) {
              case TOPLEVEL:
                /* Only graphic characters get this far;
                 * ctrls are stripped above */
                term_display_graphic_char(term, c);
                term->last_graphic_char = c;
                break;

              case OSC_MAYBE_ST:
                /*
                 * This state is virtually identical to SEEN_ESC, with the
                 * exception that we have an OSC sequence in the pipeline,
                 * and _if_ we see a backslash, we process it.
                 */
                if (c == '\\') {
                    do_osc(term);
                    term->termstate = TOPLEVEL;
                    break;
                }
#ifdef KITTY_SIXEL
                kitty_gfx_sixel_abort(term);   /* KiTTY: a Sixel abandoned */
#endif
                /* else fall through */
              case SEEN_ESC:
                if (c >= ' ' && c <= '/') {
                    if (term->esc_query)
                        term->esc_query = -1;
                    else
                        term->esc_query = c;
                    break;
                }
                term->termstate = TOPLEVEL;
                switch (ANSI(c, term->esc_query)) {
                  case '[':             /* enter CSI mode */
                    term->termstate = SEEN_CSI;
                    term->esc_nargs = 1;
                    term->esc_args[0] = ARG_DEFAULT;
                    term->esc_query = 0;
                    term->esc_dollar = false;
#ifdef MOD_PERSO
                    term->esc_sub[0] = false;
                    term->esc_colon = false;
#endif
                    break;
                  case ']':             /* OSC: xterm escape sequences */
                    /* Compatibility is nasty here, xterm, linux, decterm yuk! */
                    compatibility(OTHER);
                    term->termstate = SEEN_OSC;
                    term->osc_type = OSCLIKE_OSC;
                    /* the real ceiling is chosen on entry to OSC_STRING, once
                     * esc_args[0] says which sequence this is */
                    osc_start(term, OSC_STR_MAX);
                    term->esc_args[0] = 0;
                    term->esc_nargs = 1;
                    break;
                  case 'P':             /* DCS: Device Control String */
                  case 'X':             /* SOS: Start of String */
                  case '^':             /* PM: privacy message */
                  case '_':             /* APC: application program command */
                    /* DCS, SOS, PM, and APC sequences are just a string, terminated
                     * by ST or (I've observed in practice for APC) ^G. That
                     * is, they have the same termination convention as OSC. So
                     * we handle them by going straight into OSC_STRING state
                     * and setting a flag indicating that it's not really an
                     * OSC. */
                    compatibility(OTHER);
                    term->osc_type = (c == 'P' ? OSCLIKE_DCS :
                                      c == 'X' ? OSCLIKE_SOS :
                                      c == '^' ? OSCLIKE_PM : OSCLIKE_APC);
#ifdef MOD_FAR2L
                    /* far2l: the APC/DCS/SOS/PM payload is a pure string (no
                     * leading numeric OSC args). SEEN_OSC would parse/consume
                     * the first char as an OSC argument and drop it, mangling
                     * "far2l..." into "ar2l...". Go straight to OSC_STRING so
                     * the whole payload is captured intact. */
                    term->termstate = OSC_STRING;
#else
                    term->termstate = SEEN_OSC;
#endif
                    osc_start(term, OSC_STR_MAX);
                    term->esc_args[0] = 0;
                    term->esc_nargs = 1;
                    break;
                  case '7':             /* DECSC: save cursor */
                    compatibility(VT100);
                    save_cursor(term, true);
                    break;
                  case '8':             /* DECRC: restore cursor */
                    compatibility(VT100);
                    save_cursor(term, false);
                    break;
                  case '=':             /* DECKPAM: Keypad application mode */
                    compatibility(VT100);
                    term->app_keypad_keys = true;
                    break;
                  case '>':             /* DECKPNM: Keypad numeric mode */
                    compatibility(VT100);
                    term->app_keypad_keys = false;
                    break;
                  case 'D':            /* IND: exactly equivalent to LF */
                    compatibility(VT100);
                    if (term->curs.y == term->marg_b)
                        scroll(term, term->marg_t, term->marg_b, 1, true);
                    else if (term->curs.y < term->rows - 1)
                        term->curs.y++;
                    term->wrapnext = false;
                    seen_disp_event(term);
                    break;
                  case 'E':            /* NEL: exactly equivalent to CR-LF */
                    compatibility(VT100);
                    term->curs.x = 0;
                    if (term->curs.y == term->marg_b)
                        scroll(term, term->marg_t, term->marg_b, 1, true);
                    else if (term->curs.y < term->rows - 1)
                        term->curs.y++;
                    term->wrapnext = false;
                    seen_disp_event(term);
                    break;
                  case 'M':            /* RI: reverse index - backwards LF */
                    compatibility(VT100);
                    if (term->curs.y == term->marg_t)
                        scroll(term, term->marg_t, term->marg_b, -1, true);
                    else if (term->curs.y > 0)
                        term->curs.y--;
                    term->wrapnext = false;
                    seen_disp_event(term);
                    break;
                  case 'Z':            /* DECID: terminal type query */
                    compatibility(VT100);
                    if (term->ldisc)
                        ldisc_send(term->ldisc, term_da1_answer(term),
                                   strlen(term_da1_answer(term)), false);
                    break;
                  case 'c':            /* RIS: restore power-on settings */
                    compatibility(VT100);
                    power_on(term, true);
                    if (term->ldisc)   /* cause ldisc to notice changes */
                        ldisc_echoedit_update(term->ldisc);
                    if (term->reset_132) {
                        if (!term->no_remote_resize)
                            term_request_resize(term, 80, term->rows);
                        term->reset_132 = false;
                    }
                    if (term->scroll_on_disp)
                        term->disptop = 0;
                    seen_disp_event(term);
                    break;
                  case 'H':            /* HTS: set a tab */
                    compatibility(VT100);
                    term->tabs[term->curs.x] = true;
                    break;

                  case ANSI('8', '#'): { /* DECALN: fills screen with Es :-) */
                    compatibility(VT100);
                    termline *ldata;
                    int i, j;
                    pos scrtop, scrbot;

                    for (i = 0; i < term->rows; i++) {
                        ldata = scrlineptr(i);
                        check_line_size(term, ldata);
                        for (j = 0; j < term->cols; j++) {
                            copy_termchar(ldata, j,
                                          &term->basic_erase_char);
                            ldata->chars[j].chr = 'E';
                        }
                        ldata->lattr = LATTR_NORM;
                    }
                    /* KiTTY: every cell written */
                    GFX_CELLS(0, term->rows - 1, 0, term->cols - 1);
                    if (term->scroll_on_disp)
                        term->disptop = 0;
                    seen_disp_event(term);
                    scrtop.x = scrtop.y = 0;
                    scrbot.x = 0;
                    scrbot.y = term->rows;
                    check_selection(term, scrtop, scrbot);
                    break;
                  }

                  case ANSI('3', '#'):
                  case ANSI('4', '#'):
                  case ANSI('5', '#'):
                  case ANSI('6', '#'): {
                    compatibility(VT100);
                    int nlattr;
                    termline *ldata;

                    switch (ANSI(c, term->esc_query)) {
                      case ANSI('3', '#'): /* DECDHL: 2*height, top */
                        nlattr = LATTR_TOP;
                        break;
                      case ANSI('4', '#'): /* DECDHL: 2*height, bottom */
                        nlattr = LATTR_BOT;
                        break;
                      case ANSI('5', '#'): /* DECSWL: normal */
                        nlattr = LATTR_NORM;
                        break;
                      default: /* case ANSI('6', '#'): DECDWL: 2*width */
                        nlattr = LATTR_WIDE;
                        break;
                    }
                    ldata = scrlineptr(term->curs.y);
                    check_line_size(term, ldata);
                    check_trust_status(term, ldata);
                    /* KiTTY: the size changes, the prompt marks stay */
                    ldata->lattr = nlattr | (ldata->lattr & LATTR_MARKS);
                    seen_disp_event(term);
                    break;
                  }
                  /* GZD4: G0 designate 94-set */
                  case ANSI('A', '('):
                    compatibility(VT100);
                    if (!term->no_remote_charset)
                        term->cset_attr[0] = CSET_GBCHR;
                    break;
                  case ANSI('B', '('):
                    compatibility(VT100);
                    if (!term->no_remote_charset)
                        term->cset_attr[0] = CSET_ASCII;
                    break;
                  case ANSI('0', '('):
                    compatibility(VT100);
                    if (!term->no_remote_charset)
                        term->cset_attr[0] = CSET_LINEDRW;
                    break;
                  case ANSI('U', '('):
                    compatibility(OTHER);
                    if (!term->no_remote_charset)
                        term->cset_attr[0] = CSET_SCOACS;
                    break;
                  /* G1D4: G1-designate 94-set */
                  case ANSI('A', ')'):
                    compatibility(VT100);
                    if (!term->no_remote_charset)
                        term->cset_attr[1] = CSET_GBCHR;
                    break;
                  case ANSI('B', ')'):
                    compatibility(VT100);
                    if (!term->no_remote_charset)
                        term->cset_attr[1] = CSET_ASCII;
                    break;
                  case ANSI('0', ')'):
                    compatibility(VT100);
                    if (!term->no_remote_charset)
                        term->cset_attr[1] = CSET_LINEDRW;
                    break;
                  case ANSI('U', ')'):
                    compatibility(OTHER);
                    if (!term->no_remote_charset)
                        term->cset_attr[1] = CSET_SCOACS;
                    break;
                  /* DOCS: Designate other coding system */
                  case ANSI('8', '%'):  /* Old Linux code */
                  case ANSI('G', '%'):
                    compatibility(OTHER);
                    if (!term->no_remote_charset)
                        term->utf = true;
                    break;
                  case ANSI('@', '%'):
                    compatibility(OTHER);
                    if (!term->no_remote_charset)
                        term->utf = false;
                    break;
                }
                break;
              case SEEN_CSI:
                term->termstate = TOPLEVEL;  /* default */
                if (isdigit(c)) {
                    if (term->esc_nargs <= ARGS_MAX) {
                        if (term->esc_args[term->esc_nargs - 1] == ARG_DEFAULT)
                            term->esc_args[term->esc_nargs - 1] = 0;
                        if (term->esc_args[term->esc_nargs - 1] <=
                            UINT_MAX / 10 &&
                            term->esc_args[term->esc_nargs - 1] * 10 <=
                            UINT_MAX - c - '0')
                            term->esc_args[term->esc_nargs - 1] =
                                10 * term->esc_args[term->esc_nargs - 1] +
                                c - '0';
                        else
                            term->esc_args[term->esc_nargs - 1] = UINT_MAX;
                    }
                    term->termstate = SEEN_CSI;
                } else if (c == ';') {
                    if (term->esc_nargs < ARGS_MAX) {
#ifdef MOD_PERSO
                        term->esc_sub[term->esc_nargs] = false;
#endif
                        term->esc_args[term->esc_nargs++] = ARG_DEFAULT;
                    }
                    term->termstate = SEEN_CSI;
                } else if (c < '@') {
#ifdef MOD_PERSO
                    /* KiTTY: ':' separates sub-parameters (ITU T.416, SGR
                     * 38:2::r:g:b): a new argument, marked in esc_sub. One
                     * that does not fit makes the sequence unrecognised, so
                     * values never run into each other. After a private
                     * marker or an intermediate, a ':' spoils the sequence
                     * as before. */
                    if (c == ':' && term->esc_query == 0) {
                        if (term->esc_nargs < ARGS_MAX) {
                            term->esc_sub[term->esc_nargs] = true;
                            term->esc_args[term->esc_nargs++] = ARG_DEFAULT;
                            term->esc_colon = true;
                        } else
                            term->esc_query = -1;
                        term->termstate = SEEN_CSI;
                        break;
                    }
                    /* KiTTY: the '$' intermediate of DECRQM (CSI ? Ps $ p) is
                     * remembered instead of spoiling the query, so the final
                     * byte can be dispatched on it. Only after '?': a '$' in any
                     * other position still makes the sequence unrecognised. */
                    if (c == '$' && term->esc_query == 1 && !term->esc_dollar) {
                        term->esc_dollar = true;
                        term->termstate = SEEN_CSI;
                        break;
                    }
#endif
                    if (term->esc_query)
                        term->esc_query = -1;
                    else if (c == '?')
                        term->esc_query = 1;
                    else
                        term->esc_query = c;
                    term->termstate = SEEN_CSI;
                } else
#define CLAMP(arg, lim) ((arg) = ((arg) > (lim)) ? (lim) : (arg))
#ifdef MOD_PERSO
                    /* KiTTY: sub-parameters only in a plain SGR; with any
                     * other final byte the sequence stays unrecognised. */
                    switch (ANSI(c, term->esc_colon &&
                                 (c != 'm' || term->esc_query) ?
                                 -1 : term->esc_query)) {
#else
                    switch (ANSI(c, term->esc_query)) {
#endif
#ifdef MOD_PERSO
                      case ANSI('p', 1):
                        /* KiTTY: DECRQM for a private mode, CSI ? Ps $ p,
                         * answered CSI ? Ps ; Pm $ y (term_mode_state). */
                        if (term->esc_dollar)
                            term_decrqm(term, true, term->esc_args[0]);
                        break;
                      case ANSI('p', '$'):
                        /* KiTTY: DECRQM for an ANSI mode, CSI Ps $ p. */
                        term_decrqm(term, false, term->esc_args[0]);
                        break;
                      case ANSI('m', '>'):
                        /*
                         * KiTTY: XTMODKEYS, CSI > Pp ; Pv m. Only Pp = 4
                         * (modifyOtherKeys) is kept; Pv omitted resets it, as
                         * does the bare CSI > m (every option back to its
                         * default). Level 3 is not implemented and is taken
                         * as 2. The sub-parameter form (CSI > 4 : mask m) is
                         * not parsed and stays ignored.
                         */
                        if (term->esc_nargs <= 1 && term->esc_args[0] == ARG_DEFAULT)
                            term->modify_other_keys = 0;
                        else if (term->esc_args[0] == 4) {
                            unsigned v = term->esc_nargs >= 2 ? term->esc_args[1] : 0;
                            term->modify_other_keys = v > 2 ? 2 : (int)v;
                        }
                        break;
                      case ANSI('n', '>'):
                        /* KiTTY: CSI > 4 n, modifyOtherKeys disabled. */
                        if (term->esc_args[0] == 4)
                            term->modify_other_keys = 0;
                        break;
                      case ANSI_QUE('m'):
                        /* KiTTY: XTQMODKEYS, CSI ? 4 m, answered in the form
                         * that sets it: CSI > 4 ; level m. */
                        if (term->esc_args[0] == 4) {
                            char rep[32];
                            snprintf(rep, sizeof(rep), "\033[>4;%dm",
                                     term->modify_other_keys);
                            kitty_term_send_reply(term, rep, strlen(rep));
                        }
                        break;
                      case ANSI_QUE('n'):
                        /* KiTTY: CSI ? 996 n, the colour-scheme query. */
                        if (term->esc_args[0] == 996)
                            term_colour_scheme_report(term);
                        break;
#ifdef KITTY_SIXEL
                      case ANSI_QUE('S'):
                        /* KiTTY: XTSMGRAPHICS, CSI ? Pi ; Pa ; Pv S, with
                         * Sixel on (off: silence, as before) */
                        if (conf_get_bool(term->conf, CONF_sixel_images))
                            sixel_xtsmgraphics(term);
                        break;
#endif
                      case ANSI('q', ' '):
                        /* KiTTY: DECSCUSR, CSI Ps SP q - the cursor's shape
                         * and blink (term_set_cursor_style) */
                        term_set_cursor_style(term, def(term->esc_args[0], 0));
                        break;
                      case ANSI('q', '>'):
                        /* KiTTY: XTVERSION, CSI > q or CSI > 0 q, answered
                         * DCS > | KiTTY++ <version> ST; other parameters get
                         * no answer, as in xterm */
                        if (term->esc_nargs <= 1 && term->esc_args[0] == 0) {
                            char rep[96];
                            const char *paren = strstr(ver, " (");
                            int n = paren ? (int)(paren - ver) : (int)strlen(ver);
                            snprintf(rep, sizeof(rep), "\033P>|KiTTY++ %.*s\033\\",
                                     n > 60 ? 60 : n, ver);
                            kitty_term_send_reply(term, rep, strlen(rep));
                        }
                        break;
                      case ANSI('u', '>'):
                        /* KiTTY: kitty keyboard protocol, push flags (0 when
                         * omitted) on the shown screen's stack; a full stack
                         * loses its oldest entry. */
                        kkp_push(term, term->esc_args[0]);
                        break;
                      case ANSI('u', '<'):
                        /* KiTTY: pop n entries (1 when omitted); an emptied
                         * stack is flags 0. */
                        kkp_pop(term, def(term->esc_args[0], 1));
                        break;
                      case ANSI('u', '='):
                        /* KiTTY: set the current flags: mode 1 (default)
                         * replaces them, 2 sets the bits given, 3 clears
                         * them. */
                        kkp_set(term, term->esc_args[0],
                                term->esc_nargs >= 2 ?
                                def(term->esc_args[1], 1) : 1);
                        break;
                      case ANSI_QUE('u'):
                        /* KiTTY: query, answered CSI ? flags u. */
                        if (term->esc_nargs <= 1 &&
                            term->esc_args[0] == ARG_DEFAULT) {
                            char rep[32];
                            snprintf(rep, sizeof(rep), "\033[?%uu",
                                     term_kkp_flags(term));
                            kitty_term_send_reply(term, rep, strlen(rep));
                        }
                        break;
#endif
                      case 'A':       /* CUU: move up N lines */
                        CLAMP(term->esc_args[0], term->rows);
                        move(term, term->curs.x,
                             term->curs.y - def(term->esc_args[0], 1), 1);
                        seen_disp_event(term);
                        break;
                      case 'e':         /* VPR: move down N lines */
                        compatibility(ANSI);
                        /* FALLTHROUGH */
                      case 'B':         /* CUD: Cursor down */
                        CLAMP(term->esc_args[0], term->rows);
                        move(term, term->curs.x,
                             term->curs.y + def(term->esc_args[0], 1), 1);
                        seen_disp_event(term);
                        break;
                      case 'b':        /* REP: repeat previous grap */
                        CLAMP(term->esc_args[0], term->rows * term->cols);
                        if (term->last_graphic_char) {
                            unsigned i;
                            for (i = 0; i < term->esc_args[0]; i++)
                                term_display_graphic_char(
                                    term, term->last_graphic_char);
                        }
                        break;
                      case ANSI('c', '>'):      /* DA: report xterm version */
                        compatibility(OTHER);
                        /* this reports xterm version 136 so that VIM can
                           use the drag messages from the mouse reporting */
                        if (term->ldisc)
                            ldisc_send(term->ldisc, "\033[>0;136;0c", 11,
                                       false);
                        break;
                      case 'a':         /* HPR: move right N cols */
                        compatibility(ANSI);
                        /* FALLTHROUGH */
                      case 'C':         /* CUF: Cursor right */
                        CLAMP(term->esc_args[0], term->cols);
                        move(term, term->curs.x + def(term->esc_args[0], 1),
                             term->curs.y, 1);
                        seen_disp_event(term);
                        break;
                      case 'D':       /* CUB: move left N cols */
                        CLAMP(term->esc_args[0], term->cols);
                        move(term, term->curs.x - def(term->esc_args[0], 1),
                             term->curs.y, 1);
                        seen_disp_event(term);
                        break;
                      case 'E':       /* CNL: move down N lines and CR */
                        compatibility(ANSI);
                        CLAMP(term->esc_args[0], term->rows);
                        move(term, 0,
                             term->curs.y + def(term->esc_args[0], 1), 1);
                        seen_disp_event(term);
                        break;
                      case 'F':       /* CPL: move up N lines and CR */
                        compatibility(ANSI);
                        CLAMP(term->esc_args[0], term->rows);
                        move(term, 0,
                             term->curs.y - def(term->esc_args[0], 1), 1);
                        seen_disp_event(term);
                        break;
                      case 'G':       /* CHA */
                      case '`':       /* HPA: set horizontal posn */
                        compatibility(ANSI);
                        CLAMP(term->esc_args[0], term->cols);
                        move(term, def(term->esc_args[0], 1) - 1,
                             term->curs.y, 0);
                        seen_disp_event(term);
                        break;
                      case 'd':       /* VPA: set vertical posn */
                        compatibility(ANSI);
                        CLAMP(term->esc_args[0], term->rows);
                        move(term, term->curs.x,
                             ((term->dec_om ? term->marg_t : 0) +
                              def(term->esc_args[0], 1) - 1),
                             (term->dec_om ? 2 : 0));
                        seen_disp_event(term);
                        break;
                      case 'H':      /* CUP */
                      case 'f':      /* HVP: set horz and vert posns at once */
                        if (term->esc_nargs < 2)
                            term->esc_args[1] = ARG_DEFAULT;
                        CLAMP(term->esc_args[0], term->rows);
                        CLAMP(term->esc_args[1], term->cols);
                        move(term, def(term->esc_args[1], 1) - 1,
                             ((term->dec_om ? term->marg_t : 0) +
                              def(term->esc_args[0], 1) - 1),
                             (term->dec_om ? 2 : 0));
                        seen_disp_event(term);
                        break;
                      case 'J': {       /* ED: erase screen or parts of it */
                        unsigned int i = def(term->esc_args[0], 0);
                        if (i == 3) {
                            /* Erase Saved Lines (xterm)
                             * This follows Thomas Dickey's xterm. */
                            if (!term->no_remote_clearscroll)
                                term_clrsb(term);
                        } else {
                            i++;
                            if (i > 3)
                                i = 0;
                            erase_lots(term, false, !!(i & 2), !!(i & 1));
                        }
                        if (term->scroll_on_disp)
                            term->disptop = 0;
                        seen_disp_event(term);
                        break;
                      }
                      case 'K': {       /* EL: erase line or parts of it */
                        unsigned int i = def(term->esc_args[0], 0) + 1;
                        if (i > 3)
                            i = 0;
                        erase_lots(term, true, !!(i & 2), !!(i & 1));
                        seen_disp_event(term);
                        break;
                      }
                      case 'L':       /* IL: insert lines */
                        compatibility(VT102);
                        CLAMP(term->esc_args[0], term->rows);
                        if (term->curs.y <= term->marg_b)
                            scroll(term, term->curs.y, term->marg_b,
                                   -def(term->esc_args[0], 1), false);
                        seen_disp_event(term);
                        break;
                      case 'M':       /* DL: delete lines */
                        compatibility(VT102);
                        CLAMP(term->esc_args[0], term->rows);
                        if (term->curs.y <= term->marg_b)
                            scroll(term, term->curs.y, term->marg_b,
                                   def(term->esc_args[0], 1),
                                   true);
                        seen_disp_event(term);
                        break;
                      case '@':       /* ICH: insert chars */
                        /* XXX VTTEST says this is vt220, vt510 manual says vt102 */
                        compatibility(VT102);
                        CLAMP(term->esc_args[0], term->cols);
                        insch(term, def(term->esc_args[0], 1));
                        seen_disp_event(term);
                        break;
                      case 'P':       /* DCH: delete chars */
                        compatibility(VT102);
                        CLAMP(term->esc_args[0], term->cols);
                        insch(term, -def(term->esc_args[0], 1));
                        seen_disp_event(term);
                        break;
                      case 'c':       /* DA: terminal type query */
                        compatibility(VT100);
                        /* KiTTY: term_da1_answer() builds it from this session */
                        if (term->ldisc)
                            ldisc_send(term->ldisc, term_da1_answer(term),
                                       strlen(term_da1_answer(term)), false);
                        break;
                      case 'n':       /* DSR: cursor position query */
                        if (term->ldisc) {
                            if (term->esc_args[0] == 6) {
                                char buf[32];
                                sprintf(buf, "\033[%d;%dR", term->curs.y + 1,
                                        term->curs.x + 1);
                                ldisc_send(term->ldisc, buf, strlen(buf),
                                           false);
                            } else if (term->esc_args[0] == 5) {
                                ldisc_send(term->ldisc, "\033[0n", 4, false);
                            }
                        }
                        break;
                      case 'h':       /* SM: toggle modes to high */
                      case ANSI_QUE('h'):
                        compatibility(VT100);
                        for (int i = 0; i < term->esc_nargs; i++)
                            toggle_mode(term, term->esc_args[i],
                                        term->esc_query, true);
                        break;
                      case 'i':         /* MC: Media copy */
                      case ANSI_QUE('i'): {
                        compatibility(VT100);
                        char *printer;
                        if (term->esc_nargs != 1) break;
                        if (term->esc_args[0] == 5 &&
                            (printer = conf_get_str(term->conf,
                                                    CONF_printer))[0]) {
                            term->printing = true;
                            term->only_printing = !term->esc_query;
                            term->print_state = 0;
                            term_print_setup(term, printer);
                        } else if (term->esc_args[0] == 4 &&
                                   term->printing) {
                            term_print_finish(term);
                        }
                        break;
                      }
                      case 'l':       /* RM: toggle modes to low */
                      case ANSI_QUE('l'):
                        compatibility(VT100);
                        for (int i = 0; i < term->esc_nargs; i++)
                            toggle_mode(term, term->esc_args[i],
                                        term->esc_query, false);
                        break;
                      case 'g':       /* TBC: clear tabs */
                        compatibility(VT100);
                        if (term->esc_nargs == 1) {
                            if (term->esc_args[0] == 0) {
                                term->tabs[term->curs.x] = false;
                            } else if (term->esc_args[0] == 3) {
                                int i;
                                for (i = 0; i < term->cols; i++)
                                    term->tabs[i] = false;
                            }
                        }
                        break;
                      case 'r':       /* DECSTBM: set scroll margins */
                        compatibility(VT100);
                        if (term->esc_nargs <= 2) {
                            int top, bot;
                            CLAMP(term->esc_args[0], term->rows);
                            CLAMP(term->esc_args[1], term->rows);
                            top = def(term->esc_args[0], 1) - 1;
                            bot = (term->esc_nargs <= 1
                                   || term->esc_args[1] == 0 ?
                                   term->rows :
                                   def(term->esc_args[1], term->rows)) - 1;
                            if (bot >= term->rows)
                                bot = term->rows - 1;
                            /* VTTEST Bug 9 - if region is less than 2 lines
                             * don't change region.
                             */
                            if (bot - top > 0) {
                                term->marg_t = top;
                                term->marg_b = bot;
                                term->curs.x = 0;
                                /*
                                 * I used to think the cursor should be
                                 * placed at the top of the newly marginned
                                 * area. Apparently not: VMS TPU falls over
                                 * if so.
                                 *
                                 * Well actually it should for
                                 * Origin mode - RDB
                                 */
                                term->curs.y = (term->dec_om ?
                                                term->marg_t : 0);
                                seen_disp_event(term);
                            }
                        }
                        break;
                      case 'm':       /* SGR: set graphics rendition */
                        /*
                         * A VT100 without the AVO only had one
                         * attribute, either underline or reverse
                         * video depending on the cursor type, this
                         * was selected by CSI 7m.
                         *
                         * case 2:
                         *  This is sometimes DIM, eg on the GIGI and
                         *  Linux
                         * case 8:
                         *  This is sometimes INVIS various ANSI.
                         * case 21:
                         *  This like 22 disables BOLD, DIM and INVIS
                         *
                         * The ANSI colours appear on any terminal
                         * that has colour (obviously) but the
                         * interaction between sgr0 and the colours
                         * varies but is usually related to the
                         * background colour erase item. The
                         * interaction between colour attributes and
                         * the mono ones is also very implementation
                         * dependent.
                         *
                         * The 39 and 49 attributes are likely to be
                         * unimplemented.
                         */
                        for (int i = 0; i < term->esc_nargs; i++)
#ifdef MOD_PERSO
                        /* KiTTY: a parameter with ':' sub-parameters
                         * (38:2::r:g:b) is taken whole here */
                        if (term->esc_colon && term_sgr_subparams(term, &i))
                            continue;
                        else
#endif
                        switch (def(term->esc_args[i], 0)) {
                          case 0:       /* restore defaults */
                            term->curr_attr = term->default_attr;
                            term->curr_truecolour =
                                term->basic_erase_char.truecolour;
                            break;
                          case 1:       /* enable bold */
                            compatibility(VT100AVO);
                            term->curr_attr |= ATTR_BOLD;
                            break;
                          case 2:       /* enable dim */
                            compatibility(OTHER);
                            term->curr_attr |= ATTR_DIM;
                            break;
                          case 21:      /* (enable double underline) */
                            compatibility(OTHER);
                            /* KiTTY: double, as xterm and ECMA-48 have it */
                            term->curr_attr |= ATTR_UNDER;
                            term->curr_truecolour.ul.mode =
                                (term->curr_truecolour.ul.mode &
                                 ~UL_STYLE_MASK) | UL_STYLE_DOUBLE;
                            break;
                          case 4:       /* enable underline */
                            compatibility(VT100AVO);
                            term->curr_attr |= ATTR_UNDER;
                            /* KiTTY: a plain 4 is a single underline again */
                            term->curr_truecolour.ul.mode &= ~UL_STYLE_MASK;
                            break;
                          case 5:       /* enable blink */
                            compatibility(VT100AVO);
                            term->curr_attr |= ATTR_BLINK;
                            break;
                          case 6:       /* SCO light bkgrd */
                            compatibility(SCOANSI);
                            term->blink_is_real = false;
                            term->curr_attr |= ATTR_BLINK;
                            term_schedule_tblink(term);
                            break;
                          case 7:       /* enable reverse video */
                            term->curr_attr |= ATTR_REVERSE;
                            break;
                          case 9:       /* enable strikethrough */
                            term->curr_attr |= ATTR_STRIKE;
                            break;
                          case 10:      /* SCO acs off */
                            compatibility(SCOANSI);
                            if (term->no_remote_charset) break;
                            term->sco_acs = 0; break;
                          case 11:      /* SCO acs on */
                            compatibility(SCOANSI);
                            if (term->no_remote_charset) break;
                            term->sco_acs = 1; break;
                          case 12:      /* SCO acs on, |0x80 */
                            compatibility(SCOANSI);
                            if (term->no_remote_charset) break;
                            term->sco_acs = 2; break;
                          case 22:      /* disable bold and dim */
                            compatibility2(OTHER, VT220);
                            term->curr_attr &= ~(ATTR_BOLD | ATTR_DIM);
                            break;
                          case 24:      /* disable underline */
                            compatibility2(OTHER, VT220);
                            term->curr_attr &= ~ATTR_UNDER;
                            term->curr_truecolour.ul.mode &= ~UL_STYLE_MASK;
                            break;
                          case 25:      /* disable blink */
                            compatibility2(OTHER, VT220);
                            term->curr_attr &= ~ATTR_BLINK;
                            break;
                          case 27:      /* disable reverse video */
                            compatibility2(OTHER, VT220);
                            term->curr_attr &= ~ATTR_REVERSE;
                            break;
                          case 29:      /* disable strikethrough */
                            term->curr_attr &= ~ATTR_STRIKE;
                            break;
                          case 30:
                          case 31:
                          case 32:
                          case 33:
                          case 34:
                          case 35:
                          case 36:
                          case 37:
                            /* foreground */
                            term->curr_truecolour.fg.enabled = false;
                            term->curr_attr &= ~ATTR_FGMASK;
                            term->curr_attr |=
                                (term->esc_args[i] - 30)<<ATTR_FGSHIFT;
                            break;
                          case 90:
                          case 91:
                          case 92:
                          case 93:
                          case 94:
                          case 95:
                          case 96:
                          case 97:
                            /* aixterm-style bright foreground */
                            term->curr_truecolour.fg.enabled = false;
                            term->curr_attr &= ~ATTR_FGMASK;
                            term->curr_attr |=
                                ((term->esc_args[i] - 90 + 8)
                                 << ATTR_FGSHIFT);
                            break;
                          case 39:      /* default-foreground */
                            term->curr_truecolour.fg.enabled = false;
                            term->curr_attr &= ~ATTR_FGMASK;
                            term->curr_attr |= ATTR_DEFFG;
                            break;
                          case 40:
                          case 41:
                          case 42:
                          case 43:
                          case 44:
                          case 45:
                          case 46:
                          case 47:
                            /* background */
                            term->curr_truecolour.bg.enabled = false;
                            term->curr_attr &= ~ATTR_BGMASK;
                            term->curr_attr |=
                                (term->esc_args[i] - 40)<<ATTR_BGSHIFT;
                            break;
                          case 100:
                          case 101:
                          case 102:
                          case 103:
                          case 104:
                          case 105:
                          case 106:
                          case 107:
                            /* aixterm-style bright background */
                            term->curr_truecolour.bg.enabled = false;
                            term->curr_attr &= ~ATTR_BGMASK;
                            term->curr_attr |=
                                ((term->esc_args[i] - 100 + 8)
                                 << ATTR_BGSHIFT);
                            break;
                          case 49:      /* default-background */
                            term->curr_truecolour.bg.enabled = false;
                            term->curr_attr &= ~ATTR_BGMASK;
                            term->curr_attr |= ATTR_DEFBG;
                            break;

                            /*
                             * 256-colour and true-colour
                             * sequences. A 256-colour
                             * foreground is selected by a
                             * sequence of 3 arguments in the
                             * form 38;5;n, where n is in the
                             * range 0-255. A true-colour RGB
                             * triple is selected by 5 args of
                             * the form 38;2;r;g;b. Replacing
                             * the initial 38 with 48 in both
                             * cases selects the same colour
                             * as the background.
                             */
                          case 38:
                            if (i+2 < term->esc_nargs &&
                                term->esc_args[i+1] == 5) {
                                term->curr_attr &= ~ATTR_FGMASK;
                                term->curr_attr |=
                                    ((term->esc_args[i+2] & 0xFF)
                                     << ATTR_FGSHIFT);
                                term->curr_truecolour.fg =
                                    optionalrgb_none;
                                i += 2;
                            }
                            if (i + 4 < term->esc_nargs &&
                                term->esc_args[i + 1] == 2) {
                                parse_optionalrgb(
                                    &term->curr_truecolour.fg,
                                    term->esc_args + (i+2));
                                i += 4;
                            }
                            break;
                          case 48:
                            if (i+2 < term->esc_nargs &&
                                term->esc_args[i+1] == 5) {
                                term->curr_attr &= ~ATTR_BGMASK;
                                term->curr_attr |=
                                    ((term->esc_args[i+2] & 0xFF)
                                     << ATTR_BGSHIFT);
                                term->curr_truecolour.bg =
                                    optionalrgb_none;
                                i += 2;
                            }
                            if (i + 4 < term->esc_nargs &&
                                term->esc_args[i+1] == 2) {
                                parse_optionalrgb(
                                    &term->curr_truecolour.bg,
                                    term->esc_args + (i+2));
                                i += 4;
                            }
                            break;
                          case 58:  /* KiTTY: underline colour, 58;5;n / 58;2;r;g;b */
                            /* Taken WITH its arguments, as 38: without
                             * this case "58;5;196" switched on blink (the
                             * 5) and "58;2;255;0;0" dim, then a reset */
                            if (i+2 < term->esc_nargs &&
                                term->esc_args[i+1] == 5) {
                                term->curr_truecolour.ul.mode =
                                    (term->curr_truecolour.ul.mode &
                                     UL_STYLE_MASK) | UL_COLOUR_INDEX;
                                term->curr_truecolour.ul.r =
                                    (unsigned char)(term->esc_args[i+2] & 0xFF);
                                term->curr_truecolour.ul.g =
                                    term->curr_truecolour.ul.b = 0;
                                i += 2;
                            } else if (i + 4 < term->esc_nargs &&
                                       term->esc_args[i+1] == 2) {
                                optionalrgb rgb;
                                parse_optionalrgb(&rgb, term->esc_args + (i+2));
                                term->curr_truecolour.ul.mode =
                                    (term->curr_truecolour.ul.mode &
                                     UL_STYLE_MASK) | UL_COLOUR_RGB;
                                term->curr_truecolour.ul.r = rgb.r;
                                term->curr_truecolour.ul.g = rgb.g;
                                term->curr_truecolour.ul.b = rgb.b;
                                i += 4;
                            }
                            break;
                          case 59:  /* KiTTY: underline colour back to the text's */
                            term->curr_truecolour.ul.mode &= UL_STYLE_MASK;
                            term->curr_truecolour.ul.r =
                                term->curr_truecolour.ul.g =
                                term->curr_truecolour.ul.b = 0;
                            break;
                        }
                        set_erase_char(term);
                        break;
                      case 's':       /* save cursor */
                        save_cursor(term, true);
                        break;
                      case 'u':       /* restore cursor */
                        save_cursor(term, false);
                        break;
                      case 't': /* DECSLPP: set page size - ie window height */
                        /*
                         * VT340/VT420 sequence DECSLPP, DEC only allows values
                         *  24/25/36/48/72/144 other emulators (eg dtterm) use
                         * illegal values (eg first arg 1..9) for window changing
                         * and reports.
                         */
                        if (term->esc_nargs <= 1
                            && (term->esc_args[0] < 1 ||
                                term->esc_args[0] >= 24)) {
                            compatibility(VT340TEXT);
                            if (!term->no_remote_resize)
                                term_request_resize(
                                    term, term->cols,
                                    def(term->esc_args[0], 24));
                            deselect(term);
                        } else if (term->esc_nargs >= 1 &&
                                   term->esc_args[0] >= 1 &&
                                   term->esc_args[0] < 24) {
                            compatibility(OTHER);

                            switch (term->esc_args[0]) {
                                int len;
                                char buf[80];
                                const char *p;
                              case 1:
                                term->win_minimise_pending = true;
                                term->win_minimise_enable = false;
                                term_schedule_update(term);
                                break;
                              case 2:
                                term->win_minimise_pending = true;
                                term->win_minimise_enable = true;
                                term_schedule_update(term);
                                break;
                              case 3:
                                if (term->esc_nargs >= 3) {
                                    if (!term->no_remote_resize) {
                                        term->win_move_pending = true;
                                        term->win_move_pending_x =
                                            def(term->esc_args[1], 0);
                                        term->win_move_pending_y =
                                            def(term->esc_args[2], 0);
                                        term_schedule_update(term);
                                    }
                                }
                                break;
                              case 4:
                                /* We should resize the window to a given
                                 * size in pixels here, but currently our
                                 * resizing code isn't healthy enough to
                                 * manage it. */
                                break;
                              case 5:
                                /* move to top */
                                term->win_zorder_pending = true;
                                term->win_zorder_top = true;
                                term_schedule_update(term);
                                break;
                              case 6:
                                /* move to bottom */
                                term->win_zorder_pending = true;
                                term->win_zorder_top = false;
                                term_schedule_update(term);
                                break;
                              case 7:
                                term->win_refresh_pending = true;
                                term_schedule_update(term);
                                break;
                              case 8:
                                if (term->esc_nargs >= 3 &&
                                    !term->no_remote_resize) {
                                    term_request_resize(
                                        term,
                                        def(term->esc_args[2],
                                            term->conf_width),
                                        def(term->esc_args[1],
                                            term->conf_height));
                                }
                                break;
                              case 9:
                                if (term->esc_nargs >= 2) {
                                    term->win_maximise_pending = true;
                                    term->win_maximise_enable =
                                        term->esc_args[1];
                                    term_schedule_update(term);
                                }
                                break;
                              case 11:
                                if (term->ldisc)
                                    ldisc_send(term->ldisc, term->minimised ?
                                               "\033[2t" : "\033[1t", 4,
                                               false);
                                break;
                              case 13:
                                if (term->ldisc) {
                                    len = sprintf(buf, "\033[3;%u;%ut",
                                                  term->winpos_x,
                                                  term->winpos_y);
                                    ldisc_send(term->ldisc, buf, len, false);
                                }
                                break;
                              case 14:
                                if (term->ldisc) {
                                    len = sprintf(buf, "\033[4;%u;%ut",
                                                  term->winpixsize_y,
                                                  term->winpixsize_x);
                                    ldisc_send(term->ldisc, buf, len, false);
                                }
                                break;
#ifdef MOD_PERSO
                              case 16:
                                /* KiTTY: the cell size in pixels (xterm),
                                 * what a kitty graphics client measures
                                 * with. Through the raw seam, not ldisc:
                                 * see the far2lok note in do_osc. */
                                if (term->cellpix_x > 0 &&
                                    term->cellpix_y > 0) {
                                    len = sprintf(buf, "\033[6;%d;%dt",
                                                  term->cellpix_y,
                                                  term->cellpix_x);
                                    kitty_term_send_reply(term, buf, len);
                                }
                                break;
#endif
                              case 18:
                                if (term->ldisc) {
                                    len = sprintf(buf, "\033[8;%d;%dt",
                                                  term->rows, term->cols);
                                    ldisc_send(term->ldisc, buf, len, false);
                                }
                                break;
                              case 19:
                                /*
                                 * Hmmm. Strictly speaking we
                                 * should return `the size of the
                                 * screen in characters', but
                                 * that's not easy: (a) window
                                 * furniture being what it is it's
                                 * hard to compute, and (b) in
                                 * resize-font mode maximising the
                                 * window wouldn't change the
                                 * number of characters. *shrug*. I
                                 * think we'll ignore it for the
                                 * moment and see if anyone
                                 * complains, and then ask them
                                 * what they would like it to do.
                                 */
                                break;
                              case 20:
                                if (term->ldisc &&
                                    term->remote_qtitle_action != TITLE_NONE) {
#ifdef MOD_PERSO
                                    /* KiTTY: "Host-Title" answers what the
                                     * host set (the configured title until
                                     * it sets one), "Full Display-Title"
                                     * the title as shown */
                                    if (term->remote_qtitle_action == TITLE_REAL)
                                        p = term->host_icon_title ?
                                            term->host_icon_title :
                                            term->cfg_icon_title;
                                    else if (term->remote_qtitle_action == TITLE_FULL)
                                        p = term->icon_title;
#else
                                    if(term->remote_qtitle_action == TITLE_REAL)
                                        p = term->icon_title;
#endif
                                    else
                                        p = EMPTY_WINDOW_TITLE;
                                    {
                                        /* KiTTY: typed input at the host,
                                         * so no control characters. Not
                                         * fenced: every build answers it */
                                        char *clean = snewn(strlen(p) + 1, char);
                                        len = kitty_title_report_clean(
                                            p, clean, in_utf(term));
                                        ldisc_send(term->ldisc, "\033]L", 3,
                                                   false);
                                        ldisc_send(term->ldisc, clean, len,
                                                   false);
                                        ldisc_send(term->ldisc, "\033\\", 2,
                                                   false);
                                        sfree(clean);
                                    }
                                }
                                break;
                              case 21:
                                if (term->ldisc &&
                                    term->remote_qtitle_action != TITLE_NONE) {
#ifdef MOD_PERSO
                                    if (term->remote_qtitle_action == TITLE_REAL)
                                        p = term->host_title ?
                                            term->host_title :
                                            term->cfg_title;
                                    else if (term->remote_qtitle_action == TITLE_FULL)
                                        p = term->window_title;
#else
                                    if(term->remote_qtitle_action == TITLE_REAL)
                                        p = term->window_title;
#endif
                                    else
                                        p = EMPTY_WINDOW_TITLE;
                                    {
                                        /* KiTTY: typed input at the host,
                                         * so no control characters. Not
                                         * fenced: every build answers it */
                                        char *clean = snewn(strlen(p) + 1, char);
                                        len = kitty_title_report_clean(
                                            p, clean, in_utf(term));
                                        ldisc_send(term->ldisc, "\033]l", 3,
                                                   false);
                                        ldisc_send(term->ldisc, clean, len,
                                                   false);
                                        ldisc_send(term->ldisc, "\033\\", 2,
                                                   false);
                                        sfree(clean);
                                    }
                                }
                                break;
                            }
                        }
                        break;
                      case 'S':         /* SU: Scroll up */
                        CLAMP(term->esc_args[0], term->rows);
                        compatibility(SCOANSI);
                        scroll(term, term->marg_t, term->marg_b,
                               def(term->esc_args[0], 1), true);
                        term->wrapnext = false;
                        break;
                      case 'T':         /* SD: Scroll down */
                        CLAMP(term->esc_args[0], term->rows);
                        compatibility(SCOANSI);
                        scroll(term, term->marg_t, term->marg_b,
                               -def(term->esc_args[0], 1), true);
                        term->wrapnext = false;
                        break;
                      case ANSI('|', '*'): /* DECSNLS */
                        /*
                         * Set number of lines on screen
                         * VT420 uses VGA like hardware and can
                         * support any size in reasonable range
                         * (24..49 AIUI) with no default specified.
                         */
                        compatibility(VT420);
                        if (term->esc_nargs == 1 && term->esc_args[0] > 0) {
                            if (!term->no_remote_resize)
                                term_request_resize(
                                    term,
                                    term->cols,
                                    def(term->esc_args[0], term->conf_height));
                            deselect(term);
                        }
                        break;
                      case ANSI('|', '$'): /* DECSCPP */
                        /*
                         * Set number of columns per page
                         * Docs imply range is only 80 or 132, but
                         * I'll allow any.
                         */
                        compatibility(VT340TEXT);
                        if (term->esc_nargs <= 1) {
                            if (!term->no_remote_resize)
                                term_request_resize(
                                    term,
                                    def(term->esc_args[0], term->conf_width),
                                    term->rows);
                            deselect(term);
                        }
                        break;
                      case 'X': {   /* ECH: write N spaces w/o moving cursor */
                        /* XXX VTTEST says this is vt220, vt510 manual
                         * says vt100 */
                        compatibility(ANSIMIN);
                        CLAMP(term->esc_args[0], term->cols);
                        int n = def(term->esc_args[0], 1);
                        pos cursplus;
                        int p = term->curs.x;
                        termline *cline = scrlineptr(term->curs.y);

                        check_trust_status(term, cline);
                        if (n > term->cols - term->curs.x)
                            n = term->cols - term->curs.x;
                        cursplus = term->curs;
                        cursplus.x += n;
                        check_boundary(term, term->curs.x, term->curs.y);
                        check_boundary(term, term->curs.x+n, term->curs.y);
                        check_selection(term, term->curs, cursplus);
                        /* KiTTY: the cells erased */
                        GFX_CELLS(term->curs.y, term->curs.y, p, p + n - 1);
                        while (n--)
                            copy_termchar(cline, p++,
                                          &term->erase_char);
                        seen_disp_event(term);
                        break;
                      }
                      case 'x':       /* DECREQTPARM: report terminal characteristics */
                        compatibility(VT100);
                        if (term->ldisc) {
                            char buf[32];
                            int i = def(term->esc_args[0], 0);
                            if (i == 0 || i == 1) {
                                strcpy(buf, "\033[2;1;1;112;112;1;0x");
                                buf[2] += i;
                                ldisc_send(term->ldisc, buf, 20, false);
                            }
                        }
                        break;
                      case 'Z': {         /* CBT */
                        compatibility(OTHER);
                        CLAMP(term->esc_args[0], term->cols);
                        int i = def(term->esc_args[0], 1);
                        pos old_curs = term->curs;

                        for (; i>0 && term->curs.x>0; i--) {
                            do {
                                term->curs.x--;
                            } while (term->curs.x >0 &&
                                     !term->tabs[term->curs.x]);
                        }
                        check_selection(term, old_curs, term->curs);
                        break;
                      }
                      case ANSI('c', '='):      /* Hide or Show Cursor */
                        compatibility(SCOANSI);
                        switch(term->esc_args[0]) {
                          case 0:  /* hide cursor */
                            term->cursor_on = false;
                            break;
                          case 1:  /* restore cursor */
                            term->big_cursor = false;
                            term->cursor_on = true;
                            break;
                          case 2:  /* block cursor */
                            term->big_cursor = true;
                            term->cursor_on = true;
                            break;
                        }
                        break;
                      case ANSI('C', '='):
                        /*
                         * set cursor start on scanline esc_args[0] and
                         * end on scanline esc_args[1].If you set
                         * the bottom scan line to a value less than
                         * the top scan line, the cursor will disappear.
                         */
                        compatibility(SCOANSI);
                        if (term->esc_nargs >= 2) {
                            if (term->esc_args[0] > term->esc_args[1])
                                term->cursor_on = false;
                            else
                                term->cursor_on = true;
                        }
                        break;
                      case ANSI('D', '='):
                        compatibility(SCOANSI);
                        term->blink_is_real = false;
                        term_schedule_tblink(term);
                        if (term->esc_args[0]>=1)
                            term->curr_attr |= ATTR_BLINK;
                        else
                            term->curr_attr &= ~ATTR_BLINK;
                        break;
                      case ANSI('E', '='):
                        compatibility(SCOANSI);
                        term->blink_is_real = (term->esc_args[0] >= 1);
                        term_schedule_tblink(term);
                        break;
                      case ANSI('F', '='):      /* set normal foreground */
                        compatibility(SCOANSI);
                        if (term->esc_args[0] < 16) {
                            long colour =
                                (sco2ansicolour[term->esc_args[0] & 0x7] |
                                 (term->esc_args[0] & 0x8)) <<
                                ATTR_FGSHIFT;
                            term->curr_attr &= ~ATTR_FGMASK;
                            term->curr_attr |= colour;
                            term->curr_truecolour.fg = optionalrgb_none;
                            term->default_attr &= ~ATTR_FGMASK;
                            term->default_attr |= colour;
                            set_erase_char(term);
                        }
                        break;
                      case ANSI('G', '='):      /* set normal background */
                        compatibility(SCOANSI);
                        if (term->esc_args[0] < 16) {
                            long colour =
                                (sco2ansicolour[term->esc_args[0] & 0x7] |
                                 (term->esc_args[0] & 0x8)) <<
                                ATTR_BGSHIFT;
                            term->curr_attr &= ~ATTR_BGMASK;
                            term->curr_attr |= colour;
                            term->curr_truecolour.bg = optionalrgb_none;
                            term->default_attr &= ~ATTR_BGMASK;
                            term->default_attr |= colour;
                            set_erase_char(term);
                        }
                        break;
                      case ANSI('L', '='):
                        compatibility(SCOANSI);
                        term->use_bce = (term->esc_args[0] <= 0);
                        set_erase_char(term);
                        break;
                      case ANSI('p', '"'): /* DECSCL: set compat level */
                        /*
                         * Allow the host to make this emulator a
                         * 'perfect' VT102. This first appeared in
                         * the VT220, but we do need to get back to
                         * PuTTY mode so I won't check it.
                         *
                         * The arg in 40..42,50 are a PuTTY extension.
                         * The 2nd arg, 8bit vs 7bit is not checked.
                         *
                         * Setting VT102 mode should also change
                         * the Fkeys to generate PF* codes as a
                         * real VT102 has no Fkeys. The VT220 does
                         * this, F11..F13 become ESC,BS,LF other
                         * Fkeys send nothing.
                         *
                         * Note ESC c will NOT change this!
                         */

                        switch (term->esc_args[0]) {
                          case 61:
                            term->compatibility_level &= ~TM_VTXXX;
                            term->compatibility_level |= TM_VT102;
                            break;
                          case 62:
                            term->compatibility_level &= ~TM_VTXXX;
                            term->compatibility_level |= TM_VT220;
                            break;

                          default:
                            if (term->esc_args[0] > 60 &&
                                term->esc_args[0] < 70)
                                term->compatibility_level |= TM_VTXXX;
                            break;

                          case 40:
                            term->compatibility_level &= TM_VTXXX;
                            break;
                          case 41:
                            term->compatibility_level = TM_PUTTY;
                            break;
                          case 42:
                            term->compatibility_level = TM_SCOANSI;
                            break;

                          case ARG_DEFAULT:
                            term->compatibility_level = TM_PUTTY;
                            break;
                          case 50:
                            break;
                        }

                        /* Change the response to CSI c */
                        if (term->esc_args[0] == 50) {
                            int i;
                            char lbuf[64];
                            strcpy(term->id_string, "\033[?");
                            for (i = 1; i < term->esc_nargs; i++) {
                                if (i != 1)
                                    strcat(term->id_string, ";");
                                sprintf(lbuf, "%u", term->esc_args[i]);
                                strcat(term->id_string, lbuf);
                            }
                            strcat(term->id_string, "c");
                            term->da1_custom = true;   /* KiTTY: it wins */
                        }
#if 0
                        /* Is this a good idea ?
                         * Well we should do a soft reset at this point ...
                         */
                        if (!has_compat(VT420) && has_compat(VT100)) {
                            if (!term->no_remote_resize)
                                term_request_resize(term,
                                                    term->reset_132 ? 132 : 80,
                                                    24);
                        }
#endif
                        break;
                    }
                break;
              case SEEN_OSC:
                switch (c) {
                  case 'P':            /* Linux palette sequence */
                    term->termstate = SEEN_OSC_P;
                    osc_start(term, OSC_STR_MAX);
                    break;
                  case 'R':            /* Linux palette reset */
                    palette_reset(term, false);
                    term_invalidate(term);
                    term->termstate = TOPLEVEL;
                    break;
                  case 'W':            /* word-set */
                    term->termstate = SEEN_OSC_W;
                    term->osc_type = OSCLIKE_OSC_W;
                    break;
                  case '0':
                  case '1':
                  case '2':
                  case '3':
                  case '4':
                  case '5':
                  case '6':
                  case '7':
                  case '8':
                  case '9':
                    if (term->esc_args[term->esc_nargs-1] <= UINT_MAX / 10 &&
                        term->esc_args[term->esc_nargs-1] * 10 <= UINT_MAX - c - '0')
                        term->esc_args[term->esc_nargs-1] =
                            10 * term->esc_args[term->esc_nargs-1] + c - '0';
                    else
                        term->esc_args[term->esc_nargs-1] = UINT_MAX;
                    break;
                  case 0x9C:
                    /* Terminate even though we aren't in OSC_STRING yet */
                    do_osc(term);
                    term->termstate = TOPLEVEL;
                    break;
                  case 0xC2:
                    if (in_utf(term)) {
                        /* Or be prepared for the UTF-8 version of that */
                        term->termstate = OSC_MAYBE_ST_UTF8;
                    }
                    break;
                  default:
                    /*
                     * _Most_ other characters here terminate the
                     * immediate parsing of the OSC sequence and go
                     * into OSC_STRING state, but we deal with a
                     * couple of exceptions first.
                     */
                    if (c == 'L' && term->esc_args[0] == 2) {
                        /*
                         * Grotty hack to support xterm and DECterm title
                         * sequences concurrently.
                         */
                        term->esc_args[0] = 1;
                    } else if (c == ';' && term->esc_nargs == 1 &&
                               term->esc_args[0] == 4) {
                        /*
                         * xterm's OSC 4 sequence to query the current
                         * RGB value of a colour takes a second
                         * numeric argument which is easiest to parse
                         * using the existing system rather than in
                         * do_osc.
                         */
                        term->esc_args[term->esc_nargs++] = 0;
                    } else {
                        term->termstate = OSC_STRING;
#ifdef MOD_PERSO
                        /* KiTTY: OSC 52 carries a whole copied selection, so it
                         * is the one sequence allowed past the fixed size every
                         * other OSC keeps (see terminal.h). Deliberately gated:
                         * a build without the OSC 52 handler must not buffer
                         * megabytes it will only throw away.
                         *
                         * OSC 5522 gets its own, much smaller ceiling: the
                         * protocol chunks at 4 KB before base64, so no single
                         * sequence is ever large and it is the transaction that
                         * adds up. A generous 16 KB covers a full chunk plus its
                         * metadata and still refuses anything absurd. The
                         * transaction's own limit (64 MB at least, see
                         * osc5522_write_limit) is enforced on the decoded bytes
                         * as they arrive.
                         *
                         * OSC 99 (desktop notifications) shares that ceiling:
                         * a 2048-byte body in base64 plus its metadata does
                         * not fit the ordinary one. So does OSC 7501 (program
                         * status), whose own limit is 4096 bytes: a report
                         * over it is refused whole by its parser. */
                        osc_start(term,
                                  term->esc_args[0] == 52 ?
                                      clip_ceiling_bytes(term) :
                                  term->esc_args[0] == 5522 ||
                                  term->esc_args[0] == 5113 ||
                                  term->esc_args[0] == 7501 ||
                                  term->esc_args[0] == 7 ||
                                  term->esc_args[0] == 99 ? OSC_STR_MAX_5522 :
                                  OSC_STR_MAX);
#else
                        osc_start(term, OSC_STR_MAX);
#endif
                    }
                }
                break;
              case OSC_STRING:
                /*
                 * OSC sequences can be terminated or aborted in
                 * various ways.
                 *
                 * The official way to terminate an OSC, per written
                 * standards, is the String Terminator, SC. That can
                 * appear in a 7-bit two-character form ESC \, or as
                 * an 8-bit C1 control 0x9C.
                 *
                 * We only accept 0x9C in circumstances where it
                 * doesn't interfere with our main character set
                 * processing: so in ISO 8859-1, for example, the byte
                 * 0x9C is interpreted as ST, but in CP437 it's
                 * interpreted as an ordinary printing character (as
                 * it happens, the pound sign), because you might
                 * perfectly well want to put it in the window title
                 * like any other printing character.
                 *
                 * In particular, in UTF-8 mode, 0x9C is a perfectly
                 * valid continuation byte for an ordinary printing
                 * character, so we don't accept the C1 control form
                 * of ST unless it appears as a full UTF-8 character
                 * in its own right, i.e. bytes 0xC2 0x9C.
                 *
                 * BEL is also treated as a clean termination of OSC,
                 * which I believe was a behaviour introduced by
                 * xterm.
                 *
                 * To prevent run-on storage of OSC data forever if
                 * emission of a control sequence is interrupted, we
                 * also treat various control characters as illegal,
                 * so that they abort the OSC without processing it
                 * and return to TOPLEVEL state. These are CR, LF, and
                 * any ESC that is *not* followed by \.
                 */

                if (c == '\012' || c == '\015') {
#ifdef MOD_PERSO
                    /*
                     * KiTTY: not for OSC 5522. Its specification says a
                     * terminal must not silently discard a line break inside a
                     * payload but reject the packet, and kitty's tests send one.
                     * Aborting the sequence here would discard the whole packet
                     * unseen and leave the host's write transaction open, so for
                     * 5522 the character is kept and the strict base64 check
                     * answers EINVAL. The per-sequence ceiling still bounds a
                     * sequence that never ends, and ESC not followed by
                     * backslash still aborts it. The osc_type check is belt
                     * and braces: DCS/APC/PM/SOS reset esc_args[0] on entry,
                     * but this must never apply to a far2l APC.
                     */
                    if (term->osc_type == OSCLIKE_OSC && term->esc_args[0] == 5522) {
                        osc_addchar(term, c);
                        break;
                    }
#endif
#ifdef KITTY_SIXEL
                    /* KiTTY: nor for Sixel data, which xterm reads past
                     * white space: an encoder may break its lines */
                    if (term->sixel)
                        break;
#endif
                    /* CR or LF aborts */
                    term->termstate = TOPLEVEL;
                    break;
                }

                if (c == '\033') {
                    /* ESC goes into a state where we wait to see if
                     * the next character is \ */
                    term->termstate = OSC_MAYBE_ST;
                    break;
                }

                if (c == '\007' || (c == 0x9C && !in_utf(term) &&
                                    term->ucsdata->unitab_ctrl[c] != 0xFF)) {
                    /* BEL, or the C1 ST appearing as a one-byte
                     * encoding, cleanly terminates the OSC right here */
                    do_osc(term);
                    term->termstate = TOPLEVEL;
                    break;
                }

                if (c == 0xC2 && in_utf(term)) {
                    /* 0xC2 is the UTF-8 character that might
                     * introduce the encoding of C1 ST */
                    term->termstate = OSC_MAYBE_ST_UTF8;
                    break;
                }

                /* Anything else gets added to the string */
                osc_addchar(term, (unsigned char)c);
                break;
              case OSC_MAYBE_ST_UTF8:
                /* In UTF-8 mode, we've seen C2, so are we now seeing
                 * 9C? */
                if (c == 0x9C) {
                    /* Yes, so cleanly terminate the OSC */
                    do_osc(term);
                    term->termstate = TOPLEVEL;
                    break;
                }
                /* No, so append the pending C2 byte to the OSC string
                 * followed by the current character, and go back to
                 * OSC string accumulation */
                osc_addchar(term, 0xC2);
                osc_addchar(term, (unsigned char)c);
                term->termstate = OSC_STRING;
                break;
              case SEEN_OSC_P: {
                int max = (term->osc_strlen == 0 ? 21 : 15);
                int val;
                if ((int)c >= '0' && (int)c <= '9')
                    val = c - '0';
                else if ((int)c >= 'A' && (int)c <= 'A' + max - 10)
                    val = c - 'A' + 10;
                else if ((int)c >= 'a' && (int)c <= 'a' + max - 10)
                    val = c - 'a' + 10;
                else {
                    term->termstate = TOPLEVEL;
                    break;
                }
                term->osc_string[term->osc_strlen++] = val;
                if (term->osc_strlen >= 7) {
                    unsigned oscp_index = term->osc_string[0];
                    assert(oscp_index < OSCP_NCOLOURS);
                    unsigned osc4_index =
                        colour_indices_oscp_to_osc4[oscp_index];

                    rgb *value = &term->subpalettes[SUBPAL_SESSION].values[
                        osc4_index];
                    value->r = term->osc_string[1] * 16 + term->osc_string[2];
                    value->g = term->osc_string[3] * 16 + term->osc_string[4];
                    value->b = term->osc_string[5] * 16 + term->osc_string[6];
                    term->subpalettes[SUBPAL_SESSION].present[
                        osc4_index] = true;

                    palette_rebuild(term);

                    term->termstate = TOPLEVEL;
                }
                break;
              }
              case SEEN_OSC_W:
                switch (c) {
                  case '0':
                  case '1':
                  case '2':
                  case '3':
                  case '4':
                  case '5':
                  case '6':
                  case '7':
                  case '8':
                  case '9':
                    if (term->esc_args[0] <= UINT_MAX / 10 &&
                        term->esc_args[0] * 10 <= UINT_MAX - c - '0')
                        term->esc_args[0] = 10 * term->esc_args[0] + c - '0';
                    else
                        term->esc_args[0] = UINT_MAX;
                    break;
                  case 0x9C:
                    /* Terminate even though we aren't in OSC_STRING yet */
                    do_osc(term);
                    term->termstate = TOPLEVEL;
                    break;
                  case 0xC2:
                    if (in_utf(term)) {
                        /* Or be prepared for the UTF-8 version of that */
                        term->termstate = OSC_MAYBE_ST_UTF8;
                    }
                    break;
                  default:
                    term->termstate = OSC_STRING;
                    osc_start(term, OSC_STR_MAX);
                }
                break;
              case VT52_ESC:
                term->termstate = TOPLEVEL;
                switch (c) {
                  case 'A':
                    move(term, term->curs.x, term->curs.y - 1, 1);
                    break;
                  case 'B':
                    move(term, term->curs.x, term->curs.y + 1, 1);
                    break;
                  case 'C':
                    move(term, term->curs.x + 1, term->curs.y, 1);
                    break;
                  case 'D':
                    move(term, term->curs.x - 1, term->curs.y, 1);
                    break;
                    /*
                     * From the VT100 Manual
                     * NOTE: The special graphics characters in the VT100
                     *       are different from those in the VT52
                     *
                     * From VT102 manual:
                     *       137 _  Blank             - Same
                     *       140 `  Reserved          - Humm.
                     *       141 a  Solid rectangle   - Similar
                     *       142 b  1/                - Top half of fraction for the
                     *       143 c  3/                - subscript numbers below.
                     *       144 d  5/
                     *       145 e  7/
                     *       146 f  Degrees           - Same
                     *       147 g  Plus or minus     - Same
                     *       150 h  Right arrow
                     *       151 i  Ellipsis (dots)
                     *       152 j  Divide by
                     *       153 k  Down arrow
                     *       154 l  Bar at scan 0
                     *       155 m  Bar at scan 1
                     *       156 n  Bar at scan 2
                     *       157 o  Bar at scan 3     - Similar
                     *       160 p  Bar at scan 4     - Similar
                     *       161 q  Bar at scan 5     - Similar
                     *       162 r  Bar at scan 6     - Same
                     *       163 s  Bar at scan 7     - Similar
                     *       164 t  Subscript 0
                     *       165 u  Subscript 1
                     *       166 v  Subscript 2
                     *       167 w  Subscript 3
                     *       170 x  Subscript 4
                     *       171 y  Subscript 5
                     *       172 z  Subscript 6
                     *       173 {  Subscript 7
                     *       174 |  Subscript 8
                     *       175 }  Subscript 9
                     *       176 ~  Paragraph
                     *
                     */
                  case 'F':
                    term->cset_attr[term->cset = 0] = CSET_LINEDRW;
                    break;
                  case 'G':
                    term->cset_attr[term->cset = 0] = CSET_ASCII;
                    break;
                  case 'H':
                    move(term, 0, 0, 0);
                    break;
                  case 'I':
                    if (term->curs.y == 0) {
                        scroll(term, 0, term->rows - 1, -1, true);
                    } else if (term->curs.y > 0) {
                        term->curs.y--;
                        seen_disp_event(term);
                    }
                    term->wrapnext = false;
                    break;
                  case 'J':
                    erase_lots(term, false, false, true);
                    if (term->scroll_on_disp)
                        term->disptop = 0;
                    break;
                  case 'K':
                    erase_lots(term, true, false, true);
                    break;
#if 0
                  case 'V':
                    /* XXX Print cursor line */
                    break;
                  case 'W':
                    /* XXX Start controller mode */
                    break;
                  case 'X':
                    /* XXX Stop controller mode */
                    break;
#endif
                  case 'Y':
                    term->termstate = VT52_Y1;
                    break;
                  case 'Z':
                    if (term->ldisc)
                        ldisc_send(term->ldisc, "\033/Z", 3, false);
                    break;
                  case '=':
                    term->app_keypad_keys = true;
                    break;
                  case '>':
                    term->app_keypad_keys = false;
                    break;
                  case '<':
                    /* XXX This should switch to VT100 mode not current or default
                     *     VT mode. But this will only have effect in a VT220+
                     *     emulation.
                     */
                    term->vt52_mode = false;
                    term->blink_is_real = term->blinktext;
                    term_schedule_tblink(term);
                    break;
#if 0
                  case '^':
                    /* XXX Enter auto print mode */
                    break;
                  case '_':
                    /* XXX Exit auto print mode */
                    break;
                  case ']':
                    /* XXX Print screen */
                    break;
#endif

#ifdef VT52_PLUS
                  case 'E':
                    /* compatibility(ATARI) */
                    move(term, 0, 0, 0);
                    erase_lots(term, false, false, true);
                    if (term->scroll_on_disp)
                        term->disptop = 0;
                    break;
                  case 'L':
                    /* compatibility(ATARI) */
                    if (term->curs.y <= term->marg_b)
                        scroll(term, term->curs.y, term->marg_b, -1, false);
                    break;
                  case 'M':
                    /* compatibility(ATARI) */
                    if (term->curs.y <= term->marg_b)
                        scroll(term, term->curs.y, term->marg_b, 1, true);
                    break;
                  case 'b':
                    /* compatibility(ATARI) */
                    term->termstate = VT52_FG;
                    break;
                  case 'c':
                    /* compatibility(ATARI) */
                    term->termstate = VT52_BG;
                    break;
                  case 'd':
                    /* compatibility(ATARI) */
                    erase_lots(term, false, true, false);
                    if (term->scroll_on_disp)
                        term->disptop = 0;
                    break;
                  case 'e':
                    /* compatibility(ATARI) */
                    term->cursor_on = true;
                    seen_disp_event(term);
                    break;
                  case 'f':
                    /* compatibility(ATARI) */
                    term->cursor_on = false;
                    seen_disp_event(term);
                    break;
                    /* case 'j': Save cursor position - broken on ST */
                    /* case 'k': Restore cursor position */
                  case 'l':
                    /* compatibility(ATARI) */
                    erase_lots(term, true, true, true);
                    term->curs.x = 0;
                    term->wrapnext = false;
                    break;
                  case 'o':
                    /* compatibility(ATARI) */
                    erase_lots(term, true, true, false);
                    break;
                  case 'p':
                    /* compatibility(ATARI) */
                    term->curr_attr |= ATTR_REVERSE;
                    break;
                  case 'q':
                    /* compatibility(ATARI) */
                    term->curr_attr &= ~ATTR_REVERSE;
                    break;
                  case 'v':            /* wrap Autowrap on - Wyse style */
                    /* compatibility(ATARI) */
                    term->wrap = true;
                    break;
                  case 'w':            /* Autowrap off */
                    /* compatibility(ATARI) */
                    term->wrap = false;
                    term->wrapnext = false;
                    break;

                  case 'R':
                    /* compatibility(OTHER) */
                    term->vt52_bold = false;
                    term->curr_attr = ATTR_DEFAULT;
                    term->curr_truecolour.fg = optionalrgb_none;
                    term->curr_truecolour.bg = optionalrgb_none;
                    set_erase_char(term);
                    break;
                  case 'S':
                    /* compatibility(VI50) */
                    term->curr_attr |= ATTR_UNDER;
                    break;
                  case 'W':
                    /* compatibility(VI50) */
                    term->curr_attr &= ~ATTR_UNDER;
                    break;
                  case 'U':
                    /* compatibility(VI50) */
                    term->vt52_bold = true;
                    term->curr_attr |= ATTR_BOLD;
                    break;
                  case 'T':
                    /* compatibility(VI50) */
                    term->vt52_bold = false;
                    term->curr_attr &= ~ATTR_BOLD;
                    break;
#endif
                }
                break;
              case VT52_Y1:
                term->termstate = VT52_Y2;
                move(term, term->curs.x, c - ' ', 0);
                break;
              case VT52_Y2:
                term->termstate = TOPLEVEL;
                move(term, c - ' ', term->curs.y, 0);
                break;

#ifdef VT52_PLUS
              case VT52_FG:
                term->termstate = TOPLEVEL;
                term->curr_attr &= ~ATTR_FGMASK;
                term->curr_attr &= ~ATTR_BOLD;
                term->curr_attr |= (c & 0xF) << ATTR_FGSHIFT;
                set_erase_char(term);
                break;
              case VT52_BG:
                term->termstate = TOPLEVEL;
                term->curr_attr &= ~ATTR_BGMASK;
                term->curr_attr &= ~ATTR_BLINK;
                term->curr_attr |= (c & 0xF) << ATTR_BGSHIFT;
                set_erase_char(term);
                break;
#endif
              default: break;          /* placate gcc warning about enum use */
            }
        if (term->selstate != NO_SELECTION) {
            pos cursplus = term->curs;
            incpos(cursplus);
            check_selection(term, term->curs, cursplus);
        }
    }

    bufchain_consume(&term->inbuf, nchars_used);

    if (!called_from_term_data)
        win_unthrottle(term->win, bufchain_size(&term->inbuf));

    term_print_flush(term);
    if (term->logflush && term->logctx)
        logflush(term->logctx);
}

/* Wrapper on term_out with the right prototype to be a toplevel callback */
void term_out_cb(void *ctx)
{
    term_out((Terminal *)ctx, false);
}

/*
 * Small subroutine to parse three consecutive escape-sequence
 * arguments representing a true-colour RGB triple into an
 * optionalrgb.
 */
static void parse_optionalrgb(optionalrgb *out, unsigned *values)
{
    out->enabled = true;
    out->r = values[0] < 256 ? values[0] : 0;
    out->g = values[1] < 256 ? values[1] : 0;
    out->b = values[2] < 256 ? values[2] : 0;
}

/*
 * To prevent having to run the reasonably tricky bidi algorithm
 * too many times, we maintain a cache of the last lineful of data
 * fed to the algorithm on each line of the display.
 */
static bool term_bidi_cache_hit(Terminal *term, int line,
                                termchar *lbefore, int width, bool trusted)
{
    int i;

    if (!term->pre_bidi_cache)
        return false;                  /* cache doesn't even exist yet! */

    if (line >= term->bidi_cache_size)
        return false;                  /* cache doesn't have this many lines */

    if (!term->pre_bidi_cache[line].chars)
        return false;                  /* cache doesn't contain _this_ line */

    if (term->pre_bidi_cache[line].width != width)
        return false;                  /* line is wrong width */

    if (term->pre_bidi_cache[line].trusted != trusted)
        return false;                  /* line has wrong trust state */

    for (i = 0; i < width; i++)
        if (!termchars_equal(term->pre_bidi_cache[line].chars+i, lbefore+i))
            return false;              /* line doesn't match cache */

    return true;                       /* it didn't match. */
}

static void term_bidi_cache_store(Terminal *term, int line, termchar *lbefore,
                                  termchar *lafter, bidi_char *wcTo,
                                  int width, int size, bool trusted)
{
    size_t i, j;

    if (!term->pre_bidi_cache || term->bidi_cache_size <= line) {
        j = term->bidi_cache_size;
        sgrowarray(term->pre_bidi_cache, term->bidi_cache_size, line);
        term->post_bidi_cache = sresize(term->post_bidi_cache,
                                        term->bidi_cache_size,
                                        struct bidi_cache_entry);
        while (j < term->bidi_cache_size) {
            term->pre_bidi_cache[j].chars =
                term->post_bidi_cache[j].chars = NULL;
            term->pre_bidi_cache[j].width =
                term->post_bidi_cache[j].width = -1;
            term->pre_bidi_cache[j].trusted = false;
            term->post_bidi_cache[j].trusted = false;
            term->pre_bidi_cache[j].forward =
                term->post_bidi_cache[j].forward = NULL;
            term->pre_bidi_cache[j].backward =
                term->post_bidi_cache[j].backward = NULL;
            j++;
        }
    }

    sfree(term->pre_bidi_cache[line].chars);
    sfree(term->post_bidi_cache[line].chars);
    sfree(term->post_bidi_cache[line].forward);
    sfree(term->post_bidi_cache[line].backward);

    term->pre_bidi_cache[line].width = width;
    term->pre_bidi_cache[line].trusted = trusted;
    term->pre_bidi_cache[line].chars = snewn(size, termchar);
    term->post_bidi_cache[line].width = width;
    term->post_bidi_cache[line].trusted = trusted;
    term->post_bidi_cache[line].chars = snewn(size, termchar);
    term->post_bidi_cache[line].forward = snewn(width, int);
    term->post_bidi_cache[line].backward = snewn(width, int);

    memcpy(term->pre_bidi_cache[line].chars, lbefore, size * TSIZE);
    memcpy(term->post_bidi_cache[line].chars, lafter, size * TSIZE);
    memset(term->post_bidi_cache[line].forward, 0, width * sizeof(int));
    memset(term->post_bidi_cache[line].backward, 0, width * sizeof(int));

    for (i = j = 0; j < width; j += wcTo[i].nchars, i++) {
        int p = wcTo[i].index;

        if (p != BIDI_CHAR_INDEX_NONE) {
            assert(0 <= p && p < width);

            for (int x = 0; x < wcTo[i].nchars; x++) {
                term->post_bidi_cache[line].backward[j+x] = p+x;
                term->post_bidi_cache[line].forward[p+x] = j+x;
            }
        }
    }
}

/*
 * Prepare the bidi information for a screen line. Returns the
 * transformed list of termchars, or NULL if no transformation at
 * all took place (because bidi is disabled). If return was
 * non-NULL, auxiliary information such as the forward and reverse
 * mappings of permutation position are available in
 * term->post_bidi_cache[scr_y].*.
 */
static termchar *term_bidi_line(Terminal *term, struct termline *ldata,
                                int scr_y)
{
    termchar *lchars;
    int it;

    /* Do Arabic shaping and bidi. */
    if (!term->no_bidi || !term->no_arabicshaping ||
        (ldata->trusted && term->cols > TRUST_SIGIL_WIDTH)) {

        if (!term_bidi_cache_hit(term, scr_y, ldata->chars, term->cols,
                                 ldata->trusted)) {

            if (term->wcFromTo_size < term->cols) {
                term->wcFromTo_size = term->cols;
                term->wcFrom = sresize(term->wcFrom, term->wcFromTo_size,
                                       bidi_char);
                term->wcTo = sresize(term->wcTo, term->wcFromTo_size,
                                     bidi_char);
            }

            for (it=0; it<term->cols ; it++) {
                unsigned long uc = (ldata->chars[it].chr);

                switch (uc & CSET_MASK) {
                  case CSET_LINEDRW:
                    if (!term->rawcnp) {
                        uc = term->ucsdata->unitab_xterm[uc & 0xFF];
                        break;
                    }
                  case CSET_ASCII:
                    uc = term->ucsdata->unitab_line[uc & 0xFF];
                    break;
                  case CSET_SCOACS:
                    uc = term->ucsdata->unitab_scoacs[uc&0xFF];
                    break;
                }
                switch (uc & CSET_MASK) {
                  case CSET_ACP:
                    uc = term->ucsdata->unitab_font[uc & 0xFF];
                    break;
                  case CSET_OEMCP:
                    uc = term->ucsdata->unitab_oemcp[uc & 0xFF];
                    break;
                }

                term->wcFrom[it].origwc = term->wcFrom[it].wc =
                    (unsigned int)uc;
                term->wcFrom[it].index = it;
                term->wcFrom[it].nchars = 1;
            }

            if (ldata->trusted && term->cols > TRUST_SIGIL_WIDTH) {
                memmove(
                    term->wcFrom + TRUST_SIGIL_WIDTH, term->wcFrom,
                    (term->cols - TRUST_SIGIL_WIDTH) * sizeof(*term->wcFrom));
                for (it = 0; it < TRUST_SIGIL_WIDTH; it++) {
                    term->wcFrom[it].origwc = term->wcFrom[it].wc =
                        (it == 0 ? TRUST_SIGIL_CHAR :
                         it == 1 ? UCSWIDE : ' ');
                    term->wcFrom[it].index = BIDI_CHAR_INDEX_NONE;
                    term->wcFrom[it].nchars = 1;
                }
            }

            int nbc = 0;
            for (it = 0; it < term->cols; it++) {
                term->wcFrom[nbc] = term->wcFrom[it];
                if (it+1 < term->cols && term->wcFrom[it+1].wc == UCSWIDE) {
                    term->wcFrom[nbc].nchars++;
                    it++;
                }
                nbc++;
            }

            if (!term->no_bidi)
                do_bidi(term->bidi_ctx, term->wcFrom, nbc);

            if (!term->no_arabicshaping) {
                do_shape(term->wcFrom, term->wcTo, nbc);
            } else {
                /* If we're not calling do_shape, we must copy the
                 * data into wcTo anyway, unchanged */
                memcpy(term->wcTo, term->wcFrom, nbc * sizeof(*term->wcTo));
            }

            if (term->ltemp_size < ldata->size) {
                term->ltemp_size = ldata->size;
                term->ltemp = sresize(term->ltemp, term->ltemp_size,
                                      termchar);
            }

            memcpy(term->ltemp, ldata->chars, ldata->size * TSIZE);

            int opos = 0;
            for (it=0; it<nbc; it++) {
                int ipos = term->wcTo[it].index;
                for (int j = 0; j < term->wcTo[it].nchars; j++) {
                    if (ipos != BIDI_CHAR_INDEX_NONE) {
                        term->ltemp[opos] = ldata->chars[ipos];
                        if (term->ltemp[opos].cc_next)
                            term->ltemp[opos].cc_next -= opos - ipos;

                        if (j > 0)
                            term->ltemp[opos].chr = UCSWIDE;
                        else if (term->wcTo[it].origwc != term->wcTo[it].wc)
                            term->ltemp[opos].chr = term->wcTo[it].wc;
                    } else {
                        term->ltemp[opos] = term->basic_erase_char;
                        term->ltemp[opos].chr =
                            j > 0 ? UCSWIDE : term->wcTo[it].origwc;
                    }
                    opos++;
                }
            }
            assert(opos == term->cols);
            term_bidi_cache_store(term, scr_y, ldata->chars,
                                  term->ltemp, term->wcTo,
                                  term->cols, ldata->size, ldata->trusted);

            lchars = term->ltemp;
        } else {
            lchars = term->post_bidi_cache[scr_y].chars;
        }
    } else {
        lchars = NULL;
    }

    return lchars;
}

#ifdef MOD_PERSO
/*
 * KiTTY: the kitty Unicode placeholders of the view (kitty_gfx_term.h). A
 * cell holding U+10EEEE shows a part of a picture: the image id is its
 * foreground colour (true colour, or a 256-colour index), the placement id
 * its underline colour (SGR 58, 0 when it has none), the picture's row and
 * column the first two combining diacritics, the image id's top byte the
 * third. A cell that leaves some out takes them from the cell to its left
 * when that one is a placeholder of the same image and placement: no
 * diacritic - the same row, the next column; a row only - when the row is
 * the same, the next column; row and column - when they follow on, the
 * same top byte. What cannot be read that way is row 0, column 0, top
 * byte 0, as in the other kitty terminal.
 */
int term_kitty_placeholders(Terminal *term, KittyPhCell *out, int max)
{
    int i, j, n = 0;
    for (i = 0; i < term->rows && n < max; i++) {
        termline *ld = lineptr(i + term->disptop);
        bool prev = false;
        uint32_t pfg = 0, ppid = 0;
        int prow = 0, pcol = 0, pmsb = 0;
        for (j = 0; j < term->cols && n < max; j++) {
            termchar *d = ld->chars + j, *dd = d;
            uint32_t fg, pid = 0;
            int dia[3], nd = 0, row, col, msb;
            unsigned kind;
            if (d->chr != GFX_PLACEHOLDER) {
                prev = false;
                continue;
            }
            if (d->truecolour.fg.enabled) {
                fg = ((uint32_t)d->truecolour.fg.r << 16) |
                     ((uint32_t)d->truecolour.fg.g << 8) | d->truecolour.fg.b;
            } else {
                unsigned c = (unsigned)((d->attr & ATTR_FGMASK) >> ATTR_FGSHIFT);
                if (c >= 256) {         /* the default colour: no image */
                    prev = false;
                    continue;
                }
                fg = c;
            }
            kind = d->truecolour.ul.mode & UL_COLOUR_MASK;
            if (kind == UL_COLOUR_RGB)
                pid = ((uint32_t)d->truecolour.ul.r << 16) |
                      ((uint32_t)d->truecolour.ul.g << 8) | d->truecolour.ul.b;
            else if (kind == UL_COLOUR_INDEX)
                pid = d->truecolour.ul.r;
            while (dd->cc_next && nd < 3) {
                dd += dd->cc_next;
                dia[nd++] = gfx_diacritic(dd->chr);
            }
            if ((nd > 0 && dia[0] < 0) || (nd > 1 && dia[1] < 0) ||
                (nd > 2 && dia[2] < 0)) {
                prev = false;           /* not a placeholder we can read */
                continue;
            }
            row = nd > 0 ? dia[0] : 0;
            col = nd > 1 ? dia[1] : 0;
            msb = nd > 2 ? dia[2] : 0;
            if (prev && fg == pfg && pid == ppid) {
                if (nd == 0) {
                    row = prow;
                    col = pcol + 1;
                    msb = pmsb;
                } else if (nd == 1 && row == prow) {
                    col = pcol + 1;
                    msb = pmsb;
                } else if (nd == 2 && row == prow && col == pcol + 1) {
                    msb = pmsb;
                }
            }
            out[n].vrow = i;
            out[n].vcol = j;
            out[n].id = ((uint32_t)msb << 24) | fg;
            out[n].pid = pid;
            out[n].prow = row;
            out[n].pcol = col;
            n++;
            prev = true;
            pfg = fg;
            ppid = pid;
            prow = row;
            pcol = col;
            pmsb = msb;
        }
        unlineptr(ld);
    }
    return n;
}
#endif

#if defined(MOD_PERSO) && defined(KITTY_TEST_BUILD_LABEL)
/* KITTY_TEST_REDRAW_TRACE=<file>: what do_paint draws, appended - a "frame" line
 * per call, a "cols" line per row with the columns walked, a "draw" line per
 * run (row, first column, cells). Test builds only; without the variable
 * nothing is written. For the GDI fringe fault (TODO "GDI partial redraw
 * cuts a glyph's ClearType fringe"): the runs of a partial redraw against
 * those of a complete repaint. */
static FILE *kd_trace_fp(void)
{
    static bool tried = false;
    static FILE *fp = NULL;
    if (!tried) {
        const char *f = getenv("KITTY_TEST_REDRAW_TRACE");
        tried = true;
        if (f && *f)
            fp = fopen(f, "a");
    }
    return fp;
}
#define KD_TRACE(...) do { FILE *kd_f = kd_trace_fp(); \
        if (kd_f) { fprintf(kd_f, __VA_ARGS__); fflush(kd_f); } } while (0)
#else
#define KD_TRACE(...) ((void)0)
#endif

static void do_paint_draw(Terminal *term, termline *ldata, int x, int y,
                          wchar_t *ch, int ccount,
                          unsigned long attr, truecolour tc)
{
    KD_TRACE("draw row %d col %d cells %d attr %08lx\n", y, x, ccount, attr);
    if (ch[0] == TRUST_SIGIL_CHAR) {
        assert(ldata->trusted);
        assert(ccount == 1);
        assert(attr & ATTR_WIDE);
        wchar_t tch[2];
        tch[0] = tch[1] = L' ';
        win_draw_text(term->win, x, y, tch, 2, term->basic_erase_char.attr,
                      ldata->lattr, term->basic_erase_char.truecolour);
        win_draw_trust_sigil(term->win, x, y);
    } else {
        if (ccount == 2 &&
            IS_REGIONAL_INDICATOR_LETTER(ch[0]) &&
            IS_REGIONAL_INDICATOR_LETTER(ch[1]))
            attr |= ATTR_WIDE | TATTR_COMBINING;
        win_draw_text(term->win, x, y, ch, ccount, attr, ldata->lattr, tc);
        if (attr & (ATTR_ACTCURS | ATTR_PASCURS))
            win_draw_cursor(term->win, x, y, ch, ccount,
                            attr, ldata->lattr, tc);
    }
}

#ifdef MOD_PERSO
/*
 * KiTTY: GDI clips each run to its rectangle, so a run drawn on its own
 * lacks the antialiasing fringe that the glyph in the cell beside it puts
 * into it when a complete repaint draws both cells as one run. After the
 * run x0 .. x1-1 of row y is drawn, it is drawn once more together with the
 * glyphs of the cells x0-1 and x1, in one call clipped to the run
 * (win_draw_fringe), where a complete repaint would not break the run
 * between those cells. One call blends the glyphs as the complete repaint
 * does: a glyph drawn again over the run blends twice and rounds off.
 * Wide, combining and special cells, the cursor and underlined or
 * struck-through text are left alone. newline[] holds this frame's cells
 * below n1. kitty_fringe_text() copies the run's text before the run is
 * drawn: the front end may change the text while drawing it.
 */
static bool kitty_fringe_cell(termline *ldata, termchar *lchars,
                              int *backward, termchar *newline, int x)
{
    unsigned long c = newline[x].chr;
    /* with bidi on (the default) every row comes through the bidi copy:
     * only a cell that stays in its place, unshaped and left to right */
    if (backward && (backward[x] != x || lchars[x].chr != ldata->chars[x].chr ||
                     is_rtl((int)c)))
        return false;
    return !lchars[x].cc_next &&
        lchars[x].chr != UCSWIDE &&
        lchars[x].chr != TRUST_SIGIL_CHAR &&
        lchars[x].chr != GFX_PLACEHOLDER &&
        !IS_REGIONAL_INDICATOR_LETTER(lchars[x].chr) &&
        !IS_REGIONAL_INDICATOR_LETTER(c) &&
        !(c >= 0x23BA && c <= 0x23BD) &&      /* USES_VTLINE_HACK */
        !(newline[x].attr & (ATTR_WIDE | ATTR_NARROW | ATTR_ACTCURS |
                             ATTR_PASCURS | ATTR_RIGHTCURS |
                             ATTR_UNDER | ATTR_STRIKE));
}

/* the neighbour n of the run's cell r: true where a complete repaint
 * draws both in one run */
static bool kitty_fringe_joins(Terminal *term, termline *ldata,
                               termchar *lchars, int *backward,
                               termchar *newline, int n1, int n, int r)
{
    unsigned long c;

    if (n < 0 || n >= n1)
        return false;
    c = newline[n].chr;
    return c != ' ' &&
        kitty_fringe_cell(ldata, lchars, backward, newline, n) &&
        kitty_fringe_cell(ldata, lchars, backward, newline, r) &&
        !((newline[n].attr ^ newline[r].attr) & term->attr_mask) &&
        truecolour_equal(newline[n].truecolour, newline[r].truecolour) &&
        CSET_OF(c) == CSET_OF(newline[r].chr) &&
        newline[n].link == newline[r].link;
}

static int kitty_fringe_put(wchar_t *out, unsigned long c)
{
#ifdef PLATFORM_IS_UTF16
    if (c > 0x10000 && c < 0x110000) {
        out[0] = (wchar_t) HIGH_SURROGATE_OF(c);
        out[1] = (wchar_t) LOW_SURROGATE_OF(c);
        return 2;
    }
#endif
    out[0] = (wchar_t) c;
    return 1;
}

/* The text for win_draw_fringe: the run's ccount characters with the
 * glyphs of the joining neighbours around them, starting at column *xs.
 * NULL when no neighbour joins. The caller frees it. */
static wchar_t *kitty_fringe_text(Terminal *term, termline *ldata,
                                  termchar *lchars, int *backward,
                                  termchar *newline, int n1, int y,
                                  int x0, int x1, unsigned long attr,
                                  const wchar_t *ch, int ccount,
                                  int *len, int *xs)
{
    bool left, right;
    wchar_t *text;
    int k = 0;

    if ((attr & (ATTR_WIDE | TATTR_COMBINING)) || x1 <= x0 || ccount <= 0)
        return NULL;
    left = kitty_fringe_joins(term, ldata, lchars, backward, newline, n1,
                              x0 - 1, x0);
    right = kitty_fringe_joins(term, ldata, lchars, backward, newline, n1,
                               x1, x1 - 1);
    if (!left && !right)
        return NULL;
    text = snewn(ccount + 4, wchar_t);
    if (left) {
        KD_TRACE("fringe row %d col %d\n", y, x0 - 1);
        k += kitty_fringe_put(text + k, newline[x0 - 1].chr);
    }
    memcpy(text + k, ch, ccount * sizeof(wchar_t));
    k += ccount;
    if (right) {
        KD_TRACE("fringe row %d col %d\n", y, x1);
        k += kitty_fringe_put(text + k, newline[x1].chr);
    }
    *len = k;
    *xs = left ? x0 - 1 : x0;
    return text;
}
#endif

/*
 * Update the window.
 */
static void do_paint(Terminal *term)
{
    int i, j, our_curs_y, our_curs_x;
    int rv, cursor;
    pos scrpos;
    wchar_t *ch;
    size_t chlen;
    termchar *newline;

#ifdef MOD_PERSO
    term->kd_quiet++;                  /* KiTTY: painting reads, marks nothing */
    KD_TRACE("frame\n");
#endif
    chlen = 1024;
    ch = snewn(chlen, wchar_t);

    newline = snewn(term->cols, termchar);

    rv = (!term->rvideo ^ !term->in_vbell ? ATTR_REVERSE : 0);

    /* Depends on:
     * screen array, disptop, scrtop,
     * selection, rv,
     * blinkpc, blink_is_real, tblinker,
     * curs.y, curs.x, cblinker, blink_cur, cursor_on, has_focus, wrapnext
     */

    /* Has the cursor position or type changed ? */
    if (term->cursor_on) {
        if (term->has_focus) {
            if (term->cblinker || !term->blink_cur)
                cursor = ATTR_ACTCURS;
            else
                cursor = 0;
#ifdef MOD_PERSO
            /* KiTTY: Ease blinking - faded out completely = not drawn */
            if (term->cfade_run && term->cfade == 0)
                cursor = 0;
#endif
        } else
            cursor = ATTR_PASCURS;
        if (term->wrapnext)
            cursor |= ATTR_RIGHTCURS;
    } else
        cursor = 0;
    our_curs_y = term->curs.y - term->disptop;
    {
        /*
         * Adjust the cursor position:
         *  - for bidi
         *  - in the case where it's resting on the right-hand half
         *    of a CJK wide character. xterm's behaviour here,
         *    which seems adequate to me, is to display the cursor
         *    covering the _whole_ character, exactly as if it were
         *    one space to the left.
         */
        termline *ldata = lineptr(term->curs.y);
        termchar *lchars;

        our_curs_x = term->curs.x;

        if ( (lchars = term_bidi_line(term, ldata, our_curs_y)) != NULL) {
            our_curs_x = term->post_bidi_cache[our_curs_y].forward[our_curs_x];
        } else
            lchars = ldata->chars;

        if (our_curs_x > 0 &&
            lchars[our_curs_x].chr == UCSWIDE)
            our_curs_x--;

        unlineptr(ldata);
    }

#ifdef MOD_PERSO
    /* KiTTY: which rows this frame walks (kitty_kd_*) */
    kitty_kd_frame(term, our_curs_y, our_curs_x);
    /* KiTTY: rows that only moved keep their pixels (see scroll()) */
    if (term->disptop != 0)
        term->shift_state = 0;
    kitty_shift_apply(term);
#endif

    /* The normal screen data */
    for (i = 0; i < term->rows; i++) {
        termline *ldata;
        termchar *lchars;
        bool dirty_line, dirty_run, selected;
        unsigned long attr = 0, cset = 0;
        int start = 0;
        int ccount = 0;
        bool last_run_dirty = false;
        int laststart;
        bool dirtyrect;
        int *backward;
        truecolour tc;
        int preedit_start = 0, preedit_end = 0;
#ifdef MOD_PERSO
        int kx0, kx1;                  /* KiTTY: the columns walked */
        int kn1;                       /* KiTTY: newline[] filled below it */
        bool kfr;                      /* KiTTY: kitty_fringe_text on */
        bool kblink = false;           /* KiTTY: eased blinking text here */
        if (!kitty_kd_due(term, i, &kx0, &kx1))
            continue;                  /* nothing marked it: unchanged */
#endif

        scrpos.y = i + term->disptop;
#ifdef MOD_PERSO
        /* KiTTY: the scrollback search's hits on this row */
        kitty_search_span ks[16];
        int ksn = term->search ? kitty_search_row(term, scrpos.y, ks, 16) : 0;
#endif
        ldata = lineptr(scrpos.y);

        /* Do Arabic shaping and bidi. */
        lchars = term_bidi_line(term, ldata, i);
        if (lchars) {
            backward = term->post_bidi_cache[i].backward;
        } else {
            lchars = ldata->chars;
            backward = NULL;
        }

        /* Work out if and where to display pre-edit text. */
        if (i == our_curs_y && term->preedit_termline != NULL) {
            preedit_start = our_curs_x;
            preedit_end = preedit_start + term->preedit_termline->cols;
            if (preedit_end > term->cols) {
                preedit_end = term->cols;
                preedit_start = preedit_end - term->preedit_termline->cols;
            }
            /* Show the cursor at the right end of the pre-edit text. */
            if (term->preedit_termline->chars[term->preedit_termline->cols - 1]
                .chr == UCSWIDE)
                our_curs_x = preedit_end - 2;
            else
                our_curs_x = preedit_end - 1;
            cursor |= ATTR_RIGHTCURS;
        }

#ifdef MOD_PERSO
        /* KiTTY: only some columns were written. The whole row when
         * its columns do not map one to one (bidi, shaping), its line
         * attribute changed, or the cursor or IME text is on it. Else the
         * columns widen to the runs the last frame drew around them: a run
         * is drawn whole or not at all (the second loop below). */
        if (kx0 > 0 || kx1 < term->cols) {
            if (backward || lchars != ldata->chars ||
                ldata->lattr != term->disptext[i]->lattr ||
                i == our_curs_y || preedit_end > preedit_start) {
                kx0 = 0;
                kx1 = term->cols;
            } else {
                kx0 = kx0 > 2 ? kx0 - 2 : 0;
                kx1 = kx1 + 2 < term->cols ? kx1 + 2 : term->cols;
                while (kx0 > 0 &&
                       !(term->disptext[i]->chars[kx0].attr & DATTR_STARTRUN))
                    kx0--;
                while (kx1 < term->cols &&
                       !(term->disptext[i]->chars[kx1].attr & DATTR_STARTRUN))
                    kx1++;
            }
        }
        KD_TRACE("cols row %d %d-%d\n", i, kx0, kx1);
        /* KiTTY: the glyph fringes (kitty_fringe_text) need the cell after
         * the walked ones; bidi is checked per cell there */
        kn1 = kx1 < term->cols ? kx1 + 1 : kx1;
        kfr = preedit_end <= preedit_start &&
              !term->ucsdata->dbcs_screenfont &&
              (ldata->lattr & LATTR_MODE) == LATTR_NORM;
#endif

        /*
         * First loop: work along the line deciding what we want
         * each character cell to look like.
         */
#ifdef MOD_PERSO
        /* from one cell before the walked columns: the third loop looks at
         * the cell to the left (USES_VTLINE_HACK); to one cell after them:
         * the glyph fringes (kitty_fringe_text) */
        for (j = kx0 > 0 ? kx0 - 1 : 0; j < kn1; j++) {
#else
        for (j = 0; j < term->cols; j++) {
#endif
            unsigned long tattr, tchar;
            termchar *d = lchars + j;
            bool in_preedit = j >= preedit_start && j < preedit_end;
            scrpos.x = backward ? backward[j] : j;

            if (in_preedit)
                d = term->preedit_termline->chars + j - preedit_start;

            tchar = d->chr;
            tattr = d->attr;

            if (!term->ansi_colour)
                tattr = (tattr & ~(ATTR_FGMASK | ATTR_BGMASK)) |
                    ATTR_DEFFG | ATTR_DEFBG;

            if (!term->xterm_256_colour) {
                int colour;
                colour = (tattr & ATTR_FGMASK) >> ATTR_FGSHIFT;
                if (colour >= 16 && colour < 256)
                    tattr = (tattr &~ ATTR_FGMASK) | ATTR_DEFFG;
                colour = (tattr & ATTR_BGMASK) >> ATTR_BGSHIFT;
                if (colour >= 16 && colour < 256)
                    tattr = (tattr &~ ATTR_BGMASK) | ATTR_DEFBG;
            }

            if (term->true_colour) {
                tc = d->truecolour;
            } else {
                tc.fg = tc.bg = optionalrgb_none;
                /* KiTTY: the underline's style stays; an rgb underline
                 * colour is dropped like the other true colours */
                tc.ul = d->truecolour.ul;
                if ((tc.ul.mode & UL_COLOUR_MASK) == UL_COLOUR_RGB)
                    tc.ul.mode &= ~UL_COLOUR_MASK;
            }
            /* KiTTY: a palette underline colour follows the colour settings
             * as the text's palette colours do */
            if ((tc.ul.mode & UL_COLOUR_MASK) == UL_COLOUR_INDEX &&
                (!term->ansi_colour ||
                 (!term->xterm_256_colour && tc.ul.r >= 16)))
                tc.ul.mode &= ~UL_COLOUR_MASK;
            if (!term->ansi_colour &&
                (tc.ul.mode & UL_COLOUR_MASK) == UL_COLOUR_RGB)
                tc.ul.mode &= ~UL_COLOUR_MASK;

            switch (tchar & CSET_MASK) {
              case CSET_ASCII:
                tchar = term->ucsdata->unitab_line[tchar & 0xFF];
                break;
              case CSET_LINEDRW:
                tchar = term->ucsdata->unitab_xterm[tchar & 0xFF];
                break;
              case CSET_SCOACS:
                tchar = term->ucsdata->unitab_scoacs[tchar&0xFF];
                break;
            }
#ifdef MOD_PERSO
            /* KiTTY: a kitty Unicode placeholder is a picture's cell: the
             * text shows a blank there (its diacritics too, see the third
             * loop) and the painters draw the picture over it */
            if (tchar == GFX_PLACEHOLDER)
                tchar = term->ucsdata->unitab_line[(unsigned char)' '];
#endif
            if (j < (in_preedit ? preedit_end : term->cols) - 1
                && d[1].chr == UCSWIDE)
                tattr |= ATTR_WIDE;

            /* Video reversing things */
            if (term->selstate == DRAGGING || term->selstate == SELECTED) {
                if (term->seltype == LEXICOGRAPHIC)
                    selected = (posle(term->selstart, scrpos) &&
                                poslt(scrpos, term->selend));
                else
                    selected = (posPle(term->selstart, scrpos) &&
                                posPle_left(scrpos, term->selend));
            } else
                selected = false;
#ifdef MOD_TUTTYCOLOR
            tattr = (tattr ^ rv
                     ^ (selected ? (term->sel_colour ? ATTR_SELECTED
                                                      : ATTR_REVERSE) : 0));
#else
            tattr = (tattr ^ rv
                     ^ (selected ? ATTR_REVERSE : 0));
#endif
#ifdef MOD_PERSO
            /* KiTTY: a search hit is amber, the current one brighter, the
             * text on it black; a selection drawn over a hit wins. Under
             * reverse video the painter swaps the two, so they go in
             * swapped. */
            if (ksn && !selected) {
                int k;
                for (k = 0; k < ksn; k++)
                    if (scrpos.x >= ks[k].x0 && scrpos.x < ks[k].x1) {
                        optionalrgb amber, ink;
                        amber.enabled = ink.enabled = true;
                        amber.r = ks[k].cur ? 255 : 160;
                        amber.g = ks[k].cur ? 191 : 105;
                        amber.b = 0;
                        ink.r = ink.g = ink.b = 0;
                        if (tattr & ATTR_REVERSE) { tc.fg = amber; tc.bg = ink; }
                        else { tc.bg = amber; tc.fg = ink; }
                        break;
                    }
            }
#endif

            /* 'Real' blinking ? */
            if (term->blink_is_real && (tattr & ATTR_BLINK)) {
#ifdef MOD_PERSO
                kblink = true;         /* KiTTY: a row with blinking text */
                /* KiTTY: Ease blinking - gone at 0, part-faded between */
                if (term->ease_blink) {
                    if (term->has_focus && term->tfade_run) {
                        if (term->tfade == 0)
                            tchar = term->ucsdata->unitab_line[(unsigned char)' '];
                        else if (term->tfade < 255) {
                            tattr |= ATTR_FADE;
                            if (term->tfade != term->tfade_drawn)
                                term->disptext[i]->chars[j].attr |= ATTR_INVALID;
                        }
                    }
                } else
#endif
                if (term->has_focus && term->tblinker) {
                    tchar = term->ucsdata->unitab_line[(unsigned char)' '];
                }
                tattr &= ~ATTR_BLINK;
            }

            /*
             * Check the font we'll _probably_ be using to see if
             * the character is wide when we don't want it to be.
             */
            if (tchar != term->disptext[i]->chars[j].chr ||
                tattr != (term->disptext[i]->chars[j].attr &~
                          (ATTR_NARROW | DATTR_MASK))) {
                if ((tattr & ATTR_WIDE) == 0 &&
                    win_char_width(term->win, tchar) == 2)
                    tattr |= ATTR_NARROW;
            } else if (term->disptext[i]->chars[j].attr & ATTR_NARROW)
                tattr |= ATTR_NARROW;

            if (i == our_curs_y && j == our_curs_x) {
                tattr |= cursor;
#ifdef MOD_PERSO
                /* KiTTY: Ease blinking - a new level redraws the cursor */
                if ((tattr & ATTR_ACTCURS) && term->cfade_run &&
                    term->cfade != term->cfade_drawn)
                    term->disptext[i]->chars[j].attr |= ATTR_INVALID;
#endif
            }

            /* FULL-TERMCHAR */
            newline[j].attr = tattr;
            newline[j].chr = tchar;
            newline[j].truecolour = tc;
#ifdef MOD_PERSO
            newline[j].link = d->link; /* a link that changes redraws */
#endif
            /* Combining characters are still read from lchars */
            newline[j].cc_next = 0;
        }
#ifdef MOD_PERSO
        /* KiTTY: blinking text, plain or eased - remember its rows. A row
         * walked only in part keeps what it had. */
        if (term->kd_blink && i < term->kd_rows) {
            if (kx0 == 0 && kx1 >= term->cols)
                term->kd_blink[i] = kblink;
            else if (kblink)
                term->kd_blink[i] = 1;
        }
#endif

        /*
         * Now loop over the line again, noting where things have
         * changed.
         *
         * During this loop, we keep track of where we last saw
         * DATTR_STARTRUN. Any mismatch automatically invalidates
         * _all_ of the containing run that was last printed: that
         * is, any rectangle that was drawn in one go in the
         * previous update should be either left completely alone
         * or overwritten in its entirety. This, along with the
         * expectation that front ends clip all text runs to their
         * bounding rectangle, should solve any possible problems
         * with fonts that overflow their character cells.
         */
#ifdef MOD_PERSO
        laststart = kx0;
        dirtyrect = false;
        for (j = kx0; j < kx1; j++) {
#else
        laststart = 0;
        dirtyrect = false;
        for (j = 0; j < term->cols; j++) {
#endif
            if (term->disptext[i]->chars[j].attr & DATTR_STARTRUN) {
                laststart = j;
                dirtyrect = false;
            }

            if (term->disptext[i]->chars[j].chr != newline[j].chr ||
                (term->disptext[i]->chars[j].attr &~ DATTR_MASK)
                != newline[j].attr) {
                int k;

                if (!dirtyrect) {
                    for (k = laststart; k < j; k++)
                        term->disptext[i]->chars[k].attr |= ATTR_INVALID;

                    dirtyrect = true;
                }
            }

            if (dirtyrect)
                term->disptext[i]->chars[j].attr |= ATTR_INVALID;
        }

        /*
         * Finally, loop once more and actually do the drawing.
         */
        dirty_run = dirty_line = (ldata->lattr !=
                                  term->disptext[i]->lattr);
        term->disptext[i]->lattr = ldata->lattr;

        tc = term->erase_char.truecolour;
#ifdef MOD_PERSO
        start = kx0;
        for (j = kx0; j < kx1; j++) {
#else
        for (j = 0; j < term->cols; j++) {
#endif
            unsigned long tattr, tchar;
            bool break_run, do_copy, next_run_dirty = false;
            termchar *d = lchars + j;
            bool in_preedit = j >= preedit_start && j < preedit_end;

            if (in_preedit)
                d = term->preedit_termline->chars + j - preedit_start;

            tattr = newline[j].attr;
            tchar = newline[j].chr;

            if ((term->disptext[i]->chars[j].attr ^ tattr) & ATTR_WIDE)
                dirty_line = true;

            break_run = ((tattr ^ attr) & term->attr_mask) != 0;

            if (!truecolour_equal(newline[j].truecolour, tc))
                break_run = true;

#ifdef USES_VTLINE_HACK
            /* Special hack for VT100 Linedraw glyphs */
            if ((tchar >= 0x23BA && tchar <= 0x23BD) ||
                (j > 0 && (newline[j-1].chr >= 0x23BA &&
                           newline[j-1].chr <= 0x23BD)))
                break_run = true;
#endif

            /*
             * Separate out sequences of characters that have the
             * same CSET, if that CSET is a magic one.
             */
            if (CSET_OF(tchar) != cset)
                break_run = true;

            /*
             * Break on both sides of any combined-character cell.
             */
            if (d->cc_next != 0 ||
                (j > 0 && d[-1].cc_next != 0))
                break_run = true;

            /*
             * Break on both sides of a regional indicator letter.
             */
            if (IS_REGIONAL_INDICATOR_LETTER(tchar)) {
                break_run = true;
                if (j+1 < term->cols) {
                    /* Also, check if there are any changes to whether or
                     * not we're drawing this and the next character as a
                     * single flag glyph. */
                    bool flag_now = IS_REGIONAL_INDICATOR_LETTER(d[1].chr);
                    bool flag_before = (
                        IS_REGIONAL_INDICATOR_LETTER(
                            term->disptext[i]->chars[j].chr) &&
                        IS_REGIONAL_INDICATOR_LETTER(
                            term->disptext[i]->chars[j+1].chr) &&
                        (term->disptext[i]->chars[j].attr & DATTR_STARTRUN));
                    if (flag_now != flag_before)
                        next_run_dirty = true; /* must redraw this flag */
                }
            } else if (j>0 && IS_REGIONAL_INDICATOR_LETTER(d[-1].chr)) {
                break_run = true;
            }

            /*
             * Break on both sides of a trust sigil.
             */
            if (d->chr == TRUST_SIGIL_CHAR ||
                (j >= 2 && d[-1].chr == UCSWIDE &&
                 d[-2].chr == TRUST_SIGIL_CHAR))
                break_run = true;

            if (!term->ucsdata->dbcs_screenfont && !dirty_line) {
                if (term->disptext[i]->chars[j].chr == tchar &&
                    (term->disptext[i]->chars[j].attr &~ DATTR_MASK)==tattr &&
                    truecolour_equal(
                        term->disptext[i]->chars[j].truecolour, tc))
                    break_run = true;
                else if (!dirty_run && ccount == 1)
                    break_run = true;
            }

            if (break_run) {
                if ((dirty_run || last_run_dirty) && ccount > 0) {
#ifdef MOD_PERSO
                    /* KiTTY: the neighbours' fringes (kitty_fringe_text) */
                    int kfn = 0, kfs = 0;
                    wchar_t *kft = !kfr ? NULL : kitty_fringe_text(
                        term, ldata, lchars, backward, newline, kn1, i,
                        start, j, attr, ch, ccount, &kfn, &kfs);
#endif
                    do_paint_draw(term, ldata, start, i, ch, ccount, attr, tc);
#ifdef MOD_PERSO
                    if (kft) {
                        win_draw_fringe(term->win, kfs, i, kft, kfn, attr,
                                        ldata->lattr, tc, start, j);
                        sfree(kft);
                    }
#endif
                }
                start = j;
                ccount = 0;
                attr = tattr;
                tc = newline[j].truecolour;
                cset = CSET_OF(tchar);
                if (term->ucsdata->dbcs_screenfont)
                    last_run_dirty = dirty_run;
                dirty_run = dirty_line || next_run_dirty;
            }

            do_copy = false;
            if (!termchars_equal_override(&term->disptext[i]->chars[j],
                                          d, tchar, tattr)) {
                do_copy = true;
                dirty_run = true;
            }

            sgrowarrayn(ch, chlen, ccount, 2);

#ifdef PLATFORM_IS_UTF16
            if (tchar > 0x10000 && tchar < 0x110000) {
                ch[ccount++] = (wchar_t) HIGH_SURROGATE_OF(tchar);
                ch[ccount++] = (wchar_t) LOW_SURROGATE_OF(tchar);
            } else
#endif /* PLATFORM_IS_UTF16 */
            ch[ccount++] = (wchar_t) tchar;

#ifdef MOD_PERSO
            if (d->cc_next && d->chr != GFX_PLACEHOLDER) {
#else
            if (d->cc_next) {
#endif
                termchar *dd = d;

                while (dd->cc_next) {
                    unsigned long schar;

                    dd += dd->cc_next;

                    schar = dd->chr;
                    switch (schar & CSET_MASK) {
                      case CSET_ASCII:
                        schar = term->ucsdata->unitab_line[schar & 0xFF];
                        break;
                      case CSET_LINEDRW:
                        schar = term->ucsdata->unitab_xterm[schar & 0xFF];
                        break;
                      case CSET_SCOACS:
                        schar = term->ucsdata->unitab_scoacs[schar&0xFF];
                        break;
                    }

                    sgrowarrayn(ch, chlen, ccount, 2);

#ifdef PLATFORM_IS_UTF16
                    if (schar > 0x10000 && schar < 0x110000) {
                        ch[ccount++] = (wchar_t) HIGH_SURROGATE_OF(schar);
                        ch[ccount++] = (wchar_t) LOW_SURROGATE_OF(schar);
                    } else
#endif /* PLATFORM_IS_UTF16 */
                    ch[ccount++] = (wchar_t) schar;
                }

                attr |= TATTR_COMBINING;
            }

            if (do_copy) {
                copy_termchar(term->disptext[i], j, d);
                term->disptext[i]->chars[j].chr = tchar;
                term->disptext[i]->chars[j].attr = tattr;
                term->disptext[i]->chars[j].truecolour = tc;
                if (start == j)
                    term->disptext[i]->chars[j].attr |= DATTR_STARTRUN;
            }

            /* If it's a wide char step along to the next one. */
            if (tattr & ATTR_WIDE) {
                if (++j < term->cols) {
                    d++;
                    /*
                     * By construction above, the cursor should not
                     * be on the right-hand half of this character.
                     * Ever.
                     */
                    assert(!(i == our_curs_y && j == our_curs_x));
                    if (!termchars_equal(&term->disptext[i]->chars[j], d))
                        dirty_run = true;
                    copy_termchar(term->disptext[i], j, d);
                }
            }

            /* If it's a regional indicator letter, and so is the next
             * one, then also step to the next one, keeping the flag
             * sequence together. */
            if (IS_REGIONAL_INDICATOR_LETTER(d->chr) &&
                (j+1 < term->cols && IS_REGIONAL_INDICATOR_LETTER(d[1].chr))) {
                j++;
                d++;

                /* Set ATTR_WIDE, so that the pair is displayed as one */
                attr |= ATTR_WIDE;

                /* Include the second letter in the text buffer */
                unsigned long rchar = d->chr;
#ifdef PLATFORM_IS_UTF16
                sgrowarrayn(ch, chlen, ccount, 2);
                ch[ccount++] = (wchar_t)HIGH_SURROGATE_OF(rchar);
                ch[ccount++] = (wchar_t)LOW_SURROGATE_OF(rchar);
#else
                sgrowarrayn(ch, chlen, ccount, 1);
                ch[ccount++] = (wchar_t)rchar;
#endif

                /* Display the cursor, if it's on the right half */
                if (i == our_curs_y && j == our_curs_x) {
                    attr |= cursor;
                    term->disptext[i]->chars[j-1].attr |= cursor;
                }

                if (!termchars_equal_override(
                        &term->disptext[i]->chars[j],
                        d, rchar, term->disptext[i]->chars[j-1].attr))
                    dirty_run = true;

                copy_termchar(term->disptext[i], j, d);
                term->disptext[i]->chars[j].attr =
                    term->disptext[i]->chars[j-1].attr & ~DATTR_STARTRUN;
            }
        }
        if (dirty_run && ccount > 0) {
#ifdef MOD_PERSO
            /* KiTTY: the neighbours' fringes (kitty_fringe_text) */
            int kfn = 0, kfs = 0;
            wchar_t *kft = !kfr ? NULL : kitty_fringe_text(
                term, ldata, lchars, backward, newline, kn1, i,
                start, j, attr, ch, ccount, &kfn, &kfs);
#endif
            do_paint_draw(term, ldata, start, i, ch, ccount, attr, tc);
#ifdef MOD_PERSO
            if (kft) {
                win_draw_fringe(term->win, kfs, i, kft, kfn, attr,
                                ldata->lattr, tc, start, j);
                sfree(kft);
            }
#endif
        }

        unlineptr(ldata);
    }

#ifdef MOD_PERSO
    kitty_kd_spent(term);
    term->kd_quiet--;
    /* KiTTY: Ease blinking - what this frame drew. The text fade runs while
     * the focused window shows blinking text, starting opaque. */
    term->cfade_drawn = term->cfade;
    term->tfade_drawn = term->tfade;
    {
        bool want = term->ease_blink && term->blink_is_real &&
                    term->has_focus;
        int y;
        if (want) {
            want = false;
            for (y = 0; y < term->kd_rows && !want; y++)
                want = term->kd_blink[y] != 0;
        }
        if (want != term->tfade_run) {
            term->tfade_run = want;
            term->tfade_t0 = GETTICKCOUNT();
            term->tfade = 255;
        }
    }
    term_schedule_fade(term);
#endif
    sfree(newline);
    sfree(ch);
}

/*
 * Invalidate the whole screen so it will be repainted in full.
 */
void term_invalidate(Terminal *term)
{
    int i, j;

    for (i = 0; i < term->rows; i++)
        for (j = 0; j < term->cols; j++)
            term->disptext[i]->chars[j].attr |= ATTR_INVALID;
#ifdef MOD_PERSO
    term->kd_all = true;               /* KiTTY: every row walked */
#endif

    term_schedule_update(term);
}

/*
 * Paint the window in response to a WM_PAINT message.
 */
void term_paint(Terminal *term,
                int left, int top, int right, int bottom, bool immediately)
{
    int i, j;
    if (left < 0) left = 0;
    if (top < 0) top = 0;
    if (right >= term->cols) right = term->cols-1;
    if (bottom >= term->rows) bottom = term->rows-1;

    for (i = top; i <= bottom && i < term->rows; i++) {
        if ((term->disptext[i]->lattr & LATTR_MODE) == LATTR_NORM)
            for (j = left; j <= right && j < term->cols; j++)
                term->disptext[i]->chars[j].attr |= ATTR_INVALID;
        else
            for (j = left / 2; j <= right / 2 + 1 && j < term->cols; j++)
                term->disptext[i]->chars[j].attr |= ATTR_INVALID;
#ifdef MOD_PERSO
        kitty_kd_row(term, i);         /* KiTTY: these rows are walked */
#endif
    }

    if (immediately) {
#ifdef MOD_PERSO
        /* a WM_PAINT: its DC is clipped to the update region, so pixels
         * cannot be moved band-wide here - the ordinary comparison, of
         * every row when rows had moved */
        if (term->shift_state != 0)
            term->kd_all = true;
        term->shift_state = 0;
#endif
        do_paint(term);
    } else {
        term_schedule_update(term);
    }
}

/*
 * Attempt to scroll the scrollback. The second parameter gives the
 * position we want to scroll to; the first is +1 to denote that
 * this position is relative to the beginning of the scrollback, -1
 * to denote it is relative to the end, and 0 to denote that it is
 * relative to the current position.
 */
void term_scroll(Terminal *term, int rel, int where)
{
    int sbtop = -sblines(term);
#ifdef MOD_PERSO
    int before = term->disptop;        /* KiTTY: kitty graphics */
#endif

    term->disptop = (rel < 0 ? 0 : rel > 0 ? sbtop : term->disptop) + where;
    if (term->disptop < sbtop)
        term->disptop = sbtop;
    if (term->disptop > 0)
        term->disptop = 0;
#ifdef MOD_PERSO
    if (term->disptop != before)
        kitty_gfx_view_moved(term);    /* KiTTY: images moved with the view */
#endif
    term->win_scrollbar_update_pending = true;
    term_schedule_update(term);
}

/*
 * Scroll the scrollback to centre it on the beginning or end of the
 * current selection, if any.
 */
void term_scroll_to_selection(Terminal *term, int which_end)
{
    pos target;
    int y;
    int sbtop = -sblines(term);

    if (term->selstate != SELECTED)
        return;
    if (which_end)
        target = term->selend;
    else
        target = term->selstart;

    y = target.y - term->rows/2;
    if (y < sbtop)
        y = sbtop;
    else if (y > 0)
        y = 0;
    term_scroll(term, -1, y);
}

/*
 * Helper routine for clipme(): growing buffer.
 */
typedef struct {
    size_t bufsize;         /* amount of allocated space in textbuf/attrbuf */
    size_t bufpos;          /* amount of actual data */
    wchar_t *textbuf;       /* buffer for copied text */
    wchar_t *textptr;       /* = textbuf + bufpos (current insertion point) */
    int *attrbuf;           /* buffer for copied attributes */
    int *attrptr;           /* = attrbuf + bufpos */
    truecolour *tcbuf;      /* buffer for copied colours */
    truecolour *tcptr;      /* = tcbuf + bufpos */
} clip_workbuf;

static void clip_addchar(clip_workbuf *b, wchar_t chr, int attr, truecolour tc)
{
    if (b->bufpos >= b->bufsize) {
        sgrowarray(b->textbuf, b->bufsize, b->bufpos);
        b->textptr = b->textbuf + b->bufpos;
        b->attrbuf = sresize(b->attrbuf, b->bufsize, int);
        b->attrptr = b->attrbuf + b->bufpos;
        b->tcbuf = sresize(b->tcbuf, b->bufsize, truecolour);
        b->tcptr = b->tcbuf + b->bufpos;
    }
    *b->textptr++ = chr;
    *b->attrptr++ = attr;
    *b->tcptr++ = tc;
    b->bufpos++;
}

static void clipme(Terminal *term, pos top, pos bottom, bool rect, bool desel,
                   const int *clipboards, int n_clipboards)
{
    clip_workbuf buf;
    int old_top_x;
    int attr;
    truecolour tc;

    buf.bufsize = 5120;
    buf.bufpos = 0;
    buf.textptr = buf.textbuf = snewn(buf.bufsize, wchar_t);
    buf.attrptr = buf.attrbuf = snewn(buf.bufsize, int);
    buf.tcptr = buf.tcbuf = snewn(buf.bufsize, truecolour);

    old_top_x = top.x;                 /* needed for rect==1 */

    while (poslt(top, bottom)) {
        bool nl = false;
        termline *ldata = lineptr(top.y);
        pos nlpos;

        /*
         * nlpos will point at the maximum position on this line we
         * should copy up to. So we start it at the end of the
         * line...
         */
        nlpos.y = top.y;
        nlpos.x = term->cols;

        /*
         * ... move it backwards if there's unused space at the end
         * of the line (and also set `nl' if this is the case,
         * because in normal selection mode this means we need a
         * newline at the end)...
         */
        if (!(ldata->lattr & LATTR_WRAPPED)) {
            while (nlpos.x &&
                   IS_SPACE_CHR(ldata->chars[nlpos.x - 1].chr) &&
                   !ldata->chars[nlpos.x - 1].cc_next &&
                   poslt(top, nlpos))
                decpos(nlpos);
            if (poslt(nlpos, bottom))
                nl = true;
        } else {
            if (ldata->trusted) {
                /* A wrapped line with a trust sigil on it terminates
                 * a few characters earlier. */
                nlpos.x = (nlpos.x < TRUST_SIGIL_WIDTH ? 0 :
                           nlpos.x - TRUST_SIGIL_WIDTH);
            }
            if (ldata->lattr & LATTR_WRAPPED2) {
                /* Ignore the last char on the line in a WRAPPED2 line. */
                decpos(nlpos);
            }
        }

        /*
         * ... and then clip it to the terminal x coordinate if
         * we're doing rectangular selection. (In this case we
         * still did the above, so that copying e.g. the right-hand
         * column from a table doesn't fill with spaces on the
         * right.)
         */
        if (rect) {
            if (nlpos.x > bottom.x)
                nlpos.x = bottom.x;
            nl = (top.y < bottom.y);
        }

        while (poslt(top, bottom) && poslt(top, nlpos)) {
            wchar_t cbuf[16], *p;
            int c;
            int x = top.x;

            if (ldata->chars[x].chr == UCSWIDE) {
                top.x++;
                continue;
            }

            attr = ldata->chars[x].attr;
            tc = ldata->chars[x].truecolour;

            while (1) {
                int uc = ldata->chars[x].chr;

                switch (uc & CSET_MASK) {
                  case CSET_LINEDRW:
                    if (!term->rawcnp) {
                        uc = term->ucsdata->unitab_xterm[uc & 0xFF];
                        break;
                    }
                  case CSET_ASCII:
                    uc = term->ucsdata->unitab_line[uc & 0xFF];
                    break;
                  case CSET_SCOACS:
                    uc = term->ucsdata->unitab_scoacs[uc&0xFF];
                    break;
                }
                switch (uc & CSET_MASK) {
                  case CSET_ACP:
                    uc = term->ucsdata->unitab_font[uc & 0xFF];
                    break;
                  case CSET_OEMCP:
                    uc = term->ucsdata->unitab_oemcp[uc & 0xFF];
                    break;
                }

                c = (uc & ~CSET_MASK);
#ifdef PLATFORM_IS_UTF16
                if (uc > 0x10000 && uc < 0x110000) {
                    cbuf[0] = 0xD800 | ((uc - 0x10000) >> 10);
                    cbuf[1] = 0xDC00 | ((uc - 0x10000) & 0x3FF);
                    cbuf[2] = 0;
                } else
#endif
                {
                    cbuf[0] = uc;
                    cbuf[1] = 0;
                }

                if (DIRECT_FONT(uc)) {
                    if (c >= ' ' && c != 0x7F) {
                        char buf[2];
                        buffer_sink bs[1];
                        buffer_sink_init(bs, cbuf,
                                         sizeof(cbuf) - sizeof(wchar_t));
                        if (is_dbcs_leadbyte(term->ucsdata->font_codepage, (BYTE) c)) {
                            buf[0] = c;
                            buf[1] = (char) (0xFF & ldata->chars[top.x + 1].chr);
                            put_mb_to_wc(bs, term->ucsdata->font_codepage,
                                         buf, 2);
                            top.x++;
                        } else {
                            buf[0] = c;
                            put_mb_to_wc(bs, term->ucsdata->font_codepage,
                                         buf, 1);
                        }

                        assert(!bs->overflowed);
                        *(wchar_t *)bs->out = L'\0';
                    }
                }

                for (p = cbuf; *p; p++)
                    clip_addchar(&buf, *p, attr, tc);

                if (ldata->chars[x].cc_next)
                    x += ldata->chars[x].cc_next;
                else
                    break;
            }
            top.x++;
        }
        if (nl) {
            int i;
            for (i = 0; i < sel_nl_sz; i++)
                clip_addchar(&buf, sel_nl[i], 0, term->basic_erase_char.truecolour);
        }
        top.y++;
        top.x = rect ? old_top_x : 0;

        unlineptr(ldata);
    }
#if SELECTION_NUL_TERMINATED
    clip_addchar(&buf, 0, 0, term->basic_erase_char.truecolour);
#endif
    /* Finally, transfer all that to the clipboard(s). */
    {
        int i;
        bool clip_local = false;
        for (i = 0; i < n_clipboards; i++) {
            if (clipboards[i] == CLIP_LOCAL) {
                clip_local = true;
            } else if (clipboards[i] != CLIP_NULL) {
                win_clip_write(
                    term->win, clipboards[i], buf.textbuf, buf.attrbuf,
                    buf.tcbuf, buf.bufpos, desel);
            }
        }
        if (clip_local) {
            sfree(term->last_selected_text);
            sfree(term->last_selected_attr);
            sfree(term->last_selected_tc);
            term->last_selected_text = buf.textbuf;
            term->last_selected_attr = buf.attrbuf;
            term->last_selected_tc = buf.tcbuf;
            term->last_selected_len = buf.bufpos;
        } else {
            sfree(buf.textbuf);
            sfree(buf.attrbuf);
            sfree(buf.tcbuf);
        }
    }
}

void term_copyall(Terminal *term, const int *clipboards, int n_clipboards)
{
    pos top;
    pos bottom;
    tree234 *screen = term->screen;
    top.y = -sblines(term);
    top.x = 0;
    bottom.y = find_last_nonempty_line(term, screen);
    bottom.x = term->cols;
    clipme(term, top, bottom, false, true, clipboards, n_clipboards);
}

#ifdef MOD_PERSO
/*
 * KiTTY: the shell's prompt marks (OSC 133). A line carries LATTR_PROMPT
 * (133;A), LATTR_INPUT (133;B, the column in im_*), LATTR_OUTPUT (133;C)
 * or LATTR_FAILED (133;D with an exit code other than 0, set on that
 * command's prompt line), so the marks move with the lines into the
 * scrollback. Lines are numbered as on the main screen:
 * 0.. the screen, below 0 the scrollback. The alternate screen is never
 * marked, and the prompt keys leave it alone.
 */

/*
 * The failed commands' lines in the scrollback, kept as a sorted list of
 * absolute line numbers (terminal.h fm_*) so the mark strip need not scan
 * the scrollback on every frame. Scrollback entry idx has the absolute
 * number fm_base + idx; eviction at the top moves fm_base up.
 */
static void fm_add_abs(Terminal *term, int absno)
{
    int lo = 0, hi = term->fm_count;
    while (lo < hi) {
        int mid = (lo + hi) / 2;
        if (term->fm_lines[mid] < absno)
            lo = mid + 1;
        else
            hi = mid;
    }
    if (lo < term->fm_count && term->fm_lines[lo] == absno)
        return;                        /* known */
    sgrowarray(term->fm_lines, term->fm_size, term->fm_count);
    memmove(term->fm_lines + lo + 1, term->fm_lines + lo,
            (term->fm_count - lo) * sizeof(*term->fm_lines));
    term->fm_lines[lo] = absno;
    term->fm_count++;
}

/* A line scrolled off the screen becomes scrollback entry idx. */
static void fm_sb_pushed(Terminal *term, int idx, unsigned lattr)
{
    if (lattr & LATTR_FAILED)
        fm_add_abs(term, term->fm_base + idx);
}

/* Scrollback entry 0 was dropped. */
static void fm_sb_evicted(Terminal *term)
{
    term->fm_base++;
    if (term->fm_count > 0 && term->fm_lines[0] < term->fm_base) {
        term->fm_count--;
        memmove(term->fm_lines, term->fm_lines + 1,
                term->fm_count * sizeof(*term->fm_lines));
    }
}

static void fm_clear(Terminal *term)
{
    term->fm_count = 0;
    term->fm_base = 0;
    term->fm_rebuild = false;
    term->im_count = 0;
    term->prompt_rec = TERM_PROMPT_UNKNOWN;
}

/* The list from scratch: every scrollback entry's lattr, read compressed. */
static void fm_rebuild_now(Terminal *term)
{
    int i, n = count234(term->scrollback);
    term->fm_count = 0;
    for (i = 0; i < term->im_count; i++)   /* the command columns follow */
        term->im_marks[i].line -= term->fm_base;
    term->prompt_abs -= term->fm_base;     /* the recorded prompt too */
    term->fm_base = 0;
    for (i = 0; i < n; i++) {
        compressed_scrollback_line *c = index234(term->scrollback, i);
        if (c && (sb_peek_lattr(c) & LATTR_FAILED))
            fm_add_abs(term, i);
    }
    term->fm_rebuild = false;
}

int term_failed_marks(Terminal *term, int *out, int max, int *total)
{
    int sb = count234(term->scrollback);
    int i, n = 0;

    *total = sb + term->rows;
    if (term->alt_which)
        return 0;
    if (term->fm_rebuild) {
        unsigned long now = GETTICKCOUNT();
        if (!term->fm_rebuild_not_before ||    /* never scanned yet */
            (long)(now - term->fm_rebuild_not_before) >= 0) {
            fm_rebuild_now(term);
            term->fm_rebuild_not_before = now + TICKSPERSEC / 4;
        }
    }
    for (i = 0; i < term->fm_count && n < max; i++) {
        int rel = term->fm_lines[i] - term->fm_base;
        if (rel >= 0 && rel < sb)
            out[n++] = rel;
    }
    for (i = 0; i < term->rows && n < max; i++) {
        termline *l = index234(term->screen, i);
        if (l && (l->lattr & LATTR_FAILED))
            out[n++] = sb + i;
    }
    return n;
}

static unsigned mark_get(Terminal *term, int y)
{
    if (y >= 0) {
        termline *l = index234(term->screen, y);
        return l ? l->lattr : 0;
    } else {
        compressed_scrollback_line *c =
            index234(term->scrollback, y + count234(term->scrollback));
        return c ? sb_peek_lattr(c) : 0;
    }
}

void mark_set(Terminal *term, int y, unsigned bits, bool on)
{
    if (y >= 0) {
        termline *l = scrlineptr(y);   /* flags the row for the repaint */
        l->lattr = on ? (l->lattr | bits) : (l->lattr & ~bits);
    } else {
        sb_set_lattr_bits(term, y + count234(term->scrollback), bits, on);
        if (on && (bits & LATTR_FAILED))
            fm_add_abs(term, term->fm_base + y + count234(term->scrollback));
    }
    if (bits & LATTR_FAILED)           /* the mark strip follows the scrollbar */
        term->win_scrollbar_update_pending = true;
    term_schedule_update(term);
}

/* A line's mark bits (LATTR_*), screen or scrollback. */
unsigned mark_bits(Terminal *term, int y)
{
    return mark_get(term, y);
}

/* The last line at or above y (down to the top of the scrollback) with all
 * of `bits`, or INT_MIN. */
int mark_find_up(Terminal *term, int y, unsigned bits)
{
    int top = -count234(term->scrollback);
    for (; y >= top; y--)
        if ((mark_get(term, y) & bits) == bits)
            return y;
    return INT_MIN;
}

/* The first line at or below y (down to the cursor's line) with `bits`. */
static int mark_find_down(Terminal *term, int y, unsigned bits)
{
    for (; y <= term->curs.y; y++)
        if ((mark_get(term, y) & bits) == bits)
            return y;
    return INT_MIN;
}

/* Where the prompt keys count from: the prompt of the last jump while the
 * view is still where that jump left it; else the top line of the view, or
 * - at the bottom - the cursor's line (the prompt being typed at). */
static int mark_anchor(Terminal *term)
{
    int sb = count234(term->scrollback);
    if (term->mark_jumped && term->disptop == term->mark_disptop &&
        sb == term->mark_sblines)
        return term->mark_anchor - sb;
    term->mark_jumped = false;
    return term->disptop < 0 ? term->disptop : term->curs.y;
}

int term_mark_jump(Terminal *term, int dir, bool failed_only)
{
    unsigned bits = LATTR_PROMPT | (failed_only ? LATTR_FAILED : 0);
    int from, y, sb;

    if (!term->marks_seen || term->alt_which)
        return 0;                      /* the key goes to the host */
    from = mark_anchor(term);
    y = dir < 0 ? mark_find_up(term, from - 1, bits) :
                  mark_find_down(term, from + 1, bits);
    if (y == INT_MIN) {
        if (dir > 0 && term->disptop < 0) {
            term_scroll(term, -1, 0);  /* past the last one: the bottom */
            term->mark_jumped = false;
        }
        return 1;
    }
    sb = count234(term->scrollback);
    term_scroll(term, 0, y - term->disptop);
    term->mark_jumped = true;
    term->mark_anchor = y + sb;
    term->mark_disptop = term->disptop;
    term->mark_sblines = sb;
    return 1;
}

static bool mark_line_blank(Terminal *term, int y)
{
    termline *l = lineptr(y);
    bool blank = true;
    int x;
    for (x = 0; x < l->cols && blank; x++) {
        unsigned long c = l->chars[x].chr;
        if (c != 0 && c != ' ' && c != (CSET_ASCII | ' '))
            blank = false;
    }
    unlineptr(l);
    return blank;
}

/* The command the selection keys act on, as its prompt line *p and the
 * line of the next prompt *q (the cursor's line + 1 while it still runs):
 * the prompt the last jump went to; scrolled back, the command at the top
 * of the view; else the one before the prompt at the cursor - the last
 * command that ran. False when there is none. */
static bool mark_command(Terminal *term, int *p, int *q)
{
    int y = mark_anchor(term);         /* forgets a jump the view has left */

    if (term->mark_jumped) {
        *p = y;
    } else if (term->disptop < 0) {
        *p = mark_find_up(term, term->disptop, LATTR_PROMPT);
    } else {
        int cur = mark_find_up(term, term->curs.y, LATTR_PROMPT);
        if (cur == INT_MIN)
            return false;
        *p = mark_find_up(term, cur - 1, LATTR_PROMPT);
    }
    if (*p == INT_MIN)
        return false;
    *q = mark_find_down(term, *p + 1, LATTR_PROMPT);
    if (*q == INT_MIN)
        *q = term->curs.y + 1;
    return true;
}

/* Lines start..end selected, from column sx, and copied as the mouse
 * copies; the start scrolled into view unless the view already shows it. */
static void mark_select(Terminal *term, int start, int sx, int end)
{
    term->selstart.y = start;
    term->selstart.x = sx;
    term->selend.y = end;
    term->selend.x = term->cols;
    term->seltype = LEXICOGRAPHIC;
    term->selmode = SM_CHAR;
    term->selstate = SELECTED;
    clipme(term, term->selstart, term->selend, false, false,
           term->mouse_select_clipboards, term->n_mouse_select_clipboards);
    if (start < term->disptop || start >= term->disptop + term->rows)
        term_scroll(term, 0, start - term->disptop);
    term->mark_disptop = term->disptop;
    term_schedule_update(term);
}

int term_mark_select_output(Terminal *term)
{
    int p, q, start, end, y;

    if (!term->marks_seen || term->alt_which)
        return 0;
    if (!mark_command(term, &p, &q))
        return 1;
    start = p + 1;
    for (y = p; y < q; y++)
        if (mark_get(term, y) & LATTR_OUTPUT) {
            start = y;
            break;
        }
    end = q - 1;
    while (end >= start && mark_line_blank(term, end))
        end--;
    if (end < start)
        return 1;                      /* the command printed nothing */
    mark_select(term, start, 0, end);
    return 1;
}

/* The command line itself: from the B mark (133;B, the column from im_*)
 * to the line before its output starts, trailing blank lines left out.
 * Without a B mark nothing is selected: the prompt's end is not known. */
int term_mark_select_command(Terminal *term)
{
    int p, q, b, end, y;

    if (!term->marks_seen || term->alt_which)
        return 0;
    if (!mark_command(term, &p, &q))
        return 1;
    b = INT_MIN;
    for (y = p; y < q; y++)
        if (mark_get(term, y) & LATTR_INPUT) {
            b = y;
            break;
        }
    if (b == INT_MIN)
        return 1;
    end = q - 1;
    for (y = b + 1; y < q; y++)
        if (mark_get(term, y) & LATTR_OUTPUT) {
            end = y - 1;
            break;
        }
    while (end > b && mark_line_blank(term, end))
        end--;
    if (end < b)
        end = b;
    mark_select(term, b, im_col(term, b), end);
    return 1;
}
#endif

static void paste_from_clip_local(void *vterm)
{
    Terminal *term = (Terminal *)vterm;
    term_do_paste(term, term->last_selected_text, term->last_selected_len);
}

void term_request_copy(Terminal *term, const int *clipboards, int n_clipboards)
{
    int i;
    for (i = 0; i < n_clipboards; i++) {
        assert(clipboards[i] != CLIP_LOCAL);
        if (clipboards[i] != CLIP_NULL) {
            win_clip_write(term->win, clipboards[i],
                           term->last_selected_text, term->last_selected_attr,
                           term->last_selected_tc, term->last_selected_len,
                           false);
        }
    }
}

void term_request_paste(Terminal *term, int clipboard)
{
#ifdef MOD_FAR2L
    /* KiTTY: every paste requested here (menu, mouse, Shift+Ins,
     * Ctrl+Shift+V) opens far2l's clipboard read gate - before the
     * paste-events return below, which is a paste gesture too. */
    term_far2l_paste_gesture(term);
#endif
#ifdef MOD_PERSO
    /*
     * KiTTY: with paste-events mode armed, Paste does not paste. The
     * application is told what is on the clipboard and reads what it wants
     * itself. Decided HERE rather than in term_do_paste(): a clipboard holding
     * only an image never reaches term_do_paste at all, and an image is the
     * case the mode exists for. Falls through to an ordinary paste when the
     * event cannot be sent (reads set to Deny).
     */
    if (clipboard == CLIP_SYSTEM && term_osc5522_paste_events(term) &&
        osc5522_paste_event(term))
        return;
#endif
    switch (clipboard) {
      case CLIP_NULL:
        /* Do nothing: CLIP_NULL never has data in it. */
        break;
      case CLIP_LOCAL:
        queue_toplevel_callback(paste_from_clip_local, term);
        break;
      default:
        win_clip_request_paste(term->win, clipboard);
        break;
    }
}

/*
 * The wordness array is mainly for deciding the disposition of the
 * US-ASCII characters.
 */
static int wordtype(Terminal *term, int uc)
{
    struct ucsword {
        int start, end, ctype;
    };
    static const struct ucsword ucs_words[] = {
        {128, 160, 0},
        {161, 191, 1},
        {215, 215, 1},
        {247, 247, 1},
        {0x037e, 0x037e, 1},           /* Greek question mark */
        {0x0387, 0x0387, 1},           /* Greek ano teleia */
        {0x055a, 0x055f, 1},           /* Armenian punctuation */
        {0x0589, 0x0589, 1},           /* Armenian full stop */
        {0x0700, 0x070d, 1},           /* Syriac punctuation */
        {0x104a, 0x104f, 1},           /* Myanmar punctuation */
        {0x10fb, 0x10fb, 1},           /* Georgian punctuation */
        {0x1361, 0x1368, 1},           /* Ethiopic punctuation */
        {0x166d, 0x166e, 1},           /* Canadian Syl. punctuation */
        {0x17d4, 0x17dc, 1},           /* Khmer punctuation */
        {0x1800, 0x180a, 1},           /* Mongolian punctuation */
        {0x2000, 0x200a, 0},           /* Various spaces */
        {0x2070, 0x207f, 2},           /* superscript */
        {0x2080, 0x208f, 2},           /* subscript */
        {0x200b, 0x27ff, 1},           /* punctuation and symbols */
        {0x3000, 0x3000, 0},           /* ideographic space */
        {0x3001, 0x3020, 1},           /* ideographic punctuation */
        {0x303f, 0x309f, 3},           /* Hiragana */
        {0x30a0, 0x30ff, 3},           /* Katakana */
        {0x3300, 0x9fff, 3},           /* CJK Ideographs */
        {0xac00, 0xd7a3, 3},           /* Hangul Syllables */
        {0xf900, 0xfaff, 3},           /* CJK Ideographs */
        {0xfe30, 0xfe6b, 1},           /* punctuation forms */
        {0xff00, 0xff0f, 1},           /* half/fullwidth ASCII */
        {0xff1a, 0xff20, 1},           /* half/fullwidth ASCII */
        {0xff3b, 0xff40, 1},           /* half/fullwidth ASCII */
        {0xff5b, 0xff64, 1},           /* half/fullwidth ASCII */
        {0xfff0, 0xffff, 0},           /* half/fullwidth ASCII */
        {0, 0, 0}
    };
    const struct ucsword *wptr;

    switch (uc & CSET_MASK) {
      case CSET_LINEDRW:
        uc = term->ucsdata->unitab_xterm[uc & 0xFF];
        break;
      case CSET_ASCII:
        uc = term->ucsdata->unitab_line[uc & 0xFF];
        break;
      case CSET_SCOACS:
        uc = term->ucsdata->unitab_scoacs[uc&0xFF];
        break;
    }
    switch (uc & CSET_MASK) {
      case CSET_ACP:
        uc = term->ucsdata->unitab_font[uc & 0xFF];
        break;
      case CSET_OEMCP:
        uc = term->ucsdata->unitab_oemcp[uc & 0xFF];
        break;
    }

    /* For DBCS fonts I can't do anything useful. Even this will sometimes
     * fail as there's such a thing as a double width space. :-(
     */
    if (term->ucsdata->dbcs_screenfont &&
        term->ucsdata->font_codepage == term->ucsdata->line_codepage)
        return (uc != ' ');

    if (uc < 0x80)
        return term->wordness[uc];

    for (wptr = ucs_words; wptr->start; wptr++) {
        if (uc >= wptr->start && uc <= wptr->end)
            return wptr->ctype;
    }

    return 2;
}

static int line_cols(Terminal *term, termline *ldata)
{
    int cols = term->cols;
    if (ldata->trusted) {
        cols -= TRUST_SIGIL_WIDTH;
    }
    if (ldata->lattr & LATTR_WRAPPED2)
        cols--;
    if (cols < 0)
        cols = 0;
    return cols;
}

/*
 * Spread the selection outwards according to the selection mode.
 */
static pos sel_spread_half(Terminal *term, pos p, int dir)
{
    termline *ldata;
    short wvalue;
    int topy = -sblines(term);

    ldata = lineptr(p.y);

    switch (term->selmode) {
      case SM_CHAR:
        /*
         * In this mode, every character is a separate unit, except
         * for runs of spaces at the end of a non-wrapping line.
         */
        if (!(ldata->lattr & LATTR_WRAPPED)) {
            termchar *q = ldata->chars + line_cols(term, ldata);
            while (q > ldata->chars &&
                   IS_SPACE_CHR(q[-1].chr) && !q[-1].cc_next)
                q--;
            if (q == ldata->chars + term->cols)
                q--;
            if (p.x >= q - ldata->chars)
                p.x = (dir == -1 ? q - ldata->chars : term->cols - 1);
        }
        break;
      case SM_WORD:
        /*
         * In this mode, the units are maximal runs of characters
         * whose `wordness' has the same value.
         */
        wvalue = wordtype(term, UCSGET(ldata->chars, p.x));
        if (dir == +1) {
            while (1) {
                int maxcols = line_cols(term, ldata);
                if (p.x < maxcols-1) {
                    if (wordtype(term, UCSGET(ldata->chars, p.x+1)) == wvalue)
                        p.x++;
                    else
                        break;
                } else {
                    if (p.y+1 < term->rows &&
                        (ldata->lattr & LATTR_WRAPPED)) {
                        termline *ldata2;
                        ldata2 = lineptr(p.y+1);
                        if (wordtype(term, UCSGET(ldata2->chars, 0))
                            == wvalue) {
                            p.x = 0;
                            p.y++;
                            unlineptr(ldata);
                            ldata = ldata2;
                        } else {
                            unlineptr(ldata2);
                            break;
                        }
                    } else
                        break;
                }
            }
        } else {
            while (1) {
                if (p.x > 0) {
                    if (wordtype(term, UCSGET(ldata->chars, p.x-1)) == wvalue)
                        p.x--;
                    else
                        break;
                } else {
                    termline *ldata2;
                    int maxcols;
                    if (p.y <= topy)
                        break;
                    ldata2 = lineptr(p.y-1);
                    maxcols = line_cols(term, ldata2);
                    if (ldata2->lattr & LATTR_WRAPPED) {
                        if (wordtype(term, UCSGET(ldata2->chars, maxcols-1))
                            == wvalue) {
                            p.x = maxcols-1;
                            p.y--;
                            unlineptr(ldata);
                            ldata = ldata2;
                        } else {
                            unlineptr(ldata2);
                            break;
                        }
                    } else
                        break;
                }
            }
        }
        break;
      case SM_LINE:
        /*
         * In this mode, every line is a unit.
         */
        p.x = (dir == -1 ? 0 : term->cols - 1);
        break;
    }

    unlineptr(ldata);
    return p;
}

static void sel_spread(Terminal *term)
{
    if (term->seltype == LEXICOGRAPHIC) {
        term->selstart = sel_spread_half(term, term->selstart, -1);
        decpos(term->selend);
        term->selend = sel_spread_half(term, term->selend, +1);
        incpos(term->selend);
    }
}

static void term_paste_callback(void *vterm)
{
    Terminal *term = (Terminal *)vterm;

    if (term->paste_len == 0)
        return;

    while (term->paste_pos < term->paste_len) {
        size_t n = 0;
        while (n + term->paste_pos < term->paste_len) {
            if (term->paste_buffer[term->paste_pos + n++] == '\015')
                break;
        }
        if (term->ldisc) {
            strbuf *buf = term_input_data_from_unicode(
                term, term->paste_buffer + term->paste_pos, n);
            term_keyinput_internal(term, buf->s, buf->len, false);
            strbuf_free(buf);
        }
        term->paste_pos += n;

        if (term->paste_pos < term->paste_len) {
            queue_toplevel_callback(term_paste_callback, term);
            return;
        }
    }
    term_bracketed_paste_stop(term);
    sfree(term->paste_buffer);
    term->paste_buffer = NULL;
    term->paste_len = 0;
}

/*
 * Specialist string compare function. Returns true if the buffer of
 * alen wide characters starting at a has as a prefix the buffer of
 * blen characters starting at b.
 */
static bool wstartswith(const wchar_t *a, size_t alen,
                        const wchar_t *b, size_t blen)
{
    return alen >= blen && !wcsncmp(a, b, blen);
}

void term_do_paste(Terminal *term, const wchar_t *data, size_t len)
{
    const wchar_t *p;
    bool paste_controls = conf_get_bool(term->conf, CONF_paste_controls);

    /*
     * Pasting data into the terminal counts as a keyboard event (for
     * purposes of the 'Reset scrollback on keypress' config option),
     * unless the paste is zero-length.
     */
    if (len == 0)
        return;
    term_seen_key_event(term);
#ifdef MOD_FAR2L
    term_far2l_paste_gesture(term);    /* KiTTY: a paste sent to the host */
#endif

    if (term->paste_buffer)
        sfree(term->paste_buffer);
    term->paste_pos = term->paste_len = 0;
    term->paste_buffer = snewn(len + 12, wchar_t);

    if (term->bracketed_paste && !term->no_bracketed_paste)
        term_bracketed_paste_start(term);

    p = data;
    while (p < data + len) {
        wchar_t wc = *p++;

        if (wc == sel_nl[0] &&
            wstartswith(p-1, data+len-(p-1), sel_nl, sel_nl_sz)) {
            /*
             * This is the (platform-dependent) sequence that the host
             * OS uses to represent newlines in clipboard data.
             * Normalise it to a press of CR.
             */
            p += sel_nl_sz - 1;
            wc = '\015';
        }

        if ((wc & ~(wint_t)0x9F) == 0) {
            /*
             * This is a control code, either in the range 0x00-0x1F
             * or 0x80-0x9F. We reject all of these in pastecontrols
             * mode, except for a small set of permitted ones.
             */
            if (!paste_controls) {
                /* In line with xterm 292, accepted control chars are:
                 * CR, LF, tab, backspace. (And DEL, i.e. 0x7F, but
                 * that's permitted by virtue of not matching the bit
                 * mask that got us into this if statement, so we
                 * don't have to permit it here. */
                static const unsigned mask =
                    (1<<13) | (1<<10) | (1<<9) | (1<<8);

                if (wc > 15 || !((mask >> wc) & 1))
                    continue;
            }

            if (wc == '\033' && term->bracketed_paste &&
                wstartswith(p-1, data+len-(p-1), L"\033[201~", 6)) {
                /*
                 * Also, in bracketed-paste mode, reject the ESC
                 * character that begins the end-of-paste sequence.
                 */
                continue;
            }
        }

        term->paste_buffer[term->paste_len++] = wc;
    }

    /* Assume a small paste will be OK in one go. */
    if (term->paste_len < 256) {
        if (term->ldisc) {
            strbuf *buf = term_input_data_from_unicode(
                term, term->paste_buffer, term->paste_len);
            assert(buf->len <= INT_MAX); /* because paste_len was also small */
            term_keyinput_internal(term, buf->s, buf->len, false);
            strbuf_free(buf);
        }
        if (term->paste_buffer)
            sfree(term->paste_buffer);
        term_bracketed_paste_stop(term);
        term->paste_buffer = NULL;
        term->paste_pos = term->paste_len = 0;
    }

    queue_toplevel_callback(term_paste_callback, term);
}

void term_mouse(Terminal *term, Mouse_Button braw, Mouse_Button bcooked,
                Mouse_Action a, int x, int y, bool shift, bool ctrl, bool alt)
{
    pos selpoint;
    termline *ldata;
    bool raw_mouse = (term->xterm_mouse &&
                      !term->no_mouse_rep &&
                      !(term->mouse_override && shift));
    int default_seltype;

    // Don't do anything if mouse movement events weren't requested;
    // Note: return early to avoid doing all of this code on every mouse move
    // event only to throw it away.
    if (a == MA_MOVE && (!raw_mouse || term->xterm_mouse < 3)) {
        return;
    }

    if (y < 0) {
        y = 0;
        if (a == MA_DRAG && !raw_mouse)
            term_scroll(term, 0, -1);
    }
    if (y >= term->rows) {
        y = term->rows - 1;
        if (a == MA_DRAG && !raw_mouse)
            term_scroll(term, 0, +1);
    }
    if (x < 0) {
        if (y > 0 && !raw_mouse && term->seltype != RECTANGULAR) {
            /*
             * When we're using the mouse for normal raster-based
             * selection, dragging off the left edge of a terminal row
             * is treated the same as the right-hand end of the
             * previous row, in that it's considered to identify a
             * point _before_ the first character on row y.
             *
             * But if the mouse action is going to be used for
             * anything else - rectangular selection, or xterm mouse
             * tracking - then we disable this special treatment.
             */
            x = term->cols - 1;
            y--;
        } else
            x = 0;
    }
    if (x >= term->cols)
        x = term->cols - 1;

    selpoint.y = y + term->disptop;
    ldata = lineptr(selpoint.y);

    if ((ldata->lattr & LATTR_MODE) != LATTR_NORM)
        x /= 2;

    /*
     * Transform x through the bidi algorithm to find the _logical_
     * click point from the physical one.
     */
    if (term_bidi_line(term, ldata, y) != NULL) {
        x = term->post_bidi_cache[y].backward[x];
    }

    selpoint.x = x;
    unlineptr(ldata);

    /*
     * If we're in the middle of a selection operation, we ignore raw
     * mouse mode until it's done (we must have been not in raw mouse
     * mode when it started).
     * This makes use of Shift for selection reliable, and avoids the
     * host seeing mouse releases for which they never saw corresponding
     * presses.
     */
    if (raw_mouse &&
        (term->selstate != ABOUT_TO) && (term->selstate != DRAGGING)) {
        int encstate = 0, r, c;
        bool wheel;
        char *response = NULL;

        if (term->ldisc) {

            switch (braw) {
              case MBT_LEFT:
                encstate = 0x00;               /* left button down */
                wheel = false;
                break;
              case MBT_MIDDLE:
                encstate = 0x01;
                wheel = false;
                break;
              case MBT_RIGHT:
                encstate = 0x02;
                wheel = false;
                break;
              case MBT_WHEEL_UP:
                encstate = 0x40;
                wheel = true;
                break;
              case MBT_WHEEL_DOWN:
                encstate = 0x41;
                wheel = true;
                break;
              case MBT_WHEEL_LEFT:
                encstate = 0x42;
                wheel = true;
                break;
              case MBT_WHEEL_RIGHT:
                encstate = 0x43;
                wheel = true;
                break;
              case MBT_NOTHING:
                assert( a == MA_MOVE );
                encstate = 0x03; // release; no buttons pressed
                wheel = false;
                break;
              default:
                return;
            }
            if (wheel) {
                /* For mouse wheel buttons, we only ever expect to see
                 * MA_CLICK actions, and we don't try to keep track of
                 * the buttons being 'pressed' (since without matching
                 * click/release pairs that's pointless). */
                if (a != MA_CLICK)
                    return;
            } else switch (a) {
              case MA_DRAG:
                if (term->xterm_mouse == 1)
                    return;
                encstate += 0x20; // motion indicator
                break;
              case MA_MOVE:    // mouse move without buttons
                assert( braw == MBT_NOTHING && bcooked == MBT_NOTHING  );
                if (term->xterm_mouse < 3)
                    return;

                if (selpoint.x == term->raw_mouse_reported_x &&
                    selpoint.y == term->raw_mouse_reported_y)
                    return;

                term->raw_mouse_reported_x = x;
                term->raw_mouse_reported_y = y;

                encstate += 0x20; // motion indicator
                break;
              case MA_RELEASE:
                /* If multiple extensions are enabled, the xterm 1006 is used, so it's okay to check for only that */
                if (!term->xterm_extended_mouse)
                    encstate = 0x03;
                term->mouse_is_down = 0;
                break;
              case MA_CLICK:
                if (term->mouse_is_down == braw)
                    return;
                term->mouse_is_down = braw;
                break;
              default:
                return;
            }
            if (shift)
                encstate += 0x04;
            if (ctrl)
                encstate += 0x10;
            r = y + 1;
            c = x + 1;

            /* Check the extensions in decreasing order of preference. Encoding the release event above assumes that 1006 comes first. */
            if (term->xterm_extended_mouse) {
                response = dupprintf("\033[<%d;%d;%d%c", encstate, c, r,
                                     a == MA_RELEASE ? 'm' : 'M');
            } else if (term->urxvt_extended_mouse) {
                response = dupprintf("\033[%d;%d;%dM", encstate + 32, c, r);
            } else if (c <= 223 && r <= 223) {
                response = dupprintf("\033[M%c%c%c", encstate + 32,
                                     c + 32, r + 32);
            }
            if (response) {
                ldisc_send(term->ldisc, response, strlen(response), false);
                sfree(response);
            }
        }
        return;
    }

    /*
     * Set the selection type (rectangular or normal) at the start
     * of a selection attempt, from the state of Alt.
     */
    if (!alt ^ !term->rect_select)
        default_seltype = RECTANGULAR;
    else
        default_seltype = LEXICOGRAPHIC;

    if (term->selstate == NO_SELECTION) {
        term->seltype = default_seltype;
    }

    if (bcooked == MBT_SELECT && a == MA_CLICK) {
        deselect(term);
        term->selstate = ABOUT_TO;
        term->seltype = default_seltype;
        term->selanchor = selpoint;
        term->selmode = SM_CHAR;
    } else if (bcooked == MBT_SELECT && (a == MA_2CLK || a == MA_3CLK)) {
        deselect(term);
        term->selmode = (a == MA_2CLK ? SM_WORD : SM_LINE);
        term->selstate = DRAGGING;
        term->selstart = term->selanchor = selpoint;
        term->selend = term->selstart;
        incpos(term->selend);
        sel_spread(term);
    } else if ((bcooked == MBT_SELECT && a == MA_DRAG) ||
               (bcooked == MBT_EXTEND && a != MA_RELEASE)) {
        if (a == MA_DRAG &&
            (term->selstate == NO_SELECTION || term->selstate == SELECTED)) {
            /*
             * This can happen if a front end has passed us a MA_DRAG
             * without a prior MA_CLICK. OS X GTK does so, for
             * example, if the initial button press was eaten by the
             * WM when it activated the window in the first place. The
             * nicest thing to do in this situation is to ignore
             * further drags, and wait for the user to click in the
             * window again properly if they want to select.
             */
            return;
        }
        if (term->selstate == ABOUT_TO && poseq(term->selanchor, selpoint))
            return;
        if (bcooked == MBT_EXTEND && a != MA_DRAG &&
            term->selstate == SELECTED) {
            if (term->seltype == LEXICOGRAPHIC) {
                /*
                 * For normal selection, we extend by moving
                 * whichever end of the current selection is closer
                 * to the mouse.
                 */
                if (posdiff(selpoint, term->selstart) <
                    posdiff(term->selend, term->selstart) / 2) {
                    term->selanchor = term->selend;
                    decpos(term->selanchor);
                } else {
                    term->selanchor = term->selstart;
                }
            } else {
                /*
                 * For rectangular selection, we have a choice of
                 * _four_ places to put selanchor and selpoint: the
                 * four corners of the selection.
                 */
                if (2*selpoint.x < term->selstart.x + term->selend.x)
                    term->selanchor.x = term->selend.x-1;
                else
                    term->selanchor.x = term->selstart.x;

                if (2*selpoint.y < term->selstart.y + term->selend.y)
                    term->selanchor.y = term->selend.y;
                else
                    term->selanchor.y = term->selstart.y;
            }
            term->selstate = DRAGGING;
        }
        if (term->selstate != ABOUT_TO && term->selstate != DRAGGING)
            term->selanchor = selpoint;
        term->selstate = DRAGGING;
        if (term->seltype == LEXICOGRAPHIC) {
            /*
             * For normal selection, we set (selstart,selend) to
             * (selpoint,selanchor) in some order.
             */
            if (poslt(selpoint, term->selanchor)) {
                term->selstart = selpoint;
                term->selend = term->selanchor;
                incpos(term->selend);
            } else {
                term->selstart = term->selanchor;
                term->selend = selpoint;
                incpos(term->selend);
            }
        } else {
            /*
             * For rectangular selection, we may need to
             * interchange x and y coordinates (if the user has
             * dragged in the -x and +y directions, or vice versa).
             */
            term->selstart.x = min(term->selanchor.x, selpoint.x);
            term->selend.x = 1+max(term->selanchor.x, selpoint.x);
            term->selstart.y = min(term->selanchor.y, selpoint.y);
            term->selend.y =   max(term->selanchor.y, selpoint.y);
        }
        sel_spread(term);
    } else if ((bcooked == MBT_SELECT || bcooked == MBT_EXTEND) &&
               a == MA_RELEASE) {
        if (term->selstate == DRAGGING) {
            /*
             * We've completed a selection. We now transfer the
             * data to the clipboard.
             */
            clipme(term, term->selstart, term->selend,
                   (term->seltype == RECTANGULAR), false,
                   term->mouse_select_clipboards,
                   term->n_mouse_select_clipboards);
            term->selstate = SELECTED;
        } else
            term->selstate = NO_SELECTION;
    } else if (bcooked == MBT_PASTE
               && (a == MA_CLICK
#if MULTICLICK_ONLY_EVENT
                   || a == MA_2CLK || a == MA_3CLK
#endif
                   )) {
        term_request_paste(term, term->mouse_paste_clipboard);
    }

    /*
     * Since terminal output is suppressed during drag-selects, we
     * should make sure to write any pending output if one has just
     * finished.
     */
    term_out(term, false);
    term_schedule_update(term);
}

void term_cancel_selection_drag(Terminal *term)
{
    /*
     * In unusual circumstances, a mouse drag might be interrupted by
     * something that steals the rest of the mouse gesture. An example
     * is the GTK popup menu appearing. In that situation, we'll never
     * receive the MA_RELEASE that finishes the DRAGGING state, which
     * means terminal output could be suppressed indefinitely. Call
     * this function from the front end in such situations to restore
     * sensibleness.
     */
    if (term->selstate == DRAGGING)
        term->selstate = NO_SELECTION;
    term_out(term, false);
    term_schedule_update(term);
}

static int shift_bitmap(bool shift, bool ctrl, bool alt, bool *consumed_alt)
{
    int bitmap = (shift ? 1 : 0) + (alt ? 2 : 0) + (ctrl ? 4 : 0);
    if (bitmap)
        bitmap++;
    if (alt && consumed_alt)
        *consumed_alt = true;
    return bitmap;
}

int format_arrow_key(char *buf, Terminal *term, int xkey,
                     bool shift, bool ctrl, bool alt, bool *consumed_alt)
{
    char *p = buf;

    if (term->vt52_mode)
        p += sprintf(p, "\x1B%c", xkey);
    else {
        bool app_flg = (term->app_cursor_keys && !term->no_applic_c);
#if 0
        /*
         * RDB: VT100 & VT102 manuals both state the app cursor
         * keys only work if the app keypad is on.
         *
         * SGT: That may well be true, but xterm disagrees and so
         * does at least one application, so I've #if'ed this out
         * and the behaviour is back to PuTTY's original: app
         * cursor and app keypad are independently switchable
         * modes. If anyone complains about _this_ I'll have to
         * put in a configurable option.
         */
        if (!term->app_keypad_keys)
            app_flg = 0;
#endif

        int bitmap = 0;

        /* Adjustment based on Shift, Ctrl and/or Alt */
        switch (term->sharrow_type) {
          case SHARROW_APPLICATION:
            if (ctrl)
                app_flg = !app_flg;
            break;
          case SHARROW_BITMAP:
            bitmap = shift_bitmap(shift, ctrl, alt, consumed_alt);
            break;
        }

        /*
         * KiTTY: a modifier bitmap takes precedence over application-cursor
         * mode. xterm emits the CSI "1;mod" form for modified cursor keys
         * regardless of DECCKM; the ESC O / ESC [ (app vs normal) distinction
         * only applies to *unmodified* cursor keys. Checking app_flg first
         * (upstream PuTTY's order) silently dropped the modifier inside apps
         * that enable application-cursor mode via smkx (e.g. mc/mcedit), so
         * Ctrl+Left/Right stopped jumping words. Old KiTTY (0.76, MOD_KEYMAPPING)
         * checked the modifier first; this restores that. See hknet/KiTTY#16.
         */
        if (bitmap)
            p += sprintf(p, "\x1B[1;%d%c", bitmap, xkey);
        else if (app_flg)
            p += sprintf(p, "\x1BO%c", xkey);
        else
            p += sprintf(p, "\x1B[%c", xkey);
    }

    return p - buf;
}

int format_function_key(char *buf, Terminal *term, int key_number,
                        bool shift, bool ctrl, bool alt, bool *consumed_alt)
{
    char *p = buf;

    static const int key_number_to_tilde_code[] = {
        -1,                 /* no such key as F0 */
        11, 12, 13, 14, 15, /*gap*/ 17, 18, 19, 20, 21, /*gap*/
        23, 24, 25, 26, /*gap*/ 28, 29, /*gap*/ 31, 32, 33, 34,
    };

    assert(key_number > 0);
    assert(key_number < lenof(key_number_to_tilde_code));

    int index = key_number;
    if (term->funky_type != FUNKY_XTERM_216 && term->funky_type != FUNKY_SCO) {
        if (shift && index <= 10) {
            shift = false;
            index += 10;
        }
    }

    int code = key_number_to_tilde_code[index];

    if (term->funky_type == FUNKY_SCO) {
        /* SCO function keys */
        static const char sco_codes[] =
            "MNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz@[\\]^_`{";
        index = (key_number >= 1 && key_number <= 12) ? key_number - 1 : 0;
        if (shift) index += 12;
        if (ctrl) index += 24;
        p += sprintf(p, "\x1B[%c", sco_codes[index]);
    } else if ((term->vt52_mode || term->funky_type == FUNKY_VT100P) &&
               code >= 11 && code <= 24) {
        int offt = 0;
        if (code > 15)
            offt++;
        if (code > 21)
            offt++;
        if (term->vt52_mode)
            p += sprintf(p, "\x1B%c", code + 'P' - 11 - offt);
        else
            p += sprintf(p, "\x1BO%c", code + 'P' - 11 - offt);
    } else if (term->funky_type == FUNKY_LINUX && code >= 11 && code <= 15) {
        p += sprintf(p, "\x1B[[%c", code + 'A' - 11);
    } else if ((term->funky_type == FUNKY_XTERM ||
                term->funky_type == FUNKY_XTERM_216) &&
               code >= 11 && code <= 14) {
        if (term->vt52_mode)
            p += sprintf(p, "\x1B%c", code + 'P' - 11);
        else {
            int bitmap = 0;
            if (term->funky_type == FUNKY_XTERM_216)
                bitmap = shift_bitmap(shift, ctrl, alt, consumed_alt);
            if (bitmap)
                p += sprintf(p, "\x1B[1;%d%c", bitmap, code + 'P' - 11);
            else
                p += sprintf(p, "\x1BO%c", code + 'P' - 11);
        }
    } else {
        int bitmap = 0;
        if (term->funky_type == FUNKY_XTERM_216)
            bitmap = shift_bitmap(shift, ctrl, alt, consumed_alt);
        if (bitmap)
            p += sprintf(p, "\x1B[%d;%d~", code, bitmap);
        else
            p += sprintf(p, "\x1B[%d~", code);
    }

    return p - buf;
}

int format_small_keypad_key(char *buf, Terminal *term, SmallKeypadKey key,
                            bool shift, bool ctrl, bool alt,
                            bool *consumed_alt)
{
    char *p = buf;

    int code;
    switch (key) {
      case SKK_HOME: code = 1; break;
      case SKK_INSERT: code = 2; break;
      case SKK_DELETE: code = 3; break;
      case SKK_END: code = 4; break;
      case SKK_PGUP: code = 5; break;
      case SKK_PGDN: code = 6; break;
      default: unreachable("bad small keypad key enum value");
    }

    /* Reorder edit keys to physical order */
    if (term->funky_type == FUNKY_VT400 && code <= 6)
        code = "\0\2\1\4\5\3\6"[code];

    if (term->vt52_mode && code > 0 && code <= 6) {
        p += sprintf(p, "\x1B%c", " HLMEIG"[code]);
    } else if (term->funky_type == FUNKY_SCO) {
        static const char codes[] = "HL.FIG";
        if (code == 3) {
            *p++ = '\x7F';
        } else {
            p += sprintf(p, "\x1B[%c", codes[code-1]);
        }
    } else if ((code == 1 || code == 4) &&
               term->rxvt_homeend != HOMEEND_STANDARD) {
        /* KiTTY: classic KiTTY's Home and End codes (HOMEEND_*) */
        static const char *const he[][2] = {
            [HOMEEND_RXVT]    = { "\x1B[H",  "\x1BOw"  },
            [HOMEEND_URXVT]   = { "\x1B[7~", "\x1B[8~" },
            [HOMEEND_XTERM]   = { "\x1BOH",  "\x1BOF"  },
            [HOMEEND_FREEBSD] = { "\x1B[H",  "\x1B[F"  },
        };
        int t = term->rxvt_homeend;
        if (t < HOMEEND_RXVT || t > HOMEEND_FREEBSD)
            t = HOMEEND_RXVT;
        p += sprintf(p, "%s", he[t][code == 1 ? 0 : 1]);
    } else {
        if (term->vt52_mode) {
	    p += sprintf(p, "\x1B[%d~", code);
        } else {
            int bitmap = 0;
            if (term->funky_type == FUNKY_XTERM_216)
                bitmap = shift_bitmap(shift, ctrl, alt, consumed_alt);
            if (bitmap)
                p += sprintf(p, "\x1B[%d;%d~", code, bitmap);
            else
                p += sprintf(p, "\x1B[%d~", code);
        }
    }

    return p - buf;
}

int format_numeric_keypad_key(char *buf, Terminal *term, char key,
                              bool shift, bool ctrl)
{
    char *p = buf;
    bool app_keypad = (term->app_keypad_keys && !term->no_applic_k);

    if (term->nethack_keypad && (key >= '1' && key <= '9')) {
        static const char nh_base[] = "bjnh.lyku";
        char c = nh_base[key - '1'];
        if (ctrl && c != '.')
            c &= 0x1F;
        else if (shift && c != '.')
            c += 'A'-'a';
        *p++ = c;
    } else {
        int xkey = 0;

        if (term->funky_type == FUNKY_VT400 ||
            (term->funky_type <= FUNKY_LINUX && app_keypad)) {
            switch (key) {
              case 'G': xkey = 'P'; break;
              case '/': xkey = 'Q'; break;
              case '*': xkey = 'R'; break;
              case '-': xkey = 'S'; break;
            }
        }

        if (app_keypad) {
            switch (key) {
              case '0': xkey = 'p'; break;
              case '1': xkey = 'q'; break;
              case '2': xkey = 'r'; break;
              case '3': xkey = 's'; break;
              case '4': xkey = 't'; break;
              case '5': xkey = 'u'; break;
              case '6': xkey = 'v'; break;
              case '7': xkey = 'w'; break;
              case '8': xkey = 'x'; break;
              case '9': xkey = 'y'; break;
              case '.': xkey = 'n'; break;
              case '\r': xkey = 'M'; break;

              case '+':
                /*
                 * Keypad + is tricky. It covers a space that would
                 * be taken up on the VT100 by _two_ keys; so we
                 * let Shift select between the two. Worse still,
                 * in xterm function key mode we change which two...
                 */
                if (term->funky_type == FUNKY_XTERM)
                    xkey = shift ? 'l' : 'k';
                else
                    xkey = shift ? 'm' : 'l';
                break;

              case '/':
                if (term->funky_type == FUNKY_XTERM)
                    xkey = 'o';
                break;
              case '*':
                if (term->funky_type == FUNKY_XTERM)
                    xkey = 'j';
                break;
              case '-':
                if (term->funky_type == FUNKY_XTERM)
                    xkey = 'm';
                break;
            }
        }

        if (xkey) {
            if (term->vt52_mode) {
                if (xkey >= 'P' && xkey <= 'S')
                    p += sprintf(p, "\x1B%c", xkey);
                else
                    p += sprintf(p, "\x1B?%c", xkey);
            } else
                p += sprintf(p, "\x1BO%c", xkey);
        }
    }

    return p - buf;
}

void term_keyinputw(Terminal *term, const wchar_t *widebuf, int len)
{
    strbuf *buf = term_input_data_from_unicode(term, widebuf, len);
    if (buf->len)
        term_keyinput_internal(term, buf->s, buf->len, true);
    strbuf_free(buf);
}

void term_keyinput(Terminal *term, int codepage, const void *str, int len)
{
    if (codepage < 0 || codepage == term->ucsdata->line_codepage) {
        /*
         * This text needs no translation, either because it's already
         * in the right character set, or because we got the special
         * codepage value -1 from our caller which means 'this data
         * should be charset-agnostic, just send it raw' (for really
         * simple things like control characters).
         */
        term_keyinput_internal(term, str, len, true);
    } else {
        strbuf *buf = term_input_data_from_charset(term, codepage, str, len);
        if (buf->len)
            term_keyinput_internal(term, buf->s, buf->len, true);
        strbuf_free(buf);
    }
}

void term_nopaste(Terminal *term)
{
    if (term->paste_len == 0)
        return;
    sfree(term->paste_buffer);
    term_bracketed_paste_stop(term);
    term->paste_buffer = NULL;
    term->paste_len = 0;
}

static void deselect(Terminal *term)
{
    term->selstate = NO_SELECTION;
    term->selstart.x = term->selstart.y = term->selend.x = term->selend.y = 0;
}

void term_lost_clipboard_ownership(Terminal *term, int clipboard)
{
    if (!(term->n_mouse_select_clipboards > 1 &&
          clipboard == term->mouse_select_clipboards[1]))
        return;

    deselect(term);
    term_update(term);

    /*
     * Since terminal output is suppressed during drag-selects, we
     * should make sure to write any pending output if one has just
     * finished.
     */
    term_out(term, false);
}

static void term_added_data(Terminal *term, bool called_from_term_data)
{
    if (!term->in_term_out) {
        KP_T0;
        term->in_term_out = true;
        term_out(term, called_from_term_data);
        term->in_term_out = false;
        KP_T1(KP_TERMOUT);
    }
}

size_t term_data(Terminal *term, const void *data, size_t len)
{
#ifdef MOD_PERSO
    /* KiTTY: output may change the screen; rows a shrink kept below the
     * cursor would then come back stale */
    if (len > 0)
        kitty_below_drop(term);
#endif
    bufchain_add(&term->inbuf, data, len);
    term_added_data(term, true);
    return bufchain_size(&term->inbuf);
}

void term_provide_logctx(Terminal *term, LogContext *logctx)
{
    term->logctx = logctx;
}

void term_set_focus(Terminal *term, bool has_focus)
{
    bool changed = (term->has_focus != has_focus);
    term->has_focus = has_focus;
    term_schedule_cblink(term);
#ifdef MOD_PERSO
    /* KiTTY: a live clipboard permission stops applying the moment focus leaves,
     * and starts applying again when it comes back. Losing focus is precisely
     * when the user CAN see the window - they are looking at something in front
     * of it - so that is when the title has to say "(paused)". A permission that
     * silently stopped working would be worse than one that never existed,
     * because they would have no idea why the editor stopped seeing pastes. */
    if (changed && term->osc52_read_decision > 0)
        kitty_osc52_state_changed(term);
    /* KiTTY: DECSET 1004 focus reports. Straight to the host through the reply
     * seam, not ldisc: with local line editing on, ldisc would append them to
     * the line the user is typing. */
    if (changed && term->focus_reports &&
        !conf_get_bool(term->conf, CONF_no_focus_rep))
        kitty_term_send_reply(term, has_focus ? "\033[I" : "\033[O", 3);
#endif
}

/*
 * Provide "auto" settings for remote tty modes, suitable for an
 * application with a terminal window.
 */
char *term_get_ttymode(Terminal *term, const char *mode)
{
    const char *val = NULL;
    if (strcmp(mode, "ERASE") == 0) {
        val = term->bksp_is_delete ? "^?" : "^H";
    } else if (strcmp(mode, "IUTF8") == 0) {
        val = (term->ucsdata->line_codepage == CP_UTF8) ? "yes" : "no";
    }
    /* FIXME: perhaps we should set ONLCR based on lfhascr as well? */
    /* FIXME: or ECHO and friends based on local echo state? */
    return dupstr(val);
}

struct term_userpass_state {
    prompts_t *prompts;
    size_t curr_prompt;
    enum TermUserpassPromptState {
        TUS_INITIAL,         /* haven't even printed the prompt yet */
        TUS_ACTIVE,          /* prompt is currently receiving user input */
        TUS_ABORTED,         /* user pressed ^C or ^D to cancel prompt */
    } prompt_state;
    Terminal *term;
    TermLineEditor *le;
    TermLineEditorCallbackReceiver le_rcv;
};

static void term_userpass_next_prompt(struct term_userpass_state *s);

/*
 * Signal that a prompts_t is done. This involves sending a
 * notification to the caller, and also turning off our own callback
 * that listens for more data arriving in the ldisc's input queue.
 */
static inline SeatPromptResult signal_prompts_t(Terminal *term, prompts_t *p,
                                                SeatPromptResult spr)
{
    assert(p->callback && "Asynchronous userpass input requires a callback");
    queue_toplevel_callback(p->callback, p->callback_ctx);
    if (term->ldisc)
        ldisc_provide_userpass_le(term->ldisc, NULL);
    p->spr = spr;
    if (p->data) {
        term_userpass_state_free(p->data);
        p->data = NULL;
    }
    return spr;
}

/* Tiny wrapper to make it easier to write lots of little strings */
static inline void term_write(Terminal *term, ptrlen data)
{
    term_data(term, data.ptr, data.len);
}

static void term_lineedit_to_terminal(
    TermLineEditorCallbackReceiver *rcv, ptrlen data)
{
    struct term_userpass_state *s = container_of(
        rcv, struct term_userpass_state, le_rcv);
    prompt_t *pr = s->prompts->prompts[s->curr_prompt];
    if (pr->echo)
        term_write(s->term, data);
}

static void term_lineedit_to_backend(
    TermLineEditorCallbackReceiver *rcv, ptrlen data)
{
    struct term_userpass_state *s = container_of(
        rcv, struct term_userpass_state, le_rcv);
    prompt_t *pr = s->prompts->prompts[s->curr_prompt];
    put_datapl(pr->result, data);
}

static void term_lineedit_newline(TermLineEditorCallbackReceiver *rcv)
{
    struct term_userpass_state *s = container_of(
        rcv, struct term_userpass_state, le_rcv);

    prompt_t *pr = s->prompts->prompts[s->curr_prompt];
    if (!pr->echo) {
        /* If echo is disabled, we won't have printed the newline in
         * term_lineedit_to_terminal, so print it now */
        term_write(s->term, PTRLEN_LITERAL("\x0D\x0A"));
    }

    ldisc_provide_userpass_le(s->term->ldisc, NULL);
    s->curr_prompt++;
    s->prompt_state = TUS_INITIAL;
    term_userpass_next_prompt(s);
}

static void term_lineedit_special(
    TermLineEditorCallbackReceiver *rcv, SessionSpecialCode code, int arg)
{
    struct term_userpass_state *s = container_of(
        rcv, struct term_userpass_state, le_rcv);
    switch (code) {
      case SS_IP:
      case SS_EOF:
        ldisc_provide_userpass_le(s->term->ldisc, NULL);
        s->prompt_state = TUS_ABORTED;
        signal_prompts_t(s->term, s->prompts, SPR_USER_ABORT);
      default:
        break;
    }
}

static const TermLineEditorCallbackReceiverVtable
term_userpass_lineedit_receiver_vt = {
    .to_terminal = term_lineedit_to_terminal,
    .to_backend = term_lineedit_to_backend,
    .special = term_lineedit_special,
    .newline = term_lineedit_newline,
};

static struct term_userpass_state *term_userpass_state_new(
    Terminal *term, prompts_t *prompts)
{
    struct term_userpass_state *s = snew(struct term_userpass_state);
    s->prompts = prompts;
    s->curr_prompt = 0;
    s->prompt_state = TUS_INITIAL;
    s->term = term;
    s->le_rcv.vt = &term_userpass_lineedit_receiver_vt;
    s->le = lineedit_new(term, LE_INTERRUPT | LE_EOF_ALWAYS | LE_ESC_ERASES,
                         &s->le_rcv);
    assert(!term->userpass_state);
    term->userpass_state = s;
    return s;
}

static void term_userpass_state_free(struct term_userpass_state *s)
{
    assert(s->term->userpass_state == s);
    s->term->userpass_state = NULL;
    lineedit_free(s->le);
    sfree(s);
}

static void term_userpass_next_prompt(struct term_userpass_state *s)
{
    if (s->prompt_state != TUS_INITIAL)
        return;
    if (s->curr_prompt < s->prompts->n_prompts) {
        prompt_t *pr = s->prompts->prompts[s->curr_prompt];
        term_write(s->term, ptrlen_from_asciz(pr->prompt));
        s->prompt_state = TUS_ACTIVE;
        ldisc_provide_userpass_le(s->term->ldisc, s->le);
    } else {
        /* This triggers the callback provided by the userpass client,
         * which will call term_userpass_state to fetch the result
         * we're storing here */
        signal_prompts_t(s->term, s->prompts, SPR_OK);
    }
}

static bool terminal_use_utf8 = true;
bool set_legacy_charset_handling(bool newvalue)
{
    terminal_use_utf8 = !newvalue;
    return true;
}

/*
 * Process some terminal data in the course of username/password
 * input.
 */
SeatPromptResult term_get_userpass_input(Terminal *term, prompts_t *p)
{
    if (!term->ldisc) {
        /* Can't handle interactive prompts without an ldisc */
        return signal_prompts_t(term, p, SPR_SW_ABORT(
            "Terminal not prepared for interactive prompts"));
    }

    if (p->spr.kind != SPRK_INCOMPLETE) {
        /* We've already finished these prompts, so return the same
         * result again */
        return p->spr;
    }

    struct term_userpass_state *s = (struct term_userpass_state *)p->data;

    if (!s) {
        /*
         * First call. Set some stuff up.
         */
        p->data = s = term_userpass_state_new(term, p);
        p->spr = SPR_INCOMPLETE;
        term->userpass_utf8_override = p->utf8 && terminal_use_utf8;
        /* We only print the `name' caption if we have to... */
        if (p->name_reqd && p->name) {
            ptrlen plname = ptrlen_from_asciz(p->name);
            term_write(term, plname);
            if (!ptrlen_endswith(plname, PTRLEN_LITERAL("\n"), NULL))
                term_write(term, PTRLEN_LITERAL("\r\n"));
        }
        /* ...but we always print any `instruction'. */
        if (p->instruction) {
            ptrlen plinst = ptrlen_from_asciz(p->instruction);
            term_write(term, plinst);
            if (!ptrlen_endswith(plinst, PTRLEN_LITERAL("\n"), NULL))
                term_write(term, PTRLEN_LITERAL("\r\n"));
        }
        /*
         * Zero all the results, in case we abort half-way through.
         */
        {
            int i;
            for (i = 0; i < (int)p->n_prompts; i++)
                prompt_set_result(p->prompts[i], "");
        }
        /* And print the first prompt. */
        term_userpass_next_prompt(s);
    }

    return SPR_INCOMPLETE;
}

/*
 * KiTTY: end the open prompt p as ^C would - its callback runs with
 * SPR_USER_ABORT - for a question whose answer no longer matters (the
 * connection that asked it has gone). Nothing happens unless p is the
 * prompt being asked.
 */
void term_userpass_abort(Terminal *term, prompts_t *p)
{
    struct term_userpass_state *s = term->userpass_state;
    if (!s || s->prompts != p || s->prompt_state == TUS_ABORTED)
        return;
    if (term->ldisc)
        ldisc_provide_userpass_le(term->ldisc, NULL);
    s->prompt_state = TUS_ABORTED;
    term_write(term, PTRLEN_LITERAL("\x0D\x0A"));
    signal_prompts_t(term, p, SPR_USER_ABORT);
}

void term_notify_minimised(Terminal *term, bool minimised)
{
#ifdef MOD_PERSO
    bool changed = (term->minimised != minimised);
#endif
    term->minimised = minimised;
#ifdef MOD_PERSO
    /* KiTTY: the cursor blink stops while minimised, restored it starts
     * again with the cursor shown */
    if (changed)
        term_schedule_cblink(term);
#endif
}

void term_notify_palette_changed(Terminal *term)
{
    palette_reset(term, true);
}

void term_notify_window_pos(Terminal *term, int x, int y)
{
    term->winpos_x = x;
    term->winpos_y = y;
}

void term_notify_window_size_pixels(Terminal *term, int x, int y)
{
    term->winpixsize_x = x;
    term->winpixsize_y = y;
}

void term_notify_cell_size_pixels(Terminal *term, int w, int h)
{
    if (w == term->cellpix_x && h == term->cellpix_y)
        return;
    term->cellpix_x = w;
    term->cellpix_y = h;
#ifdef MOD_PERSO
    kitty_gfx_cell_size_changed(term);   /* KiTTY: kitty graphics re-fitted */
#endif
}

/* KiTTY: the window's DPI, for OSC 1337 ; ReportCellSize (points) */
void term_notify_dpi(Terminal *term, int dpi)
{
    term->dpi = dpi;
}

/*
 * Set the pre-edit text as required by an input method.  preedit_text
 * is expected to be in UTF-8.  It's NULL if no pre-edit text is
 * required.  It's owned by the caller and must not be freed here.
 */
void term_set_preedit_text(Terminal *term, char *preedit_text)
{
    freetermline(term->preedit_termline);
    term->preedit_termline = NULL;
    if (preedit_text != NULL) {
        BinarySource src[1];
        int width = 0;

        term->preedit_termline = newtermline(term, 0, false);
        BinarySource_BARE_INIT(src, preedit_text, strlen(preedit_text));
        while (get_avail(src)) {
            unsigned int c = decode_utf8(src, NULL);
            switch (term_char_width(term, c)) {
              case -1:
                /* Ignore control characters. */
                break;
              case 0:
                if (width == 0) {
                    width = 1;
                    resizeline(term, term->preedit_termline, width);
                }
                if (term->preedit_termline->chars[width - 1].chr == UCSWIDE)
                    add_cc(term->preedit_termline, width - 2, c);
                else
                    add_cc(term->preedit_termline, width - 1, c);
                break;
              case 1:
                width += 1;
                resizeline(term, term->preedit_termline, width);
                term->preedit_termline->chars[width - 1].chr = c;
                break;
              case 2:
                width += 2;
                resizeline(term, term->preedit_termline, width);
                term->preedit_termline->chars[width - 2].chr = c;
                term->preedit_termline->chars[width - 1].chr = UCSWIDE;
                break;
            }
        }
    }
    seen_disp_event(term);
}
