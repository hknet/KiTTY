/*
 * kitty_busy_input.h - the windows of a program during a long job of its
 * window thread (kitty_busy_input.c).
 */
#ifndef KITTY_BUSY_INPUT_H
#define KITTY_BUSY_INPUT_H

#include <winsock2.h>   /* before windows.h */
#include <windows.h>
#include <stdbool.h>

/* the visible windows of this thread: controls greyed */
void kitty_busy_input_begin(void);
/* controls back, a window closed during the wait shown again. The close
 * itself: pending, see below */
void kitty_busy_input_end(void);
/* a pending close of H: true once, the close then the caller's */
bool kitty_busy_input_take_close(HWND h);
/* the pending closes posted (WM_CLOSE): from the program's top-level message
 * loop only, never from a handler or a modal loop */
void kitty_busy_input_post_closes(void);
/* a message of the wait loop: true = handled, not to be dispatched */
bool kitty_busy_input_held(const MSG *m);

#endif
