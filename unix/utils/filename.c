/*
 * Implementation of Filename for Unix, including f_open().
 */

#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <sys/stat.h>

#include "putty.h"

Filename *filename_from_str(const char *str)
{
    Filename *fn = snew(Filename);
    fn->path = dupstr(str);
    return fn;
}

Filename *filename_copy(const Filename *fn)
{
    return filename_from_str(fn->path);
}

const char *filename_to_str(const Filename *fn)
{
    return fn->path;
}

bool filename_equal(const Filename *f1, const Filename *f2)
{
    return !strcmp(f1->path, f2->path);
}

bool filename_is_null(const Filename *fn)
{
    return !fn->path[0];
}

void filename_free(Filename *fn)
{
    sfree(fn->path);
    sfree(fn);
}

void filename_serialise(BinarySink *bs, const Filename *f)
{
    put_asciz(bs, f->path);
}
Filename *filename_deserialise(BinarySource *src)
{
    return filename_from_str(get_asciz(src));
}

char filename_char_sanitise(char c)
{
    if (c == '/')
        return '.';
    return c;
}

FILE *f_open(const Filename *filename, char const *mode, bool is_private)
{
    if (!is_private) {
        return fopen(filename->path, mode);
    } else {
        int fd;
        assert(mode[0] == 'w');        /* is_private is meaningless for read,
                                          and tricky for append */
        fd = open(filename->path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (fd < 0)
            return NULL;
        return fdopen(fd, mode);
    }
}

/* KiTTY: safe write, see windows/utils/filename.c */
struct FileReplace {
    char *target, *tmp;
};

FILE *f_open_replace(const Filename *filename, const char *mode,
                     bool is_private, FileReplace **frp)
{
    *frp = NULL;
    char *tmp = dupprintf("%s.tmp-XXXXXX", filename->path);
    int fd = mkstemp(tmp);
    if (fd < 0) {
        sfree(tmp);
        return NULL;
    }
    if (!is_private) {
        mode_t um = umask(0);
        umask(um);
        fchmod(fd, 0666 & ~um);
    }
    FILE *fp = fdopen(fd, mode);
    if (!fp) {
        close(fd);
        unlink(tmp);
        sfree(tmp);
        return NULL;
    }
    FileReplace *fr = snew(FileReplace);
    fr->target = dupstr(filename->path);
    fr->tmp = tmp;
    *frp = fr;
    return fp;
}

bool f_replace_close(FileReplace *fr, FILE *fp, bool ok)
{
    if (fflush(fp) != 0 || ferror(fp))
        ok = false;
    if (ok && fsync(fileno(fp)) != 0)
        ok = false;
    if (fclose(fp) != 0)
        ok = false;
    if (ok && rename(fr->tmp, fr->target) != 0)
        ok = false;
    if (!ok)
        unlink(fr->tmp);
    sfree(fr->tmp);
    sfree(fr->target);
    sfree(fr);
    return ok;
}
