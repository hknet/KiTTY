#define SUPERSEDE_FONTSPEC_FOR_TESTING

#include "putty.h"
#include "storage.h"
#include "../kitty/kitty_pwmem.h"   /* password keys are held wrapped in a Conf */

void modalfatalbox(const char *p, ...)
{
    va_list ap;
    fprintf(stderr, "FATAL ERROR: ");
    va_start(ap, p);
    vfprintf(stderr, p, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

char *platform_default_s(const char *name)
{ return NULL; }
bool platform_default_b(const char *name, bool def)
{ return def; }
int platform_default_i(const char *name, int def)
{ return def; }
FontSpec *platform_default_fontspec(const char *name)
{ return fontspec_new_default(); }
Filename *platform_default_filename(const char *name)
{ return filename_from_str(""); }
char *platform_get_x_display(void) { return NULL; }

void read_random_seed(noise_consumer_t consumer) {}
void write_random_seed(void *data, int len)
{ unreachable("no random seed in this application"); }
bool have_ssh_host_key(const char *hostname, int port,
                       const char *keytype) { return false; }
int check_stored_host_key(const char *hostname, int port,
                          const char *keytype, const char *key) { return 1; }
void store_host_key(Seat *seat, const char *hostname, int port,
                    const char *keytype, const char *key)
{ unreachable("no actual host keys in this application"); }

host_ca_enum *enum_host_ca_start(void) { return NULL; }
bool enum_host_ca_next(host_ca_enum *handle, strbuf *out) { return false; }
void enum_host_ca_finish(host_ca_enum *handle) {}
host_ca *host_ca_load(const char *name) { return NULL; }

void old_keyfile_warning(void) { }

const bool share_can_be_upstream = false;
const bool share_can_be_downstream = false;

struct FontSpec {
    char *name;
};

FontSpec *fontspec_new(const char *name)
{
    FontSpec *f = snew(FontSpec);
    f->name = dupstr(name);
    return f;
}

FontSpec *fontspec_new_default(void)
{
    return fontspec_new("");
}

FontSpec *fontspec_copy(const FontSpec *f)
{
    return fontspec_new(f->name);
}

void fontspec_free(FontSpec *f)
{
    sfree(f->name);
    sfree(f);
}

void fontspec_serialise(BinarySink *bs, FontSpec *f)
{
    put_asciz(bs, f->name);
}

FontSpec *fontspec_deserialise(BinarySource *src)
{
    return fontspec_new(get_asciz(src));
}

#define MAXKEY 16

typedef enum {
    SAVE_UNSET, SAVE_S, SAVE_I, SAVE_FONTSPEC, SAVE_FILENAME
} SaveType;

typedef struct SaveItem {
    const char *key;
    SaveType type;
    union {
        char sval[4096];
        int ival;
    };
} SaveItem;

struct settings_w {
    size_t n;
    SaveItem si[MAXKEY];
};

settings_w *open_settings_w(const char *sessionname, char **errmsg)
{ return NULL; }
void close_settings_w(settings_w *sw)
{ unreachable("we don't open and close in this test program"); }
settings_r *open_settings_r(const char *sessionname)
{ return NULL; }
void close_settings_r(settings_r *sr) { }
char *kitty_session_locked_msg(const char *sessionname)
{ return NULL; }
void kitty_settings_w_save_rules(settings_w *handle, const char *section)
{ }
void kitty_settings_w_whole(settings_w *handle)
{ }

/* Work around lack of true snprintf before VS2015 */
#if defined _WINDOWS && \
    !defined __MINGW32__ && \
    !defined __WINE__ && \
    _MSC_VER < 1900
#define snprintf _snprintf
#endif

void write_setting_s(settings_w *sw, const char *key, const char *value)
{
    for (size_t i = 0; i < sw->n; i++) {
        if (!strcmp(key, sw->si[i].key)) {
            sw->si[i].type = SAVE_S;
            snprintf(sw->si[i].sval, sizeof(sw->si[i].sval), "%s", value);
            break;
        }
    }
}

void write_setting_i(settings_w *sw, const char *key, int value)
{
    for (size_t i = 0; i < sw->n; i++) {
        if (!strcmp(key, sw->si[i].key)) {
            sw->si[i].type = SAVE_I;
            sw->si[i].ival = value;
            break;
        }
    }
}

void write_setting_fontspec(settings_w *sw, const char *key, FontSpec *fs)
{
    for (size_t i = 0; i < sw->n; i++) {
        if (!strcmp(key, sw->si[i].key)) {
            sw->si[i].type = SAVE_FONTSPEC;
            snprintf(sw->si[i].sval, sizeof(sw->si[i].sval), "%s", fs->name);
            break;
        }
    }
}

void write_setting_filename(settings_w *sw, const char *key, Filename *fn)
{
    for (size_t i = 0; i < sw->n; i++) {
        if (!strcmp(key, sw->si[i].key)) {
            sw->si[i].type = SAVE_FILENAME;
            snprintf(sw->si[i].sval, sizeof(sw->si[i].sval), "%s",
                     filename_to_str(fn));
            break;
        }
    }
}

struct settings_r {
    size_t n;
    SaveItem si[MAXKEY];
};

char *read_setting_s(settings_r *sr, const char *key)
{
    if (sr)
        for (size_t i = 0; i < sr->n; i++)
            if (!strcmp(key, sr->si[i].key) && sr->si[i].type == SAVE_S)
                return dupstr(sr->si[i].sval);
    return NULL;
}

int read_setting_i(settings_r *sr, const char *key, int defvalue)
{
    if (sr)
        for (size_t i = 0; i < sr->n; i++)
            if (!strcmp(key, sr->si[i].key) && sr->si[i].type == SAVE_I)
                return sr->si[i].ival;
    return defvalue;
}

FontSpec *read_setting_fontspec(settings_r *sr, const char *key)
{
    if (sr)
        for (size_t i = 0; i < sr->n; i++)
            if (!strcmp(key, sr->si[i].key) && sr->si[i].type == SAVE_FONTSPEC)
                return fontspec_new(sr->si[i].sval);
    return NULL;
}

Filename *read_setting_filename(settings_r *sr, const char *key)
{
    if (sr)
        for (size_t i = 0; i < sr->n; i++)
            if (!strcmp(key, sr->si[i].key) && sr->si[i].type == SAVE_FILENAME)
                return filename_from_str(sr->si[i].sval);
    return NULL;
}

void del_settings(const char *sessionname) {}

settings_e *enum_settings_start(void)
{ return NULL; }
bool enum_settings_next(settings_e *handle, strbuf *out)
{ unreachable("where did you get a settings_e from?"); }
void enum_settings_finish(settings_e *handle)
{ unreachable("where did you get a settings_e from?"); }

static int nfails = 0;

/*
 * KiTTY: every free() of this test passes through here (linked with
 * -Wl,--wrap=free, CMakeLists.txt). A freed block that still begins with the
 * watched password was freed without being cleared: the plain text would
 * stay in freed memory.
 */
static const char *qa_watch = NULL;
static int qa_freed_plain = 0;
void __real_free(void *p);
void __wrap_free(void *p);
void __wrap_free(void *p)
{
    if (p && qa_watch &&
        0 == strncmp((const char *)p, qa_watch, strlen(qa_watch)))
        qa_freed_plain++;
    __real_free(p);
}

void test_str_simple(int confid, const char *saveid, const char *defexp)
{
    Conf *conf = conf_new();

    do_defaults(NULL, conf);
    const char *defgot = conf_get_str(conf, confid);
    if (0 != strcmp(defgot, defexp)) {
        printf("fail test_str_simple(%s): default = '%s', expected '%s'\n",
               saveid, defgot, defexp);
        nfails++;
    }

    for (int i = 0; i < 2; i++) {
        settings_w sw = {
            .n = 1,
            .si[0].key = saveid,
            .si[0].type = SAVE_UNSET,
        };
        static const char *const teststrings[] = { "foo", "bar" };
        const char *teststring = teststrings[i];
        conf_set_str(conf, confid, teststring);
        save_open_settings(&sw, conf);
        if (sw.si[0].type != SAVE_S) {
            printf("fail test_str_simple(%s): saved type = %d, expected %d\n",
                   saveid, sw.si[0].type, SAVE_S);
            nfails++;
        } else if (0 != strcmp(sw.si[0].sval, teststring)) {
            printf("fail test_str_simple(%s): "
                   "saved string = '%s', expected '%s'\n",
                   saveid, sw.si[0].sval, teststring);
            nfails++;
        }

        conf_clear(conf);
        settings_r sr = {
            .n = 1,
            .si[0].key = saveid,
            .si[0].type = SAVE_S,
        };
        snprintf(sr.si[0].sval, sizeof(sr.si[0].sval), "%s", teststring);
        load_open_settings(&sr, conf);
        const char *loaded = conf_get_str(conf, confid);
        if (confid == CONF_proxy_password) {
            /* A password key is left WRAPPED in the Conf after a load
             * (kitty/kitty_pwmem.c), so the raw string is a blob: read it
             * through the unwrap, and where the protection is available make
             * sure the Conf does not hold the password itself. Every other
             * key is still compared raw, so a wrap that reached a key it
             * should not would fail below. */
            char pw[KITTY_PW_MAX + 1];
            kitty_pw_unwrap_str(loaded, pw, sizeof(pw));
            if (0 != strcmp(pw, teststring)) {
                printf("fail test_str_simple(%s): "
                       "loaded password = '%s', expected '%s'\n",
                       saveid, pw, teststring);
                nfails++;
            }
            if (kitty_pw_is_wrapped(loaded) && 0 == strcmp(loaded, teststring)) {
                printf("fail test_str_simple(%s): loaded password is marked "
                       "wrapped but holds the password itself\n", saveid);
                nfails++;
            }
            smemclr(pw, sizeof(pw));
        } else if (0 != strcmp(loaded, teststring)) {
            printf("fail test_str_simple(%s): "
                   "loaded string = '%s', expected '%s'\n",
                   saveid, loaded, teststring);
            nfails++;
        }
    }
            
    conf_free(conf);
}

void test_utf8_simple(int confid, const char *saveid, const char *defexp)
{
    Conf *conf = conf_new();

    do_defaults(NULL, conf);
    const char *defgot = conf_get_utf8(conf, confid);
    if (0 != strcmp(defgot, defexp)) {
        printf("fail test_utf8_simple(%s): default = '%s', expected '%s'\n",
               saveid, defgot, defexp);
        nfails++;
    }

    for (int i = 0; i < 2; i++) {
        settings_w sw = {
            .n = 1,
            .si[0].key = saveid,
            .si[0].type = SAVE_UNSET,
        };
        static const char *const teststrings[] = { "foo", "bar" };
        const char *teststring = teststrings[i];
        conf_set_utf8(conf, confid, teststring);
        save_open_settings(&sw, conf);
        if (sw.si[0].type != SAVE_S) {
            printf("fail test_utf8_simple(%s): saved type = %d, expected %d\n",
                   saveid, sw.si[0].type, SAVE_S);
            nfails++;
        } else if (0 != strcmp(sw.si[0].sval, teststring)) {
            printf("fail test_utf8_simple(%s): "
                   "saved string = '%s', expected '%s'\n",
                   saveid, sw.si[0].sval, teststring);
            nfails++;
        }

        conf_clear(conf);
        settings_r sr = {
            .n = 1,
            .si[0].key = saveid,
            .si[0].type = SAVE_S,
        };
        snprintf(sr.si[0].sval, sizeof(sr.si[0].sval), "%s", teststring);
        load_open_settings(&sr, conf);
        const char *loaded = conf_get_utf8(conf, confid);
        if (0 != strcmp(loaded, teststring)) {
            printf("fail test_utf8_simple(%s): "
                   "loaded string = '%s', expected '%s'\n",
                   saveid, loaded, teststring);
            nfails++;
        }
    }

    conf_free(conf);
}

void test_str_ambi_simple(int confid, const char *saveid,
                          const char *defexp, bool defutf8)
{
    Conf *conf = conf_new();
    bool utf8;

    do_defaults(NULL, conf);
    const char *defgot = conf_get_str_ambi(conf, confid, &utf8);
    if (0 != strcmp(defgot, defexp) || utf8 != defutf8) {
        printf("fail test_str_ambi_simple(%s): "
               "default = '%s' (%s), expected '%s' (%s)\n",
               saveid, defgot, utf8 ? "native" : "UTF-8",
               defexp, defutf8 ? "native" : "UTF-8");
        nfails++;
    }

    for (int i = 0; i < 2; i++) {
        settings_w sw = {
            .n = 1,
            .si[0].key = saveid,
            .si[0].type = SAVE_UNSET,
        };
        static const char *const teststrings[] = { "foo", "bar" };
        const char *teststring = teststrings[i];
        conf_set_str(conf, confid, teststring);
        save_open_settings(&sw, conf);
        if (sw.si[0].type != SAVE_S) {
            printf("fail test_str_ambi_simple(%s): "
                   "saved type = %d, expected %d\n",
                   saveid, sw.si[0].type, SAVE_S);
            nfails++;
        } else if (0 != strcmp(sw.si[0].sval, teststring)) {
            printf("fail test_str_ambi_simple(%s): "
                   "saved string = '%s', expected '%s'\n",
                   saveid, sw.si[0].sval, teststring);
            nfails++;
        }

        conf_clear(conf);
        settings_r sr = {
            .n = 1,
            .si[0].key = saveid,
            .si[0].type = SAVE_S,
        };
        snprintf(sr.si[0].sval, sizeof(sr.si[0].sval), "%s", teststring);
        load_open_settings(&sr, conf);
        const char *loaded = conf_get_str_ambi(conf, confid, &utf8);
        if (0 != strcmp(loaded, teststring) || utf8) {
            printf("fail test_str_ambi_simple(%s): "
                   "loaded string = '%s' (%s), expected '%s' (native)\n",
                   saveid, loaded, utf8 ? "native" : "UTF-8", teststring);
            nfails++;
        }
    }

    conf_free(conf);
}

/* KiTTY: RXVTHomeEnd holds classic KiTTY's five choices (HOMEEND_*);
 * its FreeBSD2 (5) loads as xterm, an unknown value as Standard. */
static void test_homeend(void)
{
    static const struct { int stored, loaded; } cases[] = {
        {0, HOMEEND_STANDARD}, {1, HOMEEND_RXVT}, {2, HOMEEND_URXVT},
        {3, HOMEEND_XTERM}, {4, HOMEEND_FREEBSD}, {5, HOMEEND_XTERM},
        {9, HOMEEND_STANDARD}, {-1, HOMEEND_STANDARD},
    };
    Conf *conf = conf_new();
    size_t i;

    do_defaults(NULL, conf);
    if (conf_get_int(conf, CONF_rxvt_homeend) != HOMEEND_STANDARD) {
        printf("fail test_homeend: default = %d, expected %d\n",
               conf_get_int(conf, CONF_rxvt_homeend), HOMEEND_STANDARD);
        nfails++;
    }
    for (i = 0; i < lenof(cases); i++) {
        settings_r sr = {
            .n = 1,
            .si[0].key = "RXVTHomeEnd",
            .si[0].type = SAVE_I,
            .si[0].ival = cases[i].stored,
        };
        conf_clear(conf);
        load_open_settings(&sr, conf);
        if (conf_get_int(conf, CONF_rxvt_homeend) != cases[i].loaded) {
            printf("fail test_homeend: stored %d loads as %d, expected %d\n",
                   cases[i].stored, conf_get_int(conf, CONF_rxvt_homeend),
                   cases[i].loaded);
            nfails++;
        }
    }
    for (i = HOMEEND_STANDARD; i <= HOMEEND_FREEBSD; i++) {
        settings_w sw = {
            .n = 1,
            .si[0].key = "RXVTHomeEnd",
            .si[0].type = SAVE_UNSET,
        };
        conf_set_int(conf, CONF_rxvt_homeend, (int)i);
        save_open_settings(&sw, conf);
        if (sw.si[0].type != SAVE_I || sw.si[0].ival != (int)i) {
            printf("fail test_homeend: %d saved as type %d value %d\n",
                   (int)i, sw.si[0].type, sw.si[0].ival);
            nfails++;
        }
    }
    conf_free(conf);
}

void test_int_simple(int confid, const char *saveid, int defexp)
{
    Conf *conf = conf_new();

    do_defaults(NULL, conf);
    int defgot = conf_get_int(conf, confid);
    if (defgot != defexp) {
        printf("fail test_int_simple(%s): default = %d, expected %d\n",
               saveid, defgot, defexp);
        nfails++;
    }

    for (int i = 0; i < 2; i++) {
        settings_w sw = {
            .n = 1,
            .si[0].key = saveid,
            .si[0].type = SAVE_UNSET,
        };
        static const int testints[] = { 12345, 54321 };
        int testint = testints[i];
        conf_set_int(conf, confid, testint);
        save_open_settings(&sw, conf);
        if (sw.si[0].type != SAVE_I) {
            printf("fail test_int_simple(%s): saved type = %d, expected %d\n",
                   saveid, sw.si[0].type, SAVE_I);
            nfails++;
        } else if (sw.si[0].ival != testint) {
            printf("fail test_int_simple(%s): "
                   "saved integer = %d, expected %d\n",
                   saveid, sw.si[0].ival, testint);
            nfails++;
        }

        conf_clear(conf);
        settings_r sr = {
            .n = 1,
            .si[0].key = saveid,
            .si[0].type = SAVE_I,
            .si[0].ival = testint,
        };
        load_open_settings(&sr, conf);
        int loaded = conf_get_int(conf, confid);
        if (loaded != testint) {
            printf("fail test_int_simple(%s): "
                   "loaded integer = %d, expected %d\n",
                   saveid, loaded, testint);
            nfails++;
        }
    }
            
    conf_free(conf);
}

void test_int_translated_internal(
    int confid, const char *saveid, bool test_save, bool test_load,
    void (*load_prepare)(settings_r *), int defexp, va_list ap)
{
    Conf *conf = conf_new();

    do_defaults(NULL, conf);
    int defgot = conf_get_int(conf, confid);
    if (defgot != defexp) {
        printf("fail test_int_translated(%s): default = %d, expected %d\n",
               saveid, defgot, defexp);
        nfails++;
    }

    int confval = va_arg(ap, int);
    while (confval != -1) {
        int storageval = va_arg(ap, int);

        if (test_save) {
            settings_w sw = {
                .n = 1,
                .si[0].key = saveid,
                .si[0].type = SAVE_UNSET,
            };
            conf_set_int(conf, confid, confval);
            save_open_settings(&sw, conf);
            if (sw.si[0].type != SAVE_I) {
                printf("fail test_int_translated(%s): "
                       "saved type = %d, expected %d\n",
                       saveid, sw.si[0].type, SAVE_I);
                nfails++;
            } else if (sw.si[0].ival != storageval) {
                printf("fail test_int_translated(%s.%d.%d): "
                       "saved integer = %d, expected %d\n",
                       saveid, confval, storageval, sw.si[0].ival, storageval);
                nfails++;
            }
        }

        if (test_load) {
            conf_clear(conf);
            settings_r sr = {
                .n = 1,
                .si[0].key = saveid,
                .si[0].type = SAVE_I,
                .si[0].ival = storageval,
            };
            if (load_prepare)
                load_prepare(&sr);
            load_open_settings(&sr, conf);
            int loaded = conf_get_int(conf, confid);
            if (loaded != confval) {
                printf("fail test_int_translated(%s.%d.%d): "
                       "loaded integer = %d, expected %d\n",
                       saveid, confval, storageval, loaded, confval);
                nfails++;
            }
        }

        confval = va_arg(ap, int);
    }
            
    conf_free(conf);
}

void test_int_translated(int confid, const char *saveid, int defexp, ...)
{
    va_list ap;
    va_start(ap, defexp);
    test_int_translated_internal(confid, saveid, true, true, NULL, defexp, ap);
    va_end(ap);
}

void test_int_translated_load_legacy(
    int confid, const char *saveid, void (*load_prepare)(settings_r *),
    int defexp, ...)
{
    va_list ap;
    va_start(ap, defexp);
    test_int_translated_internal(confid, saveid, false, true, load_prepare,
                                 defexp, ap);
    va_end(ap);
}

void test_bool_simple(int confid, const char *saveid, bool defexp)
{
    Conf *conf = conf_new();

    do_defaults(NULL, conf);
    bool defgot = conf_get_bool(conf, confid);
    if (defgot != defexp) {
        printf("fail test_bool_simple(%s): default = %d, expected %d\n",
               saveid, defgot, defexp);
        nfails++;
    }

    for (int i = 0; i < 2; i++) {
        settings_w sw = {
            .n = 1,
            .si[0].key = saveid,
            .si[0].type = SAVE_UNSET,
        };
        static const bool testbools[] = { false, true };
        bool testbool = testbools[i];
        conf_set_bool(conf, confid, testbool);
        save_open_settings(&sw, conf);
        if (sw.si[0].type != SAVE_I) {
            printf("fail test_bool_simple(%s): saved type = %d, expected %d\n",
                   saveid, sw.si[0].type, SAVE_I);
            nfails++;
        } else if (sw.si[0].ival != testbool) {
            printf("fail test_bool_simple(%s): "
                   "saved integer = %d, expected %d\n",
                   saveid, sw.si[0].ival, testbool);
            nfails++;
        }

        conf_clear(conf);
        settings_r sr = {
            .n = 1,
            .si[0].key = saveid,
            .si[0].type = SAVE_I,
            .si[0].ival = testbool,
        };
        load_open_settings(&sr, conf);
        bool loaded = conf_get_bool(conf, confid);
        if (loaded != testbool) {
            printf("fail test_bool_simple(%s): "
                   "loaded boolean = %d, expected %d\n",
                   saveid, loaded, testbool);
            nfails++;
        }
    }
            
    conf_free(conf);
}

void test_file_simple(int confid, const char *saveid)
{
    Conf *conf = conf_new();

    do_defaults(NULL, conf);

    for (int i = 0; i < 2; i++) {
        settings_w sw = {
            .n = 1,
            .si[0].key = saveid,
            .si[0].type = SAVE_UNSET,
        };
        static const char *const teststrings[] = { "foo", "bar" };
        const char *teststring = teststrings[i];
        Filename *testfn = filename_from_str(teststring);
        conf_set_filename(conf, confid, testfn);
        filename_free(testfn);
        save_open_settings(&sw, conf);
        if (sw.si[0].type != SAVE_FILENAME) {
            printf("fail test_file_simple(%s): saved type = %d, expected %d\n",
                   saveid, sw.si[0].type, SAVE_FILENAME);
            nfails++;
        } else if (0 != strcmp(sw.si[0].sval, teststring)) {
            printf("fail test_file_simple(%s): "
                   "saved string = '%s', expected '%s'\n",
                   saveid, sw.si[0].sval, teststring);
            nfails++;
        }

        conf_clear(conf);
        settings_r sr = {
            .n = 1,
            .si[0].key = saveid,
            .si[0].type = SAVE_FILENAME,
        };
        snprintf(sr.si[0].sval, sizeof(sr.si[0].sval), "%s", teststring);
        load_open_settings(&sr, conf);
        const char *loaded = filename_to_str(conf_get_filename(conf, confid));
        if (0 != strcmp(loaded, teststring)) {
            printf("fail test_file_simple(%s): "
                   "loaded string = '%s', expected '%s'\n",
                   saveid, loaded, teststring);
            nfails++;
        }
    }
            
    conf_free(conf);
}

void test_font_simple(int confid, const char *saveid)
{
    Conf *conf = conf_new();

    do_defaults(NULL, conf);

    for (int i = 0; i < 2; i++) {
        settings_w sw = {
            .n = 1,
            .si[0].key = saveid,
            .si[0].type = SAVE_UNSET,
        };
        static const char *const teststrings[] = { "foo", "bar" };
        const char *teststring = teststrings[i];
        FontSpec *testfs = fontspec_new(teststring);
        conf_set_fontspec(conf, confid, testfs);
        fontspec_free(testfs);
        save_open_settings(&sw, conf);
        if (sw.si[0].type != SAVE_FONTSPEC) {
            printf("fail test_font_simple(%s): saved type = %d, expected %d\n",
                   saveid, sw.si[0].type, SAVE_FONTSPEC);
            nfails++;
        } else if (0 != strcmp(sw.si[0].sval, teststring)) {
            printf("fail test_font_simple(%s): "
                   "saved string = '%s', expected '%s'\n",
                   saveid, sw.si[0].sval, teststring);
            nfails++;
        }

        conf_clear(conf);
        settings_r sr = {
            .n = 1,
            .si[0].key = saveid,
            .si[0].type = SAVE_FONTSPEC,
        };
        snprintf(sr.si[0].sval, sizeof(sr.si[0].sval), "%s", teststring);
        load_open_settings(&sr, conf);
        const char *loaded = conf_get_fontspec(conf, confid)->name;
        if (0 != strcmp(loaded, teststring)) {
            printf("fail test_file_simple(%s): "
                   "loaded string = '%s', expected '%s'\n",
                   saveid, loaded, teststring);
            nfails++;
        }
    }

    conf_free(conf);
}

/*
 * The Wordness and Colour lines carry whatever int the Conf holds: a typed
 * character class or a value from a stored session is not range-checked.
 * 32 values of -1000000000 make a 383-character Wordness line and three a
 * 35-character Colour line; both must be saved in full and load back as
 * the same values.
 */
static void test_long_int_lists(void)
{
    Conf *conf = conf_new();
    char wantw[400];
    const char *wantc = "-1000000000,-1000000000,-1000000000";

    do_defaults(NULL, conf);
    wantw[0] = '\0';
    for (int j = 0; j < 32; j++) {
        conf_set_int_int(conf, CONF_wordness, j, -1000000000);
        if (j)
            strcat(wantw, ",");
        strcat(wantw, "-1000000000");
    }
    for (int j = 0; j < 3; j++)
        conf_set_int_int(conf, CONF_colours, j, -1000000000);

    settings_w sw = {
        .n = 2,
        .si[0].key = "Wordness0",
        .si[0].type = SAVE_UNSET,
        .si[1].key = "Colour0",
        .si[1].type = SAVE_UNSET,
    };
    save_open_settings(&sw, conf);
    if (sw.si[0].type != SAVE_S || 0 != strcmp(sw.si[0].sval, wantw)) {
        printf("fail test_long_int_lists: saved Wordness0 = '%s' (%d chars),"
               " expected %d chars\n", sw.si[0].type == SAVE_S ?
               sw.si[0].sval : "", sw.si[0].type == SAVE_S ?
               (int)strlen(sw.si[0].sval) : -1, (int)strlen(wantw));
        nfails++;
    }
    if (sw.si[1].type != SAVE_S || 0 != strcmp(sw.si[1].sval, wantc)) {
        printf("fail test_long_int_lists: saved Colour0 = '%s',"
               " expected '%s'\n", sw.si[1].type == SAVE_S ?
               sw.si[1].sval : "", wantc);
        nfails++;
    }

    conf_clear(conf);
    settings_r sr = {
        .n = 2,
        .si[0].key = "Wordness0",
        .si[0].type = SAVE_S,
        .si[1].key = "Colour0",
        .si[1].type = SAVE_S,
    };
    snprintf(sr.si[0].sval, sizeof(sr.si[0].sval), "%s", wantw);
    snprintf(sr.si[1].sval, sizeof(sr.si[1].sval), "%s", wantc);
    load_open_settings(&sr, conf);
    for (int j = 0; j < 32; j++) {
        if (conf_get_int_int(conf, CONF_wordness, j) != -1000000000) {
            printf("fail test_long_int_lists: loaded wordness[%d] = %d\n",
                   j, conf_get_int_int(conf, CONF_wordness, j));
            nfails++;
        }
    }
    for (int j = 0; j < 3; j++) {
        if (conf_get_int_int(conf, CONF_colours, j) != -1000000000) {
            printf("fail test_long_int_lists: loaded colours[%d] = %d\n",
                   j, conf_get_int_int(conf, CONF_colours, j));
            nfails++;
        }
    }

    conf_free(conf);
}

static void load_prepare_socks4(settings_r *sr)
{
    size_t pos = sr->n++;
    sr->si[pos].key = "ProxySOCKSVersion";
    sr->si[pos].type = SAVE_I;
    sr->si[pos].ival = 4;
}

void test_simple(void)
{
    test_str_simple(CONF_host, "HostName", "");
    test_int_translated(CONF_addressfamily, "AddressFamily", ADDRTYPE_UNSPEC,
                        ADDRTYPE_UNSPEC, 0, ADDRTYPE_IPV4, 1,
                        ADDRTYPE_IPV6, 2, -1);
    test_bool_simple(CONF_warn_on_close, "WarnOnClose", true);
    test_bool_simple(CONF_tcp_nodelay, "TCPNoDelay", true);
    /* KiTTY intentionally defaults TCP keepalives on for interactive
     * session robustness (PuTTY upstream default is off). Keep the
     * product default and make this regression test KiTTY-aware. */
    test_bool_simple(CONF_tcp_keepalives, "TCPKeepalives", true);
    test_str_simple(CONF_loghost, "LogHost", "");
    test_str_simple(CONF_proxy_exclude_list, "ProxyExcludeList", "");
    test_bool_simple(CONF_even_proxy_localhost, "ProxyLocalhost", false);
    test_str_simple(CONF_proxy_host, "ProxyHost", "proxy");
    test_int_simple(CONF_proxy_port, "ProxyPort", 80);
    test_str_simple(CONF_proxy_username, "ProxyUsername", "");
    test_str_simple(CONF_proxy_password, "ProxyPassword", "");
    test_str_simple(CONF_proxy_telnet_command, "ProxyTelnetCommand", "connect %host %port\\n");
    /* KiTTY intentionally defaults to AUTO (proxy diagnostics visible until
     * the session starts) instead of PuTTY's FORCE_OFF. Keep the product
     * default and make this regression test KiTTY-aware. */
    test_int_translated(CONF_proxy_log_to_term, "ProxyLogToTerm", AUTO,
                        FORCE_ON, 0, FORCE_OFF, 1, AUTO, 2, -1);
    test_str_ambi_simple(CONF_remote_cmd, "RemoteCommand", "", false);
    test_bool_simple(CONF_ssh_subsys, "RemoteCommandIsSubsystem", false);
    test_bool_simple(CONF_nopty, "NoPTY", false);
    test_bool_simple(CONF_compression, "Compression", false);
    test_bool_simple(CONF_ssh_prefer_known_hostkeys, "PreferKnownHostKeys", true);
    test_int_simple(CONF_ssh_rekey_time, "RekeyTime", 60);
    test_str_simple(CONF_ssh_rekey_data, "RekeyBytes", "1G");
    test_bool_simple(CONF_tryagent, "TryAgent", true);
    test_bool_simple(CONF_agentfwd, "AgentFwd", false);
    test_bool_simple(CONF_change_username, "ChangeUsername", false);
    test_file_simple(CONF_keyfile, "PublicKeyFile");
    test_file_simple(CONF_detached_cert, "DetachedCertificate");
    test_str_simple(CONF_auth_plugin, "AuthPlugin", "");
    test_bool_simple(CONF_ssh2_des_cbc, "SSH2DES", false);
    test_bool_simple(CONF_ssh_no_userauth, "SshNoAuth", false);
    test_bool_simple(CONF_ssh_no_trivial_userauth, "SshNoTrivialAuth", false);
    test_bool_simple(CONF_ssh_show_banner, "SshBanner", true);
    test_bool_simple(CONF_try_tis_auth, "AuthTIS", false);
    test_bool_simple(CONF_try_ki_auth, "AuthKI", true);
    test_bool_simple(CONF_ssh_no_shell, "SshNoShell", false);
    test_str_simple(CONF_termtype, "TerminalType", "xterm-256color");
    test_str_simple(CONF_termspeed, "TerminalSpeed", "38400,38400");
    test_str_ambi_simple(CONF_username, "UserName", "", false);
    test_bool_simple(CONF_username_from_env, "UserNameFromEnvironment", false);
    test_str_simple(CONF_localusername, "LocalUserName", "");
    test_bool_simple(CONF_rfc_environ, "RFCEnviron", false);
    test_bool_simple(CONF_passive_telnet, "PassiveTelnet", false);
    test_str_simple(CONF_serline, "SerialLine", "");
    test_int_simple(CONF_serspeed, "SerialSpeed", 9600);
    test_int_simple(CONF_serdatabits, "SerialDataBits", 8);
    test_int_simple(CONF_serstopbits, "SerialStopHalfbits", 2);
    test_int_translated(CONF_serparity, "SerialParity", SER_PAR_NONE,
                        SER_PAR_NONE, 0, SER_PAR_ODD, 1, SER_PAR_EVEN, 2,
                        SER_PAR_MARK, 3, SER_PAR_SPACE, 4, -1);
    test_int_translated(CONF_serflow, "SerialFlowControl", SER_FLOW_XONXOFF,
                        SER_FLOW_NONE, 0, SER_FLOW_XONXOFF, 1,
                        SER_FLOW_RTSCTS, 2, SER_FLOW_DSRDTR, 3, -1);
    test_str_simple(CONF_supdup_location, "SUPDUPLocation", "The Internet");
    test_int_translated(CONF_supdup_ascii_set, "SUPDUPCharset",
                        SUPDUP_CHARSET_ASCII,
                        SUPDUP_CHARSET_ASCII, 0,
                        SUPDUP_CHARSET_ITS, 1,
                        SUPDUP_CHARSET_WAITS, 2, -1);
    test_bool_simple(CONF_supdup_more, "SUPDUPMoreProcessing", false);
    test_bool_simple(CONF_supdup_scroll, "SUPDUPScrolling", false);
    test_bool_simple(CONF_bksp_is_delete, "BackspaceIsDelete", true);
    test_homeend();
    test_int_translated(CONF_funky_type, "LinuxFunctionKeys", FUNKY_TILDE,
                        FUNKY_TILDE, 0, FUNKY_LINUX, 1, FUNKY_XTERM, 2,
                        FUNKY_VT400, 3, FUNKY_VT100P, 4, FUNKY_SCO, 5,
                        FUNKY_XTERM_216, 6, -1);
    /* KiTTY intentionally defaults to SHARROW_BITMAP (Ctrl+arrow word
     * navigation, the KiTTY 0.76 behaviour) instead of PuTTY's
     * SHARROW_APPLICATION. Keep the product default and make this
     * regression test KiTTY-aware. */
    test_int_translated(CONF_sharrow_type, "ShiftedArrowKeys",
                        SHARROW_BITMAP,
                        SHARROW_APPLICATION, 0, SHARROW_BITMAP, 1, -1);
    test_int_translated(CONF_word_nav_modifier, "WordNavModifier",
                        WORDNAV_ALT,
                        WORDNAV_ALT, 0, WORDNAV_CTRL, 1, WORDNAV_BOTH, 2, -1);
    test_bool_simple(CONF_check_update_startup, "CheckUpdateStartup", true);
    test_bool_simple(CONF_comment_notify, "CommentNotify", true);
    test_str_simple(CONF_window_name, "WindowName", "");
    test_bool_simple(CONF_remember_winpos, "RememberWindowPos", true);
    /* KiTTY file-transfer settings: one protocol and one port per tool. */
    test_int_simple(CONF_winscpprot, "WinSCPProtocol", 1);
    test_int_simple(CONF_kscp_protocol, "KscpProtocol", 1);
    test_int_simple(CONF_filezilla_protocol, "FileZillaProtocol", 1);
    test_str_simple(CONF_kscp_port, "KscpPort", "");
    test_str_simple(CONF_winscp_port, "WinSCPPort", "");
    test_str_simple(CONF_filezilla_port, "FileZillaPort", "");
    test_bool_simple(CONF_kscp_dragdrop, "KscpDragDrop", true);
    test_bool_simple(CONF_kscp_drop_typepath, "KscpDropTypePath", false);
    test_bool_simple(CONF_kitty_graphics, "KittyGraphics", true);   /* KiTTY: inline images */
    test_bool_simple(CONF_no_focus_rep, "NoFocusReporting", false); /* KiTTY: DECSET 1004 */
    test_bool_simple(CONF_iterm_images, "ItermImages", true);       /* KiTTY: iTerm2 images */
    test_bool_simple(CONF_sixel_images, "SixelImages", true);       /* KiTTY: Sixel */
    test_bool_simple(CONF_report_vt220, "ReportVT220", true);       /* KiTTY: DA1 */
    test_bool_simple(CONF_no_applic_c, "NoApplicationCursors", false);
    test_bool_simple(CONF_no_applic_k, "NoApplicationKeys", false);
    test_bool_simple(CONF_no_mouse_rep, "NoMouseReporting", false);
    test_bool_simple(CONF_no_remote_resize, "NoRemoteResize", false);
    test_bool_simple(CONF_no_alt_screen, "NoAltScreen", false);
    test_bool_simple(CONF_no_remote_wintitle, "NoRemoteWinTitle", false);
    test_bool_simple(CONF_no_remote_clearscroll, "NoRemoteClearScroll", false);
    test_bool_simple(CONF_no_dbackspace, "NoDBackspace", false);
    test_bool_simple(CONF_no_remote_charset, "NoRemoteCharset", false);
    /* note we have no test for CONF_remote_qtitle_action because no default */
    test_bool_simple(CONF_app_cursor, "ApplicationCursorKeys", false);
    test_bool_simple(CONF_app_keypad, "ApplicationKeypad", false);
    test_bool_simple(CONF_nethack_keypad, "NetHackKeypad", false);
    test_bool_simple(CONF_telnet_keyboard, "TelnetKey", false);
    test_bool_simple(CONF_telnet_newline, "TelnetRet", true);
    test_bool_simple(CONF_alt_f4, "AltF4", true);
    test_bool_simple(CONF_alt_space, "AltSpace", false);
    test_bool_simple(CONF_alt_only, "AltOnly", false);
    test_int_translated(CONF_localecho, "LocalEcho", AUTO,
                        FORCE_ON, 0, FORCE_OFF, 1, AUTO, 2, -1);
    test_int_translated(CONF_localedit, "LocalEdit", AUTO,
                        FORCE_ON, 0, FORCE_OFF, 1, AUTO, 2, -1);
    test_bool_simple(CONF_alwaysontop, "AlwaysOnTop", false);
    test_bool_simple(CONF_fullscreenonaltenter, "FullScreenOnAltEnter", true);
    test_bool_simple(CONF_copyall, "CopyAllEnabled", true);
    test_bool_simple(CONF_scroll_on_key, "ScrollOnKey", false);
    test_bool_simple(CONF_scroll_on_disp, "ScrollOnDisp", true);
    test_bool_simple(CONF_erase_to_scrollback, "EraseToScrollback", true);
    test_bool_simple(CONF_compose_key, "ComposeKey", false);
    test_bool_simple(CONF_ctrlaltkeys, "CtrlAltKeys", true);
    test_str_simple(CONF_wintitle, "WinTitle", "");
    test_int_simple(CONF_win_title_combine, "WinTitleCombine", 0);
    test_str_simple(CONF_win_icon_title, "WinIconTitle", "");
    test_int_simple(CONF_savelines, "ScrollbackLines", 2000);
    test_bool_simple(CONF_dec_om, "DECOriginMode", false);
    test_bool_simple(CONF_wrap_mode, "AutoWrapMode", true);
    test_bool_simple(CONF_lfhascr, "LFImpliesCR", false);
    test_int_translated(CONF_cursor_type, "CurType", CURSOR_BLOCK,
                        CURSOR_BLOCK, 0, CURSOR_UNDERLINE, 1,
                        CURSOR_VERTICAL_LINE, 2, -1);
    test_bool_simple(CONF_blink_cur, "BlinkCur", false);
    test_int_translated(CONF_beep, "Beep", 1,
                        BELL_DISABLED, 0, BELL_DEFAULT, 1, BELL_VISUAL, 2,
                        BELL_WAVEFILE, 3, BELL_PCSPEAKER, 4, -1);
    test_int_translated(CONF_beep_ind, "BeepInd", 0,
                        B_IND_DISABLED, 0, B_IND_FLASH, 1, B_IND_STEADY, 2, -1);
    test_bool_simple(CONF_bellovl, "BellOverload", true);
    test_int_simple(CONF_bellovl_n, "BellOverloadN", 5);
    test_file_simple(CONF_bell_wavefile, "BellWaveFile");
    test_bool_simple(CONF_scrollbar, "ScrollBar", true);
    test_bool_simple(CONF_scrollbar_in_fullscreen, "ScrollBarFullScreen", false);
    test_int_translated(CONF_resize_action, "LockSize", RESIZE_TERM,
                        RESIZE_TERM, 0, RESIZE_DISABLED, 1, RESIZE_FONT, 2,
                        RESIZE_EITHER, 3, -1);
    test_bool_simple(CONF_bce, "BCE", true);
    test_bool_simple(CONF_blinktext, "BlinkText", false);
    test_bool_simple(CONF_win_name_always, "WinNameAlways", true);
    test_int_simple(CONF_width, "TermWidth", 80);
    test_int_simple(CONF_height, "TermHeight", 24);
    test_font_simple(CONF_font, "Font");
    test_int_translated(CONF_font_quality, "FontQuality", FQ_DEFAULT,
                        FQ_DEFAULT, 0, FQ_ANTIALIASED, 1, FQ_NONANTIALIASED, 2,
                        FQ_CLEARTYPE, 3, -1);
    test_file_simple(CONF_logfilename, "LogFileName");
    test_int_translated(CONF_logtype, "LogType", LGTYP_NONE,
                        LGTYP_NONE, 0, LGTYP_ASCII, 1, LGTYP_DEBUG, 2,
                        LGTYP_PACKETS, 3, LGTYP_SSHRAW, 4, -1);
    /* FIXME: this won't work because -1 is also the terminator, darn */
    test_int_translated(CONF_logxfovr, "LogFileClash", LGXF_ASK,
                        LGXF_OVR, 1, LGXF_APN, 0, LGXF_ASK, -1, -1);
    test_bool_simple(CONF_logflush, "LogFlush", true);
    test_bool_simple(CONF_logheader, "LogHeader", true);
    test_bool_simple(CONF_logomitpass, "SSHLogOmitPasswords", true);
    test_bool_simple(CONF_logomitdata, "SSHLogOmitData", false);
    test_bool_simple(CONF_hide_mouseptr, "HideMousePtr", false);
    test_bool_simple(CONF_sunken_edge, "SunkenEdge", false);
    test_int_simple(CONF_window_border, "WindowBorder", 1);
    test_str_simple(CONF_answerback, "Answerback", "");   /* KiTTY: empty by default */
    test_str_simple(CONF_printer, "Printer", "");
    test_bool_simple(CONF_no_arabicshaping, "DisableArabicShaping", false);
    test_bool_simple(CONF_no_bidi, "DisableBidi", false);
    test_bool_simple(CONF_ansi_colour, "ANSIColour", true);
    test_bool_simple(CONF_xterm_256_colour, "Xterm256Colour", true);
    test_bool_simple(CONF_true_colour, "TrueColour", true);
    test_bool_simple(CONF_system_colour, "UseSystemColours", false);
    test_bool_simple(CONF_try_palette, "TryPalette", false);
    test_int_translated(CONF_mouse_is_xterm, "MouseIsXterm", 0,
                        MOUSE_COMPROMISE, 0, MOUSE_XTERM, 1,
                        MOUSE_WINDOWS, 2, -1);
    test_bool_simple(CONF_rect_select, "RectSelect", false);
    test_bool_simple(CONF_paste_controls, "PasteControls", false);
    test_bool_simple(CONF_rawcnp, "RawCNP", false);
    test_bool_simple(CONF_utf8linedraw, "UTF8linedraw", false);
    test_bool_simple(CONF_rtf_paste, "PasteRTF", false);
    test_bool_simple(CONF_mouse_override, "MouseOverride", true);
    test_bool_simple(CONF_mouseautocopy, "MouseAutocopy", CLIPUI_DEFAULT_AUTOCOPY);
    test_int_translated(CONF_vtmode, "FontVTMode", VT_UNICODE,
                        VT_XWINDOWS, 0,
                        VT_OEMANSI, 1,
                        VT_OEMONLY, 2,
                        VT_POORMAN, 3,
                        VT_UNICODE, 4,
                        -1);
    test_str_simple(CONF_line_codepage, "LineCodePage", "");
    test_bool_simple(CONF_cjk_ambig_wide, "CJKAmbigWide", false);
    test_bool_simple(CONF_utf8_override, "UTF8Override", true);
    test_bool_simple(CONF_xlat_capslockcyr, "CapsLockCyr", false);
    test_bool_simple(CONF_x11_forward, "X11Forward", false);
    test_str_simple(CONF_x11_display, "X11Display", "");
    test_int_translated(CONF_x11_auth, "X11AuthType", X11_MIT,
                        X11_NO_AUTH, 0, X11_MIT, 1, X11_XDM, 2, -1);
    test_file_simple(CONF_xauthfile, "X11AuthFile");
    test_bool_simple(CONF_lport_acceptall, "LocalPortAcceptAll", false);
    test_bool_simple(CONF_rport_acceptall, "RemotePortAcceptAll", false);
    test_bool_simple(CONF_ssh_connection_sharing, "ConnectionSharing", false);
    test_bool_simple(CONF_ssh_connection_sharing_upstream, "ConnectionSharingUpstream", true);
    test_bool_simple(CONF_ssh_connection_sharing_downstream, "ConnectionSharingDownstream", true);
    test_bool_simple(CONF_stamp_utmp, "StampUtmp", true);
    test_bool_simple(CONF_login_shell, "LoginShell", true);
    test_bool_simple(CONF_scrollbar_on_left, "ScrollbarOnLeft", false);
    test_bool_simple(CONF_shadowbold, "ShadowBold", false);
    test_font_simple(CONF_boldfont, "BoldFont");
    test_font_simple(CONF_widefont, "WideFont");
    test_font_simple(CONF_wideboldfont, "WideBoldFont");
    test_int_simple(CONF_shadowboldoffset, "ShadowBoldOffset", 1);
    test_bool_simple(CONF_crhaslf, "CRImpliesLF", false);
    test_str_simple(CONF_winclass, "WindowClass", "");
    test_int_translated(CONF_close_on_exit, "CloseOnExit", AUTO,
                        FORCE_OFF, 0, AUTO, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_proxy_dns, "ProxyDNS", AUTO,
                        FORCE_OFF, 0, AUTO, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_bold_style, "BoldAsColour", AUTO,
                        1, 0, 2, 1, 3, 2, -1);
    test_int_translated(CONF_sshbug_ignore1, "BugIgnore1", AUTO,
                        AUTO, 0, FORCE_OFF, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_sshbug_plainpw1, "BugPlainPW1", AUTO,
                        AUTO, 0, FORCE_OFF, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_sshbug_rsa1, "BugRSA1", AUTO,
                        AUTO, 0, FORCE_OFF, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_sshbug_ignore2, "BugIgnore2", AUTO,
                        AUTO, 0, FORCE_OFF, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_sshbug_derivekey2, "BugDeriveKey2", AUTO,
                        AUTO, 0, FORCE_OFF, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_sshbug_rsapad2, "BugRSAPad2", AUTO,
                        AUTO, 0, FORCE_OFF, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_sshbug_pksessid2, "BugPKSessID2", AUTO,
                        AUTO, 0, FORCE_OFF, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_sshbug_rekey2, "BugRekey2", AUTO,
                        AUTO, 0, FORCE_OFF, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_sshbug_maxpkt2, "BugMaxPkt2", AUTO,
                        AUTO, 0, FORCE_OFF, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_sshbug_oldgex2, "BugOldGex2", AUTO,
                        AUTO, 0, FORCE_OFF, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_sshbug_winadj, "BugWinadj", AUTO,
                        AUTO, 0, FORCE_OFF, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_sshbug_chanreq, "BugChanReq", AUTO,
                        AUTO, 0, FORCE_OFF, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_sshbug_dropstart, "BugDropStart", FORCE_OFF,
                        FORCE_OFF, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_sshbug_filter_kexinit, "BugFilterKexinit", FORCE_OFF,
                        FORCE_OFF, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_sshbug_rsa_sha2_cert_userauth, "BugRSASHA2CertUserauth", AUTO,
                        AUTO, 0, FORCE_OFF, 1, FORCE_ON, 2, -1);
    test_int_translated(CONF_proxy_type, "ProxyMethod", PROXY_NONE,
                        PROXY_NONE, 0, PROXY_SOCKS4, 1, PROXY_SOCKS5, 2,
                        PROXY_HTTP, 3, PROXY_TELNET, 4, PROXY_CMD, 5,
                        PROXY_SSH_TCPIP, 6, PROXY_SSH_EXEC, 7,
                        PROXY_SSH_SUBSYSTEM, 8, -1);
    test_int_translated_load_legacy(
        CONF_proxy_type, "ProxyType", NULL, PROXY_NONE,
        PROXY_HTTP, 1, PROXY_SOCKS5, 2, PROXY_TELNET, 3, PROXY_CMD, 4, -1);
    test_int_translated_load_legacy(
        CONF_proxy_type, "ProxyType", load_prepare_socks4, PROXY_NONE,
        PROXY_HTTP, 1, PROXY_SOCKS4, 2, PROXY_TELNET, 3, PROXY_CMD, 4, -1);
    test_int_translated(CONF_remote_qtitle_action, "RemoteQTitleAction", TITLE_EMPTY,
                        TITLE_NONE, 0, TITLE_EMPTY, 1, TITLE_REAL, 2,
                        TITLE_FULL, 3, -1);
    test_int_translated_load_legacy(
        CONF_remote_qtitle_action, "NoRemoteQTitle", NULL, TITLE_EMPTY,
        TITLE_REAL, 0, TITLE_EMPTY, 1, -1);
}

void test_conf_key_info(void)
{
    struct test_data {
        const char *name;
        bool got_value_type : 1;
        bool got_subkey_type : 1;
        bool got_default : 1;
        bool got_default_int : 1;
        bool got_default_str : 1;
        bool got_default_bool : 1;
        bool got_save_keyword : 1;
        bool got_storage_enum : 1;
        bool save_custom : 1;
        bool load_custom : 1;
        bool not_saved : 1;
    };

#define CONF_OPTION(id, ...) { .name = "CONF_" #id, __VA_ARGS__ },
#define VALUE_TYPE(x) .got_value_type = true
#define SUBKEY_TYPE(x) .got_subkey_type = true
#define DEFAULT_INT(x) .got_default_int = true, .got_default = true
#define DEFAULT_STR(x) .got_default_str = true, .got_default = true
#define DEFAULT_BOOL(x) .got_default_bool = true, .got_default = true
#define SAVE_KEYWORD(x) .got_save_keyword = true
#define STORAGE_ENUM(x) .got_storage_enum = true
#define SAVE_CUSTOM .save_custom = true
#define LOAD_CUSTOM .load_custom = true
#define NOT_SAVED .not_saved = true

    static const struct test_data conf_key_test_data[] = {
        #include "conf.h"
    };

    for (size_t key = 0; key < N_CONFIG_OPTIONS; key++) {
        const ConfKeyInfo *info = &conf_key_info[key];
        const struct test_data *td = &conf_key_test_data[key];

        if (!td->got_value_type) {
            fprintf(stderr, "%s: no value type\n", td->name);
            nfails++;
        }

        if (td->got_default && info->subkey_type != CONF_TYPE_NONE) {
            fprintf(stderr, "%s: is a mapping but has a default\n", td->name);
            nfails++;
        }

        if ((td->got_default_int && info->value_type != CONF_TYPE_INT) ||
            (td->got_default_str &&
             (info->value_type != CONF_TYPE_STR &&
              info->value_type != CONF_TYPE_STR_AMBI &&
              info->value_type != CONF_TYPE_UTF8)) ||
            (td->got_default_bool && info->value_type != CONF_TYPE_BOOL)) {
            fprintf(stderr, "%s: default doesn't match type\n", td->name);
            nfails++;
        }

        if (td->got_storage_enum && info->value_type != CONF_TYPE_INT) {
            fprintf(stderr, "%s: has STORAGE_ENUM but isn't an int\n",
                    td->name);
            nfails++;
        }

        if (td->not_saved) {
            if (!td->got_default && info->subkey_type == CONF_TYPE_NONE) {
                fprintf(stderr, "%s: simple unsaved setting but has no "
                        "default\n", td->name);
                nfails++;
            }

            if (td->got_save_keyword) {
                fprintf(stderr, "%s: not saved but has SAVE_KEYWORD\n",
                        td->name);
                nfails++;
            }

            if (td->save_custom) {
                fprintf(stderr, "%s: not saved but has SAVE_CUSTOM\n",
                        td->name);
                nfails++;
            }

            if (td->load_custom) {
                fprintf(stderr, "%s: not saved but has LOAD_CUSTOM\n",
                        td->name);
                nfails++;
            }

            if (td->got_storage_enum) {
                fprintf(stderr, "%s: not saved but has STORAGE_ENUM\n",
                        td->name);
                nfails++;
            }

        } else {
            if (td->load_custom && td->save_custom) {
                if (td->got_save_keyword) {
                    fprintf(stderr, "%s: no automatic save or load but has "
                            "SAVE_KEYWORD\n", td->name);
                    nfails++;
                }

                if (td->got_storage_enum) {
                    fprintf(stderr, "%s: no automatic save or load but has "
                            "STORAGE_ENUM\n", td->name);
                    nfails++;
                }
            } else {
                if (!td->got_save_keyword) {
                    fprintf(stderr, "%s: missing SAVE_KEYWORD\n", td->name);
                    nfails++;
                }
            }
        }
    }
}

/* A password loaded from the store, and a plain one sealed in a Conf: no
 * plain copy is freed uncleared on the way (settings.c gpps,
 * kitty_pw_seal_all). */
static void test_password_wiped(void)
{
    static const char secret[] = "QAsealSECRET-7f3a91";
    Conf *conf = conf_new();
    do_defaults(NULL, conf);

    settings_r sr = {
        .n = 1,
        .si[0].key = "ProxyPassword",
        .si[0].type = SAVE_S,
    };
    snprintf(sr.si[0].sval, sizeof(sr.si[0].sval), "%s", secret);
    qa_watch = secret;
    qa_freed_plain = 0;
    load_open_settings(&sr, conf);
    if (qa_freed_plain) {
        printf("fail test_password_wiped: loading ProxyPassword freed %d "
               "block(s) still holding the password\n", qa_freed_plain);
        nfails++;
    }

    conf_set_str(conf, CONF_password, secret);   /* plain, as before a seal */
    qa_freed_plain = 0;
    kitty_pw_seal_all(conf);
    if (qa_freed_plain) {
        printf("fail test_password_wiped: kitty_pw_seal_all freed %d "
               "block(s) still holding the password\n", qa_freed_plain);
        nfails++;
    }
    qa_watch = NULL;
    conf_free(conf);
}

/*
 * KiTTY 0.85.1.24: the SHA-1 and CBC algorithms split out of five list
 * entries are anchored directly below WARN (settings.c kexnames, hknames,
 * ciphernames). A saved list keeps every entry it holds where it is and
 * gains the new entries below WARN. A list never saved gets the new default
 * order. Each case loads a saved string (NULL = nothing saved) and checks
 * the whole list.
 */
static void check_list(const char *what, const char *key, const char *saved,
                       int confkey, int max, const int *want, int nwant)
{
    Conf *conf = conf_new();
    settings_r sr = { .n = 0 };
    int i;

    if (saved) {
        sr.n = 1;
        sr.si[0].key = key;
        sr.si[0].type = SAVE_S;
        snprintf(sr.si[0].sval, sizeof(sr.si[0].sval), "%s", saved);
    }
    load_open_settings(&sr, conf);
    if (nwant != max) {
        printf("fail test_algorithm_lists %s: %d expected entries, the list "
               "holds %d\n", what, nwant, max);
        nfails++;
    } else {
        for (i = 0; i < max; i++)
            if (conf_get_int_int(conf, confkey, i) != want[i])
                break;
        if (i < max) {
            printf("fail test_algorithm_lists %s: entry %d is %d, expected "
                   "%d, list:", what, i, conf_get_int_int(conf, confkey, i),
                   want[i]);
            for (i = 0; i < max; i++)
                printf(" %d", conf_get_int_int(conf, confkey, i));
            printf("\n");
            nfails++;
        }
    }
    conf_free(conf);
}

static void test_algorithm_lists(void)
{
    /* nothing saved: the new default order */
    /* group 14 and RSA below WARN (112 bits), each SHA-1 form after them */
    static const int kex_default[] = {
        KEX_MLKEM1024_NIST_HYBRID, KEX_MLKEM_25519_HYBRID, KEX_NTRU_HYBRID, KEX_MLKEM_NIST_HYBRID,
        KEX_ECDH, KEX_ECDH_P384, KEX_ECDH_P521, KEX_ECDH_CURVE25519, KEX_ECDH_P256, KEX_DHGEX, KEX_DHGROUP18, KEX_DHGROUP17, KEX_DHGROUP16,
        KEX_DHGROUP15, KEX_WARN, KEX_DHGROUP14, KEX_RSA,
        KEX_DHGEX_SHA1, KEX_DHGROUP14_SHA1, KEX_RSA1024_SHA1, KEX_DHGROUP1,
    };
    /* 0.85.1.23's default as a session saved it: the unchanged default
     * list, read as the current default */
    static const int kex_saved_default[] = {
        KEX_MLKEM1024_NIST_HYBRID, KEX_MLKEM_25519_HYBRID, KEX_NTRU_HYBRID, KEX_MLKEM_NIST_HYBRID,
        KEX_ECDH, KEX_ECDH_P384, KEX_ECDH_P521, KEX_ECDH_CURVE25519, KEX_ECDH_P256, KEX_DHGEX, KEX_DHGROUP18, KEX_DHGROUP17, KEX_DHGROUP16,
        KEX_DHGROUP15, KEX_WARN, KEX_DHGROUP14, KEX_RSA,
        KEX_DHGEX_SHA1, KEX_DHGROUP14_SHA1, KEX_RSA1024_SHA1, KEX_DHGROUP1,
    };
    /* a reordered list with WARN near the top */
    /* a reordered list with WARN near the top: dh-gex, group 14 and rsa
     * sit below it, so each SHA-1 form goes directly after its parent */
    static const int kex_saved_reordered[] = {
        KEX_ECDH, KEX_ECDH_P384, KEX_ECDH_P521, KEX_ECDH_CURVE25519, KEX_ECDH_P256, KEX_WARN, KEX_DHGROUP1, KEX_NTRU_HYBRID,
        KEX_MLKEM_25519_HYBRID, KEX_MLKEM_NIST_HYBRID,
        KEX_MLKEM1024_NIST_HYBRID, KEX_DHGEX, KEX_DHGEX_SHA1, KEX_DHGROUP18, KEX_DHGROUP17, KEX_DHGROUP16,
        KEX_DHGROUP15, KEX_DHGROUP14, KEX_DHGROUP14_SHA1, KEX_RSA,
        KEX_RSA1024_SHA1,
    };
    /* every entry listed but the three SHA-1 forms and ML-KEM-1024, the
     * parents below WARN */
    static const int kex_saved_parents_below[] = {
        KEX_MLKEM1024_NIST_HYBRID, KEX_MLKEM_25519_HYBRID, KEX_NTRU_HYBRID, KEX_MLKEM_NIST_HYBRID,
        KEX_ECDH, KEX_ECDH_P384, KEX_ECDH_P521, KEX_ECDH_CURVE25519, KEX_ECDH_P256, KEX_DHGROUP18, KEX_DHGROUP17, KEX_DHGROUP16,
        KEX_DHGROUP15, KEX_WARN, KEX_DHGEX, KEX_DHGEX_SHA1, KEX_DHGROUP14,
        KEX_DHGROUP14_SHA1, KEX_RSA, KEX_RSA1024_SHA1, KEX_DHGROUP1,
    };
    static const int kex_saved_mlkem_nist_below[] = {
        KEX_MLKEM_25519_HYBRID, KEX_NTRU_HYBRID, KEX_ECDH, KEX_ECDH_P384, KEX_ECDH_P521, KEX_ECDH_CURVE25519, KEX_ECDH_P256, KEX_DHGEX,
        KEX_DHGROUP18, KEX_DHGROUP17, KEX_DHGROUP16, KEX_DHGROUP15,
        KEX_DHGROUP14, KEX_RSA, KEX_WARN, KEX_DHGEX_SHA1,
        KEX_DHGROUP14_SHA1, KEX_RSA1024_SHA1, KEX_MLKEM_NIST_HYBRID,
        KEX_MLKEM1024_NIST_HYBRID, KEX_DHGROUP1,
    };
    static const int kex_saved_mlkem1024_below[] = {
        KEX_MLKEM_25519_HYBRID, KEX_NTRU_HYBRID, KEX_MLKEM_NIST_HYBRID,
        KEX_ECDH, KEX_ECDH_P384, KEX_ECDH_P521, KEX_ECDH_CURVE25519, KEX_ECDH_P256, KEX_DHGEX, KEX_DHGROUP18, KEX_DHGROUP17, KEX_DHGROUP16,
        KEX_DHGROUP15, KEX_DHGROUP14, KEX_RSA, KEX_WARN,
        KEX_DHGEX_SHA1, KEX_DHGROUP14_SHA1, KEX_RSA1024_SHA1,
        KEX_MLKEM1024_NIST_HYBRID, KEX_DHGROUP1,
    };
    /* a new list: Ed448, ML-DSA, ECDSA P-384/P-521, Ed25519, P-256, RSA */
    static const int hk_default[] = {
        HK_ED448, HK_MLDSA44_ED25519, HK_MLDSA87_P384,
        HK_MLDSA44_ED25519_OPENSSH, HK_ECDSA, HK_ECDSA_P521, HK_ED25519, HK_ECDSA_P256,
        HK_RSA, HK_RSA_SHA256, HK_WARN, HK_RSA_SHA1, HK_DSA,
    };
    /* the ML-DSA names: all three directly above WARN in a saved list.
     * ecdsa-p256 directly after ecdsa, above or below WARN */
    /* 0.85.1.23's default as saved: DSA stays above WARN */
    static const int hk_saved_default[] = {
        HK_ED448, HK_ED25519, HK_ECDSA, HK_ECDSA_P521, HK_ECDSA_P256, HK_RSA, HK_RSA_SHA256, HK_DSA, HK_MLDSA44_ED25519,
        HK_MLDSA87_P384, HK_MLDSA44_ED25519_OPENSSH, HK_WARN, HK_RSA_SHA1,
    };
    static const int hk_saved_reordered[] = {
        HK_RSA, HK_RSA_SHA256, HK_DSA, HK_MLDSA44_ED25519, HK_MLDSA87_P384, HK_MLDSA44_ED25519_OPENSSH,
        HK_WARN, HK_RSA_SHA1, HK_ED25519, HK_ED448,
        HK_ECDSA, HK_ECDSA_P521, HK_ECDSA_P256,
    };
    /* rsa-sha1 in the saved list, below the line: kept where it is */
    static const int hk_saved_rsa_below[] = {
        HK_ED448, HK_ED25519, HK_ECDSA, HK_ECDSA_P521, HK_ECDSA_P256, HK_MLDSA44_ED25519, HK_MLDSA87_P384,
        HK_MLDSA44_ED25519_OPENSSH, HK_WARN, HK_RSA_SHA1, HK_RSA, HK_RSA_SHA256, HK_DSA,
    };
    /* rsa below the line in a 0.85.1.23 list (no rsa-sha1 yet): the new
     * rsa-sha1 goes directly after rsa, not ahead of it */
    static const int hk_saved_rsa_below_old[] = {
        HK_ED448, HK_ED25519, HK_ECDSA, HK_ECDSA_P521, HK_ECDSA_P256, HK_MLDSA44_ED25519, HK_MLDSA87_P384,
        HK_MLDSA44_ED25519_OPENSSH, HK_WARN, HK_RSA, HK_RSA_SHA256, HK_RSA_SHA1, HK_DSA,
    };
    /* rsa-sha1 moved above the line: the ML-DSA names still come in
     * directly above WARN */
    static const int hk_saved_sha1_above[] = {
        HK_ED448, HK_ED25519, HK_ECDSA, HK_ECDSA_P521, HK_ECDSA_P256, HK_RSA, HK_RSA_SHA256, HK_RSA_SHA1,
        HK_MLDSA44_ED25519, HK_MLDSA87_P384, HK_MLDSA44_ED25519_OPENSSH,
        HK_WARN, HK_DSA,
    };
    /* ecdsa-p256 in the saved list, below the line: kept there */
    static const int hk_saved_p256_below[] = {
        HK_ED448, HK_ED25519, HK_ECDSA, HK_ECDSA_P521, HK_RSA, HK_RSA_SHA256, HK_MLDSA44_ED25519,
        HK_MLDSA87_P384, HK_MLDSA44_ED25519_OPENSSH, HK_WARN, HK_RSA_SHA1,
        HK_ECDSA_P256, HK_DSA,
    };
    /* ecdsa-p521 and rsa-sha256 in the saved list, below the line: kept
     * there. ecdh-p256 the same in the KEX list. */
    static const int hk_saved_split_below[] = {
        HK_ED448, HK_ED25519, HK_ECDSA, HK_ECDSA_P256, HK_RSA,
        HK_MLDSA44_ED25519, HK_MLDSA87_P384, HK_MLDSA44_ED25519_OPENSSH,
        HK_WARN, HK_ECDSA_P521, HK_RSA_SHA256, HK_RSA_SHA1, HK_DSA,
    };
    static const int kex_saved_p256_below[] = {
        KEX_MLKEM1024_NIST_HYBRID, KEX_MLKEM_25519_HYBRID, KEX_NTRU_HYBRID,
        KEX_MLKEM_NIST_HYBRID, KEX_ECDH, KEX_ECDH_P384, KEX_ECDH_P521,
        KEX_ECDH_CURVE25519, KEX_DHGEX, KEX_DHGROUP18, KEX_DHGROUP17,
        KEX_DHGROUP16, KEX_DHGROUP15, KEX_DHGROUP14, KEX_RSA, KEX_WARN,
        KEX_ECDH_P256, KEX_DHGEX_SHA1, KEX_DHGROUP14_SHA1, KEX_RSA1024_SHA1,
        KEX_DHGROUP1,
    };
    static const int cipher_default[] = {
        CIPHER_AESGCM, CIPHER_AES, CIPHER_CHACHA20, CIPHER_WARN,
        CIPHER_AESCBC, CIPHER_3DES, CIPHER_DES, CIPHER_BLOWFISH,
        CIPHER_ARCFOUR,
    };
    /* 0.85.1.23's default as saved: 3DES stays above WARN */
    static const int cipher_saved_default[] = {
        CIPHER_AES, CIPHER_CHACHA20, CIPHER_AESGCM, CIPHER_3DES, CIPHER_WARN,
        CIPHER_AESCBC, CIPHER_DES, CIPHER_BLOWFISH, CIPHER_ARCFOUR,
    };
    /* aes below WARN: aes-cbc goes directly after it */
    static const int cipher_saved_reordered[] = {
        CIPHER_CHACHA20, CIPHER_WARN, CIPHER_AES, CIPHER_AESCBC,
        CIPHER_AESGCM, CIPHER_3DES, CIPHER_DES, CIPHER_BLOWFISH,
        CIPHER_ARCFOUR,
    };

    /* KiTTY: the MAC list (session key MAC, new in 0.85.1.24): nothing
     * saved gives the default, a saved list keeps its order */
    static const int mac_default[] = {
        MAC_HMAC_SHA256, MAC_HMAC_SHA512, MAC_HMAC_SHA1, MAC_WARN,
        MAC_HMAC_SHA1_96, MAC_HMAC_MD5,
    };
    static const int mac_saved[] = {
        MAC_HMAC_SHA512, MAC_WARN, MAC_HMAC_SHA256, MAC_HMAC_SHA1,
        MAC_HMAC_SHA1_96, MAC_HMAC_MD5,
    };
    check_list("MAC default", "MAC", NULL, CONF_ssh_maclist, MAC_MAX,
               mac_default, lenof(mac_default));
    check_list("MAC saved", "MAC",
               "hmac-sha2-512,WARN,hmac-sha2-256,hmac-sha1,hmac-sha1-96,hmac-md5",
               CONF_ssh_maclist, MAC_MAX, mac_saved, lenof(mac_saved));
    check_list("KEX default", "KEX", NULL, CONF_ssh_kexlist, KEX_MAX,
               kex_default, lenof(kex_default));
    check_list("KEX saved 0.85.1.23 default", "KEX",
               "ntru-curve25519,mlkem-curve25519,mlkem-nist,ecdh,dh-gex-sha1,"
               "dh-group18-sha512,dh-group17-sha512,dh-group16-sha512,"
               "dh-group15-sha512,dh-group14-sha1,rsa,WARN,dh-group1-sha1",
               CONF_ssh_kexlist, KEX_MAX,
               kex_saved_default, lenof(kex_saved_default));
    check_list("KEX saved reordered", "KEX",
               "ecdh,WARN,dh-group1-sha1,ntru-curve25519,mlkem-curve25519,"
               "mlkem-nist,dh-gex-sha1,dh-group18-sha512,dh-group17-sha512,"
               "dh-group16-sha512,dh-group15-sha512,dh-group14-sha1,rsa",
               CONF_ssh_kexlist, KEX_MAX,
               kex_saved_reordered, lenof(kex_saved_reordered));
    /* mlkem-nist below WARN in a saved list: ML-KEM-1024 goes directly
     * after it, not to the top */
    check_list("KEX saved, mlkem-nist below WARN", "KEX",
               "mlkem-curve25519,ntru-curve25519,ecdh,dh-gex-sha1,"
               "dh-group18-sha512,dh-group17-sha512,dh-group16-sha512,"
               "dh-group15-sha512,dh-group14-sha1,rsa,WARN,mlkem-nist,"
               "dh-group1-sha1",
               CONF_ssh_kexlist, KEX_MAX,
               kex_saved_mlkem_nist_below, lenof(kex_saved_mlkem_nist_below));
    /* ML-KEM-1024 saved below WARN: kept where it is */
    check_list("KEX saved, ML-KEM-1024 below WARN", "KEX",
               "mlkem-curve25519,ntru-curve25519,mlkem-nist,ecdh,dh-gex-sha1,"
               "dh-group18-sha512,dh-group17-sha512,dh-group16-sha512,"
               "dh-group15-sha512,dh-group14-sha1,rsa,WARN,mlkem1024-nist,"
               "dh-group1-sha1",
               CONF_ssh_kexlist, KEX_MAX,
               kex_saved_mlkem1024_below, lenof(kex_saved_mlkem1024_below));
    check_list("KEX saved, the SHA-1 parents below WARN", "KEX",
               "mlkem-curve25519,ntru-curve25519,mlkem-nist,ecdh,"
               "dh-group18-sha512,dh-group17-sha512,dh-group16-sha512,"
               "dh-group15-sha512,WARN,dh-gex-sha1,dh-group14-sha1,rsa,"
               "dh-group1-sha1",
               CONF_ssh_kexlist, KEX_MAX,
               kex_saved_parents_below, lenof(kex_saved_parents_below));
    check_list("HostKey default", "HostKey", NULL, CONF_ssh_hklist, HK_MAX,
               hk_default, lenof(hk_default));
    check_list("HostKey saved 0.85.1.23 default", "HostKey",
               "ed448,ed25519,ecdsa,rsa,dsa,WARN", CONF_ssh_hklist, HK_MAX,
               hk_saved_default, lenof(hk_saved_default));
    check_list("HostKey saved reordered", "HostKey",
               "rsa,dsa,WARN,ed25519,ed448,ecdsa", CONF_ssh_hklist, HK_MAX,
               hk_saved_reordered, lenof(hk_saved_reordered));
    check_list("HostKey saved, rsa below WARN", "HostKey",
               "ed448,ed25519,ecdsa,WARN,rsa-sha1,rsa,dsa", CONF_ssh_hklist,
               HK_MAX, hk_saved_rsa_below, lenof(hk_saved_rsa_below));
    check_list("HostKey saved 0.85.1.23, rsa below WARN", "HostKey",
               "ed448,ed25519,ecdsa,WARN,rsa,dsa", CONF_ssh_hklist, HK_MAX,
               hk_saved_rsa_below_old, lenof(hk_saved_rsa_below_old));
    check_list("HostKey saved, ecdsa-p256 below WARN", "HostKey",
               "ed448,ed25519,ecdsa,rsa,WARN,ecdsa-p256,dsa", CONF_ssh_hklist,
               HK_MAX, hk_saved_p256_below, lenof(hk_saved_p256_below));
    check_list("HostKey saved, rsa-sha1 above WARN", "HostKey",
               "ed448,ed25519,ecdsa,rsa,rsa-sha1,WARN,dsa", CONF_ssh_hklist,
               HK_MAX, hk_saved_sha1_above, lenof(hk_saved_sha1_above));
    check_list("HostKey saved, ecdsa-p521 and rsa-sha256 below WARN",
               "HostKey", "ed448,ed25519,ecdsa,ecdsa-p256,rsa,WARN,"
               "ecdsa-p521,rsa-sha256,rsa-sha1,dsa", CONF_ssh_hklist, HK_MAX,
               hk_saved_split_below, lenof(hk_saved_split_below));
    check_list("KEX saved, ecdh-p256 below WARN", "KEX",
               "mlkem1024-nist,mlkem-curve25519,ntru-curve25519,mlkem-nist,"
               "ecdh,ecdh-p384,ecdh-p521,ecdh-curve25519,dh-gex-sha1,"
               "dh-group18-sha512,dh-group17-sha512,dh-group16-sha512,"
               "dh-group15-sha512,dh-group14-sha1,rsa,WARN,ecdh-p256,"
               "dh-gex-legacy-sha1,"
               "dh-group14-legacy-sha1,rsa1024-sha1,dh-group1-sha1",
               CONF_ssh_kexlist, KEX_MAX,
               kex_saved_p256_below, lenof(kex_saved_p256_below));
    check_list("Cipher default", "Cipher", NULL, CONF_ssh_cipherlist,
               CIPHER_MAX, cipher_default, lenof(cipher_default));
    check_list("Cipher saved 0.85.1.23 default", "Cipher",
               "aes,chacha20,aesgcm,3des,WARN,des,blowfish,arcfour",
               CONF_ssh_cipherlist, CIPHER_MAX,
               cipher_saved_default, lenof(cipher_saved_default));
    check_list("Cipher saved reordered", "Cipher",
               "chacha20,WARN,aes,aesgcm,3des,des,blowfish,arcfour",
               CONF_ssh_cipherlist, CIPHER_MAX,
               cipher_saved_reordered, lenof(cipher_saved_reordered));
}

int main(void)
{
    test_conf_key_info();
    test_simple();
    test_long_int_lists();
    test_password_wiped();
    test_algorithm_lists();
    return nfails != 0;
}
