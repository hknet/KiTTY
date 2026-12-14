/*
 * Windows support module which deals with being a named-pipe server.
 */

#include <stdio.h>
#include <assert.h>

#include "tree234.h"
#include "putty.h"
#include "network.h"
#include "proxy/proxy.h"
#include "ssh.h"

#include "security-api.h"

typedef struct NamedPipeServerSocket {
    /* Parameters for (repeated) creation of named pipe objects */
    PSECURITY_DESCRIPTOR psd;
    PACL acl;
    char *pipename;

    /* The current named pipe object + attempt to connect to it */
    HANDLE pipehandle;
    OVERLAPPED connect_ovl;
    HandleWait *callback_handle;    /* handle-wait.c's reference */

    /* PuTTY Socket machinery */
    Plug *plug;
    char *error;

    /* KiTTY: the listener thread (new_named_pipe_listener_threaded), NULL
     * for a listener on the main thread */
    struct nps_thread *t;

    Socket sock;
} NamedPipeServerSocket;

/*
 * KiTTY: kageant's listener. On the main thread each connection waits for
 * CreateNamedPipe of the next free instance (0.2 to 4 ms per call with a
 * thousand instances open), so a burst of clients queues for seconds. The
 * listener thread keeps NPS_FREE_INSTANCES free instances listening and
 * hands each connected handle to the main thread (conns, then the ready
 * event): the main thread only takes the connections.
 */
#define NPS_FREE_INSTANCES 4
struct nps_thread {
    HANDLE thread;
    HANDLE stop;                  /* set by the close: the thread ends */
    HANDLE ready;                 /* auto-reset: conns or ended changed */
    CRITICAL_SECTION lock;        /* conns, nconns, size, ended, error */
    HANDLE *conns;                /* connected, not yet taken */
    size_t nconns, size;
    bool ended;                   /* the thread ended on error */
    DWORD error;
    bool reported;                /* main thread: the error logged */
    HANDLE first;                 /* the constructor's instance */
    /* the thread's own */
    HANDLE inst[NPS_FREE_INSTANCES];
    OVERLAPPED ov[NPS_FREE_INSTANCES];
    bool pending[NPS_FREE_INSTANCES];
};

static Plug *sk_namedpipeserver_plug(Socket *s, Plug *p)
{
    NamedPipeServerSocket *ps = container_of(s, NamedPipeServerSocket, sock);
    Plug *ret = ps->plug;
    if (p)
        ps->plug = p;
    return ret;
}

static void sk_namedpipeserver_close(Socket *s)
{
    NamedPipeServerSocket *ps = container_of(s, NamedPipeServerSocket, sock);

    if (ps->callback_handle)
        delete_handle_wait(ps->callback_handle);
    if (ps->t) {
        /* KiTTY: the thread ends first, then the connections it handed
         * over that nobody took are closed */
        struct nps_thread *t = ps->t;
        size_t i;
        if (t->thread) {
            SetEvent(t->stop);
            WaitForSingleObject(t->thread, INFINITE);
            CloseHandle(t->thread);
        }
        for (i = 0; i < t->nconns; i++)
            CloseHandle(t->conns[i]);
        sfree(t->conns);
        CloseHandle(t->stop);
        CloseHandle(t->ready);
        DeleteCriticalSection(&t->lock);
        sfree(t);
    }
    if (ps->pipehandle != INVALID_HANDLE_VALUE)
        CloseHandle(ps->pipehandle);
    if (ps->connect_ovl.hEvent)
        CloseHandle(ps->connect_ovl.hEvent);
    sfree(ps->error);
    sfree(ps->pipename);
    if (ps->acl)
        LocalFree(ps->acl);
    if (ps->psd)
        LocalFree(ps->psd);
    sfree(ps);
}

static const char *sk_namedpipeserver_socket_error(Socket *s)
{
    NamedPipeServerSocket *ps = container_of(s, NamedPipeServerSocket, sock);
    return ps->error;
}

/* KiTTY: one instance of the pipe. Called by the listener thread too: it
 * reads name and psd only, both fixed after the constructor. */
static HANDLE named_pipe_instance(const char *pipename,
                                  PSECURITY_DESCRIPTOR psd,
                                  bool first_instance)
{
    SECURITY_ATTRIBUTES sa;
    HANDLE h;

    memset(&sa, 0, sizeof(sa));
    sa.nLength = sizeof(sa);
    sa.lpSecurityDescriptor = psd;
    sa.bInheritHandle = false;

    h = CreateNamedPipe(
        /* lpName */
        pipename,

        /* dwOpenMode */
        PIPE_ACCESS_DUPLEX |
        FILE_FLAG_OVERLAPPED |
        (first_instance ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0),

        /* dwPipeMode */
        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT
#ifdef PIPE_REJECT_REMOTE_CLIENTS
        | PIPE_REJECT_REMOTE_CLIENTS
#endif
        ,

        /* nMaxInstances */
        PIPE_UNLIMITED_INSTANCES,

        /* nOutBufferSize, nInBufferSize */
        4096, 4096,     /* FIXME: think harder about buffer sizes? */

        /* nDefaultTimeOut */
        0 /* default timeout */,

        /* lpSecurityAttributes */
        &sa);

#ifdef PIPE_REJECT_REMOTE_CLIENTS
    /* KiTTY: PIPE_REJECT_REMOTE_CLIENTS is Vista+; XP answers the whole call
     * with ERROR_INVALID_PARAMETER (error 87), which took kageant's agent
     * pipe down entirely. Retry without the flag there. The DACL in `sa` is
     * the real access control on every Windows; the flag is defence in depth
     * that XP simply does not offer. */
    if (h == INVALID_HANDLE_VALUE &&
        GetLastError() == ERROR_INVALID_PARAMETER) {
        h = CreateNamedPipe(
            pipename,
            PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED |
            (first_instance ? FILE_FLAG_FIRST_PIPE_INSTANCE : 0),
            PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
            PIPE_UNLIMITED_INSTANCES,
            4096, 4096,
            0,
            &sa);
    }
#endif

    return h;
}

static bool create_named_pipe(NamedPipeServerSocket *ps, bool first_instance)
{
    ps->pipehandle = named_pipe_instance(ps->pipename, ps->psd,
                                         first_instance);
    return ps->pipehandle != INVALID_HANDLE_VALUE;
}

static Socket *named_pipe_accept(accept_ctx_t ctx, Plug *plug)
{
    HANDLE conn = (HANDLE)ctx.p;

    return make_handle_socket(conn, conn, NULL, NULL, 0, plug, true);
}

static void named_pipe_accept_loop(NamedPipeServerSocket *ps,
                                   bool got_one_already)
{
    while (1) {
        int error;
        char *errmsg;

        if (got_one_already) {
            /* If we were called with a connection already waiting,
             * skip this step. */
            got_one_already = false;
            error = 0;
        } else {
            /*
             * Call ConnectNamedPipe, which might succeed or might
             * tell us that an overlapped operation is in progress and
             * we should wait for our event object.
             */
            if (ConnectNamedPipe(ps->pipehandle, &ps->connect_ovl))
                error = 0;
            else
                error = GetLastError();

            if (error == ERROR_IO_PENDING)
                return;

            /* KiTTY: a client that connected to this new instance and
             * hung up before ConnectNamedPipe ran leaves ERROR_NO_DATA.
             * Treated as fatal, it ended the listener for good while its
             * instance kept the name, so every later client got "pipe
             * busy". The instance is disconnected and listens again. */
            if (error == ERROR_NO_DATA) {
                DisconnectNamedPipe(ps->pipehandle);
                continue;
            }
        }

        if (error == 0 || error == ERROR_PIPE_CONNECTED) {
            /*
             * We've successfully retrieved an incoming connection, so
             * ps->pipehandle now refers to that connection. So
             * convert that handle into a separate connection-type
             * Socket, and create a fresh one to be the new listening
             * pipe.
             */
            HANDLE conn = ps->pipehandle;
            accept_ctx_t actx;

            actx.p = (void *)conn;
            if (plug_accepting(ps->plug, named_pipe_accept, actx)) {
                /*
                 * If the plug didn't want the connection, might as
                 * well close this handle.
                 */
                CloseHandle(conn);
            }

            if (!create_named_pipe(ps, false)) {
                error = GetLastError();
            } else {
                /*
                 * Go round again to see if more connections can be
                 * got, or to begin waiting on the event object.
                 */
                continue;
            }
        }

        errmsg = dupprintf("Error while listening to named pipe: %s",
                           win_strerror(error));
        plug_log(ps->plug, &ps->sock, 1, sk_namedpipe_addr(ps->pipename), 0,
                 errmsg, error);
        sfree(errmsg);
        break;
    }
}

static void named_pipe_connect_callback(void *vps)
{
    NamedPipeServerSocket *ps = (NamedPipeServerSocket *)vps;
    named_pipe_accept_loop(ps, true);
}

/*
 * This socket type is only used for listening, so it should never
 * be asked to write or set_frozen.
 */
static const SocketVtable NamedPipeServerSocket_sockvt = {
    .plug = sk_namedpipeserver_plug,
    .close = sk_namedpipeserver_close,
    .socket_error = sk_namedpipeserver_socket_error,
    .endpoint_info = nullsock_endpoint_info,
};

/* KiTTY: the listener thread hands a connected handle to the main thread */
static void nps_hand_over(struct nps_thread *t, HANDLE h)
{
    EnterCriticalSection(&t->lock);
    sgrowarray(t->conns, t->size, t->nconns);
    t->conns[t->nconns++] = h;
    LeaveCriticalSection(&t->lock);
    SetEvent(t->ready);
}

/* KiTTY: free instance i listening (a fresh one if it has none). Clients
 * already connected are handed over on the way. false: t->error set. */
static bool nps_listen(NamedPipeServerSocket *ps, struct nps_thread *t,
                       int i)
{
    while (1) {
        DWORD err;
        if (t->inst[i] == INVALID_HANDLE_VALUE) {
            t->inst[i] = named_pipe_instance(ps->pipename, ps->psd, false);
            if (t->inst[i] == INVALID_HANDLE_VALUE) {
                t->error = GetLastError();
                return false;
            }
        }
        err = ConnectNamedPipe(t->inst[i], &t->ov[i]) ? 0 : GetLastError();
        if (err == ERROR_IO_PENDING) {
            t->pending[i] = true;
            return true;
        }
        if (err == ERROR_NO_DATA) {
            /* the client hung up first: the instance listens again */
            DisconnectNamedPipe(t->inst[i]);
            continue;
        }
        if (err == 0 || err == ERROR_PIPE_CONNECTED) {
            nps_hand_over(t, t->inst[i]);
            t->inst[i] = INVALID_HANDLE_VALUE;
            continue;
        }
        t->error = err;
        return false;
    }
}

static DWORD WINAPI nps_thread_main(LPVOID arg)
{
    NamedPipeServerSocket *ps = (NamedPipeServerSocket *)arg;
    struct nps_thread *t = ps->t;
    HANDLE w[NPS_FREE_INSTANCES + 1];
    bool ok = true;
    int i;

    for (i = 0; i < NPS_FREE_INSTANCES; i++) {
        memset(&t->ov[i], 0, sizeof(t->ov[i]));
        t->ov[i].hEvent = CreateEvent(NULL, true, false, NULL);
        t->inst[i] = i == 0 ? t->first : INVALID_HANDLE_VALUE;
        t->pending[i] = false;
        if (!t->ov[i].hEvent) {
            t->error = GetLastError();
            ok = false;
        }
    }
    t->first = INVALID_HANDLE_VALUE;
    for (i = 0; ok && i < NPS_FREE_INSTANCES; i++)
        ok = nps_listen(ps, t, i);

    while (ok) {
        DWORD r, n;
        w[0] = t->stop;
        for (i = 0; i < NPS_FREE_INSTANCES; i++)
            w[i + 1] = t->ov[i].hEvent;
        r = WaitForMultipleObjects(NPS_FREE_INSTANCES + 1, w, false,
                                   INFINITE);
        if (r == WAIT_OBJECT_0)
            break;                              /* the close */
        if (r <= WAIT_OBJECT_0 || r > WAIT_OBJECT_0 + NPS_FREE_INSTANCES) {
            t->error = GetLastError();
            ok = false;
            break;
        }
        i = (int)(r - WAIT_OBJECT_0 - 1);
        t->pending[i] = false;
        if (GetOverlappedResult(t->inst[i], &t->ov[i], &n, false)) {
            nps_hand_over(t, t->inst[i]);
        } else {
            /* the connect failed: the instance is replaced */
            CloseHandle(t->inst[i]);
        }
        t->inst[i] = INVALID_HANDLE_VALUE;
        ok = nps_listen(ps, t, i);
    }

    /* every free instance closed, its connect cancelled and ended first */
    for (i = 0; i < NPS_FREE_INSTANCES; i++) {
        if (t->inst[i] != INVALID_HANDLE_VALUE) {
            if (t->pending[i]) {
                DWORD n;
                CancelIo(t->inst[i]);
                GetOverlappedResult(t->inst[i], &t->ov[i], &n, true);
            }
            CloseHandle(t->inst[i]);
        }
        if (t->ov[i].hEvent)
            CloseHandle(t->ov[i].hEvent);
    }
    if (!ok) {
        EnterCriticalSection(&t->lock);
        t->ended = true;
        LeaveCriticalSection(&t->lock);
        SetEvent(t->ready);
    }
    return 0;
}

/* KiTTY: main thread, the ready event: the handed-over connections taken,
 * the thread's error logged once */
static void nps_ready_callback(void *vps)
{
    NamedPipeServerSocket *ps = (NamedPipeServerSocket *)vps;
    struct nps_thread *t = ps->t;
    HANDLE *conns;
    size_t n, i;
    bool ended;
    DWORD error;

    EnterCriticalSection(&t->lock);
    conns = t->conns;
    n = t->nconns;
    t->conns = NULL;
    t->nconns = t->size = 0;
    ended = t->ended;
    error = t->error;
    LeaveCriticalSection(&t->lock);

    for (i = 0; i < n; i++) {
        accept_ctx_t actx;
        actx.p = (void *)conns[i];
        if (plug_accepting(ps->plug, named_pipe_accept, actx))
            CloseHandle(conns[i]);
    }
    sfree(conns);

    if (ended && !t->reported) {
        char *errmsg = dupprintf("Error while listening to named pipe: %s",
                                 win_strerror(error));
        t->reported = true;
        plug_log(ps->plug, &ps->sock, 1, sk_namedpipe_addr(ps->pipename), 0,
                 errmsg, error);
        sfree(errmsg);
    }
}

static Socket *named_pipe_listener_new(const char *pipename, Plug *plug,
                                       bool threaded)
{
    NamedPipeServerSocket *ps = snew(NamedPipeServerSocket);
    ps->sock.vt = &NamedPipeServerSocket_sockvt;
    ps->plug = plug;
    ps->error = NULL;
    ps->psd = NULL;
    ps->pipename = dupstr(pipename);
    ps->acl = NULL;
    ps->callback_handle = NULL;
    ps->t = NULL;
    ps->pipehandle = INVALID_HANDLE_VALUE;
    memset(&ps->connect_ovl, 0, sizeof(ps->connect_ovl));

    assert(strncmp(pipename, "\\\\.\\pipe\\", 9) == 0);
    assert(strchr(pipename + 9, '\\') == NULL);

    if (!make_private_security_descriptor(GENERIC_READ | GENERIC_WRITE,
                                          &ps->psd, &ps->acl, &ps->error)) {
        goto cleanup;
    }

    if (!create_named_pipe(ps, true)) {
        ps->error = dupprintf("unable to create named pipe '%s': %s",
                               pipename, win_strerror(GetLastError()));
        goto cleanup;
    }

    if (threaded) {
        struct nps_thread *t = snew(struct nps_thread);
        memset(t, 0, sizeof(*t));
        InitializeCriticalSection(&t->lock);
        t->stop = CreateEvent(NULL, true, false, NULL);
        t->ready = CreateEvent(NULL, false, false, NULL);
        t->first = ps->pipehandle;
        ps->t = t;
        if (t->stop && t->ready)
            t->thread = CreateThread(NULL, 0, nps_thread_main, ps, 0, NULL);
        if (t->thread) {
            ps->pipehandle = INVALID_HANDLE_VALUE;
            ps->callback_handle = add_handle_wait(t->ready,
                                                  nps_ready_callback, ps);
            return &ps->sock;
        }
        /* no thread: the listener on the main thread */
        if (t->stop)
            CloseHandle(t->stop);
        if (t->ready)
            CloseHandle(t->ready);
        DeleteCriticalSection(&t->lock);
        sfree(t);
        ps->t = NULL;
    }

    ps->connect_ovl.hEvent = CreateEvent(NULL, true, false, NULL);
    ps->callback_handle = add_handle_wait(
        ps->connect_ovl.hEvent, named_pipe_connect_callback, ps);
    named_pipe_accept_loop(ps, false);

  cleanup:
    return &ps->sock;
}

Socket *new_named_pipe_listener(const char *pipename, Plug *plug)
{
    return named_pipe_listener_new(pipename, plug, false);
}

Socket *new_named_pipe_listener_threaded(const char *pipename, Plug *plug)
{
    return named_pipe_listener_new(pipename, plug, true);
}
