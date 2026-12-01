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

#endif /* KITTY_AGENTFWD_H */
