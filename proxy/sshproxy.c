/*
 * sshproxy.c: implement a Socket type that talks to an entire
 * subsidiary SSH connection (sometimes called a 'jump host').
 */

#include <stdio.h>
#include <assert.h>

#include "putty.h"
#include "kitty/kitty_winevent.h"   /* KiTTY: the hop's login records */
#include "ssh.h"
#include "network.h"
#include "storage.h"
#include "proxy.h"
#include "kitty/kitty_pwmem.h"   /* the proxy password is wrapped in memory */
#include "kitty/kitty_sessionpath.h"   /* a jump host named by a session path */
#include "kitty/kitty_jumphost.h"   /* -proxyhostkey, -proxy-accept-new */
#include "kitty/kitty_text.h"       /* the jump host in a fatal error */
#include "kitty/kitty_knock.h"      /* KiTTY: kitty_sshproxy_reply */

const bool ssh_proxy_supported = true;

typedef struct SshProxy {
    char *errmsg;
    Conf *conf;
    LogContext *logctx;
    Backend *backend;
    LogPolicy *clientlp;
    Seat *clientseat;
    Interactor *clientitr;

    bool got_proxy_password, tried_proxy_password;
    char *proxy_password;

    /* KiTTY: how deep this link is in a chain of SSH proxies. Written into the
     * child's Conf so the next link inherits it; see sshproxy_new_connection. */
    int chain_depth;

    ProxyStderrBuf psb;
    Plug *plug;

    bool frozen;
    bufchain ssh_to_socket;
    bool rcvd_eof_ssh_to_socket, sent_eof_ssh_to_socket;
    bool conn_established;

    SockAddr *addr;
    int port;

    /* Traits implemented: we're a Socket from the point of view of
     * the client connection, and a Seat from the POV of the SSH
     * backend we instantiate. */
    Socket sock;
    LogPolicy logpolicy;
    Seat seat;
} SshProxy;

static Plug *sshproxy_plug(Socket *s, Plug *p)
{
    SshProxy *sp = container_of(s, SshProxy, sock);
    Plug *oldplug = sp->plug;
    if (p)
        sp->plug = p;
    return oldplug;
}

static void sshproxy_close(Socket *s)
{
    SshProxy *sp = container_of(s, SshProxy, sock);

    kitty_wev_hop_remove(&sp->seat);   /* KiTTY */
    sk_addr_free(sp->addr);
    sfree(sp->errmsg);
    conf_free(sp->conf);
    if (sp->backend)
        backend_free(sp->backend);
    if (sp->logctx)
        log_free(sp->logctx);
    if (sp->proxy_password)
        burnstr(sp->proxy_password);
    bufchain_clear(&sp->ssh_to_socket);

    delete_callbacks_for_context(sp);
    sfree(sp);
}

static size_t sshproxy_write(Socket *s, const void *data, size_t len)
{
    SshProxy *sp = container_of(s, SshProxy, sock);
    if (!sp->backend)
        return 0;
    backend_send(sp->backend, data, len);
    return backend_sendbuffer(sp->backend);
}

static size_t sshproxy_write_oob(Socket *s, const void *data, size_t len)
{
    /*
     * oob data is treated as inband; nasty, but nothing really
     * better we can do
     */
    return sshproxy_write(s, data, len);
}

static void sshproxy_write_eof(Socket *s)
{
    SshProxy *sp = container_of(s, SshProxy, sock);
    if (!sp->backend)
        return;
    backend_special(sp->backend, SS_EOF, 0);
}

static void try_send_ssh_to_socket(void *ctx);

static void try_send_ssh_to_socket_cb(void *ctx)
{
    SshProxy *sp = (SshProxy *)ctx;
    try_send_ssh_to_socket(sp);
    if (sp->backend)
        backend_unthrottle(sp->backend, bufchain_size(&sp->ssh_to_socket));
}

static void sshproxy_set_frozen(Socket *s, bool is_frozen)
{
    SshProxy *sp = container_of(s, SshProxy, sock);
    sp->frozen = is_frozen;
    if (!sp->frozen)
        queue_toplevel_callback(try_send_ssh_to_socket_cb, sp);
}

static const char *sshproxy_socket_error(Socket *s)
{
    SshProxy *sp = container_of(s, SshProxy, sock);
    return sp->errmsg;
}

static const SocketVtable SshProxy_sock_vt = {
    .plug = sshproxy_plug,
    .close = sshproxy_close,
    .write = sshproxy_write,
    .write_oob = sshproxy_write_oob,
    .write_eof = sshproxy_write_eof,
    .set_frozen = sshproxy_set_frozen,
    .socket_error = sshproxy_socket_error,
    .endpoint_info = nullsock_endpoint_info,
};

/* KiTTY: the jump host's answer to the channel this connection opens, for
 * port knocking (kitty_proxy_reply): 0 once it opened, else the reason
 * code of its refusal. False before either. */
bool kitty_sshproxy_reply(Socket *s, int *kind, unsigned *code)
{
    SshProxy *sp;

    if (!s || s->vt != &SshProxy_sock_vt)
        return false;
    sp = container_of(s, SshProxy, sock);
    if (sp->conn_established) {
        *kind = KNOCK_REPLY_SSH;
        *code = 0;
        return true;
    }
    if (sp->backend && ssh_kitty_open_failure(sp->backend, code)) {
        *kind = KNOCK_REPLY_SSH;
        return true;
    }
    return false;
}

static void sshproxy_eventlog(LogPolicy *lp, const char *event)
{
    SshProxy *sp = container_of(lp, SshProxy, logpolicy);
    log_proxy_stderr(sp->plug, &sp->sock, &sp->psb, event, strlen(event));
    log_proxy_stderr(sp->plug, &sp->sock, &sp->psb, "\n", 1);
}

static int sshproxy_askappend(LogPolicy *lp, Filename *filename,
                              void (*callback)(void *ctx, int result),
                              void *ctx)
{
    SshProxy *sp = container_of(lp, SshProxy, logpolicy);

    /*
     * If we have access to the outer LogPolicy, pass on this request
     * to the end user.
     */
    if (sp->clientlp)
        return lp_askappend(sp->clientlp, filename, callback, ctx);

    /*
     * Otherwise, fall back to the safe noninteractive assumption.
     */
    char *msg = dupprintf("Log file \"%s\" already exists; logging cancelled",
                          filename_to_str(filename));
    sshproxy_eventlog(lp, msg);
    sfree(msg);
    return 0;
}

static void sshproxy_logging_error(LogPolicy *lp, const char *event)
{
    SshProxy *sp = container_of(lp, SshProxy, logpolicy);

    /*
     * If we have access to the outer LogPolicy, pass on this request
     * to it.
     */
    if (sp->clientlp) {
        lp_logging_error(sp->clientlp, event);
        return;
    }

    /*
     * Otherwise, the best we can do is to put it in the outer SSH
     * connection's Event Log.
     */
    char *msg = dupprintf("Logging error: %s", event);
    sshproxy_eventlog(lp, msg);
    sfree(msg);
}

static const LogPolicyVtable SshProxy_logpolicy_vt = {
    .eventlog = sshproxy_eventlog,
    .askappend = sshproxy_askappend,
    .logging_error = sshproxy_logging_error,
    .verbose = null_lp_verbose_no,
};

/*
 * Function called when we encounter an error during connection setup that's
 * likely to be the cause of terminating the proxy SSH connection. Putting it
 * in the Event Log is useful on general principles; also putting it in
 * sp->errmsg meaks that it will be passed back through plug_closing when the
 * proxy SSH connection actually terminates, so that the end user will see
 * what went wrong in the proxy connection.
 */
static void sshproxy_error(SshProxy *sp, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    char *msg = dupvprintf(fmt, ap);
    va_end(ap);

    if (!sp->errmsg)
        sp->errmsg = dupstr(msg);

    sshproxy_eventlog(&sp->logpolicy, msg);
    sfree(msg);
}

static void try_send_ssh_to_socket(void *ctx)
{
    SshProxy *sp = (SshProxy *)ctx;

    if (sp->frozen)
        return;

    while (bufchain_size(&sp->ssh_to_socket)) {
        ptrlen pl = bufchain_prefix(&sp->ssh_to_socket);
        plug_receive(sp->plug, 0, pl.ptr, pl.len);
        bufchain_consume(&sp->ssh_to_socket, pl.len);
    }

    if (sp->rcvd_eof_ssh_to_socket &&
        !sp->sent_eof_ssh_to_socket) {
        sp->sent_eof_ssh_to_socket = true;
        plug_closing_normal(sp->plug);
    }
}

static void sshproxy_notify_session_started(Seat *seat)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);

    if (sp->clientseat)
        interactor_return_seat(sp->clientitr);
    sp->conn_established = true;

    plug_log(sp->plug, &sp->sock, PLUGLOG_CONNECT_SUCCESS, sp->addr, sp->port,
             NULL, 0);
}

static size_t sshproxy_output(Seat *seat, SeatOutputType type,
                              const void *data, size_t len)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);
    switch (type) {
      case SEAT_OUTPUT_STDOUT:
        bufchain_add(&sp->ssh_to_socket, data, len);
        try_send_ssh_to_socket(sp);
        break;
      case SEAT_OUTPUT_STDERR:
        log_proxy_stderr(sp->plug, &sp->sock, &sp->psb, data, len);
        break;
    }
    return bufchain_size(&sp->ssh_to_socket);
}

static inline InteractionReadySeat wrap(Seat *seat)
{
    /*
     * When we receive interaction requests from the proxy and want to
     * pass them on to our client Seat, we have to present them to the
     * latter in the form of an InteractionReadySeat. This forwarding
     * scenario is the one case where we _mustn't_ get an
     * InteractionReadySeat by calling interactor_announce(), because
     * the point is that we're _not_ the originating Interactor, we're
     * just forwarding the request from the real one, which has
     * already announced itself.
     *
     * So, just here in the code, it really is the right thing to make
     * an InteractionReadySeat out of a plain Seat * without an
     * announcement.
     */
    InteractionReadySeat iseat;
    iseat.seat = seat;
    return iseat;
}

static size_t sshproxy_banner(Seat *seat, const void *data, size_t len)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);
    if (sp->clientseat) {
        /*
         * If we have access to the outer Seat, pass the SSH login
         * banner on to it.
         */
        return seat_banner(wrap(sp->clientseat), data, len);
    } else {
        return 0;
    }
}

static bool sshproxy_eof(Seat *seat)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);
    sp->rcvd_eof_ssh_to_socket = true;
    try_send_ssh_to_socket(sp);
    return false;
}

static void sshproxy_sent(Seat *seat, size_t new_bufsize)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);
    plug_sent(sp->plug, new_bufsize);
}

static void sshproxy_send_close(SshProxy *sp)
{
    if (sp->clientseat)
        interactor_return_seat(sp->clientitr);

    if (!sp->conn_established)
        plug_log(sp->plug, &sp->sock, PLUGLOG_CONNECT_FAILED, sp->addr,
                 sp->port, sp->errmsg, 0);

    if (sp->errmsg)
        plug_closing_error(sp->plug, sp->errmsg);
    else if (!sp->conn_established && backend_exitcode(sp->backend) == 0)
        plug_closing_user_abort(sp->plug);
    else
        plug_closing_normal(sp->plug);
}

static void sshproxy_notify_remote_disconnect_callback(void *vctx)
{
    SshProxy *sp = (SshProxy *)vctx;

    /* notify_remote_disconnect can be called redundantly, so first
     * check if the backend really has become disconnected */
    if (backend_connected(sp->backend))
        return;

    sshproxy_send_close(sp);
}

static void sshproxy_notify_remote_disconnect(Seat *seat)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);
    queue_toplevel_callback(sshproxy_notify_remote_disconnect_callback, sp);
}

static SeatPromptResult sshproxy_get_userpass_input(Seat *seat, prompts_t *p)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);

    /*
     * If we have a stored proxy_password, use that, via logic similar
     * to cmdline_get_passwd_input: we only try it if we're given a
     * prompts_t containing exactly one prompt, and that prompt is set
     * to non-echoing.
     */
    if (sp->got_proxy_password && !sp->tried_proxy_password &&
        p->n_prompts == 1 && !p->prompts[0]->echo) {
        prompt_set_result(p->prompts[0], sp->proxy_password);
        burnstr(sp->proxy_password);
        sp->proxy_password = NULL;
        sp->tried_proxy_password = true;
        return SPR_OK;
    }

    if (sp->clientseat) {
        /*
         * If we have access to the outer Seat, pass this prompt
         * request on to it.
         *
         * KiTTY: marked as the jump host's, so that the outer seat does
         * not answer it with the password of the session's own host.
         */
        p->from_proxy_hop = true;
        return seat_get_userpass_input(wrap(sp->clientseat), p);
    }

    /*
     * Otherwise, behave as if noninteractive (like plink -batch):
     * reject all attempts to present a prompt to the user, and log in
     * the Event Log to say why not.
     */
    sshproxy_error(sp, "Unable to provide interactive authentication "
                   "requested by proxy SSH connection");
    return SPR_SW_ABORT("Noninteractive SSH proxy cannot perform "
                        "interactive authentication");
}

static void sshproxy_connection_fatal_callback(void *vctx)
{
    SshProxy *sp = (SshProxy *)vctx;
    sshproxy_send_close(sp);
}

static void sshproxy_connection_fatal(Seat *seat, const char *message)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);
    if (!sp->errmsg) {
        /* KiTTY: with the jump host's host and port, so a refused key
         * shows which -proxyhostkey the run needs */
        sp->errmsg = dupprintf(
            "fatal error in proxy SSH connection: " KT_PROXY_HOP_FATAL,
            conf_get_str(sp->conf, CONF_host),
            conf_get_int(sp->conf, CONF_port), message);
        queue_toplevel_callback(sshproxy_connection_fatal_callback, sp);
    }
}

static void sshproxy_nonfatal(Seat *seat, const char *message)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);
    if (sp->clientseat)
        seat_nonfatal(sp->clientseat, "error in proxy SSH connection: %s",
                      message);
}

static SeatPromptResult sshproxy_confirm_ssh_host_key(
    Seat *seat, const char *host, int port, const char *keytype,
    char *keystr, SeatDialogText *text, HelpCtx helpctx,
    void (*callback)(void *ctx, SeatPromptResult result), void *ctx)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);

    if (sp->clientseat) {
        /*
         * If we have access to the outer Seat, pass this prompt
         * request on to it.
         */
        return seat_confirm_ssh_host_key(
            wrap(sp->clientseat), host, port, keytype, keystr, text,
            helpctx, callback, ctx);
    }

    /*
     * Otherwise, behave as if we're in batch mode, i.e. take the safe
     * option in the absence of interactive confirmation, i.e. abort
     * the connection.
     */
    return SPR_SW_ABORT("Noninteractive SSH proxy cannot confirm host key");
}

static void sshproxy_format_seatdialogtext(strbuf *sb, SeatDialogText *text)
{
    for (SeatDialogTextItem *item = text->items,
             *end = item+text->nitems; item < end; item++) {
        switch (item->type) {
          case SDT_SCARY_HEADING:
          case SDT_PARA:
          case SDT_DISPLAY:
            put_stringz(sb, item->text);
            put_byte(sb, '\n');
            break;
          case SDT_BATCH_ABORT:
            put_stringz(sb, item->text);
            put_byte(sb, '\n');
            goto endloop;
          default:
            break;
        }
    }

  endloop:
    while (strbuf_chomp(sb, '\n'));
}

static SeatPromptResult sshproxy_confirm_weak_crypto_primitive(
    Seat *seat, SeatDialogText *text,
    void (*callback)(void *ctx, SeatPromptResult result), void *ctx)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);

    if (sp->clientseat) {
        /*
         * If we have access to the outer Seat, pass this prompt
         * request on to it.
         */
        return seat_confirm_weak_crypto_primitive(
            wrap(sp->clientseat), text, callback, ctx);
    }

    /*
     * Otherwise, behave as if we're in batch mode: take the safest
     * option.
     */
    strbuf *sb = strbuf_new();
    sshproxy_format_seatdialogtext(sb, text);
    sshproxy_error(sp, sb->s);
    strbuf_free(sb);

    return SPR_SW_ABORT("Noninteractive SSH proxy cannot confirm "
                        "weak crypto primitive");
}

static SeatPromptResult sshproxy_confirm_weak_cached_hostkey(
    Seat *seat, SeatDialogText *text,
    void (*callback)(void *ctx, SeatPromptResult result), void *ctx)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);

    if (sp->clientseat) {
        /*
         * If we have access to the outer Seat, pass this prompt
         * request on to it.
         */
        return seat_confirm_weak_cached_hostkey(
            wrap(sp->clientseat), text, callback, ctx);
    }

    /*
     * Otherwise, behave as if we're in batch mode: take the safest
     * option.
     */
    strbuf *sb = strbuf_new();
    sshproxy_format_seatdialogtext(sb, text);
    sshproxy_error(sp, sb->s);
    strbuf_free(sb);

    return SPR_SW_ABORT("Noninteractive SSH proxy cannot confirm "
                        "weak cached host key");
}

static const SeatDialogPromptDescriptions *sshproxy_prompt_descriptions(
    Seat *seat)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);

    /* If we have a client seat, return their prompt descriptions, so
     * that prompts passed on to them will make sense. */
    if (sp->clientseat)
        return seat_prompt_descriptions(sp->clientseat);

    /* Otherwise, it doesn't matter what we return, so do the easiest thing. */
    return nullseat_prompt_descriptions(NULL);
}

static StripCtrlChars *sshproxy_stripctrl_new(
    Seat *seat, BinarySink *bs_out, SeatInteractionContext sic)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);
    if (sp->clientseat)
        return seat_stripctrl_new(sp->clientseat, bs_out, sic);
    else
        return NULL;
}

static void sshproxy_set_trust_status(Seat *seat, bool trusted)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);
    if (sp->clientseat)
        seat_set_trust_status(sp->clientseat, trusted);
}

static bool sshproxy_can_set_trust_status(Seat *seat)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);
    return sp->clientseat && seat_can_set_trust_status(sp->clientseat);
}

static bool sshproxy_verbose(Seat *seat)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);
    return sp->clientseat && seat_verbose(sp->clientseat);
}

static bool sshproxy_interactive(Seat *seat)
{
    SshProxy *sp = container_of(seat, SshProxy, seat);
    return sp->clientseat && seat_interactive(sp->clientseat);
}

static const SeatVtable SshProxy_seat_vt = {
    .output = sshproxy_output,
    .eof = sshproxy_eof,
    .sent = sshproxy_sent,
    .banner = sshproxy_banner,
    .get_userpass_input = sshproxy_get_userpass_input,
    .notify_session_started = sshproxy_notify_session_started,
    .notify_remote_exit = nullseat_notify_remote_exit,
    .notify_remote_disconnect = sshproxy_notify_remote_disconnect,
    .connection_fatal = sshproxy_connection_fatal,
    .nonfatal = sshproxy_nonfatal,
    .update_specials_menu = nullseat_update_specials_menu,
    .get_ttymode = nullseat_get_ttymode,
    .set_busy_status = nullseat_set_busy_status,
    .confirm_ssh_host_key = sshproxy_confirm_ssh_host_key,
    .confirm_weak_crypto_primitive = sshproxy_confirm_weak_crypto_primitive,
    .confirm_weak_cached_hostkey = sshproxy_confirm_weak_cached_hostkey,
    .prompt_descriptions = sshproxy_prompt_descriptions,
    .is_utf8 = nullseat_is_never_utf8,
    .echoedit_update = nullseat_echoedit_update,
    .get_display = nullseat_get_display,
    .get_windowid = nullseat_get_windowid,
    .get_window_pixel_size = nullseat_get_window_pixel_size,
    .stripctrl_new = sshproxy_stripctrl_new,
    .set_trust_status = sshproxy_set_trust_status,
    .can_set_trust_status = sshproxy_can_set_trust_status,
    .has_mixed_input_stream = nullseat_has_mixed_input_stream_no,
    .verbose = sshproxy_verbose,
    .interactive = sshproxy_interactive,
    .get_cursor_position = nullseat_get_cursor_position,
};

Socket *sshproxy_new_connection(SockAddr *addr, const char *hostname,
                                int port, bool privport,
                                bool oobinline, bool nodelay, bool keepalive,
                                Plug *plug, Conf *clientconf,
                                Interactor *clientitr)
{
    SshProxy *sp = snew(SshProxy);
    memset(sp, 0, sizeof(*sp));

    sp->sock.vt = &SshProxy_sock_vt;
    sp->logpolicy.vt = &SshProxy_logpolicy_vt;
    sp->seat.vt = &SshProxy_seat_vt;
    sp->plug = plug;
    psb_init(&sp->psb);
    bufchain_init(&sp->ssh_to_socket);

    sp->addr = addr;
    sp->port = port;

    /*
     * KiTTY: refuse a chain that has gone too deep, BEFORE building anything.
     *
     * A jump host is configured from a Conf that may itself name a proxy, so a
     * configuration leading back into its own chain recurses without bound -
     * observed as a wall of "Making proxy^N SSH connection to ..." and a window
     * that stopped responding. No identity rule and no cycle rule: a jump host
     * reached through itself is legitimate, and host names tell us nothing
     * reliable. Only the depth is bounded.
     *
     * The depth travels DOWN the chain in each child's Conf (set further down), so
     * overlapping connections cannot interfere with each other. The limit arrives
     * the same way, because this file compiles into the shared crypto library
     * without MOD_PERSO and so cannot call a KiTTY accessor.
     *
     * The message stays short and names the setting that raises it; the chain
     * itself goes to the Event Log, one host per line, because that scrolls and
     * can be copied and an error box cannot.
     */
    {
        int depth = conf_get_int(clientconf, CONF_proxy_chain_depth);
        int maxdepth = conf_get_int(clientconf, CONF_proxy_chain_max);
        /* sshproxy_close() unconditionally conf_free()s this, and conf_free()
         * dereferences its argument - so the refusal below must not return with
         * it still NULL. Allocating here rather than adding a guard keeps every
         * exit from this function looking the same. */
        if (!sp->conf)
            sp->conf = conf_new();
        if (maxdepth <= 0)
            maxdepth = 5;            /* kitty.ini [KiTTY] proxychainmax */
        if (depth >= maxdepth) {
            /* No pointer to the Event Log here: this refusal happens before a
             * terminal window exists, so there is nothing for the user to open.
             * The chain is still logged for the cases that do have a window. */
            sp->errmsg = dupprintf(
                "too many chained proxies (limit %d). Raise proxychainmax in the "
                "[KiTTY] section of kitty.ini if that is intended.", maxdepth);
            return &sp->sock;
        }
        sp->chain_depth = depth + 1;
    }

    if (!sp->conf)
        sp->conf = conf_new();
    /* Try to treat proxy_hostname as the title of a saved session. If
     * that fails, set up a default Conf of our own treating it as a
     * hostname. */
    const char *proxy_hostname = conf_get_str(clientconf, CONF_proxy_host);

    /*
     * KiTTY: is this proxy host a hostname, or may it be the title of a saved
     * session?
     *
     * Upstream tries the saved session FIRST, and that is wrong for a named
     * proxy in a way that is not harmless: when a jump host is named after a
     * machine that also has a saved session, that SESSION is loaded as the
     * jump-host config - including whatever proxy the session itself carries -
     * so an SSH proxy can silently run through an unrelated HTTP proxy and
     * connect twice to the same host.
     *
     * But it is also long-standing behaviour that people's configurations may
     * rely on, so the answer is NOT decided here any more. It arrives in the
     * Conf, decided per connection by kitty_proxy_select() from the named
     * proxy's own setting or from kitty.ini [KiTTY] namedproxy, and it defaults
     * to 0 - i.e. to exactly what PuTTY has always done.
     *
     * NOT #ifdef MOD_PERSO: this file compiles into the shared `crypto`
     * library, which is built WITHOUT that define, so a guard here would be
     * silently dead code (the trap this project has hit four times). No guard is
     * needed anyway - the option is declared unconditionally in conf.h and is 0
     * in the stock variants, so they keep upstream behaviour.
     */
    bool from_named_proxy = conf_get_int(clientconf, CONF_proxy_named_hostname) != 0;

    /* KiTTY: which reading was used is recorded below, once the log exists -
     * the two look identical in the Event Log otherwise, and "which of the two
     * did it pick" is the whole question this setting answers. */
    bool used_saved_session = false;

    /*
     * KiTTY (hknet/KiTTY#55): the field may name a saved session by its
     * folder path ("Linux\web\jump01"), or by a bare name that exists in one
     * folder only. A bare name that exists in SEVERAL folders fails the
     * connection with the text that names them: falling through to the
     * hostname reading below would look the session's name up in DNS and
     * connect somewhere else entirely. Not MOD_PERSO-guarded, like the rest
     * of this block (the shared crypto library is built without it).
     */
    char *kitty_jump_session = NULL;
    if (!from_named_proxy) {
        char *amb = NULL;
        if (kitty_session_resolve(proxy_hostname, &kitty_jump_session, &amb,
                                  0) == KSP_AMBIGUOUS) {
            sp->errmsg = amb;
            return &sp->sock;
        }
        sfree(amb);
    }

    if (!from_named_proxy &&
        do_defaults(kitty_jump_session ? kitty_jump_session : proxy_hostname,
                    sp->conf)) {
        if (!conf_launchable(sp->conf)) {
            sp->errmsg = dupprintf("saved session '%s' is not launchable",
                                   proxy_hostname);
            sfree(kitty_jump_session);
            return &sp->sock;
        }
        used_saved_session = true;
    } else {
        do_defaults(NULL, sp->conf);
        /* In hostname mode, we default to PROT_SSH. This is more useful than
         * the obvious approach of defaulting to the protocol defined in
         * Default Settings, because only SSH (ok, and bare ssh-connection)
         * can be used for this kind of proxy. */
        conf_set_int(sp->conf, CONF_protocol, PROT_SSH);
        conf_set_str(sp->conf, CONF_host, proxy_hostname);
        {
            /* KiTTY: a named proxy need not carry a port - the field is blank
             * until somebody types in it - and copying that 0 straight through
             * produced "Cannot assign requested address", which reads like a
             * network fault rather than a missing setting. An SSH jump host
             * with no port stated means 22. */
            int pport = conf_get_int(clientconf, CONF_proxy_port);
            conf_set_int(sp->conf, CONF_port, pport > 0 ? pport : 22);
        }
    }
    sfree(kitty_jump_session);
    const char *proxy_username = conf_get_str(clientconf, CONF_proxy_username);
    if (*proxy_username)
        conf_set_str(sp->conf, CONF_username, proxy_username);

    {
        /* Held wrapped in the client's Conf (kitty/kitty_pwmem.c). What is
         * kept here is the answer to a password prompt of the proxy session,
         * so it has to be the plaintext; the buffer it arrives in is burned
         * as soon as it has been copied. */
        char proxy_password[KITTY_PW_MAX + 1];
        if (kitty_pw_get(clientconf, CONF_proxy_password,
                         proxy_password, sizeof(proxy_password)) > 0) {
            sp->proxy_password = dupstr(proxy_password);
            sp->got_proxy_password = true;
        }
        smemclr(proxy_password, sizeof(proxy_password));
    }

    const struct BackendVtable *backvt = backend_vt_from_proto(
        conf_get_int(sp->conf, CONF_protocol));

    /*
     * We don't actually need an _SSH_ session specifically: it's also
     * OK to use PROT_SSHCONN, because really, the criterion is
     * whether setting CONF_ssh_nc_host will do anything useful. So
     * our check is for whether the backend sets the flag promising
     * that it does.
     */
    if (!backvt || !(backvt->flags & BACKEND_SUPPORTS_NC_HOST)) {
        sp->errmsg = dupprintf("saved session '%s' is not an SSH session",
                               proxy_hostname);
        return &sp->sock;
    }

    /*
     * We also expect that the backend will announce a willingness to
     * notify us that the session has started. Any backend providing
     * NC_HOST should also provide this.
     */
    assert(backvt->flags & BACKEND_NOTIFIES_SESSION_START &&
           "Backend provides NC_HOST without SESSION_START!");

    /*
     * Turn off SSH features we definitely don't want. It would be
     * awkward and counterintuitive to have the proxy SSH connection
     * become a connection-sharing upstream (but it's fine to have it
     * be a downstream, if that's configured). And we don't want to
     * open X forwardings, agent forwardings or (other) port
     * forwardings as a side effect of this one operation.
     */
    conf_set_bool(sp->conf, CONF_ssh_connection_sharing_upstream, false);
    conf_set_bool(sp->conf, CONF_x11_forward, false);
    conf_set_bool(sp->conf, CONF_agentfwd, false);
    for (const char *subkey;
         (subkey = conf_get_str_nthstrkey(sp->conf, CONF_portfwd, 0)) != NULL;)
        conf_del_str_str(sp->conf, CONF_portfwd, subkey);

    /*
     * We'll only be running one channel through this connection
     * (since we've just turned off all the other things we might have
     * done with it), so we can configure it as simple.
     */
    conf_set_bool(sp->conf, CONF_ssh_simple, true);

    int proxy_type = conf_get_int(clientconf, CONF_proxy_type);
    switch (proxy_type) {
      case PROXY_SSH_TCPIP:
        /*
         * Configure the main channel of this SSH session to be a
         * direct-tcpip connection to the destination host/port.
         */
        conf_set_str(sp->conf, CONF_ssh_nc_host, hostname);
        conf_set_int(sp->conf, CONF_ssh_nc_port, port);
        break;

      case PROXY_SSH_SUBSYSTEM:
      case PROXY_SSH_EXEC: {
        Conf *cmd_conf = conf_copy(clientconf);

        /*
         * Unlike the Telnet and Local proxy types, we don't use the
         * proxy username and password fields in the formatted
         * command, because if we use them at all, it's for
         * authenticating to the proxy SSH server.
         */
        conf_set_str(cmd_conf, CONF_proxy_username, "");
        conf_set_str(cmd_conf, CONF_proxy_password, "");

        char *cmd = format_telnet_command(sp->addr, sp->port, cmd_conf, NULL);
        conf_free(cmd_conf);

        conf_set_str(sp->conf, CONF_remote_cmd, cmd);
        sfree(cmd);

        conf_set_bool(sp->conf, CONF_nopty, true);

        /* sp->conf is the jump host's OWN saved session, which may have
         * "the command names a subsystem" ticked for unrelated reasons
         * (its own Remote command); that has nothing to do with this
         * synthesised tunnel command, so set it explicitly either way
         * rather than leaving the jump host's own setting to leak through. */
        conf_set_bool(sp->conf, CONF_ssh_subsys,
                      proxy_type == PROXY_SSH_SUBSYSTEM);

        break;
      }

      default:
        unreachable("bad SSH proxy type");
    }

    /*
     * Do the usual normalisation of things in the Conf like a "user@"
     * prefix on the hostname field.
     */
    prepare_session(sp->conf);

    /*
     * KiTTY: hand the depth and the limit DOWN to this link's own Conf, so that if
     * it in turn configures a proxy, that one sees where it is in the chain.
     *
     * Deliberately AFTER the do_defaults()/prepare_session() work above: when the
     * proxy host names a saved session, do_defaults() replaces this Conf wholesale
     * and would discard anything written earlier. The limit is copied across too,
     * because the child's Conf came from a saved session and knows nothing of the
     * kitty.ini value.
     */
    conf_set_int(sp->conf, CONF_proxy_chain_depth, sp->chain_depth);
    conf_set_int(sp->conf, CONF_proxy_chain_max,
                 conf_get_int(clientconf, CONF_proxy_chain_max));
    /* KiTTY: proxy diagnostics of the links beyond this one reach the
     * connection above once, by this link's Event Log. Was: with "in the
     * terminal" on, this link also wrote each one to its seat. The seat
     * passes stderr up as well. Every line went up twice per link: a chain
     * of N links logged each line of its last link 2^N times (limit 20:
     * 21 s to the refusal). The outer session's own setting still prints
     * them in the terminal window, once. */
    conf_set_int(sp->conf, CONF_proxy_log_to_term, FORCE_OFF);
    /* KiTTY: the jump host's key check from the command line
     * (-proxyhostkey, -proxy-accept-new; kitty/kitty_jumphost.h), into
     * the first link only - after do_defaults() for the reason given
     * above. A manual list refuses every other key, accept-new never
     * takes a changed one. */
    kitty_jump_hostkeys_to_hop(clientconf, sp->conf, sp->chain_depth);

    sp->logctx = log_init(&sp->logpolicy, sp->conf);

    /* KiTTY: one line per link, so the Event Log carries the WHOLE chain in order.
     * That is where the chain belongs rather than in the error box: it scrolls, it
     * can be copied, and host names are often long. By the time the depth limit
     * refuses a link, every link before it has already named itself here. */
    logeventf(sp->logctx, "proxy chain link %d: %s port %d",
              sp->chain_depth, conf_get_str(sp->conf, CONF_host),
              conf_get_int(sp->conf, CONF_port));
    /* KiTTY: and WHICH READING of the proxy host produced that link. The two
     * cases can connect to the same machine by the same route and still differ
     * in everything else - a saved session brings its own username, key, port
     * and proxy with it - so "it worked" is not evidence of which one ran. */
    /* No "proxy:" prefix here - this log context already adds one, and writing
     * a second produced "proxy: proxy: using ...". */
    if (used_saved_session)
        logeventf(sp->logctx, "using SAVED SESSION \"%s\" for this proxy "
                  "connection (its own settings apply)", proxy_hostname);
    else
        logeventf(sp->logctx, "using HOSTNAME \"%s\" for this proxy "
                  "connection (no saved session involved)", proxy_hostname);

    char *error, *realhost;
    /* KiTTY: this hop's login goes on the record too (proxy "ssh") */
    kitty_wev_hop_add(&sp->seat);
    error = backend_init(backvt, &sp->seat, &sp->backend, sp->logctx, sp->conf,
                         conf_get_str(sp->conf, CONF_host),
                         conf_get_int(sp->conf, CONF_port),
                         &realhost, nodelay,
                         conf_get_bool(sp->conf, CONF_tcp_keepalives));
    if (error) {
        /* KiTTY: the prefix once. A link's error passed up through the
         * links before it carried it once per link: 100 links, 3700
         * characters in the error message box. */
        static const char pfx[] = "unable to open SSH proxy connection: ";
        if (!strncmp(error, pfx, sizeof(pfx) - 1))
            sp->errmsg = dupstr(error);
        else
            sp->errmsg = dupprintf("%s%s", pfx, error);
        sfree(realhost);
        return &sp->sock;
    }

    sfree(realhost);

    /*
     * If we've been given an Interactor by the caller, set ourselves
     * up to work with it.
     */
    if (clientitr) {
        sp->clientitr = clientitr;
        interactor_set_child(sp->clientitr, sp->backend->interactor);

        sp->clientlp = interactor_logpolicy(clientitr);

        /*
         * We can only borrow the client's Seat if our own backend
         * will tell us when to give it back. (SSH-based backends
         * _should_ do that, but we check the flag here anyway.)
         */
        if (backvt->flags & BACKEND_NOTIFIES_SESSION_START)
            sp->clientseat = interactor_borrow_seat(clientitr);
    }

    return &sp->sock;
}
