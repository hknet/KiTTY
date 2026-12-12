/*
 * controls.c: routines to self-manage the controls in a dialog
 * box.
 */

/*
 * Possible TODO in new cross-platform config box stuff:
 *
 *  - When lining up two controls alongside each other, I wonder if
 *    we could conveniently arrange to centre them vertically?
 *    Particularly ugly in the current setup is the `Add new
 *    forwarded port:' static next to the rather taller `Remove'
 *    button.
 */

#include <assert.h>
#include <ctype.h>

#include "putty.h"
#include "misc.h"
#include "dialog.h"
#include "../kitty/kitty_theme.h"   /* the panel title is drawn by hand */

#include <commctrl.h>
#include "../kitty/kitty_msgbox.h"   /* themed MessageBox routing */
#include "../kitty/kitty_text.h"     /* KiTTY: the folder row's button label */
#include "kitty_gui.h"

/* KiTTY: a configuration-box control lives either on the dialog (the button
 * row) or in the panel host (everything in a panel) - windows/dialog.c. */
/*
 * KiTTY: the panel host, and the lookup that belongs to it.
 *
 * Defined HERE rather than in dialog.c because kittygen links controls.c and
 * not dialog.c: a configuration-box control lives either in the host (any
 * panel control) or on the dialog itself (the button row), and every binary
 * that lays controls out needs to be able to ask which.
 *
 * NULL in kittygen and in any other user of these helpers, where the lookup
 * simply falls through to the dialog - which is what it always did.
 */
HWND kitty_cfg_panel_host = NULL;

/*
 * Which WINDOW owns a control id - the host or the dialog.
 *
 * For the helpers that take a parent and an id rather than a window, such as
 * GetDlgItemText_alloc. Handing them the dialog for a panel control returns
 * nothing at all, which is how a saved session came back with TermWidth=0,
 * TermHeight=0 and PortNumber=0 while the strings survived: the numbers are
 * read through that path.
 */
/*
 * ...but ONLY for the dialog the host belongs to.
 *
 * kitty_cfg_panel_host is one global, and other dialogs are built from the
 * same portable control layer with the SAME id base (IDCX_PANELBASE): the
 * host-CA pop-up is one. Consulting the host for whoever asks therefore sent
 * that pop-up's lookups into the configuration box's panel, and its refresh
 * wrote its values into the box's controls - a stray "22" from the Session
 * panel's port field appearing on the CA panel, and the pop-up's own check
 * boxes left unset because the writes went elsewhere.
 *
 * The host is only ever a child of the configuration box, so that parent test
 * is exactly the question "is this dialog the one that owns it".
 */
static bool kitty_cfg_host_is_for(HWND dlg)
{
    return kitty_cfg_panel_host && dlg &&
        GetParent(kitty_cfg_panel_host) == dlg;
}

/*
 * A panel control by id. The controls sit one level down, in the container
 * of their panel (IDD_PANEL), so the lookup tries each container in turn:
 * GetDlgItem finds direct children only.
 */
HWND kitty_cfg_host_item(int id)
{
    if (!kitty_cfg_panel_host)
        return NULL;
    for (HWND c = GetWindow(kitty_cfg_panel_host, GW_CHILD); c;
         c = GetWindow(c, GW_HWNDNEXT)) {
        HWND h = GetDlgItem(c, id);
        if (h)
            return h;
    }
    return NULL;
}

static HWND kitty_cfg_owner(HWND dlg, int id)
{
    HWND h = kitty_cfg_host_is_for(dlg) ? kitty_cfg_host_item(id) : NULL;
    return h ? GetParent(h) : dlg;
}

HWND kitty_cfg_item(HWND dlg, int id)
{
    HWND h = NULL;
    if (kitty_cfg_host_is_for(dlg))
        h = kitty_cfg_host_item(id);
    if (!h)
        h = GetDlgItem(dlg, id);
    return h;
}

/*
 * ROW GEOMETRY, in dialog units, for Segoe UI 9.
 *
 * This is the single place the configuration box's layout lives: every panel
 * is built from the helpers below, so these heights decide how every row in
 * every panel looks. kittygen's main window is built from them too.
 *
 * They are NOT the old 8pt shell-font numbers scaled. A dialog unit follows
 * the font, and the controls do not all follow it the same way, so these were
 * measured rather than calculated:
 *
 *   EDITHEIGHT 11   A single-line edit draws its text at the TOP of its box,
 *                   never centred in it, so the box has to BE one line. Give
 *                   it 12 and the text sits against the top border with a gap
 *                   underneath it.
 *   COMBOHEIGHT 14  A closed combo sizes itself from the font and IGNORES the
 *                   height in the template. 14 is what it actually becomes;
 *                   any other number here only misleads the next reader and
 *                   misaligns whatever shares its row.
 *   STATICHEIGHT 9  One line of Segoe UI 9. Where a label shares a row with a
 *                   taller control it takes THAT control's height plus
 *                   SS_CENTERIMAGE instead - see staticedit_internal - which
 *                   is what actually puts a mixed row on one line.
 *
 * Change the dialog font and every one of these must be re-measured. The
 * check is not arithmetic - render a panel and look at it:
 * kitty.exe -cfgpanel <path> -demo-config-box <file>
 */
/*
 * The gap between rows. Two, not three, for the same reason CHECKBOXGAP is
 * two: at the old 8pt font a row was height + gap, and carrying the old gap
 * over to a font whose rows are ~15% taller spends the increase twice - once
 * on the row and again on the space after it. Every panel read as a list of
 * unrelated lines rather than a form.
 *
 * This is the one constant that moves EVERY panel, so it is also the one to
 * re-check by eye after changing: kitty.exe -cfgpanel <path>
 * -demo-config-box <file>, and compare against the same panel before.
 */
#define GAPBETWEEN 2
#define GAPWITHIN 1
#define GAPXBOX 7
#define GAPYBOX 4
#define DLGWIDTH 168
#define STATICHEIGHT 9
#define TITLEHEIGHT 12
#define CHECKBOXHEIGHT 9
#define RADIOHEIGHT 9
/*
 * The gap between STACKED booleans, which is deliberately tighter than
 * GAPBETWEEN. A checkbox row is height + gap: at the old font that was 8 + 3
 * = 11 units, and simply carrying the 3 over made it 13 - so the space
 * between two checkboxes grew by 44% for a font that grew 15%, and a column
 * of them read as a list of unrelated things. Related switches belong closer
 * together than separate groups do.
 */
#define CHECKBOXGAP 2
#define EDITHEIGHT 10
#define LISTHEIGHT 10
#define LISTINCREMENT 9
#define COMBOHEIGHT 14
#define PUSHBTNHEIGHT 14
/* A button that shares a row with a label (staticbtn, static2btn): the
 * 23 px Windows standard at Segoe UI 9 is 12 units, and 14 made those
 * rows 16 units apart - a visible spread next to 11-unit checkbox rows
 * (kittygen's Actions box). The free-standing buttons of a
 * dialog's bottom row keep PUSHBTNHEIGHT. */
#define STATICBTNHEIGHT 12
#define PROGBARHEIGHT 14

DECL_WINDOWS_FUNCTION(static, void, InitCommonControls, (void));
DECL_WINDOWS_FUNCTION(static, BOOL, MakeDragList, (HWND));
DECL_WINDOWS_FUNCTION(static, int, LBItemFromPt, (HWND, POINT, BOOL));
DECL_WINDOWS_FUNCTION(static, void, DrawInsert, (HWND, HWND, int));

void init_common_controls(void)
{
    HMODULE comctl32_module = load_system32_dll("comctl32.dll");
    GET_WINDOWS_FUNCTION(comctl32_module, InitCommonControls);
    GET_WINDOWS_FUNCTION(comctl32_module, MakeDragList);
    GET_WINDOWS_FUNCTION(comctl32_module, LBItemFromPt);
    GET_WINDOWS_FUNCTION(comctl32_module, DrawInsert);
    p_InitCommonControls();
}

void ctlposinit(struct ctlpos *cp, HWND hwnd,
                int leftborder, int rightborder, int topborder)
{
    RECT r, r2;
    cp->hwnd = hwnd;
    cp->font = SendMessage(hwnd, WM_GETFONT, 0, 0);
    cp->ypos = topborder;
    GetClientRect(hwnd, &r);
    r2.left = r2.top = 0;
    r2.right = 4;
    r2.bottom = 8;
    MapDialogRect(hwnd, &r2);
    cp->dlu4inpix = r2.right;
    cp->width = (r.right * 4) / (r2.right) - 2 * GAPBETWEEN;
    cp->xoff = leftborder;
    cp->width -= leftborder + rightborder;
}

/*
 * KiTTY: while the panel cache builds a panel in the BACKGROUND, its controls
 * must never be visible for even one dispatch. They used to be created visible
 * and hidden immediately afterwards, which is invisible on screen (the dialog's
 * redraw is off) but not to the mouse: Windows re-evaluates the cursor when a
 * window appears under the pointer, so every warm-up tick flickered the arrow
 * to an I-beam or a resize cursor wherever the pointer happened to rest.
 * Created hidden instead; the show-time ShowWindow makes them visible.
 */
bool kitty_cfg_create_hidden = false;

/*
 * KiTTY: while a config-box panel is laid out WIDER than the template,
 * basew_du holds the content width (in dialog units) the same panel would
 * have at the template size, and fullw_du the content width it is being
 * laid out at now. Zero when the box is at the template size, so the rule
 * below stays out of the way there.
 */
int kitty_cfg_btn_basew_du = 0;
int kitty_cfg_btn_fullw_du = 0;

HWND doctl(struct ctlpos *cp, RECT r, const char *wclass, int wstyle,
           int exstyle, const char *wtext, int wid)
{
    HWND ctl;
    if (kitty_cfg_create_hidden)
        wstyle &= ~WS_VISIBLE;
    /*
     * Note nonstandard use of RECT. This is deliberate: by
     * transforming the width and height directly we arrange to
     * have all supposedly same-sized controls really same-sized.
     */

    /*
     * KiTTY: a push button does not grow with the panel. When a panel is
     * laid out wider than the template, only a button spanning the FULL
     * content width keeps following it; every other push button is held at
     * the width the template layout gives it - a Save button half the box
     * wide is not a bigger target, just a stranger one. A button sitting on
     * the panel's right edge gives the difference back on its left side, so
     * it stays right-aligned at its natural width.
     */
    if (kitty_cfg_btn_basew_du > 0 &&
        kitty_cfg_btn_fullw_du > kitty_cfg_btn_basew_du &&
        !strcmp(wclass, "BUTTON") &&
        (wstyle & 0xF) <= BS_DEFPUSHBUTTON) {
        /* Full width includes full width INSIDE A GROUP BOX: beginbox()
         * insets its ctlpos by 2*GAPXBOX, so a button spanning the whole
         * box measures that much under the panel's width and used to be
         * clamped - the workplace Switch-on button stopped following the
         * window. The allowance is exactly the box inset, so a button in
         * a 50% column stays held at its template width (cp->width would
         * NOT do: a column's ctlpos is its own "container" and would set
         * the session list's Delete/Del folder growing again). */
        bool fullwidth =
            r.right >= kitty_cfg_btn_fullw_du - 2 * GAPXBOX - 4;
        if (!fullwidth) {
            int neww = MulDiv(r.right, kitty_cfg_btn_basew_du,
                              kitty_cfg_btn_fullw_du);
            if (cp->xoff + r.left + r.right >=
                kitty_cfg_btn_fullw_du + GAPBETWEEN - 4)
                r.left += r.right - neww;   /* right edge stays put */
            r.right = neww;
        }
    }

    r.left += cp->xoff;
    MapDialogRect(cp->hwnd, &r);

    /*
     * We can pass in cp->hwnd == NULL, to indicate a dry run
     * without creating any actual controls.
     */
    if (cp->hwnd) {
        ctl = CreateWindowEx(exstyle, wclass, wtext, wstyle,
                             r.left, r.top, r.right, r.bottom,
                             cp->hwnd, (HMENU)(ULONG_PTR)wid, hinst, NULL);
        SendMessage(ctl, WM_SETFONT, cp->font, MAKELPARAM(true, 0));

        if (!strcmp(wclass, "LISTBOX")) {
            /*
             * Bizarre Windows bug: the list box calculates its
             * number of lines based on the font it has at creation
             * time, but sending it WM_SETFONT doesn't cause it to
             * recalculate. So now, _after_ we've sent it
             * WM_SETFONT, we explicitly resize it (to the same
             * size it was already!) to force it to reconsider.
             */
            SetWindowPos(ctl, NULL, 0, 0, r.right, r.bottom,
                         SWP_NOACTIVATE | SWP_NOCOPYBITS |
                         SWP_NOMOVE | SWP_NOZORDER);
        }
    } else
        ctl = NULL;
    return ctl;
}

/*
 * A title bar across the top of a sub-dialog.
 */
void bartitle(struct ctlpos *cp, const char *name, int id)
{
    RECT r;

    r.left = GAPBETWEEN;
    r.right = cp->width;
    r.top = cp->ypos;
    r.bottom = STATICHEIGHT;
    cp->ypos += r.bottom + GAPBETWEEN;
    doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE, 0, name, id);
}

/*
 * Begin a grouping box, with or without a group title.
 */
void beginbox(struct ctlpos *cp, const char *name, int idbox)
{
    cp->boxystart = cp->ypos;
    /*
     * A captionless frame is drawn half a caption higher than a named one,
     * so that its top line lands where a caption's middle would - otherwise
     * the same content sits lower in a box with no title than in a box with
     * one.
     *
     * That half line is BOUGHT from below, not taken from above. Taking it
     * (boxystart -= STATICHEIGHT/2) put the frame STATICHEIGHT/2 = 4 units
     * up while only GAPBETWEEN = 2 separates one element from the next, so
     * every captionless box was drawn 2 units inside whatever preceded it:
     * into the panel title on Logging, Features, Behaviour, SSH Auth, TTY,
     * SUPDUP and Comment, and into the box above it on Session, where the
     * two frames met exactly. It was always wrong and never visible - a
     * light theme draws the title's etched edge and the frame in the same
     * grey, so the two read as one line. A dark theme fills the title and
     * leaves the frame in the system 3D colour, and the overlap shows.
     *
     * Spending the space instead keeps the frame's distance from its own
     * contents exactly as it was, and moves only the frame's top edge.
     */
    if (!name)
        cp->ypos += STATICHEIGHT / 2;
    if (name)
        cp->ypos += STATICHEIGHT;
    cp->ypos += GAPYBOX;
    cp->width -= 2 * GAPXBOX;
    cp->xoff += GAPXBOX;
    cp->boxid = idbox;
    cp->boxtext = name;
}

/*
 * End a grouping box.
 */
void endbox(struct ctlpos *cp)
{
    RECT r;
    cp->xoff -= GAPXBOX;
    cp->width += 2 * GAPXBOX;
    cp->ypos += GAPYBOX - GAPBETWEEN;
    r.left = GAPBETWEEN;
    r.right = cp->width;
    r.top = cp->boxystart;
    r.bottom = cp->ypos - cp->boxystart;
    doctl(cp, r, "BUTTON", BS_GROUPBOX | WS_CHILD | WS_VISIBLE, 0,
          cp->boxtext ? cp->boxtext : "", cp->boxid);
    cp->ypos += GAPYBOX;
}

/*
 * A static line, followed by a full-width edit box.
 */
void editboxfw(struct ctlpos *cp, bool password, bool readonly,
               const char *text, int staticid, int editid)
{
    RECT r;

    r.left = GAPBETWEEN;
    r.right = cp->width;

    if (text) {
        r.top = cp->ypos;
        r.bottom = STATICHEIGHT;
        doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE, 0, text, staticid);
        cp->ypos += STATICHEIGHT + GAPWITHIN;
    }
    r.top = cp->ypos;
    r.bottom = EDITHEIGHT;
    doctl(cp, r, "EDIT",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL |
          (password ? ES_PASSWORD : 0) |
          (readonly ? ES_READONLY : 0),
          WS_EX_CLIENTEDGE, "", editid);
    cp->ypos += EDITHEIGHT + GAPBETWEEN;
}

/*
 * A static line, followed by a full-width combo box.
 */
void combobox(struct ctlpos *cp, const char *text, int staticid, int listid)
{
    RECT r;

    r.left = GAPBETWEEN;
    r.right = cp->width;

    if (text) {
        r.top = cp->ypos;
        r.bottom = STATICHEIGHT;
        doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE, 0, text, staticid);
        cp->ypos += STATICHEIGHT + GAPWITHIN;
    }
    r.top = cp->ypos;
    r.bottom = COMBOHEIGHT * 10;
    doctl(cp, r, "COMBOBOX",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
          CBS_DROPDOWN | CBS_HASSTRINGS, WS_EX_CLIENTEDGE, "", listid);
    cp->ypos += COMBOHEIGHT + GAPBETWEEN;
}

struct radio { const char *text; int id; };

static void radioline_common(struct ctlpos *cp, const char *text, int id,
                             int nacross, struct radio *buttons, int nbuttons)
{
    RECT r;
    int group;
    int i;
    int j;

    r.left = GAPBETWEEN;
    r.top = cp->ypos;
    if (text) {
        r.right = cp->width;
        r.bottom = STATICHEIGHT;
        cp->ypos += r.bottom + GAPWITHIN;
        doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE, 0, text, id);
    } else {
        r.right = r.bottom = 0;
    }

    group = WS_GROUP;
    i = 0;
    for (j = 0; j < nbuttons; j++) {
        const char *btext = buttons[j].text;
        int bid = buttons[j].id;

        if (i == nacross) {
            cp->ypos += r.bottom + (nacross > 1 ? GAPBETWEEN : GAPWITHIN);
            i = 0;
        }
        r.left = GAPBETWEEN + i * (cp->width + GAPBETWEEN) / nacross;
        if (j < nbuttons-1)
            r.right =
                (i + 1) * (cp->width + GAPBETWEEN) / nacross - r.left;
        else
            r.right = cp->width - r.left;
        r.top = cp->ypos;
        r.bottom = RADIOHEIGHT;
        doctl(cp, r, "BUTTON",
              BS_NOTIFY | BS_AUTORADIOBUTTON | WS_CHILD |
              WS_VISIBLE | WS_TABSTOP | group, 0, btext, bid);
        group = 0;
        i++;
    }
    cp->ypos += r.bottom + GAPBETWEEN;
}

/*
 * A set of radio buttons on the same line, with a static above
 * them. `nacross' dictates how many parts the line is divided into
 * (you might want this not to equal the number of buttons if you
 * needed to line up some 2s and some 3s to look good in the same
 * panel).
 *
 * There's a bit of a hack in here to ensure that if nacross
 * exceeds the actual number of buttons, the rightmost button
 * really does get all the space right to the edge of the line, so
 * you can do things like
 *
 * (*) Button1  (*) Button2  (*) ButtonWithReallyLongTitle
 */
void radioline(struct ctlpos *cp, const char *text, int id, int nacross, ...)
{
    va_list ap;
    struct radio *buttons;
    int i, nbuttons;

    va_start(ap, nacross);
    nbuttons = 0;
    while (1) {
        const char *btext = va_arg(ap, const char *);
        if (!btext)
            break;
        (void) va_arg(ap, int); /* id */
        nbuttons++;
    }
    va_end(ap);
    buttons = snewn(nbuttons, struct radio);
    va_start(ap, nacross);
    for (i = 0; i < nbuttons; i++) {
        buttons[i].text = va_arg(ap, const char *);
        buttons[i].id = va_arg(ap, int);
    }
    va_end(ap);
    radioline_common(cp, text, id, nacross, buttons, nbuttons);
    sfree(buttons);
}

/*
 * A set of radio buttons on the same line, without a static above
 * them. Otherwise just like radioline.
 */
void bareradioline(struct ctlpos *cp, int nacross, ...)
{
    va_list ap;
    struct radio *buttons;
    int i, nbuttons;

    va_start(ap, nacross);
    nbuttons = 0;
    while (1) {
        const char *btext = va_arg(ap, const char *);
        if (!btext)
            break;
        (void) va_arg(ap, int); /* id */
        nbuttons++;
    }
    va_end(ap);
    buttons = snewn(nbuttons, struct radio);
    va_start(ap, nacross);
    for (i = 0; i < nbuttons; i++) {
        buttons[i].text = va_arg(ap, const char *);
        buttons[i].id = va_arg(ap, int);
    }
    va_end(ap);
    radioline_common(cp, NULL, 0, nacross, buttons, nbuttons);
    sfree(buttons);
}

/*
 * A set of radio buttons on multiple lines, with a static above
 * them.
 */
void radiobig(struct ctlpos *cp, const char *text, int id, ...)
{
    va_list ap;
    struct radio *buttons;
    int i, nbuttons;

    va_start(ap, id);
    nbuttons = 0;
    while (1) {
        const char *btext = va_arg(ap, const char *);
        if (!btext)
            break;
        (void) va_arg(ap, int); /* id */
        nbuttons++;
    }
    va_end(ap);
    buttons = snewn(nbuttons, struct radio);
    va_start(ap, id);
    for (i = 0; i < nbuttons; i++) {
        buttons[i].text = va_arg(ap, const char *);
        buttons[i].id = va_arg(ap, int);
    }
    va_end(ap);
    radioline_common(cp, text, id, 1, buttons, nbuttons);
    sfree(buttons);
}

/*
 * A single standalone checkbox.
 */
void checkbox(struct ctlpos *cp, const char *text, int id)
{
    RECT r;

    r.left = GAPBETWEEN;
    r.top = cp->ypos;
    r.right = cp->width;
    r.bottom = CHECKBOXHEIGHT;
    cp->ypos += r.bottom + CHECKBOXGAP;
    doctl(cp, r, "BUTTON",
          BS_NOTIFY | BS_AUTOCHECKBOX | WS_CHILD | WS_VISIBLE | WS_TABSTOP, 0,
          text, id);
}

/*
 * Wrap a piece of text for a static text control. Returns the
 * wrapped text (a malloc'ed string containing \ns), and also
 * returns the number of lines required.
 */
/*
 * KiTTY: the wrapping itself, for a width in PIXELS and the font of the
 * window given. staticwrap below feeds it the layout width at build time;
 * dlg_label_change feeds it the static's own client width at run time, so a
 * replacement text gets the same line breaks the build text got. max_lines
 * > 0 stops the wrapping at that many lines and leaves the remainder on the
 * last one: a static built one line tall keeps showing its text clipped at
 * the right, where the reader can see that something is missing, rather
 * than hiding a second line below its bottom edge.
 */
static char *staticwrap_px(HWND hwnd, int width, const char *text,
                           int max_lines, int *lines)
{
    HDC hdc = GetDC(hwnd);
    int nlines, j;
    INT *pwidths, nfit;
    SIZE size;
    const char *p;
    HFONT oldfont, newfont;

    strbuf *sb = strbuf_new();
    p = text;
    pwidths = snewn(1+strlen(text), INT);

    SetMapMode(hdc, MM_TEXT);          /* ensure logical units == pixels */

    nlines = 1;

    /*
     * We must select the correct font into the HDC before calling
     * GetTextExtent*, or silly things will happen.
     */
    newfont = (HFONT)SendMessage(hwnd, WM_GETFONT, 0, 0);
    if (!newfont && GetParent(hwnd))
        newfont = (HFONT)SendMessage(GetParent(hwnd), WM_GETFONT, 0, 0);
    oldfont = SelectObject(hdc, newfont);

    while (*p) {
        if ((max_lines > 0 && nlines >= max_lines) ||
            !GetTextExtentExPoint(hdc, p, strlen(p), width,
                                  &nfit, pwidths, &size) ||
            (size_t)nfit >= strlen(p)) {
            /*
             * Either GetTextExtentExPoint returned failure, or the
             * whole of the rest of the text fits on this line.
             * Either way, we stop wrapping, copy the remainder of
             * the input string unchanged to the output, and leave.
             */
            put_datapl(sb, ptrlen_from_asciz(p));
            break;
        }

        /*
         * Now we search backwards along the string from `nfit',
         * looking for a space at which to break the line. If we
         * don't find one at all, that's fine - we'll just break
         * the line at `nfit'.
         */
        for (j = nfit; j > 0; j--) {
            if (isspace((unsigned char)p[j])) {
                nfit = j;
                break;
            }
        }

        put_data(sb, p, nfit);
        put_byte(sb, '\n');

        p += nfit;
        while (*p && isspace((unsigned char)*p))
            p++;

        nlines++;
    }

    SelectObject(hdc, oldfont);
    ReleaseDC(hwnd, hdc);

    if (lines) *lines = nlines;

    sfree(pwidths);

    return strbuf_to_str(sb);
}

char *staticwrap(struct ctlpos *cp, HWND hwnd, const char *text, int *lines)
{
    RECT r;

    /*
     * Work out the width the text will need to fit in, by doing
     * the same adjustment that the `statictext' function itself
     * will perform.
     */
    r.left = r.top = r.bottom = 0;
    r.right = cp->width;
    MapDialogRect(hwnd, &r);

    return staticwrap_px(hwnd, r.right, text, 0, lines);
}

/*
 * KiTTY: staticwrap for a text that carries its own line breaks. Each
 * '\n'-separated piece is wrapped on its own and the lines are counted
 * over all of them: staticwrap measures a '\n' as one more character,
 * so a two-line label that fits the width came back as ONE line.
 */
static char *staticwrap_lines(struct ctlpos *cp, HWND hwnd,
                              const char *text, int *lines)
{
    strbuf *sb = strbuf_new();
    const char *p = text;
    int total = 0;

    for (;;) {
        const char *nl = strchr(p, '\n');
        char *piece = nl ? dupprintf("%.*s", (int)(nl - p), p) : dupstr(p);
        int n = 1;
        char *wrapped = staticwrap(cp, hwnd, piece, &n);
        put_datapl(sb, ptrlen_from_asciz(wrapped));
        total += n;
        sfree(wrapped);
        sfree(piece);
        if (!nl)
            break;
        put_byte(sb, '\n');
        p = nl + 1;
    }
    if (lines) *lines = total;
    return strbuf_to_str(sb);
}

/*
 * A single standalone static text control.
 */
void statictext(struct ctlpos *cp, const char *text, int lines, int id)
{
    RECT r;

    r.left = GAPBETWEEN;
    r.top = cp->ypos;
    r.right = cp->width;
    r.bottom = STATICHEIGHT * lines;
    cp->ypos += r.bottom + GAPBETWEEN;
    doctl(cp, r, "STATIC",
          WS_CHILD | WS_VISIBLE | SS_LEFTNOWORDWRAP,
          0, text, id);
}

/*
 * KiTTY: an owner-drawn static for a picture (ctrl_image), `lines` text
 * lines high.
 */
static void kitty_imagebox(struct ctlpos *cp, int lines, int id)
{
    RECT r;

    r.left = GAPBETWEEN;
    r.top = cp->ypos;
    r.right = cp->width;
    r.bottom = STATICHEIGHT * lines;
    cp->ypos += r.bottom + GAPBETWEEN;
    doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE | SS_OWNERDRAW,
          0, NULL, id);
}

/*
 * An owner-drawn static text control for a panel title.
 */
void paneltitle(struct ctlpos *cp, int id)
{
    RECT r;

    r.left = GAPBETWEEN;
    r.top = cp->ypos;
    r.right = cp->width;
    r.bottom = TITLEHEIGHT;
    cp->ypos += r.bottom + GAPBETWEEN;
    doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE | SS_OWNERDRAW,
          0, NULL, id);
}

/*
 * A button on the right hand side, with a static to its left.
 */
void staticbtn(struct ctlpos *cp, const char *stext, int sid,
               const char *btext, int bid)
{
    const int height = (STATICBTNHEIGHT > STATICHEIGHT ?
                        STATICBTNHEIGHT : STATICHEIGHT);
    RECT r;
    int lwid, rwid, rpos;

    rpos = GAPBETWEEN + 3 * (cp->width + GAPBETWEEN) / 4;
    lwid = rpos - 2 * GAPBETWEEN;
    rwid = cp->width + GAPBETWEEN - rpos;

    r.left = GAPBETWEEN;
    /* Partner height + SS_CENTERIMAGE: see staticedit_internal. */
    r.top = cp->ypos;
    r.right = lwid;
    r.bottom = height;
    doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
          0, stext, sid);

    r.left = rpos;
    r.top = cp->ypos + (height - STATICBTNHEIGHT) / 2;
    r.right = rwid;
    r.bottom = STATICBTNHEIGHT;
    doctl(cp, r, "BUTTON",
          BS_NOTIFY | WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
          0, btext, bid);

    cp->ypos += height + GAPBETWEEN;
}

/*
 * A simple push button.
 */
void button(struct ctlpos *cp, const char *btext, int bid, bool defbtn)
{
    RECT r;

    r.left = GAPBETWEEN;
    r.top = cp->ypos;
    r.right = cp->width;
    r.bottom = PUSHBTNHEIGHT;

    /* Q67655: the _dialog box_ must know which button is default
     * as well as the button itself knowing */
    if (defbtn && cp->hwnd)
        SendMessage(cp->hwnd, DM_SETDEFID, bid, 0);

    doctl(cp, r, "BUTTON",
          BS_NOTIFY | WS_CHILD | WS_VISIBLE | WS_TABSTOP |
          (defbtn ? BS_DEFPUSHBUTTON : 0) | BS_PUSHBUTTON,
          0, btext, bid);

    cp->ypos += PUSHBTNHEIGHT + GAPBETWEEN;
}

/*
 * Like staticbtn, but two buttons.
 */
void static2btn(struct ctlpos *cp, const char *stext, int sid,
                const char *btext1, int bid1, const char *btext2, int bid2)
{
    const int height = (STATICBTNHEIGHT > STATICHEIGHT ?
                        STATICBTNHEIGHT : STATICHEIGHT);
    RECT r;
    int lwid, rwid1, rwid2, rpos1, rpos2;

    rpos1 = GAPBETWEEN + (cp->width + GAPBETWEEN) / 2;
    rpos2 = GAPBETWEEN + 3 * (cp->width + GAPBETWEEN) / 4;
    lwid = rpos1 - 2 * GAPBETWEEN;
    rwid1 = rpos2 - rpos1 - GAPBETWEEN;
    rwid2 = cp->width + GAPBETWEEN - rpos2;

    r.left = GAPBETWEEN;
    /* Partner height + SS_CENTERIMAGE: see staticedit_internal. */
    r.top = cp->ypos;
    r.right = lwid;
    r.bottom = height;
    doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
          0, stext, sid);

    r.left = rpos1;
    r.top = cp->ypos + (height - STATICBTNHEIGHT) / 2;
    r.right = rwid1;
    r.bottom = STATICBTNHEIGHT;
    doctl(cp, r, "BUTTON",
          BS_NOTIFY | WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
          0, btext1, bid1);

    r.left = rpos2;
    r.top = cp->ypos + (height - STATICBTNHEIGHT) / 2;
    r.right = rwid2;
    r.bottom = STATICBTNHEIGHT;
    doctl(cp, r, "BUTTON",
          BS_NOTIFY | WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
          0, btext2, bid2);

    cp->ypos += height + GAPBETWEEN;
}

/*
 * An edit control on the right hand side, with a static to its left.
 */
static void staticedit_internal(struct ctlpos *cp, const char *stext,
                                int sid, int eid, int percentedit,
                                int style)
{
    const int height = (EDITHEIGHT > STATICHEIGHT ?
                        EDITHEIGHT : STATICHEIGHT);
    RECT r;
    int lwid, rwid, rpos;

    rpos =
        GAPBETWEEN + (100 - percentedit) * (cp->width + GAPBETWEEN) / 100;
    lwid = rpos - 2 * GAPBETWEEN;
    rwid = cp->width + GAPBETWEEN - rpos;

    /*
     * The label takes the EDIT's height and SS_CENTERIMAGE, rather than its
     * own height nudged down by half the difference. Arithmetic centring
     * places the label's BOX; the text still draws at the top of it, so the
     * two only look aligned while the numbers happen to agree - and they stop
     * agreeing the moment the font changes. SS_CENTERIMAGE centres the text
     * within the box, so giving the box the partner's height puts both on the
     * same line by construction.
     */
    r.left = GAPBETWEEN;
    r.top = cp->ypos + (height - EDITHEIGHT) / 2;
    r.right = lwid;
    r.bottom = EDITHEIGHT;
    doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
          0, stext, sid);

    r.left = rpos;
    r.top = cp->ypos + (height - EDITHEIGHT) / 2;
    r.right = rwid;
    r.bottom = EDITHEIGHT;
    doctl(cp, r, "EDIT",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | style,
          WS_EX_CLIENTEDGE, "", eid);

    cp->ypos += height + GAPBETWEEN;
}

void staticedit(struct ctlpos *cp, const char *stext,
                int sid, int eid, int percentedit)
{
    staticedit_internal(cp, stext, sid, eid, percentedit, 0);
}

/* KiTTY: the folder picker behind FILTER_FOLDERS rows. Registered by the
 * program that builds such a row (kitty_config.c hands over
 * kitty_pick_dir_dup: owner, initial folder, title; the answer in full, sfree
 * it, NULL = none); the stock PuTTY variants share this file, build no folder
 * row and register nothing - so no link-time dependency on kitty_winutil.c. */
static char *(*kitty_dir_picker)(HWND, const char *, const char *) = NULL;
void kitty_controls_set_dir_picker(char *(*fn)(HWND, const char *, const char *))
{
    kitty_dir_picker = fn;
}

/* KiTTY: ChooseFont (font) or ChooseColor (colour) through ShinyPumpCall
 * (shinydialogbox.c): from the mid-session Change Settings box the dialog
 * runs on a worker thread while this thread serves the session - its own
 * loop serves no network events, and the session stood still until it
 * closed. Anywhere else it runs here, as before. */
struct kitty_choose_call {
    CHOOSEFONT *font;
    CHOOSECOLOR *colour;
    BOOL ok;
};
static void kitty_choose_run(void *vctx)
{
    struct kitty_choose_call *c = (struct kitty_choose_call *)vctx;
    c->ok = c->font ? ChooseFont(c->font) : ChooseColor(c->colour);
}
static BOOL kitty_choose(CHOOSEFONT *font, CHOOSECOLOR *colour)
{
    struct kitty_choose_call c;
    c.font = font;
    c.colour = colour;
    c.ok = FALSE;
    ShinyPumpCall(kitty_choose_run, &c);
    return c.ok;
}

/* KiTTY: staticedit's row with a pushbutton appended - label, edit and
 * button on ONE line. editbutton() is not that: it stacks the label on its
 * own line above, which grows the dialog by a row. percentedit is the
 * edit's share as in staticedit; percentbtn comes off the edit's right. */
void staticeditbutton(struct ctlpos *cp, const char *stext,
                      int sid, int eid, int percentedit,
                      const char *btext, int bid, int percentbtn)
{
    const int height = (EDITHEIGHT > PUSHBTNHEIGHT ?
                        EDITHEIGHT : PUSHBTNHEIGHT);
    RECT r;
    int lwid, rpos, bwid, bpos;

    rpos = GAPBETWEEN + (100 - percentedit) * (cp->width + GAPBETWEEN) / 100;
    lwid = rpos - 2 * GAPBETWEEN;
    bwid = percentbtn * (cp->width + GAPBETWEEN) / 100;
    bpos = cp->width + GAPBETWEEN - bwid;

    r.left = GAPBETWEEN;
    /* Partner height + SS_CENTERIMAGE: see staticedit_internal. */
    r.top = cp->ypos;
    r.right = lwid;
    r.bottom = height;
    doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
          0, stext, sid);

    r.left = rpos;
    r.top = cp->ypos + (height - EDITHEIGHT) / 2;
    r.right = bpos - GAPBETWEEN - rpos;
    r.bottom = EDITHEIGHT;
    doctl(cp, r, "EDIT",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
          WS_EX_CLIENTEDGE, "", eid);

    r.left = bpos;
    r.top = cp->ypos + (height - PUSHBTNHEIGHT) / 2;
    r.right = bwid;
    r.bottom = PUSHBTNHEIGHT;
    doctl(cp, r, "BUTTON",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
          0, btext, bid);

    cp->ypos += height + GAPBETWEEN;
}

void staticpassedit(struct ctlpos *cp, const char *stext,
                    int sid, int eid, int percentedit)
{
    staticedit_internal(cp, stext, sid, eid, percentedit, ES_PASSWORD);
}

/*
 * A drop-down list box on the right hand side, with a static to
 * its left.
 */
void staticddl(struct ctlpos *cp, const char *stext,
               int sid, int lid, int percentlist)
{
    const int height = (COMBOHEIGHT > STATICHEIGHT ?
                        COMBOHEIGHT : STATICHEIGHT);
    RECT r;
    int lwid, rwid, rpos;

    rpos =
        GAPBETWEEN + (100 - percentlist) * (cp->width + GAPBETWEEN) / 100;
    lwid = rpos - 2 * GAPBETWEEN;
    rwid = cp->width + GAPBETWEEN - rpos;

    /* The label takes the COMBO's height and SS_CENTERIMAGE - see
     * staticedit_internal for why arithmetic centring is not enough. */
    r.left = GAPBETWEEN;
    r.top = cp->ypos + (height - COMBOHEIGHT) / 2;
    r.right = lwid;
    r.bottom = COMBOHEIGHT;
    doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
          0, stext, sid);

    r.left = rpos;
    /* COMBOHEIGHT, not EDITHEIGHT: this row holds a COMBO. Centring it as
     * though it were an edit box put it (COMBOHEIGHT-EDITHEIGHT)/2 = 1 unit
     * lower than the label centred beside it, which is the label-sits-high
     * look on every drop-down row in the box. */
    r.top = cp->ypos + (height - COMBOHEIGHT) / 2;
    r.right = rwid;
    r.bottom = COMBOHEIGHT*4;
    doctl(cp, r, "COMBOBOX",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
          CBS_DROPDOWNLIST | CBS_HASSTRINGS, WS_EX_CLIENTEDGE, "", lid);

    cp->ypos += height + GAPBETWEEN;
}

/*
 * A combo box on the right hand side, with a static to its left.
 */
void staticcombo(struct ctlpos *cp, const char *stext,
                 int sid, int lid, int percentlist)
{
    const int height = (COMBOHEIGHT > STATICHEIGHT ?
                        COMBOHEIGHT : STATICHEIGHT);
    RECT r;
    int lwid, rwid, rpos;

    rpos =
        GAPBETWEEN + (100 - percentlist) * (cp->width + GAPBETWEEN) / 100;
    lwid = rpos - 2 * GAPBETWEEN;
    rwid = cp->width + GAPBETWEEN - rpos;

    /* The label takes the COMBO's height and SS_CENTERIMAGE - see
     * staticedit_internal for why arithmetic centring is not enough. */
    r.left = GAPBETWEEN;
    r.top = cp->ypos + (height - COMBOHEIGHT) / 2;
    r.right = lwid;
    r.bottom = COMBOHEIGHT;
    doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
          0, stext, sid);

    r.left = rpos;
    /* COMBOHEIGHT, not EDITHEIGHT - see staticddl. An editable combo is still
     * a combo. */
    r.top = cp->ypos + (height - COMBOHEIGHT) / 2;
    r.right = rwid;
    r.bottom = COMBOHEIGHT*10;
    doctl(cp, r, "COMBOBOX",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
          CBS_DROPDOWN | CBS_HASSTRINGS, WS_EX_CLIENTEDGE, "", lid);

    cp->ypos += height + GAPBETWEEN;
}

/*
 * A static, with a full-width drop-down list box below it.
 */
void staticddlbig(struct ctlpos *cp, const char *stext,
                  int sid, int lid)
{
    RECT r;

    if (stext) {
        r.left = GAPBETWEEN;
        r.top = cp->ypos;
        r.right = cp->width;
        r.bottom = STATICHEIGHT;
        doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE, 0, stext, sid);
        cp->ypos += STATICHEIGHT;
    }

    r.left = GAPBETWEEN;
    r.top = cp->ypos;
    r.right = cp->width;
    r.bottom = COMBOHEIGHT*4;
    doctl(cp, r, "COMBOBOX",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
          CBS_DROPDOWNLIST | CBS_HASSTRINGS, WS_EX_CLIENTEDGE, "", lid);
    cp->ypos += COMBOHEIGHT + GAPBETWEEN;
}

/*
 * A big multiline edit control with a static labelling it.
 */
void bigeditctrl(struct ctlpos *cp, const char *stext,
                 int sid, int eid, int lines)
{
    RECT r;

    if (stext) {
        r.left = GAPBETWEEN;
        r.top = cp->ypos;
        r.right = cp->width;
        r.bottom = STATICHEIGHT;
        cp->ypos += r.bottom + GAPWITHIN;
        doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE, 0, stext, sid);
    }

    r.left = GAPBETWEEN;
    r.top = cp->ypos;
    r.right = cp->width;
    r.bottom = EDITHEIGHT + (lines - 1) * STATICHEIGHT;
    cp->ypos += r.bottom + GAPBETWEEN;
    doctl(cp, r, "EDIT",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE,
          WS_EX_CLIENTEDGE, "", eid);
}

/* KiTTY: bigeditctrl with a pushbutton to the right of the edit, its top
 * level with the edit's. percentbtn is the button's share of the width;
 * the edit gives that and one gap up. */
void bigeditctrlbutton(struct ctlpos *cp, const char *stext,
                       int sid, int eid, int lines,
                       const char *btext, int bid, int percentbtn)
{
    RECT r;
    int bwid, bpos, height;

    if (stext) {
        r.left = GAPBETWEEN;
        r.top = cp->ypos;
        r.right = cp->width;
        r.bottom = STATICHEIGHT;
        cp->ypos += r.bottom + GAPWITHIN;
        doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE, 0, stext, sid);
    }

    bwid = percentbtn * (cp->width + GAPBETWEEN) / 100;
    bpos = cp->width + GAPBETWEEN - bwid;
    height = EDITHEIGHT + (lines - 1) * STATICHEIGHT;

    r.left = GAPBETWEEN;
    r.top = cp->ypos;
    r.right = bpos - 2 * GAPBETWEEN;
    r.bottom = height;
    doctl(cp, r, "EDIT",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE,
          WS_EX_CLIENTEDGE, "", eid);

    r.left = bpos;
    r.top = cp->ypos;
    r.right = bwid;
    r.bottom = PUSHBTNHEIGHT;
    doctl(cp, r, "BUTTON",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
          0, btext, bid);

    cp->ypos += height + GAPBETWEEN;
}

/*
 * KiTTY: a config-panel multiline edit box (label on its own line above,
 * `lines` rows tall). Modelled on bigeditctrl, but adds ES_WANTRETURN so
 * Enter inserts a newline (rather than firing the default button), and
 * optionally ES_READONLY for a display-only box. Kept separate from
 * bigeditctrl so its other (raw-dialog) callers are unaffected.
 */
static void multiline_editbox(struct ctlpos *cp, const char *stext,
                              int sid, int eid, int lines, bool readonly,
                              bool linkview)
{
    RECT r;
    int style;

    if (stext) {
        r.left = GAPBETWEEN;
        r.top = cp->ypos;
        r.right = cp->width;
        r.bottom = STATICHEIGHT;
        cp->ypos += r.bottom + GAPWITHIN;
        doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE, 0, stext, sid);
    }

    r.left = GAPBETWEEN;
    r.top = cp->ypos;
    r.right = cp->width;
    r.bottom = EDITHEIGHT + (lines - 1) * STATICHEIGHT;
    cp->ypos += r.bottom + GAPBETWEEN;
    /*
     * KiTTY: the session comment box is drawn by the program - wrapped
     * text with clickable links, its own border and scroll bar
     * (kitty/kitty_commentview.c registers the class before the panel is
     * built). Same place, same id, so every dlg_* call reaches it as it
     * reached the EDIT. A process that never registered the class gets the
     * plain read-only box below.
     */
    if (linkview && (!cp->hwnd ||
                     doctl(cp, r, "KiTTYCommentView",
                           WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
                           WS_BORDER, 0, "", eid)))
        return;
    style = WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
            ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL;
    if (readonly)
        style |= ES_READONLY;
    doctl(cp, r, "EDIT", style, WS_EX_CLIENTEDGE, "", eid);
}

/* KiTTY: a list that fills its panel (kitty_config.c's panel table) is
 * not rounded to whole rows (LBS_NOINTEGRALHEIGHT): it ends at the controls
 * below it, the last row can show in part. Set by the configuration box
 * (windows/dialog.c). NULL in the programs without it (kittygen). */
bool (*kitty_listbox_fills_panel)(dlgcontrol *ctrl) = NULL;
/* set around a listbox() / prefslist() call for such a list */
static bool listbox_anyheight = false;

/*
 * A list box with a static labelling it.
 */
void listbox(struct ctlpos *cp, const char *stext,
             int sid, int lid, int lines, int multi, bool ownerdraw)
{
    RECT r;

    if (stext != NULL) {
        r.left = GAPBETWEEN;
        r.top = cp->ypos;
        r.right = cp->width;
        r.bottom = STATICHEIGHT;
        cp->ypos += r.bottom + GAPWITHIN;
        doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE, 0, stext, sid);
    }

    r.left = GAPBETWEEN;
    r.top = cp->ypos;
    r.right = cp->width;
    r.bottom = LISTHEIGHT + (lines - 1) * LISTINCREMENT;
    cp->ypos += r.bottom + GAPBETWEEN;
    doctl(cp, r, "LISTBOX",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
          LBS_NOTIFY | LBS_HASSTRINGS | LBS_USETABSTOPS |
          /* KiTTY: multisel 2 = extended selection - the arrow keys SELECT the
           * row they land on (with LBS_MULTIPLESEL every row had
           * to be toggled with the space bar to be seen in the detail box),
           * Shift and Ctrl extend as everywhere in Windows. */
          (multi == 2 ? LBS_EXTENDEDSEL : multi > 0 ? LBS_MULTIPLESEL : 0) |
          (multi < 0 ? LBS_NOSEL : 0) |   /* KiTTY: a view-only list */
          (listbox_anyheight ? LBS_NOINTEGRALHEIGHT : 0) |   /* KiTTY */
          (ownerdraw ? LBS_OWNERDRAWFIXED : 0),
          WS_EX_CLIENTEDGE, "", lid);
    if (ownerdraw) {
        /* KiTTY: an owner-drawn list gets the SYSTEM font's row height unless
         * told otherwise, and the dialog's font is not the system font (nor
         * its size at 200%). Measure the control's own font and set it, so
         * WM_MEASUREITEM - which arrives before the control is registered
         * and could not be answered - is not needed. */
        HWND h = GetDlgItem(cp->hwnd, lid);
        HFONT f = (HFONT)SendMessage(h, WM_GETFONT, 0, 0);
        HDC hdc = GetDC(h);
        if (hdc) {
            TEXTMETRIC tm;
            HFONT old = f ? SelectObject(hdc, f) : NULL;
            if (GetTextMetrics(hdc, &tm))
                SendMessage(h, LB_SETITEMHEIGHT, 0, tm.tmHeight + 2);
            if (old) SelectObject(hdc, old);
            ReleaseDC(h, hdc);
        }
    }
}

/*
 * KiTTY: the columns of a header-row list, fitted to what the list holds.
 *
 * One table of column edges per list, kept by a subclass of the list box and
 * read by the drawer for the header and for every row, so the two cannot
 * disagree. The control's percentages are the starting point, and a list
 * whose text they do not cut keeps them. A column whose widest cell (the
 * header's included) is cut takes the width it lacks from the columns that
 * have some to spare - see kt_hl_fit for who is served first when the spare
 * width does not cover every need.
 *
 * The table is recomputed lazily: whatever changes the contents, the size or
 * the font only marks it stale, and the next paint measures. A recomputation
 * that MOVES an edge invalidates the whole list - a single repainted row in
 * the new columns under rows still in the old ones is the fault to avoid.
 *
 * A cell that is cut all the same shows its whole text in a tooltip laid
 * over the cell, as a list view does. The tip is tracked by hand from the
 * subclass's own WM_MOUSEMOVE: a tip that asks for its text does so through a
 * WM_NOTIFY to its parent, and the parent of a panel's controls is not a
 * window whose procedure this file owns. TTF_TRANSPARENT keeps the mouse
 * MESSAGES with the list while the tip covers the cell; the tip coming up
 * under the cursor is still reported as WM_MOUSELEAVE, which is why a timer
 * and not that message ends a tip that is up (see kt_hl_proc).
 */
#define KT_HL_MAXCOLS 8
#define KT_HL_SUBCLASS_ID 0x4B48
#define KT_HL_TIMER_ID 0x4B48   /* clear of the list box's own system timers */
#define KT_HL_PAD 2             /* the drawer's inset of a cell's text */
#define KT_HL_GAP 10            /* between a column's widest text and the next */
#define KT_HL_GAP_TIGHT 4       /* the same, in a list whose texts do not all fit */
static char *kt_hl_wrap(HWND list, const char *text, int maxw);

struct kt_hl {
    dlgcontrol *ctrl;
    HWND list;
    HWND dlg;                   /* the themed dialog; known from the first draw */
    int ncols;
    bool plain;                 /* drawn by the system: one column, the tip only */
    int edge[KT_HL_MAXCOLS];    /* each column's right edge, from the row's left */
    int width;                  /* the client width the edges were fitted to */
    bool dirty;
    HWND tip;
    bool tip_added, tip_shown, mouse_tracked;
    int tip_row, tip_col;
    char *tip_text;
};

static char *kt_hl_row_text(HWND list, int row)
{
    int len = (int)SendMessage(list, LB_GETTEXTLEN, row, 0);
    char *text;
    if (len < 0)
        return NULL;
    text = snewn(len + 1, char);
    text[0] = '\0';
    SendMessage(list, LB_GETTEXT, row, (LPARAM)text);
    return text;
}

/* Measure every cell and lay the edges out. true = an edge moved. */
static bool kt_hl_fit(HWND list, struct kt_hl *st)
{
    int want[KT_HL_MAXCOLS], edge[KT_HL_MAXCOLS], base[KT_HL_MAXCOLS];
    int head[KT_HL_MAXCOLS];
    int n = st->ncols, rows, row, i, total = 0, headtotal = 0, x = 0;
    int gap, tight;
    RECT rc;
    HDC hdc;
    HFONT font, old = NULL;
    bool moved;

    memset(want, 0, sizeof(want));
    memset(head, 0, sizeof(head));
    GetClientRect(list, &rc);
    if (st->plain) {
        st->edge[0] = st->width = rc.right;
        st->dirty = false;
        return false;
    }
    hdc = GetDC(list);
    if (!hdc)
        return false;
    /* The gaps are in 96-dpi pixels; the text they sit between is not. */
    gap = MulDiv(KT_HL_GAP, GetDeviceCaps(hdc, LOGPIXELSX), 96);
    tight = MulDiv(KT_HL_GAP_TIGHT, GetDeviceCaps(hdc, LOGPIXELSX), 96);
    font = (HFONT)SendMessage(list, WM_GETFONT, 0, 0);
    if (font)
        old = SelectObject(hdc, font);
    rows = (int)SendMessage(list, LB_GETCOUNT, 0, 0);
    for (row = 0; row < rows; row++) {
        char *text = kt_hl_row_text(list, row), *p = text;
        for (i = 0; i < n && p; i++) {
            char *tab = strchr(p, '\t');
            SIZE sz;
            int w;
            if (tab) *tab = '\0';
            if (GetTextExtentPoint32(hdc, p, (int)strlen(p), &sz)) {
                w = sz.cx + 2 * KT_HL_PAD + (i < n - 1 ? gap : 0);
                if (row == 0) head[i] = w;
                if (w > want[i]) want[i] = w;
            }
            p = tab ? tab + 1 : NULL;
        }
        sfree(text);
    }
    if (old) SelectObject(hdc, old);
    ReleaseDC(list, hdc);

    for (i = 0; i < n; i++) {
        base[i] = rc.right * st->ctrl->listbox.percentages[i] / 100;
        total += want[i];
    }
    if (total > rc.right) {
        /* Too tight for comfort: the air between the columns goes before
         * any text does. */
        total = 0;
        for (i = 0; i < n; i++) {
            if (i < n - 1 && want[i] > 0) {
                want[i] -= gap - tight;
                if (head[i] > 0) head[i] -= gap - tight;
            }
            total += want[i];
            headtotal += head[i];
        }
    }
    if (total > rc.right && headtotal > rc.right) {
        /* Not even the headers fit: the percentages, as before. */
        for (i = 0; i < n; i++)
            want[i] = base[i];
    } else if (total > rc.right) {
        /*
         * The texts do not all fit. As many columns as possible are made
         * whole, the narrowest first, for as long as every column still
         * waiting keeps a floor: its header, and half its percentage unless
         * it needs less. The columns left over - the long ones - share the
         * rest under one common cap. So a short value is never cut to make
         * room for a long one, and no column is squeezed to nothing.
         */
        bool whole[KT_HL_MAXCOLS];
        int low[KT_HL_MAXCOLS];
        int lows = 0, rest = rc.right, lo = 0, hi = rc.right;
        memset(whole, 0, sizeof(whole));
        for (i = 0; i < n; i++) {
            low[i] = want[i] < base[i] / 2 ? want[i] : base[i] / 2;
            if (low[i] < head[i]) low[i] = head[i];
            lows += low[i];
        }
        if (lows > rc.right) {
            lows = 0;
            for (i = 0; i < n; i++)
                lows += low[i] = head[i];
        }
        for (;;) {
            int pick = -1;
            for (i = 0; i < n; i++)
                if (!whole[i] && (pick < 0 || want[i] < want[pick]))
                    pick = i;
            if (pick < 0 || want[pick] > rest - (lows - low[pick]))
                break;
            whole[pick] = true;
            rest -= want[pick];
            lows -= low[pick];
        }
        while (lo < hi) {
            int mid = (lo + hi + 1) / 2, sum = 0;
            for (i = 0; i < n; i++) {
                int w = want[i] < mid ? want[i] : mid;
                if (!whole[i])
                    sum += w > low[i] ? w : low[i];
            }
            if (sum <= rest) lo = mid; else hi = mid - 1;
        }
        for (i = 0; i < n; i++)
            if (!whole[i] && want[i] > lo)
                want[i] = lo > low[i] ? lo : low[i];
    } else {
        /*
         * Everything fits. Every column starts from its percentage, or from
         * what it needs when that is less; what those leave over covers the
         * columns whose text the percentage would cut, and the rest goes
         * back to the columns that gave it, in proportion: a list that was
         * never cut keeps its percentages.
         */
        int grant[KT_HL_MAXCOLS], need[KT_HL_MAXCOLS];
        int spare = rc.right, slack = 0, needy = 0;
        for (i = 0; i < n; i++) {
            grant[i] = want[i] < base[i] ? want[i] : base[i];
            need[i] = want[i] - grant[i];
            spare -= grant[i];
            if (need[i] > 0) needy++;
            else slack += base[i] - want[i];
        }
        while (needy > 0 && spare > 0) {
            int least = -1, give;
            for (i = 0; i < n; i++)
                if (need[i] > 0 && (least < 0 || need[i] < need[least]))
                    least = i;
            if (need[least] > spare) {
                /* Nobody left can be made whole: equal shares of the rest. */
                give = spare / needy;
                for (i = 0; i < n; i++)
                    if (need[i] > 0) grant[i] += give;
                spare = 0;
                break;
            }
            give = need[least];
            grant[least] += give;
            spare -= give;
            need[least] = 0;
            needy--;
        }
        if (spare > slack) spare = slack;
        for (i = 0; i < n; i++) {
            if (want[i] <= base[i] && slack > 0)
                grant[i] += (base[i] - want[i]) * spare / slack;
            want[i] = grant[i];
        }
    }
    for (i = 0; i < n; i++) {
        x += want[i];
        edge[i] = (i == n - 1 || x > rc.right) ? rc.right : x;
    }
    moved = st->width != rc.right ||
        memcmp(edge, st->edge, n * sizeof(int)) != 0;
    memcpy(st->edge, edge, n * sizeof(int));
    st->width = rc.right;
    st->dirty = false;
    return moved;
}

static void kt_hl_ensure(HWND list, struct kt_hl *st)
{
    if (st->dirty && kt_hl_fit(list, st))
        InvalidateRect(list, NULL, FALSE);
}

static void kt_hl_tip_hide(struct kt_hl *st)
{
    if (st->tip && st->tip_shown) {
        TOOLINFO ti;
        memset(&ti, 0, sizeof(ti));
        ti.cbSize = TTTOOLINFOA_V1_SIZE;
        ti.hwnd = st->list;
        SendMessage(st->tip, TTM_TRACKACTIVATE, FALSE, (LPARAM)&ti);
        KillTimer(st->list, KT_HL_TIMER_ID);
    }
    st->tip_shown = false;
    st->tip_row = st->tip_col = -1;
}

/* KiTTY: the cut cell's tip lies over the cell. It lets the mouse through:
 * a click selects the row below it, the wheel scrolls the list (both went
 * to the tip before, so the row was reachable only beside the tip). */
static LRESULT CALLBACK kt_hl_tip_proc(HWND hwnd, UINT msg, WPARAM wParam,
                                       LPARAM lParam, UINT_PTR id,
                                       DWORD_PTR data)
{
    (void)id;
    (void)data;
    if (msg == WM_NCHITTEST)
        return HTTRANSPARENT;
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

/* The mouse is at (x,y) in the list: show the cell's text if it is cut. */
static void kt_hl_hover(HWND list, struct kt_hl *st, int x, int y)
{
    DWORD hit = (DWORD)SendMessage(list, LB_ITEMFROMPOINT, 0, MAKELPARAM(x, y));
    int row = HIWORD(hit) ? -1 : (int)LOWORD(hit), col = -1, i, left, avail;
    char *text, *p;
    const char *own;
    SIZE sz;
    HDC hdc;
    HFONT font, old = NULL;
    RECT ir, rc;
    TOOLINFO ti;

    if (!st->mouse_tracked) {
        TRACKMOUSEEVENT t;
        t.cbSize = sizeof(t);
        t.dwFlags = TME_LEAVE;
        t.hwndTrack = list;
        t.dwHoverTime = 0;
        st->mouse_tracked = TrackMouseEvent(&t);
    }
    if (st->dirty || x < 0)
        row = -1;                      /* no edges to trust until the paint */
    for (i = 0; row >= 0 && i < st->ncols; i++) {
        if (x < st->edge[i]) {
            col = i;
            break;
        }
    }
    if (col < 0)
        row = -1;
    if (row == st->tip_row && col == st->tip_col)
        return;
    kt_hl_tip_hide(st);
    st->tip_row = row;
    st->tip_col = col;
    if (row < 0)
        return;

    /* KiTTY: a row with a tip of its own shows that, cut or not */
    own = NULL;
    if (st->ctrl->listbox.rowtip) {
        LRESULT idv = SendMessage(list, LB_GETITEMDATA, row, 0);
        if (idv != LB_ERR)
            own = st->ctrl->listbox.rowtip(st->ctrl, (int)idv);
    }
    if (own) {
        text = dupstr(own);
        p = text;
    } else {
        text = kt_hl_row_text(list, row);
        for (p = text, i = 0; p && i < col; i++) {
            p = strchr(p, '\t');
            if (p) p++;
        }
    }
    if (!p || !*p) {
        sfree(text);
        return;
    }
    if (!own)
        p[strcspn(p, "\t")] = '\0';
    left = col ? st->edge[col - 1] : 0;
    avail = own ? -1 : st->edge[col] - left - 2 * KT_HL_PAD;
    if (!own && st->ctrl->listbox.rowicon) {
        /* the row's icon takes the row height plus 2 before the text */
        LRESULT ih = SendMessage(list, LB_GETITEMHEIGHT, 0, 0);
        if (ih != LB_ERR && ih > 0)
            avail -= (int)ih + 2;
    }
    sz.cx = 0;
    hdc = GetDC(list);
    if (hdc) {
        font = (HFONT)SendMessage(list, WM_GETFONT, 0, 0);
        if (font) old = SelectObject(hdc, font);
        GetTextExtentPoint32(hdc, p, (int)strlen(p), &sz);
        if (old) SelectObject(hdc, old);
        ReleaseDC(list, hdc);
    }
    if (sz.cx <= avail ||
        SendMessage(list, LB_GETITEMRECT, row, (LPARAM)&ir) == LB_ERR) {
        sfree(text);
        return;
    }

    if (!st->tip) {
        st->tip = CreateWindowEx(WS_EX_TOPMOST, TOOLTIPS_CLASS, NULL,
                                 WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
                                 CW_USEDEFAULT, CW_USEDEFAULT,
                                 CW_USEDEFAULT, CW_USEDEFAULT,
                                 list, NULL, hinst, NULL);
        if (!st->tip) {
            sfree(text);
            return;
        }
        SetWindowSubclass(st->tip, kt_hl_tip_proc, 1, 0);
    }
    sfree(st->tip_text);
    st->tip_text = dupstr(p);
    sfree(text);
    if (own) {
        RECT lr;
        int w = 300;
        char *wrapped;
        if (GetWindowRect(list, &lr) && lr.right - lr.left > w)
            w = lr.right - lr.left;
        wrapped = kt_hl_wrap(list, st->tip_text, w - 2 * KT_HL_PAD - 8);
        sfree(st->tip_text);
        st->tip_text = wrapped;
    }

    /* The width the tip wraps at goes in BEFORE its text: a tip lays its
     * text out when the text arrives, and a width set after that leaves it
     * on one line. A row's own tip wraps at the list's width; a cut cell's
     * text stays on one line, as the cell shows it. */
    {
        RECT lr;
        int maxw = -1;
        if (own) {
            maxw = 300;
            if (GetWindowRect(list, &lr) && lr.right - lr.left > maxw)
                maxw = lr.right - lr.left;
        }
        SendMessage(st->tip, TTM_SETMAXTIPWIDTH, 0, maxw);
    }

    memset(&ti, 0, sizeof(ti));
    ti.cbSize = TTTOOLINFOA_V1_SIZE;
    ti.uFlags = TTF_TRACK | TTF_ABSOLUTE | TTF_TRANSPARENT;
    ti.hwnd = list;
    ti.lpszText = st->tip_text;
    if (!st->tip_added) {
        if (!SendMessage(st->tip, TTM_ADDTOOL, 0, (LPARAM)&ti))
            return;
        st->tip_added = true;
    } else {
        SendMessage(st->tip, TTM_UPDATETIPTEXT, 0, (LPARAM)&ti);
    }
    SendMessage(st->tip, WM_SETFONT,
                (WPARAM)SendMessage(list, WM_GETFONT, 0, 0), FALSE);
    kitty_theme_tooltip(st->tip, st->dlg && kitty_theme_window_dark(st->dlg));

    if (own) {
        /* A row's own tip is a message about the row, not its text: below
         * and to the right of the pointer, wrapped at the list's width, so
         * the row stays in view and keeps its clicks. Laid over the row, as
         * a cut cell's tip is, it took the right-click - the tip is a popup
         * window, and its context menu went nowhere - and the row's menu
         * (Show in Explorer, Rename...) was reachable by keyboard only. */
        POINT cp;
        if (!GetCursorPos(&cp)) {
            cp.x = ir.left;
            cp.y = ir.bottom;
            ClientToScreen(list, &cp);
        }
        SendMessage(st->tip, TTM_TRACKPOSITION, 0,
                    MAKELPARAM(cp.x + GetSystemMetrics(SM_CXCURSOR) / 2,
                               cp.y + GetSystemMetrics(SM_CYCURSOR) * 2 / 3));
    } else {
        /* The tip's TEXT goes where the cell's text is: the rectangle of the
         * text is turned into the rectangle of the window around it. */
        rc.left = ir.left + left + KT_HL_PAD;
        rc.top = ir.top + 1;
        rc.right = rc.left + sz.cx;
        rc.bottom = rc.top + sz.cy;
        MapWindowPoints(list, NULL, (LPPOINT)&rc, 2);
        SendMessage(st->tip, TTM_ADJUSTRECT, TRUE, (LPARAM)&rc);
        SendMessage(st->tip, TTM_TRACKPOSITION, 0, MAKELPARAM(rc.left, rc.top));
    }
    SendMessage(st->tip, TTM_TRACKACTIVATE, TRUE, (LPARAM)&ti);
    st->tip_shown = true;
    SetTimer(list, KT_HL_TIMER_ID, 100, NULL);
}

/* A row's own tip text broken into lines no wider than maxw pixels at the
 * list's font, at the spaces. The tracked tip did not wrap at the width
 * TTM_SETMAXTIPWIDTH gave it and stayed one line, wider than the list; with
 * a width set it does honour '\n', so the breaks are put in here. snewn'd. */
static char *kt_hl_wrap(HWND list, const char *text, int maxw)
{
    char *out = snewn(strlen(text) + 1, char);
    HDC hdc = GetDC(list);
    HFONT font = hdc ? (HFONT)SendMessage(list, WM_GETFONT, 0, 0) : NULL;
    HGDIOBJ old = (hdc && font) ? SelectObject(hdc, font) : NULL;
    size_t line = 0, i, lastsp = (size_t)-1;
    strcpy(out, text);
    for (i = 0; out[i]; i++) {
        SIZE sz;
        if (out[i] == '\n') { line = i + 1; lastsp = (size_t)-1; continue; }
        if (out[i] == ' ') lastsp = i;
        if (hdc && lastsp != (size_t)-1 && lastsp >= line &&
            GetTextExtentPoint32(hdc, out + line, (int)(i - line + 1), &sz) &&
            sz.cx > maxw) {
            out[lastsp] = '\n';
            line = lastsp + 1;
            lastsp = (size_t)-1;
        }
    }
    if (old) SelectObject(hdc, old);
    if (hdc) ReleaseDC(list, hdc);
    return out;
}

/* Is the cursor still over the cell the tip was shown for? */
static bool kt_hl_cursor_on_tip_cell(HWND list, struct kt_hl *st)
{
    POINT pt;
    RECT rc;
    DWORD hit;
    int left;

    if (!GetCursorPos(&pt) || !ScreenToClient(list, &pt) ||
        !GetClientRect(list, &rc) || !PtInRect(&rc, pt))
        return false;
    hit = (DWORD)SendMessage(list, LB_ITEMFROMPOINT, 0, MAKELPARAM(pt.x, pt.y));
    if (HIWORD(hit) || (int)LOWORD(hit) != st->tip_row ||
        st->tip_col < 0 || st->tip_col >= st->ncols)
        return false;
    left = st->tip_col ? st->edge[st->tip_col - 1] : 0;
    return pt.x >= left && pt.x < st->edge[st->tip_col];
}

static LRESULT CALLBACK kt_hl_proc(HWND hwnd, UINT msg, WPARAM wParam,
                                   LPARAM lParam, UINT_PTR id, DWORD_PTR ref)
{
    struct kt_hl *st = (struct kt_hl *)ref;

    switch (msg) {
      case LB_ADDSTRING:
      case LB_INSERTSTRING:
      case LB_DELETESTRING:
      case LB_RESETCONTENT:
      case WM_SETFONT:
      case WM_SIZE:
        st->dirty = true;
        kt_hl_tip_hide(st);
        break;
      case WM_PAINT:
        kt_hl_ensure(hwnd, st);
        break;
      case WM_MOUSEMOVE:
        kt_hl_hover(hwnd, st, (short)LOWORD(lParam), (short)HIWORD(lParam));
        break;
      case WM_MOUSELEAVE:
        /* The tip comes up UNDER the cursor, and that alone is reported as
         * the mouse leaving the list: hiding the tip on it brings the mouse
         * "back", which shows the tip again - a flicker with the cursor at
         * rest. While the tip is up the timer decides, from where the cursor
         * really is. */
        st->mouse_tracked = false;
        if (!st->tip_shown || !kt_hl_cursor_on_tip_cell(hwnd, st))
            kt_hl_tip_hide(st);
        break;
      case WM_TIMER:
        if (wParam == KT_HL_TIMER_ID) {
            if (st->tip_shown && !kt_hl_cursor_on_tip_cell(hwnd, st))
                kt_hl_tip_hide(st);
            return 0;
        }
        break;
      case WM_SHOWWINDOW:
        /* A cached panel is hidden, not destroyed: its tip must not stay
         * over the panel that replaces it. */
        if (!wParam)
            kt_hl_tip_hide(st);
        break;
      case WM_KEYDOWN:
        kt_hl_tip_hide(st);
        /* KiTTY: a key the list's owner handles (the session list's
         * Backspace = one folder up) never reaches the list */
        if (st->ctrl->listbox.rowkey &&
            st->ctrl->listbox.rowkey(st->ctrl, (int)wParam))
            return 0;
        /* KiTTY: in a view-only list the arrow and page keys scroll */
        if (st->ctrl->listbox.viewonly) {
            int sb = -1;
            switch (wParam) {
              case VK_UP:    sb = SB_LINEUP;   break;
              case VK_DOWN:  sb = SB_LINEDOWN; break;
              case VK_PRIOR: sb = SB_PAGEUP;   break;
              case VK_NEXT:  sb = SB_PAGEDOWN; break;
              case VK_HOME:  sb = SB_TOP;      break;
              case VK_END:   sb = SB_BOTTOM;   break;
            }
            if (sb >= 0) {
                SendMessage(hwnd, WM_VSCROLL, MAKEWPARAM(sb, 0), 0);
                return 0;
            }
        }
        break;
      case WM_CONTEXTMENU:
        /* KiTTY: the row under the mouse - or, from the keyboard (-1,-1),
         * the selected row - is selected and its menu offered. */
        if (st->ctrl->listbox.rowmenu) {
            POINT pt;
            int row = -1;
            kt_hl_tip_hide(st);
            pt.x = (short)LOWORD(lParam);
            pt.y = (short)HIWORD(lParam);
            if (pt.x == -1 && pt.y == -1) {
                RECT ir;
                row = (int)SendMessage(hwnd, LB_GETCARETINDEX, 0, 0);
                if (row < 0 ||
                    SendMessage(hwnd, LB_GETITEMRECT, row, (LPARAM)&ir) == LB_ERR)
                    return 0;
                pt.x = ir.left + 8;
                pt.y = ir.bottom;
                ClientToScreen(hwnd, &pt);
            } else {
                POINT cp = pt;
                DWORD hit;
                ScreenToClient(hwnd, &cp);
                hit = (DWORD)SendMessage(hwnd, LB_ITEMFROMPOINT, 0,
                                         MAKELPARAM(cp.x, cp.y));
                if (HIWORD(hit))
                    return 0;              /* below the last row */
                row = (int)LOWORD(hit);
            }
            {
                LRESULT idv = SendMessage(hwnd, LB_GETITEMDATA, row, 0);
                if (idv == LB_ERR)
                    return 0;
                st->ctrl->listbox.rowmenu(st->ctrl, row, (int)idv, pt.x, pt.y);
            }
            return 0;
        }
        break;
      case WM_LBUTTONDOWN:
      case WM_LBUTTONDBLCLK:
        kt_hl_tip_hide(st);
        /* KiTTY: a view-only list takes the focus, never a selection
         * (LBS_NOSEL alone still let a click select the row) */
        if (st->ctrl->listbox.viewonly) {
            SetFocus(hwnd);
            return 0;
        }
        break;
      case WM_VSCROLL:
      case WM_MOUSEWHEEL:
      case WM_KILLFOCUS:
        kt_hl_tip_hide(st);
        break;
      case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, kt_hl_proc, id);
        /* The tip's owner is the dialog, not this list: it outlives the
         * list unless it is destroyed here. */
        if (st->tip && IsWindow(st->tip))
            DestroyWindow(st->tip);
        sfree(st->tip_text);
        sfree(st);
        break;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}

static void kt_hl_attach(HWND list, dlgcontrol *ctrl)
{
    struct kt_hl *st;

    bool plain = !ctrl->listbox.headerrow;

    /* A header-row list has its columns fitted and a tip per cut cell. A
     * plain list of one column only gets the tip, for a cut row; one with
     * tab stops is drawn by the system on stops this code does not know. */
    if (!list)
        return;
    if (plain ? ctrl->listbox.ncols > 1
              : (ctrl->listbox.ncols < 2 ||
                 ctrl->listbox.ncols > KT_HL_MAXCOLS ||
                 !ctrl->listbox.percentages))
        return;
    st = snew(struct kt_hl);
    memset(st, 0, sizeof(*st));
    st->ctrl = ctrl;
    st->list = list;
    st->plain = plain;
    st->dlg = GetAncestor(list, GA_ROOT);
    st->ncols = plain ? 1 : ctrl->listbox.ncols;
    st->dirty = true;
    st->tip_row = st->tip_col = -1;
    if (!SetWindowSubclass(list, kt_hl_proc, KT_HL_SUBCLASS_ID, (DWORD_PTR)st))
        sfree(st);
}

/*
 * KiTTY: draw one row of a header-row list (dlgcontrol.listbox.headerrow).
 * Row 0 is the column header: its own background, never shown selected.
 * Every row is laid out with TabbedTextOut on the SAME tab positions, so the
 * header and the data align by construction - a plain listbox draws them
 * with the same tab stops too, but cannot colour one row.
 */
static void kitty_draw_header_list_item(struct dlgparam *dp, dlgcontrol *ctrl,
                                        LPDRAWITEMSTRUCT di)
{
    HDC hdc = di->hDC;
    RECT r = di->rcItem;
    bool dark = kitty_theme_window_dark(dp->hwnd);
    /* a plain list with row inks is drawn here too, and has no header */
    bool header = ctrl->listbox.headerrow && (di->itemID == 0);
    bool selected = !header && (di->itemState & ODS_SELECTED);
    COLORREF back, ink;
    int len, ntabs = 0, *tabs = NULL;
    char *text;

    if (di->itemID == (UINT)-1)
        return;                        /* an empty list's focus rectangle */
    if (header)
        back = dark ? kitty_theme_row_colour(true, true) : GetSysColor(COLOR_BTNFACE);
    else if (selected)
        back = GetSysColor(COLOR_HIGHLIGHT);
    else
        back = dark ? kitty_theme_row_colour(true, false) : GetSysColor(COLOR_WINDOW);
    ink = selected ? GetSysColor(COLOR_HIGHLIGHTTEXT)
        : dark ? kitty_theme_text_colour(true) : GetSysColor(COLOR_WINDOWTEXT);
    if (!header && !selected && ctrl->listbox.rowink) {
        unsigned long rgb;
        if (ctrl->listbox.rowink(ctrl, (int)di->itemData, dark, &rgb))
            ink = (COLORREF)rgb;
    }
    {
        HBRUSH b = CreateSolidBrush(back);
        FillRect(hdc, &r, b);
        DeleteObject(b);
    }
    if (ctrl->listbox.rowicon && !header) {
        /* the icon as high as the row less a pixel above and below, the
         * text after it (a row without an icon keeps the same place, so
         * the names line up) */
        int px = r.bottom - r.top - 2;
        HICON icon;
        if (px < 1)
            px = 1;
        icon = ctrl->listbox.rowicon(ctrl, (int)di->itemData, px, dark);
        if (icon)
            DrawIconEx(hdc, r.left + 2, r.top + 1, icon, px, px, 0, NULL,
                       DI_NORMAL);
        r.left += px + 6;
    }
    len = (int)SendMessage(di->hwndItem, LB_GETTEXTLEN, di->itemID, 0);
    if (len < 0)
        return;
    text = snewn(len + 1, char);
    SendMessage(di->hwndItem, LB_GETTEXT, di->itemID, (LPARAM)text);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, ink);
    if (ctrl->listbox.ncols > 1) {
        /*
         * One CLIPPED cell per column, not a tabbed line: a tab stop is a
         * minimum, so a cell longer than its column pushed everything after
         * it to the NEXT stop and the rows stopped lining up. Clipping keeps
         * every column where the header says it is; a long value is cut at
         * the column's edge, which is what a list view does too.
         */
        int width = r.right - r.left, percent = 0, i, x = r.left;
        char *p = text;
        struct kt_hl *st = NULL;
        DWORD_PTR ref = 0;
        /* The fitted edges, shared by the header and the rows; the
         * percentages only for a list that could not be subclassed. */
        if (GetWindowSubclass(di->hwndItem, kt_hl_proc, KT_HL_SUBCLASS_ID,
                              &ref) && ref) {
            st = (struct kt_hl *)ref;
            st->dlg = dp->hwnd;
            kt_hl_ensure(di->hwndItem, st);
        }
        for (i = 0; i < ctrl->listbox.ncols && p; i++) {
            char *tab = strchr(p, '\t');
            int right;
            RECT cell;
            if (i == ctrl->listbox.ncols - 1)
                right = r.right;
            else if (st)
                right = r.left + st->edge[i];
            else {
                percent += ctrl->listbox.percentages[i];
                right = r.left + width * percent / 100;
            }
            if (tab) *tab = '\0';
            cell = r;
            cell.left = x + 2;
            cell.right = right - 2;
            if (cell.right > cell.left)
                ExtTextOut(hdc, cell.left, r.top + 1, ETO_CLIPPED, &cell,
                           p, (UINT)strlen(p), NULL);
            x = right;
            p = tab ? tab + 1 : NULL;
        }
    } else if (ctrl->listbox.rowicon) {
        /* a row as high as the icon: the text in its middle */
        TEXTMETRIC tm;
        int y = r.top + 1;
        if (GetTextMetrics(hdc, &tm))
            y = r.top + (r.bottom - r.top - tm.tmHeight) / 2;
        ExtTextOut(hdc, r.left, y, ETO_CLIPPED, &r, text, len, NULL);
    } else {
        ExtTextOut(hdc, r.left + 2, r.top + 1, ETO_CLIPPED, &r, text, len, NULL);
    }
    if (!header && (di->itemState & ODS_FOCUS))
        DrawFocusRect(hdc, &di->rcItem);
    (void)ntabs; (void)tabs;
    sfree(text);
}

/*
 * A tab-control substitute when a real tab control is unavailable.
 */
void ersatztab(struct ctlpos *cp, const char *stext, int sid, int lid,
               int s2id)
{
    const int height = (COMBOHEIGHT > STATICHEIGHT ?
                        COMBOHEIGHT : STATICHEIGHT);
    RECT r;
    int bigwid, lwid, rwid, rpos;
    static const int BIGGAP = 15;
    static const int MEDGAP = 3;

    bigwid = cp->width + 2 * GAPBETWEEN - 2 * BIGGAP;
    cp->ypos += MEDGAP;
    rpos = BIGGAP + (bigwid + BIGGAP) / 2;
    lwid = rpos - 2 * BIGGAP;
    rwid = bigwid + BIGGAP - rpos;

    r.left = BIGGAP;
    /* Partner height + SS_CENTERIMAGE: see staticedit_internal. */
    r.top = cp->ypos;
    r.right = lwid;
    r.bottom = height;
    doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE,
          0, stext, sid);

    r.left = rpos;
    r.top = cp->ypos + (height - COMBOHEIGHT) / 2;
    r.right = rwid;
    r.bottom = COMBOHEIGHT * 10;
    doctl(cp, r, "COMBOBOX",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP |
          CBS_DROPDOWNLIST | CBS_HASSTRINGS, WS_EX_CLIENTEDGE, "", lid);

    cp->ypos += height + MEDGAP + GAPBETWEEN;

    r.left = GAPBETWEEN;
    r.top = cp->ypos;
    r.right = cp->width;
    r.bottom = 2;
    doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE | SS_ETCHEDHORZ,
          0, "", s2id);
}

/*
 * A static line, followed by an edit control on the left hand side
 * and a button on the right.
 *
 * KiTTY: the static is slines lines tall (at least one), so a label
 * of several lines pushes the edit row down instead of being cut.
 */
void editbutton(struct ctlpos *cp, const char *stext, int slines, int sid,
                int eid, const char *btext, int bid)
{
    const int height = (EDITHEIGHT > PUSHBTNHEIGHT ?
                        EDITHEIGHT : PUSHBTNHEIGHT);
    RECT r;
    int lwid, rwid, rpos;

    r.left = GAPBETWEEN;
    r.top = cp->ypos;
    r.right = cp->width;
    r.bottom = STATICHEIGHT * (slines > 1 ? slines : 1);
    cp->ypos += r.bottom + GAPWITHIN;
    doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE, 0, stext, sid);

    rpos = GAPBETWEEN + 3 * (cp->width + GAPBETWEEN) / 4;
    lwid = rpos - 2 * GAPBETWEEN;
    rwid = cp->width + GAPBETWEEN - rpos;

    r.left = GAPBETWEEN;
    r.top = cp->ypos + (height - EDITHEIGHT) / 2;
    r.right = lwid;
    r.bottom = EDITHEIGHT;
    doctl(cp, r, "EDIT",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
          WS_EX_CLIENTEDGE, "", eid);

    r.left = rpos;
    r.top = cp->ypos + (height - PUSHBTNHEIGHT) / 2;
    r.right = rwid;
    r.bottom = PUSHBTNHEIGHT;
    doctl(cp, r, "BUTTON",
          BS_NOTIFY | WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
          0, btext, bid);

    cp->ypos += height + GAPBETWEEN;
}

/*
 * A special control for manipulating an ordered preference list
 * (eg. for cipher selection).
 * XXX: this is a rough hack and could be improved.
 */
/* KiTTY: true while the second preference list of one control set is
 * laid out (the MAC list under the cipher list): its Up and Down buttons
 * carry no shortcut letter, the first list's already hold 'u' and 'd' and
 * a duplicate shortcut fails an assertion (winctrl_add_shortcuts). */
static bool prefslist_noaccel = false;

/*
 * KiTTY: a drag list exactly `lines` rows high. The dialog units give a
 * row 9 units (LISTINCREMENT), a list row in the box's font is shorter:
 * from about 9 rows on, the list showed a spare empty row (Host keys: 13
 * entries in 14 rows). The list box is cut to its rows plus its border,
 * *listheight (dialog units) follows, rounded up: the list box keeps whole
 * rows, so the rounding never adds one.
 */
static void kitty_prefslist_fit(struct ctlpos *cp, HWND ctl, int lines,
                                int *listheight)
{
    RECT wr, cr, u = { 0, 0, 4, 1000 };
    int ih, want;

    if (!ctl || lines < 1 ||
        (ih = (int)SendMessage(ctl, LB_GETITEMHEIGHT, 0, 0)) <= 0 ||
        !GetWindowRect(ctl, &wr) || !GetClientRect(ctl, &cr) ||
        !MapDialogRect(cp->hwnd, &u) || u.bottom <= 0)
        return;
    want = (wr.bottom - wr.top) - (cr.bottom - cr.top) + lines * ih;
    if (want >= wr.bottom - wr.top)
        return;
    SetWindowPos(ctl, NULL, 0, 0, wr.right - wr.left, want,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    *listheight = (want * 1000 + u.bottom - 1) / u.bottom;
}

void prefslist(struct prefslist *hdl, struct ctlpos *cp, int lines,
               const char *stext, int sid, int listid, int upbid, int dnbid)
{
    const static int percents[] = { 5, 75, 20 };
    RECT r;
    int xpos, percent = 0, i;
    int listheight = LISTHEIGHT + (lines - 1) * LISTINCREMENT;
    const int BTNSHEIGHT = 2*PUSHBTNHEIGHT + GAPBETWEEN;
    int totalheight, buttonpos;

    /* Squirrel away IDs. */
    hdl->listid = listid;
    hdl->upbid  = upbid;
    hdl->dnbid  = dnbid;

    /* The static label. */
    if (stext != NULL) {
        r.left = GAPBETWEEN;
        r.top = cp->ypos;
        r.right = cp->width;
        r.bottom = STATICHEIGHT;
        cp->ypos += r.bottom + GAPWITHIN;
        doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE, 0, stext, sid);
    }

    if (listheight > BTNSHEIGHT) {
        totalheight = listheight;
        buttonpos = (listheight - BTNSHEIGHT) / 2;
    } else {
        totalheight = BTNSHEIGHT;
        buttonpos = 0;
    }

    for (i=0; i<3; i++) {
        int left, wid;
        xpos = (cp->width + GAPBETWEEN) * percent / 100;
        left = xpos + GAPBETWEEN;
        percent += percents[i];
        xpos = (cp->width + GAPBETWEEN) * percent / 100;
        wid = xpos - left;

        switch (i) {
          case 1: {
            /* The drag list box. */
            r.left = left; r.right = wid;
            r.top = cp->ypos; r.bottom = listheight;
            HWND ctl = doctl(cp, r, "LISTBOX",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                             WS_VSCROLL | LBS_HASSTRINGS | LBS_USETABSTOPS |
                             (listbox_anyheight ? LBS_NOINTEGRALHEIGHT : 0),   /* KiTTY */
                             WS_EX_CLIENTEDGE,
                             "", listid);
            p_MakeDragList(ctl);
            kitty_prefslist_fit(cp, ctl, lines, &listheight);
            if (listheight > BTNSHEIGHT) {
                totalheight = listheight;
                buttonpos = (listheight - BTNSHEIGHT) / 2;
            } else {
                totalheight = BTNSHEIGHT;
                buttonpos = 0;
            }
            break;
          }

          case 2:
            /* The "Up" and "Down" buttons. */
            /* XXX worry about accelerators if we have more than one
             * prefslist on a panel */
            r.left = left; r.right = wid;
            r.top = cp->ypos + buttonpos; r.bottom = PUSHBTNHEIGHT;
            doctl(cp, r, "BUTTON",
                  BS_NOTIFY | WS_CHILD | WS_VISIBLE |
                  WS_TABSTOP | BS_PUSHBUTTON,
                  0, prefslist_noaccel ? "Up" : "&Up", upbid);

            r.left = left; r.right = wid;
            r.top = cp->ypos + buttonpos + PUSHBTNHEIGHT + GAPBETWEEN;
            r.bottom = PUSHBTNHEIGHT;
            doctl(cp, r, "BUTTON",
                  BS_NOTIFY | WS_CHILD | WS_VISIBLE |
                  WS_TABSTOP | BS_PUSHBUTTON,
                  0, prefslist_noaccel ? "Down" : "&Down", dnbid);

            break;

        }
    }

    cp->ypos += totalheight + GAPBETWEEN;

}

/*
 * Helper function for prefslist: move item in list box.
 *
 * Every access here goes through kitty_cfg_item rather than naming the
 * control on the dialog. The panel host owns the panel's controls now, so
 * GetDlgItem on the dialog - which is what SendDlgItemMessage does - returns
 * nothing, and a message sent to nothing succeeds silently. That is not a
 * paint defect that shows up on screen: the Up and Down buttons read a
 * selection of 0 and moved nothing at all, on every algorithm-order list in
 * the box.
 */
static void pl_moveitem(HWND hwnd, int listid, int src, int dst)
{
    int tlen, val;
    char *txt;
    /* Get the item's data. */
    tlen = SendMessage(kitty_cfg_item(hwnd, listid), LB_GETTEXTLEN, src, 0);
    txt = snewn(tlen+1, char);
    SendMessage(kitty_cfg_item(hwnd, listid), LB_GETTEXT, src, (LPARAM) txt);
    val = SendMessage(kitty_cfg_item(hwnd, listid), LB_GETITEMDATA, src, 0);
    /* Deselect old location. */
    SendMessage(kitty_cfg_item(hwnd, listid), LB_SETSEL, false, src);
    /* Delete it at the old location. */
    SendMessage(kitty_cfg_item(hwnd, listid), LB_DELETESTRING, src, 0);
    /* Insert it at new location. */
    SendMessage(kitty_cfg_item(hwnd, listid), LB_INSERTSTRING, dst,
                        (LPARAM) txt);
    SendMessage(kitty_cfg_item(hwnd, listid), LB_SETITEMDATA, dst,
                        (LPARAM) val);
    /* Set selection. */
    SendMessage(kitty_cfg_item(hwnd, listid), LB_SETCURSEL, dst, 0);
    sfree (txt);
}

int pl_itemfrompt(HWND hwnd, POINT cursor, bool scroll)
{
    int ret;
    POINT uppoint, downpoint;
    int updist, downdist, upitem, downitem, i;

    /*
     * Ghastly hackery to try to figure out not which
     * _item_, but which _gap between items_, the user
     * is pointing at. We do this by first working out
     * which list item is under the cursor, and then
     * working out how far the cursor would have to
     * move up or down before the answer was different.
     * Then we put the insertion point _above_ the
     * current item if the upper edge is closer than
     * the lower edge, or _below_ it if vice versa.
     */
    ret = p_LBItemFromPt(hwnd, cursor, scroll);
    if (ret == -1)
        return ret;
    ret = p_LBItemFromPt(hwnd, cursor, false);
    updist = downdist = 0;
    for (i = 1; i < 4096 && (!updist || !downdist); i++) {
        uppoint = downpoint = cursor;
        uppoint.y -= i;
        downpoint.y += i;
        upitem = p_LBItemFromPt(hwnd, uppoint, false);
        downitem = p_LBItemFromPt(hwnd, downpoint, false);
        if (!updist && upitem != ret)
            updist = i;
        if (!downdist && downitem != ret)
            downdist = i;
    }
    if (downdist < updist)
        ret++;
    return ret;
}

/*
 * Handler for prefslist above.
 *
 * Return value has bit 0 set if the dialog box procedure needs to
 * return true from handling this message; it has bit 1 set if a
 * change may have been made in the contents of the list.
 */
int handle_prefslist(struct prefslist *hdl,
                     int *array, int maxmemb,
                     bool is_dlmsg, HWND hwnd,
                     WPARAM wParam, LPARAM lParam)
{
    int i;
    int ret = 0;

    if (is_dlmsg) {

        if ((int)wParam == hdl->listid) {
            DRAGLISTINFO *dlm = (DRAGLISTINFO *)lParam;
            int dest = 0;              /* initialise to placate gcc */
            switch (dlm->uNotification) {
              case DL_BEGINDRAG:
                /* Add a dummy item to make pl_itemfrompt() work
                 * better.
                 * FIXME: this causes scrollbar glitches if the count of
                 *        listbox contains >= its height. */
                hdl->dummyitem =
                    SendMessage(kitty_cfg_item(hwnd, hdl->listid),
                                       LB_ADDSTRING, 0, (LPARAM) "");

                hdl->srcitem = p_LBItemFromPt(dlm->hWnd, dlm->ptCursor, true);
                hdl->dragging = false;
                /* XXX hack Q183115 */
                SetWindowLongPtr(hwnd, DWLP_MSGRESULT, true);
                ret |= 1; break;
              case DL_CANCELDRAG:
                p_DrawInsert(hwnd, dlm->hWnd, -1);     /* Clear arrow */
                SendMessage(kitty_cfg_item(hwnd, hdl->listid),
                                   LB_DELETESTRING, hdl->dummyitem, 0);
                hdl->dragging = false;
                ret |= 1; break;
              case DL_DRAGGING:
                hdl->dragging = true;
                dest = pl_itemfrompt(dlm->hWnd, dlm->ptCursor, true);
                if (dest > hdl->dummyitem) dest = hdl->dummyitem;
                p_DrawInsert (hwnd, dlm->hWnd, dest);
                if (dest >= 0)
                    SetWindowLongPtr(hwnd, DWLP_MSGRESULT, DL_MOVECURSOR);
                else
                    SetWindowLongPtr(hwnd, DWLP_MSGRESULT, DL_STOPCURSOR);
                ret |= 1; break;
              case DL_DROPPED:
                if (hdl->dragging) {
                    dest = pl_itemfrompt(dlm->hWnd, dlm->ptCursor, true);
                    if (dest > hdl->dummyitem) dest = hdl->dummyitem;
                    p_DrawInsert (hwnd, dlm->hWnd, -1);
                }
                SendMessage(kitty_cfg_item(hwnd, hdl->listid),
                                   LB_DELETESTRING, hdl->dummyitem, 0);
                if (hdl->dragging) {
                    hdl->dragging = false;
                    if (dest >= 0) {
                        /* Correct for "missing" item. */
                        if (dest > hdl->srcitem) dest--;
                        pl_moveitem(hwnd, hdl->listid, hdl->srcitem, dest);
                    }
                    ret |= 2;
                }
                ret |= 1; break;
            }
        }

    } else {

        if (((LOWORD(wParam) == hdl->upbid) ||
             (LOWORD(wParam) == hdl->dnbid)) &&
            ((HIWORD(wParam) == BN_CLICKED) ||
             (HIWORD(wParam) == BN_DOUBLECLICKED))) {
            /* Move an item up or down the list. */
            /* Get the current selection, if any. */
            int selection = SendMessage(kitty_cfg_item(hwnd, hdl->listid), LB_GETCURSEL, 0, 0);
            if (selection == LB_ERR) {
                MessageBeep(0);
            } else {
                int nitems;
                /* Get the total number of items. */
                nitems = SendMessage(kitty_cfg_item(hwnd, hdl->listid), LB_GETCOUNT, 0, 0);
                /* Should we do anything? */
                if (LOWORD(wParam) == hdl->upbid && (selection > 0))
                    pl_moveitem(hwnd, hdl->listid, selection, selection - 1);
                else if (LOWORD(wParam) == hdl->dnbid && (selection < nitems - 1))
                    pl_moveitem(hwnd, hdl->listid, selection, selection + 1);
                ret |= 2;
            }

        }

    }

    if (array) {
        /* Update array to match the list box. */
        for (i=0; i < maxmemb; i++)
            array[i] = SendMessage(kitty_cfg_item(hwnd, hdl->listid), LB_GETITEMDATA,
                                           i, 0);
    }

    return ret;
}

/*
 * A progress bar (from Common Controls). We like our progress bars
 * to be smooth and unbroken, without those ugly divisions; some
 * older compilers may not support that, but that's life.
 */
void progressbar(struct ctlpos *cp, int id)
{
    RECT r;

    r.left = GAPBETWEEN;
    r.top = cp->ypos;
    r.right = cp->width;
    r.bottom = PROGBARHEIGHT;
    cp->ypos += r.bottom + GAPBETWEEN;

    doctl(cp, r, PROGRESS_CLASS, WS_CHILD | WS_VISIBLE
#ifdef PBS_SMOOTH
          | PBS_SMOOTH
#endif
          , WS_EX_CLIENTEDGE, "", id);
}

/* ----------------------------------------------------------------------
 * Platform-specific side of portable dialog-box mechanism.
 */

/*
 * This function takes a string, escapes all the ampersands, and
 * places a single (unescaped) ampersand in front of the first
 * occurrence of the given shortcut character (which may be
 * NO_SHORTCUT).
 *
 * Return value is a malloc'ed copy of the processed version of the
 * string.
 */
static char *shortcut_escape(const char *text, char shortcut)
{
    if (!text)
        return NULL;                   /* sfree won't choke on this */

    strbuf *sb = strbuf_new();
    shortcut = tolower((unsigned char)shortcut);

    const char *p = text;
    while (*p) {
        if (shortcut != NO_SHORTCUT &&
            tolower((unsigned char)*p) == shortcut) {
            put_byte(sb, '&');
            shortcut = NO_SHORTCUT;    /* stop it happening twice */
        } else if (*p == '&') {
            put_byte(sb, '&');
        }
        put_byte(sb, *p++);
    }
    return strbuf_to_str(sb);
}

void winctrl_add_shortcuts(struct dlgparam *dp, struct winctrl *c)
{
    int i;
    for (i = 0; i < lenof(c->shortcuts); i++)
        if (c->shortcuts[i] != NO_SHORTCUT) {
            unsigned char s = tolower((unsigned char)c->shortcuts[i]);
            assert(!dp->shortcuts[s]);
            dp->shortcuts[s] = true;
        }
}

void winctrl_rem_shortcuts(struct dlgparam *dp, struct winctrl *c)
{
    int i;
    for (i = 0; i < lenof(c->shortcuts); i++)
        if (c->shortcuts[i] != NO_SHORTCUT) {
            unsigned char s = tolower((unsigned char)c->shortcuts[i]);
            assert(dp->shortcuts[s]);
            dp->shortcuts[s] = false;
        }
}

static int winctrl_cmp_byctrl(void *av, void *bv)
{
    struct winctrl *a = (struct winctrl *)av;
    struct winctrl *b = (struct winctrl *)bv;
    if (a->ctrl < b->ctrl)
        return -1;
    else if (a->ctrl > b->ctrl)
        return +1;
    else
        return 0;
}
static int winctrl_cmp_byid(void *av, void *bv)
{
    struct winctrl *a = (struct winctrl *)av;
    struct winctrl *b = (struct winctrl *)bv;
    if (a->base_id < b->base_id)
        return -1;
    else if (a->base_id > b->base_id)
        return +1;
    else
        return 0;
}
static int winctrl_cmp_byctrl_find(void *av, void *bv)
{
    dlgcontrol *a = (dlgcontrol *)av;
    struct winctrl *b = (struct winctrl *)bv;
    if (a < b->ctrl)
        return -1;
    else if (a > b->ctrl)
        return +1;
    else
        return 0;
}
static int winctrl_cmp_byid_find(void *av, void *bv)
{
    int *a = (int *)av;
    struct winctrl *b = (struct winctrl *)bv;
    if (*a < b->base_id)
        return -1;
    else if (*a >= b->base_id + b->num_ids)
        return +1;
    else
        return 0;
}

void winctrl_init(struct winctrls *wc)
{
    wc->byctrl = newtree234(winctrl_cmp_byctrl);
    wc->byid = newtree234(winctrl_cmp_byid);
}
void winctrl_cleanup(struct winctrls *wc)
{
    struct winctrl *c;

    while ((c = index234(wc->byid, 0)) != NULL) {
        winctrl_remove(wc, c);
        sfree(c->data);
        sfree(c);
    }

    freetree234(wc->byctrl);
    freetree234(wc->byid);
    wc->byctrl = wc->byid = NULL;
}

void winctrl_add(struct winctrls *wc, struct winctrl *c)
{
    struct winctrl *ret;
    if (c->ctrl) {
        ret = add234(wc->byctrl, c);
        assert(ret == c);
    }
    ret = add234(wc->byid, c);
    assert(ret == c);
}

void winctrl_remove(struct winctrls *wc, struct winctrl *c)
{
    struct winctrl *ret;
    ret = del234(wc->byctrl, c);
    ret = del234(wc->byid, c);
    assert(ret == c);
}

struct winctrl *winctrl_findbyctrl(struct winctrls *wc, dlgcontrol *ctrl)
{
    return find234(wc->byctrl, ctrl, winctrl_cmp_byctrl_find);
}

struct winctrl *winctrl_findbyid(struct winctrls *wc, int id)
{
    return find234(wc->byid, &id, winctrl_cmp_byid_find);
}

struct winctrl *winctrl_findbyindex(struct winctrls *wc, int index)
{
    return index234(wc->byid, index);
}

static void move_windows(HWND hwnd, int base_id, int num_ids, LONG dy)
{
    if (!dy)
        return;
    for (int i = 0; i < num_ids; i++) {
        HWND win = GetDlgItem(hwnd, base_id + i);

        RECT rect;
        if (!GetWindowRect(win, &rect))
            continue;

        POINT p;
        p.x = rect.left;
        p.y = rect.top + dy;
        if (!ScreenToClient(hwnd, &p))
            continue;

        SetWindowPos(win, NULL, p.x, p.y, 0, 0,
                     SWP_NOACTIVATE | SWP_NOSIZE | SWP_NOZORDER);
    }
}

/*
 * KiTTY: the closed field of a combo box as tall as `want' (the edit box it
 * overlays). A combo box ignores the height it is created with and sizes its
 * closed field from the font, so over an edit box it would stand taller than
 * the edit it replaces. CB_SETITEMHEIGHT with index -1 sets the height of
 * that field. The combo adds its own edges to it, so the item height is
 * moved by the difference measured on the window, then measured once more.
 */
static void kitty_overlay_fit(HWND b, int want)
{
    for (int tries = 0; tries < 2; tries++) {
        RECT rb;
        LRESULT ih;
        int have;
        if (!GetWindowRect(b, &rb))
            break;
        have = (int)(rb.bottom - rb.top);
        if (have == want)
            break;
        ih = SendMessage(b, CB_GETITEMHEIGHT, (WPARAM)-1, 0);
        if (ih == CB_ERR || ih + (want - have) < 1)
            break;
        SendMessage(b, CB_SETITEMHEIGHT, (WPARAM)-1,
                    (LPARAM)(ih + (want - have)));
    }
}

/*
 * KiTTY: put an overlay (same_place_as, dialog.h) onto the control it
 * overlays, window by window, then hide it. Its handler shows it.
 *
 * The window's own height (the size handed to SetWindowPos) is the height
 * of the opened list. It is kept. SetWindowPos with a size sets the field
 * back to its height from the font, so the field height comes after it.
 * The box sets it back once more while it is built, so dlg_ctrl_show fits
 * it again each time the overlay is shown.
 */
static void kitty_overlay_place(HWND parent, struct winctrl *mine,
                                struct winctrl *partner)
{
    mine->hidden = true;
    for (int k = 0; k < mine->num_ids; k++) {
        HWND b = GetDlgItem(parent, mine->base_id + k);
        HWND a = (partner && k < partner->num_ids) ?
            GetDlgItem(parent, partner->base_id + k) : NULL;
        RECT ra, rb;
        char cls[32];

        if (!b)
            continue;
        if (a && GetWindowRect(a, &ra)) {
            MapWindowPoints(NULL, parent, (POINT *)&ra, 2);
            if (GetClassNameA(b, cls, sizeof(cls)) &&
                !stricmp(cls, "COMBOBOX")) {
                int want = (int)(ra.bottom - ra.top), listh;
                if (SendMessage(b, CB_GETDROPPEDCONTROLRECT, 0,
                                (LPARAM)&rb))
                    listh = (int)(rb.bottom - rb.top);
                else
                    listh = want * 8;
                SetWindowPos(b, NULL, ra.left, ra.top,
                             ra.right - ra.left, listh,
                             SWP_NOACTIVATE | SWP_NOZORDER);
                kitty_overlay_fit(b, want);
            } else {
                SetWindowPos(b, NULL, ra.left, ra.top,
                             ra.right - ra.left, ra.bottom - ra.top,
                             SWP_NOACTIVATE | SWP_NOZORDER);
            }
        }
        ShowWindow(b, SW_HIDE);
    }
}

void winctrl_layout(struct dlgparam *dp, struct winctrls *wc,
                    struct ctlpos *cp, struct controlset *s, int *id)
{
    struct ctlpos columns[16];
    int ncols, colstart, colspan;

    struct ctlpos tabdelays[16];
    dlgcontrol *tabdelayed[16];
    int ntabdelays;

    struct ctlpos pos;

    char shortcuts[MAX_SHORTCUTS_PER_CTRL];
    int nshortcuts;
    char *escaped;
    int i, actual_base_id, base_id, num_ids, align_id_relative;
    void *data;
    /* KiTTY: where each control of this set started (its ypos), so that an
     * overlay (same_place_as, dialog.h) can start at the same place */
    int *kitty_top = snewn(s->ncontrols + 1, int);
    /* KiTTY: a preference list of this set already took 'u' and 'd' */
    bool kitty_prefslist_accels = false;

    base_id = *id;

    ctrlset_normalise_aligns(s);

    /* Start a containing box, if we have a boxname. */
    if (s->boxname && *s->boxname) {
        struct winctrl *c = snew(struct winctrl);
        c->ctrl = NULL;
        c->base_id = c->align_id = base_id;
        c->num_ids = 1;
        c->data = NULL;
        c->hidden = false;
        memset(c->shortcuts, NO_SHORTCUT, lenof(c->shortcuts));
        winctrl_add(wc, c);
        beginbox(cp, s->boxtitle, base_id);
        base_id++;
    }

    /* Draw a title, if we have one. */
    if (!s->boxname && s->boxtitle) {
        struct winctrl *c = snew(struct winctrl);
        c->ctrl = NULL;
        c->base_id = c->align_id = base_id;
        c->num_ids = 1;
        c->data = dupstr(s->boxtitle);
        c->hidden = false;
        memset(c->shortcuts, NO_SHORTCUT, lenof(c->shortcuts));
        winctrl_add(wc, c);
        paneltitle(cp, base_id);
        base_id++;
    }

    /* Initially we have just one column. */
    ncols = 1;
    columns[0] = *cp;                  /* structure copy */

    /* And initially, there are no pending tab-delayed controls. */
    ntabdelays = 0;

    /* Loop over each control in the controlset. */
    for (i = 0; i < s->ncontrols; i++) {
        dlgcontrol *ctrl = s->ctrls[i];

        /*
         * Generic processing that pertains to all control types.
         * At the end of this if statement, we'll have produced
         * `ctrl' (a pointer to the control we have to create, or
         * think about creating, in this iteration of the loop),
         * `pos' (a suitable ctlpos with which to position it), and
         * `c' (a winctrl structure to receive details of the
         * dialog IDs). Or we'll have done a `continue', if it was
         * CTRL_COLUMNS and doesn't require any control creation at
         * all.
         */
        if (ctrl->type == CTRL_COLUMNS) {
            assert((ctrl->columns.ncols == 1) ^ (ncols == 1));

            if (ncols == 1) {
                /*
                 * We're splitting into multiple columns.
                 */
                int lpercent, rpercent, lx, rx, i;

                ncols = ctrl->columns.ncols;
                assert(ncols <= lenof(columns));
                for (i = 1; i < ncols; i++)
                    columns[i] = columns[0];   /* structure copy */

                lpercent = 0;
                for (i = 0; i < ncols; i++) {
                    rpercent = lpercent + ctrl->columns.percentages[i];
                    lx = columns[i].xoff + lpercent *
                        (columns[i].width + GAPBETWEEN) / 100;
                    rx = columns[i].xoff + rpercent *
                        (columns[i].width + GAPBETWEEN) / 100;
                    columns[i].xoff = lx;
                    columns[i].width = rx - lx - GAPBETWEEN;
                    lpercent = rpercent;
                }
            } else {
                /*
                 * We're recombining the various columns into one.
                 */
                int maxy = columns[0].ypos;
                int i;
                for (i = 1; i < ncols; i++)
                    if (maxy < columns[i].ypos)
                        maxy = columns[i].ypos;
                ncols = 1;
                columns[0] = *cp;      /* structure copy */
                columns[0].ypos = maxy;
            }

            continue;
        } else if (ctrl->type == CTRL_TABDELAY) {
            int i;

            assert(!ctrl->delay_taborder);
            ctrl = ctrl->tabdelay.ctrl;

            for (i = 0; i < ntabdelays; i++)
                if (tabdelayed[i] == ctrl)
                    break;
            assert(i < ntabdelays);    /* we have to have found it */

            pos = tabdelays[i];        /* structure copy */

            colstart = colspan = -1;   /* indicate this was tab-delayed */

        } else {
            /*
             * If it wasn't one of those, it's a genuine control;
             * so we'll have to compute a position for it now, by
             * checking its column span.
             */
            int col;

            colstart = COLUMN_START(ctrl->column);
            colspan = COLUMN_SPAN(ctrl->column);

            pos = columns[colstart];   /* structure copy */
            pos.width = columns[colstart+colspan-1].width +
                (columns[colstart+colspan-1].xoff - columns[colstart].xoff);

            for (col = colstart; col < colstart+colspan; col++)
                if (pos.ypos < columns[col].ypos)
                    pos.ypos = columns[col].ypos;

            /* KiTTY: an overlay starts where the control it overlays
             * started (same_place_as, dialog.h) */
            if (ctrl->same_place_as) {
                for (int j = 0; j < i; j++)
                    if (s->ctrls[j] == ctrl->same_place_as) {
                        pos.ypos = kitty_top[j];
                        break;
                    }
            }
            kitty_top[i] = pos.ypos;

            /*
             * If this control is to be tabdelayed, add it to the
             * tabdelay list, and unset pos.hwnd to inhibit actual
             * control creation.
             */
            if (ctrl->delay_taborder) {
                assert(ntabdelays < lenof(tabdelays));
                tabdelays[ntabdelays] = pos;   /* structure copy */
                tabdelayed[ntabdelays] = ctrl;
                ntabdelays++;
                pos.hwnd = NULL;
            }
        }

        /* Most controls don't need anything in c->data. */
        data = NULL;

        /* And they all start off with no shortcuts registered. */
        memset(shortcuts, NO_SHORTCUT, lenof(shortcuts));
        nshortcuts = 0;

        /* Almost all controls start at base_id. */
        actual_base_id = base_id;

        /* For vertical alignment purposes, the most relevant control
         * in a group is usually the last one. But that can be
         * overridden occasionally. */
        align_id_relative = -1;

        /*
         * Now we're ready to actually create the control, by
         * switching on its type.
         */
        switch (ctrl->type) {
          case CTRL_TEXT:
            if (ctrl->text.image) {
                /* KiTTY: a picture (ctrl_image) */
                num_ids = 1;
                kitty_imagebox(&pos, ctrl->text.lines, base_id);
            } else if (ctrl->text.wrap) {
                char *wrapped, *escaped;
                int lines;
                num_ids = 1;
                wrapped = staticwrap(&pos, cp->hwnd,
                                     ctrl->label, &lines);
                /* KiTTY: a note whose text is set at run time reserves
                 * the lines it may need (see text.lines in dialog.h). */
                if (lines < ctrl->text.lines)
                    lines = ctrl->text.lines;
                escaped = shortcut_escape(wrapped, NO_SHORTCUT);
                statictext(&pos, escaped, lines, base_id);
                sfree(escaped);
                sfree(wrapped);
            } else {
                num_ids = 1;
                editboxfw(&pos, false, true, NULL, 0, base_id);
                SetDlgItemText(pos.hwnd, base_id, ctrl->label);
                MakeDlgItemBorderless(pos.hwnd, base_id);
            }
            break;
          case CTRL_EDITBOX:
            num_ids = 2;               /* static, edit */
            escaped = shortcut_escape(ctrl->label,
                                      ctrl->editbox.shortcut);
            shortcuts[nshortcuts++] = ctrl->editbox.shortcut;
            if (ctrl->editbox.multiline) {
                multiline_editbox(&pos, escaped, base_id, base_id+1,
                                  ctrl->editbox.lines, ctrl->editbox.readonly,
                                  ctrl->editbox.linkview);
            } else if (ctrl->editbox.percentwidth == 100) {
                if (ctrl->editbox.has_list)
                    combobox(&pos, escaped,
                             base_id, base_id+1);
                else
                    editboxfw(&pos, ctrl->editbox.password, false, escaped,
                              base_id, base_id+1);
            } else {
                if (ctrl->editbox.has_list) {
                    staticcombo(&pos, escaped, base_id, base_id+1,
                                ctrl->editbox.percentwidth);
                } else {
                    (ctrl->editbox.password ? staticpassedit : staticedit)
                        (&pos, escaped, base_id, base_id+1,
                         ctrl->editbox.percentwidth);
                }
            }
            sfree(escaped);
            break;
          case CTRL_RADIO: {
            num_ids = ctrl->radio.nbuttons + 1;   /* label as well */
            struct radio *buttons;
            int i;

            escaped = shortcut_escape(ctrl->label,
                                      ctrl->radio.shortcut);
            shortcuts[nshortcuts++] = ctrl->radio.shortcut;

            buttons = snewn(ctrl->radio.nbuttons, struct radio);

            for (i = 0; i < ctrl->radio.nbuttons; i++) {
                buttons[i].text =
                    shortcut_escape(ctrl->radio.buttons[i],
                                    (char)(ctrl->radio.shortcuts ?
                                           ctrl->radio.shortcuts[i] :
                                           NO_SHORTCUT));
                buttons[i].id = base_id + 1 + i;
                if (ctrl->radio.shortcuts) {
                    assert(nshortcuts < MAX_SHORTCUTS_PER_CTRL);
                    shortcuts[nshortcuts++] = ctrl->radio.shortcuts[i];
                }
            }

            radioline_common(&pos, escaped, base_id,
                             ctrl->radio.ncolumns,
                             buttons, ctrl->radio.nbuttons);

            for (i = 0; i < ctrl->radio.nbuttons; i++) {
                sfree((char *)buttons[i].text);
            }
            sfree(buttons);
            sfree(escaped);
            break;
          }
          case CTRL_CHECKBOX:
            num_ids = 1;
            escaped = shortcut_escape(ctrl->label,
                                      ctrl->checkbox.shortcut);
            shortcuts[nshortcuts++] = ctrl->checkbox.shortcut;
            checkbox(&pos, escaped, base_id);
            sfree(escaped);
            break;
          case CTRL_BUTTON:
            escaped = shortcut_escape(ctrl->label,
                                      ctrl->button.shortcut);
            shortcuts[nshortcuts++] = ctrl->button.shortcut;
            if (ctrl->button.iscancel)
                actual_base_id = IDCANCEL;
            num_ids = 1;
            button(&pos, escaped, actual_base_id, ctrl->button.isdefault);
            sfree(escaped);
            break;
          case CTRL_LISTBOX:
            num_ids = 2;
            escaped = shortcut_escape(ctrl->label,
                                      ctrl->listbox.shortcut);
            shortcuts[nshortcuts++] = ctrl->listbox.shortcut;
            if (ctrl->listbox.draglist) {
                data = snew(struct prefslist);
                num_ids = 4;
                prefslist_noaccel = kitty_prefslist_accels;
                listbox_anyheight = kitty_listbox_fills_panel &&
                                    kitty_listbox_fills_panel(ctrl);
                prefslist(data, &pos, ctrl->listbox.height, escaped,
                          base_id, base_id+1, base_id+2, base_id+3);
                listbox_anyheight = false;
                prefslist_noaccel = false;
                if (!kitty_prefslist_accels) {
                    shortcuts[nshortcuts++] = 'u';   /* Up */
                    shortcuts[nshortcuts++] = 'd';   /* Down */
                    kitty_prefslist_accels = true;
                }
            } else if (ctrl->listbox.height == 0) {
                /* Drop-down list. */
                if (ctrl->listbox.percentwidth == 100) {
                    staticddlbig(&pos, escaped,
                                 base_id, base_id+1);
                } else {
                    staticddl(&pos, escaped, base_id,
                              base_id+1, ctrl->listbox.percentwidth);
                }
            } else {
                /* Ordinary list. */
                /* KiTTY: owner-drawn for a header row, and for a per-row ink */
                listbox_anyheight = kitty_listbox_fills_panel &&
                                    kitty_listbox_fills_panel(ctrl);
                listbox(&pos, escaped, base_id, base_id+1,
                        ctrl->listbox.height,
                        ctrl->listbox.viewonly ? -1 : ctrl->listbox.multisel,
                        ctrl->listbox.headerrow || ctrl->listbox.rowink ||
                        ctrl->listbox.rowicon);
                listbox_anyheight = false;
                kt_hl_attach(GetDlgItem(cp->hwnd, base_id+1), ctrl);
                if (ctrl->listbox.rowicon) {
                    /* KiTTY: rows at least as high as a small icon */
                    HWND lh = GetDlgItem(cp->hwnd, base_id+1);
                    int want = GetSystemMetrics(SM_CYSMICON) + 2;
                    LRESULT have = lh ? SendMessage(lh, LB_GETITEMHEIGHT, 0, 0) : 0;
                    if (lh && have != LB_ERR && have < want)
                        SendMessage(lh, LB_SETITEMHEIGHT, 0, want);
                }
            }
            if (ctrl->listbox.ncols) {
                /*
                 * This method of getting the box width is a bit of
                 * a hack; we'd do better to try to retrieve the
                 * actual width in dialog units from doctl() just
                 * before MapDialogRect. But that's going to be no
                 * fun, and this should be good enough accuracy.
                 */
                int width = cp->width * ctrl->listbox.percentwidth;
                int *tabarray;
                int i, percent;

                tabarray = snewn(ctrl->listbox.ncols-1, int);
                percent = 0;
                for (i = 0; i < ctrl->listbox.ncols-1; i++) {
                    percent += ctrl->listbox.percentages[i];
                    tabarray[i] = width * percent / 10000;
                }
                SendDlgItemMessage(cp->hwnd, base_id+1, LB_SETTABSTOPS,
                                   ctrl->listbox.ncols-1, (LPARAM)tabarray);
                sfree(tabarray);
            }
            sfree(escaped);
            break;
          case CTRL_FILESELECT:
            shortcuts[nshortcuts++] = ctrl->fileselect.shortcut;
            num_ids = 3;
            if (!ctrl->fileselect.just_button) {
                /* KiTTY: the label wrapped to the panel width, its own
                 * line breaks kept, and as many lines tall as that
                 * takes: a second line used to be cut off. */
                int lines;
                char *wrapped = staticwrap_lines(&pos, cp->hwnd,
                                                 ctrl->label, &lines);
                escaped = shortcut_escape(wrapped,
                                          ctrl->fileselect.shortcut);
                sfree(wrapped);
                /* KiTTY: FILTER_FOLDERS is a folder row - same aligned
                 * label / box / button line, but the button opens the
                 * folder picker and is labelled as such. */
                editbutton(&pos, escaped, lines, base_id, base_id+1,
                           ctrl->fileselect.filter == FILTER_FOLDERS ?
                               KT_KSET_TT_LOCATE : "Browse...", base_id+2);
            } else {
                escaped = shortcut_escape(ctrl->label,
                                          ctrl->fileselect.shortcut);
                button(&pos, escaped, base_id+2, false);
            }
            sfree(escaped);
            break;
          case CTRL_FONTSELECT:
            num_ids = 3;
            escaped = shortcut_escape(ctrl->label,
                                      ctrl->fontselect.shortcut);
            shortcuts[nshortcuts++] = ctrl->fontselect.shortcut;
            statictext(&pos, escaped, 1, base_id);
            staticbtn(&pos, "", base_id+1, "Change...", base_id+2);
            data = fontspec_new_default();
            sfree(escaped);
            break;
          default:
            unreachable("bad control type in winctrl_layout");
        }

        /* Translate the original align_id_relative of -1 into n-1 */
        if (align_id_relative < 0)
            align_id_relative += num_ids;

        /*
         * Create a `struct winctrl' for this control, and advance
         * the dialog ID counter, if it's actually been created
         * (and isn't tabdelayed).
         */
        if (pos.hwnd) {
            struct winctrl *c = snew(struct winctrl);

            c->ctrl = ctrl;
            c->base_id = actual_base_id;
            c->align_id = c->base_id + align_id_relative;
            c->num_ids = num_ids;
            c->data = data;
            c->hidden = false;
            memcpy(c->shortcuts, shortcuts, sizeof(shortcuts));
            /* KiTTY: an overlay draws its letter in the label but does
             * not claim it - the control it overlays holds the same one,
             * and only one of the two is ever visible */
            if (ctrl->same_place_as)
                memset(c->shortcuts, NO_SHORTCUT, lenof(c->shortcuts));
            winctrl_add(wc, c);
            winctrl_add_shortcuts(dp, c);
            if (actual_base_id == base_id)
                base_id += num_ids;
            if (ctrl->same_place_as)
                kitty_overlay_place(pos.hwnd, c,
                                    winctrl_findbyctrl(wc, ctrl->same_place_as));

            if (ctrl->align_next_to) {
                /*
                 * Implement align_next_to by looking at the y extents
                 * of the two controls now that both are created, and
                 * moving one or the other downwards so that they're
                 * centred on a common horizontal line.
                 */
                LONG mid2 = 0;
                for (dlgcontrol *thisctrl = ctrl; thisctrl;
                     thisctrl = thisctrl->align_next_to) {
                    struct winctrl *thisc = winctrl_findbyctrl(wc, thisctrl);
                    assert(thisc);

                    HWND win = GetDlgItem(pos.hwnd, thisc->align_id);
                    assert(win);

                    RECT rect;
                    if (!GetWindowRect(win, &rect))
                        continue;
                    if (mid2 < rect.top + rect.bottom)
                        mid2 = rect.top + rect.bottom;
                }

                for (dlgcontrol *thisctrl = ctrl; thisctrl;
                     thisctrl = thisctrl->align_next_to) {
                    struct winctrl *thisc = winctrl_findbyctrl(wc, thisctrl);
                    assert(thisc);

                    HWND win = GetDlgItem(pos.hwnd, thisc->align_id);
                    assert(win);

                    RECT rect;
                    if (!GetWindowRect(win, &rect))
                        continue;

                    LONG dy = (mid2 - (rect.top + rect.bottom)) / 2;
                    move_windows(pos.hwnd, thisc->base_id, thisc->num_ids, dy);
                }
            }
        } else {
            sfree(data);
        }

        if (colstart >= 0 && !ctrl->same_place_as) {
            /*
             * Update the ypos in all columns crossed by this
             * control. (KiTTY: not for an overlay, which takes no
             * space of its own.)
             */
            int i;
            for (i = colstart; i < colstart+colspan; i++)
                columns[i].ypos = pos.ypos;
        }
    }
    sfree(kitty_top);

    /*
     * We've now finished laying out the controls; so now update
     * the ctlpos and control ID that were passed in, terminate
     * any containing box, and return.
     */
    for (i = 0; i < ncols; i++)
        if (cp->ypos < columns[i].ypos)
            cp->ypos = columns[i].ypos;
    *id = base_id;

    if (s->boxname && *s->boxname)
        endbox(cp);
}

/* KiTTY: the Ctrl+G cross-folder search follows where the focus goes. The
 * config code plants this hook while its session panel exists (see
 * kitty_config_ctrl_focus_gained() in kitty/kitty_config.c) and clears it
 * with the panel. A function pointer rather than an extern with a stub,
 * because controls.c also links into binaries that carry no config code at
 * all (puttygen, pageant); for them it stays NULL and costs one test. */
void (*kitty_ctrl_focus_hook)(dlgcontrol *ctrl, struct dlgparam *dp) = NULL;

static void winctrl_set_focus(dlgcontrol *ctrl, struct dlgparam *dp,
                              bool has_focus)
{
    if (has_focus) {
        if (dp->focused)
            dp->lastfocused = dp->focused;
        dp->focused = ctrl;
        if (kitty_ctrl_focus_hook)
            kitty_ctrl_focus_hook(ctrl, dp);
    } else if (!has_focus && dp->focused == ctrl) {
        dp->lastfocused = dp->focused;
        dp->focused = NULL;
    }
}

dlgcontrol *dlg_last_focused(dlgcontrol *ctrl, dlgparam *dp)
{
    return dp->focused == ctrl ? dp->lastfocused : dp->focused;
}

bool dlg_is_focused(dlgcontrol *ctrl, dlgparam *dp)
{
    return dp->focused == ctrl;
}

/*
 * The dialog-box procedure calls this function to handle Windows
 * messages on a control we manage.
 */
bool winctrl_handle_command(struct dlgparam *dp, UINT msg,
                            WPARAM wParam, LPARAM lParam)
{
    struct winctrl *c;
    dlgcontrol *ctrl;
    int i, id;
    bool ret;
    static UINT draglistmsg = WM_NULL;

    /*
     * Filter out pointless window messages. Our interest is in
     * WM_COMMAND and the drag list message, and nothing else.
     */
    if (draglistmsg == WM_NULL)
        draglistmsg = RegisterWindowMessage (DRAGLISTMSGSTRING);

    if (msg != draglistmsg && msg != WM_COMMAND && msg != WM_DRAWITEM)
        return false;

    /*
     * Look up the control ID in our data.
     */
    c = NULL;
    for (i = 0; i < dp->nctrltrees; i++) {
        c = winctrl_findbyid(dp->controltrees[i], LOWORD(wParam));
        if (c)
            break;
    }
    if (!c)
        return false;                  /* we have nothing to do */

    if (msg == WM_DRAWITEM && c->ctrl && c->ctrl->type == CTRL_LISTBOX &&
        (c->ctrl->listbox.headerrow || c->ctrl->listbox.rowink ||
         c->ctrl->listbox.rowicon)) {
        /* KiTTY: a row of a header-row list, or of a list with row inks or
         * row icons. */
        kitty_draw_header_list_item(dp, c->ctrl, (LPDRAWITEMSTRUCT)lParam);
        return true;
    }

    if (msg == WM_DRAWITEM && c->ctrl && c->ctrl->type == CTRL_TEXT &&
        c->ctrl->text.image) {
        /* KiTTY: a picture (ctrl_image) on the panel's own background, as
         * high as the control and at most 48 pixels at 96 dpi, at its left */
        LPDRAWITEMSTRUCT di = (LPDRAWITEMSTRUCT) lParam;
        RECT r = di->rcItem;
        HWND parent = GetParent(di->hwndItem);
        HBRUSH back = parent ? (HBRUSH)SendMessage(parent, WM_CTLCOLORSTATIC,
                                                   (WPARAM)di->hDC,
                                                   (LPARAM)di->hwndItem) : NULL;
        int px = r.bottom - r.top;
        int most = MulDiv(48, GetDeviceCaps(di->hDC, LOGPIXELSY), 96);
        HICON icon;
        FillRect(di->hDC, &r, back ? back : GetSysColorBrush(COLOR_BTNFACE));
        if (px > most)
            px = most;
        if (px > 0) {
            icon = c->ctrl->text.image(c->ctrl, dp->data, px,
                                       kitty_theme_window_dark(dp->hwnd));
            if (icon)
                DrawIconEx(di->hDC, r.left, r.top + (r.bottom - r.top - px) / 2,
                           icon, px, px, 0, NULL, DI_NORMAL);
        }
        return true;
    }

    if (msg == WM_DRAWITEM) {
        /*
         * Owner-draw request for a panel title.
         */
        LPDRAWITEMSTRUCT di = (LPDRAWITEMSTRUCT) lParam;
        HDC hdc = di->hDC;
        RECT r = di->rcItem;
        SIZE s;
        /*
         * The panel's title is drawn here rather than by a control, so it has
         * no WM_CTLCOLOR to answer with and takes the device context's default
         * ink - black. On a dark panel that is black on near-black: present,
         * and unreadable. The theme is asked for the colours instead.
         */
        bool dark = kitty_theme_window_dark(dp->hwnd);

        SetMapMode(hdc, MM_TEXT);      /* ensure logical units == pixels */

        if (dark) {
            HBRUSH back = kitty_theme_backbrush(dp->hwnd);
            if (back)
                FillRect(hdc, &r, back);
            SetBkMode(hdc, TRANSPARENT);
            SetTextColor(hdc, kitty_theme_text_colour(true));
        }
        GetTextExtentPoint32(hdc, (char *)c->data,
                             strlen((char *)c->data), &s);
        DrawEdge(hdc, &r, EDGE_ETCHED, BF_ADJUST | BF_RECT);
        TextOut(hdc,
                r.left + (r.right-r.left-s.cx)/2,
                r.top + (r.bottom-r.top-s.cy)/2,
                (char *)c->data, strlen((char *)c->data));

        return true;
    }

    ctrl = c->ctrl;
    id = LOWORD(wParam) - c->base_id;

    if (!ctrl || !ctrl->handler)
        return false;                  /* nothing we can do here */

    /*
     * From here on we do not issue `return' statements until the
     * very end of the dialog box: any event handler is entitled to
     * ask for a colour selector, so we _must_ always allow control
     * to reach the end of this switch statement so that the
     * subsequent code can test dp->coloursel_wanted().
     */
    ret = false;
    dp->coloursel_wanted = false;

    /*
     * Now switch on the control type and the message.
     */
    switch (ctrl->type) {
      case CTRL_EDITBOX:
        if (msg == WM_COMMAND && !ctrl->editbox.has_list &&
            (HIWORD(wParam) == EN_SETFOCUS || HIWORD(wParam) == EN_KILLFOCUS))
            winctrl_set_focus(ctrl, dp, HIWORD(wParam) == EN_SETFOCUS);
        if (msg == WM_COMMAND && ctrl->editbox.has_list &&
            (HIWORD(wParam)==CBN_SETFOCUS || HIWORD(wParam)==CBN_KILLFOCUS))
            winctrl_set_focus(ctrl, dp, HIWORD(wParam) == CBN_SETFOCUS);

        if (msg == WM_COMMAND && !ctrl->editbox.has_list &&
            HIWORD(wParam) == EN_CHANGE)
            ctrl->handler(ctrl, dp, dp->data, EVENT_VALCHANGE);
        if (msg == WM_COMMAND &&
            ctrl->editbox.has_list) {
            if (HIWORD(wParam) == CBN_SELCHANGE) {
                int index, len;
                char *text;

                index = SendMessage(kitty_cfg_item(dp->hwnd, c->base_id+1),
                                           CB_GETCURSEL, 0, 0);
                len = SendMessage(kitty_cfg_item(dp->hwnd, c->base_id+1),
                                         CB_GETLBTEXTLEN, index, 0);
                text = snewn(len+1, char);
                SendMessage(kitty_cfg_item(dp->hwnd, c->base_id+1), CB_GETLBTEXT,
                                   index, (LPARAM)text);
                SetWindowText(kitty_cfg_item(dp->hwnd, c->base_id+1), text);
                sfree(text);
                ctrl->handler(ctrl, dp, dp->data, EVENT_VALCHANGE);
            } else if (HIWORD(wParam) == CBN_EDITCHANGE) {
                ctrl->handler(ctrl, dp, dp->data, EVENT_VALCHANGE);
            } else if (HIWORD(wParam) == CBN_DROPDOWN) {
                if (ctrl->editbox.dropdown)
                    ctrl->editbox.dropdown(ctrl, dp);
            } else if (HIWORD(wParam) == CBN_KILLFOCUS) {
                ctrl->handler(ctrl, dp, dp->data, EVENT_REFRESH);
            }

        }
        break;
      case CTRL_RADIO:
        if (msg == WM_COMMAND &&
            (HIWORD(wParam) == BN_SETFOCUS || HIWORD(wParam) == BN_KILLFOCUS))
            winctrl_set_focus(ctrl, dp, HIWORD(wParam) == BN_SETFOCUS);
        /*
         * We sometimes get spurious BN_CLICKED messages for the
         * radio button that is just about to _lose_ selection, if
         * we're switching using the arrow keys. Therefore we
         * double-check that the button in wParam is actually
         * checked before generating an event.
         */
        if (msg == WM_COMMAND &&
            (HIWORD(wParam) == BN_CLICKED ||
             HIWORD(wParam) == BN_DOUBLECLICKED) &&
            (SendMessage(kitty_cfg_item(dp->hwnd, LOWORD(wParam)),
                         BM_GETCHECK, 0, 0) == BST_CHECKED)) {
            ctrl->handler(ctrl, dp, dp->data, EVENT_VALCHANGE);
        }
        break;
      case CTRL_CHECKBOX:
        if (msg == WM_COMMAND &&
            (HIWORD(wParam) == BN_SETFOCUS || HIWORD(wParam) == BN_KILLFOCUS))
            winctrl_set_focus(ctrl, dp, HIWORD(wParam) == BN_SETFOCUS);
        if (msg == WM_COMMAND &&
            (HIWORD(wParam) == BN_CLICKED ||
             HIWORD(wParam) == BN_DOUBLECLICKED)) {
            ctrl->handler(ctrl, dp, dp->data, EVENT_VALCHANGE);
        }
        break;
      case CTRL_BUTTON:
        if (msg == WM_COMMAND &&
            (HIWORD(wParam) == BN_SETFOCUS || HIWORD(wParam) == BN_KILLFOCUS))
            winctrl_set_focus(ctrl, dp, HIWORD(wParam) == BN_SETFOCUS);
        if (msg == WM_COMMAND &&
            (HIWORD(wParam) == BN_CLICKED ||
             HIWORD(wParam) == BN_DOUBLECLICKED)) {
            ctrl->handler(ctrl, dp, dp->data, EVENT_ACTION);
        }
        break;
      case CTRL_LISTBOX:
        if (msg == WM_COMMAND && ctrl->listbox.height != 0 &&
            (HIWORD(wParam)==LBN_SETFOCUS || HIWORD(wParam)==LBN_KILLFOCUS))
            winctrl_set_focus(ctrl, dp, HIWORD(wParam) == LBN_SETFOCUS);
        if (msg == WM_COMMAND && ctrl->listbox.height == 0 &&
            (HIWORD(wParam)==CBN_SETFOCUS || HIWORD(wParam)==CBN_KILLFOCUS))
            winctrl_set_focus(ctrl, dp, HIWORD(wParam) == CBN_SETFOCUS);
        if (msg == WM_COMMAND && id >= 2 &&
            (HIWORD(wParam) == BN_SETFOCUS || HIWORD(wParam) == BN_KILLFOCUS))
            winctrl_set_focus(ctrl, dp, HIWORD(wParam) == BN_SETFOCUS);
        if (ctrl->listbox.draglist) {
            int pret;
            pret = handle_prefslist(c->data, NULL, 0, (msg != WM_COMMAND),
                                    dp->hwnd, wParam, lParam);
            if (pret & 2)
                ctrl->handler(ctrl, dp, dp->data, EVENT_VALCHANGE);
            ret = pret & 1;
        } else {
            if (msg == WM_COMMAND && HIWORD(wParam) == LBN_DBLCLK) {
                SetCapture(dp->hwnd);
                ctrl->handler(ctrl, dp, dp->data, EVENT_ACTION);
            } else if (msg == WM_COMMAND && HIWORD(wParam) == LBN_SELCHANGE) {
                ctrl->handler(ctrl, dp, dp->data, EVENT_SELCHANGE);
            }
        }
        break;
      case CTRL_FILESELECT:
        if (msg == WM_COMMAND && id == 1 &&
            (HIWORD(wParam) == EN_SETFOCUS || HIWORD(wParam) == EN_KILLFOCUS))
            winctrl_set_focus(ctrl, dp, HIWORD(wParam) == EN_SETFOCUS);
        if (msg == WM_COMMAND && id == 2 &&
            (HIWORD(wParam) == BN_SETFOCUS || HIWORD(wParam) == BN_KILLFOCUS))
            winctrl_set_focus(ctrl, dp, HIWORD(wParam) == BN_SETFOCUS);
        if (msg == WM_COMMAND && id == 1 && HIWORD(wParam) == EN_CHANGE)
            ctrl->handler(ctrl, dp, dp->data, EVENT_VALCHANGE);
        if (id == 2 &&
            (msg == WM_COMMAND &&
             (HIWORD(wParam) == BN_CLICKED ||
              HIWORD(wParam) == BN_DOUBLECLICKED))) {
            Filename *fn_prev = NULL;
            if (!ctrl->fileselect.just_button) {
                wchar_t *text = GetDlgItemTextW_alloc(
                    kitty_cfg_owner(dp->hwnd, c->base_id+1), c->base_id+1);
                if (*text)
                    fn_prev = filename_from_wstr(text);
                sfree(text);
            }

            Filename *fn;
            if (ctrl->fileselect.filter == FILTER_FOLDERS) {
                /* KiTTY: a folder row - the shell's folder picker, opened on
                 * the folder the box names, instead of a file dialog. */
                char *prev = fn_prev ? dupstr(filename_to_str(fn_prev)) : NULL;
                char *dir = kitty_dir_picker ?
                    kitty_dir_picker(dp->hwnd, prev, ctrl->fileselect.title) : NULL;
                fn = (dir && dir[0]) ? filename_from_str(dir) : NULL;
                sfree(dir);
                sfree(prev);
            } else
                fn = request_file(
                    dp->hwnd, ctrl->fileselect.title, fn_prev,
                    ctrl->fileselect.for_writing, NULL, false,
                    ctrl->fileselect.filter);
            if (fn_prev)
                filename_free(fn_prev);

            if (fn) {
                if (!ctrl->fileselect.just_button) {
                    SetWindowTextW(kitty_cfg_item(dp->hwnd, c->base_id + 1),
                                    filename_to_wstr(fn));
                    ctrl->handler(ctrl, dp, dp->data, EVENT_VALCHANGE);
                } else {
                    assert(!c->data);
                    c->data = fn;
                    ctrl->handler(ctrl, dp, dp->data, EVENT_ACTION);
                    c->data = NULL;
                }
                filename_free(fn);
            }
        }
        break;
      case CTRL_FONTSELECT:
        if (msg == WM_COMMAND && id == 2 &&
            (HIWORD(wParam) == BN_SETFOCUS || HIWORD(wParam) == BN_KILLFOCUS))
            winctrl_set_focus(ctrl, dp, HIWORD(wParam) == BN_SETFOCUS);
        if (id == 2 &&
            (msg == WM_COMMAND &&
             (HIWORD(wParam) == BN_CLICKED ||
              HIWORD(wParam) == BN_DOUBLECLICKED))) {
            CHOOSEFONT cf;
            LOGFONT lf;
            HDC hdc;
            FontSpec *fs = (FontSpec *)c->data;

            hdc = GetDC(0);
            lf.lfHeight = -MulDiv(fs->height,
                                  GetDeviceCaps(hdc, LOGPIXELSY), 72);
            ReleaseDC(0, hdc);
            lf.lfWidth = lf.lfEscapement = lf.lfOrientation = 0;
            lf.lfItalic = lf.lfUnderline = lf.lfStrikeOut = 0;
            lf.lfWeight = (fs->isbold ? FW_BOLD : 0);
            lf.lfCharSet = fs->charset;
            lf.lfOutPrecision = OUT_DEFAULT_PRECIS;
            lf.lfClipPrecision = CLIP_DEFAULT_PRECIS;
            lf.lfQuality = DEFAULT_QUALITY;
            lf.lfPitchAndFamily = FIXED_PITCH | FF_DONTCARE;
            strncpy(lf.lfFaceName, fs->name,
                    sizeof(lf.lfFaceName) - 1);
            lf.lfFaceName[sizeof(lf.lfFaceName) - 1] = '\0';

            cf.lStructSize = sizeof(cf);
            cf.hwndOwner = dp->hwnd;
            cf.lpLogFont = &lf;
            cf.Flags = (dp->fixed_pitch_fonts ? CF_FIXEDPITCHONLY : 0) |
                CF_FORCEFONTEXIST | CF_INITTOLOGFONTSTRUCT | CF_SCREENFONTS;

            if (kitty_choose(&cf, NULL)) {
                fs = fontspec_new(lf.lfFaceName, (lf.lfWeight == FW_BOLD),
                                  cf.iPointSize / 10, lf.lfCharSet);
                dlg_fontsel_set(ctrl, dp, fs);
                fontspec_free(fs);

                ctrl->handler(ctrl, dp, dp->data, EVENT_VALCHANGE);
            }
        }
        break;
    }

    /*
     * If the above event handler has asked for a colour selector,
     * now is the time to generate one.
     */
    if (dp->coloursel_wanted) {
        static CHOOSECOLOR cc;
        static DWORD custom[16] = { 0 };    /* zero initialisers */
        cc.lStructSize = sizeof(cc);
        cc.hwndOwner = dp->hwnd;
        cc.hInstance = (HWND) hinst;
        cc.lpCustColors = custom;
        cc.rgbResult = RGB(dp->coloursel_result.r,
                           dp->coloursel_result.g,
                           dp->coloursel_result.b);
        cc.Flags = CC_FULLOPEN | CC_RGBINIT;
        if (kitty_choose(NULL, &cc)) {
            dp->coloursel_result.r =
                (unsigned char) (cc.rgbResult & 0xFF);
            dp->coloursel_result.g =
                (unsigned char) (cc.rgbResult >> 8) & 0xFF;
            dp->coloursel_result.b =
                (unsigned char) (cc.rgbResult >> 16) & 0xFF;
            dp->coloursel_result.ok = true;
        } else
            dp->coloursel_result.ok = false;
        ctrl->handler(ctrl, dp, dp->data, EVENT_CALLBACK);
    }

    return ret;
}

/*
 * This function can be called to produce context help on a
 * control. Returns true if it has actually launched some help.
 */
bool winctrl_context_help(struct dlgparam *dp, HWND hwnd, int id)
{
    int i;
    struct winctrl *c;

    /*
     * Look up the control ID in our data.
     */
    c = NULL;
    for (i = 0; i < dp->nctrltrees; i++) {
        c = winctrl_findbyid(dp->controltrees[i], id);
        if (c)
            break;
    }
    if (!c)
        return false;                  /* we have nothing to do */

    /*
     * This is the Windows front end, so we're allowed to assume
     * `helpctx' is a context string.
     */
    if (!c->ctrl || !c->ctrl->helpctx)
        return false;            /* no help available for this ctrl */

    launch_help(hwnd, c->ctrl->helpctx);
    return true;
}

/*
 * Now the various functions that the platform-independent
 * mechanism can call to access the dialog box entries.
 */

static struct winctrl *dlg_findbyctrl(struct dlgparam *dp, dlgcontrol *ctrl)
{
    int i;

    for (i = 0; i < dp->nctrltrees; i++) {
        struct winctrl *c = winctrl_findbyctrl(dp->controltrees[i], ctrl);
        if (c)
            return c;
    }
    return NULL;
}

HWND kitty_dlg_ctrl_hwnd(dlgparam *dp, dlgcontrol *ctrl)
{
    struct winctrl *c = ctrl && dp ? dlg_findbyctrl(dp, ctrl) : NULL;
    if (!c)
        return NULL;
    /* the first id that has a window - a list with no label reserves an id
     * for the label it never made */
    for (int k = 0; k < c->num_ids; k++) {
        HWND h = kitty_cfg_item(dp->hwnd, c->base_id + k);   /* panel host or the dialog itself */
        if (h)
            return h;
    }
    return NULL;
}

bool dlg_is_visible(dlgcontrol *ctrl, dlgparam *dp)
{
    /*
     * In this implementation of the dialog box, we physically
     * uncreate controls that aren't in a visible panel of the config
     * box. So we can tell if a control is visible just by checking if
     * it _exists_.
     */
    return dlg_findbyctrl(dp, ctrl) != NULL;
}

void dlg_radiobutton_set(dlgcontrol *ctrl, dlgparam *dp, int whichbutton)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    assert(c && c->ctrl->type == CTRL_RADIO);
    /* Not CheckRadioButton: it addresses a RANGE of ids on ONE window, and
     * these controls are children of the panel host now. Same effect, one
     * button at a time through the lookup. */
    for (int i = 0; i < c->ctrl->radio.nbuttons; i++) {
        HWND b = kitty_cfg_item(dp->hwnd, c->base_id + 1 + i);
        if (b)
            SendMessage(b, BM_SETCHECK,
                        (i == whichbutton) ? BST_CHECKED : BST_UNCHECKED, 0);
    }
}

int dlg_radiobutton_get(dlgcontrol *ctrl, dlgparam *dp)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    int i;
    assert(c && c->ctrl->type == CTRL_RADIO);
    for (i = 0; i < c->ctrl->radio.nbuttons; i++)
        if ((SendMessage(kitty_cfg_item(dp->hwnd, c->base_id + 1 + i), BM_GETCHECK, 0, 0) == BST_CHECKED))
            return i;
    unreachable("no radio button was checked");
}

void dlg_checkbox_set(dlgcontrol *ctrl, dlgparam *dp, bool checked)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    assert(c && c->ctrl->type == CTRL_CHECKBOX);
    SendMessage(kitty_cfg_item(dp->hwnd, c->base_id), BM_SETCHECK, (WPARAM)(checked), 0);
}

/* KiTTY: toggle the masking of a password editbox at runtime (for a
 * "show password" checkbox). visible=true clears the password char so the
 * text is shown; false restores the bullet mask. */
void dlg_editbox_set_masked(dlgcontrol *ctrl, dlgparam *dp, bool visible)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    if (!c || c->ctrl->type != CTRL_EDITBOX)
        return;
    HWND ed = kitty_cfg_item(dp->hwnd, c->base_id + 1);
    if (!ed)
        return;
    /* 0x2022 (bullet) is the default Windows password char; 0 = show text. */
    SendMessage(ed, EM_SETPASSWORDCHAR, visible ? 0 : 0x2022, 0);
    InvalidateRect(ed, NULL, TRUE);
}

bool dlg_checkbox_get(dlgcontrol *ctrl, dlgparam *dp)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    assert(c && c->ctrl->type == CTRL_CHECKBOX);
    return 0 != (SendMessage(kitty_cfg_item(dp->hwnd, c->base_id), BM_GETCHECK, 0, 0) == BST_CHECKED);
}

void dlg_editbox_set(dlgcontrol *ctrl, dlgparam *dp, char const *text)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    assert(c && c->ctrl->type == CTRL_EDITBOX);
    SetWindowText(kitty_cfg_item(dp->hwnd, c->base_id+1), text);
}

/*
 * Through kitty_cfg_item, not SetDlgItemTextW: that names a control on the
 * window it is handed, and a panel's controls belong to the panel HOST. Setting
 * text on the dialog therefore reached nothing and failed silently - which is
 * how a stored auto-login password came back to an empty field even though it
 * had been decrypted correctly into Conf.
 */
void dlg_editbox_set_utf8(dlgcontrol *ctrl, dlgparam *dp, char const *text)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    assert(c && c->ctrl->type == CTRL_EDITBOX);
    wchar_t *wtext = dup_mb_to_wc(CP_UTF8, text);
    SetWindowTextW(kitty_cfg_item(dp->hwnd, c->base_id+1), wtext);
    sfree(wtext);
}

char *dlg_editbox_get(dlgcontrol *ctrl, dlgparam *dp)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    assert(c && c->ctrl->type == CTRL_EDITBOX);
    return GetDlgItemText_alloc(kitty_cfg_owner(dp->hwnd, c->base_id+1),
                                c->base_id+1);
}

char *dlg_editbox_get_utf8(dlgcontrol *ctrl, dlgparam *dp)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    assert(c && c->ctrl->type == CTRL_EDITBOX);
    wchar_t *wtext = GetDlgItemTextW_alloc(
        kitty_cfg_owner(dp->hwnd, c->base_id+1), c->base_id+1);
    char *text = dup_wc_to_mb(CP_UTF8, wtext, "");
    sfree(wtext);
    return text;
}

void dlg_editbox_select_range(dlgcontrol *ctrl, dlgparam *dp,
                              size_t start, size_t len)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    assert(c && c->ctrl->type == CTRL_EDITBOX);
    SendMessage(kitty_cfg_item(dp->hwnd, c->base_id+1), EM_SETSEL, start, start+len);
}

/* KiTTY: the caret to the end of the text and the field scrolled to show it.
 * EM_SETSEL alone leaves a single-line edit without the focus scrolled where
 * it was; EM_SCROLLCARET brings the caret into view. */
void dlg_editbox_show_end(dlgcontrol *ctrl, dlgparam *dp)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    HWND h;
    LRESULT len;
    assert(c && c->ctrl->type == CTRL_EDITBOX);
    h = kitty_cfg_item(dp->hwnd, c->base_id+1);
    len = SendMessage(h, WM_GETTEXTLENGTH, 0, 0);
    SendMessage(h, EM_SETSEL, (WPARAM)len, (LPARAM)len);
    SendMessage(h, EM_SCROLLCARET, 0, 0);
}

/* KiTTY: see dialog.h. Hiding acts at once. Showing acts only when the
 * control's panel is the one on screen (a full refresh reaches the hidden
 * panels too). Otherwise the panel shows it when it comes up. */
bool (*kitty_cfg_on_screen_hook)(struct winctrl *c) = NULL;

bool kitty_dlg_on_screen(dlgcontrol *ctrl, dlgparam *dp)
{
    struct winctrl *c = ctrl && dp ? dlg_findbyctrl(dp, ctrl) : NULL;
    if (!c)
        return false;
    return !kitty_cfg_on_screen_hook || kitty_cfg_on_screen_hook(c);
}

static void kitty_button_type(HWND h, LONG_PTR type)
{
    LONG_PTR st = GetWindowLongPtr(h, GWL_STYLE);
    SendMessage(h, BM_SETSTYLE, (WPARAM)((st & ~(LONG_PTR)BS_TYPEMASK) | type),
                TRUE);
}

void kitty_dlg_set_default_button(dlgparam *dp, dlgcontrol *def,
                                  dlgcontrol *other)
{
    HWND hd = kitty_dlg_ctrl_hwnd(dp, def);
    HWND ho = kitty_dlg_ctrl_hwnd(dp, other);
    /* the flags too: a rebuilt button row reads them */
    if (def)
        def->button.isdefault = true;
    if (other)
        other->button.isdefault = false;
    if (ho)
        kitty_button_type(ho, BS_PUSHBUTTON);
    if (hd) {
        /* Q67655: the dialog must know the default button too */
        SendMessage(dp->hwnd, DM_SETDEFID, (WPARAM)GetDlgCtrlID(hd), 0);
        kitty_button_type(hd, BS_DEFPUSHBUTTON);
    }
}

void dlg_ctrl_show(dlgcontrol *ctrl, dlgparam *dp, bool shown)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    if (!c)
        return;
    c->hidden = !shown;
    if (shown && kitty_cfg_on_screen_hook && !kitty_cfg_on_screen_hook(c))
        return;
    for (int k = 0; k < c->num_ids; k++) {
        HWND h = kitty_cfg_item(dp->hwnd, c->base_id + k);
        bool vis;
        if (!h)
            continue;
        /* the window's own style bit: IsWindowVisible() also reads the
         * parents, which are not visible yet while the box is being built */
        vis = (GetWindowLongPtr(h, GWL_STYLE) & WS_VISIBLE) != 0;
        /* an overlay's combo box: its field as tall as the edit box under
         * it again (kitty_overlay_place) */
        if (shown && ctrl->same_place_as) {
            struct winctrl *pc = dlg_findbyctrl(dp, ctrl->same_place_as);
            HWND a = (pc && k < pc->num_ids) ?
                kitty_cfg_item(dp->hwnd, pc->base_id + k) : NULL;
            RECT ra;
            char cls[32];
            if (a && GetWindowRect(a, &ra) &&
                GetClassNameA(h, cls, sizeof(cls)) &&
                !stricmp(cls, "COMBOBOX"))
                kitty_overlay_fit(h, (int)(ra.bottom - ra.top));
        }
        if (vis != shown)
            ShowWindow(h, shown ? SW_SHOWNA : SW_HIDE);
    }
}

/* The `listbox' functions can also apply to combo boxes. */
void dlg_listbox_clear(dlgcontrol *ctrl, dlgparam *dp)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    int msg;
    assert(c &&
           (c->ctrl->type == CTRL_LISTBOX ||
            (c->ctrl->type == CTRL_EDITBOX &&
             c->ctrl->editbox.has_list)));
    msg = (c->ctrl->type==CTRL_LISTBOX && c->ctrl->listbox.height!=0 ?
           LB_RESETCONTENT : CB_RESETCONTENT);
    SendMessage(kitty_cfg_item(dp->hwnd, c->base_id+1), msg, 0, 0);
}

void dlg_listbox_del(dlgcontrol *ctrl, dlgparam *dp, int index)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    int msg;
    assert(c &&
           (c->ctrl->type == CTRL_LISTBOX ||
            (c->ctrl->type == CTRL_EDITBOX &&
             c->ctrl->editbox.has_list)));
    msg = (c->ctrl->type==CTRL_LISTBOX && c->ctrl->listbox.height!=0 ?
           LB_DELETESTRING : CB_DELETESTRING);
    SendMessage(kitty_cfg_item(dp->hwnd, c->base_id+1), msg, index, 0);
}

/*
 * Let a drop-down's LIST be wider than the box itself.
 *
 * A combo box drops a list exactly as wide as the control unless told
 * otherwise, so an entry longer than the field is simply cut off - and there
 * is nowhere else to read it: the list is not a tooltip and hovering shows
 * nothing. The panels have several of these ("as globally configured
 * (kitty.ini: namedproxy=)" is the one that prompted this), and the fix is one
 * message per item added.
 *
 * Measured with the control's own font, because the box is Segoe UI 9 and the
 * device context's default is not.
 */
static void kitty_combo_fit_dropdown(HWND combo, const char *text)
{
    HDC dc;
    HFONT font, old = NULL;
    SIZE sz;
    int cur, want;

    if (!combo || !text)
        return;
    dc = GetDC(combo);
    if (!dc)
        return;
    font = (HFONT)SendMessage(combo, WM_GETFONT, 0, 0);
    if (font)
        old = (HFONT)SelectObject(dc, font);
    if (GetTextExtentPoint32(dc, text, (int)strlen(text), &sz)) {
        cur = (int)SendMessage(combo, CB_GETDROPPEDWIDTH, 0, 0);
        /* Room for the scroll bar the list may need, and a little air. */
        want = sz.cx + GetSystemMetrics(SM_CXVSCROLL) + 8;
        if (want > cur)
            SendMessage(combo, CB_SETDROPPEDWIDTH, want, 0);
    }
    if (old)
        SelectObject(dc, old);
    ReleaseDC(combo, dc);
}

void dlg_listbox_add(dlgcontrol *ctrl, dlgparam *dp, char const *text)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    int msg;
    assert(c &&
           (c->ctrl->type == CTRL_LISTBOX ||
            (c->ctrl->type == CTRL_EDITBOX &&
             c->ctrl->editbox.has_list)));
    msg = (c->ctrl->type==CTRL_LISTBOX && c->ctrl->listbox.height!=0 ?
           LB_ADDSTRING : CB_ADDSTRING);
    SendMessage(kitty_cfg_item(dp->hwnd, c->base_id+1), msg, 0, (LPARAM)text);
    if (msg == CB_ADDSTRING)
        kitty_combo_fit_dropdown(kitty_cfg_item(dp->hwnd, c->base_id+1), text);
}

/*
 * Each listbox entry may have a numeric id associated with it.
 * Note that some front ends only permit a string to be stored at
 * each position, which means that _if_ you put two identical
 * strings in any listbox then you MUST not assign them different
 * IDs and expect to get meaningful results back.
 */
void dlg_listbox_addwithid(dlgcontrol *ctrl, dlgparam *dp,
                           char const *text, int id)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    int msg, msg2, index;
    assert(c &&
           (c->ctrl->type == CTRL_LISTBOX ||
            (c->ctrl->type == CTRL_EDITBOX &&
             c->ctrl->editbox.has_list)));
    msg = (c->ctrl->type==CTRL_LISTBOX && c->ctrl->listbox.height!=0 ?
           LB_ADDSTRING : CB_ADDSTRING);
    msg2 = (c->ctrl->type==CTRL_LISTBOX && c->ctrl->listbox.height!=0 ?
            LB_SETITEMDATA : CB_SETITEMDATA);
    index = SendMessage(kitty_cfg_item(dp->hwnd, c->base_id+1), msg, 0, (LPARAM)text);
    SendMessage(kitty_cfg_item(dp->hwnd, c->base_id+1), msg2, index, (LPARAM)id);
    if (msg == CB_ADDSTRING)
        kitty_combo_fit_dropdown(kitty_cfg_item(dp->hwnd, c->base_id+1), text);
}

int dlg_listbox_getid(dlgcontrol *ctrl, dlgparam *dp, int index)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    int msg;
    assert(c &&
           (c->ctrl->type == CTRL_LISTBOX ||
            (c->ctrl->type == CTRL_EDITBOX &&
             c->ctrl->editbox.has_list)));
    msg = (c->ctrl->type == CTRL_LISTBOX && c->ctrl->listbox.height != 0 ?
           LB_GETITEMDATA : CB_GETITEMDATA);
    return
        SendMessage(kitty_cfg_item(dp->hwnd, c->base_id+1), msg, index, 0);
}

/* dlg_listbox_index returns <0 if no single element is selected. */
int dlg_listbox_index(dlgcontrol *ctrl, dlgparam *dp)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    int msg, ret;
    assert(c &&
           (c->ctrl->type == CTRL_LISTBOX ||
            (c->ctrl->type == CTRL_EDITBOX &&
             c->ctrl->editbox.has_list)));
    if (c->ctrl->type == CTRL_LISTBOX && c->ctrl->listbox.multisel) {
        assert(c->ctrl->listbox.height != 0); /* not combo box */
        ret = SendMessage(kitty_cfg_item(dp->hwnd, c->base_id+1), LB_GETSELCOUNT, 0, 0);
        if (ret == LB_ERR || ret > 1)
            return -1;
    }
    msg = (c->ctrl->type == CTRL_LISTBOX && c->ctrl->listbox.height != 0 ?
           LB_GETCURSEL : CB_GETCURSEL);
    ret = SendMessage(kitty_cfg_item(dp->hwnd, c->base_id+1), msg, 0, 0);
    if (ret == LB_ERR)
        return -1;
    else
        return ret;
}

bool dlg_listbox_issel(dlgcontrol *ctrl, dlgparam *dp, int index)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    assert(c && c->ctrl->type == CTRL_LISTBOX &&
           c->ctrl->listbox.multisel &&
           c->ctrl->listbox.height != 0);
    return
        SendMessage(kitty_cfg_item(dp->hwnd, c->base_id+1), LB_GETSEL, index, 0);
}

void dlg_listbox_select(dlgcontrol *ctrl, dlgparam *dp, int index)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    int msg;
    assert(c &&
           ((c->ctrl->type == CTRL_LISTBOX && !c->ctrl->listbox.multisel) ||
            (c->ctrl->type == CTRL_EDITBOX && c->ctrl->editbox.has_list)));
    msg = (c->ctrl->type == CTRL_LISTBOX && c->ctrl->listbox.height != 0 ?
           LB_SETCURSEL : CB_SETCURSEL);
    SendMessage(kitty_cfg_item(dp->hwnd, c->base_id+1), msg, index, 0);
}

/*
 * KiTTY: put replacement text into a CTRL_TEXT after it was built.
 *
 * A wrapped text control is a STATIC with SS_LEFTNOWORDWRAP: it never wraps
 * by itself, the line breaks are the newlines staticwrap put into the build
 * text. A plain SetWindowText with the new text therefore showed ONE line
 * clipped at the right edge, however tall the control was (measured on the
 * shortcut editor's user-command note: "...that command keeps its me").
 * So the new text is wrapped the same way, at the width the static has now
 * and in its own font, into at most the lines its height holds; a control
 * expected to carry a longer text than it was built with reserves those
 * lines at build time (text.lines). The unwrapped kind is a single-line
 * borderless edit box and takes the text as it is.
 */
static void kitty_text_settext(struct winctrl *c, HWND h, const char *text,
                               bool escape)
{
    char *wrapped = NULL, *escaped;
    int width, height, max_lines = 1;

    if (!h)
        return;
    if (c->ctrl->text.wrap && !strchr(text, '\n')) {
        RECT r;
        HDC hdc;
        TEXTMETRIC tm;
        HFONT font, old;

        GetClientRect(h, &r);
        width = r.right - r.left;
        height = r.bottom - r.top;
        hdc = GetDC(h);
        font = (HFONT)SendMessage(h, WM_GETFONT, 0, 0);
        old = SelectObject(hdc, font);
        if (GetTextMetrics(hdc, &tm) && tm.tmHeight > 0)
            max_lines = (height + tm.tmHeight / 2) / tm.tmHeight;
        SelectObject(hdc, old);
        ReleaseDC(h, hdc);
        if (max_lines < 1)
            max_lines = 1;
        if (width > 0)
            wrapped = staticwrap_px(h, width, text, max_lines, NULL);
    }
    escaped = escape ? shortcut_escape(wrapped ? wrapped : text, NO_SHORTCUT)
                     : NULL;
    SetWindowText(h, escaped ? escaped : wrapped ? wrapped : text);
    sfree(escaped);
    sfree(wrapped);
}

void dlg_text_set(dlgcontrol *ctrl, dlgparam *dp, char const *text)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    assert(c && c->ctrl->type == CTRL_TEXT);
    kitty_text_settext(c, kitty_cfg_item(dp->hwnd, c->base_id), text, false);
}

/*
 * KiTTY: select the whole of an editable combo box's text, so the next
 * keystroke replaces it.
 *
 * Used for the folder selector's synthetic "<new folder...>" row: landing on
 * it must leave the field ready to type a new name over. Emptying the field
 * instead is not an option - the text can only be kept empty by also dropping
 * the list selection (CB_SETCURSEL -1), because while an item stays selected
 * the combo re-syncs its edit field from that item and restores the label
 * (measured: the handler saw an empty field, the user saw the label). And a
 * combo with no selection cannot be navigated with the arrow keys at all,
 * which strands keyboard users in "new folder" mode with no way back.
 */
void kitty_dlg_combobox_select_all(dlgcontrol *ctrl, dlgparam *dp)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    assert(c && c->ctrl->type == CTRL_EDITBOX && c->ctrl->editbox.has_list);
    SendMessage(kitty_cfg_item(dp->hwnd, c->base_id+1), CB_SETEDITSEL, 0,
                       MAKELPARAM(0, -1));
}

void dlg_image_redraw(dlgcontrol *ctrl, dlgparam *dp)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    HWND h;
    if (!c || c->ctrl->type != CTRL_TEXT || !c->ctrl->text.image)
        return;                         /* its panel not built yet */
    h = kitty_cfg_item(dp->hwnd, c->base_id);
    if (h)
        InvalidateRect(h, NULL, TRUE);
}

void dlg_label_change(dlgcontrol *ctrl, dlgparam *dp, char const *text)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    char *escaped = NULL;
    int id = -1;

    assert(c);
    switch (c->ctrl->type) {
      case CTRL_EDITBOX:
        escaped = shortcut_escape(text, c->ctrl->editbox.shortcut);
        id = c->base_id;
        break;
      case CTRL_RADIO:
        escaped = shortcut_escape(text, c->ctrl->radio.shortcut);
        id = c->base_id;
        break;
      case CTRL_CHECKBOX:
        escaped = shortcut_escape(text, ctrl->checkbox.shortcut);
        id = c->base_id;
        break;
      case CTRL_BUTTON:
        escaped = shortcut_escape(text, ctrl->button.shortcut);
        id = c->base_id;
        break;
      case CTRL_LISTBOX:
        escaped = shortcut_escape(text, ctrl->listbox.shortcut);
        id = c->base_id;
        break;
      case CTRL_FILESELECT:
        escaped = shortcut_escape(text, ctrl->fileselect.shortcut);
        if (ctrl->fileselect.just_button)
            id = c->base_id + 2;       /* the button */
        else
            id = c->base_id;           /* the label */
        break;
      case CTRL_FONTSELECT:
        escaped = shortcut_escape(text, ctrl->fontselect.shortcut);
        id = c->base_id;
        break;
      case CTRL_TEXT:
        /* KiTTY: a text control is a single static (or, when it does not wrap,
         * one borderless read-only editbox). So a line of explanatory text
         * can state something that MOVES instead of being fixed when the
         * panel was built and then quietly lying about the current state.
         * Reaching here used to assert.
         *
         * The control's HEIGHT was fixed at layout time from the original
         * text: kitty_text_settext wraps the new text into that height, and
         * a control that will carry a longer text than it was built with
         * says so with text.lines. */
        kitty_text_settext(c, kitty_cfg_item(dp->hwnd, c->base_id), text,
                           true);
        return;
      default:
        unreachable("bad control type in label_change");
    }
    if (escaped) {
        SetWindowText(kitty_cfg_item(dp->hwnd, id), escaped);
        sfree(escaped);
    }
}

void dlg_filesel_set(dlgcontrol *ctrl, dlgparam *dp, Filename *fn)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    assert(c);
    assert(c->ctrl->type == CTRL_FILESELECT);
    assert(!c->ctrl->fileselect.just_button);
    SetWindowTextW(kitty_cfg_item(dp->hwnd, c->base_id+1), fn->wpath);
}

Filename *dlg_filesel_get(dlgcontrol *ctrl, dlgparam *dp)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    assert(c);
    assert(c->ctrl->type == CTRL_FILESELECT);
    if (!c->ctrl->fileselect.just_button) {
        wchar_t *tmp = GetDlgItemTextW_alloc(
            kitty_cfg_owner(dp->hwnd, c->base_id+1), c->base_id+1);
        Filename *ret = filename_from_wstr(tmp);
        sfree(tmp);
        return ret;
    } else {
        return filename_copy(c->data);
    }
}

void dlg_fontsel_set(dlgcontrol *ctrl, dlgparam *dp, FontSpec *fs)
{
    char *buf, *boldstr;
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    assert(c && c->ctrl->type == CTRL_FONTSELECT);

    fontspec_free((FontSpec *)c->data);
    c->data = fontspec_copy(fs);

    boldstr = (fs->isbold ? "bold, " : "");
    if (fs->height == 0)
        buf = dupprintf("Font: %s, %sdefault height", fs->name, boldstr);
    else
        buf = dupprintf("Font: %s, %s%d-%s", fs->name, boldstr,
                        (fs->height < 0 ? -fs->height : fs->height),
                        (fs->height < 0 ? "pixel" : "point"));
    SetWindowText(kitty_cfg_item(dp->hwnd, c->base_id+1), buf);
    sfree(buf);

    dlg_auto_set_fixed_pitch_flag(dp);
}

FontSpec *dlg_fontsel_get(dlgcontrol *ctrl, dlgparam *dp)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    assert(c && c->ctrl->type == CTRL_FONTSELECT);
    return fontspec_copy((FontSpec *)c->data);
}

/*
 * KiTTY: defer painting for ONE CONTROL, and refuse to do it to a window
 * that owns itself.
 *
 * WM_SETREDRAW(FALSE) strips WS_VISIBLE from the window it is sent to. On a
 * child control that is harmless - the parent still hit-tests the area and
 * the control is not a mouse target in its own right. On a TOP-LEVEL window
 * it is a trap: the window keeps its pixels but leaves hit-testing, so every
 * click during the update falls THROUGH to whatever is behind, which then
 * takes the foreground. That was hknet/KiTTY#38, and it cost a day to find,
 * so the mistake is made unavailable rather than only documented: this
 * refuses a window with no parent instead of quietly disabling the box.
 */
static void kitty_defer_child_paint(HWND child, bool defer)
{
    if (!child || !IsWindow(child))
        return;
    if (!(GetWindowLongPtr(child, GWL_STYLE) & WS_CHILD)) {
        assert(false && "WM_SETREDRAW on a top-level window strips WS_VISIBLE "
               "and stops it taking clicks - defer painting on the children");
        return;
    }
    SendMessage(child, WM_SETREDRAW, defer ? false : true, 0);
}

/*
 * Bracketing a large set of updates in these two functions will
 * cause the front end (if possible) to delay updating the screen
 * until it's all complete, thus avoiding flicker.
 */
void dlg_update_start(dlgcontrol *ctrl, dlgparam *dp)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    if (c && c->ctrl->type == CTRL_LISTBOX) {
        kitty_defer_child_paint(kitty_cfg_item(dp->hwnd, c->base_id+1), true);
    }
}

void dlg_update_done(dlgcontrol *ctrl, dlgparam *dp)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    if (c && c->ctrl->type == CTRL_LISTBOX) {
        HWND hw = kitty_cfg_item(dp->hwnd, c->base_id+1);
        kitty_defer_child_paint(hw, false);
        InvalidateRect(hw, NULL, true);
    }
}

static HWND dlg_control_focus_hwnd(dlgcontrol *ctrl, dlgparam *dp)
{
    struct winctrl *c = dlg_findbyctrl(dp, ctrl);
    int id;
    if (!c)
        return NULL;
    switch (ctrl->type) {
      case CTRL_EDITBOX: id = c->base_id + 1; break;
      case CTRL_RADIO:
        for (id = c->base_id + ctrl->radio.nbuttons; id > 1; id--)
            if ((SendMessage(kitty_cfg_item(dp->hwnd, id), BM_GETCHECK, 0, 0) == BST_CHECKED))
                break;
        /*
         * In the theoretically-unlikely case that no button was
         * selected, id should come out of this as 1, which is a
         * reasonable enough choice.
         */
        break;
      case CTRL_CHECKBOX: id = c->base_id; break;
      case CTRL_BUTTON: id = c->base_id; break;
      case CTRL_LISTBOX: id = c->base_id + 1; break;
      case CTRL_FILESELECT: id = c->base_id + 1; break;
      case CTRL_FONTSELECT: id = c->base_id + 2; break;
      default: id = c->base_id; break;
    }
    return kitty_cfg_item(dp->hwnd, id);
}

void dlg_set_focus(dlgcontrol *ctrl, dlgparam *dp)
{
    HWND ctl = dlg_control_focus_hwnd(ctrl, dp);
    if (ctl)
        SetFocus(ctl);
}

void dlg_set_focus_later(dlgcontrol *ctrl, dlgparam *dp)
{
    HWND ctl = dlg_control_focus_hwnd(ctrl, dp);
    if (!ctl)
        return;
    if (ctrl->type == CTRL_EDITBOX)
        SendMessage(ctl, EM_SETSEL, 0, (LPARAM)-1);
    PostMessage(dp->hwnd, WM_NEXTDLGCTL, (WPARAM)ctl, TRUE);
}

static LRESULT CALLBACK editbox_updown_wndproc(HWND hwnd, UINT msg,
                                               WPARAM wParam, LPARAM lParam)
{
    WNDPROC oldproc = (WNDPROC)GetProp(hwnd, "PuTTYOldEditProc");
    HWND target = (HWND)GetProp(hwnd, "PuTTYUpDownTarget");

    if (msg == WM_KEYDOWN && target &&
        (wParam == VK_UP || wParam == VK_DOWN)) {
        SetFocus(target);
        SendMessage(target, WM_KEYDOWN, wParam, lParam);
        return 0;
    }

    if (oldproc)
        return CallWindowProc(oldproc, hwnd, msg, wParam, lParam);
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

void dlg_editbox_set_updown_target(dlgcontrol *editctrl, dlgcontrol *target,
                                   dlgparam *dp)
{
    HWND edit, targethwnd;

    if (!editctrl || editctrl->type != CTRL_EDITBOX ||
        !target || target->type != CTRL_LISTBOX)
        return;

    edit = dlg_control_focus_hwnd(editctrl, dp);
    targethwnd = dlg_control_focus_hwnd(target, dp);
    if (!edit || !targethwnd)
        return;

    SetProp(edit, "PuTTYUpDownTarget", targethwnd);
    if (!GetProp(edit, "PuTTYOldEditProc")) {
        WNDPROC oldproc = (WNDPROC)SetWindowLongPtr(
            edit, GWLP_WNDPROC, (LONG_PTR)editbox_updown_wndproc);
        SetProp(edit, "PuTTYOldEditProc", oldproc);
    }
}

/*
 * During event processing, you might well want to give an error
 * indication to the user. dlg_beep() is a quick and easy generic
 * error; dlg_error() puts up a message-box or equivalent.
 */
void dlg_beep(dlgparam *dp)
{
    MessageBeep(0);
}

void dlg_error_msg(dlgparam *dp, const char *msg)
{
    MessageBox(dp->hwnd, msg,
               dp->errtitle ? dp->errtitle : NULL,
               MB_OK | MB_ICONERROR);
}

/*
 * KiTTY: see dialog.h.
 *
 * NOT guarded by MOD_PERSO, and that is deliberate - same reason as the note in
 * dialog.c. This file compiles into the shared guiterminal library, which is
 * built WITHOUT MOD_PERSO, so anything behind that define here is dead code that
 * still compiles cleanly. An always-present function costs a few bytes in the
 * other suite binaries and cannot silently do nothing.
 *
 * MB_DEFBUTTON2 so a reflex Return does NOT confirm: this is asked precisely
 * when we suspect the user is not looking.
 *
 * WARNING: A MessageBox here is DELIBERATE - do not "fix" it on DPI grounds. Windows
 * draws it in the system dialog font and scales it for the process's DPI
 * awareness, so it is correct on a scaled display. KiTTY's own dialogs exist for
 * text that must GROW TO FIT, or coloured text; a short yes/no needs neither.
 */
bool kitty_dlg_confirm(dlgparam *dp, const char *title, const char *msg)
{
    return MessageBox(dp->hwnd, msg, title,
                      MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
}

/*
 * This function signals to the front end that the dialog's
 * processing is completed, and passes an integer value (typically
 * a success status).
 */
void dlg_end(dlgparam *dp, int value)
{
    dp->ended = true;
    dp->endresult = value;
}

void dlg_refresh(dlgcontrol *ctrl, dlgparam *dp)
{
    int i, j;
    struct winctrl *c;

    if (!ctrl) {
        /*
         * Send EVENT_REFRESH to absolutely everything.
         */
        for (j = 0; j < dp->nctrltrees; j++) {
            for (i = 0;
                 (c = winctrl_findbyindex(dp->controltrees[j], i)) != NULL;
                 i++) {
                if (c->ctrl && c->ctrl->handler != NULL)
                    c->ctrl->handler(c->ctrl, dp,
                                     dp->data, EVENT_REFRESH);
            }
        }
    } else {
        /*
         * Send EVENT_REFRESH to a specific control.
         */
        if (ctrl->handler != NULL)
            ctrl->handler(ctrl, dp, dp->data, EVENT_REFRESH);
    }
}

void dlg_coloursel_start(dlgcontrol *ctrl, dlgparam *dp, int r, int g, int b)
{
    dp->coloursel_wanted = true;
    dp->coloursel_result.r = r;
    dp->coloursel_result.g = g;
    dp->coloursel_result.b = b;
}

bool dlg_coloursel_results(dlgcontrol *ctrl, dlgparam *dp,
                           int *r, int *g, int *b)
{
    if (dp->coloursel_result.ok) {
        *r = dp->coloursel_result.r;
        *g = dp->coloursel_result.g;
        *b = dp->coloursel_result.b;
        return true;
    } else
        return false;
}

void dlg_auto_set_fixed_pitch_flag(dlgparam *dp)
{
    Conf *conf = (Conf *)dp->data;
    FontSpec *fs;
    int quality;
    HFONT hfont;
    HDC hdc;
    TEXTMETRIC tm;
    bool is_var;

    /*
     * Attempt to load the current font, and see if it's
     * variable-pitch. If so, start off the fixed-pitch flag for the
     * dialog box as false.
     *
     * We assume here that any client of the dlg_* mechanism which is
     * using font selectors at all is also using a normal 'Conf *'
     * as dp->data.
     */

    quality = conf_get_int(conf, CONF_font_quality);
    fs = conf_get_fontspec(conf, CONF_font);

    hfont = CreateFont(0, 0, 0, 0, FW_DONTCARE, false, false, false,
                       DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS, FONT_QUALITY(quality),
                       FIXED_PITCH | FF_DONTCARE, fs->name);
    hdc = GetDC(NULL);
    if (hdc && SelectObject(hdc, hfont) && GetTextMetrics(hdc, &tm)) {
        /* Note that the TMPF_FIXED_PITCH bit is defined upside down :-( */
        is_var = (tm.tmPitchAndFamily & TMPF_FIXED_PITCH);
    } else {
        is_var = false;                /* assume it's basically normal */
    }
    if (hdc)
        ReleaseDC(NULL, hdc);
    if (hfont)
        DeleteObject(hfont);

    if (is_var)
        dp->fixed_pitch_fonts = false;
}

bool dlg_get_fixed_pitch_flag(dlgparam *dp)
{
    return dp->fixed_pitch_fonts;
}

void dlg_set_fixed_pitch_flag(dlgparam *dp, bool flag)
{
    dp->fixed_pitch_fonts = flag;
}

void dp_init(struct dlgparam *dp)
{
    dp->nctrltrees = 0;
    dp->data = NULL;
    dp->ended = false;
    dp->focused = dp->lastfocused = NULL;
    memset(dp->shortcuts, 0, sizeof(dp->shortcuts));
    dp->hwnd = NULL;
    dp->wintitle = dp->errtitle = NULL;
    dp->fixed_pitch_fonts = true;
}

void dp_add_tree(struct dlgparam *dp, struct winctrls *wc)
{
    assert(dp->nctrltrees < lenof(dp->controltrees));
    dp->controltrees[dp->nctrltrees++] = wc;
}

void dp_cleanup(struct dlgparam *dp)
{
    sfree(dp->wintitle);
    sfree(dp->errtitle);
}
