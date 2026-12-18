/*
 * kitty_message_box for binaries that compile windows/controls.c but carry
 * neither kitty_dlgbox.c (the real themed boxes) nor kitty_config_stubs.c
 * (which has this same fallback for the stock putty). Currently that is
 * puttygen alone. The call stays a real MessageBox there, centred over its
 * owner (puttygen.c routes its own calls here too, kitty_msgbox.h).
 */
#include <winsock2.h>   /* before windows.h: putty.h pulls it in further down */
#include <windows.h>
#include "kitty_gui.h"

#include "../kitty/kitty_auxpos.h"

/* The message box of this thread, centred over its owner at its first
 * activation. Was: Windows' placement, the middle of the screen. */
static HWND kitty_msgbox_owner;
static HHOOK kitty_msgbox_hook;

static LRESULT CALLBACK kitty_msgbox_cbt(int code, WPARAM wp, LPARAM lp)
{
    if (code == HCBT_ACTIVATE && kitty_msgbox_hook) {
        HHOOK h = kitty_msgbox_hook;
        kitty_msgbox_hook = NULL;
        UnhookWindowsHookEx(h);
        kitty_auxpos_centre((HWND)wp, kitty_msgbox_owner);
        return 0;
    }
    return CallNextHookEx(NULL, code, wp, lp);
}

int kitty_message_box(HWND owner, const char *text, const char *caption,
                      unsigned type)
{
    int r;
    if (owner && !kitty_msgbox_hook) {
        kitty_msgbox_owner = owner;
        kitty_msgbox_hook = SetWindowsHookExA(WH_CBT, kitty_msgbox_cbt, NULL,
                                              GetCurrentThreadId());
    }
    r = MessageBoxA(owner, text, caption, type);
    if (kitty_msgbox_hook) {           /* no activation seen */
        UnhookWindowsHookEx(kitty_msgbox_hook);
        kitty_msgbox_hook = NULL;
    }
    return r;
}
