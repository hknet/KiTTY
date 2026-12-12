/*
 * kitty_winutil.h - the declarations for kitty_winutil.c: window
 * transparency and the OS version, the file and folder pickers, printing,
 * the clipboard, launching a process, the event-log printf and the
 * absolute-path test.
 */
#ifndef KITTY_WINUTIL_H
#define KITTY_WINUTIL_H

#include <stdlib.h>
#include <stdio.h>
#include "putty.h"
#include <windows.h>

void SetTransparency( HWND hwnd, int value ) ;
void GetOSInfo( char * version ) ;
BOOL IsWow64(void) ; // Test whether we are on 64-bit Windows
/* The pickers' answer held whole, in memory of its own (sfree it); NULL =
 * cancelled, or the answer could not be read whole. kitty_pick_save_dup:
 * initialdir given = the Save-As opened there with `prefill`'s file name in
 * its field; none = the classic Save-As with the .ktx default extension. */
char *kitty_pick_open_dup( HWND hFrame, const char *title, const char *filter, const char *initialdir ) ;
char *kitty_pick_save_dup( HWND hFrame, const char *title, const char *filter,
                           const char *prefill, const char *initialdir ) ;
char *kitty_pick_dir_dup( HWND hFrame, const char *initial, const char *title ) ;
/* The folder picker (folder = KITTY_PICK_FOLDER), the open-file picker
 * (KITTY_PICK_OPEN) or the Save-As picker (KITTY_PICK_SAVE: `initial` a
 * folder, or NULL for the classic box with its .ktx default extension) on a
 * thread of its own, so the session keeps running: done(ctx, path or NULL)
 * on the calling thread. A token, or NULL = not started (pick synchronously
 * instead). kitty_pick_cancel(token): done is not called any more. */
#define KITTY_PICK_OPEN    0
#define KITTY_PICK_FOLDER  1
#define KITTY_PICK_SAVE    2
void *kitty_pick_async( HWND owner, int folder, const char *initial, const char *title,
                        const char *filter, void (*done)( void *ctx, const char *path ), void *ctx ) ;
void kitty_pick_cancel( void *token ) ;
/* fn(ctx) on a thread of its own (COM set up for it) - a blocking call such
 * as a common dialog, so the session keeps running - then done(ctx) on the
 * calling thread. 1 = started (done always runs); 0 = not started (make the
 * call here instead). Call from the terminal's thread. */
int kitty_call_async( void (*fn)( void *ctx ), void (*done)( void *ctx ), void *ctx ) ;

// Send to the printer
int PrintText( const char * Text ) ;

// Print the text in the notepad
void ManagePrint( HWND hwnd ) ;

// Put a text into the clipboard
int SetTextToClipboard( const char * buf ) ;
/* UTF-16 text (CF_UNICODETEXT); 0 = not copied, Windows' reason in GetLastError() */
int SetTextToClipboardW( const wchar_t * buf ) ;

// Run a command
int RunCommand( HWND hwnd, const char * cmd ) ;   /* 1 started, 0 not (the reason was shown) */
DWORD kitty_last_started_pid( void ) ;           /* the process the last RunCommand made, 0 = none */
void kitty_start_failed_report( const char *cmd, DWORD err ) ;   /* the notice and the Event Log line of a failed start */
void kitty_last_started_set( DWORD pid ) ;       /* the same for a checked helper start (kitty_xfer.c) */

/* Start a process that inherits exactly h[0..nh-1] (hand-over mappings) and no
 * other handle; CreateProcessA's result and GetLastError(). */
BOOL kitty_create_process_with_handles( const char * app, char * cmdline, DWORD flags,
                                        const char * dir, STARTUPINFOA * si,
                                        PROCESS_INFORMATION * pi,
                                        const HANDLE * h, int nh ) ;

// Start the built-in editor
void RunPuttyEd( HWND hwnd, char * filename ) ;
/* kitty.exe -edit <file>: the same; a failed start is a modal box and a
 * line in Windows' Application log */
void kitty_edit_file_cli( char * filename ) ;

// Display a message in the event log
void debug_logevent( const char *fmt, ... ) ;

// Test whether a path is absolute
bool IsPathAbsolute( const char * path ) ;

/* Expand %VAR% Windows environment variables in a stored plain-string path
 * (download/upload folder, PSCPPath/WinSCPPath/FileZillaPath, rzcommand/
 * szcommand, sav=), right
 * before it is used as a real Win32 path (cyd01/KiTTY#472). See the
 * implementation comment in kitty_winutil.c. Caller frees with free(). */
char *kitty_expand_env_dup(const char *in);

extern int PrintCharSize;
extern int PrintMaxCharPerLine;
extern int PrintMaxLinePerPage;

#endif
