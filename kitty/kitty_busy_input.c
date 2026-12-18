/*
 * kitty_busy_input.c - the windows of a program during a long job of its
 * window thread (a key file decryption in kageant, a key file load or save
 * in kittygen), as beside a message box: move, repaint, minimize. Their
 * controls are greyed. A click or a key beeps. A close (the Close button,
 * Alt+F4, a posted WM_CLOSE) hides the window until the end, the close then
 * pending (kitty_busy_input_take_close, _post_closes). Notices stay
 * usable. Message loop: the caller's. kitty_busy_input_held: called for
 * each message.
 */

#include <winsock2.h>   /* before windows.h (putty.h) */
#include <windows.h>
#include <shellapi.h>  /* DragFinish */
#include <string.h>

#include "putty.h"
#include "kitty_busy_input.h"

struct kbi_hwnds { HWND *h; size_t n, size; };
static struct kbi_hwnds kbi_frozen;   /* top-level windows, visible */
static struct kbi_hwnds kbi_greyed;   /* their controls disabled here */
static struct kbi_hwnds kbi_closes;   /* a close during the wait */

static void kbi_hwnds_add(struct kbi_hwnds *l, HWND h)
{
    sgrowarray(l->h, l->size, l->n);
    l->h[l->n++] = h;
}

static bool kbi_hwnds_has(const struct kbi_hwnds *l, HWND h)
{
    for (size_t i = 0; i < l->n; i++)
        if (l->h[i] == h)
            return true;
    return false;
}

static bool kbi_is_notice(HWND h)
{
    char cls[32];
    return GetClassNameA(h, cls, sizeof(cls)) &&
        !strcmp(cls, "KiTTYNoticeWindow");
}

static BOOL CALLBACK kbi_grey_child(HWND c, LPARAM unused)
{
    (void)unused;
    /* the visible ones: a hidden one shown during the wait (kittygen's
     * progress bar) keeps its look */
    if (IsWindowVisible(c) && IsWindowEnabled(c)) {
        EnableWindow(c, FALSE);
        kbi_hwnds_add(&kbi_greyed, c);
    }
    return TRUE;
}

static BOOL CALLBACK kbi_freeze_top(HWND h, LPARAM unused)
{
    (void)unused;
    if (IsWindowVisible(h) && !kbi_is_notice(h)) {
        kbi_hwnds_add(&kbi_frozen, h);
        EnumChildWindows(h, kbi_grey_child, 0);
    }
    return TRUE;
}

void kitty_busy_input_begin(void)
{
    EnumThreadWindows(GetCurrentThreadId(), kbi_freeze_top, 0);
}

void kitty_busy_input_end(void)
{
    for (size_t i = kbi_greyed.n; i-- > 0;)
        if (IsWindow(kbi_greyed.h[i]))
            EnableWindow(kbi_greyed.h[i], TRUE);
    kbi_greyed.n = 0;
    kbi_frozen.n = 0;
    /* a close during the wait: the window shown again (a prompt after the
     * job, a refused close). The close: pending until the program's
     * top-level loop. A WM_CLOSE posted here ran in the next modal loop (the
     * passphrase prompt again) under the handler still running */
    for (size_t i = 0; i < kbi_closes.n; i++)
        if (IsWindow(kbi_closes.h[i]))
            ShowWindow(kbi_closes.h[i], SW_SHOW);
}

bool kitty_busy_input_take_close(HWND h)
{
    for (size_t i = 0; i < kbi_closes.n; i++)
        if (kbi_closes.h[i] == h) {
            kbi_closes.h[i] = kbi_closes.h[--kbi_closes.n];
            return true;
        }
    return false;
}

void kitty_busy_input_post_closes(void)
{
    for (size_t i = 0; i < kbi_closes.n; i++)
        if (IsWindow(kbi_closes.h[i]))
            PostMessage(kbi_closes.h[i], WM_CLOSE, 0, 0);
    kbi_closes.n = 0;
}

static void kbi_close_later(HWND root)
{
    ShowWindow(root, SW_HIDE);
    if (!kbi_hwnds_has(&kbi_closes, root))
        kbi_hwnds_add(&kbi_closes, root);
}

/* Input to a window of this thread during the wait. true: handled here, not
 * dispatched */
bool kitty_busy_input_held(const MSG *m)
{
    HWND root;
    if (!m->hwnd)
        return false;
    root = GetAncestor(m->hwnd, GA_ROOT);
    if (m->message == WM_CLOSE && root && !kbi_is_notice(root)) {
        kbi_close_later(root);
        return true;
    }
    if (!root || !kbi_hwnds_has(&kbi_frozen, root))
        return false;
    switch (m->message) {
      case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN:
      case WM_XBUTTONDOWN: case WM_LBUTTONDBLCLK: case WM_RBUTTONDBLCLK:
      case WM_MBUTTONDBLCLK: case WM_XBUTTONDBLCLK: case WM_KEYDOWN:
      case WM_NCRBUTTONDOWN:
        MessageBeep(MB_OK);
        return true;
      case WM_LBUTTONUP: case WM_RBUTTONUP: case WM_MBUTTONUP:
      case WM_XBUTTONUP: case WM_KEYUP: case WM_CHAR: case WM_DEADCHAR:
      case WM_SYSCHAR: case WM_SYSDEADCHAR: case WM_SYSKEYUP:
      case WM_NCRBUTTONUP: case WM_CONTEXTMENU:
        return true;
      case WM_SYSKEYDOWN:
        if (m->wParam == VK_F4)
            kbi_close_later(root);    /* Alt+F4 */
        else
            MessageBeep(MB_OK);
        return true;
      case WM_NCLBUTTONDOWN:
        if (m->wParam == HTCLOSE) {
            kbi_close_later(root);
            return true;
        }
        if (m->wParam == HTSYSMENU || m->wParam == HTMENU) {
            MessageBeep(MB_OK);
            return true;
        }
        return false;   /* move, size, minimize, maximize */
      case WM_DROPFILES:
        DragFinish((HDROP)m->wParam);
        MessageBeep(MB_OK);
        return true;
    }
    return false;
}
