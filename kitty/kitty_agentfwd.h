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

/* The Key List's view of the targets: every target's key list, judged and
 * waited for as a client's key list is, with the target each key came from
 * (a key two targets list: the first). A target served under "any program"
 * writes no record 164 served here: kageant itself is the requester. */
enum {
    KFWD_VIEW_NONE,         /* no such pipe or window now */
    KFWD_VIEW_OK,           /* answered: its keys are in the view */
    KFWD_VIEW_NOANSWER,     /* no answer in time, or no valid one */
    KFWD_VIEW_REFUSED,      /* not trusted, not readable, or kageant */
};
struct kageant_fwd_vkey {
    strbuf *blob;
    char *comment;
    int target;             /* its index in the view's targets */
};
struct kageant_fwd_view {
    int ntargets;
    char *target[KAGEANT_FWD_MAX_TARGETS];
    char *program[KAGEANT_FWD_MAX_TARGETS];   /* path, NULL not read */
    int state[KAGEANT_FWD_MAX_TARGETS];       /* KFWD_VIEW_* */
    struct kageant_fwd_vkey *keys;
    int nkeys;
    size_t keysize;
};
/* 1: started, done(view, ctx) follows on the main thread, the view is the
 * callee's (kageant_fwd_view_free). 0: not started - no target, Windows XP,
 * or the agent locked (a locked agent forwards nothing). */
int kageant_fwd_view_start(void (*done)(struct kageant_fwd_view *v,
                                        void *ctx), void *ctx);
void kageant_fwd_view_free(struct kageant_fwd_view *v);

/* The Key List's Remove of a forwarded key: REMOVE_IDENTITY to the first
 * target listing it, judged as a client's removal is. 1: started,
 * done(ok, ctx) follows on the main thread, ok when the target answered
 * SSH_AGENT_SUCCESS. 0: not started (no target, Windows XP, the agent
 * locked). */
int kageant_fwd_remove_start(ptrlen blob, const char *keyfp,
                             void (*done)(int ok, void *ctx), void *ctx);

/* A refused target (not trusted), once per target and program per run:
 * set by the front end to show the notice. */
extern void (*kageant_fwd_refused_hook)(const char *target,
                                        const char *program);

#endif /* KITTY_AGENTFWD_H */
