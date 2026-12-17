#ifndef KITTY_ATOMICFILE_H
#define KITTY_ATOMICFILE_H

#include <stddef.h>

/* Replace the file `path` with `len` bytes of `data`, whole or not at all
 * (kitty_atomicfile.c). 1 written; 0 not, the old file untouched and
 * Windows' reason in GetLastError(). */
int kitty_write_file_whole(const char *path, const void *data, size_t len);

/* A folder a command or a setting writes into, with every missing parent
 * (a path from the command line or kitty.ini may not exist yet). 1 = the
 * folder is there; 0 = not, GetLastError() the reason (a file in its
 * place: ERROR_ALREADY_EXISTS). */
int kitty_make_folder(const char *dir);

#endif
