/* The kitty.ini section and key names, and the registry-only value names,
 * as macros, so each is spelled once. */
#ifndef KITTY_INIKEYS_H
#define KITTY_INIKEYS_H

/* sections (INIT_SECTION, the [KiTTY]/[PuTTY] variant, stays in kitty.h) */
#define KI_SECTION_KITTY                    "KiTTY"
#define KI_SECTION_PUTTY                    "PuTTY"
#define KI_SECTION_CONFIGBOX                "ConfigBox"
#define KI_SECTION_SHORTCUTS                "Shortcuts"
#define KI_SECTION_AGENT                    "Agent"
#define KI_SECTION_PRINT                    "Print"
#define KI_SECTION_LAUNCHER                 "Launcher"
#define KI_SECTION_FONTFALLBACK             "FontFallback"
#define KI_SECTION_FOLDER                   "Folder"

/* [KiTTY] */
#define KI_ANTIIDLE                         "antiidle"
#define KI_ANTIIDLEDELAY                    "antiidledelay"
/* seconds to wait for a busy agent pipe, 0-60 (agent-client.c agent_pipe_open) */
#define KI_AGENTPIPEWAIT                    "agentpipewait"
#define KI_AGENTWMCOPYDATA                  "agentwmcopydata"
#define KI_COPYALLREMOTE                    "copyallremote"
/* prompt|refuse: an algorithm below the "warn below here" entry
 * (ssh/transport2.c) */
#define KI_WEAKCRYPTO                       "weakcrypto"
/* yes|no: host key migration from weak stored keys (ssh/transport2.c) */
#define KI_HOSTKEYMIGRATION                 "hostkeymigration"
/* yes|no: the algorithm baseline and its four lists, session list format
 * (kitty_algbaseline.h) */
#define KI_CRYPTOBASELINE                   "cryptobaseline"
#define KI_BASELINECIPHER                   "baselinecipher"
#define KI_BASELINEMAC                      "baselinemac"
#define KI_BASELINEKEX                      "baselinekex"
#define KI_BASELINEHOSTKEY                  "baselinehostkey"
#define KI_AUTORECONNECT                    "autoreconnect"
/* accept-new for every session (kitty_hostkey_acceptnew.h) */
#define KI_AUTOSTORESSHKEY                  "autostoresshkey"
#define KI_BCDELAY                          "bcdelay"
#define KI_BGIMAGE                          "bgimage"
#define KI_BROWSEDIRECTORY                  "browsedirectory"
#define KI_BUILD                            "Build"
#define KI_CHECKUPDATE                      "checkupdate"
#define KI_COMMANDDELAY                     "commanddelay"
#define KI_CONF                             "conf"
#define KI_CONFIGDIR                        "configdir"
#define KI_CRYPTSALT                        "cryptsalt"
#define KI_CTRLTAB                          "ctrltab"
#define KI_D2DGDIFONT                       "d2dgdifont"
#define KI_D2DDISPLAYREPAIR                 "d2ddisplayrepair"
#define KI_DEBUG                            "debug"
#define KI_DOWNLOADDIR                      "downloaddir"
#define KI_FILEEXTENSION                    "fileextension"
#define KI_FILEZILLAPATH                    "FileZillaPath"
#define KI_FOLDERS                          "Folders"
#define KI_FRAMEPACE                        "framepace"
#define KI_CTXTINT                          "ctxtint"
#define KI_CTXBREADCRUMBOPACITY             "ctxbreadcrumbopacity"
#define KI_CTXBREADCRUMBPLACE               "ctxbreadcrumbplace"
#define KI_OSC3008CTXNOTICE                 "osc3008ctxnotice"
#define KI_OSC7501NOTICE                    "osc7501notice"
#define KI_EVENTLOGNOTICE                   "eventlognotice"
#define KI_FUNKEYS                          "funkeys"
#define KI_HYPERLINK                        "hyperlink"
#define KI_ICONFILE                         "iconfile"
#define KI_SESSIONICONS                     "sessionicons"   /* [KiTTY] yes|no: session icons in the launcher menu and Manage Sessions (hknet/KiTTY#62) */
#define KI_INITDELAY                        "initdelay"
#define KI_INTERNALDELAY                    "internaldelay"
#define KI_KICLASSNAME                      "KiClassName"
#define KI_KICOUNT                          "KiCount"
#define KI_KILIC                            "KiLic"
#define KI_MODALCHANGEDHOSTKEYCONFIRMATION  "modalchangedhostkeyconfirmation"
#define KI_MODALERRORS                      "modalerrors"
#define KI_MODALNEWHOSTKEYCONFIRMATION      "modalnewhostkeyconfirmation"
#define KI_MODALWEAKKEYCONFIRMATION         "modalweakkeyconfirmation"
#define KI_MOUSESHORTCUTS                   "mouseshortcuts"
#define KI_NAMEDPROXY                       "namedproxy"
/* The application notification. Registry save mode puts it in the root value
 * the note has always used ("Notes"): value names are case-insensitive, so
 * this IS that value. */
#define KI_NOTES                            "notes"
/* Does clicking the notification away silence it for this desktop? */
#define KI_NOTESONCE                        "notesonce"
#define KI_PASSWORD                         "password"
#define KI_PASTESIZE                        "pastesize"
#define KI_PORTABLEBACKUPCOUNT              "portablebackupcount"
#define KI_PORTABLEPASSWORDPROTECTION       "PortablePasswordProtection"
/* the master password hash of a folder store: KiB, ms (kitty_secretstore.c) */
#define KI_MASTERPASSWORDMEMORY             "masterpasswordmemory"
#define KI_MASTERPASSWORDTIME               "masterpasswordtime"
#define KI_PROXYCHAINMAX                    "proxychainmax"
#define KI_PSCPDIR                          "pscpdir"
#define KI_PSCPPATH                         "PSCPPath"
#define KI_PSCPPORT                         "pscpport"
#define KI_READONLY                         "readonly"
#define KI_INHERITDEFAULTSETTINGS           "inheritdefaultsettings"   /* hknet/KiTTY#61 */
#define KI_SAVEONLYNONDEFAULTSETTINGS       "saveonlynondefaultsettings"
/* The Windows Event Log records (kitty_winevent.h): kitty.exe's sessions,
 * klink/kscp/ksftp, kittygen + kittygen-cli. yes / no, default no. */
#define KI_SESSIONEVENTLOG                  "sessioneventlog"
#define KI_CLIEVENTLOG                      "clieventlog"
#define KI_KITTYGENEVENTLOG                 "kittygeneventlog"
#define KI_RECONNECTDELAY                   "ReconnectDelay"
/* reconnect by failure condition (kitty_reconnect.c): retry | 3 | 1 | stop | wait */
#define KI_RECONNECTMAXDELAY                "reconnectmaxdelay"
#define KI_RECONNECTBACKOFF                 "reconnectbackoff"
#define KI_RECONNECT_DNS                    "reconnectdns"
#define KI_RECONNECT_TCP                    "reconnecttcp"
#define KI_RECONNECT_PRELOGIN               "reconnectprelogin"
#define KI_RECONNECT_AGENTLOCKED            "reconnectagentlocked"
#define KI_RECONNECT_PROMPT                 "reconnectprompt"
#define KI_RECONNECT_NOKEY                  "reconnectnokey"
#define KI_RECONNECT_LOGINCLOSED            "reconnectloginclosed"
#define KI_RECONNECT_REFUSED                "reconnectrefused"
#define KI_RECONNECT_OTHER                  "reconnectother"
#define KI_RENDERER                         "renderer"
#define KI_RESTRICTACL                      "restrictacl"
#define KI_ROOTFOLDERLABEL                  "RootFolderLabel"
#define KI_RZCOMMAND                        "rzcommand"
#define KI_SAV                              "sav"
#define KI_SAVBACKUPCOUNT                   "savbackupcount"
#define KI_SAVEMODE                         "savemode"
#define KI_SCRIPTBRIDGE                     "scriptbridge"    /* [KiTTY] no|inbound|prompt (kitty_scriptbridge.c) */
#define KI_SCRIPTBRIDGEKEY                  "scriptbridgekey" /* [KiTTY] the script bridge key; empty = derived (kitty_scriptbridge.c) */
#define KI_SCRIPTFILEFILTER                 "scriptfilefilter"
#define KI_SCRIPTMODE                       "scriptmode"
#define KI_SENDCMDGROUP                     "sendcmdgroup"
#define KI_SENDCMDMODE                      "sendcmdmode"
#define KI_SENDTERMENV                      "sendtermenv"
#define KI_SHORTCUTS                        "shortcuts"
#define KI_SHOWFOREIGNSESSIONS              "showforeignsessions"
#define KI_SHRINKBITMAP                     "shrinkbitmap"
#define KI_SIZE                             "size"
#define KI_SLIDEDELAY                       "slidedelay"
#define KI_SSHVERSION                       "sshversion"
#define KI_SZCOMMAND                        "szcommand"
/* The folder store's paths and file-name endings (hknet/KiTTY#56), taken over
 * from classic KiTTY's putty.conf once (kitty_store.c). The endings are old
 * KiTTY's own keys: fileextension (session files, above) and
 * hostkeyextension; sessionsuffix / keysuffix are the names 0.85.1.13 and
 * putty.conf used, copied into them once and then removed. */
#define KI_SESSIONS                         "sessions"
#define KI_SESSIONSUFFIX                    "sessionsuffix"
#define KI_SSHHOSTKEYS                      "sshhostkeys"
#define KI_KEYSUFFIX                        "keysuffix"
#define KI_HOSTKEYEXTENSION                 "hostkeyextension"
/* written by KiTTY: the ending the host-key files were last renamed to */
#define KI_HOSTKEYEXTENSIONAPPLIED          "hostkeyextensionapplied"
/* written by KiTTY: the ending the session files were last renamed to, or
 * the rename to it was declined for */
#define KI_FILEEXTENSIONAPPLIED             "fileextensionapplied"
#define KI_PUTTYCONFMIGRATED                "puttyconfmigrated"

/* A file-name ending as old KiTTY read fileextension / hostkeyextension:
 * trailing blanks and line ends off, a dot put in front when it has none. */
static inline void kitty_ext_dot(char *v, unsigned size)
{
    unsigned n = 0;
    while (v[n]) n++;
    while (n > 0 && (v[n-1] == ' ' || v[n-1] == '\t' || v[n-1] == '\r' || v[n-1] == '\n'))
        v[--n] = '\0';
    if (n > 0 && v[0] != '.' && n + 2 <= size) {
        unsigned i;
        for (i = n + 1; i > 0; i--) v[i] = v[i-1];
        v[0] = '.';
    }
}
#define KI_THEME                            "theme"
#define KI_TRANSFERFULLPATH                 "transferfullpath"
#define KI_TRANSFERMAXMB                    "transfermaxmb"
#define KI_TRANSFERNOTIFICATION             "transfernotification"
#define KI_TRANSPARENCY                     "transparency"
/* Where a window sent to the tray goes: auto | own | launcher
 * (kitty_bridge.c kitty_send_to_tray, read at every send). */
#define KI_TRAYMODE                         "traymode"
/* the host key update for every SSH program (kitty_hostkeys00.h) */
#define KI_UPDATEHOSTKEYS                   "updatehostkeys"
#define KI_HOSTKEYSPERTYPE                  "hostkeyspertype"
#define KI_UPLOADDIR                        "uploaddir"
#define KI_USERPASSSSHNOSAVE                "userpasssshnosave"
#define KI_VERIFYAGENT                      "verifyagent"
#define KI_WARNMISSINGFEATURES              "warnmissingfeatures"
#define KI_WINROLL                          "winroll"
#define KI_WINSCPDIR                        "winscpdir"
#define KI_WINSCPPATH                       "WinSCPPath"
#define KI_WINTITLE                         "wintitle"
#define KI_WORKPLACEMINUTES                 "WorkplaceMinutes"
#define KI_WORKPLACEPROXY                   "WorkplaceProxy"
#define KI_WORKPLACEWASARMED                "WorkplaceWasArmed"
/* Program status (OSC 7501): notify for a background window; and the
 * one-time pointer to the title bar in that notice, once it has been shown. */
#define KI_NOTICESECONDS                    "noticeseconds"   /* [KiTTY]; [Launcher] has its own */
#define KI_URLSESSIONS                      "urlsessions"     /* [KiTTY] no|yes: a link opens a matching saved session */
#define KI_OFFERSESSION                     "offernewsessioncreation"    /* [KiTTY] yes|no: offer to save a new connection as a session */
#define KI_PSTITLEHINTSHOWN                 "PsTitleHintShown"
#define KI_PSOVERLAY                        "psoverlay"
#define KI_ZMODEM                           "zmodem"

/* [ConfigBox] */
#define KI_CONFIGBOX_ANIMATE                "animate"
#define KI_CONFIGBOX_APPLICATIONPANEL       "applicationpanel"
#define KI_CONFIGBOX_APPLICATIONSETTINGS    "applicationsettings"
#define KI_CONFIGBOX_CATEGORYEXPAND         "categoryexpand"
#define KI_CONFIGBOX_COLLAPSED              "collapsed"
#define KI_CONFIGBOX_CONFIRMDELETE          "confirmdelete"
#define KI_CONFIGBOX_DBLCLICK               "dblclick"
#define KI_CONFIGBOX_DEFAULTSETTINGS        "defaultsettings"
#define KI_CONFIGBOX_FILTER                 "filter"
#define KI_CONFIGBOX_FIXEDSIZEWINDOW        "fixedsizewindow"
#define KI_CONFIGBOX_FOLDERNAVIGATION       "foldernavigation"
#define KI_CONFIGBOX_HEIGHT                 "height"
#define KI_CONFIGBOX_LOADLASTSESSION        "loadlastsession"
#define KI_CONFIGBOX_NOEXIT                 "noexit"
#define KI_CONFIGBOX_PROXYSELECTION         "proxyselection"
/* the speed of the last quick connect to a serial line (kitty_serialports.c) */
#define KI_CONFIGBOX_QUICKSERIALSPEED       "quickserialspeed"
#define KI_CONFIGBOX_RLOGIN                 "rlogin"
#define KI_CONFIGBOX_SUPDUP                 "supdup"
#define KI_CONFIGBOX_SWITCHPAINT            "switchpaint"
#define KI_CONFIGBOX_WINDOWHEIGHT           "windowheight"
#define KI_CONFIGBOX_WINDOWWIDTH            "windowwidth"

/* [Shortcuts] */
#define KI_SC_AUTOCOMMAND                   "autocommand"
#define KI_SC_CHANGESETTINGS                "changesettings"
#define KI_SC_CLEARLOGFILE                  "clearlogfile"
#define KI_SC_CLEARSCROLLBACK               "clearscrollback"
#define KI_SC_CLOSERESTART                  "closerestart"
#define KI_SC_COMMAND                       "command"
#define KI_SC_COPYALL                       "copyall"
#define KI_SC_DUPLICATE                     "duplicate"
#define KI_SC_EDITOR                        "editor"
#define KI_SC_EDITORCLIPBOARD               "editorclipboard"
#define KI_SC_EVENTLOG                      "eventlog"
#define KI_SC_FILEZILLA                     "filezilla"
#define KI_SC_FONTBLACKANDWHITE             "fontblackandwhite"
#define KI_SC_FONTDOWN                      "fontdown"
#define KI_SC_FONTNEGATIVE                  "fontnegative"
#define KI_SC_FONTRESET                     "fontreset"
#define KI_SC_FONTUP                        "fontup"
#define KI_SC_FULLSCREEN                    "fullscreen"
#define KI_SC_GETFILE                       "getfile"
#define KI_SC_SEARCH                        "search"
#define KI_SC_IMAGECHANGE                   "imagechange"
#define KI_SC_INPUT                         "input"
#define KI_SC_INPUTM                        "inputm"
#define KI_SC_KEYEXCHANGE                   "keyexchange"
#define KI_SC_LIST                          "list"
#define KI_SC_OPENLOGFILE                   "openlogfile"
#define KI_SC_OPENNEW                       "opennew"
#define KI_SC_OPENNEWCURRENT                "opennewcurrent"
#define KI_SC_PRINT                         "print"
#define KI_SC_PRINTALL                      "printall"
#define KI_SC_PROTECT                       "protect"
#define KI_SC_RESETTERMINAL                 "resetterminal"
#define KI_SC_ROLLUP                        "rollup"
#define KI_SC_RUNSCRIPTFILE                 "runscriptfile"
#define KI_SC_SENDFILE                      "sendfile"
#define KI_SC_SHOWPORTFORWARD               "showportforward"
#define KI_SC_STOPSCRIPT                    "stopscript"
#define KI_SC_SWITCHLOGMODE                 "switchlogmode"
#define KI_SC_TRANSPARENCYDOWN              "transparencydown"
#define KI_SC_PROMPTPREV                    "promptprev"
#define KI_SC_PROMPTNEXT                    "promptnext"
#define KI_SC_FAILEDPREV                    "failedprev"
#define KI_SC_FAILEDNEXT                    "failednext"
#define KI_SC_SELECTCOMMAND                 "selectcommand"
#define KI_SC_SELECTOUTPUT                  "selectoutput"
#define KI_SC_TRANSPARENCYUP                "transparencyup"
#define KI_SC_TRAY                          "tray"
/* typetextfile: script until 0.85.1.19-beta, renamed at startup (the oldkey
 * column of sc_actions[], kitty_shortcuts.c) */
#define KI_SC_TYPETEXTFILE                  "typetextfile"
#define KI_SC_VIEWER                        "viewer"
#define KI_SC_VISIBLE                       "visible"
#define KI_SC_WINSCP                        "winscp"
/* the window menu's other commands (no default key) */
#define KI_SC_PASTE                         "paste"
#define KI_SC_RECONNECT                     "reconnect"
#define KI_SC_SAVENEWSESSION                "savenewsession"
#define KI_SC_UPDATECHECK                   "updatecheck"
#define KI_SC_WINNAME                       "winname"
#define KI_SC_EXPORTSETTINGS                "exportsettings"
#define KI_SC_SHORTCUTSTOGGLE               "shortcutstoggle"
#define KI_SC_HYPERLINKTOGGLE               "hyperlinktoggle"
#define KI_SC_BROADCASTTOGGLE               "broadcasttoggle"
#define KI_SC_SCRIPTBRIDGETOGGLE            "scriptbridgetoggle"
#define KI_SC_ZMODEMRECEIVE                 "zmodemreceive"
#define KI_SC_ZMODEMUPLOAD                  "zmodemupload"
#define KI_SC_ZMODEMABORT                   "zmodemabort"

/* [Agent] */
#define KI_AGENT_AGENTLOG                   "agentlog"
#define KI_AGENT_AGENTLOGCOLUMNS2           "agentlogcolumns2"
#define KI_AGENT_AGENTLOGEXPIREDAYS         "agentlogexpiredays"
#define KI_AGENT_AGENTLOGGEOMETRY           "agentloggeometry"
#define KI_AGENT_AGENTLOGKEEP               "agentlogkeep"
#define KI_AGENT_AGENTLOGMAXKB              "agentlogmaxkb"
#define KI_AGENT_AGENTLOGPATH               "agentlogpath"
#define KI_AGENT_AGENTLOGSINK               "agentlogsink"
#define KI_AGENT_ALLOWIPCLOCK               "allowipclock"
#define KI_AGENT_ALLOWWMCOPYDATA            "allowwmcopydata"
#define KI_AGENT_LEAVEPAGEANTWINDOW         "leavepageantwindow"   /* [Agent] yes|no: kageant creates no Pageant window */
#define KI_AGENT_FORWARDTARGET              "forwardtarget"   /* [Agent] forwardtargetN: the forwarding targets, \\.\pipe\<name>, in order */
#define KI_AGENT_FORWARDLISTWAIT            "forwardlistwait"   /* [Agent] 1-30: seconds a key list waits per forwarding target */
#define KI_AGENT_FORWARDSIGNWAIT            "forwardsignwait"   /* [Agent] 5-300: seconds a forwarded signature or removal waits */
#define KI_AGENT_OPENSSHSERVICESTART        "opensshservicestart"   /* [Agent] auto|manual: the Windows OpenSSH agent service's start type before kageant disabled it */
#define KI_AGENT_EXTRAPIPE                  "extrapipe"   /* [Agent] a pipe name: kageant serves \\.\pipe\<name> too */
#define KI_AGENT_SETSSHAUTHSOCK             "setsshauthsock"   /* [Agent] yes|no: SSH_AUTH_SOCK of the Windows user = that pipe */
#define KI_AGENT_SSHAUTHSOCKVALUE           "sshauthsockvalue"   /* [Agent] the SSH_AUTH_SOCK value kageant wrote (written by kageant) */
#define KI_AGENT_OPENSSHPIPE                "opensshpipe"   /* [Agent] yes|no: kageant serves \\.\pipe\openssh-ssh-agent too */
#define KI_AGENT_ASKCONFIRMATION            "askconfirmation"
#define KI_AGENT_AUTOENCRYPTMODE            "autoencryptmode"
#define KI_AGENT_AUTOENCRYPTSECONDS         "autoencryptseconds"
#define KI_AGENT_BLOCKFORWARDEDCHANGES      "blockforwardedchanges"
#define KI_AGENT_BLOCKIPCADD                "blockipcadd"
#define KI_AGENT_BLOCKIPCREMOVE             "blockipcremove"
#define KI_AGENT_HELLOCACHESECONDS          "hellocacheseconds"
#define KI_AGENT_HELLOCONFIRM               "helloconfirm"
#define KI_AGENT_KEYLISTCOLUMNS2            "keylistcolumns2"
#define KI_AGENT_FORWARDLISTCOLUMNS         "forwardlistcolumns"
#define KI_AGENT_KEYLISTGEOMETRY            "keylistgeometry"
#define KI_AGENT_LOADKEYSONSTARTUP          "loadkeysonstartup"
#define KI_AGENT_LOADONSTARTUP              "loadonstartup"
#define KI_AGENT_LOCKDOWNMODE               "lockdownmode"   /* retired: kageant_lockdown_retire */
#define KI_AGENT_LOCKWITHWINDOWS            "lockwithwindows"
#define KI_AGENT_MESSAGEONKEYUSAGE          "messageonkeyusage"
/* the notice when startup keys come back on a drive (default yes) */
#define KI_AGENT_MESSAGEONKEYARRIVAL        "messageonkeyarrival"
#define KI_AGENT_NOTICETIMEOUT              "noticetimeout"
#define KI_AGENT_PASSPHRASECACHESECONDS     "passphrasecacheseconds"
#define KI_AGENT_QUIETMISSINGKEYS           "quietmissingkeys"
/* read the OpenSSH known_hosts file (kitty_knownhosts.h) */
#define KI_AGENT_READKNOWNHOSTS             "readknownhosts"
#define KI_AGENT_RETRYKEYS                  "retrykeys"
#define KI_AGENT_SHOWUNAVAILABLEKEYS        "showunavailablekeys"
#define KI_AGENT_UNLOADONREMOVE             "unloadonremove"

/* [Print] */
#define KI_PRINT_HEIGHT                     "height"
#define KI_PRINT_MAXCHAR                    "maxchar"
#define KI_PRINT_MAXLINE                    "maxline"

/* [Launcher] */
#define KI_LAUNCHER_ALREADYRUNCHECK         "alreadyRunCheck"
#define KI_LAUNCHER_CLASSNAME               "classname"
#define KI_LAUNCHER_EXITWITHWORKPLACE       "exitwithworkplace"
/* proxynoticeseconds, traydblclick: dblclick and noticeseconds until
 * 0.85.1.19-beta, renamed at startup (kitty_onetime.c LauncherKeysRename) - the
 * flat registry made them one value with [ConfigBox] dblclick and
 * [KiTTY] noticeseconds */
#define KI_LAUNCHER_NOTICESECONDS           "proxynoticeseconds"
#define KI_LAUNCHER_RELOAD                  "reload"
#define KI_LAUNCHER_UNHIDEAFTER             "unhideafter"
/* what a double click on the tray icon opens: config (default) | manage |
 * quickconnect | quickconnectserial */
#define KI_LAUNCHER_DBLCLICK                "traydblclick"
/* the launcher's global hotkey ("Ctrl+Alt+K"): does what traydblclick opens;
 * empty or absent = none */
#define KI_LAUNCHER_GLOBALHOTKEY            "globalhotkey"
/* Quick Connect Serial in the tray menu: yes | no (default) */
#define KI_LAUNCHER_TRAYQUICKSERIAL         "trayquickserial"

/* [FontFallback] */
#define KI_FONTFALLBACK_ACTIVE              "active"
#define KI_FONTFALLBACK_FALLBACK            "fallback"
#define KI_FONTFALLBACK_LOG                 "log"
#define KI_FONTFALLBACK_LOGFILE             "logfile"
#define KI_FONTFALLBACK_OVERRIDE            "override"

/* [Folder] */
#define KI_FOLDER_DEL                       "del"
#define KI_FOLDER_NEW                       "new"

/* registry-only values (no kitty.ini twin) */
#define KR_COMMENT                          "Comment"
#define KR_CTHELPERPATH                     "CtHelperPath"
#define KR_FOLDER                           "Folder"
#define KR_KILASTSE                         "KiLastSe"
#define KR_KILASTUH                         "KiLastUH"
#define KR_KILASTUP                         "KiLastUp"
#define KR_KIPATH                           "KiPath"
#define KR_KISESS                           "KiSess"
#define KR_KISESS_COMMENTED                 ";KiSess"
#define KR_KIVERS                           "KiVers"
#define KR_LASTFOLDER                       "LastFolder"
#define KR_LASTSESSION                      "LastSession"
/* Manage Sessions: the folder and the session it was left on, the tag,
 * whether the tag pane was open (1), and the folders open in its tree
 * (their paths, separated by |) */
#define KR_MANAGE_FOLDER                    "ManageFolder"
#define KR_MANAGE_SESSION                   "ManageSession"
#define KR_MANAGE_TAG                       "ManageTag"
#define KR_MANAGE_TAGS                      "ManageTags"
#define KR_MANAGE_OPEN                      "ManageOpen"
#define KR_LAUNCHERHIDE                     "LauncherHide"
#define KR_NOTES                            "Notes"
#define KR_PASSWORD                         "Password"
#define KR_RESTOREDECLINED                  "RestoreDeclined"
#define KR_SCPAUTOPWDMIGRATED               "ScpAutoPwdMigrated"
#define KR_SHARROWREPAIRDONE                "SharrowRepairDone"
#define KR_SHOWFOREIGNSESSIONS              "ShowForeignSessions"
/* windows whose place (and size) are remembered per monitor layout
 * (kitty_auxpos.c: AuxWinPos\<name>_<layout>, or kitty_windowpos.ini) */
#define KR_DLGPOS_ABOUT                     "About"
#define KR_DLGPOS_TITLEVARS                 "TitleVars"
#define KR_DLGPOS_URLCHOOSE                 "UrlChoose"
#define KR_DLGPOS_CMDHELP                   "CmdHelp"
#define KR_DLGPOS_CLIHELP                   "CliHelp"
#define KR_DLGPOS_CONFIGBOX                 "ConfigBox"
#define KR_DLGPOS_MANAGE                    "ManageSessions"
#define KR_DLGPOS_EVENTLOG                  "EventLog"
/* kageant's (names kept from before, so remembered places stay) */
#define KR_DLGPOS_KA_ABOUT                  "kageantAbout"
#define KR_DLGPOS_KA_HELLOPROTECT           "kageantHelloProtect"
#define KR_DLGPOS_KA_KEYDETAILS             "kageantKeyDetails"
#define KR_DLGPOS_KA_KEYRULES               "kageantKeyRules"
#define KR_DLGPOS_KA_AGENTLOG               "kageantAuditView"
#define KR_DLGPOS_KA_SETTINGS               "kageantSettings"
#define KR_DLGPOS_KA_KEYLIST                "kageantKeyList"
#define KR_DLGPOS_KG_ABOUT                  "kittygenAbout"

#endif /* KITTY_INIKEYS_H */
