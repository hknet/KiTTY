/*
 * kitty_evclass.h - the class of a terminal Event Log line: NOTABLE lines
 * (something went differently than set, or a far-end request was refused
 * or limited) are the ones the Event Log notice shows. Every
 * other line is routine, upstream PuTTY's among them.
 */
#ifndef KITTY_EVCLASS_H
#define KITTY_EVCLASS_H

#include <stdbool.h>

/* line: the text as handed to logevent, without the Event Log's time stamp */
bool kitty_evclass_is_notable(const char *line);

/* a port forwarding not opened: a local or dynamic port, or a remote one
 * the server refused. Notable too. The notice of window.c counts these. */
bool kitty_evclass_is_portfwd_failure(const char *line);

/* the glob the table uses: '*' matches any run of characters (also none),
 * every other character itself. The text must match in full. */
bool kitty_evclass_match(const char *pattern, const char *text);

/* The Event Log badge's queue (windows/window.c): notable lines from any
 * thread, one posted message to the window at a time. The handler takes
 * the newest line and the count since the last take. Zero-initialised
 * static storage is an empty queue. */
typedef struct EvNoteQueue {
    volatile long lock;        /* spin lock: held for a few stores only */
    bool posted;               /* a message is on its way to the window */
    int lines;                 /* notable lines since the last take */
    char *latest;              /* the newest of them, malloc'd */
} EvNoteQueue;

/* a notable line in: true when the caller posts the message now */
bool evnote_put(EvNoteQueue *q, const char *line);
/* the message was not posted: the next line posts it */
void evnote_post_failed(EvNoteQueue *q);
/* the handler: the newest line (the caller free()s it), *lines the count
 * since the last take. NULL and 0: an earlier message took them. */
char *evnote_take(EvNoteQueue *q, int *lines);

#endif /* KITTY_EVCLASS_H */
