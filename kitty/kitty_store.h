/*
 * kitty_store.h - the declarations for kitty_store.c, the file-based
 * settings store used when KiTTY does not save into the registry.
 * It defines the three save modes, the paths the store works from, and the
 * SettingsList / SettingsItem pair a session file is read into.
 */
#ifndef SAVEMODE_REG
#define SAVEMODE_REG 0
#endif
#ifndef SAVEMODE_FILE
#define SAVEMODE_FILE 1
#endif
#ifndef SAVEMODE_DIR
#define SAVEMODE_DIR 2

/* ---- exported from kitty/kitty_store.c ---- */
void fatal_error(const char *p, ...);

#endif

#define EMERGENCY_INIT int emergency_brake_count = 200000, while_iterations=0 ;
#define EMERGENCY_BREAK if( while_iterations++ > emergency_brake_count ) { break ; }

#include "kitty_common.h"
#include "kitty_tools.h"

int get_param( const char * val ) ;
void mungestr(const char *in, char *out);
void unmungestr( const char *in, char *out, int outlen ) ;
DWORD errorShow(const char* pcErrText, const char* pcErrParam) ;
char *itoa(int value, char *string, int radix);
int createPath(char* dir) ;
char *dupstr(const char *s);

extern char *sesspath ;          /* each whole; NULL until loadPath() */
extern char *oldpath ;
extern char *initialsesspath ;
extern char sessionsuffix[16] ;
extern char *sshkpath ;
extern char keysuffix[16] ;
extern char *jumplistpath ;

int loadPath(void) ;
/* A folder setting of kitty.ini as loadPath() reads it: a relative value
 * against the store root (joinPath). NULL for an empty value. sfree it. */
char *kitty_store_resolve_dir( const char *v ) ;
/* savemode=dir: take putty.conf's path keys over into kitty.ini once, then
 * apply kitty.ini's (hknet/KiTTY#56). After loadPath(), before the store starts. */
int kitty_store_ini_takeover(void) ;   /* 1 = putty.conf moved on this start */
/* the host-key files renamed to a new hostkeyextension, once; after the
 * store is switched on. Returns the count renamed (dry_run: would be, and
 * nothing changes); `clashes` (may be NULL) gets the names left as they are,
 * one per line. */
int kitty_store_hostkey_rename(int dry_run, struct strbuf *clashes) ;   /* clashes: NULL = not wanted */
/* hostkeyextensionapplied / fileextensionapplied: read ("" = none), record */
void kitty_store_ending_applied(const char *key, char *buf, size_t n) ;
void kitty_store_ending_mark(const char *key, const char *now) ;

bool ReadPortableValue(const char *buffer, const char * name, char * value, const int maxlen) ;
