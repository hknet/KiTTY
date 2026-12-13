/*
 * Internals of the Terminal structure, used by other modules in the
 * terminal subdirectory and by test suites.
 */

#ifndef PUTTY_TERMINAL_H
#define PUTTY_TERMINAL_H

#include "tree234.h"
/* KiTTY: the far2l state types (F2lReadGate, F2lChunks). Plain types, included
 * unconditionally, for the same layout reason the far2l fields below are. */
#include "../kitty/far2l/far2l_proto.h"

struct beeptime {
    struct beeptime *next;
    unsigned long ticks;
};

#define TRUST_SIGIL_WIDTH 3
#define TRUST_SIGIL_CHAR 0xDFFE

typedef struct {
    int y, x;
} pos;

typedef struct termchar termchar;
typedef struct termline termline;

struct termchar {
    /*
     * Any code in terminal.c which definitely needs to be changed
     * when extra fields are added here is labelled with a comment
     * saying FULL-TERMCHAR.
     */
    unsigned long chr;
    unsigned long attr;
    truecolour truecolour;

    /*
     * The cc_next field is used to link multiple termchars
     * together into a list, so as to fit more than one character
     * into a character cell (Unicode combining characters).
     *
     * cc_next is a relative offset into the current array of
     * termchars. I.e. to advance to the next character in a list,
     * one does `tc += tc->next'.
     *
     * Zero means end of list.
     */
    int cc_next;

    /*
     * KiTTY OSC 8: the hyperlink this cell was written under, 0 = none.
     * A handle into the terminal's link table (terminal.c, term_link_uri),
     * not a pointer; a handle whose table slot was reused reads as none.
     * Unconditional: files compiled with and without the KiTTY defines
     * share this struct (the ODR note in struct terminal_tag).
     */
    unsigned int link;
};

struct termline {
    unsigned short lattr;
    int cols;                          /* number of real columns on the line */
    int size;                          /* number of allocated termchars
                                        * (cc-lists may make this > cols) */
    bool temporary;                    /* true if decompressed from scrollback */
    int cc_free;                       /* offset to first cc in free list */
    struct termchar *chars;
    bool trusted;
};

struct bidi_cache_entry {
    int width;
    bool trusted;
    struct termchar *chars;
    int *forward, *backward;           /* the permutations of line positions */
};

struct term_utf8_decode {
    int state;                         /* Is there a pending UTF-8 character */
    int chr;                           /* and what is it so far? */
    int size;                          /* The size of the UTF character. */
};

struct term_userpass_state;

typedef enum {
    OSCLIKE_OSC,
    OSCLIKE_OSC_W,
    OSCLIKE_APC,
    OSCLIKE_DCS,
    OSCLIKE_PM,
    OSCLIKE_SOS,
} OscType;

/* One clipboard format of an OSC 5522 write, as handed to the platform seam
 * kitty_osc52_set_clipboard_formats(): the MIME type names the format, the bytes
 * are what the host sent for it. */
typedef struct KittyClipFormat {
    const char *mime;
    const void *data;
    size_t len;
} KittyClipFormat;

/* KiTTY: a clipboard read request kept to run later - behind a write that waits
 * for its confirmation box, or itself waiting for the read box. kind: 0 none,
 * 1 OSC 52 "?", 2 OSC 5522 read (its metadata and payload copied). */
typedef struct ClipHeldRead {
    int kind;
    char *meta;
    char *payload;
    size_t len;
} ClipHeldRead;

struct terminal_tag {

    int compatibility_level;

    tree234 *scrollback;               /* lines scrolled off top of screen */
    tree234 *screen;                   /* lines on primary screen */
    tree234 *alt_screen;               /* lines on alternate screen */
    int disptop;                       /* distance scrolled back (0 or -ve) */
    int tempsblines;                   /* number of lines of .scrollback that
                                          can be retrieved onto the terminal
                                          ("temporary scrollback") */
    /* KiTTY: the rows below the cursor that a shrinking resize took off the
     * main screen, the topmost last; a later grow puts them back below the
     * screen before it adds blank rows. Dropped by any output, a reset, a
     * cleared scrollback, a width change or the alternate screen
     * (terminal.c, kitty_below_drop). Unconditional storage: test targets
     * compile terminal.c with and without MOD_PERSO. */
    termline **kitty_below;
    size_t kitty_nbelow, kitty_belowsize;

    termline **disptext;               /* buffer of text on real screen */

#define VBELL_TIMEOUT (TICKSPERSEC/10) /* visual bell lasts 1/10 sec */

    struct beeptime *beephead, *beeptail;
    int nbeeps;
    bool beep_overloaded;
    long lastbeep;

#define TTYPE termchar
#define TSIZE (sizeof(TTYPE))

    int default_attr, curr_attr, save_attr;
    truecolour curr_truecolour, save_truecolour;
    termchar basic_erase_char, erase_char;

    bufchain inbuf;                    /* terminal input buffer */

    pos curs;                          /* cursor */
    pos savecurs;                      /* saved cursor position */
    int marg_t, marg_b;                /* scroll margins */
    bool dec_om;                       /* DEC origin mode flag */
    bool wrap, wrapnext;               /* wrap flags */
    bool insert;                       /* insert-mode flag */
    int cset;                          /* 0 or 1: which char set */
    int save_cset, save_csattr;        /* saved with cursor position */
    bool save_utf, save_wnext;         /* saved with cursor position */
    bool rvideo;                       /* global reverse video flag */
    unsigned long rvbell_startpoint;   /* for ESC[?5hESC[?5l vbell */
    bool cursor_on;                    /* cursor enabled flag */
    bool reset_132;                    /* Flag ESC c resets to 80 cols */
    bool use_bce;                      /* Use Background coloured erase */
    bool cblinker;                     /* When blinking is the cursor on ? */
    bool tblinker;                     /* When the blinking text is on */
    bool blink_is_real;                /* Actually blink blinking text */
    bool sel_colour;                   /* TuTTY: colour selection vs reverse (unconditional field for stable struct layout) */
    int sco_acs, save_sco_acs;         /* CSI 10,11,12m -> OEM charset */
    bool vt52_bold;                    /* Force bold on non-bold colours */
    bool utf;                          /* Are we in toggleable UTF-8 mode? */
    term_utf8_decode utf8;             /* If so, here's our decoding state */
    bool printing, only_printing;      /* Are we doing ANSI printing? */
    int print_state;                   /* state of print-end-sequence scan */
    bufchain printer_buf;              /* buffered data for printer */
    printer_job *print_job;

    /* ESC 7 saved state for the alternate screen */
    pos alt_savecurs;
    int alt_save_attr;
    truecolour alt_save_truecolour;
    int alt_save_cset, alt_save_csattr;
    bool alt_save_utf;
    bool alt_save_wnext;
    int alt_save_sco_acs;

    int rows, cols, savelines;
    bool has_focus;
    bool in_vbell;
    long vbell_end;
    bool app_cursor_keys, app_keypad_keys, vt52_mode;
    bool repeat_off, srm_echo, cr_lf_return;
    bool big_cursor;
    /* KiTTY: DECSCUSR (CSI Ps SP q): the Ps a program set, 1..6, or 0 for
     * the session's cursor shape and blink. blink_cur below is the blink in
     * force; conf_blink_cur the session's. term_cursor_type() gives the
     * shape. */
    int decscusr;
    bool conf_blink_cur;
    /* KiTTY: Ease blinking (CONF_ease_blink). The blinking cursor and blinking
     * text fade out and in instead of switching off and on. cfade / tfade =
     * how much of each shows, 0..255, stepped by one timer (fade_pending,
     * next_fade) that runs only while one of them fades: cfade_run while the
     * focused cursor blinks, tfade_run while the focused window shows
     * blinking text. *_t0 = where the cycle started (opaque). *_drawn = the
     * level the last paint drew, a difference forces the cells to redraw.
     * fade_step = the ticks between two steps, the renderer's choice
     * (term_set_fade_rate), 0 = 30 steps a second.
     * Unconditional storage, same ODR reason as the kd_* fields. */
    bool ease_blink;
    bool cfade_run, tfade_run, fade_pending;
    unsigned long cfade_t0, tfade_t0;
    long next_fade;
    int cfade, tfade, cfade_drawn, tfade_drawn;
    int fade_step;
    /* KiTTY: the cursor's blink on a layer of the window (Direct2D: a
     * DirectComposition visual whose opacity the compositor animates,
     * term_set_cursor_layer). The terminal then draws the cursor steady
     * and runs no blink or fade timer for it; clayer_run = the layer
     * blinks now (kitty_cursor_blink_hook told the window). */
    bool cursor_layer, clayer_run, clayer_ease;   /* clayer_ease: as told */

    bool xterm_mouse_forbidden;
    int xterm_mouse;                   /* send mouse messages to host */
    bool xterm_extended_mouse;
    bool urxvt_extended_mouse;
    int mouse_is_down;                 /* used while tracking mouse buttons */
    int raw_mouse_reported_x;
    int raw_mouse_reported_y;

    bool bracketed_paste, bracketed_paste_active;
    bool no_bracketed_paste;           /* disabled in configuration */

    int cset_attr[2];

/*
 * Saved settings on the alternate screen.
 */
    int alt_x, alt_y;
    bool alt_wnext, alt_ins;
    bool alt_om, alt_wrap;
    int alt_cset, alt_sco_acs;
    bool alt_utf;
    int alt_t, alt_b;
    int alt_which;
    int alt_sblines; /* # of lines on alternate screen that should be used for scrollback. */

#define ARGS_MAX 32                    /* max # of esc sequence arguments */
#define ARG_DEFAULT 0                  /* if an arg isn't specified */
#define def(a,d) ( (a) == ARG_DEFAULT ? (d) : (a) )
    unsigned esc_args[ARGS_MAX];
    int esc_nargs;
    int esc_query;
    /* KiTTY: ':' sub-parameters (ITU T.416, SGR 38:2::r:g:b). esc_sub[i]
     * marks an argument that followed a ':' rather than a ';', esc_colon
     * that any did. Only SGR reads them; any other sequence with a ':'
     * stays unrecognised, as before. */
    bool esc_sub[ARGS_MAX];
    bool esc_colon;
#define ANSI(x,y)       ((x)+((y)*256))
#define ANSI_QUE(x)     ANSI(x,1)

/*
 * The OSC accumulation buffer. Upstream this is a fixed 2 KB array; KiTTY grows
 * it on demand, because an OSC 52 clipboard payload is a whole copied selection
 * (a log, a config file) rather than a window title, and a truncated clipboard
 * is worse than none at all.
 *
 * OSC_STR_MAX is now the BASE allocation and the per-sequence ceiling for every
 * sequence EXCEPT OSC 52, so titles, the Linux palette sequence, OSC 4 and OSC 7
 * behave exactly as before and no host can hand us a multi-megabyte window title
 * as a side effect of the clipboard feature. osc_str_limit is chosen when the
 * parser enters OSC_STRING, at which point esc_args[0] is already known.
 *
 * The CLIPBOARD ceiling is a setting instead - ClipboardMaxMB, read through
 * clip_ceiling_bytes() in terminal.c, which clamps it (bounds below). It is a
 * backstop against a hostile or broken host that opens a sequence and never
 * terminates it: without a ceiling that is remote, unauthenticated memory
 * exhaustion needing no user interaction. It bounds a runaway; it is not meant as
 * a limit on what may legitimately be copied.
 */
#define OSC_STR_MAX 2048
/* OSC 5522 chunks at 4 KB before base64, so no single sequence of it is ever
 * large - it is the transaction that adds up, not the packet. 16 KB covers a full
 * chunk (5462 bytes once base64'd) plus its metadata several times over, and still
 * refuses anything absurd. A write packet that does not fit is a protocol
 * violation and is answered EINVAL, not a buffer problem. */
#define OSC_STR_MAX_5522 (16 * 1024)
/* KiTTY: an APC _G of the kitty graphics protocol (kitty/kitty_gfx.h) - the
 * protocol chunks at 4 KB of base64, so one sequence is never large; 256 KB
 * takes any sane chunk and refuses a stream that never ends. A cut sequence is
 * answered EFBIG (gfx_command_cut). Raised in osc_addchar once the first byte
 * says 'G', with the setting on. */
#define OSC_STR_MAX_GFX (256 * 1024)
/* KiTTY: an OSC 1337 File= (iTerm2 inline image) carries the whole image in
 * one sequence, a FilePart= a part of one: the image cap of the store
 * (GFX_PENDING_MAX, 48 MB decoded) in base64, plus room for the arguments.
 * Raised in osc_addchar once the string says "File=" or "FilePart=", with
 * the kitty graphics setting on; a cut image is refused whole. */
#define OSC_STR_MAX_ITERM ((size_t)48 * 1024 * 1024 / 3 * 4 + 4096)
/* The spec's floor for a WRITE transaction: a terminal "must accept at least
 * 64MB of data" before it may answer EFBIG. The user's ClipboardMaxMB still
 * applies to OSC 52 and far2l unchanged; a 5522 write gets the larger of the two,
 * because a setting must not make us non-compliant. */
#define OSC5522_WRITE_MIN_MB 64
/*
 * The clipboard payload ceiling is a SETTING (ClipboardMaxMB, default 64 MB),
 * shared by OSC 52 and far2l - see conf.h, and clip_ceiling_bytes() in terminal.c,
 * which clamps it. These are the bounds of that clamp.
 *
 * Why 64 MB by default: far2l carries arbitrary Windows clipboard formats, so it
 * is the path an IMAGE travels, and an uncompressed 4K CF_DIB is about 33 MB raw
 * and about 44 MB once base64'd.
 *
 * Why it is clamped at all: this bounds a hostile or broken host that opens a
 * sequence and never terminates it, which is otherwise remote memory exhaustion
 * needing no user interaction. The decode transiently costs about the same again,
 * so a maximal payload is roughly twice the ceiling in peak memory. A user may
 * lower it freely - that only ever helps - but must not be able to raise it into
 * an unbounded denial of service by typing a big number into a settings box.
 */
/* Must match DEFAULT_INT on CONF_clipboard_max_mb in conf.h, which carries the
 * reasoning for the number (lowered from 64 to 16). */
#define CLIP_MAX_MB_DEFAULT 16
#define CLIP_MAX_MB_CAP 256                    /* the most a user may ask for */
/* There is deliberately no floor constant: the unit is megabytes, so the smallest
 * value anyone can set is 1 MB, and anything <= 0 falls back to the default. A
 * floor would be dead code that read as though it were doing something. */
/* The far2l payload prefix, and its length. Recognised mid-accumulation, because
 * the ceiling has to be raised before the payload has arrived. */
#define FAR2L_DATA_PREFIX "far2l:"
#define FAR2L_DATA_PREFIX_LEN 6
    OscType osc_type;
    int osc_strlen;
    char *osc_string;           /* heap; always has room for a terminating NUL */
    size_t osc_strsize;         /* bytes allocated */
    size_t osc_str_limit;       /* ceiling for the sequence being accumulated */
    /* set when the sequence exceeded osc_str_limit. OSC 52 then refuses the
     * whole payload rather than pasting a truncated one; the sequences that were
     * silently truncated before this existed still are. */
    bool osc_str_overflow;

    /* KiTTY far2l terminal extensions. These fields are UNCONDITIONAL (NOT under
     * #ifdef MOD_FAR2L): terminal.c is compiled into the kitty target WITH
     * MOD_FAR2L while lineedit.c and the rest of libguiterminal are compiled
     * WITHOUT it. Guarding struct fields gives those TUs a different Terminal
     * layout (ODR violation), corrupting later fields such as term->ldisc - which
     * broke interactive prompts ("Terminal not prepared for interactive prompts"
     * on a key passphrase / password). Same lesson as sel_colour. The *code*
     * using these stays guarded by MOD_FAR2L; only the storage is unconditional. */
    /* set when the far2l APC handshake enabled extensions mode
     * (\x1b_far2l1\x07 -> reply \x1b_far2lok\x07). */
    int far2l_ext;
    /* KiTTY far2l key and mouse events: the features the client chose with
     * its request 'x' (F2L_FEAT_*, kitty/kitty_far2l_input.h; the low 32 bits
     * of the 64 it sends - none above are defined). Replaced by every 'x',
     * cleared by far2l0 and by a terminal reset. Unconditional storage, for
     * the ODR reason above. */
    unsigned far2l_features;
    /* Key and mouse events are armed only by the client's own 'x' request
     * after the handshake (far2l sends it right after far2lok): a stray
     * far2l1 in host output (a `cat` of a file) must not turn the keyboard
     * into events nobody reads. Cleared with far2l_ext. far2l_input_gen
     * counts every arm and disarm, so the window drops its per-key input
     * state whenever event mode starts or ends. */
    bool far2l_events_armed;
    unsigned far2l_input_gen;
    /* KiTTY far2l images: the per-terminal image store (kitty_far2l_image.h),
     * NULL until the first image request. Unconditional storage, as above. */
    struct Far2lImageStore *far2l_images;
    /* KiTTY: the kitty graphics protocol (kitty/kitty_gfx_term.c): the
     * image and placement store, NULL until the first APC _G; gfx_sb_base
     * is the absolute number of scrollback entry 0 (grows as lines are
     * evicted), so the main screen's row 0 is gfx_sb_base + the scrollback
     * count and the alternate screen's is 0. cellpix_x/y is the cell size
     * in pixels the window last reported (term_notify_cell_size_pixels;
     * CSI 16 t), 0 until it has. Unconditional storage, as above. */
    struct GfxStore *gfx;
    long gfx_sb_base;
    int cellpix_x, cellpix_y;
    /* KiTTY: the animations' clock (kitty_gfx_term.c): the time the timer
     * set last is due, and whether one is set */
    unsigned long gfx_anim_due;
    bool gfx_anim_set;
    /* KiTTY: the window's DPI (term_notify_dpi), 0 until reported - for
     * iTerm2's ReportCellSize, which answers in points */
    int dpi;
    /* KiTTY: Sixel graphics (kitty/kitty_sixel.h, kitty_gfx_term.c): the
     * decoder of the DCS ... q being received (NULL: none) - its bytes go
     * to it as they arrive, never into osc_string - and the shared colour
     * registers (NULL until a picture uses them). The modes: DECSDM (?80,
     * set: pictures at the top-left, no scrolling, the cursor stays),
     * xterm's ?8452 (the cursor right of the picture), mintty's ?7730
     * (sixel_cursor_line_start: the cursor below the picture at the start
     * of the line, not at its left column) and ?1070 reset
     * (sixel_shared_regs: registers shared between pictures). da1_custom:
     * CSI 50 ... c set the DA1 answer, which then wins over the computed
     * one (da1_buf, rebuilt on every query by term_da1_answer).
     * Unconditional storage, as above. */
    struct SixelDecoder *sixel;
    struct SixelPalette *sixel_palette;
    bool sixel_decsdm, sixel_scrolls_right, sixel_shared_regs;
    bool sixel_cursor_line_start;
    /* a program set or reset ?7730 since the last reset: the cursor after
     * a Sixel picture follows mintty's rules (below it) instead of xterm's
     * (on its last row). ?8452 does not count: chafa sends ?8452 l before
     * every picture and expects xterm's rule; timg sends ?8452 l ?7730 h */
    bool sixel_7730_seen;
    /* KiTTY: mintty's ?7780 - an iTerm2 or Sixel picture never scrolls
     * the screen: cut at the bottom margin, the cursor left where it was.
     * Unconditional storage, as above. */
    bool gfx_no_scroll;
    bool da1_custom;
    char da1_buf[64];
    /* The last paste gesture the window forwarded to far2l as a key or mouse
     * event (Ctrl+V, Shift+Ins, a middle-button press): GETTICKCOUNT() at the
     * time, valid once far2l_paste_gesture_seen is set. In event mode these
     * never reach KiTTY's own paste path, so this is what a read gate of the
     * far2l clipboard has to look at. */
    unsigned long far2l_paste_gesture_tick;
    bool far2l_paste_gesture_seen;
    /* KiTTY far2l clipboard: the gestures counted, so two in one tick are
     * still two (the read gate and the box rule tell gestures apart by it). */
    unsigned far2l_paste_gesture_count;
    /* A far2l payload over its ceiling is dropped whole, but far2l waits for
     * the answer without a timeout: the last base64 characters past the
     * ceiling are kept here (a ring; far2l_tail_n counts every one dropped),
     * so the request ID and command on top of the stack can still be read
     * and the request failed rather than left unanswered. Reset by
     * osc_start. Unconditional storage, as above. */
#define FAR2L_TAIL_RING 16
    char far2l_tail[FAR2L_TAIL_RING];
    size_t far2l_tail_n;
    /* far2l clipboard-sync permission, seeded from CONF_shared_clipboard at the
     * handshake: 0=deny, 1=allow, 2=ask-then-latch (SHARED_CLIPBOARD_*). */
    int clip_allowed;
    /* KiTTY far2l clipboard, UNCONDITIONAL for the same
     * layout reason. far2l_clip_open: an authorised client has the clipboard
     * open (a logical state; the Windows clipboard is opened per request).
     * far2l_clip_need_empty: the next set of this transaction empties the
     * clipboard first, so the formats of one copy stay together. */
    bool far2l_clip_open;
    bool far2l_clip_need_empty;
    F2lReadGate far2l_gate;            /* reads only after a paste gesture */
    F2lChunks far2l_chunks;            /* chunked upload in progress */
    /* The permission box is open: the open request waits for its answer
     * (far2l_wait_id, far2l_wait_cid = its client ID or NULL), and every
     * later request is held behind it, in order, until then. */
    bool far2l_wait;
    unsigned char far2l_wait_id;
    char *far2l_wait_cid;
    struct far2l_held *far2l_held_head, *far2l_held_tail;
    int far2l_held_n;
    size_t far2l_held_bytes;
    /* far2l_wait_gesture: a real paste gesture came within 30 s before the
     * box opened, so Allow may open the read gate. */
    bool far2l_wait_gesture;
    /* The box may not be raised at the host's will. Per WINDOW, kept across
     * far2l1 and terminal resets (both are host output): after the first box,
     * another one needs a real paste gesture since the last (far2l_box_tick,
     * far2l_box_tick_seen = the gesture stamp when it opened); far2l_denied =
     * the last box was refused or closed unanswered, answered -1 meanwhile. */
    bool far2l_box_shown;
    bool far2l_box_tick_seen;
    unsigned far2l_box_tick;           /* far2l_paste_gesture_count then */
    bool far2l_denied;
    int far2l_registered;              /* formats registered this activation */
    /* rate limits of the "read refused" and "data ID" Event Log lines */
    unsigned long far2l_refused_logged;
    unsigned long far2l_id_logged;
    /* KiTTY: DECSET 1004, focus in/out reports (ESC [ I / ESC [ O). */
    bool focus_reports;
    /* KiTTY: the mouse mode (xterm_mouse, 0 = KiTTY's own) the Event Log
     * last showed, so a program taking or releasing the mouse gets one line
     * (term_update) */
    int mouse_mode_logged;
    /* what last changed the mouse mode: "CSI ?1002 h", "ESC c", ... */
    char mouse_cause[40];
    /* KiTTY OSC 52 permission, seeded from CONF_osc52_clipboard whenever config
     * is copied in: 0=deny, 1=allow, 2=ask-then-latch (OSC52_CLIPBOARD_*).
     * Latching matters: OSC 52 has no handshake, so a per-payload prompt would
     * be a MessageBox storm any host could trigger at will. UNCONDITIONAL
     * storage, for the ODR reason given above. */
    int osc52_allowed;
    /* KiTTY: the write confirmation box (osc52_allowed is Ask) is open. It is
     * modeless, so the parser goes on: the write waits for the answer instead
     * (term_osc52_write_answer). Held meanwhile: the latest OSC 52 payload,
     * whether the open OSC 5522 transaction waits for the answer and whether it
     * has already ended, and ONE read that arrived behind the write - replayed
     * after the answer, so a read still sees the write before it. */
    bool osc52_w_asking;
    strbuf *osc52_w_held;             /* OSC 52 payload, decoded; NULL = none */
    bool osc5522_w_pending;           /* the open transaction waits for the answer */
    bool osc5522_w_held_commit;       /* ...and has ended: its reply waits too */
    ClipHeldRead osc52_w_held_read;   /* the read behind the write */

    /* KiTTY OSC 52 READ direction (a host asking for the contents of the local
     * clipboard). All UNCONDITIONAL storage, for the ODR reason above.
     *
     * osc52_read_policy is the setting (OSC52_READ_DENY / _ASK). The rest is the
     * live decision, which never reaches disk: a grant is a permission given for
     * a moment, and a moment does not outlive the window. A REFUSAL may be saved,
     * because refusing only ever takes permission away - that is what the
     * dialog's "always deny for this host" does, and it goes into the session
     * settings, not here. The POLICY itself is not mirrored here on purpose - it
     * is read live from the Conf, so changing it in Change Settings takes effect
     * on the next request instead of at the next connection. */
    /* the standing decision: 0 = none/ask again, 1 = allowing, -1 = refusing */
    int osc52_read_decision;
    /* when that decision expires. 0 = it does not (rest of session). Wall clock
     * seconds, from time(NULL) - a grant has to expire while the machine sleeps
     * too, so this cannot be a tick count. */
    unsigned long osc52_read_until;
    /* or how many further requests it covers. -1 = unlimited (rest of session) */
    int osc52_read_remaining;
    /* hand-overs actually served in this window, and when the last one was:
     * the rate limit that stops a single grant becoming an hour of clipboard */
    int osc52_read_served;
    unsigned long osc52_read_last_served;
    /* dialogs shown, and the start of the ten-second window they are counted in */
    int osc52_read_prompts;
    unsigned long osc52_read_prompt_window;
    /* true while a permission dialog is open for this terminal: the next request
     * is refused, not stacked behind it */
    bool osc52_read_asking;
    /* KiTTY: that box is modeless, so the request waits while it is open
     * (osc52_read_wait), with the clipboard as the box showed it
     * (osc52_read_held_*): that, not whatever is on the clipboard by the time
     * of the answer, is what an Allow sends. term_osc52_read_answer stores the
     * answer (osc52_read_ans_*) and runs the request again, and the gate takes
     * the stored answer instead of opening another box. */
    ClipHeldRead osc52_read_wait;
    wchar_t *osc52_read_held_text;
    int osc52_read_held_text_len;
    unsigned char *osc52_read_held_png;
    size_t osc52_read_held_png_len;
    bool osc52_read_answered;
    bool osc52_read_ans_allowed;
    int osc52_read_ans_grant;
    bool osc52_read_ans_always_deny;
    /* refusals suppressed since the last Event Log line, and when that line was
     * written. A host that asks in a loop must not be able to fill the log. */
    int osc52_read_refused_quiet;
    unsigned long osc52_read_refused_logged;

    /* KiTTY OSC 5522 (the kitty clipboard protocol). Unconditional storage, same
     * ODR reason as everything above.
     *
     * Approvals remembered by (password, name). This is the one thing OSC 5522 can
     * do that OSC 52 fundamentally cannot: identify the asker, so an editor
     * polling the clipboard is something we can recognise instead of something we
     * prompt about every time. In MEMORY ONLY and bounded - no permission to read
     * is ever written to disk, and a fixed array means a host cannot make us
     * allocate by sending endless distinct passwords. Oldest is evicted. */
#define OSC5522_MAX_APPROVALS 8
    char *osc5522_pw[OSC5522_MAX_APPROVALS];    /* the base64 password, verbatim */
    char *osc5522_pw_name[OSC5522_MAX_APPROVALS];        /* the claimed name */
    unsigned long osc5522_pw_until[OSC5522_MAX_APPROVALS];  /* 0 = rest of session */
    int osc5522_pw_count;

    /* KiTTY OSC 5522 WRITE transaction - the host putting data on the clipboard:
     * type=write, then wdata chunks per MIME type, then an empty wdata. It arrives
     * over many sequences, so its state lives here between them. Nothing here
     * means "failed": an error resets the transaction, and packets that arrive
     * with no transaction open are ignored, which is the spec's rule for the rest
     * of a failed write. Unconditional storage, same ODR reason as above. */
#define OSC5522_WRITE_MAX_TYPES 64    /* distinct MIME types in one write */
#define OSC5522_WRITE_MAX_ALIASES 64
    bool osc5522_w_active;
    char osc5522_w_id[48];            /* from the type=write packet; "" if none */
    size_t osc5522_w_bytes;           /* decoded bytes so far, all types together */
    size_t osc5522_w_limit_override;  /* tests only: 0 = the real limit */
    int osc5522_w_ntypes;
    struct {
        char *mime;
        strbuf *data;                 /* decoded bytes */
        char carry[4];                /* base64 characters not yet forming a quad */
        int carry_len;
    } osc5522_w_type[OSC5522_WRITE_MAX_TYPES];
    int osc5522_w_naliases;
    char *osc5522_w_alias[OSC5522_WRITE_MAX_ALIASES];         /* the extra name */
    char *osc5522_w_alias_target[OSC5522_WRITE_MAX_ALIASES];  /* the type it names */

    /* KiTTY OSC 5522 paste events (private mode 5522). While set, a local Paste
     * sends the application the clipboard's type list plus a one-time token
     * instead of the text; the application then reads what it wants with that
     * token and no dialog. Unconditional storage, same ODR reason as above. */
    bool osc5522_paste_events;            /* the mode is set */
    unsigned long osc5522_paste_tokens_until; /* wall clock; 0 = tokens always.
                                           * After it a paste event goes out
                                           * WITHOUT a token: the mode stays,
                                           * the reads ask. */
    unsigned long osc5522_paste_expiry_tick; /* the timer that marks the moment */
    bool osc5522_paste_expiry_pending;
    bool osc5522_paste_expiry_logged;     /* the Event Log line, once */
    char *osc5522_paste_pw;               /* the last event's token, base64 */
    unsigned long osc5522_paste_pw_until; /* wall clock; single use within this */
    bool esc_dollar;                      /* CSI intermediate '$' seen (DECRQM) */

    /* KiTTY synchronized output (private mode 2026). While held, the screen
     * model changes as always but nothing is drawn, so a program's redraw
     * reaches the window as one frame. A timer armed once per hold bounds it.
     * Unconditional storage, same ODR reason as above. */
    bool sync_hold;
    unsigned long sync_end;               /* the timer that ends the hold */

    /* KiTTY xterm modifyOtherKeys (CSI > 4 ; level m): 0 off, 1 or 2. Read
     * by the window's key translation (kitty_modkeys.c has the rules).
     * Unconditional storage, same ODR reason as above. */
    int modify_other_keys;

    /* KiTTY kitty keyboard protocol (CSI > flags u, CSI < n u, CSI = flags ;
     * mode u, CSI ? u): one flag stack per screen ([0] main, [1] alternate;
     * 16 entries, kitty_kittykeys.h KKP_STACK_MAX, the oldest dropping out)
     * and the current flags of each, the top entry or 0. Read by the
     * window's key translation (kitty_kittykeys.c has the encoding), which
     * it beats over modifyOtherKeys. Unconditional storage, same ODR reason
     * as above. */
    unsigned kkp_stack[2][16];
    int kkp_depth[2];
    unsigned kkp_flags[2];

    /* KiTTY colour-scheme reports (private mode 2031, CSI ? 996 n): the
     * mode, and the last dark/light verdict of the default background, so a
     * palette change reports only when the verdict flips (-1: not yet
     * judged). Unconditional storage, same ODR reason as above. */
    bool colour_scheme_reports;
    int bg_dark;

    /* KiTTY deferred scrollback compression (terminal.c, term_sb_compact):
     * lines that scroll off stay uncompressed until output goes quiet.
     * Unconditional storage, same ODR reason as above. */
    int sb_raw_lines, sb_raw_cells;       /* uncompressed entries, their cells */
    unsigned long sb_last_scroll;         /* tick of the last one added */
    bool sb_compact_pending;
    unsigned long sb_compact_end;         /* the timer that compresses */

    /* KiTTY scroll by moving pixels (terminal.c scroll / do_paint): how far
     * one band of the visible screen moved since the last frame, so the
     * next frame moves the pixels and draws only the rows that came in.
     * shift_state: 0 none, 1 usable, -1 unusable this frame. Unconditional
     * storage, same ODR reason as above. */
    int shift_state, shift_top, shift_bot, shift_lines;

    /* KiTTY OSC 8 hyperlinks (terminal.c, kitty_osc8): the link new text is
     * written under (0 = none) and the table the cells' handles point into -
     * a ring of slots, each tagged with a generation so that a cell still
     * holding an evicted slot's handle finds no link rather than the next
     * one. Unconditional storage, same ODR reason as above. */
    unsigned int curr_link;
    struct kitty_link *links;             /* KITTY_LINK_SLOTS entries, lazily */
    unsigned int link_next, link_gen;     /* ring position, last generation */
    size_t link_bytes;                    /* URI + id bytes held */

    /* KiTTY redraw what changed (terminal.c, kitty_kd_*): which display
     * rows do_paint walks. kd_full[y] = the whole row; else kd_x0[y] <
     * kd_x1[y] = only those columns (the plain-text writer's); else the row
     * is clean. kd_all = every row, next paint. kd_quiet > 0 while do_paint
     * and the readers read lines, which marks nothing. The kd_* snapshot is
     * what else a frame depends on, as at the last paint. Unconditional
     * storage, same ODR reason as above. */
    unsigned char *kd_full;
    unsigned char *kd_blink;   /* rows that showed blinking text */
    int *kd_x0, *kd_x1;
    int kd_rows, kd_quiet;
    bool kd_all, kd_valid;
    int kd_disptop, kd_selstate, kd_seltype, kd_cursy, kd_cursx;
    pos kd_selstart, kd_selend;
    bool kd_rv, kd_tblinker, kd_focus, kd_preedit;

    /* KiTTY: accounting for "a clipboard payload was too big and was dropped",
     * shared by OSC 52, OSC 5522 and far2l so all three report it the same way.
     * Every one of these events fires at a moment the REMOTE HOST chose, so both
     * the Event Log line and the balloon are rate-limited; suppressed ones are
     * counted and mentioned in the next line rather than pretended away.
     * Unconditional storage, same ODR reason as everything above. */
    int clip_dropped_quiet;
    unsigned long clip_dropped_logged;
    unsigned long clip_notified_last;

    /* KiTTY: rate-capping remote clipboard WRITES (ClipboardWritesPerSecond),
     * shared by OSC 52 and far2l. A fixed one-second window: clip_write_second is
     * which second we are counting in, clip_write_count how many have been APPLIED
     * in it. Counting applied rather than attempted writes means a host cannot use
     * refused ones to exhaust anybody's budget but its own.
     * Unconditional storage, same ODR reason as everything above. */
    unsigned long clip_write_second;
    int clip_write_count;
    int clip_write_quiet;
    unsigned long clip_write_logged;

    /* KiTTY: the host actually TOUCHED the clipboard - as against merely having
     * permission to. Direction bits (CLIP_ACT_*) and when the marker stops
     * applying. Repeated activity extends the deadline without repainting, so a
     * host writing at the permitted rate cannot make the title flicker.
     * Unconditional storage, same ODR reason as everything above. */
    int clip_activity_dir;
    unsigned long clip_activity_until;

    /* KiTTY: desktop notifications from the host (OSC 9, 777, 99) - the chunk
     * assembly, the flood rule and the notice on screen, created on first use
     * (kitty/kitty_hostnotify.c). Unconditional storage, same ODR reason as
     * everything above. */
    struct kitty_hostnotify *hostnotify;

    /* KiTTY: the shell's prompt marks (OSC 133, LATTR_PROMPT and friends on
     * the lines). marks_seen: a prompt mark has arrived, so the prompt keys
     * act. The jump anchor is the prompt the last jump went to, as a line
     * number counted from the top of the scrollback; it holds while the view
     * and the scrollback are where that jump left them. Unconditional storage,
     * same ODR reason as everything above. */
    bool marks_seen;
    /* KiTTY: the last prompt mark was 133;A or B - the shell sits at its
     * prompt, no command has started (133;C) or ended (D) since. A width
     * change then leaves the prompt line as the shell drew it
     * (kitty_reflow.c). */
    bool at_prompt;
    bool mark_jumped;
    int mark_anchor;                   /* from the top of the scrollback */
    int mark_disptop, mark_sblines;    /* the view the jump left */

    /* KiTTY: the failed commands' lines in the scrollback, for the mark
     * strip (term_failed_marks). fm_lines holds absolute line numbers,
     * sorted: fm_base is the absolute number of scrollback entry 0 and
     * grows as lines are evicted from the top. fm_rebuild asks for a scan
     * of the whole scrollback (after term_size), done at most every 250 ms.
     * Unconditional storage, same ODR reason as everything above. */
    int *fm_lines;
    int fm_count;
    size_t fm_size;
    int fm_base;
    bool fm_rebuild;
    unsigned long fm_rebuild_not_before;

    /* KiTTY: where each typed command starts (133;B): the column, which the
     * line bit LATTR_INPUT cannot hold. Sorted by absolute line number in
     * the fm_* numbering (fm_base + scrollback index; a screen row y is
     * fm_base + scrollback count + y); entries below fm_base are dropped as
     * they are met. A miss falls back to column 0 of the LATTR_INPUT line.
     * Unconditional storage, same ODR reason as everything above. */
    struct kitty_input_mark { int line, col; } *im_marks;
    int im_count;
    size_t im_size;

    /* KiTTY: the prompt line a failure (133;D with an exit code above 0)
     * marks, in the same numbering. prompt_rec: TERM_PROMPT_UNKNOWN (one
     * search on the next failure), _LINE (prompt_abs, set by 133;A or by
     * that search), _NONE (searched, no prompt line). mark_searches counts
     * the searches (the tests). Unconditional storage, same ODR reason. */
    int prompt_abs;
    int prompt_rec;
    unsigned long mark_searches;

    /* KiTTY: the host's OSC 3008 contexts (kitty/kitty_ctx3008.c,
     * kitty_osc.c term_osc3008), created on first use. The ordinary resets
     * leave it alone; a new connection clears it (term_ctx3008_reset).
     * Unconditional storage, same ODR reason as everything above. */
    struct CtxStack *ctx3008;
    /* KiTTY: the context user changed (term_user_changed): frame, tint
     * and switch notice at the next screen update. ctx_notice: the switch
     * notice of the last switch to root or another user since the last
     * update (NULL: none), ctx_notice_as its CtxAs. Taken by
     * term_ctx3008_take_notice. Unconditional storage, same ODR reason. */
    bool win_user_pending;
    char *ctx_notice;
    int ctx_notice_as;
    /* KiTTY: the host names two signals of the shell carried
     * (kitty_osc.c term_hostsig_*), for OSC 8 file:// links (kitty_xfer.c):
     * the window titles of the form user@host (OSC 0, 2, 21 - read whether
     * or not remote titles are shown) and OSC 1337 RemoteHost=. The first
     * one after the connection began and the latest; "" = none yet. A new
     * connection clears them (term_hostsig_reset). Unconditional storage,
     * same ODR reason as above. */
    char hs_title_first[256], hs_title_now[256];
    char hs_rh_first[256], hs_rh_now[256];
    /* KiTTY: the scrollback search (terminal/kitty_search.c); NULL when
     * nobody searches. Unconditional storage, same ODR reason as above. */
    struct kitty_search *search;

    char id_string[1024];

    unsigned char *tabs;

    enum {
        TOPLEVEL,
        SEEN_ESC,
        SEEN_CSI,
        SEEN_OSC,
        SEEN_OSC_W,

        DO_CTRLS,

        SEEN_OSC_P,
        OSC_STRING, OSC_MAYBE_ST, OSC_MAYBE_ST_UTF8,
        VT52_ESC,
        VT52_Y1,
        VT52_Y2,
        VT52_FG,
        VT52_BG
    } termstate;

    enum {
        NO_SELECTION, ABOUT_TO, DRAGGING, SELECTED
    } selstate;
    enum {
        LEXICOGRAPHIC, RECTANGULAR
    } seltype;
    enum {
        SM_CHAR, SM_WORD, SM_LINE
    } selmode;
    pos selstart, selend, selanchor;

    short wordness[256];

    /* Mask of attributes to pay attention to when painting. */
    int attr_mask;

    wchar_t *paste_buffer;
    size_t paste_len, paste_pos;

    Backend *backend;

    Ldisc *ldisc;

    TermWin *win;

    LogContext *logctx;

    struct unicode_data *ucsdata;

    unsigned long last_graphic_char;

    /*
     * We maintain a full copy of a Conf here, not merely a pointer
     * to it. That way, when we're passed a new one for
     * reconfiguration, we can check the differences and adjust the
     * _current_ setting of (e.g.) auto wrap mode rather than only
     * the default.
     */
    Conf *conf;

    /*
     * GUI implementations of seat_output call term_out, but it can
     * also be called from the ldisc if the ldisc is called _within_
     * term_out. So we have to guard against re-entrancy - if
     * seat_output is called recursively like this, it will simply add
     * data to the end of the buffer term_out is in the process of
     * working through.
     */
    bool in_term_out;

    /*
     * We don't permit window updates too close together, to avoid CPU
     * churn pointlessly redrawing the window faster than the user can
     * read. So after an update, we set window_update_cooldown = true
     * and schedule a timer to reset it to false. In between those
     * times, window updates are not performed, and instead we set
     * window_update_pending = true, which will remind us to perform
     * the deferred redraw when the cooldown period ends and
     * window_update_cooldown is reset to false.
     */
    bool window_update_pending, window_update_cooldown;
    long window_update_cooldown_end;

    /*
     * Track pending blinks and tblinks. Also cache the cursor-blink
     * period, since on Windows finding it out involves a perceptibly
     * slow system call (at least if you do it on all terminal output).
     */
    bool tblink_pending, cblink_pending;
    long next_tblink, next_cblink;
    int cblink_delay;

    /*
     * These are buffers used by the bidi and Arabic shaping code.
     */
    termchar *ltemp;
    int ltemp_size;
    bidi_char *wcFrom, *wcTo;
    int wcFromTo_size;
    struct bidi_cache_entry *pre_bidi_cache, *post_bidi_cache;
    size_t bidi_cache_size;

    /*
     * Current trust state, used to annotate every line of the
     * terminal that a graphic character is output to.
     */
    bool trusted;

    /*
     * We copy a bunch of stuff out of the Conf structure into local
     * fields in the Terminal structure, to avoid the repeated
     * tree234 lookups which would be involved in fetching them from
     * the former every time.
     */
    bool ansi_colour;
    strbuf *answerback;
    bool no_arabicshaping;
    int beep;
    bool bellovl;
    int bellovl_n;
    int bellovl_s;
    int bellovl_t;
    bool no_bidi;
    bool bksp_is_delete;
    bool blink_cur;
    bool blinktext;
    bool cjk_ambig_wide;
    int conf_height;
    int conf_width;
    bool crhaslf;
    bool erase_to_scrollback;
    /* KiTTY: re-wrap the lines when the width changes (CONF_rewrap_on_resize,
     * terminal/kitty_reflow.c). Unconditional storage, the ODR reason above. */
    bool rewrap;
    /* KiTTY: the older scrollback rows the last width change left for the
     * timer (kitty_reflow_step): where they end, as an absolute line number
     * (gfx_sb_base + index), 0 when none; rf_due the timer's own tick. */
    long rf_pend;
    unsigned long rf_due;
    /* KiTTY: the window frame is being dragged (term_set_dragging): a
     * resize at a rest re-wraps the screen and two screens above it only,
     * the older rows wait for the end of the drag. */
    bool rf_dragging;
    int funky_type, sharrow_type;
    bool lfhascr;
    bool logflush;
    int logtype;
    bool mouse_override;
    bool nethack_keypad;
    bool no_alt_screen;
    bool no_applic_c;
    bool no_applic_k;
    bool no_dbackspace;
    bool no_mouse_rep;
    bool no_remote_charset;
    bool no_remote_resize;
    bool no_remote_wintitle;
    bool no_remote_clearscroll;
    bool rawcnp;
    bool utf8linedraw;
    bool rect_select;
    int remote_qtitle_action;
    int rxvt_homeend;               /* HOMEEND_* */
    bool scroll_on_disp;
#ifdef MOD_PERSO
    /* Grace period after a resize: while it runs, display activity does
     * not reset a scrolled-back view even with scroll_on_disp on, so the
     * redraw the remote side sends for the new size leaves the view put. */
    bool resize_grace;
    unsigned long resize_grace_since;
#endif
    bool scroll_on_key;
    bool xterm_256_colour;
    bool true_colour;

    wchar_t *last_selected_text;
    int *last_selected_attr;
    truecolour *last_selected_tc;
    size_t last_selected_len;
    int mouse_select_clipboards[N_CLIPBOARDS];
    int n_mouse_select_clipboards;
    int mouse_paste_clipboard;

    char *window_title, *icon_title;
    int wintitle_codepage, icontitle_codepage;
#ifdef MOD_PERSO
    /*
     * KiTTY: window_title / icon_title above are the SHOWN titles, computed
     * by term_titles_compute() from these and set nowhere else:
     *   cfg_title       the expanded configured title (CONF_wintitle), or the
     *                   expanded window-only title when one is set
     *   cfg_icon_title  the expanded configured icon title
     *                   (CONF_win_icon_title), else cfg_title
     *   host_title      the title the host set last (OSC 0, 2, 21) and
     *   host_icon_title its icon title (OSC 0, 1); NULL before the first
     *   wonly_title     the window-only title as given (-title, /title), not
     *                   expanded; NULL = none. Never in the conf, never saved.
     *   title_hostname  the host name the titles are expanded with
     * The configured titles are in DEFAULT_CODEPAGE, the host titles in the
     * line codepage they arrived in.
     */
    char *cfg_title, *cfg_icon_title;
    char *host_title, *host_icon_title;
    int host_title_codepage, host_icon_title_codepage;
    char *wonly_title;
    char *title_hostname;
#endif
    bool minimised;

    BidiContext *bidi_ctx;

    /* Multi-layered colour palette. The colours from Conf (plus the
     * default xterm-256 ones that don't have Conf ids at all) have
     * lowest priority, followed by platform overrides if any,
     * followed by escape-sequence overrides during the session. */
    struct term_subpalette {
        rgb values[OSC4_NCOLOURS];
        bool present[OSC4_NCOLOURS];
    } subpalettes[3];
#define SUBPAL_CONF 0
#define SUBPAL_PLATFORM 1
#define SUBPAL_SESSION 2

    /* The composite palette that we make out of the above */
    rgb palette[OSC4_NCOLOURS];

    unsigned winpos_x, winpos_y, winpixsize_x, winpixsize_y;

    /*
     * Assorted 'pending' flags for ancillary window changes performed
     * in term_update. Generally, to trigger one of these operations,
     * you set the pending flag and/or the parameters here, then call
     * term_schedule_update.
     */
    bool win_move_pending;
    int win_move_pending_x, win_move_pending_y;
    bool win_zorder_pending;
    bool win_zorder_top;
    bool win_minimise_pending;
    bool win_minimise_enable;
    bool win_maximise_pending;
    bool win_maximise_enable;
    bool win_title_pending, win_icon_title_pending;
    /* KiTTY: the program-status marker of the title changed
     * (term_title_marker_changed). Unconditional storage, same ODR reason
     * as the KiTTY++ fields above. */
    bool win_title_marker_pending;
    /* KiTTY: the taskbar progress bar changed (term_taskbar_changed).
     * Unconditional storage, same ODR reason. */
    bool win_taskbar_pending;
    /* KiTTY: the job panel changed (term_panel_changed). Unconditional
     * storage, same ODR reason. */
    bool win_panel_pending;
    /* KiTTY: the OSC 3008 chain or the screen changed for the breadcrumb
     * (term_crumb_changed). Unconditional storage, same ODR reason. */
    bool win_crumb_pending;
    bool win_pointer_shape_pending;
    bool win_pointer_shape_raw;
    bool win_refresh_pending;
    bool win_scrollbar_update_pending;
    bool win_palette_pending;
    unsigned win_palette_pending_min, win_palette_pending_limit;

    /*
     * Unlike the rest of the above 'pending' flags, the one for
     * window resizing has to be more complicated, because it's very
     * likely that a server sending a window-resize escape sequence is
     * going to follow it up immediately with further terminal output
     * that draws a full-screen application expecting the terminal to
     * be the new size.
     *
     * So, once we've requested a window resize from the TermWin, we
     * have to stop processing terminal data until we get back the
     * notification that our window really has changed size (or until
     * we find out that it's not going to).
     *
     * Hence, window resizes go through a small state machine with two
     * different kinds of 'pending'. NEED_SEND is the state where
     * we've received an escape sequence asking for a new size but not
     * yet sent it to the TermWin via win_request_resize; AWAIT_REPLY
     * is the state where we've sent it to the TermWin and are
     * expecting a call back to term_size().
     *
     * So _both_ of those 'pending' states inhibit terminal output
     * processing.
     *
     * (Hence, once we're in either state, we should never handle
     * another resize sequence, so the only possible path through this
     * state machine is to get all the way back to the ground state
     * before doing anything else interesting.)
     */
    enum {
        WIN_RESIZE_NO, WIN_RESIZE_NEED_SEND, WIN_RESIZE_AWAIT_REPLY
    } win_resize_pending;
    int win_resize_pending_w, win_resize_pending_h;

    /*
     * Indicates whether term_get_userpass_input is currently using
     * the terminal to present a password prompt or similar, and if
     * so, whether it's overridden the terminal into UTF-8 mode.
     */
    struct term_userpass_state *userpass_state;
    bool userpass_utf8_override;

    /* Input method state. */
    termline *preedit_termline;
};

static inline bool in_utf(Terminal *term)
{
    return (term->utf ||
            term->ucsdata->line_codepage == CP_UTF8 ||
            (term->userpass_state && term->userpass_utf8_override));
}

unsigned long term_translate(
    Terminal *term, term_utf8_decode *utf8, unsigned char c);
static inline int term_char_width(Terminal *term, unsigned int c)
{
    return term->cjk_ambig_wide ? mk_wcwidth_cjk(c) : mk_wcwidth(c);
}

/*
 * UCSINCOMPLETE is returned from term_translate if it's successfully
 * absorbed a byte but not emitted a complete character yet.
 * UCSTRUNCATED indicates a truncated multibyte sequence (so the
 * caller emits an error character and then calls term_translate again
 * with the same input byte). UCSINVALID indicates some other invalid
 * multibyte sequence, such as an overlong synonym, or a standalone
 * continuation byte, or a completely illegal thing like 0xFE. These
 * values are not stored in the terminal data structures at all.
 */
#define UCSINCOMPLETE 0x8000003FU    /* '?' */
#define UCSTRUNCATED  0x80000021U    /* '!' */
#define UCSINVALID    0x8000002AU    /* '*' */

/*
 * Maximum number of combining characters we're willing to store in a
 * character cell. Our linked-list data representation permits an
 * unlimited number of these in principle, but if we allowed that in
 * practice then it would be an easy DoS to just squirt a squillion
 * identical combining characters to someone's terminal and cause
 * their PuTTY or pterm to consume lots of memory and CPU pointlessly.
 *
 * The precise figure of 32 is more or less arbitrary, but one point
 * supporting it is UAX #15's comment that 30 combining characters is
 * "significantly beyond what is required for any linguistic or
 * technical usage".
 */
#define CC_LIMIT 32

/* ----------------------------------------------------------------------
 * Helper functions for dealing with the small 'pos' structure.
 */

static inline bool poslt(pos p1, pos p2)
{
    if (p1.y != p2.y)
        return p1.y < p2.y;
    return p1.x < p2.x;
}

static inline bool posle(pos p1, pos p2)
{
    if (p1.y != p2.y)
        return p1.y < p2.y;
    return p1.x <= p2.x;
}

static inline bool poseq(pos p1, pos p2)
{
    return p1.y == p2.y && p1.x == p2.x;
}

static inline int posdiff_fn(pos p1, pos p2, int cols)
{
    return (p1.y - p2.y) * (cols+1) + (p1.x - p2.x);
}

/* Convenience wrapper on posdiff_fn which uses the 'Terminal *term'
 * that more or less every function in terminal.c will have in scope.
 * For safety's sake I include a TYPECHECK that ensures it really is a
 * structure pointer of the right type. */
#define GET_TERM_COLS TYPECHECK(term == (Terminal *)0, term->cols)
#define posdiff(p1,p2) posdiff_fn(p1, p2, GET_TERM_COLS)

/* Product-order comparisons for rectangular block selection. */

static inline bool posPle(pos p1, pos p2)
{
    return p1.y <= p2.y && p1.x <= p2.x;
}

static inline bool posPle_left(pos p1, pos p2)
{
    /*
     * This function is used for checking whether a given character
     * cell of the terminal ought to be highlighted as part of the
     * selection, by comparing with term->selend. term->selend stores
     * the location one space to the right of the last highlighted
     * character. So we want to highlight the characters that are
     * less-or-equal (in the product order) to the character just left
     * of p2.
     *
     * (Setting up term->selend that way was the easiest way to get
     * rectangular selection working at all, in a code base that had
     * done lexicographic selection the way I happened to have done
     * it.)
     */
    return p1.y <= p2.y && p1.x < p2.x;
}

static inline bool incpos_fn(pos *p, int cols)
{
    if (p->x == cols) {
        p->x = 0;
        p->y++;
        return true;
    }
    p->x++;
    return false;
}

static inline bool decpos_fn(pos *p, int cols)
{
    if (p->x == 0) {
        p->x = cols;
        p->y--;
        return true;
    }
    p->x--;
    return false;
}

/* Convenience wrappers on incpos and decpos which use term->cols
 * (similarly to posdiff above), and also (for mild convenience and
 * mostly historical inertia) let you leave off the & at every call
 * site. */
#define incpos(p) incpos_fn(&(p), GET_TERM_COLS)
#define decpos(p) decpos_fn(&(p), GET_TERM_COLS)

struct TermLineEditorCallbackReceiverVtable {
    void (*to_terminal)(TermLineEditorCallbackReceiver *rcv, ptrlen data);
    void (*to_backend)(TermLineEditorCallbackReceiver *rcv, ptrlen data);
    void (*special)(TermLineEditorCallbackReceiver *rcv,
                    SessionSpecialCode code, int arg);
    void (*newline)(TermLineEditorCallbackReceiver *rcv);
};
struct TermLineEditorCallbackReceiver {
    const TermLineEditorCallbackReceiverVtable *vt;
};
TermLineEditor *lineedit_new(Terminal *term, unsigned flags,
                             TermLineEditorCallbackReceiver *receiver);
void lineedit_free(TermLineEditor *le);
void lineedit_input(TermLineEditor *le, char ch, bool dedicated);
void lineedit_modify_flags(TermLineEditor *le, unsigned clr, unsigned flip);
void lineedit_send_line(TermLineEditor *le);

/*
 * Flags controlling the behaviour of TermLineEditor.
 */
#define LINEEDIT_FLAGS(X) \
    X(LE_INTERRUPT)           /* pass SS_IP back to client on ^C */ \
    X(LE_SUSPEND)             /* pass SS_SUSP back to client on ^Z */ \
    X(LE_ABORT)               /* pass SS_ABORT back to client on ^\ */ \
    X(LE_EOF_ALWAYS)          /* pass SS_EOF to client on *any* ^D \
                               * (not just if the line buffer is empty) */ \
    X(LE_ESC_ERASES)          /* make ESC erase the line, as well as ^U */ \
    X(LE_CRLF_NEWLINE)        /* interpret manual ^M^J the same as Return */ \
    /* end of list */
enum {
    #define ALLOCATE_BIT_POSITION(flag) flag ## _bitpos,
    LINEEDIT_FLAGS(ALLOCATE_BIT_POSITION)
    #undef ALLOCATE_BIT_POSITION
};
enum {
    #define DEFINE_FLAG_BIT(flag) flag = 1 << flag ## _bitpos,
    LINEEDIT_FLAGS(DEFINE_FLAG_BIT)
    #undef DEFINE_FLAG_BIT
};

termline *term_get_line(Terminal *term, int y);
void term_release_line(termline *line);

#ifdef MOD_PERSO
/* KiTTY scroll by moving pixels (terminal.c): set by a front end that can
 * move the pixels of display rows top..bot by `lines` rows (positive = up)
 * inside the frame do_paint is drawing. Returns false when it did not move
 * them (then nothing is assumed moved). NULL = never. */
extern bool (*kitty_term_scroll_hook)(TermWin *win, int top, int bot, int lines);

/* KiTTY cursor layer (term_set_cursor_layer): set by a front end that
 * blinks the cursor itself. half = one blink period in ms, a new cycle
 * starting now (shown; opaque and fading when `ease`), 0 = steady. */
extern void (*kitty_cursor_blink_hook)(TermWin *win, int half, bool ease);

/* KiTTY OSC 8: the URI a cell's link handle stands for, or NULL when the
 * handle is 0 or its slot has been reused since. The string belongs to the
 * terminal and is valid until the next output is processed. */
const char *term_link_uri(Terminal *term, unsigned int link);

/* KiTTY OSC 3008: the contexts the host has opened (NULL before the first
 * one; kitty/kitty_ctx3008.h), and their end when a new connection starts:
 * the far end's hangup never reaches the client, so the window clears them
 * where the next connection begins (window.c start_backend). */
/* KiTTY: the program-status marker of the title changed
 * (kitty/kitty_hostnotify.c): the title is decorated again at the next
 * update, as a title change of the host (OSC 0/2) is. A burst of reports
 * gives at most one title change per update. */
void term_title_marker_changed(Terminal *term);
/* KiTTY: the taskbar progress bar changed (OSC 9;4, program status;
 * kitty/kitty_hostnotify.c): applied at the next update, at most once
 * per update. */
void term_taskbar_changed(Terminal *term);
/* KiTTY: the job panel of the program status changed (OSC 7501;
 * kitty/kitty_psoverlay.c): drawn at the next update, at most once per
 * update. */
void term_panel_changed(Terminal *term);
/* KiTTY: the OSC 3008 breadcrumb (kitty/kitty_ctxcrumb.c) follows the
 * chain at the next update, at most once per update. */
void term_crumb_changed(Terminal *term);
void term_user_changed(Terminal *term);

#define TERM_PROMPT_UNKNOWN 0
#define TERM_PROMPT_LINE    1
#define TERM_PROMPT_NONE    2

struct CtxStack;
const struct CtxStack *term_ctx3008(Terminal *term);
void term_ctx3008_reset(Terminal *term);
/* the switch notice of the last switch since the last screen update (the
 * caller frees it), NULL for none; *as: its CtxAs */
char *term_ctx3008_take_notice(Terminal *term, int *as);
/* the alternate screen came or went (swap_screen), and whether it is shown:
 * the breadcrumb hides while a full-screen program has it */
void term_ctx3008_screen_swapped(Terminal *term);
bool term_alt_screen_shown(Terminal *term);

/* KiTTY: the host names of the shell's signals (Terminal hs_*): which =
 * TERM_HS_TITLE (window titles user@host) or TERM_HS_REMOTEHOST (OSC 1337
 * RemoteHost=), the first after the connection began and the latest ("" =
 * none). term_hostsig_title: a title from the host (do_osc), whether or not
 * it is shown. term_hostsig_reset: a new connection (window.c
 * start_backend). */
enum { TERM_HS_TITLE, TERM_HS_REMOTEHOST };
void term_hostsig(Terminal *term, int which, const char **first,
                  const char **now);
void term_hostsig_title(Terminal *term, const char *title);
void term_hostsig_reset(Terminal *term);

/* KiTTY: search the scrollback (Ctrl+Shift+F, terminal/kitty_search.c).
 * The find bar opens / closes the search, hands over the text (UTF-16) on
 * every change, moves Up (dir < 0, older) and Down, jumps to the first or
 * last hit, reads the counter and the strip's marks, and the text it was
 * last closed with. kitty_search_forget: a key in the terminal after the
 * bar closed drops the hit it left lit. */
enum { KS_STATE_IDLE, KS_STATE_SEARCHING, KS_STATE_DONE, KS_STATE_NOT_AVAILABLE };
/* KiTTY: the window frame is being dragged (windows/window.c: from
 * WM_ENTERSIZEMOVE to WM_EXITSIZEMOVE). Meanwhile a resize re-wraps only
 * what is near the screen (terminal/kitty_reflow.c); at the end the rest. */
void term_set_dragging(Terminal *term, bool on);
void term_search_open(Terminal *term);
void term_search_close(Terminal *term);
void term_search_set(Terminal *term, const wchar_t *text);
void term_search_case(Terminal *term, bool always);
bool term_search_has_capital(const wchar_t *text);
int term_search_move(Terminal *term, int dir);
int term_search_jump(Terminal *term, int dir);
int term_search_text(Terminal *term, wchar_t *out, int size);
int term_search_status(Terminal *term, int *cur, int *total);
int term_search_marks(Terminal *term, int *out, int max, int *cur_out);
bool term_search_active(Terminal *term);
void kitty_search_forget(Terminal *term);
#endif

#if defined(MOD_PERSO) && defined(KITTY_TEST_HOOKS)
/* KiTTY test hooks, compiled only into test/test_textrun.c's build (the
 * define is set on that target alone): in every other build these switches
 * are constants and the function does not exist.
 *
 * true switches the plain-text fast path in term_out() off, so the
 * differential test can run the ordinary path on the same input. */
extern bool term_textrun_off;
/* The same for deferred scrollback compression: true compresses every
 * scrolled-off line at once, as upstream does; term_sb_compact_now()
 * compresses whatever is still waiting. Both for test/test_textrun.c. */
extern bool term_sbdefer_off;
void term_sb_compact_now(Terminal *term);
/* The rows a width change re-wraps at once and per timer tick after it
 * (terminal/kitty_reflow.c): small in test/test_reflow.c, so the timer's
 * part runs on little text. */
extern int kitty_rf_sync_rows, kitty_rf_slice_rows;
#endif

#ifdef MOD_FAR2L
/* KiTTY far2l key and mouse events: the window forwarded a paste gesture
 * (Ctrl+V, Shift+Ins, middle button) to far2l as an event. Stamps
 * far2l_paste_gesture_tick. */
void term_far2l_paste_gesture(Terminal *term);
#endif

/* KiTTY: the answer to DA1 (CSI c) and DECID (ESC Z): the one CSI 50 set,
 * else with ReportVT220 on ESC [ ? 62 ; <attributes> c built from this
 * session (term_da1_attributes), else id_string (ESC [ ? 6 c). Not
 * guarded: the upstream query handlers call it in every build; without
 * MOD_PERSO it is id_string, as upstream. */
const char *term_da1_answer(Terminal *term);
#ifdef MOD_PERSO
/* KiTTY: the cursor shape to draw (CURSOR_BLOCK, ...): the one a program set
 * with DECSCUSR, else the session's, which the caller passes in (the front
 * end caches CONF_cursor_type). WYULCURM's big cursor still wins over both
 * in the front end. */
static inline int term_cursor_type(Terminal *term, int session_type)
{
    switch (term->decscusr) {
      case 1: case 2: return CURSOR_BLOCK;
      case 3: case 4: return CURSOR_UNDERLINE;
      case 5: case 6: return CURSOR_VERTICAL_LINE;
    }
    return session_type;
}
/* KiTTY: Ease blinking - how much of the cursor (text = false) or of the
 * blinking text (text = true) the front end draws, 0..255. 255 whenever
 * nothing fades. */
static inline int term_blink_level(Terminal *term, bool text)
{
    if (text)
        return term->tfade_run ? term->tfade : 255;
    return term->cfade_run ? term->cfade : 255;
}
/* KiTTY: the DA1 attributes this session really has ("1;4;22;52") */
void term_da1_attributes(Terminal *term, char *buf, size_t size);
#endif

#endif
