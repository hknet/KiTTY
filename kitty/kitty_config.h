/*
 * kitty_config.h - the configuration box's entry points (kitty_config.c). The
 * stock targets link windows/kitty_config_stubs.c instead, whose no-op twins
 * are declared here too, so the two stay in step.
 */

#ifndef KITTY_CONFIG_H
#define KITTY_CONFIG_H
#include "putty.h"
/* dialog.h and win-gui-seat.h have no include guard, so they are not
 * included here; the types are named through their struct tags. */
struct dlgcontrol; struct dlgparam; struct controlbox; struct WinGuiSeat;

/* ---- exported from kitty/kitty_config.c ---- */
void conf_radiobutton_bool_handler(struct dlgcontrol *ctrl, struct dlgparam *dlg, void *data, int event);
bool kitty_bold_caption(const char *text);
void kitty_cfgbox_flush_pending(void);
void kitty_cfgbox_open_loaded(void);
/* "Load last used Session": what Load adds to load_settings, for the
 * session read in before the box exists (kitty_config_session.c) */
void kitty_cfgbox_startup_loaded(const char *name, Conf *conf);
/* Ctrl+S: "Save Session" of the configuration window (stub: false) */
bool kitty_config_session_quicksave(struct dlgparam *dlg);
void kitty_cfgbox_open_on_panel(const char *path);
/* The Host Keys leaf opens filtered to `host` with the key `hash`
 * (SHA256:...) selected. Either may be empty. */
void kitty_cfgbox_hk_filter(const char *host, const char *hash);
int kitty_cfgbox_size_locked(void);
void kitty_cfgbox_store_size(int w, int h);
const char *kitty_cfgbox_wanted_panel(void);
void kitty_cfgbox_workplace_poll(struct dlgparam *dlg);
/* A launcher's start/exit notice for Application > Launcher's "Start Launcher
 * Now" (kitty_config_app.c; windows/kitty_config_stubs.c: 0 = none). */
unsigned int kitty_cfgbox_launcher_msg(void);
void kitty_cfgbox_launcher_changed(struct dlgparam *dlg);
/* Another kitty.exe changed the session store: the message (posted to every
 * window, wParam = the sender's process; kitty_config_shared.c, stub 0) and
 * what a configuration window does on it - its lists read again, nothing
 * told on (kitty_config_session.c; stub: nothing). */
unsigned int kitty_cfgbox_store_msg(void);
void kitty_config_session_store_reread(void);
void kitty_cfgtree_folds_save(void);
int kitty_cfgtree_get_fold(const char *path);
void kitty_cfgtree_set_fold(const char *path, int expanded, int default_expanded);
void kitty_config_end_folder_rename(struct dlgparam *dp);
struct dlgcontrol *kitty_config_panel_fill_ctrl(const char *path);
bool kitty_config_is_fill_ctrl(struct dlgcontrol *ctrl);
/* The access keys of the configuration box (kitty_config_accels.c). */
struct controlbox;
void kitty_config_accels_apply(struct controlbox *b);
bool kitty_config_accels_dump(void);
void kitty_config_panel_placed(const char *path);
void kitty_config_panel_shown(const char *path, bool show);
bool kitty_config_select_root_folder(struct dlgparam *dp);
void kitty_config_session_distribute(void);
struct dlgcontrol *kitty_config_session_filter_ctrl(void);
bool kitty_red_caption(const char *text);

/* ---- exported from kitty/kitty_config_shared.c ---- */
/* The renderer a new terminal window paints with ([KiTTY] renderer): true =
 * Direct2D, unless the stored value is "gdi" (in any case) or this Windows
 * is older than 8.1. windows/window.c asks it once per window. */
bool kitty_renderer_is_d2d(void);
/* [KiTTY] d2dgdifont=yes: Direct2D takes the font face GDI selected, read
 * once per Direct2D window (windows/paint-d2d.c). */
bool kitty_d2d_gdi_font(void);
/* [KiTTY] renderer=d2dcomp on a Windows that has Direct2D (8.1+) */
bool kitty_renderer_is_d2dcomp(void);
/* [KiTTY] d2ddisplayrepair: 0 nothing, 1 move, 2 resize, 3 hide and show
 * (kitty_config_shared.c, used by windows/window.c kitty_d2d_display_repair) */
int kitty_d2d_display_repair_mode(void);
/* readonly=yes: a control whose action writes the settings store is greyed
 * (on every EVENT_REFRESH) and its action refused. True: the event stops. */
bool kitty_cfg_ro_control(struct dlgcontrol *ctrl, struct dlgparam *dlg, int event);

/* ---- exported from windows/kitty_config_stubs.c ---- */
int GetConfigBoxHeight(void);
int GetConfigBoxWindowHeight(void);
int GetConfigBoxWindowWidth(void);
int GetModalChangedHostKeyConfirmationFlag(void);
int GetModalNewHostKeyConfirmationFlag(void);
int GetModalWeakKeyConfirmationFlag(void);
int kitty_confirm_box(HWND owner, const char *caption, const char *text, const char *warn_red);
int kitty_confirm_box_yes(HWND owner, const char *caption, const char *text, const char *warn_red);
int kitty_confirm_box_yes_front(HWND owner, const char *caption, const char *text, const char *warn_red);
void kitty_demo_templates(void);
void kitty_info_box(HWND owner, const char *caption, const char *text, const char *warn_red);
int kitty_message_box(HWND owner, const char *text, const char *caption, unsigned type);
int kitty_proxy_choice_shown(void);
bool kitty_proxy_panel_dirty(void);

#endif /* KITTY_CONFIG_H */
