/*
 * kitty_authenticode.h - the ONE Authenticode trust + publisher-CN gate,
 * shared by the in-app updater (kitty_updater.c) and the kageant "New key"
 * launcher (windows/pageant.c). Both used to need this check; having a single
 * implementation is the point - a security gate must not exist in two copies
 * that can drift.
 */
#ifndef KITTY_AUTHENTICODE_H
#define KITTY_AUTHENTICODE_H

/*
 * Our signing identity - THE one place the publisher CN is written. Pinned on
 * the SUBJECT rather than on a thumbprint: Trusted Signing certificates rotate
 * every few days, so a pin on the certificate itself would expire with it.
 *
 * It lives in the header because the startup signature self-check
 * (kitty/kitty_renameguard.c) has to compare against the same name and must not
 * carry a second copy of it. That file is in the `utils` library and does NOT
 * link this one - it uses the macro and nothing else.
 */
#define KITTY_PUBLISHER_CN "KAPPER NETWORK-COMMUNICATIONS GmbH"

/* SECURITY GATE. 1 only if the file at `path` has a valid Authenticode trust
 * chain AND its signing certificate's subject CN is EXACTLY our publisher.
 * Fail-closed: every error path returns 0 (reject). */
int kitty_authenticode_verify(const char *path);

/* The same gate WITHOUT the online revocation check: chain, validity and
 * the publisher-CN pin only, from what the machine already holds, so it
 * never waits for a CRL server. For checks that only INFORM (the "which
 * agent answers us" notice); a gate that lets code RUN - the updater, the
 * sibling launcher - keeps kitty_authenticode_verify(). */
int kitty_authenticode_verify_offline(const char *path);

/* The PE fixed-file-version of `path` into *ms and *ls (dwFileVersionMS /
 * dwFileVersionLS). 1 on success, 0 on failure. */
int kitty_file_version(const char *path, unsigned long *ms, unsigned long *ls);

/* Verify `path` is a genuine, same-version sibling of THIS running binary -
 * our publisher CN and an exact file-version match - as when kageant is about
 * to launch kittygen. When THIS binary is itself unsigned (a dev/test build),
 * the signature leg is skipped: an unsigned build cannot honestly demand a
 * signed sibling. The exact-version match always applies. 1 = allow. */
int kitty_verify_sibling(const char *path);

/* The same check with its reason: KITTY_SIBLING_OK, KITTY_SIBLING_SIGNATURE
 * (this binary is signed and the sibling is not ours, or this binary's own
 * path is unreadable) or KITTY_SIBLING_VERSION (signature leg passed or
 * skipped, the file versions differ or one is unreadable). kageant refuses
 * a launch for SIGNATURE and warns for VERSION. */
#define KITTY_SIBLING_OK        0
#define KITTY_SIBLING_SIGNATURE 1
#define KITTY_SIBLING_VERSION   2
int kitty_verify_sibling_why(const char *path);

/* KiTTY: client-side "which agent answers us" check. agent-client.c calls
 * this hook (when installed) with the serving agent's process id, once per
 * process; kitty.exe installs an implementation that verifies the server
 * binary against our publisher and warns if it is not a genuine
 * KiTTY/kageant. klink/kscp/ksftp install a console one (kitty_agentcheck.h). */
enum { KITTY_AGENT_TRANSPORT_PIPE, KITTY_AGENT_TRANSPORT_WMCOPYDATA,
       /* the pipe on a Windows without GetNamedPipeServerProcessId (XP):
        * the process judged is the owner of the "Pageant" window */
       KITTY_AGENT_TRANSPORT_PIPE_WINDOWOWNER };
extern void (*agent_serving_check_hook)(unsigned long server_pid,
                                        int transport);
void kitty_install_agent_check(void);   /* kitty.exe: install the hook */
/* agent-client.c: a busy agent pipe ([KiTTY] agentpipewait). The wait hook
 * returns the seconds to wait for a pipe whose instances are all taken (5
 * without a hook). The busy hook reports that none came free in that time.
 * kitty.exe and the console tools install both. */
extern int (*agent_pipe_wait_hook)(void);
/* agent-client.c: window messages to a "Pageant" window when no agent pipe
 * exists ([KiTTY] agentwmcopydata): the allowed hook answers whether they
 * may be used (yes without a hook), the off hook reports once per process
 * that a window exists while they are off. Logins and in-session agent
 * forwarding (agentf.c) both reach the agent through agent_query. */
extern int (*agent_wmcopydata_allowed_hook)(void);
extern void (*agent_wmcopydata_off_hook)(void);
extern void (*agent_pipe_busy_hook)(unsigned seconds);
/* agent-client.c: judge who serves the agent before a helper program uses
 * it - a connection opened and closed, no request */
void agent_serving_probe(void);
/* agent-client.c: the process that serves the agent now, no hook and no
 * request (Application > Security > Trusted Agents): the pipe's server,
 * else the owner of the "Pageant" window. 0 when no agent runs.
 * *transport gets the KITTY_AGENT_TRANSPORT_*. */
unsigned long agent_serving_find(int *transport);

#endif /* KITTY_AUTHENTICODE_H */
