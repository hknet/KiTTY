/*
 * PuTTY key generation front end (Windows).
 */

#include <time.h>
#include <stdio.h>
#include <stdlib.h>
#include <assert.h>

#include "putty.h"
#include "ssh.h"
#include "kitty/kitty_hello.h"       /* KiTTY: Hello-protected keys */
#include "kitty/kitty_sk.h"          /* KiTTY: FIDO keys made on the device */
#include "kitty/kitty_hello_keys.h"
#include "kitty/kitty_hello_ui.h"   /* the shared printout window */

/* the one place this app names itself to the shared Hello UI */
#define KG_APPNAME "KiTTY++ Key Generator"
#include "sshkeygen.h"
#include "mpint.h"                     /* mp_free, for burn_key_state */
#include "crypto/ecc.h"                /* ecc_*_point_free, ditto */
#include "licence.h"
#include "security-api.h"
#include "puttygen-rc.h"
#include "../kitty/kitty_title.h"   /* KiTTY: shared title composer */
#include "../kitty/kitty_protkey.h" /* KiTTY: in-memory key protection */
#include "../kitty/kitty_theme.h"      /* KiTTY: dark mode for the dialogs */
#include "../kitty/kitty_theme_pref.h" /* KiTTY: the app-wide theme setting */
#include "../kitty/kitty_testdoor_settings.h" /* KiTTY: KITTY_TEST_SETTINGS_DUMP, test builds */

#include <commctrl.h>
#include "../kitty/kitty_notice.h"   /* the themed startup notice */
#include "../kitty/kitty_text.h"     /* KiTTY: shared captions and menu words */
#include "../kitty/kitty_kib.h"      /* KiTTY: Argon2 memory with K, M or G */
#include "../kitty/kitty_keypolicy_ppk.h"   /* KiTTY: the key file policies */
#include "../kitty/kitty_renameguard.h"  /* KiTTY: refuse a foreign file name */
#include "../kitty/kitty_selfcheck.h"    /* KiTTY: refuse a file changed after release */
#include "kitty_buildlabel.h"   /* the test build's label, if this is one */
#include "../kitty/kitty_winerr.h"   /* kitty_win_reason: Windows' reason, for the reports */
#include "../kitty/kitty_winevent.h" /* KiTTY: keys in the Windows Event Log */
#include "../kitty/kitty_auxpos.h"   /* KiTTY: kitty_auxpos_centre */
#include "../kitty/kitty_msgbox.h"   /* KiTTY: message boxes centred over their owner */
#include "../kitty/kitty_busy_input.h"   /* KiTTY: the window during a key file load or save */

#ifdef MSVC4
#define ICON_BIG        1
#endif

#define WM_DONEKEY (WM_APP + 1)

/* KiTTY: RSA 3072 = the 128-bit level (NIST SP 800-57), OpenSSH's default
 * since 8.0. The warning below stays at 2048. */
#define DEFAULT_KEY_BITS 3072
#define MIN_RECOMMENDED_BITS 3072          /* NSA CNSA 1.0: RSA >= 3072 */
/* KiTTY: P-384 (index into ec_nist_curve_lengths = 256, 384, 521) */
#define DEFAULT_ECCURVE_INDEX 1
#define DEFAULT_EDCURVE_INDEX 0

static Filename *cmdline_keyfile = NULL;
static ptrlen cmdline_demo_keystr;
static Filename *demo_screenshot_filename = NULL;

/*
 * Print a modal (Really Bad) message box and perform a fatal exit.
 */
void modalfatalbox(const char *fmt, ...)
{
    va_list ap;
    char *stuff;

    va_start(ap, fmt);
    stuff = dupvprintf(fmt, ap);
    va_end(ap);
    MessageBox(NULL, stuff, KT_CAP_KITTYGEN_FATAL,
               MB_SYSTEMMODAL | MB_ICONERROR | MB_OK);
    sfree(stuff);
    exit(1);
}

/*
 * Print a non-fatal message box and do not exit.
 */
void nonfatal(const char *fmt, ...)
{
    va_list ap;
    char *stuff;

    va_start(ap, fmt);
    stuff = dupvprintf(fmt, ap);
    va_end(ap);
    MessageBox(NULL, stuff, KT_CAP_KITTYGEN_ERROR,
               MB_SYSTEMMODAL | MB_ICONERROR | MB_OK);
    sfree(stuff);
}

/* ----------------------------------------------------------------------
 * ProgressReceiver implementation.
 */

#define PROGRESSRANGE 65535

struct progressphase {
    double startpoint, total;
    /* For exponential phases */
    double exp_probability, exp_current_value;
};

struct progress {
    size_t nphases, phasessize;
    struct progressphase *phases, *currphase;

    double scale;
    HWND progbar;

    ProgressReceiver rec;
};

static ProgressPhase win_progress_add_linear(
    ProgressReceiver *prog, double overall_cost) {
    struct progress *p = container_of(prog, struct progress, rec);

    sgrowarray(p->phases, p->phasessize, p->nphases);
    int phase = p->nphases++;

    p->phases[phase].total = overall_cost;

    ProgressPhase ph = { .n = phase };
    return ph;
}

static ProgressPhase win_progress_add_probabilistic(
    ProgressReceiver *prog, double cost_per_attempt, double probability) {
    struct progress *p = container_of(prog, struct progress, rec);

    sgrowarray(p->phases, p->phasessize, p->nphases);
    int phase = p->nphases++;

    p->phases[phase].exp_probability = 1.0 - probability;
    p->phases[phase].exp_current_value = 1.0;
    /* Expected number of attempts = 1 / probability of attempt succeeding */
    p->phases[phase].total = cost_per_attempt / probability;

    ProgressPhase ph = { .n = phase };
    return ph;
}

static void win_progress_ready(ProgressReceiver *prog)
{
    struct progress *p = container_of(prog, struct progress, rec);

    double total = 0;
    for (int i = 0; i < p->nphases; i++) {
        p->phases[i].startpoint = total;
        total += p->phases[i].total;
    }
    p->scale = PROGRESSRANGE / total;

    SendMessage(p->progbar, PBM_SETRANGE, 0, MAKELPARAM(0, PROGRESSRANGE));
}

static void win_progress_start_phase(ProgressReceiver *prog,
                                     ProgressPhase phase)
{
    struct progress *p = container_of(prog, struct progress, rec);

    assert(phase.n < p->nphases);
    p->currphase = &p->phases[phase.n];
}

static void win_progress_update(struct progress *p, double phasepos)
{
    double position = (p->currphase->startpoint +
                       p->currphase->total * phasepos);
    position *= p->scale;
    if (position < 0)
        position = 0;
    if (position > PROGRESSRANGE)
        position = PROGRESSRANGE;

    SendMessage(p->progbar, PBM_SETPOS, (WPARAM)position, 0);
}

static void win_progress_report(ProgressReceiver *prog, double progress)
{
    struct progress *p = container_of(prog, struct progress, rec);

    win_progress_update(p, progress);
}

static void win_progress_report_attempt(ProgressReceiver *prog)
{
    struct progress *p = container_of(prog, struct progress, rec);

    p->currphase->exp_current_value *= p->currphase->exp_probability;
    win_progress_update(p, 1.0 - p->currphase->exp_current_value);
}

static void win_progress_report_phase_complete(ProgressReceiver *prog)
{
    struct progress *p = container_of(prog, struct progress, rec);

    win_progress_update(p, 1.0);
}

static const ProgressReceiverVtable win_progress_vt = {
    .add_linear = win_progress_add_linear,
    .add_probabilistic = win_progress_add_probabilistic,
    .ready = win_progress_ready,
    .start_phase = win_progress_start_phase,
    .report = win_progress_report,
    .report_attempt = win_progress_report_attempt,
    .report_phase_complete = win_progress_report_phase_complete,
};

static void win_progress_initialise(struct progress *p)
{
    p->nphases = p->phasessize = 0;
    p->phases = p->currphase = NULL;
    p->rec.vt = &win_progress_vt;
}

static void win_progress_cleanup(struct progress *p)
{
    sfree(p->phases);
}

struct PassphraseProcStruct {
    char **passphrase;
    char *comment;
    int hello;          /* KiTTY: the file is Hello-protected - the prompt
                         * then names the recovery doors, not "passphrase" */
};

/*
 * Dialog-box function for the passphrase box.
 */
static INT_PTR CALLBACK PassphraseProc(HWND hwnd, UINT msg,
                                       WPARAM wParam, LPARAM lParam)
{
    static char **passphrase = NULL;
    struct PassphraseProcStruct *p;

    switch (msg) {
      case WM_INITDIALOG:
        SetForegroundWindow(hwnd);
        SetWindowPos(hwnd, HWND_TOP, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);

        /* KiTTY: centred over the kittygen window. Was: the screen. */
        kitty_auxpos_centre(hwnd, GetWindow(hwnd, GW_OWNER));

        p = (struct PassphraseProcStruct *) lParam;
        passphrase = p->passphrase;
        if (p->hello)
            SetDlgItemText(hwnd, 100,
                KT_KGEN_PASS_PROMPT_HELLO);
        if (p->comment)
            SetDlgItemText(hwnd, 101, p->comment);
        burnstr(*passphrase);
        *passphrase = dupstr("");
        SetDlgItemText(hwnd, 102, *passphrase);
        return 0;
      case WM_COMMAND:
        switch (LOWORD(wParam)) {
          case IDOK:
            if (*passphrase)
                EndDialog(hwnd, 1);
            else
                MessageBeep(0);
            return 0;
          case IDCANCEL:
            EndDialog(hwnd, 0);
            return 0;
          case 102:                    /* edit box */
            if ((HIWORD(wParam) == EN_CHANGE) && passphrase) {
                burnstr(*passphrase);
                *passphrase = GetDlgItemText_alloc(hwnd, 102);
            }
            return 0;
        }
        return 0;
      case WM_CLOSE:
        EndDialog(hwnd, 0);
        return 0;
    }
    return 0;
}

static void try_get_dlg_item_uint32(HWND hwnd, int id, uint32_t *out)
{
    char buf[128];
    if (!GetDlgItemText(hwnd, id, buf, sizeof(buf)))
        return;

    if (!*buf)
        return;

    char *end;
    unsigned long val = strtoul(buf, &end, 10);
    if (*end)
        return;

    if ((val >> 16) >> 16)
        return;

    *out = val;
}

static ppk_save_parameters save_params;

/* KiTTY: the key file policies, read at start. kg_hello_locked: the
 * policy KeyRequireHello holds "Protect with Windows Hello" checked
 * (greyed out). */
static kitty_keypolicy kg_pol;
static bool kg_hello_locked;

/* The mandatory PPK policy values over save_params (minimum: raised to,
 * exact: set). */
static void kg_policy_mandatory(void)
{
    kitty_kp_params k;
    kitty_kp_from_ppk(&k, &save_params);
    kitty_keypolicy_start(&kg_pol, &k, true);
    kitty_kp_to_ppk(&save_params, &k);
}

/*
 * Dialog-box function for the Licence box.
 */
static INT_PTR CALLBACK LicenceProc(HWND hwnd, UINT msg,
                                    WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
      case WM_INITDIALOG: {
        /* KiTTY: centred over its owner. Was: the screen. */
        kitty_auxpos_centre(hwnd, GetWindow(hwnd, GW_OWNER));

        SetDlgItemText(hwnd, 1000, LICENCE_TEXT("\r\n\r\n"));
        return 1;
      }
      case WM_COMMAND:
        switch (LOWORD(wParam)) {
          case IDOK:
          case IDCANCEL:
            EndDialog(hwnd, 1);
            return 0;
        }
        return 0;
      case WM_CLOSE:
        EndDialog(hwnd, 1);
        return 0;
    }
    return 0;
}

/* kitty_auxpos.c: DPI/monitor-safe placement + position and size memory. */
#include "../kitty/kitty_auxpos.h"
#include "../kitty/kitty_inikeys.h"   /* KR_DLGPOS_*: the remembered windows' names */
int kitty_inifile_registry_authoritative(void);   /* kitty_inifile.c */

/* KiTTY: the About box is now a single NON-modal (modeless) window. */
static HWND kitty_about_dlg = NULL;
static void kitty_show_about_modeless(HWND owner);

/*
 * Dialog-box function for the About box.
 */
static INT_PTR CALLBACK AboutProc(HWND hwnd, UINT msg,
                                  WPARAM wParam, LPARAM lParam)
{
    switch (msg) {
      case WM_INITDIALOG:
        /* KiTTY: place over the calling window (or a remembered spot), DPI/multi-
         * monitor-safe, instead of the old desktop-centre. */
        kitty_auxpos_apply(hwnd, KR_DLGPOS_KG_ABOUT, GetWindow(hwnd, GW_OWNER), 0);

        {
            char *buildinfo_text = buildinfo("\r\n");
#ifdef KITTY_TEST_BUILD_LABEL
            const char *testbuild = "\r\n*** TEST BUILD: " KITTY_TEST_BUILD_LABEL " ***";
#else
            const char *testbuild = "";
#endif
            char *text = dupprintf(
                "KiTTY++ Key Generator\r\n\r\n%s%s\r\n\r\n%s\r\n\r\n%s"
                "\r\n\r\n%s\r\n\r\n%s",
                ver, testbuild, buildinfo_text,
                "KiTTY++ (c) " SHORT_COPYRIGHT_DETAILS " - https://github.com/hknet/KiTTY",
                "KiTTY (c) 2007-2013 Cyril Dupont - https://www.9bis.net/kitty/",
                "Based on PuTTY (c) " PUTTY_COPYRIGHT_DETAILS ". All rights reserved.");
            sfree(buildinfo_text);
            SetDlgItemText(hwnd, 1000, text);
            MakeDlgItemBorderless(hwnd, 1000);
            sfree(text);
        }
        return 1;
      case WM_COMMAND:
        switch (LOWORD(wParam)) {
          case IDOK:
          case IDCANCEL:
            DestroyWindow(hwnd);
            return 0;
          case 101:
            EnableWindow(hwnd, 0);
            DialogBox(hinst, MAKEINTRESOURCE(214), hwnd, LicenceProc);
            EnableWindow(hwnd, 1);
            SetActiveWindow(hwnd);
            return 0;
          case 102:
            /* Load web browser */
            ShellExecute(hwnd, "open",
                         "https://github.com/hknet/KiTTY",
                         0, 0, SW_SHOWDEFAULT);
            return 0;
        }
        return 0;
      case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
      case WM_DESTROY:
        kitty_auxpos_save(hwnd, KR_DLGPOS_KG_ABOUT);
        kitty_about_dlg = NULL;
        return 0;
    }
    return 0;
}

/* KiTTY: one non-modal About window (over the owner, remembered position),
 * reused if already open. Mouse-driven, so no dialog-message pump is needed. */
static void kitty_show_about_modeless(HWND owner)
{
    if (kitty_about_dlg && IsWindow(kitty_about_dlg)) {
        SetForegroundWindow(kitty_about_dlg);
        return;
    }
    kitty_about_dlg = CreateDialog(hinst, MAKEINTRESOURCE(213), owner, AboutProc);
    if (kitty_about_dlg) {
        ShowWindow(kitty_about_dlg, SW_SHOW);
        SetForegroundWindow(kitty_about_dlg);
    }
}

typedef enum {RSA, DSA, ECDSA, EDDSA, MLDSA} keytype;

/*
 * Thread to generate a key.
 */
struct rsa_key_thread_params {
    HWND progressbar;                  /* notify this with progress */
    HWND dialog;                       /* notify this on completion */
    int key_bits;                      /* bits in key modulus (RSA, DSA) */
    int curve_bits;                    /* bits in elliptic curve (ECDSA) */
    keytype keytype;
    const PrimeGenerationPolicy *primepolicy;
    bool rsa_strong;
    /* KiTTY: ML-DSA - the composite type */
    const ssh_keyalg *mldsa_alg;
    /*
     * KiTTY: the key under construction lives HERE, in memory the thread
     * owns, not in the dialog's state. The dialog can be closed while the
     * thread runs (its state is then freed). Ownership moves at the end:
     *   KG_RUNNING   -> KG_DONE      the thread posts WM_DONEKEY with these
     *                                params, the dialog moves the key into
     *                                its state and frees the params
     *   KG_RUNNING   -> KG_ABANDONED the dialog closed first: the thread
     *                                burns the key and frees the params
     * One InterlockedCompareExchange each side decides which of the two.
     */
    volatile LONG fate;
    ssh_key *mldsa_key;
    union {
        RSAKey key;
        struct dsa_key dsakey;
        struct ecdsa_key eckey;
        struct eddsa_key edkey;
    } k;
};
enum { KG_RUNNING, KG_DONE, KG_ABANDONED };

#ifdef KITTY_TEST_BUILD_LABEL
/* Test builds with KITTY_TEST_KEYGEN_TRACE=<file>: one line per step of a
 * generation's hand-over. */
static void kg_trace(const char *step)
{
    const char *path = getenv("KITTY_TEST_KEYGEN_TRACE");
    FILE *f;
    if (path && *path && (f = fopen(path, "a")) != NULL) {
        fprintf(f, "%s %lu\n", step, (unsigned long)GetTickCount());
        fclose(f);
    }
}
#define KG_TRACE(s) kg_trace(s)
#else
#define KG_TRACE(s) ((void)0)
#endif

/*
 * KiTTY: free the components of a generated key held in place in `k`
 * (never a separate allocation: the bodies of dsa_freekey / ec*_freekey /
 * freersakey minus a final sfree of the container). mp_free zeroes what it
 * frees: releasing the components IS the wipe of the secret numbers.
 * Shared by the dialog (free_current_ssh2_key) and the generation thread.
 */
static void kg_free_key_in_place(keytype type, RSAKey *key,
                                 struct dsa_key *dsakey,
                                 struct ecdsa_key *eckey,
                                 struct eddsa_key *edkey)
{
    switch (type) {
      case DSA:
        if (dsakey->p) { mp_free(dsakey->p); dsakey->p = NULL; }
        if (dsakey->q) { mp_free(dsakey->q); dsakey->q = NULL; }
        if (dsakey->g) { mp_free(dsakey->g); dsakey->g = NULL; }
        if (dsakey->y) { mp_free(dsakey->y); dsakey->y = NULL; }
        if (dsakey->x) { mp_free(dsakey->x); dsakey->x = NULL; }
        break;
      case ECDSA:
        if (eckey->publicKey) {
            ecc_weierstrass_point_free(eckey->publicKey);
            eckey->publicKey = NULL;
        }
        if (eckey->privateKey) {
            mp_free(eckey->privateKey);
            eckey->privateKey = NULL;
        }
        break;
      case EDDSA:
        if (edkey->publicKey) {
            ecc_edwards_point_free(edkey->publicKey);
            edkey->publicKey = NULL;
        }
        if (edkey->privateKey) {
            mp_free(edkey->privateKey);
            edkey->privateKey = NULL;
        }
        break;
      case RSA:
        freersakey(key);
        break;
      case MLDSA:
        break;                         /* never in place */
    }
}

/* KiTTY: a generation nobody takes: its key burned, the params wiped
 * (smemclr) and freed. Called by the thread (dialog closed first) or by
 * the dialog (closed between the thread's end and WM_DONEKEY). */
static void kg_params_burn(struct rsa_key_thread_params *params)
{
    kg_free_key_in_place(params->keytype, &params->k.key, &params->k.dsakey,
                         &params->k.eckey, &params->k.edkey);
    if (params->mldsa_key)
        ssh_key_free(params->mldsa_key);
    smemclr(params, sizeof(*params));
    sfree(params);
}

static DWORD WINAPI generate_key_thread(void *param)
{
    struct rsa_key_thread_params *params =
        (struct rsa_key_thread_params *) param;
    struct progress prog;
    prog.progbar = params->progressbar;

    win_progress_initialise(&prog);
    KG_TRACE("thread start");

    PrimeGenerationContext *pgc = primegen_new_context(params->primepolicy);

    if (params->keytype == DSA)
        dsa_generate(&params->k.dsakey, params->key_bits, pgc, &prog.rec);
    else if (params->keytype == ECDSA)
        ecdsa_generate(&params->k.eckey, params->curve_bits);
    else if (params->keytype == EDDSA)
        eddsa_generate(&params->k.edkey, params->curve_bits);
    else if (params->keytype == MLDSA)
        params->mldsa_key = mldsa_generate(params->mldsa_alg);
    else
        rsa_generate(&params->k.key, params->key_bits, params->rsa_strong,
                     pgc, &prog.rec);

    primegen_free_context(pgc);
    win_progress_cleanup(&prog);

    /* KiTTY: hand the key over, or burn it when the dialog is gone. After
     * a successful KG_DONE the params belong to the dialog: not touched
     * again here. */
    HWND dialog = params->dialog;
    if (InterlockedCompareExchange(&params->fate, KG_DONE, KG_RUNNING)
        == KG_RUNNING) {
        KG_TRACE("thread end: handed over");
        PostMessage(dialog, WM_DONEKEY, 0, (LPARAM)params);
    } else {
        KG_TRACE("thread end: burned");
        kg_params_burn(params);
    }
    return 0;
}

struct InitialParams {
    int keybutton;
    int primepolicybutton;
    bool rsa_strong;
    FingerprintType fptype;
    int keybits;
    int eccurve_index, edcurve_index;
    int mldsa_index;                   /* KiTTY: 0 = ML-DSA-44, 1 = 87 */
};

struct MainDlgState {
    bool generation_thread_exists;
    struct rsa_key_thread_params *gen_params;   /* KiTTY: the generation in flight */
    bool key_exists;
    /* KiTTY: event 403 - the key on screen has a file (loaded, or saved
     * once), and its protection was edited since (the passphrase fields or
     * the Windows Hello box). Nothing derived from a passphrase is kept. */
    bool kitty_pp_from_file, kitty_pp_edited;
    /* KiTTY: the key on screen differs from every file written or read:
     * generated, or edited after a load or save (comment, passphrase,
     * certificate, Windows Hello protection). */
    bool kg_dirty;
    int entropy_got, entropy_required;
    strbuf *entropy;
    ULONG entropy_prev_msgtime;
    int key_bits, curve_bits;
    bool ssh2;
    keytype keytype;
    /* KiTTY: ML-DSA keys are allocated by mldsa_generate(), not built in
     * the union below. The thread leaves the key here for WM_DONEKEY. */
    const ssh_keyalg *mldsa_alg;
    ssh_key *mldsa_gen;
    const PrimeGenerationPolicy *primepolicy;
    bool rsa_strong;
    FingerprintType fptype;
    char **commentptr;                 /* points to key.comment or ssh2key.comment */
    char *loaded_path;   /* KiTTY: file the key was loaded from (Hello state) */
    char *save_path;     /* KiTTY: the key's file, loaded or saved as PPK:
                          * the start name of "Save private key as:" */
    int save_type;       /* KiTTY: its format (SSH_KEYTYPE_*) */
    bool save_by_comment; /* KiTTY: a generated key without a file: the start
                           * name from the key comment */
    char *hello_saved_path;  /* KiTTY: protected copy written this session */
    ssh2_userkey ssh2key;
    union {
        RSAKey key;
        struct dsa_key dsakey;
        struct ecdsa_key eckey;
        struct eddsa_key edkey;
    };
    HMENU filemenu, keymenu, cvtmenu;
    /*
     * KiTTY: when non-NULL, the SSH-2 private key is held ENCRYPTED in this
     * blob (CryptProtectMemory) and ssh2key.key is only a PUBLIC-key
     * stand-in - see protect_current_ssh2_key() below. NULL means cleartext
     * mode: ssh2key.key is the real live key (crypt API unavailable, or an
     * SSH-1 key, which this scheme does not cover).
     */
    KittyProtKey *protkey2;
};

/*
 * KiTTY: destroy the private key material this dialog is holding.
 *
 * A GENERATED key lives in the anonymous union above, inside this
 * heap-allocated state struct, and WM_DONEKEY points state->ssh2key.key at
 * that interior member. ssh_key_free() must therefore NOT be used on it - it
 * would sfree() a pointer that was never separately allocated. Nothing freed
 * it any other way either, so every generated key's bignums stayed in the heap
 * unwiped until the process died, and a second Generate in the same session
 * stranded the first key as well. mp_free() zeroes what it frees, so releasing
 * the components IS the wipe; afterwards the union holds only NULL pointers,
 * an algorithm vtable and a curve pointer - nothing secret.
 *
 * A LOADED key is the other case: update_ui_after_load() structure-copies an
 * ssh2_userkey whose ->key IS a normal heap allocation, and that one does want
 * ssh_key_free(). The two are told apart by asking whether ssh2key.key points
 * into our own union.
 *
 * The same distinction is what the certificate paths need: they free the
 * current key only to install a replacement, and used to call ssh_key_free()
 * unconditionally - which killed the process outright on a generated key.
 */

/*
 * Release state->ssh2key.key, whichever of the two kinds it is, and NULL it.
 * Touches nothing else - not the comment, not key_exists - so it also serves
 * the certificate paths, which free the current key only to install a
 * replacement.
 */
static void free_current_ssh2_key(struct MainDlgState *state)
{
    ssh_key *k = state->ssh2key.key;
    if (!k)
        return;

    bool in_place = (k == &state->key.sshk   || k == &state->dsakey.sshk ||
                     k == &state->eckey.sshk || k == &state->edkey.sshk);

    if (!in_place)
        ssh_key_free(k);
    else
        kg_free_key_in_place(state->keytype, &state->key, &state->dsakey,
                             &state->eckey, &state->edkey);

    state->ssh2key.key = NULL;
}

/*
 * Wipe everything the dialog holds. Safe to call at any time: with no key - or
 * while the generation thread is still running, which is exactly when
 * key_exists is false - it does nothing.
 */
static void burn_key_state(struct MainDlgState *state)
{
    if (!state->key_exists)
        return;

    /* KiTTY: drop the encrypted in-memory copy along with the live key.
     * This single hook covers all three callers: close, regenerate, and
     * load-over-an-existing-key. */
    if (state->protkey2) {
        kitty_protkey_free(state->protkey2);
        state->protkey2 = NULL;
    }

    if (state->ssh2) {
        free_current_ssh2_key(state);
        sfree(state->ssh2key.comment);
        state->ssh2key.comment = NULL;
    } else {
        freersakey(&state->key);       /* frees and NULLs the comment too */
    }

    state->commentptr = NULL;
    state->key_exists = false;
}

/*
 * KiTTY: hold the SSH-2 private key ENCRYPTED in memory instead of live for
 * the whole life of the window. On a clean close the wipes above run, but a
 * crash or kill never runs them, so the plaintext could otherwise survive in
 * the pagefile / hibernation file / a crash dump. Mirrors what kageant does
 * for held keys, via the shared kitty_protkey core.
 *
 * The trick that keeps this small: after protecting the private key we
 * replace ssh2key.key with a PUBLIC-only stand-in key (ssh_key_new_pub of
 * its own public blob). Every public-only site - fingerprint, the
 * authorized_keys text, Save public key, the cert-info dialog, the menu
 * enable checks - keeps working unchanged on the stand-in. Only the four
 * private-using sites (Save private key, the exports, add/remove
 * certificate) materialise the real key, for just the instant of use.
 *
 * The stand-in is a normal heap key, so free_current_ssh2_key()'s in_place
 * test naturally takes the ssh_key_free() path for it afterwards.
 */

/*
 * Protect state->ssh2key.key into state->protkey2 and swap in the public
 * stand-in. Call only when ssh2key.key is a real private key. On any
 * failure the live key is left in place - cleartext mode, no worse than
 * before this feature.
 */
static void protect_current_ssh2_key(struct MainDlgState *state)
{
    ssh_key *k = state->ssh2key.key;
    if (!k || !ssh_key_has_private(k))
        return;                        /* nothing secret to protect */

    /* A stale blob from a previous key must not survive a new live key -
     * materialising would silently resurrect the OLD key. */
    if (state->protkey2) {
        kitty_protkey_free(state->protkey2);
        state->protkey2 = NULL;
    }

    KittyProtKey *pk = kitty_protkey_from_key(k);
    if (!pk) {
        /* Cleartext mode. The user already heard about it: the startup
         * notice (WM_INITDIALOG above) says so before any key exists. */
        return;                        /* crypt API unavailable */
    }

    /* Build the stand-in BEFORE freeing the live key. */
    strbuf *pub = strbuf_new();
    ssh_key_public_blob(k, BinarySink_UPCAST(pub));
    ssh_key *standin = ssh_key_new_pub(ssh_key_alg(k),
                                       ptrlen_from_strbuf(pub));
    strbuf_free(pub);
    if (!standin) {
        kitty_protkey_free(pk);
        return;
    }

    free_current_ssh2_key(state);      /* union-aware */
    state->ssh2key.key = standin;
    state->protkey2 = pk;
}

/*
 * KiTTY: Argon2 memory above KITTY_PPK_ARGON2_MEM_32BIT_MAX. A 32-bit
 * KiTTY++ program cannot allocate it as one block. The 32-bit kittygen
 * refuses the save (it would stop with "Out of memory"). The 64-bit
 * kittygen shows a Yes/No confirmation before it saves a key that 32-bit
 * programs can run out of memory with.
 */
static bool kitty_kgen_argon2_mem_ok(HWND hwnd,
                                     const ppk_save_parameters *p,
                                     bool encrypted)
{
    char *m, mem[24];
    /* KiTTY: the value of the policy PpkMemory: 32-bit refusal with the
     * policy, 64-bit no question (point 11) */
    bool policy = kg_pol.mand[KP_PPK_MEMORY].root != KP_ROOT_NONE &&
        kg_pol.mand[KP_PPK_MEMORY].value == p->argon2_mem;
    if (!encrypted || p->fmt_version != 3 ||
        p->argon2_mem <= KITTY_PPK_ARGON2_MEM_32BIT_MAX)
        return true;
    kitty_kib_format(p->argon2_mem, mem, sizeof(mem));
#if SIZE_MAX <= 0xFFFFFFFFu
    m = policy ?
        dupprintf(KT_KGEN_ARGON2_MEM_32BIT_POLICY_FMT,
                  kitty_keypolicy_root_text(
                      kg_pol.mand[KP_PPK_MEMORY].root), mem) :
        dupprintf(KT_KGEN_ARGON2_MEM_32BIT_REFUSED_FMT, mem);
    MessageBox(hwnd, m, KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR);
    sfree(m);
    return false;
#else
    if (policy)
        return true;
    {
        int r;
        m = dupprintf(KT_KGEN_ARGON2_MEM_32BIT_WARN_FMT, mem);
        r = MessageBox(hwnd, m, KT_CAP_KITTYGEN_WARNING,
                       MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2);
        sfree(m);
        return r == IDYES;
    }
#endif
}

/*
 * Materialise the real private key for one use. In cleartext mode this is
 * just the live key itself. Returns NULL only on a decryption failure -
 * the caller must then abort its operation (NEVER fall through to a
 * private-key path with the public stand-in still installed: that would
 * write out a silently corrupted key file).
 */
static ssh_key *materialise_ssh2_key(struct MainDlgState *state)
{
    if (!state->protkey2)
        return state->ssh2key.key;
    return kitty_protkey_to_temp_key(state->protkey2);
}

/*
 * Release a key obtained from materialise_ssh2_key(). A temp key is freed;
 * the cleartext-mode live key (== ssh2key.key) is left alone.
 */
static void finished_with_ssh2_key(struct MainDlgState *state, ssh_key *k)
{
    if (k && k != state->ssh2key.key)
        ssh_key_free(k);
}

/*
 * Rate limit for incrementing the entropy_got counter.
 *
 * Some pointing devices (e.g. gaming mice) can be set to send
 * mouse-movement events at an extremely high sample rate like 1kHz.
 * In that situation, there's likely to be a strong correlation
 * between the contents of successive movement events, so you have to
 * regard the mouse movements as containing less entropy each.
 *
 * A reasonably simple approach to this is to continue to buffer all
 * mouse data, but limit the rate at which we increment the counter
 * for how much entropy we think we've collected. That way, the user
 * still has to spend time wiggling the mouse back and forth in a way
 * that varies with muscle motions and introduces randomness.
 */
#define ENTROPY_RATE_LIMIT 10 /* in units of GetMessageTime(), i.e. ms */

static void hidemany(HWND hwnd, const int *ids, bool hideit)
{
    while (*ids) {
        ShowWindow(GetDlgItem(hwnd, *ids++), (hideit ? SW_HIDE : SW_SHOW));
    }
}

enum {
    controlidstart = 100,
    IDC_QUIT,
    IDC_TITLE,
    IDC_BOX_KEY,
    IDC_NOKEY,
    IDC_GENERATING,
    IDC_PROGRESS,
    IDC_PKSTATIC, IDC_KEYDISPLAY,
    IDC_CERTSTATIC, IDC_CERTMOREINFO,
    IDC_FPSTATIC, IDC_FINGERPRINT,
    IDC_COMMENTSTATIC, IDC_COMMENTEDIT,
    IDC_COMMENTHINT,
    IDC_PASSPHRASE1STATIC, IDC_PASSPHRASE1EDIT,
    IDC_PASSPHRASE2STATIC, IDC_PASSPHRASE2EDIT,
    IDC_BOX_ACTIONS,
    IDC_GENSTATIC, IDC_GENERATE,
    IDC_LOADSTATIC, IDC_LOAD,
    IDC_SAVESTATIC, IDC_SAVE, IDC_SAVEPUB,
    IDC_BOX_PARAMS,
    IDC_TYPESTATIC, IDC_KEYSSH1, IDC_KEYSSH2RSA, IDC_KEYSSH2DSA,
    IDC_KEYSSH2ECDSA, IDC_KEYSSH2EDDSA,
    IDC_PRIMEGEN_PROB, IDC_PRIMEGEN_MAURER_SIMPLE, IDC_PRIMEGEN_MAURER_COMPLEX,
    IDC_RSA_STRONG,
    IDC_FPTYPE_SHA256, IDC_FPTYPE_MD5,
    IDC_PPK_PARAMS,    /* unused since the PPK Parameters group. Kept: ids are numbers */
    IDC_BITSSTATIC, IDC_BITS,
    IDC_ECCURVESTATIC, IDC_ECCURVE,
    IDC_EDCURVESTATIC, IDC_EDCURVE,
    IDC_NOTHINGSTATIC,
    IDC_ABOUT,
    IDC_GIVEHELP,
    IDC_IMPORT,
    IDC_EXPORT_OPENSSH_AUTO, IDC_EXPORT_OPENSSH_NEW,
    IDC_EXPORT_SSHCOM,
    IDC_ADDCERT, IDC_REMCERT,
    /* KiTTY: appended at the END on purpose - inserting an id mid-enum
     * renumbers every control after it, and external tooling (the QA
     * harness, for one) addresses controls by NUMBER. */
    IDC_ADDCONFIRM,
    IDC_HELLOPROTECT,  /* KiTTY: born-protected keys (appended, same reason) */
    IDC_HELLODOORS,    /* KiTTY: the sidecar door editor (menu item) */
    IDC_KGSIDEBOUND,   /* KiTTY: printout = code bound to the sidecar */
    IDC_KGNEW,         /* KiTTY: File > New - clear the mask */
    IDC_COPYPUB,       /* KiTTY: public key to the clipboard */
    IDC_KEYSSH2SK,     /* KiTTY: FIDO security key, made on the device */
    IDC_SKTYPESTATIC, IDC_SKTYPE, IDC_SKUV,
    IDC_KEYSSH2MLDSA,  /* KiTTY: composite ML-DSA keys (appended) */
    IDC_MLDSASTATIC, IDC_MLDSA,
    /* KiTTY: the PPK Parameters group (appended) */
    IDC_BOX_PPK,
    IDC_GPPKVERSTATIC, IDC_GPPKVER, IDC_GKDFSTATIC, IDC_GKDF,
    IDC_GMEMSTATIC, IDC_GMEM, IDC_GTIMESTATIC, IDC_GTIME,
    IDC_GTIMEUNIT, IDC_GPARSTATIC, IDC_GPAR,
    IDC_GPPKFILE,
    IDC_GPPKINFO,      /* KiTTY: the group's first line (appended) */
    IDC_LOADCLIP,      /* KiTTY: File > Load private key from clipboard */
};

/* The "Protect with Windows Hello" check box in use: enabled, or held
 * by the policy KeyRequireHello. */
static bool kg_hello_box_live(HWND hwnd)
{
    return kg_hello_locked ||
        IsWindowEnabled(GetDlgItem(hwnd, IDC_HELLOPROTECT));
}

/*
 * KiTTY: the PPK Parameters group of the main window - the values the next
 * "Save private key" writes (save_params), set in place. Was: the dialog
 * Key > "Parameters for saving key files...". The time field holds the
 * milliseconds or the passes, whichever is chosen. The other value is
 * kept for a switch back.
 */
static uint32_t kg_time_ms = 100, kg_time_passes = 13;

/* The values at start (defaults plus command line): File > New and a
 * generated key return to them. Each load starts from them too. */
static ppk_save_parameters kg_base_params;
static uint32_t kg_base_time_ms = 100, kg_base_time_passes = 13;

/* The PPK header of the loaded file. valid: a PPK 3 file with a
 * passphrase - the only case with Argon2 values to compare. */
static struct {
    bool valid;
    unsigned ver;                       /* PPK version, 0: no PPK file */
    ppk_save_parameters p;
    /* written by this window: the fields at save time, compared in place
     * of the file (a file stores passes, the fields may hold ms) */
    bool saved;
    /* loaded: the fields as the load set them, compared as at_save */
    bool based;
    ppk_save_parameters at_save;
    char *text;                         /* "Loaded file: ..." line */
} kg_file;

/*
 * The header lines of a .ppk file, read as text: no passphrase, no key.
 * Fills version, encrypted state and the Argon2 values. False: no PPK
 * file or an unreadable header.
 */
/* One line of the header. False: stop (no PPK file, or the key lines). */
static bool kg_ppk_header_line(char *line, int n, unsigned *version,
                               bool *encrypted, ppk_save_parameters *p,
                               bool *ok);

/* The same header from text in memory (a key from the clipboard). */
static bool kg_parse_ppk_header(const char *data, size_t len,
                                unsigned *version, bool *encrypted,
                                ppk_save_parameters *p)
{
    bool ok = false, more = true;
    size_t pos = 0;
    memset(p, 0, sizeof(*p));
    *encrypted = false;
    for (int n = 0; more && n < 200 && pos < len; n++) {
        size_t k = 0;
        while (pos + k < len && data[pos + k] != '\n')
            k++;
        char *line = snewn(k + 1, char);
        memcpy(line, data + pos, k);
        line[k] = '\0';
        pos += k + (pos + k < len);    /* the '\n' */
        more = kg_ppk_header_line(line, n, version, encrypted, p, &ok);
        smemclr(line, k + 1);
        sfree(line);
    }
    p->fmt_version = ok ? *version : 0;
    return ok;
}

static bool kg_read_ppk_header(const char *path, unsigned *version,
                               bool *encrypted, ppk_save_parameters *p)
{
    FILE *fp = fopen(path, "rb");
    char line[256];
    bool ok = false;
    if (!fp)
        return false;
    memset(p, 0, sizeof(*p));
    *encrypted = false;
    for (int n = 0; n < 200 && fgets(line, sizeof(line), fp); n++) {
        if (!kg_ppk_header_line(line, n, version, encrypted, p, &ok))
            break;
    }
    fclose(fp);
    p->fmt_version = ok ? *version : 0;
    return ok;
}

static bool kg_ppk_header_line(char *line, int n, unsigned *version,
                               bool *encrypted, ppk_save_parameters *p,
                               bool *ok)
{
    char *v = strchr(line, ':');
    if (!v)
        return true;
    *v++ = '\0';
    while (*v == ' ')
        v++;
    v[strcspn(v, "\r\n")] = '\0';
    if (n == 0) {
        if (strncmp(line, "PuTTY-User-Key-File-", 20))
            return false;
        *version = (unsigned)atoi(line + 20);
        *ok = true;
    } else if (!strcmp(line, "Encryption")) {
        *encrypted = strcmp(v, "none") != 0;
    } else if (!strcmp(line, "Key-Derivation")) {
        p->argon2_flavour = !strcmp(v, "Argon2i") ? Argon2i :
                            !strcmp(v, "Argon2d") ? Argon2d : Argon2id;
    } else if (!strcmp(line, "Argon2-Memory")) {
        p->argon2_mem = strtoul(v, NULL, 10);
    } else if (!strcmp(line, "Argon2-Passes")) {
        p->argon2_passes = strtoul(v, NULL, 10);
    } else if (!strcmp(line, "Argon2-Parallelism")) {
        p->argon2_parallelism = strtoul(v, NULL, 10);
    } else if (!strcmp(line, "Private-Lines")) {
        return false;
    }
    return true;
}

/* A field below the loaded file's value. Time in "ms": not compared, a
 * file stores passes only. */
static bool kg_ppk_weaker(void)
{
    if (!kg_file.valid)
        return false;
    /* a field fixed by an exact policy: no warning (information line) */
    if (save_params.fmt_version < 3)
        return !kitty_keypolicy_fixed(&kg_pol, KP_PPK_VERSION);
    if (kg_file.p.argon2_flavour == Argon2id &&
        save_params.argon2_flavour != Argon2id &&
        !kitty_keypolicy_fixed(&kg_pol, KP_PPK_ARGON2))
        return true;
    if (save_params.argon2_mem < kg_file.p.argon2_mem &&
        !kitty_keypolicy_fixed(&kg_pol, KP_PPK_MEMORY))
        return true;
    if (!save_params.argon2_passes_auto &&
        save_params.argon2_passes < kg_file.p.argon2_passes &&
        !kitty_keypolicy_fixed(&kg_pol, KP_PPK_PASSES))
        return true;
    return false;
}

/* Every field at or above the loaded file's value, one above it: the save
 * raises the file's protection. */
static bool kg_ppk_raised(void)
{
    if (!kg_file.valid || kg_ppk_weaker())
        return false;
    return (kg_file.p.argon2_flavour != Argon2id &&
            save_params.argon2_flavour == Argon2id) ||
        save_params.argon2_mem > kg_file.p.argon2_mem ||
        (!save_params.argon2_passes_auto &&
         save_params.argon2_passes > kg_file.p.argon2_passes) ||
        save_params.argon2_parallelism > kg_file.p.argon2_parallelism;
}

/* The weaker fields, one line each, for the question before a save.
 * NULL: none weaker. sfree it. */
static char *kg_ppk_weaker_lines(void)
{
    strbuf *sb;
    char a[24], b[24];
    if (!kg_ppk_weaker())
        return NULL;
    sb = strbuf_new();
    put_fmt(sb, "%s", KT_KGEN_WEAKER_HEAD);
    if (save_params.fmt_version < 3)
        put_fmt(sb, "\n" KT_KGEN_WEAKER_VER_FMT, save_params.fmt_version,
                kg_file.ver);
    if (kg_file.p.argon2_flavour == Argon2id &&
        save_params.argon2_flavour != Argon2id &&
        !kitty_keypolicy_fixed(&kg_pol, KP_PPK_ARGON2))
        put_fmt(sb, "\n" KT_KGEN_WEAKER_KDF_FMT,
                save_params.argon2_flavour == Argon2i ? "Argon2i" : "Argon2d");
    if (save_params.argon2_mem < kg_file.p.argon2_mem &&
        !kitty_keypolicy_fixed(&kg_pol, KP_PPK_MEMORY)) {
        kitty_kib_format(save_params.argon2_mem, a, sizeof(a));
        kitty_kib_format(kg_file.p.argon2_mem, b, sizeof(b));
        put_fmt(sb, "\n" KT_KGEN_WEAKER_MEM_FMT, a, b);
    }
    if (!save_params.argon2_passes_auto &&
        save_params.argon2_passes < kg_file.p.argon2_passes &&
        !kitty_keypolicy_fixed(&kg_pol, KP_PPK_PASSES))
        put_fmt(sb, "\n" KT_KGEN_WEAKER_TIME_FMT, save_params.argon2_passes,
                kg_file.p.argon2_passes);
    put_fmt(sb, "\n\n%s", KT_KGEN_WEAKER_Q);
    return strbuf_to_str(sb);
}

/* The line below the fields: the loaded file, its weaker or raised mark. */
static void kg_ppk_file_line(HWND hwnd)
{
    char *t;
    const char *pol = kitty_keypolicy_any_fixed(&kg_pol) ?
        KT_KGEN_PPK_POLICY_NOTE : "";
    if (!kg_file.text) {
        SetDlgItemText(hwnd, IDC_GPPKFILE, pol);
        return;
    }
    t = dupprintf("%s%s%s%s", kg_file.text,
                  kg_ppk_weaker() ? KT_KGEN_PPK_WEAKER :
                  kg_ppk_raised() ? KT_KGEN_PPK_RAISED : "",
                  *pol ? " " : "", pol);
    SetDlgItemText(hwnd, IDC_GPPKFILE, t);
    sfree(t);
}

/*
 * KiTTY: a window taller than the work area of its monitor (800x600 and
 * similar): the public key box gives up the overflow, every control below
 * it moves up, every frame around it shrinks. The box keeps two lines and
 * its scroll bar. Was: the bottom rows off the screen.
 */
struct kg_fit {
    HWND dlg;
    int box_bottom, over;
};

static BOOL CALLBACK kg_fit_child(HWND c, LPARAM lp)
{
    const struct kg_fit *f = (const struct kg_fit *)lp;
    RECT r;
    if (GetParent(c) != f->dlg)
        return TRUE;
    GetWindowRect(c, &r);
    MapWindowPoints(NULL, f->dlg, (POINT *)&r, 2);
    if (r.top >= f->box_bottom)
        SetWindowPos(c, NULL, r.left, r.top - f->over, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    else if (r.bottom >= f->box_bottom)
        SetWindowPos(c, NULL, 0, 0, r.right - r.left,
                     r.bottom - r.top - f->over,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    return TRUE;
}

static void kg_fit_to_screen(HWND hwnd)
{
    MONITORINFO mi = { sizeof(mi) };
    RECT wr, kr;
    HWND kd = GetDlgItem(hwnd, IDC_KEYDISPLAY);
    int over, room;
    struct kg_fit f;
    if (!kd || !GetMonitorInfo(MonitorFromWindow(hwnd,
                                   MONITOR_DEFAULTTONEAREST), &mi))
        return;
    GetWindowRect(hwnd, &wr);
    over = (wr.bottom - wr.top) - (mi.rcWork.bottom - mi.rcWork.top);
    if (over <= 0)
        return;
    GetWindowRect(kd, &kr);
    {
        TEXTMETRIC tm;
        HDC dc = GetDC(kd);
        HFONT old = SelectObject(dc, (HFONT)SendMessage(kd, WM_GETFONT,
                                                         0, 0));
        GetTextMetrics(dc, &tm);
        SelectObject(dc, old);
        ReleaseDC(kd, dc);
        room = (kr.bottom - kr.top) - 2 * tm.tmHeight - 6;
    }
    if (over > room)
        over = room;
    if (over <= 0)
        return;
    MapWindowPoints(NULL, hwnd, (POINT *)&kr, 2);
    f.dlg = hwnd;
    f.box_bottom = kr.bottom;
    f.over = over;
    EnumChildWindows(hwnd, kg_fit_child, (LPARAM)&f);
    SetWindowPos(hwnd, NULL, 0, 0, wr.right - wr.left,
                 wr.bottom - wr.top - over,
                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

/* The time row: label, unit list (ms / passes), value field. The value
 * field lines up with the other value fields of the group (40 percent). */
static void kg_time_row(struct ctlpos *cp)
{
    const int h = 14;                   /* COMBOHEIGHT of controls.c */
    const int g = 2;                    /* GAPBETWEEN */
    int w = cp->width + g;
    int cpos = g + 32 * w / 100, epos = g + 60 * w / 100;
    RECT r;

    r.left = g;
    r.top = cp->ypos;
    r.right = cpos - 2 * g;
    r.bottom = h;
    doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE | SS_CENTERIMAGE, 0,
          KT_KGEN_PPK_TIME, IDC_GTIMESTATIC);

    r.left = cpos;
    r.right = epos - cpos - g;
    r.bottom = h * 4;
    doctl(cp, r, "COMBOBOX",
          WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
          CBS_DROPDOWNLIST | CBS_HASSTRINGS, WS_EX_CLIENTEDGE, "",
          IDC_GTIMEUNIT);

    r.left = epos;
    r.top = cp->ypos + (h - 10) / 2;    /* 10: EDITHEIGHT */
    r.right = cp->width + g - epos;
    r.bottom = 10;
    doctl(cp, r, "EDIT", WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
          WS_EX_CLIENTEDGE, "", IDC_GTIME);

    cp->ypos += h + g;
}

static void kg_ppk_group(struct ctlpos *cp)
{
    beginbox(cp, KT_KGEN_PPK_BOX, IDC_BOX_PPK);
    {
        /* what the values are for: wrapping static, 2 lines */
        RECT r;
        r.left = 2;
        r.top = cp->ypos;
        r.right = cp->width;
        r.bottom = 9 * 2;               /* STATICHEIGHT * 2 */
        doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE, 0, KT_KGEN_PPK_INFO,
              IDC_GPPKINFO);
        cp->ypos += r.bottom;
    }
    staticddl(cp, KT_KGEN_PPK_VER, IDC_GPPKVERSTATIC, IDC_GPPKVER, 50);
    staticddl(cp, KT_KGEN_PPK_KDF, IDC_GKDFSTATIC, IDC_GKDF, 50);
    staticedit(cp, KT_KGEN_PPK_MEM, IDC_GMEMSTATIC, IDC_GMEM, 40);
    kg_time_row(cp);
    staticedit(cp, KT_KGEN_PPK_PAR, IDC_GPARSTATIC, IDC_GPAR, 40);
    {
        /* wrapping static, 2 lines: statictext() does not wrap. 2, not
         * 4: the first line of the group takes the other 2 (the group
         * keeps the height of Actions + Parameters) */
        RECT r;
        r.left = 2;
        r.top = cp->ypos + 2;
        r.right = cp->width;
        r.bottom = 9 * 2;               /* STATICHEIGHT * 2 */
        doctl(cp, r, "STATIC", WS_CHILD | WS_VISIBLE, 0, "", IDC_GPPKFILE);
        cp->ypos += r.bottom + 4;
    }
}

/* No key (Save private key greyed): the group greyed in full.
 * Version 2 has no Argon2: its four fields greyed. No passphrase and no
 * Windows Hello protection: no encryption, no Argon2 either (Encryption:
 * none). Windows Hello protection: the file passphrase is the printed
 * secret, Argon2 applies. */
static void kg_ppk_enable(HWND hwnd)
{
    static const int ids[] = {
        IDC_GKDFSTATIC, IDC_GKDF, IDC_GMEMSTATIC, IDC_GMEM,
        IDC_GTIMESTATIC, IDC_GTIME, IDC_GTIMEUNIT,
        IDC_GPARSTATIC, IDC_GPAR,
    };
    bool key = IsWindowEnabled(GetDlgItem(hwnd, IDC_SAVE));
    bool hello = kg_hello_box_live(hwnd) &&
        IsDlgButtonChecked(hwnd, IDC_HELLOPROTECT) == BST_CHECKED;
    bool on = key && save_params.fmt_version != 2 &&
        (hello ||
         GetWindowTextLength(GetDlgItem(hwnd, IDC_PASSPHRASE1EDIT)) > 0 ||
         GetWindowTextLength(GetDlgItem(hwnd, IDC_PASSPHRASE2EDIT)) > 0);
    EnableWindow(GetDlgItem(hwnd, IDC_GPPKVERSTATIC), key);
    EnableWindow(GetDlgItem(hwnd, IDC_GPPKVER), key &&
                 !kitty_keypolicy_fixed(&kg_pol, KP_PPK_VERSION));
    for (size_t i = 0; i < lenof(ids); i++)
        EnableWindow(GetDlgItem(hwnd, ids[i]), on);
    /* KiTTY: a field fixed by an exact policy: greyed out. The unit
     * drop-down: fixed by a mandatory PpkPasses or PpkTime. */
    if (kitty_keypolicy_fixed(&kg_pol, KP_PPK_ARGON2))
        EnableWindow(GetDlgItem(hwnd, IDC_GKDF), false);
    if (kitty_keypolicy_fixed(&kg_pol, KP_PPK_MEMORY))
        EnableWindow(GetDlgItem(hwnd, IDC_GMEM), false);
    if (kitty_keypolicy_fixed(&kg_pol, KP_PPK_PASSES) ||
        kitty_keypolicy_fixed(&kg_pol, KP_PPK_TIME))
        EnableWindow(GetDlgItem(hwnd, IDC_GTIME), false);
    if (kg_pol.mand[KP_PPK_PASSES].root != KP_ROOT_NONE ||
        kg_pol.mand[KP_PPK_TIME].root != KP_ROOT_NONE)
        EnableWindow(GetDlgItem(hwnd, IDC_GTIMEUNIT), false);
    if (kitty_keypolicy_fixed(&kg_pol, KP_PPK_PARALLELISM))
        EnableWindow(GetDlgItem(hwnd, IDC_GPAR), false);
}

/* save_params into the group's fields. */
static void kg_ppk_show(HWND hwnd)
{
    char buf[32];
    if (save_params.argon2_passes_auto)
        kg_time_ms = save_params.argon2_milliseconds;
    else
        kg_time_passes = save_params.argon2_passes;
    SendDlgItemMessage(hwnd, IDC_GPPKVER, CB_SETCURSEL,
                       save_params.fmt_version == 2 ? 0 : 1, 0);
    SendDlgItemMessage(hwnd, IDC_GKDF, CB_SETCURSEL,
                       save_params.argon2_flavour == Argon2i ? 1 :
                       save_params.argon2_flavour == Argon2d ? 2 : 0, 0);
    kitty_kib_format(save_params.argon2_mem, buf, sizeof(buf));
    SetDlgItemText(hwnd, IDC_GMEM, buf);
    sprintf(buf, "%"PRIu32, save_params.argon2_passes_auto ?
            kg_time_ms : kg_time_passes);
    SetDlgItemText(hwnd, IDC_GTIME, buf);
    SendDlgItemMessage(hwnd, IDC_GTIMEUNIT, CB_SETCURSEL,
                       save_params.argon2_passes_auto ? 0 : 1, 0);
    sprintf(buf, "%"PRIu32, save_params.argon2_parallelism);
    SetDlgItemText(hwnd, IDC_GPAR, buf);
    kg_ppk_enable(hwnd);
    kg_ppk_file_line(hwnd);
}

/* File > New, a generated key: the start values, no loaded file. */
static void kg_ppk_reset(HWND hwnd)
{
    save_params = kg_base_params;
    kg_time_ms = kg_base_time_ms;
    kg_time_passes = kg_base_time_passes;
    kg_file.valid = false;
    sfree(kg_file.text);
    kg_file.text = NULL;
    kg_file.ver = 0;
    kg_file.saved = false;
    kg_file.based = false;
    kg_ppk_show(hwnd);
}

/*
 * A key loaded: the line below the fields. Each load starts from the
 * standard values (kg_base_params), never from the previous file. A PPK 3
 * file with a passphrase: each field the higher of the standard and the
 * file. A weak file is saved at the standard, a stronger one keeps its
 * protection.
 */
static void kg_ppk_loaded_src(HWND hwnd, int realtype, const char *path,
                              const char *data, size_t len, bool raise);
static void kg_ppk_loaded(HWND hwnd, int realtype, const char *path,
                          bool raise)
{
    kg_ppk_loaded_src(hwnd, realtype, path, NULL, 0, raise);
}

/* data: the key as text (the clipboard), path unused. "Loaded file:
 * clipboard" in place of the file's line. */
static void kg_ppk_loaded_src(HWND hwnd, int realtype, const char *path,
                              const char *data, size_t len, bool raise)
{
    unsigned ver = 0;
    bool enc = false;
    ppk_save_parameters fp;

    if (raise) {
        save_params = kg_base_params;
        kg_time_ms = kg_base_time_ms;
        kg_time_passes = kg_base_time_passes;
    }
    kg_file.valid = false;
    kg_file.ver = 0;
    kg_file.saved = !raise;
    kg_file.based = false;
    kg_file.at_save = save_params;
    sfree(kg_file.text);
    kg_file.text = NULL;
    if (realtype == SSH_KEYTYPE_SSH1) {
        kg_file.text = dupstr(KT_KGEN_PPK_FILE_SSH1);
    } else if (realtype == SSH_KEYTYPE_OPENSSH_PEM ||
               realtype == SSH_KEYTYPE_OPENSSH_NEW) {
        kg_file.text = dupstr(KT_KGEN_PPK_FILE_OPENSSH);
    } else if (realtype == SSH_KEYTYPE_SSHCOM) {
        kg_file.text = dupstr(KT_KGEN_PPK_FILE_SSHCOM);
    } else if (realtype == SSH_KEYTYPE_SSH2 &&
               (data ? kg_parse_ppk_header(data, len, &ver, &enc, &fp) :
                kg_read_ppk_header(path, &ver, &enc, &fp))) {
        kg_file.ver = ver;
        if (!enc) {
            kg_file.text = dupprintf(KT_KGEN_PPK_FILE_NOPASS_FMT, ver);
        } else if (ver < 3) {
            kg_file.text = dupstr(KT_KGEN_PPK_FILE_V2);
        } else {
            char mem[24];
            kitty_kib_format(fp.argon2_mem, mem, sizeof(mem));
            kg_file.valid = true;
            kg_file.p = fp;
            kg_file.text = dupprintf(KT_KGEN_PPK_FILE_FMT, ver,
                fp.argon2_flavour == Argon2i ? "Argon2i" :
                fp.argon2_flavour == Argon2d ? "Argon2d" : "Argon2id",
                mem, fp.argon2_passes, fp.argon2_parallelism);
        }
        if (enc && ver >= 3 && raise) {
            save_params.fmt_version = 3;
            if (fp.argon2_flavour == Argon2id)
                save_params.argon2_flavour = Argon2id;
            if (save_params.argon2_mem < fp.argon2_mem)
                save_params.argon2_mem = fp.argon2_mem;
            /* the standard passes: the fixed count, or the count kept for
             * "passes" beside a time in ms */
            {
                uint32_t std = save_params.argon2_passes_auto ?
                    kg_time_passes : save_params.argon2_passes;
                save_params.argon2_passes_auto = false;
                save_params.argon2_passes = std > fp.argon2_passes ?
                    std : fp.argon2_passes;
                kg_time_passes = save_params.argon2_passes;
            }
            if (save_params.argon2_parallelism < fp.argon2_parallelism)
                save_params.argon2_parallelism = fp.argon2_parallelism;
            /* KiTTY: an exact policy: the field not raised. A mandatory
             * PpkTime: the unit stays milliseconds. */
            kg_policy_mandatory();
            kg_time_passes = save_params.argon2_passes_auto ?
                kg_time_passes : save_params.argon2_passes;
        }
    }
    if (data) {
        sfree(kg_file.text);
        kg_file.text = dupstr(KT_KGEN_PPK_FILE_CLIP);
    }
    /* "not saved" only after a change to the fields since this load */
    if (raise) {
        kg_file.based = true;
        kg_file.at_save = save_params;
    }
    kg_ppk_show(hwnd);
}

/* The group differs from the PPK file in the window: a save changes the
 * file's protection. ms: not comparable with the file's passes. */
static bool kg_ppk_differs(void)
{
    if (!kg_file.ver)
        return false;
    if (kg_file.saved || kg_file.based) {
        const ppk_save_parameters *a = &kg_file.at_save;
        return a->fmt_version != save_params.fmt_version ||
            a->argon2_flavour != save_params.argon2_flavour ||
            a->argon2_mem != save_params.argon2_mem ||
            a->argon2_passes_auto != save_params.argon2_passes_auto ||
            (a->argon2_passes_auto ?
             a->argon2_milliseconds != save_params.argon2_milliseconds :
             a->argon2_passes != save_params.argon2_passes) ||
            a->argon2_parallelism != save_params.argon2_parallelism;
    }
    if (kg_file.ver != (unsigned)save_params.fmt_version)
        return true;
    if (!kg_file.valid)
        return false;
    return save_params.argon2_flavour != kg_file.p.argon2_flavour ||
        save_params.argon2_mem != kg_file.p.argon2_mem ||
        save_params.argon2_passes_auto ||
        save_params.argon2_passes != kg_file.p.argon2_passes ||
        save_params.argon2_parallelism != kg_file.p.argon2_parallelism;
}

/*
 * Before an action that replaces the key in the window (load, drop,
 * generate, File > New, close). An unsaved key: message box 1 offers the
 * Save private key dialog, message box 2 confirms the loss. True: the
 * action goes ahead.
 */
static bool kg_confirm_discard(HWND hwnd, struct MainDlgState *state,
                               const char *before, const char *action)
{
    char *m;
    int r;
    if (!state || !state->key_exists ||
        !(state->kg_dirty || kg_ppk_differs()))
        return true;
    m = dupprintf(KT_KGEN_UNSAVED_FMT, before);
    r = MessageBox(hwnd, m, KT_CAP_KITTYGEN, MB_YESNO | MB_ICONQUESTION);
    sfree(m);
    if (r == IDYES) {
        SendMessage(hwnd, WM_COMMAND, MAKEWPARAM(IDC_SAVE, BN_CLICKED), 0);
        return !(state->kg_dirty || kg_ppk_differs());
    }
    m = dupprintf(KT_KGEN_DISCARD_FMT, action);
    r = MessageBox(hwnd, m, KT_CAP_KITTYGEN_WARNING,
                   MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2);
    sfree(m);
    return r == IDOK;
}

/* Load: the file name in the questions, not its folder. */
static bool kg_confirm_load(HWND hwnd, struct MainDlgState *state,
                            const char *path);

void load_key_file(HWND hwnd, struct MainDlgState *state,
                   Filename *filename, bool was_import_cmd);

/* A drop of n files. path: the one file, NULL for n != 1. */
static void kg_drop_files(HWND hwnd, UINT n, const char *path)
{
    struct MainDlgState *state =
        (struct MainDlgState *) GetWindowLongPtr(hwnd, GWLP_USERDATA);
    if (n > 1) {
        MessageBox(hwnd, KT_KGEN_DROP_ONE, KT_CAP_KITTYGEN,
                   MB_OK | MB_ICONINFORMATION);
        return;
    }
    if (n != 1 || !path || !state || state->generation_thread_exists)
        return;
    SetForegroundWindow(hwnd);
    if (kg_confirm_load(hwnd, state, path)) {
        Filename *fn = filename_from_str(path);
        load_key_file(hwnd, state, fn, false);
        filename_free(fn);
    }
}

#ifdef KITTY_TEST_BUILD_LABEL
/* test door: a drop from the QA harness (WM_COPYDATA, "KGDP") */
#define KG_QA_DROP 0x4B474450u
#define WM_KG_QA_DROP (WM_APP + 0x4B0)
static char *kg_qa_drop;
#endif

static bool kg_confirm_load(HWND hwnd, struct MainDlgState *state,
                            const char *path)
{
    const char *base = path, *c;
    char *before, *action;
    bool ok;
    for (c = path; *c; c++)
        if (*c == '\\' || *c == '/' || *c == ':')
            base = c + 1;
    before = dupprintf(KT_KGEN_BEFORE_LOAD_FMT, base);
    action = dupprintf(KT_KGEN_ACTION_LOAD_FMT, base);
    ok = kg_confirm_discard(hwnd, state, before, action);
    sfree(before);
    sfree(action);
    return ok;
}

/* One field of the group changed: into save_params. Invalid values are
 * kept as typed and refused at save time (ppk_params_bad). */
static void kg_ppk_command(HWND hwnd, int id, int code)
{
    char buf[32];
    switch (id) {
      case IDC_GPPKVER:
        if (code == CBN_SELCHANGE) {
            save_params.fmt_version = 2 + (int)SendDlgItemMessage(
                hwnd, IDC_GPPKVER, CB_GETCURSEL, 0, 0);
            kg_ppk_enable(hwnd);
        }
        break;
      case IDC_GKDF:
        if (code == CBN_SELCHANGE) {
            LRESULT k = SendDlgItemMessage(hwnd, IDC_GKDF, CB_GETCURSEL,
                                           0, 0);
            save_params.argon2_flavour = k == 1 ? Argon2i :
                                         k == 2 ? Argon2d : Argon2id;
        }
        break;
      case IDC_GMEM:
        if (code == EN_CHANGE) {
            /* KiTTY: KiB, or with K, M or G (64M, 1.5G) */
            char mb[64];
            uint32_t kib;
            if (GetDlgItemText(hwnd, IDC_GMEM, mb, sizeof(mb)) &&
                kitty_kib_parse(mb, &kib))
                save_params.argon2_mem = kib;
        }
        break;
      case IDC_GTIME:
        if (code == EN_CHANGE) {
            if (save_params.argon2_passes_auto) {
                try_get_dlg_item_uint32(hwnd, IDC_GTIME, &kg_time_ms);
                save_params.argon2_milliseconds = kg_time_ms;
            } else {
                try_get_dlg_item_uint32(hwnd, IDC_GTIME, &kg_time_passes);
                save_params.argon2_passes = kg_time_passes;
            }
        }
        break;
      case IDC_GTIMEUNIT:
        if (code == CBN_SELCHANGE) {
            save_params.argon2_passes_auto = SendDlgItemMessage(
                hwnd, IDC_GTIMEUNIT, CB_GETCURSEL, 0, 0) == 0;
            if (save_params.argon2_passes_auto)
                save_params.argon2_milliseconds = kg_time_ms;
            else
                save_params.argon2_passes = kg_time_passes;
            sprintf(buf, "%"PRIu32, save_params.argon2_passes_auto ?
                    kg_time_ms : kg_time_passes);
            SetDlgItemText(hwnd, IDC_GTIME, buf);
        }
        break;
      case IDC_GPAR:
        if (code == EN_CHANGE)
            try_get_dlg_item_uint32(hwnd, IDC_GPAR,
                                    &save_params.argon2_parallelism);
        break;
    }
    kg_ppk_file_line(hwnd);
}

/*
 * KiTTY: the sidecar door editor. A protected key's .hello lists its
 * doors; a machine's Windows Hello entry can be REMOVED (string surgery,
 * no secret involved - taking a door away must not require opening one),
 * and THIS computer can be added after opening any door (recovery
 * passphrase or printed secret; Hello itself when already enrolled would
 * be pointless to add twice). The printed secret and the recovery door
 * are listed but not removable here: the recovery wrap is the designed
 * safety net, and the printed secret is the file's passphrase itself.
 */
struct hello_doors_ctx {
    const char *path;      /* the protected PPK (sidecar beside it) */
    int w_of_item[64];     /* listbox index -> W index, -1 = not removable */
};

static void hello_doors_fill(HWND hwnd, struct hello_doors_ctx *c)
{
    HWND list = GetDlgItem(hwnd, IDC_HD_LIST);
    char *cont = kageant_hello_read_sidecar(c->path);
    int i, item = 0, mine;

    SendMessage(list, LB_RESETCONTENT, 0, 0);
    for (i = 0; i < (int)lenof(c->w_of_item); i++)
        c->w_of_item[i] = -1;
    if (!cont) {
        SendMessage(list, LB_ADDSTRING, 0,
                    (LPARAM)KT_KGEN_DOORS_NO_SIDECAR);
        return;
    }
    mine = kitty_hello_container_my_w(cont);
    for (i = 0; i < kitty_hello_container_w_count(cont); i++) {
        char *owner = kitty_hello_container_w_owner(cont, i);
        char *line = dupprintf(KT_KGEN_DOORS_HELLO_FMT,
                               owner ? owner : KT_KGEN_DOORS_UNTAGGED,
                               i == mine ? KT_KGEN_DOORS_THIS_COMPUTER : "");
        SendMessage(list, LB_ADDSTRING, 0, (LPARAM)line);
        if (item < (int)lenof(c->w_of_item))
            c->w_of_item[item] = i;
        item++;
        sfree(line);
        sfree(owner);
    }
    if (kitty_hello_container_has_hello(cont)) {
        SendMessage(list, LB_ADDSTRING, 0,
                    (LPARAM)KT_KGEN_DOORS_KCM);
        item++;
    }
    for (i = 0; i < kitty_hello_container_r_count(cont); i++) {
        SendMessage(list, LB_ADDSTRING, 0,
                    kitty_hello_container_r_is_code(cont, i) == 1 ?
                    (LPARAM)KT_KGEN_DOORS_RECOVERY_CODE :
                    (LPARAM)KT_KGEN_DOORS_RECOVERY_PASS);
        item++;
    }
    SendMessage(list, LB_ADDSTRING, 0,
                (LPARAM)KT_KGEN_DOORS_PRINTED);
    sfree(cont);
}

/* KiTTY: the key file policies before a .hello file is rewritten here.
 * An invalid policy set: refused. last_hello: the change removes the last
 * Windows Hello entry (KeyRequireHello: refused). True: allowed, else
 * the message box shown. */
static bool kg_doors_policy_ok(HWND hwnd, const char *path,
                              bool last_hello)
{
    char *m = NULL;
    if (kg_pol.invalid) {
        kitty_kp_save s;
        memset(&s, 0, sizeof(s));
        m = kitty_keypolicy_check(&kg_pol, &s);
    } else if (last_hello &&
               kitty_keypolicy_on(&kg_pol, KP_KEY_REQUIRE_HELLO)) {
        char *t = dupprintf(KT_KPOL_LAST_HELLO_FMT,
                            kitty_keypolicy_root_text(
                                kg_pol.mand[KP_KEY_REQUIRE_HELLO].root));
        m = t ? strdup(t) : NULL;
        sfree(t);
    }
    if (!m)
        return true;
    kitty_keypolicy_report("kittygen", path, m);
    MessageBox(hwnd, m, KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR);
    free(m);
    return false;
}

static INT_PTR CALLBACK HelloDoorsProc(HWND hwnd, UINT msg,
                                       WPARAM wParam, LPARAM lParam)
{
    struct hello_doors_ctx *c = (struct hello_doors_ctx *)
        GetWindowLongPtr(hwnd, GWLP_USERDATA);

    switch (msg) {
      case WM_INITDIALOG: {
        c = (struct hello_doors_ctx *)lParam;
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR)c);
        SetDlgItemText(hwnd, IDC_HD_FILE, c->path);
        hello_doors_fill(hwnd, c);
        return 1;
      }
      case WM_COMMAND:
        switch (LOWORD(wParam)) {
          case IDC_HD_REMOVE: {
            HWND list = GetDlgItem(hwnd, IDC_HD_LIST);
            int sel = (int)SendMessage(list, LB_GETCURSEL, 0, 0);
            int wi = (sel >= 0 && sel < (int)lenof(c->w_of_item)) ?
                     c->w_of_item[sel] : -1;
            char *cont, *newcont;
            if (wi < 0) {
                MessageBox(hwnd, KT_KGEN_DOORS_ONLY_HELLO, KT_CAP_KITTYGEN,
                           MB_OK | MB_ICONINFORMATION);
                return 0;
            }
            cont = kageant_hello_read_sidecar(c->path);
            {
                bool last = cont &&
                    kitty_hello_container_w_count(cont) +
                    (kitty_hello_container_has_hello(cont) ? 1 : 0) <= 1;
                sfree(cont);
                if (!kg_doors_policy_ok(hwnd, c->path, last))
                    return 0;
            }
            if (MessageBox(hwnd, KT_KGEN_DOORS_REMOVE_Q, KT_CAP_KGEN_REMOVE_DOOR,
                           MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2)
                    != IDYES)
                return 0;
            cont = kageant_hello_read_sidecar(c->path);
            newcont = cont ? kitty_hello_container_remove_w(cont, wi) : NULL;
            if (newcont && kageant_hello_write_sidecar(c->path, newcont)) {
                hello_doors_fill(hwnd, c);
            } else {
                MessageBox(hwnd, newcont ?
                           KT_KGEN_DOORS_REWRITE_FAILED :
                           KT_KGEN_DOORS_LAST_DOOR,
                           KT_CAP_KITTYGEN, MB_OK | MB_ICONWARNING);
            }
            sfree(cont);
            burnstr(newcont);
            return 0;
          }
          case IDC_HD_ADD: {
            char *cont = kageant_hello_read_sidecar(c->path);
            char *passphrase = NULL, *real = NULL, *err = NULL;
            int r;
            if (!kg_doors_policy_ok(hwnd, c->path, false)) {
                sfree(cont);
                return 0;
            }
            if (cont && kitty_hello_container_my_w(cont) >= 0) {
                MessageBox(hwnd, KT_KGEN_DOORS_ALREADY,
                           KT_CAP_KITTYGEN, MB_OK | MB_ICONINFORMATION);
                sfree(cont);
                return 0;
            }
            sfree(cont);
            {
                struct PassphraseProcStruct pps;
                pps.passphrase = &passphrase;
                pps.comment = NULL;
                pps.hello = 1;
                if (!DialogBoxParam(hinst, MAKEINTRESOURCE(210), hwnd,
                                    PassphraseProc, (LPARAM)&pps)) {
                    burnstr(passphrase);
                    return 0;
                }
            }
            real = kageant_hello_translate(c->path, passphrase, NULL);
            burnstr(passphrase);
            if (!real) {
                MessageBox(hwnd, KT_KGEN_DOORS_NO_DOOR,
                           KT_CAP_KITTYGEN, MB_OK | MB_ICONERROR);
                return 0;
            }
            r = kageant_hello_enrol(hwnd, c->path, real, &err);
            burnstr(real);
            if (r == KAGEANT_HELLO_OK) {
                hello_doors_fill(hwnd, c);
            } else {
                char *msg = dupprintf(KT_KGEN_HELLO_NOT_ADDED_FMT,
                                      err ? err : KT_MSG_UNKNOWN_ERROR);
                MessageBox(hwnd, msg, KT_CAP_KITTYGEN, MB_OK | MB_ICONWARNING);
                sfree(msg);
            }
            sfree(err);
            return 0;
          }
          case IDOK:
          case IDCANCEL:
            EndDialog(hwnd, 1);
            return 0;
        }
        return 0;
      case WM_CLOSE:
        EndDialog(hwnd, 1);
        return 0;
    }
    return 0;
}

/* KiTTY: the sidebound choice depends on Hello protection being ON -
 * without it there is no sidecar for the code to bind to. */
static void kg_hello_sync(HWND hwnd)
{
    bool on, code, only;
    if (kg_hello_locked)              /* KeyRequireHello */
        CheckDlgButton(hwnd, IDC_HELLOPROTECT, BST_CHECKED);
    on = kg_hello_box_live(hwnd) &&
         IsDlgButtonChecked(hwnd, IDC_HELLOPROTECT) == BST_CHECKED;
    /* KeyHelloOnly: no recovery passphrase, no recovery code.
     * KeyRequireRecoveryCode: the printout is a recovery code. */
    only = on && kitty_keypolicy_on(&kg_pol, KP_KEY_HELLO_ONLY);
    code = on && kitty_keypolicy_on(&kg_pol, KP_KEY_REQUIRE_RECOVERY_CODE);
    EnableWindow(GetDlgItem(hwnd, IDC_KGSIDEBOUND), on && !only && !code);
    if (!on || only)
        CheckDlgButton(hwnd, IDC_KGSIDEBOUND, BST_UNCHECKED);
    else if (code)
        CheckDlgButton(hwnd, IDC_KGSIDEBOUND, BST_CHECKED);
    if (only) {
        if (GetWindowTextLength(GetDlgItem(hwnd, IDC_PASSPHRASE1EDIT)))
            SetDlgItemText(hwnd, IDC_PASSPHRASE1EDIT, "");
        if (GetWindowTextLength(GetDlgItem(hwnd, IDC_PASSPHRASE2EDIT)))
            SetDlgItemText(hwnd, IDC_PASSPHRASE2EDIT, "");
    }
    EnableWindow(GetDlgItem(hwnd, IDC_PASSPHRASE1STATIC), !only);
    EnableWindow(GetDlgItem(hwnd, IDC_PASSPHRASE1EDIT), !only);
    EnableWindow(GetDlgItem(hwnd, IDC_PASSPHRASE2STATIC), !only);
    EnableWindow(GetDlgItem(hwnd, IDC_PASSPHRASE2EDIT), !only);
    kg_ppk_enable(hwnd);   /* Hello: Argon2 applies */
}

/* KiTTY: "Protect with Windows Hello" available here, held checked by
 * the policy KeyRequireHello. */
static void kg_hello_gate(HWND hwnd)
{
    bool offer = kageant_hello_offerable();
    kg_hello_locked = offer &&
        kitty_keypolicy_on(&kg_pol, KP_KEY_REQUIRE_HELLO);
    EnableWindow(GetDlgItem(hwnd, IDC_HELLOPROTECT),
                 offer && !kg_hello_locked);
    kg_hello_sync(hwnd);
}

/* KiTTY: the public-key box's Copy button. The box holds one line (the
 * edit only wraps it), so its text goes to the clipboard as it is. */
static void kg_copy_pubkey(HWND hwnd)
{
    HWND edit = GetDlgItem(hwnd, IDC_KEYDISPLAY);
    int len = GetWindowTextLength(edit);
    HGLOBAL mem;
    char *p;

    if (len <= 0)
        return;
    mem = GlobalAlloc(GMEM_MOVEABLE, len + 1);
    if (!mem)
        return;
    p = GlobalLock(mem);
    GetWindowText(edit, p, len + 1);
    GlobalUnlock(mem);
    if (OpenClipboard(hwnd)) {
        EmptyClipboard();
        if (SetClipboardData(CF_TEXT, mem))
            mem = NULL;            /* the clipboard owns it now */
        CloseClipboard();
    }
    if (mem)
        GlobalFree(mem);
}

static void setupbigedit1(HWND hwnd, RSAKey *key)
{
    ShowWindow(GetDlgItem(hwnd, IDC_CERTSTATIC), SW_HIDE);
    ShowWindow(GetDlgItem(hwnd, IDC_CERTMOREINFO), SW_HIDE);
    ShowWindow(GetDlgItem(hwnd, IDC_PKSTATIC), SW_SHOW);
    ShowWindow(GetDlgItem(hwnd, IDC_KEYDISPLAY), SW_SHOW);
    ShowWindow(GetDlgItem(hwnd, IDC_COPYPUB), SW_SHOW);

    SetDlgItemText(hwnd, IDC_PKSTATIC,
                   "&Public key for pasting into authorized_keys file:");

    char *buffer = ssh1_pubkey_str(key);
    SetDlgItemText(hwnd, IDC_KEYDISPLAY, buffer);
    sfree(buffer);
}

static void setupbigedit2(HWND hwnd, ssh2_userkey *key)
{
    if (ssh_key_alg(key->key)->is_certificate) {
        ShowWindow(GetDlgItem(hwnd, IDC_CERTSTATIC), SW_SHOW);
        ShowWindow(GetDlgItem(hwnd, IDC_CERTMOREINFO), SW_SHOW);
        ShowWindow(GetDlgItem(hwnd, IDC_PKSTATIC), SW_HIDE);
        ShowWindow(GetDlgItem(hwnd, IDC_KEYDISPLAY), SW_HIDE);
        ShowWindow(GetDlgItem(hwnd, IDC_COPYPUB), SW_HIDE);

        SetDlgItemText(hwnd, IDC_CERTSTATIC,
                       "This public key contains an OpenSSH certificate.");
    } else {
        ShowWindow(GetDlgItem(hwnd, IDC_CERTSTATIC), SW_HIDE);
        ShowWindow(GetDlgItem(hwnd, IDC_CERTMOREINFO), SW_HIDE);
        ShowWindow(GetDlgItem(hwnd, IDC_PKSTATIC), SW_SHOW);
        ShowWindow(GetDlgItem(hwnd, IDC_KEYDISPLAY), SW_SHOW);
        ShowWindow(GetDlgItem(hwnd, IDC_COPYPUB), SW_SHOW);

        SetDlgItemText(hwnd, IDC_PKSTATIC, "&Public key for pasting into "
                       "OpenSSH authorized_keys file:");

        char *buffer = ssh2_pubkey_openssh_str(key);
        SetDlgItemText(hwnd, IDC_KEYDISPLAY, buffer);
        sfree(buffer);
    }
}

/*
 * Warn about the obsolescent key file format.
 */
void old_keyfile_warning(void)
{
    static const char mbtitle[] = "KiTTY++ Key File Warning";
    static const char message[] =
        "You are loading an SSH-2 private key which has an\n"
        "old version of the file format. This means your key\n"
        "file is not fully tamperproof. Future versions of\n"
        "KiTTY++ may stop supporting this private key format,\n"
        "so we recommend you convert your key to the new\n"
        "format.\n"
        "\n"
        "Once the key is loaded into KiTTY++ Key Generator,\n"
        "you can perform this conversion simply by saving\n"
        "it again.";

    MessageBox(NULL, message, mbtitle, MB_OK);
}

static const int nokey_ids[] = { IDC_NOKEY, 0 };
static const int generating_ids[] = { IDC_GENERATING, IDC_PROGRESS, 0 };
static const int gotkey_ids_unconditional[] = {
    IDC_FPSTATIC, IDC_FINGERPRINT,
    IDC_COMMENTSTATIC, IDC_COMMENTEDIT, IDC_ADDCONFIRM,
    IDC_PASSPHRASE1STATIC, IDC_PASSPHRASE1EDIT,
    IDC_PASSPHRASE2STATIC, IDC_PASSPHRASE2EDIT, IDC_HELLOPROTECT,
    IDC_KGSIDEBOUND, 0
};
static const int gotkey_ids_conditional[] = {
    IDC_PKSTATIC, IDC_KEYDISPLAY, IDC_COPYPUB,
    IDC_CERTSTATIC, IDC_CERTMOREINFO,
    0  /* KiTTY: hidemany() stops at 0 - the list had none */
};

/*
 * Small UI helper function to switch the state of the main dialog
 * by enabling and disabling controls and menu items.
 */
/* KiTTY: KeyTypes - the radio buttons and Key menu items of types not
 * in the list greyed (never enabled here: generation greys them all) */
static const struct { int id; int family; } kg_type_buttons[] = {
    { IDC_KEYSSH2EDDSA, KP_KT_EDDSA }, { IDC_KEYSSH2ECDSA, KP_KT_ECDSA },
    { IDC_KEYSSH2RSA, KP_KT_RSA }, { IDC_KEYSSH2MLDSA, -1 },
    { IDC_KEYSSH2SK, -2 }, { IDC_KEYSSH2DSA, KP_KT_DSA },
    { IDC_KEYSSH1, KP_KT_RSA1 },
};
static bool kg_type_allowed(int family)
{
    if (family == -1)
        return kitty_keypolicy_type_min(&kg_pol, KP_KT_MLDSA44) !=
            0xFFFFFFFFu ||
            kitty_keypolicy_type_min(&kg_pol, KP_KT_MLDSA87) != 0xFFFFFFFFu;
    if (family == -2)
        return kitty_keypolicy_type_min(&kg_pol, KP_KT_SK_ED25519) !=
            0xFFFFFFFFu ||
            kitty_keypolicy_type_min(&kg_pol, KP_KT_SK_ECDSA) != 0xFFFFFFFFu;
    return kitty_keypolicy_type_min(&kg_pol, family) != 0xFFFFFFFFu;
}
static void kg_types_grey(HWND hwnd, struct MainDlgState *state)
{
    for (size_t i = 0; i < lenof(kg_type_buttons); i++) {
        if (kg_type_allowed(kg_type_buttons[i].family))
            continue;
        EnableWindow(GetDlgItem(hwnd, kg_type_buttons[i].id), false);
        if (kg_type_buttons[i].id != IDC_KEYSSH2SK)
            EnableMenuItem(state->keymenu, kg_type_buttons[i].id,
                           MF_GRAYED | MF_BYCOMMAND);
    }
}

void ui_set_state(HWND hwnd, struct MainDlgState *state, int status)
{
    int type;

    switch (status) {
      case 0:                          /* no key */
        hidemany(hwnd, nokey_ids, false);
        hidemany(hwnd, generating_ids, true);
        hidemany(hwnd, gotkey_ids_unconditional, true);
        hidemany(hwnd, gotkey_ids_conditional, true);
        EnableWindow(GetDlgItem(hwnd, IDC_GENERATE), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_LOAD), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_SAVE), 0);
        EnableWindow(GetDlgItem(hwnd, IDC_SAVEPUB), 0);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH1), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2RSA), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2DSA), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2ECDSA), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2EDDSA), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2SK), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2MLDSA), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_BITS), 1);
        EnableMenuItem(state->filemenu, IDC_LOAD, MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->filemenu, IDC_LOADCLIP,
                       MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->filemenu, IDC_SAVE, MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->filemenu, IDC_SAVEPUB, MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_GENERATE, MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH1, MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH2RSA, MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH2DSA, MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH2ECDSA,
                       MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH2EDDSA,
                       MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH2MLDSA,
                       MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->cvtmenu, IDC_IMPORT, MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->cvtmenu, IDC_EXPORT_OPENSSH_AUTO,
                       MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->cvtmenu, IDC_EXPORT_OPENSSH_NEW,
                       MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->cvtmenu, IDC_EXPORT_SSHCOM,
                       MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_ADDCERT, MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_REMCERT, MF_GRAYED|MF_BYCOMMAND);
        break;
      case 1:                          /* generating key */
        hidemany(hwnd, nokey_ids, true);
        hidemany(hwnd, generating_ids, false);
        hidemany(hwnd, gotkey_ids_unconditional, true);
        hidemany(hwnd, gotkey_ids_conditional, true);
        EnableWindow(GetDlgItem(hwnd, IDC_GENERATE), 0);
        EnableWindow(GetDlgItem(hwnd, IDC_LOAD), 0);
        EnableWindow(GetDlgItem(hwnd, IDC_SAVE), 0);
        EnableWindow(GetDlgItem(hwnd, IDC_SAVEPUB), 0);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH1), 0);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2RSA), 0);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2DSA), 0);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2ECDSA), 0);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2EDDSA), 0);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2SK), 0);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2MLDSA), 0);
        EnableWindow(GetDlgItem(hwnd, IDC_BITS), 0);
        EnableMenuItem(state->filemenu, IDC_LOAD, MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->filemenu, IDC_LOADCLIP,
                       MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->filemenu, IDC_SAVE, MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->filemenu, IDC_SAVEPUB, MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_GENERATE, MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH1, MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH2RSA, MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH2DSA, MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH2ECDSA,
                       MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH2EDDSA,
                       MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH2MLDSA,
                       MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->cvtmenu, IDC_IMPORT, MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->cvtmenu, IDC_EXPORT_OPENSSH_AUTO,
                       MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->cvtmenu, IDC_EXPORT_OPENSSH_NEW,
                       MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->cvtmenu, IDC_EXPORT_SSHCOM,
                       MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_ADDCERT, MF_GRAYED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_REMCERT, MF_GRAYED|MF_BYCOMMAND);
        break;
      case 2:
        hidemany(hwnd, nokey_ids, true);
        hidemany(hwnd, generating_ids, true);
        hidemany(hwnd, gotkey_ids_unconditional, false);
        // gotkey_ids_conditional will be unhidden by setupbigedit2
        EnableWindow(GetDlgItem(hwnd, IDC_GENERATE), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_LOAD), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_SAVE), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_SAVEPUB), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH1), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2RSA), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2DSA), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2ECDSA), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2EDDSA), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2SK), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_KEYSSH2MLDSA), 1);
        EnableWindow(GetDlgItem(hwnd, IDC_BITS), 1);
        EnableMenuItem(state->filemenu, IDC_LOAD, MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->filemenu, IDC_LOADCLIP,
                       MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->filemenu, IDC_SAVE, MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->filemenu, IDC_SAVEPUB, MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_GENERATE, MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH1, MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH2RSA,MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH2DSA,MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH2ECDSA,
                       MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH2EDDSA,
                       MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->keymenu, IDC_KEYSSH2MLDSA,
                       MF_ENABLED|MF_BYCOMMAND);
        EnableMenuItem(state->cvtmenu, IDC_IMPORT, MF_ENABLED|MF_BYCOMMAND);
        /*
         * Enable export menu items if and only if the key type
         * supports this kind of export.
         */
        type = state->ssh2 ? SSH_KEYTYPE_SSH2 : SSH_KEYTYPE_SSH1;
#define do_export_menuitem(x,y) \
    EnableMenuItem(state->cvtmenu, x, MF_BYCOMMAND | \
                       (import_target_type(y)==type?MF_ENABLED:MF_GRAYED))
        do_export_menuitem(IDC_EXPORT_OPENSSH_AUTO, SSH_KEYTYPE_OPENSSH_AUTO);
        do_export_menuitem(IDC_EXPORT_OPENSSH_NEW, SSH_KEYTYPE_OPENSSH_NEW);
        do_export_menuitem(IDC_EXPORT_SSHCOM, SSH_KEYTYPE_SSHCOM);
#undef do_export_menuitem
        /*
         * Enable certificate menu items similarly.
         */
        {
            bool add_cert_allowed = false, rem_cert_allowed = false;

            if (state->ssh2 && state->ssh2key.key) {
                const ssh_keyalg *alg = ssh_key_alg(state->ssh2key.key);
                if (alg->is_certificate) {
                    /* If there's a certificate, we can remove it */
                    rem_cert_allowed = true;
                    /* And reset to the base algorithm for the next check */
                    alg = alg->base_alg;
                }

                /* Now, do we have any certified version of this alg? */
                for (size_t i = 0; i < n_keyalgs; i++) {
                    if (all_keyalgs[i]->base_alg == alg) {
                        add_cert_allowed = true;
                        break;
                    }
                }
            }

            EnableMenuItem(state->keymenu, IDC_ADDCERT, MF_BYCOMMAND |
                           (add_cert_allowed ? MF_ENABLED : MF_GRAYED));
            EnableMenuItem(state->keymenu, IDC_REMCERT, MF_BYCOMMAND |
                           (rem_cert_allowed ? MF_ENABLED : MF_GRAYED));
        }
        break;
    }
    kg_ppk_enable(hwnd);   /* KiTTY: PPK Parameters follow Save private key */
    kg_types_grey(hwnd, state);   /* KiTTY: KeyTypes */
}

/*
 * Helper functions to set the key type, taking care of keeping the
 * menu and radio button selections in sync and also showing/hiding
 * the appropriate size/curve control for the current key type.
 */
void ui_update_key_type_ctrls(HWND hwnd)
{
    enum { BITS, ECCURVE, EDCURVE, SK, MLDSAPARAMS, NOTHING } which;
    static const int sk_ids[] = {
        IDC_SKTYPESTATIC, IDC_SKTYPE, IDC_SKUV, 0
    };
    static const int bits_ids[] = {
        IDC_BITSSTATIC, IDC_BITS, 0
    };
    static const int eccurve_ids[] = {
        IDC_ECCURVESTATIC, IDC_ECCURVE, 0
    };
    static const int edcurve_ids[] = {
        IDC_EDCURVESTATIC, IDC_EDCURVE, 0
    };
    static const int mldsa_ids[] = {
        IDC_MLDSASTATIC, IDC_MLDSA, 0
    };
    static const int nothing_ids[] = {
        IDC_NOTHINGSTATIC, 0
    };

    if (IsDlgButtonChecked(hwnd, IDC_KEYSSH1) ||
        IsDlgButtonChecked(hwnd, IDC_KEYSSH2RSA) ||
        IsDlgButtonChecked(hwnd, IDC_KEYSSH2DSA)) {
        which = BITS;
    } else if (IsDlgButtonChecked(hwnd, IDC_KEYSSH2ECDSA)) {
        which = ECCURVE;
    } else if (IsDlgButtonChecked(hwnd, IDC_KEYSSH2EDDSA)) {
        which = EDCURVE;
    } else if (IsDlgButtonChecked(hwnd, IDC_KEYSSH2SK)) {
        which = SK;
    } else if (IsDlgButtonChecked(hwnd, IDC_KEYSSH2MLDSA)) {
        which = MLDSAPARAMS;
    } else {
        /* Currently not used since Ed25519 stopped being the only
         * thing in its class, but I'll keep it here in case it comes
         * in useful again */
        which = NOTHING;
    }

    hidemany(hwnd, bits_ids, which != BITS);
    hidemany(hwnd, eccurve_ids, which != ECCURVE);
    hidemany(hwnd, edcurve_ids, which != EDCURVE);
    hidemany(hwnd, sk_ids, which != SK);
    hidemany(hwnd, mldsa_ids, which != MLDSAPARAMS);
    hidemany(hwnd, nothing_ids, which != NOTHING);
    /* KiTTY: KeyTypes: the bit count starts at the minimum. On a change
     * of key type only: a typed value stays for the Generate check. */
    {
        static int kg_bits_fam = -1;
        int fam = which != BITS ? -1 :
            IsDlgButtonChecked(hwnd, IDC_KEYSSH1) ? KP_KT_RSA1 :
            IsDlgButtonChecked(hwnd, IDC_KEYSSH2DSA) ? KP_KT_DSA : KP_KT_RSA;
        if (fam != -1 && fam != kg_bits_fam) {
            uint32_t min = kitty_keypolicy_type_min(&kg_pol, fam);
            BOOL ok;
            UINT b = GetDlgItemInt(hwnd, IDC_BITS, &ok, false);
            if (min && min != 0xFFFFFFFFu && (!ok || b < min))
                SetDlgItemInt(hwnd, IDC_BITS, min, false);
        }
        kg_bits_fam = fam;
    }
    /* KiTTY: KeyRequireSecurityKeyPin: "PIN required" checked, greyed */
    if (kitty_keypolicy_on(&kg_pol, KP_KEY_REQUIRE_SK_PIN)) {
        CheckDlgButton(hwnd, IDC_SKUV, BST_CHECKED);
        EnableWindow(GetDlgItem(hwnd, IDC_SKUV), false);
    }
}
void ui_set_key_type(HWND hwnd, struct MainDlgState *state, int button)
{
    /* KiTTY: IDC_KEYSSH2SK and IDC_KEYSSH2MLDSA sit outside the
     * IDC_KEYSSH1..EDDSA range (ids are appended). SK has no menu item. */
    int i;
    bool outside = (button == IDC_KEYSSH2SK || button == IDC_KEYSSH2MLDSA);
    CheckRadioButton(hwnd, IDC_KEYSSH1, IDC_KEYSSH2EDDSA, button);
    CheckDlgButton(hwnd, IDC_KEYSSH2SK,
                   button == IDC_KEYSSH2SK ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(hwnd, IDC_KEYSSH2MLDSA,
                   button == IDC_KEYSSH2MLDSA ? BST_CHECKED : BST_UNCHECKED);
    if (outside) {
        for (i = IDC_KEYSSH1; i <= IDC_KEYSSH2EDDSA; i++)
            CheckMenuItem(state->keymenu, i, MF_BYCOMMAND | MF_UNCHECKED);
    } else {
        CheckMenuRadioItem(state->keymenu, IDC_KEYSSH1, IDC_KEYSSH2EDDSA,
                           button, MF_BYCOMMAND);
    }
    if (button == IDC_KEYSSH2MLDSA)
        CheckMenuRadioItem(state->keymenu, IDC_KEYSSH2MLDSA, IDC_KEYSSH2MLDSA,
                           IDC_KEYSSH2MLDSA, MF_BYCOMMAND);
    else
        CheckMenuItem(state->keymenu, IDC_KEYSSH2MLDSA,
                      MF_BYCOMMAND | MF_UNCHECKED);
    ui_update_key_type_ctrls(hwnd);
}
void ui_set_primepolicy(HWND hwnd, struct MainDlgState *state, int option)
{
    CheckMenuRadioItem(state->keymenu, IDC_PRIMEGEN_PROB,
                       IDC_PRIMEGEN_MAURER_COMPLEX, option, MF_BYCOMMAND);
    switch (option) {
      case IDC_PRIMEGEN_PROB:
        state->primepolicy = &primegen_probabilistic;
        break;
      case IDC_PRIMEGEN_MAURER_SIMPLE:
        state->primepolicy = &primegen_provable_maurer_simple;
        break;
      case IDC_PRIMEGEN_MAURER_COMPLEX:
        state->primepolicy = &primegen_provable_maurer_complex;
        break;
    }
}
void ui_set_rsa_strong(HWND hwnd, struct MainDlgState *state, bool enable)
{
    state->rsa_strong = enable;
    CheckMenuItem(state->keymenu, IDC_RSA_STRONG,
                  (enable ? MF_CHECKED : 0) | MF_BYCOMMAND);
}
static FingerprintType idc_to_fptype(int option)
{
    switch (option) {
      case IDC_FPTYPE_SHA256:
        return SSH_FPTYPE_SHA256;
      case IDC_FPTYPE_MD5:
        return SSH_FPTYPE_MD5;
      default:
        unreachable("bad control id in idc_to_fptype");
    }
}
static int fptype_to_idc(FingerprintType fptype)
{
    switch (fptype) {
      case SSH_FPTYPE_SHA256:
        return IDC_FPTYPE_SHA256;
      case SSH_FPTYPE_MD5:
        return IDC_FPTYPE_MD5;
      default:
        unreachable("bad fptype in fptype_to_idc");
    }
}
void ui_set_fptype(HWND hwnd, struct MainDlgState *state, int option)
{
    CheckMenuRadioItem(state->keymenu, IDC_FPTYPE_SHA256,
                       IDC_FPTYPE_MD5, option, MF_BYCOMMAND);

    state->fptype = idc_to_fptype(option);

    if (state->key_exists && state->ssh2) {
        char *fp = ssh2_fingerprint(state->ssh2key.key, state->fptype);
        SetDlgItemText(hwnd, IDC_FINGERPRINT, fp);
        sfree(fp);
    }
}

static void update_ui_after_ssh2_pubkey_change(
    HWND hwnd, struct MainDlgState *state)
{
    /* Smaller version of update_ui_after_load which doesn't need to
     * be told things like the passphrase, which we aren't changing
     * anyway */
    char *savecomment = state->ssh2key.comment;
    state->ssh2key.comment = NULL;
    char *fp = ssh2_fingerprint(state->ssh2key.key, state->fptype);
    state->ssh2key.comment = savecomment;

    SetDlgItemText(hwnd, IDC_FINGERPRINT, fp);
    sfree(fp);

    setupbigedit2(hwnd, &state->ssh2key);
}

/* KiTTY: the protected copy written this session belongs to the key in
 * the window. Another key (generated, loaded, from the clipboard): no
 * notice "still Windows Hello protected" for the copy of the key before. */
static void kg_forget_hello_copy(struct MainDlgState *state)
{
    sfree(state->hello_saved_path);
    state->hello_saved_path = NULL;
}

static void update_ui_after_load(HWND hwnd, struct MainDlgState *state,
                                 const char *passphrase, int type,
                                 RSAKey *newkey1, ssh2_userkey *newkey2)
{
    SetDlgItemText(hwnd, IDC_PASSPHRASE1EDIT, passphrase);
    SetDlgItemText(hwnd, IDC_PASSPHRASE2EDIT, passphrase);

    /* KiTTY: the structure copies below overwrite whatever key we were
     * already holding - wipe it first instead of stranding it in the heap. */
    burn_key_state(state);

    if (type == SSH_KEYTYPE_SSH1) {
        char *fingerprint, *savecomment;

        state->ssh2 = false;
        state->commentptr = &state->key.comment;
        state->key = *newkey1;         /* structure copy */

        /*
         * Set the key fingerprint.
         */
        savecomment = state->key.comment;
        state->key.comment = NULL;
        fingerprint = rsa_ssh1_fingerprint(&state->key);
        state->key.comment = savecomment;
        SetDlgItemText(hwnd, IDC_FINGERPRINT, fingerprint);
        sfree(fingerprint);

        /*
         * Construct a decimal representation of the key, for pasting
         * into .ssh/authorized_keys on a Unix box.
         */
        setupbigedit1(hwnd, &state->key);
    } else {
        state->ssh2 = true;
        state->commentptr = &state->ssh2key.comment;
        state->ssh2key = *newkey2;      /* structure copy */
        sfree(newkey2);

        update_ui_after_ssh2_pubkey_change(hwnd, state);
    }
    SetDlgItemText(hwnd, IDC_COMMENTEDIT,
                   *state->commentptr);

    /*
     * Finally, hide the progress bar and show the key data.
     */
    ui_set_state(hwnd, state, 2);
    state->key_exists = true;

    /* KiTTY: the UI above is fully updated - swap the private key out of
     * memory for the encrypted blob + public stand-in. */
    if (state->ssh2)
        protect_current_ssh2_key(state);
}

static void kg_hello_sync(HWND hwnd);   /* defined below */
static void kg_sk_hello_gate(HWND hwnd, struct MainDlgState *state);

/*
 * KiTTY: a key file load or save (Argon2, seconds to minutes) in a worker
 * thread. The window keeps painting and answering ("Not Responding" was the
 * result in the window thread): move and minimize work, controls greyed, a
 * click, a key or the menu beeps, a close hides the window until the end
 * (kitty/kitty_busy_input.c). After KG_BUSY_SHOW_MS the Key box shows `text`
 * and a moving progress bar (Argon2 reports no progress). No thread: the
 * job runs here, as before.
 */
#define KG_BUSY_SHOW_MS 250
static bool kg_busy;
/* a Close click during the last key file job: kittygen closed after a
 * successful load or save, dropped after a failure */
static bool kg_close_wanted;

struct kg_busy_job {
    void (*fn)(void *ctx);
    void *ctx;
};

static DWORD WINAPI kg_busy_thread(void *p)
{
    struct kg_busy_job *j = (struct kg_busy_job *)p;
    j->fn(j->ctx);
    return 0;
}

static void kg_busy_show(HWND hwnd, const char *text, bool *vis, bool on)
{
    static const int *const lists[] = {
        nokey_ids, gotkey_ids_unconditional, gotkey_ids_conditional,
    };
    HWND pb = GetDlgItem(hwnd, IDC_PROGRESS);
    size_t k = 0;
    for (size_t l = 0; l < lenof(lists); l++)
        for (const int *id = lists[l]; *id; id++, k++) {
            HWND c = GetDlgItem(hwnd, *id);
            if (on) {
                vis[k] = c && IsWindowVisible(c);
                if (vis[k])
                    ShowWindow(c, SW_HIDE);
            } else if (vis[k]) {
                ShowWindow(c, SW_SHOW);
            }
        }
    if (on) {
        SetDlgItemText(hwnd, IDC_GENERATING, text);
        SetWindowLongPtr(pb, GWL_STYLE,
                         GetWindowLongPtr(pb, GWL_STYLE) | PBS_MARQUEE);
        SendMessage(pb, PBM_SETMARQUEE, TRUE, 30);
        hidemany(hwnd, generating_ids, false);
    } else {
        hidemany(hwnd, generating_ids, true);
        SendMessage(pb, PBM_SETMARQUEE, FALSE, 0);
        SetWindowLongPtr(pb, GWL_STYLE,
                         GetWindowLongPtr(pb, GWL_STYLE) & ~PBS_MARQUEE);
    }
}

static void kg_busy_run(HWND hwnd, const char *text,
                        void (*fn)(void *ctx), void *ctx)
{
    struct kg_busy_job job = { fn, ctx };
    bool vis[lenof(nokey_ids) + lenof(gotkey_ids_unconditional) +
             lenof(gotkey_ids_conditional)];
    bool shown = false, quit = false;
    WPARAM quit_code = 0;
    HWND focus = GetFocus();
    DWORD start = GetTickCount();
    HANDLE th;

    if (kg_busy) {                     /* never nested */
        fn(ctx);
        return;
    }
    kg_close_wanted = false;
    th = CreateThread(NULL, 0, kg_busy_thread, &job, 0, NULL);
    if (!th) {
        fn(ctx);
        return;
    }
    kg_busy = true;
    kitty_busy_input_begin();
    for (;;) {
        DWORD left = INFINITE;
        if (!shown) {
            DWORD gone = GetTickCount() - start;
            left = gone >= KG_BUSY_SHOW_MS ? 0 : KG_BUSY_SHOW_MS - gone;
        }
        DWORD w = MsgWaitForMultipleObjects(1, &th, FALSE, left,
                                            QS_ALLINPUT);
        if (w == WAIT_OBJECT_0)
            break;
        if (w == WAIT_TIMEOUT) {
            kg_busy_show(hwnd, text, vis, true);
            shown = true;
            continue;
        }
        MSG m;
        while (PeekMessage(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) {
                quit = true;
                quit_code = m.wParam;
                continue;
            }
            if (kitty_busy_input_held(&m))
                continue;
            TranslateMessage(&m);
            DispatchMessage(&m);
        }
    }
    CloseHandle(th);
    if (shown)
        kg_busy_show(hwnd, text, vis, false);
    kitty_busy_input_end();
    kg_close_wanted = kitty_busy_input_take_close(hwnd);
    kg_busy = false;
    if (focus && IsWindow(focus))
        SetFocus(focus);
    if (quit)
        PostQuitMessage((int)quit_code);
}

/* The load step of load_key_file, as a busy job. */
struct kg_load_job {
    int type, realtype;
    Filename *filename;
    const char *data;                  /* KiTTY: the clipboard text, or NULL */
    size_t len;
    char *passphrase;
    RSAKey *newkey1;
    ssh2_userkey *newkey2;
    const char *errmsg;
    int ret;
};

static void kg_load_job_fn(void *p)
{
    struct kg_load_job *j = (struct kg_load_job *)p;
    if (j->data) {
        BinarySource src[1];
        BinarySource_BARE_INIT(src, j->data, j->len);
        if (j->type == SSH_KEYTYPE_SSH1) {
            if (j->realtype == j->type)
                j->ret = rsa1_load_s(src, j->newkey1, j->passphrase,
                                     &j->errmsg);
            else
                j->ret = import_ssh1_s(src, j->realtype, j->newkey1,
                                       j->passphrase, &j->errmsg);
            return;
        }
        if (j->realtype == j->type)
            j->newkey2 = ppk_load_s(src, j->passphrase, &j->errmsg);
        else
            j->newkey2 = import_ssh2_s(src, j->realtype, j->passphrase,
                                       &j->errmsg);
        j->ret = j->newkey2 == SSH2_WRONG_PASSPHRASE ? -1 :
                 j->newkey2 ? 1 : 0;
        return;
    }
    if (j->type == SSH_KEYTYPE_SSH1) {
        if (j->realtype == j->type)
            j->ret = rsa1_load_f(j->filename, j->newkey1, j->passphrase,
                                 &j->errmsg);
        else
            j->ret = import_ssh1(j->filename, j->realtype, j->newkey1,
                                 j->passphrase, &j->errmsg);
    } else {
        if (j->realtype == j->type)
            j->newkey2 = ppk_load_f(j->filename, j->passphrase, &j->errmsg);
        else
            j->newkey2 = import_ssh2(j->filename, j->realtype, j->passphrase,
                                     &j->errmsg);
        if (j->newkey2 == SSH2_WRONG_PASSPHRASE)
            j->ret = -1;
        else if (!j->newkey2)
            j->ret = 0;
        else
            j->ret = 1;
    }
}

/* The PPK write and the foreign-format export of the Save private key
 * command, as a busy job. */
struct kg_save_job {
    bool export_fmt;
    int type;
    Filename *fn;
    ssh2_userkey *key;
    char *xpass;                       /* export: the passphrase or NULL */
    const char *pass;                  /* PPK: the passphrase or NULL */
    const ppk_save_parameters *params;
    const char *why;
    bool ret;
    DWORD werr;                        /* the worker's Windows error */
};

static void kg_save_job_fn(void *p)
{
    struct kg_save_job *j = (struct kg_save_job *)p;
    if (j->export_fmt)
        j->ret = export_ssh2(j->fn, j->type, j->key, j->xpass);
    else
        j->ret = ppk_save_f_err(j->fn, j->key, j->pass, j->params, &j->why);
    j->werr = j->ret ? 0 : GetLastError();
}

void load_key_file(HWND hwnd, struct MainDlgState *state,
                   Filename *filename, bool was_import_cmd)
{
    char *passphrase;
    bool needs_pass;
    int type, realtype;
    int ret;
    const char *errmsg = NULL;
    char *comment;
    RSAKey newkey1;
    ssh2_userkey *newkey2 = NULL;

    type = realtype = key_type(filename);
    if (type != SSH_KEYTYPE_SSH1 &&
        type != SSH_KEYTYPE_SSH2 &&
        !import_possible(type)) {
        char *msg = dupprintf("Couldn't load private key (%s)",
                              key_type_to_str(type));
        message_box(hwnd, msg, KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR,
                    false, HELPCTXID(errors_cantloadkey));
        sfree(msg);
        return;
    }

    if (type != SSH_KEYTYPE_SSH1 &&
        type != SSH_KEYTYPE_SSH2) {
        realtype = type;
        type = import_target_type(type);
    }

    comment = NULL;
    passphrase = NULL;
    if (realtype == SSH_KEYTYPE_SSH1)
        needs_pass = rsa1_encrypted_f(filename, &comment);
    else if (realtype == SSH_KEYTYPE_SSH2)
        needs_pass = ppk_encrypted_f(filename, &comment);
    else
        needs_pass = import_encrypted(filename, realtype, &comment);
    /* KiTTY: a Hello-protected file (a .hello sidecar beside it) opens
     * through Windows Hello first; DENIED or no door here falls to the
     * typed prompt, where the recovery passphrase and the printed secret
     * are translated into the file's real passphrase. */
    bool hello_tried = false;
    do {
        burnstr(passphrase);
        passphrase = NULL;

        if (needs_pass && !hello_tried && realtype == SSH_KEYTYPE_SSH2 &&
            kageant_hello_has_sidecar(filename_to_str(filename))) {
            char *hp = NULL;
            hello_tried = true;
            if (kageant_hello_unlock(filename_to_str(filename), hwnd,
                                     &hp, NULL) == KAGEANT_HELLO_OK && hp) {
                passphrase = hp;
                goto have_passphrase;
            }
            burnstr(hp);
            /* fall through to the typed prompt */
        }
        if (needs_pass) {
            int dlgret;
            struct PassphraseProcStruct pps;
            pps.passphrase = &passphrase;
            pps.comment = comment;
            pps.hello = (realtype == SSH_KEYTYPE_SSH2 &&
                         kageant_hello_has_sidecar(
                             filename_to_str(filename)));
            /* KiTTY: owned by the kittygen window - modal to it (no second
             * Load meanwhile), centred over it. Was: no owner. */
            dlgret = DialogBoxParam(hinst,
                                    MAKEINTRESOURCE(210),
                                    hwnd, PassphraseProc,
                                    (LPARAM) &pps);
            if (!dlgret) {
                ret = -2;
                break;
            }
            assert(passphrase != NULL);
            if (realtype == SSH_KEYTYPE_SSH2 &&
                kageant_hello_has_sidecar(filename_to_str(filename))) {
                char *real = kageant_hello_translate(
                    filename_to_str(filename), passphrase, NULL);
                if (real) {
                    burnstr(passphrase);
                    passphrase = real;
                }
            }
        } else
            passphrase = dupstr("");
      have_passphrase:;
        {
            /* KiTTY: Argon2 in a worker, the window answers meanwhile */
            struct kg_load_job lj = {
                type, realtype, filename, NULL, 0, passphrase, &newkey1,
                NULL, NULL, 0,
            };
            kg_busy_run(hwnd, KT_KGEN_BUSY_LOAD, kg_load_job_fn, &lj);
            newkey2 = lj.newkey2;
            errmsg = lj.errmsg;
            ret = lj.ret;
            /* KiTTY: an encrypted new-format OpenSSH key reports a wrong
             * passphrase as "decryption check failed": the prompt again,
             * as in kageant. Was: an error message box. */
            if (ret == 0 && needs_pass && errmsg &&
                !strcmp(errmsg, "decryption check failed"))
                ret = -1;
        }
    } while (ret == -1);
    if (comment)
        sfree(comment);
    if (ret == 0) {
        char *msg = dupprintf("Couldn't load private key (%s)", errmsg);
        message_box(hwnd, msg, KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR,
                    false, HELPCTXID(errors_cantloadkey));
        sfree(msg);
    } else if (ret == 1) {
        /*
         * Now update the key controls with all the
         * key data.
         */
        update_ui_after_load(hwnd, state, passphrase, type, &newkey1, newkey2);

        sfree(state->loaded_path);
        state->loaded_path = dupstr(filename_to_str(filename));
        sfree(state->save_path);
        state->save_path = dupstr(state->loaded_path);
        state->save_type = realtype;
        state->save_by_comment = false;
        kg_forget_hello_copy(state);
        kg_ppk_loaded(hwnd, realtype, state->loaded_path, true);
        kg_sk_hello_gate(hwnd, state);
        /* KiTTY: reflect the loaded file's Hello protection in the checkbox,
         * so ticking/unticking + Save is the arm/disarm gesture. Only where
         * the box is live at all. */
        if (kg_hello_box_live(hwnd)) {
            CheckDlgButton(hwnd, IDC_HELLOPROTECT,
                           (realtype == SSH_KEYTYPE_SSH2 &&
                            kageant_hello_has_sidecar(
                                filename_to_str(filename))) ?
                           BST_CHECKED : BST_UNCHECKED);
            kg_hello_sync(hwnd);
        }
        /* KiTTY: event 403 - a key from a file, its protection as loaded
         * (filling the fields above counted as an edit) */
        state->kitty_pp_from_file = true;
        state->kitty_pp_edited = false;
        state->kg_dirty = false;       /* the window holds the file's key */

        /*
         * If the user has imported a foreign key
         * using the Load command, let them know.
         * If they've used the Import command, be
         * silent.
         */
        if (realtype != type && !was_import_cmd) {
            char msg[512];
            sprintf(msg, "Successfully imported foreign key\n"
                    "(%s).\n"
                    "To use this key with KiTTY++, you need to\n"
                    "use the \"Save private key\" command to\n"
                    "save it in KiTTY++'s own format.",
                    key_type_to_str(realtype));
            MessageBox(NULL, msg, KT_CAP_KGEN_NOTICE,
                       MB_OK | MB_ICONINFORMATION);
        }
    }
    burnstr(passphrase);
    /* KiTTY: a Close click during the load: kittygen closed now, the load
     * done. Failed or cancelled: dropped */
    if (kg_close_wanted && ret == 1)
        PostMessage(hwnd, WM_CLOSE, 0, 0);
    kg_close_wanted = false;
}

/*
 * KiTTY: File > Load private key from clipboard (Ctrl+V outside a
 * writable text field). The clipboard text read into memory, never into
 * a file: OpenSSH, PEM, ssh.com, PPK and SSH-1 text. Loaded: the
 * clipboard cleared, a message box shows it. Cancelled or failed: the
 * clipboard unchanged. The key counts as unsaved: no file holds it.
 */
static char *kg_clip_text(HWND hwnd, size_t *lenp)
{
    char *buf = NULL;
    *lenp = 0;
    if (!OpenClipboard(hwnd))
        return NULL;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    const wchar_t *w = h ? (const wchar_t *)GlobalLock(h) : NULL;
    if (w) {
        int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
        if (n > 1) {
            buf = snewn(n, char);
            WideCharToMultiByte(CP_UTF8, 0, w, -1, buf, n, NULL, NULL);
            *lenp = (size_t)(n - 1);
        }
        GlobalUnlock(h);
    }
    CloseClipboard();
    return buf;
}

/* KiTTY: the start name of "Save private key as:" and "Save public key
 * as:". Key from a PPK file (or saved as one): that file. From an OpenSSH,
 * PEM or ssh.com file: the same folder and name, extension .ppk. Export
 * (Conversions): the name without .ppk. Public key: the name with the
 * extension .pub. Generated key: the key comment, extension .ppk or .pub
 * (export: none). Key from the clipboard: none. */
enum { KG_INIT_SAVE, KG_INIT_EXPORT, KG_INIT_PUB };
static Filename *kg_save_initial(struct MainDlgState *state, int what)
{
    const char *path = state->save_path, *name, *ext;
    char *s;
    Filename *fn;

    if ((!path || !*path) && state->save_by_comment &&
        state->commentptr && *state->commentptr && **state->commentptr) {
        /* a generated key: the comment as the file name, in the folder the
         * file dialog used last. Characters a file name cannot hold: _ */
        char *c = dupstr(*state->commentptr);
        size_t n;
        for (char *q = c; *q; q++)
            if ((unsigned char)*q < 32 || strchr("\\/:*?\"<>|", *q))
                *q = '_';
        n = strlen(c);
        while (n && (c[n - 1] == '.' || c[n - 1] == ' '))
            c[--n] = '\0';            /* Windows drops them */
        s = !n ? NULL :
            what == KG_INIT_PUB ? dupprintf("%s.pub", c) :
            what == KG_INIT_EXPORT ? dupstr(c) : dupprintf("%s.ppk", c);
        sfree(c);
        if (!s)
            return NULL;
        fn = filename_from_str(s);
        sfree(s);
        return fn;
    }
    if (!path || !*path)
        return NULL;
    name = path;
    for (const char *q = path; *q; q++)
        if (*q == '\\' || *q == '/' || *q == ':')
            name = q + 1;
    ext = strrchr(name, '.');
    if (ext == name)
        ext = NULL;                    /* ".ssh_key": a name, no extension */
    if (what == KG_INIT_PUB) {
        if (ext)
            s = dupprintf("%.*s.pub", (int)(ext - path), path);
        else
            s = dupprintf("%s.pub", path);
    } else if (what == KG_INIT_EXPORT) {
        if (ext && !stricmp(ext, ".ppk"))
            s = dupprintf("%.*s", (int)(ext - path), path);
        else
            s = dupstr(path);
    } else if (state->save_type == SSH_KEYTYPE_SSH2 ||
               state->save_type == SSH_KEYTYPE_SSH1) {
        s = dupstr(path);
    } else if (ext) {
        s = dupprintf("%.*s.ppk", (int)(ext - path), path);
    } else {
        s = dupprintf("%s.ppk", path);
    }
    fn = filename_from_str(s);
    sfree(s);
    return fn;
}

static void kg_load_clipboard(HWND hwnd, struct MainDlgState *state)
{
    size_t alloc = 0, len;
    char *text, *data, *passphrase = NULL, *comment = NULL;
    int type, realtype, ret;
    bool needs_pass;
    const char *errmsg = NULL;
    RSAKey newkey1;
    ssh2_userkey *newkey2 = NULL;
    Filename *what;
    BinarySource src[1];

    if (!state || state->generation_thread_exists || kg_busy)
        return;
    text = kg_clip_text(hwnd, &alloc);
    data = text;
    len = alloc;
    while (data && len && (*data == ' ' || *data == '\t' ||
                           *data == '\r' || *data == '\n')) {
        data++;
        len--;
    }
    if (!data || !len) {
        MessageBox(hwnd, KT_KGEN_CLIP_NOKEY, KT_CAP_KITTYGEN,
                   MB_OK | MB_ICONINFORMATION);
        goto out;
    }
    BinarySource_BARE_INIT(src, data, len);
    type = realtype = key_type_s(src);
    if (type == SSH_KEYTYPE_SSH1_PUBLIC ||
        type == SSH_KEYTYPE_SSH2_PUBLIC_RFC4716 ||
        type == SSH_KEYTYPE_SSH2_PUBLIC_OPENSSH) {
        MessageBox(hwnd, KT_KGEN_CLIP_PUBONLY, KT_CAP_KITTYGEN,
                   MB_OK | MB_ICONINFORMATION);
        goto out;
    }
    if (type != SSH_KEYTYPE_SSH1 && type != SSH_KEYTYPE_SSH2 &&
        !import_possible(type)) {
        MessageBox(hwnd, KT_KGEN_CLIP_NOKEY, KT_CAP_KITTYGEN,
                   MB_OK | MB_ICONINFORMATION);
        goto out;
    }
    {
        char *before = dupprintf(KT_KGEN_BEFORE_LOAD_FMT, KT_KGEN_CLIP_WHAT);
        char *action = dupprintf(KT_KGEN_ACTION_LOAD_FMT, KT_KGEN_CLIP_WHAT);
        bool ok = kg_confirm_discard(hwnd, state, before, action);
        sfree(before);
        sfree(action);
        if (!ok)
            goto out;
    }
    if (type != SSH_KEYTYPE_SSH1 && type != SSH_KEYTYPE_SSH2)
        type = import_target_type(type);

    what = filename_from_str("clipboard");
    BinarySource_BARE_INIT(src, data, len);
    if (realtype == SSH_KEYTYPE_SSH1)
        needs_pass = rsa1_encrypted_s(src, &comment);
    else if (realtype == SSH_KEYTYPE_SSH2)
        needs_pass = ppk_encrypted_s(src, &comment);
    else
        needs_pass = import_encrypted_s(what, src, realtype, &comment);
    do {
        burnstr(passphrase);
        passphrase = NULL;
        if (needs_pass) {
            struct PassphraseProcStruct pps;
            pps.passphrase = &passphrase;
            pps.comment = comment;
            pps.hello = false;
            if (!DialogBoxParam(hinst, MAKEINTRESOURCE(210), hwnd,
                                PassphraseProc, (LPARAM) &pps)) {
                ret = -2;
                break;
            }
            assert(passphrase != NULL);
        } else
            passphrase = dupstr("");
        {
            struct kg_load_job lj = {
                type, realtype, what, data, len, passphrase, &newkey1,
                NULL, NULL, 0,
            };
            kg_busy_run(hwnd, KT_KGEN_BUSY_LOAD, kg_load_job_fn, &lj);
            newkey2 = lj.newkey2;
            errmsg = lj.errmsg;
            ret = lj.ret;
            /* KiTTY: an encrypted new-format OpenSSH key reports a wrong
             * passphrase as "decryption check failed": the prompt again,
             * as in kageant. Was: an error message box. */
            if (ret == 0 && needs_pass && errmsg &&
                !strcmp(errmsg, "decryption check failed"))
                ret = -1;
        }
    } while (ret == -1);
    sfree(comment);
    filename_free(what);
    if (ret == 0) {
        char *msg = dupprintf("Couldn't load private key (%s)", errmsg);
        message_box(hwnd, msg, KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR,
                    false, HELPCTXID(errors_cantloadkey));
        sfree(msg);
    } else if (ret == 1) {
        update_ui_after_load(hwnd, state, passphrase, type, &newkey1,
                             newkey2);
        sfree(state->loaded_path);
        state->loaded_path = NULL;
        sfree(state->save_path);       /* no file: no start name */
        state->save_path = NULL;
        state->save_by_comment = false;
        kg_forget_hello_copy(state);
        kg_ppk_loaded_src(hwnd, realtype, NULL, data, len, true);
        kg_sk_hello_gate(hwnd, state);
        if (kg_hello_box_live(hwnd)) {
            CheckDlgButton(hwnd, IDC_HELLOPROTECT, BST_UNCHECKED);
            kg_hello_sync(hwnd);
        }
        state->kitty_pp_from_file = true;
        state->kitty_pp_edited = false;
        state->kg_dirty = true;        /* no file holds this key */
        if (OpenClipboard(hwnd)) {
            EmptyClipboard();
            CloseClipboard();
        }
        MessageBox(hwnd, KT_KGEN_CLIP_DONE, KT_CAP_KITTYGEN,
                   MB_OK | MB_ICONINFORMATION);
    }
    burnstr(passphrase);
    if (kg_close_wanted && ret == 1)
        PostMessage(hwnd, WM_CLOSE, 0, 0);
    kg_close_wanted = false;
  out:
    if (text) {
        smemclr(text, alloc);
        sfree(text);
    }
}

/* Ctrl+V on the main window outside a writable text field: the clipboard
 * load. A thread hook: the main window is a modal dialog, no message loop
 * of its own. */
static HHOOK kg_kbd_hook;
static HWND kg_kbd_main;

static LRESULT CALLBACK kg_kbd_proc(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION && wParam == 'V' && !(lParam & 0x80000000) &&
        !(lParam & 0x40000000) && (GetKeyState(VK_CONTROL) & 0x8000) &&
        !(GetKeyState(VK_MENU) & 0x8000) &&
        !(GetKeyState(VK_SHIFT) & 0x8000) && kg_kbd_main &&
        IsWindowEnabled(kg_kbd_main) &&
        GetActiveWindow() == kg_kbd_main) {
        HWND f = GetFocus();
        char cls[16] = "";
        if (f)
            GetClassName(f, cls, sizeof(cls));
        bool writable = !stricmp(cls, "Edit") &&
            !(GetWindowLong(f, GWL_STYLE) & ES_READONLY) &&
            IsWindowEnabled(f);
        if (!writable) {
            PostMessage(kg_kbd_main, WM_COMMAND,
                        MAKEWPARAM(IDC_LOADCLIP, BN_CLICKED), 0);
            return 1;
        }
    }
    return CallNextHookEx(kg_kbd_hook, code, wParam, lParam);
}

/* KiTTY: the warning for a certificate without names (OpenSSH 10.3 matches
 * it against no principal), NULL when it has names or another type. */
static const char *kitty_cert_nameless_warning(ssh_key *key)
{
    key_components *kc = ssh_key_components(key);
    const char *type = NULL, *warn = NULL;
    bool names = false;
    for (size_t i = 0; kc && i < kc->ncomponents; i++) {
        const key_component *c = &kc->components[i];
        if (c->type != KCT_TEXT)
            continue;
        if (!strcmp(c->name, "cert_type"))
            type = c->str->s;
        else if (!strncmp(c->name, "cert_valid_principal_", 21))
            names = true;
    }
    if (!names && type && !strcmp(type, "host"))
        warn = KT_CERT_INFO_NO_HOST_NAMES;
    else if (!names && type && !strcmp(type, "user"))
        warn = KT_CERT_INFO_NO_USER_NAMES;
    if (kc)
        key_components_free(kc);
    return warn;
}

void add_certificate(HWND hwnd, struct MainDlgState *state,
                     Filename *filename)
{
    int type = key_type(filename);
    if (type != SSH_KEYTYPE_SSH2_PUBLIC_RFC4716 &&
        type != SSH_KEYTYPE_SSH2_PUBLIC_OPENSSH) {
        char *msg = dupprintf("Couldn't load certificate (%s)",
                              key_type_to_str(type));
        message_box(hwnd, msg, KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR,
                    false, HELPCTXID(errors_cantloadkey));
        sfree(msg);
        return;
    }

    char *algname = NULL;
    char *comment = NULL;
    const char *error = NULL;
    strbuf *pub = strbuf_new();
    if (!ppk_loadpub_f(filename, &algname, BinarySink_UPCAST(pub), &comment,
                       &error)) {
        char *msg = dupprintf("Couldn't load certificate (%s)", error);
        message_box(hwnd, msg, KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR,
                    false, HELPCTXID(errors_cantloadkey));
        sfree(msg);
        strbuf_free(pub);
        return;
    }

    sfree(comment);

    const ssh_keyalg *alg = find_pubkey_alg(algname);
    if (!alg) {
        char *msg = dupprintf("Couldn't load certificate (unsupported "
                              "algorithm name '%s')", algname);
        message_box(hwnd, msg, KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR,
                    false, HELPCTXID(errors_cantloadkey));
        sfree(msg);
        sfree(algname);
        strbuf_free(pub);
        return;
    }

    sfree(algname);

    /* Check the two public keys match apart from certificates */
    strbuf *old_basepub = strbuf_new();
    ssh_key_public_blob(ssh_key_base_key(state->ssh2key.key),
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
        char *msg = dupprintf("Certificate is for a different public key");
        message_box(hwnd, msg, KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR,
                    false, HELPCTXID(errors_cantloadkey));
        sfree(msg);
        strbuf_free(pub);
        return;
    }

    /* KiTTY: the private blob needs the real key, not the public stand-in -
     * materialise it for just this extraction. Abort on failure. */
    ssh_key *livekey = materialise_ssh2_key(state);
    if (!livekey) {
        char *msg = dupprintf(KT_KGEN_DECRYPT_FAILED);
        message_box(hwnd, msg, KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR,
                    false, HELPCTXID(errors_cantloadkey));
        sfree(msg);
        strbuf_free(pub);
        return;
    }
    strbuf *priv = strbuf_new_nm();
    ssh_key_private_blob(livekey, BinarySink_UPCAST(priv));
    finished_with_ssh2_key(state, livekey);
    ssh_key *newkey = ssh_key_new_priv(
        alg, ptrlen_from_strbuf(pub), ptrlen_from_strbuf(priv));
    strbuf_free(pub);
    strbuf_free(priv);

    if (!newkey) {
        char *msg = dupprintf("Couldn't combine certificate with key");
        message_box(hwnd, msg, KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR,
                    false, HELPCTXID(errors_cantloadkey));
        sfree(msg);
        return;
    }

    /* KiTTY: NOT ssh_key_free() - a generated key is interior to state, and
     * freeing it that way killed kittygen on the spot (reproduced
     * with a CA-signed certificate for a just-generated Ed25519 key). */
    free_current_ssh2_key(state);
    state->ssh2key.key = newkey;
    /* KiTTY: newkey is a full private key - protect it and swap the
     * stand-in back in (this also drops the pre-certificate blob). */
    protect_current_ssh2_key(state);

    update_ui_after_ssh2_pubkey_change(hwnd, state);
    ui_set_state(hwnd, state, 2);

    /* KiTTY: attached, with a warning when the certificate holds no names
     * (no refusal: the user may know why) */
    {
        const char *warn = kitty_cert_nameless_warning(state->ssh2key.key);
        if (warn)
            message_box(hwnd, warn, KT_CAP_KITTYGEN_WARNING,
                        MB_OK | MB_ICONWARNING, false, 0);
    }
}

void remove_certificate(HWND hwnd, struct MainDlgState *state)
{
    /* KiTTY: cloning the base key must clone the PRIVATE key, so it has to
     * work on the materialised real key, not the public stand-in. */
    ssh_key *livekey = materialise_ssh2_key(state);
    if (!livekey) {
        MessageBox(hwnd, KT_KGEN_DECRYPT_FAILED,
                   KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR);
        return;
    }
    ssh_key *newkey = ssh_key_clone(ssh_key_base_key(livekey));
    finished_with_ssh2_key(state, livekey);
    free_current_ssh2_key(state);          /* see add_certificate */
    state->ssh2key.key = newkey;
    /* KiTTY: re-protect the uncertified private key. */
    protect_current_ssh2_key(state);
    update_ui_after_ssh2_pubkey_change(hwnd, state);
    ui_set_state(hwnd, state, 2);
}

static void start_generating_key(HWND hwnd, struct MainDlgState *state)
{
    static const char generating_msg[] =
        "Please wait while a key is generated...";

    struct rsa_key_thread_params *params;
    DWORD threadid;

    /* KiTTY: the generation thread writes straight into state's key union, so
     * anything still in there has to be wiped BEFORE it starts. */
    burn_key_state(state);

    /* KiTTY: and then ZEROED. The union may still hold byte residue of a
     * previous key of a DIFFERENT type (snew doesn't zero it at startup
     * either), and the generators don't initialise every field of their
     * member - rsa_generate never touches RSAKey.comment, so freersakey()
     * would later sfree() whatever stale pointer of an old eddsa/ecdsa key
     * happened to overlay it (crashed live: generate Ed25519,
     * then generate RSA). The members all overlay each other, so zeroing
     * each one in turn clears the union's full extent. */
    memset(&state->key, 0, sizeof(state->key));
    memset(&state->dsakey, 0, sizeof(state->dsakey));
    memset(&state->eckey, 0, sizeof(state->eckey));
    memset(&state->edkey, 0, sizeof(state->edkey));

    SetDlgItemText(hwnd, IDC_GENERATING, generating_msg);
    SendDlgItemMessage(hwnd, IDC_PROGRESS, PBM_SETRANGE, 0,
                       MAKELPARAM(0, PROGRESSRANGE));
    SendDlgItemMessage(hwnd, IDC_PROGRESS, PBM_SETPOS, 0, 0);

    params = snew(struct rsa_key_thread_params);
    memset(params, 0, sizeof(*params));   /* the key union starts empty */
    params->fate = KG_RUNNING;
    params->progressbar = GetDlgItem(hwnd, IDC_PROGRESS);
    params->dialog = hwnd;
    params->key_bits = state->key_bits;
    params->curve_bits = state->curve_bits;
    params->keytype = state->keytype;
    params->primepolicy = state->primepolicy;
    params->rsa_strong = state->rsa_strong;
    params->mldsa_alg = state->mldsa_alg;
    state->mldsa_gen = NULL;

    HANDLE hThread = CreateThread(NULL, 0, generate_key_thread,
                                  params, 0, &threadid);
    if (!hThread) {
        MessageBox(hwnd, "Out of thread resources",
                   "Key generation error",
                   MB_OK | MB_ICONERROR);
        sfree(params);
    } else {
        CloseHandle(hThread);          /* we don't need the thread handle */
        state->generation_thread_exists = true;
        state->gen_params = params;
    }
}

/*
 * Dialog-box function and context structure for the 'Certificate
 * info' button.
 */
struct certinfo_dialog_ctx {
    SeatDialogText *text;
};

static INT_PTR CertInfoProc(HWND hwnd, UINT msg, WPARAM wParam,
                            LPARAM lParam, void *vctx)
{
    struct certinfo_dialog_ctx *ctx = (struct certinfo_dialog_ctx *)vctx;

    switch (msg) {
      case WM_INITDIALOG: {
        int index = 100, y = 12;

        WPARAM font = SendMessage(hwnd, WM_GETFONT, 0, 0);

        const char *key = NULL;
        for (SeatDialogTextItem *item = ctx->text->items,
                 *end = item + ctx->text->nitems; item < end; item++) {
            switch (item->type) {
              case SDT_MORE_INFO_KEY:
                key = item->text;
                break;
              case SDT_MORE_INFO_VALUE_SHORT:
              case SDT_MORE_INFO_VALUE_BLOB: {
                RECT rk, rv;
                DWORD editstyle = WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                    ES_AUTOHSCROLL | ES_READONLY;
                if (item->type == SDT_MORE_INFO_VALUE_BLOB) {
                    rk.left = 12;
                    rk.right = 286;
                    rk.top = y;
                    rk.bottom = 8;
                    y += 10;

                    editstyle |= ES_MULTILINE;
                    rv.left = 12;
                    rv.right = 286;
                    rv.top = y;
                    rv.bottom = 64;
                    y += 68;
                } else {
                    rk.left = 12;
                    rk.right = 130;
                    rk.top = y+2;
                    rk.bottom = 8;

                    rv.left = 150;
                    rv.right = 298;
                    rv.top = y;
                    rv.bottom = 12;

                    y += 16;
                }

                MapDialogRect(hwnd, &rk);
                HWND ctl = CreateWindowEx(
                    0, "STATIC", key, WS_CHILD | WS_VISIBLE,
                    rk.left, rk.top, rk.right, rk.bottom,
                    hwnd, (HMENU)(ULONG_PTR)index++, hinst, NULL);
                SendMessage(ctl, WM_SETFONT, font, MAKELPARAM(true, 0));

                MapDialogRect(hwnd, &rv);
                ctl = CreateWindowEx(
                    WS_EX_CLIENTEDGE, "EDIT", item->text, editstyle,
                    rv.left, rv.top, rv.right, rv.bottom,
                    hwnd, (HMENU)(ULONG_PTR)index++, hinst, NULL);
                SendMessage(ctl, WM_SETFONT, font, MAKELPARAM(true, 0));
                break;
              }
              default:
                break;
            }
        }

        /*
         * Now resize the overall window, and move the Close button at
         * the bottom.
         */
        RECT r;
        r.left = 176;
        r.top = y + 10;
        r.right = r.bottom = 0;
        MapDialogRect(hwnd, &r);
        HWND ctl = GetDlgItem(hwnd, IDOK);
        SetWindowPos(ctl, NULL, r.left, r.top, 0, 0,
                     SWP_NOSIZE | SWP_NOREDRAW | SWP_NOZORDER);

        r.left = r.top = r.right = 0;
        r.bottom = 300;
        MapDialogRect(hwnd, &r);
        int oldheight = r.bottom;

        r.left = r.top = r.right = 0;
        r.bottom = y + 30;
        MapDialogRect(hwnd, &r);
        int newheight = r.bottom;

        GetWindowRect(hwnd, &r);

        SetWindowPos(hwnd, NULL, 0, 0, r.right - r.left,
                     r.bottom - r.top + newheight - oldheight,
                     SWP_NOMOVE | SWP_NOREDRAW | SWP_NOZORDER);

        ShowWindow(hwnd, SW_SHOWNORMAL);
        return 1;
      }
      case WM_COMMAND:
        switch (LOWORD(wParam)) {
          case IDOK:
            ShinyEndDialog(hwnd, 0);
            return 0;
        }
        return 0;
      case WM_CLOSE:
        ShinyEndDialog(hwnd, 0);
        return 0;
    }
    return 0;
}

/*
 * Dialog-box function for the main PuTTYgen dialog box.
 */
/*
 * KiTTY: the Windows Event Log records of kittygen (kitty_winevent.h,
 * 400-402, [KiTTY] kittygeneventlog): the key's SHA256 fingerprint, from
 * the public half (the private key stays protected). An SSH-1 key has no
 * SHA256 fingerprint: its MD5 hash (aa:bb:...), as the SSH-1 host-key
 * records carry it.
 */
static char *kg_wev_fp(struct MainDlgState *state)
{
    char *fp = NULL, *h;
    if (state->ssh2) {
        if (state->ssh2key.key)
            fp = ssh2_fingerprint(state->ssh2key.key, SSH_FPTYPE_SHA256);
    } else {
        /* "<bits> <hash>", the comment held back as the fingerprint box
         * does: rsa_ssh1_fingerprint appends it, and the hash would then
         * not be the last word */
        char *savecomment = state->key.comment;
        state->key.comment = NULL;
        fp = rsa_ssh1_fingerprint(&state->key);
        state->key.comment = savecomment;
    }
    h = dupstr(fp ? kitty_wev_fp_hash(fp) : "");
    sfree(fp);
    return h;
}

/*
 * KiTTY: FIDO security keys made on the device. The
 * device makes the key through webauthn.dll. Windows prompts for the touch
 * and the PIN. What comes back is no secret: the public key and the key
 * handle, saved as a PPK as every key (sk-keys.c's PPK form).
 */
/* Windows Hello protection for every key type. A security key's file holds
 * the key handle: without it the device cannot sign. */
static void kg_sk_hello_gate(HWND hwnd, struct MainDlgState *state)
{
    (void)state;
    kg_hello_gate(hwnd);
}

/* The security key types the "Security key type" drop-down offers, in its
 * order: entry, key type, bits (event 400), default comment (strftime). */
static const struct kg_sk_type {
    const char *label;
    const ssh_keyalg *alg;
    const char *bits;
    const char *comment;
} kg_sk_types[] = {
    { KT_KGEN_SK_ED25519, &ssh_sk_ed25519, "255", "ed25519-sk-key-%Y%m%d" },
    { KT_KGEN_SK_P256, &ssh_sk_ecdsa_nistp256, "256", "ecdsa-sk-key-%Y%m%d" },
    { KT_KGEN_SK_P384, &ssh_sk_ecdsa_nistp384, "384",
      "ecdsa384-sk-key-%Y%m%d" },
};

/* KiTTY: the item data of a list's selection (curve bits, the
 * kg_sk_types index, the ML-DSA set), -1: none */
static LRESULT kg_combo_data(HWND hwnd, int id)
{
    LRESULT sel = SendDlgItemMessage(hwnd, id, CB_GETCURSEL, 0, 0);
    if (sel < 0)
        return -1;
    return SendDlgItemMessage(hwnd, id, CB_GETITEMDATA, sel, 0);
}

/* KiTTY: KeyTypes - list entries below the minimum removed, the first
 * allowed type selected when the current one is not allowed */
static void kg_types_filter(HWND hwnd, struct MainDlgState *state)
{
    static const int lists[] = { IDC_ECCURVE, IDC_EDCURVE, IDC_SKTYPE,
                                 IDC_MLDSA };
    if (!kitty_keypolicy_any(&kg_pol))
        return;
    for (size_t l = 0; l < lenof(lists); l++) {
        LRESULT n = SendDlgItemMessage(hwnd, lists[l], CB_GETCOUNT, 0, 0);
        LRESULT sel = SendDlgItemMessage(hwnd, lists[l], CB_GETCURSEL, 0, 0);
        bool lost = false;
        for (LRESULT i = n - 1; i >= 0; i--) {
            LRESULT d = SendDlgItemMessage(hwnd, lists[l], CB_GETITEMDATA,
                                           i, 0);
            int fam;
            uint32_t bits;
            if (lists[l] == IDC_SKTYPE) {
                const struct kg_sk_type *t = &kg_sk_types[d];
                fam = t->alg == &ssh_sk_ed25519 ? KP_KT_SK_ED25519 :
                    KP_KT_SK_ECDSA;
                bits = (uint32_t)atoi(t->bits);
            } else if (lists[l] == IDC_MLDSA) {
                fam = d == 1 ? KP_KT_MLDSA87 : KP_KT_MLDSA44;
                bits = 0;
            } else {
                fam = lists[l] == IDC_ECCURVE ? KP_KT_ECDSA : KP_KT_EDDSA;
                bits = (uint32_t)d;
            }
            uint32_t min = kitty_keypolicy_type_min(&kg_pol, fam);
            if (min == 0xFFFFFFFFu || bits < min) {
                /* a list never goes empty: its type button is greyed */
                if (SendDlgItemMessage(hwnd, lists[l], CB_GETCOUNT, 0, 0)
                    <= 1)
                    break;
                SendDlgItemMessage(hwnd, lists[l], CB_DELETESTRING, i, 0);
                if (i == sel)
                    lost = true;
                else if (i < sel)
                    sel--;
            }
        }
        SendDlgItemMessage(hwnd, lists[l], CB_SETCURSEL,
                           lost || sel < 0 ? 0 : sel, 0);
    }
    bool cur_ok = false;
    for (size_t i = 0; i < lenof(kg_type_buttons); i++)
        if (IsDlgButtonChecked(hwnd, kg_type_buttons[i].id) &&
            kg_type_allowed(kg_type_buttons[i].family))
            cur_ok = true;
    for (size_t i = 0; i < lenof(kg_type_buttons) && !cur_ok; i++)
        if (kg_type_allowed(kg_type_buttons[i].family)) {
            ui_set_key_type(hwnd, state, kg_type_buttons[i].id);
            cur_ok = true;
        }
    ui_update_key_type_ctrls(hwnd);   /* the bit count raised */
}

/* KiTTY: KeyTypes and KeyRequireSecurityKeyPin for the key the
 * controls describe (NULL: allowed, else the refusal, free()). */
static char *kg_gen_policy_refused(HWND hwnd)
{
    int fam;
    uint32_t bits = 0;
    bool pin = false;
    BOOL ok;
    LRESULT i;
    if (IsDlgButtonChecked(hwnd, IDC_KEYSSH2SK)) {
        i = kg_combo_data(hwnd, IDC_SKTYPE);
        const struct kg_sk_type *t =
            &kg_sk_types[(i >= 0 && i < (LRESULT)lenof(kg_sk_types)) ? i : 0];
        fam = t->alg == &ssh_sk_ed25519 ? KP_KT_SK_ED25519 : KP_KT_SK_ECDSA;
        bits = (uint32_t)atoi(t->bits);
        pin = IsDlgButtonChecked(hwnd, IDC_SKUV) == BST_CHECKED;
    } else if (IsDlgButtonChecked(hwnd, IDC_KEYSSH2ECDSA)) {
        i = kg_combo_data(hwnd, IDC_ECCURVE);
        fam = KP_KT_ECDSA;
        if (i > 0)
            bits = (uint32_t)i;
    } else if (IsDlgButtonChecked(hwnd, IDC_KEYSSH2EDDSA)) {
        i = kg_combo_data(hwnd, IDC_EDCURVE);
        fam = KP_KT_EDDSA;
        if (i > 0)
            bits = (uint32_t)i;
    } else if (IsDlgButtonChecked(hwnd, IDC_KEYSSH2MLDSA)) {
        i = kg_combo_data(hwnd, IDC_MLDSA);
        fam = i == 1 ? KP_KT_MLDSA87 : KP_KT_MLDSA44;
    } else {
        fam = IsDlgButtonChecked(hwnd, IDC_KEYSSH1) ? KP_KT_RSA1 :
            IsDlgButtonChecked(hwnd, IDC_KEYSSH2DSA) ? KP_KT_DSA : KP_KT_RSA;
        bits = GetDlgItemInt(hwnd, IDC_BITS, &ok, false);
        if (!ok)
            bits = DEFAULT_KEY_BITS;
    }
    return kitty_keypolicy_check_gen(&kg_pol, fam, bits, pin);
}

static void kg_sk_generate(HWND hwnd, struct MainDlgState *state)
{
    LRESULT sel = kg_combo_data(hwnd, IDC_SKTYPE);
    const struct kg_sk_type *t =
        &kg_sk_types[(sel >= 0 && sel < (LRESULT)lenof(kg_sk_types)) ?
                     sel : 0];
    bool uv = IsDlgButtonChecked(hwnd, IDC_SKUV) == BST_CHECKED;
    const ssh_keyalg *alg = t->alg;
    ptrlen app = PTRLEN_LITERAL("ssh:");       /* as ssh-keygen */
    unsigned char flags = SSH_SK_USER_PRESENCE_REQD |
        (uv ? SSH_SK_USER_VERIFICATION_REQD : 0);
    strbuf *ad = strbuf_new(), *id = strbuf_new();
    ssh_key *key = NULL;
    const char *err;

    ui_set_state(hwnd, state, 1);
    SetDlgItemText(hwnd, IDC_GENERATING, KT_KGEN_SK_WAITING);
    ShowWindow(GetDlgItem(hwnd, IDC_PROGRESS), SW_HIDE);
    state->generation_thread_exists = true;    /* Generate stays idle */
    err = kitty_sk_make(hwnd, alg, uv, app, ad, id);
    state->generation_thread_exists = false;
    if (!err)
        key = sk_key_from_registration(alg, app, flags,
                                       ptrlen_from_strbuf(ad),
                                       ptrlen_from_strbuf(id), &err);
    strbuf_free(ad);
    strbuf_free(id);
    if (!key) {
        char *msg = dupprintf(KT_KGEN_SK_FAILED, err ? err : "");
        ui_set_state(hwnd, state, state->key_exists ? 2 : 0);
        MessageBox(hwnd, msg, KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR);
        sfree(msg);
        return;
    }

    ssh2_userkey *uk = snew(ssh2_userkey);
    uk->key = key;
    uk->comment = snewn(30, char);
    {
        struct tm tm = ltime();
        strftime(uk->comment, 30, t->comment, &tm);
    }
    update_ui_after_load(hwnd, state, "", SSH_KEYTYPE_SSH2, NULL, uk);
    sfree(state->loaded_path);
    state->loaded_path = NULL;
    sfree(state->save_path);
    state->save_path = NULL;
    state->save_by_comment = true;       /* the start name: the comment */
    kg_forget_hello_copy(state);
    state->kitty_pp_from_file = false;   /* a new key has no file yet */
    state->kitty_pp_edited = false;
    kg_sk_hello_gate(hwnd, state);
    kg_ppk_reset(hwnd);
    state->kg_dirty = true;

    /* event 400, the key generated */
    if (kitty_wev_enabled()) {
        char *fp = kg_wev_fp(state);
        const char *v[5];
        v[0] = "kittygen";
        v[1] = alg->ssh_id;
        v[2] = t->bits;
        v[3] = fp;
        v[4] = *state->commentptr;
        kitty_wev_report(KITTY_EVO_KEY_GENERATED, 0,
                         "tool keytype bits fp comment", v, 5);
        sfree(fp);
    }
    SendMessage(hwnd, WM_NEXTDLGCTL,
                (WPARAM)GetDlgItem(hwnd, IDC_PASSPHRASE1EDIT), TRUE);
}

static INT_PTR CALLBACK MainDlgProc(HWND hwnd, UINT msg,
                                    WPARAM wParam, LPARAM lParam)
{
    const int DEMO_SCREENSHOT_TIMER_ID = 1230;
    static const char entropy_msg[] =
        "Please generate some randomness by moving the mouse over the blank area.";
    struct MainDlgState *state;

    /* KiTTY: a load or save in its worker (kg_busy_run): no command, no
     * close, no drop until it ends */
    if (kg_busy && (msg == WM_COMMAND || msg == WM_CLOSE ||
                    msg == WM_DROPFILES || msg == WM_COPYDATA
#ifdef KITTY_TEST_BUILD_LABEL
                    || msg == WM_KG_QA_DROP
#endif
            )) {
        if (msg == WM_DROPFILES)
            DragFinish((HDROP)wParam);
        return 0;
    }

    switch (msg) {
      case WM_INITDIALOG:
        /* KiTTY: say it at STARTUP when in-memory key protection is off -
         * a user with a crypto problem deserves to know before generating a
         * key, not after. Wording follows the CAUSE: an old Windows simply
         * lacks the API; on a modern one a failing probe means interference.
         * Replaces the old after-generation MessageBox. */
        if (!kitty_protkey_available()) {
            extern int kitty_protkey_absent(void);
            char kpn_text[512];
            snprintf(kpn_text, sizeof(kpn_text),
                     KT_KGEN_PROTKEY_WARN_FMT,
                     kitty_protkey_absent() ?
                     KT_PROTKEY_ABSENT_REASON :
                     KT_PROTKEY_HOOKED_REASON);
            kitty_notice_show(KT_KGEN_NOTICE_UNPROTECTED,
                              kpn_text, RGB(190, 110, 0), 15, hwnd, 0);
        }
        if (has_help())
            SetWindowLongPtr(hwnd, GWL_EXSTYLE,
                             GetWindowLongPtr(hwnd, GWL_EXSTYLE) |
                             WS_EX_CONTEXTHELP);
        else {
            /*
             * If we add a Help button, this is where we destroy it
             * if the help file isn't present.
             */
        }
        SendMessage(hwnd, WM_SETICON, (WPARAM) ICON_BIG,
                    (LPARAM) LoadIcon(hinst, MAKEINTRESOURCE(200)));

        state = snew(struct MainDlgState);
        state->generation_thread_exists = false;
        state->gen_params = NULL;
        state->entropy = NULL;
        state->key_exists = false;
        state->ssh2key.key = NULL;     /* KiTTY: snew does not zero */
        state->protkey2 = NULL;        /* KiTTY: ditto */
        state->loaded_path = NULL;     /* KiTTY: ditto */
        state->save_path = NULL;       /* KiTTY: ditto */
        state->save_type = 0;
        state->save_by_comment = false;
        state->hello_saved_path = NULL; /* KiTTY: ditto */
        SetWindowLongPtr(hwnd, GWLP_USERDATA, (LONG_PTR) state);
        /* KiTTY: carry the same (portable)/(RESTRICTED)/test-label markers as
         * the config box and kageant - this window holds a freshly generated
         * private key, so "am I restricted?" matters here too. */
        {
            extern int kitty_storage_is_portable(void);
            char *t = kitty_title_compose(KT_CAP_KGEN_TITLE,
                                          kitty_storage_is_portable(),
                                          restricted_acl(), 1);
            SetWindowText(hwnd, t);
            sfree(t);
        }
        {
            HMENU menu, menu1;

            menu = CreateMenu();

            menu1 = CreateMenu();
            AppendMenu(menu1, MF_ENABLED, IDC_KGNEW, KT_KGEN_MENU_NEW);
            AppendMenu(menu1, MF_SEPARATOR, 0, 0);
            AppendMenu(menu1, MF_ENABLED, IDC_LOAD, "&Load private key");
            AppendMenu(menu1, MF_ENABLED, IDC_LOADCLIP,
                       KT_KGEN_MENU_LOAD_CLIP);
            kg_kbd_main = hwnd;
            if (!kg_kbd_hook)
                kg_kbd_hook = SetWindowsHookEx(WH_KEYBOARD, kg_kbd_proc,
                                               NULL, GetCurrentThreadId());
            AppendMenu(menu1, MF_ENABLED, IDC_SAVEPUB, "Save p&ublic key");
            AppendMenu(menu1, MF_ENABLED, IDC_SAVE, "&Save private key");
            AppendMenu(menu1, MF_SEPARATOR, 0, 0);
            AppendMenu(menu1, MF_ENABLED, IDC_QUIT, KT_MENU_EXIT);
            AppendMenu(menu, MF_POPUP | MF_ENABLED, (UINT_PTR) menu1, "&File");
            state->filemenu = menu1;

            menu1 = CreateMenu();
            AppendMenu(menu1, MF_ENABLED, IDC_GENERATE, "&Generate key pair");
            AppendMenu(menu1, MF_SEPARATOR, 0, 0);
            AppendMenu(menu1, MF_ENABLED, IDC_ADDCERT,
                       "Add &certificate to key");
            AppendMenu(menu1, MF_ENABLED, IDC_REMCERT,
                       "Remove certificate from key");
            AppendMenu(menu1, MF_ENABLED, IDC_HELLODOORS,
                       KT_KGEN_MENU_HELLO_DOORS);
            AppendMenu(menu1, MF_SEPARATOR, 0, 0);
            AppendMenu(menu1, MF_ENABLED, IDC_KEYSSH1, KT_KGEN_SSH1_MENU);
            AppendMenu(menu1, MF_ENABLED, IDC_KEYSSH2RSA, "SSH-2 &RSA key");
            AppendMenu(menu1, MF_ENABLED, IDC_KEYSSH2DSA, KT_KGEN_DSA_MENU);
            AppendMenu(menu1, MF_ENABLED, IDC_KEYSSH2ECDSA, "SSH-2 &ECDSA key");
            AppendMenu(menu1, MF_ENABLED, IDC_KEYSSH2EDDSA, "SSH-2 EdD&SA key");
            AppendMenu(menu1, MF_ENABLED, IDC_KEYSSH2MLDSA,
                       KT_KGEN_MLDSA_MENU);
            AppendMenu(menu1, MF_SEPARATOR, 0, 0);
            AppendMenu(menu1, MF_ENABLED, IDC_PRIMEGEN_PROB,
                       "Use probable primes (fast)");
            AppendMenu(menu1, MF_ENABLED, IDC_PRIMEGEN_MAURER_SIMPLE,
                       "Use proven primes (slower)");
            AppendMenu(menu1, MF_ENABLED, IDC_PRIMEGEN_MAURER_COMPLEX,
                       "Use proven primes with even distribution (slowest)");
            AppendMenu(menu1, MF_SEPARATOR, 0, 0);
            AppendMenu(menu1, MF_ENABLED, IDC_RSA_STRONG,
                       "Use \"strong\" primes as RSA key factors");
            AppendMenu(menu1, MF_SEPARATOR, 0, 0);
            AppendMenu(menu1, MF_ENABLED, IDC_FPTYPE_SHA256,
                       "Show fingerprint as SHA256");
            AppendMenu(menu1, MF_ENABLED, IDC_FPTYPE_MD5,
                       "Show fingerprint as MD5");
            AppendMenu(menu, MF_POPUP | MF_ENABLED, (UINT_PTR) menu1, "&Key");
            state->keymenu = menu1;

            menu1 = CreateMenu();
            AppendMenu(menu1, MF_ENABLED, IDC_IMPORT, "&Import key");
            AppendMenu(menu1, MF_SEPARATOR, 0, 0);
            AppendMenu(menu1, MF_ENABLED, IDC_EXPORT_OPENSSH_AUTO,
                       "Export &OpenSSH key");
            AppendMenu(menu1, MF_ENABLED, IDC_EXPORT_OPENSSH_NEW,
                       "Export OpenSSH key (force &new file format)");
            AppendMenu(menu1, MF_ENABLED, IDC_EXPORT_SSHCOM,
                       "Export &ssh.com key");
            AppendMenu(menu, MF_POPUP | MF_ENABLED, (UINT_PTR) menu1,
                       "Con&versions");
            state->cvtmenu = menu1;

            menu1 = CreateMenu();
            AppendMenu(menu1, MF_ENABLED, IDC_ABOUT, KT_MENU_ABOUT);
            if (has_help())
                AppendMenu(menu1, MF_ENABLED, IDC_GIVEHELP, KT_MENU_HELP);
            AppendMenu(menu, MF_POPUP | MF_ENABLED, (UINT_PTR) menu1, KT_MENU_HELP);

            SetMenu(hwnd, menu);
        }

        /*
         * Centre the window.
         */
        {                              /* centre the window */
            RECT rs, rd;
            HWND hw;

            hw = GetDesktopWindow();
            if (GetWindowRect(hw, &rs) && GetWindowRect(hwnd, &rd))
                MoveWindow(hwnd,
                           (rs.right + rs.left + rd.left - rd.right) / 2,
                           (rs.bottom + rs.top + rd.top - rd.bottom) / 2,
                           rd.right - rd.left, rd.bottom - rd.top, true);
        }

        {
            struct ctlpos cp, cp2;
            int ymax;

            /* Accelerators used: acglops1rbvde */

            ctlposinit(&cp, hwnd, 4, 4, 4);
            beginbox(&cp, "Key", IDC_BOX_KEY);
            cp2 = cp;
            statictext(&cp2, "No key.", 1, IDC_NOKEY);
            cp2 = cp;
            statictext(&cp2, "", 1, IDC_GENERATING);
            progressbar(&cp2, IDC_PROGRESS);
            cp2 = cp;
            bigeditctrl(&cp2, NULL, -1, IDC_CERTSTATIC, 3);
            {
                HWND child = GetDlgItem(hwnd, IDC_CERTSTATIC);
                LONG_PTR style = GetWindowLongPtr(child, GWL_STYLE);
                style &= ~WS_VSCROLL;
                SetWindowLongPtr(child, GWL_STYLE, style);
                SendMessage(child, EM_SETREADONLY, true, 0);
            }
            MakeDlgItemBorderless(hwnd, IDC_CERTSTATIC);
            cp2.xoff = cp2.width = cp2.width / 3;
            button(&cp2, "Certificate info...", IDC_CERTMOREINFO, false);
            /* KiTTY: the key box gives room to its Copy button */
            bigeditctrlbutton(&cp,
                        "&Public key for pasting into authorized_keys file:",
                        IDC_PKSTATIC, IDC_KEYDISPLAY, 5,
                        KT_KGEN_COPY_PUBKEY, IDC_COPYPUB, 16);
            SendDlgItemMessage(hwnd, IDC_KEYDISPLAY, EM_SETREADONLY, 1, 0);
            staticedit(&cp, "Key f&ingerprint:", IDC_FPSTATIC,
                       IDC_FINGERPRINT, 82);
            SendDlgItemMessage(hwnd, IDC_FINGERPRINT, EM_SETREADONLY, 1,
                               0);
            /* KiTTY: the comment ROW carries the "Add confirmation" button -
             * same single line as before, the edit just shrinks to make
             * room. kageant uses the key COMMENT as the confirm-on-use
             * switch, and a magic word nobody can see is not a feature: the
             * button appends it, and the tip below says what it means. */
            staticeditbutton(&cp, "Key &comment:", IDC_COMMENTSTATIC,
                             IDC_COMMENTEDIT, 82,
                             KT_KGEN_ADD_CONFIRMATION, IDC_ADDCONFIRM, 28);
            statictext(&cp, KT_KGEN_CONFIRMATION_TIP, 1,
                       IDC_COMMENTHINT);
            staticpassedit(&cp, "Key p&assphrase:", IDC_PASSPHRASE1STATIC,
                           IDC_PASSPHRASE1EDIT, 82);
            staticpassedit(&cp, "Confirm passphrase:",
                           IDC_PASSPHRASE2STATIC, IDC_PASSPHRASE2EDIT, 82);
            /* KiTTY: born-protected keys. The passphrase fields then hold
             * the RECOVERY passphrase; empty = Windows Hello and the
             * printed secret only, behind a warning at save time. */
            checkbox(&cp, KT_KGEN_HELLO_CHECKBOX,
                     IDC_HELLOPROTECT);
            checkbox(&cp, KT_KGEN_SIDEBOUND_CHECKBOX,
                     IDC_KGSIDEBOUND);
            kg_hello_gate(hwnd);
            endbox(&cp);
            /* KiTTY: two columns below the Key box (his sketch 17.12.2026):
             * the PPK Parameters group on the left over the full height of
             * Actions + Parameters on the right. Its frame is closed after
             * the right column, at the same bottom line. */
            struct ctlpos cpl = cp;
            int fullx = cp.xoff, fullw = cp.width;
            {
                int lw = (cp.width + 2) * 38 / 100;   /* 2: GAPBETWEEN */
                cpl.width = lw;
                cp.xoff = fullx + lw + 2;
                cp.width = fullw - lw - 2;
            }
            kg_ppk_group(&cpl);
            {
                static const char *const vers[] = { "2", "3" };
                static const char *const kdfs[] = {
                    "Argon2id", "Argon2i", "Argon2d" };
                SendDlgItemMessage(hwnd, IDC_GTIMEUNIT, CB_ADDSTRING, 0,
                                   (LPARAM)KT_KGEN_PPK_MS);
                SendDlgItemMessage(hwnd, IDC_GTIMEUNIT, CB_ADDSTRING, 0,
                                   (LPARAM)KT_KGEN_PPK_PASSES);
                for (size_t i = 0; i < lenof(vers); i++)
                    SendDlgItemMessage(hwnd, IDC_GPPKVER, CB_ADDSTRING, 0,
                                       (LPARAM)vers[i]);
                for (size_t i = 0; i < lenof(kdfs); i++)
                    SendDlgItemMessage(hwnd, IDC_GKDF, CB_ADDSTRING, 0,
                                       (LPARAM)kdfs[i]);
            }
            beginbox(&cp, "Actions", IDC_BOX_ACTIONS);
            staticbtn(&cp, "Generate a public/private key pair",
                      IDC_GENSTATIC, "&Generate", IDC_GENERATE);
            staticbtn(&cp, "Load an existing private key file",
                      IDC_LOADSTATIC, "&Load", IDC_LOAD);
            static2btn(&cp, "Save the generated key", IDC_SAVESTATIC,
                       "Save p&ublic key", IDC_SAVEPUB,
                       "&Save private key", IDC_SAVE);
            endbox(&cp);
            beginbox(&cp, "Parameters", IDC_BOX_PARAMS);
            /* KiTTY: three rows of 3 + 3 + 1 in the right column (about
             * 75 dialog units per button). Was: two rows of 4 + 3 over
             * the full width, SSH-1 before FIDO. */
            radioline(&cp, "Type of key to generate:", IDC_TYPESTATIC, 3,
                      "&RSA", IDC_KEYSSH2RSA,
                      KT_KGEN_DSA_RADIO, IDC_KEYSSH2DSA,
                      "&ECDSA", IDC_KEYSSH2ECDSA,
                      "EdD&SA", IDC_KEYSSH2EDDSA,
                      KT_KGEN_MLDSA_RADIO, IDC_KEYSSH2MLDSA,
                      KT_KGEN_SK_RADIO, IDC_KEYSSH2SK,
                      /* last: the only one alone on its row, so the
                       * full width - its text is the longest */
                      KT_KGEN_SSH1_RADIO, IDC_KEYSSH1,
                      NULL);
            cp2 = cp;
            staticedit(&cp2, "Number of &bits in a generated key:",
                       IDC_BITSSTATIC, IDC_BITS, 20);
            ymax = cp2.ypos;
            cp2 = cp;
            staticddl(&cp2, "Curve to use for ge&nerating this key:",
                      IDC_ECCURVESTATIC, IDC_ECCURVE, 30);
            SendDlgItemMessage(hwnd, IDC_ECCURVE, CB_RESETCONTENT, 0, 0);
            {
                int i, bits;
                const struct ec_curve *curve;
                const ssh_keyalg *alg;

                for (i = 0; i < n_ec_nist_curve_lengths; i++) {
                    bits = ec_nist_curve_lengths[i];
                    ec_nist_alg_and_curve_by_bits(bits, &curve, &alg);
                    LRESULT ix = SendDlgItemMessage(hwnd, IDC_ECCURVE,
                        CB_ADDSTRING, 0, (LPARAM)curve->textname);
                    SendDlgItemMessage(hwnd, IDC_ECCURVE, CB_SETITEMDATA,
                                       ix, bits);   /* KiTTY: KeyTypes */
                }
            }
            ymax = ymax > cp2.ypos ? ymax : cp2.ypos;
            cp2 = cp;
            staticddl(&cp2, "Curve to use for ge&nerating this key:",
                      IDC_EDCURVESTATIC, IDC_EDCURVE, 30);
            SendDlgItemMessage(hwnd, IDC_EDCURVE, CB_RESETCONTENT, 0, 0);
            {
                int i, bits;
                const struct ec_curve *curve;
                const ssh_keyalg *alg;

                for (i = 0; i < n_ec_ed_curve_lengths; i++) {
                    bits = ec_ed_curve_lengths[i];
                    ec_ed_alg_and_curve_by_bits(bits, &curve, &alg);
                    char *desc = dupprintf("%s (%d bits)",
                                           curve->textname, bits);
                    LRESULT ix = SendDlgItemMessage(hwnd, IDC_EDCURVE,
                        CB_ADDSTRING, 0, (LPARAM)desc);
                    SendDlgItemMessage(hwnd, IDC_EDCURVE, CB_SETITEMDATA,
                                       ix, bits);   /* KiTTY: KeyTypes */
                    sfree(desc);
                }
            }
            ymax = ymax > cp2.ypos ? ymax : cp2.ypos;
            /* KiTTY: ML-DSA - the parameter set, in the same row */
            cp2 = cp;
            staticddl(&cp2, KT_KGEN_MLDSA_PARAMS,
                      IDC_MLDSASTATIC, IDC_MLDSA, 30);
            SendDlgItemMessage(hwnd, IDC_MLDSA, CB_RESETCONTENT, 0, 0);
            SendDlgItemMessage(hwnd, IDC_MLDSA, CB_ADDSTRING, 0,
                               (LPARAM)KT_KGEN_MLDSA_44);
            SendDlgItemMessage(hwnd, IDC_MLDSA, CB_SETITEMDATA, 0, 0);
            SendDlgItemMessage(hwnd, IDC_MLDSA, CB_ADDSTRING, 0,
                               (LPARAM)KT_KGEN_MLDSA_87);
            SendDlgItemMessage(hwnd, IDC_MLDSA, CB_SETITEMDATA, 1, 1);
            ymax = ymax > cp2.ypos ? ymax : cp2.ypos;
            /* KiTTY: FIDO - the key type on the device and its PIN
             * requirement, one row in place of the bits/curve row */
            {
                struct ctlpos cp3;
                cp2 = cp;
                cp2.width = cp.width * 55 / 100;
                staticddl(&cp2, KT_KGEN_SK_TYPE, IDC_SKTYPESTATIC,
                          IDC_SKTYPE, 45);
                SendDlgItemMessage(hwnd, IDC_SKTYPE, CB_RESETCONTENT, 0, 0);
                for (size_t i = 0; i < lenof(kg_sk_types); i++) {
                    LRESULT ix = SendDlgItemMessage(hwnd, IDC_SKTYPE,
                        CB_ADDSTRING, 0, (LPARAM)kg_sk_types[i].label);
                    SendDlgItemMessage(hwnd, IDC_SKTYPE, CB_SETITEMDATA,
                                       ix, i);   /* KiTTY: KeyTypes */
                }
                SendDlgItemMessage(hwnd, IDC_SKTYPE, CB_SETCURSEL, 0, 0);
                cp3 = cp;
                cp3.xoff = cp.xoff + cp.width * 58 / 100;
                cp3.width = cp.width - cp.width * 58 / 100;
                /* centred on the combo: controls.c's COMBOHEIGHT 14 and
                 * CHECKBOXHEIGHT 9 (dialog units, private there) */
                cp3.ypos = cp.ypos + (14 - 9) / 2;
                checkbox(&cp3, KT_KGEN_SK_UV, IDC_SKUV);
                ymax = ymax > cp2.ypos ? ymax : cp2.ypos;
            }
            cp2 = cp;
            statictext(&cp2, "(nothing to configure for this key type)",
                       1, IDC_NOTHINGSTATIC);
            ymax = ymax > cp2.ypos ? ymax : cp2.ypos;
            /* KiTTY: both frames close on one bottom line, the lower
             * of the two columns */
            if (ymax < cpl.ypos)
                ymax = cpl.ypos;
            cp.ypos = ymax;
            cpl.ypos = ymax;
            endbox(&cp);
            endbox(&cpl);
            /* KiTTY: one bottom line in pixels too. Each frame's top and
             * height are converted from dialog units on their own, so the
             * two bottoms can round one pixel apart: the left frame takes
             * the bottom of the right one. */
            {
                HWND bl = GetDlgItem(hwnd, IDC_BOX_PPK);
                HWND br = GetDlgItem(hwnd, IDC_BOX_PARAMS);
                RECT rl, rr;
                if (bl && br && GetWindowRect(bl, &rl) &&
                    GetWindowRect(br, &rr) && rl.bottom != rr.bottom)
                    SetWindowPos(bl, NULL, 0, 0, rl.right - rl.left,
                                 rr.bottom - rl.top,
                                 SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
            }
            /* KiTTY: "Save public key" and "Save private key" as wide as
             * their captions need (kitty_theme_button_width: the text in
             * the button's font plus air). Each one gets a quarter of the
             * box, which at 200 % put the text on the border. The right
             * edge stays. The buttons grow to the left into the label
             * "Save the generated key", never below its text width. */
            {
                HWND ls = GetDlgItem(hwnd, IDC_SAVESTATIC);
                HWND bp = GetDlgItem(hwnd, IDC_SAVEPUB);
                HWND bs = GetDlgItem(hwnd, IDC_SAVE);
                RECT rl, rp, rs, tr = { 0, 0, 0, 0 };
                if (ls && bp && bs && GetWindowRect(ls, &rl) &&
                    GetWindowRect(bp, &rp) && GetWindowRect(bs, &rs)) {
                    int gap = rs.left - rp.right;
                    int ws = kitty_theme_button_width(bs, rs.right - rs.left);
                    int wp = kitty_theme_button_width(bp, rp.right - rp.left);
                    int sl = rs.right - ws, pl = sl - gap - wp;
                    char lt[64];
                    HDC dc = GetDC(ls);
                    if (dc) {
                        HFONT f = (HFONT)SendMessage(ls, WM_GETFONT, 0, 0);
                        HGDIOBJ old = f ? SelectObject(dc, f) : NULL;
                        GetWindowText(ls, lt, sizeof(lt));
                        DrawText(dc, lt, -1, &tr,
                                 DT_CALCRECT | DT_SINGLELINE);
                        if (old)
                            SelectObject(dc, old);
                        ReleaseDC(ls, dc);
                    }
                    if ((sl != rs.left || pl != rp.left) &&
                        pl - gap >= rl.left + tr.right) {
                        POINT ps = { sl, rs.top }, pp = { pl, rp.top };
                        ScreenToClient(hwnd, &ps);
                        ScreenToClient(hwnd, &pp);
                        SetWindowPos(bs, NULL, ps.x, ps.y, ws,
                                     rs.bottom - rs.top,
                                     SWP_NOZORDER | SWP_NOACTIVATE);
                        SetWindowPos(bp, NULL, pp.x, pp.y, wp,
                                     rp.bottom - rp.top,
                                     SWP_NOZORDER | SWP_NOACTIVATE);
                        if (rl.right > pl - gap)
                            SetWindowPos(ls, NULL, 0, 0,
                                         pl - gap - rl.left,
                                         rl.bottom - rl.top,
                                         SWP_NOMOVE | SWP_NOZORDER |
                                         SWP_NOACTIVATE);
                    }
                }
            }
            cp.xoff = fullx;
            cp.width = fullw;
            /* KiTTY: the shared row aligner (kitty_theme.c). A combo sizes
             * itself from the font, not from its dialog units: each label
             * (and the FIDO row's checkbox) is centred on its field's real
             * height. */
            {
                static const struct kitty_theme_row kg_rows[] = {
                    { IDC_FINGERPRINT,     { IDC_FPSTATIC, 0 } },
                    { IDC_COMMENTEDIT,     { IDC_COMMENTSTATIC, 0 } },
                    { IDC_PASSPHRASE1EDIT, { IDC_PASSPHRASE1STATIC, 0 } },
                    { IDC_PASSPHRASE2EDIT, { IDC_PASSPHRASE2STATIC, 0 } },
                    { IDC_BITS,            { IDC_BITSSTATIC, 0 } },
                    { IDC_ECCURVE,         { IDC_ECCURVESTATIC, 0 } },
                    { IDC_EDCURVE,         { IDC_EDCURVESTATIC, 0 } },
                    { IDC_SKTYPE,          { IDC_SKTYPESTATIC, IDC_SKUV, 0 } },
                    { IDC_MLDSA,           { IDC_MLDSASTATIC, 0 } },
                    { IDC_GPPKVER,         { IDC_GPPKVERSTATIC, 0 } },
                    { IDC_GKDF,            { IDC_GKDFSTATIC, 0 } },
                    { IDC_GMEM,            { IDC_GMEMSTATIC, 0 } },
                    { IDC_GTIME,           { IDC_GTIMESTATIC, 0 } },
                    { IDC_GPAR,            { IDC_GPARSTATIC, 0 } },
                };
                kitty_theme_align_rows(hwnd, kg_rows, lenof(kg_rows));
            }
        /* KiTTY: the window's height follows the layout, not the template.
         * The template's 309 units were measured for the old row heights;
         * every later change to a row (the Actions buttons)
         * left a blank band above the bottom edge. cp.ypos is the first
         * free unit below the last box; one bottom border of the same 4
         * units the layout started with closes the window. */
        {
            RECT want = { 0, 0, 0, cp.ypos + 4 };
            RECT wr, cr;
            MapDialogRect(hwnd, &want);
            GetWindowRect(hwnd, &wr);
            GetClientRect(hwnd, &cr);
            SetWindowPos(hwnd, NULL, 0, 0, wr.right - wr.left,
                         (wr.bottom - wr.top) - cr.bottom + want.bottom,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        kg_fit_to_screen(hwnd);
        kg_base_params = save_params;
        kg_base_time_ms = kg_time_ms;
        kg_base_time_passes = kg_time_passes;
        kg_ppk_show(hwnd);
        DragAcceptFiles(hwnd, TRUE);   /* a key file dropped on the window */
        }
        struct InitialParams *params = (struct InitialParams *)lParam;
        ui_set_key_type(hwnd, state, params->keybutton);
        ui_set_primepolicy(hwnd, state, params->primepolicybutton);
        ui_set_rsa_strong(hwnd, state, params->rsa_strong);
        ui_set_fptype(hwnd, state, fptype_to_idc(params->fptype));
        SetDlgItemInt(hwnd, IDC_BITS, params->keybits, false);
        SendDlgItemMessage(hwnd, IDC_ECCURVE, CB_SETCURSEL,
                           params->eccurve_index, 0);
        SendDlgItemMessage(hwnd, IDC_EDCURVE, CB_SETCURSEL,
                           params->edcurve_index, 0);
        SendDlgItemMessage(hwnd, IDC_MLDSA, CB_SETCURSEL,
                           params->mldsa_index, 0);
        kg_types_filter(hwnd, state);   /* KiTTY: KeyTypes */

        /*
         * Initially, hide the progress bar and the key display,
         * and show the no-key display. Also disable the Save
         * buttons, because with no key we obviously can't save
         * anything.
         */
        ui_set_state(hwnd, state, 0);

        /*
         * Load a key file if one was provided on the command line.
         */
        if (cmdline_keyfile) {
            load_key_file(hwnd, state, cmdline_keyfile, false);
        } else if (cmdline_demo_keystr.ptr) {
            BinarySource src[1];
            BinarySource_BARE_INIT_PL(src, cmdline_demo_keystr);
            const char *errmsg;
            ssh2_userkey *k = ppk_load_s(src, NULL, &errmsg);
            assert(!errmsg);

            update_ui_after_load(hwnd, state, "demo passphrase",
                                 SSH_KEYTYPE_SSH2, NULL, k);

            SetTimer(hwnd, DEMO_SCREENSHOT_TIMER_ID, TICKSPERSEC, NULL);
        }

        return 1;
      case WM_DROPFILES: {
        /* KiTTY: a key file dropped on the window - as Load private key */
        HDROP drop = (HDROP)wParam;
        UINT n = DragQueryFileA(drop, 0xFFFFFFFF, NULL, 0);
        char *path = NULL;
        if (n == 1) {
            UINT len = DragQueryFileA(drop, 0, NULL, 0);
            path = snewn(len + 1, char);
            DragQueryFileA(drop, 0, path, len + 1);
        }
        DragFinish(drop);
        kg_drop_files(hwnd, n, path);
        sfree(path);
        return 0;
      }
#ifdef KITTY_TEST_BUILD_LABEL
      case WM_COPYDATA: {
        /* KiTTY test door (test builds only): a drop from the QA harness.
         * A drop handle is memory of the dropping process, so no other
         * process can post WM_DROPFILES. The list (paths, each ended by
         * NUL) is copied, the work runs from a posted message: the sender
         * never waits on the message boxes. */
        const COPYDATASTRUCT *cd = (const COPYDATASTRUCT *)lParam;
        if (!cd || cd->dwData != KG_QA_DROP || !cd->lpData || !cd->cbData)
            break;
        sfree(kg_qa_drop);
        kg_qa_drop = snewn(cd->cbData + 2, char);
        memcpy(kg_qa_drop, cd->lpData, cd->cbData);
        kg_qa_drop[cd->cbData] = kg_qa_drop[cd->cbData + 1] = '\0';
        PostMessage(hwnd, WM_KG_QA_DROP, 0, 0);
        SetWindowLongPtr(hwnd, DWLP_MSGRESULT, TRUE);
        return TRUE;
      }
      case WM_KG_QA_DROP: {
        UINT n = 0;
        char *q = kg_qa_drop;
        kg_qa_drop = NULL;
        if (!q)
            return 0;
        for (const char *c = q; *c; c += strlen(c) + 1)
            n++;
        kg_drop_files(hwnd, n, n == 1 ? q : NULL);
        sfree(q);
        return 0;
      }
#endif
      case WM_TIMER:
        if ((UINT_PTR)wParam == DEMO_SCREENSHOT_TIMER_ID) {
            KillTimer(hwnd, DEMO_SCREENSHOT_TIMER_ID);
            char *err = save_screenshot(hwnd, demo_screenshot_filename);
            if (err) {
                MessageBox(hwnd, err, "Demo screenshot failure",
                           MB_OK | MB_ICONERROR);
                sfree(err);
            }
            EndDialog(hwnd, 0);
        }
        return 0;
      case WM_MOUSEMOVE:
        state = (struct MainDlgState *) GetWindowLongPtr(hwnd, GWLP_USERDATA);
        if (state->entropy && state->entropy_got < state->entropy_required) {
            ULONG msgtime = GetMessageTime();
            put_uint32(state->entropy, lParam);
            put_uint32(state->entropy, msgtime);
            if (msgtime - state->entropy_prev_msgtime > ENTROPY_RATE_LIMIT) {
                state->entropy_got += 2;
                state->entropy_prev_msgtime = msgtime;
            }
            SendDlgItemMessage(hwnd, IDC_PROGRESS, PBM_SETPOS,
                               state->entropy_got, 0);
            if (state->entropy_got >= state->entropy_required) {
                /*
                 * Seed the entropy pool
                 */
                random_reseed(ptrlen_from_strbuf(state->entropy));
                strbuf_free(state->entropy);
                state->entropy = NULL;

                start_generating_key(hwnd, state);
            }
        }
        break;
      case WM_COMMAND:
        switch (LOWORD(wParam)) {
          case IDC_KEYSSH1:
          case IDC_KEYSSH2RSA:
          case IDC_KEYSSH2DSA:
          case IDC_KEYSSH2ECDSA:
          case IDC_KEYSSH2EDDSA:
          case IDC_KEYSSH2MLDSA:
          case IDC_KEYSSH2SK: {
            state = (struct MainDlgState *)
                GetWindowLongPtr(hwnd, GWLP_USERDATA);
            ui_set_key_type(hwnd, state, LOWORD(wParam));
            break;
          }
          case IDC_PRIMEGEN_PROB:
          case IDC_PRIMEGEN_MAURER_SIMPLE:
          case IDC_PRIMEGEN_MAURER_COMPLEX: {
            state = (struct MainDlgState *)
                GetWindowLongPtr(hwnd, GWLP_USERDATA);
            ui_set_primepolicy(hwnd, state, LOWORD(wParam));
            break;
          }
          case IDC_FPTYPE_SHA256:
          case IDC_FPTYPE_MD5: {
            state = (struct MainDlgState *)
                GetWindowLongPtr(hwnd, GWLP_USERDATA);
            ui_set_fptype(hwnd, state, LOWORD(wParam));
            break;
          }
          case IDC_RSA_STRONG: {
            state = (struct MainDlgState *)
                GetWindowLongPtr(hwnd, GWLP_USERDATA);
            ui_set_rsa_strong(hwnd, state, !state->rsa_strong);
            break;
          }
          case IDC_GPPKVER: case IDC_GKDF: case IDC_GMEM: case IDC_GTIME:
          case IDC_GTIMEUNIT: case IDC_GPAR:
            kg_ppk_command(hwnd, LOWORD(wParam), HIWORD(wParam));
            break;
          case IDC_QUIT:
          case IDCANCEL:   /* KiTTY: Esc, as the Close button */
            PostMessage(hwnd, WM_CLOSE, 0, 0);
            break;
          case IDC_COPYPUB:
            if (HIWORD(wParam) == BN_CLICKED)
                kg_copy_pubkey(hwnd);
            break;
          case IDC_KEYDISPLAY:
            /* KiTTY: focus selects the whole key. Posted: a click sets
             * the focus first and then drops the caret where it landed. */
            if (HIWORD(wParam) == EN_SETFOCUS)
                PostMessage((HWND)lParam, EM_SETSEL, 0, -1);
            break;
          case IDC_ADDCONFIRM:
            /* KiTTY: append the confirm-on-use marker to the comment, unless
             * a marker is already there - kageant matches the comment by
             * SUBSTRING (kageant_comment_wants_confirm in kitty_pageant.c:
             * "confirmation", "need confirm", "needs confirm"; keep this
             * check in sync with it). Setting the edit text fires EN_CHANGE,
             * so the stored comment and the public-key line update through
             * the same path typing does. */
            if (HIWORD(wParam) == BN_CLICKED) {
                char buf[512];
                GetDlgItemText(hwnd, IDC_COMMENTEDIT, buf, sizeof(buf) - 16);
                if (!strstr(buf, "confirmation") &&
                    !strstr(buf, "need confirm") &&
                    !strstr(buf, "needs confirm")) {
                    strcat(buf, buf[0] ? " confirmation" : "confirmation");
                    SetDlgItemText(hwnd, IDC_COMMENTEDIT, buf);
                }
            }
            break;
          case IDC_COMMENTEDIT:
            if (HIWORD(wParam) == EN_CHANGE) {
                state = (struct MainDlgState *)
                    GetWindowLongPtr(hwnd, GWLP_USERDATA);
                if (state->key_exists) {
                    HWND editctl = GetDlgItem(hwnd, IDC_COMMENTEDIT);
                    state->kg_dirty = true;
                    int len = GetWindowTextLength(editctl);
                    if (*state->commentptr)
                        sfree(*state->commentptr);
                    *state->commentptr = snewn(len + 1, char);
                    GetWindowText(editctl, *state->commentptr, len + 1);
                    if (state->ssh2) {
                        setupbigedit2(hwnd, &state->ssh2key);
                    } else {
                        setupbigedit1(hwnd, &state->key);
                    }
                }
            }
            break;
          case IDC_ABOUT:
            /* KiTTY: non-modal About placed over this window. */
            kitty_show_about_modeless(hwnd);
            return 0;
          case IDC_GIVEHELP:
            if (HIWORD(wParam) == BN_CLICKED ||
                HIWORD(wParam) == BN_DOUBLECLICKED) {
                launch_help(hwnd, WINHELP_CTX_puttygen_general);
            }
            return 0;
          case IDC_GENERATE:
            if (HIWORD(wParam) != BN_CLICKED &&
                HIWORD(wParam) != BN_DOUBLECLICKED)
                break;
            state =
                (struct MainDlgState *) GetWindowLongPtr(hwnd, GWLP_USERDATA);
            /* KiTTY: KeyTypes, KeyRequireSecurityKeyPin: before the
             * unsaved-key question, the current key stays */
            if (!state->generation_thread_exists) {
                char *refused = kg_gen_policy_refused(hwnd);
                if (refused) {
                    kitty_keypolicy_report("kittygen", NULL, refused);
                    MessageBox(hwnd, refused, KT_CAP_KITTYGEN_ERROR,
                               MB_OK | MB_ICONERROR);
                    free(refused);
                    break;
                }
            }
            if (!state->generation_thread_exists &&
                !kg_confirm_discard(hwnd, state, KT_KGEN_BEFORE_GENERATE,
                                    KT_KGEN_ACTION_GENERATE))
                break;
            if (!state->generation_thread_exists &&
                IsDlgButtonChecked(hwnd, IDC_KEYSSH2SK)) {
                kg_sk_generate(hwnd, state);   /* KiTTY: on the device */
                break;
            }
            if (!state->generation_thread_exists) {
                unsigned raw_entropy_required;
                unsigned char *raw_entropy_buf;
                BOOL ok;

                /* KiTTY: the old key wiped while ssh2 and keytype still
                 * describe it (an SSH-1 key took the SSH-2 branch) */
                burn_key_state(state);

                state->key_bits = GetDlgItemInt(hwnd, IDC_BITS, &ok, false);
                if (!ok)
                    state->key_bits = DEFAULT_KEY_BITS;
                state->ssh2 = true;

                if (IsDlgButtonChecked(hwnd, IDC_KEYSSH1)) {
                    state->ssh2 = false;
                    state->keytype = RSA;
                } else if (IsDlgButtonChecked(hwnd, IDC_KEYSSH2RSA)) {
                    state->keytype = RSA;
                } else if (IsDlgButtonChecked(hwnd, IDC_KEYSSH2DSA)) {
                    state->keytype = DSA;
                } else if (IsDlgButtonChecked(hwnd, IDC_KEYSSH2ECDSA)) {
                    state->keytype = ECDSA;
                    /* KiTTY: the bits from the item data (KeyTypes
                     * removes entries) */
                    int cbits = (int)kg_combo_data(hwnd, IDC_ECCURVE);
                    assert(cbits > 0);
                    state->curve_bits = cbits;
                } else if (IsDlgButtonChecked(hwnd, IDC_KEYSSH2EDDSA)) {
                    state->keytype = EDDSA;
                    int cbits = (int)kg_combo_data(hwnd, IDC_EDCURVE);
                    assert(cbits > 0);
                    state->curve_bits = cbits;
                } else if (IsDlgButtonChecked(hwnd, IDC_KEYSSH2MLDSA)) {
                    state->keytype = MLDSA;
                    int psindex = (int)kg_combo_data(hwnd, IDC_MLDSA);
                    state->mldsa_alg = (psindex == 1 ? &ssh_mldsa87_p384 :
                                        &ssh_mldsa44_ed25519);
                } else {
                    /* Somehow, no button was checked */
                    break;
                }

                if ((state->keytype == RSA || state->keytype == DSA) &&
                    state->key_bits < 256) {
                    char *message = dupprintf(
                        "KiTTY++ Key Generator will not generate a key"
                        " smaller than 256 bits.\nKey length reset to"
                        " default %d. Continue?",
                        DEFAULT_KEY_BITS);
                    int ret = MessageBox(hwnd, message, KT_CAP_KITTYGEN_WARNING,
                                         MB_ICONWARNING | MB_OKCANCEL);
                    sfree(message);
                    if (ret != IDOK)
                        break;
                    state->key_bits = DEFAULT_KEY_BITS;
                    SetDlgItemInt(hwnd, IDC_BITS, DEFAULT_KEY_BITS, false);
                } else if ((state->keytype == RSA || state->keytype == DSA) &&
                           state->key_bits < MIN_RECOMMENDED_BITS) {
                    char *message = dupprintf(
                        "Keys shorter than %d bits are not recommended. "
                        "Really generate this key?", MIN_RECOMMENDED_BITS);
                    int ret = MessageBox(hwnd, message, KT_CAP_KITTYGEN_WARNING,
                                         MB_ICONWARNING | MB_OKCANCEL);
                    sfree(message);
                    if (ret != IDOK)
                        break;
                }

                if (state->keytype == RSA || state->keytype == DSA)
                    raw_entropy_required = (state->key_bits / 2) * 2;
                else if (state->keytype == ECDSA || state->keytype == EDDSA)
                    raw_entropy_required = (state->curve_bits / 2) * 2;
                else if (state->keytype == MLDSA)
                    /* the private key: the 256-bit ML-DSA seed plus the
                     * Ed25519 seed (256) or the P-384 integer (384) */
                    raw_entropy_required =
                        (state->mldsa_alg == &ssh_mldsa87_p384 ? 640 : 512);
                else
                    unreachable("we must have initialised keytype by now");

                /* Bound the entropy collection above by the amount of
                 * data we can actually fit into the PRNG. Any more
                 * than that and it's doing no more good. */
                if (raw_entropy_required > random_seed_bits())
                    raw_entropy_required = random_seed_bits();

                raw_entropy_buf = snewn(raw_entropy_required, unsigned char);
                if (win_read_random(raw_entropy_buf, raw_entropy_required)) {
                    /*
                     * If we can get entropy from CryptGenRandom, use
                     * it. But CryptGenRandom isn't a kernel-level
                     * CPRNG (according to Wikipedia), and papers have
                     * been published cryptanalysing it. So we'll
                     * still do manual entropy collection; we'll just
                     * do it _as well_ as this.
                     */
                    random_reseed(
                        make_ptrlen(raw_entropy_buf, raw_entropy_required));
                }

                /*
                 * Manual entropy input, by making the user wave the
                 * mouse over the window a lot.
                 *
                 * My brief statistical tests on mouse movements
                 * suggest that there are about 2.5 bits of randomness
                 * in the x position, 2.5 in the y position, and 1.7
                 * in the message time, making 5.7 bits of
                 * unpredictability per mouse movement. However, other
                 * people have told me it's far less than that, so I'm
                 * going to be stupidly cautious and knock that down
                 * to a nice round 2. With this method, we require two
                 * words per mouse movement, so with 2 bits per mouse
                 * movement we expect 2 bits every 2 words, i.e. the
                 * number of _words_ of mouse data we want to collect
                 * is just the same as the number of _bits_ of entropy
                 * we want.
                 */
                state->entropy_required = raw_entropy_required;

                ui_set_state(hwnd, state, 1);
                SetDlgItemText(hwnd, IDC_GENERATING, entropy_msg);
                state->key_exists = false;

                state->entropy_got = 0;
                state->entropy = strbuf_new_nm();
                state->entropy_prev_msgtime = GetMessageTime();

                SendDlgItemMessage(hwnd, IDC_PROGRESS, PBM_SETRANGE, 0,
                                   MAKELPARAM(0, state->entropy_required));
                SendDlgItemMessage(hwnd, IDC_PROGRESS, PBM_SETPOS, 0, 0);

                smemclr(raw_entropy_buf, raw_entropy_required);
                sfree(raw_entropy_buf);
            }
            break;
          case IDC_SAVE:
          case IDC_EXPORT_OPENSSH_AUTO:
          case IDC_EXPORT_OPENSSH_NEW:
          case IDC_EXPORT_SSHCOM:
            if (HIWORD(wParam) != BN_CLICKED)
                break;
            state =
                (struct MainDlgState *) GetWindowLongPtr(hwnd, GWLP_USERDATA);
            if (state->key_exists) {
                char *passphrase, *passphrase2;
                int type, realtype;

                if (state->ssh2)
                    realtype = SSH_KEYTYPE_SSH2;
                else
                    realtype = SSH_KEYTYPE_SSH1;

                if (LOWORD(wParam) == IDC_EXPORT_OPENSSH_AUTO)
                    type = SSH_KEYTYPE_OPENSSH_AUTO;
                else if (LOWORD(wParam) == IDC_EXPORT_OPENSSH_NEW)
                    type = SSH_KEYTYPE_OPENSSH_NEW;
                else if (LOWORD(wParam) == IDC_EXPORT_SSHCOM)
                    type = SSH_KEYTYPE_SSHCOM;
                else
                    type = realtype;

                if (type != realtype &&
                    import_target_type(type) != realtype) {
                    char msg[256];
                    sprintf(msg, "Cannot export an SSH-%d key in an SSH-%d"
                            " format", (state->ssh2 ? 2 : 1),
                            (state->ssh2 ? 1 : 2));
                    MessageBox(hwnd, msg,
                               KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR);
                    break;
                }

                passphrase = GetDlgItemText_alloc(hwnd, IDC_PASSPHRASE1EDIT);
                passphrase2 = GetDlgItemText_alloc(hwnd, IDC_PASSPHRASE2EDIT);
                if (strcmp(passphrase, passphrase2)) {
                    MessageBox(hwnd,
                               "The two passphrases given do not match.",
                               KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR);
                    burnstr(passphrase);
                    burnstr(passphrase2);
                    break;
                }
                burnstr(passphrase2);
                /* KiTTY: born-protected keys - the file's passphrase becomes
                 * a random printed secret; what was typed above is the
                 * recovery passphrase. PPK format only. */
                bool hello = IsDlgButtonChecked(hwnd, IDC_HELLOPROTECT) ==
                    BST_CHECKED;
                bool sidebound = hello &&
                    IsDlgButtonChecked(hwnd, IDC_KGSIDEBOUND) == BST_CHECKED;
                /* KiTTY: KeyHelloOnly: no printout */
                bool hello_only = hello &&
                    kitty_keypolicy_on(&kg_pol, KP_KEY_HELLO_ONLY);
                if (hello && (type != realtype || !state->ssh2)) {
                    MessageBox(hwnd, KT_KGEN_HELLO_NEEDS_PPK,
                               KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR);
                    burnstr(passphrase);
                    break;
                }
                /* KiTTY: the key file policies, before any question */
                {
                    kitty_kp_params kpp;
                    kitty_kp_save kps;
                    char *refused;
                    memset(&kps, 0, sizeof(kps));
                    kps.format = !state->ssh2 ?
                        (type == realtype ? KP_FMT_SSH1 : KP_FMT_OPENSSH) :
                        type == SSH_KEYTYPE_SSHCOM ? KP_FMT_SSHCOM :
                        type != realtype ? KP_FMT_OPENSSH : KP_FMT_PPK;
                    kps.encrypted = *passphrase || hello;
                    kps.hello = hello;
                    kps.recovery_pass = hello && *passphrase;
                    kps.recovery_code = sidebound;
                    kps.printout = hello && !hello_only;
                    kitty_kp_from_ppk(&kpp, &save_params);
                    kps.params = &kpp;
                    refused = kitty_keypolicy_check(&kg_pol, &kps);
                    if (refused) {
                        kitty_keypolicy_report("kittygen", NULL, refused);
                        MessageBox(hwnd, refused, KT_CAP_KITTYGEN_ERROR,
                                   MB_OK | MB_ICONERROR);
                        free(refused);
                        burnstr(passphrase);
                        break;
                    }
                    if (kps.recovery_pass) {
                        uint32_t rm, rp, rpar, rms;
                        kitty_hello_recovery_cost_default(&rm, &rp, &rpar);
                        kitty_keypolicy_recovery_cost(&kg_pol, &rm, &rp,
                                                      &rpar, &rms);
                        if (!kitty_hello_recovery_cost_set(rm, rp, rpar,
                                                           rms)) {
                            MessageBox(hwnd, KT_KGEN_HELLO_FAILED_NOT_SAVED,
                                       KT_CAP_KITTYGEN_ERROR,
                                       MB_OK | MB_ICONERROR);
                            burnstr(passphrase);
                            break;
                        }
                    }
                }
                /* KiTTY: a security key's file holds the key handle: the
                 * warning applies (KeyHelloOnly: no question, the policy
                 * decides) */
                if (!*passphrase && !hello_only) {
                    int ret;
                    ret = MessageBox(hwnd,
                                     hello ?
                                     KT_HELLO_ONLY_WARN_Q :
                                     "Are you sure you want to save this key\n"
                                     "without a passphrase to protect it?",
                                     KT_CAP_KITTYGEN_WARNING,
                                     MB_YESNO | MB_ICONWARNING |
                                     (hello ? MB_DEFBUTTON2 : 0));
                    if (ret != IDYES) {
                        burnstr(passphrase);
                        break;
                    }
                }
                /* KiTTY: fields below the loaded file's protection */
                if (type == realtype && state->ssh2 && (*passphrase || hello)) {
                    char *wl = kg_ppk_weaker_lines();
                    if (wl) {
                        int wr = MessageBox(hwnd, wl, KT_CAP_KITTYGEN_WARNING,
                                            MB_YESNO | MB_ICONWARNING |
                                            MB_DEFBUTTON2);
                        sfree(wl);
                        if (wr != IDYES) {
                            burnstr(passphrase);
                            break;
                        }
                    }
                }
                Filename *init = kg_save_initial(
                    state, type != realtype ? KG_INIT_EXPORT : KG_INIT_SAVE);
                Filename *fn = request_file(
                    hwnd, "Save private key as:", init, true, NULL, false,
                    (type==realtype ? FILTER_KEY_FILES : FILTER_ALL_FILES));
                if (init)
                    filename_free(init);
                if (fn) {
                    int ret;
                    char *err = NULL;
                    /* the key could not be decrypted: nothing was written,
                     * so no sidecar may be written or removed either */
                    bool not_written = false;
                    /* KiTTY: not saved for the 32-bit Argon2 memory limit */
                    bool mem_declined = false;
                    /* KiTTY: why the save failed, for event 401 */
                    const char *kwev_why = NULL;
                    char *hello_printed = NULL, *hello_container = NULL;
                    char *hello_handout = NULL;
                    FILE *fp = f_open(fn, "r", false);
                    if (fp) {
                        char *buffer;
                        fclose(fp);
                        buffer = dupprintf("Overwrite existing file\n%s?",
                                           filename_to_str(fn));
                        ret = MessageBox(hwnd, buffer, KT_CAP_KITTYGEN_WARNING,
                                         MB_YESNO | MB_ICONWARNING);
                        sfree(buffer);
                        if (ret != IDYES) {
                            burnstr(passphrase);
                            filename_free(fn);
                            break;
                        }
                    }

                    /* KiTTY: the Hello wrap comes FIRST - a refused or
                     * cancelled prompt must leave no file behind. */
                    if (hello) {
                        unsigned char secret[KITTY_HELLO_SECRET_LEN];
                        int hret;
                        if (!kitty_hello_new_secret(secret)) {
                            MessageBox(hwnd, KT_KGEN_RANDOM_FAILED, KT_CAP_KITTYGEN_ERROR,
                                       MB_OK | MB_ICONERROR);
                            burnstr(passphrase);
                            filename_free(fn);
                            break;
                        }
                        hello_printed = kitty_hello_secret_text(secret);
                        hret = kitty_hello_wrap_auto(
                            hwnd, secret, *passphrase ? passphrase : NULL,
                            &hello_container, NULL);
                        if (hret == KITTY_HELLO_VERIFIED && hello_container &&
                            sidebound) {
                            /* The printout becomes a CODE with its own R
                             * door; the file's passphrase is then written
                             * nowhere. */
                            unsigned char code[KITTY_HELLO_SECRET_LEN];
                            char *codetext = NULL, *withcode = NULL;
                            if (kitty_hello_new_secret(code)) {
                                codetext = kitty_hello_code_text(code);
                                smemclr(code, sizeof(code));
                                withcode = codetext ?
                                    kitty_hello_container_append_recovery(
                                        hello_container, codetext, secret) :
                                    NULL;
                            }
                            if (withcode) {
                                burnstr(hello_container);
                                hello_container = withcode;
                                hello_handout = codetext;
                            } else {
                                burnstr(codetext);
                                hret = KITTY_HELLO_ERROR;
                            }
                        }
                        smemclr(secret, sizeof(secret));
                        if (hret != KITTY_HELLO_VERIFIED || !hello_container) {
                            MessageBox(hwnd,
                                       hret == KITTY_HELLO_DENIED ?
                                       KT_KGEN_HELLO_CANCELLED_NOT_SAVED :
                                       KT_KGEN_HELLO_FAILED_NOT_SAVED,
                                       KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR);
                            burnstr(hello_printed);
                            burnstr(hello_container);
                            burnstr(passphrase);
                            filename_free(fn);
                            break;
                        }
                    }

                    if (state->ssh2) {
                        /* KiTTY: materialise the real private key for the
                         * write; ssh2key.key is normally only the public
                         * stand-in. On failure ABORT - saving the stand-in
                         * would write a silently corrupted key file.
                         * Upstream's PPK parameter validation (0.85) sits
                         * INSIDE that, so a rejected parameter set still puts
                         * the stand-in back and releases the live key. */
                        ssh_key *livekey = materialise_ssh2_key(state);
                        if (!livekey) {
                            MessageBox(hwnd, KT_KGEN_DECRYPT_FAILED,
                                       KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR);
                            ret = 1;   /* error already reported */
                            not_written = true;
                        } else {
                            ssh_key *standin = state->ssh2key.key;
                            state->ssh2key.key = livekey;
                            if (type != realtype) {
                                struct kg_save_job sj = {
                                    true, type, fn, &state->ssh2key,
                                    *passphrase ? passphrase : NULL, NULL,
                                    NULL, NULL, false, 0,
                                };
                                kg_busy_run(hwnd, KT_KGEN_BUSY_SAVE,
                                            kg_save_job_fn, &sj);
                                ret = sj.ret;
                                /* the reason in the message box: the
                                 * worker's, not this thread's */
                                if (!ret)
                                    SetLastError(sj.werr);
                            } else {
                                const char *filepass = hello ? hello_printed :
                                    (*passphrase ? passphrase : NULL);
                                err = ppk_params_bad(&save_params,
                                                     filepass != NULL,
                                                     filepass ?
                                                         strlen(filepass) : 0);
                                if (err) {
                                    char *newerr = dupcat(
                                        KT_KGEN_PPK_PARAMS_INVALID, err);
                                    sfree(err);
                                    err = newerr;
                                    ret = -1;
                                } else if (!kitty_kgen_argon2_mem_ok(
                                               hwnd, &save_params,
                                               filepass != NULL)) {
                                    ret = 1;   /* reported or declined */
                                    not_written = true;
                                    mem_declined = true;
                                } else {
                                    struct kg_save_job sj = {
                                        false, type, fn, &state->ssh2key,
                                        NULL, filepass, &save_params, NULL,
                                        false, 0,
                                    };
                                    kg_busy_run(hwnd, KT_KGEN_BUSY_SAVE,
                                                kg_save_job_fn, &sj);
                                    ret = sj.ret;
                                    if (!ret)
                                        SetLastError(sj.werr);
                                    if (!ret && sj.why)
                                        err = dupstr(sj.why);
                                }
                            }
                            state->ssh2key.key = standin;
                            finished_with_ssh2_key(state, livekey);
                        }
                    } else {
                        if (type != realtype)
                            ret = export_ssh1(fn, type, &state->key,
                                              *passphrase ? passphrase : NULL);
                        else
                            ret = rsa1_save_f(fn, &state->key,
                                              *passphrase ? passphrase : NULL);
                    }
                    if (not_written) {
                        /* reported above; the file on disk and its sidecar
                         * are left as they were */
                        kwev_why = mem_declined ?
                            "Argon2 memory above the 32-bit limit" :
                            "key not decrypted";
                    } else if (ret <= 0) {
                        /* upstream's reason when there is one, else
                         * Windows'; always the file (it showed "Unable to save
                         * key file", with neither) */
                        DWORD werr = GetLastError();
                        char *m = dupprintf(KT_KGEN_NOT_SAVED_FMT,
                                            filename_to_str(fn),
                                            err ? err : kitty_win_reason(werr));
                        kwev_why = err ? err : kitty_win_reason(werr);
                        MessageBox(hwnd, m, KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR);
                        sfree(m);
                    } else if (hello) {
                        /* KiTTY: the sidecar is the protected file's doors -
                         * no sidecar, no protected file. Whether that file
                         * really went is checked, not claimed. */
                        if (!kageant_hello_write_sidecar(filename_to_str(fn),
                                                         hello_container)) {
                            DWORD werr = GetLastError();
                            char *why = dupstr(kitty_win_reason(werr));
                            char *m;
                            if (DeleteFileA(filename_to_str(fn)) ||
                                GetLastError() == ERROR_FILE_NOT_FOUND)
                                m = dupprintf(KT_KGEN_SIDECAR_WRITE_FAILED_FMT,
                                              filename_to_str(fn), why);
                            else
                                m = dupprintf(KT_KGEN_SIDECAR_KEY_LEFT_FMT,
                                              filename_to_str(fn), why,
                                              kitty_win_reason(GetLastError()));
                            MessageBox(hwnd, m, KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR);
                            sfree(m); sfree(why);
                            kwev_why = "sidecar not written";
                        } else {
                            sfree(state->hello_saved_path);
                            state->hello_saved_path =
                                dupstr(filename_to_str(fn));
                            if (!hello_only)   /* KeyHelloOnly */
                                kitty_hello_ui_show_printout(
                                    hwnd, KG_APPNAME,
                                    hello_handout ? hello_handout :
                                        hello_printed,
                                    hello_handout != NULL);
                        }
                    } else if (type == realtype &&
                               kageant_hello_has_sidecar(
                                   filename_to_str(fn))) {
                        /* An UNPROTECTED save over a protected file: the old
                         * sidecar would lie about the new file. */
                        char *sc = kageant_hello_sidecar_path(
                            filename_to_str(fn));
                        if (!DeleteFileA(sc) && GetLastError() != ERROR_FILE_NOT_FOUND) {
                            char *m = dupprintf(KT_KGEN_SIDECAR_STALE_FMT, sc,
                                                kitty_win_reason(GetLastError()));
                            MessageBox(hwnd, m, KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONWARNING);
                            sfree(m);
                        }
                        sfree(sc);
                    }
                    /* KiTTY: event 401, the private key saved or not */
                    if (kitty_wev_enabled()) {
                        char *kfp = kg_wev_fp(state);
                        const char *v[8];
                        v[0] = "kittygen";
                        v[1] = kfp;
                        v[2] = state->ssh2 ? state->ssh2key.comment :
                                             state->key.comment;
                        v[3] = filename_to_str(fn);
                        v[4] = !state->ssh2 ? "ssh1" :
                            type == SSH_KEYTYPE_SSHCOM ? "ssh.com" :
                            type != realtype ? "openssh" :
                            save_params.fmt_version == 2 ? "ppk2" : "ppk3";
                        v[5] = hello ? "hello" :
                            *passphrase ? "passphrase" : "none";
                        v[6] = kwev_why ? "failed" : "saved";
                        v[7] = kwev_why;
                        kitty_wev_report(KITTY_EVO_PRIVATE_SAVED,
                                         kwev_why != NULL,
                                         "tool fp comment path format "
                                         "protection result reason", v, 8);
                        /* KiTTY: event 403, as kittygen-cli -P writes it -
                         * a loaded key saved with another protection */
                        if (!kwev_why && state->kitty_pp_from_file &&
                            state->kitty_pp_edited) {
                            const char *w[4];
                            w[0] = "kittygen";
                            w[1] = kfp;
                            w[2] = filename_to_str(fn);
                            w[3] = v[5];
                            kitty_wev_report(KITTY_EVO_PASSPHRASE_CHANGED, 0,
                                             "tool fp path protection", w, 4);
                        }
                        sfree(kfp);
                    }
                    /* KiTTY: event 403 - the key now has a file with this
                     * protection; a later save reports only a new edit */
                    if (!kwev_why) {
                        state->kitty_pp_from_file = true;
                        state->kitty_pp_edited = false;
                        state->kg_dirty = false;
                        /* the window holds this file's key: the line
                         * below the fields shows the file written */
                        if (type == realtype && state->ssh2)
                            kg_ppk_loaded(hwnd, SSH_KEYTYPE_SSH2,
                                          filename_to_str(fn), false);
                        if (type == realtype) {
                            sfree(state->save_path);
                            state->save_path = dupstr(filename_to_str(fn));
                            state->save_type = realtype;
                            state->save_by_comment = false;
                        }
                    }
                    /* A disarmed save does NOT disarm the OTHER copies of
                     * this key: the file it was loaded from, and a
                     * protected copy written earlier in this session, both
                     * keep their sidecars - and the agent keeps asking
                     * Windows Hello for them. Surprising enough to say out
                     * loud. */
                    if (ret > 0 && !hello && !not_written) {
                        const char *others[2];
                        int no = 0, oi;
                        if (state->loaded_path &&
                            stricmp(state->loaded_path,
                                    filename_to_str(fn)) &&
                            kageant_hello_has_sidecar(state->loaded_path))
                            others[no++] = state->loaded_path;
                        if (state->hello_saved_path &&
                            stricmp(state->hello_saved_path,
                                    filename_to_str(fn)) &&
                            (!state->loaded_path ||
                             stricmp(state->hello_saved_path,
                                     state->loaded_path)) &&
                            kageant_hello_has_sidecar(
                                state->hello_saved_path))
                            others[no++] = state->hello_saved_path;
                        for (oi = 0; oi < no; oi++) {
                            char *msg = dupprintf(
                                KT_KGEN_STILL_PROTECTED_FMT, others[oi]);
                            MessageBox(hwnd, msg, KT_CAP_KGEN_NOTICE,
                                       MB_OK | MB_ICONINFORMATION);
                            sfree(msg);
                        }
                    }
                    /* KiTTY: a Close click during the save: kittygen
                     * closed now, every message box of the save done.
                     * Failed: dropped */
                    if (kg_close_wanted && !kwev_why)
                        PostMessage(hwnd, WM_CLOSE, 0, 0);
                    kg_close_wanted = false;
                    sfree(err);
                    burnstr(hello_printed);
                    burnstr(hello_container);
                    burnstr(hello_handout);
                    filename_free(fn);
                }
                burnstr(passphrase);
            }
            break;
          case IDC_SAVEPUB:
            if (HIWORD(wParam) != BN_CLICKED)
                break;
            state =
                (struct MainDlgState *) GetWindowLongPtr(hwnd, GWLP_USERDATA);
            if (state->key_exists) {
                Filename *init = kg_save_initial(state, KG_INIT_PUB);
                /* KiTTY: SSH-2: list "Save as type" with the format,
                 * OpenSSH (one line) first. Was: RFC 4716 only. */
                Filename *fn = request_file(
                    hwnd, "Save public key as:", init, true, NULL, false,
                    state->ssh2 ? FILTER_PUBKEY_FORMATS : FILTER_ALL_FILES);
                int pubfmt = request_file_filter_index() == 2 ?
                    SSH_KEYTYPE_SSH2_PUBLIC_RFC4716 :
                    SSH_KEYTYPE_SSH2_PUBLIC_OPENSSH;
                if (init)
                    filename_free(init);
                if (fn) {
                    int ret;
                    /* KiTTY: why the save failed, for event 402 */
                    const char *kwev_why = NULL;
                    FILE *fp = f_open(fn, "r", false);
                    if (fp) {
                        char *buffer;
                        fclose(fp);
                        buffer = dupprintf("Overwrite existing file\n%s?",
                                           filename_to_str(fn));
                        ret = MessageBox(hwnd, buffer, KT_CAP_KITTYGEN_WARNING,
                                         MB_YESNO | MB_ICONWARNING);
                        sfree(buffer);
                        if (ret != IDYES) {
                            filename_free(fn);
                            break;
                        }
                    }
                    /* KiTTY: safe write, the old file kept on failure */
                    FileReplace *fr;
                    fp = f_open_replace(fn, "w", false, &fr);
                    if (!fp) {
                        kwev_why = kitty_win_reason(GetLastError());
                        MessageBox(hwnd, "Unable to open key file",
                                   KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR);
                    } else {
                        if (state->ssh2) {
                            strbuf *blob = strbuf_new();
                            ssh_key_public_blob(
                                state->ssh2key.key, BinarySink_UPCAST(blob));
                            ssh2_write_pubkey(fp, state->ssh2key.comment,
                                              blob->u, blob->len, pubfmt);
                            strbuf_free(blob);
                        } else {
                            ssh1_write_pubkey(fp, &state->key);
                        }
                        if (!f_replace_close(fr, fp, true)) {
                            kwev_why = kitty_win_reason(GetLastError());
                            MessageBox(hwnd, "Unable to save key file",
                                       KT_CAP_KITTYGEN_ERROR, MB_OK | MB_ICONERROR);
                        }
                    }
                    /* KiTTY: event 402, the public key saved or not */
                    if (kitty_wev_enabled()) {
                        char *kfp = kg_wev_fp(state);
                        const char *v[6];
                        v[0] = "kittygen";
                        v[1] = kfp;
                        v[2] = filename_to_str(fn);
                        v[3] = state->ssh2 ? "rfc4716" : "ssh1";
                        v[4] = kwev_why ? "failed" : "saved";
                        v[5] = kwev_why;
                        kitty_wev_report(KITTY_EVO_PUBLIC_SAVED,
                                         kwev_why != NULL,
                                         "tool fp path format result reason",
                                         v, 6);
                        sfree(kfp);
                    }
                    filename_free(fn);
                }
            }
            break;
          case IDC_KGNEW:
            /* Clear the mask: forget the key, the remembered paths, and
             * every field - a fresh start without a restart. */
            state =
                (struct MainDlgState *) GetWindowLongPtr(hwnd, GWLP_USERDATA);
            if (state->generation_thread_exists)
                break;                 /* not while generating */
            if (!kg_confirm_discard(hwnd, state, KT_KGEN_BEFORE_NEW,
                                    KT_KGEN_ACTION_NEW))
                break;
            burn_key_state(state);
            sfree(state->loaded_path);
            state->loaded_path = NULL;
            sfree(state->save_path);
            state->save_path = NULL;
            state->save_by_comment = false;
            sfree(state->hello_saved_path);
            state->hello_saved_path = NULL;
            SetDlgItemText(hwnd, IDC_COMMENTEDIT, "");
            SetDlgItemText(hwnd, IDC_PASSPHRASE1EDIT, "");
            SetDlgItemText(hwnd, IDC_PASSPHRASE2EDIT, "");
            SetDlgItemText(hwnd, IDC_KEYDISPLAY, "");
            SetDlgItemText(hwnd, IDC_FINGERPRINT, "");
            CheckDlgButton(hwnd, IDC_ADDCONFIRM, BST_UNCHECKED);
            CheckDlgButton(hwnd, IDC_HELLOPROTECT, BST_UNCHECKED);
            CheckDlgButton(hwnd, IDC_KGSIDEBOUND, BST_UNCHECKED);
            kg_sk_hello_gate(hwnd, state);   /* syncs */
            ui_set_state(hwnd, state, 0);
            kg_ppk_reset(hwnd);
            state->kg_dirty = false;
            break;
          case IDC_HELLOPROTECT:
            if (HIWORD(wParam) == BN_CLICKED) {
                kg_hello_sync(hwnd);
                /* KiTTY: event 403 - the protection edited */
                state = (struct MainDlgState *)
                    GetWindowLongPtr(hwnd, GWLP_USERDATA);
                if (state) {
                    state->kitty_pp_edited = true;
                    if (state->key_exists)
                        state->kg_dirty = true;
                }
            }
            break;
          case IDC_PASSPHRASE1EDIT:
          case IDC_PASSPHRASE2EDIT:
            /* KiTTY: event 403 - the passphrase edited */
            if (HIWORD(wParam) == EN_CHANGE) {
                state = (struct MainDlgState *)
                    GetWindowLongPtr(hwnd, GWLP_USERDATA);
                if (state) {
                    state->kitty_pp_edited = true;
                    if (state->key_exists)
                        state->kg_dirty = true;
                }
                kg_ppk_enable(hwnd);   /* Argon2 fields: passphrase only */
            }
            break;
          case IDC_HELLODOORS: {
            state =
                (struct MainDlgState *) GetWindowLongPtr(hwnd, GWLP_USERDATA);
            if (!state->loaded_path ||
                !kageant_hello_has_sidecar(state->loaded_path)) {
                MessageBox(hwnd, KT_KGEN_LOAD_HELLO_FIRST,
                           KT_CAP_KITTYGEN, MB_OK | MB_ICONINFORMATION);
                break;
            }
            {
                struct hello_doors_ctx c;
                memset(&c, 0, sizeof(c));
                c.path = state->loaded_path;
                DialogBoxParam(hinst, MAKEINTRESOURCE(IDD_KGHELLODOORS),
                               hwnd, HelloDoorsProc, (LPARAM)&c);
            }
            break;
          }
          case IDC_LOAD:
          case IDC_IMPORT:
            if (HIWORD(wParam) != BN_CLICKED)
                break;
            state =
                (struct MainDlgState *) GetWindowLongPtr(hwnd, GWLP_USERDATA);
            if (!state->generation_thread_exists) {
                Filename *fn = request_file(
                    hwnd, "Load private key:", NULL, false, NULL, false,
                    (LOWORD(wParam) == IDC_LOAD ?
                     FILTER_KEY_FILES : FILTER_ALL_FILES));
                if (fn) {
                    if (kg_confirm_load(hwnd, state, filename_to_str(fn)))
                        load_key_file(hwnd, state, fn,
                                      LOWORD(wParam) != IDC_LOAD);
                    filename_free(fn);
                }
            }
            break;
          case IDC_LOADCLIP:
            if (HIWORD(wParam) == BN_CLICKED)
                kg_load_clipboard(
                    hwnd, (struct MainDlgState *)
                    GetWindowLongPtr(hwnd, GWLP_USERDATA));
            break;
          case IDC_ADDCERT:
            if (HIWORD(wParam) != BN_CLICKED)
                break;
            state =
                (struct MainDlgState *) GetWindowLongPtr(hwnd, GWLP_USERDATA);
            if (state->key_exists && !state->generation_thread_exists) {
                Filename *fn = request_file(
                    hwnd, "Load certificate:", NULL, false, NULL, false,
                    FILTER_ALL_FILES);
                if (fn) {
                    state->kg_dirty = true;
                    add_certificate(hwnd, state, fn);
                    filename_free(fn);
                }
            }
            break;
          case IDC_REMCERT:
            if (HIWORD(wParam) != BN_CLICKED)
                break;
            state =
                (struct MainDlgState *) GetWindowLongPtr(hwnd, GWLP_USERDATA);
            if (state->key_exists && !state->generation_thread_exists) {
                state->kg_dirty = true;
                remove_certificate(hwnd, state);
            }
            break;
          case IDC_CERTMOREINFO: {
            if (HIWORD(wParam) != BN_CLICKED)
                break;
            state =
                (struct MainDlgState *) GetWindowLongPtr(hwnd, GWLP_USERDATA);
            if (!state->key_exists || !state->ssh2 || !state->ssh2key.key)
                break;
            if (!ssh_key_alg(state->ssh2key.key)->is_certificate)
                break;

            struct certinfo_dialog_ctx ctx[1];
            ctx->text = ssh_key_cert_info(state->ssh2key.key);
            ShinyDialogBox(hinst, MAKEINTRESOURCE(216),
                           "PuTTYgenCertInfo", hwnd, CertInfoProc, ctx);
            seat_dialog_text_free(ctx->text);
            break;
          }
        }
        return 0;
      case WM_DONEKEY:
        state = (struct MainDlgState *) GetWindowLongPtr(hwnd, GWLP_USERDATA);
        kg_ppk_reset(hwnd);            /* a new key: the start values */
        if (state) {
            state->kg_dirty = true;    /* generated: in no file yet */
            sfree(state->save_path);   /* the start name: the comment */
            state->save_path = NULL;
            state->save_by_comment = true;
            sfree(state->loaded_path); /* a new key has no file yet */
            state->loaded_path = NULL;
            kg_forget_hello_copy(state);
        }
        /* KiTTY: the key moves from the thread's params into the state's
         * union (a structure copy: the bignums change owner, nothing is
         * duplicated). The params then hold only pointers already owned
         * by the state: wiped and freed, not burned. */
        {
            struct rsa_key_thread_params *gp =
                (struct rsa_key_thread_params *)lParam;
            if (!gp || gp != state->gen_params)
                break;
            state->gen_params = NULL;
            switch (gp->keytype) {
              case DSA: state->dsakey = gp->k.dsakey; break;
              case ECDSA: state->eckey = gp->k.eckey; break;
              case EDDSA: state->edkey = gp->k.edkey; break;
              case MLDSA: state->mldsa_gen = gp->mldsa_key; break;
              default: state->key = gp->k.key; break;
            }
            smemclr(gp, sizeof(*gp));
            sfree(gp);
            KG_TRACE("donekey: taken");
        }
        state->generation_thread_exists = false;
        state->key_exists = true;
        state->kitty_pp_from_file = false;   /* KiTTY: a new key has no file yet */
        SendDlgItemMessage(hwnd, IDC_PROGRESS, PBM_SETRANGE, 0,
                           MAKELPARAM(0, PROGRESSRANGE));
        SendDlgItemMessage(hwnd, IDC_PROGRESS, PBM_SETPOS, PROGRESSRANGE, 0);
        if (state->ssh2) {
            if (state->keytype == DSA) {
                state->ssh2key.key = &state->dsakey.sshk;
            } else if (state->keytype == ECDSA) {
                state->ssh2key.key = &state->eckey.sshk;
            } else if (state->keytype == EDDSA) {
                state->ssh2key.key = &state->edkey.sshk;
            } else if (state->keytype == MLDSA) {
                assert(state->mldsa_gen);
                state->ssh2key.key = state->mldsa_gen;
                state->mldsa_gen = NULL;
            } else {
                state->ssh2key.key = &state->key.sshk;
            }
            state->commentptr = &state->ssh2key.comment;
        } else {
            state->commentptr = &state->key.comment;
        }
        /*
         * Invent a comment for the key. We'll do this by including
         * the date in it. This will be so horrifyingly ugly that
         * the user will immediately want to change it, which is
         * what we want :-)
         */
        *state->commentptr = snewn(30, char);
        {
            struct tm tm;
            tm = ltime();
            if (state->keytype == DSA)
                strftime(*state->commentptr, 30, "dsa-key-%Y%m%d", &tm);
            else if (state->keytype == ECDSA)
                strftime(*state->commentptr, 30, "ecdsa-key-%Y%m%d", &tm);
            else if (state->keytype == EDDSA)
                strftime(*state->commentptr, 30, "eddsa-key-%Y%m%d", &tm);
            else if (state->keytype == MLDSA)
                strftime(*state->commentptr, 30,
                         state->mldsa_alg == &ssh_mldsa87_p384 ?
                         "mldsa87-p384-key-%Y%m%d" :
                         "mldsa44-ed25519-key-%Y%m%d", &tm);
            else
                strftime(*state->commentptr, 30, "rsa-key-%Y%m%d", &tm);
        }

        /*
         * Now update the key controls with all the key data.
         */
        {
            char *fp, *savecomment;
            /*
             * Blank passphrase, initially. This isn't dangerous,
             * because we will warn (Are You Sure?) before allowing
             * the user to save an unprotected private key.
             */
            SetDlgItemText(hwnd, IDC_PASSPHRASE1EDIT, "");
            SetDlgItemText(hwnd, IDC_PASSPHRASE2EDIT, "");
            /*
             * Set the comment.
             */
            SetDlgItemText(hwnd, IDC_COMMENTEDIT, *state->commentptr);
            /*
             * Set the key fingerprint.
             */
            savecomment = *state->commentptr;
            *state->commentptr = NULL;
            if (state->ssh2)
                fp = ssh2_fingerprint(state->ssh2key.key, state->fptype);
            else
                fp = rsa_ssh1_fingerprint(&state->key);
            SetDlgItemText(hwnd, IDC_FINGERPRINT, fp);
            sfree(fp);
            *state->commentptr = savecomment;
            /*
             * Construct a decimal representation of the key, for
             * pasting into .ssh/authorized_keys or
             * .ssh/authorized_keys2 on a Unix box.
             */
            if (state->ssh2) {
                setupbigedit2(hwnd, &state->ssh2key);
            } else {
                setupbigedit1(hwnd, &state->key);
            }
        }
        /*
         * Finally, hide the progress bar and show the key data.
         */
        /* KiTTY: event 400, the key generated */
        if (kitty_wev_enabled()) {
            char nbits[16], *fp = kg_wev_fp(state);
            const char *v[5];
            snprintf(nbits, sizeof(nbits), "%d",
                     (state->keytype == ECDSA || state->keytype == EDDSA) ?
                     state->curve_bits : state->key_bits);
            v[0] = "kittygen";
            v[1] = state->ssh2 ? ssh_key_alg(state->ssh2key.key)->ssh_id :
                                 "rsa1";
            v[2] = nbits;
            v[3] = fp;
            v[4] = *state->commentptr;
            kitty_wev_report(KITTY_EVO_KEY_GENERATED, 0,
                             "tool keytype bits fp comment", v, 5);
            sfree(fp);
        }
        ui_set_state(hwnd, state, 2);
        /* KiTTY: put the keyboard somewhere. The Generate button was
         * disabled while it still had the focus, so after generation NO
         * control had it - Tab went nowhere and only beeped. The passphrase
         * field is the natural next stop before saving. WM_NEXTDLGCTL, not a
         * bare SetFocus, so the dialog manager's default-button state stays
         * consistent. */
        SendMessage(hwnd, WM_NEXTDLGCTL,
                    (WPARAM)GetDlgItem(hwnd, IDC_PASSPHRASE1EDIT), TRUE);
        /* KiTTY: the UI above is fully updated - swap the freshly generated
         * private key out of memory for the encrypted blob + public
         * stand-in. free_current_ssh2_key() inside knows the generated key
         * is interior to the state union. */
        if (state->ssh2)
            protect_current_ssh2_key(state);
        kg_sk_hello_gate(hwnd, state);
        break;
      case WM_HELP: {
        int id = ((LPHELPINFO)lParam)->iCtrlId;
        const char *topic = NULL;
        switch (id) {
          case IDC_GENERATING:
          case IDC_PROGRESS:
          case IDC_GENSTATIC:
          case IDC_GENERATE:
            topic = WINHELP_CTX_puttygen_generate; break;
          case IDC_PKSTATIC:
          case IDC_KEYDISPLAY:
          case IDC_COPYPUB:
            topic = WINHELP_CTX_puttygen_pastekey; break;
          case IDC_FPSTATIC:
          case IDC_FINGERPRINT:
            topic = WINHELP_CTX_puttygen_fingerprint; break;
          case IDC_COMMENTSTATIC:
          case IDC_COMMENTEDIT:
            topic = WINHELP_CTX_puttygen_comment; break;
          case IDC_PASSPHRASE1STATIC:
          case IDC_PASSPHRASE1EDIT:
          case IDC_PASSPHRASE2STATIC:
          case IDC_PASSPHRASE2EDIT:
            topic = WINHELP_CTX_puttygen_passphrase; break;
          case IDC_LOADSTATIC:
          case IDC_LOAD:
          case IDC_LOADCLIP:
            topic = WINHELP_CTX_puttygen_load; break;
          case IDC_SAVESTATIC:
          case IDC_SAVE:
            topic = WINHELP_CTX_puttygen_savepriv; break;
          case IDC_SAVEPUB:
            topic = WINHELP_CTX_puttygen_savepub; break;
          case IDC_TYPESTATIC:
          case IDC_KEYSSH1:
          case IDC_KEYSSH2RSA:
          case IDC_KEYSSH2DSA:
          case IDC_KEYSSH2ECDSA:
          case IDC_KEYSSH2EDDSA:
          case IDC_KEYSSH2MLDSA:
          case IDC_MLDSASTATIC:
          case IDC_MLDSA:
            topic = WINHELP_CTX_puttygen_keytype; break;
          case IDC_BITSSTATIC:
          case IDC_BITS:
            topic = WINHELP_CTX_puttygen_bits; break;
          case IDC_GPPKVERSTATIC:
          case IDC_GPPKVER:
            topic = WINHELP_CTX_puttygen_ppkver; break;
          case IDC_BOX_PPK: case IDC_GPPKINFO:
          case IDC_GKDFSTATIC: case IDC_GKDF:
          case IDC_GMEMSTATIC: case IDC_GMEM:
          case IDC_GTIMESTATIC: case IDC_GTIME:
          case IDC_GTIMEUNIT:
          case IDC_GPARSTATIC: case IDC_GPAR: case IDC_GPPKFILE:
            topic = WINHELP_CTX_puttygen_kdfparam; break;
          case IDC_IMPORT:
          case IDC_EXPORT_OPENSSH_AUTO:
          case IDC_EXPORT_OPENSSH_NEW:
          case IDC_EXPORT_SSHCOM:
            topic = WINHELP_CTX_puttygen_conversions; break;
        }
        if (topic) {
            launch_help(hwnd, topic);
        } else {
            MessageBeep(0);
        }
        break;
      }
      case WM_CLOSE:
        /* KiTTY: a close while a window of kittygen is open over this one
         * (disabled by it): a close delayed past a key file job, then the
         * passphrase prompt again (wrong passphrase). Dropped: the prompt
         * still runs on this window's state. Handled (1): with 0 the
         * dialog manager posts IDCANCEL. IDCANCEL (Esc) closes. */
        if (!IsWindowEnabled(hwnd))
            return 1;
        state = (struct MainDlgState *) GetWindowLongPtr(hwnd, GWLP_USERDATA);
        /* KiTTY: an unsaved key - Esc in the public key field, the title
         * bar, Alt+F4 and File > Exit all end here */
        if (state && !state->generation_thread_exists &&
            !kg_confirm_discard(hwnd, state, KT_KGEN_BEFORE_CLOSE,
                                KT_KGEN_ACTION_CLOSE))
            return 1;   /* close declined: no IDCANCEL, no second question */
        /* KiTTY: don't hand the key back to the allocator intact. burn_key_state
         * releases the bignums (mp_free zeroes them); the smemclr then clears
         * the struct itself, including the key union. Closing the window part
         * way through entropy collection also used to leak the half-filled
         * buffer - it is a _nm strbuf, so freeing it wipes it. */
        if (state->entropy) {
            strbuf_free(state->entropy);
            state->entropy = NULL;
        }
        /* KiTTY: a generation in flight keeps its key in its own params.
         * Still running: the thread burns it at its end. Already ended,
         * WM_DONEKEY not yet handled: burned here. */
        if (state->gen_params) {
            struct rsa_key_thread_params *gp = state->gen_params;
            state->gen_params = NULL;
            if (InterlockedCompareExchange(&gp->fate, KG_ABANDONED, KG_RUNNING)
                == KG_RUNNING) {
                KG_TRACE("close: left to the thread");
            } else {
                KG_TRACE("close: burned");
                kg_params_burn(gp);
            }
        }
        burn_key_state(state);
        sfree(state->loaded_path);     /* KiTTY: the key file paths */
        sfree(state->save_path);
        sfree(state->hello_saved_path);
        smemclr(state, sizeof(*state));
        sfree(state);
        quit_help(hwnd);
        if (kg_kbd_hook) {
            UnhookWindowsHookEx(kg_kbd_hook);
            kg_kbd_hook = NULL;
        }
        kg_kbd_main = NULL;
        EndDialog(hwnd, 1);
        return 1;
    }
    return 0;
}

void cleanup_exit(int code)
{
    shutdown_help();
    exit(code);
}

HINSTANCE hinst;

static NORETURN void opt_error(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char *msg = dupvprintf(fmt, ap);
    va_end(ap);

    MessageBox(NULL, msg, KT_CAP_KGEN_CMDLINE_ERROR, MB_ICONERROR | MB_OK);

    exit(1);
}

#ifdef KITTY_TEST_BUILD_LABEL
/* -demo-templates: shows a template dialog as authored (no dlgproc fills
 * anything); caption names the template, Esc/Enter/close advances. */
static INT_PTR CALLBACK kittygen_demo_tpl_proc(HWND h, UINT msg, WPARAM wp,
                                               LPARAM lp)
{
    switch (msg) {
      case WM_INITDIALOG:
        if (lp) SetWindowTextA(h, (const char *)lp);
        return 1;
      case WM_COMMAND:
        switch (LOWORD(wp)) {
          case IDOK: case IDCANCEL: case IDYES: case IDNO:
            EndDialog(h, 0); return 1;
        }
        return 0;
      case WM_CLOSE: EndDialog(h, 0); return 1;
    }
    return 0;
}
#endif /* KITTY_TEST_BUILD_LABEL */

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmdline, int show)
{
    int ret;
    struct InitialParams params[1];

    dll_hijacking_protection();
    enable_dit();
    /* KiTTY: the save dialogs open in the folder of their start name */
    request_file_initial_folder(true);

    /* KiTTY: the rename guard, before any window, ini or registry access. This
     * binary ships as kittygen.exe and is built as puttygen.exe. */
    {
        static const char *const names[] = { "kittygen", "puttygen" };
        if (kitty_rename_guard(names, lenof(names), 1))
            ExitProcess(1);
    }
    /* KiTTY: and, in a signed release build, does this file still carry our
     * signature? Compiled to nothing in a dev or test build. */
    if (kitty_signature_guard(1))
        ExitProcess(1);
    /* KiTTY: and, in a stamped release build, does this file still match its
     * integrity stamp? Compiled to nothing in a dev or test build. */
    if (kitty_selfcheck_guard(1))
        ExitProcess(1);
    /* KiTTY: KITTYPP_DIR, this program's folder (windows/utils/defaults.c) */
    kitty_publish_kittypp_dir();
    /* KiTTY: [KiTTY] kittygeneventlog=yes - keys generated and saved in the
     * Windows Event Log (kitty_winevent.h, 400-402), read once */
    kitty_wev_configure(KITTY_EVB_KITTYGEN,
                        kitty_wev_switch_on(KI_KITTYGENEVENTLOG));
    /* KiTTY: test builds only - the global settings as read here, then
     * exit (KITTY_TEST_SETTINGS_DUMP). A release build calls an empty
     * function */
    kitty_testdoor_settings_kittygen();

    /* KiTTY: a portable copy remembers its windows in kitty_windowpos.ini
     * beside the exe, never in the registry. */
    if (!kitty_inifile_registry_authoritative())
        kitty_auxpos_set_file_beside_exe();

    init_common_controls();
    hinst = inst;

    /*
     * KiTTY: from here on every dialog this thread creates paints in the
     * chosen theme - the main window, the passphrase and parameter boxes, and
     * the message boxes whose window procedure lives inside Windows.
     * Installed before the first window exists, so none is created untreated.
     */
    kitty_theme_hook_dialogs(kitty_theme_pref_dark);
    /* ...re-read when any KiTTY++ window announces that the Appearance setting
     * was stored (kitty_theme_announce_change); the store keeps no cache. */
    kitty_theme_hook_pref(kitty_theme_pref_get, NULL);
    /* ...and the menu bar's drop-downs and any other popup menu: Windows draws
     * them from the process-wide app mode, set here before the first exists. */
    kitty_theme_app_mode(kitty_theme_pref_get());

    /*
     * See if we can find our Help file.
     */
    init_help();

    /* KiTTY: ECDSA P-384 by default, as OpenSSH ssh-keygen after 10.6 */
    params->keybutton = IDC_KEYSSH2ECDSA;
    params->primepolicybutton = IDC_PRIMEGEN_PROB;
    params->rsa_strong = false;
    params->fptype = SSH_FPTYPE_DEFAULT;
    params->keybits = DEFAULT_KEY_BITS;
    params->eccurve_index = DEFAULT_ECCURVE_INDEX;
    params->edcurve_index = DEFAULT_EDCURVE_INDEX;
    params->mldsa_index = 0;

    save_params = ppk_save_default_parameters;
    /* KiTTY: the key file policies. Recommended: start values, a
     * --ppk-param value wins. Mandatory: applied after the command line
     * (point 12: the field starts at the policy value). */
    kitty_keypolicy_read(&kg_pol);
    {
        kitty_kp_params k;
        kitty_kp_from_ppk(&k, &save_params);
        kitty_keypolicy_start(&kg_pol, &k, false);
        kitty_kp_to_ppk(&save_params, &k);
    }

    int argbits = -1;
    AuxMatchOpt amo = aux_match_opt_init(opt_error);
    while (!aux_match_done(&amo)) {
        CmdlineArg *valarg;
        #define match_opt(...) aux_match_opt( \
            &amo, NULL, __VA_ARGS__, (const char *)NULL)
        #define match_optval(...) aux_match_opt( \
            &amo, &valarg, __VA_ARGS__, (const char *)NULL)

        if (aux_match_arg(&amo, &valarg)) {
            if (!cmdline_keyfile) {
                /*
                 * Assume the first argument to be a private key file, and
                 * attempt to load it.
                 */
                cmdline_keyfile = cmdline_arg_to_filename(valarg);
                continue;
            } else {
                opt_error("unexpected extra argument '%s'\n",
                          cmdline_arg_to_str(valarg));
            }
        } else if (match_opt("-pgpfp")) {
            pgp_fingerprints_msgbox(NULL);
            return 0;
        } else if (match_opt("-restrict-acl", "-restrict_acl",
                             "-restrictacl")) {
            restrict_process_acl();
        } else if (match_optval("-t")) {
            const char *val = cmdline_arg_to_str(valarg);
            if (!strcmp(val, "rsa") || !strcmp(val, "rsa2")) {
                params->keybutton = IDC_KEYSSH2RSA;
            } else if (!strcmp(val, "rsa1")) {
                params->keybutton = IDC_KEYSSH1;
            } else if (!strcmp(val, "dsa") || !strcmp(val, "dss")) {
                params->keybutton = IDC_KEYSSH2DSA;
            } else if (!strcmp(val, "ecdsa")) {
                params->keybutton = IDC_KEYSSH2ECDSA;
            } else if (!strcmp(val, "eddsa")) {
                params->keybutton = IDC_KEYSSH2EDDSA;
            } else if (!strcmp(val, "ed25519")) {
                params->keybutton = IDC_KEYSSH2EDDSA;
                argbits = 255;
            } else if (!strcmp(val, "ed448")) {
                params->keybutton = IDC_KEYSSH2EDDSA;
                argbits = 448;
            } else if (!strcmp(val, "mldsa44-ed25519")) {
                params->keybutton = IDC_KEYSSH2MLDSA;
                params->mldsa_index = 0;
            } else if (!strcmp(val, "mldsa87-p384")) {
                params->keybutton = IDC_KEYSSH2MLDSA;
                params->mldsa_index = 1;
            } else {
                opt_error("unknown key type '%s'\n", val);
            }
        } else if (match_optval("-b")) {
            argbits = atoi(cmdline_arg_to_str(valarg));
        } else if (match_optval("-E")) {
            const char *val = cmdline_arg_to_str(valarg);
            if (!strcmp(val, "md5"))
                params->fptype = SSH_FPTYPE_MD5;
            else if (!strcmp(val, "sha256"))
                params->fptype = SSH_FPTYPE_SHA256;
            else
                opt_error("unknown fingerprint type '%s'\n", val);
        } else if (match_optval("-primes")) {
            const char *val = cmdline_arg_to_str(valarg);
            if (!strcmp(val, "probable") ||
                !strcmp(val, "probabilistic")) {
                params->primepolicybutton = IDC_PRIMEGEN_PROB;
            } else if (!strcmp(val, "provable") ||
                       !strcmp(val, "proven") ||
                       !strcmp(val, "simple") ||
                       !strcmp(val, "maurer-simple")) {
                params->primepolicybutton = IDC_PRIMEGEN_MAURER_SIMPLE;
            } else if (!strcmp(val, "provable-even") ||
                       !strcmp(val, "proven-even") ||
                       !strcmp(val, "even") ||
                       !strcmp(val, "complex") ||
                       !strcmp(val, "maurer-complex")) {
                params->primepolicybutton = IDC_PRIMEGEN_MAURER_COMPLEX;
            } else {
                opt_error("unrecognised prime-generation mode '%s'\n", val);
            }
        } else if (match_opt("-strong-rsa")) {
            params->rsa_strong = true;
        } else if (match_optval("-ppk-param", "-ppk-params")) {
            char *val = dupstr(cmdline_arg_to_str(valarg));
            char *nextval;
            for (; val; val = nextval) {
                nextval = strchr(val, ',');
                if (nextval)
                    *nextval++ = '\0';

                char *optvalue = strchr(val, '=');
                if (!optvalue)
                    opt_error("PPK parameter '%s' expected a value\n", val);
                *optvalue++ = '\0';

                /* Non-numeric options */
                if (!strcmp(val, "kdf")) {
                    if (!strcmp(optvalue, "Argon2id") ||
                        !strcmp(optvalue, "argon2id")) {
                        save_params.argon2_flavour = Argon2id;
                    } else if (!strcmp(optvalue, "Argon2i") ||
                               !strcmp(optvalue, "argon2i")) {
                        save_params.argon2_flavour = Argon2i;
                    } else if (!strcmp(optvalue, "Argon2d") ||
                               !strcmp(optvalue, "argon2d")) {
                        save_params.argon2_flavour = Argon2d;
                    } else {
                        opt_error("unrecognised kdf '%s'\n", optvalue);
                    }
                    continue;
                }
                /* KiTTY: memory in KiB, or with K, M or G (64M, 1.5G) */
                if (!strcmp(val, "memory") || !strcmp(val, "mem")) {
                    uint32_t kib;
                    if (!kitty_kib_parse(optvalue, &kib))
                        opt_error(KT_KGENCLI_PPK_MEM_BAD_FMT, optvalue, val);
                    save_params.argon2_mem = kib;
                    continue;
                }

                char *end;
                unsigned long n = strtoul(optvalue, &end, 0);
                if (!*optvalue || *end)
                    opt_error("value '%s' for PPK parameter '%s': expected a "
                              "number\n", optvalue, val);

                if (!strcmp(val, "version")) {
                    save_params.fmt_version = n;
                } else if (!strcmp(val, "time")) {
                    save_params.argon2_passes_auto = true;
                    save_params.argon2_milliseconds = n;
                } else if (!strcmp(val, "passes")) {
                    save_params.argon2_passes_auto = false;
                    save_params.argon2_passes = n;
                } else if (!strcmp(val, "parallelism") ||
                           !strcmp(val, "parallel")) {
                    save_params.argon2_parallelism = n;
                } else {
                    opt_error("unrecognised PPK parameter '%s'\n", val);
                }
            }
            sfree(val);
#ifdef KITTY_TEST_BUILD_LABEL
        /* Review tooling: test builds only, like kitty.exe's twin flag. */
        } else if (match_opt("-demo-templates")) {
            /* KiTTY: page through this binary's template dialogs as
             * authored, for spacing review - same idea as kitty.exe's
             * -demo-templates. Esc/Enter/close advances. */
            static const struct { const char *name; int id; } tpls[] = {
                { "201 (main window)",        201 },
                { "210 (licence prompt?)",    210 },
                { "213 (about)",              213 },
                { "214 (licence)",            214 },
                { "215 (passphrase prompt)",  215 },
                { "216 (parameters)",         216 },
                { "IDD_KGHELLODOORS",         IDD_KGHELLODOORS },
            };
            for (size_t ti = 0; ti < lenof(tpls); ti++)
                DialogBoxParamA(GetModuleHandle(NULL),
                                MAKEINTRESOURCEA(tpls[ti].id), NULL,
                                kittygen_demo_tpl_proc,
                                (LPARAM)tpls[ti].name);
            exit(0);
#endif
        } else if (match_optval("-demo-screenshot")) {
            demo_screenshot_filename = cmdline_arg_to_filename(valarg);
            cmdline_demo_keystr = PTRLEN_LITERAL(
                "PuTTY-User-Key-File-3: ssh-ed25519\n"
                "Encryption: none\n"
                "Comment: ed25519-key-20220402\n"
                "Public-Lines: 2\n"
                "AAAAC3NzaC1lZDI1NTE5AAAAILzuIFwZ"
                "8ZhgOlilcSb+9zPuCf/DmKJiloVlmWGy\n"
                "xa/F\n"
                "Private-Lines: 1\n"
                "AAAAIPca6vLwtB2NJhZUpABQISR0gcQH8jjQLta19VyzA3wc\n"
                "Private-MAC: 1159e9628259b35933b397379bbe8a14"
                "a1f1d97fe91e446e45a9581a3408b70e\n");
            params->keybutton = IDC_KEYSSH2EDDSA;
            argbits = 255;
        } else {
            opt_error("unrecognised option '%s'\n",
                      cmdline_arg_to_str(amo.arglist->args[amo.index]));
        }
    }
    kg_policy_mandatory();             /* KiTTY: the key file policies */

    /* Translate argbits into eccurve_index and edcurve_index */
    if (argbits > 0) {
        switch (params->keybutton) {
          case IDC_KEYSSH2RSA:
          case IDC_KEYSSH1:
          case IDC_KEYSSH2DSA:
            params->keybits = argbits;
            break;
          case IDC_KEYSSH2ECDSA: {
            bool found = false;
            for (int j = 0; j < n_ec_nist_curve_lengths; j++)
                if (argbits == ec_nist_curve_lengths[j]) {
                    params->eccurve_index = j;
                    found = true;
                    break;
                }
            if (!found)
                opt_error("unsupported ECDSA bit length %d", argbits);
            break;
          }
          case IDC_KEYSSH2EDDSA: {
            bool found = false;
            for (int j = 0; j < n_ec_ed_curve_lengths; j++)
                if (argbits == ec_ed_curve_lengths[j]) {
                    params->edcurve_index = j;
                    found = true;
                    break;
                }
            if (!found)
                opt_error("unsupported EDDSA bit length %d", argbits);
            break;
          }
        }
    }

    random_setup_special();
    /* KiTTY: event 902, what this Windows lacks - at every start */
    kitty_wev_missing_features();
    ret = DialogBoxParam(hinst, MAKEINTRESOURCE(201), NULL, MainDlgProc,
                         (LPARAM)params) != IDOK;

#ifdef KITTY_TEST_BUILD_LABEL
    /* KITTY_TEST_KEYGEN_EXIT_WAIT_MS=<ms>: the process stays that long after
     * the dialog ended, so a generation left to its thread reaches its end
     * (the burn path in a test). */
    {
        char ms[16];
        DWORD n = GetEnvironmentVariableA("KITTY_TEST_KEYGEN_EXIT_WAIT_MS", ms, sizeof(ms));
        if (n > 0 && n < sizeof(ms))
            Sleep((DWORD)atoi(ms));
    }
#endif
    cleanup_exit(ret);
    return ret;                        /* just in case optimiser complains */
}

/* KiTTY: test builds only (kitty_testdoor_settings.c): kittygen's readers and
 * writers of the global settings the settings move records. */
static char *kts_gg_theme(void) { return kitty_testdoor_int_dup(kitty_theme_pref_get()); }
static int kts_gs_theme(const char *v) { return kitty_theme_pref_set(atoi(v)); }
static char *kts_gg_evlog(void) { return kitty_testdoor_int_dup(kitty_wev_switch_on(KI_KITTYGENEVENTLOG)); }
static char *kts_gg_auth(void) { return kitty_testdoor_int_dup(kitty_inifile_registry_authoritative()); }
void kitty_testdoor_settings_kittygen(void)
{
    static const struct kts_probe p[] = {
        { "theme", kts_gg_theme, kts_gs_theme },
        { "kittygeneventlog", kts_gg_evlog, NULL },
        { "store.authoritative", kts_gg_auth, NULL },
    };
    kitty_testdoor_settings(p, (int)(sizeof(p) / sizeof(p[0])));
}
