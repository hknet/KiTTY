/*
 * kitty_gui.h - the KiTTY entry points of the shared Windows GUI files
 * (window.c, dialog.c, controls.c, kitty_pace.c, kitty_pace_frame.c), for
 * the KiTTY modules that call into them. Only meaningful under MOD_PERSO.
 */

#ifndef KITTY_GUI_H
#define KITTY_GUI_H
#include "putty.h"
/* dialog.h and win-gui-seat.h have no include guard, so they are not
 * included here; the types are named through their struct tags. */
struct dlgcontrol; struct dlgparam; struct controlbox; struct WinGuiSeat;

/* ---- exported from windows/controls.c ---- */
HWND kitty_cfg_item(HWND dlg, int id);
void kitty_controls_set_dir_picker(char *(*fn)(HWND, const char *, const char *));
void kitty_dlg_combobox_select_all(struct dlgcontrol *ctrl, struct dlgparam *dp);
extern int kitty_cfg_btn_basew_du;
extern int kitty_cfg_btn_fullw_du;
extern bool kitty_cfg_create_hidden;
extern HWND kitty_cfg_panel_host;

/* ---- exported from windows/dialog.c ---- */
HWND kitty_cfg_ctrl_hwnd(struct dlgcontrol *ctrl);
HWND kitty_cfg_ctrl_list_hwnd(struct dlgcontrol *ctrl);   /* the list box window of a list control */
void kitty_cfg_goto_panel(const char *path);
void kitty_cfg_set_leave_guard(bool (*fn)(void));
void kitty_cfg_show_aux_box(void (*setup)(struct controlbox *, void *), void *ctx, const char *caption, HWND owner, void (*closing)(void));
void kitty_cfgbox_apply_fixed_size(void);
void kitty_cfgbox_apply_size(void);
void kitty_cfgbox_relayout_panel(const char *path);
void kitty_dlg_mark_quickconnect(struct dlgparam *dp, int on);
extern int kitty_category_expand_depth;

/* ---- exported from windows/kitty_msgbox_stub.c ---- */
int kitty_message_box(HWND owner, const char *text, const char *caption, unsigned type);

/* ---- exported from windows/kitty_pace.c ---- */
unsigned long kitty_pace_cooldown_ms(double now, double paint_ms);
int kitty_pace_effective_ms(void);
void kitty_pace_set_hidden(bool hidden);
void kitty_pace_set_setting(const char *value);
bool kitty_pace_signal_allowed(double now);
extern double kitty_present_wait_ms;

/* ---- exported from windows/kitty_pace_frame.c ---- */
void kitty_pace_frame_pump(void);
void kitty_pace_set_frame_signal(HANDLE h);
bool kitty_pace_wait_frame(void (*cb)(void *), void *ctx);
/* frames not held for the display's signal while the window is sized */
void kitty_pace_set_sizing(bool on);

/* ---- exported from windows/window.c ---- */
void ResetWindow(int reinit);
void SendStrToTerminal(const char *str, const int len);
/* one key into a terminal window, with these modifiers, no key press
 * through Windows (the broadcast's \kXX); the break of \c */
#define KITTY_VKEY_CTRL   1
#define KITTY_VKEY_SHIFT  2
#define KITTY_VKEY_ALT    4
#define KITTY_VKEY_ALTGR  8
int kitty_type_vkey(HWND hwnd, int vk, int mods);
void kitty_send_break(HWND hwnd);
void do_eventlog(const char *st);
int kitty_eventlog_ready(void);   /* do_eventlog has a window's log to write to */
int kitty_active_seat_workplace_proxied(void);
int kitty_active_seat_root(void);   /* OSC 3008 root, ContextRootFrame on */
/* OSC 3008: who the host's active context runs as changed (ctx_runs_as) -
 * the frame and the background tint follow (terminal/kitty_osc.c calls
 * it, windows/window.c has it) */
void kitty_ctx3008_user_changed(Terminal *term);
/* OSC 3008: the chain of contexts changed, or the screen swapped - the
 * breadcrumb follows (ContextBreadcrumb on; terminal/kitty_osc.c calls it) */
void kitty_ctx3008_chain_changed(Terminal *term);
void kitty_apply_transparency(struct WinGuiSeat *wgs);
bool kitty_apply_window_pos(struct WinGuiSeat *wgs);   /* true: open maximised */
bool kitty_window_may_layer(HWND hwnd);
void kitty_set_active_seat(struct WinGuiSeat *wgs);
Conf *kitty_seat_conf(Seat *seat);   /* the session behind a terminal window's seat, else NULL */
void resize(int height, int width);
COLORREF return_colours258(void);
extern HWND kitty_hwnd_parent;


/* ---- globals of the shared GUI files that the KiTTY modules read ---- */
extern Conf *conf;   /* window.c: the active seat's configuration */
extern void (*kitty_ctrl_focus_hook)(struct dlgcontrol *ctrl, struct dlgparam *dp);   /* controls.c */
extern void (*kitty_cfg_box_closing_hook)(void);   /* dialog.c */

#endif /* KITTY_GUI_H */
