#include "putty.h"
#include "kitty/kitty_text.h"   /* KiTTY: the public key format list */

typedef enum SavedDir { SD_NONE, SD_WCHAR, SD_CHAR } SavedDir;

struct filereq_saved_dir {
    SavedDir which;
    union {
        WCHAR wcwd[MAX_PATH];
        TCHAR cwd[MAX_PATH];
    };
};

filereq_saved_dir *filereq_saved_dir_new(void)
{
    filereq_saved_dir *state = snew(filereq_saved_dir);
    state->which = SD_NONE;
    return state;
}

void filereq_saved_dir_free(filereq_saved_dir *state)
{
    sfree(state);
}

static void save_dir(filereq_saved_dir *state)
{
    DWORD dirlen;

    dirlen = GetCurrentDirectoryW(lenof(state->wcwd), state->wcwd);
    if (dirlen > 0 && dirlen < lenof(state->wcwd)) {
        state->which = SD_WCHAR;
        return;
    }

    dirlen = GetCurrentDirectoryA(lenof(state->cwd), state->cwd);
    if (dirlen > 0 && dirlen < lenof(state->cwd)) {
        state->which = SD_CHAR;
        return;
    }

    state->which = SD_NONE;
}

static void restore_dir(filereq_saved_dir *state)
{
    switch (state->which) {
      case SD_WCHAR:
        SetCurrentDirectoryW(state->wcwd);
        break;
      case SD_CHAR:
        SetCurrentDirectoryA(state->cwd);
        break;
      case SD_NONE:
        break;
    }
}

/* KiTTY: the "Save as type" entry of the last dialog (1-based), read by
 * request_file_filter_index() after request_file() returns */
static unsigned filereq_last_filter;

unsigned request_file_filter_index(void)
{
    return filereq_last_filter;
}

/* KiTTY: a start name with a folder opens the dialog in that folder.
 * Windows otherwise opens the folder used last in this program and keeps
 * only the file name (lpstrInitialDir NULL at each call). Set by kittygen. */
static bool filereq_initial_folder;

void request_file_initial_folder(bool on)
{
    filereq_initial_folder = on;
}

/*
 * Internal function that brings up an ANSI-coded file dialog,
 * returning a raw char * buffer containing the output.
 *
 * Inputs:
 *  - hwnd: the parent window for the dialog, or NULL if none
 *  - title: the window title
 *  - initial: a filename to populate the new dialog with, or NULL
 *  - dir: a location in which to persist the logical cwd used by
 *    successive file dialogs
 *  - save: true if the file dialog is for write rather than loading a file
 *  - filter: the default type of file being asked about, which will inform
 *    the choice of which files to display in the dialog, and also a default
 *    file extension for saving files
 *  - multi_filename_offset: NULL if you want to return exactly one file.
 *    Otherwise points to a size_t which gets nFileOffset from the result
 *    structure. This is passed to the request_multi_file_populate_* helpers
 *    below.
 *  - filename: buffer to put the output in
 *  - filename_size: size of the buffer.
 */
static bool do_filereq_a(
    HWND hwnd, const char *title, Filename *initial, filereq_saved_dir *dir,
    bool save, FilereqFilter filter, size_t *multi_filename_offset,
    char *filename, size_t filename_size)
{
    OPENFILENAMEA of;

    memset(&of, 0, sizeof(of));
#ifdef OPENFILENAME_SIZE_VERSION_400
    of.lStructSize = OPENFILENAME_SIZE_VERSION_400;
#else
    of.lStructSize = sizeof(of);
#endif

    if (dir && dir->which == SD_CHAR)
        of.lpstrInitialDir = dir->cwd;

    switch (filter) {
      default: /* FILTER_ALL_FILES */
        of.lpstrFilter = "All Files (*.*)\0*\0\0\0";
        break;
      case FILTER_KEY_FILES:
        of.lpstrFilter = "PuTTY Private Key Files (*.ppk)\0*.ppk\0"
            "All Files (*.*)\0*\0\0\0";
        of.lpstrDefExt = ".ppk";
        break;
      case FILTER_KEY_OR_PUB_FILES:  /* KiTTY: a public key selects the agent's key */
        of.lpstrFilter = "PuTTY Private Key Files (*.ppk)\0*.ppk\0"
            "Public Key Files (*.pub)\0*.pub\0"
            "All Files (*.*)\0*\0\0\0";
        of.lpstrDefExt = ".ppk";
        break;
      case FILTER_DYNLIB_FILES:
        of.lpstrFilter = "Dynamic Library Files (*.dll)\0*.dll\0"
            "All Files (*.*)\0*\0\0\0";
        of.lpstrDefExt = ".dll";
        break;
      case FILTER_FOLDERS:   /* KiTTY: the config box opens the folder picker itself */
      case FILTER_ICON_FILES:   /* KiTTY: icon libraries too (hknet/KiTTY#62) */
        of.lpstrFilter = "Icons and icon libraries (*.ico;*.dll;*.icl;*.exe)\0*.ico;*.dll;*.icl;*.exe\0"
            "Icon Files (*.ico)\0*.ico\0"
            "All Files (*.*)\0*\0\0\0";
        of.lpstrDefExt = ".ico";
        break;
      case FILTER_SOUND_FILES:
        of.lpstrFilter = "Wave Files (*.wav)\0*.WAV\0"
            "All Files (*.*)\0*\0\0\0";
        of.lpstrDefExt = ".wav";
        break;
      case FILTER_PUBKEY_FORMATS:
        of.lpstrFilter = KT_KGEN_PUB_FILTER_OPENSSH "\0*.pub\0"
            KT_KGEN_PUB_FILTER_RFC4716 "\0*.pub\0\0";
        of.lpstrDefExt = ".pub";
        break;
    }
    of.nFilterIndex = 1;

    of.hwndOwner = hwnd;

    if (initial) {
        strncpy(filename, filename_to_str(initial), filename_size - 1);
        filename[filename_size - 1] = '\0';
    } else {
        *filename = '\0';
    }
    char *initdir_a = NULL;            /* KiTTY: the start name's folder */
    if (filereq_initial_folder && !dir && *filename) {
        char *sep = strrchr(filename, '\\');
        if (sep && sep[1]) {
            /* "C:\" keeps its backslash, "C:\keys" does not */
            int n = (int)(sep - filename) +
                (sep == filename || sep[-1] == ':');
            initdir_a = dupprintf("%.*s", n, filename);
            memmove(filename, sep + 1, strlen(sep + 1) + 1);
            of.lpstrInitialDir = initdir_a;
        }
    }
    of.lpstrFile = filename;
    of.nMaxFile = filename_size;

    of.lpstrTitle = title;

    if (multi_filename_offset)
        of.Flags |= OFN_ALLOWMULTISELECT | OFN_EXPLORER;

    bool toret = save ? GetSaveFileNameA(&of) : GetOpenFileNameA(&of);
    filereq_last_filter = of.nFilterIndex;
    sfree(initdir_a);

    if (dir)
        save_dir(dir);

    if (multi_filename_offset)
        *multi_filename_offset = of.nFileOffset;

    return toret;
}

/*
 * Here's the same one again, the wide-string version
 */
static bool do_filereq_w(
    HWND hwnd, const char *title, Filename *initial, filereq_saved_dir *dir,
    bool save, FilereqFilter filter, size_t *multi_filename_offset,
    wchar_t *filename, size_t filename_size)
{
    OPENFILENAMEW of;
    void *tofree1 = NULL, *tofree2 = NULL;

    memset(&of, 0, sizeof(of));
    of.lStructSize = sizeof(of);

    if (dir && dir->which == SD_WCHAR)
        of.lpstrInitialDir = dir->wcwd;
    else if (dir && dir->which == SD_CHAR) {
        wchar_t *winitdir = dup_mb_to_wc(CP_ACP, dir->cwd);
        tofree1 = winitdir;
        of.lpstrInitialDir = winitdir;
    }

    switch (filter) {
      default: /* FILTER_ALL_FILES */
        of.lpstrFilter = L"All Files (*.*)\0*\0\0\0";
        break;
      case FILTER_KEY_FILES:
        of.lpstrFilter = L"PuTTY Private Key Files (*.ppk)\0*.ppk\0"
            "All Files (*.*)\0*\0\0\0";
        of.lpstrDefExt = L".ppk";
        break;
      case FILTER_KEY_OR_PUB_FILES:
        of.lpstrFilter = L"PuTTY Private Key Files (*.ppk)\0*.ppk\0"
            "Public Key Files (*.pub)\0*.pub\0"
            "All Files (*.*)\0*\0\0\0";
        of.lpstrDefExt = L".ppk";
        break;
      case FILTER_DYNLIB_FILES:
        of.lpstrFilter = L"Dynamic Library Files (*.dll)\0*.dll\0"
            "All Files (*.*)\0*\0\0\0";
        of.lpstrDefExt = L".dll";
        break;
      case FILTER_FOLDERS:
      case FILTER_ICON_FILES:   /* KiTTY: icon libraries too (hknet/KiTTY#62) */
        of.lpstrFilter = L"Icons and icon libraries (*.ico;*.dll;*.icl;*.exe)\0*.ico;*.dll;*.icl;*.exe\0"
            "Icon Files (*.ico)\0*.ico\0"
            "All Files (*.*)\0*\0\0\0";
        of.lpstrDefExt = L".ico";
        break;
      case FILTER_SOUND_FILES:
        of.lpstrFilter = L"Wave Files (*.wav)\0*.WAV\0"
            "All Files (*.*)\0*\0\0\0";
        of.lpstrDefExt = L".wav";
        break;
      case FILTER_PUBKEY_FORMATS:
        of.lpstrFilter = L"" KT_KGEN_PUB_FILTER_OPENSSH L"\0*.pub\0"
            L"" KT_KGEN_PUB_FILTER_RFC4716 L"\0*.pub\0\0";
        of.lpstrDefExt = L".pub";
        break;
    }
    of.nFilterIndex = 1;

    of.hwndOwner = hwnd;

    if (initial) {
        wcsncpy(filename, filename_to_wstr(initial), filename_size - 1);
        filename[filename_size - 1] = L'\0';
    } else {
        *filename = L'\0';
    }
    wchar_t *initdir_w = NULL;         /* KiTTY: the start name's folder */
    if (filereq_initial_folder && !dir && *filename) {
        wchar_t *sep = wcsrchr(filename, L'\\');
        if (sep && sep[1]) {
            size_t n = (size_t)(sep - filename) +
                (sep == filename || sep[-1] == L':');
            initdir_w = snewn(n + 1, wchar_t);
            memcpy(initdir_w, filename, n * sizeof(wchar_t));
            initdir_w[n] = L'\0';
            memmove(filename, sep + 1,
                    (wcslen(sep + 1) + 1) * sizeof(wchar_t));
            of.lpstrInitialDir = initdir_w;
        }
    }
    of.lpstrFile = filename;
    of.nMaxFile = filename_size;

    if (title) {
        wchar_t *wtitle = dup_mb_to_wc(CP_ACP, title);
        tofree2 = wtitle;
        of.lpstrTitle = wtitle;
    }

    if (multi_filename_offset)
        of.Flags |= OFN_ALLOWMULTISELECT | OFN_EXPLORER;

    bool toret = save ? GetSaveFileNameW(&of) : GetOpenFileNameW(&of);
    filereq_last_filter = of.nFilterIndex;
    sfree(initdir_w);

    if (dir)
        save_dir(dir);

    sfree(tofree1);
    sfree(tofree2);

    if (multi_filename_offset)
        *multi_filename_offset = of.nFileOffset;

    return toret;
}

/*
 * KiTTY: the file dialog through ShinyPumpCall (shinydialogbox.c). Opened
 * from inside a pumped box - a "Browse..." button of the mid-session Change
 * Settings box - it runs on a worker thread while this thread serves the
 * session; the dialog's own loop serves no network events, and the session
 * stood still until it closed. Anywhere else it runs here, as before.
 */
struct filereq_call {
    HWND hwnd;
    const char *title;
    Filename *initial;
    filereq_saved_dir *dir;
    bool save, wide, ok;
    FilereqFilter filter;
    size_t *multi_filename_offset;
    void *filename;
    size_t filename_size;
};

static void filereq_call_run(void *vctx)
{
    struct filereq_call *c = (struct filereq_call *)vctx;
    if (c->wide)
        c->ok = do_filereq_w(c->hwnd, c->title, c->initial, c->dir, c->save,
                             c->filter, c->multi_filename_offset,
                             (wchar_t *)c->filename, c->filename_size);
    else
        c->ok = do_filereq_a(c->hwnd, c->title, c->initial, c->dir, c->save,
                             c->filter, c->multi_filename_offset,
                             (char *)c->filename, c->filename_size);
}

static bool do_filereq(
    bool wide, HWND hwnd, const char *title, Filename *initial,
    filereq_saved_dir *dir, bool save, FilereqFilter filter,
    size_t *multi_filename_offset, void *filename, size_t filename_size)
{
    struct filereq_call c;
    c.hwnd = hwnd;
    c.title = title;
    c.initial = initial;
    c.dir = dir;
    c.save = save;
    c.wide = wide;
    c.ok = false;
    c.filter = filter;
    c.multi_filename_offset = multi_filename_offset;
    c.filename = filename;
    c.filename_size = filename_size;
    ShinyPumpCall(filereq_call_run, &c);
    return c.ok;
}

Filename *request_file(
    HWND hwnd, const char *title, Filename *initial, bool save,
    filereq_saved_dir *dir, bool preserve_cwd, FilereqFilter filter)
{
    filereq_saved_dir saved_cwd[1];
    Filename *filename = NULL;

    if (preserve_cwd)
        save_dir(saved_cwd);

    init_winver();
    if (osPlatformId != VER_PLATFORM_WIN32_NT) {
        char namebuf[MAX_PATH];
        if (do_filereq(
                false, hwnd, title, initial, dir, save, filter,
                NULL, namebuf, lenof(namebuf)))
            filename = filename_from_str(namebuf);
    } else {
        wchar_t namebuf[MAX_PATH];
        if (do_filereq(
                true, hwnd, title, initial, dir, save, filter,
                NULL, namebuf, lenof(namebuf)))
            filename = filename_from_wstr(namebuf);
    }

    if (preserve_cwd)
        restore_dir(saved_cwd);

    return filename;
}

static struct request_multi_file_return *request_multi_file_populate_a(
    const char *buf, size_t first_filename_offset)
{
    struct request_multi_file_return *rmf =
        snew(struct request_multi_file_return);

    /*
     * We expect one of two situations (guaranteed by the return from
     * the OFN_MULTISELECT file dialog API function):
     *
     * 1. There is a single NUL-terminated filename string in buf,
     * potentially including a path, and first_filename_offset points
     * to the leaf name part of it.
     *
     * 2. There are multiple NUL-terminated strings in buf, with the
     * first being a path, and the remaining ones being leaf names to
     * concatenate to that path. An empty string / extra NUL
     * terminates the whole list. first_filename_offset points to the
     * start of the first leaf name.
     *
     * Hence, we can tell these apart by finding out whether a NUL
     * appears in the buffer before first_filename_offset. If no,
     * we're in case 1; if yes, case 2.
     */
    if (strlen(buf) > first_filename_offset) {
        /* Case 1: a single filename. */
        rmf->nfilenames = 1;
        rmf->filenames = snewn(1, Filename *);
        rmf->filenames[0] = filename_from_str(buf);
    } else {
        /* Case 2: multiple filenames preceded by a path. */
        size_t filenamesize = 16;
        rmf->nfilenames = 0;
        rmf->filenames = snewn(filenamesize, Filename *);

        const char *dir = buf;
        const char *sep =
            (*dir && dir[strlen(dir)-1] == '\\') ? "" : "\\";
        const char *p = buf + strlen(dir) + 1;
        for (; *p; p += strlen(p) + 1) {
            char *filename = dupcat(dir, sep, p);
            sgrowarray(rmf->filenames, filenamesize, rmf->nfilenames);
            rmf->filenames[rmf->nfilenames++] = filename_from_str(filename);
            sfree(filename);
        }
    }
    return rmf;
}

/*
 * Here's the same one again, the wide-string version
 */
static struct request_multi_file_return *request_multi_file_populate_w(
    const wchar_t *buf, size_t first_filename_offset)
{
    struct request_multi_file_return *rmf =
        snew(struct request_multi_file_return);
    if (wcslen(buf) > first_filename_offset) {
        rmf->nfilenames = 1;
        rmf->filenames = snewn(1, Filename *);
        rmf->filenames[0] = filename_from_wstr(buf);
    } else {
        size_t filenamesize = 16;
        rmf->nfilenames = 0;
        rmf->filenames = snewn(filenamesize, Filename *);

        const wchar_t *dir = buf;
        const wchar_t *sep =
            (*dir && dir[wcslen(dir)-1] == L'\\') ? L"" : L"\\";
        const wchar_t *p = buf + wcslen(dir) + 1;
        for (; *p; p += wcslen(p) + 1) {
            wchar_t *filename = dupwcscat(dir, sep, p);
            sgrowarray(rmf->filenames, filenamesize, rmf->nfilenames);
            rmf->filenames[rmf->nfilenames++] = filename_from_wstr(filename);
            sfree(filename);
        }
    }
    return rmf;
}

#define MULTI_FACTOR 32

struct request_multi_file_return *request_multi_file(
    HWND hwnd, const char *title, Filename *initial, bool save,
    filereq_saved_dir *dir, bool preserve_cwd, FilereqFilter filter)
{
    filereq_saved_dir saved_cwd[1];
    struct request_multi_file_return *rmf = NULL;
    size_t first_filename_offset;

    if (preserve_cwd)
        save_dir(saved_cwd);

    init_winver();
    if (osPlatformId != VER_PLATFORM_WIN32_NT) {
        char namebuf[MAX_PATH * MULTI_FACTOR];
        if (do_filereq(
                false, hwnd, title, initial, dir, save, filter,
                &first_filename_offset, namebuf, lenof(namebuf)))
            rmf = request_multi_file_populate_a(
                namebuf, first_filename_offset);
    } else {
        wchar_t namebuf[MAX_PATH * MULTI_FACTOR];
        if (do_filereq(
                true, hwnd, title, initial, dir, save, filter,
                &first_filename_offset, namebuf, lenof(namebuf)))
            rmf = request_multi_file_populate_w(
                namebuf, first_filename_offset);
    }

    if (preserve_cwd)
        restore_dir(saved_cwd);

    return rmf;
}

void request_multi_file_free(struct request_multi_file_return *rmf)
{
    for (size_t i = 0; i < rmf->nfilenames; i++)
        filename_free(rmf->filenames[i]);
    sfree(rmf->filenames);
    sfree(rmf);
}
