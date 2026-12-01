/*
 * kitty_agentfwd.h - kageant forwards to other agents (kitty_agentfwd.c):
 * the front end of the agent core's forwarding jobs (pageant.h).
 */
#ifndef KITTY_AGENTFWD_H
#define KITTY_AGENTFWD_H

/* the targets kageant uses at most, in list order */
#define KAGEANT_FWD_MAX_TARGETS 16

/* Sets the core's hooks and the event that brings finished jobs back to
 * the message loop. Called once at the start, on the main thread, before
 * the loop runs. Windows XP: nothing is set, forwarding stays off. */
void kageant_fwd_init(void);

/* Whether this Windows can judge a target (GetNamedPipeServerProcessId):
 * not on Windows XP, where the Forwarding page is greyed. */
int kageant_fwd_supported(void);

/* The program holding a target now, for the Forwarding page: the pipe
 * opened at identification level and closed without a request, or the
 * owner of the "Pageant" window. It reads the program's signature, which
 * takes a while: call it off the dialog's thread. *program and *signer
 * (sfree both) are set for KFWD_PROBE_HELD. */
enum {
    KFWD_PROBE_NONE,        /* no such pipe or window now */
    KFWD_PROBE_HELD,        /* *program holds it, *trusted set */
    KFWD_PROBE_SELF,        /* kageant itself: never forwarded to */
    KFWD_PROBE_UNKNOWN,     /* held, the program could not be read */
};
int kageant_fwd_probe(const char *target, char **program, char **signer,
                      int *trusted);

/* A refused target (not trusted), once per target and program per run:
 * set by the front end to show the notice. */
extern void (*kageant_fwd_refused_hook)(const char *target,
                                        const char *program);

#endif /* KITTY_AGENTFWD_H */
