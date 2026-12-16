/*
 * Link-time stubs for the stock PuTTY GUI variant (putty).
 *
 * That target compiles KiTTY's shared, modified windows/dialog.c (via the
 * guiterminal library) but does NOT link the KiTTY config/proxy sources
 * (kitty/kitty.c, kitty/kitty_proxy.c) that define these accessors. Without
 * these stubs it fails to link. The values chosen make the KiTTY config-box
 * height override and the named-proxy Proxy-choice row inert, so it renders
 * the stock config box.
 *
 * The real implementations, driving the actual KiTTY behaviour, live in
 * kitty/kitty.c (GetConfigBoxHeight / GetConfigBoxWindowHeight) and
 * kitty/kitty_proxy.c (kitty_proxy_choice_shown) and are linked into the
 * kitty / kitty_portable targets instead of this file.
 */

#include <stdbool.h>   /* kitty_config_select_root_folder returns bool */
#include <winsock2.h>   /* before windows.h: putty.h pulls it in further down */
#include <windows.h>   /* the themed-box stubs fall back to MessageBoxA */
#include "../kitty/kitty_config.h"

int GetConfigBoxHeight(void)       { return 16; } /* == stock-fit rows -> extra_rows 0 */
int GetConfigBoxWindowHeight(void) { return 0; }  /* no explicit window-height override */
int GetConfigBoxWindowWidth(void)  { return 0; }  /* nor an explicit width */

/* The stock box is not resizable, so it is never dragged to a new size and
 * there is nothing to remember. */
void kitty_cfgbox_store_size(int w, int h) { (void)w; (void)h; }
int kitty_cfgbox_size_locked(void) { return 0; }   /* no [ConfigBox] fixedsizewindow */

/* No panel in the stock box places any of its own controls: the saved-session
 * button column is a KiTTY arrangement. */
void kitty_config_panel_placed(const char *path) { (void)path; }
struct dlgcontrol *kitty_config_panel_fill_ctrl(const char *path) { (void)path; return 0; }
bool kitty_config_is_fill_ctrl(struct dlgcontrol *ctrl) { (void)ctrl; return false; }
/* The stock box keeps the letters of its control definitions. */
void kitty_config_accels_apply(struct controlbox *b) { (void)b; }
bool kitty_config_accels_dump(void) { return false; }

/* No named-proxy panel here, so nothing on it can be unsaved. */
bool kitty_proxy_panel_dirty(void) { return false; }
int kitty_proxy_choice_shown(void) { return 0; }  /* no Proxy-choice droplist row */

/* Inline-first security prompts: 1 = keep the confirmation MODAL, i.e. the
 * stock PuTTY message box. The real flags (kitty/kitty_common.c) are driven by
 * the [KiTTY] modal*confirmation settings, which these targets do not read. */
int GetModalNewHostKeyConfirmationFlag(void)     { return 1; }
int GetModalChangedHostKeyConfirmationFlag(void) { return 1; }
int GetModalWeakKeyConfirmationFlag(void)        { return 1; }

struct dlgcontrol;
struct dlgcontrol *kitty_config_session_filter_ctrl(void) { return 0; } /* no Ctrl+F jump */

/* dialog.c asks this for every static in the config box, so that KiTTY can draw
 * the proxy-override caption bold while an override is armed. The stock variants
 * have no proxy override and no such caption, so nothing is ever bold. */
bool kitty_red_caption(const char *text) { return false; }

/* Likewise for the bold-but-uncoloured captions: the stock variants have no
 * workplace proxy mode, so no caption of theirs is ever bold. */
bool kitty_bold_caption(const char *text) { return false; }

/* The config box polls once a second so that switching workplace proxy mode
 * from the tray reaches an open box. No such mode here, so nothing to poll. */
struct dlgparam;
void kitty_cfgbox_workplace_poll(struct dlgparam *dp) { }

/* No launcher here, so no start/exit notice to listen for (0 = none). */
UINT kitty_cfgbox_launcher_msg(void) { return 0; }
void kitty_cfgbox_launcher_changed(struct dlgparam *dp) { (void)dp; }
/* No shared session store to follow either. */
UINT kitty_cfgbox_store_msg(void) { return 0; }
void kitty_config_session_store_reread(void) { }
bool kitty_config_session_quicksave(struct dlgparam *dlg) { (void)dlg; return false; }

/* No settings field here holds its write back, so there is none to flush. */
void kitty_cfgbox_flush_pending(void) { }

/* And nothing ever asks the stock variants to open on a particular panel. */
const char *kitty_cfgbox_wanted_panel(void) { return 0; }

/* Ctrl+G resets the session-folder filter to the root list; the stock variants
 * have no folders, so there is nothing to reset. dialog.c only reaches this
 * after the accessor above returned non-NULL, which the stub never does - it
 * exists purely to satisfy the link. */
struct dlgparam;
bool kitty_config_select_root_folder(struct dlgparam *dp) { (void)dp; return false; }
/* Likewise: no folder rows in the stock variants, so no rename to end. */
void kitty_config_end_folder_rename(struct dlgparam *dp) { (void)dp; }

/* The stock variants remember no Category-tree folds: nothing is ever
 * recorded, no override ever answers, and saving writes nowhere. */
void kitty_cfgtree_set_fold(const char *path, int expanded, int default_expanded)
{ (void)path; (void)expanded; (void)default_expanded; }
int kitty_cfgtree_get_fold(const char *path) { (void)path; return -1; }
void kitty_cfgtree_folds_save(void) { }

/* The stock variants have no [ConfigBox] supdup / rlogin keys: the tree
 * always lists both leaves. */
int GetConfigBoxSupdupFlag(void);
int GetConfigBoxRloginFlag(void);
int GetConfigBoxSupdupFlag(void) { return 1; }
int GetConfigBoxRloginFlag(void) { return 1; }

/* The stock variants carry no KiTTY theme engine and no IDD_CONFIRMBOX
 * template, so the themed boxes window.c now calls degrade to the classic
 * MessageBox with the same words and the same defaults. */
void kitty_info_box(HWND owner, const char *caption, const char *text,
                    const char *warn_red)
{
    (void)warn_red;
    MessageBoxA(owner, text, caption, MB_OK | MB_ICONERROR);
}
int kitty_confirm_box(HWND owner, const char *caption, const char *text,
                      const char *warn_red)
{
    (void)warn_red;
    return MessageBoxA(owner, text, caption,
                       MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) == IDYES;
}
int kitty_confirm_box_yes_front(HWND owner, const char *caption, const char *text,
                                const char *warn_red)
{
    (void)warn_red;
    return MessageBoxA(owner, text, caption,
                       MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON1 |
                       MB_TOPMOST | MB_SETFOREGROUND) == IDYES;
}
int kitty_confirm_box_yes(HWND owner, const char *caption, const char *text,
                          const char *warn_red)
{
    (void)warn_red;
    return MessageBoxA(owner, text, caption,
                       MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON1) == IDYES;
}

/* No modeless box in the stock variants: NULL makes the caller ask with the
 * classic box, as before. */
HWND kitty_confirm_modeless3(HWND owner, const char *caption, const char *text,
                             const char *detail, const char *b_yes,
                             const char *b_third, const char *b_no,
                             void (*done)(int answer, void *ctx), void *ctx);
HWND kitty_confirm_modeless3(HWND owner, const char *caption, const char *text,
                             const char *detail, const char *b_yes,
                             const char *b_third, const char *b_no,
                             void (*done)(int answer, void *ctx), void *ctx)
{
    (void)owner; (void)caption; (void)text; (void)detail; (void)b_yes;
    (void)b_third; (void)b_no; (void)done; (void)ctx;
    return NULL;
}

HWND kitty_confirm_modeless(HWND owner, const char *caption, const char *text,
                            const char *detail, const char *warn_red,
                            void (*done)(int yes, void *ctx), void *ctx);
HWND kitty_confirm_modeless(HWND owner, const char *caption, const char *text,
                            const char *detail, const char *warn_red,
                            void (*done)(int yes, void *ctx), void *ctx)
{
    (void)owner; (void)caption; (void)text; (void)detail; (void)warn_red;
    (void)done; (void)ctx;
    return NULL;
}

/* The host key box on the shared template (windows/dialog.c): none here,
 * so dialog.c shows the classic IDD_HOSTKEY box, as before. */
HWND kitty_confirm_modeless3_help(HWND owner, const char *caption, const char *text,
                                  const char *detail, const char *warn_red,
                                  const char *b_yes, const char *b_third, const char *b_no,
                                  const char *help,
                                  void (*done)(int answer, void *ctx), void *ctx);
HWND kitty_confirm_modeless3_help(HWND owner, const char *caption, const char *text,
                                  const char *detail, const char *warn_red,
                                  const char *b_yes, const char *b_third, const char *b_no,
                                  const char *help,
                                  void (*done)(int answer, void *ctx), void *ctx)
{
    (void)owner; (void)caption; (void)text; (void)detail; (void)warn_red;
    (void)b_yes; (void)b_third; (void)b_no; (void)help; (void)done; (void)ctx;
    return NULL;
}
HWND kitty_confirm_modeless_words_help(HWND owner, const char *caption, const char *text,
                                       const char *detail, const char *warn_red,
                                       const char *b_yes, const char *b_no,
                                       const char *help,
                                       void (*done)(int yes, void *ctx), void *ctx);
HWND kitty_confirm_modeless_words_help(HWND owner, const char *caption, const char *text,
                                       const char *detail, const char *warn_red,
                                       const char *b_yes, const char *b_no,
                                       const char *help,
                                       void (*done)(int yes, void *ctx), void *ctx)
{
    (void)owner; (void)caption; (void)text; (void)detail; (void)warn_red;
    (void)b_yes; (void)b_no; (void)help; (void)done; (void)ctx;
    return NULL;
}

/* The stock variants have no themed boxes at all, so the routed MessageBox
 * calls in shared files (windows/controls.c) stay real MessageBoxes here. */
int kitty_message_box(HWND owner, const char *text, const char *caption,
                      unsigned type)
{
    return MessageBoxA(owner, text, caption, type);
}

/* The template-review gallery (-demo-templates) shows KiTTY's dialog dress;
 * the stock variants have none to review. */
void kitty_demo_templates(void) { }

void kitty_config_panel_shown(const char *path, bool show) { (void)path; (void)show; }
