/*
 * kitty_config_accels.c - the access keys (Alt+letter) of the configuration
 * box. Every control's letter comes from one table,
 * kitty_config_accels.h, applied once the box's controls are set up and
 * before any panel is laid out. The letters in the control definitions
 * are not used.
 *
 * A control is found by panel path, controlset name, label and its number
 * among the controls with that same path, set and label (0 for the first).
 *
 * Per panel, a letter is used once. Never used on a panel: the button
 * row's letters (the table lines with an empty path). A panel with a drag list keeps U and D for its Up and Down
 * buttons. A letter already taken on the panel is dropped, never claimed
 * twice: winctrl_add_shortcuts would stop the program.
 *
 * A control without a table line gets the first free letter of its label:
 * a letter starting a word first, then any letter, in both cases at its
 * first place in the label (the underline goes there). An overlay
 * (same_place_as) takes the letter of the control it overlays.
 *
 * Test builds: KITTY_ACCEL_DUMP=<file> writes every control of every box
 * variant with its table line and its letters, then the program exits.
 * tools/check-config-accels.py checks that file against the table.
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "putty.h"
#include "dialog.h"
#include "kitty_config.h"
#include "kitty_buildlabel.h"
#include "kitty_proxy.h"       /* proxies[]: the dump with and without definitions */
#include "kitty_params.h"      /* [ConfigBox] foldernavigation: the dump in both folder modes */

struct kitty_accel {
    const char *path, *box, *label;
    int nth;
    const char *keys;   /* one letter or '-'. Radio: group '|' buttons */
};

#define A(p, b, l, n, k) { p, b, l, n, k },
static const struct kitty_accel kitty_accels[] = {
#include "kitty_config_accels.h"
    { NULL, NULL, NULL, 0, NULL }
};
#undef A
#define KITTY_NACCELS ((int)lenof(kitty_accels) - 1)

static bool kitty_accel_keyed(const dlgcontrol *c)
{
    return c->type != CTRL_TEXT && c->type != CTRL_COLUMNS &&
        c->type != CTRL_TABDELAY;
}

/* The single letter field of a control, NULL for a radio set. */
static char *kitty_accel_field(dlgcontrol *c)
{
    switch (c->type) {
      case CTRL_EDITBOX: return &c->editbox.shortcut;
      case CTRL_CHECKBOX: return &c->checkbox.shortcut;
      case CTRL_BUTTON: return &c->button.shortcut;
      case CTRL_LISTBOX: return &c->listbox.shortcut;
      case CTRL_FILESELECT: return &c->fileselect.shortcut;
      case CTRL_FONTSELECT: return &c->fontselect.shortcut;
      default: return NULL;
    }
}

static char kitty_accel_lc(char k)
{
    return k == NO_SHORTCUT ? k : (char)tolower((unsigned char)k);
}

/* A control's letters in the table's form: "x" or "-". Radio: "g|bbb". */
static void kitty_accel_keys(dlgcontrol *c, strbuf *sb)
{
    char *f = kitty_accel_field(c);
    if (f) {
        put_byte(sb, *f == NO_SHORTCUT ? '-' : kitty_accel_lc(*f));
        return;
    }
    if (c->type == CTRL_RADIO) {
        put_byte(sb, c->radio.shortcut == NO_SHORTCUT ? '-' :
                 kitty_accel_lc(c->radio.shortcut));
        put_byte(sb, '|');
        for (int i = 0; i < c->radio.nbuttons; i++) {
            char k = c->radio.shortcuts ? c->radio.shortcuts[i] : NO_SHORTCUT;
            put_byte(sb, k == NO_SHORTCUT ? '-' : kitty_accel_lc(k));
        }
    }
}

static void kitty_accel_clear(dlgcontrol *c)
{
    char *f = kitty_accel_field(c);
    if (f)
        *f = NO_SHORTCUT;
    else if (c->type == CTRL_RADIO) {
        c->radio.shortcut = NO_SHORTCUT;
        if (c->radio.shortcuts)
            memset(c->radio.shortcuts, NO_SHORTCUT, c->radio.nbuttons);
    }
}

static char kitty_accel_tokey(char t)
{
    return t == '-' ? NO_SHORTCUT : t;
}

/* Set a control from a table string. A radio set takes the first of the
 * button letters: the box in a session lists fewer buttons for some sets.
 * false: the string does not fit the control. */
static bool kitty_accel_set(dlgcontrol *c, const char *keys)
{
    char *f = kitty_accel_field(c);
    if (f) {
        if (strlen(keys) != 1)
            return false;
        *f = kitty_accel_tokey(keys[0]);
        return true;
    }
    if (c->type != CTRL_RADIO || strlen(keys) < 2 + (size_t)c->radio.nbuttons ||
        keys[1] != '|')
        return false;
    c->radio.shortcut = kitty_accel_tokey(keys[0]);
    if (!c->radio.shortcuts && c->radio.nbuttons > 0) {
        c->radio.shortcuts = snewn(c->radio.nbuttons, char);
        memset(c->radio.shortcuts, NO_SHORTCUT, c->radio.nbuttons);
    }
    for (int i = 0; i < c->radio.nbuttons; i++)
        c->radio.shortcuts[i] = kitty_accel_tokey(keys[2 + i]);
    return true;
}

/* The first free letter of a label, at its first place in the label: a
 * letter starting a word first, then any letter or digit. */
static char kitty_accel_pick(const char *label, const bool *used)
{
    if (!label)
        return NO_SHORTCUT;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; label[i]; i++) {
            unsigned char ch = (unsigned char)tolower((unsigned char)label[i]);
            int first;
            if (ch >= 128 || !isalnum(ch) || used[ch])
                continue;
            if (pass == 0 && i > 0 && isalnum((unsigned char)label[i - 1]))
                continue;
            for (first = 0;
                 tolower((unsigned char)label[first]) != ch; first++);
            if (first == i)
                return (char)ch;
        }
    }
    return NO_SHORTCUT;
}

/* Claim a letter on the panel: false if taken (the caller drops it). */
static bool kitty_accel_claim(bool *used, char *k)
{
    unsigned char u;
    if (*k == NO_SHORTCUT)
        return true;
    u = (unsigned char)tolower((unsigned char)*k);
    if (used[u]) {
        *k = NO_SHORTCUT;
        return false;
    }
    used[u] = true;
    return true;
}

static int kitty_accel_find(const char *path, const char *box,
                            const char *label, int nth)
{
    for (int i = 0; i < KITTY_NACCELS; i++) {
        const struct kitty_accel *a = &kitty_accels[i];
        if (a->nth == nth && !strcmp(a->path, path) &&
            !strcmp(a->box, box ? box : "") &&
            !strcmp(a->label, label ? label : ""))
            return i;
    }
    return -1;
}

/* The number of this control among the earlier ones with the same path,
 * set and label. */
static int kitty_accel_nth(struct controlbox *b, size_t si, size_t ci)
{
    struct controlset *s = b->ctrlsets[si];
    dlgcontrol *c = s->ctrls[ci];
    int n = 0;
    for (size_t j = 0; j < ci; j++) {
        dlgcontrol *d = s->ctrls[j];
        if (kitty_accel_keyed(d) &&
            !strcmp(d->label ? d->label : "", c->label ? c->label : ""))
            n++;
    }
    for (size_t i = 0; i < si; i++) {
        struct controlset *t = b->ctrlsets[i];
        if (strcmp(t->pathname, s->pathname) ||
            strcmp(t->boxname ? t->boxname : "", s->boxname ? s->boxname : ""))
            continue;
        for (size_t j = 0; j < t->ncontrols; j++) {
            dlgcontrol *d = t->ctrls[j];
            if (kitty_accel_keyed(d) &&
                !strcmp(d->label ? d->label : "", c->label ? c->label : ""))
                n++;
        }
    }
    return n;
}

/*
 * The pass. idx (test builds, may be NULL): per keyed control in box order,
 * the table line it took, -1 none, -2 a line that does not fit.
 */
static void kitty_accel_apply(struct controlbox *b, int *idx)
{
    bool reserved[256];
    int n = 0;

    /* 1: every control from its table line */
    for (size_t si = 0; si < b->nctrlsets; si++) {
        struct controlset *s = b->ctrlsets[si];
        for (size_t ci = 0; ci < s->ncontrols; ci++) {
            dlgcontrol *c = s->ctrls[ci];
            int t;
            if (!kitty_accel_keyed(c))
                continue;
            kitty_accel_clear(c);
            t = kitty_accel_find(s->pathname, s->boxname, c->label,
                                 kitty_accel_nth(b, si, ci));
            if (t >= 0 && !kitty_accel_set(c, kitty_accels[t].keys)) {
                kitty_accel_clear(c);
                t = -2;
            }
            if (idx)
                idx[n] = t;
            n++;
        }
    }

    /* 2: the letters no panel uses: the button row's letters */
    memset(reserved, 0, sizeof(reserved));
    for (size_t si = 0; si < b->nctrlsets; si++) {
        struct controlset *s = b->ctrlsets[si];
        if (s->pathname[0])
            continue;
        for (size_t ci = 0; ci < s->ncontrols; ci++) {
            char *f = kitty_accel_field(s->ctrls[ci]);
            if (f && *f != NO_SHORTCUT)
                reserved[(unsigned char)tolower((unsigned char)*f)] = true;
        }
    }

    /* 3: per panel - claim the table letters in order, then give the
     * controls without a line the first free letter */
    for (size_t si = 0; si < b->nctrlsets; si++) {
        const char *path = b->ctrlsets[si]->pathname;
        bool used[256];
        bool seen = false;
        if (!path[0])
            continue;
        for (size_t sj = 0; sj < si && !seen; sj++)
            seen = !strcmp(b->ctrlsets[sj]->pathname, path);
        if (seen)
            continue;                  /* this panel is done */
        memcpy(used, reserved, sizeof(used));
        for (int round = 0; round < 3; round++) {
            int k = 0;
            for (size_t sk = 0; sk < b->nctrlsets; sk++) {
                struct controlset *s = b->ctrlsets[sk];
                for (size_t ci = 0; ci < s->ncontrols; ci++) {
                    dlgcontrol *c = s->ctrls[ci];
                    bool mine = !strcmp(s->pathname, path);
                    int t;
                    char *f;
                    if (!kitty_accel_keyed(c))
                        continue;
                    t = idx ? idx[k] : 0;
                    k++;
                    if (!mine)
                        continue;
                    f = kitty_accel_field(c);
                    if (round == 0) {
                        /* a drag list keeps U and D for its buttons */
                        if (c->type == CTRL_LISTBOX && c->listbox.draglist)
                            used['u'] = used['d'] = true;
                        continue;
                    }
                    if (c->same_place_as) {
                        /* an overlay: the letter of the control it
                         * overlays, claimed by that control */
                        char *pf = kitty_accel_field(c->same_place_as);
                        if (round == 2 && f && pf && *f == NO_SHORTCUT)
                            *f = *pf;
                        continue;
                    }
                    if (round == 1) {
                        if (f)
                            kitty_accel_claim(used, f);
                        else if (c->type == CTRL_RADIO) {
                            kitty_accel_claim(used, &c->radio.shortcut);
                            for (int r = 0; c->radio.shortcuts &&
                                     r < c->radio.nbuttons; r++)
                                kitty_accel_claim(used, &c->radio.shortcuts[r]);
                        }
                        continue;
                    }
                    /* round 2: no table line - the first free letter */
                    if (idx ? t >= 0 :
                        kitty_accel_find(s->pathname, s->boxname, c->label,
                                         kitty_accel_nth(b, sk, ci)) >= 0)
                        continue;
                    if (f) {
                        *f = kitty_accel_pick(c->label, used);
                        kitty_accel_claim(used, f);
                    } else if (c->type == CTRL_RADIO && c->radio.nbuttons) {
                        if (!c->radio.shortcuts) {
                            c->radio.shortcuts = snewn(c->radio.nbuttons, char);
                            memset(c->radio.shortcuts, NO_SHORTCUT,
                                   c->radio.nbuttons);
                        }
                        for (int r = 0; r < c->radio.nbuttons; r++) {
                            c->radio.shortcuts[r] =
                                kitty_accel_pick(c->radio.buttons[r], used);
                            kitty_accel_claim(used, &c->radio.shortcuts[r]);
                        }
                    }
                }
            }
        }
    }
}

void kitty_config_accels_apply(struct controlbox *b)
{
    kitty_accel_apply(b, NULL);
}

#ifdef KITTY_TEST_BUILD_LABEL
/* A label as the body of a C string: the table's form. */
static void kitty_accel_put(FILE *fp, const char *t)
{
    for (; t && *t; t++) {
        if (*t == '\\' || *t == '"')
            fputc('\\', fp), fputc(*t, fp);
        else if (*t == '\n')
            fputs("\\n", fp);
        else if (*t == '\t')
            fputs("\\t", fp);
        else
            fputc(*t, fp);
    }
}

static const char *const kitty_accel_typename[] = {
    "text", "edit", "radio", "check", "button", "list", "columns", "file",
    "font", "tabdelay"
};

extern void (*kitty_cfg_box_closing_hook)(void);   /* windows/dialog.c */

/* One box variant: every keyed control with its letters before and after
 * the pass. */
static void kitty_accel_dump_box(FILE *fp, const char *variant,
                                 bool midsession, int protocol)
{
    struct controlbox *b = ctrl_new_box();
    HWND dummy = NULL;
    size_t total = 0;
    int *idx, n = 0;
    char **src;

    setup_config_box(b, midsession, protocol, 0);
    /* with the Help button: the list must not depend on kitty.chm */
    win_setup_config_box(b, &dummy, true, midsession, protocol);
    for (size_t si = 0; si < b->nctrlsets; si++)
        for (size_t ci = 0; ci < b->ctrlsets[si]->ncontrols; ci++)
            if (kitty_accel_keyed(b->ctrlsets[si]->ctrls[ci]))
                total++;
    idx = snewn(total + 1, int);
    src = snewn(total + 1, char *);
    for (size_t si = 0; si < b->nctrlsets; si++)
        for (size_t ci = 0; ci < b->ctrlsets[si]->ncontrols; ci++) {
            dlgcontrol *c = b->ctrlsets[si]->ctrls[ci];
            strbuf *sb;
            if (!kitty_accel_keyed(c))
                continue;
            sb = strbuf_new();
            kitty_accel_keys(c, sb);
            src[n++] = strbuf_to_str(sb);
        }
    kitty_accel_apply(b, idx);
    n = 0;
    for (size_t si = 0; si < b->nctrlsets; si++) {
        struct controlset *s = b->ctrlsets[si];
        for (size_t ci = 0; ci < s->ncontrols; ci++) {
            dlgcontrol *c = s->ctrls[ci];
            strbuf *sb;
            if (!kitty_accel_keyed(c))
                continue;
            fprintf(fp, "%s\t%s\t%s\t%d\t%s%s\t%d\t", variant, s->pathname,
                    s->boxname ? s->boxname : "", kitty_accel_nth(b, si, ci),
                    kitty_accel_typename[c->type],
                    c->type == CTRL_LISTBOX && c->listbox.draglist ? "+drag" : "",
                    c->same_place_as ? 1 : 0);
            kitty_accel_put(fp, c->label);
            fprintf(fp, "\t%d\t%s\t", idx[n],
                    idx[n] >= 0 ? kitty_accels[idx[n]].keys : "");
            fputs(src[n], fp);
            fputc('\t', fp);
            sb = strbuf_new();
            kitty_accel_keys(c, sb);
            fputs(sb->s, fp);
            strbuf_free(sb);
            fputc('\t', fp);
            if (c->type == CTRL_RADIO)
                for (int r = 0; r < c->radio.nbuttons; r++) {
                    if (r)
                        fputs(" | ", fp);
                    kitty_accel_put(fp, c->radio.buttons[r]);
                }
            fputc('\n', fp);
            sfree(src[n]);
            n++;
        }
    }
    sfree(src);
    sfree(idx);
    /* The panels' closing hooks first, as for a box on screen (pds_free in
     * windows/dialog.c). Without them the Host Keys panel's state pointer
     * stayed on the freed box: a second main box released data through it
     * and crashed two runs in three. */
    if (kitty_cfg_box_closing_hook)
        kitty_cfg_box_closing_hook();
    kitty_cfg_box_closing_hook = NULL;
    ctrl_free_box(b);
}

bool kitty_config_accels_dump(void)
{
    const char *path = getenv("KITTY_ACCEL_DUMP");
    FILE *fp;

    if (!path || !*path || !(fp = fopen(path, "w")))
        return false;
    fprintf(fp, "#table\t%d\n", KITTY_NACCELS);
    {
        /* Each box without and with named proxy definitions, the store of
         * this machine aside: some controls exist only with definitions
         * (Connection/Proxy's loader, the Session panel's proxy override).
         * The same for [ConfigBox] foldernavigation: off builds the folder
         * combo, on builds folder rows. The check sees every set on every
         * machine. */
        char *kept = proxies[2].name;
        int keptnav = GetFolderNavigationFlag();
        static char fake[] = "accel-dump";
        static const char *const names[4][6] = {
            { "main", "mid-ssh", "mid-telnet", "mid-rlogin", "mid-raw", "mid-serial" },
            { "main+px", "mid-ssh+px", "mid-telnet+px", "mid-rlogin+px", "mid-raw+px", "mid-serial+px" },
            { "main+fn", "mid-ssh+fn", "mid-telnet+fn", "mid-rlogin+fn", "mid-raw+fn", "mid-serial+fn" },
            { "main+px+fn", "mid-ssh+px+fn", "mid-telnet+px+fn", "mid-rlogin+px+fn", "mid-raw+px+fn", "mid-serial+px+fn" },
        };
        int pass;
        for (pass = 0; pass < 4; pass++) {
            proxies[2].name = (pass & 1) ? (kept ? kept : fake) : NULL;
            SetFolderNavigationFlag((pass & 2) ? 1 : 0);
            kitty_accel_dump_box(fp, names[pass][0], false, 0);
            kitty_accel_dump_box(fp, names[pass][1], true, PROT_SSH);
            kitty_accel_dump_box(fp, names[pass][2], true, PROT_TELNET);
            kitty_accel_dump_box(fp, names[pass][3], true, PROT_RLOGIN);
            kitty_accel_dump_box(fp, names[pass][4], true, PROT_RAW);
            kitty_accel_dump_box(fp, names[pass][5], true, PROT_SERIAL);
        }
        proxies[2].name = kept;
        SetFolderNavigationFlag(keptnav);
    }
    fclose(fp);
    return true;
}
#else
bool kitty_config_accels_dump(void)
{
    return false;
}
#endif
