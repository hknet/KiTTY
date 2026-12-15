/*
 * kitty_selfstart.h - a program starting its own file (kitty.exe starting
 * kitty.exe, kageant.exe starting kageant.exe as administrator): is the
 * file at the program's path still the running program file?
 *
 * kitty_selfstart_init(): the identity (volume serial number, file index) of
 * the running program file, read once at the start of WinMain.
 *
 * kitty_selfstart_check(): before a process start. `app` and `cmdline` as
 * CreateProcess takes them (`app` NULL: the program is the first token of
 * `cmdline`). A start of any other program: 1, nothing held. A start of the
 * program's own path:
 *   - the same file as the running program, or another file signed by the
 *     publisher (an upgrade of a signed release): 1, the file held in
 *     `*hold` until kitty_selfstart_release(), so it cannot be renamed,
 *     replaced or written before the start;
 *   - any other file: 0, event 900 (check self-start) written, last error
 *     ERROR_INVALID_IMAGE_HASH for the caller's own failure report.
 * The identity not read at the start (no such file then): 1, as the start-up
 * guards answer "cannot judge".
 *
 * kitty_selfstart_release(): closes the held file, last error kept.
 */
#ifndef KITTY_SELFSTART_H
#define KITTY_SELFSTART_H

#include <windows.h>

void kitty_selfstart_init(void);
int kitty_selfstart_check(const char *app, const char *cmdline, HANDLE *hold);
void kitty_selfstart_release(HANDLE hold);

#endif /* KITTY_SELFSTART_H */
