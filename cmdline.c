/*
 * cmdline.c - command-line parsing shared between many of the
 * PuTTY applications
 */

#include <stdio.h>
#include <assert.h>
#include <stdlib.h>
#include <ctype.h>   /* KiTTY: isxdigit, the URL's %XX escapes */
#include "putty.h"
/* KiTTY: -pwfile may carry a protected line, in EVERY build of this file -
 * the console tools link the settings library, which compiles it without
 * MOD_PERSO. kitty_pwmem.c is in `utils`, which they all link, so the call is
 * unguarded and the include must be too. */
#include "kitty/kitty_pwmem.h"
/* KiTTY: session names as folder paths (hknet/KiTTY#55). Unguarded, like
 * kitty_pwmem.h above: klink, kscp and ksftp resolve a -load name through the
 * settings library's copy of this file. */
#include "kitty/kitty_sessionpath.h"
/* KiTTY: -masterpwfile, in EVERY build of this file since 0.85.1.15: the
 * console tools take it too, and the settings library they link carries the
 * secret store and the permission check it calls. */
#include "kitty/kitty_text.h"   /* KiTTY: the -masterpwfile diagnostics */
#include "kitty/kitty_urluser.h"   /* KiTTY: control characters in a link's user name */
#include "kitty/kitty_winevent.h"   /* KiTTY: the session's name for the Event Log records */
#include "kitty/kitty_jumphost.h"   /* KiTTY: -J, -proxyhostkey, -proxy-accept-new (utils) */
#ifdef MOD_PERSO
#include "kitty/kitty_storage.h"
#endif
#include "kitty/kitty_secretstore.h"   /* -masterpwfile: the store mode and the passphrase */
#include "kitty/kitty_fileperm.h"      /* -masterpwfile: nobody else may read the file */
#include <shellapi.h>                  /* -masterpwfile: CommandLineToArgvW, ahead of the rest */

/*
 * Some command-line parameters need to be saved up until after
 * we've loaded the saved session which will form the basis of our
 * eventual running configuration. For this we use the macro
 * SAVEABLE, which notices if the `need_save' parameter is set and
 * saves the parameter and value on a list.
 *
 * We also assign priorities to saved parameters, just to slightly
 * ameliorate silly ordering problems. For example, if you specify
 * a saved session to load, it will be loaded _before_ all your
 * local modifications such as -L are evaluated; and if you specify
 * a protocol and a port, the protocol is set up first so that the
 * port can override its choice of port number.
 *
 * (In fact -load is not saved at all, since in at least Plink the
 * processing of further command-line options depends on whether or
 * not the loaded session contained a hostname. So it must be
 * executed immediately.)
 */

#define NPRIORITIES 2

struct cmdline_saved_param {
    CmdlineArg *p, *value;
};
struct cmdline_saved_param_set {
    struct cmdline_saved_param *params;
    size_t nsaved, savesize;
};

/*
 * C guarantees this structure will be initialised to all zero at
 * program start, which is exactly what we want.
 */
static struct cmdline_saved_param_set saves[NPRIORITIES];

static void cmdline_save_param(CmdlineArg *p, CmdlineArg *value, int pri)
{
    sgrowarray(saves[pri].params, saves[pri].savesize, saves[pri].nsaved);
    saves[pri].params[saves[pri].nsaved].p = p;
    saves[pri].params[saves[pri].nsaved].value = value;
    saves[pri].nsaved++;
}

static char *cmdline_password = NULL;
/* KiTTY: cmdline_password came from the loaded session, not from -pw/-pwfile
 * (kitty_cmdline_use_stored_password): if the server refuses it, the console
 * prompt comes next, instead of the "Configured password was not accepted"
 * abort a -pw gets. */
static bool cmdline_password_stored = false;
/* KiTTY: -t was given - a pseudo-terminal by explicit request, which klink's
 * "no pty when stdin is not a console" rule (windows/plink.c) leaves alone */
static bool kitty_pty_forced = false;
bool kitty_cmdline_pty_forced(void) { return kitty_pty_forced; }

void cmdline_cleanup(void)
{
    int pri;

    if (cmdline_password) {
        smemclr(cmdline_password, strlen(cmdline_password));
        sfree(cmdline_password);
        cmdline_password = NULL;
    }

    for (pri = 0; pri < NPRIORITIES; pri++) {
        sfree(saves[pri].params);
        saves[pri].params = NULL;
        saves[pri].savesize = 0;
        saves[pri].nsaved = 0;
    }
}

#define SAVEABLE(pri) do { \
    if (need_save) { cmdline_save_param(arg, nextarg, pri); return ret; }   \
} while (0)

/*
 * Similar interface to seat_get_userpass_input(), except that here a
 * SPR(K)_INCOMPLETE return means that we aren't capable of processing
 * the prompt and someone else should do it.
 */
SeatPromptResult cmdline_get_passwd_input(
    prompts_t *p, cmdline_get_passwd_input_state *state, bool restartable)
{
    /*
     * We only handle prompts which don't echo (which we assume to be
     * passwords), and (currently) we only cope with a password prompt
     * that comes in a prompt-set on its own. Also, we don't use a
     * command-line password for any kind of prompt which is destined
     * for local use rather than to be sent to the server: the idea is
     * to pre-fill _passwords_, not private-key passphrases (for which
     * there are better alternatives available).
     */
    if (p->n_prompts != 1 || p->prompts[0]->echo || !p->to_server) {
        return SPR_INCOMPLETE;
    }

    /*
     * KiTTY: -pw is the password of the host named on the command line.
     * A prompt the SSH proxy code passed on is the jump host's; answering
     * it would send that password to another machine and use up the one
     * try before the real prompt arrives.
     */
    if (p->from_proxy_hop)
        return SPR_INCOMPLETE;

    /*
     * If we've tried once, return utter failure (no more passwords left
     * to try).
     */
    if (state->tried)
        return cmdline_password_stored ? SPR_INCOMPLETE   /* KiTTY: then the prompt */
                                       : SPR_SW_ABORT("Configured password was not accepted");

    /*
     * If we never had a password available in the first place, we
     * can't do anything in any case. (But we delay this test until
     * after trying once, so that even if we free cmdline_password
     * below, we'll still remember that we _used_ to have one.)
     */
    if (!cmdline_password)
        return SPR_INCOMPLETE;

    prompt_set_result(p->prompts[0], cmdline_password);
    state->tried = true;

    if (!restartable) {
        /*
         * If there's no possibility of needing to do this again after
         * a 'Restart Session' event, then wipe our copy of the
         * password out of memory.
         */
        smemclr(cmdline_password, strlen(cmdline_password));
        sfree(cmdline_password);
        cmdline_password = NULL;
    }

    return SPR_OK;
}

static void cmdline_report_unavailable(const char *p)
{
    cmdline_error("option \"%s\" not available in this tool", p);
}

static bool cmdline_check_unavailable(int flag, const char *p)
{
    if (cmdline_tooltype & flag) {
        cmdline_report_unavailable(p);
        return true;
    }
    return false;
}

#define UNAVAILABLE_IN(flag) do { \
    if (cmdline_check_unavailable(flag, p)) return ret; \
} while (0)

/*
 * Process a standard command-line parameter. `p' is the parameter
 * in question; `value' is the subsequent element of argv, which
 * may or may not be required as an operand to the parameter.
 * If `need_save' is 1, arguments which need to be saved as
 * described at this top of this file are, for later execution;
 * if 0, they are processed normally. (-1 is a special value used
 * by pterm to count arguments for a preliminary pass through the
 * argument list; it causes immediate return with an appropriate
 * value with no action taken.)
 * Return value is 2 if both arguments were used; 1 if only p was
 * used; 0 if the parameter wasn't one we recognised; -2 if it
 * should have been 2 but value was NULL.
 */

#define RETURN(x) do { \
    if ((x) == 2 && !value) return -2; \
    ret = x; \
    if (need_save < 0) return x; \
} while (0)

static bool seen_hostname_argument = false;
static bool seen_port_argument = false;
static bool seen_verbose_option = false;
static bool loaded_session = false;

/*
 * KiTTY (hknet/KiTTY#55): a session name typed on the command line - -load,
 * a kitty:// link, or a host argument that names a session - may be a folder
 * path ("Linux\web\srv01"), the exact name, or a bare name that exists in
 * exactly one folder. A bare name that exists in more than one folder ends
 * the run with an error naming the matches: never a guess, never a notice,
 * because a script that asked for one session must not connect to another.
 * cmdline_error() exits with 1 (a box in the GUI, stderr in the console
 * tools). Returns the name to load, snewn'd: the resolved identity, or the
 * name as given when nothing matches (do_defaults then behaves as before).
 */
static char *kitty_cmdline_session_name(const char *name)
{
    char *resolved = NULL, *err = NULL;
    int kind = kitty_session_resolve(name, &resolved, &err, 1);
    if (kind == KSP_AMBIGUOUS)
        cmdline_error("%s", err);
    sfree(err);
    return resolved ? resolved : dupstr(name);
}
bool cmdline_verbose(void) { return seen_verbose_option; }
bool cmdline_seat_verbose(Seat *seat) { return cmdline_verbose(); }
bool cmdline_lp_verbose(LogPolicy *lp) { return cmdline_verbose(); }
bool cmdline_loaded_session(void) { return loaded_session; }

/* KiTTY: what an ssh:// or telnet:// link on the command line carried, for
 * kitty.exe to look for a saved session it matches (kitty_urlsession.c). The
 * port is the link's, or the protocol's default when the link has none; the
 * user is NULL when the link names none. Never the password: that stays in
 * cmdline_password. */
static int link_proto = -1;
static char *link_host = NULL, *link_user = NULL;
static int link_port = 0;
static bool link_user_refused = false;
/* KiTTY: the link's user name held a control character and was ignored
 * (kitty_url_user_has_ctrl). kitty.exe writes the Event Log line. */
bool cmdline_link_user_refused(void) { return link_user_refused; }
bool cmdline_link(int *proto, const char **host, int *port, const char **user)
{
    if (link_proto < 0 || !link_host)
        return false;
    *proto = link_proto;
    *host = link_host;
    *port = link_port;
    *user = link_user;
    return true;
}
static void cmdline_link_record(int proto, const char *host, int port)
{
    link_proto = proto;
    sfree(link_host);
    link_host = dupstr(host);
    link_port = port;
}

/* KiTTY: klink, kscp and ksftp log in with the loaded session's stored
 * password, as kitty.exe does - since they read the folder store too
 * (0.85.1.15). Called once all options are in (after cmdline_run_saved):
 * -pw / -pwfile, given, win. Only for a session actually loaded (-load, @name,
 * or a host argument that is one's name) - never from Default Settings, whose
 * password would otherwise go to any host typed on the command line. One
 * try, through the -pw path (key and agent come first, a jump host's prompt
 * is never answered); refused, the console prompt follows. */
void kitty_cmdline_use_stored_password(Conf *conf)
{
    char pw[KITTY_PW_MAX + 1];

    if (cmdline_password || !loaded_session)
        return;
    if (!kitty_pw_get(conf, CONF_password, pw, sizeof(pw)))
        return;
    cmdline_password = dupstr(pw);
    cmdline_password_stored = true;
    smemclr(pw, sizeof(pw));
}

static void set_protocol(Conf *conf, int protocol)
{
    settings_set_default_protocol(protocol);
    conf_set_int(conf, CONF_protocol, protocol);
}

static void set_port(Conf *conf, int port)
{
    settings_set_default_port(port);
    conf_set_int(conf, CONF_port, port);
}

/* KiTTY: the first len bytes of s with %XX escapes decoded (RFC 3986), as a
 * new string; a '%' not followed by two hex digits stays as it is. Not fenced
 * with MOD_PERSO, like the "ssh:" branch that uses it (see there). */
static char *kitty_url_unescape(const char *s, size_t len)
{
    char *out = snewn(len + 1, char), *o = out;
    size_t i;
    for (i = 0; i < len; i++) {
        if (s[i] == '%' && i + 2 < len &&
            isxdigit((unsigned char)s[i + 1]) && isxdigit((unsigned char)s[i + 2])) {
            char hex[3] = { s[i + 1], s[i + 2], '\0' };
            *o++ = (char)strtol(hex, NULL, 16);
            i += 2;
        } else {
            *o++ = s[i];
        }
    }
    *o = '\0';
    return out;
}

int cmdline_process_param(CmdlineArg *arg, CmdlineArg *nextarg,
                          int need_save, Conf *conf)
{
    int ret = 0;
    const char *p = cmdline_arg_to_str(arg);
    const char *value_utf8 = cmdline_arg_to_utf8(nextarg);
    const char *value = cmdline_arg_to_str(nextarg);

    if (p[0] != '-') {
        if (need_save < 0)
            return 0;

        /*
         * Common handling for the tools whose initial command-line
         * arguments specify a hostname to connect to, i.e. PuTTY and
         * Plink. Doesn't count the file transfer tools, because their
         * hostname specification appears as part of a more
         * complicated scheme.
         */

        if ((cmdline_tooltype & TOOLTYPE_HOST_ARG) &&
            !seen_hostname_argument &&
            (!(cmdline_tooltype & TOOLTYPE_HOST_ARG_FROM_LAUNCHABLE_LOAD) ||
             !loaded_session || !conf_launchable(conf))) {
            /*
             * Treat this argument as a host name, if we have not yet
             * seen a host name argument or -load.
             *
             * Exception, in some tools (Plink): if we have seen -load
             * but it didn't create a launchable session, then we
             * still accept a hostname argument following that -load.
             * This allows you to make saved sessions that configure
             * lots of other stuff (colour schemes, terminal settings
             * etc) and then say 'putty -load sessionname hostname'.
             *
             * Also, we carefully _don't_ test conf for launchability
             * if we haven't been explicitly told to load a session
             * (otherwise saving a host name into Default Settings
             * would cause 'putty' on its own to immediately launch
             * the default session and never be able to do anything
             * else).
             */
            /* KiTTY: not fenced with MOD_PERSO. klink reaches this file
             * through the settings library, compiled without the define:
             * fenced, klink never read an ssh:// link at all - and left
             * its password readable in the command line. */
            if (!strncmp(p, "ssh:", 4)) {
                /*
                 * KiTTY (hknet/KiTTY#23): the same treatment for an
                 * "ssh:" / "ssh://" URL, which is what a browser or a
                 * mail client hands us - and what our own -sshhandler
                 * registers KiTTY for, so without this the URL handler
                 * fed us an address we then failed to parse.
                 *
                 * Accepts ssh://[user[:password]@]host[:port][/...].
                 * A trailing path is not meaningful for a terminal
                 * session and is ignored rather than refused, since
                 * URLs are routinely copied around with one attached.
                 * User and password are percent-decoded (RFC 3986: a
                 * '@' or ':' in them arrives as %40 / %3A).
                 * The password is used as -pw's is: one try at the
                 * password prompt, ahead of a stored one. It used to be
                 * discarded, so a link carrying one prompted anyway;
                 * what that guarded against - the password readable in
                 * the command line for the whole session - is now
                 * handled by overwriting it there once it is taken
                 * (cmdline_arg_wipe_url_password).
                 */
                const char *start, *authend, *host, *q, *at = NULL;
                char *buf;

                p += 4;
                if (p[0] == '/' && p[1] == '/')
                    p += 2;
                conf_set_int(conf, CONF_protocol, PROT_SSH);

                /* The authority runs to the first '/', so an '@' or a
                 * ':' anywhere in it belongs to the user info, not to
                 * whatever path follows. */
                start = p;
                authend = start + strcspn(start, "/");

                /* The LAST '@' separates user info from host: an '@' is
                 * legal in a user name, but not in a host. */
                for (q = start; q < authend; q++)
                    if (*q == '@')
                        at = q;
                if (at) {
                    size_t userlen = at - start;
                    const char *colon = memchr(start, ':', userlen);
                    if (colon) {
                        size_t pwlen = at - (colon + 1);
                        userlen = colon - start;
                        if (pwlen) {
                            if (cmdline_password) {
                                smemclr(cmdline_password, strlen(cmdline_password));
                                sfree(cmdline_password);
                            }
                            cmdline_password = kitty_url_unescape(colon + 1, pwlen);
                            cmdline_password_stored = false;
                        }
                        cmdline_arg_wipe_url_password(arg);
                    }
                    if (userlen) {
                        buf = kitty_url_unescape(start, userlen);
                        if (kitty_url_user_has_ctrl(buf)) {
                            /* never printed, never sent: the session's
                             * own user name or the prompt applies */
                            sfree(buf);
                            link_user_refused = true;
                        } else {
                            conf_set_str(conf, CONF_username, buf);
                            sfree(link_user);
                            link_user = buf;
                        }
                    }
                    host = at + 1;
                } else {
                    host = start;
                }

                p = host + host_strcspn(host, ":/");
                buf = dupprintf("%.*s", (int)(p - host), host);
                conf_set_str(conf, CONF_host, buf);
                sfree(buf);
                seen_hostname_argument = true;

                /*
                 * A port, if the URL gives one; SSH's own default if it
                 * does not. Not the -1 that the telnet: case above uses
                 * for "unspecified": nothing ever resolves that back to
                 * a protocol default, so it reaches the network layer
                 * as a literal port -1 (an upstream bug, visible with
                 * telnet://host). set_port() also updates the default
                 * used by any session loaded afterwards, as -ssh does.
                 */
                if (*p == ':') {
                    p++;
                    set_port(conf, atoi(p));
                    seen_port_argument = true;
                } else {
                    const struct BackendVtable *vt =
                        backend_vt_from_proto(PROT_SSH);
                    set_port(conf, vt && vt->default_port ?
                             vt->default_port : 22);
                }
                cmdline_link_record(PROT_SSH, conf_get_str(conf, CONF_host),
                                    conf_get_int(conf, CONF_port));
            } else
            if (!strncmp(p, "telnet:", 7)) {
                /*
                 * If the argument starts with "telnet:", set the
                 * protocol to Telnet and process the string as a
                 * Telnet URL.
                 */

                /*
                 * Skip the "telnet:" or "telnet://" prefix.
                 */
                p += 7;
                if (p[0] == '/' && p[1] == '/')
                    p += 2;
                conf_set_int(conf, CONF_protocol, PROT_TELNET);

                /*
                 * The next thing we expect is a host name.
                 */
                {
                    const char *host = p;
                    char *buf;

                    p += host_strcspn(p, ":/");
                    buf = dupprintf("%.*s", (int)(p - host), host);
                    conf_set_str(conf, CONF_host, buf);
                    sfree(buf);
                    seen_hostname_argument = true;
                }

                /*
                 * If the host name is followed by a colon, then
                 * expect a port number after it.
                 */
                if (*p == ':') {
                    p++;

                    conf_set_int(conf, CONF_port, atoi(p));
                    /*
                     * Set the flag that will stop us from treating
                     * the next argument as a separate port; this one
                     * counts as explicitly provided.
                     */
                    seen_port_argument = true;
                } else {
#ifdef MOD_PERSO
                    /* KiTTY: the same fix as in the ssh: case above. The -1
                     * kept for stock builds means "unspecified", but nothing
                     * downstream turns it back into a protocol default, so
                     * "telnet://host" with no port reaches the network layer
                     * asking for port -1 and cannot connect. Reported
                     * upstream; the stock behaviour is left untouched here. */
                    const struct BackendVtable *vt =
                        backend_vt_from_proto(PROT_TELNET);
                    set_port(conf, vt && vt->default_port ?
                             vt->default_port : 23);
#else
                    conf_set_int(conf, CONF_port, -1);
#endif
                }
                {
                    int lp = conf_get_int(conf, CONF_port);
                    cmdline_link_record(PROT_TELNET,
                                        conf_get_str(conf, CONF_host),
                                        lp > 0 ? lp : 23);
                }
            } else {
                char *user = NULL, *hostname = NULL;
                const char *hostname_after_user;
                int port_override = -1;
                size_t len;

                /*
                 * Otherwise, treat it as a bare host name.
                 */

                if (cmdline_tooltype & TOOLTYPE_HOST_ARG_PROTOCOL_PREFIX) {
                    /*
                     * Here Plink checks for a comma-separated
                     * protocol prefix, e.g. 'ssh,hostname' or
                     * 'ssh,user@hostname'.
                     *
                     * I'm not entirely sure why; this behaviour dates
                     * from 2000 and isn't explained. But I _think_ it
                     * has to do with CVS transport or similar use
                     * cases, in which the end user invokes the SSH
                     * client indirectly, via some means that only
                     * lets them pass a single string argument, and it
                     * was occasionally useful to shoehorn the choice
                     * of protocol into that argument.
                     */
                    const char *comma = strchr(p, ',');
                    if (comma) {
                        char *prefix = dupprintf("%.*s", (int)(comma - p), p);
                        const struct BackendVtable *vt =
                            backend_vt_from_name(prefix);

                        if (vt) {
                            set_protocol(conf, vt->protocol);
                            port_override = vt->default_port;
                        } else {
                            cmdline_error("unrecognised protocol prefix '%s'",
                                          prefix);
                        }

                        sfree(prefix);
                        p = comma + 1;
                    }
                }

                hostname_after_user = p;
                if (cmdline_tooltype & TOOLTYPE_HOST_ARG_CAN_BE_SESSION) {
                    /*
                     * If the hostname argument can also be a saved
                     * session (see below), then here we also check
                     * for a user@ prefix, which will override the
                     * username from the saved session.
                     *
                     * (If the hostname argument _isn't_ a saved
                     * session, we don't do this.)
                     */
                    const char *at = strrchr(p, '@');
                    if (at) {
                        user = dupprintf("%.*s", (int)(at - p), p);
                        hostname_after_user = at + 1;
                    }
                }

                /*
                 * Write the whole hostname argument (minus only that
                 * optional protocol prefix) into the existing Conf,
                 * for tools that don't treat it as a saved session
                 * and as a fallback for those that do.
                 */
                hostname = dupstr(p + strspn(p, " \t"));
                len = strlen(hostname);
                while (len > 0 && (hostname[len-1] == ' ' ||
                                   hostname[len-1] == '\t'))
                    hostname[--len] = '\0';
                seen_hostname_argument = true;
                conf_set_str(conf, CONF_host, hostname);

                if ((cmdline_tooltype & TOOLTYPE_HOST_ARG_CAN_BE_SESSION) &&
                    !loaded_session) {
                    /*
                     * For some tools, we equivocate between a
                     * hostname argument and an argument naming a
                     * saved session. Here we attempt to load a
                     * session with the specified name, and if that
                     * session exists and is launchable, we overwrite
                     * the entire Conf with it.
                     *
                     * We skip this check if a -load option has
                     * already happened, so that
                     *
                     *   plink -load non-launchable-session hostname
                     *
                     * will treat 'hostname' as a hostname _even_ if a
                     * saved session called 'hostname' exists. (This
                     * doesn't lose any functionality someone could
                     * have needed, because if 'hostname' did cause a
                     * session to be loaded, then it would overwrite
                     * everything from the previously loaded session.
                     * So if that was the behaviour someone wanted,
                     * then they could get it by leaving off the
                     * -load completely.)
                     */
                    Conf *conf2 = conf_new();
                    /* KiTTY: a session path, or a bare name in one folder. */
                    char *sessname = kitty_cmdline_session_name(hostname_after_user);
                    bool found = do_defaults(sessname, conf2);
                    if (found && conf_launchable(conf2))
                        kitty_wev_session_name(sessname);   /* the Event Log records */
                    sfree(sessname);
                    if (found &&
                        conf_launchable(conf2)) {
                        conf_copy_into(conf, conf2);
                        loaded_session = true;
                        /* And override the username if one was given. */
                        if (user)
                            conf_set_str(conf, CONF_username, user);
                    }
                    conf_free(conf2);
                }

                sfree(hostname);
                sfree(user);

                if (port_override >= 0)
                    conf_set_int(conf, CONF_port, port_override);
            }

            return 1;
        } else if ((cmdline_tooltype & TOOLTYPE_PORT_ARG) &&
                   !seen_port_argument) {
            /*
             * If we've already got a host name from the command line
             * (either as a hostname argument or a qualifying -load),
             * but not a port number, then treat the next argument as
             * a port number.
             *
             * We handle this by calling ourself recursively to
             * pretend we received a -P argument, so that it will be
             * deferred until it's a good moment to run it.
             */
            int retd = cmdline_process_param(
                cmdline_arg_from_str(arg->list, "-P"), arg, 1, conf);
            assert(retd == 2);
            seen_port_argument = true;
            return 1;
        } else {
            /*
             * Refuse to recognise this argument, and give it back to
             * the tool's own command-line processing.
             */
            return 0;
        }
    }

    if (!strcmp(p, "-load")) {
        RETURN(2);
        /* This parameter must be processed immediately rather than being
         * saved. */
#ifdef MOD_PERSO
        {
            /* KiTTY: "kitty://session" - and "putty://session", the older name
             * classic KiTTY used - are URL forms KiTTY registers itself for
             * (-sshhandler), and the shell hands the whole URL to -load. Strip
             * the scheme, and the trailing slash a browser adds, so the session
             * is looked up by its actual name rather than by a name that could
             * never exist. Classic KiTTY did this in the hostname branch above;
             * the registered command line goes through -load. Both schemes are
             * accepted here whether or not either is registered. */
            const char *v = value;
            size_t scheme = !strncmp(v, "kitty:", 6) ? 6 :
                            !strncmp(v, "putty:", 6) ? 6 : 0;
            if (scheme) {
                char *name;
                size_t n;
                v += scheme;
                if (v[0] == '/' && v[1] == '/')
                    v += 2;
                n = strlen(v);
                while (n > 0 && v[n-1] == '/')
                    n--;
                name = dupprintf("%.*s", (int)n, v);
                /* KiTTY (hknet/KiTTY#55): a link carries the folder path
                 * URL-style - kitty://Linux/web/srv01, or percent-escaped
                 * (%5C, %20) - so decode it and turn '/' into the path
                 * separator before the name is looked up. */
                {
                    strbuf *dec = percent_decode_sb(ptrlen_from_asciz(name));
                    char *q, *resolved;
                    sfree(name);
                    name = strbuf_to_str(dec);
                    for (q = name; *q; q++)
                        if (*q == '/')
                            *q = '\\';
                    resolved = kitty_cmdline_session_name(name);
                    sfree(name);
                    name = resolved;
                }
                do_defaults(name, conf);
                sfree(name);
                loaded_session = true;
                return 2;
            }
        }
#endif
        {
            /* KiTTY (hknet/KiTTY#55): a path, or a bare name in one folder. */
            char *sessname = kitty_cmdline_session_name(value);
            /* the saved session's name in the Conf, as kitty.exe's load
             * hook sets it: the pin migration writes that session
             * (kitty/kitty_hkverify.h) */
            if (do_defaults(sessname, conf) &&
                strcmp(sessname, "Default Settings"))
                conf_set_str(conf, CONF_sessionname, sessname);
            kitty_wev_session_name(sessname);   /* the Event Log records */
            sfree(sessname);
        }
        loaded_session = true;
        return 2;
    }
    for (size_t i = 0; backends[i]; i++) {
        if (p[0] == '-' && !strcmp(p+1, backends[i]->id)) {
            RETURN(1);
            UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
            SAVEABLE(0);
            set_protocol(conf, backends[i]->protocol);
            if (backends[i]->default_port)
                set_port(conf, backends[i]->default_port);
            if (backends[i]->protocol == PROT_SERIAL) {
                /* Special handling: the 'where to connect to' argument will
                 * have been placed into CONF_host, but for this protocol, it
                 * needs to be in CONF_serline */
                conf_set_str(conf, CONF_serline,
                             conf_get_str(conf, CONF_host));
            }
            return 1;
        }
    }
    if (!strcmp(p, "-v")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NO_VERBOSE_OPTION);
        seen_verbose_option = true;
    }
    if (!strcmp(p, "-l")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        if (value_utf8)
            conf_set_utf8(conf, CONF_username, value_utf8);
        else
            conf_set_str(conf, CONF_username, value);
    }
    if (!strcmp(p, "-loghost")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_str(conf, CONF_loghost, value);
    }
    if (!strcmp(p, "-preconnectcommand")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(1);
        conf_set_str(conf, CONF_pre_connect_command, value);
    }
    if (!strcmp(p, "-knock")) {
        /* KiTTY: the port-knocking sequence (kitty/kitty_knock.c) */
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(1);
        conf_set_str(conf, CONF_portknockingoptions, value);
    }
    if (!strcmp(p, "-hostkey")) {
        char *dup;
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        dup = dupstr(value);
        if (!validate_manual_hostkey(dup)) {
            cmdline_error("'%s' is not a valid format for a manual host "
                          "key specification", value);
            sfree(dup);
            return ret;
        }
        conf_set_str_str(conf, CONF_ssh_manual_hostkeys, dup, "");
        sfree(dup);
    }
    if (!strcmp(p, "-accept-new")) {
        /* KiTTY: an unknown host key stored without a question, a changed
         * one never (ssh/common.c) */
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_bool(conf, CONF_ssh_accept_new_hostkeys, true);
    }
    if (!strcmp(p, "-migrate-hostkey")) {
        /* KiTTY: host key migration from stored keys below the "warn below
         * here" entry, no question (kitty/kitty_hkverify.h). klink, kscp and
         * ksftp only: kitty.exe has the "Migrate host key" message box */
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK | TOOLTYPE_GUI);
        SAVEABLE(0);
        conf_set_bool(conf, CONF_ssh_migrate_hostkey, true);
    }
    /* KiTTY: the jump host's key check (kitty/kitty_jumphost.h): the first
     * link of an SSH proxy chain takes these as -hostkey and -accept-new
     * act on the host itself (proxy/sshproxy.c). A changed key stays a
     * stop: the manual list refuses it, accept-new never takes it. */
    if (!strcmp(p, "-proxyhostkey")) {
        char *dup;
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        dup = dupstr(value);
        if (!validate_manual_hostkey(dup)) {
            cmdline_error(KT_CLI_PROXYHOSTKEY_BAD, value);
            sfree(dup);
            return ret;
        }
        conf_set_str_str(conf, CONF_proxy_manual_hostkeys, dup, "");
        sfree(dup);
    }
    if (!strcmp(p, "-proxy-accept-new")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_bool(conf, CONF_proxy_accept_new_hostkeys, true);
    }
    if ((!strcmp(p, "-L") || !strcmp(p, "-R") || !strcmp(p, "-D"))) {
        char type, *q, *qq, *key, *val;
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_FILETRANSFER | TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        if (strcmp(p, "-D")) {
            /*
             * For -L or -R forwarding types:
             *
             * We expect _at least_ two colons in this string. The
             * possible formats are `sourceport:desthost:destport',
             * or `sourceip:sourceport:desthost:destport' if you're
             * specifying a particular loopback address. We need to
             * replace the one between source and dest with a \t;
             * this means we must find the second-to-last colon in
             * the string.
             *
             * (This looks like a foolish way of doing it given the
             * existence of strrchr, but it's more efficient than
             * two strrchrs - not to mention that the second strrchr
             * would require us to modify the input string!)
             */

            type = p[1];               /* 'L' or 'R' */

            q = qq = host_strchr(value, ':');
            while (qq) {
                char *qqq = host_strchr(qq+1, ':');
                if (qqq)
                    q = qq;
                qq = qqq;
            }

            if (!q) {
                cmdline_error("-%c expects at least two colons in its"
                              " argument", type);
                return ret;
            }

            key = dupprintf("%c%.*s", type, (int)(q - value), value);
            val = dupstr(q+1);
        } else {
            /*
             * Dynamic port forwardings are entered under the same key
             * as if they were local (because they occupy the same
             * port space - a local and a dynamic forwarding on the
             * same local port are mutually exclusive), with the
             * special value "D" (which can be distinguished from
             * anything in the ordinary -L case by containing no
             * colon).
             */
            key = dupprintf("L%s", value);
            val = dupstr("D");
        }
        conf_set_str_str(conf, CONF_portfwd, key, val);
        sfree(key);
        sfree(val);
    }
    if ((!strcmp(p, "-nc"))) {
        char *host, *portp;

        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_FILETRANSFER | TOOLTYPE_NONNETWORK);
        SAVEABLE(0);

        portp = host_strchr(value, ':');
        if (!portp) {
            cmdline_error("-nc expects argument of form 'host:port'");
            return ret;
        }

        host = dupprintf("%.*s", (int)(portp - value), value);
        conf_set_str(conf, CONF_ssh_nc_host, host);
        conf_set_int(conf, CONF_ssh_nc_port, atoi(portp + 1));
        sfree(host);
    }
    if (!strcmp(p, "-m")) {
        Filename *filename;
        FILE *fp;

        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_FILETRANSFER | TOOLTYPE_NONNETWORK);
        SAVEABLE(0);

        filename = cmdline_arg_to_filename(nextarg);

        fp = f_open(filename, "r", false);
        if (!fp) {
            cmdline_error("unable to open command file \"%s\"",
                          filename_to_str(filename));
            filename_free(filename);
            return ret;
        }
        filename_free(filename);
        strbuf *command = strbuf_new();
        char readbuf[4096];
        while (1) {
            size_t nread = fread(readbuf, 1, sizeof(readbuf), fp);
            if (nread == 0)
                break;
            put_data(command, readbuf, nread);
        }
        fclose(fp);
        conf_set_str(conf, CONF_remote_cmd, command->s);
        conf_set_str(conf, CONF_remote_cmd2, "");
        conf_set_bool(conf, CONF_nopty, true);   /* command => no terminal */
        /* A command read from file replaces whatever CONF_ssh_subsys a
         * -load'ed session set; -s (also SAVEABLE, replayed after -load in
         * priority order) restores it when it is given as well. */
        conf_set_bool(conf, CONF_ssh_subsys, false);
        strbuf_free(command);
    }
    if (!strcmp(p, "-P")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(1);            /* lower priority than -ssh, -telnet, etc */
        conf_set_int(conf, CONF_port, atoi(value));
    }
    if (!strcmp(p, "-pw")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(1);
        /* We delay evaluating this until after the protocol is decided,
         * so that we can warn if it's of no use with the selected protocol */
        if (conf_get_int(conf, CONF_protocol) != PROT_SSH)
            cmdline_error("the -pw option can only be used with the "
                          "SSH protocol");
        else {
            if (cmdline_password) {
                smemclr(cmdline_password, strlen(cmdline_password));
                sfree(cmdline_password);
            }

            /* KiTTY: the value may be the protected form KiTTY writes when it
             * hands a password to a helper of its own - the at-rest secret
             * form, "DPAPI1:" + base64 - which is what it falls back to on the
             * command line when no private file could be created. Anything
             * unmarked is the password itself, exactly as before, so this
             * changes nothing for any other caller. `value` is an ARGUMENT
             * string the caller owns, hence the _copy entry point: it must not
             * be freed here.
             *
             * A marked value that cannot be read on this account keeps its old
             * meaning, the value as typed, rather than becoming an error - a
             * password that legitimately began with the marker would otherwise
             * stop working. */
            cmdline_password = kitty_pwfile_decode_copy(value);
            if (!cmdline_password)
                cmdline_password = dupstr(value);
        }

        cmdline_arg_wipe(nextarg);
    }

    if (!strcmp(p, "-pwfile")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(1);
        /* We delay evaluating this until after the protocol is decided,
         * so that we can warn if it's of no use with the selected protocol */
        if (conf_get_int(conf, CONF_protocol) != PROT_SSH)
            cmdline_error("the -pwfile option can only be used with the "
                          "SSH protocol");
        else {
            Filename *fn = cmdline_arg_to_filename(nextarg);
            FILE *fp = f_open(fn, "r", false);
            if (!fp) {
                cmdline_error("unable to open password file '%s'", value);
            } else {
                if (cmdline_password) {
                    smemclr(cmdline_password, strlen(cmdline_password));
                    sfree(cmdline_password);
                }

                /* KiTTY: the single line may be the protected form KiTTY
                 * writes when it hands a password to kscp/ksftp/klink - the
                 * ordinary at-rest secret form, "DPAPI1:" + base64 - and an
                 * unmarked line is the plain password file this option has
                 * always taken. kitty_pwfile_decode() takes the line over and
                 * runs it through the same reader a stored session password
                 * goes through, so it answers the password either way. Called
                 * unguarded: this file compiles into the settings library
                 * without MOD_PERSO, and that library is where the reader
                 * itself lives. */
                cmdline_password = kitty_pwfile_decode(chomp(fgetline(fp)));
                if (!cmdline_password) {
                    cmdline_error("unable to read a password from file '%s'",
                                  value);
                }
                fclose(fp);
            }
            filename_free(fn);
        }
    }

    /* KiTTY: the session's password from KiTTY++ itself, in memory handed to
     * this process alone - "-pwhandle <handle>:<size>" is an inherited file
     * mapping KiTTY++ wrote it into (kitty_xfer.c). Nothing on disk, nothing
     * readable in the command line. Taken once: kitty_pwhandle_take wipes the
     * memory and closes the handle. Unguarded, as the -pwfile reader: this
     * file compiles into the settings library without MOD_PERSO. */
    if (!strcmp(p, "-pwhandle")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(1);
        if (conf_get_int(conf, CONF_protocol) != PROT_SSH)
            cmdline_error("the -pwhandle option can only be used with the "
                          "SSH protocol");
        else {
            char *pw = kitty_pwhandle_take(value);
            if (!pw) {
                cmdline_error("unable to read a password from handle '%s'",
                              value);
            } else {
                if (cmdline_password) {
                    smemclr(cmdline_password, strlen(cmdline_password));
                    sfree(cmdline_password);
                }
                cmdline_password = pw;
                cmdline_password_stored = false;
            }
        }
    }

    /* KiTTY: the proxy's user and password for this run - above all an SSH
     * jump host's, whose password prompt -pw and -pwfile do not answer. They
     * take the place of what the session stores. File form only, as for every
     * password option added here: a password on the command line shows in the
     * process list. The line goes through the same reader as -pwfile, so the
     * protected forms are accepted too, and it is kept wrapped like a proxy
     * password loaded from a session. */
    if (!strcmp(p, "-proxyuser")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(1);
        conf_set_str(conf, CONF_proxy_username, value);
    }
    /* KiTTY: the proxy itself, for a run with no saved session behind it -
     * above all the kscp/klink the terminal starts for Send File and Get
     * File, which must reach the host the way the terminal did: through the
     * session's proxy, the named proxy, or workplace proxy mode. -proxycmd
     * above is the one proxy option the tools had; these name the others.
     * SAVEABLE(0), like -proxycmd: a proxy given here is the run's own. */
    if (!strcmp(p, "-proxytype")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        int t = -1;
        if (!strcmp(value, "none")) t = PROXY_NONE;
        else if (!strcmp(value, "socks4")) t = PROXY_SOCKS4;
        else if (!strcmp(value, "socks5") || !strcmp(value, "socks")) t = PROXY_SOCKS5;
        else if (!strcmp(value, "http")) t = PROXY_HTTP;
        else if (!strcmp(value, "telnet")) t = PROXY_TELNET;
        else if (!strcmp(value, "cmd") || !strcmp(value, "local")) t = PROXY_CMD;
        else if (!strcmp(value, "ssh")) t = PROXY_SSH_TCPIP;
        else if (!strcmp(value, "sshexec")) t = PROXY_SSH_EXEC;
        else if (!strcmp(value, "sshsubsys")) t = PROXY_SSH_SUBSYSTEM;
        if (t < 0)
            cmdline_error("unknown proxy type '%s' (none, socks4, socks5, "
                          "http, telnet, cmd, ssh, sshexec, sshsubsys)", value);
        else
            conf_set_int(conf, CONF_proxy_type, t);
    }
    if (!strcmp(p, "-proxyhost")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_str(conf, CONF_proxy_host, value);
    }
    if (!strcmp(p, "-proxyport")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_int(conf, CONF_proxy_port, atoi(value));
    }
    /* KiTTY: -J [user@]host[:port], OpenSSH's form of -proxytype ssh
     * -proxyhost -proxyport -proxyuser for ONE jump host
     * (kitty/kitty_jumphost.h). A chain is refused: a Conf holds one
     * proxy, a longer chain goes through saved sessions. The port is set
     * in any case: the Conf's own default is 80, an HTTP proxy's. */
    if (!strcmp(p, "-J")) {
        char *juser, *jhost;
        int jport, jr;
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        jr = kitty_jump_parse(value, &juser, &jhost, &jport);
        if (jr == KITTY_JUMP_CHAIN) {
            cmdline_error(KT_CLI_JUMP_CHAIN, value);
            return ret;
        }
        if (jr != KITTY_JUMP_OK) {
            cmdline_error(KT_CLI_JUMP_BAD, value);
            return ret;
        }
        conf_set_int(conf, CONF_proxy_type, PROXY_SSH_TCPIP);
        conf_set_str(conf, CONF_proxy_host, jhost);
        conf_set_int(conf, CONF_proxy_port, jport);
        if (juser)
            conf_set_str(conf, CONF_proxy_username, juser);
        sfree(juser);
        sfree(jhost);
    }
    if (!strcmp(p, "-proxylocalhost")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_bool(conf, CONF_even_proxy_localhost, true);
    }
    /* KiTTY: the proxy's password in memory from KiTTY++ itself, as
     * -pwhandle carries the session's: an inherited mapping, taken once
     * (kitty_pwhandle_take wipes it and closes the handle). */
    if (!strcmp(p, "-proxypwhandle")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(1);
        char *pxpw = kitty_pwhandle_take(value);
        if (!pxpw) {
            cmdline_error("unable to read a password from handle '%s'", value);
        } else {
            kitty_pw_set(conf, CONF_proxy_password, pxpw);
            smemclr(pxpw, strlen(pxpw));
            sfree(pxpw);
        }
    }
    if (!strcmp(p, "-proxypwfile")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(1);
        Filename *fn = cmdline_arg_to_filename(nextarg);
        FILE *fp = f_open(fn, "r", false);
        if (!fp) {
            cmdline_error("unable to open proxy password file '%s'", value);
        } else {
            char *pxpw = kitty_pwfile_decode(chomp(fgetline(fp)));
            fclose(fp);
            if (!pxpw) {
                cmdline_error("unable to read a password from file '%s'",
                              value);
            } else {
                kitty_pw_set(conf, CONF_proxy_password, pxpw);
                smemclr(pxpw, strlen(pxpw));
                sfree(pxpw);
            }
        }
        filename_free(fn);
    }

    /* KiTTY: -masterpwfile <path> unlocks the master-password at-rest secret
     * store (windows/storage.c). File form only (a literal master password on
     * argv is readable by other same-user processes). NOT SSH-gated - it unlocks
     * a local store regardless of protocol - and distinct from -pwfile, which
     * sets the SSH login password. Non-interactive, so -batch-safe.
     *
     * Unguarded since 0.85.1.15 (klink, kscp and ksftp take it): this file is
     * compiled twice, into the kitty targets with MOD_PERSO and into the
     * settings library without it, and every symbol below now lives in that
     * library (kitty_secretstore.c, kitty_fileperm.c). Until then a guard was
     * needed - unguarded, the console tools did not link, which an incremental
     * build hid for weeks. A clean build is the test for this block. */
    if (!strcmp(p, "-masterpwfile")) {
        RETURN(2);
        /* NOT saveable, deliberately. SAVEABLE() defers an option to the second
         * pass (cmdline_run_saved), which runs AFTER -load has already read the
         * session - and reading a session is exactly what needs this passphrase.
         * Deferred, it arrived too late: the master-password unwrap ran with
         * none supplied, handed back an empty password, and the session failed
         * to authenticate with no explanation. `-masterpwfile f -load s` was
         * therefore impossible, which is to say a master-password store could
         * not be used unattended at all.
         * This is store state needed TO READ a session, not a session setting,
         * so it must take effect the moment it is parsed. The console tools go
         * further and take it before ANY argument (kitty_console_store_init),
         * so `-load s -masterpwfile f` works there too; it is then done here. */
        if (!kitty_masterpwfile_done) {
            Filename *fn = strcmp(value, "-") ? cmdline_arg_to_filename(nextarg) : NULL;
            kitty_masterpwfile_apply(value, fn);
            if (fn)
                filename_free(fn);
        }
    }

    if (!strcmp(p, "-agent") || !strcmp(p, "-pagent") ||
        !strcmp(p, "-pageant")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_bool(conf, CONF_tryagent, true);
    }
    if (!strcmp(p, "-noagent") || !strcmp(p, "-nopagent") ||
        !strcmp(p, "-nopageant")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_bool(conf, CONF_tryagent, false);
    }
    if (!strcmp(p, "-noconfirm")) {
        /* KiTTY: skip the "Are you sure you want to close this session?" prompt
         * for this launch (forces the Warn-before-closing option off). Does not
         * affect the SSH host-key / weak-crypto security confirmations. */
        RETURN(1);
        SAVEABLE(0);
        conf_set_bool(conf, CONF_warn_on_close, false);
    }

    if (!strcmp(p, "-no-trivial-auth")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_bool(conf, CONF_ssh_no_trivial_userauth, true);
    }

    if (!strcmp(p, "-share")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_bool(conf, CONF_ssh_connection_sharing, true);
    }
    if (!strcmp(p, "-noshare")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_bool(conf, CONF_ssh_connection_sharing, false);
    }
    if (!strcmp(p, "-A")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_FILETRANSFER | TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_bool(conf, CONF_agentfwd, true);
    }
    if (!strcmp(p, "-a")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_FILETRANSFER | TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_bool(conf, CONF_agentfwd, false);
    }

    if (!strcmp(p, "-X")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_FILETRANSFER | TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_bool(conf, CONF_x11_forward, true);
    }
    if (!strcmp(p, "-x")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_FILETRANSFER | TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_bool(conf, CONF_x11_forward, false);
    }

    if (!strcmp(p, "-t")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_FILETRANSFER | TOOLTYPE_NONNETWORK);
        SAVEABLE(1);    /* lower priority than -m */
        conf_set_bool(conf, CONF_nopty, false);
        kitty_pty_forced = true;    /* KiTTY: wins over klink's stdin rule */
    }
    if (!strcmp(p, "-T")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_FILETRANSFER | TOOLTYPE_NONNETWORK);
        SAVEABLE(1);
        conf_set_bool(conf, CONF_nopty, true);
    }

    if (!strcmp(p, "-N")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_FILETRANSFER | TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_bool(conf, CONF_ssh_no_shell, true);
    }

    if (!strcmp(p, "-C")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_bool(conf, CONF_compression, true);
    }

    if (!strcmp(p, "-1")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_int(conf, CONF_sshprot, 0);   /* ssh protocol 1 only */
    }
    if (!strcmp(p, "-2")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_int(conf, CONF_sshprot, 3);   /* ssh protocol 2 only */
    }

    if (!strcmp(p, "-i")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        Filename *fn = cmdline_arg_to_filename(nextarg);
        conf_set_filename(conf, CONF_keyfile, fn);
        filename_free(fn);
    }

    if (!strcmp(p, "-cert")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        Filename *fn = cmdline_arg_to_filename(nextarg);
        conf_set_filename(conf, CONF_detached_cert, fn);
        filename_free(fn);
    }

    if (!strcmp(p, "-4") || !strcmp(p, "-ipv4")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(1);
        conf_set_int(conf, CONF_addressfamily, ADDRTYPE_IPV4);
    }
    if (!strcmp(p, "-6") || !strcmp(p, "-ipv6")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(1);
        conf_set_int(conf, CONF_addressfamily, ADDRTYPE_IPV6);
    }
    if (!strcmp(p, "-sercfg")) {
        const char *nextitem;
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_FILETRANSFER | TOOLTYPE_NONNETWORK);
        SAVEABLE(1);
        if (conf_get_int(conf, CONF_protocol) != PROT_SERIAL)
            cmdline_error("the -sercfg option can only be used with the "
                          "serial protocol");
        /* Value[0] contains one or more , separated values, like 19200,8,n,1,X */
        nextitem = value;
        while (nextitem[0] != '\0') {
            int length, skip;
            char *end = strchr(nextitem, ',');
            if (!end) {
                length = strlen(nextitem);
                skip = 0;
            } else {
                length = end - nextitem;
                skip = 1;
            }
            if (length == 1) {
                switch (*nextitem) {
                  case '1':
                  case '2':
                    conf_set_int(conf, CONF_serstopbits, 2 * (*nextitem-'0'));
                    break;

                  case '5':
                  case '6':
                  case '7':
                  case '8':
                  case '9':
                    conf_set_int(conf, CONF_serdatabits, *nextitem-'0');
                    break;

                  case 'n':
                    conf_set_int(conf, CONF_serparity, SER_PAR_NONE);
                    break;
                  case 'o':
                    conf_set_int(conf, CONF_serparity, SER_PAR_ODD);
                    break;
                  case 'e':
                    conf_set_int(conf, CONF_serparity, SER_PAR_EVEN);
                    break;
                  case 'm':
                    conf_set_int(conf, CONF_serparity, SER_PAR_MARK);
                    break;
                  case 's':
                    conf_set_int(conf, CONF_serparity, SER_PAR_SPACE);
                    break;

                  case 'N':
                    conf_set_int(conf, CONF_serflow, SER_FLOW_NONE);
                    break;
                  case 'X':
                    conf_set_int(conf, CONF_serflow, SER_FLOW_XONXOFF);
                    break;
                  case 'R':
                    conf_set_int(conf, CONF_serflow, SER_FLOW_RTSCTS);
                    break;
                  case 'D':
                    conf_set_int(conf, CONF_serflow, SER_FLOW_DSRDTR);
                    break;

                  default:
                    cmdline_error("Unrecognised suboption \"-sercfg %c\"",
                                  *nextitem);
                }
            } else if (length == 3 && !strncmp(nextitem,"1.5",3)) {
                /* Messy special case */
                conf_set_int(conf, CONF_serstopbits, 3);
            } else {
                char *speedstr = dupprintf("%.*s", length, nextitem);
                int serspeed = atoi(speedstr);
                sfree(speedstr);
                if (serspeed != 0) {
                    conf_set_int(conf, CONF_serspeed, serspeed);
                } else {
                    cmdline_error("Unrecognised suboption \"-sercfg %s\"",
                                  nextitem);
                }
            }
            nextitem += length + skip;
        }
    }

    if (!strcmp(p, "-sessionlog")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_FILETRANSFER);
        /* but available even in TOOLTYPE_NONNETWORK, cf pterm "-log" */
        SAVEABLE(0);
        Filename *fn = cmdline_arg_to_filename(nextarg);
        conf_set_filename(conf, CONF_logfilename, fn);
        conf_set_int(conf, CONF_logtype, LGTYP_DEBUG);
        filename_free(fn);
    }

    if (!strcmp(p, "-sshlog") ||
        !strcmp(p, "-sshrawlog")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        Filename *fn = cmdline_arg_to_filename(nextarg);
        conf_set_filename(conf, CONF_logfilename, fn);
        conf_set_int(conf, CONF_logtype,
                     !strcmp(p, "-sshlog") ? LGTYP_PACKETS :
                     /* !strcmp(p, "-sshrawlog") ? */ LGTYP_SSHRAW);
        filename_free(fn);
    }

    if (!strcmp(p, "-logoverwrite")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_int(conf, CONF_logxfovr, LGXF_OVR);
    }

    if (!strcmp(p, "-logappend")) {
        RETURN(1);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_int(conf, CONF_logxfovr, LGXF_APN);
    }

    if (!strcmp(p, "-proxycmd")) {
        RETURN(2);
        UNAVAILABLE_IN(TOOLTYPE_NONNETWORK);
        SAVEABLE(0);
        conf_set_int(conf, CONF_proxy_type, PROXY_CMD);
        conf_set_str(conf, CONF_proxy_telnet_command, value);
    }

    if (!strcmp(p, "-batch")) {
        RETURN(1);
        SAVEABLE(0);
        if (!console_set_batch_mode(true)) {
            cmdline_report_unavailable(p);
            return ret;
        }
    }

    if (!strcmp(p, "-legacy-stdio-prompts") ||
        !strcmp(p, "-legacy_stdio_prompts")) {
        RETURN(1);
        if (!console_set_stdio_prompts(true)) {
            cmdline_report_unavailable(p);
            return ret;
        }
    }

    if (!strcmp(p, "-legacy-charset-handling") ||
        !strcmp(p, "-legacy_charset_handling")) {
        RETURN(1);
        if (!set_legacy_charset_handling(true)) {
            cmdline_report_unavailable(p);
            return ret;
        }
    }

#ifdef _WINDOWS
    /*
     * Cross-tool options only available on Windows.
     */
    if (!strcmp(p, "-restrict-acl") || !strcmp(p, "-restrict_acl") ||
        !strcmp(p, "-restrictacl")) {
        RETURN(1);
        restrict_process_acl();
    }
#endif

    return ret;                        /* unrecognised */
}

void cmdline_run_saved(Conf *conf)
{
    for (size_t pri = 0; pri < NPRIORITIES; pri++) {
        for (size_t i = 0; i < saves[pri].nsaved; i++)
            cmdline_process_param(saves[pri].params[i].p,
                                  saves[pri].params[i].value, 0, conf);
        saves[pri].nsaved = 0;
    }
}

bool cmdline_host_ok(Conf *conf)
{
    /*
     * Return true if the command-line arguments we've processed in
     * TOOLTYPE_HOST_ARG mode are sufficient to justify launching a
     * session.
     */
    assert(cmdline_tooltype & TOOLTYPE_HOST_ARG);

    /*
     * Of course, if we _can't_ launch a session, the answer is
     * clearly no.
     */
    if (!conf_launchable(conf))
        return false;

    /*
     * But also, if we haven't seen either a -load option or a
     * hostname argument, i.e. the only saved settings we've loaded
     * are Default Settings plus any non-hostname-based stuff from the
     * command line, then the answer is still no, _even_ if this Conf
     * is launchable. Otherwise, if you saved your favourite hostname
     * into Default Settings, then just running 'putty' without
     * arguments would connect to it without ever offering you the
     * option to connect to something else or change the setting.
     */
    if (!seen_hostname_argument && !loaded_session)
        return false;

    return true;
}

/* KiTTY: -masterpwfile before ANY argument is processed. -load reads the
 * session the moment it is parsed, so `-load s -masterpwfile f` met the
 * protected password before the master password - kitty.exe prompted in its
 * dialog, a console tool under -batch stopped with "give -masterpwfile"
 * although it was given. Called once the store is set up (the
 * PortablePasswordProtection conflict needs it): by the console tools in
 * kitty_console_store_init, by kitty.exe right after InitWinMain
 * (windows/window.c). The option itself is then a no-op. */
void kitty_masterpwfile_prescan(void)
{
    int argc = 0, i;
    LPWSTR *argv = CommandLineToArgvW(GetCommandLineW(), &argc);

    for (i = 1; argv && i + 1 < argc; i++) {
        if (wcscmp(argv[i], L"-masterpwfile"))
            continue;
        char *shown = dup_wc_to_mb(CP_UTF8, argv[i + 1], "");
        Filename *fn = wcscmp(argv[i + 1], L"-") ? filename_from_wstr(argv[i + 1]) : NULL;
        kitty_masterpwfile_apply(shown, fn);
        if (fn)
            filename_free(fn);
        sfree(shown);
        break;
    }
    if (argv)
        LocalFree(argv);
}

/* KiTTY: -masterpwfile, applied - from the option above, or before any
 * argument (kitty_masterpwfile_prescan). `shown` is the
 * argument as typed ("-" = the first line of standard input), `fn` the file
 * (NULL for "-"). Every refusal is a cmdline_error, which ends the run. */
bool kitty_masterpwfile_done = false;

void kitty_masterpwfile_apply(const char *shown, Filename *fn)
{
    kitty_masterpwfile_done = true;
    /* The two non-interactive ways to protect a portable store are mutually
     * exclusive, and honouring either one silently would misreport where the
     * protection came from: kitty.ini already specifies "protect with DPAPI,
     * never a master password", and this switch specifies the opposite. Refuse
     * rather than pick a winner. kitty.ini is read at startup (InitWinMain,
     * kitty_console_store_init), before the command line. */
    if (kitty_portable_password_dpapi()) {
        cmdline_error(KT_CLI_MPWFILE_CONFLICT);
    }
    if (!fn) {
        /* "-": the master password is the first line of standard input,
         * for a script that pipes it in (echo %X% | kscp -masterpwfile -).
         * Read a byte at a time straight from the handle, never through
         * stdio: klink and ksftp read the REST of stdin themselves, and a
         * buffered read would swallow it. On a console there is nothing
         * to read ahead - the no-echo prompt comes when a protected value
         * is actually met (kitty_console_mpw.c). */
        HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
        DWORD cmode;
        if (in && in != INVALID_HANDLE_VALUE && !GetConsoleMode(in, &cmode)) {
            /* The whole first line, to its newline: a fixed buffer cut a
             * long line, used the cut part, and left the rest in stdin for
             * klink and ksftp to send to the server. Longer than any
             * password KiTTY++ takes: read to its end all the same (nothing
             * of it stays behind), then refused. */
            strbuf *line = strbuf_new_nm();
            size_t n = 0;
            bool toolong = false;
            DWORD got;
            char c;
            while (ReadFile(in, &c, 1, &got, NULL) && got == 1 && c != '\n') {
                if (n < KITTY_PW_MAX + 1) {
                    put_byte(line, c);
                    n++;
                } else
                    toolong = true;
            }
            if (n > KITTY_PW_MAX)
                toolong = true;
            if (n && line->s[n - 1] == '\r')
                n--;
            if (toolong) {
                strbuf_free(line);     /* wiped (strbuf_new_nm) */
                cmdline_error(KT_CLI_MPWFILE_STDIN_TOO_LONG, KITTY_PW_MAX);
            }
            if (!n) {
                strbuf_free(line);
                cmdline_error(KT_CLI_MPWFILE_STDIN_EMPTY);
            }
            line->s[n] = '\0';
            kitty_set_master_passphrase(line->s);
            strbuf_free(line);
        } else if (!in || in == INVALID_HANDLE_VALUE) {
            cmdline_error(KT_CLI_MPWFILE_STDIN_EMPTY);
        }
        return;
    }
    {
        /* nobody but the user may read it: the file IS the protection of
         * every password it unlocks (kitty_fileperm.c) */
        char who[300];
        switch (kitty_secret_file_check(filename_to_wstr(fn), who, sizeof(who))) {
          case KFP_PRIVATE:
            break;
          case KFP_READABLE:
            cmdline_error(KT_CLI_MPWFILE_PERM_READABLE, shown, who, shown);
            break;
          case KFP_OWNER:
            cmdline_error(KT_CLI_MPWFILE_PERM_OWNER, shown, who[0] ? who : "an unknown account", shown);
            break;
          case KFP_NO_ACL:
            cmdline_error(KT_CLI_MPWFILE_PERM_NOACL, shown);
            break;
          case KFP_NULL_DACL:
            cmdline_error(KT_CLI_MPWFILE_PERM_NULLDACL, shown, shown);
            break;
          case KFP_MISSING:     /* the open below reports it */
            break;
          default:
            cmdline_error(KT_CLI_MPWFILE_PERM_UNKNOWN, shown, who);
            break;
        }
    }
    FILE *fp = f_open(fn, "r", false);
    if (!fp) {
        cmdline_error(KT_CLI_MPWFILE_OPEN_FAILED, shown);
    } else {
        char *mpw = chomp(fgetline(fp));
        fclose(fp);
        if (!mpw)
            cmdline_error(KT_CLI_MPWFILE_READ_FAILED, shown);
        else {
            kitty_set_master_passphrase(mpw);
            smemclr(mpw, strlen(mpw));
            sfree(mpw);
        }
    }
}
