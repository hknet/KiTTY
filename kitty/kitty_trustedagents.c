/*
 * kitty_trustedagents.c - the trusted agents list. See kitty_trustedagents.h.
 */
#include "putty.h"
#include "ssh.h"                    /* ssh_sha256 */
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "kitty_trustedagents.h"
#include "kitty_globalsettings.h"   /* kitty_settings_trusted_each */
#include "kitty_renameguard.h"      /* kitty_signature_reading_ex, KG_SIG_* */
#include "kitty_oldwin.h"           /* kitty_api_from */
#include "kitty_selfcheck.h"        /* kitty_selfcheck_file */
#include "kitty_text.h"             /* KT_TA_CONFIRM_FMT */
#include "kitty_buildlabel.h"       /* KITTY_TEST_BUILD_LABEL: the test door */

/* OriginalFilename of the version resource: the first translation, then
 * the usual US English ones. "" when there is none. */
typedef DWORD (WINAPI *kta_verinfosize_t)(LPCSTR, LPDWORD);
typedef BOOL (WINAPI *kta_verinfo_t)(LPCSTR, DWORD, DWORD, LPVOID);
typedef BOOL (WINAPI *kta_verquery_t)(LPCVOID, LPCSTR, LPVOID *, PUINT);

static void kta_original_name(const char *path, char *out, size_t outsz)
{
    static const char *const fallback[] = { "040904b0", "040904e4", "000004b0" };
    /* version.dll by name: the console tools link no version library */
    HMODULE ver = LoadLibraryA("version.dll");
    kta_verinfosize_t p_size;
    kta_verinfo_t p_info;
    kta_verquery_t p_query;
    DWORD dummy, sz;
    void *buf;
    char q[64];
    char *val = NULL;
    UINT len = 0;
    size_t i;
    out[0] = '\0';
    if (!ver)
        return;
    p_size = (kta_verinfosize_t)kitty_api_from(ver, "version.dll",
        "GetFileVersionInfoSizeA", KITTY_API_OPTIONAL, "the trusted agents list");
    p_info = (kta_verinfo_t)kitty_api_from(ver, "version.dll",
        "GetFileVersionInfoA", KITTY_API_OPTIONAL, "the trusted agents list");
    p_query = (kta_verquery_t)kitty_api_from(ver, "version.dll",
        "VerQueryValueA", KITTY_API_OPTIONAL, "the trusted agents list");
    if (!p_size || !p_info || !p_query ||
        (sz = p_size(path, &dummy)) == 0 || (buf = malloc(sz)) == NULL) {
        FreeLibrary(ver);
        return;
    }
    if (p_info(path, 0, sz, buf)) {
        struct { WORD lang, cp; } *tr = NULL;
        UINT trlen = 0;
        if (p_query(buf, "\\VarFileInfo\\Translation", (void **)&tr,
                           &trlen) && tr && trlen >= sizeof(*tr)) {
            snprintf(q, sizeof(q), "\\StringFileInfo\\%04x%04x\\OriginalFilename",
                     tr->lang, tr->cp);
            if (!p_query(buf, q, (void **)&val, &len) || !val || !len)
                val = NULL;
        }
        for (i = 0; !val && i < lenof(fallback); i++) {
            snprintf(q, sizeof(q), "\\StringFileInfo\\%s\\OriginalFilename",
                     fallback[i]);
            if (!p_query(buf, q, (void **)&val, &len) || !val || !len)
                val = NULL;
        }
        if (val) {
            strncpy(out, val, outsz - 1);
            out[outsz - 1] = '\0';
        }
    }
    free(buf);
    FreeLibrary(ver);
}

/* The file's SHA-256 as lower-case hex. 1 done, 0 unreadable. */
static int kta_sha256(const char *path, char *hex)
{
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
                           NULL, OPEN_EXISTING, 0, NULL);
    unsigned char buf[16384], d[32];
    DWORD n;
    ssh_hash *h;
    int i, ok = 1;
    if (f == INVALID_HANDLE_VALUE)
        return 0;
    h = ssh_hash_new(&ssh_sha256);
    for (;;) {
        if (!ReadFile(f, buf, sizeof(buf), &n, NULL)) {
            ok = 0;
            break;
        }
        if (n == 0)
            break;
        put_data(h, buf, n);
    }
    CloseHandle(f);
    ssh_hash_final(h, d);
    if (!ok)
        return 0;
    for (i = 0; i < 32; i++)
        sprintf(hex + 2 * i, "%02x", d[i]);
    return 1;
}

int kitty_program_identify(const char *path, int want_hash,
                           struct kitty_program_id *id)
{
    const char *base;
    DWORD attr;
    memset(id, 0, sizeof(*id));
    attr = GetFileAttributesA(path);
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_DIRECTORY))
        return 0;
    id->reading = kitty_signature_reading_ex(path, id->signer, sizeof(id->signer),
                                             id->issuer, sizeof(id->issuer));
    if (id->reading != KG_SIG_OTHER && id->reading != KG_SIG_OURS)
        id->signer[0] = id->issuer[0] = '\0';
    kta_original_name(path, id->original, sizeof(id->original));
    base = strrchr(path, '\\');
    base = base ? base + 1 : path;
    strncpy(id->file, base, sizeof(id->file) - 1);
    if (want_hash && !kta_sha256(path, id->sha256))
        return 0;
    return 1;
}

int kitty_trust_has_role(const char *roles, const char *role)
{
    size_t rl = strlen(role);
    const char *p = roles;
    while (p && *p) {
        const char *e;
        while (*p == ',' || *p == ' ')
            p++;
        e = p;
        while (*e && *e != ',' && *e != ' ')
            e++;
        if ((size_t)(e - p) == rl && !strnicmp(p, role, rl))
            return 1;
        p = e;
    }
    return 0;
}

/* leading and trailing blanks off, in place */
static char *kta_trim(char *s)
{
    char *e;
    while (*s == ' ' || *s == '\t')
        s++;
    e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t'))
        *--e = '\0';
    return s;
}

int kitty_trust_entry_split(char *buf, struct kitty_trust_fields *f)
{
    char *p[4];
    char *c;
    int i;
    p[0] = buf;
    for (i = 1; i < 4; i++) {
        if ((c = strchr(p[i - 1], '|')) == NULL)
            return 0;
        *c = '\0';
        p[i] = c + 1;
    }
    if (strchr(p[3], '|'))
        return 0;
    f->roles = kta_trim(p[0]);
    f->signer = kta_trim(p[1]);
    f->issuer = kta_trim(p[2]);
    p[3] = kta_trim(p[3]);
    f->kind = p[3];
    f->name = "";
    if (*p[3]) {
        if ((c = strchr(p[3], ':')) == NULL)
            return 0;
        *c = '\0';
        f->kind = kta_trim(p[3]);
        f->name = kta_trim(c + 1);
        if (!*f->name)
            return 0;
    }
    if (!*f->roles)
        return 0;
    if (!stricmp(f->kind, "sha256"))
        return strlen(f->name) == 64;
    if (!*f->signer || !*f->issuer)
        return 0;
    return !*f->kind || !stricmp(f->kind, "original") || !stricmp(f->kind, "file");
}

struct kta_match_ctx {
    struct kitty_program_id *id;
    const char *path;
    const char *role;
    char *entry;
    int src;
};

/* one entry against the program: 1 a match */
static int kta_match_one(const char *entry, int src, void *vctx)
{
    struct kta_match_ctx *c = (struct kta_match_ctx *)vctx;
    struct kitty_trust_fields f;
    char *buf = dupstr(entry);
    int hit = 0;
    if (!kitty_trust_entry_split(buf, &f) || !kitty_trust_has_role(f.roles, c->role)) {
        sfree(buf);
        return 0;
    }
    if (!stricmp(f.kind, "sha256")) {
        if (!c->id->sha256[0] && c->path)
            kta_sha256(c->path, c->id->sha256);
        hit = c->id->sha256[0] && !stricmp(c->id->sha256, f.name);
    } else if (c->id->reading == KG_SIG_OTHER &&
               !stricmp(c->id->signer, f.signer) &&
               !stricmp(c->id->issuer, f.issuer)) {
        if (!*f.kind)
            hit = 1;
        else if (!stricmp(f.kind, "original"))
            hit = c->id->original[0] && !stricmp(c->id->original, f.name);
        else
            hit = !stricmp(c->id->file, f.name);
    }
    sfree(buf);
    if (hit) {
        c->entry = dupstr(entry);
        c->src = src;
    }
    return hit;
}

int kitty_trust_match(struct kitty_program_id *id, const char *path,
                      const char *role, char **entry, int *src)
{
    struct kta_match_ctx c;
    c.id = id;
    c.path = path;
    c.role = role;
    c.entry = NULL;
    c.src = 0;
    if (entry) *entry = NULL;
    if (src) *src = 0;
    if (!kitty_settings_trusted_each(kta_match_one, &c))
        return 0;
    if (entry) *entry = c.entry; else sfree(c.entry);
    if (src) *src = c.src;
    return 1;
}

char *kitty_trust_entry_for(struct kitty_program_id *id, const char *path,
                            const char *role)
{
    if (id->reading == KG_SIG_OTHER && id->signer[0] && id->issuer[0]) {
        if (id->original[0])
            return dupprintf("%s|%s|%s|original:%s", role, id->signer,
                             id->issuer, id->original);
        return dupprintf("%s|%s|%s|file:%s", role, id->signer, id->issuer,
                         id->file);
    }
    /* a modified signature is no program to trust; ours needs no entry */
    if (id->reading == KG_SIG_MODIFIED || id->reading == KG_SIG_OURS)
        return NULL;
    if (!id->sha256[0] && (!path || !kta_sha256(path, id->sha256)))
        return NULL;
    return dupprintf("%s|||sha256:%s", role, id->sha256);
}

int kitty_program_is_ours(const char *path)
{
    char reason[64];
    if (kitty_signature_reading(path, NULL, 0) == KG_SIG_OURS)
        return 1;
    return kitty_selfcheck_file(path, reason, sizeof(reason), NULL, 0) == 0;
}

int kitty_trust_ask(const char *text, const char *caption)
{
    int answer = 0;
#ifdef KITTY_TEST_BUILD_LABEL
    char v[8];
    DWORD n = GetEnvironmentVariableA("KITTY_TEST_TRUSTAGENT_ANSWER", v,
                                      sizeof(v));
    if (n && n < sizeof(v))
        answer = !stricmp(v, "yes") ? IDYES : IDNO;
#endif
    if (!answer)
        answer = MessageBoxA(NULL, text, caption,
                             MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2 |
                             MB_SETFOREGROUND);
    return answer == IDYES;
}

int kitty_trust_confirm_store(const char *program, const char *role)
{
    struct kitty_program_id id;
    char *entry = NULL, *msg;
    int client = !strcmp(role, KITTY_TRUST_ROLE_CLIENT);
    int code;
    if (program && kitty_program_identify(program, 0, &id))
        entry = kitty_trust_entry_for(&id, program, role);
    if (!entry)
        return 3;
    msg = dupprintf(client ? KT_TA_CONFIRM_CLIENT_FMT : KT_TA_CONFIRM_FMT,
                    program, entry);
    if (!kitty_trust_ask(msg, client ? KT_CAP_TA_CONFIRM_CLIENT :
                                       KT_CAP_TA_CONFIRM))
        code = 2;
    else
    {
        /* the value's name: what the entry is for, for the reader */
        char *label = dupprintf("%s: %s", role, program);
        code = kitty_settings_machine_trusted_set_named(label, entry, 1) ? 0 : 1;
        sfree(label);
    }
    sfree(msg);
    sfree(entry);
    return code;
}
