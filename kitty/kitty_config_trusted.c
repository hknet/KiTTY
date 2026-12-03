/*
 * kitty_config_trusted.c - Application > Security > Trusted Agents: the
 * program that serves the SSH agent now, with "Trust this agent...", and the
 * trusted agents list (kitty_trustedagents.h) with "Remove...".
 *
 * The list lives where only an administrator writes (the machine key, the
 * policy keys). Both buttons start kitty.exe elevated (-trustagent <path>,
 * -untrustagent <entry>): the elevated copy reads the program itself and
 * shows what it is about to store, No as the default, so a process that
 * starts kitty.exe elevated with a path of its own choosing gains nothing
 * from the UAC prompt alone.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "putty.h"
#include "dialog.h"
#include <windows.h>
#include "kitty_config_int.h"
#include "kitty_text.h"            /* KT_TA_* */
#include "kitty_oldwin.h"          /* kitty_module_path_dup, kitty_process_image_path_dup */
#include "kitty_authenticode.h"    /* agent_serving_find, KITTY_AGENT_TRANSPORT_* */
#include "kitty_renameguard.h"     /* KG_SIG_* */
#include "kitty_trustedagents.h"
#include "kitty_globalsettings.h"  /* kitty_settings_trusted_each, KS_SOURCE_* */
#include "kitty_winerr.h"          /* kitty_win_reason */

/* -trustagent's exit codes (putty.c) */
#define TA_EXIT_DONE      0
#define TA_EXIT_DECLINED  2
#define TA_EXIT_UNTRUSTABLE 3

struct ta_row {
    char *entry;
    int src;
};

struct ta_data {
    dlgcontrol *detail, *trust, *listbox, *remove, *result;
    char *agent_path;           /* the program serving now, trustable */
    struct ta_row *rows;
    int nrows;
    size_t rowsize;
};

/* the panel's list for the fill hook (kitty_config.c): the one of the
 * box built last */
static dlgcontrol *ta_listbox;

dlgcontrol *kitty_ta_fill_ctrl(void)
{
    return ta_listbox;
}

static void ta_free_rows(struct ta_data *t)
{
    int i;
    for (i = 0; i < t->nrows; i++)
        sfree(t->rows[i].entry);
    sfree(t->rows);
    t->rows = NULL;
    t->nrows = t->rowsize = 0;
}

static int ta_collect(const char *entry, int src, void *vctx)
{
    struct ta_data *t = (struct ta_data *)vctx;
    sgrowarray(t->rows, t->rowsize, t->nrows);
    t->rows[t->nrows].entry = dupstr(entry);
    t->rows[t->nrows].src = src;
    t->nrows++;
    return 0;
}

static const char *ta_source_text(int src)
{
    return src == KS_SOURCE_MACHINE_POLICY ? KT_TA_BY_MPOL :
           src == KS_SOURCE_USER_POLICY ? KT_TA_BY_UPOL : KT_TA_BY_MACHINE;
}

/* One list row: roles, signer, issuer, program, set by. */
static char *ta_row_text(const struct ta_row *r)
{
    struct kitty_trust_fields f;
    char *buf = dupstr(r->entry), *prog, *row;
    if (!kitty_trust_entry_split(buf, &f)) {
        sfree(buf);
        return dupprintf("?\t\t\t%s\t%s", r->entry, ta_source_text(r->src));
    }
    if (!*f.kind)
        prog = dupstr(KT_TA_PROG_ANY);
    else if (!stricmp(f.kind, "sha256"))
        prog = dupprintf(KT_TA_PROG_SHA_FMT, f.name);
    else if (!stricmp(f.kind, "file"))
        prog = dupprintf(KT_TA_PROG_FILE_FMT, f.name);
    else
        prog = dupstr(f.name);
    row = dupprintf("%s\t%s\t%s\t%s\t%s", f.roles, f.signer, f.issuer, prog,
                    ta_source_text(r->src));
    sfree(prog);
    sfree(buf);
    return row;
}

static void ta_fill(struct ta_data *t, dlgparam *dlg)
{
    int i;
    ta_free_rows(t);
    kitty_settings_trusted_each(ta_collect, t);
    dlg_update_start(t->listbox, dlg);
    dlg_listbox_clear(t->listbox, dlg);
    dlg_listbox_addwithid(t->listbox, dlg, KT_TA_COL_HEAD, -1);
    for (i = 0; i < t->nrows; i++) {
        char *row = ta_row_text(&t->rows[i]);
        dlg_listbox_addwithid(t->listbox, dlg, row, i);
        sfree(row);
    }
    dlg_update_done(t->listbox, dlg);
}

static const char *ta_transport_text(int transport)
{
    return transport == KITTY_AGENT_TRANSPORT_WMCOPYDATA ? KT_AGENT_OVER_WINDOW :
           transport == KITTY_AGENT_TRANSPORT_PIPE_WINDOWOWNER ?
           KT_AGENT_OVER_PIPE_WINDOWOWNER : KT_AGENT_OVER_PIPE;
}

/* The agent serving now, in the detail box; the Trust button follows. */
static void ta_show_agent(struct ta_data *t, dlgparam *dlg)
{
    strbuf *sb = strbuf_new();
    int transport = KITTY_AGENT_TRANSPORT_PIPE;
    unsigned long pid = agent_serving_find(&transport);
    HANDLE h = NULL;
    char *path = NULL;
    int trustable = 0;
    sfree(t->agent_path);
    t->agent_path = NULL;
    if (pid) {
        h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, (DWORD)pid);
        if (!h)
            h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE,
                            (DWORD)pid);
        if (h)
            path = kitty_process_image_path_dup(h);
    }
    if (!pid) {
        put_fmt(sb, "%s", KT_TA_NONE);
    } else if (!path) {
        DWORD err = GetLastError();
        put_fmt(sb, KT_TA_STATE_UNINSPECTED_FMT, pid, kitty_win_reason(err));
    } else {
        struct kitty_program_id id;
        char *entry = NULL;
        int src = 0;
        put_fmt(sb, KT_TA_DETAIL_PROGRAM, path);
        put_fmt(sb, "\r\n" KT_TA_DETAIL_TRANSPORT, ta_transport_text(transport));
        if (!kitty_program_identify(path, 1, &id)) {
            put_fmt(sb, "\r\n" KT_TA_STATE_UNINSPECTED_FMT, pid,
                    kitty_win_reason(GetLastError()));
        } else {
            if (id.reading == KG_SIG_OTHER || id.reading == KG_SIG_OURS) {
                put_fmt(sb, "\r\n" KT_TA_DETAIL_SIGNER, id.signer);
                put_fmt(sb, "\r\n" KT_TA_DETAIL_ISSUER, id.issuer);
                if (id.original[0])
                    put_fmt(sb, "\r\n" KT_TA_DETAIL_ORIGINAL, id.original);
                else
                    put_fmt(sb, "\r\n%s", KT_TA_DETAIL_NOORIGINAL);
            } else if (id.reading == KG_SIG_MODIFIED) {
                put_fmt(sb, "\r\n%s", KT_TA_DETAIL_MODIFIED);
            } else if (id.reading == KG_SIG_UNSIGNED) {
                put_fmt(sb, "\r\n" KT_TA_DETAIL_UNSIGNED, id.sha256);
            } else {
                put_fmt(sb, "\r\n" KT_TA_DETAIL_CANNOT, id.sha256);
            }
            if (id.reading == KG_SIG_OURS) {
                put_fmt(sb, "\r\n%s", KT_TA_STATE_OURS);
            } else if (kitty_trust_match(&id, path, KITTY_TRUST_ROLE_AGENT,
                                         &entry, &src)) {
                put_fmt(sb, "\r\n" KT_TA_STATE_TRUSTED_FMT, ta_source_text(src));
                sfree(entry);
            } else {
                put_fmt(sb, "\r\n%s", KT_TA_STATE_NOT);
                trustable = id.reading != KG_SIG_MODIFIED;
            }
        }
    }
    if (h)
        CloseHandle(h);
    if (trustable)
        t->agent_path = path;
    else
        sfree(path);
    dlg_editbox_set(t->detail, dlg, sb->s);
    strbuf_free(sb);
    kitty_dlg_enable(t->trust, dlg, trustable);
}

static void ta_shield(dlgcontrol *c, dlgparam *dlg)
{
    HWND bh = kitty_dlg_ctrl_hwnd(dlg, c);
    if (bh)
        SendMessage(bh, 0x160C /* BCM_SETSHIELD */, 0, TRUE);
}

/* kitty.exe elevated with `args`; the result line from its exit code */
static void ta_elevated(struct ta_data *t, dlgparam *dlg, const char *args,
                        const char *done)
{
    SHELLEXECUTEINFOA sei;
    char *exe = kitty_module_path_dup(NULL);
    const char *msg = NULL;
    char *owned = NULL;
    if (!exe)
        return;
    memset(&sei, 0, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.hwnd = dlg->hwnd;
    sei.lpVerb = "runas";
    sei.lpFile = exe;
    sei.lpParameters = args;
    sei.nShow = SW_SHOWNORMAL;
    if (ShellExecuteExA(&sei)) {
        DWORD code = 1;
        if (sei.hProcess) {
            /* the elevated copy shows its confirmation: no time limit */
            WaitForSingleObject(sei.hProcess, INFINITE);
            if (!GetExitCodeProcess(sei.hProcess, &code))
                code = 1;
            CloseHandle(sei.hProcess);
        }
        msg = code == TA_EXIT_DONE ? done :
              code == TA_EXIT_DECLINED ? KT_TA_DECLINED :
              code == TA_EXIT_UNTRUSTABLE ? KT_TA_NOT_TRUSTABLE :
              (owned = dupprintf(KT_SEC_HARD_FAILED_FMT,
                                 kitty_win_reason(ERROR_ACCESS_DENIED)));
    } else if (GetLastError() == ERROR_CANCELLED) {
        msg = KT_SEC_HARD_CANCELLED;
    } else {
        msg = owned = dupprintf(KT_SEC_HARD_FAILED_FMT,
                                kitty_win_reason(GetLastError()));
    }
    dlg_text_set(t->result, dlg, msg);
    sfree(owned);
    sfree(exe);
}

/* the one selected list row, -1 for none or the header */
static int ta_selected(struct ta_data *t, dlgparam *dlg)
{
    int i, n = 0, id = -1;
    for (i = 1; i <= t->nrows; i++)
        if (dlg_listbox_issel(t->listbox, dlg, i)) {
            id = dlg_listbox_getid(t->listbox, dlg, i);
            n++;
        }
    return n == 1 ? id : -1;
}

static void kitty_ta_handler(dlgcontrol *ctrl, dlgparam *dlg, void *data,
                             int event)
{
    struct ta_data *t = (struct ta_data *)ctrl->context.p;
    int which = ctrl->context2.i;   /* 0 detail, 1 refresh, 2 trust, 3 list, 4 remove */
    (void)data;
    if (!t)
        return;
    switch (which) {
      case 0:
        if (event == EVENT_REFRESH)
            ta_show_agent(t, dlg);
        break;
      case 1:
        if (event == EVENT_ACTION) {
            ta_show_agent(t, dlg);
            ta_fill(t, dlg);
            dlg_text_set(t->result, dlg, " ");
        }
        break;
      case 2:
        if (event == EVENT_REFRESH) {
            ta_shield(ctrl, dlg);
        } else if (event == EVENT_ACTION && t->agent_path) {
            char *args = dupprintf("-trustagent \"%s\"", t->agent_path);
            ta_elevated(t, dlg, args, KT_TA_ADDED);
            sfree(args);
            ta_fill(t, dlg);
            ta_show_agent(t, dlg);
        }
        break;
      case 3:
        if (event == EVENT_REFRESH)
            ta_fill(t, dlg);
        break;
      case 4:
        if (event == EVENT_REFRESH) {
            ta_shield(ctrl, dlg);
        } else if (event == EVENT_ACTION) {
            int i = ta_selected(t, dlg);
            if (i < 0 || i >= t->nrows) {
                dlg_text_set(t->result, dlg, KT_TA_SELECT);
            } else if (t->rows[i].src != KS_SOURCE_MACHINE_KEY) {
                dlg_text_set(t->result, dlg, KT_TA_POLICY_ENTRY);
            } else {
                char *args = dupprintf("-untrustagent \"%s\"", t->rows[i].entry);
                ta_elevated(t, dlg, args, KT_TA_REMOVED);
                sfree(args);
                ta_fill(t, dlg);
                ta_show_agent(t, dlg);
            }
        }
        break;
    }
}

void scb_panel_trusted_agents(struct controlbox *b)
{
    static const char *const path = KCFG_PATH_TRUSTED_AGENTS;
    struct ta_data *t = (struct ta_data *)ctrl_alloc(b, sizeof(*t));
    struct controlset *s;
    dlgcontrol *c;

    memset(t, 0, sizeof(*t));
    ctrl_settitle(b, path, KT_TA_TITLE);
    s = ctrl_getset(b, path, "now", KT_TA_NOW);
    t->detail = ctrl_editbox_multiline(s, NULL, NO_SHORTCUT, 6, true,
                                       HELPCTX(kitty_trusted_agents),
                                       kitty_ta_handler, P(t), P(NULL));
    t->detail->context2 = I(0);
    ctrl_columns(s, 2, 50, 50);
    c = ctrl_pushbutton(s, KT_TA_REFRESH, NO_SHORTCUT,
                        HELPCTX(kitty_trusted_agents), kitty_ta_handler, P(t));
    c->context2 = I(1); c->column = 0;
    c = ctrl_pushbutton(s, KT_TA_TRUST, NO_SHORTCUT,
                        HELPCTX(kitty_trusted_agents), kitty_ta_handler, P(t));
    c->context2 = I(2); c->column = 1;
    t->trust = c;
    ctrl_columns(s, 1, 100);

    s = ctrl_getset(b, path, "list", KT_TA_LIST);
    t->listbox = ctrl_listbox(s, NULL, NO_SHORTCUT, HELPCTX(kitty_trusted_agents),
                              kitty_ta_handler, P(t));
    t->listbox->context2 = I(3);
    ta_listbox = t->listbox;
    t->listbox->listbox.height = 4;
    t->listbox->listbox.multisel = 2;
    t->listbox->listbox.headerrow = true;
    t->listbox->listbox.ncols = 5;
    t->listbox->listbox.percentages = snewn(5, int);
    t->listbox->listbox.percentages[0] = 10;   /* Roles */
    t->listbox->listbox.percentages[1] = 24;   /* Signer */
    t->listbox->listbox.percentages[2] = 26;   /* Issuer */
    t->listbox->listbox.percentages[3] = 24;   /* Program */
    t->listbox->listbox.percentages[4] = 16;   /* Set by */
    ctrl_columns(s, 2, 50, 50);
    c = ctrl_pushbutton(s, KT_TA_REMOVE, NO_SHORTCUT,
                        HELPCTX(kitty_trusted_agents), kitty_ta_handler, P(t));
    c->context2 = I(4); c->column = 1;
    t->remove = c;
    ctrl_columns(s, 1, 100);
    t->result = ctrl_text(s, " ", HELPCTX(kitty_trusted_agents));
    ctrl_text(s, KT_TA_NOTE, HELPCTX(kitty_trusted_agents));
}
