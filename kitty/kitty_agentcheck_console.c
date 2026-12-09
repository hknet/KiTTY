/*
 * kitty_agentcheck_console.c - the agent check of klink, kscp and ksftp: one
 * line on standard error (kitty_agentcheck.h). Linked into those three only:
 * it reads [KiTTY] verifyagent through their one reader of global keys
 * (kitty_console_global_read, kitty_winevent_cfg.c). kitty.exe has its own
 * hook in kitty_win.c.
 */
#include "putty.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>

#include "kitty_agentcheck.h"
#include "kitty_authenticode.h"   /* agent_serving_check_hook */
#include "kitty_inifile.h"        /* kitty_console_global_read */
#include "kitty_inikeys.h"        /* KI_VERIFYAGENT */
#include "kitty_text.h"           /* KT_CON_AGENT_* */
#include "kitty_algbaseline.h"    /* kitty_algbaseline_hook */
#include "kitty_globalsettings.h" /* kitty_settings_read_dup: a list whole */

static const char *console_program = "klink";

/* [KiTTY] verifyagent where kitty.exe keeps it, through the console tools'
 * one reader (kitty_console_global_read). Only "no" turns the check off. */
static int console_check_off(void)
{
    char v[16];
    kitty_console_global_read(KI_VERIFYAGENT, v, sizeof(v));
    return !stricmp(v, "no");
}

static void console_check(unsigned long server_pid, int transport)
{
    char *what = NULL;
    unsigned long err;
    int verdict;
    if (console_check_off())
        return;
    /* the line is this program's Terminal Window's Event Log too: -v
     * prints that on standard error, where the line stands already */
    verdict = kitty_agentcheck_judge(server_pid, transport, &what, &err);
    if (verdict == KITTY_AGENT_UNVERIFIED)
        fprintf(stderr, KT_CON_AGENT_UNVERIFIED_FMT, console_program, what);
    else if (verdict == KITTY_AGENT_UNINSPECTED)
        fprintf(stderr, KT_CON_AGENT_UNINSPECTED_FMT, console_program, what);
    /* KITTY_AGENT_TRUSTED: an administrator's entry, no line (record 328) */
    fflush(stderr);
    sfree(what);
}

/* [KiTTY] agentpipewait as kitty.exe reads it (kitty_win.c): 0-60 seconds,
 * 5 when unset or not a number. */
static int console_pipe_wait(void)
{
    char v[16];
    char *end;
    long n;
    kitty_console_global_read(KI_AGENTPIPEWAIT, v, sizeof(v));
    if (!v[0])
        return 5;
    n = strtol(v, &end, 10);
    if (*end || n < 0)
        return 5;
    return n > 60 ? 60 : (int)n;
}

/* the request fails: one line on standard error, why */
static void console_pipe_busy(unsigned seconds)
{
    fprintf(stderr, KT_CON_AGENT_PIPE_BUSY_FMT, console_program, seconds);
    fflush(stderr);
}

/* [KiTTY] agentwmcopydata as kitty.exe reads it (kitty_win.c): yes unless no */
static int console_wm_allowed(void)
{
    char v[16];
    kitty_console_global_read(KI_AGENTWMCOPYDATA, v, sizeof(v));
    return stricmp(v, "no") != 0;
}

/* off while a "Pageant" window is there: one line with -v */
static void console_wm_off(void)
{
    if (!cmdline_verbose())
        return;
    fprintf(stderr, KT_CON_AGENT_WM_OFF_FMT, console_program);
    fflush(stderr);
}

/* [KiTTY] weakcrypto as kitty.exe reads it (kitty_win.c): refuse ends a
 * connection instead of the weak-crypto prompt (ssh/transport2.c). Installed
 * here because this is the console tools' one install point for the hooks
 * that read kitty.exe's global settings. */
extern bool (*ssh_weakcrypto_refuse_hook)(void);
static bool console_weakcrypto_refuse(void)
{
    char v[16];
    kitty_console_global_read(KI_WEAKCRYPTO, v, sizeof(v));
    return stricmp(v, "refuse") == 0;
}

/* [KiTTY] hostkeymigration as kitty.exe reads it (kitty_win.c): on unless
 * no (ssh/transport2.c) */
extern bool (*ssh_hostkey_migration_hook)(void);
static bool console_hostkey_migration(void)
{
    char v[16];
    kitty_console_global_read(KI_HOSTKEYMIGRATION, v, sizeof(v));
    return stricmp(v, "no") != 0;
}

/* [KiTTY] cryptobaseline and the baseline's lists as kitty.exe reads them
 * (kitty_win.c, kitty_algbaseline.h) */
static bool console_algbaseline(int key, int *out, int n)
{
    struct kitty_setting s;
    char on[16];
    char *v;

    (void)n;
    kitty_console_global_read(KI_CRYPTOBASELINE, on, sizeof(on));
    if (stricmp(on, "yes") != 0)
        return false;
    /* the list whole, read as kitty_console_global_read reads */
    s.section = KI_SECTION_KITTY;
    s.key = key == CONF_ssh_cipherlist ? KI_BASELINECIPHER :
            key == CONF_ssh_maclist ? KI_BASELINEMAC :
            key == CONF_ssh_kexlist ? KI_BASELINEKEX : KI_BASELINEHOSTKEY;
    s.regname = s.key;
    s.hive = KS_HIVE_RUNTIME;
    s.rule = KS_RULE_REG_OVER_INI;
    s.valid = NULL;
    /* store-pairs: read param KiTTY KI_BASELINECIPHER,KI_BASELINEMAC,KI_BASELINEKEX,KI_BASELINEHOSTKEY - the baseline's lists, by list */
    v = kitty_settings_read_dup(&s);
    kitty_alglist_parse(key, v, out);
    free(v);
    return true;
}

void kitty_agentcheck_install_console(const char *program)
{
    console_program = program;
    ssh_weakcrypto_refuse_hook = console_weakcrypto_refuse;
    ssh_hostkey_migration_hook = console_hostkey_migration;
    kitty_algbaseline_hook = console_algbaseline;
    agent_serving_check_hook = console_check;
    agent_pipe_wait_hook = console_pipe_wait;
    agent_pipe_busy_hook = console_pipe_busy;
    agent_wmcopydata_allowed_hook = console_wm_allowed;
    agent_wmcopydata_off_hook = console_wm_off;
}
