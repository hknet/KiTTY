/*
 * handle-io.c: Module to give Windows front ends the general
 * ability to deal with consoles, pipes, serial ports, or any other
 * type of data stream accessed through a Windows API HANDLE rather
 * than a WinSock SOCKET.
 *
 * We do this by spawning a subthread to continuously try to read
 * from the handle. Every time a read successfully returns some
 * data, the subthread sets an event object which is picked up by
 * the main thread, and the main thread then sets an event in
 * return to instruct the subthread to resume reading.
 *
 * Output works precisely the other way round, in a second
 * subthread. The output subthread should not be attempting to
 * write all the time, because it hasn't always got data _to_
 * write; so the output thread waits for an event object notifying
 * it to _attempt_ a write, and then it sets an event in return
 * when one completes.
 *
 * (It's terribly annoying having to spawn a subthread for each
 * direction of each handle. Technically it isn't necessary for
 * serial ports, since we could use overlapped I/O within the main
 * thread and wait directly on the event objects in the OVERLAPPED
 * structures. However, we can't use this trick for some types of
 * file handle at all - for some reason Windows restricts use of
 * OVERLAPPED to files which were opened with the overlapped flag -
 * and so we must use threads for those. This being the case, it's
 * simplest just to use threads for everything rather than trying
 * to keep track of multiple completely separate mechanisms.)
 */

#include <assert.h>

#include "putty.h"
#include "tree234.h"
#include "kitty_buildlabel.h"   /* the test build's label, if this is one */

/* ----------------------------------------------------------------------
 * Generic definitions.
 */

typedef struct handle_list_node handle_list_node;
struct handle_list_node {
    handle_list_node *next, *prev;
};
static void add_to_ready_list(handle_list_node *node);

/*
 * KiTTY: completion port mode (HANDLE_FLAG_IOCP, overlapped handles only).
 * The main thread issues each ReadFile / WriteFile itself. One process-wide
 * thread waits on the completion port, stores the result and puts the
 * handle on the ready list. No subthread per handle. The OVERLAPPED of an
 * operation in flight is in the tree iocp_live: a packet for any other
 * OVERLAPPED is dropped.
 */
struct handle;
struct handle_output;
struct handle_iocp_op {
    OVERLAPPED ovl;                    /* first: the packet's pointer is the op */
    struct handle *h;
};

/*
 * Maximum amount of backlog we will allow to build up on an input
 * handle before we stop reading from it.
 */
#define MAX_BACKLOG 32768

struct handle_generic {
    /*
     * Initial fields common to both handle_input and handle_output
     * structures.
     *
     * The three HANDLEs are set up at initialisation time and are
     * thereafter read-only to both main thread and subthread.
     * `moribund' is only used by the main thread; `done' is
     * written by the main thread before signalling to the
     * subthread. `defunct' and `busy' are used only by the main
     * thread.
     */
    HANDLE h;                          /* the handle itself */
    handle_list_node ready_node;       /* for linking on to the ready list */
    HANDLE ev_from_main;               /* event used to signal back to us */
    bool moribund;                     /* are we going to kill this soon? */
    bool done;                         /* request subthread to terminate */
    bool defunct;                      /* has the subthread already gone? */
    bool busy;                         /* operation currently in progress? */
    void *privdata;                    /* for client to remember who they are */
    bool iocp;                         /* KiTTY: completion port, no subthread */
    bool exited;                       /* KiTTY: subthread set before its last report */
    HANDLE close_os;                   /* KiTTY: closed by handle_destroy (handle_free_close) */
};

typedef enum { HT_INPUT, HT_OUTPUT } HandleType;

/* ----------------------------------------------------------------------
 * Input threads.
 */

/*
 * Data required by an input thread.
 */
struct handle_input {
    /*
     * Copy of the handle_generic structure.
     */
    HANDLE h;                          /* the handle itself */
    handle_list_node ready_node;       /* for linking on to the ready list */
    HANDLE ev_from_main;               /* event used to signal back to us */
    bool moribund;                     /* are we going to kill this soon? */
    bool done;                         /* request subthread to terminate */
    bool defunct;                      /* has the subthread already gone? */
    bool busy;                         /* operation currently in progress? */
    void *privdata;                    /* for client to remember who they are */
    bool iocp;                         /* KiTTY: completion port, no subthread */
    bool exited;                       /* KiTTY: subthread set before its last report */
    HANDLE close_os;                   /* KiTTY: closed by handle_destroy (handle_free_close) */

    /*
     * Data set at initialisation and then read-only.
     */
    int flags;
    struct handle_iocp_op op;          /* KiTTY: the operation in iocp mode */

    /*
     * Data set by the input thread before marking the handle ready,
     * and read by the main thread after receiving that signal.
     */
    char buffer[4096];                 /* the data read from the handle */
    DWORD len;                         /* how much data that was */
    int readerr;                       /* lets us know about read errors */

    /*
     * Callback function called by this module when data arrives on
     * an input handle.
     */
    handle_inputfn_t gotdata;
};

/*
 * The actual thread procedure for an input thread.
 */
static DWORD WINAPI handle_input_threadfunc(void *param)
{
    struct handle_input *ctx = (struct handle_input *) param;
    OVERLAPPED ovl, *povl;
    HANDLE oev;
    bool readret, finished;
    int readlen;

    if (ctx->flags & HANDLE_FLAG_OVERLAPPED) {
        povl = &ovl;
        oev = CreateEvent(NULL, true, false, NULL);
    } else {
        povl = NULL;
    }

    if (ctx->flags & HANDLE_FLAG_UNITBUFFER)
        readlen = 1;
    else
        readlen = sizeof(ctx->buffer);

    while (1) {
        if (povl) {
            memset(povl, 0, sizeof(OVERLAPPED));
            povl->hEvent = oev;
        }
        readret = ReadFile(ctx->h, ctx->buffer,readlen, &ctx->len, povl);
        if (!readret)
            ctx->readerr = GetLastError();
        else
            ctx->readerr = 0;
        if (povl && !readret && ctx->readerr == ERROR_IO_PENDING) {
            WaitForSingleObject(povl->hEvent, INFINITE);
            readret = GetOverlappedResult(ctx->h, povl, &ctx->len, false);
            if (!readret)
                ctx->readerr = GetLastError();
            else
                ctx->readerr = 0;
        }

        if (!readret) {
            /*
             * Windows apparently sends ERROR_BROKEN_PIPE when a
             * pipe we're reading from is closed normally from the
             * writing end. This is ludicrous; if that situation
             * isn't a natural EOF, _nothing_ is. So if we get that
             * particular error, we pretend it's EOF.
             */
            if (ctx->readerr == ERROR_BROKEN_PIPE)
                ctx->readerr = 0;
            ctx->len = 0;
        }

        if (readret && ctx->len == 0 &&
            (ctx->flags & HANDLE_FLAG_IGNOREEOF))
            continue;

        /*
         * If we just set ctx->len to 0, that means the read operation
         * has returned end-of-file. Telling that to the main thread
         * will cause it to set its 'defunct' flag and dispose of the
         * handle structure at the next opportunity, in which case we
         * mustn't touch ctx at all after the SetEvent. (Hence we do
         * even _this_ check before the SetEvent.)
         */
        finished = (ctx->len == 0);

        /* KiTTY: the thread ends after this report: a pipe freed while
         * this read was waiting is destroyed at the report itself
         * (handle_ready), no second report comes. */
        if (finished)
            ctx->exited = true;
        add_to_ready_list(&ctx->ready_node);

        if (finished)
            break;

        WaitForSingleObject(ctx->ev_from_main, INFINITE);
        if (ctx->done) {
            /*
             * The main thread has asked us to shut down. Send back an
             * event indicating that we've done so. Hereafter we must
             * not touch ctx at all, because the main thread might
             * have freed it.
             */
            add_to_ready_list(&ctx->ready_node);
            break;
        }
    }

    if (povl)
        CloseHandle(oev);

    return 0;
}

/*
 * This is called after a successful read, or from the
 * `unthrottle' function. It decides whether or not to begin a new
 * read operation.
 */
static void iocp_read(struct handle_input *ctx);    /* KiTTY, below */
static void iocp_write(struct handle_output *ctx);

static void handle_throttle(struct handle_input *ctx, int backlog)
{
    if (ctx->defunct)
        return;

    /*
     * If there's a read operation already in progress, do nothing:
     * when that completes, we'll come back here and be in a
     * position to make a better decision.
     */
    if (ctx->busy)
        return;

    /*
     * Otherwise, we must decide whether to start a new read based
     * on the size of the backlog.
     */
    if (backlog < MAX_BACKLOG) {
        if (ctx->iocp) {
            iocp_read(ctx);
            return;
        }
        SetEvent(ctx->ev_from_main);
        ctx->busy = true;
    }
}

/* ----------------------------------------------------------------------
 * Output threads.
 */

/*
 * Data required by an output thread.
 */
struct handle_output {
    /*
     * Copy of the handle_generic structure.
     */
    HANDLE h;                          /* the handle itself */
    handle_list_node ready_node;       /* for linking on to the ready list */
    HANDLE ev_from_main;               /* event used to signal back to us */
    bool moribund;                     /* are we going to kill this soon? */
    bool done;                         /* request subthread to terminate */
    bool defunct;                      /* has the subthread already gone? */
    bool busy;                         /* operation currently in progress? */
    void *privdata;                    /* for client to remember who they are */
    bool iocp;                         /* KiTTY: completion port, no subthread */
    bool exited;                       /* KiTTY: subthread set before its last report */
    HANDLE close_os;                   /* KiTTY: closed by handle_destroy (handle_free_close) */

    /*
     * Data set at initialisation and then read-only.
     */
    int flags;
    struct handle_iocp_op op;          /* KiTTY: the operation in iocp mode */

    /*
     * Data set by the main thread before signalling ev_from_main,
     * and read by the input thread after receiving that signal.
     */
    const char *buffer;                /* the data to write */
    DWORD len;                         /* how much data there is */

    /*
     * Data set by the input thread before marking this handle as
     * ready, and read by the main thread after receiving that signal.
     */
    DWORD lenwritten;                  /* how much data we actually wrote */
    int writeerr;                      /* return value from WriteFile */
    int starterr;                      /* KiTTY: subthread not started (its error) */

    /*
     * Data only ever read or written by the main thread.
     */
    bufchain queued_data;              /* data still waiting to be written */
    enum { EOF_NO, EOF_PENDING, EOF_SENT } outgoingeof;

    /*
     * Callback function called when the backlog in the bufchain
     * drops.
     */
    handle_outputfn_t sentdata;
    struct handle *sentdata_param;
};

static DWORD WINAPI handle_output_threadfunc(void *param)
{
    struct handle_output *ctx = (struct handle_output *) param;
    OVERLAPPED ovl, *povl;
    HANDLE oev;
    bool writeret;

    if (ctx->flags & HANDLE_FLAG_OVERLAPPED) {
        povl = &ovl;
        oev = CreateEvent(NULL, true, false, NULL);
    } else {
        povl = NULL;
    }

    while (1) {
        WaitForSingleObject(ctx->ev_from_main, INFINITE);
        if (ctx->done) {
            /*
             * The main thread has asked us to shut down. Send back an
             * event indicating that we've done so. Hereafter we must
             * not touch ctx at all, because the main thread might
             * have freed it.
             */
            add_to_ready_list(&ctx->ready_node);
            break;
        }
        if (povl) {
            memset(povl, 0, sizeof(OVERLAPPED));
            povl->hEvent = oev;
        }

        writeret = WriteFile(ctx->h, ctx->buffer, ctx->len,
                             &ctx->lenwritten, povl);
        if (!writeret)
            ctx->writeerr = GetLastError();
        else
            ctx->writeerr = 0;
        if (povl && !writeret && GetLastError() == ERROR_IO_PENDING) {
            writeret = GetOverlappedResult(ctx->h, povl,
                                           &ctx->lenwritten, true);
            if (!writeret)
                ctx->writeerr = GetLastError();
            else
                ctx->writeerr = 0;
        }

        if (!writeret)
            ctx->exited = true;        /* KiTTY: see handle_input_threadfunc */
        add_to_ready_list(&ctx->ready_node);
        if (!writeret) {
            /*
             * The write operation has suffered an error. Telling that
             * to the main thread will cause it to set its 'defunct'
             * flag and dispose of the handle structure at the next
             * opportunity, so we must not touch ctx at all after
             * this.
             */
            break;
        }
    }

    if (povl)
        CloseHandle(oev);

    return 0;
}

static void handle_try_output(struct handle_output *ctx)
{
    if (ctx->starterr)                 /* KiTTY: no subthread, error reported */
        return;
    if (!ctx->busy && bufchain_size(&ctx->queued_data)) {
        ptrlen data = bufchain_prefix(&ctx->queued_data);
        ctx->buffer = data.ptr;
        ctx->len = min(data.len, ~(DWORD)0);
        if (ctx->iocp) {
            iocp_write(ctx);
            return;
        }
        SetEvent(ctx->ev_from_main);
        ctx->busy = true;
    } else if (!ctx->busy && bufchain_size(&ctx->queued_data) == 0 &&
               ctx->outgoingeof == EOF_PENDING) {
        ctx->sentdata(ctx->sentdata_param, 0, 0, true);
        ctx->h = INVALID_HANDLE_VALUE;
        ctx->outgoingeof = EOF_SENT;
    }
}

/* ----------------------------------------------------------------------
 * Unified code handling both input and output threads.
 */

struct handle {
    HandleType type;
    union {
        struct handle_generic g;
        struct handle_input i;
        struct handle_output o;
    } u;
};

/*
 * Linked list storing the current list of handles ready to have
 * something done to them by the main thread.
 */
static handle_list_node ready_head[1];
static CRITICAL_SECTION ready_critsec[1];

/*
 * Event object used by all subthreads to signal that they've just put
 * something on the ready list, i.e. that the ready list is non-empty.
 */
static HANDLE ready_event = INVALID_HANDLE_VALUE;

static void add_to_ready_list(handle_list_node *node)
{
    /*
     * Called from subthreads, when their handle has done something
     * that they need the main thread to respond to. We append the
     * given list node to the end of the ready list, and set
     * ready_event to signal to the main thread that the ready list is
     * now non-empty.
     */
    EnterCriticalSection(ready_critsec);
    node->next = ready_head;
    node->prev = ready_head->prev;
    node->next->prev = node->prev->next = node;
    SetEvent(ready_event);
    LeaveCriticalSection(ready_critsec);
}

static void remove_from_ready_list(handle_list_node *node)
{
    /*
     * Called from the main thread, just before destroying a 'struct
     * handle' completely: as a precaution, we make absolutely sure
     * it's not linked on the ready list, just in case somehow it
     * still was.
     */
    EnterCriticalSection(ready_critsec);
    node->next->prev = node->prev;
    node->prev->next = node->next;
    node->next = node->prev = node;
    LeaveCriticalSection(ready_critsec);
}

static void handle_ready(struct handle *h); /* process one handle (below) */

static void handle_ready_callback(void *vctx)
{
    /*
     * Called when the main thread detects ready_event, indicating
     * that at least one handle is on the ready list. We empty the
     * whole list and process the handles one by one.
     *
     * It's possible that other handles may be destroyed, and hence
     * taken _off_ the ready list, during this processing. That
     * shouldn't cause a deadlock, because according to the API docs,
     * it's safe to call EnterCriticalSection twice in the same thread
     * - the second call will return immediately because that thread
     * already owns the critsec. (And then it takes two calls to
     * LeaveCriticalSection to release it again, which is just what we
     * want here.)
     */
    EnterCriticalSection(ready_critsec);
    while (ready_head->next != ready_head) {
        handle_list_node *node = ready_head->next;
        node->prev->next = node->next;
        node->next->prev = node->prev;
        node->next = node->prev = node;
        handle_ready(container_of(node, struct handle, u.g.ready_node));
    }
    LeaveCriticalSection(ready_critsec);
}

static inline void ensure_ready_event_setup(void)
{
    if (ready_event == INVALID_HANDLE_VALUE) {
        ready_head->prev = ready_head->next = ready_head;
        InitializeCriticalSection(ready_critsec);
        ready_event = CreateEvent(NULL, false, false, NULL);
        add_handle_wait(ready_event, handle_ready_callback, NULL);
    }
}

/* ----------------------------------------------------------------------
 * KiTTY: completion port mode.
 */
static HANDLE iocp_port = NULL;
static tree234 *iocp_live;             /* operations in flight, ready_critsec */

static int iocp_cmp(void *av, void *bv)
{
    uintptr_t a = (uintptr_t)av, b = (uintptr_t)bv;
    return a < b ? -1 : a > b ? 1 : 0;
}

static DWORD WINAPI iocp_threadfunc(void *param)
{
    (void)param;
    while (1) {
        DWORD len = 0, err;
        ULONG_PTR key = 0;
        OVERLAPPED *ovl = NULL;
        struct handle_iocp_op *op;
        BOOL ok = GetQueuedCompletionStatus(iocp_port, &len, &key, &ovl,
                                            INFINITE);
        err = ok ? 0 : GetLastError();
        if (!ovl) {
            if (!ok)
                break;                 /* the port itself failed */
            continue;
        }
        EnterCriticalSection(ready_critsec);
        op = find234(iocp_live, ovl, NULL);
        if (op) {
            struct handle *h = op->h;
            del234(iocp_live, op);
            if (h->type == HT_INPUT) {
                /* ERROR_BROKEN_PIPE: the writing end closed, an EOF */
                h->u.i.len = ok ? len : 0;
                h->u.i.readerr = (ok || err == ERROR_BROKEN_PIPE) ? 0 :
                    (int)err;
            } else {
                h->u.o.lenwritten = ok ? len : 0;
                h->u.o.writeerr = ok ? 0 : (int)err;
            }
            add_to_ready_list(&h->u.g.ready_node);
        }
        LeaveCriticalSection(ready_critsec);
    }
    return 0;
}

/* The port and its thread on first use. The read and the write side of a
 * pipe share one HANDLE: its second association fails with
 * ERROR_INVALID_PARAMETER, the HANDLE is on the port already. Any other
 * failure: thread mode. */
static bool iocp_attach(HANDLE hnd)
{
    if (!iocp_port) {
        DWORD tid;
        HANDLE t;
        HANDLE port = CreateIoCompletionPort(INVALID_HANDLE_VALUE, NULL, 0, 1);
        if (!port)
            return false;
        iocp_port = port;
        iocp_live = newtree234(iocp_cmp);
        t = CreateThread(NULL, 0, iocp_threadfunc, NULL, 0, &tid);
        if (!t) {
            freetree234(iocp_live);
            iocp_live = NULL;
            CloseHandle(port);
            iocp_port = NULL;
            return false;
        }
        CloseHandle(t);
    }
    if (CreateIoCompletionPort(hnd, iocp_port, 0, 0))
        return true;
    return GetLastError() == ERROR_INVALID_PARAMETER;
}

/* busy from here until handle_ready has the result. ReadFile / WriteFile
 * TRUE or ERROR_IO_PENDING: a packet follows. Any other error: no packet,
 * the handle goes on the ready list here. */
static void iocp_read(struct handle_input *ctx)
{
    DWORD err;
    memset(&ctx->op.ovl, 0, sizeof(ctx->op.ovl));
    ctx->busy = true;
    EnterCriticalSection(ready_critsec);
    add234(iocp_live, &ctx->op);
    LeaveCriticalSection(ready_critsec);
    if (ReadFile(ctx->h, ctx->buffer, sizeof(ctx->buffer), NULL,
                 &ctx->op.ovl))
        return;
    err = GetLastError();
    if (err == ERROR_IO_PENDING)
        return;
    EnterCriticalSection(ready_critsec);
    del234(iocp_live, &ctx->op);
    ctx->len = 0;
    ctx->readerr = err == ERROR_BROKEN_PIPE ? 0 : (int)err;
    add_to_ready_list(&ctx->ready_node);
    LeaveCriticalSection(ready_critsec);
}

static void iocp_write(struct handle_output *ctx)
{
    DWORD err;
    memset(&ctx->op.ovl, 0, sizeof(ctx->op.ovl));
    ctx->busy = true;
    EnterCriticalSection(ready_critsec);
    add234(iocp_live, &ctx->op);
    LeaveCriticalSection(ready_critsec);
    if (WriteFile(ctx->h, ctx->buffer, ctx->len, NULL, &ctx->op.ovl))
        return;
    err = GetLastError();
    if (err == ERROR_IO_PENDING)
        return;
    EnterCriticalSection(ready_critsec);
    del234(iocp_live, &ctx->op);
    ctx->lenwritten = 0;
    ctx->writeerr = (int)err;
    add_to_ready_list(&ctx->ready_node);
    LeaveCriticalSection(ready_critsec);
}

/*
 * KiTTY: the subthread of one handle. NULL: not started, GetLastError()
 * holds the reason (no memory left, the process thread limit).
 */
static HANDLE handle_thread_start(LPTHREAD_START_ROUTINE fn, void *param)
{
    DWORD tid;                         /* required for Win9x */
#ifdef KITTY_TEST_BUILD_LABEL
    /* test switch: every start refused, as with no memory left */
    if (getenv("KITTY_TEST_HANDLE_THREAD_FAIL")) {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return NULL;
    }
#endif
    return CreateThread(NULL, 0, fn, param, 0, &tid);
}

struct handle *handle_input_new(HANDLE handle, handle_inputfn_t gotdata,
                                void *privdata, int flags)
{
    struct handle *h = snew(struct handle);

    h->type = HT_INPUT;
    h->u.i.h = handle;
    h->u.i.ev_from_main = NULL;
    h->u.i.gotdata = gotdata;
    h->u.i.defunct = false;
    h->u.i.moribund = false;
    h->u.i.exited = false;
    h->u.i.close_os = NULL;
    h->u.i.done = false;
    h->u.i.privdata = privdata;
    h->u.i.flags = flags;
    h->u.i.op.h = h;
    /* KiTTY: unlinked. handle_destroy unlinks it: a handle never on the
     * ready list (iocp mode, a write side that never wrote) has to be. */
    h->u.i.ready_node.next = h->u.i.ready_node.prev = &h->u.i.ready_node;

    ensure_ready_event_setup();
    /* KiTTY: completion port mode - the first read issued here */
    h->u.i.iocp = (flags & HANDLE_FLAG_IOCP) && iocp_attach(handle);
    if (h->u.i.iocp) {
        iocp_read(&h->u.i);
        return h;
    }
    h->u.i.ev_from_main = CreateEvent(NULL, false, false, NULL);
    HANDLE hThread = handle_thread_start(handle_input_threadfunc, &h->u.i);
    if (hThread) {
        CloseHandle(hThread);          /* we don't need the thread handle */
    } else {
        /* KiTTY: no subthread. Reported as a read error through the ready
         * list: the caller's gotdata closes the connection. exited: the
         * report is the last, handle_free destroys the handle after it.
         * Was: busy for good, no data, no error, the handle never freed. */
        DWORD err = GetLastError();
        h->u.i.len = 0;
        h->u.i.readerr = err ? (int)err : ERROR_NOT_ENOUGH_MEMORY;
        h->u.i.exited = true;
        add_to_ready_list(&h->u.i.ready_node);
    }
    h->u.i.busy = true;

    return h;
}

struct handle *handle_output_new(HANDLE handle, handle_outputfn_t sentdata,
                                 void *privdata, int flags)
{
    struct handle *h = snew(struct handle);

    h->type = HT_OUTPUT;
    h->u.o.h = handle;
    h->u.o.ev_from_main = NULL;
    h->u.o.busy = false;
    h->u.o.defunct = false;
    h->u.o.moribund = false;
    h->u.o.exited = false;
    h->u.o.close_os = NULL;
    h->u.o.done = false;
    h->u.o.privdata = privdata;
    bufchain_init(&h->u.o.queued_data);
    h->u.o.outgoingeof = EOF_NO;
    h->u.o.sentdata = sentdata;
    h->u.o.sentdata_param = h;
    h->u.o.starterr = 0;
    h->u.o.flags = flags;
    h->u.o.op.h = h;
    h->u.o.ready_node.next = h->u.o.ready_node.prev = &h->u.o.ready_node;

    ensure_ready_event_setup();
    /* KiTTY: completion port mode - writes issued by handle_try_output */
    h->u.o.iocp = (flags & HANDLE_FLAG_IOCP) && iocp_attach(handle);
    if (h->u.o.iocp)
        return h;
    h->u.o.ev_from_main = CreateEvent(NULL, false, false, NULL);
    HANDLE hThread = handle_thread_start(handle_output_threadfunc, &h->u.o);
    if (hThread) {
        CloseHandle(hThread);          /* we don't need the thread handle */
    } else {
        /* KiTTY: no subthread. Reported at once as a write error through
         * the ready list: the caller's sentdata closes the connection.
         * Data written later stays queued (handle_try_output). exited: the
         * report is the last, handle_free destroys the handle after it.
         * Was: every write queued for good, no error, never freed. */
        DWORD err = GetLastError();
        h->u.o.starterr = err ? (int)err : ERROR_NOT_ENOUGH_MEMORY;
        h->u.o.lenwritten = 0;
        h->u.o.writeerr = h->u.o.starterr;
        h->u.o.exited = true;
        h->u.o.busy = true;
        add_to_ready_list(&h->u.o.ready_node);
    }

    return h;
}

size_t handle_write(struct handle *h, const void *data, size_t len)
{
    assert(h->type == HT_OUTPUT);
    assert(h->u.o.outgoingeof == EOF_NO);
    bufchain_add(&h->u.o.queued_data, data, len);
    handle_try_output(&h->u.o);
    return bufchain_size(&h->u.o.queued_data);
}

void handle_write_eof(struct handle *h)
{
    /*
     * This function is called when we want to proactively send an
     * end-of-file notification on the handle. We can only do this by
     * actually closing the handle - so never call this on a
     * bidirectional handle if we're still interested in its incoming
     * direction!
     */
    assert(h->type == HT_OUTPUT);
    if (h->u.o.outgoingeof == EOF_NO) {
        h->u.o.outgoingeof = EOF_PENDING;
        handle_try_output(&h->u.o);
    }
}

static void handle_destroy(struct handle *h)
{
    if (h->type == HT_OUTPUT)
        bufchain_clear(&h->u.o.queued_data);
    if (h->u.g.ev_from_main)           /* KiTTY: none in iocp mode */
        CloseHandle(h->u.g.ev_from_main);
    remove_from_ready_list(&h->u.g.ready_node);
    if (h->u.g.close_os)               /* KiTTY: its subthread has ended */
        CloseHandle(h->u.g.close_os);
    sfree(h);
}

void handle_free(struct handle *h)
{
    assert(h && !h->u.g.moribund);
    if (h->u.g.busy) {
        /*
         * If the handle is currently busy, we cannot immediately free
         * it, because its subthread is in the middle of something.
         * (Exception: foreign handles don't have a subthread.)
         *
         * Instead we must wait until it's finished its current
         * operation, because otherwise the subthread will write to
         * invalid memory after we free its context from under it. So
         * we set the moribund flag, which will be noticed next time
         * an operation completes.
         */
        h->u.g.moribund = true;
    } else if (h->u.g.defunct || h->u.g.iocp) {
        /*
         * There isn't even a subthread; we can go straight to
         * handle_destroy. (KiTTY: iocp mode has none. Not busy:
         * nothing in flight. Busy: the operation ends at the caller's
         * CloseHandle, its packet destroys the handle in handle_ready.)
         */
        handle_destroy(h);
    } else {
        /*
         * The subthread is alive but not busy, so we now signal it
         * to die. Set the moribund flag to indicate that it will
         * want destroying after that.
         */
        h->u.g.moribund = true;
        h->u.g.done = true;
        h->u.g.busy = true;
        SetEvent(h->u.g.ev_from_main);
    }
}

/*
 * KiTTY: handle_free, then the underlying HANDLE closed. A subthread
 * waiting in a synchronous ReadFile or WriteFile on it would make
 * CloseHandle block until that call ends (a helper program that writes
 * nothing: until it exits). Such a HANDLE is closed by handle_destroy,
 * after the subthread has ended. No subthread (completion port mode, or
 * already gone): closed here at once - in completion port mode that
 * close is what ends the operation in flight.
 */
void handle_free_close(struct handle *h, HANDLE os)
{
    bool now = (os == NULL || os == INVALID_HANDLE_VALUE || h->u.g.iocp ||
                (!h->u.g.busy && h->u.g.defunct));
    if (!now)
        h->u.g.close_os = os;
    handle_free(h);                    /* h may be gone from here on */
    if (now && os != NULL && os != INVALID_HANDLE_VALUE)
        CloseHandle(os);
}

static void handle_ready(struct handle *h)
{
    if (h->u.g.moribund) {
        /*
         * A moribund handle is one which we have either already
         * signalled to die, or are waiting until its current I/O op
         * completes to do so. Either way, it's treated as already
         * dead from the external user's point of view, so we ignore
         * the actual I/O result. We just signal the thread to die if
         * we haven't yet done so, or destroy the handle if not.
         */
        /* KiTTY: exited - the subthread ended with this report (end of
         * file, read or write error). Signalling it would wait for a
         * second report that never comes: handle and event leaked. */
        if (h->u.g.done || h->u.g.iocp || h->u.g.exited) {
            handle_destroy(h);
        } else {
            h->u.g.done = true;
            h->u.g.busy = true;
            SetEvent(h->u.g.ev_from_main);
        }
        return;
    }

    switch (h->type) {
        int backlog;

      case HT_INPUT:
        h->u.i.busy = false;

        /*
         * A signal on an input handle means data has arrived.
         */
        if (h->u.i.len == 0) {
            /*
             * EOF, or (nearly equivalently) read error.
             */
            h->u.i.defunct = true;
            h->u.i.gotdata(h, NULL, 0, h->u.i.readerr);
        } else {
            backlog = h->u.i.gotdata(h, h->u.i.buffer, h->u.i.len, 0);
            handle_throttle(&h->u.i, backlog);
        }
        break;

      case HT_OUTPUT:
        h->u.o.busy = false;

        /*
         * A signal on an output handle means we have completed a
         * write. Call the callback to indicate that the output
         * buffer size has decreased, or to indicate an error.
         */
        if (h->u.o.writeerr) {
            /*
             * Write error. Send a negative value to the callback,
             * and mark the thread as defunct (because the output
             * thread is terminating by now).
             */
            h->u.o.defunct = true;
            h->u.o.sentdata(h, 0, h->u.o.writeerr, false);
        } else {
            bufchain_consume(&h->u.o.queued_data, h->u.o.lenwritten);
            noise_ultralight(NOISE_SOURCE_IOLEN, h->u.o.lenwritten);
            h->u.o.sentdata(h, bufchain_size(&h->u.o.queued_data), 0, false);
            handle_try_output(&h->u.o);
        }
        break;
    }
}

void handle_unthrottle(struct handle *h, size_t backlog)
{
    assert(h->type == HT_INPUT);
    handle_throttle(&h->u.i, backlog);
}

size_t handle_backlog(struct handle *h)
{
    assert(h->type == HT_OUTPUT);
    return bufchain_size(&h->u.o.queued_data);
}

void *handle_get_privdata(struct handle *h)
{
    return h->u.g.privdata;
}

static void handle_sink_write(BinarySink *bs, const void *data, size_t len)
{
    handle_sink *sink = BinarySink_DOWNCAST(bs, handle_sink);
    handle_write(sink->h, data, len);
}

void handle_sink_init(handle_sink *sink, struct handle *h)
{
    sink->h = h;
    BinarySink_INIT(sink, handle_sink_write);
}
