/*
 * cmdgen.c - command-line form of PuTTYgen
 */

#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <limits.h>
#include <assert.h>
#include <time.h>
#include <errno.h>
#include <string.h>

#include "putty.h"
#include "ssh.h"
#include "sshkeygen.h"
#include "mpint.h"
#ifdef _WINDOWS
#include "kitty/kitty_hello.h"       /* KiTTY: Hello-protected keys */
#include "kitty/kitty_hello_keys.h"
#include "kitty/kitty_sk.h"          /* KiTTY: FIDO keys made on the device */
#include "kitty/kitty_text.h"
#include "kitty/kitty_kib.h"         /* KiTTY: Argon2 memory with K, M or G */
#include "kitty/kitty_keypolicy_ppk.h"   /* KiTTY: the key file policies */
#include "kitty/kitty_renameguard.h" /* KiTTY: refuse a foreign file name */
#include "kitty/kitty_selfcheck.h"   /* KiTTY: refuse a file changed after release */
#endif
#include "kitty/kitty_protkey.h"   /* KiTTY (#4): shared protected-key core */
#ifdef _WINDOWS
#include "kitty/kitty_winevent.h"  /* KiTTY: keys in the Windows Event Log */
#include "kitty/kitty_inikeys.h"   /* KiTTY: KI_KITTYGENEVENTLOG */
#include "kitty/kitty_testdoor_settings.h"   /* KiTTY: KITTY_TEST_SETTINGS_DUMP, test builds */
int kitty_inifile_registry_authoritative(void);   /* kitty/kitty_inifile.c */

/* KiTTY: the FIDO key types -t makes on the device: the -t word (OpenSSH's
 * ssh-keygen words, plus ecdsa256-sk: KiTTY++ only, the same key as
 * ecdsa-sk), key type, bits, default comment (strftime). */
static const struct cmdgen_sk_type {
    const char *word;
    const ssh_keyalg *alg;
    int bits;
    const char *comment;
} cmdgen_sk_types[] = {
    { "ed25519-sk", &ssh_sk_ed25519, 255, "ed25519-sk-key-%Y%m%d" },
    { "ecdsa-sk", &ssh_sk_ecdsa_nistp256, 256, "ecdsa-sk-key-%Y%m%d" },
    { "ecdsa256-sk", &ssh_sk_ecdsa_nistp256, 256, "ecdsa-sk-key-%Y%m%d" },
    { "ecdsa384-sk", &ssh_sk_ecdsa_nistp384, 384, "ecdsa384-sk-key-%Y%m%d" },
};

static const struct cmdgen_sk_type *cmdgen_sk_type_by_word(const char *w)
{
    for (size_t i = 0; i < lenof(cmdgen_sk_types); i++)
        if (!strcmp(w, cmdgen_sk_types[i].word))
            return &cmdgen_sk_types[i];
    return NULL;
}
#endif


/* Use progname in all user-visible messages (set from argv[0] in main) */
#define fprintf_prog(f, fmt, ...) fprintf(f, "%s: " fmt, progname, ##__VA_ARGS__)

#ifdef _WINDOWS
/*
 * KiTTY: the Windows Event Log records of kittygen-cli (kitty_winevent.h,
 * 400-403, [KiTTY] kittygeneventlog). The last error this program printed
 * is a failed save's reason: every fprintf_prog notes it.
 */
static char kwev_last_error[256];

static PRINTF_LIKE(1, 2) void kwev_note(const char *fmt, ...)
{
    va_list ap;
    size_t n;
    if (!kitty_wev_enabled())
        return;
    va_start(ap, fmt);
    vsnprintf(kwev_last_error, sizeof(kwev_last_error), fmt, ap);
    va_end(ap);
    n = strlen(kwev_last_error);
    while (n && (kwev_last_error[n - 1] == '\n' ||
                 kwev_last_error[n - 1] == '\r'))
        kwev_last_error[--n] = '\0';
}
#undef fprintf_prog
#define fprintf_prog(f, fmt, ...) \
    (kwev_note(fmt, ##__VA_ARGS__), \
     fprintf(f, "%s: " fmt, progname, ##__VA_ARGS__))

/* The key's SHA256 fingerprint (sfree it): from the key, or - a public key
 * written from a key file that was not decrypted - from its public blob.
 * An SSH-1 key has no SHA256 fingerprint: its MD5 hash (aa:bb:...), as the
 * SSH-1 host-key records carry it. */
static char *kwev_fp(ssh2_userkey *k2, RSAKey *k1, strbuf *blob)
{
    char *fp = NULL, *h;
    if (k2 && k2 != SSH2_WRONG_PASSPHRASE && k2->key) {
        fp = ssh2_fingerprint(k2->key, SSH_FPTYPE_SHA256);
    } else if (blob && blob->len) {
        fp = ssh2_fingerprint_blob(ptrlen_from_strbuf(blob), SSH_FPTYPE_SHA256);
    } else if (k1) {
        /* "<bits> <hash>", the comment held back: rsa_ssh1_fingerprint
         * appends it, and the hash would then not be the last word */
        char *savecomment = k1->comment;
        k1->comment = NULL;
        fp = rsa_ssh1_fingerprint(k1);
        k1->comment = savecomment;
    }
    h = dupstr(fp ? kitty_wev_fp_hash(fp) : "");
    sfree(fp);
    return h;
}
#endif

static const char *progname = "puttygen";
static FILE *progress_fp = NULL;
static bool linear_progress_phase;
static unsigned last_progress_col;

static ProgressPhase cmdgen_progress_add_linear(
    ProgressReceiver *prog, double c)
{
    ProgressPhase ph = { .n = 0 };
    return ph;
}

static ProgressPhase cmdgen_progress_add_probabilistic(
    ProgressReceiver *prog, double c, double p)
{
    ProgressPhase ph = { .n = 1 };
    return ph;
}

static void cmdgen_progress_start_phase(ProgressReceiver *prog,
                                        ProgressPhase p)
{
    linear_progress_phase = (p.n == 0);
    last_progress_col = 0;
}
static void cmdgen_progress_report(ProgressReceiver *prog, double p)
{
    unsigned new_col = p * 64 + 0.5;
    for (; last_progress_col < new_col; last_progress_col++)
        fputc('+', progress_fp);
}
static void cmdgen_progress_report_attempt(ProgressReceiver *prog)
{
    if (progress_fp) {
        fputc('+', progress_fp);
        fflush(progress_fp);
    }
}
static void cmdgen_progress_report_phase_complete(ProgressReceiver *prog)
{
    if (linear_progress_phase)
        cmdgen_progress_report(prog, 1.0);
    if (progress_fp) {
        fputc('\n', progress_fp);
        fflush(progress_fp);
    }
}

static const ProgressReceiverVtable cmdgen_progress_vt = {
    .add_linear = cmdgen_progress_add_linear,
    .add_probabilistic = cmdgen_progress_add_probabilistic,
    .ready = null_progress_ready,
    .start_phase = cmdgen_progress_start_phase,
    .report = cmdgen_progress_report,
    .report_attempt = cmdgen_progress_report_attempt,
    .report_phase_complete = cmdgen_progress_report_phase_complete,
};

static ProgressReceiver cmdgen_progress = { .vt = &cmdgen_progress_vt };

/*
 * Stubs to let everything else link sensibly.
 */
char *x_get_default(const char *key)
{
    return NULL;
}
void sk_cleanup(void)
{
}

void showversion(void)
{
    char *buildinfo_text = buildinfo("\n");
    printf("%s: %s\n%s\n", progname, ver, buildinfo_text);
    sfree(buildinfo_text);
}

void usage(bool standalone)
{
    fprintf(standalone ? stderr : stdout,
            "Usage: %s ( keyfile | -t type [ -b bits ] )\n"
            "                [ -C comment ] [ -P ] [ -q ]\n"
            "                [ -o output-keyfile ] [ -O type | -l | -L"
            " | -p ]\n", progname);
    if (standalone)
        fprintf(stderr,
                "Use \"%s --help\" for more detail.\n", progname);
}

void help(void)
{
    /*
     * Help message is an extended version of the usage message. So
     * start with that, plus a version heading.
     */
    printf("%s: key generator and converter for SSH keys\n"
           "%s\n", progname, ver);
    usage(false);
    printf("  -t    specify key type when generating:\n"
           "           eddsa, ecdsa, rsa, dsa, rsa1   use with -b\n"
           "           ed25519, ed448                 special cases of eddsa\n"
           "           mldsa44-ed25519, mldsa87-p384  ML-DSA composite keys, no -b\n"
#ifdef _WINDOWS
           "           ed25519-sk, ecdsa-sk           FIDO security key, made on the device\n"
           "           ecdsa256-sk                    same as ecdsa-sk (NIST p256), KiTTY++ only\n"
           "           ecdsa384-sk                    FIDO security key, NIST p384\n"
#endif
           "  -b    specify number of bits when generating key\n"
           "  -C    change or specify key comment\n"
           "  -P    change key passphrase\n"
           "  -q    quiet: do not display progress bar\n"
           "  -O    specify output type:\n"
           "           private             output PuTTY private key format\n"
           "           private-openssh     export OpenSSH private key\n"
           "           private-openssh-new export OpenSSH private key "
                                             "(force new format)\n"
           "           private-sshcom      export ssh.com private key\n"
           "           public              RFC 4716 / ssh.com public key\n"
           "           public-openssh      OpenSSH public key\n"
           "           fingerprint         output the key fingerprint\n"
           "           cert-info           print certificate information\n"
           "           text                output the key components as "
           "'name=0x####'\n"
           "  -o    specify output file\n"
           "  -l    equivalent to `-O fingerprint'\n"
           "  -L    equivalent to `-O public-openssh'\n"
           "  -p    equivalent to `-O public'\n"
           "  --cert-info   equivalent to `-O cert-info'\n"
           "  --dump   equivalent to `-O text'\n"
           "  -E fptype            specify fingerprint output type:\n"
           "                          sha256, md5, sha256-cert, md5-cert\n"
           "  --certificate file   incorporate a certificate into the key\n"
           "  --remove-certificate remove any certificate from the key\n"
           "  --reencrypt          load a key and save it with fresh "
           "encryption\n"
           "  --old-passphrase file\n"
           "        specify file containing old key passphrase\n"
           "  --new-passphrase file\n"
           "        specify file containing new key passphrase\n"
#ifdef _WINDOWS
           "  --verify-required    FIDO security key: the PIN at every use\n"
#endif
#ifdef _WINDOWS
           "  --hello              save the key Windows Hello protected: the\n"
           "        Windows Hello prompt, a .hello file beside the key, the\n"
           "        printed secret on stdout ONCE (opens the key without the\n"
           "        .hello file). Without --hello-recovery: prompt for a\n"
           "        recovery passphrase, empty = no recovery passphrase\n"
           "  --hello-code         with --hello: the printout is a recovery\n"
           "        code, valid only with the .hello file\n"
#endif
           "  --hello-recovery file\n"
           "        the recovery passphrase from the file. Without --hello:\n"
           "        no Windows Hello prompt, the .hello file holds the\n"
           "        recovery passphrase entry only\n"
           "  --random-device device\n"
           "        specify device to read entropy from (e.g. /dev/urandom)\n"
           "  --primes <type>      select prime-generation method:\n"
           "        probable       conventional probabilistic prime finding\n"
           "        proven         numbers that have been proven to be prime\n"
           "        proven-even    also try harder for an even distribution\n"
           "  --strong-rsa         use \"strong\" primes as RSA key factors\n"
           "  --ppk-param <key>=<value>[,<key>=<value>,...]\n"
           "        specify parameters when writing PuTTY private key file "
           "format:\n"
           "            version       PPK format version (min 2, max 3, "
           "default 3)\n"
           "            kdf           key derivation function (argon2id, "
           "argon2i, argon2d)\n"
           "            memory        memory to use in passphrase hash: KiB, "
           "or with K, M\n"
           "                             or G (1M = 1024 KiB, 1.5G = "
           "1572864 KiB, default 64M)\n"
           "            time          approx milliseconds to hash for "
           "(default 500)\n"
           "            passes        number of hash passes to run "
           "(alternative to 'time')\n"
           "            parallelism   number of parallelisable threads in the "
           "hash function\n"
           "                             (default 1)\n"
           );
    printf("\n"
           "examples:\n"
           "  Generate a new SSH key protected by a passphrase and save it as a\n"
           "  PuTTY .ppk file. ed25519 is the recommended modern standard -\n"
           "  strong, fast, and accepted by virtually every current SSH server:\n"
           "      %s -t ed25519 -C \"me@example.com\" -o mykey.ppk\n"
           "  You are prompted to enter and confirm the passphrase (the key's\n"
           "  \"secret\"). For a post-quantum key use -t mldsa44-ed25519, where\n"
           "  the server supports it (OpenSSH 10.6 or later). Avoid -t rsa /\n"
           "  -t dsa unless an older server requires them.\n"
           "\n"
           "  Tip: include the word \"confirmation\" in the comment to make the\n"
           "  kageant agent (KiTTY's Pageant) pop up an approval prompt on every\n"
           "  use of the key:\n"
           "      %s -t ed25519 -C \"me@example.com confirmation\" -o mykey.ppk\n"
           "\n"
           "  Print the matching OpenSSH public key, to add to a server's\n"
           "  ~/.ssh/authorized_keys file:\n"
           "      %s -L mykey.ppk\n",
           progname, progname, progname);
}

static bool move(char *from, char *to)
{
    int ret;

    ret = rename(from, to);
    if (ret) {
        /*
         * This OS may require us to remove the original file first.
         */
        remove(to);
        ret = rename(from, to);
    }
    if (ret) {
        fprintf(stderr, "%s: cannot move new file on to old one: %s\n", progname, strerror(errno));
        return false;
    }
    return true;
}

static char *readpassphrase(const char *filename)
{
    FILE *fp;
    char *line;

    fp = fopen(filename, "r");
    if (!fp) {
        fprintf_prog(stderr, "cannot open %s: %s\n",
                filename, strerror(errno));
        return NULL;
    }
    line = fgetline(fp);
    if (line)
        line[strcspn(line, "\r\n")] = '\0';
    else if (ferror(fp))
        fprintf_prog(stderr, "error reading from %s: %s\n",
                filename, strerror(errno));
    else        /* empty file */
        line = dupstr("");
    fclose(fp);
    return line;
}

#define DEFAULT_RSADSA_BITS 2048
/* KiTTY: RSA 3072 = the 128-bit level (NIST SP 800-57), OpenSSH's default
 * since 8.0. DSA and the "probably not secure" warning stay at 2048. */
#define DEFAULT_RSA_BITS 3072
/* [KiTTY] the warning threshold: the NSA's minimum for RSA (CNSA 1.0),
 * above BSI TR-02102-1's 3000 */
#define MIN_RECOMMENDED_BITS 3072

static void spr_error(SeatPromptResult spr)
{
    if (spr.kind == SPRK_SW_ABORT) {
        char *err = spr_get_error_message(spr);
        fprintf_prog(stderr, "unable to read passphrase: %s", err);
        sfree(err);
    }
}

/* For Unix in particular, but harmless if this main() is reused elsewhere */
const bool buildinfo_gtk_relevant = false;

/* KiTTY: test builds only (kitty/kitty_testdoor_settings.c): kittygen-cli's
 * readers of the global settings the settings move records */
static char *kts_cli_evlog(void) { return kitty_testdoor_int_dup(kitty_wev_switch_on(KI_KITTYGENEVENTLOG)); }
static char *kts_cli_auth(void) { return kitty_testdoor_int_dup(kitty_inifile_registry_authoritative()); }

int main(int argc, char **argv)
{
    char *infile = NULL;
    Filename *infilename = NULL, *outfilename = NULL;
    LoadedFile *infile_lf = NULL;
    BinarySource *infile_bs = NULL;
    enum { NOKEYGEN, RSA1, RSA2, DSA, ECDSA, EDDSA, SK,
           MLDSA44, MLDSA87 } keytype = NOKEYGEN;
    bool sk_uv = false;          /* KiTTY: --verify-required */
#ifdef _WINDOWS
    const struct cmdgen_sk_type *sk_type = NULL;   /* KiTTY: keytype SK */
#endif
    char *outfile = NULL, *outfiletmp = NULL;
    FileReplace *out_fr = NULL;   /* KiTTY: the -o file, safe write */
    enum { PRIVATE, PUBLIC, PUBLICO, FP, OPENSSH_AUTO,
           OPENSSH_NEW, SSHCOM, TEXT, CERTINFO } outtype = PRIVATE;
    int bits = -1;
    const char *comment = NULL;
    char *origcomment = NULL;
    bool change_passphrase = false, reencrypt = false;
    bool kwev_writing = false;   /* KiTTY: the output was attempted (401-403) */
    bool errs = false, nogo = false;
    int intype = SSH_KEYTYPE_UNOPENABLE;
    int sshver = 0;
    ssh2_userkey *ssh2key = NULL;
    RSAKey *ssh1key = NULL;
    strbuf *ssh2blob = NULL;
    char *ssh2alg = NULL;
    char *old_passphrase = NULL, *new_passphrase = NULL;
    bool load_encrypted;
    const char *random_device = NULL;
    char *certfile = NULL;
    bool remove_cert = false;
    int exit_status = 0;
    const PrimeGenerationPolicy *primegen = &primegen_probabilistic;
    bool strong_rsa = false;
    ppk_save_parameters params = ppk_save_default_parameters;
    /* KiTTY: --hello-recovery <file>: save the key protected, with the
     * RECOVERY door only (no Windows Hello prompt - the headless half of
     * the feature). The printed secret goes to stdout ONCE. */
    char *hello_recovery = NULL;
    /* KiTTY: --hello: the Windows Hello entry as in kittygen (prompt).
     * --hello-code: the printout is a recovery code bound to the .hello
     * file. hello_prompted: the recovery passphrase came from the prompt
     * (empty = no recovery passphrase entry). */
    bool hello = false, hello_code = false;
#ifdef _WINDOWS
    bool hello_prompted = false;
#endif
    /* KiTTY: the key file policies. hello_only: KeyHelloOnly with --hello,
     * no recovery prompt, no printout. */
    kitty_keypolicy kpol;
    kitty_kp_params kpp;
    kitty_kp_save kps;
    char *kprefused = NULL;
    bool hello_only = false;
    FingerprintType fptype = SSH_FPTYPE_DEFAULT;

    enable_dit();

    /* KiTTY: the PPK start values: Recommended, then the mandatory values
     * (minimum raised to, exact set). A --ppk-param value replaces a start
     * value and is checked against the policy below, never corrected. */
    kitty_keypolicy_read(&kpol);
    kitty_kp_from_ppk(&kpp, &params);
    kitty_keypolicy_start(&kpol, &kpp, false);
    kitty_keypolicy_start(&kpol, &kpp, true);
    kitty_kp_to_ppk(&params, &kpp);

#ifdef _WINDOWS
    /* KiTTY: the rename guard, before the command line is looked at. This
     * binary is built and ships as kittygen-cli.exe; it is
     * the command-line form of kittygen, so it accepts the same names. */
    {
        static const char *const names[] = { "kittygen", "puttygen" };
        if (kitty_rename_guard(names, lenof(names), 0))
            return 1;
    }
    /* KiTTY: and, in a signed release build, does this file still carry our
     * signature? Compiled to nothing in a dev or test build. */
    if (kitty_signature_guard(0))
        return 1;
    /* KiTTY: and, in a stamped release build, does this file still match its
     * integrity stamp? Compiled to nothing in a dev or test build. */
    if (kitty_selfcheck_guard(0))
        return 1;
    /* KiTTY: event 902, what this Windows lacks - at every start */
    kitty_wev_missing_features();
    /* KiTTY: KITTYPP_DIR, this program's folder (windows/utils/defaults.c) */
    kitty_publish_kittypp_dir();
    /* KiTTY: [KiTTY] kittygeneventlog=yes - keys generated and saved,
     * passphrases changed, in the Windows Event Log; read once */
    kitty_wev_configure(KITTY_EVB_KITTYGEN,
                        kitty_wev_switch_on(KI_KITTYGENEVENTLOG));
    /* KiTTY: test builds only - the global settings as read here, then
     * exit (KITTY_TEST_SETTINGS_DUMP). A release build calls an empty
     * function */
    {
        static const struct kts_probe p[] = {
            { "kittygeneventlog", kts_cli_evlog, NULL },
            { "store.authoritative", kts_cli_auth, NULL },
        };
        kitty_testdoor_settings(p, (int)(sizeof(p) / sizeof(p[0])));
    }
#endif

    /* derive program name from argv[0] */
    {
        const char *p = argv[0];
        const char *s = p;
        for (; *p; p++) if (*p == '/' || *p == '\\') s = p + 1;
        progname = s;
#ifdef _WIN32
        static char _progbuf[64];
        size_t n = strlen(progname);
        if (n > 4 && !_stricmp(progname + n - 4, ".exe")) {
            if (n - 4 < sizeof(_progbuf)) {
                memcpy(_progbuf, progname, n - 4);
                _progbuf[n - 4] = '\0';
                progname = _progbuf;
            }
        }
#endif
    }

    if (is_interactive())
        progress_fp = stderr;

    #define RETURN(status) do { exit_status = (status); goto out; } while (0)

    /* ------------------------------------------------------------------
     * Parse the command line to figure out what we've been asked to do.
     */

    /*
     * If run with no arguments at all, print the usage message and
     * return success.
     */
    if (argc <= 1) {
        usage(true);
        RETURN(0);
    }

    /*
     * Parse command line arguments.
     */
    while (--argc) {
        char *p = *++argv;
        if (p[0] == '-' && p[1]) {
            /*
             * An option.
             */
            while (p && *++p) {
                char c = *p;
                switch (c) {
                  case '-': {
                    /*
                     * Long option.
                     */
                    char *opt, *val;
                    opt = p++;     /* opt will have _one_ leading - */
                    while (*p && *p != '=')
                        p++;               /* find end of option */
                    if (*p == '=') {
                        *p++ = '\0';
                        val = p;
                    } else
                        val = NULL;

                    if (!strcmp(opt, "-help")) {
                        if (val) {
                            errs = true;
                            fprintf_prog(stderr, "option `-%s'"
                                    " expects no argument\n", opt);
                        } else {
                            help();
                            nogo = true;
                        }
                    } else if (!strcmp(opt, "-version")) {
                        if (val) {
                            errs = true;
                            fprintf_prog(stderr, "option `-%s'"
                                    " expects no argument\n", opt);
                        } else {
                            showversion();
                            nogo = true;
                        }
                    } else if (!strcmp(opt, "-pgpfp")) {
                        if (val) {
                            errs = true;
                            fprintf_prog(stderr, "option `-%s'"
                                    " expects no argument\n", opt);
                        } else {
                            /* support --pgpfp for consistency */
                            pgp_fingerprints();
                            nogo = true;
                        }
                    } else if (!strcmp(opt, "-old-passphrase")) {
                        if (!val && argc > 1)
                            --argc, val = *++argv;
                        if (!val) {
                            errs = true;
                            fprintf_prog(stderr, "option `-%s'"
                                    " expects an argument\n", opt);
                        } else {
                            old_passphrase = readpassphrase(val);
                            if (!old_passphrase)
                                errs = true;
                        }
                    } else if (!strcmp(opt, "-new-passphrase")) {
                        if (!val && argc > 1)
                            --argc, val = *++argv;
                        if (!val) {
                            errs = true;
                            fprintf_prog(stderr, "option `-%s'"
                                    " expects an argument\n", opt);
                        } else {
                            new_passphrase = readpassphrase(val);
                            if (!new_passphrase)
                                errs = true;
                        }
                    } else if (!strcmp(opt, "-random-device")) {
                        if (!val && argc > 1)
                            --argc, val = *++argv;
                        if (!val) {
                            errs = true;
                            fprintf_prog(stderr, "option `-%s'"
                                    " expects an argument\n", opt);
                        } else {
                            random_device = val;
                        }
                    } else if (!strcmp(opt, "-dump")) {
                        outtype = TEXT;
                    } else if (!strcmp(opt, "-cert-info") ||
                               !strcmp(opt, "-certinfo") ||
                               !strcmp(opt, "-cert_info")) {
                        outtype = CERTINFO;
                    } else if (!strcmp(opt, "-primes")) {
                        if (!val && argc > 1)
                            --argc, val = *++argv;
                        if (!val) {
                            errs = true;
                            fprintf_prog(stderr, "option `-%s'"
                                    " expects an argument\n", opt);
                        } else if (!strcmp(val, "probable") ||
                                   !strcmp(val, "probabilistic")) {
                            primegen = &primegen_probabilistic;
                        } else if (!strcmp(val, "provable") ||
                                   !strcmp(val, "proven") ||
                                   !strcmp(val, "simple") ||
                                   !strcmp(val, "maurer-simple")) {
                            primegen = &primegen_provable_maurer_simple;
                        } else if (!strcmp(val, "provable-even") ||
                                   !strcmp(val, "proven-even") ||
                                   !strcmp(val, "even") ||
                                   !strcmp(val, "complex") ||
                                   !strcmp(val, "maurer-complex")) {
                            primegen = &primegen_provable_maurer_complex;
                        } else {
                            errs = true;
                            fprintf_prog(stderr, "unrecognised prime-"
                                    "generation mode `%s'\n", val);
                        }
                    } else if (!strcmp(opt, "-strong-rsa")) {
                        strong_rsa = true;
                    } else if (!strcmp(opt, "-certificate")) {
                        if (!val && argc > 1)
                            --argc, val = *++argv;
                        if (!val) {
                            errs = true;
                            fprintf_prog(stderr, "option `-%s'"
                                    " expects an argument\n", opt);
                        } else {
                            certfile = val;
                        }
                    } else if (!strcmp(opt, "-remove-certificate")) {
                        remove_cert = true;
                    } else if (!strcmp(opt, "-verify-required")) {
                        sk_uv = true;
                    } else if (!strcmp(opt, "-hello")) {
                        hello = true;
                    } else if (!strcmp(opt, "-hello-code")) {
                        hello_code = true;
                    } else if (!strcmp(opt, "-hello-recovery")) {
                        if (!val && argc > 1)
                            --argc, val = *++argv;
                        if (!val) {
                            errs = true;
                            fprintf_prog(stderr, "option `-%s'"
                                    " expects an argument\n", opt);
                        } else {
                            hello_recovery = readpassphrase(val);
                            if (!hello_recovery)
                                errs = true;
                        }
                    } else if (!strcmp(opt, "-reencrypt")) {
                        reencrypt = true;
                    } else if (!strcmp(opt, "-ppk-param") ||
                               !strcmp(opt, "-ppk-params")) {
                        if (!val && argc > 1)
                            --argc, val = *++argv;
                        if (!val) {
                            errs = true;
                            fprintf_prog(stderr, "option `-%s'"
                                    " expects an argument\n", opt);
                        } else {
                            char *nextval;
                            for (; val; val = nextval) {
                                nextval = strchr(val, ',');
                                if (nextval)
                                    *nextval++ = '\0';

                                char *optvalue = strchr(val, '=');
                                if (!optvalue) {
                                    errs = true;
                                    fprintf_prog(stderr, "PPK parameter "
                                            "'%s' expected a value\n", val);
                                    continue;
                                }
                                *optvalue++ = '\0';

                                /* Non-numeric options */
                                if (!strcmp(val, "kdf")) {
                                    if (!strcmp(optvalue, "Argon2id") ||
                                        !strcmp(optvalue, "argon2id")) {
                                        params.argon2_flavour = Argon2id;
                                    } else if (!strcmp(optvalue, "Argon2i") ||
                                               !strcmp(optvalue, "argon2i")) {
                                        params.argon2_flavour = Argon2i;
                                    } else if (!strcmp(optvalue, "Argon2d") ||
                                               !strcmp(optvalue, "argon2d")) {
                                        params.argon2_flavour = Argon2d;
                                    } else {
                                        errs = true;
                                        fprintf_prog(stderr, "unrecognise"
                                                "d kdf '%s'\n", optvalue);
                                    }
                                    continue;
                                }
                                /* KiTTY: memory in KiB, or with K, M or G */
                                if (!strcmp(val, "memory") ||
                                    !strcmp(val, "mem")) {
                                    uint32_t kib;
                                    if (kitty_kib_parse(optvalue, &kib)) {
                                        params.argon2_mem = kib;
                                    } else {
                                        errs = true;
                                        fprintf_prog(stderr,
                                            KT_KGENCLI_PPK_MEM_BAD_FMT,
                                            optvalue, val);
                                    }
                                    continue;
                                }

                                char *end;
                                unsigned long n = strtoul(optvalue, &end, 0);
                                if (!*optvalue || *end) {
                                    errs = true;
                                    fprintf_prog(stderr, "value '%s' for "
                                            "PPK parameter '%s': expected a "
                                            "number\n", optvalue, val);
                                    continue;
                                }

                                if (!strcmp(val, "version")) {
                                    params.fmt_version = n;
                                } else if (!strcmp(val, "time")) {
                                    params.argon2_passes_auto = true;
                                    params.argon2_milliseconds = n;
                                } else if (!strcmp(val, "passes")) {
                                    params.argon2_passes_auto = false;
                                    params.argon2_passes = n;
                                } else if (!strcmp(val, "parallelism") ||
                                           !strcmp(val, "parallel")) {
                                    params.argon2_parallelism = n;
                                } else {
                                    errs = true;
                                    fprintf_prog(stderr, "unrecognised "
                                            "PPK parameter '%s'\n", val);
                                    continue;
                                }
                            }
                        }
                    } else {
                        errs = true;
                        fprintf_prog(stderr,
                                "no such option `-%s'\n", opt);
                    }
                    p = NULL;
                    break;
                  }
                  case 'h':
                  case 'V':
                  case 'P':
                  case 'l':
                  case 'L':
                  case 'p':
                  case 'q':
                    /*
                     * Option requiring no parameter.
                     */
                    switch (c) {
                      case 'h':
                        help();
                        nogo = true;
                        break;
                      case 'V':
                        showversion();
                        nogo = true;
                        break;
                      case 'P':
                        change_passphrase = true;
                        break;
                      case 'l':
                        outtype = FP;
                        break;
                      case 'L':
                        outtype = PUBLICO;
                        break;
                      case 'p':
                        outtype = PUBLIC;
                        break;
                      case 'q':
                        progress_fp = NULL;
                        break;
                    }
                    break;
                  case 't':
                  case 'b':
                  case 'C':
                  case 'O':
                  case 'o':
                  case 'E':
                    /*
                     * Option requiring parameter.
                     */
                    p++;
                    if (!*p && argc > 1)
                        --argc, p = *++argv;
                    else if (!*p) {
                        fprintf_prog(stderr, "option `-%c' expects a"
                                " parameter\n", c);
                        errs = true;
                    }
                    /*
                     * Now c is the option and p is the parameter.
                     */
                    switch (c) {
                      case 't':
                        if (!strcmp(p, "rsa") || !strcmp(p, "rsa2"))
                            keytype = RSA2, sshver = 2;
                        else if (!strcmp(p, "rsa1"))
                            keytype = RSA1, sshver = 1;
                        else if (!strcmp(p, "dsa") || !strcmp(p, "dss"))
                            keytype = DSA, sshver = 2;
                        else if (!strcmp(p, "ecdsa"))
                            keytype = ECDSA, sshver = 2;
                        else if (!strcmp(p, "eddsa"))
                            keytype = EDDSA, sshver = 2;
                        else if (!strcmp(p, "ed25519"))
                            keytype = EDDSA, bits = 255, sshver = 2;
                        else if (!strcmp(p, "ed448"))
                            keytype = EDDSA, bits = 448, sshver = 2;
                        else if (!strcmp(p, "mldsa44-ed25519"))
                            keytype = MLDSA44, sshver = 2;
                        else if (!strcmp(p, "mldsa87-p384"))
                            keytype = MLDSA87, sshver = 2;
#ifdef _WINDOWS
                        else if ((sk_type = cmdgen_sk_type_by_word(p))
                                 != NULL)
                            keytype = SK, bits = sk_type->bits, sshver = 2;
#endif
                        else {
                            fprintf_prog(stderr,
                                    "unknown key type `%s'\n", p);
                            errs = true;
                        }
                        break;
                      case 'b':
                        bits = atoi(p);
                        break;
                      case 'C':
                        comment = p;
                        break;
                      case 'O':
                        if (!strcmp(p, "public"))
                            outtype = PUBLIC;
                        else if (!strcmp(p, "public-openssh"))
                            outtype = PUBLICO;
                        else if (!strcmp(p, "private"))
                            outtype = PRIVATE;
                        else if (!strcmp(p, "fingerprint"))
                            outtype = FP;
                        else if (!strcmp(p, "private-openssh"))
                            outtype = OPENSSH_AUTO, sshver = 2;
                        else if (!strcmp(p, "private-openssh-new"))
                            outtype = OPENSSH_NEW, sshver = 2;
                        else if (!strcmp(p, "private-sshcom"))
                            outtype = SSHCOM, sshver = 2;
                        else if (!strcmp(p, "text"))
                            outtype = TEXT;
                        else if (!strcmp(p, "cert-info"))
                            outtype = CERTINFO;
                        else {
                            fprintf_prog(stderr,
                                    "unknown output type `%s'\n", p);
                            errs = true;
                        }
                        break;
                      case 'o':
                        outfile = p;
                        break;
                      case 'E':
                        if (!strcmp(p, "md5"))
                            fptype = SSH_FPTYPE_MD5;
                        else if (!strcmp(p, "sha256"))
                            fptype = SSH_FPTYPE_SHA256;
                        else if (!strcmp(p, "md5-cert"))
                            fptype = SSH_FPTYPE_MD5_CERT;
                        else if (!strcmp(p, "sha256-cert"))
                            fptype = SSH_FPTYPE_SHA256_CERT;
                        else {
                            fprintf_prog(stderr, "unknown fingerprint "
                                    "type `%s'\n", p);
                            errs = true;
                        }
                        break;
                    }
                    p = NULL;          /* prevent continued processing */
                    break;
                  default:
                    /*
                     * Unrecognised option.
                     */
                    errs = true;
                    fprintf_prog(stderr, "no such option `-%c'\n", c);
                    break;
                }
            }
        } else {
            /*
             * A non-option argument.
             */
            if (!infile)
                infile = p;
            else {
                errs = true;
                fprintf_prog(stderr, "cannot handle more than one"
                        " input file\n");
            }
        }
    }

    /* KiTTY: a composite ML-DSA key has fixed sizes */
    if ((keytype == MLDSA44 || keytype == MLDSA87) && bits != -1) {
        fprintf_prog(stderr, "-b does not apply to ML-DSA keys\n");
        errs = true;
    }

    if (bits == -1) {
        /*
         * No explicit key size was specified. Default varies
         * depending on key type.
         */
        switch (keytype) {
          case ECDSA:
            bits = 384;
            break;
          case EDDSA:
            bits = 255;
            break;
          case RSA1:
          case RSA2:
            bits = DEFAULT_RSA_BITS;
            break;
          case MLDSA44:
            /* the private key: two 256-bit seeds. Only the amount of
             * entropy collected below depends on it. */
            bits = 512;
            break;
          case MLDSA87:
            bits = 640;                /* 256-bit seed + P-384 integer */
            break;
          default:
            bits = DEFAULT_RSADSA_BITS;
            break;
        }
    }

    if (keytype == ECDSA || keytype == EDDSA) {
        const char *name = (keytype == ECDSA ? "ECDSA" : "EdDSA");
        const int *valid_lengths = (keytype == ECDSA ? ec_nist_curve_lengths :
                                    ec_ed_curve_lengths);
        size_t n_lengths = (keytype == ECDSA ? n_ec_nist_curve_lengths :
                            n_ec_ed_curve_lengths);
        bool (*alg_and_curve_by_bits)(int, const struct ec_curve **,
                                      const ssh_keyalg **) =
            (keytype == ECDSA ? ec_nist_alg_and_curve_by_bits :
             ec_ed_alg_and_curve_by_bits);

        const struct ec_curve *curve;
        const ssh_keyalg *alg;

        if (!alg_and_curve_by_bits(bits, &curve, &alg)) {
            fprintf_prog(stderr, "invalid bits for %s, choose", name);
            for (size_t i = 0; i < n_lengths; i++)
                fprintf(stderr, "%s%d", (i == 0 ? " " :
                                         i == n_lengths-1 ? " or " : ", "),
                        valid_lengths[i]);
            fputc('\n', stderr);
            errs = true;
        }
    }

    if (keytype == RSA2 || keytype == RSA1 || keytype == DSA) {
        if (bits < 256) {
            fprintf_prog(stderr, "cannot generate %s keys shorter than"
                    " 256 bits\n", (keytype == DSA ? "DSA" : "RSA"));
            errs = true;
        } else if (bits < MIN_RECOMMENDED_BITS) {
            fprintf_prog(stderr, "warning: %s keys shorter than"
                    " %d bits are not recommended\n",
                    (keytype == DSA ? "DSA" : "RSA"), MIN_RECOMMENDED_BITS);
            /* but this is just a warning, so proceed anyway */
        }
    }
    /* [KiTTY] the weak types: a warning, the key is still generated */
    if (keytype == DSA)
        fprintf_prog(stderr, "warning: DSA keys are deprecated\n");
    else if (keytype == RSA1)
        fprintf_prog(stderr, "warning: SSH-1 keys are insecure\n");

    /* KiTTY: Windows Hello protection writes a PPK file only. Other
     * formats would save the key without encryption. */
#ifdef _WINDOWS
    if (hello_code && !hello) {
        fprintf_prog(stderr, "--hello-code needs --hello\n");
        errs = true;
    }
    if ((hello || hello_recovery) && (outtype != PRIVATE || keytype == RSA1)) {
        fprintf_prog(stderr, "--hello and --hello-recovery need a PPK "
                     "file (SSH-2, -O private)\n");
        errs = true;
    }
    /* checked before a key is generated: no wasted security key touch */
    if (hello && !errs && !kageant_hello_offerable()) {
        fprintf_prog(stderr, "%s\n", KT_HELLO_ERR_UNAVAILABLE_HERE);
        errs = true;
    }
#else
    if (hello || hello_code || hello_recovery) {
        fprintf_prog(stderr, "Windows Hello protection: Windows only\n");
        errs = true;
    }
#endif

    /* KiTTY: KeyTypes and KeyRequireSecurityKeyPin, new keys only */
    if (!errs && !nogo && keytype != NOKEYGEN) {
        int fam = KP_KT_RSA;
        uint32_t kbits = bits > 0 ? (uint32_t)bits : 0;
        bool pin = false;
        switch (keytype) {
          case RSA1:    fam = KP_KT_RSA1; break;
          case DSA:     fam = KP_KT_DSA; break;
          case ECDSA:   fam = KP_KT_ECDSA; break;
          case EDDSA:   fam = KP_KT_EDDSA; break;
          case MLDSA44: fam = KP_KT_MLDSA44; break;
          case MLDSA87: fam = KP_KT_MLDSA87; break;
#ifdef _WINDOWS
          case SK:
            fam = sk_type->alg == &ssh_sk_ed25519 ? KP_KT_SK_ED25519 :
                KP_KT_SK_ECDSA;
            pin = sk_uv;
            break;
#endif
          default:      fam = KP_KT_RSA; break;
        }
        if ((kprefused = kitty_keypolicy_check_gen(&kpol, fam, kbits,
                                                   pin)) != NULL) {
            fprintf_prog(stderr, "%s\n", kprefused);
            kitty_keypolicy_report("kittygen-cli", outfile ? outfile : infile,
                                   kprefused);
            RETURN(1);
        }
    }

    /* KiTTY: the key file policies, before a key is generated or a
     * passphrase typed: format, Windows Hello entries, PPK values. The
     * passphrase itself is checked before the file is written. */
    hello_only = hello && kitty_keypolicy_on(&kpol, KP_KEY_HELLO_ONLY);
    if (!errs && !nogo &&
        (outtype == PRIVATE || outtype == OPENSSH_AUTO ||
         outtype == OPENSSH_NEW || outtype == SSHCOM ||
         (outtype == TEXT && keytype != NOKEYGEN))) {
        memset(&kps, 0, sizeof(kps));
        kps.format = outtype == TEXT ? KP_FMT_TEXT :
            outtype == SSHCOM ? KP_FMT_SSHCOM :
            outtype != PRIVATE ? KP_FMT_OPENSSH :
            keytype == RSA1 ? KP_FMT_SSH1 : KP_FMT_PPK;
        kps.encrypted = outtype != TEXT;
        kps.hello = hello;
        kps.recovery_pass = hello_recovery != NULL;
        kps.recovery_code = hello_code;
        kps.printout = (hello || hello_recovery) && !hello_only;
        kitty_kp_from_ppk(&kpp, &params);
        kps.params = &kpp;
        if ((kprefused = kitty_keypolicy_check(&kpol, &kps)) != NULL) {
            fprintf_prog(stderr, "%s\n", kprefused);
            kitty_keypolicy_report("kittygen-cli", outfile ? outfile : infile,
                                   kprefused);
            RETURN(1);
        }
    }

    if (errs)
        RETURN(1);

    if (nogo)
        RETURN(0);

    /*
     * If run with at least one argument _but_ not the required
     * ones, fail with an error.
     */
    if (!infile && keytype == NOKEYGEN) {
        fprintf_prog(stderr, "expected an input key file name, "
                "or -t for a type of key to generate\n");
        RETURN(1);
    }

    /* ------------------------------------------------------------------
     * Figure out further details of exactly what we're going to do.
     */

    /*
     * Bomb out if we've been asked to both load and generate a
     * key.
     */
    if (keytype != NOKEYGEN && infile) {
        fprintf_prog(stderr, "cannot both load and generate a key\n");
        RETURN(1);
    }

    /*
     * We must save the private part when generating a new key.
     */
    if (keytype != NOKEYGEN &&
        (outtype != PRIVATE && outtype != OPENSSH_AUTO &&
         outtype != OPENSSH_NEW && outtype != SSHCOM && outtype != TEXT)) {
        fprintf_prog(stderr, "this would generate a new key but "
                "discard the private part\n");
        RETURN(1);
    }

    /*
     * Analyse the type of the input file, in case this affects our
     * course of action.
     */
    if (infile) {
        const char *load_error;

        infilename = filename_from_str(infile);
        if (!strcmp(infile, "-"))
            infile_lf = lf_load_keyfile_fp(stdin, &load_error);
        else
            infile_lf = lf_load_keyfile(infilename, &load_error);

        if (!infile_lf) {
            fprintf_prog(stderr, "unable to load file `%s': %s\n",
                    infile, load_error);
            RETURN(1);
        }

        infile_bs = BinarySource_UPCAST(infile_lf);
        intype = key_type_s(infile_bs);
        BinarySource_REWIND(infile_bs);

        switch (intype) {
          case SSH_KEYTYPE_UNOPENABLE:
          case SSH_KEYTYPE_UNKNOWN:
            fprintf_prog(stderr, "unable to load file `%s': %s\n",
                    infile, key_type_to_str(intype));
            RETURN(1);

          case SSH_KEYTYPE_SSH1:
          case SSH_KEYTYPE_SSH1_PUBLIC:
            if (sshver == 2) {
                fprintf_prog(stderr, "conversion from SSH-1 to SSH-2 keys"
                        " not supported\n");
                RETURN(1);
            }
            sshver = 1;
            break;

          case SSH_KEYTYPE_SSH2:
          case SSH_KEYTYPE_SSH2_PUBLIC_RFC4716:
          case SSH_KEYTYPE_SSH2_PUBLIC_OPENSSH:
          case SSH_KEYTYPE_OPENSSH_PEM:
          case SSH_KEYTYPE_OPENSSH_NEW:
          case SSH_KEYTYPE_SSHCOM:
            if (sshver == 1) {
                fprintf_prog(stderr, "conversion from SSH-2 to SSH-1 keys"
                        " not supported\n");
                RETURN(1);
            }
            sshver = 2;
            break;

          case SSH_KEYTYPE_OPENSSH_AUTO:
          default:
            unreachable("Should never see these types on an input file");
        }
    }

    /*
     * Determine the default output file, if none is provided.
     *
     * This will usually be equal to stdout, except that if the
     * input and output file formats are the same then the default
     * output is to overwrite the input.
     *
     * Also in this code, we bomb out if the input and output file
     * formats are the same and no other action is performed.
     */
    if ((intype == SSH_KEYTYPE_SSH1 && outtype == PRIVATE) ||
        (intype == SSH_KEYTYPE_SSH2 && outtype == PRIVATE) ||
        (intype == SSH_KEYTYPE_OPENSSH_PEM && outtype == OPENSSH_AUTO) ||
        (intype == SSH_KEYTYPE_OPENSSH_NEW && outtype == OPENSSH_NEW) ||
        (intype == SSH_KEYTYPE_SSHCOM && outtype == SSHCOM)) {
        if (!outfile) {
            /* KiTTY: Windows Hello protection writes a new key file with
             * its .hello file beside it. The original stays unchanged. */
            if (hello || hello_recovery) {
                fprintf_prog(stderr, "--hello and --hello-recovery write "
                             "a new key file: give -o <file>\n");
                RETURN(1);
            }
            outfile = infile;
            outfiletmp = dupcat(outfile, ".tmp");
        }

        if (!change_passphrase && !comment && !reencrypt && !certfile &&
            !remove_cert && !hello && !hello_recovery) {
            fprintf_prog(stderr, "this command would perform no useful"
                    " action\n");
            RETURN(1);
        }
    } else {
        if (!outfile) {
            /*
             * Bomb out rather than automatically choosing to write
             * a private key file to stdout.
             */
            if (outtype == PRIVATE || outtype == OPENSSH_AUTO ||
                outtype == OPENSSH_NEW || outtype == SSHCOM) {
                fprintf_prog(stderr, "need to specify an output file\n");
                RETURN(1);
            }
        }
    }

    /*
     * Figure out whether we need to load the encrypted part of the
     * key. This will be the case if (a) we need to write out
     * a private key format, (b) the entire input key file is
     * encrypted, or (c) we're outputting TEXT, in which case we
     * want all of the input file including private material if it
     * exists.
     */
    bool intype_entirely_encrypted =
        intype == SSH_KEYTYPE_OPENSSH_PEM ||
        intype == SSH_KEYTYPE_OPENSSH_NEW ||
        intype == SSH_KEYTYPE_SSHCOM;
    bool intype_has_private =
        !(intype == SSH_KEYTYPE_SSH1_PUBLIC ||
          intype == SSH_KEYTYPE_SSH2_PUBLIC_RFC4716 ||
          intype == SSH_KEYTYPE_SSH2_PUBLIC_OPENSSH);
    bool outtype_has_private =
        outtype == PRIVATE || outtype == OPENSSH_AUTO ||
        outtype == OPENSSH_NEW || outtype == SSHCOM;
    if (outtype_has_private || intype_entirely_encrypted ||
        (outtype == TEXT && intype_has_private))
        load_encrypted = true;
    else
        load_encrypted = false;

    if (load_encrypted && !intype_has_private) {
        fprintf_prog(stderr, "cannot perform this action on a "
                "public-key-only input file\n");
        RETURN(1);
    }

    /*
     * Check consistency properties relating to certificates.
     */
    if (certfile && !(sshver == 2 && intype_has_private &&
                      outtype_has_private && infile)) {
        fprintf_prog(stderr, "certificates can only be added to "
                "existing SSH-2 private key files\n");
        RETURN(1);
    }
    if (remove_cert && !(sshver == 2 && infile)) {
        fprintf_prog(stderr, "certificates can only be removed from "
                "existing SSH-2 key files\n");
        RETURN(1);
    }
    if (certfile && remove_cert) {
        fprintf_prog(stderr, "cannot both add and remove a "
                "certificate\n");
        RETURN(1);
    }

    /* ------------------------------------------------------------------
     * Now we're ready to actually do some stuff.
     */

    /*
     * Either load or generate a key.
     */
#ifdef _WINDOWS
    if (keytype == SK) {
        /* KiTTY: made on the device (kitty_hello.c): Windows prompts for
         * the touch and the PIN. No secret comes back, no entropy needed. */
        const ssh_keyalg *alg = sk_type->alg;
        ptrlen app = PTRLEN_LITERAL("ssh:");          /* as ssh-keygen */
        strbuf *ad = strbuf_new(), *id = strbuf_new();
        const char *skerr;
        ssh_key *skkey = NULL;
        char default_comment[80];
        struct tm tm = ltime();

        strftime(default_comment, 30, sk_type->comment, &tm);
        if (progress_fp) {
            fprintf(progress_fp, "%s\n", KT_KGEN_SK_WAITING);
            fflush(progress_fp);
        }
        skerr = kitty_sk_make(NULL, alg, sk_uv, app, ad, id);
        if (!skerr)
            skkey = sk_key_from_registration(
                alg, app, SSH_SK_USER_PRESENCE_REQD |
                (sk_uv ? SSH_SK_USER_VERIFICATION_REQD : 0),
                ptrlen_from_strbuf(ad), ptrlen_from_strbuf(id), &skerr);
        strbuf_free(ad);
        strbuf_free(id);
        if (!skkey) {
            fprintf_prog(stderr, "security key: %s\n", skerr ? skerr : "");
            RETURN(1);
        }
        ssh2key = snew(ssh2_userkey);
        ssh2key->key = skkey;
        ssh2key->comment = dupstr(default_comment);
        ssh1key = NULL;
    } else
#endif
    if (keytype != NOKEYGEN) {
        char *entropy;
        char default_comment[80];
        struct tm tm;

        tm = ltime();
        if (keytype == DSA)
            strftime(default_comment, 30, "dsa-key-%Y%m%d", &tm);
        else if (keytype == ECDSA)
            strftime(default_comment, 30, "ecdsa-key-%Y%m%d", &tm);
        else if (keytype == EDDSA && bits == 255)
            strftime(default_comment, 30, "ed25519-key-%Y%m%d", &tm);
        else if (keytype == EDDSA)
            strftime(default_comment, 30, "eddsa-key-%Y%m%d", &tm);
        else if (keytype == MLDSA44)
            strftime(default_comment, 30, "mldsa44-ed25519-key-%Y%m%d", &tm);
        else if (keytype == MLDSA87)
            strftime(default_comment, 30, "mldsa87-p384-key-%Y%m%d", &tm);
        else
            strftime(default_comment, 30, "rsa-key-%Y%m%d", &tm);

        entropy = get_random_data(bits / 8, random_device);
        if (!entropy) {
            fprintf_prog(stderr, "failed to collect entropy, "
                    "could not generate key\n");
            RETURN(1);
        }
        random_setup_special();
        random_reseed(make_ptrlen(entropy, bits / 8));
        smemclr(entropy, bits/8);
        sfree(entropy);

        PrimeGenerationContext *pgc = primegen_new_context(primegen);

        if (keytype == DSA) {
            struct dsa_key *dsakey = snew(struct dsa_key);
            dsa_generate(dsakey, bits, pgc, &cmdgen_progress);
            ssh2key = snew(ssh2_userkey);
            ssh2key->key = &dsakey->sshk;
            ssh1key = NULL;
        } else if (keytype == ECDSA) {
            struct ecdsa_key *ek = snew(struct ecdsa_key);
            ecdsa_generate(ek, bits);
            ssh2key = snew(ssh2_userkey);
            ssh2key->key = &ek->sshk;
            ssh1key = NULL;
        } else if (keytype == EDDSA) {
            struct eddsa_key *ek = snew(struct eddsa_key);
            eddsa_generate(ek, bits);
            ssh2key = snew(ssh2_userkey);
            ssh2key->key = &ek->sshk;
            ssh1key = NULL;
        } else if (keytype == MLDSA44 || keytype == MLDSA87) {
            ssh2key = snew(ssh2_userkey);
            ssh2key->key = mldsa_generate(keytype == MLDSA87 ?
                                          &ssh_mldsa87_p384 :
                                          &ssh_mldsa44_ed25519);
            ssh1key = NULL;
        } else {
            RSAKey *rsakey = snew(RSAKey);
            rsa_generate(rsakey, bits, strong_rsa, pgc, &cmdgen_progress);
            rsakey->comment = NULL;
            if (keytype == RSA1) {
                ssh1key = rsakey;
            } else {
                ssh2key = snew(ssh2_userkey);
                ssh2key->key = &rsakey->sshk;
            }
        }

        primegen_free_context(pgc);

        if (ssh2key)
            ssh2key->comment = dupstr(default_comment);
        if (ssh1key)
            ssh1key->comment = dupstr(default_comment);

    } else {
        const char *error = NULL;
        bool encrypted;

        assert(infile != NULL);

        sfree(origcomment);
        origcomment = NULL;

        /*
         * Find out whether the input key is encrypted.
         */
        if (intype == SSH_KEYTYPE_SSH1)
            encrypted = rsa1_encrypted_s(infile_bs, &origcomment);
        else if (intype == SSH_KEYTYPE_SSH2)
            encrypted = ppk_encrypted_s(infile_bs, &origcomment);
        else
            encrypted = import_encrypted_s(infilename, infile_bs,
                                           intype, &origcomment);
        BinarySource_REWIND(infile_bs);

        /*
         * If so, ask for a passphrase.
         */
        if (encrypted && load_encrypted) {
            if (!old_passphrase) {
                prompts_t *p = new_prompts();
                SeatPromptResult spr;
                p->to_server = false;
                p->from_server = false;
                p->name = dupstr("SSH key passphrase");
                add_prompt(p, dupstr("Enter passphrase to load key: "), false);
                spr = console_get_userpass_input(p);
                assert(spr.kind != SPRK_INCOMPLETE);
                if (spr_is_abort(spr)) {
                    free_prompts(p);
                    spr_error(spr);
                    RETURN(1);
                } else {
                    old_passphrase = prompt_get_result(p->prompts[0]);
                    free_prompts(p);
                }
            }
        } else {
            if (old_passphrase)
                burnstr(old_passphrase);   /* KiTTY: from the file */
            old_passphrase = NULL;
        }

        switch (intype) {
            int ret;

          case SSH_KEYTYPE_SSH1:
          case SSH_KEYTYPE_SSH1_PUBLIC:
            ssh1key = snew(RSAKey);
            memset(ssh1key, 0, sizeof(RSAKey));
            if (!load_encrypted) {
                strbuf *blob;
                BinarySource src[1];

                sfree(origcomment);
                origcomment = NULL;

                blob = strbuf_new();

                ret = rsa1_loadpub_s(infile_bs, BinarySink_UPCAST(blob),
                                     &origcomment, &error);
                BinarySource_BARE_INIT(src, blob->u, blob->len);
                get_rsa_ssh1_pub(src, ssh1key, RSA_SSH1_EXPONENT_FIRST);
                strbuf_free(blob);

                ssh1key->comment = dupstr(origcomment);
                ssh1key->private_exponent = NULL;
                ssh1key->p = NULL;
                ssh1key->q = NULL;
                ssh1key->iqmp = NULL;
            } else {
                ret = rsa1_load_s(infile_bs, ssh1key, old_passphrase, &error);
            }
            BinarySource_REWIND(infile_bs);
            if (ret > 0)
                error = NULL;
            else if (!error)
                error = "unknown error";
            break;

          case SSH_KEYTYPE_SSH2:
          case SSH_KEYTYPE_SSH2_PUBLIC_RFC4716:
          case SSH_KEYTYPE_SSH2_PUBLIC_OPENSSH:
            if (!load_encrypted) {
                sfree(origcomment);
                origcomment = NULL;
                ssh2blob = strbuf_new();
                if (ppk_loadpub_s(infile_bs, &ssh2alg,
                                  BinarySink_UPCAST(ssh2blob),
                                  &origcomment, &error)) {
                    const ssh_keyalg *alg = find_pubkey_alg(ssh2alg);
                    if (alg)
                        bits = ssh_key_public_bits(
                            alg, ptrlen_from_strbuf(ssh2blob));
                    else
                        bits = -1;
                } else {
                    strbuf_free(ssh2blob);
                    ssh2blob = NULL;
                }
                sfree(ssh2alg);
            } else {
                ssh2key = ppk_load_s(infile_bs, old_passphrase, &error);
            }
            BinarySource_REWIND(infile_bs);
            if ((ssh2key && ssh2key != SSH2_WRONG_PASSPHRASE) || ssh2blob)
                error = NULL;
            else if (!error) {
                if (ssh2key == SSH2_WRONG_PASSPHRASE)
                    error = "wrong passphrase";
                else
                    error = "unknown error";
            }
            break;

          case SSH_KEYTYPE_OPENSSH_PEM:
          case SSH_KEYTYPE_OPENSSH_NEW:
          case SSH_KEYTYPE_SSHCOM:
            ssh2key = import_ssh2_s(infile_bs, intype, old_passphrase, &error);
            if (ssh2key) {
                if (ssh2key != SSH2_WRONG_PASSPHRASE)
                    error = NULL;
                else
                    error = "wrong passphrase";
            } else if (!error)
                error = "unknown error";
            break;

          default:
            unreachable("bad input key type");
        }

        if (error) {
            fprintf_prog(stderr, "error loading `%s': %s\n",
                    infile, error);
            RETURN(1);
        }
    }

    /*
     * Change the comment if asked to.
     */
    if (comment) {
        if (sshver == 1) {
            assert(ssh1key);
            sfree(ssh1key->comment);
            ssh1key->comment = dupstr(comment);
        } else {
            assert(ssh2key);
            sfree(ssh2key->comment);
            ssh2key->comment = dupstr(comment);
        }
    }

    /*
     * Swap out the public key for a different one, if asked to.
     */
    if (certfile) {
        Filename *certfilename = filename_from_str(certfile);
        LoadedFile *certfile_lf;
        const char *error = NULL;

        if (!strcmp(certfile, "-"))
            certfile_lf = lf_load_keyfile_fp(stdin, &error);
        else
            certfile_lf = lf_load_keyfile(certfilename, &error);

        filename_free(certfilename);

        if (!certfile_lf) {
            fprintf_prog(stderr, "unable to load certificate file `%s': "
                    "%s\n", certfile, error);
            RETURN(1);
        }

        char *algname = NULL;
        char *comment = NULL;
        strbuf *pub = strbuf_new();
        if (!ppk_loadpub_s(BinarySource_UPCAST(certfile_lf), &algname,
                           BinarySink_UPCAST(pub), &comment, &error)) {
            fprintf_prog(stderr, "unable to load certificate file `%s': "
                    "%s\n", certfile, error);
            strbuf_free(pub);
            sfree(algname);
            sfree(comment);
            lf_free(certfile_lf);
            RETURN(1);
        }

        lf_free(certfile_lf);
        sfree(comment);

        const ssh_keyalg *alg = find_pubkey_alg(algname);
        if (!alg) {
            fprintf_prog(stderr, "certificate file `%s' has unsupported "
                    "algorithm name `%s'\n", certfile, algname);
            strbuf_free(pub);
            sfree(algname);
            RETURN(1);
        }

        sfree(algname);

        /* Check the two public keys match apart from certificates */
        strbuf *old_basepub = strbuf_new();
        ssh_key_public_blob(ssh_key_base_key(ssh2key->key),
                            BinarySink_UPCAST(old_basepub));

        ssh_key *new_pubkey = ssh_key_new_pub(alg, ptrlen_from_strbuf(pub));
        strbuf *new_basepub = strbuf_new();
        ssh_key_public_blob(ssh_key_base_key(new_pubkey),
                            BinarySink_UPCAST(new_basepub));
        ssh_key_free(new_pubkey);

        bool match = ptrlen_eq_ptrlen(ptrlen_from_strbuf(old_basepub),
                                      ptrlen_from_strbuf(new_basepub));
        strbuf_free(old_basepub);
        strbuf_free(new_basepub);

        if (!match) {
            fprintf_prog(stderr, "certificate in `%s' does not match "
                    "public key in `%s'\n", certfile, infile);
            strbuf_free(pub);
            RETURN(1);
        }

        strbuf *priv = strbuf_new_nm();
        ssh_key_private_blob(ssh2key->key, BinarySink_UPCAST(priv));
        ssh_key *newkey = ssh_key_new_priv(
            alg, ptrlen_from_strbuf(pub), ptrlen_from_strbuf(priv));
        strbuf_free(pub);
        strbuf_free(priv);

        if (!newkey) {
            fprintf_prog(stderr, "unable to combine certificate in `%s' "
                    "with private key\n", certfile);
            RETURN(1);
        }

        ssh_key_free(ssh2key->key);
        ssh2key->key = newkey;
    } else if (remove_cert) {
        /*
         * Removing a certificate can be meaningfully done to a pure
         * public key blob, as well as a full key pair.
         */
        if (ssh2key) {
            ssh_key *newkey = ssh_key_clone(ssh_key_base_key(ssh2key->key));
            ssh_key_free(ssh2key->key);
            ssh2key->key = newkey;
        } else if (ssh2blob) {
            ptrlen algname = pubkey_blob_to_alg_name(
                ptrlen_from_strbuf(ssh2blob));

            const ssh_keyalg *alg = find_pubkey_alg_len(algname);

            if (!alg) {
                fprintf_prog(stderr, "input file `%s' has unsupported "
                        "algorithm name `%.*s'\n", infile,
                        PTRLEN_PRINTF(algname));
                RETURN(1);
            }

            ssh_key *tmpkey = ssh_key_new_pub(
                alg, ptrlen_from_strbuf(ssh2blob));
            strbuf_clear(ssh2blob);
            ssh_key_public_blob(ssh_key_base_key(tmpkey),
                                BinarySink_UPCAST(ssh2blob));
            ssh_key_free(tmpkey);
        }
    }

#ifdef _WINDOWS
    /* KiTTY: event 400 - a key generated here, with its final comment */
    if (keytype != NOKEYGEN && kitty_wev_enabled()) {
        char nbits[16], *fp = kwev_fp(ssh2key, ssh1key, ssh2blob);
        const char *v[5];
        snprintf(nbits, sizeof(nbits), "%d", bits);
        v[0] = "kittygen-cli";
        v[1] = ssh2key ? ssh_key_alg(ssh2key->key)->ssh_id : "rsa1";
        v[2] = nbits;
        v[3] = fp;
        v[4] = ssh2key ? ssh2key->comment : ssh1key ? ssh1key->comment : "";
        kitty_wev_report(KITTY_EVO_KEY_GENERATED, 0,
                         "tool keytype bits fp comment", v, 5);
        sfree(fp);
    }
#endif

    /*
     * Unless we're changing the passphrase, the old one (if any) is a
     * reasonable default.
     */
    if (!change_passphrase && old_passphrase && !new_passphrase &&
        !hello && !hello_recovery)  /* KiTTY: protection sets its own */
        new_passphrase = dupstr(old_passphrase);

#ifdef _WINDOWS
    /* KiTTY: --hello without --hello-recovery: the recovery passphrase
     * from the console, as the kittygen passphrase field. */
    if (hello && !hello_recovery && !hello_only) {
        prompts_t *p = new_prompts();
        SeatPromptResult spr;

        p->to_server = false;
        p->from_server = false;
        p->name = dupstr("Windows Hello recovery passphrase");
        add_prompt(p, dupstr("Enter recovery passphrase "
                             "(empty = none): "), false);
        add_prompt(p, dupstr("Re-enter recovery passphrase: "), false);
        spr = console_get_userpass_input(p);
        assert(spr.kind != SPRK_INCOMPLETE);
        if (spr_is_abort(spr)) {
            free_prompts(p);
            spr_error(spr);
            RETURN(1);
        }
        if (strcmp(prompt_get_result_ref(p->prompts[0]),
                   prompt_get_result_ref(p->prompts[1]))) {
            free_prompts(p);
            fprintf_prog(stderr, "passphrases do not match\n");
            RETURN(1);
        }
        hello_recovery = prompt_get_result(p->prompts[0]);
        hello_prompted = true;
        free_prompts(p);
    }
#endif

    /*
     * Prompt for a new passphrase if we have been asked to, or if
     * we have just generated a key.
     *
     * In the latter case, an exception is if we're producing text
     * output, because that output format doesn't support encryption
     * in any case.
     */
    /* KiTTY: a Hello-protected save sets its own passphrase - never ask. */
    if (!hello_recovery && !hello &&
        !new_passphrase &&
        (change_passphrase || (keytype != NOKEYGEN && outtype != TEXT))) {
        prompts_t *p = new_prompts();
        SeatPromptResult spr;

        p->to_server = false;
        p->from_server = false;
        p->name = dupstr("New SSH key passphrase");
        add_prompt(p, dupstr("Enter passphrase to save key: "), false);
        add_prompt(p, dupstr("Re-enter passphrase to verify: "), false);
        spr = console_get_userpass_input(p);
        assert(spr.kind != SPRK_INCOMPLETE);
        if (spr_is_abort(spr)) {
            free_prompts(p);
            spr_error(spr);
            RETURN(1);
        } else {
            if (strcmp(prompt_get_result_ref(p->prompts[0]),
                       prompt_get_result_ref(p->prompts[1]))) {
                free_prompts(p);
                fprintf_prog(stderr, "passphrases do not match\n");
                RETURN(1);
            }
            new_passphrase = prompt_get_result(p->prompts[0]);
            free_prompts(p);
        }
    }
    if (new_passphrase && !*new_passphrase) {
        sfree(new_passphrase);
        new_passphrase = NULL;
    }

    /* KiTTY: the key file policies on the save as it is now: the
     * passphrase known, the format of the loaded key known. A public key
     * written (-O public, -L, -l, -O text of a public key) is never
     * checked. */
    if (outtype == PRIVATE || outtype == OPENSSH_AUTO ||
        outtype == OPENSSH_NEW || outtype == SSHCOM ||
        (outtype == TEXT && (sshver == 1 ?
                             (keytype != NOKEYGEN ||
                              intype == SSH_KEYTYPE_SSH1) :
                             ssh2key != NULL))) {
        memset(&kps, 0, sizeof(kps));
        kps.format = outtype == TEXT ? KP_FMT_TEXT :
            outtype == SSHCOM ? KP_FMT_SSHCOM :
            outtype != PRIVATE ? KP_FMT_OPENSSH :
            sshver == 1 ? KP_FMT_SSH1 : KP_FMT_PPK;
        kps.hello = hello;
        kps.recovery_pass = hello_recovery && *hello_recovery;
        kps.recovery_code = hello_code;
        kps.printout = (hello || hello_recovery) && !hello_only;
        kps.encrypted = outtype != TEXT &&
            (new_passphrase || hello || kps.recovery_pass);
        kitty_kp_from_ppk(&kpp, &params);
        kps.params = &kpp;
        if ((kprefused = kitty_keypolicy_check(&kpol, &kps)) != NULL) {
            fprintf_prog(stderr, "%s\n", kprefused);
            kitty_keypolicy_report("kittygen-cli", outfile ? outfile : infile,
                                   kprefused);
            RETURN(1);
        }
#ifdef _WINDOWS
        /* the recovery passphrase entry of a .hello file: the PPK
         * policies' memory, passes or time, parallelism */
        if (kps.recovery_pass) {
            uint32_t rmem, rpasses, rpar, rms;
            kitty_hello_recovery_cost_default(&rmem, &rpasses, &rpar);
            kitty_keypolicy_recovery_cost(&kpol, &rmem, &rpasses, &rpar,
                                          &rms);
            if (!kitty_hello_recovery_cost_set(rmem, rpasses, rpar, rms)) {
                fprintf_prog(stderr, "could not wrap the key secret\n");
                RETURN(1);
            }
        }
#endif
    }

    /*
     * KiTTY (#4): route the finalised key through the shared protected-key
     * core (kitty/kitty_protkey.c) before writing output, so the CLI self-test
     * validates the encrypt->materialise round-trip on
     * every key type, format and certificate - the same core the kittygen GUI
     * holds its key in. Crypt-unavailable returns NULL and we keep the
     * original key, so behaviour is unchanged where protection is impossible.
     */
    if (ssh2key && ssh2key->key) {
#ifdef _WINDOWS
        /* Cleartext mode - warn on stderr instead of degrading silently.
         * Windows only: on the other platforms this build never protects,
         * by design, and a warning that always fires teaches people to
         * ignore it. */
        if (!kitty_protkey_available())
            fprintf(stderr, "warning: CryptProtectMemory is not working in "
                    "this process - the key was handled in unprotected "
                    "memory\n");
#endif
        KittyProtKey *pk = kitty_protkey_from_key(ssh2key->key);
        if (pk) {
            ssh_key *tmp = kitty_protkey_to_temp_key(pk);
            kitty_protkey_free(pk);
            if (tmp) {
                ssh_key_free(ssh2key->key);
                ssh2key->key = tmp;
            }
        }
    }

    /*
     * Write output.
     *
     * (In the case where outfile and outfiletmp are both NULL,
     * there is no semantic reason to initialise outfilename at
     * all; but we have to write _something_ to it or some compiler
     * will probably complain that it might be used uninitialised.)
     */
    if (outfiletmp)
        outfilename = filename_from_str(outfiletmp);
    else
        outfilename = filename_from_str(outfile ? outfile : "");

    kwev_writing = true;   /* KiTTY: from here the records below report */
    switch (outtype) {
        bool ret;
        int real_outtype;

      case PRIVATE:
        random_ref(); /* we'll need a few random bytes in the save file */
        if (sshver == 1) {
            assert(ssh1key);
            if (hello || hello_recovery) {   /* KiTTY: SSH-1 input file */
                fprintf_prog(stderr, "--hello and --hello-recovery need a "
                             "PPK file (SSH-2, -O private)\n");
                RETURN(1);
            }
            ret = rsa1_save_f(outfilename, ssh1key, new_passphrase);
            if (!ret) {
                fprintf_prog(stderr, "unable to save SSH-1 private key\n");
                RETURN(1);
            }
        } else {
            char *err = ppk_params_bad(
                &params,
                new_passphrase != NULL,
                new_passphrase ? strlen(new_passphrase) : 0);
            if (err) {
                fprintf(stderr, "puttygen: PPK parameters invalid: %s\n", err);
                sfree(err);
                RETURN(1);
            }
            /* KiTTY: Argon2 memory above the 32-bit limit. The 32-bit
             * kittygen-cli refuses (it would stop with "Out of memory" and
             * leave a broken file). The 64-bit one saves with a warning. */
            if ((new_passphrase || hello_recovery || hello) &&
                params.fmt_version == 3 &&
                params.argon2_mem > KITTY_PPK_ARGON2_MEM_32BIT_MAX) {
                char mem[24];
                /* the value of the policy PpkMemory: 32-bit refusal with
                 * the policy, 64-bit no warning (point 11) */
                bool kpmem = kpol.mand[KP_PPK_MEMORY].root != KP_ROOT_NONE &&
                    kpol.mand[KP_PPK_MEMORY].value == params.argon2_mem;
                kitty_kib_format(params.argon2_mem, mem, sizeof(mem));
#if SIZE_MAX <= 0xFFFFFFFFu
                if (kpmem)
                    fprintf_prog(stderr,
                                 KT_KGENCLI_ARGON2_MEM_32BIT_POLICY_FMT,
                                 kitty_keypolicy_root_text(
                                     kpol.mand[KP_PPK_MEMORY].root), mem);
                else
                    fprintf_prog(stderr,
                                 KT_KGENCLI_ARGON2_MEM_32BIT_REFUSED_FMT,
                                 mem);
                RETURN(1);
#else
                if (!kpmem)
                    fprintf_prog(stderr, KT_KGENCLI_ARGON2_MEM_32BIT_WARN_FMT,
                                 mem);
#endif
            }
            assert(ssh2key);
#ifdef _WINDOWS
            if (hello || hello_recovery) {
                /* KiTTY: a protected key - the file's passphrase is a random
                 * secret. The .hello file beside it holds the entries:
                 * --hello the Windows Hello entry (prompt, as kittygen), a
                 * recovery passphrase entry when one is given, with
                 * --hello-code a recovery code entry. Without --hello the
                 * recovery passphrase entry only. The printout goes to
                 * stdout ONCE: the file's passphrase or the recovery code.
                 * The Windows Hello prompt comes first: a cancelled or
                 * failed prompt leaves no file. */
                unsigned char secret[KITTY_HELLO_SECRET_LEN];
                char *printed, *container = NULL, *codetext = NULL;
                const char *recovery = hello_recovery && *hello_recovery ?
                    hello_recovery : NULL;
                if (new_passphrase) {
                    fprintf_prog(stderr, "a protected key sets its own "
                                 "passphrase - do not give one\n");
                    RETURN(1);
                }
                if (!hello && !recovery) {
                    fprintf_prog(stderr, "the recovery passphrase must not "
                                 "be empty\n");
                    RETURN(1);
                }
                if (hello && hello_recovery && !hello_prompted &&
                    !recovery) {
                    fprintf_prog(stderr, "the recovery passphrase file is "
                                 "empty\n");
                    RETURN(1);
                }
                if (!kitty_hello_new_secret(secret)) {
                    fprintf_prog(stderr, "the system random generator "
                                 "failed\n");
                    RETURN(1);
                }
                printed = kitty_hello_secret_text(secret);
                if (hello) {
                    int hret = kitty_hello_wrap_auto(NULL, secret, recovery,
                                                     &container, NULL);
                    if (hret == KITTY_HELLO_VERIFIED && container &&
                        hello_code) {
                        unsigned char code[KITTY_HELLO_SECRET_LEN];
                        char *withcode = NULL;
                        if (kitty_hello_new_secret(code)) {
                            codetext = kitty_hello_code_text(code);
                            smemclr(code, sizeof(code));
                            withcode = codetext ?
                                kitty_hello_container_append_recovery(
                                    container, codetext, secret) : NULL;
                        }
                        burnstr(container);
                        container = withcode;
                        if (!withcode)
                            hret = KITTY_HELLO_ERROR;
                    }
                    if (hret != KITTY_HELLO_VERIFIED || !container) {
                        smemclr(secret, sizeof(secret));
                        burnstr(printed);
                        burnstr(container);
                        burnstr(codetext);
                        fprintf_prog(stderr, "%s\n",
                                     hret == KITTY_HELLO_DENIED ?
                                     KT_KGEN_HELLO_CANCELLED_NOT_SAVED :
                                     KT_KGEN_HELLO_FAILED_NOT_SAVED);
                        RETURN(1);
                    }
                } else {
                    container = kitty_hello_container_create(NULL, recovery,
                                                             secret);
                }
                smemclr(secret, sizeof(secret));
                if (!printed || !container) {
                    burnstr(codetext);
                    fprintf_prog(stderr, "could not wrap the key secret\n");
                    RETURN(1);
                }
                {
                    const char *why = NULL;
                    ret = ppk_save_f_err(outfilename, ssh2key, printed,
                                         &params, &why);
                    if (!ret) {
                        fprintf_prog(stderr, "unable to save SSH-2 private "
                                     "key%s%s\n", why ? ": " : "",
                                     why ? why : "");
                        RETURN(1);
                    }
                }
                if (!kageant_hello_write_sidecar(
                        filename_to_str(outfilename), container)) {
                    remove(filename_to_str(outfilename));
                    fprintf_prog(stderr, "unable to write the .hello "
                                 "sidecar; the key file was removed\n");
                    RETURN(1);
                }
                if (!hello_only)   /* KeyHelloOnly: no printout */
                    printf("%s\n", codetext ? codetext : printed);
                burnstr(printed);
                burnstr(codetext);
                burnstr(container);
            } else
#endif
            {
                {
                    const char *why = NULL;
                    ret = ppk_save_f_err(outfilename, ssh2key,
                                         new_passphrase, &params, &why);
                    if (!ret) {
                        fprintf_prog(stderr, "unable to save SSH-2 private "
                                     "key%s%s\n", why ? ": " : "",
                                     why ? why : "");
                        RETURN(1);
                    }
                }
            }
        }
        if (outfiletmp) {
            if (!move(outfiletmp, outfile))
                RETURN(1);              /* rename failed */
        }
        break;

      case PUBLIC:
      case PUBLICO: {
        FILE *fp;

        if (outfile) {
            fp = f_open_replace(outfilename, "w", false, &out_fr);
            if (!fp) {
                fprintf(stderr, "unable to open output file\n");
                RETURN(1);   /* KiTTY: not exit() - go via out:, which wipes
                              * the key and the passphrases */
            }
        } else {
            fp = stdout;
        }

        if (sshver == 1) {
            ssh1_write_pubkey(fp, ssh1key);
        } else {
            if (!ssh2blob) {
                assert(ssh2key);
                ssh2blob = strbuf_new();
                ssh_key_public_blob(ssh2key->key, BinarySink_UPCAST(ssh2blob));
            }

            ssh2_write_pubkey(fp, ssh2key ? ssh2key->comment : origcomment,
                              ssh2blob->s, ssh2blob->len,
                              (outtype == PUBLIC ?
                               SSH_KEYTYPE_SSH2_PUBLIC_RFC4716 :
                               SSH_KEYTYPE_SSH2_PUBLIC_OPENSSH));
        }

        if (outfile && !f_replace_close(out_fr, fp, true)) {
            fprintf(stderr, "unable to write output file\n");
            RETURN(1);   /* KiTTY: safe write, the old file kept */
        }

        break;
      }

      case FP: {
        FILE *fp;
        char *fingerprint;

        if (sshver == 1) {
            assert(ssh1key);
            fingerprint = rsa_ssh1_fingerprint(ssh1key);
        } else {
            if (ssh2key) {
                fingerprint = ssh2_fingerprint(ssh2key->key, fptype);
            } else {
                assert(ssh2blob);
                fingerprint = ssh2_fingerprint_blob(
                    ptrlen_from_strbuf(ssh2blob), fptype);
            }
        }

        if (outfile) {
            fp = f_open_replace(outfilename, "w", false, &out_fr);
            if (!fp) {
                fprintf(stderr, "unable to open output file\n");
                RETURN(1);   /* KiTTY: not exit() - go via out:, which wipes
                              * the key and the passphrases */
            }
        } else {
            fp = stdout;
        }
        fprintf(fp, "%s\n", fingerprint);
        if (outfile && !f_replace_close(out_fr, fp, true)) {
            fprintf(stderr, "unable to write output file\n");
            RETURN(1);   /* KiTTY: safe write, the old file kept */
        }

        sfree(fingerprint);
        break;
      }

      case OPENSSH_AUTO:
      case OPENSSH_NEW:
      case SSHCOM:
        assert(sshver == 2);
        assert(ssh2key);
        random_ref(); /* both foreign key types require randomness,
                       * for IV or padding */
        switch (outtype) {
          case OPENSSH_AUTO:
            real_outtype = SSH_KEYTYPE_OPENSSH_AUTO;
            break;
          case OPENSSH_NEW:
            real_outtype = SSH_KEYTYPE_OPENSSH_NEW;
            break;
          case SSHCOM:
            real_outtype = SSH_KEYTYPE_SSHCOM;
            break;
          default:
            unreachable("control flow goof");
        }
        ret = export_ssh2(outfilename, real_outtype, ssh2key, new_passphrase);
        if (!ret) {
            fprintf_prog(stderr, "unable to export key\n");
            RETURN(1);
        }
        if (outfiletmp) {
            if (!move(outfiletmp, outfile))
                RETURN(1);              /* rename failed */
        }
        break;

      case TEXT: {
        key_components *kc;
        if (sshver == 1) {
            assert(ssh1key);
            kc = rsa_components(ssh1key);
        } else {
            if (ssh2key) {
                kc = ssh_key_components(ssh2key->key);
            } else {
                assert(ssh2blob);

                ptrlen algname = pubkey_blob_to_alg_name(
                    ptrlen_from_strbuf(ssh2blob));
                const ssh_keyalg *alg = find_pubkey_alg_len(algname);
                if (!alg) {
                    fprintf_prog(stderr, "cannot extract key components "
                            "from public key of unknown type '%.*s'\n",
                            PTRLEN_PRINTF(algname));
                    RETURN(1);
                }
                ssh_key *sk = ssh_key_new_pub(
                    alg, ptrlen_from_strbuf(ssh2blob));
                if (!sk) {
                    fprintf_prog(stderr, "unable to decode public key\n");
                    RETURN(1);
                }
                kc = ssh_key_components(sk);
                ssh_key_free(sk);
            }
        }

        FILE *fp;
        if (outfile) {
            fp = f_open_replace(outfilename, "w", false, &out_fr);
            if (!fp) {
                fprintf(stderr, "unable to open output file\n");
                RETURN(1);   /* KiTTY: not exit() - go via out:, which wipes
                              * the key and the passphrases */
            }
        } else {
            fp = stdout;
        }

        for (size_t i = 0; i < kc->ncomponents; i++) {
            key_component *comp = &kc->components[i];
            fprintf(fp, "%s=", comp->name);
            switch (comp->type) {
              case KCT_MPINT: {
                char *hex = mp_get_hex(comp->mp);
                fprintf(fp, "0x%s\n", hex);
                smemclr(hex, strlen(hex));
                sfree(hex);
                break;
              }
              case KCT_TEXT:
                fputs("\"", fp);
                write_c_string_literal(fp, ptrlen_from_strbuf(comp->str));
                fputs("\"\n", fp);
                break;
              case KCT_BINARY: {
                /*
                 * Display format for binary key components is to show
                 * them as base64, with a wrapper so that the actual
                 * printed string is along the lines of
                 * 'b64("aGVsbG8sIHdvcmxkCg==")'.
                 *
                 * That's a compromise between not being too verbose
                 * for a human reader, and still being reasonably
                 * friendly to people pasting the output of this
                 * 'puttygen --dump' option into Python code (which
                 * the format is designed to permit in general).
                 *
                 * Python users pasting a dump containing one of these
                 * will have to define a function 'b64' in advance
                 * which takes a string, which you can do most easily
                 * using this import statement, as seen in
                 * cryptsuite.py:
                 *
                 * from base64 import b64decode as b64
                 */
                fputs("b64(\"", fp);
                char b64[4];
                for (size_t j = 0; j < comp->str->len; j += 3) {
                    size_t len = comp->str->len - j;
                    if (len > 3) len = 3;
                    base64_encode_atom(comp->str->u + j, len, b64);
                    fwrite(b64, 1, 4, fp);
                }
                fputs("\")\n", fp);
                break;
              }
              default:
                unreachable("bad key component type");
            }
        }

        if (outfile && !f_replace_close(out_fr, fp, true)) {
            fprintf(stderr, "unable to write output file\n");
            RETURN(1);   /* KiTTY: safe write, the old file kept */
        }
        key_components_free(kc);
        break;
      }

      case CERTINFO: {
        if (sshver == 1) {
            fprintf_prog(stderr, "SSH-1 keys cannot contain "
                    "certificates\n");
            RETURN(1);
        }

        const ssh_keyalg *alg;
        ssh_key *sk;
        bool sk_allocated = false;

        if (ssh2key) {
            sk = ssh2key->key;
            alg = ssh_key_alg(sk);
        } else {
            assert(ssh2blob);
            ptrlen algname = pubkey_blob_to_alg_name(
                ptrlen_from_strbuf(ssh2blob));
            alg = find_pubkey_alg_len(algname);
            if (!alg) {
                fprintf_prog(stderr, "cannot extract certificate info "
                        "from public key of unknown type '%.*s'\n",
                        PTRLEN_PRINTF(algname));
                RETURN(1);
            }
            sk = ssh_key_new_pub(alg, ptrlen_from_strbuf(ssh2blob));
            if (!sk) {
                fprintf_prog(stderr, "unable to decode public key\n");
                RETURN(1);
            }
            sk_allocated = true;
        }

        if (!alg->is_certificate) {
            fprintf_prog(stderr, "key is not a certificate\n");
        } else {
            SeatDialogText *text = ssh_key_cert_info(sk);

            FILE *fp;
            if (outfile) {
                fp = f_open_replace(outfilename, "w", false, &out_fr);
                if (!fp) {
                    fprintf(stderr, "unable to open output file\n");
                    RETURN(1);   /* see above */
                }
            } else {
                fp = stdout;
            }

            for (SeatDialogTextItem *item = text->items,
                     *end = item+text->nitems; item < end; item++) {
                switch (item->type) {
                  case SDT_MORE_INFO_KEY:
                    fprintf(fp, "%s", item->text);
                    break;
                  case SDT_MORE_INFO_VALUE_SHORT:
                    fprintf(fp, ": %s\n", item->text);
                    break;
                  case SDT_MORE_INFO_VALUE_BLOB:
                    fprintf(fp, ":\n%s\n", item->text);
                    break;
                  default:
                    break;
                }
            }

            if (outfile && !f_replace_close(out_fr, fp, true)) {
                fprintf(stderr, "unable to write output file\n");
                RETURN(1);   /* KiTTY: safe write, the old file kept */
            }

            seat_dialog_text_free(text);
        }

        if (sk_allocated)
            ssh_key_free(sk);
        break;
      }
    }

  out:

    #undef RETURN

    free(kprefused);
    kitty_keypolicy_free(&kpol);

#ifdef _WINDOWS
    /*
     * KiTTY: events 401 (a private key written), 402 (a public key written
     * to a file) and 403 (its passphrase changed), saved or failed - the
     * reason the last error printed. Never a passphrase.
     */
    if (kwev_writing && outfile && kitty_wev_enabled()) {
        bool ok = exit_status == 0;
        char *fp = kwev_fp(ssh2key, ssh1key, ssh2blob);
        const char *prot = (hello || hello_recovery) ? "hello" :
            new_passphrase ? "passphrase" : "none";
        if (outtype == PRIVATE || outtype == OPENSSH_AUTO ||
            outtype == OPENSSH_NEW || outtype == SSHCOM) {
            const char *v[8];
            v[0] = "kittygen-cli";
            v[1] = fp;
            v[2] = (ssh2key && ssh2key != SSH2_WRONG_PASSPHRASE) ?
                ssh2key->comment : ssh1key ? ssh1key->comment : "";
            v[3] = outfile;
            v[4] = outtype == SSHCOM ? "ssh.com" :
                outtype != PRIVATE ? "openssh" :
                sshver == 1 ? "ssh1" :
                params.fmt_version == 2 ? "ppk2" : "ppk3";
            v[5] = prot;
            v[6] = ok ? "saved" : "failed";
            v[7] = ok ? "" : kwev_last_error;
            kitty_wev_report(KITTY_EVO_PRIVATE_SAVED, !ok,
                             "tool fp comment path format protection result "
                             "reason", v, 8);
            if (ok && change_passphrase) {
                const char *w[4];
                w[0] = "kittygen-cli";
                w[1] = fp;
                w[2] = outfile;
                w[3] = prot;
                kitty_wev_report(KITTY_EVO_PASSPHRASE_CHANGED, 0,
                                 "tool fp path protection", w, 4);
            }
        } else if (outtype == PUBLIC || outtype == PUBLICO) {
            const char *v[6];
            v[0] = "kittygen-cli";
            v[1] = fp;
            v[2] = outfile;
            v[3] = sshver == 1 ? "ssh1" :
                outtype == PUBLIC ? "rfc4716" : "openssh";
            v[4] = ok ? "saved" : "failed";
            v[5] = ok ? "" : kwev_last_error;
            kitty_wev_report(KITTY_EVO_PUBLIC_SAVED, !ok,
                             "tool fp path format result reason", v, 6);
        }
        sfree(fp);
    }
#else
    (void)kwev_writing;
#endif

    if (old_passphrase) {
        smemclr(old_passphrase, strlen(old_passphrase));
        sfree(old_passphrase);
    }
    if (new_passphrase) {
        smemclr(new_passphrase, strlen(new_passphrase));
        sfree(new_passphrase);
    }
    if (hello_recovery) {
        smemclr(hello_recovery, strlen(hello_recovery));
        sfree(hello_recovery);
    }

    if (ssh1key) {
        freersakey(ssh1key);
        sfree(ssh1key);
    }
    if (ssh2key && ssh2key != SSH2_WRONG_PASSPHRASE) {
        sfree(ssh2key->comment);
        if (ssh2key->key)
            ssh_key_free(ssh2key->key);
        sfree(ssh2key);
    }
    if (ssh2blob)
        strbuf_free(ssh2blob);
    sfree(origcomment);
    if (infilename)
        filename_free(infilename);
    if (infile_lf)
        lf_free(infile_lf);
    if (outfilename)
        filename_free(outfilename);
    sfree(outfiletmp);

    return exit_status;
}
