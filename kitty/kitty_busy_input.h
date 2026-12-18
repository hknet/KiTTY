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
/* controls back, a close during the wait done (posted) */
void kitty_busy_input_end(void);
/* a message of the wait loop: true = handled, not to be dispatched */
bool kitty_busy_input_held(const MSG *m);

#endif
