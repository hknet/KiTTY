/*
 * KiTTY: Windows Hello presence check and key protector - see
 * kitty_hello.h.
 *
 * Plain-C WinRT: the MinGW headers carry the C ABI for UserConsentVerifier
 * and for the KeyCredentialManager STATICS (create/open and their async
 * operations), so what is declared by hand below is only what they lack:
 * the Win32 interop interface that parents the consent prompt, and the
 * KeyCredential instance side (RequestSignAsync and its operation result),
 * which the MinGW header forward-declares but does not define.
 * combase.dll is loaded dynamically and every failure maps to a value the
 * callers treat as a denial, so a system without WinRT simply reports
 * unavailable rather than failing to start.
 */

#define COBJMACROS
#include <winsock2.h>   /* putty.h pulls it; it insists on preceding windows.h */
#include <windows.h>
#include <initguid.h>
#include <roapi.h>
#include <winstring.h>
#include <inspectable.h>
#include <asyncinfo.h>
#include <windows.security.credentials.ui.h>
#include <windows.security.credentials.h>
#include <windows.storage.streams.h>
#include <robuffer.h>

#include "putty.h"
#include "platform.h"   /* HandleWaitList: the nested WebAuthn pump must
                         * serve the app's handle waits (pipe accepts) */
#include "ssh.h"
#include "kitty_hello.h"
#include "kitty_hello_int.h"   /* the anchor host window, kitty_hello_host.c */
#include "kitty_foreground.h"

/* Shorten the ABI mouthfuls locally. */
#include "kitty_oldwin.h"   /* APIs newer than the oldest Windows we load on */
#include "kitty_text.h"     /* shared captions and feature names */
typedef __x_ABI_CWindows_CSecurity_CCredentials_CUI_CIUserConsentVerifierStatics
    HelloStatics;
typedef __FIAsyncOperation_1_UserConsentVerifierAvailability  HelloAvailOp;
typedef __FIAsyncOperation_1_UserConsentVerificationResult    HelloVerifyOp;

/*
 * The Win32 interop interface (UserConsentVerifierInterop.h in the SDK,
 * absent from the MinGW headers). Documented IID; derives from
 * IInspectable. Its one method is what lets a Win32 process show the
 * prompt at all - the plain WinRT activation path needs a CoreWindow.
 */
DEFINE_GUID(IID_IUserConsentVerifierInterop,
            0x39e050c3, 0x4e74, 0x441a, 0x8d,0xc0, 0xb8,0x11,0x04,0xdf,0x94,0x9c);
typedef struct IUserConsentVerifierInterop IUserConsentVerifierInterop;
typedef struct IUserConsentVerifierInteropVtbl {
    /* IUnknown */
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(
        IUserConsentVerifierInterop *This, REFIID riid, void **ppv);
    ULONG (STDMETHODCALLTYPE *AddRef)(IUserConsentVerifierInterop *This);
    ULONG (STDMETHODCALLTYPE *Release)(IUserConsentVerifierInterop *This);
    /* IInspectable */
    HRESULT (STDMETHODCALLTYPE *GetIids)(
        IUserConsentVerifierInterop *This, ULONG *count, IID **iids);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(
        IUserConsentVerifierInterop *This, HSTRING *name);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(
        IUserConsentVerifierInterop *This, TrustLevel *level);
    /* IUserConsentVerifierInterop */
    HRESULT (STDMETHODCALLTYPE *RequestVerificationForWindowAsync)(
        IUserConsentVerifierInterop *This, HWND appWindow, HSTRING message,
        REFIID riid, void **asyncOp);
} IUserConsentVerifierInteropVtbl;
struct IUserConsentVerifierInterop { CONST_VTBL IUserConsentVerifierInteropVtbl *lpVtbl; };

/* combase.dll, loaded once on first use. All-or-nothing: a partial export
 * set is treated as no WinRT at all. */
typedef HRESULT (WINAPI *pRoInitialize_t)(RO_INIT_TYPE);
typedef HRESULT (WINAPI *pRoGetActivationFactory_t)(HSTRING, REFIID, void **);
typedef HRESULT (WINAPI *pWindowsCreateString_t)(PCNZWCH, UINT32, HSTRING *);
typedef HRESULT (WINAPI *pWindowsDeleteString_t)(HSTRING);
static pRoInitialize_t            fnRoInitialize;
static pRoGetActivationFactory_t  fnRoGetActivationFactory;
static pWindowsCreateString_t     fnWindowsCreateString;
static pWindowsDeleteString_t     fnWindowsDeleteString;
static int g_combase_state = 0;   /* 0 untried, 1 loaded, -1 unusable */

#ifndef RPC_E_CHANGED_MODE_LOCAL
#define RPC_E_CHANGED_MODE_LOCAL ((HRESULT)0x80010106L)
#endif

static int hello_combase_load(void)
{
    if (g_combase_state)
        return g_combase_state > 0;
    {
        HMODULE m = LoadLibraryW(L"combase.dll");
        if (m) {
            fnRoInitialize = (pRoInitialize_t)
                kitty_api_from(m, "combase.dll", "RoInitialize", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO);
            fnRoGetActivationFactory = (pRoGetActivationFactory_t)
                kitty_api_from(m, "combase.dll", "RoGetActivationFactory", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO);
            fnWindowsCreateString = (pWindowsCreateString_t)
                kitty_api_from(m, "combase.dll", "WindowsCreateString", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO);
            fnWindowsDeleteString = (pWindowsDeleteString_t)
                kitty_api_from(m, "combase.dll", "WindowsDeleteString", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO);
        }
    }
    g_combase_state = (fnRoInitialize && fnRoGetActivationFactory &&
                       fnWindowsCreateString && fnWindowsDeleteString) ? 1 : -1;
    return g_combase_state > 0;
}

/* COM kept alive for the rest of the process, from the first Windows Hello
 * or security key request on. webauthn.dll caches its Windows Runtime
 * factories (CryptographicBuffer) per process: a request on a thread that
 * ends takes the last COM apartment of a console tool with it, COM frees
 * the factory, the next request uses the freed one (klink: Hello unlock,
 * then the security key signature, crash in webauthn.dll). kitty.exe and
 * kageant hold COM on their main thread for their full run. */
typedef HRESULT (WINAPI *pCoIncrementMTAUsage_t)(void **cookie);
static void khw_com_keep(void)
{
    static bool done = false;
    pCoIncrementMTAUsage_t inc;
    void *cookie;
    HMODULE m;
    if (done)
        return;
    done = true;
    m = LoadLibraryW(L"combase.dll");
    if (!m)
        return;
    inc = (pCoIncrementMTAUsage_t)kitty_api_from(
        m, "combase.dll", "CoIncrementMTAUsage", KITTY_API_OPTIONAL,
        KT_CAP_HELLO);
    if (inc)
        inc(&cookie);   /* never released: lives until the process ends */
}

/* Get an activation factory, or NULL. Initializes WinRT on this thread;
 * an already-initialized apartment of either flavour is fine (S_FALSE /
 * RPC_E_CHANGED_MODE). */
static void *hello_activation_factory(const WCHAR *cls, size_t clschars,
                                      REFIID iid)
{
    HSTRING hcls;
    void *factory = NULL;
    HRESULT hr;

    if (!hello_combase_load())
        return NULL;
    khw_com_keep();
    hr = fnRoInitialize(RO_INIT_SINGLETHREADED);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE_LOCAL)
        return NULL;
    if (FAILED(fnWindowsCreateString(cls, (UINT32)clschars, &hcls)))
        return NULL;
    hr = fnRoGetActivationFactory(hcls, iid, &factory);
    fnWindowsDeleteString(hcls);
    return SUCCEEDED(hr) ? factory : NULL;
}

/* The UserConsentVerifier activation factory as IInspectable, or NULL. */
static IInspectable *hello_factory(void)
{
    static const WCHAR cls[] =
        L"Windows.Security.Credentials.UI.UserConsentVerifier";
    return (IInspectable *)hello_activation_factory(
        cls, sizeof(cls)/sizeof(cls[0]) - 1, &IID_IInspectable);
}

/*
 * Diagnostic trace for the hands-on paths (selftest and friends).
 * KITTY_HELLO_DIAG is defined ONLY by the test binary's target; in the
 * shipping apps the calls compile to nothing, so no diagnostic code or
 * format strings reach a release binary.
 */
#ifdef KITTY_HELLO_DIAG
static int g_hello_trace = 0;
void kitty_hello_trace_enable(void)
{
    g_hello_trace = 1;
}
static void hello_trace(const char *fmt, ...)
{
    va_list ap;
    if (!g_hello_trace)
        return;
    fprintf(stderr, "[hello +%lums] ", (unsigned long)GetTickCount());
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    fflush(stderr);
}
#else
static void hello_trace(const char *fmt, ...) { (void)fmt; }
#endif

/*
 * Wait for a WinRT async operation while keeping the UI alive. The Hello
 * prompt is system UI, but OUR window owns it, so the thread must pump or
 * the prompt cannot even paint. A hard deadline turns "the system never
 * answered" into a denial rather than a wedged agent; the operation is
 * cancelled so it cannot complete into freed state later. The cancel is
 * issued ONCE and given a bounded grace period: the first version of this
 * loop re-armed the deadline on every expiry, so an operation that never
 * left Started (a wedged broker) was re-cancelled every two seconds for
 * ever and the caller simply hung.
 */
static int hello_wait(IUnknown *op_unknown, DWORD timeout_ms)
{
    IAsyncInfo *info = NULL;
    AsyncStatus st = Started;
    DWORD t0 = GetTickCount();
    int ok = 0;
    bool cancelled = false;

    if (FAILED(IUnknown_QueryInterface(op_unknown, &IID_IAsyncInfo,
                                       (void **)&info)))
        return 0;
    for (;;) {
        MSG msg;
        if (FAILED(IAsyncInfo_get_Status(info, &st))) {
            hello_trace("wait: get_Status failed");
            break;
        }
        if (st != Started) {
            ok = (st == Completed);
            break;
        }
        if (!cancelled && GetTickCount() - t0 > timeout_ms) {
            hello_trace("wait: deadline (%lums) expired, cancelling",
                        (unsigned long)timeout_ms);
            IAsyncInfo_Cancel(info);
            cancelled = true;
        }
        if (cancelled && GetTickCount() - t0 > timeout_ms + 2000) {
            hello_trace("wait: cancel did not settle, giving up");
            break;
        }
        while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        MsgWaitForMultipleObjects(0, NULL, FALSE, 50, QS_ALLINPUT);
    }
    hello_trace("wait: done after %lums, status %d, %s",
                (unsigned long)(GetTickCount() - t0), (int)st,
                ok ? "completed" : "NOT completed");
    IAsyncInfo_Release(info);
    return ok;
}

int kitty_hello_available(void)
{
    IInspectable *factory = hello_factory();
    HelloStatics *statics = NULL;
    HelloAvailOp *op = NULL;
    int ret = -1;

    if (!factory)
        return -1;
    if (SUCCEEDED(IInspectable_QueryInterface(
            factory,
            &IID___x_ABI_CWindows_CSecurity_CCredentials_CUI_CIUserConsentVerifierStatics,
            (void **)&statics))) {
        if (SUCCEEDED(
                __x_ABI_CWindows_CSecurity_CCredentials_CUI_CIUserConsentVerifierStatics_CheckAvailabilityAsync(
                    statics, &op))) {
            if (hello_wait((IUnknown *)op, 10000)) {
                __x_ABI_CWindows_CSecurity_CCredentials_CUI_CUserConsentVerifierAvailability a;
                if (SUCCEEDED(
                        __FIAsyncOperation_1_UserConsentVerifierAvailability_GetResults(
                            op, &a)))
                    ret = (a == UserConsentVerifierAvailability_Available)
                          ? 1 : 0;
            }
            __FIAsyncOperation_1_UserConsentVerifierAvailability_Release(op);
        }
        __x_ABI_CWindows_CSecurity_CCredentials_CUI_CIUserConsentVerifierStatics_Release(statics);
    }
    IInspectable_Release(factory);
    return ret;
}

/*
 * The consent broker needs a REAL owner window: visible, on this thread,
 * and able to come to the front. Handed a hidden window (the tray window)
 * it degrades badly - on the first live run the
 * verified-OK dialog came up detached and would not self-dismiss, and the
 * SECOND request never got UI at all, wedging the broker with the camera
 * held open while the agent sat in the wait loop. So each verification
 * gets a transient host: a tiny tool window at the screen centre, shown
 * without stealing the user's typing, destroyed when the prompt is done.
 */
static HWND hello_host_create(void)
{
    static ATOM cls = 0;
    HWND w;
    RECT rc;
    if (!cls) {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = DefWindowProcA;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.lpszClassName = "KiTTYHelloHost";
        cls = RegisterClassA(&wc);
        if (!cls)
            return NULL;
    }
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &rc, 0);
    w = CreateWindowExA(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, "KiTTYHelloHost",
                        "kageant", WS_POPUP,
                        (rc.left + rc.right) / 2, (rc.top + rc.bottom) / 2,
                        1, 1, NULL, NULL, GetModuleHandleA(NULL), NULL);
    if (w) {
        ShowWindow(w, SW_SHOWNOACTIVATE);
        /*
         * Take the foreground for real. A background process calling
         * SetForegroundWindow is normally REFUSED, and the broker then
         * never presents its window - in practice the prompt
         * appeared only while the mouse hovered the tray icon, because
         * that hover was the user input granting kageant foreground
         * rights. Briefly attaching our input queue to the current
         * foreground thread is the sanctioned way to inherit those
         * rights for one activation.
         */
        kitty_force_foreground(w);
    }
    return w;
}

int kitty_hello_verify(HWND owner, const char *message_utf8)
{
    IInspectable *factory = hello_factory();
    IUserConsentVerifierInterop *interop = NULL;
    HelloVerifyOp *op = NULL;
    HSTRING hmsg = NULL;
    HWND host;
    WCHAR *wmsg;
    int wlen;
    int ret = KITTY_HELLO_ERROR;

    (void)owner;   /* see hello_host_create - a hidden owner wedges the broker */
    if (!factory)
        return KITTY_HELLO_UNAVAILABLE;

    wlen = MultiByteToWideChar(CP_UTF8, 0, message_utf8, -1, NULL, 0);
    wmsg = (WCHAR *)LocalAlloc(LMEM_FIXED, (wlen > 0 ? wlen : 1) * sizeof(WCHAR));
    if (!wmsg || wlen <= 0 ||
        !MultiByteToWideChar(CP_UTF8, 0, message_utf8, -1, wmsg, wlen)) {
        if (wmsg) LocalFree(wmsg);
        IInspectable_Release(factory);
        return KITTY_HELLO_ERROR;
    }

    host = hello_host_create();
    if (!host) {
        LocalFree(wmsg);
        IInspectable_Release(factory);
        return KITTY_HELLO_ERROR;
    }

    if (SUCCEEDED(IInspectable_QueryInterface(
            factory, &IID_IUserConsentVerifierInterop, (void **)&interop)) &&
        SUCCEEDED(fnWindowsCreateString(wmsg, (UINT32)(wlen - 1), &hmsg))) {
        HRESULT hr = interop->lpVtbl->RequestVerificationForWindowAsync(
            interop, host, hmsg,
            &IID___FIAsyncOperation_1_UserConsentVerificationResult,
            (void **)&op);
        if (SUCCEEDED(hr) && op) {
            /* Long enough for a human walking back to the desk, short
             * enough that a wedged broker cannot hold the agent (and the
             * camera) hostage. Expiry cancels and reads as a denial. */
            if (hello_wait((IUnknown *)op, 60000)) {
                __x_ABI_CWindows_CSecurity_CCredentials_CUI_CUserConsentVerificationResult r;
                if (SUCCEEDED(
                        __FIAsyncOperation_1_UserConsentVerificationResult_GetResults(
                            op, &r))) {
                    switch (r) {
                      case UserConsentVerificationResult_Verified:
                        ret = KITTY_HELLO_VERIFIED;
                        break;
                      case UserConsentVerificationResult_DeviceNotPresent:
                      case UserConsentVerificationResult_NotConfiguredForUser:
                      case UserConsentVerificationResult_DisabledByPolicy:
                        ret = KITTY_HELLO_UNAVAILABLE;
                        break;
                      case UserConsentVerificationResult_Canceled:
                      case UserConsentVerificationResult_RetriesExhausted:
                        ret = KITTY_HELLO_DENIED;
                        break;
                      default:      /* DeviceBusy and anything newer */
                        ret = KITTY_HELLO_ERROR;
                        break;
                    }
                }
            } else {
                ret = KITTY_HELLO_DENIED;    /* timed out = nobody approved */
            }
            __FIAsyncOperation_1_UserConsentVerificationResult_Release(op);
        }
    }
    if (hmsg) fnWindowsDeleteString(hmsg);
    if (interop) interop->lpVtbl->Release(interop);
    DestroyWindow(host);
    LocalFree(wmsg);
    IInspectable_Release(factory);
    return ret;
}

/* ====================================================================
 * Windows Hello as a key protector: KeyCredentialManager + the wrapped-
 * secret container. See kitty_hello.h for the design summary.
 */

/* Local shorthand for the MinGW-declared statics side. */
typedef __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialManagerStatics
    HelloKeyStatics;
typedef __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialRetrievalResult
    HelloKeyRetrieval;
typedef __FIAsyncOperation_1_Windows__CSecurity__CCredentials__CKeyCredentialRetrievalResult
    HelloKeyOpenOp;
typedef __x_ABI_CWindows_CStorage_CStreams_CIBuffer         HelloBuf;
typedef __x_ABI_CWindows_CStorage_CStreams_CIBufferFactory  HelloBufFactory;
typedef __x_Windows_CStorage_CStreams_CIBufferByteAccess    HelloBufBytes;
typedef __x_ABI_CWindows_CSecurity_CCredentials_CKeyCredentialStatus
    HelloKeyStatus;

/*
 * The KeyCredential instance side. The MinGW header only forward-declares
 * IKeyCredential and lacks IKeyCredentialOperationResult and the sign
 * async operation entirely, so their vtables are declared by hand from
 * the SDK (10.0.26100.0 winrt/windows.security.credentials.h). None of
 * them is ever QueryInterface'd for - each arrives already typed from a
 * documented out-parameter - so no IIDs are needed, but the SLOT ORDER
 * must match the SDK exactly.
 */
typedef struct HelloOpResult HelloOpResult;      /* IKeyCredentialOperationResult */
typedef struct HelloSignOp HelloSignOp;   /* IAsyncOperation<KeyCredentialOperationResult*> */
typedef struct HelloKeyCred HelloKeyCred;        /* IKeyCredential */

typedef struct HelloOpResultVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(HelloOpResult *, REFIID, void **);
    ULONG (STDMETHODCALLTYPE *AddRef)(HelloOpResult *);
    ULONG (STDMETHODCALLTYPE *Release)(HelloOpResult *);
    HRESULT (STDMETHODCALLTYPE *GetIids)(HelloOpResult *, ULONG *, IID **);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(HelloOpResult *, HSTRING *);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(HelloOpResult *, TrustLevel *);
    HRESULT (STDMETHODCALLTYPE *get_Result)(HelloOpResult *, HelloBuf **);
    HRESULT (STDMETHODCALLTYPE *get_Status)(HelloOpResult *,
                                            HelloKeyStatus *);
} HelloOpResultVtbl;
struct HelloOpResult { CONST_VTBL HelloOpResultVtbl *lpVtbl; };

typedef struct HelloSignOpVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(HelloSignOp *, REFIID, void **);
    ULONG (STDMETHODCALLTYPE *AddRef)(HelloSignOp *);
    ULONG (STDMETHODCALLTYPE *Release)(HelloSignOp *);
    HRESULT (STDMETHODCALLTYPE *GetIids)(HelloSignOp *, ULONG *, IID **);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(HelloSignOp *, HSTRING *);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(HelloSignOp *, TrustLevel *);
    HRESULT (STDMETHODCALLTYPE *put_Completed)(HelloSignOp *, void *);
    HRESULT (STDMETHODCALLTYPE *get_Completed)(HelloSignOp *, void **);
    HRESULT (STDMETHODCALLTYPE *GetResults)(HelloSignOp *, HelloOpResult **);
} HelloSignOpVtbl;
struct HelloSignOp { CONST_VTBL HelloSignOpVtbl *lpVtbl; };

typedef struct HelloKeyCredVtbl {
    HRESULT (STDMETHODCALLTYPE *QueryInterface)(HelloKeyCred *, REFIID, void **);
    ULONG (STDMETHODCALLTYPE *AddRef)(HelloKeyCred *);
    ULONG (STDMETHODCALLTYPE *Release)(HelloKeyCred *);
    HRESULT (STDMETHODCALLTYPE *GetIids)(HelloKeyCred *, ULONG *, IID **);
    HRESULT (STDMETHODCALLTYPE *GetRuntimeClassName)(HelloKeyCred *, HSTRING *);
    HRESULT (STDMETHODCALLTYPE *GetTrustLevel)(HelloKeyCred *, TrustLevel *);
    HRESULT (STDMETHODCALLTYPE *get_Name)(HelloKeyCred *, HSTRING *);
    HRESULT (STDMETHODCALLTYPE *RetrievePublicKeyWithDefaultBlobType)(
        HelloKeyCred *, HelloBuf **);
    HRESULT (STDMETHODCALLTYPE *RetrievePublicKeyWithBlobType)(
        HelloKeyCred *, INT32 blobType, HelloBuf **);
    HRESULT (STDMETHODCALLTYPE *RequestSignAsync)(
        HelloKeyCred *, HelloBuf *data, HelloSignOp **);
    HRESULT (STDMETHODCALLTYPE *GetAttestationAsync)(HelloKeyCred *, void **);
} HelloKeyCredVtbl;
struct HelloKeyCred { CONST_VTBL HelloKeyCredVtbl *lpVtbl; };

/*
 * One credential for all KiTTY apps, one fixed challenge. Both are
 * VERSIONED BY THE CONTAINER MARKER (HELLOK1): a future challenge or
 * naming change bumps the marker, so an old container meeting a new build
 * is detectable rather than "wrong key, for ever". The credential is RSA
 * (Windows Hello's KeyCredential kind) and its PKCS#1 v1.5 signatures are
 * deterministic, which the whole KEK derivation depends on -
 * kitty_hello_kek_selftest() proves it on a live machine.
 */
static const WCHAR HELLO_CRED_NAME[] = L"kapper.net.KiTTY";
static const char HELLO_KEK_CHALLENGE[] =
    "KiTTY Windows Hello KEK challenge, container format HELLOK1";

/* The KeyCredentialManager statics, or NULL. */
static HelloKeyStatics *hello_key_statics(void)
{
    static const WCHAR cls[] =
        L"Windows.Security.Credentials.KeyCredentialManager";
    return (HelloKeyStatics *)hello_activation_factory(
        cls, sizeof(cls)/sizeof(cls[0]) - 1,
        &IID___x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialManagerStatics);
}

/* Make a WinRT IBuffer holding a copy of the given bytes, or NULL. */
static HelloBuf *hello_buffer_from(const void *data, UINT32 len)
{
    static const WCHAR cls[] = L"Windows.Storage.Streams.Buffer";
    HelloBufFactory *bf;
    HelloBuf *buf = NULL;
    HelloBufBytes *bytes = NULL;
    BYTE *p = NULL;

    bf = (HelloBufFactory *)hello_activation_factory(
        cls, sizeof(cls)/sizeof(cls[0]) - 1,
        &IID___x_ABI_CWindows_CStorage_CStreams_CIBufferFactory);
    if (!bf)
        return NULL;
    if (SUCCEEDED(__x_ABI_CWindows_CStorage_CStreams_CIBufferFactory_Create(
            bf, len, &buf)) && buf) {
        if (SUCCEEDED(__x_ABI_CWindows_CStorage_CStreams_CIBuffer_QueryInterface(
                buf, &IID___x_Windows_CStorage_CStreams_CIBufferByteAccess,
                (void **)&bytes)) &&
            SUCCEEDED(bytes->lpVtbl->Buffer(bytes, &p)) && p &&
            SUCCEEDED(__x_ABI_CWindows_CStorage_CStreams_CIBuffer_put_Length(
                buf, len))) {
            memcpy(p, data, len);
        } else {
            __x_ABI_CWindows_CStorage_CStreams_CIBuffer_Release(buf);
            buf = NULL;
        }
        if (bytes)
            bytes->lpVtbl->Release(bytes);
    }
    __x_ABI_CWindows_CStorage_CStreams_CIBufferFactory_Release(bf);
    return buf;
}

/* Read out an IBuffer's bytes (caller sfree). NULL on failure. */
static unsigned char *hello_buffer_bytes(HelloBuf *buf, UINT32 *len_out)
{
    HelloBufBytes *bytes = NULL;
    BYTE *p = NULL;
    UINT32 len = 0;
    unsigned char *copy = NULL;

    if (FAILED(__x_ABI_CWindows_CStorage_CStreams_CIBuffer_get_Length(
            buf, &len)) || len == 0)
        return NULL;
    if (SUCCEEDED(__x_ABI_CWindows_CStorage_CStreams_CIBuffer_QueryInterface(
            buf, &IID___x_Windows_CStorage_CStreams_CIBufferByteAccess,
            (void **)&bytes)) &&
        SUCCEEDED(bytes->lpVtbl->Buffer(bytes, &p)) && p) {
        copy = snewn(len, unsigned char);
        memcpy(copy, p, len);
        *len_out = len;
    }
    if (bytes)
        bytes->lpVtbl->Release(bytes);
    return copy;
}

int kitty_hello_key_available(void)
{
    HelloKeyStatics *statics = hello_key_statics();
    __FIAsyncOperation_1_boolean *op = NULL;
    int ret = -1;

    if (!statics)
        return -1;
    if (SUCCEEDED(
            __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialManagerStatics_IsSupportedAsync(
                statics, &op)) && op) {
        if (hello_wait((IUnknown *)op, 10000)) {
            boolean b = 0;
            if (SUCCEEDED(__FIAsyncOperation_1_boolean_GetResults(op, &b)))
                ret = b ? 1 : 0;
        }
        __FIAsyncOperation_1_boolean_Release(op);
    }
    __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialManagerStatics_Release(statics);
    return ret;
}

static int hello_keystatus_to_ret(HelloKeyStatus st)
{
    switch (st) {
      case KeyCredentialStatus_Success:
        return KITTY_HELLO_VERIFIED;
      case KeyCredentialStatus_UserCanceled:
      case KeyCredentialStatus_UserPrefersPassword:
      case KeyCredentialStatus_SecurityDeviceLocked:
        return KITTY_HELLO_DENIED;
      case KeyCredentialStatus_NotFound:
        return KITTY_HELLO_UNAVAILABLE;
      default:
        return KITTY_HELLO_ERROR;
    }
}

/* Open (or create) the shared credential. On VERIFIED, *cred_out holds a
 * reference. NEVER passes ReplaceExisting: re-creating the TPM key would
 * silently kill every secret already wrapped under it, so an existing-but-
 * unopenable credential is reported, not replaced. */
static int hello_key_open(HelloKeyStatics *statics, int create_if_missing,
                          HelloKeyCred **cred_out)
{
    HSTRING hname = NULL;
    HelloKeyOpenOp *op = NULL;
    int ret = KITTY_HELLO_ERROR;
    bool try_create = false;

    *cred_out = NULL;
    if (FAILED(fnWindowsCreateString(
            HELLO_CRED_NAME,
            (UINT32)(sizeof(HELLO_CRED_NAME)/sizeof(WCHAR) - 1), &hname)))
        return KITTY_HELLO_ERROR;

    hello_trace("open: OpenAsync starting");
    if (SUCCEEDED(
            __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialManagerStatics_OpenAsync(
                statics, hname, &op)) && op) {
        if (hello_wait((IUnknown *)op, 15000)) {
            HelloKeyRetrieval *res = NULL;
            if (SUCCEEDED(
                    __FIAsyncOperation_1_Windows__CSecurity__CCredentials__CKeyCredentialRetrievalResult_GetResults(
                        op, &res)) && res) {
                HelloKeyStatus st;
                if (SUCCEEDED(
                        __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialRetrievalResult_get_Status(
                            res, &st))) {
                    hello_trace("open: status %d", (int)st);
                    ret = hello_keystatus_to_ret(st);
                    if (ret == KITTY_HELLO_VERIFIED)
                        __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialRetrievalResult_get_Credential(
                            res, (__x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredential **)cred_out);
                    if (st == KeyCredentialStatus_NotFound && create_if_missing)
                        try_create = true;
                }
                __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialRetrievalResult_Release(res);
            }
        }
        __FIAsyncOperation_1_Windows__CSecurity__CCredentials__CKeyCredentialRetrievalResult_Release(op);
        op = NULL;
    }

    if (try_create) {
        HRESULT hr;
        hello_trace("open: not found, RequestCreateAsync starting "
                    "(enrolment UI expected)");
        hr = __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialManagerStatics_RequestCreateAsync(
                statics, hname, KeyCredentialCreationOption_FailIfExists,
                &op);
        if (FAILED(hr) || !op) {
            hello_trace("create: call itself failed, hr=0x%08lX",
                        (unsigned long)hr);
            op = NULL;
        }
    }
    if (try_create && op) {
        /* Creation walks the user through a Hello verification; allow for
         * a human on a slow day. */
        if (hello_wait((IUnknown *)op, 120000)) {
            HelloKeyRetrieval *res = NULL;
            if (SUCCEEDED(
                    __FIAsyncOperation_1_Windows__CSecurity__CCredentials__CKeyCredentialRetrievalResult_GetResults(
                        op, &res)) && res) {
                HelloKeyStatus st;
                if (SUCCEEDED(
                        __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialRetrievalResult_get_Status(
                            res, &st))) {
                    hello_trace("create: status %d", (int)st);
                    ret = hello_keystatus_to_ret(st);
                    if (ret == KITTY_HELLO_VERIFIED)
                        __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialRetrievalResult_get_Credential(
                            res, (__x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredential **)cred_out);
                }
                __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialRetrievalResult_Release(res);
            }
        } else {
            /* The op errored/cancelled/timed out. GetResults is where the
             * broker's actual error code lands - harvest it for the trace. */
            HelloKeyRetrieval *res = NULL;
            HRESULT hr =
                __FIAsyncOperation_1_Windows__CSecurity__CCredentials__CKeyCredentialRetrievalResult_GetResults(
                    op, &res);
            hello_trace("create: did not complete, GetResults hr=0x%08lX",
                        (unsigned long)hr);
            if (res)
                __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialRetrievalResult_Release(res);
            ret = KITTY_HELLO_DENIED;   /* nobody (successfully) enrolled */
        }
        __FIAsyncOperation_1_Windows__CSecurity__CCredentials__CKeyCredentialRetrievalResult_Release(op);
    }

    fnWindowsDeleteString(hname);
    if (ret == KITTY_HELLO_VERIFIED && !*cred_out)
        ret = KITTY_HELLO_ERROR;
    return ret;
}

/* Sign the fixed challenge with the credential - one Hello prompt - and
 * hand back the raw signature (caller smemclr+sfree). */
static int hello_key_sign(HelloKeyCred *cred, unsigned char **sig_out,
                          UINT32 *siglen_out)
{
    HelloBuf *challenge;
    HelloSignOp *op = NULL;
    int ret = KITTY_HELLO_ERROR;

    *sig_out = NULL;
    challenge = hello_buffer_from(HELLO_KEK_CHALLENGE,
                                  (UINT32)(sizeof(HELLO_KEK_CHALLENGE) - 1));
    if (!challenge)
        return KITTY_HELLO_ERROR;

    hello_trace("sign: RequestSignAsync starting (Hello prompt expected)");
    if (SUCCEEDED(cred->lpVtbl->RequestSignAsync(cred, challenge, &op)) &&
        op) {
        if (hello_wait((IUnknown *)op, 90000)) {
            HelloOpResult *res = NULL;
            if (SUCCEEDED(op->lpVtbl->GetResults(op, &res)) && res) {
                HelloKeyStatus st;
                if (SUCCEEDED(res->lpVtbl->get_Status(res, &st))) {
                    hello_trace("sign: status %d", (int)st);
                    ret = hello_keystatus_to_ret(st);
                    if (ret == KITTY_HELLO_VERIFIED) {
                        HelloBuf *sig = NULL;
                        ret = KITTY_HELLO_ERROR;
                        if (SUCCEEDED(res->lpVtbl->get_Result(res, &sig)) &&
                            sig) {
                            *sig_out = hello_buffer_bytes(sig, siglen_out);
                            if (*sig_out)
                                ret = KITTY_HELLO_VERIFIED;
                            __x_ABI_CWindows_CStorage_CStreams_CIBuffer_Release(sig);
                        }
                    }
                }
                res->lpVtbl->Release(res);
            }
        } else {
            HelloOpResult *res = NULL;
            HRESULT hr = op->lpVtbl->GetResults(op, &res);
            hello_trace("sign: did not complete, GetResults hr=0x%08lX",
                        (unsigned long)hr);
            if (res)
                res->lpVtbl->Release(res);
            ret = KITTY_HELLO_DENIED;    /* timed out = nobody approved */
        }
        op->lpVtbl->Release(op);
    }
    __x_ABI_CWindows_CStorage_CStreams_CIBuffer_Release(challenge);
    return ret;
}

int kitty_hello_kek(unsigned char kek[32], int create_if_missing)
{
    HelloKeyStatics *statics = hello_key_statics();
    HelloKeyCred *cred = NULL;
    HWND host;
    int ret;

    if (!statics)
        return KITTY_HELLO_UNAVAILABLE;

    /* Create and sign both show Hello UI, which needs the same visible
     * host + foreground treatment as the consent prompt (a hidden owner
     * wedges the broker; a background process never gets the UI at all). */
    host = hello_host_create();
    if (!host) {
        __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialManagerStatics_Release(statics);
        return KITTY_HELLO_ERROR;
    }

    ret = hello_key_open(statics, create_if_missing, &cred);
    if (ret == KITTY_HELLO_VERIFIED) {
        unsigned char *sig = NULL;
        UINT32 siglen = 0;
        ret = hello_key_sign(cred, &sig, &siglen);
        if (ret == KITTY_HELLO_VERIFIED) {
            ssh_hash *h = ssh_hash_new(&ssh_sha256);
            put_data(h, sig, siglen);
            ssh_hash_final(h, kek);
        }
        if (sig) {
            smemclr(sig, siglen);
            sfree(sig);
        }
        cred->lpVtbl->Release(cred);
    }

    DestroyWindow(host);
    __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialManagerStatics_Release(statics);
    return ret;
}

/* ====================================================================
 * Hands-on diagnostics - selftests and the WebAuthn probe modes. Only
 * the test binary defines KITTY_HELLO_DIAG; shipping apps compile none
 * of this. When the WebAuthn-PRF KEK source becomes a product feature,
 * what it needs moves ABOVE this fence rather than the fence moving.
 */
#ifdef KITTY_HELLO_DIAG

int kitty_hello_kek_selftest(char **msg)
{
    return kitty_hello_kek_selftest_ex(0, msg);
}

int kitty_hello_kek_selftest_ex(int nohost, char **msg)
{
    HelloKeyStatics *statics = hello_key_statics();
    HelloKeyCred *cred = NULL;
    HWND host = NULL;
    int ret;

    *msg = NULL;
    if (!statics) {
        *msg = dupstr("WinRT unavailable");
        return KITTY_HELLO_UNAVAILABLE;
    }
    /* The WebAuthn probe proved the transient 1x1 host window is what
     * breaks the CREATION UI (the broker inherits the foreground window,
     * and a synthetic barely-there popup poisons it). nohost skips the
     * trick so the caller's real foreground window rules. */
    if (!nohost) {
        host = hello_host_create();
        if (!host) {
            __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialManagerStatics_Release(statics);
            *msg = dupstr("no host window");
            return KITTY_HELLO_ERROR;
        }
    } else {
        hello_trace("selftest: NO host window - foreground stays as-is");
    }

    /*
     * Step 0: is key-credential support even THERE? Creation is gated far
     * harder than the consent verifier (Hello sign-in PIN required;
     * domain-joined machines additionally need Windows Hello for Business
     * policy; elevation can block it too), and attempting it anyway just
     * gets Windows' generic retrying "something went wrong" dialog. Bail
     * out with a real answer instead.
     */
    {
        int sup = kitty_hello_key_available();
        hello_trace("selftest: IsSupported = %d", sup);
        if (sup == 0) {
            *msg = dupstr("KeyCredentialManager reports NOT SUPPORTED for "
                          "this account: Hello sign-in PIN not enrolled, or "
                          "a domain-joined machine without Windows Hello "
                          "for Business policy, or blocked by policy/"
                          "elevation. Key wrapping cannot work here; "
                          "recovery-wrap-only is the fallback");
            DestroyWindow(host);
            __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialManagerStatics_Release(statics);
            return KITTY_HELLO_UNAVAILABLE;
        }
    }

    hello_trace("selftest: opening credential");
    ret = hello_key_open(statics, true, &cred);
    hello_trace("selftest: open result %d", ret);
    if (ret == KITTY_HELLO_VERIFIED) {
        unsigned char *sig1 = NULL, *sig2 = NULL;
        UINT32 len1 = 0, len2 = 0;
        hello_trace("selftest: first sign");
        ret = hello_key_sign(cred, &sig1, &len1);
        hello_trace("selftest: first sign result %d, %u bytes",
                    ret, (unsigned)len1);
        if (ret == KITTY_HELLO_VERIFIED) {
            hello_trace("selftest: second sign");
            ret = hello_key_sign(cred, &sig2, &len2);
            hello_trace("selftest: second sign result %d, %u bytes",
                        ret, (unsigned)len2);
        }
        if (ret == KITTY_HELLO_VERIFIED) {
            if (len1 == len2 && smemeq(sig1, sig2, len1)) {
                *msg = dupprintf("deterministic: two signatures of %u bytes, "
                                 "byte-identical", (unsigned)len1);
            } else {
                *msg = dupprintf("NOT DETERMINISTIC: %u vs %u bytes, %s - "
                                 "this machine cannot use Hello-wrapped keys",
                                 (unsigned)len1, (unsigned)len2,
                                 len1 == len2 ? "contents differ"
                                              : "lengths differ");
                ret = KITTY_HELLO_DENIED;
            }
        }
        if (sig1) { smemclr(sig1, len1); sfree(sig1); }
        if (sig2) { smemclr(sig2, len2); sfree(sig2); }
        cred->lpVtbl->Release(cred);
    }
    if (!*msg)
        *msg = dupstr(ret == KITTY_HELLO_DENIED ? "denied/cancelled"
                                                : "credential unavailable");

    if (host)
        DestroyWindow(host);
    __x_ABI_CWindows_CSecurity_CCredentials_CIKeyCredentialManagerStatics_Release(statics);
    return ret;
}

#endif /* KITTY_HELLO_DIAG (selftests) */

/* ====================================================================
 * WebAuthn / PRF: the PLATFORM authenticator (the passkey machinery,
 * webauthn.dll) as the second - and preferred - Hello-gated KEK source.
 *
 * Why it exists: KeyCredentialManager app-key creation is gated on
 * Windows Hello for Business for on-prem domain accounts (face verified,
 * then Event 360 "provisioning will not be launched" and the broker's
 * retrying generic failure dialog), while the consumer passkey path has
 * no WHfB gate. The CTAP hmac-secret extension returns a stable 32-byte
 * secret per (credential, salt) behind a Hello verification - exactly a
 * KEK. Live-proven deterministic. Two mechanics are load-bearing: the
 * owner HWND must be a REAL window (the consent broker's transient-host
 * trick BREAKS passkey creation), and PRF must be requested as the
 * "hmac-secret" BOOL extension (the WebAuthn-level bEnablePrf flag is
 * ignored by this platform authenticator; do not gate on bPrfEnabled).
 *
 * The types below are transcribed from SDK 10.0.26100 um/webauthn.h
 * (MinGW ships a stripped API-v3 header without the PRF fields, so it is
 * not included; distinct KHW_ names avoid any clash). webauthn.dll is
 * loaded dynamically: no import, and absence = unavailable. Option
 * structs are declared at the CURRENT layout but passed with the LOWEST
 * dwVersion that carries the fields we use (6): the DLL reads only what
 * the declared version implies.
 */

typedef struct KHW_RP_INFO {
    DWORD dwVersion;                   /* 1 */
    PCWSTR pwszId;
    PCWSTR pwszName;
    PCWSTR pwszIcon;
} KHW_RP_INFO;

typedef struct KHW_USER_INFO {
    DWORD dwVersion;                   /* 1 */
    DWORD cbId;
    PBYTE pbId;
    PCWSTR pwszName;
    PCWSTR pwszIcon;
    PCWSTR pwszDisplayName;
} KHW_USER_INFO;

typedef struct KHW_COSE_PARAM {
    DWORD dwVersion;                   /* 1 */
    LPCWSTR pwszCredentialType;        /* L"public-key" */
    LONG lAlg;                         /* -7 = ES256 */
} KHW_COSE_PARAM;

typedef struct KHW_COSE_PARAMS {
    DWORD cCredentialParameters;
    KHW_COSE_PARAM *pCredentialParameters;
} KHW_COSE_PARAMS;

typedef struct KHW_CLIENT_DATA {
    DWORD dwVersion;                   /* 1 */
    DWORD cbClientDataJSON;
    PBYTE pbClientDataJSON;
    LPCWSTR pwszHashAlgId;             /* L"SHA-256" */
} KHW_CLIENT_DATA;

typedef struct KHW_CREDENTIAL {
    DWORD dwVersion;                   /* 1 */
    DWORD cbId;
    PBYTE pbId;
    PCWSTR pwszCredentialType;
} KHW_CREDENTIAL;

typedef struct KHW_CREDENTIALS {
    DWORD cCredentials;
    KHW_CREDENTIAL *pCredentials;
} KHW_CREDENTIALS;

typedef struct KHW_EXTENSION {
    LPCWSTR pwszExtensionIdentifier;
    DWORD cbExtension;
    PVOID pvExtension;
} KHW_EXTENSION;

typedef struct KHW_EXTENSIONS {
    DWORD cExtensions;
    KHW_EXTENSION *pExtensions;
} KHW_EXTENSIONS;

typedef struct KHW_HMAC_SECRET_SALT {
    DWORD cbFirst;
    PBYTE pbFirst;
    DWORD cbSecond;
    PBYTE pbSecond;
} KHW_HMAC_SECRET_SALT;

typedef struct KHW_CRED_WITH_HMAC_SECRET_SALT {
    DWORD cbCredID;
    PBYTE pbCredID;
    KHW_HMAC_SECRET_SALT *pHmacSecretSalt;
} KHW_CRED_WITH_HMAC_SECRET_SALT;

typedef struct KHW_HMAC_SECRET_SALT_VALUES {
    KHW_HMAC_SECRET_SALT *pGlobalHmacSalt;
    DWORD cCredWithHmacSecretSaltList;
    KHW_CRED_WITH_HMAC_SECRET_SALT *pCredWithHmacSecretSaltList;
} KHW_HMAC_SECRET_SALT_VALUES;

#define KHW_ATTACHMENT_PLATFORM        1
#define KHW_UV_REQUIRED                1
#define KHW_UV_PREFERRED               2
#define KHW_ATTESTATION_NONE           1
#define KHW_HMAC_SECRET_VALUES_FLAG    0x00100000
#define KHW_MAKE_OPTS_VERSION_USED     6    /* through bEnablePrf */
#define KHW_ASSERT_OPTS_VERSION_USED   6    /* through pHmacSecretSaltValues */

typedef struct KHW_MAKE_OPTS {
    DWORD dwVersion;
    DWORD dwTimeoutMilliseconds;
    KHW_CREDENTIALS CredentialList;
    KHW_EXTENSIONS Extensions;
    DWORD dwAuthenticatorAttachment;
    BOOL bRequireResidentKey;
    DWORD dwUserVerificationRequirement;
    DWORD dwAttestationConveyancePreference;
    DWORD dwFlags;
    GUID *pCancellationId;                       /* v2 */
    void *pExcludeCredentialList;                /* v3 */
    DWORD dwEnterpriseAttestation;               /* v4 */
    DWORD dwLargeBlobSupport;
    BOOL bPreferResidentKey;
    BOOL bBrowserInPrivateMode;                  /* v5 */
    BOOL bEnablePrf;                             /* v6 */
    void *pLinkedDevice;                         /* v7 */
    DWORD cbJsonExt;
    PBYTE pbJsonExt;
    KHW_HMAC_SECRET_SALT *pPRFGlobalEval;        /* v8 */
    DWORD cCredentialHints;
    LPCWSTR *ppwszCredentialHints;
    BOOL bThirdPartyPayment;
    PCWSTR pwszRemoteWebOrigin;                  /* v9 */
    DWORD cbPublicKeyCredentialCreationOptionsJSON;
    PBYTE pbPublicKeyCredentialCreationOptionsJSON;
    DWORD cbAuthenticatorId;
    PBYTE pbAuthenticatorId;
} KHW_MAKE_OPTS;

typedef struct KHW_ASSERT_OPTS {
    DWORD dwVersion;
    DWORD dwTimeoutMilliseconds;
    KHW_CREDENTIALS CredentialList;
    KHW_EXTENSIONS Extensions;
    DWORD dwAuthenticatorAttachment;
    DWORD dwUserVerificationRequirement;
    DWORD dwFlags;
    PCWSTR pwszU2fAppId;                         /* v2 */
    BOOL *pbU2fAppId;
    GUID *pCancellationId;                       /* v3 */
    void *pAllowCredentialList;                  /* v4 */
    DWORD dwCredLargeBlobOperation;              /* v5 */
    DWORD cbCredLargeBlob;
    PBYTE pbCredLargeBlob;
    KHW_HMAC_SECRET_SALT_VALUES *pHmacSecretSaltValues;  /* v6 */
    BOOL bBrowserInPrivateMode;
    void *pLinkedDevice;                         /* v7 */
    BOOL bAutoFill;
    DWORD cbJsonExt;
    PBYTE pbJsonExt;
    DWORD cCredentialHints;                      /* v8 */
    LPCWSTR *ppwszCredentialHints;
    PCWSTR pwszRemoteWebOrigin;                  /* v9 */
    DWORD cbPublicKeyCredentialRequestOptionsJSON;
    PBYTE pbPublicKeyCredentialRequestOptionsJSON;
    DWORD cbAuthenticatorId;
    PBYTE pbAuthenticatorId;
} KHW_ASSERT_OPTS;

typedef struct KHW_ATTESTATION {          /* output; read-only for us */
    DWORD dwVersion;
    PCWSTR pwszFormatType;
    DWORD cbAuthenticatorData;
    PBYTE pbAuthenticatorData;
    DWORD cbAttestation;
    PBYTE pbAttestation;
    DWORD dwAttestationDecodeType;
    PVOID pvAttestationDecode;
    DWORD cbAttestationObject;
    PBYTE pbAttestationObject;
    DWORD cbCredentialId;
    PBYTE pbCredentialId;
    KHW_EXTENSIONS Extensions;                   /* v2 */
    DWORD dwUsedTransport;                       /* v3 */
    BOOL bEpAtt;                                 /* v4 */
    BOOL bLargeBlobSupported;
    BOOL bResidentKey;
    BOOL bPrfEnabled;                            /* v5 */
    /* v6+: not read by us */
} KHW_ATTESTATION;

typedef struct KHW_ASSERTION {            /* output; read-only for us */
    DWORD dwVersion;
    DWORD cbAuthenticatorData;
    PBYTE pbAuthenticatorData;
    DWORD cbSignature;
    PBYTE pbSignature;
    KHW_CREDENTIAL Credential;
    DWORD cbUserId;
    PBYTE pbUserId;
    KHW_EXTENSIONS Extensions;                   /* v2 */
    DWORD cbCredLargeBlob;
    PBYTE pbCredLargeBlob;
    DWORD dwCredLargeBlobStatus;
    KHW_HMAC_SECRET_SALT *pHmacSecret;           /* v3 */
    /* v4+: not read by us */
} KHW_ASSERTION;

typedef struct KHW_GET_CREDS_OPTS {
    DWORD dwVersion;                   /* 1 */
    PCWSTR pwszRpId;                   /* NULL = all */
    BOOL bBrowserInPrivateMode;
} KHW_GET_CREDS_OPTS;

typedef struct KHW_CRED_DETAILS {     /* output; read-only for us */
    DWORD dwVersion;
    DWORD cbCredentialID;
    PBYTE pbCredentialID;
    KHW_RP_INFO *pRpInformation;
    KHW_USER_INFO *pUserInformation;
    BOOL bRemovable;
    BOOL bBackedUp;                    /* v2 */
    PCWSTR pwszAuthenticatorName;      /* v3 */
    DWORD cbAuthenticatorLogo;
    PBYTE pbAuthenticatorLogo;
    BOOL bThirdPartyPayment;
    DWORD dwTransports;                /* v4 */
} KHW_CRED_DETAILS;

typedef struct KHW_CRED_DETAILS_LIST {
    DWORD cCredentialDetails;
    KHW_CRED_DETAILS **ppCredentialDetails;
} KHW_CRED_DETAILS_LIST;

typedef DWORD (WINAPI *pWebAuthNGetApiVersionNumber_t)(void);
typedef HRESULT (WINAPI *pWebAuthNMakeCredential_t)(
    HWND, const KHW_RP_INFO *, const KHW_USER_INFO *,
    const KHW_COSE_PARAMS *, const KHW_CLIENT_DATA *,
    const KHW_MAKE_OPTS *, KHW_ATTESTATION **);
typedef HRESULT (WINAPI *pWebAuthNGetAssertion_t)(
    HWND, LPCWSTR, const KHW_CLIENT_DATA *, const KHW_ASSERT_OPTS *,
    KHW_ASSERTION **);
typedef void (WINAPI *pWebAuthNFreeAttestation_t)(KHW_ATTESTATION *);
typedef void (WINAPI *pWebAuthNFreeAssertion_t)(KHW_ASSERTION *);
typedef HRESULT (WINAPI *pWebAuthNDeleteCred_t)(DWORD, const BYTE *);
typedef PCWSTR (WINAPI *pWebAuthNGetErrorName_t)(HRESULT);

static const WCHAR KHW_RP_ID[] = KITTY_HELLO_RP_ID;

/* One Hello-gated PRF assertion for the given raw 32-byte salt against
 * the given credential id; secret_out gets the 32-byte result. */
static HRESULT khw_prf_assert(pWebAuthNGetAssertion_t fnGetAssertion,
                              pWebAuthNFreeAssertion_t fnFreeAssertion,
                              HWND host, const WCHAR *rp_id, DWORD uv,
                              BYTE *credid, DWORD credidlen,
                              const unsigned char salt[32],
                              unsigned char secret_out[32])
{
    static const char cdata[] =
        "{\"type\":\"webauthn.get\",\"challenge\":\"a2l0dHktcHJvYmU\","
        "\"origin\":\"https://kitty.kapper.net\"}";
    KHW_CLIENT_DATA cd;
    KHW_CREDENTIAL cred;
    KHW_HMAC_SECRET_SALT gsalt;
    KHW_HMAC_SECRET_SALT_VALUES saltvals;
    KHW_ASSERT_OPTS opts;
    KHW_ASSERTION *asrt = NULL;
    HRESULT hr;

    memset(&cd, 0, sizeof(cd));
    cd.dwVersion = 1;
    cd.cbClientDataJSON = (DWORD)(sizeof(cdata) - 1);
    cd.pbClientDataJSON = (PBYTE)cdata;
    cd.pwszHashAlgId = L"SHA-256";

    memset(&cred, 0, sizeof(cred));
    cred.dwVersion = 1;
    cred.cbId = credidlen;
    cred.pbId = credid;
    cred.pwszCredentialType = L"public-key";

    memset(&gsalt, 0, sizeof(gsalt));
    gsalt.cbFirst = 32;
    gsalt.pbFirst = (PBYTE)salt;

    memset(&saltvals, 0, sizeof(saltvals));
    saltvals.pGlobalHmacSalt = &gsalt;

    memset(&opts, 0, sizeof(opts));
    opts.dwVersion = KHW_ASSERT_OPTS_VERSION_USED;
    opts.dwTimeoutMilliseconds = 120000;
    opts.CredentialList.cCredentials = 1;
    opts.CredentialList.pCredentials = &cred;
    opts.dwAuthenticatorAttachment = KHW_ATTACHMENT_PLATFORM;
    opts.dwUserVerificationRequirement = uv;
    opts.dwFlags = KHW_HMAC_SECRET_VALUES_FLAG;   /* salts are RAW */
    opts.pHmacSecretSaltValues = &saltvals;

    hr = fnGetAssertion(host, rp_id, &cd, &opts, &asrt);
    if (SUCCEEDED(hr) && asrt) {
        if (asrt->dwVersion >= 3 && asrt->pHmacSecret &&
            asrt->pHmacSecret->cbFirst == 32 && asrt->pHmacSecret->pbFirst) {
            memcpy(secret_out, asrt->pHmacSecret->pbFirst, 32);
        } else {
            hello_trace("prf assert: no hmac-secret in assertion "
                        "(version %lu)", (unsigned long)asrt->dwVersion);
            hr = E_FAIL;
        }
        /* the PRF output is the key file's unlock secret: cleared in
         * webauthn.dll's buffer too, WebAuthNFreeAssertion frees only */
        if (asrt->dwVersion >= 3 && asrt->pHmacSecret) {
            if (asrt->pHmacSecret->pbFirst)
                smemclr(asrt->pHmacSecret->pbFirst,
                        asrt->pHmacSecret->cbFirst);
            if (asrt->pHmacSecret->pbSecond)
                smemclr(asrt->pHmacSecret->pbSecond,
                        asrt->pHmacSecret->cbSecond);
        }
        fnFreeAssertion(asrt);
    }
    return hr;
}

/* The webauthn.dll product surface, loaded once. apiver >= 6 is the
 * PRF-capable API generation; anything less = unavailable. */
typedef HRESULT (WINAPI *pWebAuthNIsUVPAA_t)(BOOL *);
typedef HRESULT (WINAPI *pWebAuthNGetList_t)(const KHW_GET_CREDS_OPTS *,
                                             KHW_CRED_DETAILS_LIST **);
typedef void (WINAPI *pWebAuthNFreeList_t)(KHW_CRED_DETAILS_LIST *);
typedef struct khw_api {
    int state;                       /* 0 untried, 1 ok, -1 unusable */
    DWORD apiver;
    pWebAuthNMakeCredential_t MakeCredential;
    pWebAuthNGetAssertion_t GetAssertion;
    pWebAuthNFreeAttestation_t FreeAttestation;
    pWebAuthNFreeAssertion_t FreeAssertion;
    pWebAuthNIsUVPAA_t IsUVPAA;
    pWebAuthNGetList_t GetList;              /* optional (apiver 4+) */
    pWebAuthNFreeList_t FreeList;
    pWebAuthNDeleteCred_t DeleteCred;        /* optional */
    pWebAuthNGetErrorName_t ErrorName;       /* optional */
} khw_api;

static khw_api *khw_load(void)
{
    static khw_api api;
    if (api.state == 0) {
        khw_com_keep();     /* before the first webauthn.dll request */
        HMODULE dll = LoadLibraryW(L"webauthn.dll");
        pWebAuthNGetApiVersionNumber_t ver = NULL;
        if (dll) {
            ver = (pWebAuthNGetApiVersionNumber_t)
                kitty_api_from(dll, "webauthn.dll", "WebAuthNGetApiVersionNumber", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
            api.MakeCredential = (pWebAuthNMakeCredential_t)
                kitty_api_from(dll, "webauthn.dll", "WebAuthNAuthenticatorMakeCredential", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
            api.GetAssertion = (pWebAuthNGetAssertion_t)
                kitty_api_from(dll, "webauthn.dll", "WebAuthNAuthenticatorGetAssertion", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
            api.FreeAttestation = (pWebAuthNFreeAttestation_t)
                kitty_api_from(dll, "webauthn.dll", "WebAuthNFreeCredentialAttestation", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
            api.FreeAssertion = (pWebAuthNFreeAssertion_t)
                kitty_api_from(dll, "webauthn.dll", "WebAuthNFreeAssertion", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
            api.IsUVPAA = (pWebAuthNIsUVPAA_t)
                kitty_api_from(dll, "webauthn.dll", "WebAuthNIsUserVerifyingPlatformAuthenticatorAvailable", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
            api.GetList = (pWebAuthNGetList_t)
                kitty_api_from(dll, "webauthn.dll", "WebAuthNGetPlatformCredentialList", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
            api.FreeList = (pWebAuthNFreeList_t)
                kitty_api_from(dll, "webauthn.dll", "WebAuthNFreePlatformCredentialList", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
            api.DeleteCred = (pWebAuthNDeleteCred_t)
                kitty_api_from(dll, "webauthn.dll", "WebAuthNDeletePlatformCredential", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
            api.ErrorName = (pWebAuthNGetErrorName_t)
                kitty_api_from(dll, "webauthn.dll", "WebAuthNGetErrorName", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
        }
        api.apiver = ver ? ver() : 0;
        api.state = (api.MakeCredential && api.GetAssertion &&
                     api.FreeAttestation && api.FreeAssertion &&
                     api.IsUVPAA && api.apiver >= 6) ? 1 : -1;
    }
    return api.state > 0 ? &api : NULL;
}

/* The fixed PRF evaluation salt - versioned by the container marker like
 * the KCM challenge: a future salt change bumps HELLOK1, so old
 * containers are detectably old rather than silently unopenable. */
static const unsigned char KHW_KEK_SALT[32] = {
    'K','i','T','T','Y',' ','P','R','F',' ','K','E','K',' ','s','a',
    'l','t',' ','v','1',0,0,0,0,0,0,0,0,0,0,0
};

int kitty_hello_prf_available(void)
{
    khw_api *api = khw_load();
    BOOL avail = FALSE;
    if (!api)
        return 0;
    if (FAILED(api->IsUVPAA(&avail)))
        return -1;
    return avail ? 1 : 0;
}

/* Find our credential's id in the platform store (no UI), or report it
 * absent. 1 = found (caller sfree), 0 = absent, -1 = unknown. */
/* What the last PRF operation did, for the apps' audit lines: stage and
 * HRESULT, no secrets. Product-level (not diag) because "denied" alone
 * cannot distinguish a refused face from a missing credential. */
static char khw_detail[128] = "";
static void khw_set_detail(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(khw_detail, sizeof(khw_detail), fmt, ap);
    va_end(ap);
}
const char *kitty_hello_last_detail(void)
{
    return khw_detail;
}

static int khw_find_credential(khw_api *api, unsigned char **credid_out,
                               size_t *credidlen_out)
{
    KHW_GET_CREDS_OPTS opts;
    KHW_CRED_DETAILS_LIST *list = NULL;
    HRESULT hr;
    int ret = 0;

    *credid_out = NULL;
    if (!api->GetList || !api->FreeList)
        return -1;
    memset(&opts, 0, sizeof(opts));
    opts.dwVersion = 1;
    opts.pwszRpId = KHW_RP_ID;
    hr = api->GetList(&opts, &list);
    if (hr == (HRESULT)0x80090011 /* NTE_NOT_FOUND */)
        return 0;
    if (FAILED(hr))
        return -1;
    if (list) {
        DWORD i;
        for (i = 0; i < list->cCredentialDetails && !*credid_out; i++) {
            KHW_CRED_DETAILS *d = list->ppCredentialDetails[i];
            if (d && d->cbCredentialID > 0) {
                *credid_out = snewn(d->cbCredentialID, unsigned char);
                memcpy(*credid_out, d->pbCredentialID, d->cbCredentialID);
                *credidlen_out = d->cbCredentialID;
                ret = 1;
            }
        }
        api->FreeList(list);
    }
    return ret;
}

/*
 * Every WebAuthn call runs on a dedicated worker thread while the calling
 * (UI) thread keeps pumping messages. The live-proven case - the test
 * binary - calls from a plain thread that owns no windows and runs no
 * dialog loop; the agent's UI thread, calling from inside a modal
 * dialog with its key list disabled, got NTE_DEVICE_NOT_FOUND from the
 * SAME assertion three times, whatever owner window it
 * passed. The owner handed to the platform is the real foreground
 * window captured on the UI thread, exactly as the passing test does.
 */
struct khw_job {
    void (*fn)(void *arg);
    void *arg;
};

/* The thread owns its job record: a caller that stops waiting
 * (limit_ms below) never touches it again. */
static DWORD WINAPI khw_job_thread(LPVOID p)
{
    struct khw_job *j = (struct khw_job *)p;
    j->fn(j->arg);
    sfree(j);
    return 0;
}

static bool khw_busy = false;

/* KiTTY: set on a thread that is not the UI's - the terminal unlocks a key
 * file on a worker of its own (kitty_hello_terminal.c), so the session runs
 * on. There the WebAuthn call runs right here: that thread is the plain one
 * the platform wants, and the pump below - the main loop's events, the
 * callbacks - belongs to the UI thread alone. */
static THREADLOCAL bool khw_on_worker = false;
void kitty_hello_on_worker(void)
{
    khw_on_worker = true;
}

/* KHW_RAN: fn ran to its end. KHW_BUSY: not started. KHW_ABANDONED:
 * limit_ms ran out first - fn runs on alone and must own everything it
 * touches (khw_sk_job). limit_ms INFINITE: no limit. */
#define KHW_RAN        1
#define KHW_BUSY       0
#define KHW_ABANDONED -1
static int khw_run_on_thread(void (*fn)(void *), void *arg, HWND caller,
                             DWORD limit_ms)
{
    struct khw_job *j;
    HANDLE h;
    bool disabled = false;
    int ret = KHW_RAN;
    DWORD start = GetTickCount();
    if (khw_on_worker) {
        if (caller && IsWindow(caller) && IsWindowEnabled(caller)) {
            EnableWindow(caller, FALSE);
            disabled = true;
        }
        fn(arg);
        if (disabled)
            EnableWindow(caller, TRUE);
        return KHW_RAN;
    }
    if (khw_busy)
        return KHW_BUSY;       /* no re-entry from the pumped messages */
    j = snew(struct khw_job);
    j->fn = fn;
    j->arg = arg;
    h = CreateThread(NULL, 0, khw_job_thread, j, 0, NULL);
    if (!h) {
        sfree(j);
        return KHW_BUSY;
    }
    khw_busy = true;
    /* The pump below dispatches to the caller's windows while their own
     * modal loop is suspended underneath - their buttons would be live
     * mid-operation. Disable the caller for the duration, as a modal
     * dialog would. */
    if (caller && IsWindow(caller) && IsWindowEnabled(caller)) {
        EnableWindow(caller, FALSE);
        disabled = true;
    }
    /* This nested wait must serve everything the app's REAL main loop
     * serves - window messages, the toplevel callbacks AND the handle
     * waits (named-pipe accepts arrive as handle events). Pumping only
     * window messages left the agent's pipe refusing clients (one busy
     * instance, never turned over) for as long as a Hello prompt was
     * open: every ssh/git call hung. Measured:
     * ERROR_PIPE_BUSY at 2/6/15 s into an unanswered startup prompt. */
    for (;;) {
        HandleWaitList *hwl = get_handle_wait_list();
        HANDLE waits[MAXIMUM_WAIT_OBJECTS];
        int nw = hwl->nhandles;
        DWORD w, wait = INFINITE;
        MSG msg;
        bool worker_done;
        if (limit_ms != INFINITE) {
            DWORD spent = GetTickCount() - start;
            wait = spent < limit_ms ? limit_ms - spent : 0;
        }
        memcpy(waits, hwl->handles, nw * sizeof(HANDLE));
        waits[nw] = h;
        w = MsgWaitForMultipleObjects(nw + 1, waits, FALSE,
                                      toplevel_callback_pending() ? 0 : wait,
                                      QS_ALLINPUT);
        if ((unsigned)(w - WAIT_OBJECT_0) < (unsigned)nw)
            handle_wait_activate(hwl, w - WAIT_OBJECT_0);
        worker_done = (w == WAIT_OBJECT_0 + (DWORD)nw);
        handle_wait_list_free(hwl);
        if (worker_done)
            break;
        if (limit_ms != INFINITE && GetTickCount() - start >= limit_ms &&
            WaitForSingleObject(h, 0) == WAIT_TIMEOUT) {
            ret = KHW_ABANDONED;
            break;
        }
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
        run_toplevel_callbacks();
    }
    if (disabled)
        EnableWindow(caller, TRUE);
    khw_busy = false;
    CloseHandle(h);
    return ret;
}

struct khw_assert_job {
    khw_api *api;
    HWND owner;
    const unsigned char *credid;
    size_t credidlen;
    unsigned char *out;
    HRESULT hr;
};

static void khw_assert_job_run(void *arg)
{
    struct khw_assert_job *a = (struct khw_assert_job *)arg;
    a->hr = khw_prf_assert(a->api->GetAssertion, a->api->FreeAssertion,
                           a->owner, KHW_RP_ID, KHW_UV_REQUIRED,
                           (BYTE *)a->credid, (DWORD)a->credidlen,
                           KHW_KEK_SALT, a->out);
}

/*
 * Get the id of the KiTTY PRF credential, creating it (one Hello prompt
 * plus Windows' save flow) only when absent AND requested. The
 * find-first order is load-bearing: MakeCredential with the same RP and
 * user id REPLACES an existing credential, which would orphan every
 * secret already wrapped under it - the same data-loss trap as
 * ReplaceExisting on the KCM side, avoided the same way.
 * owner must be a REAL window (the caller's); a synthetic host window
 * breaks the save flow. Returns a KITTY_HELLO_* code; on VERIFIED,
 * credid_out is filled (caller sfree).
 */
int kitty_hello_prf_credential(HWND owner, int create_if_missing,
                               unsigned char **credid_out,
                               size_t *credidlen_out)
{
    khw_api *api = khw_load();
    static const char cdata[] =
        "{\"type\":\"webauthn.create\",\"challenge\":\"a2l0dHkta2V5cw\","
        "\"origin\":\"https://kapper.net\"}";
    KHW_RP_INFO rp;
    KHW_USER_INFO user;
    KHW_COSE_PARAM alg;
    KHW_COSE_PARAMS algs;
    KHW_CLIENT_DATA cd;
    KHW_MAKE_OPTS mkopts;
    KHW_ATTESTATION *att = NULL;
    static BOOL hmac_on = TRUE;
    static KHW_EXTENSION hmac_ext = {
        L"hmac-secret", sizeof(BOOL), &hmac_on
    };
    static BYTE uid[] = "kitty.hello.keys";
    HRESULT hr;
    int found;
    int ret = KITTY_HELLO_ERROR;

    *credid_out = NULL;
    if (!api)
        return KITTY_HELLO_UNAVAILABLE;

    found = khw_find_credential(api, credid_out, credidlen_out);
    khw_set_detail("prf find=%d", found);
    if (found == 1)
        return KITTY_HELLO_VERIFIED;
    if (!create_if_missing)
        return KITTY_HELLO_UNAVAILABLE;

    memset(&rp, 0, sizeof(rp));
    rp.dwVersion = 1;
    rp.pwszId = KHW_RP_ID;
    rp.pwszName = L"KiTTY++";

    memset(&user, 0, sizeof(user));
    user.dwVersion = 1;
    user.cbId = (DWORD)(sizeof(uid) - 1);
    user.pbId = uid;
    user.pwszName = L"KiTTY++ key protection";
    user.pwszDisplayName = L"KiTTY++ key protection";

    memset(&alg, 0, sizeof(alg));
    alg.dwVersion = 1;
    alg.pwszCredentialType = L"public-key";
    alg.lAlg = -7;                       /* ES256; irrelevant to PRF */
    algs.cCredentialParameters = 1;
    algs.pCredentialParameters = &alg;

    memset(&cd, 0, sizeof(cd));
    cd.dwVersion = 1;
    cd.cbClientDataJSON = (DWORD)(sizeof(cdata) - 1);
    cd.pbClientDataJSON = (PBYTE)cdata;
    cd.pwszHashAlgId = L"SHA-256";

    memset(&mkopts, 0, sizeof(mkopts));
    mkopts.dwVersion = KHW_MAKE_OPTS_VERSION_USED;
    mkopts.dwTimeoutMilliseconds = 120000;
    mkopts.dwAuthenticatorAttachment = KHW_ATTACHMENT_PLATFORM;
    mkopts.dwUserVerificationRequirement = KHW_UV_REQUIRED;
    mkopts.dwAttestationConveyancePreference = KHW_ATTESTATION_NONE;
    mkopts.bPreferResidentKey = TRUE;
    mkopts.Extensions.cExtensions = 1;
    mkopts.Extensions.pExtensions = &hmac_ext;

    {
        /* Direct call on THIS thread (a worker gets RPC_E_WRONG_THREAD);
         * the anchor window pumps on its own thread meanwhile. When the
         * caller's own visible window is on some OTHER live thread it
         * would also do, but one shape for every case is simpler and it
         * is the proven one. */
        struct khw_anchor anchor;
        khw_anchor_start(&anchor);
        hr = api->MakeCredential(anchor.hwnd ? anchor.hwnd : owner,
                                 &rp, &user, &algs, &cd, &mkopts, &att);
        if (anchor.hwnd)
            owner = anchor.hwnd;   /* for the detail line */
        khw_anchor_stop(&anchor);
    }
    hello_trace("prf create: hr=0x%08lX", (unsigned long)hr);
    khw_set_detail("prf find=%d create hr=0x%08lX owner=%p", found,
                   (unsigned long)hr, (void *)owner);
    if (SUCCEEDED(hr) && att) {
        if (att->cbCredentialId > 0) {
            *credidlen_out = att->cbCredentialId;
            *credid_out = snewn(*credidlen_out, unsigned char);
            memcpy(*credid_out, att->pbCredentialId, *credidlen_out);
            ret = KITTY_HELLO_VERIFIED;
        }
        api->FreeAttestation(att);
    } else {
        ret = (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED) ||
               hr == (HRESULT)0x80090036 /* NTE_DEVICE_NOT_FOUND: how a
                                          * cancelled save flow reports */)
              ? KITTY_HELLO_DENIED : KITTY_HELLO_ERROR;
    }
    return ret;
}

/*
 * The KEK cache: the PRF KEK is the same for every key (one credential,
 * fixed salt), so one Hello gesture can serve a whole BATCH of unlocks
 * and, when the app allows a TTL, quick successive ones. The KEK is held
 * CryptProtectMemory'd; expiry is checked lazily on use and the app is
 * expected to call kitty_hello_cache_wipe() from a timer for hygiene.
 * TTL 0 = batch-only (the cache dies when the last batch ends).
 */
typedef BOOL (WINAPI *pCryptMem_t)(LPVOID, DWORD, DWORD);
static struct {
    unsigned char kek[32];       /* protected in place while resident */
    unsigned char credid_hash[32];
    int valid;
    int protected_ok;
    int batch_depth;
    int ttl_seconds;
    ULONGLONG expiry;            /* kitty_tick_count64() deadline; 0 = none */
    pCryptMem_t protect, unprotect;
    int fns_loaded;
} khw_kekcache;
static int khw_last_cached = 0;

static void khw_kekcache_fns(void)
{
    if (!khw_kekcache.fns_loaded) {
        HMODULE m = LoadLibraryW(L"crypt32.dll");
        khw_kekcache.fns_loaded = 1;
        if (m) {
            khw_kekcache.protect = (pCryptMem_t)
                kitty_api_from(m, "crypt32.dll", "CryptProtectMemory", KITTY_API_OPTIONAL,
                                  "keeping secrets encrypted in memory");
            khw_kekcache.unprotect = (pCryptMem_t)
                kitty_api_from(m, "crypt32.dll", "CryptUnprotectMemory", KITTY_API_OPTIONAL,
                                  "keeping secrets encrypted in memory");
        }
    }
}

static void khw_credid_hash(const unsigned char *credid, size_t credidlen,
                            unsigned char out[32])
{
    ssh_hash *h = ssh_hash_new(&ssh_sha256);
    put_data(h, credid, credidlen);
    ssh_hash_final(h, out);
}

void kitty_hello_cache_wipe(void)
{
    smemclr(khw_kekcache.kek, sizeof(khw_kekcache.kek));
    smemclr(khw_kekcache.credid_hash, sizeof(khw_kekcache.credid_hash));
    khw_kekcache.valid = 0;
    khw_kekcache.expiry = 0;
}

void kitty_hello_cache_ttl_set(int seconds)
{
    if (seconds < 0)
        seconds = 0;
    /* A cached KEK carries the OLD deadline; a changed policy must apply
     * NOW, not at the next gesture - measured: TTL set to 0 and the next
     * unlock was still served silently from the old 60 s entry. */
    if (seconds != khw_kekcache.ttl_seconds)
        kitty_hello_cache_wipe();
    khw_kekcache.ttl_seconds = seconds;
}

void kitty_hello_batch_begin(void)
{
    khw_kekcache.batch_depth++;
}

void kitty_hello_batch_end(void)
{
    if (khw_kekcache.batch_depth > 0)
        khw_kekcache.batch_depth--;
    if (khw_kekcache.batch_depth == 0 && khw_kekcache.ttl_seconds == 0)
        kitty_hello_cache_wipe();
}

int kitty_hello_last_was_cached(void)
{
    return khw_last_cached;
}

static int khw_kekcache_get(const unsigned char *credid, size_t credidlen,
                            unsigned char kek[32])
{
    unsigned char h[32];
    if (!khw_kekcache.valid)
        return 0;
    if (khw_kekcache.batch_depth == 0 &&
        (khw_kekcache.expiry == 0 ||
         kitty_tick_count64() > khw_kekcache.expiry)) {
        kitty_hello_cache_wipe();
        return 0;
    }
    khw_credid_hash(credid, credidlen, h);
    if (memcmp(h, khw_kekcache.credid_hash, 32) != 0)
        return 0;
    memcpy(kek, khw_kekcache.kek, 32);
    if (khw_kekcache.protected_ok && khw_kekcache.unprotect)
        khw_kekcache.unprotect(kek, 32, 0 /* SAME_PROCESS */);
    return 1;
}

static void khw_kekcache_put(const unsigned char *credid, size_t credidlen,
                             const unsigned char kek[32])
{
    kitty_hello_cache_wipe();
    khw_kekcache_fns();
    memcpy(khw_kekcache.kek, kek, 32);
    khw_kekcache.protected_ok = 0;
    if (khw_kekcache.protect &&
        khw_kekcache.protect(khw_kekcache.kek, 32, 0 /* SAME_PROCESS */))
        khw_kekcache.protected_ok = 1;
    khw_credid_hash(credid, credidlen, khw_kekcache.credid_hash);
    khw_kekcache.expiry = khw_kekcache.ttl_seconds > 0 ?
        kitty_tick_count64() + (ULONGLONG)khw_kekcache.ttl_seconds * 1000 : 0;
    khw_kekcache.valid = 1;
}

/* Derive the PRF KEK for the given credential - one Hello prompt, unless
 * the cache still holds this credential's KEK (a batch in progress, or
 * within the app's TTL). KEK = SHA-256(hmac-secret output), mirroring
 * the KCM side's KEK = SHA-256(signature). */
int kitty_hello_prf_kek(HWND owner, const unsigned char *credid,
                        size_t credidlen, unsigned char kek[32])
{
    khw_api *api = khw_load();
    unsigned char prf_out[32];
    HRESULT hr;

    if (!khw_detail[0] || strstr(khw_detail, "assert"))
        khw_detail[0] = '\0';   /* a fresh operation: start its line clean */

    if (!api)
        return KITTY_HELLO_UNAVAILABLE;
    khw_last_cached = 0;
    if (khw_kekcache_get(credid, credidlen, prf_out)) {
        ssh_hash *h = ssh_hash_new(&ssh_sha256);
        put_data(h, prf_out, sizeof(prf_out));
        ssh_hash_final(h, kek);
        smemclr(prf_out, sizeof(prf_out));
        khw_last_cached = 1;
        khw_set_detail("kek=cached");
        return KITTY_HELLO_VERIFIED;
    }
    {
        struct khw_assert_job a;
        HWND host = khw_owner_usable(owner) ? NULL : khw_host_create();
        memset(&a, 0, sizeof(a));
        a.api = api; a.owner = host ? host : owner;
        a.credid = credid; a.credidlen = credidlen; a.out = prf_out;
        a.hr = E_FAIL;
        if (khw_run_on_thread(khw_assert_job_run, &a, owner, INFINITE) !=
            KHW_RAN)
            a.hr = E_FAIL;
        hr = a.hr;
        owner = a.owner;   /* for the detail line */
        khw_host_destroy(host);
    }
    hello_trace("prf kek: assert hr=0x%08lX", (unsigned long)hr);
    {
        char prev[sizeof(khw_detail)];
        snprintf(prev, sizeof(prev), "%s", khw_detail);   /* no overlap */
        khw_set_detail("%s; assert hr=0x%08lX owner=%p", prev,
                       (unsigned long)hr, (void *)owner);
    }
    if (SUCCEEDED(hr)) {
        ssh_hash *h = ssh_hash_new(&ssh_sha256);
        khw_kekcache_put(credid, credidlen, prf_out);
        put_data(h, prf_out, sizeof(prf_out));
        ssh_hash_final(h, kek);
        smemclr(prf_out, sizeof(prf_out));
        return KITTY_HELLO_VERIFIED;
    }
    smemclr(prf_out, sizeof(prf_out));
    return (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED) ||
            hr == (HRESULT)0x80090036)
           ? KITTY_HELLO_DENIED : KITTY_HELLO_ERROR;
}

#ifdef KITTY_HELLO_DIAG

/* Enumerate the credentials that actually live in the PLATFORM (NGC)
 * store - no UI, no Hello prompt. Diagnostic: distinguishes "passkeys
 * work in the browser" from "passkeys are created in Windows' own
 * store", which are different claims when third-party passkey provider
 * plugins or phone-stored passkeys are in play. */
int kitty_hello_webauthn_list(char **out)
{
    typedef HRESULT (WINAPI *pGetList_t)(const KHW_GET_CREDS_OPTS *,
                                         KHW_CRED_DETAILS_LIST **);
    typedef void (WINAPI *pFreeList_t)(KHW_CRED_DETAILS_LIST *);
    HMODULE dll;
    pGetList_t fnGetList;
    pFreeList_t fnFreeList;
    KHW_GET_CREDS_OPTS opts;
    KHW_CRED_DETAILS_LIST *list = NULL;
    HRESULT hr;
    strbuf *sb;

    *out = NULL;
    dll = LoadLibraryW(L"webauthn.dll");
    if (!dll) {
        *out = dupstr("webauthn.dll not present");
        return -1;
    }
    fnGetList = (pGetList_t)
        kitty_api_from(dll, "webauthn.dll", "WebAuthNGetPlatformCredentialList", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
    fnFreeList = (pFreeList_t)
        kitty_api_from(dll, "webauthn.dll", "WebAuthNFreePlatformCredentialList", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
    if (!fnGetList || !fnFreeList) {
        *out = dupstr("platform credential list API unavailable");
        return -1;
    }

    memset(&opts, 0, sizeof(opts));
    opts.dwVersion = 1;                /* all RPs */
    hr = fnGetList(&opts, &list);
    if (hr == (HRESULT)0x80090011 /* NTE_NOT_FOUND */ ||
        (SUCCEEDED(hr) && (!list || list->cCredentialDetails == 0))) {
        if (list) fnFreeList(list);
        *out = dupstr("the platform (NGC) store holds NO credentials");
        return 0;
    }
    if (FAILED(hr)) {
        *out = dupprintf("WebAuthNGetPlatformCredentialList failed: "
                         "0x%08lX", (unsigned long)hr);
        return -1;
    }

    sb = strbuf_new();
    put_fmt(sb, "%lu platform credential(s):\n",
            (unsigned long)list->cCredentialDetails);
    {
        DWORD i;
        for (i = 0; i < list->cCredentialDetails; i++) {
            KHW_CRED_DETAILS *d = list->ppCredentialDetails[i];
            if (!d) continue;
            put_fmt(sb, "  rp=%ls (%ls)  user=%ls  authenticator=%ls  "
                    "removable=%d backedup=%d\n",
                    d->pRpInformation ? d->pRpInformation->pwszId : L"?",
                    d->pRpInformation ? d->pRpInformation->pwszName : L"?",
                    d->pUserInformation ? d->pUserInformation->pwszName
                                        : L"?",
                    d->dwVersion >= 3 && d->pwszAuthenticatorName
                        ? d->pwszAuthenticatorName : L"?",
                    (int)d->bRemovable,
                    d->dwVersion >= 2 ? (int)d->bBackedUp : -1);
        }
    }
    fnFreeList(list);
    *out = strbuf_to_str(sb);
    return (int)1;
}

int kitty_hello_webauthn_probe_ex(const WCHAR *rp_id, int prf_mode,
                                  int flags, char **msg)
{
    HMODULE dll;
    pWebAuthNGetApiVersionNumber_t fnVer;
    pWebAuthNMakeCredential_t fnMake;
    pWebAuthNGetAssertion_t fnGetAssertion;
    pWebAuthNFreeAttestation_t fnFreeAtt;
    pWebAuthNFreeAssertion_t fnFreeAssertion;
    pWebAuthNDeleteCred_t fnDelete;
    pWebAuthNGetErrorName_t fnErrName;
    DWORD apiver;
    HWND host;
    int ret = KITTY_HELLO_ERROR;

    static const char cdata[] =
        "{\"type\":\"webauthn.create\",\"challenge\":\"a2l0dHktcHJvYmU\","
        "\"origin\":\"https://kitty.kapper.net\"}";
    static const unsigned char salt[32] = {
        'K','i','T','T','Y',' ','P','R','F',' ','K','E','K',' ','s','a',
        'l','t',' ','v','1',0,0,0,0,0,0,0,0,0,0,0
    };

    *msg = NULL;
    dll = LoadLibraryW(L"webauthn.dll");
    if (!dll) {
        *msg = dupstr("webauthn.dll not present");
        return KITTY_HELLO_UNAVAILABLE;
    }
    fnVer = (pWebAuthNGetApiVersionNumber_t)
        kitty_api_from(dll, "webauthn.dll", "WebAuthNGetApiVersionNumber", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
    fnMake = (pWebAuthNMakeCredential_t)
        kitty_api_from(dll, "webauthn.dll", "WebAuthNAuthenticatorMakeCredential", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
    fnGetAssertion = (pWebAuthNGetAssertion_t)
        kitty_api_from(dll, "webauthn.dll", "WebAuthNAuthenticatorGetAssertion", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
    fnFreeAtt = (pWebAuthNFreeAttestation_t)
        kitty_api_from(dll, "webauthn.dll", "WebAuthNFreeCredentialAttestation", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
    fnFreeAssertion = (pWebAuthNFreeAssertion_t)
        kitty_api_from(dll, "webauthn.dll", "WebAuthNFreeAssertion", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
    fnDelete = (pWebAuthNDeleteCred_t)
        kitty_api_from(dll, "webauthn.dll", "WebAuthNDeletePlatformCredential", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
    fnErrName = (pWebAuthNGetErrorName_t)
        kitty_api_from(dll, "webauthn.dll", "WebAuthNGetErrorName", KITTY_API_OPTIONAL,
                                  KT_CAP_HELLO_KEYS);
    if (!fnVer || !fnMake || !fnGetAssertion || !fnFreeAtt ||
        !fnFreeAssertion) {
        *msg = dupstr("webauthn.dll lacks required exports");
        return KITTY_HELLO_UNAVAILABLE;
    }

    apiver = fnVer();
    hello_trace("webauthn: api version %lu", (unsigned long)apiver);
    if (apiver < 6) {
        *msg = dupprintf("webauthn API version %lu has no PRF support "
                         "(need 6+)", (unsigned long)apiver);
        return KITTY_HELLO_UNAVAILABLE;
    }

    {
        bool own_host = true;
        DWORD uv = (flags & KITTY_HELLO_WA_UVPREF) ? KHW_UV_PREFERRED
                                                   : KHW_UV_REQUIRED;
        host = NULL;
        if (flags & KITTY_HELLO_WA_FGWND) {
            host = GetForegroundWindow();
            own_host = false;
            hello_trace("webauthn: owner = real foreground window %p",
                        (void *)host);
        }
        if (!host) {
            host = hello_host_create();
            own_host = true;
        }
        if (!host) {
            *msg = dupstr("no host window");
            return KITTY_HELLO_ERROR;
        }

    {
        KHW_RP_INFO rp;
        KHW_USER_INFO user;
        KHW_COSE_PARAM alg;
        KHW_COSE_PARAMS algs;
        KHW_CLIENT_DATA cd;
        KHW_MAKE_OPTS mkopts;
        KHW_ATTESTATION *att = NULL;
        static BYTE uid[] = "kageant-hello-probe";
        BYTE *credid = NULL;
        DWORD credidlen = 0;
        HRESULT hr;

        memset(&rp, 0, sizeof(rp));
        rp.dwVersion = 1;
        rp.pwszId = rp_id;
        rp.pwszName = L"KiTTY (kageant probe)";

        memset(&user, 0, sizeof(user));
        user.dwVersion = 1;
        user.cbId = (DWORD)(sizeof(uid) - 1);
        user.pbId = uid;
        user.pwszName = L"kageant probe";
        user.pwszDisplayName = L"kageant probe";

        memset(&alg, 0, sizeof(alg));
        alg.dwVersion = 1;
        alg.pwszCredentialType = L"public-key";
        alg.lAlg = -7;                     /* ES256; irrelevant to PRF */
        algs.cCredentialParameters = 1;
        algs.pCredentialParameters = &alg;

        memset(&cd, 0, sizeof(cd));
        cd.dwVersion = 1;
        cd.cbClientDataJSON = (DWORD)(sizeof(cdata) - 1);
        cd.pbClientDataJSON = (PBYTE)cdata;
        cd.pwszHashAlgId = L"SHA-256";

        memset(&mkopts, 0, sizeof(mkopts));
        mkopts.dwVersion = KHW_MAKE_OPTS_VERSION_USED;
        mkopts.dwTimeoutMilliseconds = 120000;
        mkopts.dwAuthenticatorAttachment = KHW_ATTACHMENT_PLATFORM;
        mkopts.dwUserVerificationRequirement = uv;
        /* Match what browsers send. Attestation NONE is load-bearing:
         * with the default (ANY) the platform may attempt full TPM
         * attestation - AIK certificate provisioning - after the
         * gesture, which fails on many corporate networks and surfaces
         * as a retrying generic failure dialog. A discoverable
         * credential likewise mirrors the browser-created passkeys that
         * are known to work. */
        mkopts.dwAttestationConveyancePreference = KHW_ATTESTATION_NONE;
        mkopts.bPreferResidentKey = TRUE;
        if (prf_mode == KITTY_HELLO_PRF_ENABLE) {
            mkopts.bEnablePrf = TRUE;
        } else if (prf_mode == KITTY_HELLO_PRF_HMAC_EXT) {
            /* The CTAP-flavoured spelling: the "hmac-secret" BOOL
             * extension instead of the WebAuthn-level PRF enable. */
            static BOOL hmac_on = TRUE;
            static KHW_EXTENSION ext = {
                L"hmac-secret", sizeof(BOOL), &hmac_on
            };
            mkopts.Extensions.cExtensions = 1;
            mkopts.Extensions.pExtensions = &ext;
        }

        hello_trace("webauthn: MakeCredential starting (Hello prompt "
                    "expected)");
        hr = fnMake(host, &rp, &user, &algs, &cd, &mkopts, &att);
        hello_trace("webauthn: MakeCredential hr=0x%08lX (%ls)",
                    (unsigned long)hr,
                    fnErrName ? fnErrName(hr) : L"?");
        if (SUCCEEDED(hr) && att) {
            hello_trace("webauthn: attestation version %lu, "
                        "prfEnabled=%d, credid %lu bytes",
                        (unsigned long)att->dwVersion,
                        att->dwVersion >= 5 ? (int)att->bPrfEnabled : -1,
                        (unsigned long)att->cbCredentialId);
            if (att->cbCredentialId > 0) {
                credidlen = att->cbCredentialId;
                credid = snewn(credidlen, BYTE);
                memcpy(credid, att->pbCredentialId, credidlen);
            }
            if (prf_mode == KITTY_HELLO_PRF_NONE) {
                *msg = dupstr("creation succeeded WITHOUT any PRF/"
                              "hmac-secret request - if the PRF variants "
                              "fail, the PRF enable itself is what breaks "
                              "creation");
                ret = KITTY_HELLO_UNAVAILABLE;   /* diagnostic only */
            } else if (prf_mode == KITTY_HELLO_PRF_ENABLE &&
                       !(att->dwVersion >= 5 && att->bPrfEnabled)) {
                *msg = dupstr("credential created but the platform "
                              "authenticator did not enable PRF");
                ret = KITTY_HELLO_UNAVAILABLE;
            }
            fnFreeAtt(att);
        } else {
            *msg = dupprintf("MakeCredential failed: 0x%08lX (%ls)",
                             (unsigned long)hr,
                             fnErrName ? fnErrName(hr) : L"?");
            ret = (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED))
                  ? KITTY_HELLO_DENIED : KITTY_HELLO_ERROR;
        }

        if (credid) {
            unsigned char s1[32], s2[32];
            if (!*msg) {   /* no verdict yet: run the PRF assertions */
            hello_trace("webauthn: first PRF assertion (Hello prompt "
                        "expected)");
            hr = khw_prf_assert(fnGetAssertion, fnFreeAssertion, host,
                                rp_id, uv, credid, credidlen, salt, s1);
            hello_trace("webauthn: first assertion hr=0x%08lX",
                        (unsigned long)hr);
            if (SUCCEEDED(hr)) {
                hello_trace("webauthn: second PRF assertion (Hello "
                            "prompt expected)");
                hr = khw_prf_assert(fnGetAssertion, fnFreeAssertion, host,
                                    rp_id, uv, credid, credidlen, salt,
                                    s2);
                hello_trace("webauthn: second assertion hr=0x%08lX",
                            (unsigned long)hr);
            }
            if (SUCCEEDED(hr)) {
                if (smemeq(s1, s2, 32)) {
                    *msg = dupstr("PRF DETERMINISTIC: two Hello-gated "
                                  "assertions returned identical 32-byte "
                                  "secrets - viable as the KEK source");
                    ret = KITTY_HELLO_VERIFIED;
                } else {
                    *msg = dupstr("PRF NOT deterministic: secrets differ "
                                  "- not usable as a KEK");
                    ret = KITTY_HELLO_DENIED;
                }
            } else if (!*msg) {
                *msg = dupprintf("GetAssertion failed: 0x%08lX (%ls)",
                                 (unsigned long)hr,
                                 fnErrName ? fnErrName(hr) : L"?");
                ret = (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED))
                      ? KITTY_HELLO_DENIED : KITTY_HELLO_ERROR;
            }
            smemclr(s1, sizeof(s1));
            smemclr(s2, sizeof(s2));
            }   /* if (!*msg) */

            /* Leave no state behind: the probe credential dies here. */
            if (fnDelete) {
                hr = fnDelete(credidlen, credid);
                hello_trace("webauthn: probe credential deleted, "
                            "hr=0x%08lX", (unsigned long)hr);
            }
            sfree(credid);
        }
    }

        if (own_host)
            DestroyWindow(host);
    }
    if (!*msg)
        *msg = dupstr("probe did not run");
    return ret;
}

#endif /* KITTY_HELLO_DIAG */

int kitty_hello_prf_my_credid(unsigned char **credid_out,
                              size_t *credidlen_out)
{
    khw_api *api = khw_load();
    *credid_out = NULL;
    if (!api)
        return 0;
    return khw_find_credential(api, credid_out, credidlen_out);
}

/*
 * The wrap/unwrap POLICY: PRF where available, KCM as the fallback,
 * otherwise refuse. owner must be the calling
 * app's REAL window. These sit above both KEK sources and the
 * container, so apps need no knowledge of either mechanism.
 */
int kitty_hello_wrap_auto(HWND owner,
                          const unsigned char secret[KITTY_HELLO_SECRET_LEN],
                          const char *recovery_passphrase,
                          char **container_out, int *source_out)
{
    unsigned char kek[32];
    int ret;

    *container_out = NULL;
    if (source_out)
        *source_out = KITTY_HELLO_SOURCE_NONE;

    if (kitty_hello_prf_available() == 1) {
        unsigned char *credid = NULL;
        size_t credidlen = 0;
        ret = kitty_hello_prf_credential(owner, true, &credid, &credidlen);
        if (ret == KITTY_HELLO_VERIFIED) {
            ret = kitty_hello_prf_kek(owner, credid, credidlen, kek);
            if (ret == KITTY_HELLO_VERIFIED) {
                char *tag = kitty_hello_owner_tag();
                *container_out = kitty_hello_container_create_ex(
                    NULL, kek, credid, credidlen, tag, recovery_passphrase,
                    secret);
                sfree(tag);
                smemclr(kek, sizeof(kek));
                if (source_out)
                    *source_out = KITTY_HELLO_SOURCE_PRF;
            }
            smemclr(credid, credidlen);
            sfree(credid);
            if (ret == KITTY_HELLO_VERIFIED)
                return *container_out ? KITTY_HELLO_VERIFIED
                                      : KITTY_HELLO_ERROR;
            return ret;    /* a DENIED prompt is final, not a fallthrough */
        }
        if (ret != KITTY_HELLO_UNAVAILABLE)
            return ret;    /* the PRF layer FAILED: report it, do not
                            * start a second, unrelated prompt sequence
                            * on top */
        /* PRF layer unavailable after all: fall through to KCM. */
    }

    ret = kitty_hello_kek(kek, true);
    if (ret == KITTY_HELLO_VERIFIED) {
        *container_out = kitty_hello_container_create_ex(
            kek, NULL, NULL, 0, NULL, recovery_passphrase, secret);
        smemclr(kek, sizeof(kek));
        if (source_out)
            *source_out = KITTY_HELLO_SOURCE_KCM;
        return *container_out ? KITTY_HELLO_VERIFIED : KITTY_HELLO_ERROR;
    }
    smemclr(kek, sizeof(kek));
    return ret;
}

int kitty_hello_unwrap_auto(HWND owner, const char *container,
                            unsigned char
                                secret_out[KITTY_HELLO_SECRET_LEN])
{
    unsigned char kek[32];
    int ret;

    if (kitty_hello_container_has_prf(container)) {
        /* Only ever assert with a credential this account actually holds:
         * the W fields of other accounts/machines are not ours to try,
         * and asserting a foreign id would just fail noisily. */
        unsigned char *mine = NULL;
        size_t minelen = 0;
        int found = kitty_hello_prf_my_credid(&mine, &minelen);
        if (found == 1 &&
            kitty_hello_container_find_w(container, mine, minelen) >= 0) {
            ret = kitty_hello_prf_kek(owner, mine, minelen, kek);
            smemclr(mine, minelen);
            sfree(mine);
            if (ret == KITTY_HELLO_VERIFIED) {
                ret = (kitty_hello_container_open_prf(container, kek,
                                                      secret_out) == 1)
                      ? KITTY_HELLO_VERIFIED : KITTY_HELLO_ERROR;
            }
            smemclr(kek, sizeof(kek));
            return ret;
        }
        if (found == 1)
            sfree(mine);
        /* No W of ours here: fall through to a KCM wrap if any, else
         * UNAVAILABLE - the caller lists the owners and offers the
         * passphrase doors. */
    }

    if (kitty_hello_container_has_hello(container)) {
        ret = kitty_hello_kek(kek, false);
        if (ret == KITTY_HELLO_VERIFIED) {
            ret = (kitty_hello_container_open_kek(container, kek,
                                                  secret_out) == 1)
                  ? KITTY_HELLO_VERIFIED : KITTY_HELLO_ERROR;
        }
        smemclr(kek, sizeof(kek));
        return ret;
    }

    return KITTY_HELLO_UNAVAILABLE;   /* no door of ours in this container */
}

int kitty_hello_enrol_auto(HWND owner, const char *container,
                           const unsigned char secret[KITTY_HELLO_SECRET_LEN],
                           char **container_out)
{
    unsigned char kek[32];
    unsigned char *credid = NULL;
    size_t credidlen = 0;
    int ret;

    *container_out = NULL;
    if (!kitty_hello_container_valid(container))
        return KITTY_HELLO_ERROR;
    if (kitty_hello_prf_available() != 1)
        return KITTY_HELLO_UNAVAILABLE;   /* enrolment is PRF-only */
    ret = kitty_hello_prf_credential(owner, true, &credid, &credidlen);
    if (ret != KITTY_HELLO_VERIFIED)
        return ret;
    if (kitty_hello_container_find_w(container, credid, credidlen) >= 0) {
        sfree(credid);
        *container_out = dupstr(container);   /* already enrolled */
        return KITTY_HELLO_VERIFIED;
    }
    ret = kitty_hello_prf_kek(owner, credid, credidlen, kek);
    if (ret == KITTY_HELLO_VERIFIED) {
        char *tag = kitty_hello_owner_tag();
        *container_out = kitty_hello_container_append_prf(
            container, kek, credid, credidlen, tag, secret);
        sfree(tag);
        if (!*container_out)
            ret = KITTY_HELLO_ERROR;
    }
    smemclr(kek, sizeof(kek));
    smemclr(credid, credidlen);
    sfree(credid);
    return ret;
}


#include "kitty_sk.h"
#include "kitty_buildlabel.h"   /* the test build's label: the device stand-in */

/* ====================================================================
 * FIDO security keys in SSH (sk-*@openssh.com, crypto/sk-keys.c): one
 * signature from a ROAMING authenticator (a YubiKey) through webauthn.dll,
 * the only way to the device a process without admin rights has from
 * Windows 10 1903 on. The SSH data goes in as the client data itself:
 * Windows hashes it, so the device signs authenticatorData ||
 * SHA256(data) - what PROTOCOL.u2f requires. No extensions are requested,
 * so authenticatorData stays 37 bytes (sk-keys.c checks it). API version
 * 1 is enough. A newer one gets the security-key hint (below).
 */

#define KHW_ATTACHMENT_CROSS_PLATFORM  2
#define KHW_UV_DISCOURAGED             3

/* Security key only: Windows would otherwise offer a chooser - security
 * key, phone (hybrid), Windows Hello - before its prompt. Two settings
 * prevent it. The key to sign with goes in the allow list
 * with the transports of a security key (USB, NFC, BLE, not hybrid, not
 * internal): GetAssertion options version 4, which API version 1 has.
 * And from API version 8 on, the hint "security-key" (options version 8
 * of both calls). Older Windows gets what it can read. */
#define KHW_TRANSPORT_USB              0x00000001
#define KHW_TRANSPORT_NFC              0x00000002
#define KHW_TRANSPORT_BLE              0x00000004
#define KHW_SK_TRANSPORTS (KHW_TRANSPORT_USB | KHW_TRANSPORT_NFC | \
                           KHW_TRANSPORT_BLE)
#define KHW_SK_HINT_API_VERSION        8
static LPCWSTR khw_sk_hints[] = { L"security-key" };

typedef struct KHW_CREDENTIAL_EX {
    DWORD dwVersion;                   /* 1 */
    DWORD cbId;
    PBYTE pbId;
    LPCWSTR pwszCredentialType;
    DWORD dwTransports;                /* 0 = no restriction */
} KHW_CREDENTIAL_EX;

typedef struct KHW_CREDENTIAL_LIST {
    DWORD cCredentials;
    KHW_CREDENTIAL_EX **ppCredentials;
} KHW_CREDENTIAL_LIST;

/* Windows' wait for the device is not always bounded by the timeout it
 * is given (the Sandbox: no prompt at all, the call never returned), so
 * kageant ends it itself: WebAuthNCancelCurrentOperation on the request's
 * cancellation id once its own time is up (both API version 1). */
typedef HRESULT (WINAPI *pWebAuthNGetCancellationId_t)(GUID *);
typedef HRESULT (WINAPI *pWebAuthNCancelCurrentOperation_t)(const GUID *);

typedef struct khw_sk_api {
    int state;                       /* 0 untried, 1 ok, -1 unusable */
    pWebAuthNGetAssertion_t GetAssertion;
    pWebAuthNFreeAssertion_t FreeAssertion;
    pWebAuthNMakeCredential_t MakeCredential;            /* optional */
    pWebAuthNFreeAttestation_t FreeAttestation;          /* optional */
    pWebAuthNGetErrorName_t ErrorName;       /* optional */
    pWebAuthNGetCancellationId_t GetCancellationId;      /* optional */
    pWebAuthNCancelCurrentOperation_t CancelOperation;   /* optional */
    DWORD version;                   /* WebAuthn API version, 0 unknown */
} khw_sk_api;

static khw_sk_api *khw_sk_load(void)
{
    static khw_sk_api api;
    if (api.state == 0) {
        HMODULE dll = LoadLibraryW(L"webauthn.dll");
        if (dll) {
            api.GetAssertion = (pWebAuthNGetAssertion_t)
                kitty_api_from(dll, "webauthn.dll",
                               "WebAuthNAuthenticatorGetAssertion",
                               KITTY_API_OPTIONAL, KT_CAP_SK_KEYS);
            api.FreeAssertion = (pWebAuthNFreeAssertion_t)
                kitty_api_from(dll, "webauthn.dll", "WebAuthNFreeAssertion",
                               KITTY_API_OPTIONAL, KT_CAP_SK_KEYS);
            api.MakeCredential = (pWebAuthNMakeCredential_t)
                kitty_api_from(dll, "webauthn.dll",
                               "WebAuthNAuthenticatorMakeCredential",
                               KITTY_API_OPTIONAL, KT_CAP_SK_KEYS);
            api.FreeAttestation = (pWebAuthNFreeAttestation_t)
                kitty_api_from(dll, "webauthn.dll",
                               "WebAuthNFreeCredentialAttestation",
                               KITTY_API_OPTIONAL, KT_CAP_SK_KEYS);
            api.ErrorName = (pWebAuthNGetErrorName_t)
                kitty_api_from(dll, "webauthn.dll", "WebAuthNGetErrorName",
                               KITTY_API_OPTIONAL, KT_CAP_SK_KEYS);
            api.GetCancellationId = (pWebAuthNGetCancellationId_t)
                kitty_api_from(dll, "webauthn.dll", "WebAuthNGetCancellationId",
                               KITTY_API_OPTIONAL, KT_CAP_SK_KEYS);
            api.CancelOperation = (pWebAuthNCancelCurrentOperation_t)
                kitty_api_from(dll, "webauthn.dll",
                               "WebAuthNCancelCurrentOperation",
                               KITTY_API_OPTIONAL, KT_CAP_SK_KEYS);
            pWebAuthNGetApiVersionNumber_t ver =
                (pWebAuthNGetApiVersionNumber_t)
                kitty_api_from(dll, "webauthn.dll",
                               "WebAuthNGetApiVersionNumber",
                               KITTY_API_OPTIONAL, KT_CAP_SK_KEYS);
            api.version = ver ? ver() : 0;
        }
        api.state = (api.GetAssertion && api.FreeAssertion) ? 1 : -1;
    }
    return api.state > 0 ? &api : NULL;
}

int kitty_sk_timeout_ms = KITTY_SK_TIMEOUT_MS;

int kitty_sk_available(void)
{
    return khw_sk_load() != NULL;
}

/* One request to the device: a signature, or (make) a new key. Heap-owned
 * with copies of everything it reads: when Windows keeps the request open
 * past every cancel, the caller answers anyway (KHW_SK_GRACE_MS) and the
 * worker ends alone. The caller, the worker and the watchdog each hold one
 * reference. */
struct khw_sk_job {
    LONG refs;
    khw_sk_api *api;
    bool make;
    LONG cose_alg;       /* make: ssh_sk_cose_alg() of the key type */
    HWND owner;
    wchar_t *rp_id;
    unsigned char *handle, *data;
    size_t handlelen, datalen;
    DWORD uv;
    HRESULT hr;
    /* sign: authenticatorData, signature. make: authenticatorData,
     * credential id */
    unsigned char *out1, *out2;
    DWORD out1len, out2len;
    GUID cancel_id;
    bool have_cancel;
    HANDLE done;         /* set by the worker when Windows returns */
    DWORD cancel_after;  /* ms before the first cancel */
};

/* What the last request told Windows (the test builds' trace): one
 * request runs at a time. */
static DWORD khw_sk_last_opts, khw_sk_last_hints, khw_sk_last_transports;

/* How long the caller waits for Windows after the first cancel before it
 * answers without the worker. */
#define KHW_SK_GRACE_MS 8000

/* A worker left waiting on Windows blocks nothing: the next request is
 * one of its own with its own cancellation id and the same bound.
 * Windows answers it or refuses it busy while it still holds the old one. */

static void khw_sk_job_release(struct khw_sk_job *a)
{
    if (InterlockedDecrement(&a->refs) != 0)
        return;
    if (a->done)
        CloseHandle(a->done);
    sfree(a->rp_id);
    sfree(a->handle);
    sfree(a->data);
    sfree(a->out1);
    sfree(a->out2);
    sfree(a);
}

/* The watchdog: waits for the request to end (done set) or for the time
 * to run out, then cancels it - again every second, as Windows can let a
 * cancel pass while its prompt is still coming up. */
static DWORD WINAPI khw_sk_watch_thread(LPVOID p)
{
    struct khw_sk_job *a = (struct khw_sk_job *)p;
    DWORD wait = a->cancel_after;
    int tries = 0;
    while (WaitForSingleObject(a->done, wait) == WAIT_TIMEOUT &&
           tries++ < 120) {
        a->api->CancelOperation(&a->cancel_id);
        wait = 1000;
    }
    khw_sk_job_release(a);
    return 0;
}

static unsigned char *khw_memdup(const void *p, size_t len)
{
    unsigned char *d = snewn(len + 1, unsigned char);
    memcpy(d, p, len);
    return d;
}

static HRESULT khw_sk_make_call(struct khw_sk_job *a, KHW_CLIENT_DATA *cd)
{
    static unsigned char uid[32];            /* as ssh-keygen: zeroes */
    KHW_RP_INFO rp;
    KHW_USER_INFO user;
    KHW_COSE_PARAM alg;
    KHW_COSE_PARAMS algs;
    KHW_MAKE_OPTS opts;
    KHW_ATTESTATION *att = NULL;
    HRESULT hr;

    memset(&rp, 0, sizeof(rp));
    rp.dwVersion = 1;
    rp.pwszId = a->rp_id;
    rp.pwszName = a->rp_id;

    memset(&user, 0, sizeof(user));
    user.dwVersion = 1;
    user.cbId = sizeof(uid);
    user.pbId = uid;
    user.pwszName = L"KiTTY++ Key Generator";
    user.pwszDisplayName = L"KiTTY++ Key Generator";

    memset(&alg, 0, sizeof(alg));
    alg.dwVersion = 1;
    alg.pwszCredentialType = L"public-key";
    alg.lAlg = a->cose_alg;
    algs.cCredentialParameters = 1;
    algs.pCredentialParameters = &alg;

    memset(&opts, 0, sizeof(opts));
    opts.dwVersion = a->have_cancel ? 2 : 1;     /* 2: pCancellationId */
    opts.dwTimeoutMilliseconds = (DWORD)kitty_sk_timeout_ms;
    if (a->have_cancel)
        opts.pCancellationId = &a->cancel_id;
    opts.dwAuthenticatorAttachment = KHW_ATTACHMENT_CROSS_PLATFORM;
    opts.bRequireResidentKey = FALSE;
    opts.dwUserVerificationRequirement = a->uv;
    opts.dwAttestationConveyancePreference = KHW_ATTESTATION_NONE;
    if (a->api->version >= KHW_SK_HINT_API_VERSION) {
        opts.dwVersion = 8;                      /* v8: credential hints */
        opts.cCredentialHints = lenof(khw_sk_hints);
        opts.ppwszCredentialHints = khw_sk_hints;
    }
    khw_sk_last_opts = opts.dwVersion;
    khw_sk_last_hints = opts.cCredentialHints;
    khw_sk_last_transports = 0;

    hr = a->api->MakeCredential(a->owner, &rp, &user, &algs, cd, &opts,
                                &att);
    if (SUCCEEDED(hr) && att) {
        a->out1 = khw_memdup(att->pbAuthenticatorData,
                             att->cbAuthenticatorData);
        a->out1len = att->cbAuthenticatorData;
        a->out2 = khw_memdup(att->pbCredentialId, att->cbCredentialId);
        a->out2len = att->cbCredentialId;
        a->api->FreeAttestation(att);
    } else if (SUCCEEDED(hr)) {
        hr = E_FAIL;
    }
    return hr;
}

static HRESULT khw_sk_assert_call(struct khw_sk_job *a, KHW_CLIENT_DATA *cd)
{
    KHW_CREDENTIAL cred;
    KHW_ASSERT_OPTS opts;
    KHW_ASSERTION *asrt = NULL;
    HRESULT hr;

    memset(&cred, 0, sizeof(cred));
    cred.dwVersion = 1;
    cred.cbId = (DWORD)a->handlelen;
    cred.pbId = a->handle;
    cred.pwszCredentialType = L"public-key";

    /* the same key with a security key's transports (see above) */
    KHW_CREDENTIAL_EX credx, *credxp = &credx;
    KHW_CREDENTIAL_LIST allow;
    memset(&credx, 0, sizeof(credx));
    credx.dwVersion = 1;
    credx.cbId = cred.cbId;
    credx.pbId = cred.pbId;
    credx.pwszCredentialType = cred.pwszCredentialType;
    credx.dwTransports = KHW_SK_TRANSPORTS;
    allow.cCredentials = 1;
    allow.ppCredentials = &credxp;

    memset(&opts, 0, sizeof(opts));
    opts.dwVersion = 4;          /* 3: pCancellationId, 4: the allow list */
    opts.dwTimeoutMilliseconds = (DWORD)kitty_sk_timeout_ms;
    if (a->have_cancel)
        opts.pCancellationId = &a->cancel_id;
    opts.CredentialList.cCredentials = 1;        /* ignored beside v4's */
    opts.CredentialList.pCredentials = &cred;
    opts.pAllowCredentialList = &allow;
    opts.dwAuthenticatorAttachment = KHW_ATTACHMENT_CROSS_PLATFORM;
    opts.dwUserVerificationRequirement = a->uv;
    if (a->api->version >= KHW_SK_HINT_API_VERSION) {
        opts.dwVersion = 8;                      /* v8: credential hints */
        opts.cCredentialHints = lenof(khw_sk_hints);
        opts.ppwszCredentialHints = khw_sk_hints;
    }
    khw_sk_last_opts = opts.dwVersion;
    khw_sk_last_hints = opts.cCredentialHints;
    khw_sk_last_transports = credx.dwTransports;

    hr = a->api->GetAssertion(a->owner, a->rp_id, cd, &opts, &asrt);
    if (SUCCEEDED(hr) && asrt) {
        a->out1 = khw_memdup(asrt->pbAuthenticatorData,
                             asrt->cbAuthenticatorData);
        a->out1len = asrt->cbAuthenticatorData;
        a->out2 = khw_memdup(asrt->pbSignature, asrt->cbSignature);
        a->out2len = asrt->cbSignature;
        a->api->FreeAssertion(asrt);
    } else if (SUCCEEDED(hr)) {
        hr = E_FAIL;
    }
    return hr;
}

static void khw_sk_job_run(void *arg)
{
    struct khw_sk_job *a = (struct khw_sk_job *)arg;
    KHW_CLIENT_DATA cd;

    memset(&cd, 0, sizeof(cd));
    cd.dwVersion = 1;
    cd.cbClientDataJSON = (DWORD)a->datalen;
    cd.pbClientDataJSON = a->data;
    cd.pwszHashAlgId = L"SHA-256";

    a->hr = a->make ? khw_sk_make_call(a, &cd) : khw_sk_assert_call(a, &cd);
    if (a->done)
        SetEvent(a->done);
    khw_sk_job_release(a);
}

/* Runs the request a (the caller's reference) on its worker with the
 * watchdog and the bound - or here, on the calling thread (no bound then:
 * Windows' own prompt has Cancel). On success hands out1/out2 over. NULL
 * on success, else the reason, Windows' code in *hr_out. Releases the
 * caller's reference. */
static const char *khw_sk_run(struct khw_sk_job *a, HWND owner, bool here,
                              strbuf *out1, strbuf *out2, HRESULT *hr_out)
{
    static char reason[160];
    khw_sk_api *api = a->api;
    HWND host;
    HANDLE wt = NULL;
    HRESULT hr;
    DWORD limit = INFINITE;
    int ran;

    a->hr = E_FAIL;
    a->have_cancel = api->GetCancellationId && api->CancelOperation &&
        SUCCEEDED(api->GetCancellationId(&a->cancel_id));
    a->cancel_after = (DWORD)kitty_sk_timeout_ms + 2000;  /* Windows' own first */
    if (a->have_cancel)
        a->done = CreateEvent(NULL, TRUE, FALSE, NULL);

    host = khw_owner_usable(owner) ? NULL : khw_host_create();
    a->owner = host ? host : owner;

    InterlockedIncrement(&a->refs);              /* the worker's */
    if (a->done) {
        InterlockedIncrement(&a->refs);          /* the watchdog's */
        wt = CreateThread(NULL, 0, khw_sk_watch_thread, a, 0, NULL);
        if (!wt)
            InterlockedDecrement(&a->refs);
        else
            limit = a->cancel_after + KHW_SK_GRACE_MS;
    }
    /* Without a watchdog no cancel can end the request: no limit then,
     * the worker would only be left waiting on its own. */
    if (here) {
        khw_sk_job_run(a);                       /* takes the worker's */
        ran = KHW_RAN;
    } else {
        ran = khw_run_on_thread(khw_sk_job_run, a, owner, limit);
    }
    if (ran == KHW_BUSY)
        InterlockedDecrement(&a->refs);          /* the worker never ran */
    if (ran == KHW_ABANDONED &&
        WaitForSingleObject(a->done, 0) == WAIT_OBJECT_0)
        ran = KHW_RAN;          /* it did end, just now: hr is set first */
    if (wt)
        CloseHandle(wt);
    khw_host_destroy(host);

    *hr_out = E_FAIL;
    if (ran == KHW_BUSY) {
        if (a->done)
            SetEvent(a->done);                   /* ends the watchdog */
        khw_sk_job_release(a);
        return KT_SK_BUSY;
    }
    if (ran == KHW_ABANDONED) {
        khw_sk_job_release(a);
        return KT_SK_CANCELLED;
    }
    hr = *hr_out = a->hr;
    if (SUCCEEDED(hr)) {
        put_data(out1, a->out1, a->out1len);
        put_data(out2, a->out2, a->out2len);
    }
    khw_sk_job_release(a);

    if (SUCCEEDED(hr))
        return NULL;
    if (hr == NTE_USER_CANCELLED ||
        hr == HRESULT_FROM_WIN32(ERROR_CANCELLED))
        return KT_SK_CANCELLED;
    if (hr == NTE_NOT_FOUND)
        return KT_SK_NOT_THIS_DEVICE;
    {
        PCWSTR name = api->ErrorName ? api->ErrorName(hr) : NULL;
        char *n = name ? dup_wc_to_mb(CP_UTF8, name, "?") : dupstr("");
        snprintf(reason, sizeof(reason), KT_SK_WINDOWS_ERROR,
                 n, (unsigned long)hr);
        sfree(n);
    }
    return reason;
}

static struct khw_sk_job *khw_sk_job_new(khw_sk_api *api,
                                         ptrlen application, ptrlen data,
                                         bool uv)
{
    struct khw_sk_job *a = snew(struct khw_sk_job);
    memset(a, 0, sizeof(*a));
    a->refs = 1;                                 /* the caller's */
    a->api = api;
    {   /* application is a counted string, not terminated */
        char *app = mkstr(application);
        a->rp_id = dup_mb_to_wc(CP_UTF8, app);
        sfree(app);
    }
    a->data = khw_memdup(data.ptr, data.len);
    a->datalen = data.len;
    a->uv = uv ? KHW_UV_REQUIRED : KHW_UV_DISCOURAGED;
    return a;
}

const char *kitty_sk_assert(HWND owner, ptrlen application,
                            ptrlen key_handle, unsigned key_flags,
                            ptrlen data, SkAssertion *out)
{
    khw_sk_api *api = khw_sk_load();
    struct khw_sk_job *a;
    HRESULT hr;

    if (!api)
        return KT_SK_NO_WEBAUTHN;
    if (khw_busy && !khw_on_worker)
        return KT_SK_BUSY;       /* before the card and the threads */

    a = khw_sk_job_new(api, application, data,
                       (key_flags & SSH_SK_USER_VERIFICATION_REQD) != 0);
    a->handle = khw_memdup(key_handle.ptr, key_handle.len);
    a->handlelen = key_handle.len;
    const char *err = khw_sk_run(a, owner, false, out->auth_data,
                                 out->signature, &hr);
#ifdef KITTY_TEST_BUILD_LABEL
    /* Test builds: KITTY_TEST_SK_TRACE=<file> appends the request and the
     * device's answer as hex, one "name hex" line each, to check a real
     * device's signature outside the program. */
    {
        const char *tp = getenv("KITTY_TEST_SK_TRACE");
        FILE *tf = (tp && *tp) ? fopen(tp, "a") : NULL;
        if (tf) {
            const struct { const char *n; const void *p; size_t l; } f[] = {
                { "app", application.ptr, application.len },
                { "handle", key_handle.ptr, key_handle.len },
                { "data", data.ptr, data.len },
                { "authdata", out->auth_data->u, out->auth_data->len },
                { "sig", out->signature->u, out->signature->len },
            };
            fprintf(tf, "assert %s\n", err ? err : "ok");
            fprintf(tf, "opts version %lu hints %lu transports 0x%lx"
                    " api %lu\n", (unsigned long)khw_sk_last_opts,
                    (unsigned long)khw_sk_last_hints,
                    (unsigned long)khw_sk_last_transports,
                    (unsigned long)api->version);
            for (size_t i = 0; i < lenof(f); i++) {
                fprintf(tf, "%s ", f[i].n);
                for (size_t j = 0; j < f[i].l; j++)
                    fprintf(tf, "%02x", ((const unsigned char *)f[i].p)[j]);
                fputc('\n', tf);
            }
            fclose(tf);
        }
    }
#endif
    return err;
}

#ifdef KITTY_TEST_BUILD_LABEL
/* The registration a device would return, made from the stand-in key's
 * public point: an Ed25519, P-256 or P-384 key for the sk type of the
 * same curve. */
static const char *khw_sk_make_softkey(const char *path,
                                       const ssh_keyalg *alg, bool uv,
                                       ptrlen app, strbuf *auth_data,
                                       strbuf *cred_id)
{
    static const char handle[] = "kitty-test-sk-handle";
    unsigned char h[32];
    Filename *fn = filename_from_str(path);
    const char *err = NULL;
    ssh2_userkey *uk = ppk_load_f(fn, "", &err);
    filename_free(fn);
    if (!uk || uk == SSH2_WRONG_PASSPHRASE || !uk->key ||
        ssh_key_alg(uk->key) != ssh_sk_base_alg(alg)) {
        if (uk && uk != SSH2_WRONG_PASSPHRASE) {
            if (uk->key)
                ssh_key_free(uk->key);
            sfree(uk->comment);
            sfree(uk);
        }
        return "the test stand-in holds a key of another type";
    }
    bool ecdsa = alg != &ssh_sk_ed25519;
    bool p384 = alg == &ssh_sk_ecdsa_nistp384;
    strbuf *pub = strbuf_new();
    ssh_key_public_blob(uk->key, BinarySink_UPCAST(pub));
    ssh_key_free(uk->key);
    sfree(uk->comment);
    sfree(uk);
    BinarySource src[1];
    BinarySource_BARE_INIT_PL(src, ptrlen_from_strbuf(pub));
    get_string(src);
    ptrlen x = get_string(src), y = PTRLEN_LITERAL("");
    if (ecdsa) {
        ptrlen point = get_string(src);          /* 04 || x || y */
        size_t clen = p384 ? 48 : 32;
        if (point.len != 1 + 2 * clen) {
            strbuf_free(pub);
            return "the test stand-in's key does not read";
        }
        x = make_ptrlen((const char *)point.ptr + 1, clen);
        y = make_ptrlen((const char *)point.ptr + 1 + clen, clen);
    }
    hash_simple(&ssh_sha256, app, h);
    put_data(auth_data, h, 32);
    put_byte(auth_data, 0x41 | (uv ? 0x04 : 0));   /* UP, AT (, UV) */
    put_uint32(auth_data, 0);                      /* counter */
    put_padding(auth_data, 16, 0);                 /* AAGUID */
    put_uint16(auth_data, sizeof(handle) - 1);
    put_data(auth_data, handle, sizeof(handle) - 1);
    if (ecdsa) {
        /* COSE key { 1: 2 (EC2), 3: -7 (ES256) / -35 (ES384),
         *            -1: 1 (P-256) / 2 (P-384), -2: x, -3: y } */
        put_byte(auth_data, 0xA5);
        put_byte(auth_data, 0x01); put_byte(auth_data, 0x02);
        put_byte(auth_data, 0x03);
        if (p384) {
            put_byte(auth_data, 0x38); put_byte(auth_data, 0x22);
        } else {
            put_byte(auth_data, 0x26);
        }
        put_byte(auth_data, 0x20); put_byte(auth_data, p384 ? 0x02 : 0x01);
        put_byte(auth_data, 0x21); put_byte(auth_data, 0x58);
        put_byte(auth_data, (unsigned char)x.len);
        put_datapl(auth_data, x);
        put_byte(auth_data, 0x22); put_byte(auth_data, 0x58);
        put_byte(auth_data, (unsigned char)y.len);
        put_datapl(auth_data, y);
    } else {
        /* COSE key { 1: 1 (OKP), 3: -8 (EdDSA), -1: 6 (Ed25519), -2: x } */
        put_byte(auth_data, 0xA4);
        put_byte(auth_data, 0x01); put_byte(auth_data, 0x01);
        put_byte(auth_data, 0x03); put_byte(auth_data, 0x27);
        put_byte(auth_data, 0x20); put_byte(auth_data, 0x06);
        put_byte(auth_data, 0x21); put_byte(auth_data, 0x58);
        put_byte(auth_data, (unsigned char)x.len);
        put_datapl(auth_data, x);
    }
    put_data(cred_id, handle, sizeof(handle) - 1);
    strbuf_free(pub);
    return NULL;
}
#endif

const char *kitty_sk_make(HWND owner, const ssh_keyalg *alg, bool uv,
                          ptrlen application, strbuf *auth_data,
                          strbuf *cred_id)
{
    khw_sk_api *api = khw_sk_load();
    /* The client data: only an attestation signs it, none is requested.
     * Nothing checks it, so it stays fixed. */
    static const unsigned char challenge[32];
    const char *err = NULL;
    HRESULT hr = E_FAIL;
    int i;
    /* the COSE algorithm the type requests from the device (sk-keys.c) */
    int cose_alg = ssh_sk_cose_alg(alg);

    if (!cose_alg)
        return KT_SK_NOT_SK_TYPE;

#ifdef KITTY_TEST_BUILD_LABEL
    /* Test builds: KITTY_TEST_SK_SOFTKEY=<an unencrypted Ed25519, P-256 or
     * P-384 PPK file> stands in for the device, as in kageant: its public
     * key becomes the new key's, so the kageant of the same test signs for
     * it. */
    {
        const char *p = getenv("KITTY_TEST_SK_SOFTKEY");
        if (p && *p)
            return khw_sk_make_softkey(p, alg, uv, application, auth_data,
                                       cred_id);
    }
#endif
    if (!api || !api->MakeCredential || !api->FreeAttestation)
        return KT_SK_NO_WEBAUTHN;
    if (khw_busy && !khw_on_worker)
        return KT_SK_BUSY;

    /* On the worker as a signature first. The Hello key creation above
     * met RPC_E_WRONG_THREAD on a worker (a platform authenticator): then
     * once more on the calling thread. */
    for (i = 0; i < 2; i++) {
        struct khw_sk_job *a = khw_sk_job_new(
            api, application, make_ptrlen(challenge, sizeof(challenge)), uv);
        a->make = true;
        a->cose_alg = cose_alg;
        err = khw_sk_run(a, owner, i == 1, auth_data, cred_id, &hr);
        if (hr != RPC_E_WRONG_THREAD)
            break;
    }
#ifdef KITTY_TEST_BUILD_LABEL
    {   /* the trace of kitty_sk_assert, for a new key */
        const char *tp = getenv("KITTY_TEST_SK_TRACE");
        FILE *tf = (tp && *tp) ? fopen(tp, "a") : NULL;
        if (tf) {
            fprintf(tf, "make %s\n", err ? err : "ok");
            fprintf(tf, "opts version %lu hints %lu transports 0x%lx"
                    " api %lu\n", (unsigned long)khw_sk_last_opts,
                    (unsigned long)khw_sk_last_hints,
                    (unsigned long)khw_sk_last_transports,
                    (unsigned long)api->version);
            fclose(tf);
        }
    }
#endif
    return err;
}
