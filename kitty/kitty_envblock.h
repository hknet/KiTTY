/*
 * kitty_envblock.h - the environment block of a Local (ConPTY) session's
 * program: kitty.exe's own environment with the session's variables
 * (Connection > Login > Environment, plus COLORTERM / TERM_PROGRAM, see
 * kitty_termenv.h) set or removed, each set name added to WSLENV.
 *
 * Pure: no Conf, no Windows call. windows/conpty.c builds the lists.
 */
#ifndef KITTY_ENVBLOCK_H
#define KITTY_ENVBLOCK_H

#include <stddef.h>
#include <wchar.h>

/*
 * inherited: a block as GetEnvironmentStringsW returns it ("A=1\0B=2\0\0"),
 * NULL = empty. set_names / set_values: nset variables to set (a value
 * replaces an inherited one, names compared case-insensitively).
 * del_names: ndel variables to remove. A name that is empty or holds '='
 * is skipped in both lists.
 *
 * WSLENV: every set name not yet in it is appended as "NAME/u" (entries
 * already there kept, none twice). Its base: the session's own WSLENV
 * when set_names holds one, else the inherited one (none when del_names
 * holds WSLENV). Never appended: WSLENV itself, removed names.
 *
 * Returns a new block, sorted by name (case-insensitive, ordinal), each
 * entry "NAME=value", ending in a double NUL - for CreateProcessW with
 * CREATE_UNICODE_ENVIRONMENT. *len_out: its length in wchar_t, the final
 * NUL included. Free with kitty_envblock_free. NULL when nset and ndel
 * are both 0 (the program inherits kitty.exe's environment unchanged) or
 * when memory runs out.
 */
wchar_t *kitty_envblock_new(const wchar_t *inherited,
                            const wchar_t *const *set_names,
                            const wchar_t *const *set_values, size_t nset,
                            const wchar_t *const *del_names, size_t ndel,
                            size_t *len_out);
void kitty_envblock_free(wchar_t *block);

#endif
