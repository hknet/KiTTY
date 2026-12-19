/*
 * kitty_pageant.c: the KiTTY additions to pageant (kageant), split out of
 * windows/pageant.c to keep that file textually close to upstream PuTTY.
 * Bodies are moved verbatim from pageant.c (cross-TU functions de-static'd);
 * see kitty_pageant.h for the interface and the banner comments below for
 * what each group does.
 */

#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>

#include "putty.h"
#include "pageant.h"
#include "mpint.h"    /* KiTTY: SSH-1 fingerprint (kageant_fp_of_ssh1_blob) */

#include <shellapi.h>

#include "kitty_pageant.h"
#include "kitty_pageant_int.h"      /* what kitty_pageant.c and its split-off files share */
#include "kitty_kageant_openssh.h"  /* the Windows OpenSSH client integration */
#include "kitty_notice.h"   /* KiTTY: near-the-clock notice window (not a balloon) */
#include "kitty_inifile.h"
#include "kitty_globalsettings.h"   /* the agent's registry values */

/* KiTTY: notice accents. Kitty's own notices are green (workplace proxy), so
 * kageant uses two distinct colours: an amber WARNING for key-load problems,
 * and a blue INFO for key use - recognisably kageant, not a stray kitty
 * notice, and not confusable with a warning. */
#include "kitty_startup_shortcut.h"
#include "kitty_protkey.h"  /* kitty_protkey_available: the unprotected-memory warning */
#include "kitty_hello.h"    /* Windows Hello presence check (confirm gating) */
#include "kitty_hello_keys.h"  /* Hello-protected keys: the sidecar test */
#include "kitty_auditlog.h" /* the audit log's file sink */
#include "kitty_kageant_dest.h" /* a session-bind destination, for the box and the log */
#include "kitty_theme.h"    /* KITTY_THEME_* preference values */
#include "ssh.h"
#include "kitty_agentrestrict.h"   /* KAR_WHY_*: the reason of an empty key list */
#include "kitty_buildlabel.h"      /* KITTY_TEST_BUILD_LABEL: the notice trace */

#include "kitty_oldwin.h"   /* APIs newer than the oldest Windows we load on */
#include "kitty_oldwin_reg.h"   /* XP: RegDeleteTree/RegGetValue via oldwin */
#include "kitty_text.h"     /* shared captions */
#include "kitty_inikeys.h"  /* KI_*: the kitty.ini key names */
#include "kitty_gui.h"
#include "kitty_winerr.h"   /* kitty_win_reason: a key copy that failed */
#include "kitty_winkeys.h"   /* Windows' own keys */
/* Shim so the moved kageant_do_notify body below stays textually identical
 * to its pageant.c original: reach pageant.c's static tray-window handle
 * through the accessor it exports for us. */
#define traywindow (kageant_traywindow())


/* ------------------------------------------------------------------ *
 * KiTTY: optional "load keys on startup" (added encrypted/deferred).   *
 *                                                                      *
 * OFF BY DEFAULT. kageant auto-tracks the file paths of keys you load  *
 * (kageant_track_keypath, from win_add_keyfile); enabling the tray     *
 * item snapshots them to the registry (REG_MULTI_SZ StartupKeys) and   *
 * installs an HKCU ...\Run entry so kageant autostarts at login -      *
 * replacing the need for a manual Startup shortcut. At startup the keys *
 * are re-added with deferred decryption (passphrase only on first use).*
 * Only key-file PATHS are stored (never passphrases/key material).     *
 * ------------------------------------------------------------------ */

static char **g_loaded_keypaths = NULL;   /* key paths added this session */
static int   *g_loaded_encrypted = NULL;   /* per key: added encrypted/deferred */
static int    g_nloaded = 0;
static int    g_startup_loading = 0;       /* suppress re-save during startup load */
static int    g_startup_missing = 0;       /* startup keys not found at last load */
/* the startup load's refused and unverified keys: reported by
 * kageant_notify_startup_missing, AFTER the missing-keys notice */
static int    g_startup_mismatch = 0, g_startup_unverified = 0;

/*
 * Startup keys whose FILE was not there when we tried to load them, kept so
 * they can be tried again when it appears - a key on a USB stick or a network
 * share is absent at login and present later, and making the user re-add it
 * by hand every time is the whole problem.
 *
 * Only absent files go here. A file that exists and fails to PARSE is a
 * permanent error; retrying it on every device event would just re-run a
 * failure. That case gets the named-path box instead.
 */
typedef struct {
    char *path;       /* path, fp and altpath: whole, never NULL in a live
                       * entry - see kageant_pkey_set / kageant_pending_free */
    int  encrypted;
    int  confirm;     /* stored ,confirm marker (per-key confirm-on-use) */
    int  autoenc;     /* stored ,autoencrypt= value; -1 = agent default */
    int  failed;      /* the file was there and would not load: stop retrying */
    int  slot;        /* where it sat in the startup list - see below */
    char *fp;         /* stored fingerprint, "" if the entry had none */
    /*
     * The file at this path is NOT the key we recorded. Set when a device
     * arrives carrying a different key: the key is refused and the user is
     * notified, rather than a dialog being raised at the moment something
     * was plugged in. The stored fingerprint above is deliberately left
     * ALONE - adopting the new one here would ratify the swap silently.
     */
    int  mismatch;
    /*
     * "unverified": a file is there to load, but this entry has no recorded
     * fingerprint, so there is nothing to check it against and it was NOT
     * loaded. Either the file sits at the recorded path, or the path (minus
     * its drive letter) turned up on a NEWLY ARRIVED drive - then altpath
     * holds where, so "Accept this key" can load it from there later, when
     * the arrival message is long gone. Like a mismatch it needs the user's
     * consent; the flag also makes the refusal announced once, not on every
     * one of the several device-change messages Windows sends per insertion.
     *
     * altpath is NEVER written into path before an accept has loaded the
     * file: a plausible-but-wrong path must not end up in the configuration.
     */
    int  unverified;
    char *altpath;
} KageantPendingKey;
static KageantPendingKey g_pending[64];
static int g_npending = 0;

/* A live entry owns its three strings: changed through kageant_pkey_set (the
 * old value freed), freed by kageant_pending_free when the entry leaves the
 * list - before the list closes up over it. A slot past g_npending can still
 * hold copies of a live entry's pointers after such a shift, so nothing is
 * ever freed through one; kageant_note_pending fills a new entry without
 * freeing what its slot held. */
static void kageant_pkey_set(char **field, const char *value)
{
    char *v = dupstr(value ? value : "");
    sfree(*field);
    *field = v;
}

static void kageant_pending_free(KageantPendingKey *k)
{
    sfree(k->path);
    sfree(k->fp);
    sfree(k->altpath);
    k->path = k->fp = k->altpath = NULL;
}
static int g_fp_adopted = 0;   /* a changed key was accepted: re-save after load */
static char *kageant_fp_of_blob(strbuf *blob);   /* defined with the identity code */

/* The public blob of each loaded key, alongside its path, so a key can be
 * identified later without its file - which is exactly the situation when the
 * media it came from has gone. Deletion by blob, never by list position: a
 * client can add or remove keys behind our back, and position N in our list is
 * then a different key from position N in the agent's. */
static strbuf **g_loaded_blobs = NULL;    /* public blob per loaded key, or NULL */
static int      g_nblobs = 0;

/* defined in the notify/confirm block below; used by the ini-aware
 * startup getters/setters here. */

/* KiTTY: -noload (clean slate). It turns the startup-keys mechanism off for
 * THIS RUN, in exactly two places: the startup load is skipped where that
 * decision is made (windows/pageant.c), and kageant_save_startup_keys()
 * refuses outright - a clean-slate run must never rewrite the stored list
 * with its own (empty) key set.
 *
 * It deliberately does NOT reach kageant_startup_get(), which answers for the
 * STORED setting. It used to, and the cost was a settings dialog and a tray
 * checkmark that reported the option as off while the stored value was on:
 * a dialog lying about the thing it is editing, one careless OK away from
 * writing the lie back. The save sites that gate on the getter are still safe
 * because the refusal above is the one that matters. */
static int g_noload = 0;
void kageant_noload_set(void) { g_noload = 1; }
int kageant_noload(void) { return g_noload; }

/*
 * Two questions that used to be one, separated because the answers differ:
 *
 *   kageant_startup_get()     what is STORED. For anything that DISPLAYS or
 *                             EDITS the setting - the settings dialog, the
 *                             tray checkmark, the toggle that writes it back.
 *   kageant_startup_active()  whether the mechanism runs THIS TIME. For
 *                             anything that BEHAVES differently: loading at
 *                             startup, re-snapshotting the list, and the
 *                             prompt about a key outside the portable folder,
 *                             which must not appear during a clean-slate run.
 *
 * Answering both from the getter made the dialog report the option as off
 * while the store had it on. Answering both from this one puts an interactive
 * prompt in front of a run that requested no interaction.
 */
int kageant_startup_active(void)
{
    return !g_noload && kageant_startup_get();
}

/* KiTTY: the ini key is loadkeysonstartup. It was loadonstartup, which read
 * as "start the agent" - the thing the tray item next to it actually does -
 * while this one only decides whether the REMEMBERED KEYS are re-added. The
 * old name is still read once and rewritten under the new one; there is no
 * delete in the inifile API, so the old key is blanked rather than removed,
 * which is enough to stop it being authoritative. */
static int kageant_startup_read_ini(void)
{
    char buf[8];
    int val = -1;
    if (kitty_inifile_read(KI_SECTION_AGENT, KI_AGENT_LOADKEYSONSTARTUP, buf, sizeof(buf))) {
        if (!stricmp(buf, "yes")) val = 1;
        else if (!stricmp(buf, "no")) val = 0;
        if (val >= 0)
            return val;
    }
    if (kitty_inifile_read(KI_SECTION_AGENT, KI_AGENT_LOADONSTARTUP, buf, sizeof(buf))) {
        if (!stricmp(buf, "yes")) val = 1;
        else if (!stricmp(buf, "no")) val = 0;
        if (val >= 0) {
            /* migrate: write the new name, retire the old one */
            if (kitty_inifile_write(KI_SECTION_AGENT, KI_AGENT_LOADKEYSONSTARTUP,
                                     val ? "yes" : "no"))
                kitty_inifile_write(KI_SECTION_AGENT, KI_AGENT_LOADONSTARTUP, "");
        }
    }
    return val;
}

/*
 * The STORED setting, and only that. -noload is a property of THIS RUN, not
 * of the configuration: reporting 0 for it here made the settings dialog and
 * the tray checkmark show the option as off while the stored value was on,
 * which is a dialog lying about what it is editing. The suppression belongs
 * at the single place that decides whether to load at startup, and that is
 * where it now lives (windows/pageant.c, the kageant_load_startup_keys call).
 */
static int kageant_list_from_ini(const char *regname);

int kageant_startup_get(void)
{
    int ini_val = kageant_startup_read_ini(), reg_val;
    if (kageant_reg_first(KAGEANT_REG_STARTUP, 1))
        return kageant_reg_read(KAGEANT_REG_STARTUP, &reg_val) ? reg_val :
               (ini_val >= 0 ? ini_val : 0);
    if (ini_val >= 0)
        return ini_val;
    return kageant_reg_read(KAGEANT_REG_STARTUP, &reg_val) ? reg_val : 0;
}

int kageant_startup_set(int on)
{
    return kageant_setting_write(KI_AGENT_LOADKEYSONSTARTUP, on ? "yes" : "no",
                                 KAGEANT_REG_STARTUP, on ? 1 : 0);
}


/* KiTTY: per-key confirm helpers for the startup list. The flag itself
 * lives in the agent core (pageant_get/set_key_confirm); these map it onto
 * the tracked key paths for the ,confirm token. */
static int kageant_confirm_of_loaded(int li)
{
    if (li < g_nblobs && g_loaded_blobs[li])
        return pageant_get_key_confirm(ptrlen_from_strbuf(g_loaded_blobs[li]));
    return 0;
}

static const char *kageant_autoenc_token(int value, char *buf, size_t len);
static int kageant_autoenc_of_loaded(int li)
{
    if (li < g_nblobs && g_loaded_blobs[li])
        return kageant_idle_get_key(ptrlen_from_strbuf(g_loaded_blobs[li]));
    return -1;
}
static void kageant_apply_autoenc_by_path(const char *abspath, int value)
{
    int i;
    for (i = g_nloaded - 1; i >= 0; i--)
        if (!stricmp(g_loaded_keypaths[i], abspath)) {
            if (i < g_nblobs && g_loaded_blobs[i])
                kageant_idle_set_key(ptrlen_from_strbuf(g_loaded_blobs[i]), value);
            return;
        }
}

static void kageant_apply_confirm_by_path(const char *abspath, int mode)
{
    int i;
    for (i = g_nloaded - 1; i >= 0; i--)
        if (!stricmp(g_loaded_keypaths[i], abspath)) {
            if (i < g_nblobs && g_loaded_blobs[i])
                pageant_set_key_confirm(
                    ptrlen_from_strbuf(g_loaded_blobs[i]), mode);
            return;
        }
}

/* Persist the tracked key set. Portable (ini authoritative): numbered
 * [Agent] startupkeyN entries, relative where possible, with a trailing
 * ,encrypted marker. Otherwise: the StartupKeys REG_MULTI_SZ value, each
 * entry "path,encrypted" or "path,plain".
 *
 * 1 the whole list was written; 0 a write failed (Windows' reason in
 * GetLastError()). The ini entries are written over the old ones FIRST and
 * only the surplus ones removed afterwards: it used to clear the whole list
 * before writing, so a write failing partway left the remembered keys gone. */
/* A startup-key entry is a path plus its tokens (,encrypted, ,confirm,
 * ,autoencrypt=, the fingerprint), so no fixed buffer holds every one: it is
 * read whole (kageant_ini_read_dup, kitty_kageant_settings.c). */

/* A numbered [Agent] list (<prefix>1, <prefix>2, ...) rewritten in place: the
 * n items over the old entries first, then the entries past the new end
 * removed. 1 all written; 0 a write failed (GetLastError) and what could not
 * be written still holds its old value - never a cleared list. */
static int kageant_ini_numbered_write(const char *prefix,
                                      const char *const *items, int n)
{
    char key[48], *probe;
    int i, gap, ok = 1;
    DWORD err = 0;
    for (i = 0; i < n; i++) {
        snprintf(key, sizeof(key), "%s%d", prefix, i + 1);
        /* store-pairs: write file Agent * - the numbered [Agent] lists startupkeyN and keyorderN */
        if (!kitty_inifile_write(KI_SECTION_AGENT, key, items[i]) && ok) {
            ok = 0; err = GetLastError();
        }
    }
    for (i = n + 1, gap = 0; gap < 8; i++) {
        snprintf(key, sizeof(key), "%s%d", prefix, i);
        /* store-pairs: read file Agent * - the numbered [Agent] lists startupkeyN and keyorderN */
        probe = kageant_ini_read_dup(key);
        if (!probe) { gap++; continue; }
        sfree(probe);
        gap = 0;
        /* store-pairs: write file Agent * - the numbered [Agent] lists startupkeyN and keyorderN */
        if (!kitty_inifile_write(KI_SECTION_AGENT, key, NULL) && ok) {
            ok = 0; err = GetLastError();
        }
    }
    if (!ok) SetLastError(err);
    return ok;
}

int kageant_save_startup_keys(void)
{
    const char *f;
    int i, ok = 1;
    DWORD err = 0;

    if (g_noload)   /* clean-slate run: never touch the stored list */
        return 1;
    /* readonly=yes: the stored list stays as it is (registry and kitty.ini);
     * the keys loaded now hold for this run */
    if (kitty_store_readonly())
        return KITTY_RO_REFUSED;

    if (!kitty_inifile_registry_authoritative() &&
        (f = kitty_inifile_file()) != NULL) {
        char key[32], *store, *probe;
        int gap, written = 0;
        /*
         * Loaded keys AND the ones waiting for their drive, IN ORDER.
         *
         * Two things this has to get right:
         *
         * - a key whose file was not reachable must stay in the list. It is
         *   rebuilt from the keys currently loaded, so anything that did not
         *   load was dropped permanently: start with the USB drive unplugged,
         *   add any other key later, and the entry was gone for good with
         *   nothing reported.
         *
         * - and it must stay where it WAS. The list is the order in which keys
         *   are offered to a server, and every key offered that the server does
         *   not want costs one of the attempts it allows before locking the
         *   account out. Appending recovered keys at the end quietly changes
         *   which keys are tried first.
         *
         * Pending entries carry the slot they came from and are woven back in
         * there; anything beyond the end simply lands at the end.
         */
        {
            int n = 0, p = 0, li = 0;
            while (li < g_nloaded || p < g_npending) {
                const char *path, *fp = NULL;
                char *fp_owned = NULL, *val;
                char aebuf[40];
                int enc, conf, ae;
                if (p < g_npending && g_pending[p].slot <= n) {
                    path = g_pending[p].path;
                    enc  = g_pending[p].encrypted;
                    conf = g_pending[p].confirm;
                    ae   = g_pending[p].autoenc;
                    fp   = g_pending[p].fp[0] ? g_pending[p].fp : NULL;
                    p++;
                } else if (li < g_nloaded) {
                    path = g_loaded_keypaths[li];
                    enc  = g_loaded_encrypted[li];
                    conf = kageant_confirm_of_loaded(li);
                    ae   = kageant_autoenc_of_loaded(li);
                    /* Computed from the blob captured when the key loaded, so
                     * it costs no file access and cannot disagree with what is
                     * actually in the agent. */
                    if (li < g_nblobs)
                        fp = fp_owned = kageant_fp_of_blob(g_loaded_blobs[li]);
                    li++;
                } else {
                    path = g_pending[p].path;
                    enc  = g_pending[p].encrypted;
                    conf = g_pending[p].confirm;
                    ae   = g_pending[p].autoenc;
                    fp   = g_pending[p].fp[0] ? g_pending[p].fp : NULL;
                    p++;
                }
                store = kageant_store_form(path);
                snprintf(key, sizeof(key), "startupkey%d", ++n);
                val = dupprintf("%s%s%s%s%s%s", store,
                                enc ? ",encrypted" : "",
                                kageant_confirm_token(conf),
                                kageant_autoenc_token(ae, aebuf, sizeof(aebuf)),
                                fp ? "," : "", fp ? fp : "");
                sfree(store);
                /* store-pairs: write file Agent * - the numbered [Agent] lists startupkeyN and keyorderN */
                if (!kitty_inifile_write(KI_SECTION_AGENT, key, val) && ok) {
                    ok = 0; err = GetLastError();
                }
                sfree(val);
                sfree(fp_owned);
            }
            written = n;
        }
        /* now the entries past the new end */
        for (i = written + 1, gap = 0; gap < 8; i++) {
            snprintf(key, sizeof(key), "startupkey%d", i);
            /* store-pairs: read file Agent * - the numbered [Agent] lists startupkeyN and keyorderN */
            probe = kageant_ini_read_dup(key);
            if (probe) {
                sfree(probe);
                /* store-pairs: write file Agent * - the numbered [Agent] lists startupkeyN and keyorderN */
                if (!kitty_inifile_write(KI_SECTION_AGENT, key, NULL) && ok) {
                    ok = 0; err = GetLastError();
                }
                gap = 0;
            } else gap++;
        }
        if (!ok) SetLastError(err);
        return ok;
    }

    {
        /* Loaded keys AND the ones waiting for their drive - see the ini branch
         * above for why the waiting ones must not be dropped. */
        int nent = g_nloaded + g_npending;
        size_t total = 1;
        char **entries = (nent ? snewn(nent, char *) : NULL);
        char *buf, *p;
        for (i = 0; i < g_nloaded; i++) {
            char *fp = (i < g_nblobs) ? kageant_fp_of_blob(g_loaded_blobs[i])
                                      : NULL;
            char aebuf[40];
            entries[i] = dupprintf("%s,%s%s%s%s%s", g_loaded_keypaths[i],
                                   g_loaded_encrypted[i] ? "encrypted" : "plain",
                                   kageant_confirm_token(
                                       kageant_confirm_of_loaded(i)),
                                   kageant_autoenc_token(
                                       kageant_autoenc_of_loaded(i),
                                       aebuf, sizeof(aebuf)),
                                   fp ? "," : "", fp ? fp : "");
            sfree(fp);
            total += strlen(entries[i]) + 1;
        }
        for (i = 0; i < g_npending; i++) {
            char aebuf[40];
            entries[g_nloaded + i] = dupprintf(
                "%s,%s%s%s%s%s", g_pending[i].path,
                g_pending[i].encrypted ? "encrypted" : "plain",
                kageant_confirm_token(g_pending[i].confirm),
                kageant_autoenc_token(g_pending[i].autoenc, aebuf, sizeof(aebuf)),
                g_pending[i].fp[0] ? "," : "",
                g_pending[i].fp[0] ? g_pending[i].fp : "");
            total += strlen(entries[g_nloaded + i]) + 1;
        }
        buf = snewn(total, char); p = buf;
        for (i = 0; i < nent; i++) {
            size_t L = strlen(entries[i]) + 1;
            memcpy(p, entries[i], L); p += L; sfree(entries[i]);
        }
        *p = '\0';
        sfree(entries);
        /* the agent's key (kitty_globalsettings.c), the reason in
         * GetLastError() when not stored */
        if (kitty_settings_reg_set(KS_HIVE_FIXED, KAGEANT_REG_KEYS,
                                   REG_MULTI_SZ, buf, (DWORD)total) != 1)
            ok = 0;
        sfree(buf);
    }
    return ok;
}

/* Best-effort "does this key need a passphrase" for the copy warning. */
static int kageant_key_needs_pass(const char *abspath)
{
    Filename *pf = filename_from_str(abspath);
    char *cmt = NULL;
    int kt = key_type(pf), needs = 1;
    if (kt == SSH_KEYTYPE_SSH2) needs = ppk_encrypted_f(pf, &cmt);
    else if (kt == SSH_KEYTYPE_SSH1) needs = rsa1_encrypted_f(pf, &cmt);
    else if (pageant_sk_keyfile_pub(pf, NULL))   /* a security key's file */
        needs = import_encrypted(pf, kt, &cmt);
    sfree(cmt);
    filename_free(pf);
    return needs;
}

/* One row per key that is (or was) decrypted, or carries its own value.
 * last_use = 0 means "not decrypted as far as we know": the stamp is set
 * when the key is first SEEN decrypted (kageant_idle_seen, from the tick)
 * and on every signature, and cleared when it re-encrypts. */
typedef struct { strbuf *blob; ULONGLONG last_use; int own; } KageantIdle;
static KageantIdle *g_idle = NULL;
static int g_nidle = 0, g_idle_cap = 0;

static int kageant_idle_find(ptrlen blob, int create)
{
    int i;
    for (i = 0; i < g_nidle; i++)
        if (g_idle[i].blob->len == blob.len &&
            !memcmp(g_idle[i].blob->s, blob.ptr, blob.len))
            return i;
    if (!create) return -1;
    if (g_nidle >= g_idle_cap) {
        g_idle_cap = g_idle_cap ? g_idle_cap * 2 : 8;
        g_idle = sresize(g_idle, g_idle_cap, KageantIdle);
    }
    g_idle[g_nidle].blob = strbuf_dup(blob);
    g_idle[g_nidle].last_use = 0;
    g_idle[g_nidle].own = -1;
    return g_nidle++;
}

void kageant_idle_note_use(ptrlen blob)
{
    int i = kageant_idle_find(blob, 1);
    g_idle[i].last_use = kitty_tick_count64();
    if (!g_idle[i].last_use) g_idle[i].last_use = 1;
}

int kageant_idle_get_key(ptrlen blob)
{
    int i = kageant_idle_find(blob, 0);
    return i < 0 ? -1 : g_idle[i].own;
}

void kageant_idle_set_key(ptrlen blob, int value)
{
    int i = kageant_idle_find(blob, 1);
    g_idle[i].own = value < 0 ? -1 : kageant_autoenc_clamp(value);
    if (kageant_tick_arm_hook)
        kageant_tick_arm_hook();           /* a key on the idle list: tick */
}

int kageant_idle_effective(ptrlen blob)
{
    int mode = kageant_autoenc_mode();
    int i = kageant_idle_find(blob, 0);
    int own = i < 0 ? -1 : g_idle[i].own;
    if (mode == 2) return kageant_autoenc_seconds();     /* enforced */
    if (own >= 0) return own;                             /* the key's own */
    return mode == 1 ? kageant_autoenc_seconds() : 0;     /* default / off */
}

int kageant_idle_remaining(ptrlen blob, unsigned *remaining_seconds)
{
    int i = kageant_idle_find(blob, 0);
    int secs;
    ULONGLONG gone;
    if (i < 0 || !g_idle[i].last_use)
        return 0;                       /* not decrypted as far as we know */
    secs = kageant_idle_effective(blob);
    if (secs <= 0)
        return 0;
    if (secs == KAGEANT_AUTOENC_USE)
        return 2;
    gone = (kitty_tick_count64() - g_idle[i].last_use) / 1000;
    *remaining_seconds = gone >= (ULONGLONG)secs ? 0 : (unsigned)(secs - gone);
    return 1;
}

/* The 1-second heartbeat: a key whose last use is older than its effective
 * idle time goes back to encrypted (the core keeps the encrypted copy in
 * memory, so this costs no file access); "use" means at the next tick after
 * a signature. A key the core cannot re-encrypt (no encrypted copy, SSH-1)
 * simply stays as it is, and its stamp is cleared so it is not retried
 * every second. */
/* A key that is decrypted and has no stamp yet just BECAME decrypted (loaded
 * in the clear, or its passphrase was entered): the clock starts now, not at
 * its first signature - a key that is unlocked and then never used must lock
 * too. Seen within one tick of the decryption. */
static void kageant_idle_seen(ptrlen blob, void *ctx)
{
    int i = kageant_idle_find(blob, 1);
    (void)ctx;
    if (!g_idle[i].last_use) {
        g_idle[i].last_use = kitty_tick_count64();
        if (!g_idle[i].last_use) g_idle[i].last_use = 1;
    }
}

int kageant_idle_tick(void)
{
    ULONGLONG now = kitty_tick_count64();
    int i, n = 0;
    pageant_foreach_decrypted_reencryptable(kageant_idle_seen, NULL);
    for (i = 0; i < g_nidle; i++) {
        int secs;
        if (!g_idle[i].last_use) continue;
        secs = kageant_idle_effective(ptrlen_from_strbuf(g_idle[i].blob));
        if (secs <= 0) continue;
        if (secs != KAGEANT_AUTOENC_USE &&
            now - g_idle[i].last_use < (ULONGLONG)secs * 1000)
            continue;
        /* An unlock reserved for the process that requested it (its request died
         * before the passphrase came, hknet/KiTTY#66): left alone until
         * that process has used it or the reservation has expired. */
        if (pageant_key_reserved_by_blob(ptrlen_from_strbuf(g_idle[i].blob)))
            continue;
        /* Refused (a sign request is pending on the key): keep the entry
         * and try again next tick. */
        if (pageant_reencrypt_ssh2_key_by_blob(ptrlen_from_strbuf(g_idle[i].blob))) {
            kageant_audit_keyset("reencrypt",
                                 ptrlen_from_strbuf(g_idle[i].blob),
                                 "done", "idle");
            g_idle[i].last_use = 0;
            n++;
        }
    }
    return n;
}

extern void (*kageant_keysigned_hook)(ptrlen pubblob);   /* pageant.c */
/* An unlock with no request left waiting is reserved for its asker only for
 * keys re-encrypted right after each use (hknet/KiTTY#66): a key with a time
 * stays usable for that time anyway, as before. */
static bool kageant_idle_reserve(ptrlen blob)
{
    return kageant_idle_effective(blob) == KAGEANT_AUTOENC_USE;
}
void kageant_idle_install(void)
{
    kageant_keysigned_hook = kageant_idle_note_use;
    kageant_unlock_reserve_hook = kageant_idle_reserve;
}

/* The stored-entry token for a per-key value:
 * ",autoencrypt=<seconds|immediately|off>" ("use" is still read), "" for
 * "agent default". The ONLY writer, like kageant_confirm_token. */
static const char *kageant_autoenc_token(int value, char *buf, size_t len)
{
    if (value < 0) return "";
    if (value == KAGEANT_AUTOENC_USE) snprintf(buf, len, ",autoencrypt=immediately");
    else snprintf(buf, len, ",autoencrypt=%d", value);
    return buf;
}
static int kageant_autoenc_of_loaded(int li);
static void kageant_apply_autoenc_by_path(const char *abspath, int value);

/*
 * ---- key identity: the fingerprint stored beside each startup entry --------
 *
 * A startup entry is a PATH, and a path shows nothing about what is at the end
 * of it. Storing the key's fingerprint alongside buys three things:
 *
 *  - a key file that has been REPLACED is noticed. Swapped on a stick,
 *    overwritten by an old backup, a copy that is not yours: without this it
 *    loads silently and you go on believing you are using the key you put
 *    there.
 *  - a key whose file is currently unreachable can still be identified, so
 *    removing it in View Keys can drop those entries too.
 *  - messages can name a key rather than only a path.
 *
 * Stored as an extra comma-separated token: "path[,encrypted][,SHA256:...]".
 * Entries written by older versions have none; such an entry is not loaded
 * ("unverified") until the user accepts it in the key list.
 */
/* Is this an SSH-2 public blob (a known algorithm name first)? Otherwise it is
 * an SSH-1 one: that starts with a 32-bit bit count, which read as a string
 * length always runs past the end of the blob. */
static int kageant_blob_is_ssh2(strbuf *blob)
{
    BinarySource src[1];
    ptrlen alg;
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(blob));
    alg = get_string(src);
    return !get_err(src) && find_pubkey_alg_len(alg) != NULL;
}

/*
 * SHA256 fingerprint of an SSH-1 key, in the same "SHA256:<base64, no padding>"
 * form as the SSH-2 ones. PuTTY has only an MD5 one for SSH-1
 * (rsa_ssh1_fingerprint); this hashes the SAME preimage with SHA-256 - modulus
 * then exponent, each big-endian in its minimum number of bytes, no length
 * fields - which is also what OpenSSH hashed for its RSA1 SHA256 fingerprints.
 * Both sides of the comparison come through here: the entry's recorded value
 * (from the file at save time) and the key just loaded (its blob from the
 * file it was added from), so they are computed identically by construction.
 */
static char *kageant_fp_of_ssh1_blob(strbuf *blob)
{
    RSAKey rkey;
    BinarySource src[1];
    unsigned char digest[32];
    ssh_hash *h;
    strbuf *sb;
    unsigned i;

    memset(&rkey, 0, sizeof(rkey));
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(blob));
    get_rsa_ssh1_pub(src, &rkey, RSA_SSH1_EXPONENT_FIRST);
    if (get_err(src) || get_avail(src) || !rkey.modulus || !rkey.exponent) {
        freersakey(&rkey);
        return NULL;
    }
    h = ssh_hash_new(&ssh_sha256);
    for (size_t k = (mp_get_nbits(rkey.modulus) + 7) / 8; k-- > 0 ;)
        put_byte(h, mp_get_byte(rkey.modulus, k));
    for (size_t k = (mp_get_nbits(rkey.exponent) + 7) / 8; k-- > 0 ;)
        put_byte(h, mp_get_byte(rkey.exponent, k));
    ssh_hash_final(h, digest);
    freersakey(&rkey);

    sb = strbuf_new();
    put_dataz(sb, "SHA256:");
    for (i = 0; i < 32; i += 3) {
        char buf[5];
        unsigned len = 32 - i;
        if (len > 3)
            len = 3;
        base64_encode_atom(digest + i, len, buf);
        put_data(sb, buf, 4);
    }
    strbuf_chomp(sb, '=');
    smemclr(digest, sizeof(digest));
    return strbuf_to_str(sb);
}

static char *kageant_fp_of_blob(strbuf *blob)
{
    char *full, *bare;
    if (!blob || !blob->len)
        return NULL;
    if (!kageant_blob_is_ssh2(blob))
        return kageant_fp_of_ssh1_blob(blob);
    full = ssh2_fingerprint_blob(ptrlen_from_strbuf(blob), SSH_FPTYPE_SHA256);
    if (!full)
        return NULL;
    /* ssh2_fingerprint_blob gives "ssh-rsa 4096 SHA256:...." - algorithm and
     * bit count included. Only the hash goes into the stored entry: the rest is
     * derivable from the key and, being full of spaces, makes the entry harder
     * to read and to parse back. */
    bare = strstr(full, "SHA256:");
    if (!bare)
        return full;
    bare = dupstr(bare);
    sfree(full);
    return bare;
}

/*
 * Read a key file's PUBLIC blob. No passphrase involved - the public half of a
 * .ppk is not encrypted, nor is that of an SSH-1 key file - and it is the only
 * thing that identifies the key to the agent afterwards, when the file may be
 * gone. An SSH-1 file gives the exponent-first SSH-1 blob, the same bytes the
 * agent itself keys that key by (makeblob1 in pageant.c).
 *
 * Returned as a malloc'd strbuf the caller frees, or NULL if the file cannot be
 * read as a key.
 */
/* comment_out, when not NULL: the key's comment, to be freed with sfree.
 * NULL when there is no blob. */
static strbuf *kageant_pubblob_comment(const char *path, char **comment_out)
{
    Filename *fn = filename_from_str(path);
    strbuf *blob = strbuf_new();
    char *alg = NULL, *comment = NULL;
    const char *error = NULL;
    bool ok;
    if (comment_out)
        *comment_out = NULL;
    if (key_type(fn) == SSH_KEYTYPE_SSH1)
        ok = rsa1_loadpub_f(fn, BinarySink_UPCAST(blob), &comment, &error) == 1;
    else if (pageant_sk_keyfile_pub(fn, BinarySink_UPCAST(blob)))
        ok = true;   /* a security key's OpenSSH file: its comment is in
                      * the part a passphrase may protect, so none here */
    else
        ok = ppk_loadpub_f(fn, &alg, BinarySink_UPCAST(blob), &comment, &error);
    filename_free(fn);
    sfree(alg);
    if (!ok) {
        sfree(comment);
        strbuf_free(blob);
        return NULL;
    }
    if (comment_out)
        *comment_out = comment;
    else
        sfree(comment);
    return blob;
}

static strbuf *kageant_pubblob(const char *path)
{
    return kageant_pubblob_comment(path, NULL);
}

/*
 * Drop from the agent every key that came from media which is no longer there.
 *
 * NOTHING is deleted from disk, and nothing is deleted by list position: each
 * key is identified by the public blob captured when it loaded, so a key list
 * that has been changed by a client in the meantime cannot make us unload the
 * wrong one. Each unloaded key goes back on the pending list, so plugging the
 * media in again brings it back.
 */
void kageant_media_gone(void)
{
    int i;
    if (!kageant_unload_on_remove())
        return;

    for (i = 0; i < g_nloaded; i++) {
        int j, still_backed = 0;

        if (GetFileAttributesA(g_loaded_keypaths[i]) != INVALID_FILE_ATTRIBUTES)
            continue;                          /* its file is still reachable */
        if (i >= g_nblobs || !g_loaded_blobs[i])
            continue;                          /* never identified: leave alone */

        /*
         * The AGENT holds one key, however many files it came from. If the same
         * key is also loaded from a file that is still reachable - the same key
         * kept on a stick AND on the local disk - then unloading it because the
         * stick has gone takes away a key the user still has: unplugging
         * cost a key that was equally available locally.
         */
        for (j = 0; j < g_nloaded && !still_backed; j++) {
            if (j == i || j >= g_nblobs || !g_loaded_blobs[j])
                continue;
            if (g_loaded_blobs[j]->len == g_loaded_blobs[i]->len &&
                !memcmp(g_loaded_blobs[j]->s, g_loaded_blobs[i]->s,
                        g_loaded_blobs[i]->len) &&
                GetFileAttributesA(g_loaded_keypaths[j]) !=
                    INVALID_FILE_ATTRIBUTES)
                still_backed = 1;
        }
        if (still_backed)
            continue;

        /* the record's fp and comment first: the comment is read from the
         * agent */
        char *gfp = kageant_record_fp_of_blob(
            ptrlen_from_strbuf(g_loaded_blobs[i]));
        char *gcm = pageant_key_comment_by_blob(
            ptrlen_from_strbuf(g_loaded_blobs[i]));
        bool gone = pageant_delete_ssh2_key_by_blob(
            ptrlen_from_strbuf(g_loaded_blobs[i]));
        if (gone)
            kageant_audit_use("remove", gfp, gcm, "done", "device-removal", 0);
        sfree(gfp);
        sfree(gcm);
        if (gone) {
            /* Back onto the pending list, at the position it held, so its place
             * in the offer order survives the round trip - the order decides
             * which keys a server tries first, and a wrong key costs
             * one of the attempts before a lockout. */
            kageant_note_pending(g_loaded_keypaths[i], g_loaded_encrypted[i], i);
            if (g_npending > 0) {
                g_pending[g_npending - 1].confirm = kageant_confirm_of_loaded(i);
                /*
                 * And the fingerprint of the key we are unloading - WE KNOW IT,
                 * it is the blob we just deleted by. Without this the entry goes
                 * back with nothing recorded. The retry used to load whatever
                 * was at that path then: unplug, swap the file, plug in, and
                 * the swap was accepted and its fingerprint adopted. (Now such
                 * an entry is refused as "unverified" - still wrong for a key
                 * we know: the user would be asked to accept their own key.)
                 *
                 * Seen on a real stick. It survived testing
                 * because pending entries have two origins and only the other
                 * one - the stored startup list - was ever exercised; that one
                 * carries a fingerprint, so the check looked complete.
                 */
                char *fp = kageant_fp_of_blob(g_loaded_blobs[i]);
                if (fp) {
                    kageant_pkey_set(&g_pending[g_npending - 1].fp, fp);
                    sfree(fp);
                }
            }

            /* And out of the loaded list, or the next save would write it twice
             * - once as loaded, once as pending. */
            sfree(g_loaded_keypaths[i]);
            if (g_loaded_blobs[i]) strbuf_free(g_loaded_blobs[i]);
            for (j = i; j < g_nloaded - 1; j++) {
                g_loaded_keypaths[j] = g_loaded_keypaths[j + 1];
                g_loaded_encrypted[j] = g_loaded_encrypted[j + 1];
                g_loaded_blobs[j] = g_loaded_blobs[j + 1];
            }
            g_nloaded--;
            g_nblobs = g_nloaded;
            i--;                               /* re-examine this slot */
        }
    }
}

/*
 * A key has been removed from the agent by hand: forget every file that
 * provided it, and write the startup list out.
 *
 * Removing a key in the View Keys window used to leave the startup list alone,
 * which is only ever saved when a key is ADDED. So the key came back at the
 * next start, and nothing in the UI could stop it - the list is not editable
 * anywhere else.
 *
 * By blob, and ALL matching entries: the same key can be loaded from more than
 * one file (a copy on a stick and a copy on the disk), the agent holds it once,
 * and leaving either path behind would bring it back.
 */
void kageant_forget_loaded_by_blob(ptrlen blob)
{
    int i, j, removed = 0;

    for (i = 0; i < g_nloaded; i++) {
        if (i >= g_nblobs || !g_loaded_blobs[i])
            continue;
        if (g_loaded_blobs[i]->len != blob.len ||
            memcmp(g_loaded_blobs[i]->s, blob.ptr, blob.len))
            continue;

        sfree(g_loaded_keypaths[i]);
        strbuf_free(g_loaded_blobs[i]);
        for (j = i; j < g_nloaded - 1; j++) {
            g_loaded_keypaths[j] = g_loaded_keypaths[j + 1];
            g_loaded_encrypted[j] = g_loaded_encrypted[j + 1];
            g_loaded_blobs[j] = g_loaded_blobs[j + 1];
        }
        g_nloaded--;
        g_nblobs = g_nloaded;
        removed = 1;
        i--;
    }

    /*
     * Pending entries too, matched on the stored fingerprint.
     *
     * These are paths whose file is not readable right now, so there is nothing
     * to compute a blob from - but the entry remembers which key it is, which
     * is exactly what that fingerprint is for. Without this, removing a key
     * that also lives on a stick meant plugging the stick in loaded it straight
     * back.
     */
    {
        char *fp = NULL;
        for (i = 0; i < g_npending; i++) {
            if (!g_pending[i].fp[0])
                continue;               /* entry predates fingerprints */
            if (!fp) {
                strbuf *b = strbuf_new();
                put_datapl(b, blob);
                fp = kageant_fp_of_blob(b);
                strbuf_free(b);
                if (!fp)
                    break;
            }
            if (strcmp(g_pending[i].fp, fp))
                continue;
            kageant_pending_free(&g_pending[i]);
            for (j = i; j < g_npending - 1; j++)
                g_pending[j] = g_pending[j + 1];
            g_npending--;
            removed = 1;
            i--;
        }
        sfree(fp);
    }

    if (removed && kageant_startup_active())
        kageant_save_startup_keys();
    /* KiTTY: removing a key can take a HELD-BACK entry with it (they are
     * matched on the stored fingerprint above), so the tooltip's warning line
     * may no longer be true. */
    if (removed)
        kageant_refresh_tray_tip();

    /*
     * Prune the saved offer order too. It is rebuilt from the keys the agent
     * holds now, and the key has already been deleted by the caller, so this
     * drops its fingerprint.
     *
     * Unconditionally, not only when an entry was removed: the agent's key list
     * has changed either way. A stale fingerprint left in the order is not
     * inert - if that key is ever loaded again it takes the old position back,
     * which is a surprise, and position is what decides the sequence keys are
     * offered to a server in.
     */
    kageant_save_key_order();
}

/*
 * Does the key at `path` still match the fingerprint stored for it?
 *
 * Returns 1 to go ahead (matched, or nothing stored to compare, or the user
 * accepted the new key), 0 to skip this entry. On acceptance *adopt is set, and
 * the caller records the new fingerprint.
 *
 * The prompt has to offer accepting PERMANENTLY, because a legitimate key
 * rotation looks exactly like a swapped file. A warning that can only be
 * dismissed and will return at every start is one people learn to click
 * through, which is worse than not warning at all.
 */
/*
 * Is the key we are now holding for `path` the one recorded for it?
 *
 * This is the ONLY fingerprint comparison on the load paths, and it is made
 * against what the agent actually ended up with rather than against the file.
 *
 * It used to be the other way round - inspect the file, then hand the same
 * PATH to the loader, which opened it a second time. That was not a design;
 * it fell out of bolting a check onto PuTTY's loader, whose entry point takes
 * a filename (pageant_add_keyfile) and not a key we already parsed. Two reads
 * of a file whose contents are not ours between them is exactly the hole this
 * check exists to close: read once as the right key, once as another.
 *
 * Loading before checking is safe here because agent requests are answered on
 * this same thread - the WM_COPYDATA subthread only signals an event, and both
 * it and the named pipe are dispatched from the main event loop - so nothing
 * can make the agent sign anything while this function is running.
 *
 * Returns 1 if the key matches, or if there is nothing recorded to compare
 * against; 0 if it does not, in which case the key has been taken back out of
 * the agent before returning. The stored ENTRY is deliberately left alone: the
 * user's configuration is not something a swapped file gets to edit.
 */
static int kageant_verify_loaded(const char *path, const char *stored)
{
    int i, j, same, still_backed = 0;
    char *fp;

    if (!stored || !*stored)
        return 1;                     /* nothing recorded to compare against */

    for (i = g_nloaded - 1; i >= 0; i--)          /* the newest one wins */
        if (!stricmp(g_loaded_keypaths[i], path))
            break;
    if (i < 0 || i >= g_nblobs || !g_loaded_blobs[i])
        return 1;                     /* never identified: nothing to check */

    fp = kageant_fp_of_blob(g_loaded_blobs[i]);
    if (!fp)
        return 1;
    same = !strcmp(fp, stored);
    sfree(fp);
    if (same)
        return 1;

    /*
     * Does another tracked file provide this same key? Then the agent's copy is
     * not ours to remove: a file that has been swapped for a copy of some OTHER
     * key the user legitimately loaded would otherwise take that key away - a
     * swap turning into a way to unload keys. Drop our own tracking of this
     * path only, and let the entry be marked instead.
     */
    for (j = 0; j < g_nloaded && !still_backed; j++) {
        if (j == i || j >= g_nblobs || !g_loaded_blobs[j])
            continue;
        if (g_loaded_blobs[j]->len == g_loaded_blobs[i]->len &&
            !memcmp(g_loaded_blobs[j]->s, g_loaded_blobs[i]->s,
                    g_loaded_blobs[i]->len))
            still_backed = 1;
    }

    /*
     * Out of the agent first, then out of our own lists - in that order,
     * because the delete reads the blob we are about to free.
     */
    if (!still_backed) {
        if (kageant_blob_is_ssh2(g_loaded_blobs[i]))
            pageant_delete_ssh2_key_by_blob(ptrlen_from_strbuf(g_loaded_blobs[i]));
        else
            pageant_delete_ssh1_key_by_blob(ptrlen_from_strbuf(g_loaded_blobs[i]));
    }

    sfree(g_loaded_keypaths[i]);
    strbuf_free(g_loaded_blobs[i]);
    for (j = i; j < g_nloaded - 1; j++) {
        g_loaded_keypaths[j] = g_loaded_keypaths[j + 1];
        g_loaded_encrypted[j] = g_loaded_encrypted[j + 1];
        g_loaded_blobs[j] = g_loaded_blobs[j + 1];
    }
    g_nloaded--;
    g_nblobs = g_nloaded;
    return 0;
}

/*
 * Can this key be added in deferred (still-encrypted) form?
 *
 * SSH-1 keys cannot: the agent's add-encrypted extension is SSH-2 only, and
 * requesting it fails the whole add with "Can't add SSH-1 keys in encrypted
 * form" (pageant.c). Anything that loads deferred-by-default therefore has to
 * check first, or an SSH-1 key never loads at all and the user gets an
 * error box showing a file that is perfectly fine.
 */
static int kageant_can_defer(const char *path)
{
    Filename *fn = filename_from_str(path);
    int type = key_type(fn);
    /* KiTTY: nor a security key's OpenSSH file - the deferred form is a PPK
     * one, and the file keeps no secret to hold back */
    bool sk = pageant_sk_keyfile_pub(fn, NULL);
    filename_free(fn);
    return type != SSH_KEYTYPE_SSH1 && !sk;
}

/*
 * Load one startup entry and keep it only if it is the key we recorded.
 *
 * Deferred FIRST, always, whatever the entry holds: a deferred add prompts for
 * nothing, so the fingerprint is checked before anyone is invited to type a
 * passphrase at a file that may have been swapped. Only once it is the right
 * key does an entry stored as "decrypt at load" get decrypted - which re-reads
 * the file, so the result is checked again.
 *
 * There is no dialog on this path any more. It used to raise a modal yes/no at
 * startup where "Yes" adopted the new fingerprint - one click, made while
 * logging in and looking at something else, permanently ratified a key swap.
 * Consent for a changed key now happens in the key list, deliberately, on a row
 * the user went and opened.
 *
 * Returns 1 loaded and verified, 0 the file held a DIFFERENT key, -1 nothing
 * could be loaded from it at all.
 */
/* Audit one on-disk key-load outcome. enc reports what protects the FILE
 * (password/blank) - the field the Hello/smartcard wraps will extend. */
static void kageant_audit_load(const char *ev, const char *path,
                               const char *result)
{
    Filename *fn = filename_from_str(path);
    char *cmt = NULL;
    int enc = pageant_sk_keyfile_pub(fn, NULL) ?
        import_encrypted(fn, SSH_KEYTYPE_OPENSSH_NEW, &cmt) :
        ppk_encrypted_f(fn, &cmt);
    filename_free(fn);
    sfree(cmt);
    kitty_audit(ev, "path", path, "result", result,
                "enc", enc ? "password" : "blank", (const char *)NULL);
}

static int kageant_load_startup_entry(const char *path, int encrypted,
                                      const char *fp)
{
    Filename *fn;
    int before = g_nloaded;
    int defer = kageant_can_defer(path);

    /* An SSH-1 key cannot be added deferred, so loading it may ask for its
     * passphrase. Check the file's public half first: a swapped SSH-1 file is
     * refused before anyone is invited to type a passphrase at it. (The check
     * after the load still runs - the file can change in between.) */
    if (!defer && fp && *fp) {
        char *now = kageant_fp_of_file(path);
        int differs = now && strcmp(now, fp);
        sfree(now);
        if (differs) {
            kageant_audit_load("loadkey", path, "fp-refused");
            return 0;
        }
    }

    fn = filename_from_str(path);
    win_add_keyfile(fn, defer ? true : false);  /* deferred: no prompt */
    filename_free(fn);
    if (g_nloaded == before) {
        kageant_audit_load("loadkey", path, "failed");
        return -1;                             /* would not load at all */
    }
    if (!kageant_verify_loaded(path, fp)) {
        kageant_audit_load("loadkey", path, "fp-refused");
        return 0;                              /* not our key; already removed */
    }

    if (!encrypted && defer) {
        /* The entry wants it decrypted now. That goes through the file again
         * (the same path the key list's Decrypt button uses), so check what we
         * are holding once more afterwards. */
        fn = filename_from_str(path);
        win_add_keyfile(fn, false);
        filename_free(fn);
        if (!kageant_verify_loaded(path, fp)) {
            kageant_audit_load("loadkey", path, "fp-refused");
            return 0;
        }
    }
    kageant_audit_load("loadkey", path, "loaded");

    /*
     * Put the recorded load mode back. The deferred add above tracked this key
     * as ",encrypted", and the startup list is saved from that in-memory state
     * - so without this, loading a ",plain" entry rewrote it as deferred, and
     * the next save made that permanent. The retry path has the same guard for
     * the same reason (caught by
     * the harness asserting what ended up in the registry).
     */
    {
        int j;
        for (j = 0; j < g_nloaded; j++)
            if (!stricmp(g_loaded_keypaths[j], path))
                g_loaded_encrypted[j] = encrypted;
    }
    return 1;
}

/*
 * Which file did this key come from? Answered by the public blob, so it works
 * for a key however it was added, and returns NULL when the key was added by
 * some other client and we never saw a file for it.
 *
 * The returned string belongs to the tracking list - copy it if you need to
 * keep it.
 */
char *kageant_paths_of_blob(ptrlen blob)
{
    strbuf *out = strbuf_new();
    char *fp = NULL;
    int i, n = 0;

    /* Every file we loaded this key from - ALL of them, because the same key
     * in two places is exactly the case where "which file?" is worth asking:
     * a copy on a stick and a copy on the disk are one key to the agent. */
    for (i = 0; i < g_nloaded && i < g_nblobs; i++) {
        if (!g_loaded_blobs[i])
            continue;
        if (g_loaded_blobs[i]->len == blob.len &&
            !memcmp(g_loaded_blobs[i]->s, blob.ptr, blob.len)) {
            if (n++) put_dataz(out, "\n    ");
            put_dataz(out, g_loaded_keypaths[i]);
        }
    }

    /*
     * And the entries whose file is not reachable, matched on the fingerprint
     * they remember - the stick is out, the key is still in the agent, and
     * showing the file it belongs to is the whole point of the question.
     */
    {
        strbuf *b = strbuf_new();
        put_datapl(b, blob);
        fp = kageant_fp_of_blob(b);
        strbuf_free(b);
    }
    if (fp) {
        for (i = 0; i < g_npending; i++) {
            if (g_pending[i].fp[0] && !strcmp(g_pending[i].fp, fp)) {
                if (n++) put_dataz(out, "\n    ");
                put_dataz(out, g_pending[i].path);
                put_dataz(out, KT_KA_PATH_NOT_REACHABLE);
            }
        }
        sfree(fp);
    }

    if (!n) {
        strbuf_free(out);
        return NULL;
    }
    return strbuf_to_str(out);
}

/* KiTTY: the first tracked file path for this blob, as a plain path with no
 * annotations - for feeding back into win_add_keyfile ("Load key now" on a
 * deferred key). NULL when the key was added by another program. */
char *kageant_file_of_blob(ptrlen blob)
{
    for (int i = 0; i < g_nloaded && i < g_nblobs; i++) {
        if (!g_loaded_blobs[i])
            continue;
        if (g_loaded_blobs[i]->len == blob.len &&
            !memcmp(g_loaded_blobs[i]->s, blob.ptr, blob.len))
            return dupstr(g_loaded_keypaths[i]);
    }
    return NULL;
}

/*
 * Remember a startup key whose file was not there, so a device event can try it
 * again. Silently full at 64: past that, something is wrong with the list
 * rather than with the media.
 *
 * WARNING: THE FINGERPRINT IS CLEARED HERE and every caller must set it unless it
 * genuinely has none. An entry with no fingerprint is never loaded on its own:
 * whenever its file is there it is refused as "unverified" until the user
 * accepts it in the key list (an entry written by a version that did not
 * record one; any key loaded once since 0.84.1.74 has one).
 *
 * Pending entries have two origins:
 *   - the stored startup list, where an old entry may legitimately have none;
 *   - a key being UNLOADED because its media went away (kageant_media_gone),
 *     where the fingerprint is known and MUST be carried over.
 * The second one shipped without it, which turned unplug-swap-replug into an
 * accepted swap. If a third producer appears, it belongs in this list.
 */
void kageant_note_pending(const char *path, int encrypted, int slot)
{
    int i;
    if (!path || !*path || g_npending >= (int)lenof(g_pending))
        return;
    for (i = 0; i < g_npending; i++)
        if (!stricmp(g_pending[i].path, path))
            return;
    /* fresh strings: the slot's old pointers are not this entry's */
    g_pending[g_npending].path = dupstr(path);
    g_pending[g_npending].encrypted = encrypted;
    g_pending[g_npending].confirm = 0;   /* callers set it when known */
    g_pending[g_npending].failed = 0;
    g_pending[g_npending].slot = slot;
    g_pending[g_npending].fp = dupstr("");  /* the array slot may be reused */
    g_pending[g_npending].mismatch = 0;  /* ditto - do not inherit a refusal */
    g_pending[g_npending].unverified = 0;     /* ditto */
    g_pending[g_npending].altpath = dupstr("");  /* ditto */
    g_npending++;
}

/*
 * Park a startup entry that was NOT loaded, with the reason.
 *
 * The entry stays in the user's configuration and gains a row in the key list:
 * a key that is refused has to be visible somewhere, or the only symptom is an
 * SSH login that stopped working.
 *
 * The reasons are kept apart, because only one of them is an accusation.
 * KAGEANT_PARK_MISMATCH means the file held a DIFFERENT key and needs the
 * user's consent to resolve; KAGEANT_PARK_UNVERIFIED means the file is there
 * but there is no fingerprint on record to check it by - it was never even
 * loaded - and needs the same consent; otherwise the file simply would not
 * load - the ordinary `failed` state, which must NOT be reported as "your key
 * was replaced". A stick still being scanned by a virus checker would
 * otherwise raise a swap alarm.
 */
enum { KAGEANT_PARK_FAILED, KAGEANT_PARK_MISMATCH, KAGEANT_PARK_UNVERIFIED };

/* Does the file hold a key we can read the identity of? An entry with no
 * fingerprint is "unverified" only then; a file that holds no readable key
 * goes on to the load, which reports it as failed. */
static int kageant_file_has_key(const char *path)
{
    char *fp = kageant_fp_of_file(path);
    if (!fp)
        return 0;
    sfree(fp);
    return 1;
}
static void kageant_park_unloaded(const char *path, int encrypted, int confirm,
                                  const char *fp, int reason)
{
    int n;
    kageant_note_pending(path, encrypted, g_nloaded + g_npending);
    if (g_npending <= 0)
        return;
    n = g_npending - 1;
    g_pending[n].confirm = confirm;
    g_pending[n].autoenc = -1;
    if (fp && *fp)
        kageant_pkey_set(&g_pending[n].fp, fp);
    g_pending[n].mismatch = (reason == KAGEANT_PARK_MISMATCH);
    g_pending[n].unverified = (reason == KAGEANT_PARK_UNVERIFIED);
    g_pending[n].failed = (reason == KAGEANT_PARK_FAILED);
}

/*
 * Try the pending keys again. Called when a device arrives, and from the key
 * list's "Retry unavailable keys" button.
 *
 * Loaded DEFERRED whatever the entry held: a deferred load never prompts for a
 * passphrase - it is wanted at first use - and a device event is no moment to
 * put a modal prompt in front of someone. The key coming back is silent; using
 * it prompts, as it would for any deferred key.
 *
 * manual means the user pressed the button, which changes three things:
 *
 *  - the [Agent] retrykeys setting no longer applies. That setting governs
 *    retrying by itself, and this is not by itself.
 *  - entries parked as "failed" are tried once more. Having just fixed the
 *    file is the reason to press the button.
 *  - the outcome is always reported, "nothing happened" included - see
 *    kageant_note_retry_result(). The automatic path deliberately reports only
 *    news; a button that can be pressed to no visible effect is a bug.
 *
 * The load stays deferred either way: a passphrase prompt raised out of a
 * button press is still a modal box appearing where nobody asked for one.
 */
/*
 * Retry mode (c), "From any drive letter": the stored path with
 * its drive letter replaced by a letter that JUST ARRIVED, if a file actually
 * exists there. One GetFileAttributes per pending key per arrived letter and
 * no enumeration - drives are never scanned, only the letter(s) the device
 * broadcast listed are tried. A UNC or relative path has no drive letter, so
 * the mode does not apply to it; the stored letter itself is skipped because
 * the stored-path probe already covers it.
 *
 * Returns the candidate path (sfree it) or NULL when nothing was found.
 */
static char *kageant_anydrive_probe(const KageantPendingKey *k,
                                    unsigned long arrived_mask)
{
    int bit;
    if (!(isalpha((unsigned char)k->path[0]) && k->path[1] == ':'))
        return NULL;
    for (bit = 0; bit < 26; bit++) {
        char *cand;
        if (!(arrived_mask & (1UL << bit)))
            continue;
        if (toupper((unsigned char)k->path[0]) == 'A' + bit)
            continue;
        cand = dupprintf("%c%s", 'A' + bit, k->path + 1);
        if (GetFileAttributesA(cand) != INVALID_FILE_ATTRIBUTES)
            return cand;
        sfree(cand);
    }
    return NULL;
}

static void kageant_retry_pending_pass(int manual, unsigned long arrived_mask)
{
    int i, w = 0, loaded_any = 0, rewrote_any = 0;
    int mismatch_new = 0, nofp_new = 0;
    int loaded_n = 0, refused_n = 0, absent_n = 0, broken_n = 0;
    int unverified_n = 0;
    int mode = kageant_retry_keys();
    char *altbuf = NULL;           /* this pass's new-drive candidate */
    /* the drive the loaded keys came from ("E:\"), for the arrival notice;
     * "" with none yet or more than one (arrived_mixed) */
    char arrived_drive[4] = "";
    int arrived_mixed = 0;

    if (!mode && !manual)
        return;
    if (!g_npending) {
        if (manual)
            kageant_note_retry_result(0, 0, 0, 0, 0);
        return;
    }
    if (manual)
        for (i = 0; i < g_npending; i++)
            g_pending[i].failed = 0;

    for (i = 0; i < g_npending; i++) {
        int before;
        const char *loadpath = g_pending[i].path;
        int on_new_drive = 0;

        sfree(altbuf);
        altbuf = NULL;

        if (g_pending[i].failed ||
            GetFileAttributesA(g_pending[i].path) == INVALID_FILE_ATTRIBUTES) {
            int absent = GetFileAttributesA(g_pending[i].path) ==
                         INVALID_FILE_ATTRIBUTES;
            /*
             * Not at its stored path. Mode (c): the same path on the drive
             * that just arrived. Only the AUTOMATIC pass gets here with a
             * mask - the manual button carries none, deliberately: a button
             * press supplies no evidence about which volume is which, so
             * manual retry stays a stored-path affair.
             */
            if (absent && !g_pending[i].failed &&
                mode == KAGEANT_RETRY_ANYDRIVE && arrived_mask &&
                (altbuf = kageant_anydrive_probe(&g_pending[i],
                                                 arrived_mask)) != NULL) {
                if (!g_pending[i].fp[0]) {
                    /*
                     * No recorded fingerprint, so nothing to admit this file
                     * by - REFUSED as "unverified", never adopted. Loading it
                     * would mean auto-loading a key we never recorded from
                     * media we picked ourselves. Where it was found is kept,
                     * so "Accept this key" can load it from there - the
                     * stored path itself stays as it is until then.
                     */
                    kageant_pkey_set(&g_pending[i].altpath, altbuf);
                    if (!g_pending[i].unverified) {
                        g_pending[i].unverified = 1;
                        nofp_new++;        /* announced once, not per message */
                        kageant_audit_load("loadkey", altbuf, "not-verified");
                    }
                    unverified_n++;
                    if (w != i) g_pending[w] = g_pending[i];
                    w++;
                    continue;
                }
                loadpath = altbuf;
                on_new_drive = 1;
                /* fall through into the load below */
            } else {
                /* Still not there, or there and broken. Either way it stays
                 * on the list: the list is also what keeps the entry in the
                 * saved startup keys, and a key must not vanish from a user's
                 * configuration because one load went wrong. */
                if (absent && g_pending[i].unverified &&
                    g_pending[i].altpath[0] &&
                    GetFileAttributesA(g_pending[i].altpath) !=
                        INVALID_FILE_ATTRIBUTES) {
                    /* still waiting on the new drive for the user's Accept */
                    unverified_n++;
                } else if (absent) {
                    /* nothing left to accept: plain "missing" again */
                    g_pending[i].unverified = 0;
                    kageant_pkey_set(&g_pending[i].altpath, "");
                    absent_n++;
                } else
                    broken_n++;
                if (w != i) g_pending[w] = g_pending[i];
                w++;
                continue;
            }
        }
        /*
         * Nothing recorded to check against: NOT loaded. The file is there,
         * but whatever it holds would become the key's identity unchecked -
         * the same hole a swap would use. It stays "unverified" until the
         * user accepts it in the key list; announced once per transition.
         */
        if (!g_pending[i].fp[0] && kageant_file_has_key(loadpath)) {
            kageant_pkey_set(&g_pending[i].altpath, "");   /* at its own path */
            if (!g_pending[i].unverified) {
                g_pending[i].unverified = 1;
                nofp_new++;
                kageant_audit_load("loadkey", loadpath, "not-verified");
            }
            unverified_n++;
            if (w != i) g_pending[w] = g_pending[i];
            w++;
            continue;
        }
        {
            Filename *fn = filename_from_str(loadpath);
            int j;
            before = g_nloaded;
            g_startup_loading = 1;             /* a failure now is a startup one */
            kitty_hello_batch_begin();  /* one gesture covers the batch */
            /* Deferred where that is possible - see kageant_can_defer. An
             * SSH-1 key added deferred is refused outright, so this path
             * used to fail every SSH-1 key on every device arrival. */
            win_add_keyfile(fn, kageant_can_defer(loadpath) ?
                                true : false);
            g_startup_loading = 0;
            kitty_hello_batch_end();
            filename_free(fn);

            /*
             * Is what we are now holding the key we recorded?
             *
             * This check used to run only at startup, which left the ONE place
             * a swap is easiest - removable media - as the one place nothing
             * was checked: a stick absent at login lands here, and whatever
             * file appeared at that path was loaded unverified.
             *
             * A mismatch does NOT prompt. A device arriving is no moment for a
             * dialog, and a fingerprint change is not something to wave away
             * with one click either. The key is put back out of the agent, the
             * entry is marked, and the user is notified - see
             * kageant_note_verify_problem().
             */
            if (g_nloaded != before &&
                !kageant_verify_loaded(loadpath, g_pending[i].fp)) {
                if (!g_pending[i].mismatch) {
                    g_pending[i].mismatch = 1;
                    mismatch_new++;        /* only a CHANGE is worth a notice */
                }
                refused_n++;               /* every pass, for the manual reply */
                if (w != i) g_pending[w] = g_pending[i];
                w++;
                continue;
            }
            g_pending[i].mismatch = 0;     /* it is the right key again */

            if (g_nloaded == before) {
                /* Did not load. Keep the entry, but stop trying it: the file is
                 * present and broken, the user has already been notified, and
                 * repeating the box at every device event would be its own
                 * annoyance. Restarting kageant tries again from scratch, and
                 * so does the key list's "Retry unavailable keys".
                 *
                 * Unless the broken file sat on a NEW drive: parking the entry
                 * then would also stop its stored path from being retried, over
                 * a file that is not even the recorded one. */
                if (!on_new_drive)
                    g_pending[i].failed = 1;
                broken_n++;
                if (w != i) g_pending[w] = g_pending[i];
                w++;
                continue;
            }

            /*
             * Only now, AFTER the fingerprint matched, does the entry's stored
             * path move to the new drive - never before, so a wrong-but-
             * plausible path can not end up written into the configuration.
             * The re-save below makes it stick, and the next start needs no
             * retry at all.
             */
            if (on_new_drive) {
                kageant_pkey_set(&g_pending[i].path, loadpath);
                rewrote_any = 1;
            }

            /*
             * Loading deferred is a decision about THIS moment - a device
             * arriving is no time to raise a passphrase prompt - not about how
             * the user wants this key added in future. Put the recorded
             * preference back to what the stored entry holds.
             *
             * Without this the deferred flag became permanent by accident: the
             * startup list is saved from the in-memory state, so the next time
             * any key was added by hand the whole list was written out with
             * this key now marked ",encrypted" - keys the
             * user had deliberately added un-deferred came back deferred a
             * session later.
             */
            for (j = 0; j < g_nloaded; j++)
                if (!stricmp(g_loaded_keypaths[j], g_pending[i].path))
                    g_loaded_encrypted[j] = g_pending[i].encrypted;
            if (g_pending[i].confirm)
                kageant_apply_confirm_by_path(g_pending[i].path,
                                              g_pending[i].confirm);
            if (g_pending[i].autoenc >= 0)
                kageant_apply_autoenc_by_path(g_pending[i].path,
                                              g_pending[i].autoenc);
            loaded_any = 1;
            loaded_n++;

            /* One record per key back in the agent (event 117): the key,
             * its file and what brought it back. The fingerprint as the
             * agent shows it, like every other agent record. */
            {
                char *cmt = NULL, *afp = NULL;
                strbuf *pb = kageant_pubblob_comment(loadpath, &cmt);
                if (pb)
                    afp = kageant_fp_of_blob(pb);
                kitty_audit("key-arrival", "fp", afp ? afp : "",
                            "comment", cmt ? cmt : "", "path", loadpath,
                            "trigger", manual ? "button" : "device-arrival",
                            (const char *)NULL);
                sfree(afp);
                sfree(cmt);
                if (pb)
                    strbuf_free(pb);
            }
            if (loadpath[0] && loadpath[1] == ':') {
                char d[4] = { loadpath[0], ':', '\\', '\0' };
                if (!arrived_drive[0] && !arrived_mixed)
                    memcpy(arrived_drive, d, sizeof(d));
                else if (stricmp(arrived_drive, d))
                    arrived_mixed = 1;
            } else
                arrived_mixed = 1;     /* a share: no drive letter to show */
        }
        /* Dropped from the list whether or not it loaded: if the file is there
         * and will not parse, retrying on every future device event only
         * repeats the failure. */
        kageant_pending_free(&g_pending[i]);
    }
    sfree(altbuf);
    g_npending = w;

    /*
     * A key that has just been re-added sits at the END of the agent's list,
     * which is the order keys are offered in - so a key the user had put first
     * comes back last, and the rest shift. Re-apply the saved offer order, the
     * same call the startup path makes once its keys are in.
     *
     * This matters beyond tidiness: each key offered that a server does not
     * want spends one of the attempts it allows before locking the account.
     */
    if (loaded_any)
        kageant_apply_saved_order();

    /* A path moved to a new drive: write the startup list out with the new
     * letter, so the next start finds the key without any retry. Only reached
     * after a fingerprint match - see above. */
    if (rewrote_any)
        kageant_save_startup_keys();

    /* One summary line per pass with anything to report - quiet passes
     * on an unrelated device arrival stay out of the log. */
    if (loaded_n || refused_n || broken_n || nofp_new || (manual && absent_n)) {
        char nums[4][12];
        snprintf(nums[0], sizeof(nums[0]), "%d", loaded_n);
        snprintf(nums[1], sizeof(nums[1]), "%d", refused_n);
        snprintf(nums[2], sizeof(nums[2]), "%d", absent_n);
        snprintf(nums[3], sizeof(nums[3]), "%d", broken_n);
        kitty_audit("retry", "trigger", manual ? "button" : "device-arrival",
                    "loaded", nums[0], "refused", nums[1],
                    "absent", nums[2], "broken", nums[3], (const char *)NULL);
    }

    if (manual) {
        kageant_note_retry_result(loaded_n, refused_n, absent_n, broken_n,
                                  unverified_n);
        /* an entry whose file turned up for this press is news too */
        if (nofp_new)
            kageant_note_verify_problem(0, nofp_new);
    } else {
        kageant_note_verify_problem(mismatch_new, nofp_new);
        kageant_note_key_arrival(loaded_n,
                                 arrived_mixed ? NULL : arrived_drive);
    }

    kageant_refresh_tray_tip();    /* the held-back set may have changed */
}

/*
 * The fingerprint of the file sitting at `path` right now, or NULL. Free it.
 * The key list uses it to show the user what a changed file actually holds
 * before they decide whether to accept it.
 */
char *kageant_fp_of_file(const char *path)
{
    strbuf *blob = kageant_pubblob(path);
    char *fp;
    if (!blob)
        return NULL;
    fp = kageant_fp_of_blob(blob);
    strbuf_free(blob);
    return fp;
}

char *kageant_record_fp_of_blob(ptrlen blob)
{
    strbuf *sb;
    char *fp = NULL;
    if (!blob.len)
        return NULL;
    sb = strbuf_dup(blob);
    if (kageant_blob_is_ssh2(sb)) {
        fp = ssh2_fingerprint_blob(blob, SSH_FPTYPE_SHA256);
    } else {
        RSAKey rkey;
        BinarySource src[1];
        memset(&rkey, 0, sizeof(rkey));
        BinarySource_BARE_INIT_PL(src, blob);
        get_rsa_ssh1_pub(src, &rkey, RSA_SSH1_EXPONENT_FIRST);
        rkey.comment = NULL;   /* bits and MD5 hash, no comment */
        if (!get_err(src) && rkey.modulus && rkey.exponent)
            fp = rsa_ssh1_fingerprint(&rkey);
        freersakey(&rkey);
    }
    strbuf_free(sb);
    return fp;
}

char *kageant_record_fp_of_file(const char *path)
{
    strbuf *blob = kageant_pubblob(path);
    char *fp;
    if (!blob)
        return NULL;
    fp = kageant_record_fp_of_blob(ptrlen_from_strbuf(blob));
    strbuf_free(blob);
    return fp;
}

void kageant_audit_keyset(const char *ev, ptrlen blob, const char *result,
                          const char *reason)
{
    char *fp = kageant_record_fp_of_blob(blob);
    char *comment = blob.len ? pageant_key_comment_by_blob(blob) : NULL;
    kageant_audit_use(ev, fp, comment, result, reason, 0);
    sfree(fp);
    sfree(comment);
}

void kageant_do_decrypt_audit(const char *fp, const char *comment,
                              const char *result, unsigned long pid)
{
    kageant_audit_decrypt(fp, comment, result, "first-use", pid);
}

/* index of the pending entry for this stored path, -1 if none */
static int kageant_pending_index(const char *path)
{
    int i;
    for (i = 0; i < g_npending; i++)
        if (!stricmp(g_pending[i].path, path))
            return i;
    return -1;
}

/* The file "Accept this key" loads for this entry: its recorded path, or for an
 * unverified entry whose recorded path is gone, where it turned up on a new
 * drive. NULL when the entry is not one Accept is offered for. Valid until the
 * pending list next changes - copy it. */
const char *kageant_pending_accept_file(const char *path)
{
    int i = kageant_pending_index(path);
    if (i < 0 || !(g_pending[i].mismatch || g_pending[i].unverified))
        return NULL;
    if (g_pending[i].unverified && g_pending[i].altpath[0] &&
        GetFileAttributesA(g_pending[i].path) == INVALID_FILE_ATTRIBUTES)
        return g_pending[i].altpath;
    return g_pending[i].path;
}

/*
 * The user has looked at a changed key - or an "unverified" one, which has no
 * fingerprint on record at all - in the key list and said yes to it.
 *
 * This is the ONLY way a new fingerprint is ever adopted. It replaces the
 * modal that used to appear during startup, where a single click - made while
 * logging in, with the dialog in front of whatever else was happening -
 * permanently accepted a swapped key file.
 *
 * The entry's stored fingerprint is only rewritten AFTER the key has loaded and
 * been verified against what was actually accepted, so a file that changes
 * again between the click and the load does not get ratified by it.
 *
 * An unverified entry found on a NEW drive is loaded from there, and the entry
 * moves to that path only now, with the key loaded: the save writes the loaded
 * key's path and fingerprint.
 *
 * Returns 1 if the key is now loaded and the entry updated, 0 otherwise.
 */
int kageant_accept_pending_key(const char *path)
{
    int i, v;
    char *actual;
    char *file;
    const char *af = kageant_pending_accept_file(path);

    if (!af)
        return 0;
    i = kageant_pending_index(path);
    file = dupstr(af);                /* the entry may change under the load */

    actual = kageant_fp_of_file(file);
    if (!actual) {
        sfree(file);
        return 0;                     /* cannot read it now: nothing to accept */
    }

    /* Load it and check we are holding what the user was shown. */
    v = kageant_load_startup_entry(file, g_pending[i].encrypted, actual);
    sfree(actual);
    if (v != 1) {
        sfree(file);
        return 0;
    }

    if (g_pending[i].confirm)
        kageant_apply_confirm_by_path(file, g_pending[i].confirm);
    if (g_pending[i].autoenc >= 0)
        kageant_apply_autoenc_by_path(file, g_pending[i].autoenc);

    /*
     * Off the pending list - the key is loaded now, so it belongs to the loaded
     * list instead, and saving writes its NEW fingerprint out from the key the
     * agent is holding. Spliced here rather than through kageant_drop_pending(),
     * which also deletes the stored entry: that would take the key out of the
     * user's startup list for the moment between the two writes, and this is an
     * acceptance, not a removal.
     */
    {
        int j;
        kageant_pending_free(&g_pending[i]);
        for (j = i; j < g_npending - 1; j++)
            g_pending[j] = g_pending[j + 1];
        g_npending--;
    }
    sfree(file);
    kageant_save_startup_keys();
    kageant_apply_saved_order();
    kageant_refresh_tray_tip();     /* one fewer key held back */
    return 1;
}

/*
 * The user has pointed a not-loaded startup entry at a file they chose - the
 * key details' "Locate..." button, offered only on a row whose recorded file
 * is ABSENT or UNPARSEABLE. Never on a mismatch or an unverified entry:
 * "Accept this key" owns those and is deliberately the only place a changed or
 * unrecorded key file can be ratified.
 *
 * The entry is rewritten IN PLACE - it keeps its slot in the offer order and
 * its confirm marker, which Remove + Add Key would both lose. An entry with a
 * recorded fingerprint accepts only a file holding THAT key; an entry with
 * none adopts the chosen file's fingerprint - the user picked this very file,
 * which is the same consent Add Key rests on.
 *
 * If the same key is recorded at several locations and ALL are unreachable,
 * they collapse into the one just chosen: there is no way to distinguish a
 * deliberate second location from the same key added off three different
 * sticks. Consequence accepted: a temporarily-down network share among them
 * is forgotten and would need a fresh Add Key.
 *
 * Returns 1 loaded and re-pointed, 0 the chosen file holds a DIFFERENT key
 * (refused, nothing changed), -1 nothing could be loaded from it at all.
 */
int kageant_locate_pending_key(const char *oldpath, const char *newpath)
{
    int i, j, v;
    char *fp;      /* a copy: the entry it came from leaves the list below */

    for (i = 0; i < g_npending; i++)
        if (!stricmp(g_pending[i].path, oldpath))
            break;
    if (i >= g_npending || g_pending[i].mismatch || g_pending[i].unverified)
        return -1;

    if (g_pending[i].fp[0]) {
        fp = dupstr(g_pending[i].fp);
    } else {
        /* Adopt what the chosen file holds; passing it through the loader's
         * verify step still catches the file changing between this read and
         * the load. */
        fp = kageant_fp_of_file(newpath);
        if (!fp)
            return -1;
    }

    v = kageant_load_startup_entry(newpath, g_pending[i].encrypted, fp);
    if (v != 1) {
        sfree(fp);
        return v;          /* 0 = a different key; -1 = would not load */
    }

    if (g_pending[i].confirm)
        kageant_apply_confirm_by_path(newpath, g_pending[i].confirm);
    if (g_pending[i].autoenc >= 0)
        kageant_apply_autoenc_by_path(newpath, g_pending[i].autoenc);

    /*
     * Off the pending list - and every other UNREACHABLE entry recording the
     * same key is removed too: the chosen location replaces them all. Spliced
     * by hand rather than through kageant_drop_pending() for the same reason
     * as the accept path - this is a re-pointing, not a removal, and the
     * stored entry must never blink out between two writes.
     */
    {
        int w = 0;
        for (j = 0; j < g_npending; j++) {
            int drop = (j == i) ||
                (g_pending[j].fp[0] && !strcmp(g_pending[j].fp, fp) &&
                 GetFileAttributesA(g_pending[j].path) ==
                     INVALID_FILE_ATTRIBUTES);
            if (!drop) {
                if (w != j) g_pending[w] = g_pending[j];
                w++;
            } else {
                kageant_pending_free(&g_pending[j]);
            }
        }
        g_npending = w;
    }
    sfree(fp);
    kageant_save_startup_keys();
    kageant_apply_saved_order();
    kageant_refresh_tray_tip();
    return 1;
}

/*
 * KiTTY: a client just requested our keys while we are holding one back.
 *
 * This is the moment a refused key actually costs something - the login that
 * is about to fail - rather than back when the stick was plugged in and the
 * balloon may have been missed. It is also the ONLY trigger available: a
 * refused key is not in the identity list, so no sign request ever
 * uses it.
 *
 * Rate-limited hard, because every SSH connection does this, as do scp, git and
 * any scripted plink - firing per request would be a balloon storm, and a
 * warning that appears constantly is one people learn to dismiss:
 *
 *  - once per held-back SET. The count is the set's identity; it changes when a
 *    key is refused or resolved, and only then does this re-arm.
 *  - never while the key list is open. The user is already looking at the
 *    answer.
 */
void kageant_do_identities_asked(unsigned long pid)
{
    /*
     * Held back = refused as a mismatch OR as "unverified". The set's identity
     * is the pair of counts, so a change in either re-arms the nudge.
     *
     * Wording: any mismatch in the set takes the mismatch sentence, counting
     * the mismatches only (that sentence is false for an unverified key);
     * unverified keys alone take the unverified sentences.
     */
    static int announced_for = -1;      /* set identity already announced */
    int mism = kageant_mismatch_count();
    int unv = kageant_unverified_count();
    int ident = mism * 256 + unv;
    char *text, *who = NULL;

    if (mism <= 0 && unv <= 0) {
        announced_for = -1;             /* nothing held back: re-arm */
        return;
    }
    if (ident == announced_for)
        return;                         /* same set, already reported once */
    if (!traywindow || kageant_keylist_open())
        return;

    if (pid) {
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
                               (DWORD)pid);
        if (h) {
            char *path = kitty_process_image_path_dup(h);
            if (path && path[0]) {
                const char *base = strrchr(path, '\\');
                who = dupprintf(" %s", base ? base + 1 : path);
            }
            sfree(path);
            CloseHandle(h);
        }
        if (!who)
            who = dupprintf(KT_KA_WHO_PROGRAM_FMT, pid);
    }
    if (!who)
        who = dupstr("");

    if (mism > 0)
        text = dupprintf(mism == 1 ?
                         KT_KA_HELD_BACK_ONE_FMT :
                         KT_KA_HELD_BACK_MANY_FMT,
                         who, mism);
    else if (unv == 1)
        text = dupprintf(KT_KA_HELD_BACK_UNVERIFIED_ONE_FMT, who);
    else
        text = dupprintf(KT_KA_HELD_BACK_UNVERIFIED_MANY_FMT, who, unv);

    kitty_notice_show(KT_KA_NOTICE_HELD_BACK, text,
                      KAGEANT_NOTICE_WARN, kageant_notice_seconds(12),
                      traywindow, KAGEANT_WM_NOTICE_CLICK);
    sfree(text);
    sfree(who);
    announced_for = ident;
}

/* On a device arriving. The mask gives the letter(s) that arrived (bit 0 =
 * A:), or 0 when the broadcast did not name a volume - retry mode (c) then
 * probes nothing beyond the stored paths. */
void kageant_retry_pending_keys(unsigned long arrived_mask)
{
    kageant_retry_pending_pass(0, arrived_mask);
}

/* On the key list's "Retry unavailable keys". Also the only way to drive the retry
 * path without hardware: Windows will not let one process send another a
 * WM_DEVICECHANGE (SendMessageTimeout fails with 87, PostMessage with 1159),
 * so this button is what the fingerprint-refusal test can reach. */
void kageant_retry_pending_keys_now(void) { kageant_retry_pending_pass(1, 0); }

/*
 * KiTTY: report what verification did, without becoming noise.
 *
 * Called after a load pass (device arrival today). Two different things to
 * report, and only when they are NEWS:
 *
 *  - mismatch_new: keys refused this pass because the file is not the key we
 *    recorded. Counted per TRANSITION, not per pass: Windows sends several
 *    WM_DEVICECHANGE messages for one insertion, and a refused entry stays on
 *    the pending list, so reporting per pass would also announce it when an
 *    unrelated mouse or phone was plugged in.
 *
 *  - nofp_new: keys NOT loaded because the entry has no recorded fingerprint
 *    to check the file against - at its recorded path, or at that path on a
 *    drive that just arrived. Also per transition, via the entry's unverified
 *    flag. The wording sends the user to the key list, where "Accept this
 *    key" resolves it; the Retry button never would.
 *
 * A notice, never a prompt: this fires when hardware appeared, which is not a
 * moment to demand an answer. Clicking it opens the key list, where the State
 * column shows which key - and that list IS the persistent record, because the
 * agent has no event log of its own (debug_logevent lives in kitty_winutil.c and
 * is not linked here). A balloon is easily missed, so the refused entry must
 * stay visible there until it is dealt with.
 */
void kageant_note_verify_problem(int mismatch_new, int nofp_new)
{
    char *text;

    /* One notice at a time, a newer one replaces the shown one: the
     * swapped key file, the more serious of the two, comes last. */
    if (nofp_new > 0) {
        text = dupprintf(nofp_new == 1 ? KT_KA_VERIFY_UNVERIFIED_ONE : KT_KA_VERIFY_UNVERIFIED_MANY_FMT,
                         nofp_new);
        if (traywindow)
            kitty_notice_show(KT_KA_NOTICE_NOT_VERIFIED, text,
                              KAGEANT_NOTICE_WARN, kageant_notice_seconds(12),
                              traywindow, KAGEANT_WM_NOTICE_CLICK);
        sfree(text);
    }

    if (mismatch_new > 0) {
        text = dupprintf(mismatch_new == 1 ? KT_KA_VERIFY_MISMATCH_ONE : KT_KA_VERIFY_MISMATCH_MANY_FMT,
                         mismatch_new);
        if (traywindow)
            kitty_notice_show(KT_KA_NOTICE_KEY_FILE_CHANGED, text,
                              KAGEANT_NOTICE_WARN, kageant_notice_seconds(12),
                              traywindow, KAGEANT_WM_NOTICE_CLICK);
        sfree(text);
    }
}

/*
 * KiTTY: startup keys back on a drive (the automatic pass only - the
 * button's own reply is kageant_note_retry_result). They can sign again
 * the moment they are in. One short notice reports it. A click opens the
 * key list. [Agent] messageonkeyarrival (default on) silences it - not
 * messageonkeyusage, which is turned off against signature noise. The
 * records (event 117) are written with either setting.
 */
void kageant_note_key_arrival(int loaded, const char *drive)
{
    char *text;

    if (loaded <= 0 || !kageant_arrival_notice_get())
        return;
    if (drive && drive[0] && loaded == 1)
        text = dupprintf(KT_KA_ARRIVED_ONE_FMT, drive);
    else if (drive && drive[0])
        text = dupprintf(KT_KA_ARRIVED_MANY_FMT, loaded, drive);
    else if (loaded == 1)
        text = dupstr(KT_KA_ARRIVED_ONE_NODRIVE);
    else
        text = dupprintf(KT_KA_ARRIVED_MANY_NODRIVE_FMT, loaded);
    kageant_trace_notice(KT_KA_NOTICE_KEYS_ARRIVED, text);
    if (traywindow)
        kitty_notice_show(KT_KA_NOTICE_KEYS_ARRIVED, text,
                          KAGEANT_NOTICE_INFO, kageant_notice_seconds(8),
                          traywindow, KAGEANT_WM_NOTICE_CLICK);
    sfree(text);
}

/*
 * KiTTY: answer a "Retry unavailable keys".
 *
 * Always exactly one notice, whatever happened - including nothing. The
 * automatic path reports only news, on purpose: it fires on hardware events
 * and a refused entry stays refused across every later one. Reused here that
 * would leave the button silent precisely when it is pressed a second time on
 * a key that is still wrong, which reads as "the button is broken".
 *
 * Counts, not names: several entries can be in different states in one pass,
 * and the key list is where a per-key answer belongs. Clicking the notice
 * opens it.
 */
void kageant_note_retry_result(int loaded, int refused, int absent,
                               int broken, int unverified)
{
    char text[512];
    int n = 0;
    int warn = (refused > 0 || broken > 0 || unverified > 0);

    if (!loaded && !refused && !absent && !broken && !unverified) {
        if (traywindow)
            kitty_notice_show(KT_KA_NOTICE_NOTHING_TO_RETRY,
                              KT_KA_RETRY_NOTHING,
                              KAGEANT_NOTICE_INFO, kageant_notice_seconds(8),
                              traywindow, KAGEANT_WM_NOTICE_CLICK);
        return;
    }

    if (loaded > 0)
        n += snprintf(text + n, sizeof(text) - n,
                      KT_KA_RETRY_LOADED_FMT, loaded, loaded == 1 ? "" : "s");
    if (refused > 0)
        n += snprintf(text + n, sizeof(text) - n,
                      KT_KA_RETRY_REFUSED_FMT, refused);
    if (unverified > 0)
        n += snprintf(text + n, sizeof(text) - n,
                      KT_KA_RETRY_UNVERIFIED_FMT, unverified);
    if (absent > 0)
        n += snprintf(text + n, sizeof(text) - n,
                      KT_KA_RETRY_ABSENT_FMT, absent);
    if (broken > 0)
        n += snprintf(text + n, sizeof(text) - n,
                      KT_KA_RETRY_BROKEN_FMT, broken);
    /* All five clauses together come to well under sizeof(text), but snprintf
     * returns what it WANTED to write, so an offset walked past the end would
     * turn the size argument negative and enormous. */
    if (n < 0 || n > (int)sizeof(text) - 1)
        n = (int)sizeof(text) - 1;
    snprintf(text + n, sizeof(text) - n, KT_KA_RETRY_CLICK);

    if (traywindow)
        kitty_notice_show(warn ? KT_KA_NOTICE_KEYS_NOT_LOADED
                               : KT_KA_NOTICE_RETRY_FINISHED, text,
                          warn ? KAGEANT_NOTICE_WARN : KAGEANT_NOTICE_INFO,
                          kageant_notice_seconds(warn ? 12 : 8),
                          traywindow, KAGEANT_WM_NOTICE_CLICK);
}

/* Is a startup-list load in progress? Lets the failure path separate "this key
 * could not be loaded" from "this key you just picked could not be loaded",
 * which are different problems needing different words. */
int kageant_startup_loading(void) { return g_startup_loading; }

/* ------------------------------------------------------------------ *
 * KiTTY: ssh-add -t key lifetimes.                                    *
 *                                                                     *
 * A key added over the agent with a lifetime constraint must be       *
 * removed when it expires. The agent core (pageant.c) hands us the    *
 * key's public blob and the seconds via kageant_key_lifetime_hook; we *
 * remember (blob, expiry) and a 1-second frontend timer (TrayWndProc) *
 * calls kageant_expire_due_keys() to drop the ones whose time is up.  *
 * ------------------------------------------------------------------ */
typedef struct {
    strbuf *blob;
    ULONGLONG expiry;
    unsigned set_seconds;   /* the lifetime as requested, for display */
} KageantLifetime;
static KageantLifetime *g_lifetimes = NULL;
static int g_nlifetimes = 0, g_lifetimes_cap = 0;

static void kageant_lifetime_drop(int i)
{
    strbuf_free(g_lifetimes[i].blob);
    memmove(&g_lifetimes[i], &g_lifetimes[i + 1],
            (g_nlifetimes - i - 1) * sizeof(*g_lifetimes));
    g_nlifetimes--;
}

void kageant_key_set_lifetime(ptrlen pubblob, unsigned seconds)
{
    int i;
    /* NULL blob: a remove-all - forget every pending lifetime. */
    if (!pubblob.ptr) {
        while (g_nlifetimes > 0)
            kageant_lifetime_drop(0);
        return;
    }
    for (i = 0; i < g_nlifetimes; i++)
        if (g_lifetimes[i].blob->len == pubblob.len &&
            !memcmp(g_lifetimes[i].blob->s, pubblob.ptr, pubblob.len))
            break;
    /* 0 seconds: the key was removed, or re-added without -t - either way
     * a stale pending removal must not survive to kill its successor. */
    if (seconds == 0) {
        if (i < g_nlifetimes)
            kageant_lifetime_drop(i);
        return;
    }
    /* If this key already has a lifetime pending, replace it (a re-add with a
     * new -t resets the clock) rather than stacking two removals. */
    if (i == g_nlifetimes) {
        if (g_nlifetimes >= g_lifetimes_cap) {
            g_lifetimes_cap = g_lifetimes_cap ? g_lifetimes_cap * 2 : 8;
            g_lifetimes = sresize(g_lifetimes, g_lifetimes_cap, KageantLifetime);
        }
        g_lifetimes[g_nlifetimes++].blob = strbuf_dup(pubblob);
    }
    g_lifetimes[i].expiry = kitty_tick_count64() + (ULONGLONG)seconds * 1000;
    g_lifetimes[i].set_seconds = seconds;
    if (kageant_tick_arm_hook)
        kageant_tick_arm_hook();           /* something to expire: tick */
}

/*
 * The one-second heartbeat (TrayWndProc) exists for three things: expiring
 * ssh-add -t keys, re-encrypting idle keys, and the countdown column of the
 * key list. None of them has any work while no lifetime is pending, no key
 * is on the idle list and the idle policy is off - which is the common
 * state - so the frontend arms the timer only while this is true, and the
 * places that can make it true again (a lifetime arrives, the idle policy
 * is switched on, a key gets its own idle value) call the arm hook.
 */
void (*kageant_tick_arm_hook)(void) = NULL;

int kageant_tick_wanted(void)
{
    return g_nlifetimes > 0 || g_nidle > 0 || kageant_autoenc_mode() != 0;
}

int kageant_expire_due_keys(void)
{
    ULONGLONG now = kitty_tick_count64();
    int w = 0, i, ndue = 0;
    strbuf **due = NULL;
    /* Pop every due entry off the table FIRST: deleting the key calls back
     * into this table (clear-on-remove), which must not find the entry
     * mid-compaction. */
    for (i = 0; i < g_nlifetimes; i++) {
        if (g_lifetimes[i].expiry <= now) {
            due = sresize(due, ndue + 1, strbuf *);
            due[ndue++] = g_lifetimes[i].blob;
        } else {
            if (w != i) g_lifetimes[w] = g_lifetimes[i];
            w++;
        }
    }
    g_nlifetimes = w;
    for (i = 0; i < ndue; i++) {
        /* Just unload it from the agent - a lifetime is about in-memory
         * exposure, not the startup configuration, so leave any startup
         * entry alone (it can load again next time). */
        char *lfp = kageant_record_fp_of_blob(ptrlen_from_strbuf(due[i]));
        char *lcm = pageant_key_comment_by_blob(ptrlen_from_strbuf(due[i]));
        if (pageant_delete_ssh2_key_by_blob(ptrlen_from_strbuf(due[i])))
            kageant_audit_use("remove", lfp, lcm, "done", "lifetime", 0);
        sfree(lfp);
        sfree(lcm);
        strbuf_free(due[i]);
    }
    sfree(due);
    return ndue;
}

int kageant_key_lifetime_get(ptrlen pubblob, unsigned *set_seconds,
                             unsigned *remaining_seconds)
{
    ULONGLONG now = kitty_tick_count64();
    for (int i = 0; i < g_nlifetimes; i++) {
        if (g_lifetimes[i].blob->len == pubblob.len &&
            !memcmp(g_lifetimes[i].blob->s, pubblob.ptr, pubblob.len)) {
            if (set_seconds)
                *set_seconds = g_lifetimes[i].set_seconds;
            if (remaining_seconds)   /* round up: show 20 at t=0, 0 only when gone */
                *remaining_seconds = g_lifetimes[i].expiry > now ?
                    (unsigned)((g_lifetimes[i].expiry - now + 999) / 1000) : 0;
            return 1;
        }
    }
    return 0;
}

int kageant_lifetime_count(void)
{
    return g_nlifetimes;
}

/* ------------------------------------------------------------------ *
 * KiTTY: the pending (not-loaded) startup entries, exposed for the    *
 * key list window - so "6 keys could not be loaded" is answerable     *
 * without digging in the registry, and a dead entry can be removed.   *
 * ------------------------------------------------------------------ */
int kageant_pending_count(void) { return g_npending; }

int kageant_pending_get(int i, const char **path, int *encrypted,
                        const char **fp, int *failed)
{
    if (i < 0 || i >= g_npending)
        return 0;
    *path = g_pending[i].path;
    *encrypted = g_pending[i].encrypted;
    *fp = g_pending[i].fp;
    *failed = g_pending[i].failed;
    return 1;
}

/* KiTTY: was this entry refused because the file is not the key we recorded?
 * Separate accessor so the older one keeps its signature and its callers. */
int kageant_pending_mismatch(int i)
{
    return (i >= 0 && i < g_npending) ? g_pending[i].mismatch : 0;
}

/* KiTTY: how many entries are currently refused for a fingerprint mismatch -
 * the number the tray tooltip and the key list want. */
int kageant_mismatch_count(void)
{
    int i, n = 0;
    for (i = 0; i < g_npending; i++)
        if (g_pending[i].mismatch)
            n++;
    return n;
}

/* KiTTY: was this entry refused as "unverified" - its file is there, but no
 * fingerprint is on record to check it by? */
int kageant_pending_unverified(int i)
{
    return (i >= 0 && i < g_npending) ? g_pending[i].unverified : 0;
}

/* KiTTY: how many entries are refused as "unverified" - for the tray tip. */
int kageant_unverified_count(void)
{
    int i, n = 0;
    for (i = 0; i < g_npending; i++)
        if (g_pending[i].unverified)
            n++;
    return n;
}

/* Remove one pending entry: from memory (or the next save would write it
 * right back) AND from the stored list. */
void kageant_drop_pending(const char *path)
{
    int i, j;
    if (!path || !*path)
        return;
    for (i = 0; i < g_npending; i++) {
        if (!stricmp(g_pending[i].path, path)) {
            kageant_pending_free(&g_pending[i]);
            for (j = i; j < g_npending - 1; j++)
                g_pending[j] = g_pending[j + 1];
            g_npending--;
            break;
        }
    }
    kageant_forget_startup_key(path);
    kitty_audit("forget-path", "path", path, "result", "forgotten",
                (const char *)NULL);
    kageant_setting_failure_box(NULL);
    /* the entry just dropped may have been one of the held-back ones */
    kageant_refresh_tray_tip();
}

/* ------------------------------------------------------------------ *
 * KiTTY: per-key load mode - how this key will be added the NEXT time *
 * the startup list loads it: deferred (,encrypted) or decrypted at    *
 * load (,plain). Switchable from the key-details dialog; changing it  *
 * does not touch the key's current state in the agent.                *
 * ------------------------------------------------------------------ */
int kageant_startup_mode_get(const char *path)
{
    int i;
    if (!path || !*path)
        return -1;
    for (i = 0; i < g_nloaded; i++)
        if (!stricmp(g_loaded_keypaths[i], path))
            return g_loaded_encrypted[i] ? 1 : 0;
    for (i = 0; i < g_npending; i++)
        if (!stricmp(g_pending[i].path, path))
            return g_pending[i].encrypted ? 1 : 0;
    return -1;
}

void kageant_startup_mode_set(const char *path, int encrypted)
{
    int i, hit = 0;
    if (!path || !*path)
        return;
    for (i = 0; i < g_nloaded; i++)
        if (!stricmp(g_loaded_keypaths[i], path)) {
            g_loaded_encrypted[i] = encrypted ? 1 : 0;
            hit = 1;
        }
    for (i = 0; i < g_npending; i++)
        if (!stricmp(g_pending[i].path, path)) {
            g_pending[i].encrypted = encrypted ? 1 : 0;
            hit = 1;
        }
    if (hit)
        kageant_save_startup_keys();
}

/*
 * Drop one entry from the persisted startup list, by path.
 *
 * NOT a matter of calling kageant_save_startup_keys(): that rebuilds the list
 * from the keys currently LOADED, and a key that failed to load was never in
 * that array - saving would either leave the entry untouched or wipe every
 * other startup key with it. So the stored list is edited where it lives.
 *
 * Matching is on the resolved absolute path, because entries are stored
 * relative when they sit inside a portable install.
 */
/* Strip an entry's trailing ",encrypted"/",plain"/",SHA256:..." tokens in
 * place, leaving the stored path. Mirrors the loader's parser: one token per
 * pass from the right, an unknown token belongs to the path. The old
 * single-token strip here missed the fingerprint that .71 entries carry, so
 * removing a fingerprinted entry from the stored list silently failed and
 * the key came back at the next start. */
static void kageant_entry_strip(char *entry)
{
    for (;;) {
        char *c = strrchr(entry, ',');
        if (!c)
            return;
        if (!stricmp(c + 1, "encrypted") || !stricmp(c + 1, "plain") ||
            !stricmp(c + 1, "confirm") || !stricmp(c + 1, "helloconfirm") ||
            !strnicmp(c + 1, "autoencrypt=", 12) ||
            strstr(c + 1, "SHA256:"))
            *c = '\0';
        else
            return;
    }
}

static void kageant_forget_startup_entry(const char *want);

void kageant_forget_startup_key(const char *path)
{
    char *want;

    if (!path || !*path)
        return;
    if (kitty_store_readonly())
        return;                         /* readonly=yes: the list stays */
    /* the path whole; one that cannot be resolved is compared as given */
    if ((want = kitty_full_path_dup(path)) == NULL)
        want = dupstr(path);
    kageant_forget_startup_entry(want);
    sfree(want);
}

static void kageant_forget_startup_entry(const char *want)
{
    const char *f;

    if (!kitty_inifile_registry_authoritative() &&
        (f = kitty_inifile_file()) != NULL) {
        char **keep;
        char key[32], *abspath;
        int i, gap, n = 0, cap = 64, drop;

        keep = snewn(cap, char *);
        for (i = 1, gap = 0; gap < 8; i++) {
            char *val;
            snprintf(key, sizeof(key), "startupkey%d", i);
            /* store-pairs: read file Agent * - the numbered [Agent] lists startupkeyN and keyorderN */
            val = kageant_ini_read_dup(key);
            if (!val) { gap++; continue; }
            gap = 0;
            if (n == cap) {
                cap *= 2;
                keep = sresize(keep, cap, char *);
            }
            keep[n] = dupstr(val);                      /* keep the ,markers */
            kageant_entry_strip(val);
            abspath = kageant_resolve_form(val);
            sfree(val);
            drop = !stricmp(abspath, want);
            sfree(abspath);
            if (drop) {
                sfree(keep[n]);
                continue;                               /* the one being dropped */
            }
            n++;
        }
        /* the survivors written back in place, a shorter list leaving no
         * stale tail - never cleared first (kageant_ini_numbered_write) */
        {
            const char **items = snewn(n ? n : 1, const char *);
            for (i = 0; i < n; i++) items[i] = keep[i];
            kageant_set_note(
                kageant_ini_numbered_write("startupkey", items, n),
                "startupkey");
            sfree(items);
        }
        for (i = 0; i < n; i++) sfree(keep[i]);
        sfree(keep);
        return;
    }

    {
        DWORD type = 0, sz = 0;
        char *buf = kitty_settings_reg_value_dup(KS_HIVE_FIXED,
                                                 KAGEANT_REG_KEYS, &type, &sz);
        if (buf && type == REG_MULTI_SZ && sz > 0) {
            {
                char *out = snewn(sz + 2, char), *o = out, *p;
                for (p = buf; *p; p += strlen(p) + 1) {
                    char *entry = dupstr(p);
                    int drop;
                    kageant_entry_strip(entry);
                    drop = !stricmp(entry, want);
                    sfree(entry);
                    if (drop)
                        continue;
                    memcpy(o, p, strlen(p) + 1); o += strlen(p) + 1;
                }
                *o++ = '\0';
                kageant_set_note(
                    kitty_settings_reg_set(KS_HIVE_FIXED, KAGEANT_REG_KEYS,
                                           REG_MULTI_SZ, out,
                                           (DWORD)(o - out)) == 1,
                    KAGEANT_REG_KEYS);
                sfree(out);
            }
        }
        sfree(buf);
    }
}

void kageant_track_keypath(const char *path, int encrypted)
{
    char *abspath;
    int i;
    if (!path || !*path)
        return;
    /* the path whole; one that cannot be resolved is kept as given */
    if ((abspath = kitty_full_path_dup(path)) == NULL)
        abspath = dupstr(path);
    for (i = 0; i < g_nloaded; i++)
        if (!stricmp(g_loaded_keypaths[i], abspath)) {
            sfree(abspath);
            return;
        }

    /* readonly=yes: no copy into the store's keys folder (no question) */
    if (!g_startup_loading && kageant_startup_active() &&
        !kitty_inifile_registry_authoritative() && !kitty_store_readonly()) {
        char *dir = kageant_inidir_dup();
        if (dir && !kageant_path_under(dir, abspath)) {
            int needs_pass = kageant_key_needs_pass(abspath);
            char *prompt = dupprintf(
                KT_KA_PORTABLE_KEY_Q_FMT,
                abspath,
                needs_pass ? "" :
                KT_KA_PORTABLE_KEY_NOPASS_WARN,
                dir);
            /* Default NO - reference the key where it is. Copying a private key
             * is the answer that cannot be undone by changing your mind later,
             * and it is the wrong one for the case this prompt fires on most:
             * a key deliberately kept on a stick, which the user does not want
             * duplicated onto every machine they plug into. */
            int choice = MessageBox(NULL, prompt,
                KT_CAP_KA_ADD_KEY_TO_STARTUP,
                MB_ICONQUESTION | MB_YESNOCANCEL | MB_DEFBUTTON2);
            sfree(prompt);
            if (choice == IDCANCEL) {
                sfree(dir);
                sfree(abspath);
                return;               /* loaded this session, not persisted */
            }
            if (choice == IDYES) {
                char *keysdir, *dest;
                const char *base = abspath, *q;
                for (q = abspath; *q; q++)
                    if (*q == '\\' || *q == '/') base = q + 1;
                keysdir = dupprintf("%s\\keys", dir);
                CreateDirectoryA(keysdir, NULL);
                dest = dupprintf("%s\\%s", keysdir, base);
                sfree(keysdir);
                {
                    int created = 0, ok;
                    DWORD err = 0;
                    /* a name too long for Windows fails here, with its
                     * reason in the report below */
                    if (CopyFileA(abspath, dest, TRUE))
                        ok = created = 1;
                    else
                        ok = (err = GetLastError()) == ERROR_FILE_EXISTS;
                    /* KiTTY: a Hello-protected key travels WITH its
                     * sidecar, or the copy could only be opened by the
                     * printed secret. A sidecar that does not copy takes the
                     * key copy back out: referencing the original keeps a
                     * key that opens; the copy would not. */
                    if (ok && kageant_hello_has_sidecar(abspath)) {
                        char *s1 = kageant_hello_sidecar_path(abspath);
                        char *s2 = kageant_hello_sidecar_path(dest);
                        if (!CopyFileA(s1, s2, TRUE) &&
                            (err = GetLastError()) != ERROR_FILE_EXISTS) {
                            if (created)
                                DeleteFileA(dest);
                            ok = 0;
                        }
                        sfree(s1);
                        sfree(s2);
                    }
                    if (ok) {
                        sfree(abspath);
                        abspath = dest;
                        dest = NULL;
                        for (i = 0; i < g_nloaded; i++)   /* re-dedup on the copy */
                            if (!stricmp(g_loaded_keypaths[i], abspath)) {
                                sfree(dir);
                                sfree(abspath);
                                return;
                            }
                    } else {
                        char *msg = dupprintf(KT_KA_PORTABLE_COPY_FAILED_FMT,
                                              dest, kitty_win_reason(err));
                        MessageBox(NULL, msg, KT_CAP_KAGEANT, MB_ICONWARNING | MB_OK);
                        sfree(msg);
                    }
                }
                sfree(dest);
            }
        }
        sfree(dir);
    }

    g_loaded_keypaths = sresize(g_loaded_keypaths, g_nloaded + 1, char *);
    g_loaded_encrypted = sresize(g_loaded_encrypted, g_nloaded + 1, int);
    g_loaded_blobs = sresize(g_loaded_blobs, g_nloaded + 1, strbuf *);
    g_loaded_keypaths[g_nloaded] = abspath;     /* the list owns it now */
    g_loaded_encrypted[g_nloaded] = encrypted ? 1 : 0;
    /* The key's public blob, captured NOW while the file is readable. It is
     * what identifies this key to the agent later, when the media it came from
     * may be gone - see kageant_media_gone(). NULL is fine: that key simply is
     * not eligible to be unloaded automatically. */
    g_loaded_blobs[g_nloaded] = kageant_pubblob(abspath);
    g_nloaded++;
    g_nblobs = g_nloaded;
    if (!g_startup_loading && kageant_startup_active())
        kageant_save_startup_keys();
}

/* Add/remove the HKCU ...\Run entry that autostarts kageant at login. */
/* 1 done; 0 not, Windows' reason in GetLastError(). */
int kageant_set_run_entry(int on)
{
    if (on) {
        char exe[MAX_PATH + 3];
        DWORD n = GetModuleFileNameA(NULL, exe + 1, MAX_PATH);
        if (!n || n >= MAX_PATH) {
            SetLastError(n ? ERROR_FILENAME_EXCED_RANGE : GetLastError());
            return 0;
        }
        exe[0] = '"'; exe[n + 1] = '"'; exe[n + 2] = '\0';
        return kitty_winkey_set_str(HKEY_CURRENT_USER, KAGEANT_RUN_KEY,
                                    KAGEANT_RUN_NAME, 0, exe);
    }
    /* gone, or never there: done */
    return kitty_winkey_delete_value(HKEY_CURRENT_USER, KAGEANT_RUN_KEY,
                                     KAGEANT_RUN_NAME, 0);
}

/* ---- autostart: registry-free Startup shortcut (portable) + a warn-only
 * conflict scan so two agents don't silently block each other ---- */
#define KAGEANT_SHORTCUT_NAME "KiTTY kageant"

static const char *kageant_basename(const char *p)
{
    const char *b = p, *q;
    for (q = p; *q; q++)
        if (*q == '\\' || *q == '/') b = q + 1;
    return b;
}

static int kageant_is_agent_exe(const char *path)
{
    const char *b = kageant_basename(path);
    return !stricmp(b, "kageant.exe") || !stricmp(b, "pageant.exe");
}

/* Extract the exe from a Run command line (strip a leading quote/args),
 * whole (sfree it). */
static char *kageant_cmd_to_exe(const char *cmd)
{
    const char *s = cmd, *e;
    size_t n;
    while (*s == ' ') s++;
    if (*s == '"') { s++; e = strchr(s, '"'); }
    else e = strchr(s, ' ');
    n = e ? (size_t)(e - s) : strlen(s);
    return dupprintf("%.*s", (int)n, s);
}

/* A REG_SZ / REG_EXPAND_SZ value whole and NUL-terminated even when it was
 * stored without one; NULL when absent, of another type or unreadable
 * (sfree it). */
/* A Run value in full (sfree it), NULL when absent or not a string. One
 * stored without its NUL is terminated (kitty_winkeys.c). */
static char *kageant_run_value_dup(HKEY root, const char *name)
{
    char *v = kitty_winkey_str_dup(root, KAGEANT_RUN_KEY, name, 0, NULL);
    char *out = v ? dupstr(v) : NULL;
    free(v);
    return out;
}

struct kageant_scan_ctx { HKEY root; const char *myexe; char **desc; int found; };
static int kageant_scan_one(const char *name, void *vctx)
{
    struct kageant_scan_ctx *c = (struct kageant_scan_ctx *)vctx;
    char *data = kageant_run_value_dup(c->root, name), *exe;
    if (!data)
        return 1;                       /* not a string: the next one */
    /* Exclude our own entry by EXE PATH, not by value name: the
     * KAGEANT_RUN_NAME name is shared by every kageant/pageant install,
     * so a same-named entry pointing at a different exe is a real
     * conflict (e.g. a system-installed kageant vs this portable one). */
    exe = kageant_cmd_to_exe(data);
    if (kageant_is_agent_exe(exe) && stricmp(exe, c->myexe) != 0) {
        *c->desc = dupprintf(KT_KA_AUTOSTART_RUN_DESC_FMT, name, exe,
                             c->root == HKEY_CURRENT_USER ? "HKCU" : "HKLM");
        c->found = 1;
    }
    sfree(exe);
    sfree(data);
    return !c->found;
}

static int kageant_scan_run(HKEY root, const char *myexe, char **desc)
{
    struct kageant_scan_ctx c = { root, myexe, desc, 0 };
    kitty_winkey_value_names(root, KAGEANT_RUN_KEY, 0, kageant_scan_one, &c);
    return c.found;
}

static int kageant_scan_startup(int common, const char *myexe, char **desc)
{
    /* the folder and each target whole: a target cut to MAX_PATH could
     * read as this exe */
    char *dir, *glob;
    WIN32_FIND_DATAA fd;
    HANDLE h;
    int found = 0;
    if ((dir = kitty_startup_dir_dup(common)) == NULL)
        return 0;
    glob = dupprintf("%s\\*.lnk", dir);
    h = FindFirstFileA(glob, &fd);
    sfree(glob);
    if (h == INVALID_HANDLE_VALUE) {
        sfree(dir);
        return 0;
    }
    do {
        char *lnk = dupprintf("%s\\%s", dir, fd.cFileName);
        char *target = kitty_startup_shortcut_target_dup(lnk);
        if (target && kageant_is_agent_exe(target) && stricmp(target, myexe) != 0) {
            *desc = dupprintf(KT_KA_AUTOSTART_SHORTCUT_DESC_FMT,
                              fd.cFileName, target,
                              common ? KT_KA_AUTOSTART_ALL_USERS :
                                       KT_KA_AUTOSTART_YOUR);
            found = 1;
        }
        sfree(target);
        sfree(lnk);
    } while (!found && FindNextFileA(h, &fd));
    FindClose(h);
    sfree(dir);
    return found;
}

/* A description (sfree it) when another kageant/pageant is set to autostart
 * from a different exe (so the single-instance agent would block one of
 * them); NULL when none is, or this exe's own path cannot be read. */
char *kageant_autostart_conflict(void)
{
    char *myexe = kitty_module_path_dup(NULL), *desc = NULL;
    if (!myexe)
        return NULL;
    if (!kageant_scan_run(HKEY_CURRENT_USER, myexe, &desc) &&
        !kageant_scan_run(HKEY_LOCAL_MACHINE, myexe, &desc) &&
        !kageant_scan_startup(0, myexe, &desc))
        kageant_scan_startup(1, myexe, &desc);
    sfree(myexe);
    return desc;
}

/* Remove our HKCU Run entry ONLY when it points at this very exe. The value
 * name is shared by every kageant/pageant install, so deleting it blindly
 * would clobber another (e.g. system-installed) kageant's autostart. */
static void kageant_clear_own_run_entry(void)
{
    char *myexe = kitty_module_path_dup(NULL), *data, *exe;
    if (!myexe)
        return;
    if ((data = kageant_run_value_dup(HKEY_CURRENT_USER, KAGEANT_RUN_NAME)) != NULL) {
        exe = kageant_cmd_to_exe(data);
        if (!stricmp(exe, myexe))
            kitty_winkey_delete_value(HKEY_CURRENT_USER, KAGEANT_RUN_KEY,
                                      KAGEANT_RUN_NAME, 0);
        sfree(exe);
        sfree(data);
    }
    sfree(myexe);
}

/* 1 when kageant's own autostart is actually in place (so the tray checkmark
 * reflects reality, e.g. after the user deletes the shortcut by hand): the
 * Startup shortcut in portable mode, our own Run entry in registry mode. */
int kageant_autostart_active(void)
{
    if (!kitty_inifile_registry_authoritative()) {
        /* KiTTY: a shortcut of that NAME existing is not the question - it may
         * point at another kageant entirely, in which case "starts at login"
         * would be a claim about somebody else's agent. Check the target, as
         * the registry branch below already does. */
        char *myexe = kitty_module_path_dup(NULL);
        int active;
        if (!myexe)
            return 0;
        active = kitty_startup_shortcut_points_to(KAGEANT_SHORTCUT_NAME, 0,
                                                  myexe);
        sfree(myexe);
        return active;
    }
    {
        char *myexe = kitty_module_path_dup(NULL), *data, *exe;
        int active = 0;
        if (!myexe)
            return 0;
        if ((data = kageant_run_value_dup(HKEY_CURRENT_USER, KAGEANT_RUN_NAME)) != NULL) {
            exe = kageant_cmd_to_exe(data);
            active = !stricmp(exe, myexe);
            sfree(exe);
            sfree(data);
        }
        sfree(myexe);
        return active;
    }
}

/* Install/remove kageant's login autostart: a Startup-folder shortcut in
 * portable mode (registry-free), the HKCU Run entry otherwise. */
/* 1 done; 0 not, Windows' reason in GetLastError() - the tray item's tick and
 * its "An autostart entry was added" followed regardless. */
int kageant_set_autostart(int on)
{
    if (!kitty_inifile_registry_authoritative()) {
        char exe[MAX_PATH], dir[MAX_PATH];
        char *slash;
        DWORD n;
        /* Clear only OUR OWN leftover Run entry (from a prior registry-mode
         * enable); never touch another kageant's same-named entry. */
        kageant_clear_own_run_entry();
        if (!on)
            return kitty_startup_shortcut_set(KAGEANT_SHORTCUT_NAME, NULL, NULL,
                                              NULL, NULL, 0) ? 1 : 0;
        n = GetModuleFileNameA(NULL, exe, sizeof(exe));
        if (!n || n >= sizeof(exe)) {
            SetLastError(n ? ERROR_FILENAME_EXCED_RANGE : GetLastError());
            return 0;
        }
        snprintf(dir, sizeof(dir), "%s", exe);
        slash = strrchr(dir, '\\');
        if (slash) *slash = '\0';
        return kitty_startup_shortcut_set(KAGEANT_SHORTCUT_NAME, exe, "", dir, exe, 1) ? 1 : 0;
    }
    return kageant_set_run_entry(on);
}

/* A stored "path" that is really a stray format token. 0.84.1.71's registry
 * loader stripped an entry's trailing ,plain/,encrypted/,SHA256:... tokens
 * IN PLACE in the REG_MULTI_SZ buffer, so its walk re-entered the record and
 * read each token as one more entry - and the next save persisted those
 * phantoms as startup keys (",encrypted" appended, the legacy default). The
 * parser bug is fixed (both branches below parse a copy), but every .71
 * install with fingerprinted entries still carries the phantoms it wrote:
 * recognise them so the loaders can scrub them. Only ever consulted for an
 * entry whose file does NOT exist, so a real key file that happened to have
 * such a name is never touched. */
static int kageant_entry_is_phantom(const char *path)
{
    return !stricmp(path, "plain") || !stricmp(path, "encrypted") ||
           !stricmp(path, "confirm") || !stricmp(path, "helloconfirm") ||
           !strnicmp(path, "autoencrypt=", 12) ||
           !strnicmp(path, "SHA256:", 7);
}

/* Re-add remembered startup keys. A ,encrypted entry loads deferred
 * (passphrase on first use); ,plain loads immediately. Missing files are
 * counted (kageant_startup_missing) and skipped, not purged. */
void kageant_load_startup_keys(void)
{
    const char *f;
    /* Keys refused - a different key in the file, or no fingerprint on record
     * to check it by - reported once at the end, not per key. */
    int startup_unverified = 0, startup_mismatch = 0;
    g_startup_missing = 0;

    if (kageant_list_from_ini(KAGEANT_REG_KEYS) &&
        (f = kitty_inifile_file()) != NULL) {
        char key[32], *val = NULL, *abspath = NULL;
        int i, gap;
        g_startup_loading = 1;
        kitty_hello_batch_begin();  /* one gesture covers the startup load */
        /* Tolerate gaps in the numbering: a hand-edit that deletes one
         * startupkeyN line must not truncate the rest of the list. Stop only
         * after a run of empty slots (matching the save-side clear scan). */
        for (i = 1, gap = 0; gap < 8; i++) {
            int enc = 0, conf = 0, ae = -1;
            const char *fp = "";        /* points into val */
            kar_entry_tokens tk;
            snprintf(key, sizeof(key), "startupkey%d", i);
            sfree(val);                 /* the previous entry */
            /* store-pairs: read file Agent * - the numbered [Agent] lists startupkeyN and keyorderN */
            val = kageant_ini_read_dup(key);
            if (!val) { gap++; continue; }
            gap = 0;
            /* Trailing tokens, in any order and any of them absent:
             * ",encrypted"/",plain", ",confirm"/",helloconfirm",
             * ",autoencrypt=" and ",SHA256:..." (the fingerprint):
             * kar_entry_parse */
            kar_entry_parse(val, &tk);
            if (tk.enc >= 0) enc = tk.enc;
            conf = tk.confirm;
            if (tk.autoenc) ae = kageant_autoenc_parse(tk.autoenc);
            fp = tk.fp;
            sfree(abspath);             /* the previous entry's */
            abspath = kageant_resolve_form(val);
            if (GetFileAttributesA(abspath) == INVALID_FILE_ATTRIBUTES) {
                if (kageant_entry_is_phantom(val)) {
                    /* a .71 parser phantom: drop it, and rewrite the stored
                     * list after the loop so it stays gone */
                    g_fp_adopted = 1;
                    continue;
                }
                g_startup_missing++;
                /* seen-so-far count is this entry's place in the offer order */
                kageant_note_pending(abspath, enc, g_nloaded + g_npending);
                if (g_npending > 0) {
                    g_pending[g_npending - 1].confirm = conf;
                    g_pending[g_npending - 1].autoenc = ae;
                    if (fp[0])
                        kageant_pkey_set(&g_pending[g_npending - 1].fp, fp);
                }
                continue;
            }
            /* No fingerprint on record: nothing to check the file by, so it
             * is NOT loaded - parked as "unverified" until the user accepts
             * it in the key list. The entry stays in the stored list. */
            if (!fp[0] && kageant_file_has_key(abspath)) {
                kageant_park_unloaded(abspath, enc, conf, fp,
                                      KAGEANT_PARK_UNVERIFIED);
                if (g_npending > 0) g_pending[g_npending - 1].autoenc = ae;
                kageant_audit_load("loadkey", abspath, "not-verified");
                startup_unverified++;
                continue;
            }
            /* Load it, and keep it only if it is the key we recorded. A
             * different key, or one that will not load, is parked with the
             * reason instead - no dialog at login, and the key list is where it
             * gets resolved. */
            {
                int v = kageant_load_startup_entry(abspath, enc, fp);
                if (v != 1) {
                    kageant_park_unloaded(abspath, enc, conf, fp,
                                          v == 0 ? KAGEANT_PARK_MISMATCH :
                                                   KAGEANT_PARK_FAILED);
                    if (v == 0) startup_mismatch++;
                    if (g_npending > 0) g_pending[g_npending - 1].autoenc = ae;
                    continue;
                }
                if (conf)
                    kageant_apply_confirm_by_path(abspath, conf);
                if (ae >= 0)
                    kageant_apply_autoenc_by_path(abspath, ae);
            }
        }
        sfree(val);
        sfree(abspath);
        g_startup_loading = 0;
        kitty_hello_batch_end();
        /* Phantoms scrubbed above: write the list out, AFTER the loop, never
         * inside it - the list is saved from the keys loaded so far, so saving
         * half way through would truncate it to whatever had loaded by then. */
        if (g_fp_adopted) {
            g_fp_adopted = 0;
            kageant_save_startup_keys();   /* now the list is complete */
        }
        /* Reported once, after the list is complete - not per key - and
         * after the missing-keys notice (kageant_notify_startup_missing). */
        g_startup_mismatch = startup_mismatch;
        g_startup_unverified = startup_unverified;
        kageant_refresh_tray_tip();
        return;
    }

    {
        DWORD type = 0, sz = 0;
        /* the agent's key (kitty_globalsettings.c): two NULs after it */
        char *buf = kitty_settings_reg_value_dup(KS_HIVE_FIXED,
                                                 KAGEANT_REG_KEYS, &type, &sz);
        if (!buf)
            return;
        if (type == REG_MULTI_SZ && sz > 0) {
            {
                g_startup_loading = 1;
                kitty_hello_batch_begin();
                char *entry = NULL;
                for (char *p = buf; *p; p += strlen(p) + 1) {
                    int enc = 1;   /* legacy entries had no marker: deferred */
                    int conf = 0, ae = -1;

                    const char *fp = "";    /* points into entry */
                    kar_entry_tokens tk;
                    /* Parse a COPY: stripping the trailing tokens in place
                     * would shorten *p, and the walk's `p += strlen(p) + 1`
                     * would then re-enter the middle of this same record and
                     * read its leftover token bytes as bogus extra entries -
                     * which is exactly what inflated the "keys not loaded"
                     * count (each marked+fingerprinted entry spawned one or
                     * two phantom missing keys). */
                    sfree(entry);       /* the previous record */
                    entry = dupstr(p);
                    /* Same trailing tokens as the ini form - see the ini
                     * branch above (kar_entry_parse). */
                    kar_entry_parse(entry, &tk);
                    if (tk.enc >= 0) enc = tk.enc;
                    conf = tk.confirm;
                    if (tk.autoenc) ae = kageant_autoenc_parse(tk.autoenc);
                    fp = tk.fp;
                    if (GetFileAttributesA(entry) == INVALID_FILE_ATTRIBUTES) {
                        if (kageant_entry_is_phantom(entry)) {
                            /* a .71 parser phantom - see the helper above */
                            g_fp_adopted = 1;
                            continue;
                        }
                        g_startup_missing++;
                        kageant_note_pending(entry, enc,
                                             g_nloaded + g_npending);
                        if (g_npending > 0) {
                            g_pending[g_npending - 1].confirm = conf;
                            g_pending[g_npending - 1].autoenc = ae;
                            if (fp[0])
                                kageant_pkey_set(&g_pending[g_npending - 1].fp,
                                                 fp);
                        }
                        continue;
                    }
                    if (!fp[0] && kageant_file_has_key(entry)) {   /* see the ini branch above */
                        kageant_park_unloaded(entry, enc, conf, fp,
                                              KAGEANT_PARK_UNVERIFIED);
                        if (g_npending > 0) g_pending[g_npending - 1].autoenc = ae;
                        kageant_audit_load("loadkey", entry, "not-verified");
                        startup_unverified++;
                        continue;
                    }
                    {   /* see the ini branch above for all of this */
                        int v = kageant_load_startup_entry(entry, enc, fp);
                        if (v != 1) {
                            kageant_park_unloaded(entry, enc, conf, fp,
                                                  v == 0 ? KAGEANT_PARK_MISMATCH :
                                                           KAGEANT_PARK_FAILED);
                            if (v == 0) startup_mismatch++;
                            if (g_npending > 0) g_pending[g_npending - 1].autoenc = ae;
                            continue;
                        }
                        if (conf)
                            kageant_apply_confirm_by_path(entry, conf);
                        if (ae >= 0)
                            kageant_apply_autoenc_by_path(entry, ae);
                    }
                }
                sfree(entry);
                g_startup_loading = 0;
                kitty_hello_batch_end();
                if (g_fp_adopted) {
                    g_fp_adopted = 0;
                    kageant_save_startup_keys();
                }
                g_startup_mismatch = startup_mismatch;
                g_startup_unverified = startup_unverified;
                kageant_refresh_tray_tip();
            }
        }
        sfree(buf);
    }
}

static void kageant_notify_startup_missing_only(void);

/* Called once the tray icon exists, after the startup load. The
 * missing keys first, then the refused and unverified ones: a newer
 * notice replaces the shown one, and a swapped key file is the one the
 * user must see (with a missing key beside it, "key file changed" was
 * replaced at once by "startup keys" up to 0.85.1.19). */
void kageant_notify_startup_missing(void)
{
    kageant_notify_startup_missing_only();
    if (g_startup_mismatch > 0 || g_startup_unverified > 0)
        kageant_note_verify_problem(g_startup_mismatch, g_startup_unverified);
    g_startup_mismatch = g_startup_unverified = 0;
}

/* The notice for startup keys that could not be found. Silent when none
 * were missing. */
static void kageant_notify_startup_missing_only(void)
{
    if (g_startup_missing <= 0 || !traywindow)
        return;
    /* [Agent] quietmissingkeys: the user has said that keys being absent is
     * expected here - media that is not always plugged in - so counting them at
     * every start is noise. A key file that EXISTS and will not load is still
     * reported: that is a broken key, not an absent one, and staying quiet
     * about it would hide a real problem. */
    if (kageant_quiet_missing())
        return;
    /* Show what happens NEXT, not just what did not happen: with retrying on,
     * these keys are waiting rather than lost, and they load by themselves when
     * the drive comes back. Read as a plain failure, the old wording sent
     * people looking for something to fix. */
    char *text;
    if (kageant_retry_keys())
        text = dupprintf(KT_KA_STARTUP_MISSING_RETRY_FMT, g_startup_missing,
                         g_startup_missing == 1 ? " is" : "s are");
    else
        text = dupprintf(KT_KA_STARTUP_MISSING_FMT, g_startup_missing,
                         g_startup_missing == 1 ? "" : "s",
                         g_startup_missing == 1 ? "was" : "were");
    /* KiTTY: our own notice window instead of a tray balloon. Amber = a
     * warning (a key did not load); 10s - longer than key-use info, since a
     * missing key is something to act on; click opens View Keys. */
    kitty_notice_show(KT_KA_NOTICE_STARTUP_KEYS, text, KAGEANT_NOTICE_WARN,
                      kageant_notice_seconds(10), traywindow,
                      KAGEANT_WM_NOTICE_CLICK);
    sfree(text);
}

/* KiTTY: persist the current key offer order (SHA256 fingerprints, REG_MULTI_SZ).
 * Called after the user moves a key up/down in the list window. */
void kageant_save_key_order(void)
{
    int n = 0;
    char **fps;
    if (kitty_store_readonly())
        return;                         /* readonly=yes: the order is not stored */
    fps = pageant_get_order_fps(&n);
    size_t total = 1;                       /* trailing double-NUL */
    for (int i = 0; i < n; i++)
        total += strlen(fps[i]) + 1;
    char *buf = snewn(total, char), *p = buf;
    for (int i = 0; i < n; i++) {
        size_t L = strlen(fps[i]) + 1;
        memcpy(p, fps[i], L);
        p += L;
        sfree(fps[i]);
    }
    sfree(fps);
    *p = '\0';

    /*
     * In a portable install this belongs in the ini, like everything else.
     *
     * It used to go to the registry unconditionally - so the offer order did
     * not travel with a portable install, and writing it left a trace on every
     * machine the stick was plugged into. The order is not cosmetic: it decides
     * which keys a server is offered first, and each key it does not want costs
     * one of the attempts before a lockout.
     */
    if (!kitty_inifile_registry_authoritative() && kitty_inifile_file()) {
        /* written in place, a shorter list leaving no tail - never cleared
         * first (kageant_ini_numbered_write) */
        const char **items = snewn(n ? n : 1, const char *);
        int k = 0;
        for (char *q = buf; *q && k < n; q += strlen(q) + 1)
            items[k++] = q;
        kageant_set_note(kageant_ini_numbered_write("keyorder", items, k),
                         "keyorder");
        sfree(items);
        sfree(buf);
        return;
    }

    kageant_set_note(kitty_settings_reg_set(KS_HIVE_FIXED, KAGEANT_REG_ORDER,
                                            REG_MULTI_SZ, buf,
                                            (DWORD)total) == 1,
                     KAGEANT_REG_ORDER);
    sfree(buf);
}

/* KiTTY: the forwarding targets (kitty_agentfwd.c), in order. A policy's
 * list (subkey ForwardTargets, values 1, 2, ...) first, else kitty.ini
 * where it is authoritative ([Agent] forwardtargetN), else the REG_MULTI_SZ
 * ForwardTargets - the store of the key order. An entry that is neither a
 * pipe path \\.\pipe\<name> nor KAGEANT_FWD_WINDOW is left out. */
static bool kageant_fwd_target_valid(const char *t)
{
    size_t n = strlen(t);
    if (!strcmp(t, KAGEANT_FWD_WINDOW))
        return true;
    return n > 9 && n < 256 && !strncmp(t, "\\\\.\\pipe\\", 9) &&
        !strchr(t + 9, '\\');
}

int kageant_fwd_targets_policy(void)
{
    char **pl = NULL;
    int src, i, n = kitty_settings_policy_list_dup(
        KS_FORWARDTARGETS_SUBKEY, KS_FORWARDTARGETS_PREFIX, &pl, &src);
    for (i = 0; i < n; i++)
        free(pl[i]);
    free(pl);
    return n > 0;
}

/* A numbered [Agent] list (startupkeyN, keyorderN, forwardtargetN) is read
 * from kitty.ini: kitty.ini in charge, or the registry in charge without
 * the list (value absent or empty). kitty.ini in charge never reads the
 * registry list. Writes: the store in charge only. */
static int kageant_list_from_ini(const char *regname)
{
    DWORD type = 0, sz = 0;
    char *buf;
    int none;
    if (!kitty_inifile_file())
        return 0;
    if (!kitty_inifile_registry_authoritative())
        return 1;
    buf = kitty_settings_reg_value_dup(KS_HIVE_FIXED, regname, &type, &sz);
    none = !buf || type != REG_MULTI_SZ || !buf[0];
    free(buf);
    return none;
}

int kageant_fwd_targets_get(char ***out)
{
    char **list = NULL, **pl = NULL;
    int n = 0, np, i;

    /* a policy's list replaces the user's */
    np = kitty_settings_policy_list_dup(KS_FORWARDTARGETS_SUBKEY,
                                        KS_FORWARDTARGETS_PREFIX, &pl, NULL);
    if (np > 0) {
        for (i = 0; i < np; i++) {
            if (kageant_fwd_target_valid(pl[i])) {
                list = sresize(list, n + 1, char *);
                list[n++] = dupstr(pl[i]);
            }
            free(pl[i]);
        }
        free(pl);
        *out = list;
        return n;
    }
    free(pl);

    if (kageant_list_from_ini(KAGEANT_REG_FWDTARGETS)) {
        char key[48], *val;
        int i, gap;
        for (i = 1, gap = 0; gap < 8; i++) {
            snprintf(key, sizeof(key), "%s%d", KI_AGENT_FORWARDTARGET, i);
            /* store-pairs: read file Agent * - the numbered [Agent] lists startupkeyN, keyorderN and forwardtargetN */
            val = kageant_ini_read_dup(key);
            if (!val) { gap++; continue; }
            gap = 0;
            if (kageant_fwd_target_valid(val)) {
                list = sresize(list, n + 1, char *);
                list[n++] = val;
            } else {
                sfree(val);
            }
        }
    } else {
        DWORD type = 0, sz = 0;
        char *buf = kitty_settings_reg_value_dup(KS_HIVE_FIXED,
                                                 KAGEANT_REG_FWDTARGETS,
                                                 &type, &sz);
        if (buf && type == REG_MULTI_SZ && sz > 0) {
            for (char *p = buf; p < buf + sz && *p; p += strlen(p) + 1) {
                if (!kageant_fwd_target_valid(p))
                    continue;
                list = sresize(list, n + 1, char *);
                list[n++] = dupstr(p);
            }
        }
        sfree(buf);
    }
    *out = list;
    return n;
}

/* 1 stored; 0 not (kageant_set_note keeps the reason for the box) */
int kageant_fwd_targets_set(char *const *targets, int n)
{
    if (kitty_store_readonly())
        return 0;
    if (!kitty_inifile_registry_authoritative() && kitty_inifile_file())
        return kageant_set_note(
            kageant_ini_numbered_write(KI_AGENT_FORWARDTARGET,
                                       (const char *const *)targets, n),
            KI_AGENT_FORWARDTARGET);
    {
        /* each entry with its NUL, then the closing NUL. An empty list
         * is two NULs. */
        size_t total = 1;
        char *buf, *p;
        int i, ok;
        for (i = 0; i < n; i++)
            total += strlen(targets[i]) + 1;
        if (!n)
            total = 2;
        buf = snewn(total, char);
        memset(buf, 0, total);
        p = buf;
        for (i = 0; i < n; i++) {
            size_t len = strlen(targets[i]) + 1;
            memcpy(p, targets[i], len);
            p += len;
        }
        ok = kitty_settings_reg_set(KS_HIVE_FIXED, KAGEANT_REG_FWDTARGETS,
                                    REG_MULTI_SZ, buf, (DWORD)total) == 1;
        sfree(buf);
        return kageant_set_note(ok, KAGEANT_REG_FWDTARGETS);
    }
}

/* KiTTY: apply the saved offer order to the currently loaded keys. Called at
 * startup once StartupKeys have been re-added. */
void kageant_apply_saved_order(void)
{
    DWORD type = 0, sz = 0;

    /* The ini first, where it is authoritative - see kageant_save_key_order.
     * Registry in charge without a stored order: the ini's. */
    if (kageant_list_from_ini(KAGEANT_REG_ORDER)) {
        char key[32], val[512];
        char **fps = NULL;
        int n = 0, i, gap;
        for (i = 1, gap = 0; gap < 8; i++) {
            snprintf(key, sizeof(key), "keyorder%d", i);
            /* store-pairs: read file Agent * - the numbered [Agent] lists startupkeyN and keyorderN */
            kitty_inifile_read(KI_SECTION_AGENT, key, val, sizeof(val));
            if (!val[0]) { gap++; continue; }
            gap = 0;
            fps = sresize(fps, n + 1, char *);
            fps[n++] = dupstr(val);
        }
        if (n) {
            pageant_apply_key_order(fps, n);
            for (i = 0; i < n; i++)
                sfree(fps[i]);
        }
        sfree(fps);
        return;
    }

    {
        char *buf = kitty_settings_reg_value_dup(KS_HIVE_FIXED,
                                                 KAGEANT_REG_ORDER, &type, &sz);
        if (buf && type == REG_MULTI_SZ && sz > 0) {
            int n = 0;
            for (char *p = buf; *p; p += strlen(p) + 1)
                n++;
            char **fps = snewn(n ? n : 1, char *);
            int i = 0;
            for (char *p = buf; *p; p += strlen(p) + 1)
                fps[i++] = p;
            pageant_apply_key_order(fps, n);
            sfree(fps);
        }
        sfree(buf);
    }
}

/* KiTTY (Patrick Cernko) private-key usage confirmation. Installed into the
 * agent core via kageant_confirm_hook below. Prompt the user before
 * allowing the key to sign when the global "Confirm every key use" toggle
 * is on, or when the key's comment requests confirmation for just that
 * key. Returns 0 to refuse, nonzero to allow. */
extern int (*kageant_confirm_hook)(const char *comment, int key_confirm,
                                  const char *fp,
                                  const struct kageant_dest *dest,
                                  const struct kageant_holder *holder);

int kageant_ipc_blocked(int op, const char *fp)
{
    int blocked;
    if (op == KAGEANT_MUT_ADD)
        blocked = kageant_policy_get(KI_AGENT_BLOCKIPCADD, "BlockIpcAdd");
    else   /* remove and remove-all share the one switch */
        blocked = kageant_policy_get(KI_AGENT_BLOCKIPCREMOVE, "BlockIpcRemove");
    if (blocked)
        kageant_audit_use(op == KAGEANT_MUT_ADD    ? "add" :
                          op == KAGEANT_MUT_REMOVE ? "remove" : "remove-all",
                          fp, NULL, "blocked", "ipc-policy",
                          pageant_external_pid);
    return blocked;
}

/* kageant_fwd_blocked_hook (pageant.h): a key change or a lock on a
 * connection bound for agent forwarding. Refused while "Refuse key changes
 * from a forwarded agent" is on (the default), with the operation's record
 * (result blocked, reason forwarded) as the IPC policy writes it. */
int kageant_fwd_blocked(int op, const char *fp)
{
    if (!kageant_blockforwarded_get())
        return 0;
    kageant_audit_use(op == KAGEANT_MUT_ADD        ? "add" :
                      op == KAGEANT_MUT_REMOVE     ? "remove" :
                      op == KAGEANT_MUT_REMOVE_ALL ? "remove-all" :
                      op == KAGEANT_MUT_LOCK       ? "lock" : "unlock",
                      fp, NULL, "blocked", "forwarded", pageant_external_pid);
    return 1;
}

void kageant_trace_notice(const char *title, const char *text);

/* The name of a key in the hints: its comment, else its fingerprint. */
static char *kageant_hint_name(const char *fp, const char *comment)
{
    return dupstr(comment && *comment ? comment : (fp ? fp : ""));
}

char *kageant_rules_apply_hint(const char *fp, const char *comment)
{
    char *sum, *name, *out;
    if (!fp || !*fp)
        return NULL;
    sum = kar_store_dest_summary(kar_store_get(), fp, 3);
    if (!sum)
        return NULL;
    name = kageant_hint_name(fp, comment);
    out = dupprintf(KT_KA_RULES_APPLY_FMT, name, sum);
    sfree(name);
    sfree(sum);
    return out;
}

char *kageant_rules_kept_hint(const char *fp, const char *comment)
{
    char *sum, *name, *out;
    if (!fp || !*fp)
        return NULL;
    sum = kar_store_dest_summary(kar_store_get(), fp, 3);
    if (!sum)
        return NULL;
    sfree(sum);
    name = kageant_hint_name(fp, comment);
    out = dupprintf(KT_KA_RULES_KEPT_ONE_FMT, name);
    sfree(name);
    return out;
}

/* The keys with rules a removal took out, for one hint after it. */
static int g_kept_n = 0;
static char *g_kept_name = NULL;

void kageant_rules_kept_add(const char *fp, const char *comment)
{
    char *sum;
    if (!fp || !*fp)
        return;
    sum = kar_store_dest_summary(kar_store_get(), fp, 3);
    if (!sum)
        return;
    sfree(sum);
    if (!g_kept_n++)
        g_kept_name = kageant_hint_name(fp, comment);
}

/* every key with rules the agent holds now - before a Remove All */
void kageant_rules_kept_held(void)
{
    kar_store *st = kar_store_get();
    for (size_t i = 0; i < st->nkeys; i++)
        if (st->keys[i].blob && st->keys[i].blob->len &&
            pageant_key_present_by_blob(ptrlen_from_strbuf(st->keys[i].blob)))
            kageant_rules_kept_add(st->keys[i].fp, st->keys[i].comment);
}

char *kageant_rules_kept_take(void)
{
    char *out = NULL;
    if (g_kept_n == 1)
        out = dupprintf(KT_KA_RULES_KEPT_ONE_FMT, g_kept_name);
    else if (g_kept_n > 1)
        out = dupprintf(KT_KA_RULES_KEPT_MANY_FMT, g_kept_n);
    g_kept_n = 0;
    sfree(g_kept_name);
    g_kept_name = NULL;
    return out;
}

void kageant_rules_hint_notice(const char *title, const char *text)
{
    if (!text || !kageant_notify_get() || !traywindow)
        return;
    kageant_trace_notice(title, text);
    kitty_notice_show(title, text, KAGEANT_NOTICE_INFO,
                      kageant_notice_seconds(10), traywindow,
                      KAGEANT_WM_NOTICE_CLICK);
}

/* " by ssh-add.exe (PID 1234)" for the requesting process of an external
 * request, "" when it is not known (sfree it). */
static char *kageant_requester_text(void)
{
    char *proc;
    if (pageant_external_pid) {
        HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE,
                               (DWORD)pageant_external_pid);
        char *path = h ? kitty_process_image_path_dup(h) : NULL;
        if (path) {
            const char *base = strrchr(path, '\\');
            proc = dupprintf(KT_KA_BY_PROGRAM_PID_FMT,
                             base ? base + 1 : path, pageant_external_pid);
            sfree(path);
        } else {
            proc = dupprintf(KT_KA_BY_PID_FMT, pageant_external_pid);
        }
        if (h)
            CloseHandle(h);
        return proc;
    }
    if (pageant_external_wmcd)
        return dupstr(KT_KA_BY_WMCD);
    return dupstr("");
}

void kageant_do_mutation_notice(int op, const char *comment, const char *fp)
{
    char *proc;
    const char *title;
    char *text, *hint;

    /* Audited BEFORE the notify gate: turning notices off must never turn
     * the audit trail off with it. */
    if (op == KAGEANT_MUT_ADD)          /* with the key's rules (ssh-add -h) */
        kageant_audit_add(fp, comment, "ipc", pageant_external_pid, NULL);
    else
        kageant_audit_use(op == KAGEANT_MUT_REMOVE ? "remove" : "remove-all",
                          fp, comment, "done", "ipc", pageant_external_pid);

    /* KiTTY: the key's destination rules - in force for an added key,
     * kept for a removed one (the remove-all count taken either way) */
    hint = op == KAGEANT_MUT_ADD    ? kageant_rules_apply_hint(fp, comment) :
           op == KAGEANT_MUT_REMOVE ? kageant_rules_kept_hint(fp, comment) :
                                      kageant_rules_kept_take();
    if (!kageant_notify_get() || !traywindow) {
        sfree(hint);
        return;
    }

    proc = kageant_requester_text();

    title = op == KAGEANT_MUT_ADD    ? KT_KA_NOTICE_KEY_ADDED :
            op == KAGEANT_MUT_REMOVE ? KT_KA_NOTICE_KEY_REMOVED :
                                       KT_KA_NOTICE_ALL_KEYS_REMOVED;
    if (op == KAGEANT_MUT_REMOVE_ALL)
        text = dupprintf(KT_KA_ALL_KEYS_REMOVED_FMT, proc);
    else
        text = dupprintf("%s%s:\n%s",
                         op == KAGEANT_MUT_ADD
                             ? KT_KA_KEY_ADDED_TEXT
                             : KT_KA_KEY_REMOVED_TEXT,
                         proc, comment && *comment ? comment : KT_KA_NO_COMMENT);
    if (hint) {
        char *t2 = dupprintf("%s\n\n%s", text, hint);
        sfree(text);
        text = t2;
        sfree(hint);
    }
    kageant_trace_notice(title, text);
    kitty_notice_show(title, text,
                      op == KAGEANT_MUT_ADD ? KAGEANT_NOTICE_INFO
                                            : KAGEANT_NOTICE_WARN,
                      kageant_notice_seconds(8), traywindow,
                      KAGEANT_WM_NOTICE_CLICK);
    sfree(text);
    sfree(proc);
}

/* Test builds with KITTY_TEST_NOTICE_TRACE=<file>: a notice's title and text,
 * one line appended (a line break written as " / "), for a test harness:
 * the text of a notice is painted and cannot be read from outside. */
void kageant_trace_notice(const char *title, const char *text)
{
#ifdef KITTY_TEST_BUILD_LABEL
    const char *tp = getenv("KITTY_TEST_NOTICE_TRACE");
    FILE *f;
    if (!tp || !*tp || (f = fopen(tp, "a")) == NULL)
        return;
    fprintf(f, "notice title=%s text=", title);
    for (; *text; text++) {
        if (*text == '\n')
            fputs(" / ", f);
        else
            fputc(*text, f);
    }
    fputc('\n', f);
    fclose(f);
#else
    (void)title;
    (void)text;
#endif
}

/* A request by window messages (WM_COPYDATA, the IPC of PuTTY before
 * 0.75; KiTTY++'s own programs use it only when the named pipe cannot be
 * opened). Its sender cannot be identified - the window it passes is its
 * own choice - so the notice shows no program: one notice per run, served or refused,
 * and a refusal is recorded without a pid. */
static bool g_wmcd_noticed = false;

int kageant_wmcopydata_request(void)
{
    int allow = kageant_allowwmcopydata_get();

    if (!allow)
        kageant_audit_refused("window-messages", 0, NULL);   /* 103 */
    if (!g_wmcd_noticed && kageant_notify_get() && traywindow) {
        const char *text = allow ? KT_KA_WMCD_TEXT : KT_KA_WMCD_REFUSED_TEXT;
        g_wmcd_noticed = true;
        kageant_trace_notice(KT_KA_NOTICE_WMCOPYDATA, text);
        kitty_notice_show(KT_KA_NOTICE_WMCOPYDATA, text, KAGEANT_NOTICE_WARN,
                          kageant_notice_seconds(15), traywindow,
                          KAGEANT_WM_NOTICE_SECURITY);
    }
    return allow;
}

/* kageant_nokey_hook (pageant.h): the SSH-2 key list a program received
 * was empty although kageant holds SSH-2 keys - their destination rules
 * left every one out. The core reports it once per connection. On the
 * record first (event 104, result no-key-offered, reason the token), the
 * notice setting aside; then the notice: the program, the server of the
 * connection, the reason. */
void kageant_do_nokey(const char *reason, unsigned long pid,
                      const struct kageant_dest *dest)
{
    char *path, *who, *server, *first, *text;
    const char *why;

    kageant_audit_restricted(NULL, NULL, "no-key-offered", reason, pid,
                             dest, NULL);
    if (!kageant_notify_get() || !traywindow)
        return;

    path = pid ? kageant_req_path_dup(pid) : NULL;
    if (path) {
        const char *base = strrchr(path, '\\');
        who = dupstr(base ? base + 1 : path);
        sfree(path);
    } else if (pid) {
        who = dupprintf(KT_KA_NOKEY_PROGRAM_PID_FMT, pid);
    } else {
        who = dupstr(KT_KA_NOKEY_PROGRAM);
    }
    why = !strcmp(reason, KAR_WHY_STORE_DAMAGED) ? KT_KA_NOKEY_WHY_DAMAGED :
          !strcmp(reason, KAR_WHY_BIND_FAILED) ? KT_KA_NOKEY_WHY_BIND_FAILED :
          !strcmp(reason, KAR_WHY_FWD_HOP) ? KT_KA_NOKEY_WHY_FORWARDED :
          KT_KA_NOKEY_WHY_DESTINATION;
    server = kageant_dest_server_text(dest);
    first = server ? dupprintf(KT_KA_NOKEY_FMT, who, server) :
                     dupprintf(KT_KA_NOKEY_NOSERVER_FMT, who);
    text = dupprintf("%s\n%s", first, why);
    kageant_trace_notice(KT_KA_NOTICE_NO_KEY, text);
    kitty_notice_show(KT_KA_NOTICE_NO_KEY, text, KAGEANT_NOTICE_WARN,
                      kageant_notice_seconds(12), traywindow,
                      KAGEANT_WM_NOTICE_CLICK);
    sfree(text);
    sfree(first);
    sfree(server);
    sfree(who);
}

/* ---------------------------------------------------------------------------
 * KiTTY: the agent lock, frontend half (the core is in pageant.c, the flags
 * are described in pageant.h).
 * ------------------------------------------------------------------------- */

/* May a program lock/unlock over the pipe? The core checks this on every
 * external SSH_AGENTC_LOCK / UNLOCK. */
int kageant_ipc_lock_allowed(void)
{
    return kageant_allowipclock_get();
}

/* A program's lock request was handled (pageant.h kageant_lock_event_hook).
 * Always in the agent log; a notice showing the program when it actually
 * locked or unlocked, or when its tenth wrong passphrase shut unlocking over
 * IPC - a refused request (the setting is off, a wrong passphrase, the wait
 * after one, unlocking shut) is a log line only, so a program cannot raise
 * notices at will. */
void kageant_do_lock_event(int op, int result)
{
    char *proc;
    char *text;

    kageant_audit_use(op ? "unlock" : "lock", NULL, NULL,
                      result == 0 ? "done" : result == 1 ? "refused" :
                      result == 3 ? "waiting" : result == 4 ? "unlock-shut" :
                      result == 5 ? "shut" : "blocked",
                      result == 2 ? "ipc-policy" : "ipc", pageant_external_pid);
    if ((result != 0 && result != 4) || !traywindow)
        return;
    proc = kageant_requester_text();
    if (result == 4) {
        text = dupprintf(KT_KA_UNLOCK_GUESSED_FMT, proc);
        kitty_notice_show(KT_KA_NOTICE_UNLOCK_SHUT, text,
                          KAGEANT_NOTICE_WARN, kageant_notice_seconds(10),
                          traywindow, KAGEANT_WM_NOTICE_CLICK);
        sfree(text);
        sfree(proc);
        return;
    }
    text = dupprintf(op ? KT_KA_UNLOCKED_BY_FMT : KT_KA_LOCKED_BY_FMT, proc);
    sfree(proc);
    kitty_notice_show(op ? KT_KA_NOTICE_UNLOCKED : KT_KA_NOTICE_LOCKED, text,
                      op ? KAGEANT_NOTICE_INFO : KAGEANT_NOTICE_WARN,
                      kageant_notice_seconds(10), traywindow,
                      KAGEANT_WM_NOTICE_CLICK);
    sfree(text);
}

/* "Action when Windows is locked: Re-encrypt the keys" - the keys that
 * were unlocked (decrypted) when Windows locked, by public blob: at Windows
 * unlock their passphrases are prompted for again. */
static strbuf **g_winlock_blobs = NULL;
static int g_nwinlock_blobs = 0;

static void kageant_winlock_note(ptrlen blob, void *ctx)
{
    (void)ctx;
    g_winlock_blobs = sresize(g_winlock_blobs, g_nwinlock_blobs + 1, strbuf *);
    g_winlock_blobs[g_nwinlock_blobs++] = strbuf_dup(blob);
}

extern void win_add_keyfile(Filename *filename, bool encrypted);   /* windows/pageant.c */

/* The Windows session locked (or a remote desktop disconnected) / unlocked.
 * WM_WTSSESSION_CHANGE in windows/pageant.c calls this. */
void kageant_winlock_session(int locked)
{
    if (locked) {
        int mode = kageant_winlock_mode();
        if (mode == 0)
            return;                      /* keep the agent working (default) */
        if (mode == 2) {
            /* Which keys are unlocked now - requested again at Windows unlock
             * - then all of them back to their encrypted state. A key with no
             * passphrase cannot be re-encrypted: the lock below keeps it from
             * being used meanwhile. */
            int i;
            for (i = 0; i < g_nwinlock_blobs; i++)
                strbuf_free(g_winlock_blobs[i]);
            g_nwinlock_blobs = 0;
            pageant_foreach_decrypted_reencryptable(kageant_winlock_note, NULL);
            pageant_reencrypt_all();
            kageant_audit_use("reencrypt-all", NULL, NULL, "done", "windows-lock", 0);
        }
        pageant_lock_set(PAGEANT_LOCK_WINDOWS, true);
        kageant_audit_use("lock", NULL, NULL, "done", "windows-lock", 0);
        return;
    }

    /* Windows unlocked: whatever the setting is NOW, a lock it set goes. */
    if (pageant_lock_flags() & PAGEANT_LOCK_WINDOWS) {
        pageant_lock_set(PAGEANT_LOCK_WINDOWS, false);
        kageant_audit_use("unlock", NULL, NULL, "done", "windows-unlock", 0);
    }
    if (g_nwinlock_blobs) {
        /* The keys it re-encrypted: the ones with a key file are decrypted
         * again from it right away (the key list's Decrypt - one passphrase
         * prompt each, or Windows Hello). The others - added over the pipe,
         * or their stick is gone - prompt on first use, and a notice
         * reports it. */
        int i, left = 0;
        int n = g_nwinlock_blobs;
        strbuf **blobs = g_winlock_blobs;
        g_winlock_blobs = NULL;
        g_nwinlock_blobs = 0;
        for (i = 0; i < n; i++) {
            char *path = kageant_file_of_blob(ptrlen_from_strbuf(blobs[i]));
            if (path && GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES) {
                Filename *fn = filename_from_str(path);
                win_add_keyfile(fn, false);
                filename_free(fn);
            } else {
                left++;
            }
            sfree(path);
            strbuf_free(blobs[i]);
        }
        sfree(blobs);
        if (left && traywindow) {
            char *text = dupprintf(KT_KA_REENCRYPTED_LEFT_FMT, left);
            kitty_notice_show(KT_KA_NOTICE_REENCRYPTED, text, KAGEANT_NOTICE_INFO,
                              kageant_notice_seconds(10), traywindow,
                              KAGEANT_WM_NOTICE_CLICK);
            sfree(text);
        }
        keylist_update();
    }
}

/* The comment convention. Checked once at ADD time (via
 * kageant_comment_confirm_hook) on EVERY add path, turning the convention
 * into the real, sticky per-key flag. There is deliberately no sign-time
 * re-check of the comment: it could not distinguish a flag the user cleared
 * in Key details from one that was never set, so it would silently
 * override that "No". The per-key flag is the single source of truth at
 * sign time. */
int kageant_comment_wants_confirm(const char *comment)
{
    return comment &&
        (strstr(comment, "confirmation") ||
         strstr(comment, "need confirm") ||
         strstr(comment, "needs confirm"));
}

/* Storm protection: at most one confirm box on screen, and a user-set
 * "deny everything from now on" latch. See kageant_do_confirm. */
static int g_confirm_active = 0;    /* a confirm box is up right now */
static int g_confirm_suppress = 0;  /* user chose "deny & stop asking" */

/* Called when the user opens the key list - a deliberate "I am dealing with
 * this now" action, so lift any confirm-suppress latch they set during a
 * storm. */
void kageant_confirm_resume(void)
{
    g_confirm_suppress = 0;
}

int kageant_confirm_suppressed(void)
{
    return g_confirm_suppress;
}

static int kageant_confirm_ask(const char *comment, int key_confirm,
                               const char *fp, const char *box,
                               const char *dest, const char *fwd,
                               const char *held,
                               const struct kageant_holder *holder);

/* The "Held by:" line of a forwarded key's confirmation and notice: the
 * program, then the pipe or the window. NULL for kageant's own keys. */
static char *kageant_held_line(const struct kageant_holder *h)
{
    const char *base;
    if (!h || !h->target)
        return NULL;
    base = h->program ? strrchr(h->program, '\\') : NULL;
    return dupprintf(KT_KA_HELD_BY_FMT,
                     h->program ? (base ? base + 1 : h->program)
                                : KT_KAF_HELD_UNKNOWN,
                     strcmp(h->target, KAGEANT_FWD_WINDOW) ? h->target
                                                           : KT_KAF_WINDOW_ROW);
}

int kageant_do_confirm(const char *comment, int key_confirm, const char *fp,
                       const struct kageant_dest *d,
                       const struct kageant_holder *holder)
{
    int mode = kageant_confirm_mode();
    /* A key set to Hello confirm always asks, whatever the global mode: the
     * mode is a plain setting that same-user code can write, the Hello check
     * is what that code cannot fake. Otherwise: Every use -> always; By
     * comment -> only if this key's own flag is set (the comment merely
     * seeds that flag when the key is added, so a per-key "No" set in Key
     * details wins); Never -> never. */
    int needs = (key_confirm == 2) ||
                (mode == KAGEANT_CONFIRM_YES) ||
                (mode == KAGEANT_CONFIRM_AUTO && key_confirm);
    char *box, *dest, *fwd, *held;
    int allowed;
    if (!needs)
        return 1;   /* this key does not require usage confirmation */

    /* The server the key is for, when the client sent a verified
     * session-bind: lines for the box, fields for the log. A forwarded
     * key: the agent holding it, a line under the key, its record
     * forward-confirm. */
    box = kageant_dest_box_text(d);
    kageant_dest_fields(d, &dest, &fwd);
    held = kageant_held_line(holder);
    allowed = kageant_confirm_ask(comment, key_confirm, fp, box, dest, fwd,
                                  held, holder);
    sfree(box);
    sfree(dest);
    sfree(fwd);
    sfree(held);
    return allowed;
}

/* The confirmation itself: box = the destination's lines (NULL: no
 * session-bind), dest and fwd = its agent log fields, held = the "Held
 * by:" line, holder = the agent holding the key (NULL: kageant's own). */
static int kageant_confirm_ask(const char *comment, int key_confirm,
                               const char *fp, const char *box,
                               const char *dest, const char *fwd,
                               const char *held,
                               const struct kageant_holder *holder)
{
    const char *keyname0 = comment && *comment ? comment : KT_KA_UNNAMED_KEY;
    /* the key's name, the Held by line under it */
    char *keyname = held ? dupprintf("%s\n%s", keyname0, held)
                         : dupstr(keyname0);
    int allowed;

    /* The user hit "deny & stop asking" during a storm: keep denying, no box. */
    if (g_confirm_suppress) {
        kageant_audit_use_holder("confirm", fp, comment, "denied",
                                 "suppress-latch", 0, dest, fwd, holder);
        sfree(keyname);
        return 0;
    }

    /* One box at a time. A hostile client can fire many sign requests; the
     * MessageBox modal loop pumps messages, so a second request can arrive
     * and stack another box on top. Deny the pile-up rather than let a bad
     * client fill the screen while the user is trying to say no. */
    if (g_confirm_active) {
        kageant_audit_use_holder("confirm", fp, comment, "denied", "pileup",
                                 0, dest, fwd, holder);
        sfree(keyname);
        return 0;
    }

    /*
     * Windows Hello instead of a button - when this key's own mode sets it,
     * or the global [Agent] helloconfirm toggle upgrades every confirmation.
     * A click can be synthesized by same-user code; the Hello prompt cannot.
     *
     * FAIL CLOSED, never a Yes/No fallback: falling back to the box would
     * convert the gate back to exactly what it replaced, precisely in the
     * remote-driving scenario where Hello is unavailable. The refusal is
     * announced, because the remote symptom is a bare "Permission denied".
     */
    if (key_confirm == 2 || kageant_hello_get()) {
        char *msg;
        int hr;

        g_confirm_active = 1;
        /* the question holds the key's name alone, the Held by line under
         * it */
        if (held) {
            char *q = dupprintf(KT_KA_HELLO_ALLOW_USE_FMT, keyname0);
            msg = box ? dupprintf("%s\n%s\n%s", q, held, box)
                      : dupprintf("%s\n%s", q, held);
            sfree(q);
        } else {
            msg = box ?
                dupprintf(KT_KA_HELLO_ALLOW_USE_DEST_FMT, keyname0, box) :
                dupprintf(KT_KA_HELLO_ALLOW_USE_FMT, keyname0);
        }
        sfree(keyname);
        /* test builds: the prompt's text for a harness (a guest has no
         * Windows Hello to show it) */
        kageant_trace_notice(KT_CAP_KA_CONFIRM_KEY_USAGE, msg);
        hr = kitty_hello_verify(traywindow, msg);
        sfree(msg);
        g_confirm_active = 0;

        allowed = (hr == KITTY_HELLO_VERIFIED);
        kageant_audit_use_holder("confirm", fp, comment,
                                 allowed ? "allowed" : "denied",
                                 hr == KITTY_HELLO_VERIFIED    ? "hello-verified" :
                                 hr == KITTY_HELLO_DENIED      ? "hello-denied" :
                                 hr == KITTY_HELLO_UNAVAILABLE ? "hello-unavailable" :
                                                                 "hello-error", 0,
                                 dest, fwd, holder);
        if (!allowed && hr != KITTY_HELLO_DENIED && traywindow)
            kitty_notice_show(
                KT_KA_NOTICE_USE_DENIED,
                hr == KITTY_HELLO_UNAVAILABLE ?
                KT_KA_USE_DENIED_UNAVAILABLE :
                KT_KA_USE_DENIED_ERROR,
                KAGEANT_NOTICE_WARN, kageant_notice_seconds(12),
                traywindow, KAGEANT_WM_NOTICE_CLICK);
        return allowed;
    }

    g_confirm_active = 1;
    {
        /* the destination's lines go under the key, a blank line between */
        char *keytext = box ? dupprintf("%s\n\n%s", keyname, box) :
                              dupstr(keyname);
        char *msg = dupprintf(KT_KA_CONFIRM_USE_FMT, keytext);
        int r;
        sfree(keytext);
        sfree(keyname);
        r = MessageBox(NULL, msg, KT_CAP_KA_CONFIRM_KEY_USAGE,
                       MB_ICONQUESTION | MB_YESNOCANCEL | MB_SYSTEMMODAL |
                       MB_DEFBUTTON2);   /* default No */
        sfree(msg);
        g_confirm_active = 0;

        kageant_audit_use_holder("confirm", fp, comment,
                                 r == IDYES ? "allowed" : "denied",
                                 r == IDYES    ? "click-allow" :
                                 r == IDCANCEL ? "click-cancel-latch" : "click-deny",
                                 0, dest, fwd, holder);
        if (r == IDCANCEL) {
            g_confirm_suppress = 1;
            if (kageant_notify_get() && traywindow)
                kitty_notice_show(
                    KT_KA_NOTICE_CONFIRM_BLOCKED,
                    KT_KA_CONFIRM_BLOCKED_TEXT,
                    KAGEANT_NOTICE_WARN, kageant_notice_seconds(10),
                    traywindow, KAGEANT_WM_NOTICE_CLICK);
            return 0;
        }
        return (r == IDYES);
    }
}

/* kageant_rules_remove_hook (pageant.h, kageant -R): every destination rule
 * of a key to go - only on a person's word at the desktop. The box is the
 * kind the confirmation of a key use is (system-modal, No the default), a
 * Windows Hello check instead while [Agent] helloconfirm is on (fail
 * closed). No, Hello refused, another confirmation already up, or no
 * interactive desktop (locked, a service session): the rules stay. Event
 * 116 records it: result removed (restrict empty) or refused, reason cli. */
static int kageant_desktop_interactive(void)
{
    HDESK d = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
    if (!d)
        return 0;
    CloseDesktop(d);
    return 1;
}

bool kageant_requester_is_self(unsigned long pid)
{
    char *self = kitty_module_path_dup(NULL);
    bool same = self && kitty_pid_runs_file(pid, self, NULL);
    sfree(self);
    return same;
}

int kageant_rules_remove_confirm(const char *fp, const char *comment,
                                 const char *rules, unsigned long pid)
{
    char *path = pid ? kageant_req_path_dup(pid) : NULL;
    char *who, *text;
    const char *sha = fp ? strstr(fp, "SHA256:") : NULL;
    int ok = 0, nodesk = 0;

    if (path) {
        const char *base = strrchr(path, '\\');
        who = dupprintf("%s (%s)", base ? base + 1 : path, path);
    } else if (pid) {
        who = dupprintf(KT_KA_PROGRAM_PID_FMT, pid);
    } else if (pageant_external_wmcd) {
        who = dupstr(KT_KA_WMCD_PROGRAM);
    } else {
        who = dupstr(KT_KA_RULES_RM_SELF);
    }
    text = dupprintf(KT_KA_RULES_RM_Q_FMT, who,
                     comment && *comment ? comment : KT_KA_UNNAMED_KEY,
                     sha ? sha : (fp ? fp : ""), rules ? rules : "");
    if (!kageant_desktop_interactive()) {
        ok = 0;
        nodesk = 1;
    } else if (g_confirm_active) {
        ok = 0;
    } else if (kageant_hello_get()) {
        g_confirm_active = 1;
        ok = kitty_hello_verify(traywindow, text) == KITTY_HELLO_VERIFIED;
        g_confirm_active = 0;
    } else {
        int r;
        g_confirm_active = 1;
        r = MessageBox(NULL, text, KT_CAP_KA_RULES_REMOVE,
                       MB_ICONWARNING | MB_YESNO | MB_SYSTEMMODAL |
                       MB_DEFBUTTON2);   /* default No: the rules stay */
        g_confirm_active = 0;
        ok = (r == IDYES);
    }
    kageant_audit_rules_ex(fp, comment, ok ? "removed" : "refused", "cli",
                           pid, ok ? "" : NULL);
    sfree(text);
    sfree(who);
    sfree(path);
    return ok ? 1 : (nodesk ? 2 : 0);
}

/* KiTTY: show a short tray balloon when a key is used to authenticate. Installed
 * into the agent core via kageant_notify_hook; gated by the "Notify when a key
 * is used" toggle (default on). Non-blocking (no Sleep). */
extern void (*kageant_notify_hook)(const char *comment,
                                   const char *fingerprint,
                                   const struct kageant_holder *holder);
/* KiTTY: the key list tints a row for a moment when that key is used, so a
 * signature you did not expect is visible while it happens. Amber = refused,
 * blue = signed, matching the notice windows. Keyed by public blob: the list
 * is keyed that way too, and comments repeat or are empty. A handful of slots
 * is plenty - the tint lasts a second. */
#define KAGEANT_FLASH_SLOTS 8
#define KAGEANT_FLASH_MS    1200
static struct kageant_flash {
    char *fp;            /* SHA256 fingerprint string, as the rows carry */
    DWORD until;
    int allowed;
} g_flash[KAGEANT_FLASH_SLOTS];

/* 1 and the verdict if this key was used within the last KAGEANT_FLASH_MS. */
int kageant_flash_get(const char *fingerprint, int *allowed)
{
    DWORD now = GetTickCount();
    int i;
    if (!fingerprint)
        return 0;
    for (i = 0; i < KAGEANT_FLASH_SLOTS; i++) {
        if (!g_flash[i].fp || strcmp(g_flash[i].fp, fingerprint))
            continue;
        if ((int)(g_flash[i].until - now) <= 0)
            return 0;
        if (allowed)
            *allowed = g_flash[i].allowed;
        return 1;
    }
    return 0;
}

/* Any tint still live? The key list keeps its repaint timer only while so. */
int kageant_flash_any(void)
{
    DWORD now = GetTickCount();
    int i;
    for (i = 0; i < KAGEANT_FLASH_SLOTS; i++)
        if (g_flash[i].fp && (int)(g_flash[i].until - now) > 0)
            return 1;
    return 0;
}

void kageant_note_keyuse(const char *fingerprint, const char *comment,
                         int allowed, unsigned long req_pid,
                         const struct kageant_dest *d,
                         const struct kageant_holder *holder)
{
    DWORD now = GetTickCount();
    int i, use = -1;
    char *dest = NULL, *fwd = NULL;
    if (!fingerprint || !*fingerprint)
        return;
    /* THE audit line of the whole feature: what signed (or was refused),
     * and by which process. The COMMENT rides along because that is the
     * name users know a key by - nobody deals in SHA256 strings. The
     * server it signed for rides along when the client sent a verified
     * session-bind (dest, and fwd for agent forwarding hops). A signature a
     * destination rule permitted only through a name read from OpenSSH's
     * known_hosts carries reason "known_hosts". A key another agent holds
     * is recorded as forward-sign with that agent's target and program. */
    if (kitty_audit_enabled())
        kageant_dest_fields(d, &dest, &fwd);
    kageant_audit_use_holder("sign", fingerprint, comment,
                             allowed ? "allowed" : "denied",
                             allowed && d && d->via_known_hosts ?
                             "known_hosts" : NULL, req_pid, dest, fwd,
                             holder);
    sfree(dest);
    sfree(fwd);
    for (i = 0; i < KAGEANT_FLASH_SLOTS; i++)            /* same key again? */
        if (g_flash[i].fp && !strcmp(g_flash[i].fp, fingerprint)) {
            use = i;
            break;
        }
    if (use < 0)
        for (i = 0; i < KAGEANT_FLASH_SLOTS; i++)        /* a free/expired one */
            if (!g_flash[i].fp || (int)(g_flash[i].until - now) <= 0) {
                use = i;
                break;
            }
    if (use < 0)
        use = 0;                                          /* all live: recycle */
    sfree(g_flash[use].fp);
    g_flash[use].fp = dupstr(fingerprint);
    g_flash[use].until = now + KAGEANT_FLASH_MS;
    g_flash[use].allowed = allowed;
    kageant_keylist_flash_changed();     /* windows/pageant.c: repaint + timer */
    if (holder)
        kageant_keylist_fwd_refresh();   /* the forwarded keys as they are now */
}

/* KiTTY: warn ONCE when the in-memory key protection is not working -
 * kageant then holds every key in plain process memory, and a user counting
 * on the CryptProtectMemory design deserves to hear that it is off rather
 * than find out from a dump. On every supported Windows the probe passes, so
 * this notice firing at all means a stripped/emulated system or something
 * hooking the crypt API - itself worth a look. Called from windows/pageant.c
 * once the tray exists (the notice needs a window to click through to); the
 * durable half is the tray-tip line kageant_refresh_tray_tip() adds while
 * the condition holds. The "refuse to hold keys instead" question is policy
 * and stays open in the TODO - this only ends the silence. */
void kageant_warn_unprotected_memory(void)
{
    static int warned = 0;
    if (warned || kitty_protkey_available())
        return;
    warned = 1;
    {
        char kwu_text[512];
        snprintf(kwu_text, sizeof(kwu_text),
                 KT_KA_PROTKEY_WARN_FMT,
                 kitty_protkey_absent() ?
                 KT_PROTKEY_ABSENT_REASON :
                 KT_PROTKEY_HOOKED_REASON);
        kitty_notice_show(KT_KA_NOTICE_UNPROTECTED, kwu_text,
                          KAGEANT_NOTICE_WARN, kageant_notice_seconds(15),
                          traywindow, KAGEANT_WM_NOTICE_CLICK);
    }
}

void kageant_do_notify(const char *comment, const char *fingerprint,
                       const struct kageant_holder *holder)
{
    char *text, *held;
    if (!kageant_notify_get() || !traywindow)
        return;
    /* KiTTY: our own notice window, not a tray balloon (the shell ignores
     * balloon durations and often suppresses them). Blue = kageant info; 5s;
     * click opens View Keys. A forwarded key: the Held by line last, its
     * notice traced (KITTY_TEST_NOTICE_TRACE) - the other key-use notices
     * are not, ten harnesses read that trace. */
    text = dupprintf(KT_KA_KEY_USED_FMT,
                     (comment && *comment) ? comment : KT_KA_UNNAMED_KEY,
                     (fingerprint && *fingerprint) ? "\n" : "",
                     (fingerprint && *fingerprint) ? fingerprint : "");
    held = kageant_held_line(holder);
    if (held) {
        char *t = dupprintf("%s\n%s", text, held);
        sfree(text);
        text = t;
        kageant_trace_notice(KT_KA_NOTICE_KEY_USED, text);
    }
    kitty_notice_show(KT_KA_NOTICE_KEY_USED, text, KAGEANT_NOTICE_INFO,
                      kageant_notice_seconds(5), traywindow,
                      KAGEANT_WM_NOTICE_CLICK);
    sfree(held);
    sfree(text);
}

/* Seam accessor: the "Load keys on startup" tray handler (windows/pageant.c)
 * reports how many key paths were tracked this session. */
int kageant_nloaded(void)
{
    return g_nloaded;
}

/* ------------------------------------------------------------------ *
 * KiTTY: Hello-protected keys - the startup list's side of it.        *
 * ------------------------------------------------------------------ */

/*
 * Swap one tracked path for another (the protected copy replacing the
 * plaintext original it was made from): the entry keeps its slot, its
 * blob (same key) and, unless set otherwise, its load mode. Returns 1
 * replaced, 0 oldpath was not a tracked loaded path.
 */
int kageant_startup_replace_path(const char *oldpath, const char *newpath,
                                 int encrypted)
{
    char *want = kitty_full_path_dup(oldpath);
    char *abspath = kitty_full_path_dup(newpath);
    int i, done = 0;
    if (!want) want = dupstr(oldpath);       /* unresolvable: as given */
    if (!abspath) abspath = dupstr(newpath);
    for (i = 0; i < g_nloaded; i++) {
        if (stricmp(g_loaded_keypaths[i], want))
            continue;
        sfree(g_loaded_keypaths[i]);
        g_loaded_keypaths[i] = abspath;      /* the list owns it now */
        abspath = NULL;
        if (encrypted >= 0)
            g_loaded_encrypted[i] = encrypted ? 1 : 0;
        if (kageant_startup_active())
            kageant_save_startup_keys();
        done = 1;
        break;
    }
    sfree(want);
    sfree(abspath);
    return done;
}

/*
 * Forget ONE path of a loaded key - the key stays in the agent, only the
 * startup list stops listing that file (a deleted plaintext original, a
 * retired stick). A pending entry of that path is dropped the same way.
 * Returns 1 if something was forgotten.
 */
int kageant_startup_forget_path(const char *path)
{
    char *want = kitty_full_path_dup(path);
    int i, j, done = 0;
    if (!want) want = dupstr(path);           /* unresolvable: as given */
    for (i = 0; i < g_nloaded; i++) {
        if (stricmp(g_loaded_keypaths[i], want))
            continue;
        sfree(g_loaded_keypaths[i]);
        if (i < g_nblobs && g_loaded_blobs[i])
            strbuf_free(g_loaded_blobs[i]);
        for (j = i; j < g_nloaded - 1; j++) {
            g_loaded_keypaths[j] = g_loaded_keypaths[j + 1];
            g_loaded_encrypted[j] = g_loaded_encrypted[j + 1];
            g_loaded_blobs[j] = g_loaded_blobs[j + 1];
        }
        g_nloaded--;
        g_nblobs = g_nloaded;
        done = 1;
        break;
    }
    for (i = 0; i < g_npending; i++) {
        if (stricmp(g_pending[i].path, want))
            continue;
        kageant_pending_free(&g_pending[i]);
        for (j = i; j < g_npending - 1; j++)
            g_pending[j] = g_pending[j + 1];
        g_npending--;
        done = 1;
        break;
    }
    sfree(want);
    if (done) {
        if (kageant_startup_active())
            kageant_save_startup_keys();
        kageant_refresh_tray_tip();
    }
    return done;
}

/* The load mode recorded for a tracked loaded path: 1 deferred, 0 plain,
 * -1 not tracked. */
int kageant_keypath_encrypted(const char *path)
{
    char *want = kitty_full_path_dup(path);
    int i, enc = -1;
    if (!want) want = dupstr(path);           /* unresolvable: as given */
    for (i = 0; i < g_nloaded; i++)
        if (!stricmp(g_loaded_keypaths[i], want)) {
            enc = g_loaded_encrypted[i] ? 1 : 0;
            break;
        }
    sfree(want);
    return enc;
}

/* Of the files a key was loaded from, the first with a .hello sidecar -
 * the one a deferred-decryption prompt can open through Windows Hello.
 * Caller sfree; NULL = this key has no protected file. */
char *kageant_hello_file_of_blob(ptrlen blob)
{
    int i;
    for (i = 0; i < g_nloaded && i < g_nblobs; i++) {
        if (!g_loaded_blobs[i])
            continue;
        if (g_loaded_blobs[i]->len == blob.len &&
            !memcmp(g_loaded_blobs[i]->s, blob.ptr, blob.len) &&
            kageant_hello_has_sidecar(g_loaded_keypaths[i]))
            return dupstr(g_loaded_keypaths[i]);
    }
    return NULL;
}

/* KiTTY: how one key file is protected on disk (KAGEANT_PROT_*). PPK,
 * SSH-1 and the imported formats (OpenSSH, ssh.com) by their own encrypted
 * test. A FIDO security key file holds a reference only: the private key
 * stays on the device. */
int kageant_file_protection(const char *path)
{
    Filename *fn;
    char *cmt = NULL;
    int type, prot = KAGEANT_PROT_NOFILE;
    bool enc = false, known = true;

    bool sk;

    if (!path || !*path)
        return KAGEANT_PROT_NOFILE;
    fn = filename_from_str(path);
    sk = pageant_keyfile_is_sk(fn);
    if (!sk && kageant_hello_has_sidecar(path)) {
        filename_free(fn);
        return KAGEANT_PROT_HELLO;
    }
    type = key_type(fn);
    if (type == SSH_KEYTYPE_SSH2)
        enc = ppk_encrypted_f(fn, &cmt);
    else if (type == SSH_KEYTYPE_SSH1)
        enc = rsa1_encrypted_f(fn, &cmt);
    else if (import_possible(type))
        enc = import_encrypted(fn, type, &cmt);
    else
        known = false;
    if (known && sk)
        prot = !enc ? KAGEANT_PROT_SK :
               kageant_hello_has_sidecar(path) ? KAGEANT_PROT_SK_HELLO :
               KAGEANT_PROT_SK_PASS;
    else if (known)
        prot = enc ? KAGEANT_PROT_PASSPHRASE : KAGEANT_PROT_NONE;
    filename_free(fn);
    sfree(cmt);
    return prot;
}

/* KiTTY: the protection of a loaded key: the weakest of its files */
int kageant_blob_protection(ptrlen blob)
{
    int i, prot = KAGEANT_PROT_NOFILE;
    for (i = 0; i < g_nloaded && i < g_nblobs; i++) {
        int p;
        if (!g_loaded_blobs[i] || g_loaded_blobs[i]->len != blob.len ||
            memcmp(g_loaded_blobs[i]->s, blob.ptr, blob.len))
            continue;
        p = kageant_file_protection(g_loaded_keypaths[i]);
        if (p > prot)
            prot = p;
    }
    return prot;
}

/* All files of a key, one per line, each annotated with how it is
 * protected on disk: the key details' "Loaded from:" text. Caller sfree;
 * NULL when nothing is tracked. Lines are separated by "\n    " like
 * kageant_paths_of_blob's. */
char *kageant_paths_of_blob_annotated(ptrlen blob)
{
    strbuf *out = strbuf_new();
    int i, n = 0;
    for (i = 0; i < g_nloaded && i < g_nblobs; i++) {
        const char *how;
        if (!g_loaded_blobs[i])
            continue;
        if (g_loaded_blobs[i]->len != blob.len ||
            memcmp(g_loaded_blobs[i]->s, blob.ptr, blob.len))
            continue;
        switch (kageant_file_protection(g_loaded_keypaths[i])) {
          case KAGEANT_PROT_SK:         how = KT_KAKEYS_PROT_SK; break;
          case KAGEANT_PROT_SK_PASS:    how = KT_KAKEYS_PROT_SK_PASS; break;
          case KAGEANT_PROT_SK_HELLO:   how = KT_KAKEYS_PROT_SK_HELLO; break;
          case KAGEANT_PROT_HELLO:      how = KT_KAKEYS_FILE_HELLO; break;
          case KAGEANT_PROT_PASSPHRASE: how = KT_KAKEYS_FILE_PASSPHRASE; break;
          case KAGEANT_PROT_NONE:       how = KT_KAKEYS_FILE_UNPROTECTED; break;
          default:                      how = KT_KAKEYS_PROT_NOFILE; break;
        }
        if (n++)
            put_dataz(out, "\n    ");
        put_fmt(out, "%s  -  %s", g_loaded_keypaths[i], how);
    }
    if (!n) {
        strbuf_free(out);
        return NULL;
    }
    return strbuf_to_str(out);
}
