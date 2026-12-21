/*
 * kitty_text.h: the words KiTTY shows, in one place.
 *
 * Wording is edited here, not hunted for across the source. Two rules follow
 * from that:
 *
 *  - keep it SHORT. A control labels the thing; it does not explain it.
 *  - the explanation belongs in the manual (FEATURES.md, which generates the
 *    KiTTY chapter of the help), not in a string here and not on a panel.
 *
 * New text is added to the section for the panel or dialog it belongs to.
 */
#ifndef KITTY_TEXT_H
#define KITTY_TEXT_H

#include "kitty_defs.h"  /* limits that appear inside label text (KITTY_STR) */

/* ---- Application > Migration ---- */

#define KT_MIG_STORE_GROUP "Move this KiTTY++'s sessions between computers"
#define KT_MIG_TITLE       "Sessions from an older KiTTY or from PuTTY"

#define KT_MIG_OLD_GROUP   "Old session stores"
#define KT_MIG_OLD_INTRO   "This machine has sessions in an old 9bis-KiTTY " \
                           "or PuTTY registry hive."
#define KT_MIG_SHOW_BOX    "Show / edit / delete old PuTTY or KiTTY sessions"
/* Under the checkbox: the same switch decides whether a session NAME still
 * loads from the old stores (open_settings_r, windows/storage.c). */
#define KT_MIG_SHOW_NOTE   "Also decides whether a session name still loads from the old stores: hidden here means not found by -load, @name, the launcher and the console tools. See Help for more."

#define KT_MIG_IMP_GROUP   "Import into this KiTTY++"
#define KT_MIG_IMP_INTRO   "These Sessions are found in the Registry of this user for old PuTTY/KiTTY:"
#define KT_MIG_IMP_BUTTON  "Import selected Sessions"
#define KT_MIG_IMP_NOSEL   "Nothing was selected."
#define KT_MIG_IMP_DONE    "Imported. The copies are in the session list."
#define KT_MIG_IMP_NONE    "Nothing was imported."

/* Application > Migration > KiTTY++ Storage (kitty_storemove.c) */
#define KT_INIMIG_TITLE      "KiTTY++ Storage"
#define KT_INIMIG_OUT_GROUP  "Make a portable copy"
#define KT_INIMIG_OUT_INTRO  "Copies kitty.exe, its companions, all sessions, named proxies, host keys and settings into a folder of your choice. That copy runs from the folder with its own kitty.ini. The registry stays as it is."
#define KT_INIMIG_OUT_BUTTON "Make a portable copy..."
#define KT_INIMIG_IN_GROUP   "Take a folder store into this registry"
#define KT_INIMIG_IN_INTRO   "Takes the sessions, named proxies, host keys and settings of a folder store into the registry. The folder is left as it is."
#define KT_INIMIG_IN_BUTTON  "Take a folder store..."
#define KT_INIMIG_IN_NOTE    "The folder is merged into the registry: what it holds replaces, what it lacks stays."

/* Application > Migration > (old) KiTTY Folders (kitty_migrate.c) */
#define KT_MIGF_TITLE        "Import an old KiTTY Folder Store"
#define KT_MIGF_SCAN_GROUP   "Where to look"
#define KT_MIGF_SCAN_INTRO   "The folder and its subfolders are searched for session files."
#define KT_MIGF_FOLDER       "Folder to scan:"
#define KT_MIGF_BROWSE       "Browse..."
#define KT_MIGF_SCAN         "Scan"
#define KT_MIGF_TARGET_GROUP "Where the sessions go"
#define KT_MIGF_TARGET       "Import into folder:"
#define KT_MIGF_ASSIGN       "Assign to selected"
#define KT_MIGF_TARGET_NOTE  "Set the Folder and press Scan to use it as default."
#define KT_MIGF_DEFAULT_FOLDER "KiTTYimport"
#define KT_MIGF_LIST_GROUP   "Session files found"
#define KT_MIGF_COL_HEAD     "Session\tState\tFolder\tSaved as\tPath below the scanned folder"
#define KT_MIGF_IMPORT       "Import selected"
#define KT_MIGF_ST_READY     "ready"
#define KT_MIGF_ST_EXISTS    "already exists"
#define KT_MIGF_ST_PASSWORD  "password cannot be deciphered"
#define KT_MIGF_ST_MPW       "under a master password (asked at import)"
#define KT_MIGF_MPW_PROMPT   "The sessions being imported are protected by the master password of " \
                             "the store they come from. Enter THAT store's master password - not this KiTTY++'s."
#define KT_MIGF_ST_UNREADABLE "unreadable"
#define KT_MIGF_NO_FOLDER    "Choose a folder to scan first."
#define KT_MIGF_NOT_A_DIR    "That folder does not exist."
#define KT_MIGF_FOUND        "Found %d session file%s in %d folder%s."
#define KT_MIGF_FOUND_NONE   "No session files found."
#define KT_MIGF_LIMIT_DEPTH  " Stopped at %d folder levels deep: deeper folders were not searched."
#define KT_MIGF_LIMIT_COUNT  " Stopped after %d files: the rest was not searched."
#define KT_MIGF_NOSEL        "Nothing was selected."
#define KT_MIGF_ASSIGNED     "Assigned. Press Import selected when the list is right."
#define KT_MIGF_DONE         "Imported. The copies are in the session list."
#define KT_MIGF_NONE         "Nothing was imported."
#define KT_MIGF_BOX_TITLE    "Import from a folder store"
#define KT_MIGF_BOX_OK       "%d session%s imported: %s\n\n"
#define KT_MIGF_BOX_NOPW     "%d of them without a password this KiTTY++ could not decode: type it once and save.\n\n"
#define KT_MIGF_BOX_FAILED   "%d session%s could not be read or saved.\n\n"

#define KT_MIG_BOX_TITLE   "KiTTY++ session import"
#define KT_MIG_BOX_OK      "Imported %d session%s: %s."
#define KT_MIG_BOX_FAILED  "\r\n%d session%s could not be read."
#define KT_MIG_BOX_DROPPED "\r\n\r\nNot carried over: %s."
#define KT_MIG_BOX_SEEHELP "\r\nWhy: see Importing old sessions in the help."


/* ------------------------------------------------------------------ *
 * The configuration box, panel by panel, in the order the panels are
 * built. One macro per distinct wording: editing it here changes every
 * place that wording is shown.
 * ------------------------------------------------------------------ */

/* general */
#define KT_KITTY_START                               "Start"
#define KT_KITTY_CANCEL                              "Cancel"
#define KT_KITTY_EXIT                                "Exit"

/* Session */
#define KT_SESSION_SAVE                              "Save"
#define KT_SESSION_NEW_FOLDER                        "New folder"
#define KT_SESSION_PROXY_OVERRIDE_OPTIONS            "Proxy override options:"
#define KT_SESSION_EDIT                              "Edit"
#define KT_SESSION_LOAD                              "Load"
#define KT_SESSION_DELETE                            "Delete"
#define KT_SESSION_DEL_FOLDER                        "Del folder"
#define KT_SESSION_EXPORT_ALL                        "Export all..."
#define KT_SESSION_IMPORT_ALL                        "Import all..."
#define KT_SESSION_THIS_LIST_ALSO_HOLDS_SESSIONS     "This list also holds sessions from an older KiTTY or " \
        "from PuTTY."
#define KT_SESSION_OLD_SESSIONS                      "Old sessions..."
#define KT_SESSION_SPECIFY_THE_DESTINATION           "Specify the destination you want to connect to"
#define KT_SESSION_CLOSE_TERMINAL_WINDOW_ON_EXIT     "Close terminal window on exit:"
#define KT_SESSION_ALWAYS                            "Always"
#define KT_SESSION_NEVER                             "Never"
#define KT_SESSION_ONLY_ON_CLEAN_EXIT                "Only on clean exit"
#define KT_SESSION_SAVE_SETTINGS_ON_EXIT             "Save settings on exit"
#define KT_SESSION_HIDE_THIS_SESSION                 "Hide this session from the launcher"

/* Session/Logging */
#define KT_LOGGING_OPTIONS_CONTROLLING_SESSION_LOGGING "Options controlling session logging"
#define KT_LOGGING_SESSION_LOGGING                   "Session logging:"
#define KT_LOGGING_NONE                              "None"
#define KT_LOGGING_PRINTABLE_OUTPUT                  "Printable output"
#define KT_LOGGING_ALL_SESSION_OUTPUT                "All session output"
#define KT_LOGGING_LOG_FILE_NAME                     "Log file name:"
#define KT_LOGGING_SELECT_SESSION_LOG_FILE_NAME      "Select session log file name"
#define KT_LOGGING_LOG_FILE_NAME_CAN_CONTAIN         "(Log file name can contain &Y, &M, &D for date," \
        " &T for time, &H for host name, and &P for port number. Examples are in the help.)"
#define KT_LOGGING_WHAT_TO_DO                        "What to do if the log file already exists:"
#define KT_LOGGING_ALWAYS_OVERWRITE                  "Always overwrite it"
#define KT_LOGGING_ALWAYS_APPEND_TO_THE_END          "Always append to the end of it"
#define KT_LOGGING_ASK_THE_USER_EVERY_TIME           "Ask the user every time"
#define KT_LOGGING_FLUSH_LOG_FILE_FREQUENTLY         "Flush log file frequently"
#define KT_LOGGING_INCLUDE_HEADER                    "Include header"
#define KT_LOGGING_AUTOMATIC_LOGROTATION_EVERY       "New log file at most every"
#define KT_LOGGING_SEC                               "sec."
#define KT_LOGGING_0_OFF_THE_LOG_FILE                "(0 = off. The file name needs a date or time: &Y, &M, " \
        "&D or &T.)"
/* Log retention (cyd01/KiTTY#439): two rows shaped like the rotation row, and
 * a note split over three texts because the panel takes no newline. */
#define KT_LOGGING_DELETE_LOGS_AFTER                 "Delete logs after"
#define KT_LOGGING_DAYS                              "days"
#define KT_LOGGING_KEEP_LOGSIZE_BELOW                "Keep logsize below"
#define KT_LOGGING_MB                                "MB"
#define KT_LOGGING_KEEP_NOTE_1                       "0 = off. Only files matching the log name are deleted, oldest first,"
#define KT_LOGGING_KEEP_NOTE_2                       "never an open log. Deletes happen before the session starts and"
#define KT_LOGGING_KEEP_NOTE_3                       "after the session ends."
#define KT_LOGGING_TIMESTAMP_STRFTIME_FORMAT        "Timestamp (strftime format)"
#define KT_LOGGING_USE_A_DEFAULT_TIMESTAMP           "Use a default timestamp"
#define KT_LOGGING_WRITTEN_AT_THE_START              "(Starts each logged line, e.g. %Y-%m-%d %H:%M:%S. " \
        "Empty = none.)"
#define KT_LOGGING_OPTIONS_SPECIFIC_TO_SSH_PACKET    "Options specific to SSH packet logging"
#define KT_LOGGING_OMIT_KNOWN_PASSWORD_FIELDS        "Omit known password fields"
#define KT_LOGGING_OMIT_SESSION_DATA                 "Omit session data"
#define KT_LOGGING_BROADCAST_KEY                     "Broadcast key:"
#define KT_LOGGING_COPY                              "Copy"
#define KT_LOGGING_CLEAR                             "Clear"
#define KT_LOGGING_DEFAULT_KEY_GENERATED             "Default key, generated for this KiTTY++ " \
        "installation here."

/* Session/Scripting */
#define KT_SCRIPTING_OPTIONS_CONTROLLING_AUTOMATED_SCRIPTING "Options controlling automated scripting"
#define KT_SCRIPTING_SEND_A_SCRIPT_FILE              "Send a script file to the host"
#define KT_SCRIPTING_RUN_THE_SCRIPT_ON_CONNECT       "Run the script on connect"
#define KT_SCRIPTING_SCRIPT_FILE                     "Script file:"
#define KT_SCRIPTING_SELECT_SCRIPT_FILE              "Select script file"
#define KT_SCRIPTING_WAIT_FOR_A_PROMPT_BEFORE        "Wait for a prompt before each line"
#define KT_SCRIPTING_WAIT_FOR_TEXT                   "Wait-for text:"
#define KT_SCRIPTING_HALT_ON_TEXT                    "Halt-on text:"
#define KT_SCRIPTING_LINE_DELAY_MS                   "Line delay (ms):"
#define KT_SCRIPTING_TIMEOUT_S                       "Timeout (s):"
#define KT_SCRIPTING_CHARACTER_DELAY_MS              "Character delay (ms):"
#define KT_SCRIPTING_START_OF_CONDITION_COMMENT_LINE "Start of condition/comment line:"
#define KT_SCRIPTING_CR_LF_TRANSLATION               "CR/LF translation:"
#define KT_SCRIPTING_OFF                             "Off"
#define KT_SCRIPTING_EXCEPT_FOR_FIRST_COMMAND        "Except for first command"
#define KT_SCRIPTING_USE_CONDITIONS_FROM_FILE        "Use conditions from file"

/* Session/Broadcast */
/* the Event Log, once: [KiTTY] antiidle= longer than it may be. %u = its
 * length, %u = the characters kept */
#define KT_ANTIIDLE_CUT_FMT                          "kitty.ini antiidle= is %u characters long: only the first %u are sent"
#define KT_BROADCAST_OPTIONS_CONTROLLING_BROADCASTS  "Options controlling broadcasts between KiTTY++ windows"
/* the sender's Event Log: a window that did not take a broadcast. %s =
 * its title, %lu its process id, %d the seconds waited */
#define KT_BROADCAST_SKIPPED_FMT                     "Broadcast: window \"%s\" (process %lu) did not answer within %d s - skipped"
#define KT_SCRIPTING_ACCEPT_BROADCASTS_FROM_OTHER_KITTY "Accept broadcasts from other KiTTY++ windows"
#define KT_SCRIPTING_ACCEPT_BROADCAST_MESSAGES       "Accept broadcast messages for this session"
#define KT_SCRIPTING_ANOTHER_KITTY_CAN_TYPE_INTO     "Another KiTTY++ can type into this session (/command)."
/* The installation's master switch lives on Application > KiTTY++ Settings >
 * Automation > Broadcast; the note states it and the button jumps there. */
#define KT_CFG_BROADCAST_GLOBAL_NOTE                 "Broadcast needs global switch on to work -> App>Auto>Broadcast"
#define KT_CFG_BROADCAST_GLOBAL_JUMP                 "open global Settings"
/* Mid-session (Change Settings) there is no Application tab: no button, this
 * line in its place. */
#define KT_CFG_BROADCAST_GLOBAL_MIDSESSION           "Broadcast using KiTTY++ start window -> App>Auto>Broadcast"
#define KT_SCRIPTING_ONLY_MESSAGES_CARRYING_THE_KEY  "Only messages carrying the key below are accepted."

/* Session/Startup */
#define KT_STARTUP_OPTIONS_CONTROLLING_HOW_THIS_SESSION "Options controlling how this session starts"
#define KT_STARTUP_KITTY_LAUNCHER_GLOBAL_HOTKEY      "KiTTY++ Launcher global hotkey"
#define KT_STARTUP_ENABLE_GLOBAL_HOTKEY              "Enable global hotkey for this session"
#define KT_STARTUP_HOTKEY                            "Hotkey:"
#define KT_STARTUP_CHECK_HOTKEY_AVAILABILITY         "Check hotkey availability"
#define KT_STARTUP_EXAMPLE_CTRL_ALT_K                "Example: Ctrl+Alt+K. Works while KiTTY++ Launcher runs."
#define KT_STARTUP_LAUNCHER_CONFIGURATION            "Launcher configuration"
/* Session/Startup, "Session Tags" (kitty_tags.c, hknet/KiTTY#60) */
#define KT_STARTUP_TAGS_GROUP                        "Session Tags"
#define KT_STARTUP_TAGS_LIST                         "Tags of this session:"
#define KT_STARTUP_TAGS_REMOVE                       "Remove"
#define KT_STARTUP_TAGS_NEW                          "New tag:"
#define KT_STARTUP_TAGS_ADD                          "Add"
#define KT_STARTUP_TAGS_NOTE                         "Manage Sessions lists and starts the sessions of a tag."

/* Terminal */
#define KT_TERMINAL_OPTIONS_CONTROLLING_THE_TERMINAL_EMULATION "Options controlling the terminal emulation"
#define KT_TERMINAL_SET_VARIOUS_TERMINAL_OPTIONS     "Set various terminal options"
#define KT_TERMINAL_AUTO_WRAP_MODE_INITIALLY         "Auto wrap mode initially on"
#define KT_TERMINAL_DEC_ORIGIN_MODE_INITIALLY        "DEC Origin Mode initially on"
#define KT_TERMINAL_IMPLICIT_CR_IN_EVERY_LF          "Implicit CR in every LF"
#define KT_TERMINAL_IMPLICIT_LF_IN_EVERY_CR          "Implicit LF in every CR"
#define KT_TERMINAL_USE_BACKGROUND_COLOUR_TO_ERASE   "Use background colour to erase screen"
#define KT_TERMINAL_ENABLE_BLINKING_TEXT             "Enable blinking text"
#define KT_TERMINAL_ANSWERBACK_TO_E                  "Answerback to ^E:"
#define KT_TERMINAL_LINE_DISCIPLINE_OPTIONS          "Line discipline options"
#define KT_TERMINAL_LOCAL_ECHO                       "Local echo:"
#define KT_TERMINAL_AUTO                             "Auto"
#define KT_TERMINAL_FORCE                            "Force on"
#define KT_TERMINAL_FORCE_OFF                        "Force off"
#define KT_TERMINAL_LOCAL_LINE_EDITING               "Local line editing:"
#define KT_TERMINAL_REMOTE_CONTROLLED_PRINTING       "Remote-controlled printing"
#define KT_TERMINAL_PRINTER_TO_SEND_ANSI_PRINTER     "Printer to send ANSI printer output to:"
#define KT_TERMINAL_PRINT_TO_CLIPBOARD_INSTEAD       "Print to clipboard instead of printer"

/* Terminal/Keyboard */
#define KT_KEYBOARD_OPTIONS_CONTROLLING_THE_EFFECTS  "Options controlling the effects of keys"
#define KT_KEYBOARD_CHANGE_THE_SEQUENCES_SENT_BY     "Change the sequences sent by:"
#define KT_KEYBOARD_THE_BACKSPACE_KEY                "The Backspace key"
#define KT_KEYBOARD_CONTROL_H                        "Control-H"
#define KT_KEYBOARD_CONTROL_127                      "Control-? (127)"
#define KT_KEYBOARD_THE_HOME_AND_END_KEYS            "The Home and End keys"
#define KT_KEYBOARD_STANDARD                         "Standard"
#define KT_KEYBOARD_RXVT                             "rxvt"
#define KT_KEYBOARD_URXVT                            "urxvt"
#define KT_KEYBOARD_HOMEEND_XTERM                    "xterm"
#define KT_KEYBOARD_FREEBSD                          "FreeBSD"
#define KT_KEYBOARD_THE_FUNCTION_KEYS_AND_KEYPAD     "The Function keys and keypad"
#define KT_KEYBOARD_ESC_N                            "ESC[n~"
#define KT_KEYBOARD_LINUX                            "Linux"
#define KT_KEYBOARD_XTERM_R6                         "Xterm R6"
#define KT_KEYBOARD_VT400                            "VT400"
#define KT_KEYBOARD_VT100                            "VT100+"
#define KT_KEYBOARD_SCO                              "SCO"
#define KT_KEYBOARD_XTERM_216                        "Xterm 216+"
#define KT_KEYBOARD_SHIFT_CTRL_ALT                   "Shift/Ctrl/Alt with the arrow keys"
#define KT_KEYBOARD_CTRL_TOGGLES_APP_MODE            "Ctrl toggles app mode"
#define KT_KEYBOARD_XTERM_STYLE_BITMAP               "xterm-style bitmap"
#define KT_KEYBOARD_WORD_NAVIGATION_LEFT_RIGHT_ARROWS "Word navigation (Left/Right arrows)"
#define KT_KEYBOARD_ALT                              "Alt"
#define KT_KEYBOARD_CTRL                             "Ctrl"
#define KT_KEYBOARD_BOTH                             "Both"
#define KT_KEYBOARD_ENTER_KEY_SENDS_CR_LF            "Enter key sends CR LF"
#define KT_KEYBOARD_SHIFT_ENTER_SENDS_LF             "Shift+Enter sends LF"
#define KT_KEYBOARD_DISABLE_ALTGR_ACTS_AS_PLAIN      "Disable AltGr (acts as plain Alt)"
#define KT_KEYBOARD_OFF_DEFAULT_ALTGR_COMPOSES_CHARACTERS "Off: AltGr types @ and other layout characters. On: it " \
        "sends Alt+key."
#define KT_KEYBOARD_APPLICATION_KEYPAD_SETTINGS      "Application keypad settings:"
#define KT_KEYBOARD_OPTIONS_CONTROLLING_THE_APPLICATION_KEYPAD "Options controlling the application keypad"
#define KT_KEYBOARD_INITIAL_STATE_OF_CURSOR_KEYS     "Initial state of cursor keys:"
#define KT_KEYBOARD_NORMAL                           "Normal"
#define KT_KEYBOARD_APPLICATION                      "Application"
#define KT_KEYBOARD_INITIAL_STATE_OF_NUMERIC_KEYPAD  "Initial state of numeric keypad:"
#define KT_KEYBOARD_NETHACK                          "NetHack"

/* Terminal/Bell */
#define KT_BELL_OPTIONS_CONTROLLING_THE_TERMINAL_BELL "Options controlling the terminal bell"
#define KT_BELL_SET_THE_STYLE_OF_BELL                "Set the style of bell"
#define KT_BELL_ACTION_TO_HAPPEN_WHEN                "Action to happen when a bell occurs:"
#define KT_BELL_NONE_BELL_DISABLED                   "None (bell disabled)"
#define KT_BELL_MAKE_DEFAULT_SYSTEM_ALERT_SOUND      "Make default system alert sound"
#define KT_BELL_VISUAL_BELL_FLASH_WINDOW             "Visual bell (flash window)"
#define KT_BELL_PUT_WINDOW_IN_FOREGROUND             "Put window in foreground on bell"
#define KT_BELL_CONTROL_THE_BELL_OVERLOAD_BEHAVIOUR  "Control the bell overload behaviour"
#define KT_BELL_BELL_IS_TEMPORARILY_DISABLED_WHEN    "Bell is temporarily disabled when over-used"
#define KT_BELL_OVER_USE_MEANS_THIS_MANY             "Over-use means this many bells..."
#define KT_BELL_IN_THIS_MANY_SECONDS                 "... in this many seconds"
#define KT_BELL_THE_BELL_IS_RE_ENABLED               "The bell is re-enabled after a few seconds of silence."
#define KT_BELL_SECONDS_OF_SILENCE_REQUIRED          "Seconds of silence required"

/* Terminal/Features */
#define KT_FEATURES_ENABLING_AND_DISABLING_ADVANCED_TERMINAL "Enabling and disabling advanced terminal features"
#define KT_FEATURES_DISABLE_APPLICATION_CURSOR_KEYS_MODE "Disable application cursor keys mode"
#define KT_FEATURES_REPORT_VT220 "Report as a VT220 with this session's features (CSI c)"
#define KT_FEATURES_DISABLE_APPLICATION_KEYPAD_MODE  "Disable application keypad mode"
#define KT_FEATURES_DISABLE_XTERM_STYLE_MOUSE_REPORTING "Disable xterm-style mouse reporting"
#define KT_FEATURES_DISABLE_REMOTE_CONTROLLED_TERMINAL_RESIZING "Disable remote-controlled terminal resizing"
#define KT_FEATURES_DISABLE_SWITCHING_TO_ALTERNATE_TERMINAL "Disable switching to alternate terminal screen"
#define KT_FEATURES_DISABLE_REMOTE_CONTROLLED_WINDOW_TITLE "Disable remote-controlled window title changing"
#define KT_FEATURES_RESPONSE_TO_REMOTE_TITLE_QUERY   "Response to remote title query (SECURITY):"
#define KT_FEATURES_EMPTY_STRING                     "Empty string"
#define KT_FEATURES_WINDOW_TITLE                     "Host-Title"
#define KT_FEATURES_FULL_DISPLAY_TITLE               "Full Display-Title"
#define KT_FEATURES_DISABLE_REMOTE_CONTROLLED_CLEARING "Disable remote-controlled clearing of scrollback"
#define KT_FEATURES_DISABLE_DESTRUCTIVE_BACKSPACE_ON_SERVER "Disable destructive backspace on server sending ^?"
#define KT_FEATURES_DISABLE_REMOTE_CONTROLLED_CHARACTER_SET "Disable remote-controlled character set configuration"
#define KT_FEATURES_DISABLE_ARABIC_TEXT_SHAPING      "Disable Arabic text shaping"
#define KT_FEATURES_DISABLE_BIDIRECTIONAL_TEXT_DISPLAY "Disable bidirectional text display"
#define KT_FEATURES_DISABLE_BRACKETED_PASTE_MODE     "Disable bracketed paste mode"
#define KT_FEATURES_DISABLE_FOCUS_REPORTING          "Disable focus reporting"
#define KT_FEATURES_SYNC_OUTPUT_MAX_HOLD             "Synchronized output (mode 2026) max hold, ms:"
/* Terminal/Notifications: notifications from the host (kitty/kitty_hostnotify.c) */
#define KT_FEATURES_HOSTNOTIFY_GROUP                 "Notifications from the host"
#define KT_FEATURES_HOSTNOTIFY                       "Desktop notifications (OSC 9, 777, 99, 7501, 3008)"
#define KT_FEATURES_HOSTNOTIFY_OFF                   "Off"
#define KT_FEATURES_HOSTNOTIFY_UNFOCUSED             "When not focused"
#define KT_FEATURES_HOSTNOTIFY_ALWAYS                "Always"
#define KT_FEATURES_TASKBAR_PROGRESS                 "Progress and status on the taskbar button (OSC 9;4, 7501)"
/* Terminal/Shell Integration: the panel title and its pointer to OSC 7 */
#define KT_FEATURES_SHELLINT_GROUP                   "Shell Integration"
#define KT_FEATURES_SHELLINT_OSC7                    "Track remote directory (OSC 7): Connection > File-Transfer-Settings."
#define KT_FEATURES_FAILED_MARKS                     "Mark failed commands (OSC 133)"
#define KT_FEATURES_CTX_FAIL_NOTICE                  "Notice for failed commands (OSC 3008)"
#define KT_FEATURES_CTX_ROOT_FRAME                   "Red frame while the host reports root (OSC 3008)"
#define KT_FEATURES_CTX_ROOT_TINT                    "Tinted background as root or as a switched user (OSC 3008)"
#define KT_FEATURES_CTX_BREADCRUMB                   "Context breadcrumb in the title bar (OSC 3008)"
/* terminal/kitty_osc.c: the notice for a failed command (OSC 3008) */
#define KT_CTX3008_FAILED                            "Command failed"
#define KT_CTX3008_CRASHED                           "Command crashed"
#define KT_CTX3008_STATUS                            "exit status %d"
/* kitty/kitty_switchnotice.c: the one-line notice in the window when the
 * host switches the user (OSC 3008: the frame and the tint turn red or
 * yellow) */
#define KT_CTX3008_NOTICE_ROOT                       "OSC 3008 user-context: root - active"
#define KT_CTX3008_NOTICE_USER                       "OSC 3008 user-context switch: %s"
#define KT_FEATURES_IMAGES_GROUP                     "Images shown in the terminal"   /* the Image Protocols panel title */
#define KT_FEATURES_KITTY_GRAPHICS                   "Show inline images (kitty graphics protocol)"
#define KT_FEATURES_ITERM_IMAGES                     "Show inline images (iTerm2 OSC 1337)"
#define KT_FEATURES_SIXEL_IMAGES                     "Show inline images (Sixel)"
#define KT_HOSTNOTIFY_LOG_DROPPED                    "Notifications from the host: %d dropped (more than one in 2 seconds)."
/* Program status (OSC 7501): the taskbar overlay's text and the notice */
#define KT_PST_WORKING                               "Working"
#define KT_PST_DONE                                  "Finished"
#define KT_PST_ERROR                                 "Failed"
#define KT_PST_BLOCKED                               "Waiting for input"
#define KT_PST_BLOCKED_PERMISSION                    "Waiting for permission"
#define KT_PST_BLOCKED_QUESTION                      "Waiting for an answer"
#define KT_PST_BLOCKED_AUTH                          "Waiting for login"
#define KT_PST_NOTICE_FMT                            "%s: %s"
/* OSC 9;4 progress turned to error or paused: the in-window notice
 * (kitty/kitty_switchnotice.c), the percentage only when the sequence
 * carried one */
#define KT_PROG94_ERROR_AT                           "OSC 9;4 progress: error at %d%%"
#define KT_PROG94_ERROR                              "OSC 9;4 progress: error"
#define KT_PROG94_PAUSED_AT                          "OSC 9;4 progress: paused at %d%%"
#define KT_PROG94_PAUSED                             "OSC 9;4 progress: paused"
/* The program-status notice: its button, and the one-time line about the
 * title bar (shown while [KiTTY] wintitle is off); the Event Log record. */
#define KT_PST_GOTO                                  "Go to the window"
#define KT_PST_TITLE_LEAD                            "The title bar can show this too."
#define KT_PST_TITLE_LINK                            "Show it in the title"
#define KT_PST_LOG_FMT                               "Program status: %s"
/* The program status overlay (kitty_psoverlay.c): its header, the state
 * column and the detail line of a row. */
#define KT_PSO_HEAD                                  "Program status - %s"
#define KT_PSO_JOBS                                  "%d jobs"
#define KT_PSO_MORE                                  "and %d more"
#define KT_PSO_DETAIL                                "%s - %s"
#define KT_PSO_WORKING                               "working"
#define KT_PSO_DONE                                  "done"
#define KT_PSO_FAILED                                "failed"
#define KT_PSO_WAITING                               "waiting for you"
#define KT_PSO_PERMISSION                            "waiting for permission"
#define KT_PSO_QUESTION                              "waiting for an answer"
#define KT_PSO_LOGIN                                 "waiting for login"

/* Window */
#define KT_WINDOW_SET_THE_SIZE                       "Set the size of the window"
#define KT_WINDOW_COLUMNS                            "Columns"
#define KT_WINDOW_ROWS                               "Rows"
#define KT_WINDOW_CONTROL_THE_SCROLLBACK             "Control the scrollback in the window"
#define KT_WINDOW_LINES_OF_SCROLLBACK                "Lines of scrollback"
#define KT_WINDOW_DISPLAY_SCROLLBAR                  "Display scrollbar"
#define KT_WINDOW_LINES_SCROLLED_PER_WHEEL_TURN      "Lines scrolled per wheel turn"
#define KT_WINDOW_1_HALF_A_SCREEN                    "-1 = half a screen (the default), -2 = a whole screen,"
#define KT_WINDOW_OR_A_POSITIVE_NUMBER               "or a positive number of lines."
#define KT_WINDOW_RESET_SCROLLBACK_ON_KEYPRESS       "Reset scrollback on keypress"
#define KT_WINDOW_RESET_SCROLLBACK_ON_DISPLAY_ACTIVITY "Reset scrollback on display activity"
#define KT_WINDOW_PUSH_ERASED_TEXT_INTO_SCROLLBACK   "Push erased text into scrollback"
#define KT_WINDOW_TURN_OFF_WHERE_A_CLEARED           "Turn off where a cleared screen must not stay readable."
#define KT_WINDOW_REWRAP                             "Re-wrap lines when the width changes"

/* Window/Appearance */
#define KT_APPEARANCE_ADJUST_THE_USE                 "Adjust the use of the cursor"
#define KT_APPEARANCE_CURSOR_APPEARANCE              "Cursor appearance:"
#define KT_APPEARANCE_BLOCK                          "Block"
#define KT_APPEARANCE_UNDERLINE                      "Underline"
#define KT_APPEARANCE_VERTICAL_LINE                  "Vertical line"
#define KT_APPEARANCE_CURSOR_BLINKS                  "Cursor blinks"
#define KT_APPEARANCE_EASE_BLINKING                  "Ease blinking"
#define KT_APPEARANCE_FONT_SETTINGS                  "Font settings"
#define KT_APPEARANCE_FONT_USED_IN_THE_TERMINAL      "Font used in the terminal window"
#define KT_APPEARANCE_ADJUST_THE_USE_2               "Adjust the use of the mouse pointer"
#define KT_APPEARANCE_HIDE_MOUSE_POINTER_WHEN_TYPING "Hide mouse pointer when typing in window"
#define KT_APPEARANCE_ADJUST_THE_WINDOW_BORDER       "Adjust the window border"
#define KT_APPEARANCE_GAP_BETWEEN_TEXT_AND_WINDOW    "Gap between text and window edge:"

/* Window/Title & Icon */
#define KT_TITLE_WINDOW_TITLE_AND_ICON_OPTIONS       "Window Title and Icon Options"
#define KT_TITLE_ADJUST_THE_BEHAVIOUR                "Adjust the behaviour of the window title"
#define KT_TITLE_WINDOW_TITLE                        "Window title:"
#define KT_TITLE_PLACEHOLDERS_H_S                    "Placeholders (%h, %s, ...)"
#define KT_TITLE_COMBINE                             "Combine Host-Title and Window-Title:"
#define KT_TITLE_COMBINE_OFF                         "Off"
#define KT_TITLE_COMBINE_CFG_FIRST                   "Configured first"
#define KT_TITLE_COMBINE_HOST_FIRST                  "Host first"
#define KT_TITLE_COMBINE_NO_HOST                     "No Host-Title: remote title changing is disabled."
#define KT_TITLE_TERMINAL_FEATURES                   "Terminal Features..."
#define KT_TITLE_ICON_TITLE                          "Icon-Title:"
#define KT_TITLE_SEPARATE_WINDOW_AND_ICON_TITLES     "Host may set window and taskbar titles separately"
#define KT_TITLE_WINDOW_NAME                         "Terminal Name base (%KITTY_WINDOW%):"
#define KT_TITLE_WINDOW_NAME_MOVED                   "Terminal Name base: Connection > Login > Environment"

/* Window/Behaviour */
#define KT_BEHAVIOUR_CLOSING_THE_WINDOW              "Closing the window"
#define KT_BEHAVIOUR_REMEMBERING                     "Remembering"
#define KT_BEHAVIOUR_WARN_BEFORE_CLOSING_WINDOW      "Warn before closing window"
#define KT_BEHAVIOUR_SEND_TO_TRAY_ON_STARTUP         "Send to tray on startup"
#define KT_BEHAVIOUR_MAXIMIZE_ON_STARTUP             "Maximize on startup"
#define KT_BEHAVIOUR_FULL_SCREEN_ON_STARTUP          "Full screen on startup"
#define KT_BEHAVIOUR_SWITCH_KITTY_WINDOWS_WITH_CTRL  "Switch Terminal Windows using Ctrl+TAB"
#define KT_BEHAVIOUR_WINDOW_BUTTONS_FOR_KIOSK        "Window buttons (for kiosk or embedded use)"
#define KT_BEHAVIOUR_SYSTEM_MENU_OFF_HIDES_ALL       "System menu"
#define KT_BEHAVIOUR_ALLOW_CLOSING_ALSO_DISABLES     "Allow closing (also disables the X and Alt+F4)"
#define KT_BEHAVIOUR_MINIMIZE_BUTTON                 "Minimize button"
#define KT_BEHAVIOUR_MAXIMIZE_BUTTON                 "Maximize button"
/* Which entries the window menu's Tools submenu shows. Window behaviour, not
 * a transfer setting: it decides what the MENU holds, not how a file moves. */
#define KT_BEHAVIOUR_TOOLS_MENU                      "Terminal Windows Tools Menu"
#define KT_BEHAVIOUR_TOOLS_SENDFILE                  "Send File (kscp)"
#define KT_BEHAVIOUR_TOOLS_GETFILE                   "Get File (kscp)"
#define KT_BEHAVIOUR_TOOLS_WINSCP                    "Start WinSCP"
#define KT_BEHAVIOUR_TOOLS_FILEZILLA                 "Start FileZilla"

/* Window/Transparency */
#define KT_BACKGROUND_TITLE                          "Background, Pictures and More"
#define KT_TRANSPARENCY_TRANSPARENCY_SETTING         "Transparency setting"
#define KT_TRANSPARENCY_TRANSPARENCY                 "Transparency:"
#define KT_TRANSPARENCY_FROM_0_VISIBLE_TO_255        "from 0 (visible) to 255 (transparent)"
#define KT_TRANSPARENCY_1_TO_DISABLE_COMPLETELY      "-1 to disable completely"

/* Window/Hyperlinks */
#define KT_HYPERLINKS_OPTIONS_CONTROLLING_CLICKABLE_URL_HYPERLINKS "Options controlling clickable URL hyperlinks"
#define KT_HYPERLINKS_HYPERLINK_BEHAVIOUR            "Hyperlink behaviour"
#define KT_HYPERLINKS_REQUIRE_CTRL_KEY_TO_CLICK      "Require Ctrl key to click hyperlinks"
#define KT_HYPERLINKS_UNDERLINE_HYPERLINKS           "Underline hyperlinks:"
/* HyperlinkUnderline: 1 Always (the old "on"), 2 On hover, 0 Never (the old "off") */
#define KT_HYPERLINKS_UNDERLINE_ALWAYS               "Always"
#define KT_HYPERLINKS_UNDERLINE_HOVER                "On hover"
#define KT_HYPERLINKS_UNDERLINE_NEVER                "Never"
#define KT_HYPERLINKS_SHOW_HAND_CURSOR_WHEN_HOVERING "Show hand cursor when hovering over hyperlinks"
#define KT_HYPERLINKS_USE_THE_DEFAULT_BROWSER        "Use the default browser"
#define KT_HYPERLINKS_OTHER_BROWSER                  "Other browser:"
#define KT_HYPERLINKS_SELECT_BROWSER_EXECUTABLE      "Select browser executable"
#define KT_HYPERLINKS_USE_THE_DEFAULT_REGULAR_EXPRESSION "Use the default regular expression"
#define KT_HYPERLINKS_CUSTOM_REGEX                   "Custom regex:"
/* The red line under "Custom regex:" while the field does not compile; %s is
 * the engine's error ("unmatched ()"). One line: the height is fixed at layout. */
#define KT_HYPERLINKS_REGEX_ERROR_FMT                "Invalid regex: %s"
#define KT_HYPERLINKS_RESET_REGEX                    "Reset to KiTTY++ default"
/* Where links come from: the regular expression over the text, and OSC 8 */
#define KT_HYPERLINKS_SCAN                           "Detect URLs in the output (regex)"
#define KT_HYPERLINKS_OSC8                           "Allow OSC 8 hyperlinks"
#define KT_HYPERLINKS_PREVIEW                        "Show the target of OSC 8 hyperlinks on hover"
/* HyperlinkConfirm: when opening a link needs the confirmation */
#define KT_HYPERLINKS_CONFIRM                        "Confirmation before opening a link:"
#define KT_HYPERLINKS_CONFIRM_ALWAYS                 "Always"
#define KT_HYPERLINKS_CONFIRM_RISKY                  "When the link looks risky"
#define KT_HYPERLINKS_CONFIRM_NONWEB                 "Only for non-web links"
/* The confirmation before an OSC 8 link opens: its text is not its target,
 * or its scheme is not http, https, ftp or mailto. The target itself is in
 * the read-only field under this line. */
#define KT_OSC8_CONFIRM_CAPTION                      "Open link"
#define KT_OSC8_CONFIRM_TEXT                         "Open the following Link?"
/* red, under the question, when the scheme is not a browser's: %s = scheme */
#define KT_OSC8_CONFIRM_WARN_SCHEME                  "\"%s:\" links do not open in a browser: Windows starts the program registered for them."
#define KT_OSC8_CONFIRM_WARN_SSH                     "ssh: links start a connection the host chose."
#define KT_OSC8_CONFIRM_WARN_FILE                    "file: links open a file on this computer."
/* red: the link's text shows one host, its target goes to another.
 * %s = the host in the text, %s = the target's host */
#define KT_OSC8_CONFIRM_WARN_TEXTHOST                "The text shows %s, the link goes to %s."
#define KT_OSC8_CONFIRM_WARN_PUNYCODE                "The host is written in punycode: it may imitate another name."
/* red: a user name (and password) before the host; %s = host, %s = user */
#define KT_OSC8_CONFIRM_WARN_USERINFO                "The link logs in to %s as %s."
/* red: the target's query carries a second address with another owner;
 * %s = that address's host */
#define KT_OSC8_CONFIRM_WARN_REDIRECT                "The link forwards to another host: %s."
/* event log, a link the regular expression found; %s = the reason */
#define KT_URL_LOG_REFUSED                           "Link not opened: %s"
/* the first line of the box's field and of a long target's tip. %s = host */
#define KT_OSC8_HOST_LINE                            "Host: %s"
/* why a target was refused, for the event log line below */
#define KT_OSC8_REFUSED_MALFORMED                    "malformed target"
#define KT_OSC8_REFUSED_NUMERIC                      "a host written as a number or encoded"
/* event log, the first refused target of a window only */
#define KT_OSC8_LOG_REFUSED                          "OSC 8 link not opened: %s"
/* An OSC 8 file://host/path link whose host is not this PC (GNU ls
 * --hyperlink): kitty_url.c kitty_url_file_box, kitty_xfer.c
 * kitty_xfer_file_link. The window: caption KT_OSC8_CONFIRM_CAPTION, the
 * host line and the link in the field. %s = the link's host */
#define KT_OSC8_FILE_NOMATCH                         "The host %s of this file:// link cannot be matched to the current session."
/* red, under the field; %s = the link's host */
#define KT_OSC8_FILE_WARN_SMB                        "Opening sends your Windows login to %s (SMB)."
/* a path with characters outside ASCII: Copy path and Close only */
#define KT_OSC8_FILE_NONASCII                        "The path has characters outside ASCII: it can be copied, not downloaded yet."
#define KT_OSC8_FILE_BTN_OPEN                        "Open"
#define KT_OSC8_FILE_BTN_COPY                        "Copy path"
#define KT_OSC8_FILE_BTN_CLOSE                       "Close"
/* notices; %s = the remote path, or Windows' reason */
#define KT_OSC8_FILE_COPIED                          "Copied to the clipboard: %s"
#define KT_OSC8_FILE_COPY_FAILED                     "The path could not be copied to the clipboard: %s"
/* a folder on the server, neither WinSCP nor FileZilla found: the listing
 * (kscp -ls) follows in the transfer window. A terminal Event Log line
 * (kitty/kitty_evclass.c: notable), %s = the folder */
#define KT_OSC8_FILE_LOG_NO_FOLDER_PROGRAM           "OSC 8 folder link: no program for folders is installed (WinSCP or FileZilla), the path is on the clipboard: %s"
/* event log: what the click found. %s = the link's host, %s = the signal
 * that matched it (one of KT_OSC8_FILE_BY_*) */
#define KT_OSC8_FILE_LOG_MATCH                       "OSC 8 file link: %s is the session's server (%s)."
#define KT_OSC8_FILE_LOG_NOMATCH                     "OSC 8 file link: %s is not matched to the session's server."
/* %s = the host the shell is on now */
#define KT_OSC8_FILE_LOG_MOVED                       "OSC 8 file link: the shell is on another host (%s)."
#define KT_OSC8_FILE_LOG_MOVED_UNNAMED               "OSC 8 file link: the shell is on another host."
/* the probe starts (once a session) */
#define KT_OSC8_FILE_LOG_PROBE_RUN                   "OSC 8 file link: klink runs hostname on the server."
/* %s = why klink gave no host name (KT_OSC8_FILE_PROBE_*, or klink's last line) */
#define KT_OSC8_FILE_LOG_PROBE_FAIL                  "OSC 8 file link: no host name from klink: %s"
#define KT_OSC8_FILE_BY_CTX3008                      "OSC 3008 hostname"
#define KT_OSC8_FILE_BY_OSC7                         "OSC 7"
#define KT_OSC8_FILE_BY_REMOTEHOST                   "OSC 1337 RemoteHost"
#define KT_OSC8_FILE_BY_TITLE                        "window title"
#define KT_OSC8_FILE_BY_HOSTNAME                     "Host Name"
#define KT_OSC8_FILE_BY_DNS                          "DNS"
#define KT_OSC8_FILE_BY_PROBE                        "klink hostname"
#define KT_OSC8_FILE_PROBE_NOLOGIN                   "no login without a prompt"
#define KT_OSC8_FILE_PROBE_TIMEOUT                   "no answer within 3 seconds"
#define KT_OSC8_FILE_PROBE_EMPTY                     "no output"
/* %s = the path of klink.exe beside kitty.exe */
#define KT_OSC8_FILE_PROBE_NOKLINK                   "not found: %s"
/* %s = Windows' reason */
#define KT_OSC8_FILE_PROBE_NOSTART                   "klink.exe did not start: %s"

/* Window/Appearance */
#define KT_APPEARANCE_WHERE_THE_WINDOW_OPENS         "Where the window opens"
#define KT_APPEARANCE_OPTIONS_CONTROLLING_WHERE_THE_WINDOW "Options controlling where the window opens"
/* Moved here from Window > Behaviour: per session and per monitor layout,
 * position and columns x rows. "[ColxRow]" in the note is literal, on
 * purpose. */
#define KT_APPEARANCE_REMEMBER_WINDOW_POSITION       "Remember window position and size"
#define KT_APPEARANCE_REMEMBER_NOTE                  "Saves the Terminal position for this monitor layout on close, " \
        "also stores dimension [ColxRow]"
#define KT_APPEARANCE_OPEN_THE_WINDOW                "Open the window at a fixed position"
#define KT_APPEARANCE_TOP                            "Top:"
#define KT_APPEARANCE_LEFT                           "Left:"
#define KT_APPEARANCE_A_FIXED_POSITION_WINS_OVER     "Wins over \"Remember window position and size\". Off-screen is " \
        "moved onto the nearest monitor."

/* Window/Icon */
#define KT_ICON_DEFINE_THE_WINDOW_ICON               "Define the window icon"
#define KT_ICON_ICON_FROM_INTERNAL_RESOURCES         "Icon"
#define KT_ICON_EXTERNAL_ICON_FILE                   "External icon file:"
#define KT_ICON_SELECT_ICON_FILE                     "Select icon file"
/* hknet/KiTTY#62: the button beside the number with its picker box
 * (kitty_iconpick.c); %s = the file the icons come from */
#define KT_ICON_CHOOSE                               "Choose..."
#define KT_ICONPICK_TITLE                            "Choose an icon"
#define KT_ICONPICK_FROM_FMT                         "Icons in %s"
#define KT_ICONPICK_THIS_PROGRAM                     "this program"
#define KT_ICONPICK_NONE                             "No icons in this file."
#define KT_ICONPICK_OK                               "OK"
#define KT_ICONPICK_CANCEL                           "Cancel"

/* Window/Back.&Image */
#define KT_BACK_IMAGE_BACKGROUND_SETTINGS            "Background settings"
#define KT_BACK_IMAGE_BACKGROUND_STYLE               "Background Style:"
#define KT_BACK_IMAGE_SOLID                          "Solid"
#define KT_BACK_IMAGE_DESKTOP                        "Desktop"
#define KT_BACK_IMAGE_IMAGE                          "Image"
#define KT_BACK_IMAGE_DESKTOP_AND_IMAGE_SETTINGS     "Desktop and image settings"
#define KT_BACK_IMAGE_OPACITY_NEGATIVE_WITH_IMAGE    "Opacity: (negative with Image for gradient)"
#define KT_BACK_IMAGE_SLIDESHOW                      "Slideshow:"
#define KT_BACK_IMAGE_IMAGE_SETTINGS                 "Image settings"
#define KT_BACK_IMAGE_IMAGE_FILE_OR_RRGGBB           "Image file: (or #RRGGBB for gradient)"
#define KT_BACK_IMAGE_SELECT_BACKGROUND_IMAGE_FILE   "Select background image file"
#define KT_BACK_IMAGE_IMAGE_PLACEMENT                "Image placement:"
#define KT_BACK_IMAGE_TILE                           "Tile"
#define KT_BACK_IMAGE_CENTER                         "Center"
#define KT_BACK_IMAGE_STRETCH                        "Stretch"
#define KT_BACK_IMAGE_ABSOLUTE_X_Y                   "Absolute (X,Y)"
#define KT_BACK_IMAGE_BLANK_BACK                     "Blank back."
#define KT_BACK_IMAGE_STRETCH_2                      "Stretch+"
#define KT_BACK_IMAGE_ABSOLUTE_LEFT_X                "Absolute Left (X):"
#define KT_BACK_IMAGE_ABSOLUTE_TOP_Y                 "Absolute Top (Y):"
#define KT_BACK_IMAGE_IMAGE_PLACEMENT_IS_RELATIVE    "Image placement is relative to:"
#define KT_BACK_IMAGE_TERMINAL_WINDOW                "Terminal Window"

/* Window/Charset translation */
#define KT_CHARSET_TRANSLATION_OPTIONS_CONTROLLING_CHARACTER_SET_TRANSLATION "Options controlling character set translation"
#define KT_CHARSET_TRANSLATION_CHARACTER_SET_TRANSLATION "Character set translation"
#define KT_CHARSET_TRANSLATION_REMOTE_CHARACTER_SET  "Remote character set:"
#define KT_CHARSET_TRANSLATION_TREAT_CJK_AMBIGUOUS_CHARACTERS "Treat CJK ambiguous characters as wide"
#define KT_CHARSET_TRANSLATION_HANDLING_OF_LINE_DRAWING_CHARACTERS "Handling of line drawing characters:"
#define KT_CHARSET_TRANSLATION_USE_UNICODE_LINE_DRAWING_CODE "Use Unicode line drawing code points"
#define KT_CHARSET_TRANSLATION_POOR_MAN_S_LINE_DRAWING "Poor man's line drawing (+, - and |)"
#define KT_CHARSET_TRANSLATION_COPY_AND_PASTE_LINE_DRAWING "Copy and paste line drawing characters as lqqqk"
#define KT_CHARSET_TRANSLATION_ENABLE_VT100_LINE_DRAWING_EVEN "Enable VT100 line drawing even in UTF-8 mode"

/* Window/Copy & Paste */
#define KT_SELECTION_OPTIONS_CONTROLLING_COPY_AND_PASTE "Options controlling copy and paste"
#define KT_SELECTION_CONTROL_USE_OF_MOUSE            "Control use of mouse"
#define KT_SELECTION_SHIFT_OVERRIDES_APPLICATION_S_USE "Shift overrides application's use of mouse"
#define KT_SELECTION_DEFAULT_SELECTION_MODE_ALT_DRAG "Default selection mode (Alt+drag does the other one):"
#define KT_SELECTION_RECTANGULAR_BLOCK               "Rectangular block"
#define KT_SELECTION_ASSIGN_COPY_PASTE_ACTIONS       "Assign copy/paste actions to clipboards"
#define KT_SELECTION_CONTROL_PASTING_OF_TEXT         "Control pasting of text from clipboard to terminal"
#define KT_SELECTION_PERMIT_CONTROL_CHARACTERS_IN_PASTED "Permit control characters in pasted text"
#define KT_SELECTION_RUNNING_THE_CLIPBOARD           "Running the clipboard as a local command (Ctrl+F5)"
#define KT_SELECTION_CONFIRM_BEFORE_RUNNING_THE_CLIPBOARD "Confirm before running the clipboard as a command"
#define KT_SELECTION_SHOW_A_TRAY_NOTIFICATION_AFTER  "Show a tray notification after running a clipboard command"

/* Window/Copy & Paste/Remote clipboard */
#define KT_REMOTE_CLIPBOARD_WHAT_A_REMOTE_HOST_MAY   "What a remote host may do with your clipboard"
#define KT_REMOTE_CLIPBOARD_PERMISSIONS              "Permissions"
#define KT_REMOTE_CLIPBOARD_FAR2L_SHARED_CLIPBOARD   "far2l shared clipboard:"
/* the button under it: empties Far2lClientIds */
#define KT_REMOTE_CLIPBOARD_FAR2L_FORGET             "Forget always-allowed far2l clients"
#define KT_REMOTE_CLIPBOARD_DENY                     "Deny"
#define KT_REMOTE_CLIPBOARD_ALLOW                    "Allow"
#define KT_REMOTE_CLIPBOARD_ASK                      "Ask"
#define KT_REMOTE_CLIPBOARD_WRITES_HOST_SETS_YOUR_CLIPBOARD "Writes - host sets your clipboard (OSC 52):"
#define KT_REMOTE_CLIPBOARD_READS_HOST_ASKS_FOR_YOUR "Reads - host asks for your clipboard (OSC 52):"
#define KT_REMOTE_CLIPBOARD_ONLY_WHILE_THIS_WINDOW_HAS "Only while the terminal window has focus"
/* under the focus checkbox: what Allow for reads means */
#define KT_REMOTE_CLIPBOARD_READS_ALLOW_NOTE         "\"Only while the terminal window has focus\" stops reads while " \
        "the terminal window is in the background. With Allow, a program in this " \
        "terminal window reads the clipboard as soon as the terminal window has the " \
        "focus, a password copied for another program included. Ask is recommended."
/* KiTTY far2l images: per session, on the same panel as the far2l clipboard */
#define KT_REMOTE_CLIPBOARD_SHOW_FAR2L_IMAGES        "Show far2l images"

/* Window/Copy & Paste/Remote clipboard/Limits */
#define KT_LIMITS_BOUNDS_ON_WHAT_A_PERMITTED         "Bounds on what a permitted host can do"
#define KT_LIMITS_ANY_PROTOCOL_OSC_52_OSC            "Any protocol (OSC 52, OSC 5522, far2l)"
#define KT_LIMITS_LARGEST_PAYLOAD_IN_MB              "Largest payload, in MB:"
#define KT_LIMITS_MOST_WRITES_PER_SECOND_0           "Most writes per second (0 = no limit):"
#define KT_LIMITS_A_GRANTED_CLIPBOARD_READ           "A granted clipboard read"
#define KT_LIMITS_GRANT_OFFERED_IN_MINUTES           "Grant offered, in minutes:"
#define KT_LIMITS_GRANT_OFFERED_IN_REQUESTS          "Grant offered, in requests:"
#define KT_LIMITS_SHORTEST_GAP_BETWEEN_READS         "Shortest gap between reads, in seconds:"
#define KT_LIMITS_MOST_READS_PER_WINDOW_0            "Most reads per window (0 = no limit):"
#define KT_LIMITS_UNANSWERED_PROMPT_EXPIRES_IN_SECONDS "Unanswered prompt expires, in seconds:"
#define KT_LIMITS_MOST_PROMPTS_PER_TEN_SECONDS       "Most prompts per ten seconds:"
/* two rows: the editbox label cannot wrap, and the one-line form did not fit */
#define KT_LIMITS_PASTE_EVENTS_TEXT                  "Paste events are read without a dialog for"
#define KT_LIMITS_PASTE_EVENTS_DISARM_MINUTES        "this many minutes (0 = always):"
#define KT_LIMITS_PASTE_TOKEN_SECONDS                "Paste token valid for, in seconds:"

/* Window/Copy & Paste/Remote clipboard/Notifications */
#define KT_NOTICES_ABOUT_REMOTE_CLIPBOARD "Notifications about remote clipboard use"
#define KT_NOTICES_TITLE_BAR                         "Title bar"
#define KT_NOTICES_MARK_WHILE_A_PERMISSION           "Mark while a permission is live  (end, in brackets)"
#define KT_NOTICES_ALSO_MARK_A_STANDING_ALLOW        "Also mark a standing \"Allow\""
#define KT_NOTICES_MARK_WHEN_THE_HOST_ACTUALLY       "Mark when the host actually uses it  (front)"
#define KT_NOTICES_THAT_MARKER_STAYS_UP              "That marker stays up, in seconds:"
#define KT_NOTICES_TINT_THE_TITLE_BAR                "Tint the title bar and border (Windows 11 only)"
#define KT_NOTICES_NOTIFICATION_AREA                 "Notification area"
#define KT_NOTICES_SHOW_TRAY_NOTIFICATIONS_FOR_CLIPBOARD "Show tray notifications for clipboard events"

/* Window/Copy & Paste/Character classes */
#define KT_COPY_CLASSES_EXPLAIN                      "These Classes decide which characters can be combined to words. " \
        "Selecting words in the Terminal is steered by these Classes."
#define KT_COPY_FORMATTING_OF_COPIED_CHARACTERS      "Formatting of copied characters"
#define KT_COPY_CLASSES_OF_CHARACTER_THAT_GROUP      "Classes of character that group together"
#define KT_COPY_CHARACTER_CLASSES                    "Character classes:"
#define KT_COPY_SET_TO_CLASS                         "Set to class"
#define KT_COPY_SET                                  "Set"

/* Window/Colours */
#define KT_COLOURS_OPTIONS_CONTROLLING_USE_OF_COLOURS "Options controlling use of colours"
#define KT_COLOURS_GENERAL_OPTIONS_FOR_COLOUR_USAGE  "General options for colour usage"
#define KT_COLOURS_ALLOW_TERMINAL_TO_SPECIFY_ANSI    "Allow terminal to specify ANSI colours"
#define KT_COLOURS_ALLOW_TERMINAL_TO_USE_XTERM       "Allow terminal to use xterm 256-colour mode"
#define KT_COLOURS_ALLOW_TERMINAL_TO_USE_24          "Allow terminal to use 24-bit colours"
#define KT_COLOURS_INDICATE_BOLDED_TEXT_BY_CHANGING  "Indicate bolded text by changing:"
#define KT_COLOURS_THE_FONT                          "The font"
#define KT_COLOURS_THE_COLOUR                        "The colour"
#define KT_COLOURS_COLOUR_UNDERLINED_TEXT            "Colour underlined text"
#define KT_COLOURS_COLOUR_SELECTED_TEXT              "Colour selected text"
#define KT_COLOURS_PRECISE_COLOURS                   "Precise colours"
#define KT_COLOURS_SELECT_A_COLOUR                   "Select a colour from the list, and then click the" \
        " Modify button to change its appearance."
#define KT_COLOURS_SELECT_A_COLOUR_TO_ADJUST         "Select a colour to adjust:"
#define KT_COLOURS_RGB_VALUE                         "RGB value:"
#define KT_COLOURS_RED                               "Red"
#define KT_COLOURS_GREEN                             "Green"
#define KT_COLOURS_BLUE                              "Blue"
#define KT_COLOURS_MODIFY                            "Modify"

/* Connection */
#define KT_CONNECTION_OPTIONS_CONTROLLING_THE_CONNECTION "Options controlling the connection"
#define KT_CONNECTION_SENDING_OF_NULL_PACKETS        "Sending of null packets to keep session active"
#define KT_CONNECTION_SECONDS_BETWEEN_KEEPALIVES_0   "Seconds between keepalives (0 to turn off)"
#define KT_CONNECTION_ANTI_IDLE_STRING               "Anti-idle string"
#define KT_CONNECTION_LOW_LEVEL_TCP_CONNECTION_OPTIONS "Low-level TCP connection options"
#define KT_CONNECTION_DISABLE_NAGLE_S_ALGORITHM_TCP  "Disable Nagle's algorithm (TCP_NODELAY option)"
#define KT_CONNECTION_ENABLE_TCP_KEEPALIVES_SO_KEEPALIVE "Enable TCP keepalives (SO_KEEPALIVE option)"
#define KT_CONNECTION_INTERNET_PROTOCOL_VERSION      "Internet protocol version"
#define KT_CONNECTION_IPV4                           "IPv4"
#define KT_CONNECTION_IPV6                           "IPv6"
#define KT_CONNECTION_RECONNECT_OPTIONS              "Reconnect options"
#define KT_CONNECTION_ATTEMPT_TO_RECONNECT_ON_SYSTEM "Attempt to reconnect on system wakeup"
#define KT_CONNECTION_ATTEMPT_TO_RECONNECT_ON_CONNECTION "Attempt to reconnect on connection failure"
#define KT_CONNECTION_CONNECTION_PREPARATION         "Connection preparation"
#define KT_CONNECTION_COMMAND_TO_RUN_BEFORE_CONNECTION "Command to run before connection:"
#define KT_CONNECTION_PORT_KNOCKING_SEQUENCE         "Port knocking sequence:"
#define KT_CONNECTION_A_COMMA_SEPARATED_LIST         "A comma-separated list of port:protocol knocks. " \
        "Protocols are tcp and udp; use s for a pause between " \
        "knocks."
#define KT_CONNECTION_EXAMPLE_2001_TCP_1_S           "Example:  2001:tcp, 1:s, 2002:udp"
/* port knocking (kitty/kitty_knock.c): the Terminal Window's Event Log, and
 * the failures also on a tool's stderr */
#define KT_KNOCK_SENT_FMT         "Port knocking: %s %u sent to %s"
#define KT_KNOCK_SEND_FAILED_FMT  "Port knocking: %s %u to %s failed: %s"
#define KT_KNOCK_ROUTE_PROXY_FMT  "Port knocking: the knocks to %s go through the proxy"
#define KT_KNOCK_PROXY_SENT_FMT   "Port knocking: TCP %u sent to %s through the proxy"
#define KT_KNOCK_PROXY_FAILED_FMT "Port knocking: TCP %u through the proxy failed: %s"
#define KT_KNOCK_PROXY_ANSWER_FMT "Port knocking: TCP %u sent to %s through the proxy (the proxy answered: %s)"
#define KT_KNOCK_PROXY_UNKNOWN_FMT "Port knocking: TCP %u to %s through the proxy: the proxy answered %s - whether the knock arrived is unknown"
#define KT_KNOCK_PROXY_WAIT_FMT   "Port knocking: TCP %u through the proxy: no answer within %u s - next knock"
#define KT_KNOCK_PAUSE_FMT        "Port knocking: pause of %u ms"
#define KT_KNOCK_PAUSE_CUT_FMT    "Port knocking: the pause \"%s\" is longer than %u s - cut to %u s"
#define KT_KNOCK_BAD_FMT          "Port knocking: \"%s\" is not a valid entry (port 1-65535 with tcp or udp, or a pause N:s) - no knock sent, no connection"
#define KT_KNOCK_UDP_PROXY_FMT    "Port knocking: UDP %u cannot go through the proxy - no knock sent, connecting without knocks"
#define KT_KNOCK_TOO_MANY_FMT     "Port knocking: the sequence has more than %u entries - no knock sent, no connection"
#define KT_KNOCK_LOOKUP_FMT       "Port knocking: the address of %s was not found (%s) - no knock sent"
#define KT_KNOCK_DONE             "Port knocking: sequence done"

/* Connection/Data */
#define KT_LOGIN_OPTIONS_CONTROLLING_THE_LOGIN       "Options controlling the login"
#define KT_DATA_DATA_TO_SEND                         "Data to send to the server"
#define KT_DATA_LOGIN_DETAILS                        "Login details"
#define KT_DATA_AUTO_LOGIN_USERNAME                  "Auto-login username"
#define KT_DATA_WHEN_USERNAME_IS_NOT_SPECIFIED       "When username is not specified:"
#define KT_DATA_PROMPT                               "Prompt"
#define KT_DATA_AUTO_LOGIN_PASSWORD                  "Auto-login password"
#define KT_DATA_SHOW_PASSWORD                        "Show password"
#define KT_DATA_AUTO_COMMAND_AFTER_LOGIN             "Auto-command after login"
#define KT_DATA_LOGIN_SCRIPT_WAIT                    "Login script (wait-for and" \
        " send-text, one per line):"
#define KT_DATA_LOAD_SCRIPT_FROM_FILE                "Load script from file..."
#define KT_DATA_TERMINAL_DETAILS                     "Terminal details"
#define KT_DATA_TERMINAL_DETAILS_SENT                "Terminal details sent to the server"
#define KT_DATA_ENVIRONMENT_VARIABLES_SENT           "Environment variables"
#define KT_DATA_HEADER_NAME                          "Name"
#define KT_DATA_HEADER_CONTENT                       "Content"
#define KT_DATA_TERMINAL_TYPE_STRING                 "Terminal-type string"
#define KT_DATA_TERMINAL_SPEEDS                      "Terminal speeds"
#define KT_DATA_ENVIRONMENT_VARIABLES                "Environment variables"
#define KT_DATA_VARIABLE                             "Variable"
#define KT_DATA_VALUE                                "Value"
#define KT_DATA_ADD                                  "Add"
#define KT_DATA_REMOVE                               "Remove"

/* Connection/Proxy */
#define KT_PROXY_OPTIONS_CONTROLLING_PROXY_USAGE     "Options controlling proxy usage"
#define KT_PROXY_NAMED_PROXIES_PROXY_TEMPLATES       "Named Proxies (proxy templates)"
#define KT_PROXY_EDIT_NAMED_PROXIES                  "Edit named proxies..."
#define KT_PROXY_THIS_SESSION_S_OWN_PROXY            "This session's own proxy"
#define KT_PROXY_NAMED_PROXY_PRE_SETS                "Named proxy pre-sets"
#define KT_PROXY_LOAD                                "Load"
#define KT_PROXY_PROXY_TYPE                          "Proxy type:"
#define KT_PROXY_PROXY_HOSTNAME                      "Proxy hostname"
#define KT_PROXY_PORT                                "Port"
#define KT_PROXY_EXCLUDE_HOSTS_IPS                   "Exclude Hosts/IPs"
#define KT_PROXY_CONSIDER_PROXYING_LOCAL_HOST_CONNECTIONS "Consider proxying localhost connections"
#define KT_PROXY_DO_DNS_NAME_LOOKUP                  "Do DNS name lookup at proxy end:"
#define KT_PROXY_NO                                  "No"
#define KT_PROXY_YES                                 "Yes"
#define KT_PROXY_USERNAME                            "Username"
#define KT_PROXY_PASSWORD                            "Password"
#define KT_PROXY_COMMAND_TO_SEND_TO_PROXY            "Command to send to proxy (for some types)"
#define KT_PROXY_PRINT_PROXY_DIAGNOSTICS             "Print proxy diagnostics " \
        "in the terminal window"
#define KT_PROXY_ONLY_UNTIL_SESSION_STARTS           "Only until session starts"

/* Application/Workplace Proxy */
#define KT_WORKPLACE_PROXY_WORKPLACE_PROXY_MODE_APPLICATION_WIDE "Workplace proxy mode (application-wide)"
#define KT_WORKPLACE_PROXY_WHILE_IT_IS_ON_EVERY      "While on, EVERY connection uses the proxy below. No " \
        "session is changed."
#define KT_WORKPLACE_PROXY_PROXY_FOR_EVERYTHING      "Proxy for everything:"
#define KT_WORKPLACE_PROXY_SWITCH_OFF_AFTER          "Switch off after:"
#define KT_WORKPLACE_PROXY_SWITCH                    "Switch on"
#define KT_WORKPLACE_PROXY_NEEDS_NAMED               "Named Proxies need to be configured first."

/* Connection/SSH */
#define KT_SSH_OPTIONS_CONTROLLING_SSH_CONNECTIONS   "Options controlling SSH connections"
#define KT_SSH_NOTHING_ON_THIS_PANEL_MAY             "Nothing on this panel may be reconfigured in mid-" \
        "session; it is only here so that sub-panels of it can " \
        "exist without looking strange."
#define KT_SSH_REMOTE_COMMAND                        "Remote command:"
#define KT_SSH_REMOTE_COMMAND_IS_SUBSYSTEM           "The command names a subsystem"
#define KT_SSH_PROTOCOL_OPTIONS                      "Protocol options"
#define KT_SSH_DON_T_START_A_SHELL                   "Don't start a shell or command at all"
#define KT_SSH_ENABLE_COMPRESSION                    "Enable compression"
#define KT_SSH_SHARING_AN_SSH_CONNECTION_BETWEEN     "Sharing an SSH connection between KiTTY++ tools"
#define KT_SSH_SHARE_SSH_CONNECTIONS_IF_POSSIBLE     "Share SSH connections if possible"
#define KT_SSH_PERMITTED_ROLES_IN_A_SHARED           "Permitted roles in a shared connection:"
#define KT_SSH_UPSTREAM_CONNECTING_TO_THE_REAL       "Upstream (connecting to the real server)"
#define KT_SSH_DOWNSTREAM_CONNECTING_TO_THE_UPSTREAM "Downstream (connecting to the upstream KiTTY++)"
#define KT_SSH_SSH_PROTOCOL_VERSION                  "SSH protocol version:"
#define KT_SSH_2                                     "2"
#define KT_SSH_1_INSECURE                            "1 (INSECURE)"

/* Connection/SSH/Kex */
#define KT_KEX_OPTIONS_CONTROLLING_SSH_KEY_EXCHANGE  "Options controlling SSH key exchange"
#define KT_KEX_KEY_EXCHANGE_ALGORITHM_OPTIONS        "Key exchange algorithm options"
#define KT_KEX_ALGORITHM_SELECTION_POLICY            "Algorithm selection policy:"
#define KT_KEX_WARN_IF_KEY_EXCHANGE                  "Warn if Key Exchange is not post-quantum secure"
#define KT_KEX_ATTEMPT_GSSAPI_KEY_EXCHANGE           "Attempt GSSAPI key exchange"
#define KT_KEX_OPTIONS_CONTROLLING_KEY_RE_EXCHANGE   "Options controlling key re-exchange"
#define KT_KEX_MAX_MINUTES_BEFORE_REKEY_0            "Max minutes before rekey (0 for no limit)"
#define KT_KEX_MINUTES_BETWEEN_GSS_CHECKS_0          "Minutes between GSS checks (0 for never)"
#define KT_KEX_MAX_DATA_BEFORE_REKEY_0               "Max data before rekey (0 for no limit)"
#define KT_KEX_USE_1M_FOR_1_MEGABYTE                 "(Use 1M for 1 megabyte, 1G for 1 gigabyte etc)"

/* Connection/SSH/Host keys */
#define KT_HOST_KEYS_OPTIONS_CONTROLLING_SSH_HOST_KEYS "Options controlling SSH host keys"
#define KT_HOST_KEYS_HOST_KEY_ALGORITHM_PREFERENCE   "Host key algorithm preference"
#define KT_HOST_KEYS_PREFER_ALGORITHMS_FOR_WHICH     "Prefer algorithms for which a host key is known"
#define KT_HOST_KEYS_MANUALLY_CONFIGURE_HOST_KEYS    "Manually configure host keys for this connection"
#define KT_HOST_KEYS_HOST_KEYS_OR_FINGERPRINTS       "Host keys or fingerprints to accept:"
#define KT_HOST_KEYS_KEY                             "Key"
#define KT_HOST_KEYS_ACCEPT_NEW                      "Accept new host keys"
#define KT_HOST_KEYS_ADD_KEY                         "Add key"
#define KT_HOST_KEYS_CONFIGURE_TRUSTED_CERTIFICATION_AUTHORITIES "Configure trusted certification authorities"
#define KT_HOST_KEYS_CONFIGURE_HOST_CAS              "Configure host CAs"

/* Connection/SSH/Cipher */
#define KT_CIPHER_OPTIONS_CONTROLLING_SSH_ENCRYPTION "Options controlling SSH encryption"
#define KT_CIPHER_ENCRYPTION_OPTIONS                 "Encryption options"
#define KT_CIPHER_ENCRYPTION_CIPHER_SELECTION_POLICY "Encryption cipher selection policy:"
#define KT_CIPHER_ENABLE_LEGACY_USE_OF_SINGLE        "Enable legacy use of single-DES in SSH-2"
/* KiTTY: the MAC list (CONF_ssh_maclist) under the cipher list */
#define KT_CIPHER_MAC_SELECTION_POLICY               "Integrity check (MAC) selection policy:"

/* Connection/SSH/Auth */
#define KT_AUTH_OPTIONS_CONTROLLING_SSH_AUTHENTICATION "Options controlling SSH authentication"
#define KT_AUTH_DISPLAY_PRE_AUTHENTICATION_BANNER_SSH "Display pre-authentication banner (SSH-2 only)"
#define KT_AUTH_BYPASS_AUTHENTICATION_ENTIRELY_SSH_2 "Bypass authentication entirely (SSH-2 only)"
#define KT_AUTH_DISCONNECT_IF_AUTHENTICATION_SUCCEEDS_TRIVIALLY "Disconnect if authentication succeeds trivially"
#define KT_AUTH_AUTHENTICATION_METHODS               "Authentication methods"
#define KT_AUTH_ATTEMPT_AUTHENTICATION_USING_KAGEANT        "Attempt authentication using kageant"
#define KT_AUTH_ATTEMPT_TIS_OR_CRYPTOCARD_AUTH       "Attempt TIS or CryptoCard auth (SSH-1)"
#define KT_AUTH_ATTEMPT_KEYBOARD_INTERACTIVE_AUTH_SSH "Attempt \"keyboard-interactive\" auth (SSH-2)"
#define KT_AUTH_OTHER_AUTHENTICATION_RELATED_OPTIONS "Other authentication-related options"
#define KT_AUTH_ALLOW_AGENT_FORWARDING               "Allow agent forwarding"
#define KT_AUTH_ALLOW_ATTEMPTED_CHANGES_OF_USERNAME  "Allow attempted changes of username in SSH-2"

/* Connection/SSH/Auth/Credentials */
#define KT_CREDENTIALS_CREDENTIALS_TO_AUTHENTICATE   "Credentials to authenticate with"
#define KT_CREDENTIALS_PUBLIC_KEY_AUTHENTICATION     "Public-key authentication"
#define KT_CREDENTIALS_PRIVATE_KEY_FILE_FOR_AUTHENTICATION "Private key file for authentication\n" \
        "or a public key file as ssh-agent key selector (see Help):"
#define KT_CREDENTIALS_SELECT_PRIVATE_KEY_FILE       "Select private or public key file"
#define KT_CREDENTIALS_CERTIFICATE_TO_USE            "Certificate to use with the private key " \
        "(optional):"
#define KT_CREDENTIALS_SELECT_CERTIFICATE_FILE       "Select certificate file"
#define KT_CREDENTIALS_PINNED_KEY_FINGERPRINT_EMPTY_NO "Pinned key fingerprint (empty = no check):"
#define KT_CREDENTIALS_RECORD_FINGERPRINT_OF_THE_KEY "Record fingerprint of the key file"
#define KT_CREDENTIALS_CREATE_NEW_KEY                "Create new Key..."
#define KT_CREDENTIALS_PLUGIN_TO_PROVIDE_AUTHENTICATION_RESPONSES "Plugin to provide authentication responses"
#define KT_CREDENTIALS_PLUGIN_COMMAND_TO_RUN         "Plugin command to run"

/* Connection/SSH/Auth/GSSAPI */
#define KT_GSSAPI_OPTIONS_CONTROLLING_GSSAPI_AUTHENTICATION "Options controlling GSSAPI authentication"
#define KT_GSSAPI_ATTEMPT_GSSAPI_AUTHENTICATION_SSH_2 "Attempt GSSAPI authentication (SSH-2 only)"
#define KT_GSSAPI_ATTEMPT_GSSAPI_KEY_EXCHANGE_SSH    "Attempt GSSAPI key exchange (SSH-2 only)"
#define KT_GSSAPI_ALLOW_GSSAPI_CREDENTIAL_DELEGATION "Allow GSSAPI credential delegation"
#define KT_GSSAPI_PREFERENCE_ORDER_FOR_GSSAPI_LIBRARIES "Preference order for GSSAPI libraries:"
#define KT_GSSAPI_USER_SUPPLIED_GSSAPI_LIBRARY_PATH  "User-supplied GSSAPI library path:"
#define KT_GSSAPI_SELECT_LIBRARY_FILE                "Select library file"

/* Connection/SSH/TTY */
#define KT_TTY_REMOTE_TERMINAL_SETTINGS              "Remote terminal settings"
#define KT_TTY_DON_T_ALLOCATE_A_PSEUDO               "Don't allocate a pseudo-terminal"
#define KT_TTY_TERMINAL_MODES                        "Terminal modes"
#define KT_TTY_TERMINAL_MODES_TO_SEND                "Terminal modes to send:"
#define KT_TTY_FOR_SELECTED_MODE_SEND                "For selected mode, send:"
#define KT_TTY_NOTHING                               "Nothing"
#define KT_TTY_THIS                                  "This:"

/* Connection/SSH/X11 */
#define KT_X11_OPTIONS_CONTROLLING_SSH_X11_FORWARDING "Options controlling SSH X11 forwarding"
#define KT_X11_X11_FORWARDING                        "X11 forwarding"
#define KT_X11_ENABLE_X11_FORWARDING                 "Enable X11 forwarding"
#define KT_X11_X_DISPLAY_LOCATION                    "X display location"
#define KT_X11_REMOTE_X11_AUTHENTICATION_PROTOCOL    "Remote X11 authentication protocol"
#define KT_X11_MIT_MAGIC_COOKIE_1                    "MIT-Magic-Cookie-1"
#define KT_X11_XDM_AUTHORIZATION_1                   "XDM-Authorization-1"

/* Connection/SSH/Tunnels */
#define KT_TUNNELS_OPTIONS_CONTROLLING_SSH_PORT_FORWARDING "Options controlling SSH port forwarding"
#define KT_TUNNELS_PORT_FORWARDING                   "Port forwarding"
#define KT_TUNNELS_LOCAL_PORTS_ACCEPT_CONNECTIONS    "Local ports accept connections from other hosts"
#define KT_TUNNELS_REMOTE_PORTS_DO_THE_SAME          "Remote ports do the same (SSH-2 only)"
#define KT_TUNNELS_PRINT_DYNAMIC_PORTS_IN_WINDOW     "Print dynamic ports in window title"
#define KT_TUNNELS_FAIL_NOTICE                       "Notice for a forwarding not opened"
/* the notice of a port forwarding not opened (window.c): title with the
 * failed and the configured count, the first Event Log line as text */
#define KT_CAP_PORTFWD_FAILED_FMT                    "Port forwarding failed: %d of %d"
#define KT_PORTFWD_FAILED_MORE_FMT                   "%s\nMore: %d line(s) in the Event Log."
#define KT_PORTFWD_FAILED_ACTION                     "Change Settings: Tunnels"
#define KT_TUNNELS_FORWARDED_PORTS                   "Forwarded ports:"
#define KT_TUNNELS_ADD_NEW_FORWARDED_PORT            "Add new forwarded port:"
#define KT_TUNNELS_SOURCE_PORT                       "Source port"
#define KT_TUNNELS_DESTINATION                       "Destination"
#define KT_TUNNELS_LOCAL                             "Local"
#define KT_TUNNELS_REMOTE                            "Remote"
#define KT_TUNNELS_DYNAMIC                           "Dynamic"

/* Connection/SSH/Bugs */
#define KT_BUGS_WORKAROUNDS_FOR_SSH_SERVER_BUGS      "Workarounds for SSH server bugs"
#define KT_BUGS_DETECTION_OF_KNOWN_BUGS              "Detection of known bugs in SSH servers"
#define KT_BUGS_CHOKES_ON_SSH_2_IGNORE               "Chokes on SSH-2 ignore messages"
#define KT_BUGS_HANDLES_SSH_2_KEY_RE                 "Handles SSH-2 key re-exchange badly"
#define KT_BUGS_CHOKES_ON_PUTTY_S_SSH                "Chokes on PuTTY's SSH-2 'winadj' requests"
#define KT_BUGS_REPLIES_TO_REQUESTS_ON_CLOSED        "Replies to requests on closed channels"
#define KT_BUGS_IGNORES_SSH_2_MAXIMUM_PACKET         "Ignores SSH-2 maximum packet size"
#define KT_BUGS_FURTHER_DETECTION_OF_KNOWN_BUGS      "Further detection of known bugs in SSH servers"
#define KT_BUGS_OLD_RSA_SHA2_CERT_ALGORITHM          "Old RSA/SHA2 cert algorithm naming"
#define KT_BUGS_REQUIRES_PADDING_ON_SSH_2            "Requires padding on SSH-2 RSA signatures"
#define KT_BUGS_ONLY_SUPPORTS_PRE_RFC4419_SSH        "Only supports pre-RFC4419 SSH-2 DH GEX"
#define KT_BUGS_MISCOMPUTES_SSH_2_HMAC_KEYS          "Miscomputes SSH-2 HMAC keys"
#define KT_BUGS_MISUSES_THE_SESSION_ID               "Misuses the session ID in SSH-2 PK auth"
#define KT_BUGS_MISCOMPUTES_SSH_2_ENCRYPTION_KEYS    "Miscomputes SSH-2 encryption keys"
#define KT_BUGS_CHOKES_ON_SSH_1_IGNORE               "Chokes on SSH-1 ignore messages"
#define KT_BUGS_REFUSES_ALL_SSH_1_PASSWORD           "Refuses all SSH-1 password camouflage"
#define KT_BUGS_CHOKES_ON_SSH_1_RSA                  "Chokes on SSH-1 RSA authentication"
#define KT_BUGS_MANUALLY_ENABLED_WORKAROUNDS         "Manually enabled workarounds"
#define KT_BUGS_DISCARDS_DATA_SENT_BEFORE_ITS        "Discards data sent before its greeting"
#define KT_BUGS_CHOKES_ON_PUTTY_S_FULL               "Chokes on PuTTY's full KEXINIT"

/* File transfers: the protocol and port labels, one set per tool. Shared by
 * the KSCP, WinSCP and FileZilla panels - each offers the subset its tool
 * takes. */
#define KT_XFER_PROTOCOL                             "Protocol:"
#define KT_XFER_PORT                                 "Port:"
#define KT_XFER_PROTO_SFTP                           "SFTP"
#define KT_XFER_PROTO_SCP                            "SCP"
#define KT_XFER_PROTO_FTP                            "FTP"
#define KT_XFER_PROTO_FTPES                          "FTPS (explicit TLS)"
#define KT_XFER_PROTO_FTPS                           "FTPS (implicit TLS, legacy)"
#define KT_XFER_PROTO_HTTP                           "HTTP"
#define KT_XFER_PROTO_HTTPS                          "HTTPS"

/* Connection/SSH/KSCP */
#define KT_KSCP_KSCP_FILE_TRANSFER_INTEGRATION       "KSCP file-transfer integration"
#define KT_KSCP_KSCP_INTEGRATION                     "KSCP integration"
#define KT_KSCP_SEND_FILE_LINE                       "Send File (kscp): Tools menu, Ctrl+F3. Sends a local file to the remote directory below."
#define KT_KSCP_GET_FILE_LINE                        "Get File (kscp): Tools menu, Ctrl+F4. Fetches a remote file into the download folder; a path on the clipboard is checked and filled in."
#define KT_KSCP_TRACK_REMOTE_DIRECTORY_OSC_7         "Track remote directory (OSC 7 shell integration)"
/* A refused OSC 7 folder, in the Terminal Window's Event Log (kitty_set_remote_cwd) */
#define KT_OSC7_REFUSED_FMT                          "OSC 7 folder refused: %s. The previous folder stays (home when there was none)."
#define KT_OSC7_WHY_NOT_FILE                         "not a file:// URL"
#define KT_OSC7_WHY_NO_PATH                          "no folder after the host"
#define KT_OSC7_WHY_HOST_LONG                        "host longer than 255 bytes"
#define KT_OSC7_WHY_PATH_LONG                        "folder longer than 4095 bytes"
#define KT_OSC7_WHY_TOO_LONG                         "folder longer than 4095 bytes or host longer than 255 bytes"
#define KT_OSC7_WHY_NUL                              "a NUL byte (%00) in the folder"
#define KT_OSC7_WHY_CHAR_FMT                         "character 0x%02X in the folder (control characters are refused)"
#define KT_KSCP_OSC7_NEEDS_SHELL                     "OSC 7 needs serverside shell support - see help for more details"
#define KT_KSCP_DRAG_DROP_UPLOADS_AND_WINSCP        "Uploads go to the shell's current directory (OSC 7), " \
        "not your home."
#define KT_KSCP_FIXED_REMOTE_UPLOAD_DIRECTORY        "Fixed remote upload directory"
#define KT_KSCP_ALWAYS_UPLOAD_HERE_INSTEAD_MUTUALLY  "Always upload here instead - mutually exclusive with " \
        "OSC 7 tracking above."
#define KT_KSCP_KSCP_OPTIONS                         "KSCP options"
#define KT_KSCP_FLAGS_PASSED_TO_KSCP_DEFAULT         "Flags passed to kscp; default -r uploads dropped " \
        "folders recursively."
#define KT_KSCP_KEEP_THE_TRANSFER_WINDOW_OPEN        "Keep the transfer window open after success"
#define KT_KSCP_DRAGDROP_UPLOAD                      "Upload Drag & Dropped Files on the Terminal Window"
#define KT_KSCP_DROP_TYPE_PATH                       "Type the remote path after a drop upload"

/* Connection/SSH/WinSCP */
#define KT_WINSCP_WINSCP_INTEGRATION                 "WinSCP integration"
#define KT_WINSCP_WINSCP_ADDITIONAL_OPTIONS          "WinSCP additional options"
#define KT_WINSCP_WINSCP_ADDITIONAL_RAWSETTINGS      "WinSCP additional rawsettings"
#define KT_WINSCP_SHELL_SCP_MODE_ONLY                "Shell (scp mode only)"

/* Connection/Serial */
#define KT_SERIAL_OPTIONS_CONTROLLING_LOCAL_SERIAL_LINES "Options controlling local serial lines"
#define KT_SERIAL_SELECT_A_SERIAL_LINE               "Select a serial line"
#define KT_SERIAL_SERIAL_LINE_TO_CONNECT             "Serial line to connect to"
#define KT_SERIAL_CONFIGURE_THE_SERIAL_LINE          "Configure the serial line"
#define KT_SERIAL_SPEED_BAUD                         "Speed (baud)"
#define KT_SERIAL_DATA_BITS                          "Data bits"
#define KT_SERIAL_STOP_BITS                          "Stop bits"
#define KT_SERIAL_PARITY                             "Parity"
#define KT_SERIAL_FLOW_CONTROL                       "Flow control"

/* Connection/Telnet */
#define KT_TELNET_OPTIONS_CONTROLLING_TELNET_CONNECTIONS "Options controlling Telnet connections"
#define KT_TELNET_TELNET_PROTOCOL_ADJUSTMENTS        "Telnet protocol adjustments"
#define KT_TELNET_HANDLING_OF_OLD_ENVIRON_AMBIGUITY  "Handling of OLD_ENVIRON ambiguity:"
#define KT_TELNET_BSD_COMMONPLACE                    "BSD (commonplace)"
#define KT_TELNET_RFC_1408_UNUSUAL                   "RFC 1408 (unusual)"
#define KT_TELNET_TELNET_NEGOTIATION_MODE            "Telnet negotiation mode:"
#define KT_TELNET_PASSIVE                            "Passive"
#define KT_TELNET_ACTIVE                             "Active"
#define KT_TELNET_KEYBOARD_SENDS_TELNET_SPECIAL_COMMANDS "Keyboard sends Telnet special commands"
#define KT_TELNET_RETURN_KEY_SENDS_TELNET_NEW        "Return key sends Telnet New Line instead of ^M"

/* Connection/Rlogin */
#define KT_RLOGIN_OPTIONS_CONTROLLING_RLOGIN_CONNECTIONS "Options controlling Rlogin connections"
#define KT_RLOGIN_LOCAL_USERNAME                     "Local username:"

/* Connection/SUPDUP */
#define KT_SUPDUP_OPTIONS_CONTROLLING_SUPDUP_CONNECTIONS "Options controlling SUPDUP connections"
#define KT_SUPDUP_WHAT                               "A 1977 protocol for PDP-10 machines, unrelated to SSH. " \
        "Press Help if you are not sure you want it."
#define KT_SUPDUP_LOCATION_STRING                    "Location string"
#define KT_SUPDUP_EXTENDED_ASCII_CHARACTER_SET       "Extended ASCII Character set:"
#define KT_SUPDUP_ITS                                "ITS"
#define KT_SUPDUP_WAITS                              "WAITS"
#define KT_SUPDUP_MORE_PROCESSING                    "**MORE** processing"
#define KT_SUPDUP_TERMINAL_SCROLLING                 "Terminal scrolling"

/* Connection/Transfers - one destination and one permission model for kscp
 * Get file, ZModem and file transfers over the session (kitten transfer). */
#define KT_TRANSFERS_TITLE                           "File-Transfer Settings for this Session"
/* The target override serves WinSCP AND FileZilla, so it sits here and not on
 * one of the two leaves. Stored as SFTPConnect. */
#define KT_TRANSFERS_TARGET_GROUP                    "Remote target"
#define KT_TRANSFERS_TARGET_OVERRIDE                 "Target override ([user@]hostname[:port]):"
#define KT_TRANSFERS_TARGET_NOTE                     "Used by WinSCP and FileZilla instead of the " \
        "session's host. A port given here wins over the tool's Port field."
#define KT_TRANSFERS_RECEIVED                        "Local folders"
#define KT_TRANSFERS_LOCAL_DOWNLOAD_FOLDER           "Local download folder (empty = global):"
#define KT_TRANSFERS_GLOBAL_IS                       "Global: %s"
#define KT_TRANSFERS_GLOBAL_UNSET                    "(not set - the global Downloads folder is used)"
#define KT_TRANSFERS_UPLOAD_FOLDER                   "Upload folder:"
#define KT_TRANSFERS_GLOBAL_UPLOAD_UNSET             "(not set - your Documents folder is used)"
#define KT_TRANSFERS_ALWAYS_ASK_DESTINATION          "Always open Save Dialog"
#define KT_TRANSFERS_REMOTE_DIR                      "Remote directory for uploads"
#define KT_TRANSFERS_KITTEN                          "OSC 5113 (kitten transfer)"
#define KT_TRANSFERS_FAR_END_NOTE                    "File transfers in session (kitten transfer) need your permission before data moves:"
#define KT_TRANSFERS_PERM_ALWAYS                     "Ask every time"
#define KT_TRANSFERS_PERM_FIRST                      "Ask once per session"
#define KT_TRANSFERS_PERM_NEVER                      "Never ask"
/* under the three choices: what the last two mean (no Mark of the Web is
 * written on a file a transfer brings, as for scp) */
#define KT_TRANSFERS_PERM_NOTE                       "With the last two choices a later request writes files without a dialog - also one that is only text in the output (cat, a log)."
#define KT_TRANSFERS_MAX_MB                          "Max transfer size (MB):"
#define KT_TRANSFERS_MAX_MB_NOTE                     "Per arriving file; 0 = no limit."
#define KT_TRANSFERS_GLOBAL_MAX_MB                   "Global: %d MB"
#define KT_TRANSFERS_GLOBAL_MAX_MB_NONE              "Global: no limit"
#define KT_TRANSFERS_FULL_PATH                       "Allow full path Upload-Requests"
#define KT_KSCP_DIRS_ON_TRANSFERS                    "Download folder and remote directory: Connection > File-Transfer-Settings."
#define KT_ZMODEM_FOLDER_ON_TRANSFERS                "Downloads are saved to the session's download folder."
#define KT_ZMODEM_OPEN_TRANSFERS_PANEL               "Open File-Transfer-Settings"
#define KT_ZMODEM_GLOBAL_OFF_SHORT                   "ZModem is switched off. The switch is a global setting."
#define KT_ZMODEM_OPEN_GLOBAL_PANEL                  "Open App Settings"
#define KT_KSET_TT_DOWNLOADDIR_NOTE                  "Where Get file, ZModem and transfers over the session save, unless the session sets its own folder."
#define KT_XFER_KSCP_NOT_FOUND                       "kscp was not found. Set its path on Application > KiTTY++ Settings > Transfers & Tools."
/* Get File: the clipboard check and the box (hknet/KiTTY#71) */
#define KT_GETFILE_BOX_CAP                           "Get File (kscp)"
#define KT_GETFILE_BOX_LABEL                         "Remote file, one per line:"
#define KT_GETFILE_BOX_FROM                          "A name without a path is fetched from %s."
#define KT_GETFILE_BOX_LOGINDIR                      "the login directory"
#define KT_GETFILE_BOX_FOLDERS                       "A trailing / fetches a folder; * and ? work."
#define KT_GETFILE_BOX_TIP                           "Tip: a file name selected in the terminal is filled in here."
#define KT_GETFILE_WHY_MISSING                       "Not found on %s: %s"
#define KT_GETFILE_WHY_FOLDER                        "%s is a folder."
#define KT_GETFILE_WHY_SEVERAL                       "Several lines or a pattern (* ?): not checked."
#define KT_GETFILE_WHY_EMPTY                         "The clipboard holds no remote path."
#define KT_GETFILE_WHY_WINPATH                       "The clipboard holds a local path, not a remote one."
#define KT_GETFILE_WHY_MOVED                         "The shell is on another host (%s); Get File fetches from %s."
#define KT_GETFILE_WHY_MOVED_UNNAMED                 "The shell is on another host; Get File fetches from %s."
/* no login without a prompt (kx_gf_silent_login), or kscp -stat stopped at
 * a prompt in batch mode: Get File and an OSC 8 file:// link alike */
#define KT_GETFILE_WHY_NOLOGIN                       "Cannot download: the login needs a passphrase or a password. Turn on Share SSH connections if possible (Connection > SSH) or load the key in kageant."
#define KT_GETFILE_WHY_TIMEOUT                       "Not checked: no answer from %s within 3 seconds."
#define KT_GETFILE_WHY_ERROR                         "Not checked: %s"
#define KT_GETFILE_WHY_OLDKSCP                       "Not checked: this kscp cannot check a remote path."
/* kitty_xfer.c kx_gf_why_not_path: text that cannot be a path on the target */
#define KT_GETFILE_WHY_URL                           "The clipboard holds a URL, not a remote path."
#define KT_GETFILE_WHY_CONTROL                       "Not a file name: it contains control characters (a tab, for example)."
#define KT_GETFILE_WHY_TOOLONG                       "Not a file name: longer than a path on the server can be."
#define KT_GETFILE_WHY_ELSEWHERE                     "The path is on %s; Get File fetches from %s."
#define KT_GETFILE_NOT_REGULAR                       "%s is not a regular file."
#define KT_GETFILE_NO_ANSWER                         "kscp gave no answer."
#define KT_GETFILE_FOUND_CAP                         "Get File (kscp)"
#define KT_GETFILE_CHECKING                          "Checking %s:%s ..."
#define KT_GETFILE_FOUND                             "Found %s:%s (%s). Get File downloads it after you confirm the Save-As."
#define KT_XFER_GETFILE_PICK_TITLE                   "Save file to..."

/* Connection/ZModem */
#define KT_ZMODEM_OPTIONS_CONTROLLING_Z_MODEM_TRANSFERS "Options controlling Z Modem transfers"
#define KT_ZMODEM_DOWNLOAD_FOLDER                    "Download folder"
#define KT_ZMODEM_RECEIVE_COMMAND_RZ                 "Receive command (rz)"
#define KT_ZMODEM_OPTIONS                            "Options"
#define KT_ZMODEM_CTRL_X_TO_QUIT_RZ                  "Ctrl+X to quit rz before completing"
#define KT_ZMODEM_SEND_COMMAND_SZ                    "Send command (sz)"

/* Application/Config Window */
#define KT_CONFIG_WINDOW_THIS_WINDOW                 "This window"
#define KT_CONFIG_WINDOW_CATEGORY_TREE               "Tree Navigation"
#define KT_APPEARANCE_TITLE                          "Appearance"
#define KT_APPEARANCE_COLOURS                        "Colours"
#define KT_CONFIG_WINDOW_COLOURS                     "Choose the default Appearance:"
/* Appearance: the strength of the OSC 3008 background tint ([KiTTY] ctxtint) */
#define KT_APPEARANCE_CTXTINT_GROUP                  "Background tint"
#define KT_APPEARANCE_CTXTINT                        "Strength as root or as a switched user:"
#define KT_APPEARANCE_CTXTINT_SUBTLE                 "Subtle (10%)"
#define KT_APPEARANCE_CTXTINT_MEDIUM                 "Medium (20%)"
#define KT_APPEARANCE_CTXTINT_STRONG                 "Strong (30%)"
#define KT_APPEARANCE_CTXTINT_NOTE                   "A session switches the tint on: Terminal > " \
        "Shell Integration (OSC 3008)."
/* ... and the one-line notices on a switch, in the same group ([KiTTY]
 * osc3008ctxnotice, osc7501notice; kitty/kitty_switchnotice.c) */
#define KT_APPEARANCE_CTXNOTICE                      "OSC 3008 user-context switch notice:"
#define KT_APPEARANCE_PSNOTICE                       "OSC 7501 / 9;4 program status notice:"
/* the Event Log badge: a notable terminal Event Log line ([KiTTY]
 * eventlognotice, windows/window.c kitty_evlog_show), a droplist below the
 * note of the two above */
#define KT_APPEARANCE_EVLOGNOTICE                    "Terminal Event Log badge:"
#define KT_APPEARANCE_EVLOG_NEVER                    "Never"
#define KT_APPEARANCE_EVLOG_5S                       "5 seconds"
#define KT_APPEARANCE_EVLOG_10S                      "10 seconds"
#define KT_APPEARANCE_EVLOG_30S                      "30 seconds"
#define KT_APPEARANCE_EVLOG_60S                      "1 minute"
#define KT_APPEARANCE_EVLOG_OPEN                     "Until the Event Log is opened"
/* a number of seconds set in kitty.ini that is none of the above */
#define KT_APPEARANCE_EVLOG_OTHER_FMT                "%s seconds (kitty.ini)"
#define KT_APPEARANCE_NOTICE_NOTE                    "Seconds the notice shows; 0 = never."
/* the badge itself, top right of the terminal area, and its tooltip below
 * the latest notable line */
#define KT_EVLOG_BADGE_FMT                           "Event Log: %d new"
#define KT_EVLOG_BADGE_TIP                           "Click to open the Event Log."
/* Appearance: the opacity of the OSC 3008 breadcrumb ([KiTTY] ctxbreadcrumbopacity) */
#define KT_APPEARANCE_CRUMB_GROUP                    "Context breadcrumb"
#define KT_APPEARANCE_CRUMB_OPACITY                  "Opacity in percent (40-100):"
/* where it goes ([KiTTY] ctxbreadcrumbplace) */
#define KT_APPEARANCE_CRUMB_PLACE                    "Place:"
#define KT_APPEARANCE_CRUMB_PLACE_TITLE              "Title bar"
#define KT_APPEARANCE_CRUMB_PLACE_WINDOW             "Terminal area, top right"
#define KT_APPEARANCE_CRUMB_NOTE                     "A session switches the breadcrumb on: Terminal > " \
        "Notifications (OSC 3008)."
#define KT_CONFIG_WINDOW_ONE_SETTING_FOR_THE_WHOLE   "One setting for KiTTY++, kageant and KiTTY++ Key " \
        "Generator. Dark: Windows 10 1809 or newer."
#define KT_CONFIG_WINDOW_CHANGES_APPLY_TO_WINDOWS_OPENED "Changes apply at once to all open KiTTY++ windows."
#define KT_CONFIG_WINDOW_CATEGORY_TREE_OPENS_SHOWING "Levels of the trees to open:"
#define KT_CONFIG_WINDOW_DISPLAY_SUPDUP              "Display SUPDUP"
#define KT_CONFIG_WINDOW_DISPLAY_RLOGIN              "Display Rlogin"
#define KT_CONFIG_WINDOW_ANIMATED_SCROLLING          "Animated scrolling"
/* 0: the checkbox above is hidden (kitty/kitty_config_app.c) */
#define KITTY_CFG_ANIMATE_CONTROL 0
#define KT_CONFIG_WINDOW_SIZE                        "Size"
#define KT_CONFIG_WINDOW_WINDOW_HEIGHT_IN_PIXELS_BLANK "Window height, in pixels (blank = default):"
#define KT_CONFIG_WINDOW_WINDOW_WIDTH_IN_PIXELS_BLANK "Window width, in pixels (blank = default):"
#define KT_CONFIG_WINDOW_LOCK_WINDOW_SIZE            "Lock window size"
#define KT_CONFIG_WINDOW_CLOSING_A_TERMINAL_WINDOW   "Terminal Window on Exit"
#define KT_CONFIG_WINDOW_COME_BACK_TO_THIS_WINDOW    "always start a new KiTTY++ after the terminal window closes"

/* Application/Security */
#define KT_SECURITY_SECURITY                         "Security"
/* Application > Security > Hardening: [KiTTY] restrictacl. The checkbox is
 * kitty.ini's key. Lock for all users writes it, elevated, into the machine
 * key (kitty_globalsettings.h KS_MACHINE_PATH). */
#define KT_SEC_HARDENING                             "Hardening"
#define KT_SEC_HARD_RESTRICTACL                      "Restrict access to KiTTY++ processes (restrictacl)"
#define KT_SEC_HARD_NEXTSTART                        "Applies from the next start. Stored in kitty.ini."
#define KT_SEC_HARD_LOCKED                           "Locked for all users of this PC."
#define KT_SEC_HARD_ADMIN                            "Set by your administrator."
#define KT_SEC_HARD_NOINI                            "No kitty.ini: nothing to store it in."
#define KT_SEC_HARD_LOCK                             "Lock for all users..."
#define KT_SEC_HARD_UNLOCK                           "Unlock..."
#define KT_SEC_HARD_CANCELLED                        "Nothing changed: the Windows prompt was cancelled."
#define KT_SEC_HARD_FAILED_FMT                       "Nothing changed: %s"
#define KT_SECURITY_SSH_AGENT                        "SSH key authentication"
#define KT_SECURITY_WARN_WHEN_AN_UNVERIFIED_AGENT    "Warn if an unknown agent serves our SSH keys"
/* [KiTTY] agentpipewait (agent-client.c agent_pipe_open) */
#define KT_SECURITY_AGENT_PIPE_WAIT                  "Busy agent pipe: wait up to, in seconds (0 = no wait):"
/* [KiTTY] agentwmcopydata (agent-client.c agent_query, agent_exists) */
#define KT_SECURITY_AGENT_WMCOPYDATA                 "Agent over window messages (Pageant before 0.75)"
/* [KiTTY] copyallremote (windows/window.c kitty_copyall_remote_allowed) */
#define KT_SECURITY_TERMWIN_GROUP                    "Terminal windows"
#define KT_SECURITY_COPYALLREMOTE                    "Allow Copy All to Clipboard sent by another program"
/* [KiTTY] weakcrypto (ssh/transport2.c kitty_weakcrypto_refused) */
#define KT_SECURITY_WEAKCRYPTO                       "Algorithms below \"warn below here\":"
#define KT_SECURITY_WEAKCRYPTO_PROMPT                "Prompt"
#define KT_SECURITY_WEAKCRYPTO_REFUSE                "Refuse"
/* [KiTTY] hostkeymigration (ssh/transport2.c, kitty/kitty_hkverify.h) */
#define KT_SECURITY_HOSTKEYMIGRATION                 "Host key migration from weak stored keys"
/* Application > Security > Algorithms (kitty_algbaseline.h) */
#define KT_ALGBASELINE_TITLE                         "Algorithms"
#define KT_ALGORITHMS_WEAK_GROUP                     "Algorithms below \"warn below here\""
#define KT_ALGBASELINE_GROUP                         "Algorithm baseline"
#define KT_ALGBASELINE_APPLY                         "Apply the algorithm baseline to all sessions"
#define KT_ALGBASELINE_CIPHER                        "Cipher"
#define KT_ALGBASELINE_MAC                           "MAC"
#define KT_ALGBASELINE_KEX                           "Key exchange"
#define KT_ALGBASELINE_HOSTKEY                       "Host key"
#define KT_ALGBASELINE_RESET                         "Reset to KiTTY++ defaults"
/* under each session list while the baseline applies */
#define KT_ALGBASELINE_NOTE                          "Below \"warn below here\" by the algorithm baseline (Application > Security > Algorithms)"
#define KT_SECURITY_WINDOWS_SUPPORTED_FEATURES       "Windows: supported features"
#define KT_SECURITY_NOTIFY_UNSUPPORTED_LIBS          "Report missing Windows features in terminal"
#define KT_SECURITY_MISSING_CAN_LIMIT                "Missing libraries can limit:"
#define KT_SECURITY_LIMIT_HELLO                      "  -  Windows Hello key protection and confirmations"
#define KT_SECURITY_LIMIT_DARK                       "  -  dark mode and themed dialogs"
#define KT_SECURITY_LIMIT_DPI                        "  -  per-monitor DPI scaling"
#define KT_SECURITY_LIMIT_MEMENC                     "  -  secrets encrypted in memory"
#define KT_SECURITY_LIMIT_SSO                        "  -  GSSAPI/Kerberos single sign-on"
#define KT_SECURITY_LIMIT_IPV6                       "  -  IPv6 name resolution"
#define KT_SECURITY_EVENTLOG_ALWAYS                  "The Terminal Window's Event Log and the Windows Event Log (Application log, source KiTTY++) always list missing Windows library features."
#define KT_SECURITY_EVENT_VIEWER                     KT_CAP_KITTYPP " Event Viewer"
/* The tracing switch ([KiTTY] debug) traces many things, not only the
 * automation, so its group is on the Security panel. */
#define KT_SECURITY_DIAGNOSTICS                      "Diagnostics"
/* Application > Security > Windows Event Log: one switch per program
 * ([KiTTY] sessioneventlog, clieventlog, kittygeneventlog) */
#define KT_SECURITY_WINDOWS_EVENT_LOG                "Windows Event Log"
#define KT_SECURITY_EVLOG_SESSIONS                   "kitty.exe sessions"
#define KT_SECURITY_EVLOG_CLI                        "klink, kscp, ksftp"
#define KT_SECURITY_EVLOG_KITTYGEN                   "KiTTY++ Key Generator"

/* Application/Security/Certificate Authorities */
#define KT_CERTIFICATE_AUTHORITIES_TRUSTED_HOST_CERTIFICATE_AUTHORITIES "Trusted host Certificate Authorities"
#define KT_CERTIFICATE_AUTHORITIES_A_CERTIFICATE_AUTHORITY_SIGNS_HOST "A CA signs host keys, so a new server needs no " \
        "fingerprint check."

/* Application/External tools */
#define KT_EXTERNAL_TOOLS_HELPER_PROGRAMS            "Helper programs"

/* Application/External tools/WinSCP */
#define KT_WINSCP_WINSCP                             "WinSCP"
#define KT_WINSCP_EXECUTABLE                         "Executable"
#define KT_WINSCP_WINSCP_EXECUTABLE                  "WinSCP executable:"
#define KT_WINSCP_SELECT_WINSCP_EXECUTABLE           "Select WinSCP executable"
#define KT_WINSCP_THE_OTHER_WINSCP_SETTINGS_BELONG   "The other WinSCP settings belong to a session and stay on " \
        "Connection > SSH > WinSCP."
/* Session > Connection > SSH > WinSCP: the reverse pointer */
#define KT_WINSCP_PATH_IS_GLOBAL                     "The path to the WinSCP executable is a global setting."
#define KT_WINSCP_OPEN_GLOBAL_PANEL                  "Open App Settings"

/* FileZilla - Connection/SSH/FileZilla and Transfers & Tools/FileZilla */
/* the Event Log: Start FileZilla without its temporary site entry (no
 * temporary folder, or the file could not be written) */
#define KT_XFER_FZ_NO_SITE_ENTRY                     "Start FileZilla: no temporary site entry could be written. FileZilla gets the address only and prompts for the password."
/* the Event Log: the clipboard command of Run clipboard command did not start */
#define KT_XFER_RUN_CLIP_TOO_LONG                    "Run clipboard command: not started, %lu characters (Windows starts at most 32767)."
#define KT_XFER_RUN_CLIP_FAILED                      "Run clipboard command: not started (Windows error %lu)."
#define KT_FZ_INTEGRATION                            "FileZilla integration"
#define KT_FZ_TARGET_NOTE                            "Target: as set on Connection > File-Transfer-Settings (Target override)."
#define KT_FZ_ADDITIONAL_OPTIONS                     "FileZilla additional options"
#define KT_FZ_PASSWORD_GROUP                         "Session password"
#define KT_FZ_PASSWORD_HOW                           "How the session password reaches FileZilla:"
#define KT_FZ_PW_ASK                                 "Ask in FileZilla"
#define KT_FZ_PW_TEMPCFG                             "Temporary configuration file"
#define KT_FZ_KEY_PREFERRED                          "Preferred: an SSH key served by the agent (kageant). Then only user, host and port are handed over and FileZilla needs no password."
#define KT_FZ_PATH_IS_GLOBAL                         "The path to the FileZilla executable is a global setting."
#define KT_FZ_OPEN_GLOBAL_PANEL                      "Open App Settings"
#define KT_FZ_FILEZILLA                              "FileZilla"
#define KT_FZ_EXECUTABLE                             "FileZilla executable:"
#define KT_FZ_SELECT_EXECUTABLE                      "Select FileZilla executable"
#define KT_FZ_THE_OTHER_SETTINGS_BELONG              "The other FileZilla settings belong to a session and stay on " \
        "Connection > SSH > FileZilla. The Tools menu offers FileZilla only while this file exists."
#define KT_XFER_FILEZILLA_NOT_FOUND                  "FileZilla was not found. Set its path on Application > KiTTY++ Settings > Transfers & Tools > FileZilla."
#define KT_XFER_WINSCP_NOT_FOUND                     "WinSCP was not found. Set its path on Application > KiTTY++ Settings > Transfers & Tools > WinSCP."
/* The Terminal Window's Event Log at Start WinSCP: how the passwords went over */
#define KT_XFER_WINSCP_PW_PIPE                       "WinSCP: password handed over through a named pipe only the started WinSCP can read"
#define KT_XFER_WINSCP_PW_FILE_OLD                   "WinSCP: password handed over through a temporary file (not WinSCP 6.0 or later by its file version) - WinSCP 6.0 or later takes it in memory through a pipe"
#define KT_XFER_WINSCP_PW_PIPE_RUNNING               "WinSCP: password handed over through a named pipe (a WinSCP is already running: the started WinSCP or a running WinSCP of the same program file can read it)"
#define KT_XFER_WINSCP_PW_FILE_NOPIPE                "WinSCP: password handed over through a temporary file (no named pipe available)"
#define KT_XFER_WINSCP_PW_NOT_HANDED                 "WinSCP: a password was not handed over because neither a named pipe nor a temporary file could be made. WinSCP prompts for it."
#define KT_XFER_START_FILEZILLA_ANYWAY               "%sStart FileZilla anyway?"
#define KT_FZ_SITE_NAME                              "KiTTY++ session"
/* Session > Connection > SSH > KSCP: the same pointer for the file-copy helper */
#define KT_KSCP_HELPER_IS_GLOBAL                     "The path to the File-Copy Helper is a global setting."
#define KT_KSCP_OPEN_GLOBAL_PANEL                    "Open App Settings"

/* Application/External tools/ZModem */
#define KT_ZMODEM_ZMODEM                             "ZModem"
#define KT_ZMODEM_RECEIVE_COMMAND_RZ_2               "Receive command (rz):"
#define KT_ZMODEM_SELECT_COMMAND_TO_RECEIVE_ZMODEM   "Select command to receive zmodem data"
#define KT_ZMODEM_SEND_COMMAND_SZ_2                  "Send command (sz):"
#define KT_ZMODEM_SELECT_COMMAND_TO_SEND_ZMODEM      "Select command to send zmodem data"
#define KT_ZMODEM_NOTE_OPTIONS                       "Options for rz/sz are session-specific: Session > Connection > ZModem."
#define KT_ZMODEM_NOTE_RECEIVED                      "Received Files are saved to the download folder: Session > Connection > File-Transfer-Settings"

/* Application/KiTTY++ Settings */
#define KT_KSET_TITLE                                "KiTTY++ Settings"
#define KT_KSET_INTRO_WHOLE                          "Settings of this KiTTY++ as a whole, not of a session."
#define KT_KSET_INTRO_WHERE                          "Each leaf's help also refers to the relevant kitty.ini settings."

/* Application/KiTTY++ Settings/System/Session Integration (kitty_urlsession.c) */
#define KT_URLSESS_TITLE                             "Links to ssh:// and telnet:// addresses"
#define KT_URLSESS_NOTE                              "When a browser or mail program opens an ssh:// or telnet:// link, KiTTY++ can start it from a session saved here instead of from Default Settings."
#define KT_URLSESS_OPEN                              "Open links with:"
#define KT_URLSESS_OPEN_DEFAULT                      "Default Settings"
#define KT_URLSESS_OPEN_SAVED                        "A matching saved session"
#define KT_URL_USER_REFUSED_EVENT                    "ssh:// link: user name ignored: control character"
#define KT_URLSESS_CHOOSER_TITLE                     "Several saved sessions match this link"
#define KT_URLSESS_CHOOSER_TEXT                      "%s matches these sessions. Choose one to open:"
#define KT_URLSESS_CHOOSER_OPEN                      "Open"
#define KT_URLSESS_CHOOSER_CANCEL                    "Cancel"
#define KT_URLSESS_OFFER                             "Offer to save new Sessions at first login"
/* the first-connect offer (window.c kitty_offer_session) */
#define KT_OFFER_TITLE                               "Save this Session-Config?"
#define KT_OFFER_TEXT                                "First login as %s on %s. Save this session and config for future use?"
#define KT_OFFER_SAVE                                "Save Session"
#define KT_OFFER_NOTNOW                              "Not Now"
#define KT_OFFER_NEVER                               "Don't ask again"
#define KT_OFFER_NOT_WRITTEN_TITLE                   "Offer not switched off"
#define KT_OFFER_NOT_WRITTEN                         "offernewsessioncreation=no could not be written. Switch it off in Application > KiTTY++ Settings > System > Session Integration."

/* Application/KiTTY++ Settings/System */
#define KT_SYSTEM_TITLE                              "Windows integration"
#define KT_SYSTEM_STATE_GROUP                        "Registered with Windows"
#define KT_SYSTEM_REGISTER_GROUP                     "Change the registration"
#define KT_SYSTEM_NOTE                               "Written to the registry: for all users when administrator rights are given, for your account otherwise. Each button asks before it writes."
#define KT_SYSTEM_REGISTER_LINE                      "Point telnet://, ssh://, kitty:// and the session files at this KiTTY++. An entry another program owns stays as it is."
#define KT_SYSTEM_REGISTER                           "Register this KiTTY++..."
#define KT_SYSTEM_PATH_GROUP                         "Command-line tools"
#define KT_SYSTEM_PATH_CHECK                         "Add this folder to the user PATH (klink, kscp, ksftp)"
#define KT_SYSTEM_PATH_NOTE                          "Takes effect in shells opened from now on."
#define KT_SYSTEM_PATH_MACHINE                       "On the machine PATH (KiTTY++ installer)."
/* System > Shortcuts: the installer's entry points for a copy from the ZIP */
#define KT_SYSTEM_SC_GROUP                           "Shortcuts"
#define KT_SYSTEM_SC_LINE                            "For a copy from the ZIP: the installer's shortcuts to this folder."
#define KT_SYSTEM_SC_MSI                             "Installed with the KiTTY++ installer: its shortcuts are in Start menu > KiTTY++."
#define KT_SYSTEM_SC_STARTMENU                       "Create in Start menu"
#define KT_SYSTEM_SC_DESKTOP                         "Create on Desktop"
#define KT_SYSTEM_SC_FOLDER                          "KiTTY++ (portable)"
#define KT_SYSTEM_SC_NAME_MAIN                       "KiTTY++"
#define KT_SYSTEM_SC_NAME_QUICK                      "KiTTY++ Quick-Connect"
#define KT_SYSTEM_SC_NAME_MANAGE                     "KiTTY++ Sessions"
#define KT_SYSTEM_SC_NAME_LAUNCHER                   "KiTTY++ Launcher"
#define KT_SYSTEM_SC_NAME_DESKTOP                    "KiTTY++ (portable)"
/* Start menu only, as in the installers (windows/installer/kitty-*.wxs) */
#define KT_SYSTEM_SC_NAME_KEYGEN                     "KiTTY++ Key Generator"
#define KT_SYSTEM_SC_NAME_AGENT                      "Kageant (SSH agent)"
#define KT_SYSTEM_SC_NAME_SFTP                       "KSFTP (sftp)"
#define KT_SYSTEM_SC_OLD_Q                           "An older Desktop shortcut \"%s\" points to this kitty.exe. Replace it with \"%s\"?"
#define KT_SYSTEM_SC_OLD_REMOVED                     " The older \"%s\" was removed."
#define KT_SYSTEM_SC_WHERE_START                     "in Start menu > KiTTY++ (portable)"
#define KT_SYSTEM_SC_WHERE_DESKTOP                   "on the Desktop"
#define KT_SYSTEM_SC_CLASH_Q                         "A shortcut \"%s\" %s points to %s. Replace it?"
#define KT_SYSTEM_SC_REPLACE                         "Replace"
#define KT_SYSTEM_SC_SKIP                            "Skip"
#define KT_SYSTEM_SC_DONE                            "%d shortcuts created %s."
#define KT_SYSTEM_SC_SKIPPED                         " %d skipped."
#define KT_SYSTEM_SC_FAILED                          " %d could not be written."
#define KT_SYSTEM_SC_NO_FOLDER                       "The folder %s could not be created."
#define KT_SYSTEM_PATH_FAIL                          "The PATH could not be changed:\n\n%s"
#define KT_SYSTEM_TAKEOVER_LINE                      "The same, and entries other programs own are replaced too (each is backed up to a .reg file first)."
#define KT_SYSTEM_TAKEOVER                           "Register and take over from other programs..."
#define KT_SYSTEM_UNREGISTER_LINE                    "Remove the entries that point at a KiTTY or KiTTY++. Other programs' entries are not touched."
#define KT_SYSTEM_UNREGISTER                         "Unregister..."
#define KT_SYSTEM_REGISTER_Q                         "Point telnet://, ssh://, kitty:// and the session files at this KiTTY++?\n\nEntries other programs own are left alone and reported."
#define KT_SYSTEM_TAKEOVER_Q                         "Point telnet://, ssh://, kitty:// and the session files at this KiTTY++, replacing entries other programs own?\n\nEach replaced setting is exported to a .reg file first, and the report names the command that puts it back."
#define KT_SYSTEM_UNREGISTER_Q                       "Remove the telnet://, ssh://, kitty:// and session-file entries that point at a KiTTY or KiTTY++?\n\nEach is exported to a .reg file first. Entries other programs own are not touched."

/* Application/KiTTY++ Settings/Storage & Backup */
#define KT_KSET_STORAGE_TITLE                        "Where settings are kept"
#define KT_KSET_STORAGE_STORE_REGISTRY               "Settings store: registry (HKCU\\%s)"
#define KT_KSET_STORAGE_STORE_SAV                    "Settings store: registry, loaded from a .sav file at start " \
        "(savemode=file)"
#define KT_KSET_STORAGE_STORE_FOLDER                 "Settings store: folder (%s)"
#define KT_KSET_STORAGE_INI                          "Configuration file: %s"
#define KT_KSET_STORAGE_INI_NONE                     "Configuration file: none"
#define KT_KSET_STORAGE_READONLY                     "Read-only (readonly=yes): sessions, settings, host keys " \
        "and backups are not written."
#define KT_KSET_STORAGE_READONLY_POLICY              "Read-only (set by your administrator): sessions, settings, " \
        "host keys and backups are not written."
/* the store line's end when a policy key holds savemode */
#define KT_KSET_STORAGE_POLICY_HELD                  " (set by your administrator)"
/* a panel with a setting a policy key holds: its top line */
#define KT_KSET_POLICY_PANEL                         "Some settings on this panel are set by your administrator."
/* readonly=yes: an explicit storing action that has no control to grey (the
 * window menu's Save, /commands, command-line switches); %s = the reason,
 * kitty_store_ro_reason(): KT_STORE_RO_BY_INI or KT_STORE_RO_BY_POLICY */
#define KT_STORE_RO_NOT_SAVED                        "Not saved: the settings store is read-only (%s)."
#define KT_STORE_RO_BY_INI                           "readonly=yes in %s"
#define KT_STORE_RO_BY_POLICY                        "set by your administrator"
#define KT_KSET_STORAGE_NOCONF                       "conf=no: KiTTY++ writes nothing into kitty.ini."

/* Application/KiTTY++ Settings/Storage & Backup/KiTTY.ini (the view) */
#define KT_INIVIEW_TITLE                             "kitty.ini"
#define KT_INIVIEW_SHOW                              "Show:"
#define KT_INIVIEW_SHOW_INI                          "kitty.ini (this installation)"
#define KT_INIVIEW_SHOW_EXAMPLE                      "kitty.ini.example (shipped reference)"
#define KT_INIVIEW_PATH_INI                          "kitty.ini: %s"
#define KT_INIVIEW_NONE                              "(none)"
#define KT_INIVIEW_NO_EXAMPLE                        "kitty.ini.example is not installed beside kitty.exe."
#define KT_INIVIEW_NO_FILE                           "KiTTY++ is running without a configuration file."
#define KT_INIVIEW_NOT_FOUND                         "(the file does not exist)"
#define KT_INIVIEW_MASK                              "********"
#define KT_INIVIEW_TAKES_EFFECT                      "kitty.ini is read when KiTTY++ starts. A change takes effect in " \
        "the next KiTTY++ you start, not in this one."
#define KT_INIVIEW_EDIT                              "Edit kitty.ini..."
#define KT_INIVIEW_EDIT_WARN                         "You are about to edit kitty.ini directly. Changes take effect in " \
        "the next KiTTY++ you start. A line KiTTY++ cannot read is ignored without a message. Continue?"
#define KT_KSET_BACKUPS                              "Backups"
#define KT_KSET_BACKUPS_REG                          "Registry backups to keep (0 = none):"
#define KT_KSET_BACKUPS_DIR                          "Folder-store backups to keep (0 = none):"
#define KT_KSET_BACKUPS_REG_SHOWN                    "Registry backups to keep: %d"
#define KT_KSET_BACKUPS_DIR_SHOWN                    "Folder-store backups to keep: %d"
#define KT_KSET_BACKUPS_SAV_PATH                     "Backup file base path: %s"
#define KT_KSET_BACKUPS_DIR_PATH                     "Backup folder: %s\\Backups"
#define KT_KSET_STORAGE_KICLASS                      "Window class name and registry key (KiClassName): %s"
#define KT_KSET_STORAGE_KICLASS_DEFAULT              "(default)"
#define KT_KSET_STORAGE_FILEEXT                      "Session file extension: %s"
#define KT_KSET_STORAGE_CRYPTSALT                    "Legacy password salt variant: %s"
#define KT_KSET_STORAGE_PWGROUP                      "Passwords in a folder store"
#define KT_KSET_STORAGE_PWPROT                       "Passwords protected with:"
#define KT_KSET_STORAGE_PWPROT_MASTER                "a master password"
#define KT_KSET_STORAGE_PWPROT_DPAPI                 "this Windows account (DPAPI)"
#define KT_KSET_STORAGE_PWPROT_LEGACY                "nothing (unprotected)"
#define KT_KSET_STORAGE_PWPROT_NOTE                  "Passwords already stored are not re-encrypted by this change."

/* Application/KiTTY++ Settings/Terminal windows (+ Shortcuts) */
#define KT_KSET_TW_TITLE                             "Keys and mouse"
#define KT_KSET_TW_BEHAVIOUR                         "Behaviour"
#define KT_KSET_TW_MOUSECHORDS                       "Mouse chords (duplicate session, send to tray)"
#define KT_KSET_TW_MOUSECHORDS_NOTE                  "Ctrl+Shift+click duplicates, Ctrl+middle-click sends to the tray."
#define KT_KSET_TW_HYPERLINK                         "Hyperlinks in the terminal"
#define KT_KSET_TW_FUNKEYS                           "Function keys of a new session:"
#define KT_KSET_TW_FUNKEYS_NOTE                      "What the Keyboard panel of a new session starts with; a " \
        "session's own choice always wins."
#define KT_KSET_TW_PASTESIZE                         "Warn before pasting more than"
#define KT_KSET_TW_PASTESIZE_UNIT                    "characters"
#define KT_CLIPBOARD_TITLE                           "Clipboard"
#define KT_CLIPBOARD_PASTE                           "Large pastes"
#define KT_CLIPBOARD_PASTE_SCOPE                     "There is no per-session limit. Set to 0 to never warn."

/* Application/Security/Application Notification (kitty_notes.c) */
#define KT_APPNOTIFICATION_TITLE                     "Application Notification"
#define KT_APPNOTIFICATION_FIELD                     "Notification:"
#define KT_APPNOTIFICATION_NOTE                      "Shown on every start of a KiTTY++ process (terminal, " \
        "launcher, configuration window). Empty = nothing displayed"
#define KT_APPNOTIFICATION_ONCE                      "Show once while the launcher runs"

/* Application/Security/Applications (kitty_config_apps.c) */
#define KT_APPS_TITLE                                "Applications"
#define KT_APPS_INTRO                                "The Apps that are part of this package and if they check out."
#define KT_APPS_COL_HEAD                             "File\tVersion\tSignature\tStamp\tVerdict"
#define KT_APPS_SIG_OURS                             "ours"
#define KT_APPS_SIG_OTHER                            "other signer"
#define KT_APPS_SIG_UNSIGNED                         "unsigned"
#define KT_APPS_SIG_MODIFIED                         "modified"
#define KT_APPS_SIG_CANNOT                           "cannot judge"
#define KT_APPS_STAMP_VALID                          "valid"
#define KT_APPS_STAMP_MODIFIED                       "modified"
#define KT_APPS_STAMP_NONE                           "no stamp"
#define KT_APPS_STAMP_OTHER_RELEASE                  "other release"
#define KT_APPS_STAMP_NOKEY                          "no key in this build"
#define KT_APPS_STAMP_CANNOT                         "cannot read"
#define KT_APPS_V_AUTH                               "authenticated"
#define KT_APPS_V_WARN                               "WARNING"
#define KT_APPS_V_UNVERIFIED                         "unverified"
#define KT_APPS_STRANGER                             "not part of KiTTY++"
#define KT_APPS_BANNER_CHECKING                      "Checking %d of %d..."
#define KT_APPS_BANNER_OK                            "%d files, all authenticated."
#define KT_APPS_BANNER_WARN                          "WARNING: %d of %d not authenticated - see the red rows."
#define KT_APPS_BANNER_CANNOT                        "%d files; this Windows cannot judge %d of them."
#define KT_APPS_BANNER_NOTHING                       "%d files, none checked: this build has no signature and no stamp."
#define KT_APPS_BANNER_STRANGERS                     "Not part of KiTTY++: %d other program(s) in this folder."
#define KT_APPS_COPY                                 "Copy"
#define KT_APPS_VERIFY                               "Verify again"
#define KT_APPS_COPIED                               "The table is on the clipboard."
#define KT_APPS_NOTE                                 "A red row is a file of ours that was changed or is signed by someone else. See Help for what each column checks."
#define KT_APPS_DETAIL_NONE                          "Select a file for its details. The header row lists any other programs found in the folder."
#define KT_APPS_DETAIL_PENDING                       "Not checked yet."
#define KT_APPS_DETAIL_STRANGERS                     "%d other programs in this folder, not part of KiTTY++ and not checked:"
/* Application > Security > Trusted Agents (kitty_config_trusted.c) and the
 * elevated -trustagent / -untrustagent of putty.c */
#define KT_TA_TITLE                                  "Trusted Agents"
#define KT_TA_NOW                                    "SSH agent serving now"
#define KT_TA_REFRESH                                "Refresh"
#define KT_TA_TRUST                                  "Trust this agent..."
#define KT_TA_LIST                                   "Trusted agents (all users of this PC)"
#define KT_TA_COL_HEAD                               "Roles\tSigner\tIssuer\tProgram\tSet by"
#define KT_TA_REMOVE                                 "Remove..."
#define KT_TA_NOTE                                   "KiTTY++, klink, kscp and ksftp accept a trusted agent without the \"not verified\" warning. Entries apply to every user of this PC. Changes need administrator rights."
#define KT_TA_NONE                                   "No SSH agent is running."
#define KT_TA_DETAIL_PROGRAM                         "Program: %s"
#define KT_TA_DETAIL_TRANSPORT                       "Reached: %s"
#define KT_TA_DETAIL_SIGNER                          "Signer: %s"
#define KT_TA_DETAIL_ISSUER                          "Issuer: %s"
#define KT_TA_DETAIL_ORIGINAL                        "Program name (version resource): %s"
#define KT_TA_DETAIL_NOORIGINAL                      "Program name (version resource): none, the file name is used"
#define KT_TA_DETAIL_UNSIGNED                        "Signature: none (SHA256 %s)"
#define KT_TA_DETAIL_CANNOT                          "Signature: not judged by this Windows (SHA256 %s)"
#define KT_TA_DETAIL_MODIFIED                        "Signature: broken - the file was changed after it was signed"
#define KT_TA_STATE_OURS                             "State: KiTTY++ (no entry needed)"
#define KT_TA_STATE_TRUSTED_FMT                      "State: trusted (%s)"
#define KT_TA_STATE_NOT                              "State: not trusted"
#define KT_TA_STATE_UNINSPECTED_FMT                  "The agent's process %lu could not be inspected: %s"
#define KT_TA_BY_MPOL                                "Policy (PC)"
#define KT_TA_BY_UPOL                                "Policy (user)"
#define KT_TA_BY_MACHINE                             "Administrator"
#define KT_TA_PROG_ANY                               "(every program)"
#define KT_TA_PROG_FILE_FMT                          "%s (file name)"
/* a sha256 entry: its program from the value's name, or unknown (an entry
 * stored before 0.85.1.24, a policy's entryN) */
#define KT_TA_PROG_SHA_NAMED_FMT                     "%s (SHA256 %.16s...)"
#define KT_TA_PROG_SHA_UNKNOWN_FMT                   "unknown file (SHA256 %.16s...)"
/* the line under the list: the selected entry's program and hash */
#define KT_TA_SEL_SHA_FMT                            "%s, SHA256 %s"
#define KT_TA_SEL_SHA_OLD_FMT                        "File unknown (stored before KiTTY++ 0.85.1.24), SHA256 %s"
#define KT_TA_ADDED                                  "Trusted for all users of this PC."
#define KT_TA_REMOVED                                "Removed."
/* Remove... with several entries selected */
#define KT_TA_REMOVED_ONE                            "1 entry removed."
#define KT_TA_REMOVED_N_FMT                          "%d entries removed."
/* ...then, with policy entries among the selected, one of these after it */
#define KT_TA_SKIPPED_POLICY_ONE                     "1 set by a policy: only the administrator's policy removes it."
#define KT_TA_SKIPPED_POLICY_N_FMT                   "%d set by a policy: only the administrator's policy removes them."
#define KT_TA_DECLINED                               "Nothing changed: declined in the confirmation."
#define KT_TA_POLICY_ENTRY                           "Set by a policy: only the administrator's policy removes it."
#define KT_TA_SELECT                                 "Select one or more entries first."
#define KT_TA_NOT_TRUSTABLE                          "Nothing changed: this program cannot be trusted (broken signature, or the file cannot be read)."
#define KT_CAP_TA_CONFIRM                            "KiTTY++: Trust SSH agent"
#define KT_TA_CONFIRM_FMT                            "Trust this program as the SSH agent for all users of this PC?\n\nProgram: %s\nEntry: %s\n\nKiTTY++, klink, kscp and ksftp then accept it without a warning. An SSH agent sees every key a session uses and can sign with it."
/* kageant -trustclient (kitty_trust_confirm_store, role client) */
#define KT_CAP_TA_CONFIRM_CLIENT                     "kageant: Trust pipe client"
#define KT_TA_CONFIRM_CLIENT_FMT                     "Trust this program as a pipe client of kageant for all users of this PC?\n\nProgram: %s\nEntry: %s\n\nUnder \"Pipe clients: KiTTY++ programs and trusted programs only\" kageant then serves it. A pipe client can sign with every key kageant holds."
#define KT_APPS_DETAIL_FILE                          "File: %s"
#define KT_APPS_DETAIL_SIZE                          "Size: %lu bytes"
#define KT_APPS_DETAIL_VERSION                       "Version: %s"
#define KT_APPS_DETAIL_SIGNATURE                     "Signature: %s (signer: %s)"
#define KT_APPS_DETAIL_STAMP                         "Stamp: %s (SHA-256: %s)"
#define KT_APPS_DETAIL_VERDICT                       "Verdict: %s - %s"
#define KT_APPS_WHY_SIG_MODIFIED                     "the file was changed after it was signed"
#define KT_APPS_WHY_SIG_OTHER                        "the signature is someone else's"
#define KT_APPS_WHY_SIG_MISSING                      "this KiTTY++ is signed and the file is not"
#define KT_APPS_WHY_STAMP_MISSING                    "this KiTTY++ carries a release stamp and the file does not"
#define KT_APPS_WHY_STAMP_FAILED                     "the release stamp does not match the file"
#define KT_APPS_WHY_VERSION                          "the file version differs from this KiTTY++"
#define KT_APPS_WHY_OK                               "every check this KiTTY++ requires passed (%s)"
#define KT_APPS_WHY_UNVERIFIED                       "nothing here could judge this file"
#define KT_APPS_REQ_BOTH                             "signature and stamp"
#define KT_APPS_REQ_SIG                              "signature"
#define KT_APPS_REQ_STAMP                            "stamp"
#define KT_APPS_REQ_NONE                             "no check required by this build"

/* Application/Security/Host Keys (kitty_hostkeys.c) */
#define KT_HK_TITLE                                  "Host Keys"
#define KT_HK_GROUP                                  "Host keys this KiTTY++ has accepted"
/* the search box: the first row of the group, its cue banner and the count
 * line while it holds a text */
#define KT_HK_FILTER                                 "Filter:"
#define KT_HK_FILTER_CUE                             "Host, port, type or fingerprint"
#define KT_HK_COUNT_FILTERED                         "%d of %d host keys match."
#define KT_HK_FILTER_NONE                            "No host key matches \"%s\"."
/* two or more keys of one type for a host and port: the mark in front of the
 * Type column. The detail box's line after the stamps. */
#define KT_HK_KEY_N                                  "(%d of %d) "
#define KT_HK_DETAIL_NTH                             "Key %d of %d of its type. Key 1 is the primary."
/* Verify: a stored key of the type while the server signs with another
 * stored key of that type (the leaf, the session's Scan/Edit box, klink) */
#define KT_HK_V_STANDBY                              "not signing"
/* Host keys > Settings: [KiTTY] autostoresshkey, updatehostkeys,
 * hostkeyspertype */
#define KT_HK_SETTINGS_TITLE                         "Host Key Settings"
#define KT_HK_SWITCHES_GROUP                         "Host keys of every session"
#define KT_HK_ACCEPTNEW_ALL                          "Accept new host keys in every session"
#define KT_HK_UPDATE_ALL                             "Host key update after login (UpdateHostKeys):"
#define KT_HK_UPD_CH_YES                             "Store new keys, remove old ones (as OpenSSH)"
#define KT_HK_UPD_CH_ASKREMOVE                       "Store new keys, confirm each removal"
#define KT_HK_UPD_CH_ASK                             "Confirm each change"
#define KT_HK_UPD_CH_NO                              "Ignore"
#define KT_HK_PERTYPE                                "Keys per type and host:"
#define KT_HK_COL_HEAD                               "Host\tType\tSHA256\tFirst seen\tLast written\tVerified"
#define KT_HK_DETAIL_NONE                            "Select a key to see its fingerprints in full."
#define KT_HK_DETAIL                                 "%s:%d  %s  %d bits\r\n%s\r\nMD5:%s\r\nFirst seen %s\r\nLast written %s"
#define KT_HK_DETAIL_CHECK                           "Check it yourself:  %s"
#define KT_HK_DETAIL_VERIFIED                        "Verified %s: %s"
#define KT_HK_DETAIL_PRESENTED                       "Presented %s  MD5:%s"
#define KT_HK_COPY                                   "Copy"
#define KT_HK_DELETE                                 "Delete"
#define KT_HK_VERIFY                                 "Verify"
#define KT_HK_RUNNING                                "running"
#define KT_HK_VERIFYING                              "Verifying %s:%d ..."
#define KT_HK_VERIFY_STARTING                        "Verifying ..."
#define KT_HK_VERIFY_BUSY                            "A verification is still running."
#define KT_HK_VERIFY_NOTHREAD                        "The verification could not be started."
#define KT_HK_VERIFY_EMPTY                           "No host keys to verify."
#define KT_HK_VERIFIED_SUMMARY                       "Verified %d key%s: %d OK, %d not signing, %d MISMATCH, %d not answered."
#define KT_HK_NOSEL                                  "Nothing was selected."
#define KT_HK_COPIED                                 "Copied %d key%s to the clipboard."
#define KT_HK_DELETED                                "Deleted %d key%s."
#define KT_HK_COUNT                                  "%d host key%s stored."
#define KT_HK_CONFIRM_DELETE                         "Delete the stored host key for %s?\n\nThe next connection to it shows the unknown-key question again."
#define KT_HK_CONFIRM_DELETE_N                       "Delete %d stored host keys?\n\nThe next connection to each of those hosts shows the unknown-key question again."
/* one of two or more keys of a type selected: the others stay */
#define KT_HK_CONFIRM_DELETE_KEEP                    "Delete key %d of %d (%s) for %s?\n\nThe other key of this type stays stored."
/* Connection/SSH/Host keys: "Scan this host" and its box */
#define KT_HKSCAN_GROUP                              "This host's keys"
#define KT_HKSCAN_BUTTON                             "Scan/Edit"
#define KT_HKSCAN_STORED                             "Stored keys for %s:%d: %d"
#define KT_HKSCAN_NONE                               "Stored keys for %s:%d: none"
#define KT_HKSCAN_PINNED                             " (pinned)"
#define KT_HKPIN_TYPE_UNKNOWN                        "type unknown"
#define KT_HKPIN_NOT_STORED                          " (not stored)"
#define KT_HKSCAN_NO_HOST                            "No host name in this session yet."
#define KT_HKS_CAPTION                               "Host keys of %s:%d"
#define KT_HKS_INTRO                                 "What %s:%d presents now, against the store. Accept stores a key. Delete stored removes it."
#define KT_HKS_COL_HEAD                              "Type\tBits\tSHA256\tStatus"
#define KT_HKS_STATUS_SCANNING                       "scanning"
#define KT_HKS_STATUS_STORED_PINNED                  "stored, pinned"
#define KT_HKS_STATUS_PINNED_NOT_STORED              "pinned, not stored"
#define KT_HKS_STATUS_WEAK                           ", weak"
#define KT_HKS_SCANNING                              "Scanning: %d of %d key types answered ..."
#define KT_HKS_DONE                                  "%d stored, %d new, %d MISMATCH."
#define KT_HKS_DETAIL_NONE                           "Select a row to see the fingerprints in full."
#define KT_HKS_DETAIL_PRESENTED                      "Presented %s  MD5:%s"
#define KT_HKS_DETAIL_STORED                         "Stored    %s"
#define KT_HKS_ACCEPT                                "Accept"
#define KT_HKS_DECLINE                               "Delete stored"
#define KT_HKS_CLOSE                                 "Close"
#define KT_HKS_SELECT_ROW                            "Select a row first."
#define KT_HKS_NOTHING_TO_ACCEPT                     "The host presented no key of this type."
#define KT_HKS_ALREADY_STORED                        "This key is already stored."
#define KT_HKS_CONFIRM_REPLACE                       "Replace the stored key for %s:%d (%s)?\n\nStored:    %s\nPresented: %s\n\nDo this only if you know the server's key was changed on purpose. If not, somebody may sit between you and the server."
#define KT_HKS_CONFIRM_DELETE_N                      "Delete the stored key%s (%s) for %s:%d?\n\nThe next connection shows the unknown-key question again."
#define KT_HKS_NONE_STORED                           "None of the selected rows has a stored key."
#define KT_HKS_STORED_N                              "Stored %d key%s."
#define KT_HKS_STORED_LEFT                           "Stored %d key%s; %d left as it is."
#define KT_HKS_DELETED_N                             "Deleted %d stored key%s."
#define KT_HKS_PIN                                   "Pin"
#define KT_HKS_PINNED                                "Pinned %d fingerprint%s to this session's manual host keys (%d already listed)."
#define KT_HKS_PIN_NONE                              "Nothing to pin: no key was presented."
#define KT_HKS_LEFT                                  "Left as it is."
#define KT_HOST_KEYS_CAS_JUMP                        "Certificate Authorities are configured for the whole installation: Application > Security."
#define KT_KSET_TW_DEBUG                             "Extra tracing in the Terminal Window's Event Log"
#define KT_KSET_SC_TITLE                             "Keyboard Shortcuts"
#define KT_KSET_SC_ENABLE                            "Keyboard shortcuts in the terminal window"
/* The shortcut editor: the actions list, the AutoText list, their fields
 * and buttons, the messages (title KT_KSET_TITLE). */
#define KT_KSET_SC_ACTIONS                           "Shortcuts for KiTTY++ actions"
#define KT_KSET_SC_ACTIONS_HEAD                      "Action\tKey"
#define KT_KSET_SC_AUTOTEXT_TITLE                    "AutoText"
#define KT_KSET_SC_AUTOTEXT                          "AutoText Shortcuts"
#define KT_KSET_SC_AUTOTEXT_HEAD                     "Key\tText"
/* Under the AutoText buttons: the trailing-backslash rule of the send
 * routine, and where the rest is. */
#define KT_KSET_SC_AUTOTEXT_NOTE                     "End your text with '\\' to not send <enter> after the text."
#define KT_KSET_SC_AUTOTEXT_NOTE_HELP                "The help has the details."
#define KT_KSET_SC_KEY                               "Key:"
#define KT_KSET_SC_TEXT                              "Text to type:"
#define KT_KSET_SC_KEY_HINT                          "Press the keys. Backspace clears."
#define KT_KSET_SC_SAVE                              "Save"
#define KT_KSET_SC_DEFAULT                           "Default"
#define KT_KSET_SC_DELETE                            "Delete"
#define KT_KSET_SC_NEW                               "New"
#define KT_KSET_SC_USERCMD_NOTE                      "%s is also user command %d; that command keeps its menu entry only."
#define KT_KSET_SC_USED_BY_ACTION                    "%s is already used by %s."
#define KT_KSET_SC_USED_BY_TEXT                      "%s is already used by a key combination that types text."
#define KT_KSET_SC_RESERVED                          "%s is reserved by KiTTY++."
#define KT_KSET_SC_ALTF4                             "Alt+F4 closes the window and cannot be a shortcut."
#define KT_KSET_SC_TEXT_EMPTY                        "Enter the text this key should type."
#define KT_KSET_SC_READONLY                          "kitty.ini is read-only; the shortcut was not saved."
#define KT_KSET_SC_NO_INI                            "There is no kitty.ini; shortcuts need one."

/* The [Shortcuts] actions as the editor lists them and the help refers to them
 * (kitty_shortcuts.c): the menu entries keep the menu wording. */
#define KT_SC_ACT_AUTOCOMMAND                        "Send the automatic command"
#define KT_SC_ACT_CHANGESETTINGS                     "Change Settings"
#define KT_SC_ACT_CLEARLOGFILE                       "Clear the log file"
#define KT_SC_ACT_CLEARSCROLLBACK                    "Clear scrollback"
#define KT_SC_ACT_CLOSERESTART                       "Close and restart the session"
#define KT_SC_ACT_COMMAND                            "Run a command"
#define KT_SC_ACT_COPYALL                            "Copy all to clipboard"
#define KT_SC_ACT_DUPLICATE                          "Duplicate the session"
#define KT_SC_ACT_EDITOR                             "Open the editor"
#define KT_SC_ACT_EDITORCLIPBOARD                    "Open the editor with the clipboard"
#define KT_SC_ACT_EVENTLOG                           "Show the Terminal Window's Event Log"
#define KT_SC_ACT_FILEZILLA                          "Start FileZilla"
#define KT_SC_ACT_FONTBLACKANDWHITE                  "Font: black and white"
#define KT_SC_ACT_FONTDOWN                           "Font size: smaller"
#define KT_SC_ACT_FONTNEGATIVE                       "Font: negative"
#define KT_SC_ACT_FONTRESET                          "Font size: reset"
#define KT_SC_ACT_FONTUP                             "Font size: larger"
#define KT_SC_ACT_FULLSCREEN                         "Full screen"
#define KT_SC_ACT_GETFILE                            "Get File (kscp)..."
#define KT_SC_ACT_IMAGECHANGE                        "Change the background image"
#define KT_SC_ACT_INPUT                              "Send to all windows"
#define KT_SC_ACT_INPUTM                             "Send to all windows (mode)"
#define KT_SC_ACT_KEYEXCHANGE                        "Repeat key exchange"
#define KT_SC_ACT_OPENLOGFILE                        "Open the Logfile"
#define KT_SC_ACT_SEARCH                             "Search the scrollback"
#define KT_SC_ACT_OPENNEW                            "New session"
#define KT_SC_ACT_OPENNEWCURRENT                     "New session with these settings"
#define KT_SC_ACT_PRINT                              "Print the screen"
#define KT_SC_ACT_PRINTALL                           "Print all"
#define KT_SC_ACT_PROTECT                            "Protect the window"
#define KT_SC_ACT_RESETTERMINAL                      "Reset the terminal"
#define KT_SC_ACT_ROLLUP                             "Roll the window up"
#define KT_SC_ACT_RUNSCRIPTFILE                      "Run script file"
#define KT_SC_ACT_SENDFILE                           "Send File (kscp)"
#define KT_SC_ACT_SHOWPORTFORWARD                    "Show port forwardings"
#define KT_SC_ACT_STOPSCRIPT                         "Stop script"
#define KT_SC_ACT_SWITCHLOGMODE                      "Switch the log mode"
#define KT_SC_ACT_TRANSPARENCYDOWN                   "Transparency: less"
#define KT_SC_ACT_PROMPTPREV                         "Prompt: previous"
#define KT_SC_ACT_PROMPTNEXT                         "Prompt: next"
#define KT_SC_ACT_FAILEDPREV                         "Failed command: previous"
#define KT_SC_ACT_FAILEDNEXT                         "Failed command: next"
#define KT_SC_ACT_SELECTOUTPUT                       "Select command output"
#define KT_SC_ACT_SELECTCOMMAND                      "Select command line"
#define KT_SC_ACT_TRANSPARENCYUP                     "Transparency: more"
#define KT_SC_ACT_TRAY                               "Send to the tray"
#define KT_SC_ACT_TYPETEXTFILE                       "Type text file"
#define KT_SC_ACT_VIEWER                             "Image viewer"
#define KT_SC_ACT_VISIBLE                            "Always on top"
#define KT_SC_ACT_WINSCP                             "Start WinSCP"
#define KT_SC_ACT_PASTE                              "Paste"
#define KT_SC_ACT_RECONNECT                          "Restart session"
#define KT_SC_ACT_SAVENEWSESSION                     "Save as new session"
#define KT_SC_ACT_UPDATECHECK                        "Check for updates"
#define KT_SC_ACT_WINNAME                            "Terminal name"
#define KT_SC_ACT_EXPORTSETTINGS                     "Export current settings"
#define KT_SC_ACT_SHORTCUTSTOGGLE                    "Shortcuts on/off"
#define KT_SC_ACT_HYPERLINKTOGGLE                    "Hyperlinks on/off"
#define KT_SC_ACT_BROADCASTTOGGLE                    "Accept broadcast on/off"
#define KT_SC_ACT_SCRIPTBRIDGETOGGLE                 "Accept script bridge on/off"
#define KT_SC_ACT_ZMODEMRECEIVE                      "ZModem receive"
#define KT_SC_ACT_ZMODEMUPLOAD                       "ZModem upload"
#define KT_SC_ACT_ZMODEMABORT                        "ZModem abort"
#define KT_KSET_FK_TILDE                             "ESC[n~"
#define KT_KSET_FK_LINUX                             "Linux"
#define KT_KSET_FK_XTERMR6                           "Xterm R6"
#define KT_KSET_FK_VT400                             "VT400"
#define KT_KSET_FK_VT100P                            "VT100+"
#define KT_KSET_FK_SCO                               "SCO"
#define KT_KSET_FK_XTERM216                          "Xterm 216+ (KiTTY++'s default)"

/* Application/KiTTY++ Settings/Automation */
#define KT_KSET_AU_TITLE                             "Automatic input: pacing, scripts, broadcast"
#define KT_KSET_AU_PACING                            "Pacing"
#define KT_KSET_AU_INITDELAY                         "Wait before auto-typing starts, seconds:"
#define KT_KSET_AU_BCDELAY                           "Pause per typed character, ms (0 = off):"
#define KT_KSET_AU_INTERNALDELAY                     "Pause per typed line and modifier key, ms:"
#define KT_KSET_AU_COMMANDDELAY                      "Pause between auto-command lines, seconds:"
#define KT_KSET_AU_SCRIPTS                           "Scripts typed into the terminal"
#define KT_KSET_AU_SCRIPTMODE                        "Script engine (types a script file into the terminal, line " \
        "by line)"
#define KT_KSET_AU_SCRIPTFILTER                      "File types offered by \"Type text file\":"
#define KT_KSET_AU_SCRIPTFILTER_NOTE                 "A Windows file-dialog filter: Description|*.ext;*.ext|... " \
        "Blank = scripts (*.ksh, *.sh), SQL files and all files."

/* Application/KiTTY++ Settings/Automation/Broadcast - the master switch, the
 * installation's group key, and the send console. */
#define KT_KSET_BC_TITLE                             "Broadcast-Settings and -Actions"
#define KT_KSET_AU_BROADCAST                         "Broadcast"
#define KT_KSET_AU_SENDCMD                           "Enable \"Accept broadcast\" on application level"
#define KT_KSET_AU_SENDCMD_NOTE                      "A broadcast (/command, kitty -sendcmd) types the text into " \
        "every terminal that accepts it. Session > Broadcast enables/disables per Session-Config."
#define KT_KSET_BC_GROUPKEY                          "Group key"
#define KT_KSET_BC_GROUPKEY_LABEL                    "Group key of this installation:"
/* The two states of the line under the key field. Same length class: a
 * CTRL_TEXT cannot grow after layout (see kitty_bkey_update_prov). */
#define KT_KSET_BC_KEY_CUSTOM                        "Custom key for this installation (sendcmdgroup) - " \
        "Clear restores the derived key."
#define KT_KSET_BC_KEY_DERIVED                       "Derived key, from the location of this installation. Type a key " \
        "to join or split installations."
#define KT_KSET_BC_SEND                              "Send a broadcast"
#define KT_KSET_BC_SHOW                              "Show: "
#define KT_KSET_BC_SHOW_SAVED                        "Sessions configured to accept"
#define KT_KSET_BC_SHOW_LIVE                         "Current open Terminals accepting"
/* The list's header row: the two column titles, tab-separated. */
#define KT_KSET_BC_COL_HEAD                          "Session\tKey"
#define KT_KSET_BC_GROUPS                            "Send to these groups:"
/* the sessions list above the groups: a view, Send uses the groups only */
#define KT_KSET_BC_LIST_LABEL                        "Sessions (view only, Send goes to the groups below):"
#define KT_KSET_BC_COMMANDS                          "Commands, one per line:"
#define KT_KSET_BC_LOAD                              "Load Command-File..."
#define KT_KSET_BC_SEND_BTN                          "Send Commands"
#define KT_KSET_BC_STATUS_LIVE                       "%d open windows accept broadcasts, in %d groups."
#define KT_KSET_BC_STATUS_SAVED                      "%d saved sessions accept broadcasts, in %d groups."
#define KT_KSET_BC_SWITCH_NOTE                       "Switch to open Terminals to send."
#define KT_KSET_BC_SENDING                           "Sending line %d of %d..."

/* Application/KiTTY++ Settings/Terminal, with its Font Fallback and Printing
 * leaves; the shared position and the icon library sit on Appearance */
#define KT_KSET_WD_TITLE                             "Terminal Windows"
#define KT_KSET_WD_TITLEBAR                          "Title bar & Notifications"   /* a group title shows its text as it is: one & (&& only on buttons and menus) */
#define KT_KSET_WD_WINTITLE                          "Show status information in the title bar"
#define KT_KSET_WD_WINTITLE_NOTE                     "Size, PROTECTED, ONTOP, BROADCAST, RESTRICTED and what a program reports: 45%, working, blocked, failed, done."
#define KT_KSET_WD_NOTICESECS                        "Notices stay on screen, seconds:"
#define KT_KSET_WD_PSOVERLAY                         "Show the program status overlay"
#define KT_KSET_WD_PSOVERLAY_NOTE                    "Top right in the window while two or more jobs report."
#define KT_KSET_WD_SIZE                              "Show the terminal size in the title"
#define KT_KSET_WD_WINROLL                           "Double-click the title bar rolls the window up"
/* Appearance > Shared window position: the entry written by windows without
 * a session of their own (kitty_winpos.c). Two read-only lines and Reset. */
#define KT_KSET_WD_SHAREDPOS                         "Shared window position"
#define KT_KSET_WD_SHAREDPOS_THIS                    "This monitor layout: left %d, top %d, %d x %d"
#define KT_KSET_WD_SHAREDPOS_THIS_POS_ONLY           "This monitor layout: left %d, top %d"
#define KT_KSET_WD_SHAREDPOS_NONE                    "This monitor layout: none saved"
#define KT_KSET_WD_SHAREDPOS_COUNT                   "Monitor layouts with a shared position: %d"
#define KT_KSET_WD_SHAREDPOS_RESET                   "Reset"
#define KT_CAP_SHAREDPOS_RESET                       "Reset the shared window position?"
#define KT_CFG_SHAREDPOS_RESET_Q                     "Removes the shared window position for every monitor layout. " \
        "Sessions keep their own entries."
#define KT_KSET_WD_FEATURES                          "Terminal Features"
#define KT_KSET_WD_RENDERER                          "Renderer:"
#define KT_KSET_WD_RENDERER_GDI                      "GDI"
#define KT_KSET_WD_RENDERER_D2D                      "Direct2D (default)"
#define KT_KSET_WD_RENDERER_D2D_OLD                  "Direct2D (Win8.1+ only)"
#define KT_KSET_WD_RENDERER_D2DCOMP                  "Direct2D composition (new)"
#define KT_KSET_WD_RENDERER_D2DCOMP_OLD              "Direct2D composition (Win8.1+ only)"
/* the Terminal Window's Event Log. paint-d2d.c: the adapter line (%s) of a
 * window with renderer=d2dcomp. window.c: such a window made again for plain
 * Direct2D because the composition could not be made (%lu: the step). */
#define KT_D2D_COMP_PRESENT_FMT                      "%s, composition presentation"
#define KT_D2D_COMP_FALLBACK_EVENT                   "Direct2D composition could not be used here (step %lu), the window uses plain Direct2D"
#define KT_KSET_WD_D2DGDIFONT                        "Direct2D: use GDI font selection"
#define KT_D2D_BADGE                                 "D2D"   /* the renderer badge, paint-d2d.c */
#define KT_D2D_FALLBACK_EVENT                        "Direct2D renderer: the graphics device failed %d times in a row " \
        "(last loss 0x%08lX); this window now draws with the software renderer (WARP)."   /* the Terminal Window's Event Log, paint-d2d.c */
/* the Terminal Window's Event Log, paint-d2d.c: the graphics adapter the device runs on */
#define KT_D2D_ADAPTER_EVENT                         "Direct2D renderer: graphics adapter %s (vendor 0x%04X, device 0x%04X)"
#define KT_D2D_ADAPTER_SOFT_EVENT                    "Direct2D renderer: graphics adapter %s (vendor 0x%04X, device 0x%04X), software rendering"
/* the Terminal Window's Event Log, paint-d2d.c: the hardware overlay planes
 * of the monitor the window opens on (describe_overlays), one of the six
 * answers in place of %s */
#define KT_D2D_OVERLAY_EVENT_FMT                     "Direct2D renderer: hardware overlay planes on this monitor: %s"
#define KT_D2D_OVERLAY_NONE                          "none"
#define KT_D2D_OVERLAY_YES                           "yes"
#define KT_D2D_OVERLAY_DIRECT                        "yes, usable for the terminal's picture"
#define KT_D2D_OVERLAY_SCALING                       "yes, usable for the terminal's picture when scaled"
#define KT_D2D_OVERLAY_NOT_FORMAT                    "yes, not usable for the terminal's picture"
#define KT_D2D_OVERLAY_OTHER                         "unknown, another graphics adapter drives this monitor"
/* hknet/KiTTY#88 test builds, KITTY_TEST_D2D_REPAIR=1 (window.c
 * kitty_test_repair): three window-menu entries that each do one part of
 * what a minimise and restore does, and the Event Log line each writes
 * (%d = the entry, %s = its name, then the window's, the client area's and
 * the visible frame's place and size on the screen) */
#define KT_TEST_MENU_REPAIR_REDRAW                   "Test #88: redraw everything"
#define KT_TEST_MENU_REPAIR_FRAME                    "Test #88: re-read the window frame"
#define KT_TEST_MENU_REPAIR_BUFFERS                  "Test #88: new swap chain buffers"
#define KT_TEST_MENU_REPAIR_DEVICE                   "Test #88: new device and swap chain"
#define KT_TEST_MENU_REPAIR_HIDESHOW                 "Test #88: hide and show the window"
#define KT_TEST_MENU_REPAIR_MINRESTORE               "Test #88: minimise and restore"
#define KT_TEST_MENU_REPAIR_CLOAK                    "Test #88: cloak and uncloak"
#define KT_TEST_MENU_REPAIR_FRAMEEXT                 "Test #88: extend the frame and back"
#define KT_TEST_MENU_REPAIR_MOVE                     "Test #88: move one pixel and back"
#define KT_TEST_MENU_REPAIR_RESIZE                   "Test #88: one pixel wider and back"
/* hknet/KiTTY#88 test builds: a window, display, power or session event and
 * where the window is then (%s = the event, then the monitor's device name) */
#define KT_TEST_EVENT_FMT                            "Test event: %s. Window %ld,%ld %ldx%ld, client at %ld,%ld %ldx%ld, visible frame %ld,%ld %ldx%ld, monitor %s, DXGI %s"
#define KT_TEST_REPAIR_EVENT                         "Test repair %d (%s): window %ld,%ld %ldx%ld, client at %ld,%ld %ldx%ld, visible frame %ld,%ld %ldx%ld"
/* the Terminal Window's Event Log, paint-d2d.c (layer_init): whether the
 * cursor blinks on a composition layer or in frames; %08lX = the failure */
#define KT_D2D_CURSOR_LAYER_EVENT                    "Direct2D renderer: the cursor blinks on a composition layer"
#define KT_D2D_CURSOR_LAYER_FAIL_EVENT               "Direct2D renderer: no composition layer for the cursor (0x%08lX), it blinks in frames"
/* the Terminal Window's Event Log, window.c: the window's font at the start
 * and after each change - the setting, the cell, the face GDI selected */
#define KT_FONT_EVENT                                "Font: %s, %d pt, cell %d x %d px, GDI face %s, weight %d"
/* the same for Direct2D, paint-d2d.c: the file and weight it draws with */
#define KT_D2D_FONT_EVENT                            "Direct2D font: %s, weight %d, %s"
#define KT_D2D_FONT_NOFILE                           "no font file"
#define KT_D2D_FONT_VIA_GDI                          "the face GDI selects (d2dgdifont=yes)"
#define KT_D2D_FONT_VIA_DWRITE                       "DirectWrite's match for the font name"
#define KT_KSET_WD_FRAMEPACE                         "Frame pacing:"
#define KT_KSET_WD_FP_AUTO                           "Follow the display (auto)"
#define KT_KSET_WD_FP_30                             "30fps"
#define KT_KSET_WD_FP_20                             "20fps"
#define KT_KSET_WD_FP_FIXED                          "PuTTY's fixed (20ms)"
#define KT_KSET_WD_RENDERER_NOTE                     "Renderer and frame pacing apply to new terminal windows only."
/* Terminal > Renderer: how the window is drawn. Bugs: the repairs for a
 * compositor that misplaces the Direct2D picture (hknet/KiTTY#88) */
#define KT_KSET_WD_RENDERER_TITLE                    "How the terminal window is drawn"
#define KT_KSET_WD_RENDERER_GROUP                    "Renderer"
#define KT_KSET_WD_BUGS                              "Bugs"
#define KT_KSET_WD_DISPREPAIR                        "After a display mode or work area change (Direct2D):"
#define KT_KSET_WD_DR_NO                             "Do nothing (default)"
#define KT_KSET_WD_DR_MOVE                           "Move the window one pixel and back"
#define KT_KSET_WD_DR_RESIZE                         "Make the window one pixel wider and back"
#define KT_KSET_WD_DR_HIDE                           "Hide and show the window"
#define KT_KSET_WD_DISPREPAIR_NOTE                   "For a terminal picture that sits up and left of its place after the " \
        "display woke or changed mode. Move and wider skip a maximised window."
/* the Terminal Window's Event Log, window.c: the repair [KiTTY]
 * d2ddisplayrepair made after a display mode or work area change */
#define KT_D2D_DISPREPAIR_MOVE_EVENT                 "Direct2D renderer: window moved one pixel and back after a display change (d2ddisplayrepair=move)"
#define KT_D2D_DISPREPAIR_RESIZE_EVENT               "Direct2D renderer: window made one pixel wider and back after a display change (d2ddisplayrepair=resize)"
#define KT_D2D_DISPREPAIR_HIDE_EVENT                 "Direct2D renderer: window hidden and shown after a display change (d2ddisplayrepair=hide)"
#define KT_D2D_DISPREPAIR_MAX_EVENT                  "Direct2D renderer: no repair after a display change, the window is maximised (d2ddisplayrepair=%s)"
#define KT_KSET_WD_CTRLTAB                           "Ctrl+Tab window switching (needs per Session Setting too)"
#define KT_KSET_WD_TRANSPARENCY                      "Window transparency"
#define KT_KSET_WD_SENDTERMENV                       "Send COLORTERM and TERM_PROGRAM"
#define KT_KSET_WD_BGIMAGE                           "Background images"
#define KT_KSET_WD_ICONS                             "Icons"
#define KT_KSET_WD_SLIDEDELAY                        "Slideshow interval fallback, seconds (0 = none):"
#define KT_KSET_WD_SHRINK                            "Resample a large image for Stretch+"
#define KT_KSET_WD_TRAYMODE                          "Terminal minimize to Tray/Launcher:"
#define KT_KSET_WD_TRAY_AUTO                         "Launcher if running, else Tray (default)"
#define KT_KSET_WD_TRAY_OWN                          "Tray icon per window"
#define KT_KSET_WD_TRAY_LAUNCHER                     "Launcher (starts one if needed)"
#define KT_KSET_WD_ICONFILE                          "Icon library for session icons (.exe, .dll or .icl):"
#define KT_KSET_WD_ICONFILE_NOTE                     "A session's Window > Title & Icon panel picks one of its icons for " \
        "the terminal window. Read at the next start. Blank = kitty++.icl beside kitty.exe, else kitty.exe."
#define KT_KSET_WD_ICONFILE_SELECT                   "Select the icon file"
/* [KiTTY] sessionicons: each session's icon in front of its name in the
 * launcher menu and Manage Sessions (hknet/KiTTY#62) */
#define KT_KSET_WD_SESSIONICONS                      "Show session icons in KiTTY++"
#define KT_KSET_WD_PRINTING_TITLE                    "Printing the clipboard and the whole buffer"
#define KT_KSET_WD_PRINTING                          "Printing"
#define KT_KSET_WD_PRINT_PITCH                       "Line pitch, printer units:"
#define KT_KSET_WD_PRINT_LINES                       "Lines per page:"
#define KT_KSET_WD_PRINT_CHARS                       "Characters per line:"
#define KT_KSET_WD_FONTFB_TITLE                      "Characters the terminal font lacks"
#define KT_KSET_WD_FONTFB                            "Font fallback"
#define KT_KSET_WD_FONTFB_ACTIVE                     "Draw missing characters from fallback fonts"
#define KT_KSET_WD_FONTFB_LIST                       "Fonts to try first (comma-separated):"
#define KT_KSET_WD_FONTFB_LIST_NOTE                  "Font names as Windows shows them, e.g. Symbols Nerd Font Mono, " \
        "JetBrains Mono. A leading ! replaces the built-in list instead of preceding it."

/* Application/KiTTY++ Settings/Connection & reconnect */
#define KT_KSET_CN_TITLE                             "Auto-Reconnect-Option and In-Line-Confirmations"
#define KT_PXFWD_TITLE                               "Proxy forwards"
#define KT_PXFWD_CHAINS                              "Jump-host chains"
#define KT_PXFWD_NOTE                                "A named proxy may itself go through a named proxy. This caps " \
        "how long such a chain may get before the connection is refused."
#define KT_KSET_CN_RECONNECT                         "Reconnect"
#define KT_KSET_CN_AUTORECONNECT                     "Reconnect automatically when the link drops"
#define KT_KSET_CN_AUTORECONNECT_NOTE                "Master switch for every session's reconnect boxes."
#define KT_KSET_CN_DELAY                             "Wait between reconnect attempts, seconds:"
/* reconnect by failure condition (kitty_reconnect.c, hknet/KiTTY#66) */
#define KT_KSET_CN_MAXDELAY                          "Max retry timer, seconds:"
#define KT_KSET_CN_BACKOFF                           "Backoff factor (1 = fixed wait):"
#define KT_RC_WHEN                                   "When reconnecting fails:"
#define KT_RC_COND_DNS                               "Name does not resolve"
#define KT_RC_COND_TCP                               "No TCP connection"
#define KT_RC_COND_PRELOGIN                          "Closed before login"
#define KT_RC_COND_AGENTLOCKED                       "Agent key locked"
#define KT_RC_COND_PROMPT                            "Login prompt not answered"
#define KT_RC_COND_NOKEY                             "No agent, no key"
#define KT_RC_COND_LOGINCLOSED                       "Closed during login"
#define KT_RC_COND_REFUSED                           "Login refused"
#define KT_RC_COND_OTHER                             "Not recognised"
#define KT_RC_ACT_RETRY                              "keep retrying"
#define KT_RC_ACT_THREE                              "retry 3 times"
#define KT_RC_ACT_ONCE                               "retry once"
#define KT_RC_ACT_STOP                               "stop"
#define KT_RC_ACT_WAIT                               "wait for unlock"
#define KT_RC_LOG_RETRY                              "Reconnect: %s (%s) - %s, attempt %d, next in %d s"
#define KT_RC_LOG_WAIT                               "Reconnect: %s (%s) - waiting until the agent's key is usable; press Enter to reconnect"
#define KT_RC_LOG_STOP                               "Reconnect: %s (%s) - stopped"
#define KT_RC_LOG_UNLOCKED                           "Reconnect: the agent's key is usable again - reconnecting"
#define KT_RC_LOG_KEYGONE                            "Reconnect: the key is no longer in the agent - stopped"
#define KT_RC_LOG_REPORT                             "Reconnect: this failure is not recognised - please report the message above"
#define KT_RC_HINT_MAXAUTHTRIES                      "Reconnect: the server's MaxAuthTries was reached - the agent offers too many keys; give the session its key file, or load fewer keys"
#define KT_RC_SESS_LOGIN                             "Retries after a failed login:"
#define KT_RC_SESS_ASSETTINGS                        "as in KiTTY++ Settings"
#define KT_RC_SESS_NEVER                             "never"
#define KT_KSET_CN_CHAINMAX                          "Longest allowed chain of jump hosts:"
#define KT_KSET_CN_NOSAVE                            "Do not keep a typed login name and password in the session"
#define KT_PASSWORDS_TITLE                           "Interactive Login"
/* Application > Security > Master Password (kitty_config_app.c) */
#define KT_MPWCOST_TITLE                             "Master Password"
#define KT_MPWCOST_GROUP                             "Folder store master password"
#define KT_MPWCOST_SCOPE                             "Only for a folder store with a master password (Storage & Backup)."
#define KT_MPWCOST_NOW_FMT                           "Now: %s, %s per unlock."
#define KT_MPWCOST_NOW_OLD_FMT                       "Now: %s (KiTTY++ 0.85.1.23 and older)."
#define KT_MPWCOST_NOW_NONE                          "Now: no master password set up."
#define KT_MPWCOST_NOW_BAD                           "Now: Argon2 values out of range, store locked."
#define KT_MPWCOST_LIST                              "Master password hash (Argon2id):"
#define KT_MPWCOST_CUSTOM                            "Custom"
#define KT_MPWCOST_DEFAULT_FMT                       "%s (default)"
#define KT_MPWCOST_MEM                               "Memory (MiB):"
#define KT_MPWCOST_MS                                "Time per unlock (ms):"
#define KT_MPWCOST_RANGE_FMT                         "Custom: %u to %u MiB, 100 to 10000 ms."
#define KT_MPWCOST_WARN                              "Memory needed at every unlock, on every PC that opens this store."
#define KT_MPWCOST_CHANGE                            "Change: stored passwords re-encrypted at the next unlock."
#define KT_MPWCOST_EXPORT                            "Export bundles: 64 MiB, independent of this setting."
#define KT_PASSWORDS_TYPED                           "A login you typed"
#define KT_PASSWORDS_TYPED_DEFAULT                   "Unticked (the default): after a login, the name and password " \
        "you typed stay in the running session."
#define KT_PASSWORDS_TYPED_CONSEQUENCE               "A duplicate session logs in with them, and Save in the terminal " \
        "window's Change Settings writes them into the saved session."
#define KT_KSET_CN_CONFIRM                           "Confirmations"
#define KT_KSET_CN_MODALERRORS                       "Connection errors as pop-up boxes, not in the terminal"
#define KT_KSET_CN_NEWKEY                            "Unknown host key:"
#define KT_KSET_CN_CHANGEDKEY                        "Changed host key:"
#define KT_KSET_CN_WEAKKEY                           "Weak key or algorithm:"
#define KT_KSET_CH_POPUP                             "Pop-up box"
#define KT_KSET_CH_TERMINAL                          "Prompt in the terminal"
#define KT_CLIENT_IDENTITY_TITLE                     "Client identity"
#define KT_CLIENT_IDENTITY_BANNER                    "SSH banner"
#define KT_KSET_CN_SSHVERSION                        "Client version string (what the server is told):"
#define KT_KSET_CN_SSHVERSION_NOTE                   "Blank = KiTTY++'s own. Not the protocol selector - that is a " \
        "session's SSH panel."
#define KT_KSET_CN_SSHVERSION_PREVIEW                "The server is told: %s"

/* Application/KiTTY++ Settings/Transfers & Tools */
#define KT_KSET_TT_TITLE                             "Helper programs and transfers"
#define KT_KSET_TT_KSCP                              "File copy (kscp)"
#define KT_KSET_TT_PSCPPATH                          "File-copy helper (kscp.exe or pscp.exe):"
#define KT_KSET_TT_PSCPPATH_SELECT                   "Select the file-copy helper"
#define KT_KSET_TT_PSCPPATH_NOTE                     "Blank = KiTTY++ finds it at each start (kscp.exe beside it, then " \
        "PuTTY's pscp.exe) and stores nothing. Set it only to force one binary."
#define KT_KSET_TT_PSCPPATH_FOUND                    "Found at this start: %s"
#define KT_KSET_TT_PSCPPATH_NONE                     "nothing - no kscp.exe or pscp.exe in the usual places"
#define KT_KSET_TT_PSCPPORT                          "Port for file transfers (* = the session's port):"
#define KT_KSET_TT_DOWNLOADDIR                       "Download folder:"
#define KT_KSET_TT_LOCATE                            "Locate..."
#define KT_KSET_TT_UPLOADDIR                         "Default Upload Folder:"
#define KT_KSET_TT_UPLOADDIR_NOTE                    "Where Send File opens and where a file the far end asks to read is looked up, unless the session sets its own folder."
#define KT_KSET_TT_NOTIFY                            "System notification on finished up-/download"

/* Application/KiTTY++ Settings/Transfers & Tools/OSC 5113 (kitten) */
#define KT_KSET_KITTEN_TITLE                         "Transfers over the session (kitten transfer): global defaults"
#define KT_KSET_KITTEN_DEFAULTS                      "Defaults for every session"
#define KT_KSET_KITTEN_MAX_NOTE                      "Per arriving file; 0 = no limit."
#define KT_KSET_KITTEN_NOTE                          "A session can set its own on Connection > File-Transfer-Settings."

/* Application/KiTTY++ Settings/Launcher */
#define KT_KSET_LA_TITLE                             "The Launcher"
#define KT_KSET_LA_MENU                              "Launcher Tray Menu"
#define KT_KSET_LA_RELOAD                            "Keep my hand-edited launcher menu"
#define KT_KSET_LA_SECOND                            "A second launcher:"
#define KT_KSET_LA_SECOND_EXITS                      "Exits"
#define KT_KSET_LA_SECOND_STARTS                     "Starts anyway"
#define KT_KSET_LA_DBLCLICK                          "Tray icon double-click opens:"
#define KT_KSET_LA_DBL_CONFIG                        "Configuration"
#define KT_KSET_LA_DBL_MANAGE                        "Manage Sessions"
#define KT_KSET_LA_DBL_QUICK                         "Quick Connect"
#define KT_KSET_LA_GLOBALHOTKEY                      "Global hotkey:"
#define KT_KSET_LA_GLOBALHOTKEY_APPLY                "Apply"
#define KT_KSET_LA_WORKPLACE                         "Workplace proxy mode"
#define KT_KSET_LA_EXITWITH                          "Workplace mode closes the launcher it started"
#define KT_KSET_LA_NOTICE                            "Workplace notice stays on screen, seconds:"
#define KT_KSET_LA_UNHIDE                            "Show hidden windows again after the launcher ends:"
#define KT_KSET_UNIT_SECONDS                         "s"
#define KT_KSET_LA_UNHIDE_NEVER                      "0 = never: hidden windows stay hidden until Launcher restart."
#define KT_KSET_LA_READ_AT_START                     "The launcher is a separate program: a running launcher " \
        "follows a change here at once."
#define KT_KSET_LA_START                             "Start"
#define KT_KSET_LA_START_AT_LOGIN                    "Start Launcher at Login"
#define KT_KSET_LA_START_NOW                         "Start Launcher Now"

/* The three panel side-jobs of the settings tree */
#define KT_CONNECTION_RECONNECT_GLOBAL_OFF           "Switched off for every session, on Application > KiTTY++ " \
        "Settings > Reconnect & Prompts."
#define KT_ZMODEM_GLOBAL_ENABLE                      "Enable ZModem transfers in every session"
#define KT_ZMODEM_GLOBAL_OFF_NOTE                    "ZModem is switched off: Application > KiTTY++ Settings > " \
        "Transfers & Tools > ZModem."
#define KT_NAMED_PROXIES_DEFAULTS_TITLE              "Defaults for the proxy Host field"
#define KT_NAMED_PROXIES_HOSTFIELD_GROUP             "What the Host field of a named proxy means"
#define KT_NAMED_PROXIES_HOSTFIELD_INTRO             "It can hold a host name, or the name of a saved session whose " \
        "settings then make the jump connection. Each definition chooses on its \"..this is..\" line; " \
        "\"as globally configured\" uses this default:"
#define KT_NAMED_PROXIES_HOSTFIELD                   "Host field default:"
#define KT_NAMED_PROXIES_HOSTFIELD_SESSION           "session name, then host name"
#define KT_NAMED_PROXIES_HOSTFIELD_HOST              "host name only"
#define KT_NAMED_PROXIES_HOSTFIELD_SESSION_MEANS     "Session name, then host name: if a saved session of that name " \
        "exists, its settings - its own proxy included - make the jump; otherwise the field is a host name. " \
        "PuTTY's classic rule."
#define KT_NAMED_PROXIES_HOSTFIELD_HOST_MEANS        "Host name only: always a host name. Safer - a jump host that " \
        "happens to share a saved session's name cannot pull that session's settings in."
#define KT_NAMED_PROXIES_HOSTFIELD_OVERRIDE          "A definition that chooses for itself ignores this default."

/* Application/Session parameter */
#define KT_SESSION_PARAMETER_THE_SESSION_LIST        "The Session Panel"
#define KT_SESSION_PARAMETER_THE_LIST                "The List-View settings"
#define KT_SESSION_PARAMETER_LENGTH_IN_ROWS_7        "Least length, in rows (" \
        KITTY_STR(KITTY_CFG_SESSION_ROWS_MIN) " or more):"
#define KT_SESSION_PARAMETER_SHOW_DEFAULT_SETTINGS   "Show \"Default Settings\":"
#define KT_SESSION_PARAMETER_DEFAULT_NEVER           "never"
#define KT_SESSION_PARAMETER_DEFAULT_ALWAYS          "always"
#define KT_SESSION_PARAMETER_DEFAULT_ROOT            "only in root"
#define KT_SESSION_PARAMETER_RESET_DEFAULT           "Reset Default Settings"
#define KT_SESSION_PARAMETER_RESET_DEFAULT_Q         "Reset \"Default Settings\" to the KiTTY++ defaults?\n\n" \
        "Everything set in \"Default Settings\" is replaced. To keep it, choose Cancel, " \
        "load \"Default Settings\", save it under a new session name, then reset.\n\n" \
        "New sessions start from \"Default Settings\"; saved sessions do not change."
#define KT_SESSION_PARAMETER_RESET_DEFAULT_YES       "Reset"
#define KT_SESSION_PARAMETER_RESET_DEFAULT_NO        "Cancel"
#define KT_SESSION_PARAMETER_RESET_DEFAULT_DONE      "\"Default Settings\" reset to the KiTTY++ defaults."
/* %s = the store's error */
#define KT_SESSION_PARAMETER_RESET_DEFAULT_FAILED    "\"Default Settings\" could not be written: %s"
#define KT_SESSION_PARAMETER_SHOW_FOLDERS_AS_ROWS_NOT "Foldernavigation in the Session-List (applies at next start)"
#define KT_SESSION_PARAMETER_SEARCH_THE_LIST_AS_YOU  "Search the list as you type"
#define KT_SESSION_PARAMETER_CONFIRM_DELETE          "Require confirmation before deleting a session"
#define KT_SESSION_PARAMETER_OPENING                 "Load Last Session / Quick-Connect-Mode"
#define KT_SESSION_PARAMETER_OPEN_ON_THE_LAST_USED   "Load last used Session (off = quick connect)"
#define KT_SESSION_PARAMETER_QUICK_CONNECT_STARTS_EVERY_KITTY "Quick connect starts every KiTTY++ on Default Settings with the " \
        "cursor already in Host Name: type an address and press Enter."
#define KT_SESSION_PARAMETER_DOUBLE_CLICK_A_SESSION  "Double-click a session to:"
#define KT_SESSION_PARAMETER_DOUBLE_CLICK_ENTER_TOO  "Also for Enter in the session list or in the name field above " \
        "it. Default button: Open or Start, to match."
#define KT_SESSION_PARAMETER_PROXY                   "Proxy"
#define KT_SESSION_PARAMETER_SHOW_THE_PROXY_CHOOSER  "Show the proxy chooser:"
#define KT_SESSION_PARAMETER_NEVER_ALSO_HIDES_THE_EDIT "Never also hides the Edit button. Definitions stay on " \
        "Application > Named Proxies."

/* Application/Updates */
#define KT_UPDATES_KEEPING_KITTY_UP_TO_DATE          "Keeping KiTTY++ up to date"
#define KT_UPDATES_UPDATE_CHECK                      "Update check"
#define KT_UPDATES_CHECK_FOR_UPDATES_WHEN_KITTY      "Check for updates of KiTTY++"
#define KT_UPDATES_CHECK_FOR_UPDATES_NOW             "Check for updates now"

/* Comment */
#define KT_COMMENT_COMMENT_FOR_THIS_SESSION          "Comment for this session"
#define KT_COMMENT_SESSION_COMMENT                   "Session comment"
#define KT_COMMENT_NOTIFY                            "Notify the user at login"

/* Application/Named Proxies */
#define KT_NAMED_PROXIES_PROXY_DEFINITIONS_SHARED_BY_EVERY "Proxy Definitions"
#define KT_NAMED_PROXIES_DEFINITION                  "Definition"
#define KT_NAMED_PROXIES_SHOW                        "show"
#define KT_NAMED_PROXIES_NAME_PICK_ONE_TO_EDIT       "Name (pick one to edit, or type a new one):"
#define KT_NAMED_PROXIES_TYPE                        "Type:"
#define KT_NAMED_PROXIES_NAME_IP                     "Name/IP:"
#define KT_NAMED_PROXIES_PORT                        "Port:"
#define KT_NAMED_PROXIES_THIS                        ".. this is .."
#define KT_NAMED_PROXIES_USERNAME                    "Username:"
#define KT_NAMED_PROXIES_PASSWORD                    "Password:"
#define KT_NAMED_PROXIES_COMMAND_TO_SEND_TELNET_LOCAL "Command to send (Telnet / Local / SSH execute or " \
        "subsystem types):"
#define KT_NAMED_PROXIES_EXCLUDE_HOSTS_IPS_SEPARATE  "Exclude Hosts/IPs (separate with commas or spaces):"
#define KT_NAMED_PROXIES_DNS_LOOKUP_AT_PROXY         "DNS lookup"
#define KT_NAMED_PROXIES_PRINT_DIAGNOSTICS           "Diagnostics"

/* ---- Shared captions and wordings (every binary) ---- */

/* Message-box, notice and window captions */
#define KT_CAP_KITTY                                 "KiTTY++"
#define KT_CAP_ERROR                                 "Error"
#define KT_CAP_INFO                                  "Info"
#define KT_NOTEPAD_SAVE_FAILED_FMT                   "Not saved: %s\n%s.\n\n" \
        "The file is left as it was. The text is still in the editor."
#define KT_START_FAILED_FMT                          "Could not be started:\n%s\n\n%s"
/* RunCommand (kitty_winutil.c): WinSCP, FileZilla, the editor, the launcher's
 * starts - a notice and an Event Log line */
#define KT_CAP_START_FAILED                          "Program not started"
#define KT_START_FAILED_EVENT_FMT                    "Could not be started: %s: %s"
/* Tools > Open Logfile: no program opened the log (window.c IDM_OPENLOGFILE) */
#define KT_CAP_OPEN_LOG_FILE                         "Open Logfile"
#define KT_OPEN_LOG_FAILED_FMT                       "The log file could not be shown:\n%s\n\n%s"
#define KT_OPEN_LOG_FAILED_EVENT_FMT                 "Open Logfile failed for %s: %s"
#define KT_URL_OPEN_FAILED_FMT                       "The link could not be opened:\n%s\n\n%s"
#define KT_URL_OPEN_FAILED_APP_FMT                   "The link could not be opened:\n%s\n\nwith the browser set for links:\n%s\n\n%s"
/* A session whose custom URL regex does not compile (kitty/url/urlhack.c):
 * the notice (title KT_CAP_URL_REGEX) and the line in the window's Event
 * Log. %s = the engine's error; the Event Log line also carries the
 * pattern. */
#define KT_URL_REGEX_FALLBACK_FMT                    "The custom URL regex is invalid: %s\n" \
        "Links use the default pattern."
#define KT_URL_REGEX_FALLBACK_EVENT_FMT              "The custom URL regex is invalid: %s. " \
        "Links use the default pattern. Custom regex: %s"
#define KT_CAP_KAGEANT                               "kageant"
#define KT_CAP_KITTYGEN                              "KiTTY++ Key Generator"
#define KT_CAP_KITTYGEN_ERROR                        "KiTTY++ Key Generator Error"
#define KT_CAP_KITTYGEN_WARNING                      "KiTTY++ Key Generator Warning"
#define KT_CAP_KITTYGEN_FATAL                        "KiTTY++ Key Generator Fatal Error"
#define KT_CAP_HELLO                                 "Windows Hello"
#define KT_CAP_HELLO_KEYS                            "Windows Hello protected keys"
#define KT_CAP_SK_KEYS                               "FIDO security keys"
/* why a security key did not sign: kageant's client log and the agent
 * failure, after "security key: " (kitty_hello.c kitty_sk_assert) */
#define KT_SK_NO_WEBAUTHN                            "webauthn.dll not available (Windows 10 1903 or later required)"
#define KT_SK_BUSY                                   "another Windows Hello or security key request in progress"
#define KT_SK_CANCELLED                              "cancelled or timed out"
#define KT_SK_NOT_THIS_DEVICE                        "key not found on the inserted security key"
#define KT_SK_WINDOWS_ERROR                          "Windows refused the request: %s (0x%08lX)"
/* kitty_sk_make given a key type that is not a FIDO type (a program error) */
#define KT_SK_NOT_SK_TYPE                            "not a security key type"
/* the Terminal Window's Event Log while kitty.exe waits for the device */
#define KT_SK_SIGN_WAIT                              "Security key: waiting for the touch (Windows Security window)"
#define KT_HELLO_UNLOCK_WAIT                         "Windows Hello: waiting for the confirmation (Windows Security window)"
#define KT_CAP_LAUNCHER                              "KiTTY++ Launcher"
#define KT_CAP_LAUNCHER_HOTKEY                       "KiTTY++ Launcher hotkey"
#define KT_CAP_SESSION_IMPORT                        KT_MIG_BOX_TITLE  /* the Migration panel's box carries the same title */
#define KT_CAP_SESSION_EXPORT                        "KiTTY++ session export"
#define KT_CAP_UPDATE                                "KiTTY++ Update"
#define KT_CAP_CLIPBOARD                             "KiTTY++ clipboard"
#define KT_CAP_FILE_ASSOC                            "KiTTY++ file association"
#define KT_CAP_SAVE_SESSION                          "Save session"
#define KT_CAP_SELECT_FOLDER                         "Select a folder..."

/* Message texts shown at more than one place */
#define KT_MSG_UNKNOWN_ERROR                         "unknown error"
#define KT_MSG_INIT_REGISTRY                         "Initializing registry."
#define KT_MSG_SSH_ONLY                              "This function is only available with SSH connections."

/* System-menu and tray-menu items */
#define KT_MENU_EXIT                                 "E&xit"
#define KT_MENU_ABOUT                                "&About"
#define KT_MENU_HELP                                 "&Help"

/* Command-line diagnostics */
#define KT_CLI_OPTION_NEEDS_ARG                      "option \"%s\" requires an argument"

/* @@BATCH_SECTIONS@@ - later sections are added below this line */

/* ---- kitty core modules (launcher, commands, transfers, update) ---- */

/* Captions of these modules' boxes, notices and dialogs */
#define KT_CAP_PORT_FORWARDING                       KT_TUNNELS_PORT_FORWARDING  /* "Port forwarding" - the Tunnels panel's group title */
/* The application notification's notice window (kitty_notes.c) */
#define KT_CAP_KITTYPP                               "KiTTY++"
#define KT_CAP_CFGDIR_NOT_FOUND                      "KiTTY++: configdir not found"
#define KT_CAP_RESTORE_REG_SESSIONS                  "KiTTY++ - restore your registry sessions?"
#define KT_CAP_REG_SESSIONS_SET_ASIDE                "KiTTY++ - your registry sessions were set aside"
#define KT_TWIN_TYPE_FILE_TITLE                      "Type text file"
#define KT_TWIN_TYPE_FILE_NOT_READ_FMT               "%s: not read (too large or not readable)"
#define KT_CAP_SAVE_FILE                             "Save file..."
#define KT_CAP_SEND_FILE                             "Send file..."
#define KT_CAP_URL_REGEX                             "URL regex"
#define KT_CAP_DELETE_HIVE                           "KiTTY++ - delete the registry hive"
#define KT_CAP_PASSWORD                              KT_PROXY_PASSWORD  /* "Password" - the /passwd box carries the panel's word */
#define KT_CAP_PRINT_REPORT                          "Print report"
#define KT_CAP_UPDATE_SIG_REJECTED                   "KiTTY++ Update - signature rejected"
#define KT_CAP_UPDATE_AVAILABLE                      "KiTTY++ update available"
#define KT_CAP_AUTOPW                                "KiTTY++ auto-login password"
#define KT_CAP_AGENT_UNVERIFIED                      "KiTTY++: SSH agent not verified"
#define KT_CAP_HOTKEY_CONFLICT                       "KiTTY++ session hotkey conflict"
#define KT_CAP_WORKPLACE_ON                          "Workplace proxy mode is ON"
#define KT_CAP_WORKPLACE_TIMEOUT                     "Workplace proxy mode has timed out"
#define KT_CAP_WORKPLACE_OFF                         "Workplace proxy mode is OFF"
#define KT_CAP_WORKPLACE_INACTIVE                    "Workplace proxy mode is not active"
#define KT_CAP_URL_HANDLERS                          "KiTTY++ URL handlers"
#define KT_CAP_ZMODEM                                "KiTTY++ ZModem"
/* the bell's wave file cannot be played (window.c wintw_bell): a terminal
 * Event Log line (kitty/kitty_evclass.c: notable), %s = the file */
#define KT_BELL_LOG_WAV_FAILED_FMT                   "Bell: the sound file %s does not play, the bell uses the default sound for this session"
#define KT_CAP_XFER                                  "KiTTY++ transfer"
#define KT_CAP_XFER_CANCELLED                        "KiTTY++ transfer - cancelled"
#define KT_CAP_RUN_CLIP_CMD                          "KiTTY++ - run clipboard command"
#define KT_CAP_KEY_NOT_IN_AGENT                      "KiTTY++ - the key is not in the agent"
#define KT_CAP_OSC52_SESSION                         "KiTTY++ - allow for the whole session?"

/* Tray-menu and system-menu items (kitty.c, kitty_launcher.c, kitty_specialmenu.c) */
#define KT_MENU_HIDE_ALL                             "&Hide all"
#define KT_MENU_UNHIDE_ALL                           "&Unhide all"
#define KT_MENU_WINDOW_UNIQUE                        "Show &one window at a time"
#define KT_MENU_SHOW_NEXT_ON_CLOSE                   "Show &next window on close"
/* One exit confirmation for windows closed together (window.c TIMER_CLOSEGROUP) */
#define KT_CLOSE_GROUP_CONFIRM                       "Are you sure you want to close these %d sessions?"
#define KT_MENU_OPENED_SESSIONS                      "&Open Sessions"
/* After "Open Sessions" and after a folder's name in that list: how many
 * windows, and how many of them are hidden ("&Open Sessions (12, 7 hidden)"). */
#define KT_MENU_OPENED_COUNTS                        " (%d, %d hidden)"
#define KT_MENU_OPENED_COUNTS_NONE_HIDDEN            " (%d)"
/* Between the parts of a window's entry in that list - name, session, title -
 * and between a window's name and its title (window.c). Wide: both are built
 * from Unicode text. */
#define KT_WINLABEL_SEP                              L" - "
/* After the entry of a window whose session is over (its connection closed or
 * lost, the window still open): the entry stays clickable (hknet/KiTTY#54). */
#define KT_WINLABEL_DISCONNECTED                     L" (disconnected)"
#define KT_WINLABEL_ORDINAL                          L" #%d"
/* The launcher's folder context menu (right click on a session folder) */
#define KT_MENU_OPEN_FOLDER_ALL                      "Open all %d sessions in \"%.200s\""
#define KT_LAUNCHER_OPEN_FOLDER_CONFIRM              "Open all %d sessions in \"%.200s\"?"
/* The launcher's session context menu (right click on a saved session): each
 * entry only when that tool is installed (cyd01/KiTTY#501). */
#define KT_MENU_OPEN_IN_WINSCP                       "Open in Win&SCP"
#define KT_MENU_OPEN_IN_FILEZILLA                    "Open in File&Zilla"
#define KT_MENU_REFRESH                              "&Refresh"
#define KT_MENU_CONFIGURATION                        "&Configuration"
#define KT_MENU_TTYED                                "&TTY-ed"
#define KT_MENU_START_AT_LOGIN                       "Start &at login"
#define KT_MENU_UPDATE_AVAILABLE                     "Update available: KiTTY++ %s%s - install..."
#define KT_MENU_WORKPLACE_ON_LEFT                    "&Workplace proxy ON: \"%.200s\" for another %s - switch off now"
#define KT_MENU_WORKPLACE_ON                         "&Workplace proxy ON: every connection uses \"%.200s\" - switch off"
#define KT_MENU_WORKPLACE_LAST_USED                  "%.250s (last used)"
#define KT_MENU_WORKPLACE_OFF                        "&Workplace proxy mode (off) - use one proxy for everything"
#define KT_MENU_WORKPLACE_NEEDS_PROXY                "Workplace proxy mode (needs a named proxy)"
#define KT_MENU_USER_COMMAND                         "&User Command"
/* The launcher's session menu, greyed last entry when sessions are past the
 * ceiling of the menu (kitty_menuslots.h NB_MENU_MAX): how many it left out. */
#define KT_MENU_SESSIONS_NOT_SHOWN                   "(%d more sessions not shown)"

/* kitty_startup.c: startup; kitty_regbackup.c: the registry store's .sav export and loader; kitty_portfwd.c: port forwardings */
#define KT_MAIN_INFO_CLEANING_BACKUP                 "Cleaning backup registry"
#define KT_MAIN_INFO_SAVING_REGISTRY                 "Saving registry"
#define KT_MAIN_INFO_PREPARING_REGISTRY              "Preparing local registry"
/* kitty_params.c CreateDefaultIniFile: the file and Windows' reason */
#define KT_MAIN_INI_CREATE_FAILED_FMT                "KiTTY++ could not create\n" \
        "    %s\n" \
        "(%s). Settings are not saved in this run."
#define KT_MAIN_INFO_LOADING_SESSIONS                "Loading saved sessions."
#define KT_MAIN_INFO_LOADING_FROM_FILE               "Loading saved sessions from file."
#define KT_MAIN_INFO_FIRST_RUN_PUTTY                 "First time running. Loading saved sessions from PuTTY registry."
#define KT_MAIN_INFO_RESTORING                       "Restoring registry sessions."
#define KT_MAIN_INFO_LOADING_KEY                     "Loading %s"
#define KT_MAIN_WRONG_PASSWORD                       "Wrong password"
#define KT_MAIN_SAV_UNKNOWN_TYPE                     "Unknown value type"
#define KT_MAIN_PORTFWD_LEGEND                       "\n[C] Listening in the current process\n[X] Listening in another process\n[-] No Listening\n"
#define KT_MAIN_CFGDIR_DIAG_DRIVE                    "Drive %c: is not available, so this looks like a " \
        "disconnected disk rather than a missing folder."
#define KT_MAIN_CFGDIR_DIAG_PARENT                   "The folder above it does exist, so only the last part " \
        "of the path is missing - a typo or a rename."
#define KT_MAIN_CFGDIR_DIAG_NEITHER                  "Neither it nor the folder above it exists."
#define KT_MAIN_CFGDIR_DIAG_LOOKED                   "KiTTY++ has not created or removed anything here - it only " \
        "looked."
#define KT_MAIN_CFGDIR_MISSING                       "kitty.ini points configdir at a directory that is not there:\n\n" \
        "    %s\n\n" \
        "%s\n\n" \
        "Start anyway, as if configdir had not been set?\n\n" \
        "Yes  -  start now; whatever is kept in that directory is not listed.\n" \
        "No   -  quit, so you can fix the path in kitty.ini first."
#define KT_MAIN_CFGDIR_WARN                          "KiTTY++ has not written to or removed that directory - this " \
        "check runs before anything is opened."
#define KT_MAIN_RESTORE_QUESTION                     "KiTTY++ previously ran in file mode (savemode=file in kitty.ini) and " \
        "set your registry sessions aside at:\n\n" \
        "    HKEY_CURRENT_USER\\%s\n\n" \
        "It is now starting in normal (registry) mode. Put those sessions " \
        "back?\n\n" \
        "The sessions currently in the registry are the working copy of " \
        "kitty.sav and are kept in that file, so nothing is lost either way.\n\n" \
        "Answer No and they stay set aside; you will not be asked again."
#define KT_MAIN_SET_ASIDE_NOTICE                     "KiTTY++ is starting in file mode (savemode=file in kitty.ini), " \
        "which keeps its sessions in kitty.sav and uses the registry " \
        "as its working copy.\n\n" \
        "Your existing registry sessions have been SET ASIDE, not " \
        "deleted. They are at:\n\n" \
        "    HKEY_CURRENT_USER\\%s\n\n" \
        "Start KiTTY++ without savemode=file and it will offer to put " \
        "them back."
#define KT_MAIN_SET_ASIDE_FAILED_FMT                 "KiTTY++ could not set your registry sessions aside before " \
        "loading kitty.sav (savemode=file in kitty.ini):\n\n" \
        "    HKEY_CURRENT_USER\\%s\n    %s\n\n" \
        "Nothing was changed. KiTTY++ stops here, so that kitty.sav " \
        "cannot overwrite those sessions."
#define KT_MAIN_RESTORE_FAILED_FMT                   "The sessions set aside at\n\n" \
        "    HKEY_CURRENT_USER\\%s\n\n" \
        "could not be put back:\n    %s\n\n" \
        "They are still set aside. The next start offers it again."
#define KT_MAIN_LOAD_FAILED_FMT                      "The sessions could not be loaded from the backup:\n\n" \
        "    %s\n\n" \
        "KiTTY++ goes on without what did not load. The file is unchanged."
/* The hint after a failed write, by Windows' error (kitty_winerr.h
 * kitty_write_hint): access denied, a file another program holds, access
 * denied that may be either (a whole-file replace: a session file) */
#define KT_WRITE_HINT_DENIED                         "This user may not write to the file or its folder."
#define KT_WRITE_HINT_HELD                           "Another program has the file open."
#define KT_WRITE_HINT_DENIED_OR_HELD                 "This user may not write to the file or its folder, or another program has it open."
/* kitty_params.c WriteParameter: a setting kitty.ini did not take, once per
 * run. The last %s is the hint with its leading space, or "" */
#define KT_INI_WRITE_FAILED_FMT                      "KiTTY++ could not save a setting to\n" \
        "    %s\n" \
        "(%s). The change is not saved.%s\n\n" \
        "This is reported once."
/* windows/storage.c: a session save to the folder store that failed after
 * its retries (kitty_params.c shows it); the Event Log record (903) carries
 * the session, the path and the reason. The last %s is the hint as above */
#define KT_SESSION_SAVE_FAILED_FMT                   "KiTTY++ could not save the session \"%s\" to\n" \
        "    %s\n" \
        "(%s). The change is not saved.%s"
/* kitty_store_acl.c: a folder or file created in the folder store without
 * the owner-only access rights (%s: the store root, or the path outside
 * it), once per store; the Event Log record (904) has the same words */
#define KT_STORE_ACL_NOT_SET_FMT                     "Access rights not set for %s: the drive or network share keeps none (FAT, exFAT, a NAS without them). " \
        "Anyone with access to it can change the stored host keys and sessions."
/* the same when setting them failed (second %s: Windows' reason) */
#define KT_STORE_ACL_FAILED_FMT                      "Access rights not set for %s (%s). " \
        "Anyone with access to it can change the stored host keys and sessions."
/* kitty_startup.c: putty.ini is retired; its settings move to kitty.ini once */
#define KT_MAIN_PUTTYINI_COPIED_FMT                  "KiTTY++ no longer reads putty.ini. Its settings were copied to\n" \
        "    %s\n" \
        "which is read from now on. putty.ini is left as it is and can be deleted."
#define KT_MAIN_INI_CONSOLIDATED_FMT                 "kitty.ini carried sections or settings twice. KiTTY++ merged them: each is\n" \
        "now there once, with the value KiTTY++ was using. The file as it was is kept as\n" \
        "    %s"
#define KT_MAIN_PUTTYCONF_MOVED_FMT                  "KiTTY++ no longer reads putty.conf. Its settings were copied to\n" \
        "    %s\n" \
        "which is read from now on. putty.conf is left as it is and can be deleted."
#define KT_MAIN_PUTTYINI_COPY_FAILED_FMT             "KiTTY++ no longer reads putty.ini, and it could not be copied to\n" \
        "    %s\n" \
        "(%s). Rename putty.ini to kitty.ini to keep its settings."
#define KT_SAV_FOREIGN_KEY_FMT                       "%s: not imported, key outside HKEY_CURRENT_USER\\%s: %s"
#define KT_SAV_IMPORT_FAILED_FMT                     "%s (Windows' registry tool reg.exe could not import it, exit code %lu)"
#define KT_SAV_EXPORT_FAILED_FMT                     "%s (Windows' registry tool reg.exe could not export the store, exit code %lu)"

/* kitty_commands.c: the /commands console */
#define KT_CMD_RES_INIT                              "ConfigDirectory=%s\nIniFileFlag=%d\nInitialDirectory=%s\nKittyIniFile=%s\nKittySavFile=%s\nKiTTYClassName=%s"
#define KT_CMD_RES_SESSION                           "Session: %s"
#define KT_CMD_RES_NO_SESSION_NAME                   "No saved session: this window was opened without one"
#define KT_CMD_RES_URLREGEX_DEFAULT                  "URL pattern: the built-in default\n%s"
#define KT_CMD_RES_URLREGEX_CUSTOM                   "URL pattern: custom\n%s"
#define KT_CMD_RES_URLREGEX_EMPTY                    "URL pattern: custom, and empty - no link is found"
#define KT_CMD_RES_URLREGEX_BAD                      "URL pattern: custom, does not compile: %s - links use the built-in default\n%s"
#define KT_CMD_RES_DELREG_PENDING                    "Waiting for the answer: delete HKCU\\%s?"
#define KT_CMD_RES_SAVEKTX_PENDING                   "Waiting for the file name in the Save-As box"
#define KT_CMD_RES_SAVEKTX_OPEN                      "The Save-As box is open already"
#define KT_CMD_RES_COPYTOPUTTY_FOLDER                "Not copied: the store in use is a folder store (savemode=dir). /copytoputty copies a registry store only."
#define KT_CMD_RES_COPYTOPUTTY_SAME_HIVE             "Nothing copied: this KiTTY++ uses PuTTY's hive already (KiClassName=PuTTY)"
#define KT_CMD_RES_SWITCHCRYPT_REMOVED               "Removed: .ktx files are no longer written encrypted (the key was built into every copy). Encrypted .ktx files are still read."
#define KT_CMD_RES_RUTTY_ALSO                        "Login script loaded. This session also has a rutty script " \
        "(Session > Scripting): while it runs, both watch the output and send."
#define KT_CMD_RES_SAVEMODE                          "Savemode is \"%s\", stored in %s"
#define KT_CMD_RES_SAVEMODE_NOINI                    "Savemode is \"%s\" for this window only: there is no kitty.ini to store it in"
#define KT_CMD_RES_SAVEMODE_NOT_STORED               "Savemode is \"%s\" for this window only: %s could not be written: %s"
#define KT_CMD_RES_SAVEMODE_READONLY                 "Savemode is \"%s\" for this window only: %s is read-only (readonly=yes)"
#define KT_CMD_RES_SAVEMODE_READONLY_POLICY          "Savemode is \"%s\" for this window only: the settings store is read-only (set by your administrator)"
#define KT_CMD_RES_SAVEMODE_POLICY                   "Savemode is \"%s\": set by your administrator"
/* /help: the end of a command's line when a policy key refuses it */
#define KT_CMD_HELP_POLICY_HELD                      " (set by your administrator)"
#define KT_CMD_DELREG_QUESTION                       "Delete KiTTY++'s registry hive?\n\n" \
        "    HKEY_CURRENT_USER\\%s\n\n" \
        "This removes every saved session, named proxy, cached host key and " \
        "setting stored there. It cannot be undone from inside KiTTY++ - the most " \
        "recent backup is your .sav file.\n\n" \
        "Delete it?"
#define KT_CMD_PASSWORD_IS                           "Your password is\n-%s-"
#define KT_CMD_NO_PASSWORD                           "No password."
/* /help: the category headings and the one-liner per command */
#define KT_CMD_CAT_WINDOW                            "Window & title (runtime toggles - persist via kitty.ini [KiTTY] size= / wintitle=)"
#define KT_CMD_CAT_INFO                              KT_CAP_INFO  /* "Info" */
#define KT_CMD_CAT_STORE                             "Settings & storage"
#define KT_CMD_CAT_ALLWIN                            "All KiTTY++ windows"
#define KT_CMD_CAT_DIAG                              "Behaviour & diagnostics"
#define KT_CMD_HELP_SIZE                             "toggle the [cols x rows] title suffix"
#define KT_CMD_HELP_WINTITLE                         "toggle the status information in the title bar"
#define KT_CMD_HELP_TITLE                            "Window-Title of this window only, not saved. Without text: back to the saved Window-Title."
#define KT_CMD_HELP_TRANSPARENCY                     "toggle window transparency"
#define KT_CMD_HELP_BACKGROUNDIMAGE                  "toggle the background image feature"
#define KT_CMD_HELP_HYPERLINK                        "toggle clickable URLs"
#define KT_CMD_HELP_WINROLL                          "toggle title-bar double-click roll-up"
#define KT_CMD_HELP_REDRAW                           "repaint the window"
#define KT_CMD_HELP_REFRESH                          "refresh the background image"
#define KT_CMD_HELP_INIT                             "show configuration paths"
#define KT_CMD_HELP_SESSION                          "show the session name"
#define KT_CMD_HELP_URLREGEX                         "show the URL detection regex"
#define KT_CMD_HELP_HELP                             "show this list"
#define KT_CMD_HELP_SAVE                             "save the live settings to this window's saved session"
#define KT_CMD_HELP_SAVENEW                          "save as a NEW session and switch this window to it"
#define KT_CMD_HELP_SAVEKTX                          "export the settings to a .ktx connection file"
#define KT_CMD_HELP_SAVEMODE                         "cycle the save mode (registry / file / dir)"
#define KT_CMD_HELP_SAVEREG                          "export the KiTTY++ registry to kitty.sav"
#define KT_CMD_HELP_LOADREG                          "import the KiTTY++ registry from kitty.sav"
#define KT_CMD_HELP_DELREG                           "DELETE the whole KiTTY++ registry"
#define KT_CMD_HELP_SAVESESSIONS                     "export the saved sessions to kitty.ses"
#define KT_CMD_HELP_COPYTOPUTTY                      "copy the sessions to stock PuTTY (replaces its sessions)"
#define KT_CMD_HELP_SWITCHCRYPT                      "(removed) encrypted config files are no longer written"
#define KT_CMD_HELP_DELFOLDER                        "delete a session folder"
#define KT_CMD_HELP_LOADINITSCRIPT                   "(re)load the init script"
#define KT_CMD_HELP_COMMAND                          "run a command or send text in ALL windows"
#define KT_CMD_HELP_SIZEALL                          "resize all windows to this window's size"
#define KT_CMD_HELP_SHORTCUTS                        "reload the [Shortcuts] key bindings"
#define KT_CMD_HELP_NOSHORTCUTS                      "disable the keyboard-shortcut layer"
#define KT_CMD_HELP_NOMOUSESHORTCUTS                 "disable the mouse-shortcut layer"
#define KT_CMD_HELP_BCDELAY                          "between-character send delay"
#define KT_CMD_HELP_PRINTCHARSIZE                    "printing font size"
#define KT_CMD_HELP_PRINTMAXLINE                     "printing lines per page"
#define KT_CMD_HELP_PRINTMAXCHAR                     "printing characters per line"
#define KT_CMD_HELP_ZMODEM                           "toggle the ZModem file-transfer feature"
#define KT_CMD_HELP_FILEASSOC                        "register the session file extension (%s) to open in KiTTY++"
#define KT_CMD_HELP_INITLAUNCHER                     "rebuild the menu of the running launchers"
#define KT_CMD_HELP_DEBUG                            "toggle debug mode"
#define KT_CMD_HELP_PASSWD                           "show + copy the session password (debug mode only)"
#define KT_CMD_HELP_SCREENSHOT                       "save a screenshot of the terminal (Pictures\\KiTTY++)"

/* The command box's result line (kitty_commands.c, kitty_inputbox.c): what
 * the last command did. Full sentences; a file always with its full path. */
#define KT_CMD_RES_DONE                              "Done: %s"
#define KT_CMD_RES_NOT_A_COMMAND                     "Not a command: sent to the host as text"
#define KT_CMD_RES_ON                                "on"
#define KT_CMD_RES_OFF                               "off"
#define KT_CMD_RES_TOGGLE                            "%s: %s"
#define KT_CMD_RES_SIZE                              "The size in the title"
#define KT_CMD_RES_WINTITLE                          "Status information in the title bar"
#define KT_CMD_RES_TRANSPARENCY                      "Transparency"
#define KT_CMD_RES_TRANSPARENCY_NO                   "Transparency is switched off for this session or in kitty.ini"
#define KT_CMD_RES_BACKGROUND                        "The background image"
#define KT_CMD_RES_HYPERLINK                         "Links"
#define KT_CMD_RES_WINROLL                           "Roll-up by double-click on the title bar"
#define KT_CMD_RES_ZMODEM                            "ZModem"
#define KT_CMD_RES_DEBUG                             "Debug mode"
#define KT_CMD_RES_TITLE                             "Title set"
#define KT_CMD_RES_TITLE_RESET                       "Title reset to the saved Window-Title."
#define KT_CMD_RES_REDRAW                            "The window was drawn again"
#define KT_CMD_RES_SHORTCUTS                         "The keyboard shortcuts were read again"
#define KT_CMD_RES_NOSHORTCUTS                       "Keyboard shortcuts: off"
#define KT_CMD_RES_NOMOUSESHORTCUTS                  "Mouse shortcuts: off"
#define KT_CMD_RES_BCDELAY                           "Delay between characters: %d ms"
#define KT_CMD_RES_NUMBER                            "%s: %d"
#define KT_CMD_RES_SHOT_SAVED                        "Saved: %s"
#define KT_CMD_RES_SHOT_FAILED                       "Not saved: %s (%s)"
#define KT_CMD_RES_SHOT_NO_DIR                       "Not saved: the folder %s could not be made"
#define KT_CMD_RES_SHOT_NO_PICTURES                  "Not saved: there is no Pictures folder"
#define KT_CMD_RES_SHOT_NO_PICTURE                   "the picture could not be taken"
#define KT_CMD_RES_SAVED                             "Saved: %s"
#define KT_CMD_RES_NOT_SAVED                         "Not saved: %s"
#define KT_CMD_RES_SESSION_SAVED                     "Saved to session %s"
#define KT_CMD_RES_SAVE_NO_SESSION                   "This window has no saved session: use /savenew <name>"
#define KT_CMD_RES_LOADED                            "Loaded: %s"
#define KT_CMD_RES_NOT_LOADED                        "Not loaded: %s"
#define KT_CMD_RES_CANCELLED                         "Cancelled: nothing was saved"
#define KT_CMD_RES_LAUNCHER_REFRESH                  "Launcher menu refresh sent to the running launchers"
#define KT_CMD_RES_DELREG_FOLDER                     "Not deleted: the store in use is a folder store (savemode=dir). /delreg deletes a registry store only."
#define KT_CMD_RES_NOTHING_DELETED                   "Nothing deleted"
#define KT_CMD_RES_DELETED                           "Deleted: HKCU\\%s"
#define KT_CMD_RES_NOT_DELETED                       "Not deleted: HKCU\\%s: %s"
#define KT_CMD_RES_COPIED_TO_PUTTY                   "Copied to PuTTY: %lu session(s) and the host keys (HKCU\\Software\\SimonTatham\\PuTTY)"
#define KT_CMD_RES_NOT_COPIED_TO_PUTTY               "Not copied: %s - PuTTY's own sessions are as they were"
#define KT_CMD_RES_HOSTKEYS_NOT_COPIED               "Copied to PuTTY: %lu session(s), but NOT the host keys: %s"
#define KT_EXPORT_NOT_SAVED_FMT                      "Not saved: %s\n\n%s"
#define KT_CMD_RES_NO_SESSIONS                       "Nothing saved: there are no saved sessions (HKCU\\%s)"
#define KT_CMD_RES_LOADREG_FOLDER                    "Not loaded: the store in use is a folder store (savemode=dir). /loadreg loads into a registry store only."
#define KT_CMD_RES_NOTHING_TO_LOAD                   "Nothing loaded: no backup in %s"
#define KT_CMD_RES_BACKUP_OFF                        "No backup written: backups are switched off (savbackupcount=0 in kitty.ini)"
#define KT_CMD_RES_BACKUP_OFF_DIR                    "No backup written: backups are switched off (portablebackupcount=0 in kitty.ini)"
#define KT_CMD_RES_BACKUP_NONE                       "No backup written: this copy runs without kitty.ini, so it has no backup file"

/* kitty_launcher.c: tray tip, balloons, notices, About, the Startup-folder shortcut */
#define KT_LAUNCHER_UPDATE_BALLOON                   "KiTTY++ %s is available%s.\nClick here to install it."
#define KT_LAUNCHER_TIP                              "KiTTY++ Launcher"
#define KT_LAUNCHER_TIP_UPDATE                       "KiTTY++ Launcher - update %s%s available"
#define KT_LAUNCHER_TIP_PORTABLE                     "KiTTY++ Launcher\r\n(portable)"
#define KT_LAUNCHER_TIP_RESTRICTED                   "\r\n(RESTRICTED)"
#define KT_LAUNCHER_TIP_WORKPLACE                    "\r\nWorkplace proxy: %.100s%s%s"
#define KT_LAUNCHER_TIP_SWITCHES_OFF                 "\r\nSwitches off in "
#define KT_LAUNCHER_HOTKEY_DUP                       "%s%s: \"%s\" has it, \"%s\" does not."
#define KT_LAUNCHER_HOTKEY_HELD                      "%s%s (\"%s\"): held by another application."
#define KT_LAUNCHER_HOTKEY_OVERFLOW                  "%s%d more session hotkey%s beyond the %d-slot limit."
#define KT_LAUNCHER_HOTKEY_GLOBAL_DUP                "%s%s: the launcher global hotkey has it, \"%s\" does not."
#define KT_LAUNCHER_HOTKEY_GLOBAL_HELD               "%s%s (launcher global hotkey): held by another application."
/* the combination is held by another running launcher (alreadyRunCheck off) */
#define KT_LAUNCHER_HOTKEY_HELD_LAUNCHER             "%s%s (\"%s\"): held by the running KiTTY++ launcher."
#define KT_LAUNCHER_HOTKEY_GLOBAL_HELD_LAUNCHER      "%s%s (launcher global hotkey): held by the running KiTTY++ launcher."
/* /loadreg: an old encrypted .sav, read from a live session (after "Not loaded: <file>: ") */
#define KT_MAIN_SAV_ENCRYPTED_LIVE                   "old encrypted backup: no password prompt in a running session"
#define KT_LAUNCHER_WP_ON_LEFT                       "Every connection now uses the proxy \"%.200s\" instead of each " \
        "session's own. Switches off in %s, or when this launcher stops."
#define KT_LAUNCHER_WP_ON                            "Every connection now uses the proxy \"%.200s\" instead of each " \
        "session's own. It stays on until you switch it off or this " \
        "launcher stops."
#define KT_LAUNCHER_WP_TIMEOUT                       "The time you set for workplace proxy mode has run out, so it is off. " \
        "New connections use each session's own proxy settings again. Click " \
        "here to switch it on again with \"%.200s\"."
#define KT_LAUNCHER_WP_OFF                           "Workplace proxy mode is off. New connections use each session's own " \
        "proxy settings again; connections already open keep the proxy they " \
        "connected through."
/* About box: BUILD_VERSION / KITTY_TEST_BUILD_LABEL are pasted in between these where they are used */
#define KT_LAUNCHER_ABOUT_PREFIX                     "KiTTY++ Launcher "
#define KT_LAUNCHER_ABOUT_TESTBUILD                  "TEST BUILD: "
#define KT_LAUNCHER_ABOUT_BODY                       "\r\nQuick-launch for your saved KiTTY++ sessions, from the system tray.\r\n" \
        "Part of the KiTTY++ suite.\r\n\r\n" \
        "\xc2\xa9 " SHORT_COPYRIGHT_DETAILS "\r\n" \
        "Based on KiTTY by Cyril Dupont and PuTTY by Simon Tatham."
#define KT_LAUNCHER_STARTUP_ON_FAILED_FMT            "The launcher could not be set to start at login: %s.\n\n" \
        "Nothing was changed."
#define KT_LAUNCHER_STARTUP_OFF_FAILED_FMT           "The launcher's start at login could not be removed: %s.\n\n" \
        "It probably still starts at login."
#define KT_LAUNCHER_STARTUP_ALLUSERS                 "This KiTTY++ already starts at login for all users " \
        "(an all-users Startup shortcut, usually placed by " \
        "the installer). To stop it, disable it in Settings " \
        "> Apps > Startup (that leaves the shortcut in place " \
        "but prevents it running); deleting the shortcut " \
        "itself needs administrator access to the all-users " \
        "Startup folder."
#define KT_LAUNCHER_STARTUP_OTHER_KITTY              "A \"KiTTY++ Launcher\" (or older \"KiTTY Launcher\") startup shortcut for a different " \
        "KiTTY++ already exists in your Startup folder, so none " \
        "was added.\n\nDelete it from your Startup folder " \
        "(open shell:startup) first if you want THIS KiTTY++ to " \
        "start at login - disabling it in Settings does not " \
        "remove the file, and its name would still clash."

/* kitty_workplace.c */
#define KT_WORKPLACE_INACTIVE_TEXT                   "It ended when the launcher holding it stopped. " \
        "Connections use each session's own proxy settings."

/* kitty_winutil.c, kitty_win.c, kitty_dlgbox.c: printing, the terminal notices, the title-placeholder list, the confirm box */
#define KT_WIN_PRINT_OK                              "Print successful"
#define KT_WIN_PRINT_ERR1                            "ERROR Type 1"
#define KT_WIN_PRINT_ERR2                            "ERROR Type 2."
#define KT_WIN_OK                                    "OK"
#define KT_WIN_FATAL_ERROR                           "Fatal Error"
#define KT_WIN_AUTOPW_WARN                           "You are setting a KiTTY++ auto-login password.\r\n\r\n" \
        "SECURITY: this password is saved in your session settings in a " \
        "REVERSIBLY-ENCRYPTED form. Anyone with access to this machine or to " \
        "your saved configuration can recover the plain-text password.\r\n\r\n" \
        "SSH public-key authentication is significantly more secure and is the " \
        "recommended way to log in automatically. Use a stored password only for " \
        "legacy hosts (such as network devices) that genuinely cannot accept key " \
        "authentication.\r\n\r\n" \
        "Store this auto-login password?"
#define KT_WIN_SESSION_NOTE_FRAME                    "\x1b[1;36m-------------------- KiTTY++ session note " \
        "--------------------\x1b[0m\r\n%s\r\n" \
        "\x1b[1;36m---------------------------------------------" \
        "-----------------\x1b[0m\r\n"
/* A saved session opened while other files decode to its name: the Event Log
 * line (one per other file) and the terminal's NOTE line (kitty_win.c). The
 * second %s of the NOTE is "the file X stands" or "the files X, Y stand". */
#define KT_WIN_SESSION_TWIN_LOG                      "Session \"%s\": opened from %s; %s stands for the same name and is not used"
#define KT_WIN_SESSION_TWIN_LINE                     "\r\n\x1b[1;33mNOTE:\x1b[0m session \"%s\" was opened from %s; " \
        "%s for the same name. Rename one of them in the session list.\r\n"
#define KT_WIN_SESSION_TWIN_ONE                      "the file %s stands"
#define KT_WIN_SESSION_TWIN_MANY                     "the files %s stand"
#define KT_WIN_MISSING_FEATURES_LINE                 "\r\n\x1b[1;33mNOTE:\x1b[0m this version of Windows cannot do: " \
        "%s. Everything else works as usual. Switched off by Application > " \
        "Security > \"Report missing Windows features in terminal\" or " \
        "warnmissingfeatures=no in kitty.ini.\r\n"
/* An SSH server refused COLORTERM or TERM_PROGRAM that KiTTY++ added
 * (ssh/mainchan.c, kitty/kitty_termenv.h): the Event Log line for each one,
 * and the terminal line - once per host, ever. */
#define KT_TERMENV_REFUSED_DEFAULT_LOG               "Server refused to set environment variable %s - " \
        "its sshd_config needs \"AcceptEnv %s\""
/* the once-per-host NOTE, built from the refused defaults only
 * (kitty_termenv_refused_default_note): HEAD, the variables, MID, the
 * variables again, TAIL */
#define KT_TERMENV_REFUSED_DEFAULT_HEAD              "\r\n\x1b[1;33mNOTE:\x1b[0m this server drops "
#define KT_TERMENV_REFUSED_DEFAULT_MID               "; add \"AcceptEnv "
#define KT_TERMENV_REFUSED_DEFAULT_TAIL              "\" to its sshd_config and reload sshd.\r\n"
#define KT_TERMENV_REFUSED_DEFAULT_TAIL_COLOUR       "\" to its sshd_config and reload sshd for true colour.\r\n"
/* The session's own variables (Connection > Login > Environment) that the
 * server refused: the Event Log line for each one, and on EVERY connection
 * one terminal line listing them all, in the order sent - "the server refused
 * LANG, EDITOR; its sshd_config needs "AcceptEnv LANG EDITOR"." The line is
 * put together by kitty_termenv_refused_own_note from the three parts. */
#define KT_TERMENV_REFUSED_OWN_LOG                   "Server refused to set environment variable %s - " \
        "its sshd_config needs \"AcceptEnv %s\""
#define KT_TERMENV_REFUSED_OWN_HEAD                  "\r\n\x1b[1;33mNOTE:\x1b[0m the server refused "
/* The same head without colour sequences, for klink / kscp / ksftp, which
 * colour the tag through the console instead (kitty_termenv_console.c). */
#define KT_TERMENV_REFUSED_OWN_HEAD_PLAIN            "\r\nNOTE: the server refused "
#define KT_TERMENV_NOTE_TAG                          "NOTE:"
#define KT_TERMENV_REFUSED_OWN_MID                   "; its sshd_config needs \"AcceptEnv "
#define KT_TERMENV_REFUSED_OWN_TAIL                  "\".\r\n"
#define KT_WIN_AGENT_UNVERIFIED                      "This KiTTY++ terminal window checked which program answers its " \
        "SSH agent requests. It is an unverified " \
        "program:\n\n%s\n\nThat program sees every key this session " \
        "uses and can sign with them. That is expected if you chose to run " \
        "stock Pageant, the Windows OpenSSH agent or another agent - " \
        "click this notice to trust that program (Application > Security " \
        "> Trusted Agents). Application > Security turns the warning " \
        "off. If you did not choose that agent, find out what that " \
        "program is before trusting this session."
/* the agent check could not inspect the program (kitty_agentcheck.c);
 * %s = KT_AGENT_PROCESS_ERROR_FMT */
#define KT_WIN_AGENT_UNINSPECTED                     "This KiTTY++ terminal window could not check which program " \
        "answers its SSH agent requests (%s). That program sees every key " \
        "this session uses and can sign with them. Click this notice to " \
        "open Application > Security > Trusted Agents. Application > " \
        "Security turns the warning off. If you did not " \
        "choose another agent, find out which program serves the agent " \
        "before trusting this session."
#define KT_AGENT_PROCESS_ERROR_FMT                   "process %lu, Windows error %lu"
/* the Terminal Window's Event Log: the path or KT_AGENT_PROCESS_ERROR_FMT,
 * then pipe or window */
#define KT_WIN_AGENT_LOG_UNVERIFIED                  "SSH agent not verified: %s (%s)"
#define KT_WIN_AGENT_LOG_UNINSPECTED                 "SSH agent could not be checked: %s (%s)"
#define KT_WIN_AGENT_LOG_TRUSTED                     "SSH agent trusted by the administrator's list: %s (%s)"
#define KT_AGENT_OVER_PIPE                           "over the pipe"
#define KT_AGENT_OVER_WINDOW                         "over the Pageant window"
#define KT_AGENT_OVER_PIPE_WINDOWOWNER               "over the pipe, judged by the Pageant window's owner"
/* klink/kscp/ksftp on standard error: program name, then the path or
 * KT_AGENT_PROCESS_ERROR_FMT */
#define KT_CON_AGENT_UNVERIFIED_FMT                  "%s: the SSH agent is not verified: %s. It sees every key of " \
        "this connection and can sign with them (the setting verifyagent=no " \
        "turns this warning off).\n"
#define KT_CON_AGENT_UNINSPECTED_FMT                 "%s: the SSH agent could not be checked (%s). It sees every key " \
        "of this connection and can sign with them (the setting verifyagent=no " \
        "turns this warning off).\n"
/* agent-client.c agent_pipe_open: no instance of the agent's pipe came free
 * within agentpipewait seconds, the request failed. The Terminal Window's
 * Event Log (a notable line, kitty_evclass.c) and klink/kscp/ksftp on
 * standard error with the program name first */
#define KT_WIN_AGENT_PIPE_BUSY_FMT                   "SSH agent pipe busy: no answer within %u s"
#define KT_CON_AGENT_PIPE_BUSY_FMT                   "%s: SSH agent pipe busy: no answer within %u s\n"
/* [KiTTY] agentwmcopydata=no and a "Pageant" window without a pipe */
#define KT_WIN_AGENT_WM_OFF                          "Agent: a \"Pageant\" window exists, but window messages are off (Application > Security)"
#define KT_CON_AGENT_WM_OFF_FMT                      "%s: Agent: a \"Pageant\" window exists, but window messages are off (Application > Security)\n"
#define KT_WIN_TITLEVAR_H                            "Hostname (the configured host if none is known yet)"
#define KT_WIN_TITLEVAR_S                            "Saved session name"
#define KT_WIN_TITLEVAR_U                            "Username configured for the session"
#define KT_WIN_TITLEVAR_P                            "Port number"
#define KT_WIN_TITLEVAR_PROTO                        "Protocol name, e.g. SSH"
#define KT_WIN_TITLEVAR_F                            "Folder the saved session lives in"
#define KT_WIN_TITLEVAR_L                            "Local forwarded ports (blank if none)"
#define KT_WIN_TITLEVAR_D                            "Dynamic/SOCKS forwarded ports (blank if none)"

/* The update flow (kitty_updater.c, kitty_launcher.c) */
#define KT_UPD_BETA_SUFFIX                           " (beta)"
#define KT_UPD_BETA_WORD                             " beta"
#define KT_UPD_BETA_MARK                             "  (BETA)"
#define KT_UPD_TERM_NOTICE                           "\r\n[KiTTY++] An update is available: %s (you have %s)%s.\r\n" \
        "          System menu \xe2\x86\x92 Check for updates to install it.\r\n\r\n"
#define KT_UPD_TMP_FAILED                            "Could not create a temporary installer path; aborting the update."
#define KT_UPD_DOWNLOAD_FAILED                       "Download failed. Opening the download page instead."
#define KT_UPD_SECURE_FAILED                         "Could not secure the downloaded installer; aborting the update."
#define KT_UPD_SIG_REJECTED                          "The downloaded installer FAILED signature verification " \
        "and was NOT run; it has been deleted.\n\nPlease install KiTTY++ only " \
        "from the official release page."
#define KT_UPD_INSTALLER_FAILED                      "Could not start the verified installer. The downloaded file has been deleted."
#define KT_UPD_AVAILABLE_HEAD                        "An update is available.\r\n\r\nInstalled: %s\r\nLatest:    %s%s\r\n\r\n%s"
#define KT_UPD_AVAILABLE_MSI_TAIL                    "KiTTY++ will close and reconnect during the upgrade; the installer's " \
        "signature is verified before it runs."
#define KT_UPD_PORTABLE_OPEN_PAGE                    "Portable copy - auto-install is disabled. Open the download page?"
#define KT_UPD_NO_ASSET_OPEN_PAGE                    "The matching installer wasn't found. Open the download page?"
#define KT_UPD_STABLE_TAKING_BETA                    "You are on a STABLE release and the newest build is a BETA (less tested). "
#define KT_UPD_UP_TO_DATE_TITLE                      "KiTTY++ - up to date (%s%s is the latest)"
#define KT_UPD_UP_TO_DATE                            "You are running the latest version.\r\n\r\nInstalled: %s\r\nLatest:    %s"

/* kitty_bridge.c: the About version line, session export / import, the moved master password */
#define KT_BRIDGE_ABOUT_VERSION_TEST                 "KiTTY++ - %s\r\nTEST BUILD: %s"
#define KT_BRIDGE_ABOUT_VERSION                      "KiTTY++ - %s"
#define KT_BRIDGE_EXPORT_PW_SHORT                    "Please enter an export password of at least " \
        "5 characters.\n\n" \
        "If you do not want a password, choose \"Protect for this " \
        "PC only\" instead - those files can then only be imported " \
        "with this Windows account on this PC."
#define KT_BRIDGE_EXPORT_FOLDER_USED                 "This folder already contains exported session files.\n\n" \
        "Export into an empty or new folder so old and new sessions " \
        "are not mixed (use the \"New Folder\" button in the picker).\n\n" \
        "Export here anyway?"
#define KT_BRIDGE_EXPORTED                           "Exported %d session%s (%d failed) to:\n%s\n\n%s"
#define KT_BRIDGE_EXPORTED_DPAPI                     "These sessions can only be imported with THIS Windows " \
        "account on THIS PC."
#define KT_BRIDGE_EXPORTED_PW                        "This password is required to import these sessions - on ANY " \
        "PC, including this one. It is not your master password, and " \
        "nothing here was changed."
#define KT_BRIDGE_MPW_MOVED                          "This portable KiTTY++ kept its master password in the Windows " \
        "registry of this PC. It has now been moved into a Security folder " \
        "next to your sessions, so this copy works the same way on any PC.\r\n" \
        "\r\n" \
        "If you use other portable copies of KiTTY++ that share this master " \
        "password, copy this Security folder into each of them as well - " \
        "without it they cannot open their saved passwords on another PC.\r\n" \
        "\r\n" \
        "If you never knowingly set a master password: earlier versions " \
        "quietly turned the password you typed when exporting sessions into " \
        "one. That is most likely what this is."
#define KT_BRIDGE_IMPORT_PW_PROMPT                   "These sessions are password-protected.\n\nEnter the import " \
        "password - the one that was shown when they were exported. " \
        "It is not your master password."
#define KT_BRIDGE_IMPORT_PW_WRONG                    "That password did not open these files.%s"
#define KT_BRIDGE_IMPORT_PW_LAST                     " This is the last try."
#define KT_BRIDGE_IMPORT_PW_TWO                      " Two tries left."
#define KT_BRIDGE_IMPORT_PW_FAILED                   "That password does not open these sessions, so nothing was " \
        "imported.\n\n" \
        "The import password is the one that was shown when the files were " \
        "exported - not your master password."
#define KT_BRIDGE_IMPORT_DPAPI_FOREIGN               "These sessions were exported with \"this PC only\" " \
        "protection, and this is not the Windows account or the PC " \
        "they were exported from, so their saved passwords cannot be " \
        "read.\n\n" \
        "Nothing was imported. Export them again with a password to " \
        "move them to another PC."
#define KT_BRIDGE_IMPORT_COLLIDE                     "Some sessions or proxy definitions in this folder already exist " \
        "here (%d in total).\n\n" \
        "Yes  -  overwrite all matching sessions and proxies\n" \
        "No  -  import only new sessions and proxies\n" \
        "Cancel  -  do nothing"
#define KT_BRIDGE_IMPORTED_COUNTS                    "Imported %d session%s and %d prox%s"
#define KT_BRIDGE_IMPORTED_KEPT                      ", %d kept (already existed)"
#define KT_BRIDGE_IMPORTED_FAILED                    ", %d failed"
#define KT_BRIDGE_IMPORTED_FROM                      "%s from:\n%s\n\n" \
        "Saved passwords were re-protected for this storage backend " \
        "(registry: Windows DPAPI; portable files: master password)."
#define KT_BRIDGE_IMPORT_HOTKEY_SHARED               "After this import, some sessions share a launcher " \
        "hotkey:\n\n%s\n\nA hotkey works for only one session; " \
        "the launcher gives it to the first one it finds. Edit " \
        "the others to resolve this."
#define KT_BRIDGE_IMPORT_HOTKEY_LIMIT                "%s%d sessions now have a hotkey enabled, but the " \
        "launcher registers at most %d - the rest stay " \
        "inactive."

/* kitty_registry.c: -sshhandler / -fileassoc reports (console or box) and the System leaf */
#define KT_REG_CLI_CONFIRM_PROMPT                    "\r\nWrite these registry entries? [y/N] "   /* 38 bytes: the WriteFile length beside it */
#define KT_REG_PORTABLE_QUESTION                     "This is a portable KiTTY++. Registering %s writes to this " \
        "machine's registry, pointing at:\r\n\r\n    %s\r\n\r\n" \
        "Those entries stay behind when this copy is removed, and then " \
        "point at nothing."
#define KT_REG_NOTHING_REGISTERED                    "Nothing was registered."
#define KT_REG_ELEVATION_FAILED_FMT                  "This is the machine-wide installation of KiTTY++, so this belongs " \
        "to the whole machine - and the administrator copy could not be started: %s\r\n" \
        "Re-run from an administrator prompt, or add -user to register " \
        "for your account only."
#define KT_REG_ELEVATION_REFUSED                     "This is the machine-wide installation of KiTTY++, so this belongs " \
        "to the whole machine - and the administrator prompt was cancelled.\r\n" \
        "Re-run from an administrator prompt, or add -user to register " \
        "for your account only."
#define KT_REG_URL_WHAT                              "the telnet://, ssh:// and kitty:// handlers"
#define KT_REG_ASSOC_WHAT                            "the %s file association"
/* a policy key's readonly=yes: nothing registered */
#define KT_REG_ASSOC_POLICY_RO                       "Not registered: the settings store is read-only " \
        "(set by your administrator)."
#define KT_REG_FOR_ALL_USERS                         "For all users of this machine (HKEY_LOCAL_MACHINE)."
#define KT_REG_FOR_YOUR_ACCOUNT                      "For your account only (HKEY_CURRENT_USER)."
#define KT_REG_YOUR_ACCOUNT                          "your account"
#define KT_REG_ALL_USERS                             "all users"
#define KT_REG_ANOTHER_PROGRAM                       "another program"
#define KT_REG_PREVIOUS_PROGRAM                      "the previous program"
#define KT_REG_NEEDS_ADMIN                           " - needs administrator rights"
#define KT_REG_URL_REPORT_HEAD                       "%s\r\nRegistering: %s\r\n\r\n"
#define KT_REG_URL_ALREADY                           "%s://  already registered for this KiTTY++\r\n"
#define KT_REG_URL_LEFT_ALONE                        "%s://  LEFT ALONE, currently opened by %s\r\n" \
        "           %s\r\n"
#define KT_REG_URL_NOT_WRITTEN                       "%s://  COULD NOT BE WRITTEN\r\n"
#define KT_REG_URL_TAKEN_OVER                        "%s://  taken over from %s\r\n           %s\r\n"
#define KT_REG_URL_UNDO_IMPORT                       "           to undo:  reg import \"%s\"\r\n"
#define KT_REG_URL_NO_BACKUP                         "           (the old setting could NOT be backed up)\r\n"
#define KT_REG_URL_UNDO_DELETE                       "           to undo:  reg delete \"%s\\%s%s\" /f\r\n" \
        "           (%s was not changed - deleting the entry above " \
        "lets %s open %s:// links again)\r\n"
#define KT_REG_URL_REG_YOUR_ACCOUNT                  "the registration for your account"
#define KT_REG_URL_REG_ALL_USERS                     "the registration for all users of this machine"
#define KT_REG_URL_REGISTERED                        "%s://  registered\r\n"
#define KT_REG_URL_KEPT_NOTE                         "\r\n%d left untouched because %s already opened by another " \
        "program. Add -force to take %s over as well; the setting " \
        "replaced is exported to a .reg file first, and the report then " \
        "names the command that puts it back."
#define KT_REG_URL_REMOVING                          "Removing the KiTTY and KiTTY++ telnet://, ssh://, kitty:// and putty:// " \
        "handlers.\r\n\r\n"
#define KT_REG_URL_RM_LEFT_ALONE                     "%s:// (%s)  LEFT ALONE, opened by %s\r\n"
#define KT_REG_URL_REMOVED                           "%s:// (%s)  removed\r\n"
#define KT_REG_URL_NOT_REMOVED                       "%s:// (%s)  could not be removed%s\r\n"
#define KT_REG_URL_NOTHING_REGISTERED                "Nothing of KiTTY's or KiTTY++'s was registered%s."
#define KT_REG_URL_OTHERS                            " (the handlers above belong to other programs)"
/* Windows' Default apps (RegisteredApplications + Capabilities) */
#define KT_REG_DEFAPPS_DESCRIPTION                   "SSH and Telnet terminal"
#define KT_REG_DEFAPPS_OFFERED                       "Default apps:  KiTTY++ is offered for %s\r\n"
#define KT_REG_DEFAPPS_CLAIMED                       "%s://  claimed by %s in Default apps - choose KiTTY++ there, or %s keeps opening these links\r\n"
#define KT_REG_DEFAPPS_OPEN_SETTINGS                 "\r\nSettings > Default apps opens now: Windows lets only you make that choice.\r\n"
#define KT_REG_DEFAPPS_REMOVED                       "Default apps:  KiTTY++ removed\r\n"
#define KT_REG_ASSOC_REPORT_HEAD                     "%s\r\nAssociating %s with: %s\r\n\r\n"
#define KT_REG_ASSOC_LEFT_ALONE                      "%s  LEFT ALONE, currently opened by \"%s\"\r\n\r\n" \
        "Add -force to take it over; the current setting is exported to " \
        "a .reg file first and this report then names the command that " \
        "restores it."
#define KT_REG_ASSOC_NOT_WRITTEN                     "The registration could NOT be written."
#define KT_REG_ASSOC_TAKEN_OVER                      "%s  taken over from \"%s\"\r\n"
#define KT_REG_ASSOC_UNDO_IMPORT                     "     to undo:  reg import \"%s\"\r\n"
#define KT_REG_ASSOC_NO_BACKUP                       "     (the old setting could NOT be backed up)\r\n"
#define KT_REG_ASSOC_UNDO_DELETE                     "     to undo:  reg delete \"%s\\Software\\Classes\\%s\" /f\r\n" \
        "     (%s was not changed - deleting the entry above lets " \
        "\"%s\" open %s files again)\r\n"
#define KT_REG_ASSOC_YOUR_ACCOUNT                    "the association for your account"
#define KT_REG_ASSOC_ALL_USERS                       "the association for all users of this machine"
#define KT_REG_ASSOC_DONE                            "%s  associated\r\n"
#define KT_REG_ASSOC_REMOVING                        "Removing the KiTTY or KiTTY++ %s file association.\r\n\r\n"
#define KT_REG_ASSOC_RM_LEFT_ALONE                   "%s (%s)  LEFT ALONE, opened by \"%s\"\r\n"
#define KT_REG_ASSOC_REMOVED                         "%s (%s)  removed\r\n"
#define KT_REG_ASSOC_NOT_REMOVED                     "%s (%s)  could not be removed%s\r\n"
#define KT_REG_PROGID_REMOVED                        "kitty.connect.1 (%s)  removed\r\n"
#define KT_REG_ASSOC_NOTHING                         "Nothing of KiTTY's or KiTTY++'s was associated."
#define KT_REG_STATE_NOT_REGISTERED                  "%s  not registered"
#define KT_REG_STATE_OTHER_KITTY                     "%s  another KiTTY or KiTTY++: %s"

/* kitty_xfer.c: the kscp transfer window, the clipboard command, WinSCP */
#define KT_XFER_HELLO_NOTE                           "This session's key is protected by Windows Hello, and the agent " \
        "does not hold it.\r\n" \
        "A transfer client cannot open a protected key file itself. Load " \
        "the key in kageant (one Hello) and start the transfer again.\r\n" \
        "Key: %s\r\n\r\n"
/* How the password reached the helper, stated once at the top of the transfer
 * window before the transfer starts. Nothing is printed when the login uses a
 * key or the agent: there is no password to hand over then. */
#define KT_XFER_PW_HANDLE                            "Password handover: encrypted, in memory handed to this helper alone"
/* a helper that cannot take the password in memory gets none (PuTTY's pscp,
 * an older kscp): keys and the agent still work */
#define KT_XFER_PW_NOT_HANDED                        "Password not handed over: this helper cannot take it in memory. A current kscp, ksftp or klink of KiTTY++ is needed for that."
#define KT_XFER_PXPW_NOT_HANDED                      "Proxy password not handed over: this helper cannot take it in memory. A current kscp, ksftp or klink of KiTTY++ is needed for that."
#define KT_XFER_TRANSFER                             "Transfer"
#define KT_XFER_FILE                                 "file"
#define KT_XFER_BTN_CANCEL                           "&Cancel"
/* The files-already-exist box: its Cancel carries no accelerator, as approved. */
#define KT_XFER_BTN_CANCEL_PLAIN                     "Cancel"
#define KT_XFER_BTN_CLOSE                            "&Close"
#define KT_XFER_BTN_STOPPING                         "Stopping..."
#define KT_XFER_COMPLETE                             "%s complete."
/* The balloon's second line for files ARRIVING: where they landed (a click
 * on the balloon opens it). */
#define KT_XFER_SAVED_ONE                            "1 file saved to %s"
#define KT_XFER_SAVED_MANY                           "%d files saved to %s"
#define KT_XFER_SAVED_TO                             "Files saved to %s"
/* The "%s" of KT_XFER_COMPLETE for the transfers that have no window of
 * their own (the transfernotification balloon). */
#define KT_XFER_WHAT_ZMODEM_RECV                     "ZModem download"
#define KT_XFER_WHAT_ZMODEM_SEND                     "ZModem upload"
#define KT_XFER_WHAT_KITTEN_RECV                     "File download (kitten transfer)"
#define KT_XFER_WHAT_KITTEN_SEND                     "File upload (kitten transfer)"
#define KT_XFER_COMPLETE_LINE                        "\r\n==== %s complete ====\r\n"
#define KT_XFER_CANCELLED_LINE                       "\r\n==== %s cancelled ====\r\n"
#define KT_XFER_HINT_127                             "\r\n\r\nExit 127 = the server could not start the SCP/SFTP " \
        "subsystem (command not found). Try switching the transfer " \
        "protocol (Connection -> SSH -> WinSCP) between SCP " \
        "and SFTP, or check the server's sftp-server/scp."
/* kitty_xfer.c: kscp -batch met a prompt it may not show (KX_BATCH_PROMPT) */
#define KT_XFER_HINT_PROMPT                          "\r\n\r\nThe login needs an answer kscp cannot give here, such " \
        "as a one-time code for a second login step. A session that shares " \
        "its connection does not log in again: Connection > SSH > \"Share SSH " \
        "connections if possible\"."
/* kitty_xfer.c: the first line of a transfer started again without -share */
#define KT_XFER_SHARE_REFUSED                        "The server refused another channel on the shared connection, " \
        "so this transfer logs in on its own."
#define KT_XFER_FAILED_LINE                          "\r\n==== %s FAILED  (kscp exit code %lu) ====%s\r\n"
#define KT_XFER_FAILED_TITLE                         "KiTTY++ transfer - FAILED (exit %lu)"
#define KT_XFER_LAUNCH_FAILED                        "Could not launch the transfer client (kscp)."
/* Helper programs (kitty_xfer.c kitty_helper_*): the signature check before
 * kscp/pscp, rz/sz or klink starts. Detail field: the
 * path, then the signature line. */
#define KT_HELPER_CAPTION                            "Helper program"
#define KT_HELPER_CONFIRM_TEXT                           "Run this helper program?"
#define KT_HELPER_CONFIRM_ZMODEM                         "Run this helper program?\n\nThe other side may give up while this box is open: start the transfer again if it does not begin."
#define KT_HELPER_SIGNED_BY                          "Signed by: %s"
#define KT_HELPER_NOT_SIGNED                         "Not signed"
#define KT_HELPER_NOT_CHECKABLE                      "Signature: Windows cannot check it"
#define KT_HELPER_WARN_UNSIGNED_PW                   "The program is not signed. Whoever can replace this file receives the session's password."
#define KT_HELPER_WARN_UNSIGNED                      "The program is not signed. Whoever can replace this file runs code as you."
#define KT_HELPER_WARN_CANNOT                        "Windows cannot check this program's signature."
#define KT_HELPER_REFUSE_SIBLING                     "%s was not started: it is not the KiTTY++ program of this release."
#define KT_HELPER_REFUSE_SIBLING_WARN                "Its signature or version differs from kitty.exe."
#define KT_HELPER_REFUSE_BROKEN                      "%s was not started: its signature is broken."
#define KT_HELPER_REFUSE_BROKEN_WARN                 "The file was changed after it was signed."
/* event 906's reason when the file was refused (kitty_xfer.c kh_log) */
#define KT_HELPER_WHY_SIBLING                        "signature or version differs from kitty.exe"
#define KT_HELPER_WHY_BROKEN                         "broken signature"
#define KT_HELPER_WHY_UNCONFIRMED                    "not confirmed, or changed since it was confirmed"
#define KT_XFER_WINDOW_TITLE                         "KiTTY++ transfer - %s"
#define KT_XFER_UPLOAD_OF                            "Upload of \"%s\""
#define KT_XFER_UPLOADING                            "%sUploading  %s  ->  %s\r\n\r\n"
#define KT_XFER_DOWNLOAD_OF                          "Download of \"%s\""
/* A download from an OSC 8 file:// link: the transfer window stays open
 * with these two buttons (kitty_xfer.c ktx_link_done) */
#define KT_XFER_BTN_OPEN_FILE                        "Open"
#define KT_XFER_BTN_SHOW_FOLDER                      "Open File Location (Folder)"
#define KT_XFER_LINK_NOT_PROGRAM                     "Programs and Scripts do not open directly from a Link."
/* %s = Windows' reason; Open is then not offered */
#define KT_XFER_MOTW_FAILED                          "Mark of the Web not written (Zone.Identifier): %s"
/* %s = the local file, %s = Windows' reason */
#define KT_XFER_OPEN_FAILED                          "Not opened: %s (%s)"
#define KT_XFER_SHOW_FAILED                          "Not shown in its folder: %s (%s)"
/* Windows' Attachment Services on the downloaded file; %s = Windows' reason
 * (Open is then not offered) */
#define KT_XFER_ATT_BLOCKED                          "Blocked by Windows policy: %s"
#define KT_XFER_ATT_FAILED                           "Windows' check of the download failed: %s"
/* %s = the local file */
#define KT_XFER_ATT_GONE                             "The file is gone after Windows' check: %s"
/* transfer window and event log while the check runs, its dots on the line under it */
#define KT_XFER_ATT_CHECKING                         "Windows checks the file for safety (Attachment Services, antivirus). Open is enabled when the check is done."
/* the line under it - the cycling dots - once the check passed */
#define KT_XFER_ATT_DONE                             "done."
/* no answer from the check in time: Open is not offered (yet); %d = seconds */
#define KT_XFER_ATT_TIMEOUT                          "Windows' check of the download gave no answer within %d seconds."
/* event log; %s = the local file */
#define KT_XFER_LOG_ATT_API                          "OSC 8 file link: %s checked by Windows Attachment Services."
#define KT_XFER_LOG_ATT_FALLBACK                     "OSC 8 file link: %s marked by KiTTY++ (Zone.Identifier), no Attachment Services."
#define KT_XFER_LOG_TYPE_API                         "OSC 8 file link: %s judged by AssocIsDangerous."
#define KT_XFER_LOG_TYPE_LIST                        "OSC 8 file link: %s judged by the program list."
/* the transfer window of a folder's listing (kscp -ls); %s = the remote folder */
#define KT_XFER_LISTING_OF                           "Listing of \"%s\""
/* Get File overwrite protection. Single file: the
 * Save-As dialog title (the folder picker KT_XFER_GETFILE_PICK_TITLE stays for
 * several files). Several named files that already exist: the themed 3-button
 * box. Wildcard/folder downloads: a visible staging folder + a held-open lock,
 * a per-file "renamed" line, a completion note, and a cleanup line. */
#define KT_XFER_SAVE_AS_TITLE                        "Save file as..."
#define KT_CAP_XFER_FILES_EXIST                      "KiTTY++ transfer - files already exist"
#define KT_XFER_FILES_EXIST_TEXT                     "These files already exist in %s:\r\n\r\n%s\r\nOverwrite them, or keep both and save the new ones as \"name (1)\"?"
#define KT_XFER_BTN_OVERWRITE                        "&Overwrite"
#define KT_XFER_BTN_KEEPBOTH                         "&Keep both"
#define KT_XFER_RENAMED_LINE                         "\r\n\"%s\" already existed - saved as \"%s\"\r\n"
#define KT_XFER_RENAMED_NOTE                         "%d file(s) saved under a new name because the name was taken."
#define KT_XFER_STAGING_DIR                          "KiTTY++ download in progress"
#define KT_XFER_STAGING_DIR_N                        "KiTTY++ download in progress (%d)"
#define KT_XFER_STAGING_LOCK                         "KiTTY++ download in progress.lock"
#define KT_XFER_STAGING_KEEP_LINE                    "\r\nThe download folder %s could not be removed; it is removed at the next start or the next download into this folder.\r\n"
/* the command itself is in the box's read-only field */
#define KT_XFER_RUN_CLIP_PROMPT                      "Run this command from the clipboard?"
#define KT_XFER_RAN_CLIP                             "Ran clipboard command:\n%s"
#define KT_XFER_START_WINSCP_ANYWAY                  "%sStart WinSCP anyway?"

/* kitty_zmodem.c */
#define KT_ZM_HELPER_LOG                             "ZModem helper: %s"
/* the end of a failed transfer: exit code and the helper's last line */
#define KT_ZM_HELPER_ERROR_LOG                       "ZModem helper error: %s"
#define KT_ZM_UNSET                                  "(unset)"
#define KT_ZM_RZ_NOT_FOUND                           "Unable to find ZModem receive program:\n%s"
#define KT_ZM_RZ_START_FAILED                        "Unable to start ZModem receive."
#define KT_ZM_SZ_NOT_FOUND                           "Unable to find ZModem send program:\n%s"
#define KT_ZM_SZ_START_FAILED                        "Unable to start ZModem send."
#define KT_ZM_SELECT_FILES                           "Select file(s) to send by ZModem..."

/* kitty_rutty.c: Event Log lines */
#define KT_RUTTY_TIMEOUT                             "script timeout !"
#define KT_RUTTY_FILE_NOT_FOUND                      "script file not found"
#define KT_RUTTY_READ_FAILED                         "script file read failed"
#define KT_RUTTY_SENDING                             "sending script to host ..."
#define KT_RUTTY_HALTED                              "script halted"
#define KT_RUTTY_FINISHED                            "finished sending script"
#define KT_RUTTY_REFUSED_OFF                         "script not sent: the script engine is off " \
        "(KiTTY++ Settings > Automation, scriptmode=no)"
#define KT_RUTTY_REFUSED_BUSY                        "script not sent: another script is running"
#define KT_RUTTY_WAIT_OWED                           "script waits for the prompt after the previous script's last line"
/* kitty_rutty.c: the modeless notices of a failed script (the file, and
 * for the timeout its seconds) */
#define KT_RUTTY_NOTICE_NOT_FOUND                    "Script not sent, file not found:\n%s"
#define KT_RUTTY_NOTICE_READ_FAILED                  "Script not sent, file not read:\n%s"
#define KT_RUTTY_NOTICE_TIMEOUT                      "Script stopped: no expected prompt within %d s.\n%s"

/* kitty_scriptbridge.c: the script bridge (WM_COPYDATA ids 5-8), the Terminal
 * Window's Event Log lines. Never a byte of the script or of the pattern. */
#define KT_SBRIDGE_LABEL                             "the script bridge"
#define KT_SBRIDGE_REFUSED_SCRIPTMODE                "script bridge refused: the script engine is off " \
        "(KiTTY++ Settings > Automation, scriptmode=no)"
#define KT_SBRIDGE_REFUSED_OFF                       "script bridge refused: the script bridge is off " \
        "(KiTTY++ Settings > Automation > Script bridge, scriptbridge=no)"
#define KT_SBRIDGE_REFUSED_SIZE                      "script bridge refused: message of %lu bytes, " \
        "the limit is %d"
#define KT_SBRIDGE_REFUSED_MALFORMED                 "script bridge refused: malformed message (%s)"
#define KT_SBRIDGE_WHY_NOKEY                         "no key before the first NUL byte"
#define KT_SBRIDGE_WHY_EMPTY                         "empty script"
#define KT_SBRIDGE_WHY_FLAG                          "_enable takes 1 or 0"
#define KT_SBRIDGE_WHY_PATTERN                       "pattern over 255 bytes"
#define KT_SBRIDGE_REFUSED_KEY                       "script bridge refused: key '%s' is not the key " \
        "of this session ('%s')"
#define KT_SBRIDGE_REFUSED_SESSION                   "script bridge refused: this session does not " \
        "accept it (Session > Scripting, or the Tools > Accept script bridge toggle)"
#define KT_SBRIDGE_REFUSED_ID                        "script bridge refused: id %lu is not an inbound message"
#define KT_SBRIDGE_REFUSED_LEVEL                     "script bridge refused: %s needs the level " \
        "\"Inbound + prompt event out\" (scriptbridge=prompt, this install: %s)"
#define KT_SBRIDGE_REFUSED_NOSESSION                 "script bridge refused: no session is running"
#define KT_SBRIDGE_ACCEPTED                          "script bridge: script of %d bytes accepted"
#define KT_SBRIDGE_TARGET_NOWINDOW                   "script bridge refused: _enable without a window " \
        "handle in wParam"
#define KT_SBRIDGE_TARGET_SELF                       "script bridge refused: the _enable target is this terminal"
#define KT_SBRIDGE_TARGET_UNCHECKED                  "script bridge refused: the _enable target in " \
        "process %lu could not be checked"
#define KT_SBRIDGE_TARGET_USER                       "script bridge refused: the _enable target in " \
        "process %lu runs as another user"
#define KT_SBRIDGE_TARGET_INTEGRITY                  "script bridge refused: the _enable target in " \
        "process %lu runs at a lower integrity level"
#define KT_SBRIDGE_BOUND                             "script bridge: prompt events go to window 0x%lx " \
        "in process %lu"
#define KT_SBRIDGE_PATTERN_SET                       "script bridge: prompt pattern set (%d alternatives)"
#define KT_SBRIDGE_PATTERN_CLEARED                   "script bridge: prompt pattern cleared"
#define KT_SBRIDGE_UNBOUND                           "script bridge: prompt events stopped, %s (%u sent)"
#define KT_SBRIDGE_WHY_DISABLE                       "_enable 0 from the program"
#define KT_SBRIDGE_WHY_LOST                          "the target window is gone"
#define KT_SBRIDGE_WHY_TIMEOUT                       "no answer within 1000 ms"
#define KT_SBRIDGE_WHY_OFF                           "the bridge or this session's arm is off"
#define KT_SBRIDGE_WHY_REBIND                        "a new target"
#define KT_SBRIDGE_QUEUE_FULL                        "script bridge: event queue full (256 KiB), events dropped"
#define KT_SBRIDGE_WINDOW_ON                         "script bridge accepted for this window"
#define KT_SBRIDGE_WINDOW_OFF                        "script bridge refused for this window"
/* the Tools menu toggle (window.c) */
#define KT_SYSMENU_ACCEPT_SCRIPTBRIDGE               "Accept script bri&dge (Session > Scripting)"
/* Session > Scripting: the session's arm */
#define KT_SCRIPTING_SCRIPT_BRIDGE                   "Script bridge (other programs)"
#define KT_SCRIPTING_ACCEPT_SCRIPT_BRIDGE            "Accept script bridge messages for this session"
#define KT_SCRIPTING_SCRIPT_BRIDGE_NOTE              "Another program can play a script here " \
        "(Application > KiTTY++ Settings > Automation > Script bridge)."
/* the script bridge key of this session (kitty_config_session.c): its
 * label and the line under it, one line each (dlg_label_change cannot
 * change a line's height) */
#define KT_SCRIPTING_SB_KEY                          "Script bridge key:"
#define KT_SCRIPTING_SB_KEY_CUSTOM                   "Custom key for this session - Clear uses the installation's."
#define KT_SCRIPTING_SB_KEY_STORED                   "The installation's key, set in KiTTY++ Settings."
#define KT_SCRIPTING_SB_KEY_DERIVED                  "The installation's key, derived from its location."
/* KiTTY++ Settings > Automation > Script bridge */
#define KT_KSET_SB_TITLE                             "Script bridge: other programs drive the script engine"
#define KT_KSET_SB_GROUP                             "Script bridge"
#define KT_KSET_SB_LEVEL                             "Script bridge level:"
#define KT_KSET_SB_LEVEL_NO                          "Off"
#define KT_KSET_SB_LEVEL_INBOUND                     "Inbound: scripts in"
#define KT_KSET_SB_LEVEL_PROMPT                      "Inbound + prompt event out"
#define KT_KSET_SB_NOTE                              "A program of this user hands a script to a " \
        "terminal over WM_COPYDATA. A session takes it only with Session > Scripting > " \
        "\"Accept script bridge messages for this session\". Refusals go to the " \
        "Terminal Window's Event Log."
#define KT_KSET_SB_NOTE_PROMPT                       "Prompt event: the window that enabled it gets " \
        "the matched pattern, never the session output."
#define KT_KSET_SB_NOTE_BOUNDARY                     "Not a security boundary against programs of the same user."
/* the installation's script bridge key (kitty_config_app.c): label,
 * button and the line under the box, one line each */
#define KT_KSET_SB_KEY                               "Script bridge key"
#define KT_KSET_SB_KEY_LABEL                         "Script bridge key of this installation:"
#define KT_KSET_SB_NEWKEY                            "New key"
#define KT_KSET_SB_KEY_SET                           "Set for this installation (scriptbridgekey). An empty field uses the derived key."
#define KT_KSET_SB_KEY_DERIVED                       "Derived from the location of this installation. New key sets a random one."
#define KT_KSET_SB_NEWKEY_FAILED                     "No new key: Windows gave no random bytes. The key is unchanged."

/* kitty_osc52.c: the clipboard-read permission dialog */
#define KT_OSC52_SUMMARY                             "It would send %d character%s on %d line%s, starting \"%s\"..."
#define KT_OSC52_SUMMARY_HIDDEN                      "\r\nThe rest is hidden until you press View."
#define KT_OSC52_WHERE_SESSION                       "Session \"%s\" (%s)"
#define KT_OSC52_WHERE_UNSAVED                       "Unsaved session to %s"
#define KT_OSC52_COUNTDOWN                           "No answer in %d s = refused, and nothing remembered."
#define KT_OSC52_WHAT                                "This server wants to READ your clipboard and send the " \
        "contents back to it. Your clipboard may hold a password."
#define KT_OSC52_CLAIM                               "A program calling itself \"%s\""
#define KT_OSC52_NO_CLAIM                            "The request does not say which program sent it, and " \
        "cannot."
#define KT_OSC52_MINUTES                             "the next %d &minute%s"
#define KT_OSC52_REQUESTS                            "the next %d re&quests"
#define KT_OSC52_SESSION_CONFIRM                     "For the rest of this session, this server may " \
        "read your clipboard whenever it asks - not once, " \
        "but every time.\n\n" \
        "That includes anything you copy later, such as a " \
        "password from your password manager. It still " \
        "stops while the window has no focus, and there is " \
        "still a limit on how often it is handed over.\n\n" \
        "Allow that?"

/* kitty_adb.c: connection errors */
#define KT_ADB_FAILURE                               "adb failure message: '%s'"
#define KT_ADB_BAD_HELLO                             "Bad response after initial send"
#define KT_ADB_BAD_SHELL                             "Bad response waiting for shell start"

/* kitty_proxy.c */
#define KT_PROXYDEF_SAVE_FAILED_FMT                  "Named proxy '%s' not saved: %s"

/* kitty_hello_container.c: the owners list of a key container */
#define KT_HELLOC_UNTAGGED                           KT_KGEN_DOORS_UNTAGGED  /* "(untagged)" - kittygen's doors list has the same */
#define KT_HELLOC_HELLO_CRED                         "(Windows Hello key credential)"

/* kitty_oldwin.c: the "this Windows cannot do" reports */
#define KT_OLDWIN_UNNAMED                            "(unnamed)"
#define KT_OLDWIN_TOO_OLD                            "This version of Windows is too old to run KiTTY++.\r\n\r\n" \
        "It is missing:"
#define KT_OLDWIN_NOT_AVAILABLE                      "Not available on this version of Windows:"
#define KT_OLDWIN_ITEM                               "\r\n    %s - needs %s from %s"
#define KT_OLDWIN_NEEDS_XP                           "\r\n\r\nKiTTY++ needs Windows XP or newer."
/* The feature names those reports print, one per runtime-resolved API. The
 * brief report de-duplicates by comparing these strings, so a feature that
 * several lookups share must use the SAME macro (kitty.c, kitty_oldwin.c,
 * kitty_theme.c, kitty_updater.c, kitty_osc52.c, kitty_notice.c, kitty_image.c). */
#define KT_WINFEAT_TCP_PORT_OWNER                    "naming the program that owns a TCP port"
#define KT_WINFEAT_TICK64                            "a 64-bit millisecond clock"
#define KT_WINFEAT_FILE_CHANGE_TIME                  "finding a file a ZModem download overwrote"
#define KT_WINFEAT_PROCESS_NAME                      "naming the program behind a process"
#define KT_WINFEAT_PROCESS_NAME_OLD                  "naming the program behind a process (older Windows)"
#define KT_WINFEAT_CONSOLE                           "printing to the console that started KiTTY++"
#define KT_WINFEAT_REG_DELTREE                       "one-call registry subtree deletion"
#define KT_WINFEAT_REG_GETVALUE                      "typed registry reads"
#define KT_WINFEAT_CONPTY                            "ConPTY process spawning"
#define KT_WINFEAT_AGENT_PIPE                        "identifying which process serves the SSH agent pipe"
#define KT_WINFEAT_RESTART                           "automatic restart after an in-place upgrade"
#define KT_WINFEAT_WINVER                            "detecting the Windows version"
#define KT_WINFEAT_DARK_MODE                         "dark mode"
#define KT_WINFEAT_DARK_CONTROLS                     "dark scroll bars and controls"
#define KT_WINFEAT_DARK_TITLEBARS                    "dark title bars"
#define KT_WINFEAT_ACCENT                            "matching the desktop's accent colour"
#define KT_WINFEAT_DPI                               "per-monitor DPI scaling"
#define KT_WINFEAT_ULWINDIRECT                       "redrawing only the moving parts of the program status overlay"
#define KT_WINFEAT_PASSWORD_IN_MEMORY                "keeping passwords encrypted in memory"
#define KT_WINFEAT_PASSWORD_FILE                     "protecting the password handed to the transfer tools"
#define KT_WINFEAT_WINSCP_PIPE                       "handing WinSCP the password through a named pipe"
#define KT_WINFEAT_TASKBAR_PROGRESS                  "progress on the taskbar button"
#define KT_WINFEAT_PICTURES                          "reading a Pictures folder of any length"

/* ---- kageant (agent) and kittygen (key generator), Windows Hello ---- */

/* kageant: window titles and message-box captions (windows/pageant.c,
 * kitty/kitty_pageant.c) */
#define KT_CAP_KA_FATAL                              "kageant Fatal Error"
#define KT_CAP_KA_ERROR                              "kageant Error"
#define KT_CAP_KA_CMDLINE_ERROR                      "kageant command line error"
#define KT_KA_SETTING_NOT_STORED_FMT                 "Setting not stored: %s\n\nStore: %s\n%s\n\n" \
        "The setting keeps its old value."
#define KT_CAP_KA_CMDLINE                            "kageant command line"
#define KT_CAP_KA_KEY_LIST                           "kageant Key List"
#define KT_KA_TITLE_LOCKED                           " (LOCKED)"
#define KT_CAP_KA_KEY_DETAILS                        "kageant - key details"
#define KT_CAP_KA_KEY_RULES                          "kageant - key destinations"
#define KT_CAP_KA_RULES_NOT_SAVED                    "kageant - rules not saved"
#define KT_CAP_KA_AGENT_LOG                          "kageant - agent log"
#define KT_CAP_KA_SETTINGS                           "kageant - settings"
#define KT_CAP_KA_LAUNCH_BLOCKED                     "kageant - session launch blocked"
#define KT_CAP_KA_HELLO_ADD_HERE                     "kageant - add Windows Hello here"
#define KT_CAP_KA_HELLO_ELSEWHERE                    "kageant - Windows Hello key from elsewhere"
#define KT_CAP_KA_HELLO_ONLY                         "kageant - Windows Hello only"
#define KT_CAP_KA_NOT_PROTECTED                      "kageant - not protected"
#define KT_CAP_KA_PROTECT_KEY_Q                      "kageant - protect this key?"
#define KT_CAP_KA_CANNOT_READ_FILE                   "kageant - cannot read that file"
#define KT_CAP_KA_ACCEPT_CHANGED_Q                   "kageant - accept this key?"
#define KT_CAP_KA_NOT_ACCEPTED                       "kageant - not accepted"
#define KT_CAP_KA_KEY_PROTECTED                      "kageant - key protected"
#define KT_CAP_KA_FORGET_PATH                        "kageant - forget a path"
#define KT_CAP_KA_NOT_REPOINTED                      "kageant - not re-pointed"
#define KT_CAP_KA_KEYGEN_UNVERIFIED                  "kageant - key generator of another version"
#define KT_CAP_KA_KEYGEN_BLOCKED                     "kageant - key generator blocked"
#define KT_CAP_KA_LAUNCH_VERSION                     "kageant - kitty.exe of another version"
#define KT_CAP_KA_AUTOSTART_CONFLICT                 "kageant - autostart conflict"
#define KT_CAP_KA_ADD_KEY_TO_STARTUP                 "kageant - add key to startup"
#define KT_CAP_KA_CONFIRM_KEY_USAGE                  "Confirm SSH key usage"
#define KT_CAP_KA_RULES_REMOVE                       "kageant: remove destination rules?"
/* kageant -R's confirmation (kitty_pageant.c): the program, the key, its
 * fingerprint, its rules as Key details lists them */
#define KT_KA_RULES_RM_Q_FMT                         "%s requests to remove every destination rule of %s (%s):\n\n%s\n\n" \
        "The key then signs a login to any server.\n\nYes removes the rules. No keeps them."
#define KT_KA_RULES_RM_SELF                          "kageant's command line"

/* kageant: notice-window titles (kitty_notice_show) */
#define KT_KA_NOTICE_OLD_FORMAT                      "kageant: a remembered key uses the old file format"
#define KT_KA_NOTICE_HELLO_ELSEWHERE                 "kageant: Windows Hello key from elsewhere"
#define KT_KA_NOTICE_STARTUP_KEY_FAILED              "kageant: a remembered key did not load"
#define KT_KA_NOTICE_HELD_BACK                       "kageant: a key is being held back"
#define KT_KA_NOTICE_KEY_FILE_CHANGED                "kageant: key file changed"
#define KT_KA_NOTICE_NOT_VERIFIED                    "kageant: key not verified"
#define KT_KA_NOTICE_NOTHING_TO_RETRY                "kageant: nothing to retry"
#define KT_KA_NOTICE_KEYS_NOT_LOADED                 "kageant: keys not loaded"
#define KT_KA_NOTICE_RETRY_FINISHED                  "kageant: retry finished"
#define KT_KA_NOTICE_STARTUP_KEYS                    "kageant: startup keys"
#define KT_KA_NOTICE_KEYS_ARRIVED                    "kageant: keys available again"
#define KT_KA_NOTICE_KEY_ADDED                       "kageant - key added"
#define KT_KA_NOTICE_KEY_REMOVED                     "kageant - key removed"
#define KT_KA_NOTICE_ALL_KEYS_REMOVED                "kageant - ALL keys removed"
#define KT_KA_NOTICE_USE_DENIED                      "kageant: key use DENIED"
#define KT_KA_NOTICE_CONFIRM_BLOCKED                 "kageant: confirmations blocked"
#define KT_KA_NOTICE_UNPROTECTED                     "kageant: keys are NOT memory-protected"
#define KT_KA_NOTICE_KEY_USED                        "kageant: SSH key used"
#define KT_KA_NOTICE_NO_KEY                          "kageant: no key offered"
#define KT_KA_NOTICE_WMCOPYDATA                      "kageant: outdated agent connection"
/* another program holds the "Pageant" window at kageant's start (pageant.c):
 * %s the program with its path, then its file name twice */
#define KT_KA_FOREIGN_TITLE                          "kageant: another program holds the Pageant window"
#define KT_KA_FOREIGN_BESIDE_FMT                     "%s holds the Pageant window. kageant runs beside it on its own pipe. " \
        "Programs that use window messages (PuTTY before 0.75) reach %s, not kageant."
#define KT_KA_FOREIGN_XP_FMT                         "%s holds the Pageant window. On Windows XP kageant cannot run beside " \
        "it: close %s, or start kageant first."
#define KT_KA_FOREIGN_PROCESS_FMT                    "process %lu"
/* [Agent] opensshpipe: another program holds \\.\pipe\openssh-ssh-agent
 * (pageant.c). HELD_FMT: the program's file name, its path, its file name */
#define KT_KA_OSSHPIPE_TITLE                         "kageant: the OpenSSH agent pipe is in use"
/* the Windows OpenSSH agent service box (pageant.c, kageant_ossh_box):
 * STATE_FMT: running/stopped, the start type, who serves the pipe, the
 * question. The commands stand in the box's read-only field */
#define KT_KA_OSSH_TITLE                             "kageant: Windows OpenSSH agent service"
/* [Agent] extrapipe and setsshauthsock (pageant.c) */
#define KT_KA_EXTRAPIPE_BAD                          "The pipe name may hold letters, digits, '.', '_' and '-' (up to 200). " \
        "openssh-ssh-agent has its own checkbox. A pipe beginning with pageant. is PuTTY's."
#define KT_KA_EXTRAPIPE_TITLE                        "kageant: the pipe is in use"
#define KT_KA_EXTRAPIPE_HELD_FMT                     "%s serves %s. kageant serves its own pipe only."
#define KT_KA_EXTRAPIPE_HELD_UNKNOWN_FMT             "A service or another user serves %s. kageant serves its own pipe only."
#define KT_KA_SSHAUTHSOCK_TITLE                      "kageant: SSH_AUTH_SOCK kept"
#define KT_KA_SSHAUTHSOCK_KEPT_FMT                   "SSH_AUTH_SOCK of this Windows user is %s, set by someone else. kageant " \
        "leaves it. Remove it to let kageant set %s."
#define KT_KA_OSSH_STATE_FMT                         "The Windows service OpenSSH Authentication Agent is %s, start type %s.\n" \
        "The OpenSSH agent pipe: %s.\n\n%s"
#define KT_KA_OSSH_ABSENT_FMT                        "The Windows service OpenSSH Authentication Agent is not installed.\n" \
        "The OpenSSH agent pipe: %s."
#define KT_KA_OSSH_RUNNING                           "running"
#define KT_KA_OSSH_STOPPED                           "stopped"
#define KT_KA_OSSH_START_AUTO                        "automatic"
#define KT_KA_OSSH_START_MANUAL                      "manual"
#define KT_KA_OSSH_START_DISABLED                    "disabled"
#define KT_KA_OSSH_START_OTHER                       "unknown"
#define KT_KA_OSSH_PIPE_KAGEANT                      "served by kageant"
#define KT_KA_OSSH_PIPE_SERVICE                      "served by the service"
#define KT_KA_OSSH_PIPE_FREE                         "free"
#define KT_KA_OSSH_Q_STOP                            "Stop the service, so kageant can serve the pipe? Windows requests " \
        "administrator rights. To run them yourself, copy the commands into a PowerShell started as administrator."
#define KT_KA_OSSH_Q_DISABLE                         "The service starts again at the next boot unless it is disabled. kageant " \
        "starts at login, so the service has to stay off. Stop and disable it? Windows requests administrator " \
        "rights. To run them yourself, copy the commands into a PowerShell started as administrator."
#define KT_KA_OSSH_Q_BACK                            "Turn the service back on? kageant stops serving the pipe first, so the " \
        "service can take it. Windows requests administrator rights. To run them yourself, copy the commands " \
        "into a PowerShell started as administrator."
#define KT_KA_OSSH_B_RUN                             "Run as administrator"
#define KT_KA_OSSH_B_COPY                            "Copy commands"
#define KT_KA_OSSH_B_CLOSE                           "Close"
#define KT_KA_OSSH_COPIED                            "The commands are on the clipboard."
#define KT_KA_OSSH_DONE_OPENED                       "kageant now serves the Windows OpenSSH agent pipe."
#define KT_KA_OSSH_DONE_ON                           "The service OpenSSH Authentication Agent runs again and serves the pipe."
#define KT_KA_OSSH_DONE_FAILED_FMT                   "The commands did not end as expected (exit code %lu). The service is %s, " \
        "start type %s."
#define KT_KA_OSSHPIPE_HELD_FMT                      "%s (%s) serves the Windows OpenSSH agent pipe. kageant serves its own pipe only. " \
        "ssh.exe, ssh-add and KeePassXC reach %s, not kageant."
#define KT_KA_OSSHPIPE_HELD_UNKNOWN                  "A service or another user serves the Windows OpenSSH agent pipe. kageant serves " \
        "its own pipe only. ssh.exe, ssh-add and KeePassXC reach that program, not kageant."
#define KT_KA_OSSHPIPE_SERVICE_STOP                  "The Windows service OpenSSH Authentication Agent serves the OpenSSH agent pipe. " \
        "kageant serves its own pipe only. To give kageant that pipe, stop the service " \
        "in PowerShell as an administrator:\n\nStop-Service ssh-agent"
#define KT_KA_OSSHPIPE_SERVICE_DISABLE               "The Windows service OpenSSH Authentication Agent serves the OpenSSH agent pipe. " \
        "kageant serves its own pipe only. kageant starts at login, so the service has " \
        "to stay off: stop and disable it in PowerShell as an administrator:\n\n" \
        "Stop-Service ssh-agent\nSet-Service ssh-agent -StartupType Disabled"
#define KT_KA_NOTICE_RULES_APPLY                     "kageant: destination rules apply"
#define KT_KA_NOTICE_RULES_KEPT                      "kageant: destination rules kept"
/* the hints of the add and removal notices (kitty_pageant.c) */
#define KT_KA_RULES_APPLY_FMT                        "Destination rules stored for %s apply: %s."
#define KT_KA_RULES_KEPT_ONE_FMT                     "The destination rules of %s stay stored and apply again when it is loaded. " \
        "The rule editor (Key details > Restrict...) removes them."
#define KT_KA_RULES_KEPT_MANY_FMT                    "%d removed keys keep their destination rules: they apply again when the keys are loaded. " \
        "The rule editor (Key details > Restrict...) removes them."
/* a request by window messages (WM_COPYDATA, kitty_pageant.c) */
#define KT_KA_PROGRAM_PID_FMT                        "A program (pid %lu)"
#define KT_KA_WMCD_PROGRAM                           "A program using window messages (not identifiable)"
#define KT_KA_WMCD_TEXT                             "A program reached kageant through window messages, the way programs built on PuTTY before 0.75 do. " \
        "kageant cannot identify the program that sent it. Update it to a current version. Click here for kageant's security settings."
#define KT_KA_WMCD_REFUSED_TEXT                      "A request through window messages was refused: programs built on PuTTY before 0.75 connect this way, " \
        "and kageant cannot identify the program that sent it. Update the program, or turn on \"Allow requests by window messages\" " \
        "in kageant's security settings (click here)."

/* kageant: tray menu items */
#define KT_KA_MENU_QUICK_CONNECT                     "&Quick Connect"
#define KT_KA_MENU_AGENT_KEYS                        "Agent &Keys && Configuration"
/* the agent lock: one tray entry, its text follows the state */
#define KT_KA_MENU_LOCK                              "Lock agen&t"
#define KT_KA_MENU_UNLOCK                            "Unlock agen&t"
#define KT_KA_NOTICE_LOCKED                          "kageant - agent locked"
#define KT_KA_NOTICE_UNLOCKED                        "kageant - agent unlocked"
#define KT_KA_LOCKED_BY_FMT                          "The agent was locked%s. The keys stay loaded and are not used until it is unlocked."
#define KT_KA_UNLOCKED_BY_FMT                        "The agent was unlocked%s."
#define KT_KA_NOTICE_UNLOCK_SHUT                     "kageant - unlock over IPC blocked"
#define KT_KA_UNLOCK_GUESSED_FMT                     "Ten wrong unlock passphrases%s. Programs can no longer unlock the agent; Unlock agent in the tray menu unlocks it."
#define KT_KA_NOTICE_REENCRYPTED                     "kageant - keys re-encrypted"
#define KT_KA_REENCRYPTED_LEFT_FMT                   "Keys still encrypted: %d. They ask for their passphrase on first use - there is no key file to read them from."
#define KT_KA_MENU_OPENSSH                           "Register as Windows &OpenSSH agent"
#define KT_KA_MENU_START_AT_LOGIN                    "&Start kageant at login"
#define KT_KA_MENU_LOAD_KEYS                         "&Load remembered keys at startup"
#define KT_KA_MENU_NOTIFY                            "&Notify on key use"
#define KT_KA_MENU_CONFIRM                           "Require &confirmation for every key use"
#define KT_KA_MENU_RESUME                            "Res&ume key-use confirmations"
#define KT_KA_MENU_SETTINGS                          "Settin&gs..."
#define KT_KA_MENU_AGENT_LOG                         "Agent lo&g..."

/* kageant: tray tip (128 chars; the state suffixes are composed in
 * kitty_title.c) */
#define KT_KA_TIP                                    "kageant (KiTTY++ authentication agent)"
#define KT_KA_TIP_INI                                "kageant (KiTTY++ authentication agent)\r\n(kitty.ini mode)"
#define KT_KA_TIP_UNPROTECTED_FMT                    "%.*s\r\nkeys UNPROTECTED in memory%s"
#define KT_KA_TIP_AUTOENC_FMT                        "%.*s\r\nidle re-encrypt enforced: %s%s"
#define KT_KA_TIP_LOCKED_FMT                         "%.*s\r\nagent LOCKED%s"
#define KT_KA_TIP_MISMATCH_ONE                       "1 key NOT loaded - fingerprint mismatch"
#define KT_KA_TIP_MISMATCH_MANY_FMT                  "%d keys NOT loaded - fingerprint mismatch"
#define KT_KA_TIP_UNVERIFIED_ONE                     "1 key NOT loaded - no fingerprint on record"
#define KT_KA_TIP_UNVERIFIED_MANY_FMT                "%d keys NOT loaded - no fingerprint on record"

/* kageant: the command line */
#define KT_KA_CLI_HELP \
        "kageant - the KiTTY++ SSH authentication agent\n" \
        "\n" \
        "Usage:  kageant [options] [keyfile ...]\n" \
        "\n" \
        "Key files named on the command line are loaded at startup.\n" \
        "\n" \
        "-encrypted, -no-decrypt\n" \
        "        load the key files that follow deferred: the\n" \
        "        passphrase is asked at first use\n" \
        "-h destination\n" \
        "        restrict every key file of the command line to this\n" \
        "        destination, as OpenSSH's ssh-add -h: host, user@host,\n" \
        "        via>host, via>user@host, host:port, [host]:port or a\n" \
        "        pattern such as *.example.com. Repeatable. Commas\n" \
        "        separate several in one -h. The host keys come from the\n" \
        "        KiTTY++ host-key store (and OpenSSH's known_hosts while\n" \
        "        kageant reads it). A host without one adds no key\n" \
        "-d keyfile|SHA256:fingerprint\n" \
        "        remove that key from the running kageant (repeatable)\n" \
        "-D\n" \
        "        remove every key from the running kageant\n" \
        "-R keyfile|SHA256:fingerprint\n" \
        "        remove every destination rule of that key from the rule\n" \
        "        file, loaded or not: kageant puts up a confirmation on\n" \
        "        the desktop first (repeatable)\n" \
        "-l\n" \
        "        list every key of kageant and of its rule file with its\n" \
        "        destination rules\n" \
        "-keylist\n" \
        "        open the key list window at startup\n" \
        "-noload\n" \
        "        clean slate: do not load the stored startup keys (no\n" \
        "        passphrase prompts) and leave the stored list untouched;\n" \
        "        key files named on the command line still load\n" \
        "-c command [args ...]\n" \
        "        run the command once the agent is up; everything\n" \
        "        after -c is the command line\n" \
        "-openssh-config FILE\n" \
        "        write an OpenSSH client config file pointing ssh at\n" \
        "        this agent's named pipe\n" \
        "-unix PATH\n" \
        "        also serve an AF_UNIX agent socket at PATH\n" \
        "-restrict-acl\n" \
        "        restrict the ACL of the kageant process\n" \
        "-restrict-putty-acl\n" \
        "        pass -restrict-acl on to KiTTY++ sessions started\n" \
        "        from the tray menu\n" \
        "-verifylog file\n" \
        "        check the chain of the agent log file and its rotated\n" \
        "        generations against the anchors in the Windows Event\n" \
        "        Log. Exit code 0 intact, 1 broken, 2 cannot verify\n" \
        "-anchors file.evtx\n" \
        "        with -verifylog: read the anchors from an exported log\n" \
        "        instead of this computer's Windows Event Log\n" \
        "-pipeclients trusted|all\n" \
        "        as an administrator: kageant serves KiTTY++ programs and\n" \
        "        trusted programs only, or every program, for all users\n" \
        "        of this PC, after a confirmation. Exit code 0 done,\n" \
        "        1 failed, 2 declined\n" \
        "-trustclient program\n" \
        "        as an administrator: trust the program as a pipe client\n" \
        "        for all users of this PC, after a confirmation. Exit\n" \
        "        code 0 done, 1 failed, 2 declined, 3 the program cannot\n" \
        "        be trusted\n" \
        "-pgpfp\n" \
        "        show the PGP fingerprints of the PuTTY release keys\n" \
        "        (deprecated)\n" \
        "-help, --help\n" \
        "        this summary\n"
/* kageant: the command line's -h, -d and -D (windows/pageant.c) */
#define KT_KA_CLI_H_NEEDS_DEST                       "-h needs a destination: host, user@host or via>host.\n\n" \
        "kageant -help lists every option."
#define KT_KA_CLI_D_NEEDS_KEY                        "-d needs a key file or a SHA256 fingerprint.\n\n" \
        "kageant -help lists every option."
#define KT_KA_CLI_H_NO_KEYS                          "-h restricts the key files of the command line: none given.\n\n" \
        "kageant -help lists every option."
#define KT_KA_CLI_H_SSH2_ONLY_FMT                    "-h: %s is no SSH-2 key file (PPK). Destinations apply to SSH-2 keys only: no key was added."
#define KT_KA_CLI_H_FAILED_FMT                       "-h: %s\n\nNo key was added."
#define KT_KA_CLI_H_ENCRYPTED                        "-h with -encrypted: a running kageant receives destinations with a decrypted key only. " \
        "No key was added: leave out -encrypted, or start kageant itself with both."
#define KT_KA_CLI_H_DAMAGED                          "-h: kageant's rule file is damaged. No key was added: replace the file in the rule editor (Key details > Restrict...)."
#define KT_KA_CLI_H_ADDED_FMT                        "Added with %d destination(s): %s"
#define KT_KA_CLI_RULES_FMT                          "%s: kageant applies the destination rules stored for this key:\n%s"
#define KT_KA_CLI_R_NEEDS_KEY                        "-R needs a key file or a SHA256 fingerprint.\n\n" \
        "kageant -help lists every option."
#define KT_KA_CLI_R_UNREADABLE_FMT                   "-R %s: no SSH-2 key file kageant reads and no SHA256 fingerprint (%s)."
#define KT_KA_CLI_R_REFUSED                          "-R: kageant refused the request (a damaged rule file, or an older kageant)."
#define KT_KA_CLI_R_REMOVED_FMT                      "-R: removed the destination rules of %s."
#define KT_KA_CLI_R_KEPT                             "-R: not confirmed: the rules stay."
#define KT_KA_CLI_R_NODESK                           "-R: no interactive desktop for the confirmation (Windows locked or no user session): the rules stay."
#define KT_KA_CLI_R_NONE_FMT                         "-R: %s has no destination rules."
#define KT_KA_CLI_R_UNKNOWN_FMT                      "-R: %s: kageant knows no such key."
#define KT_KA_CLI_L_KEY_FMT                          "%s  %s  %s"
#define KT_KA_CLI_L_LOADED                           "loaded"
#define KT_KA_CLI_L_NOT_LOADED                       "not loaded"
#define KT_KA_CLI_L_NONE                             "kageant holds no key and no destination rule."
#define KT_KA_CLI_L_FAILED                           "-l: the destination rules could not be read (a damaged rule file, or an older kageant)."
#define KT_KA_CLI_NO_ANSWER_FMT                      "%s: kageant closed the connection without an answer: this program refused as pipe client (Settings > Clients), or kageant ended."
#define KT_KA_CLI_NOT_RUNNING_FMT                    "%s acts on a running kageant: none is running."
/* kageant -verifylog (windows/pageant.c, kitty/kitty_auditverify.c) */
#define KT_KA_CLI_VERIFY_NEEDS_FILE                  "-verifylog needs the agent log file.\n\n" \
        "kageant -help lists every option."
#define KT_KA_CLI_ANCHORS_NEEDS_VERIFY               "-anchors goes with -verifylog.\n\n" \
        "kageant -help lists every option."
#define KT_KA_CLI_VERIFY_UNREADABLE_FMT              "%s: the file cannot be read (%s)."
#define KT_KA_CLI_ANCHORS_UNREADABLE_FMT             "-anchors %s: the exported log cannot be read (%s)."
/* where the anchors were read: "the Windows Event Log (<log>, source <src>)" */
#define KT_KAC_WHERE_FMT                             "the Windows Event Log (%s, source KiTTY++_agent)"
#define KT_KAC_WHERE_EVTX_FMT                        "the exported log %s"
#define KT_KAC_WHERE_NONE                            "the Windows Event Log (source KiTTY++_agent)"
/* The agent log's chain: the verifier's report (kitty/kitty_auditchain.c).
 * One line each. Problems first (exit 1), then what could not be checked
 * (exit 2), then notes, the summary and the verdict. */
#define KT_KAC_AT_FMT                                "%s line %s"
#define KT_KAC_CHANGED_FMT                           "%s (seq %s, %s): the record was changed - the next line holds another hash for it."
#define KT_KAC_SIGBAD_FMT                            "%s (seq %s, %s): signature does not match - the record was changed."
#define KT_KAC_NOSIG_FMT                             "%s (seq %s, %s): no signature - written by another program."
#define KT_KAC_NOKEY_FMT                             "%s (seq %s, %s): no anchor of its run before it - its signature cannot be checked."
#define KT_KAC_MISSING_FMT                           "%s: %s records missing between seq %s and %s."
#define KT_KAC_MISSING1_FMT                          "%s: %s record missing between seq %s and %s."
#define KT_KAC_GAPGEN_FMT                            "%s records missing between seq %s and %s: a generation between %s and %s is gone."
#define KT_KAC_GAPGEN1_FMT                           "%s record missing between seq %s and %s: a generation between %s and %s is gone."
#define KT_KAC_REORDER_FMT                           "%s (seq %s): records out of order."
#define KT_KAC_REPEAT_FMT                            "%s (seq %s): seq repeated or going back (seq %s expected)."
#define KT_KAC_NOCHAIN_IN_RUN_FMT                    "%s: a record without chain fields inside a run - written by another program."
#define KT_KAC_CRLF_FMT                              "%s: the line ends are not CRLF - the file was rewritten."
#define KT_KAC_RESTART_FMT                           "%s: the chain starts again (prev none) - the records before it were removed."
#define KT_KAC_UNBOUND_FMT                           "%s: the first chained record does not hold the hash of the line before it."
#define KT_KAC_FRAGMENT_BAD_FMT                      "%s: incomplete record not accounted for by a resumed record."
#define KT_KAC_KEYDIFF_FILE_FMT                      "%s: the run started %s carries a key other than the one of its start record."
#define KT_KAC_HEADCUT_FMT                           "%s: starts at seq %s with a record whose line before is in no file and which is no rotate record - records at the start were removed."
#define KT_KAC_KEEP_FMT                              "%s: the files of the last %s rotations must be on disk, the oldest present starts at rotation %s - deleted before its time."
#define KT_KAC_FORGED_FMT                            "Record %s of %s: anchor not signed by the key of its run - written by another program."
#define KT_KAC_EV_FORGED_FMT                         "Record %s of %s (event %s, seq %s): not signed by the key of its run - forged or edited."
#define KT_KAC_EV_MISSING_FMT                        "Record %s of %s (event %s, seq %s): signed by the run started %s, no file holds its line."
#define KT_KAC_EV_DIFF_FMT                           "Record %s of %s (event %s, seq %s): signed by its run, differs from %s."
#define KT_KAC_EV_OK_FMT                             "%s events of %s match their lines in the file."
#define KT_KAC_EV_OK1_FMT                            "%s event of %s matches its line in the file."
#define KT_KAC_KEYDIFF_EVLOG_FMT                     "Run started %s: its key in the file differs from the key in %s."
#define KT_KAC_ANCHOR_DIFF_FMT                       "%s (seq %s): differs from the anchor of %s in %s."
#define KT_KAC_OTHER_RUN_FMT                         "%s (seq %s): the anchor of %s in %s for this seq is of another run - the file was replaced."
#define KT_KAC_ANCHOR_MISSING_FMT                    "seq %s: %s holds an anchor of %s for it, no file holds the line."
#define KT_KAC_CUTOFF_FMT                            "%s ends at seq %s, %s holds seq %s from %s: %s records cut off."
#define KT_KAC_RESTARTED_FMT                         "%s: log restarted, %s holds seq %s at %s: a deleted log."
#define KT_KAC_ROLLED_OUT_FMT                        "Only records from %s on are left in %s. The run of %s has no anchor left: its key cannot be confirmed."
#define KT_KAC_KEY_UNCONFIRMED_FMT                   "Run started %s: no anchor in %s confirms its key."
#define KT_KAC_NO_EVLOG_FMT                          "Not readable: %s. The chain in the files is intact up to seq %s. A cut at the end or a replaced file cannot be seen without it."
#define KT_KAC_NOTHING_FMT                           "%s: no chained records - nothing to verify."
#define KT_KAC_PRECHAIN_FMT                          "%s line 1: %s records before the chain started (written by an earlier kageant)."
#define KT_KAC_DOWNGRADE_FMT                         "%s lines %s-%s: %s records without chain fields (written by an earlier kageant)."
#define KT_KAC_ROTATED_OUT_FMT                       "%s: starts at seq %s, earlier records rotated out (anchor of %s)."
#define KT_KAC_FRAGMENT_FMT                          "%s: incomplete record, kageant ended during the write."
#define KT_KAC_NOSTOP_FMT                            "Run started %s ended without a stop record."
#define KT_KAC_LIVE_FMT                              "Run started %s is still writing this log."
#define KT_KAC_UNSIGNED_FMT                          "seq %s-%s after the last anchor (seq %s): signed, not yet pinned by an anchor."
#define KT_KAC_UNSIGNED1_FMT                         "seq %s%.0s after the last anchor (seq %s): signed, not yet pinned by an anchor."
#define KT_KAC_SUMMARY_FMT                           "%s: %s records, seq %s-%s."
#define KT_KAC_MORE_FMT                              "%s more problems, not listed."
#define KT_KAC_MORE1_FMT                             "%s more problem, not listed."
#define KT_KAC_BROKEN_FMT                            "Chain BROKEN: %s problems, the first at %s."
#define KT_KAC_BROKEN1_FMT                           "Chain BROKEN: %s problem, at %s."
#define KT_KAC_CANNOT_FMT                            "Chain NOT VERIFIED: the checks above could not be made."
#define KT_KAC_INTACT_FMT                            "Chain intact, every record signed. %s runs, every run key confirmed in %s."
#define KT_KAC_INTACT1_FMT                           "Chain intact, every record signed. %s run, its key confirmed in %s."
#define KT_KA_CLI_D_UNREADABLE_FMT                   "-d %s: no key file kageant reads and no SHA256 fingerprint (%s)."
#define KT_KA_CLI_LIST_FAILED_FMT                    "The key list of the running kageant could not be read: %s"
#define KT_KA_CLI_D_NOT_HELD_FMT                     "-d %s: the running kageant holds no such key."
#define KT_KA_CLI_D_REFUSED_FMT                      "-d %s: kageant refused to remove the key (its policy, the agent lock or the key's destination rules)."
#define KT_KA_CLI_D_REMOVED_FMT                      "Removed: %s (%s)"
#define KT_KA_CLI_DD_REFUSED                         "-D: kageant refused to remove the keys (its policy or the agent lock)."
#define KT_KA_CLI_DD_REMOVED                         "Removed every key."

/* kageant: message boxes and notices (windows/pageant.c) */
#define KT_KA_RANDOM_FAILED                          "The system random number generator failed"
#define KT_KA_LAUNCH_BLOCKED                         "Session not started: the kitty.exe next to kageant " \
        "is not signed by the publisher of kageant.\n\n" \
        "A terminal started here gets access to the agent's keys."
/* the same kitty.exe, signature in order (or a test build), another
 * version: a warning, default No */
#define KT_KA_LAUNCH_VERSION_Q                       "The kitty.exe next to kageant has another version " \
        "than kageant. Cause: an update of one of the two, or a portable " \
        "copy mixed with an installed one.\n\n" \
        "A terminal started here gets access to the agent's keys.\n\n" \
        "Start the session?"
/* kittygen.exe next to kageant not signed by the publisher: refused */
#define KT_KA_KITTYGEN_BLOCKED                       "Key generator not started: the kittygen.exe next to " \
        "kageant is not signed by the publisher of kageant.\n\n" \
        "A new private key and its passphrase pass through the key generator."
#define KT_KA_HELLO_ENROL_OFFER_FMT                  "The recovery passphrase opened this Windows Hello protected key:\n\n" \
        "    %s\n\n" \
        "Add Windows Hello on this computer and account as a way to open " \
        "it, so the passphrase is not needed here next time?\n\n" \
        "(The file's .hello sidecar gets one more entry. Other computers " \
        "and accounts keep theirs.)"
#define KT_KA_HELLO_NOT_ADDED_FMT                    "Windows Hello was not added for this key:\n\n%s"
#define KT_KA_PASS_PROMPT_HELLO_MODAL                "Enter the passphrase, the RECOVERY " \
        "passphrase or the printed secret:"
#define KT_KA_PASS_PROMPT_HELLO_NONMODAL             "input focus, then enter the passphrase, " \
        "RECOVERY passphrase or printed secret."
#define KT_KA_OLD_FORMAT_TEXT                        "A key in the startup list is an SSH-2 key in the old PPK " \
        "format, which is not fully tamperproof and may stop being " \
        "supported. Load it into KiTTY++ Key Generator and save it again to " \
        "convert it."
/* A PPK key file in an old or weakly protected format: the terminal's notice
 * and Event Log line (windows/window.c, before each connection, the login
 * goes on) and kageant's notice (windows/pageant.c). %s = the file. */
#define KT_KEYFILE_OLD_TITLE                         "Old key file format"
#define KT_KEYFILE_OLD_FMT                           "%s: an old key file format with no integrity " \
        "check. Convert it with KiTTY++ Key Generator (load, then save)."
#define KT_KEYFILE_WEAK_TITLE                        "Weak key file protection"
#define KT_KEYFILE_WEAK_FMT                          "%s: an encrypted version 2 key file: its " \
        "passphrase is protected by a weak derivation. Convert it " \
        "with KiTTY++ Key Generator (load, then save) to version 3."
#define KT_KA_NOTICE_WEAK_KEYFILE                    "kageant: a key file with weak passphrase protection"
#define KT_KA_HELLO_CANCELLED_PROMPT_FMT             "Windows Hello was cancelled - enter " \
        "the recovery passphrase or the " \
        "printed secret for %s"
#define KT_KA_HELLO_ELSEWHERE_ADD_FMT                "%s\n\nwas protected with Windows Hello by: %s\n\n" \
        "This computer and account cannot open it with Hello. " \
        "Enter the recovery passphrase or the printed secret " \
        "at the next prompt; the passphrase then also offers " \
        "to add Windows Hello here."
#define KT_KA_HELLO_ELSEWHERE_USE_FMT                "%s\n\nwas protected with Windows Hello by: %s\n\n" \
        "This computer and account cannot open it with Hello. " \
        "Enter the recovery passphrase or the printed secret."
#define KT_KA_HELLO_CANCELLED_USE_FMT                "Windows Hello was cancelled - recovery passphrase or " \
        "printed secret for %s"
#define KT_KA_HELLO_RECOVERY_USE_FMT                 "recovery passphrase or printed secret for %s"
#define KT_KA_UNKNOWN_OWNER                          "(unknown)"
#define KT_KA_STARTUP_KEY_FAILED_FMT                 "%s\n\n%s\n\n" \
        "It is still in the key list, and kageant will try it again at " \
        "the next start. Click to open the list, where Remove drops it " \
        "for good."
#define KT_KA_NOT_PROTECTED_FMT                      "The key was not protected:\n\n%s"
#define KT_KA_PROTECT_OFFER_FMT                      "This key has no passphrase:\n\n    %s\n\n" \
        "Protect it with Windows Hello now? A protected COPY is written " \
        "beside it (the original is not changed) and the startup list " \
        "remembers the copy."
#define KT_KA_PROTECT_RETRY_Q                        "The key was not protected.\n\n" \
        "Yes = try protecting it again\n" \
        "No = load it UNPROTECTED\n" \
        "Cancel = do not add it at all"
#define KT_KA_BTN_YES                                "&Yes"
#define KT_KA_BTN_NO                                 "&No"
#define KT_KA_PROTECT_POLICY_Q                       "The key was not protected: Group Policy.\n\n" \
        "Yes = load it UNPROTECTED\n" \
        "No = do not add it at all"
#define KT_KA_KITTYGEN_MISSING                       "KiTTY++ Key Generator (kittygen.exe) not found " \
        "next to kageant."
#define KT_KA_KITTYGEN_UNVERIFIED_Q                  "The kittygen.exe next to kageant has another version " \
        "than kageant. Cause: an update of one of the two, or a portable " \
        "copy mixed with an installed one.\n\n" \
        "Start it?"
/* kageant: a newer KiTTY++ release. kageant queries no network - it reads what
 * kitty.exe or the launcher stored - and "install" starts kitty.exe -update. */
#define KT_KA_MENU_UPDATE_FMT                        "&Update available: KiTTY++ %s%s - install..."
#define KT_KA_TIP_UPDATE_FMT                         "%.*s\r\nupdate %s available%s"
#define KT_KA_NOTICE_UPDATE                          "kageant: KiTTY++ update available"
#define KT_KA_NOTICE_UPDATE_TEXT_FMT                 "KiTTY++ %s%s is available.\nClick here to install it."
#define KT_KA_NOTICE_UPDATE_NOKITTY_FMT              "KiTTY++ %s%s is available."
#define KT_CAP_KA_UPDATER_UNVERIFIED                 "kageant - updater not verified"
#define KT_KA_UPDATER_NO_KITTY                       "The updater runs kitty.exe. There is no kitty.exe " \
        "next to this kageant."
#define KT_KA_UPDATER_UNVERIFIED_Q                   "The kitty.exe next to kageant could not be " \
        "verified as a genuine, matching KiTTY++ build - its " \
        "signature or version did not check out.\n\n" \
        "It may simply be a different version, or it may " \
        "have been replaced with something else.\n\n" \
        "Start it to run the update anyway?"
#define KT_KA_STOP_AGENT_Q                           "Stop the kageant agent?\n\n" \
        "Every loaded key is unloaded, and any program using " \
        "the agent (PuTTY sessions, ssh, WinSCP...) loses " \
        "access until kageant is started again."
#define KT_KA_OPENSSH_NO_PIPE                        "Cannot register as the Windows OpenSSH agent: " \
        "this kageant has no named-pipe listener."
#define KT_KA_OPENSSH_REGISTERED_FMT                 "kageant is now the Windows OpenSSH agent.\n\n" \
        "\"Include kageant.conf\" is in:\n%s\n\n" \
        "The file as it was before kageant's first change: %s.kageant.bak\n" \
        "Untick this item to remove the block again."
#define KT_KA_OPENSSH_REGISTERED_NEW_FMT             "kageant is now the Windows OpenSSH agent.\n\n" \
        "\"Include kageant.conf\" is in the new file:\n%s\n\n" \
        "Untick this item to remove the block again."
/* appended to the two texts above while known_hosts is not read: the
 * Settings dialog may be closed already, so the setting by label and page
 * (the label is KT_RC_KEYSETTINGS_KNOWNHOSTS: change both together) */
#define KT_KA_OPENSSH_KH_HINT                        "\n\nPattern destinations with ssh.exe need " \
        "\"Read the OpenSSH known_hosts file\" (Settings, Agent page)."
/* Settings OK with "Read the OpenSSH known_hosts file" newly
 * ticked: the file checked at once, one box (Help: the known_hosts
 * section of the manual). First line: one of MISSING / UNREADABLE / READ. */
#define KT_CAP_KA_KNOWNHOSTS                         "kageant - known_hosts"
#define KT_KA_KH_MISSING_FMT                         "%s\ndoes not exist yet.\n" \
        "ssh.exe creates it with the first host key it stores."
#define KT_KA_KH_UNREADABLE_FMT                      "Cannot read\n%s\n%s"
#define KT_KA_KH_READ_FMT                            "%s\nHost entries: %d."
/* after READ, when hashed entries are among them */
#define KT_KA_KH_HASHED_FMT                          "\n\nHashed: %d of them. A pattern destination " \
        "checked at each login never matches these servers."
/* after it, while the manual is there (the box then has Help) */
#define KT_KA_KH_HASHED_HELP                         " The Help button shows the fix."
/* after READ, when "fixed list" destinations exist: the box becomes Yes/No
 * (No the default) */
#define KT_KA_KH_RECOLLECT_Q_FMT                     "\n\nDestinations \"Fixed list: host keys known now\": %d.\n" \
        "Look up their host keys again, known_hosts included? " \
        "Keys found are added: those destinations then admit more servers."
#define KT_KA_KH_RECOLLECT_DONE_FMT                  "%d host key(s) added to %d destination(s)."
#define KT_KA_KH_RECOLLECT_NONE                      "No new host key found for the \"fixed list\" destinations."
#define KT_KA_OPENSSH_ON_FAILED_FMT                  "kageant is not the Windows OpenSSH agent:\n\n%s\n\n" \
        "~/.ssh/config was left as it was."
#define KT_KA_OPENSSH_OFF_FAILED_FMT                 "The kageant block could not be removed:\n\n%s\n\n" \
        "~/.ssh/config was left as it was. kageant is still set as its agent."
#define KT_KA_NOTICE_OPENSSH_FAILED                  "kageant: the Windows OpenSSH agent setup failed"
#define KT_KA_OPENSSH_ERR_NOPROFILE                  "No user profile folder (%USERPROFILE% is not set)"
#define KT_KA_OPENSSH_ERR_DIR                        "Could not create the folder"
#define KT_KA_OPENSSH_ERR_READ                       "Could not read"
#define KT_KA_OPENSSH_ERR_WRITE                      "Could not write"
#define KT_KA_OPENSSH_ERR_BACKUP                     "Could not back up"
#define KT_KA_OPENSSH_ERR_NOTTEXT_FMT                "%s is not a plain text file (saved as UTF-16?). " \
        "kageant changes plain text only: add the line " \
        "\"Include kageant.conf\" at its top by hand."
#define KT_KA_AUTOSTART_CONFLICT_FMT                 "Another SSH agent is already set to start at login:\n\n" \
        "    %s\n\n" \
        "If you add this kageant too, BOTH start at login and " \
        "only one wins (single-instance) - the other exits " \
        "without loading its keys, and which wins is a race.\n\n" \
        "Add this kageant to autostart anyway?\n\n" \
        "Choose No to leave autostart unchanged. To make THIS " \
        "kageant your login agent, disable the other one in " \
        "Settings > Apps > Startup (that stops it starting, for " \
        "both Run entries and Startup shortcuts) or delete its " \
        "Run-registry value / Startup shortcut."
#define KT_KA_AUTOSTART_PORTABLE_FMT                 "kageant will load your current %d key(s) at startup, added " \
        "encrypted (passphrase asked on first use).\n\n" \
        "The key list is saved to kitty.ini so it travels with this " \
        "portable install (keys inside the install folder are stored " \
        "relative to it; a key added from elsewhere prompts to be " \
        "copied in or referenced).\n\n" \
        "A login shortcut to this kageant was placed in your Startup " \
        "folder (no registry entry). It is machine-local and pinned " \
        "to the current path, so it does not follow the stick to " \
        "another machine or drive letter - disable this here to " \
        "remove it."
#define KT_KA_AUTOSTART_REGISTRY_FMT                 "kageant will load your current %d key(s) at login, added " \
        "encrypted (passphrase asked on first use).\n\n" \
        "An autostart entry was added (HKCU ...\\Run\\%s), so you can " \
        "remove any manual kageant Startup shortcut. Newly added keys " \
        "are remembered automatically while this stays enabled."
#define KT_KA_AUTOSTART_ON_FAILED_FMT                "kageant could not be set to start at login: %s.\n\n" \
        "Nothing was changed."
#define KT_KA_AUTOSTART_OFF_FAILED_FMT               "kageant's start at login could not be removed: %s.\n\n" \
        "It probably still starts at login."

/* kageant: the "Protect with Windows Hello" dialog (windows/pageant.c) */
#define KT_KA_HP_EXPLAIN_FMT                         "%s" \
        "The original is not changed and keeps working as it does today. " \
        "The protected copy is the same key with a random secret as its " \
        "passphrase: Windows Hello opens it here, %s and the printed " \
        "secret (shown once, next) is that passphrase itself - it opens " \
        "the key in any PuTTY tool.\r\n\r\n" \
        "Delete the original yourself once the copy works; \"Forget a " \
        "path\" drops it from this key's list."
#define KT_KA_HP_NO_PASSPHRASE                       "This key has NO passphrase. Keeping the original beside the " \
        "protected copy defeats the protection for whoever holds both " \
        "files.\r\n\r\n"
#define KT_KA_HP_EXPLAIN_POLICY_HELLOONLY_FMT        "%s" \
        "Original key file: unchanged.\r\n" \
        "Protected copy: same key, random secret as passphrase.\r\n\r\n" \
        "Policy KeyHelloOnly: enabled. Windows Hello on this computer " \
        "opens the copy. No recovery passphrase. No printout.\r\n" \
        "Windows Hello lost (new PC, re-enrolment, TPM reset): copy " \
        "cannot be opened.\r\n\r\n" \
        "Copy tested: delete the original. \"Forget a path\" removes it " \
        "from the key list."
#define KT_KA_HP_HELLO_ONLY_CLAUSE                   "NO recovery passphrase: lose Windows Hello here (new PC, " \
        "re-enrolment, TPM reset) and ONLY the printout opens it -"
#define KT_KA_HP_RECOVERY_CLAUSE                     "the recovery passphrase opens it anywhere,"
#define KT_KA_HP_SAVE_AS                             "Save the protected copy as"
#define KT_KA_HP_NEED_NAME                           "Name the protected copy."
#define KT_KA_HP_SAME_FILE                           "The protected copy must be a different file - " \
        "the original is never rewritten."
#define KT_KA_HP_EXISTS                              "That file already exists. Choose another name; " \
        "nothing is overwritten."
#define KT_KA_HP_NEED_SRCPASS                        "Enter the key's current passphrase."
#define KT_KA_HP_NEED_RECPASS                        "Enter a recovery passphrase - it is the only way " \
        "to open the key where Windows Hello cannot."
#define KT_KA_HP_RECPASS_MISMATCH                    "The recovery passphrases do not match."
#define KT_KA_HP_WRONG_SRCPASS                       "That is not this key's current passphrase."
/* shown by kageant and kittygen alike */
#define KT_HELLO_ONLY_WARN_Q                         "No recovery passphrase: if Windows Hello on this " \
        "computer is lost, ONLY the printed secret opens " \
        "this key. Store the printout. Continue?"

/* a named proxy not written into an export folder: the reason in the
 * skipped list (KT_BUNDLE_PROXY_SKIPPED_FMT), %s = Windows' reason */
#define KT_PROXY_NOT_WRITTEN_FMT                     "the file could not be written (%s)"
/* the Event Log: a launcher entry not updated after a session rename.
 * %s = the entry's file, %s = Windows' reason */
#define KT_SESSRENAME_LAUNCHER_NOT_WRITTEN_FMT        "Launcher entry %s not updated after the rename: %s"
/* kageant: the key list window - cells, columns, buttons (windows/pageant.c) */
#define KT_KAKEYS_COL_ALGORITHM                      "Algorithm"
#define KT_KAKEYS_COL_BITS                           "Bits"
#define KT_KAKEYS_COL_FINGERPRINT                    "Fingerprint"
#define KT_KAKEYS_COL_STATE                          "State"
#define KT_KAKEYS_COL_LIFETIME                       "Lifetime"
/* the time left until an unlocked key re-encrypts (idle time). A key set to
 * re-encrypt immediately: KT_KAKEYS_REENC_AFTER_USE */
#define KT_KAKEYS_COL_REENCRYPT                      "Re-encrypt in"
#define KT_KAKEYS_REENC_AFTER_USE                    "after use"
#define KT_KAKEYS_COL_PROTECTION                     "Protection"
#define KT_KAKEYS_COL_CONFIRM                        "Confirm"
#define KT_KAKEYS_COL_CERTIFICATE                    "Certificate"
#define KT_KAKEYS_COL_COMMENT                        "Comment"
/* the forwarded keys (kitty_agentfwd.c): the column, shown only while a
 * forwarding target is set, the cache line under the list, the mark of a
 * target without an answer */
#define KT_KAKEYS_COL_HELDBY                         "Held by"
#define KT_KAKEYS_HELDBY_FMT                         "%s (%s)"
#define KT_KAKEYS_FWD_ASOF_FMT                       "Forwarded keys as of %s"
#define KT_KAKEYS_FWD_NOANSWER                       "(no answer)"
/* Remove on forwarded rows: the key goes at the agent holding it (the Held
 * by cell) */
#define KT_KAKEYS_REMOVE_FWD_ONE_Q_FMT               "Remove the selected key from %s?"
#define KT_KAKEYS_REMOVE_FWD_MANY_Q_FMT              "Remove the %d selected keys? Keys another agent holds are removed there."
/* Key details of a forwarded key, its State line: the Held by cell */
#define KT_KAKEYS_DETAIL_HELDBY_FMT                  "Held by: %s"
/* the key list's right-click menu (moved there from the tray menu) */
#define KT_KAKEYS_MENU_REMOVE_ALL                    "&Remove All Keys"
#define KT_KAKEYS_MENU_REENCRYPT_ALL                 "R&e-encrypt All Keys"
#define KT_KAKEYS_STATE_LOCKED                       "locked"
#define KT_KAKEYS_STATE_ENCRYPTED                    "encrypted"
#define KT_KAKEYS_STATE_REENCRYPTABLE                "re-encryptable"
#define KT_KAKEYS_STATE_LOADED                       "loaded"
#define KT_KAKEYS_STATE_MISMATCH                     "mismatch"
#define KT_KAKEYS_STATE_UNVERIFIED                   "unverified"
#define KT_KAKEYS_STATE_FAILED                       "failed"
#define KT_KAKEYS_STATE_MISSING                      "missing"
/* after the state of a key with destination rules (and of every key while
 * the rule file is damaged) */
#define KT_KAKEYS_STATE_RESTRICTED_SUFFIX            ", restricted"
/* Key details' "Destinations:" list: the first line (the count), then one
 * line per destination (kar_store_dest_lines: the host, then these parts) */
#define KT_KAKEYS_DEST_ANY                           "any - the key is not restricted"
#define KT_KAKEYS_DEST_COUNT1                        "1 destination - the key signs a login to this server only"
#define KT_KAKEYS_DEST_COUNT_FMT                     "%d destinations - the key signs a login to these servers only"
#define KT_KAKEYS_DEST_USER_FMT                      "  user %s"
#define KT_KAKEYS_DEST_VIA_FMT                       "  via %s"
#define KT_KAKEYS_DEST_FORWARDING                    "  forwarding"
/* a destination whose host name is a pattern: how it is matched */
#define KT_KAKEYS_DEST_MATCH_NOW                     "  fixed list"
#define KT_KAKEYS_DEST_MATCH_LATER                   "  checked at each login"
/* the dropped "Host CA only" choice, still read from an older rule file */
#define KT_KAKEYS_DEST_MATCH_DROPPED                 "  Host CA only: no longer offered, matches no server"
/* every server of a CA of the CA store: %s = the CA's name, its Valid
 * hosts expression as the CA store holds it now */
#define KT_KAKEYS_DEST_CA_FMT                        "CA: %s (Valid hosts: %s)"
#define KT_KAKEYS_DEST_CA_MISSING_FMT                "CA: %s (not in the CA store: matches no server)"
/* after either: the destination ignores the port of a client that sends
 * none (KAR_HOP_IGNORE_PORT) */
#define KT_KAKEYS_DEST_CA_PORT_IGNORED               ", port ignored for clients that send none"
#define KT_KAKEYS_DEST_DAMAGED                       "unknown: the rule file is damaged"
#define KT_KAKEYS_ALG_NOT_LOADED                     "(not loaded)"
#define KT_KAKEYS_LIFETIME_UNLIMITED                 "unlimited"
#define KT_KAKEYS_CONFIRM_HELLO                      "Hello"
#define KT_KAKEYS_CONFIRM_REQUIRED                   "required"
#define KT_KAKEYS_BTN_DECRYPT                        "&Decrypt"
#define KT_KAKEYS_BTN_REENCRYPT                      "Re-e&ncrypt"
#define KT_KAKEYS_INI_STATUS_FMT                     "Settings file (kitty.ini mode): %s"
#define KT_KAKEYS_REMOVE_ONE_Q                       "Remove the selected key from the agent?\n\n" \
        "It will also stop being loaded at startup."
#define KT_KAKEYS_REMOVE_MANY_Q_FMT                  "Remove the %d selected keys from the agent?\n\n" \
        "They will also stop being loaded at startup."

/* kageant: a key's OpenSSH certificates (kitty/kitty_certinfo.c): the key
 * list's Certificate column and Status in Key details. %s = the date in the
 * Windows short format. Several certificates: the most urgent one, then
 * KT_KACERT_MORE_FMT with the number of the others. */
#define KT_KACERT_VALID                              "certificate"
#define KT_KACERT_VALID_N_FMT                        "%u certificates"
#define KT_KACERT_EXPIRES_DAYS_FMT                   "expires in %d days"
#define KT_KACERT_EXPIRES_1DAY                       "expires in 1 day"
#define KT_KACERT_EXPIRES_TODAY                      "expires today"
#define KT_KACERT_EXPIRED_FMT                        "EXPIRED since %s"
#define KT_KACERT_NOT_YET_FMT                        "valid from %s"
#define KT_KACERT_MORE_FMT                           "%s (+%u)"
/* Key details' Certificates list: a head line per certificate ("of" with
 * two or more), then its lines. Valid: %s = the date and time. */
#define KT_KACERT_DETAIL_HEAD_FMT                    "Certificate %u of %u"
#define KT_KACERT_DETAIL_CA                          "  CA:"
#define KT_KACERT_DETAIL_PRINCIPALS                  "  Principals:"
#define KT_KACERT_DETAIL_VALID                       "  Valid:"
#define KT_KACERT_DETAIL_STATUS                      "  Status:"
#define KT_KACERT_DETAIL_CRITICAL                    "  Critical options:"
#define KT_KACERT_VALID_RANGE_FMT                    "%s to %s"
#define KT_KACERT_VALID_FROM_FMT                     "from %s"
#define KT_KACERT_VALID_UNTIL_FMT                    "until %s"
#define KT_KACERT_VALID_ALWAYS                       "always"
#define KT_KACERT_STATUS_VALID                       "valid"
#define KT_KACERT_NONE                               "none"

/* kageant: a certificate's validity notices (windows/pageant.c), once per
 * certificate and state. The first %s = the key's comment (or
 * KT_KA_UNNAMED_KEY), the second the date in the Windows short format. */
#define KT_KACERT_NOTICE_SOON                        "Certificate expires soon"
#define KT_KACERT_NOTICE_EXPIRED                     "Certificate expired"
#define KT_KACERT_NOTICE_NOT_YET                     "Certificate not yet valid"
#define KT_KACERT_NOTICE_SOON_FMT                    "%s: its certificate expires on %s (in %d days). Renew it with your CA."
#define KT_KACERT_NOTICE_SOON_1DAY_FMT               "%s: its certificate expires on %s (in 1 day). Renew it with your CA."
#define KT_KACERT_NOTICE_TODAY_FMT                   "%s: its certificate expires on %s (today). Renew it with your CA."
#define KT_KACERT_NOTICE_EXPIRED_FMT                 "%s: its certificate EXPIRED on %s. Servers that trust the CA refuse it. Renew it with your CA."
#define KT_KACERT_NOTICE_NOT_YET_FMT                 "%s: its certificate is valid from %s on. Servers that trust the CA refuse it until then."

/* kageant: the key details dialog (windows/pageant.c, kitty_pageant.c) */
#define KT_KAKEYS_LIFETIME_NOT_LOADED                "not loaded"
#define KT_KAKEYS_LIFETIME_SET_FMT                   "set to %s - %s remaining"
#define KT_KAKEYS_LIFETIME_EXPIRED                   "expired - key removed"
#define KT_KAKEYS_AUTOENC_ENFORCED_FMT               "Enforced by the agent setting: %s"
#define KT_KAKEYS_AUTOENC_DEFAULT_FMT                "blank = the agent default (%s)"
#define KT_KAKEYS_AUTOENC_OFF                        "blank = off (no agent default)"
#define KT_KAKEYS_DETAIL_ENCRYPTED                   "encrypted - the passphrase is asked for at " \
        "first use"
#define KT_KAKEYS_DETAIL_REENCRYPTABLE               "loaded, and the key file it came from is " \
        "encrypted"
#define KT_KAKEYS_DETAIL_MISSING                     "not loaded - the key file is not reachable " \
        "(absent media, or a path that no longer exists)"
#define KT_KAKEYS_DETAIL_FAILED                      "not loaded - the file is present but would not " \
        "load"
#define KT_KAKEYS_DETAIL_MISMATCH                    "NOT loaded - the file at this path is not the key " \
        "recorded for it. Either you replaced it, or " \
        "something else did. If you replaced it, use " \
        "\"Accept this key\" below; until then it stays " \
        "refused at every start and every re-plug."
#define KT_KAKEYS_DETAIL_UNVERIFIED                  "NOT loaded - no fingerprint is on record for this " \
        "path, so the file cannot be checked. If this is " \
        "your key, use \"Accept this key\" below; until " \
        "then it stays refused at every start and every " \
        "re-plug."
#define KT_KAKEYS_DETAIL_LOADED                      "loaded and ready to use"
#define KT_KAKEYS_FP_SHA256                          "SHA-256:  "
#define KT_KAKEYS_FP_MD5                             "MD5:  "
#define KT_KAKEYS_FP_SHA256_CERT                     "SHA-256 incl. certificate:  "
#define KT_KAKEYS_FP_MD5_CERT                        "MD5 incl. certificate:  "
#define KT_KAKEYS_FP_RECORDED                        "recorded at last save:  "
#define KT_KAKEYS_FP_NONE                            "(none)"
#define KT_KAKEYS_PATHS_UNKNOWN                      "not known - this key was added by another " \
        "program, or by a build that did not record " \
        "it"
#define KT_KAKEYS_FILE_HELLO                         "Windows Hello protected"
#define KT_KAKEYS_FILE_PASSPHRASE                    "passphrase"
#define KT_KAKEYS_FILE_UNPROTECTED                   "UNPROTECTED - no passphrase"
/* the key list's Protection column */
#define KT_KAKEYS_PROT_HELLO                         "Windows Hello"
#define KT_KAKEYS_PROT_PASSPHRASE                    "passphrase"
#define KT_KAKEYS_PROT_NONE                          "UNPROTECTED"
#define KT_KAKEYS_PROT_NOFILE                        "-"
#define KT_KAKEYS_PROT_SK                            "security key"
#define KT_KAKEYS_PROT_SK_PASS                       "security key, passphrase"
#define KT_KAKEYS_PROT_SK_HELLO                      "security key, Windows Hello"
#define KT_KA_PATH_NOT_REACHABLE                     "   (not reachable right now)"
#define KT_KAKEYS_CONFIRM_NO                         "no"
#define KT_KAKEYS_CONFIRM_ASK                        "ask before each use"
#define KT_KAKEYS_CONFIRM_ASK_HELLO                  "ask with Windows Hello"
#define KT_KAKEYS_CANNOT_READ_FILE                   "The key file cannot be read right now, so there is " \
        "nothing to accept. Check the file is reachable and " \
        "try again."
#define KT_KAKEYS_ACCEPT_Q_FMT                       "Accept the key that is in this file NOW, and remember it?\n\n" \
        "    %s\n\n" \
        "Recorded before:  %s\n" \
        "In the file now:  %s\n\n" \
        "Only do this if YOU replaced the key. Accepting means this " \
        "file is loaded now and trusted at every future start."
#define KT_KAKEYS_ACCEPT_UNVERIFIED_Q_FMT            "Accept the key that is in this file and remember it?\n\n" \
        "    %s\n\n" \
        "In the file:  %s\n\n" \
        "No fingerprint was on record for this path. Only do this if " \
        "this is your key. Accepting means this file is loaded now " \
        "and trusted at every future start."
#define KT_KAKEYS_ACCEPT_HELLO_Q                     "Accept this key file and trust it " \
        "from now on?"
#define KT_KAKEYS_ACCEPT_HELLO_FAILED                "The Windows Hello check did not verify, so the " \
        "key was NOT accepted and nothing was changed."
#define KT_KAKEYS_ACCEPT_LOAD_FAILED                 "The key could not be loaded, so nothing was " \
        "changed and the entry stays refused."
#define KT_KAKEYS_PROTECTED_FMT                      "Protected copy written:\n\n    %s\n    %s.hello\n\n%s\n\n" \
        "The original stays where it is:\n\n    %s"
#define KT_KAKEYS_STARTUP_REPLACED                   "The startup list now names the protected " \
        "copy instead of the original."
#define KT_KAKEYS_STARTUP_UNCHANGED                  "The startup list was not changed."
#define KT_KAKEYS_FORGET_Q_FMT                       "Forget this path (%d of %d)?\n\n    %s\n\n%s" \
        "The startup list stops naming this file. The file " \
        "itself is not touched."
#define KT_KAKEYS_FORGET_ONLY_ENTRY                  "THIS IS THE KEY'S ONLY STARTUP ENTRY. Forgetting it " \
        "means the key is no longer loaded at startup (it " \
        "stays loaded now). To take the key out of the agent " \
        "use Remove instead.\n\n"
#define KT_KAKEYS_FORGET_OTHERS                      "The key stays loaded and its other paths stay.\n\n"
#define KT_KAKEYS_LOCATE_TITLE                       "Locate the key file"
#define KT_KAKEYS_LOCATE_DIFFERENT                   "That file holds a DIFFERENT key, not the one recorded " \
        "for this entry - nothing was changed. Add Key loads " \
        "it as a new key; this button only re-points the entry " \
        "at its own key."
#define KT_KAKEYS_LOCATE_UNLOADABLE                  "No key could be loaded from that file, so nothing " \
        "was changed."

/* kageant: the agent log window (windows/pageant.c) */
#define KT_KALOG_COL_TIME                            "Time"
#define KT_KALOG_COL_EVENT                           "Event"
#define KT_KALOG_COL_RESULT                          "Result"
#define KT_KALOG_COL_KEY                             KT_HOST_KEYS_KEY  /* "Key" - the same word as the host-keys column */
#define KT_KALOG_COL_REQUESTER                       "Requester"
#define KT_KALOG_NO_PATH                             "(no log path resolved)"
#define KT_KALOG_VERIFY_BUSY                         "Checking the chain..."
#define KT_KALOG_ALL_APPS                            "(all apps)"
#define KT_KALOG_FP_REFUSED_NOTE                     "   (key refused: the file is not the key " \
        "recorded for it - fingerprint mismatch)"

/* kageant: the settings dialog (windows/pageant.c) */
#define KT_KASET_TAB_AGENT                           "Agent"
#define KT_KASET_TAB_SECURITY                        KT_SECURITY_SECURITY  /* "Security" */
#define KT_KASET_TAB_MEDIA                           "Removable media"
#define KT_KASET_TAB_LOG                             "Log"
#define KT_KASET_TAB_CLIENTS                         "Clients"
/* the Clients page: "Pipe clients" (kageant_pipeclients_get) and the
 * programs refused since kageant started */
#define KT_KAC_MODE_ALL                              "All programs"
#define KT_KAC_MODE_TRUSTED                          "KiTTY++ programs and trusted programs only"
#define KT_KAC_BY_POLICY                             "Set by the administrator's policy."
/* Windows XP: no GetNamedPipeClientProcessId, so no client can be judged */
#define KT_KAC_XP_NA                                 "Windows XP does not report the program of a pipe client: \"KiTTY++ programs and trusted programs only\" needs Windows Vista or later."
#define KT_KAC_XP_REFUSED                            "\"KiTTY++ programs and trusted programs only\" needs Windows Vista or later: Windows XP does not report the program of a pipe client."
#define KT_KAC_COL_PROGRAM                           "Program"
#define KT_KAC_COL_SIGNER                            "Signer"
#define KT_KAC_COL_TIME                              "Time"
#define KT_KAC_SIGNER_NONE                           "(unsigned)"
#define KT_KAC_SIGNER_CANNOT                         "(not judged by this Windows)"
#define KT_KAC_SIGNER_MODIFIED                       "(broken signature)"
#define KT_KAC_PROGRAM_UNKNOWN_FMT                   "(pid %lu, program not readable)"
#define KT_CAP_KA_PIPECLIENTS                        "kageant - pipe clients"
/* kageant settings: the elevated copy refused by the self-start check */
#define KT_KAC_SELFSTART_REFUSED                     "Nothing changed: elevated start refused by the self-start check (event 900)"
#define KT_KAC_Q_TRUSTED                             "Serve only KiTTY++ programs and trusted programs on kageant's pipes, for all users of this PC?\n\n" \
        "Every other program is refused: Windows' ssh.exe and ssh-add, git, WinSCP, FileZilla, scripts and the WSL relay " \
        "need an entry with the role client first. Windows' own ssh.exe has no signature Windows can read here: its " \
        "entry is its SHA256, and each Windows update of OpenSSH needs a new one."
#define KT_KAC_Q_ALL                                 "Serve every program on kageant's pipes, for all users of this PC?"
/* the notice of a refused pipe client: once per program per run */
#define KT_KA_PIPECLIENT_TITLE                       "kageant: pipe client refused"
#define KT_KA_PIPECLIENT_FMT                         "%s was refused: kageant serves KiTTY++ programs and trusted programs only. Click: Settings > Clients, Trust... on its row."
/* the notice on Windows XP with "trusted" set: once per run */
#define KT_KA_PIPECLIENT_XP_TITLE                    "kageant: pipe clients"
#define KT_KA_PIPECLIENT_XP                          "\"KiTTY++ programs and trusted programs only\" is set, but Windows XP does not report the program of a pipe client. kageant serves every program."
#define KT_KA_PIPECLIENT_UNKNOWN_FMT                "A program (pid %lu) was refused: kageant serves KiTTY++ programs and trusted programs only, and this program's file could not be read."
/* the Forwarding page (kitty_agentfwd.c) */
#define KT_KASET_TAB_FORWARDING                      "Forwarding"
#define KT_KAF_COL_TARGET                            "Target"
#define KT_KAF_COL_HELDBY                            "Held by"
#define KT_KAF_COL_SIGNER                            KT_KAC_COL_SIGNER  /* "Signer" */
#define KT_KAF_WINDOW_ROW                            "\"Pageant\" window"
#define KT_KAF_HELD_NONE                             "(none)"
#define KT_KAF_HELD_UNTRUSTED                        "(not trusted)"
/* the target is kageant's own window or pipe: never forwarded to */
#define KT_KAF_HELD_SELF                             "kageant (not forwarded)"
#define KT_KAF_HELD_UNKNOWN                          "(program not readable)"
#define KT_KAF_XP_NA                                 "Forwarding needs Windows Vista or later: Windows XP does not report the program holding a pipe."
#define KT_CAP_KA_FORWARDING                         "kageant - forwarding"
#define KT_KAF_Q_ANY                                 "Forward to any program holding a forwarding target, for all users of this PC?\n\n" \
        "kageant then also forwards to programs that are neither KiTTY++ programs nor trusted agents. Each such request writes a warning to the agent log."
#define KT_KAF_Q_TRUSTED                             "Forward only to KiTTY++ programs and trusted agents, for all users of this PC?"
#define KT_KAF_PIPE_INVALID                          "Not a pipe name: letters, digits, '.', '_' and '-', up to 200."
#define KT_KAF_PIPE_ABSENT                           "No such pipe now: %s. Add anyway?"
#define KT_KAF_DUPLICATE                             "This target is in the list already."
#define KT_KAF_FULL_FMT                              "The list holds %d targets at most."
/* the notice of a refused forwarding target: once per target and program
 * per run */
/* the confirmation and the key-use notice of a forwarded key: the program
 * and the target holding it */
#define KT_KA_HELD_BY_FMT                            "Held by: %s (%s)"
#define KT_KA_DECRYPT_TITLE                          "kageant: decrypting key"
#define KT_KA_DECRYPT_FILE_FMT                       "%s: decryption of the PPK 3 key file running. The key is added at the end."
#define KT_KA_DECRYPT_KEY_FMT                        "\"%s\": decryption running. Requests for this key wait until it ends."
#define KT_KA_FWDTARGET_TITLE                        "kageant: forwarding target refused"
#define KT_KA_FWDTARGET_FMT                          "%s holds %s but is not a trusted agent: kageant forwards nothing to it. Click: Settings > Forwarding, Trust... on its row."
#define KT_KASET_RETRY_NEVER                         KT_SESSION_NEVER  /* "Never" */
#define KT_KASET_RETRY_DRIVE                         "From the stored path"
#define KT_KASET_RETRY_ANYDRIVE                      "From any drive letter"
#define KT_KASET_WINLOCK_KEEP                        KT_CFG_CLIP_NO_ACTION  /* "No action" */
#define KT_KASET_WINLOCK_LOCK                        "Lock the agent"
#define KT_KASET_WINLOCK_REENCRYPT                   "Re-encrypt the keys"
#define KT_KASET_AUTOENC_OFF                         KT_SCRIPTING_OFF  /* "Off" */
#define KT_KASET_AUTOENC_DEFAULT                     "Keys without their own timeout"
#define KT_KASET_AUTOENC_ENFORCED                    "All keys"
#define KT_KASET_HELLO_UNAVAILABLE                   "Confirm key use with Windows Hello " \
        "(not set up on this system)"
#define KT_KASET_LOG_DEFAULT_FMT                     "Default: %s"
#define KT_KASET_THEME_SYSTEM                        "Follow the system"
#define KT_KASET_THEME_LIGHT                         "Always light"
#define KT_KASET_THEME_DARK                          "Always dark"
#define KT_KASET_THEME_UNAVAILABLE                   "This Windows has no dark mode for desktop " \
        "windows; the light theme is the only one."
/* the dialog's top line under readonly=yes */
#define KT_KASET_READONLY                            "Read-only (readonly=yes): changes apply until kageant exits."
#define KT_KASET_READONLY_POLICY                     "Read-only (set by your administrator): changes apply until kageant exits."
#define KT_KASET_POLICY_HELD                         "Some settings are set by your administrator."

/* kageant: notices and prompts raised by the agent core (kitty/kitty_pageant.c) */
#define KT_KA_WHO_PROGRAM_FMT                        " a program (pid %lu)"
#define KT_KA_HELD_BACK_ONE_FMT                      "Something%s just asked for your keys, and one of them is NOT " \
        "loaded: the file is not the key recorded for it. If that login " \
        "fails, this is why. Click to see it."
#define KT_KA_HELD_BACK_MANY_FMT                     "Something%s just asked for your keys, and %d of them are NOT " \
        "loaded: the files are not the keys recorded for them. If a login " \
        "fails, this is why. Click to see them."
#define KT_KA_HELD_BACK_UNVERIFIED_ONE_FMT           "Something%s just asked for your keys, and one of them is NOT " \
        "loaded: it has no fingerprint on record. If that login fails, " \
        "this is why. Click to see it."
#define KT_KA_HELD_BACK_UNVERIFIED_MANY_FMT          "Something%s just asked for your keys, and %d of them are NOT " \
        "loaded: they have no fingerprint on record. If a login fails, " \
        "this is why. Click to see them."
#define KT_KA_VERIFY_MISMATCH_ONE                    "A key file was NOT loaded: it is not the key recorded for " \
        "that path. Click to see which - its State in the key list " \
        "reads \"mismatch\"."
#define KT_KA_VERIFY_MISMATCH_MANY_FMT               "%d key files were NOT loaded: they are not the keys recorded " \
        "for those paths. Click to see which - their State in the key " \
        "list reads \"mismatch\"."
#define KT_KA_VERIFY_UNVERIFIED_ONE                  "A startup key was NOT loaded: it has no fingerprint on " \
        "record, so its file could not be checked. Click to see " \
        "which - its State in the key list reads \"unverified\"."
/* kageant_note_key_arrival: startup keys back on a drive. %s is the drive
 * ("E:\"); the _NODRIVE forms when the keys came from more than one, or
 * from a share */
#define KT_KA_ARRIVED_ONE_FMT                        "1 key from %s is loaded and can sign. Click to open the key list."
#define KT_KA_ARRIVED_ONE_NODRIVE                    "1 key is loaded and can sign. Click to open the key list."
#define KT_KA_ARRIVED_MANY_FMT                       "%d keys from %s are loaded and can sign. Click to open the key list."
#define KT_KA_ARRIVED_MANY_NODRIVE_FMT               "%d keys are loaded and can sign. Click to open the key list."
#define KT_KA_VERIFY_UNVERIFIED_MANY_FMT             "%d startup keys were NOT loaded: they have no fingerprints " \
        "on record, so their files could not be checked. Click to " \
        "see which - their State in the key list reads " \
        "\"unverified\"."
#define KT_KA_RETRY_NOTHING                          "No key is waiting to be loaded. Every " \
        "remembered key is either loaded already or " \
        "not in the startup list."
#define KT_KA_RETRY_LOADED_FMT                       "%d key%s loaded. "
#define KT_KA_RETRY_REFUSED_FMT                      "%d refused: the file is not the key recorded for that " \
        "path. "
#define KT_KA_RETRY_UNVERIFIED_FMT                   "%d NOT loaded - no fingerprint on record. "
#define KT_KA_RETRY_ABSENT_FMT                       "%d still not there. "
#define KT_KA_RETRY_BROKEN_FMT                       "%d could not be read as a key. "
#define KT_KA_RETRY_CLICK                            "Click to see which."
#define KT_KA_PORTABLE_KEY_Q_FMT                     "This key is outside the portable install folder:\n\n" \
        "    %s\n\n" \
        "Copy it into the portable keys folder so it travels with this " \
        "install, or reference it where it is (it will then load only on " \
        "this machine)?%s\n\n" \
        "Yes = Copy into %s\\keys\n" \
        "No = Reference where it is\n" \
        "Cancel = Do not add it to the startup list"
#define KT_KA_PORTABLE_KEY_NOPASS_WARN               "\n\nWARNING: this key has no passphrase - copying it onto " \
        "portable media lets anyone holding the media use it."
#define KT_KA_PORTABLE_COPY_FAILED_FMT               "Could not copy the key into the portable " \
        "folder: %s\n%s\n\nIt will be referenced at its current location " \
        "instead."
#define KT_KA_AUTOSTART_RUN_DESC_FMT                 "%s  ->  %s\n(%s\\...\\CurrentVersion\\Run)"
#define KT_KA_AUTOSTART_SHORTCUT_DESC_FMT            "%s  ->  %s\n(%s Startup folder)"
#define KT_KA_AUTOSTART_ALL_USERS                    "all-users"
#define KT_KA_AUTOSTART_YOUR                         "your"
#define KT_KA_STARTUP_MISSING_RETRY_FMT              "%d startup key%s not reachable right now. They will be " \
        "loaded as soon as the drive they are on is back."
#define KT_KA_STARTUP_MISSING_FMT                    "%d startup key%s could not be found and %s skipped."
#define KT_KA_BY_PROGRAM_PID_FMT                     " by %s (pid %lu)"
#define KT_KA_BY_PID_FMT                             " by pid %lu"
#define KT_KA_BY_WMCD                                " by a program using window messages (not identifiable)"
#define KT_KA_ALL_KEYS_REMOVED_FMT                   "All keys were removed from the agent%s."
#define KT_KA_KEY_ADDED_TEXT                         "A key was added to the agent"
#define KT_KA_KEY_REMOVED_TEXT                       "A key was removed from the agent"
/* kageant: the SSH-2 key list a program received was empty, every key left
 * out by its destination rules (kageant_do_nokey). First line: the program
 * (its file name, KT_KA_NOKEY_PROGRAM* when not known) and the server of the
 * connection as the confirmation shows it ("web01 (SHA256:...)"). Second
 * line: the reason, one per kar_nokey_reason token. */
#define KT_KA_NOKEY_FMT                              "%s got no key for %s."
#define KT_KA_NOKEY_NOSERVER_FMT                     "%s got no key."
#define KT_KA_NOKEY_PROGRAM_PID_FMT                  "A program (pid %lu)"
#define KT_KA_NOKEY_PROGRAM                          "A program"
#define KT_KA_NOKEY_WHY_DESTINATION                  "Every key kageant holds is restricted to other servers."
#define KT_KA_NOKEY_WHY_FORWARDED                    "No key kageant holds may be used through this forwarded connection."
#define KT_KA_NOKEY_WHY_BIND_FAILED                  "Every key kageant holds is restricted. The server was not verified: its session-bind was refused."
#define KT_KA_NOKEY_WHY_DAMAGED                      "The rule file of kageant is damaged. No key is offered to a server until new rules are saved in Key details, Restrict..."
#define KT_KA_NO_COMMENT                             "(no comment)"
#define KT_KA_UNNAMED_KEY                            "(unnamed key)"
#define KT_KA_HELLO_ALLOW_USE_FMT                    "Allow this use of the SSH key \"%s\"?"
/* the same with the destination lines below it (KT_KA_DEST_*) */
#define KT_KA_HELLO_ALLOW_USE_DEST_FMT               "Allow this use of the SSH key \"%s\"?\n%s"
#define KT_KA_USE_DENIED_UNAVAILABLE                 "A key use was denied: it requires a Windows Hello check, " \
        "and Hello is not available in this session (no Hello " \
        "credential, policy, or a remote desktop). The request was " \
        "REFUSED - it is never downgraded to a plain click."
#define KT_KA_USE_DENIED_ERROR                       "A key use was denied: the Windows Hello check could not " \
        "be carried out."
#define KT_KA_CONFIRM_USE_FMT                        "A remote session is requesting to authenticate with the SSH key:" \
        "\n\n    %s\n\n" \
        "Yes - allow this one use.\n" \
        "No - deny this one use.\n" \
        "Cancel - deny this AND stop asking: all further requests are " \
        "denied silently until you open the kageant key list."
/* kageant's confirmation: the server a key is used for, from the client's
 * verified session-bind; %s = "web01 (SHA256:...)", or the fingerprint
 * alone when no host name is found. Under the key in the box. */
#define KT_KA_DEST_LINE_FMT                          "Destination: %s"
#define KT_KA_DEST_VIA_FMT                           "Forwarded via: %s"
/* after the host name a client sent (session-bind-host-v00@kapper.net), in
 * the agent log's dest= / fwd= and on the lines above: the client's word,
 * not verified */
#define KT_KA_DEST_CLIENT_MARK                       " (client)"
/* after a host name read from OpenSSH's known_hosts (kageant reads the
 * file only with its known_hosts setting on) */
#define KT_KA_DEST_KH_MARK                           " (known_hosts)"
/* a CA destination in the agent log's rule= and restrict= */
#define KT_KA_RULE_CA_FMT                            "CA: %s"

/* kageant's destination rules (kitty_kageant_rules.c, the rule editor in
 * windows/pageant.c, the host lookup in kitty_kageant_dest.c) */
#define KT_KARULES_SRC_STORE                         "KiTTY++ host-key store"
#define KT_KARULES_SRC_KNOWN_HOSTS                   "known_hosts"
#define KT_KARULES_SRC_KNOWN_HOSTS_CA                "known_hosts, @cert-authority"
#define KT_KARULES_SRC_CA_FMT                        "CA store: %s"
/* why the rule file is damaged: %s = its path first */
#define KT_KARULES_DMG_READ_FMT                      "%s cannot be read: %s"
#define KT_KARULES_DMG_FORMAT_FMT                    "%s is not a kageant rule file"
#define KT_KARULES_DMG_DECRYPT_FMT                   "%s cannot be decrypted for this Windows account: %s"
#define KT_KARULES_DMG_CONTENT_FMT                   "%s is damaged (%s)"
#define KT_KARULES_ERR_READONLY                      "Not saved: readonly=yes in kitty.ini. " \
        "The rules apply until kageant stops."
#define KT_KARULES_ERR_READONLY_POLICY               "Not saved: the settings store is read-only " \
        "(set by your administrator). The rules apply until kageant stops."
#define KT_KARULES_ERR_NOPLACE                       "Not saved: no folder for the rule file (APPDATA not set)."
#define KT_KARULES_ERR_DPAPI_FMT                     "Not saved: the rules cannot be encrypted for this Windows account: %s"
#define KT_KARULES_ERR_WRITE_FMT                     "Not saved: %s: %s"
#define KT_KARULES_ERR_ASIDE_FMT                     "Not saved: the damaged rule file %s cannot be moved to %s: %s"
#define KT_KARULES_ERR_DAMAGED                       "Not saved: the rule file is damaged. " \
        "New rules are saved in Key details, Restrict..."
#define KT_KARULES_NOTICE_NOT_SAVED                  "kageant: destination rules not saved"
#define KT_KARULES_NOTICE_DAMAGED                    "kageant: rule file damaged"
#define KT_KARULES_DAMAGED_NOTICE_FMT                "%s\nNo key signs for a program until new rules are saved " \
        "in Key details, Restrict..."
/* the editor's tree: a key ("comment  SHA256:...", the third %s the
 * not-loaded mark), a destination, a destination's attributes */
#define KT_KARULES_TREE_KEY_FMT                      "%s  %s%s"
#define KT_KARULES_TREE_NOT_LOADED                   "  (not loaded)"
#define KT_KARULES_TREE_NEW_DEST                     "(new destination)"
#define KT_KARULES_ATTR_USER_FMT                     "User: %s"
#define KT_KARULES_ATTR_VIA_FMT                      "Via: %s"
#define KT_KARULES_ATTR_FORWARD                      "Forwarding: allowed"
/* the tree row and the droplist of a destination whose host is a pattern */
#define KT_KARULES_ATTR_MATCH_FMT                    "Pattern: %s"
#define KT_KARULES_MATCH_NOW                         "Fixed list: host keys known now"
#define KT_KARULES_MATCH_LATER                       "Checked at each login: any matching host"
#define KT_KARULES_MATCH_WARN                        "A program running as this Windows user that writes the host-key store, " \
        "or known_hosts while kageant reads it, can widen this rule."
#define KT_KARULES_KEYS_LATER                        "Matched at login: a server passes when its host key is stored under a name the pattern covers."
/* a destination of a rule file that still holds the dropped "Host CA
 * only" choice: its tree row, and the status line that keeps OK from
 * saving it */
#define KT_KARULES_MATCH_DROPPED_ROW                 "Pattern: Host CA only - no longer offered, matches no server"
#define KT_KARULES_DROPPED_FIX                       "\"Host CA only\" is no longer offered: this destination matches no server. " \
        "Pick a pattern choice, or remove it and add \"All servers of a host CA\"."
/* "Add destination": its two kinds (a menu under the button) */
#define KT_KARULES_KIND_HOST                         "&Server or pattern"
#define KT_KARULES_KIND_CA                           "All servers of a host &CA"
/* a destination of the second kind: the CA picked from the CA store */
#define KT_KARULES_CA_WARN                           "A program running as this Windows user that edits the CA store can widen this rule."
#define KT_KARULES_CA_NONE                           "No CA in the KiTTY++ CA store. Add one in the configuration box: " \
        "Application > Security > Certificate Authorities."
#define KT_KARULES_CA_PICK                           "Pick a CA of the KiTTY++ CA store."
#define KT_KARULES_CA_VALID_FMT                      "Valid hosts: %s"
#define KT_KARULES_CA_SRC_FMT                        "CA store: %s"
#define KT_KARULES_CA_KEYS_LATER                     "Matched at login against the CA store: a host certificate from this CA, valid now, " \
        "with a name Valid hosts admits. A port condition needs the client's port."
#define KT_KARULES_CA_GONE_FMT                       "No CA %s in the CA store: this destination matches no server."
/* a rule's origin (the tree, Key details): a program over the pipe
 * (ssh-add -h) - its path and the time -, the editor, or a rule file
 * older than the record */
#define KT_KARULES_ORIGIN_PROGRAM_FMT                "Set by %s, %s (host keys looked up by that program)"
#define KT_KARULES_ORIGIN_NO_PATH                    "an unknown program"
#define KT_KARULES_ORIGIN_NO_TIME                    "time not recorded"
#define KT_KARULES_ORIGIN_EDITOR                     "Set in the rule editor"
#define KT_KARULES_ORIGIN_UNKNOWN                    "Origin not recorded"
/* while kageant reads known_hosts: a program's host keys against it */
#define KT_KARULES_ORIGIN_KH_SAME                    ", host keys as in known_hosts"
#define KT_KARULES_ORIGIN_KH_DIFF_FMT                ", host keys not in known_hosts: %d of %d"
#define KT_KARULES_LATER_NONE_FMT                    "No host key known for %s yet. Matching servers are checked at each login."
#define KT_KARULES_ATTR_KEYS_FMT                     "Host keys: %d"
#define KT_KARULES_ATTR_KEYS_NONE                    "Host keys: not looked up"
/* the editor's right-hand side */
#define KT_KARULES_HEAD_DEST                         "Destination"
#define KT_KARULES_KEY_CA                            "CA "
#define KT_KARULES_KEYS_NOT_LOOKED_UP                "Host keys not looked up yet."
#define KT_KARULES_KEYS_VIA_FMT                      "Host keys of %s:"
/* the panel of a key the agent holds a certificate of */
#define KT_KARULES_KEY_CERT_NOTE                     "A certificate is the same private key. These rules apply to the key and every certificate of it."
#define KT_KARULES_KEY_UNRESTRICTED                  "No destination: the key is not restricted."
#define KT_KARULES_KEY_DESTS_FMT                     "Destinations: %d. The key signs a login to these servers only."
/* the editor's status line */
#define KT_KARULES_EDITOR_HINT                       "A key with destinations signs a login to those servers only. " \
        "A key without destinations is not restricted."
#define KT_KARULES_EDITOR_DAMAGED_FMT                "The rule file is damaged: %s\n" \
        "OK keeps that file aside and saves the rules shown here."
#define KT_KARULES_HOST_EMPTY                        "Host name missing."
#define KT_KARULES_PATTERN_TOO_BROAD                 "A pattern needs a fixed domain of two labels or more, " \
        "e.g. *.customer.com."
#define KT_KARULES_NO_KEYS_FMT                       "No host key of %s in the KiTTY++ host-key store " \
        "or the CA store."
/* the same while kageant reads known_hosts */
#define KT_KARULES_NO_KEYS_KH_FMT                    "No host key of %s in the KiTTY++ host-key store, " \
        "known_hosts or the CA store."
/* KiTTY: the rule editor's "Look up host keys" found nothing, known_hosts
 * was not used: a NUL byte in it (record 143). %lu the line, %s the file. */
#define KT_KARULES_KH_DAMAGED_FMT                    "known_hosts not used: NUL byte in line %lu (%s)"
#define KT_KARULES_FOUND_FMT                         "%d host key(s) found for %s."
#define KT_KARULES_TOO_MANY                          "1024 destinations per key at most."
#define KT_KARULES_NOT_LOOKED_UP_FMT                 "%s: host keys not looked up."
#define KT_KARULES_KEPT_ASIDE_FMT                    "The damaged rule file is kept as:\n%s"
#define KT_KA_CONFIRM_BLOCKED_TEXT                   "Key-use confirmations are now being denied silently. " \
        "Click this notice, the tray \"Resume\" item, or the " \
        "key list's Resume button to allow them again."
#define KT_KA_KEY_USED_FMT                           "A key was used to authenticate:\n%s%s%s"

/* In-memory key protection missing: the lead sentence differs per app,
 * the reason clauses are shared (kitty_pageant.c, windows/puttygen.c) */
#define KT_KA_PROTKEY_WARN_FMT                       "Windows' CryptProtectMemory is not working in this " \
        "process, so private keys are held in PLAIN memory while " \
        "loaded. %s"
#define KT_KGEN_PROTKEY_WARN_FMT                     "Windows' CryptProtectMemory is not available on this " \
        "system, so generated and loaded private keys are held " \
        "in PLAIN memory while KiTTY++ Key Generator runs. %s"
#define KT_PROTKEY_ABSENT_REASON                     "On this version of Windows the protection does not " \
        "exist."
#define KT_PROTKEY_HOOKED_REASON                     "On a normal Windows this never happens - something is " \
        "stripping or hooking the crypt API, which is itself " \
        "worth investigating."

/* Windows Hello: the shared printout window (kitty/kitty_hello_ui.c) */
#define KT_HELLO_UI_TITLE_FMT                        "%s - the key's %s"
#define KT_HELLO_UI_RECOVERY_CODE                    "recovery code"
#define KT_HELLO_UI_PRINTED_SECRET                   "printed secret"
#define KT_HELLO_UI_NOTE_CODE_FMT                    "This is the key's RECOVERY CODE. It is shown ONCE - %s does " \
        "not keep it.\r\n\r\n" \
        "It opens the key only TOGETHER with the .hello file, in KiTTY++ " \
        "tools. Keep the printout AND back up the .hello file: without " \
        "the file the code is worthless, and the key file's own " \
        "passphrase is written nowhere."
#define KT_HELLO_UI_NOTE_SECRET_FMT                  "This is the protected key's passphrase. It is shown ONCE - %s " \
        "does not keep it.\r\n\r\n" \
        "Print it or store it in a password manager. It opens the key " \
        "in any PuTTY-compatible tool, on any machine, with or without " \
        "Windows Hello, and it is the last resort if Windows Hello and " \
        "the recovery doors are all lost."
#define KT_HELLO_UI_NOT_STORED_Q                     "Have you stored the printout? It will " \
        "NEVER be shown again."
#define KT_HELLO_UI_NOT_STORED_CAP_FMT               "%s - printout not stored?"

/* Windows Hello: the terminal's anchor-card context line (kitty_hello_terminal.c) */
#define KT_HELLO_CONTEXT_LINE_FMT                    "%s  -  key %s"

/* Windows Hello: protect / enrol failure reasons, shown after
 * "The key was not protected:" and "Windows Hello was not added:"
 * (kitty/kitty_hello_keys.c) */
#define KT_HELLO_ERR_NEED_RECOVERY                   "a recovery passphrase is required: the key's " \
        "own passphrase is empty, so it cannot serve as " \
        "one"
#define KT_HELLO_ERR_EXISTS_FMT                      "%s already exists - not overwriting it"
#define KT_HELLO_ERR_UNAVAILABLE_HERE                "Windows Hello key protection is not available " \
        "on this machine"
#define KT_HELLO_ERR_LOAD_FMT                        "could not load %s: %s"
#define KT_HELLO_ERR_WRONG_PASSPHRASE                "wrong passphrase"
#define KT_HELLO_ERR_RANDOM                          "the system random generator failed"
#define KT_HELLO_ERR_OOM                             "out of memory"
#define KT_HELLO_ERR_CODE_DOOR                       "could not add the recovery-code door"
#define KT_HELLO_ERR_CANCELLED                       "the Windows Hello prompt was cancelled"
#define KT_HELLO_ERR_UNAVAILABLE                     "Windows Hello key protection is not available"
#define KT_HELLO_ERR_WRAP_FAILED                     "wrapping the secret failed"
#define KT_HELLO_ERR_WRITE_FMT                       "could not write %s"
#define KT_HELLO_ERR_NOT_SECRET                      "that is not this key's secret"
#define KT_HELLO_ERR_NO_SIDECAR                      "the key has no readable .hello sidecar"
#define KT_HELLO_ERR_SIDECAR_REWRITE                 "could not rewrite the .hello sidecar"
#define KT_HELLO_ERR_PASSKEY_UNAVAILABLE             "Windows Hello (passkey) protection is not " \
        "available on this machine"
#define KT_HELLO_ERR_ENROL_FAILED                    "adding this account's Hello door failed"

/* kittygen: captions and the window title (windows/puttygen.c) */
#define KT_CAP_KGEN_TITLE                            "KiTTY++ Key Generator"
#define KT_CAP_KGEN_NOTICE                           "KiTTY++ Key Generator Notice"
#define KT_CAP_KGEN_CMDLINE_ERROR                    "KiTTY++ Key Generator command line error"
#define KT_CAP_KGEN_REMOVE_DOOR                      "KiTTY++ Key Generator - remove a door"
#define KT_KGEN_NOTICE_UNPROTECTED                   "KiTTY++ Key Generator: keys will not be memory-protected"

/* kittygen: menu items and main-window controls */
#define KT_KGEN_MENU_NEW                             "&New (clear)"
#define KT_KGEN_MENU_HELLO_DOORS                     "Windows &Hello doors..."
#define KT_KGEN_ADD_CONFIRMATION                     "Add confirmation"
#define KT_KGEN_PPK_BOX                              "PPK Parameters"
#define KT_KGEN_PPK_INFO                             "Key file protection.\nApplied on \"Save private key\"."
#define KT_KGEN_PPK_VER                              "PPK file version:"
#define KT_KGEN_PPK_KDF                              "Key derivation:"
#define KT_KGEN_PPK_MEM                              "Memory:"
#define KT_KGEN_PPK_TIME                             "Time:"
#define KT_KGEN_PPK_MS                               "ms"
#define KT_KGEN_PPK_PASSES                           "passes"
#define KT_KGEN_PPK_PAR                              "Parallelism:"
#define KT_KGEN_PPK_FILE_FMT                         "Loaded file: PPK %u, %s, %s, " \
                                                     "%"PRIu32" passes, parallelism %"PRIu32
#define KT_KGEN_PPK_FILE_NOPASS_FMT                  "Loaded file: PPK %u, no passphrase"
#define KT_KGEN_PPK_FILE_V2                          "Loaded file: PPK 2 (SHA-1 key derivation)"
#define KT_KGEN_PPK_FILE_OPENSSH                     "Loaded file: OpenSSH format"
#define KT_KGEN_PPK_FILE_SSHCOM                      "Loaded file: ssh.com format"
#define KT_KGEN_PPK_FILE_SSH1                        "Loaded file: SSH-1 format"
#define KT_KGEN_PPK_FILE_CLIP                        "Loaded file: clipboard"
/* kittygen: "Save public key as:", list "Save as type" */
#define KT_KGEN_PUB_FILTER_OPENSSH                   "OpenSSH public key (*.pub)"
#define KT_KGEN_PUB_FILTER_RFC4716                   "RFC 4716 public key (*.pub)"
#define KT_KGEN_MENU_LOAD_CLIP                       "Load private key from &clipboard\tCtrl+V"
#define KT_KGEN_CLIP_NOKEY                           "The clipboard holds no private key."
#define KT_KGEN_CLIP_PUBONLY                         "The clipboard holds a public key only. " \
                                                     "Load needs a private key."
#define KT_KGEN_CLIP_WHAT                            "the key from the clipboard"
#define KT_KGEN_CLIP_DONE                            "Private key loaded. Clipboard cleared."
#define KT_KGEN_PPK_WEAKER                           " (weaker on save)"
#define KT_KGEN_PPK_RAISED                           " (raised to standard on save)"
/* Save private key with fields below the loaded file: one line per weaker
 * field, then the question */
#define KT_KGEN_WEAKER_HEAD                          "Weaker protection than the loaded file:"
#define KT_KGEN_WEAKER_VER_FMT                       "PPK file version: %d (file: %u)"
#define KT_KGEN_WEAKER_KDF_FMT                       "Key derivation: %s (file: Argon2id)"
#define KT_KGEN_WEAKER_MEM_FMT                       "Memory: %s (file: %s)"
#define KT_KGEN_WEAKER_TIME_FMT                      "Time: %"PRIu32" passes (file: %"PRIu32" passes)"
#define KT_KGEN_WEAKER_Q                             "Save with these values?"
#define KT_KGEN_UNSAVED_FMT                          "The current key is not saved. Save it before %s?"
#define KT_KGEN_DISCARD_FMT                          "The current key data is lost. %s?"
#define KT_KGEN_BEFORE_LOAD_FMT                      "loading %s"
#define KT_KGEN_ACTION_LOAD_FMT                      "Load %s"
#define KT_KGEN_BEFORE_GENERATE                      "generating a new key"
#define KT_KGEN_ACTION_GENERATE                      "Generate a new key"
#define KT_KGEN_BEFORE_NEW                           "clearing the window"
#define KT_KGEN_ACTION_NEW                           "Clear the window"
#define KT_KGEN_BEFORE_CLOSE                         "closing KiTTY++ Key Generator"
#define KT_KGEN_ACTION_CLOSE                         "Close KiTTY++ Key Generator"
#define KT_KGEN_DROP_ONE                             "One key file at a time."
#define KT_KGEN_COPY_PUBKEY                          "Copy"
#define KT_KGEN_CONFIRMATION_TIP                     "Tip: include the word \"confirmation\" in the " \
        "comment so kageant asks before each use."
#define KT_KGEN_HELLO_CHECKBOX                       "Protect with &Windows Hello " \
        "(passphrase = recovery passphrase)"
#define KT_KGEN_SIDEBOUND_CHECKBOX                   "Printout is a recover&y code bound to the " \
        ".hello file, not the key's passphrase"
/* kittygen: FIDO security keys made on the device */
#define KT_KGEN_SK_RADIO                             "FID&O"   /* O: Confirm passphrase has none */
#define KT_KGEN_SK_TYPE                              "Security key &type:"   /* y: Printout */
#define KT_KGEN_SK_ED25519                           "Ed25519"
#define KT_KGEN_SK_P256                              "NIST p256"
#define KT_KGEN_SK_P384                              "NIST p384"
#define KT_KGEN_SK_UV                                "PIN required (verify-required)"
#define KT_KGEN_SK_WAITING                           "Waiting for the security key..."
/* kittygen: a key file load or save running (Argon2) */
#define KT_KGEN_BUSY_LOAD                            "Please wait while the key file is loaded..."
#define KT_KGEN_BUSY_SAVE                            "Please wait while the key file is saved..."
#define KT_KGEN_SK_FAILED                            "Security key: %s"
/* kittygen: composite ML-DSA keys (the entries = the Host keys panel labels) */
#define KT_KGEN_MLDSA_RADIO                          "&ML-DSA"
#define KT_KGEN_MLDSA_MENU                           "SSH-2 &ML-DSA key"
#define KT_KGEN_MLDSA_PARAMS                         "Parameter set to use for ge&nerating this key:"   /* K: Key menu */
#define KT_KGEN_MLDSA_44                             "ML-DSA-44 + Ed25519"
#define KT_KGEN_MLDSA_87                             "ML-DSA-87 + ECDSA P-384"
/* kittygen: the weak key types, marked in the type rows and the Key menu */
#define KT_KGEN_DSA_RADIO                            "&DSA (deprecated)"
#define KT_KGEN_SSH1_RADIO                           "SSH-&1 (RSA, INSECURE)"
#define KT_KGEN_DSA_MENU                             "SSH-2 &DSA key (deprecated)"
#define KT_KGEN_SSH1_MENU                            "SSH-&1 key (RSA, INSECURE)"

/* kittygen: the passphrase prompt and the Windows Hello doors dialog */
#define KT_KGEN_PASS_PROMPT_HELLO                    "Enter the recovery passphrase, the recovery code, or the " \
        "printed secret:"
#define KT_KGEN_DOORS_NO_SIDECAR                     "(no readable .hello sidecar)"
#define KT_KGEN_DOORS_HELLO_FMT                      "Windows Hello: %s%s"
#define KT_KGEN_DOORS_UNTAGGED                       "(untagged)"
#define KT_KGEN_DOORS_THIS_COMPUTER                  "  - this computer"
#define KT_KGEN_DOORS_KCM                            "Windows Hello (KeyCredentialManager)"
#define KT_KGEN_DOORS_RECOVERY_CODE                  "Recovery code (printout, bound to this file)"
#define KT_KGEN_DOORS_RECOVERY_PASS                  "Recovery passphrase"
#define KT_KGEN_DOORS_PRINTED                        "Printed secret (the key's passphrase itself)"
#define KT_KGEN_DOORS_ONLY_HELLO                     "Only a machine's Windows Hello entry can " \
        "be removed here. The recovery passphrase is the " \
        "safety net, and the printed secret is the file's " \
        "own passphrase."
#define KT_KGEN_DOORS_REMOVE_Q                       "Remove this Windows Hello entry? The " \
        "machine it belongs to can then open the key " \
        "only with the recovery passphrase or the " \
        "printed secret."
#define KT_KGEN_DOORS_REWRITE_FAILED                 "Could not rewrite the .hello sidecar."
#define KT_KGEN_DOORS_LAST_DOOR                      "Refused: a sidecar never loses its last door. " \
        "Disarm the key instead (save it without " \
        "protection)."
#define KT_KGEN_DOORS_ALREADY                        "This computer is already enrolled."
#define KT_KGEN_DOORS_NO_DOOR                        "That opened no door - it is neither the " \
        "recovery passphrase nor the printed secret."
#define KT_KGEN_HELLO_NOT_ADDED_FMT                  "Windows Hello was not added:\n\n%s"
#define KT_KGEN_LOAD_HELLO_FIRST                     "Load a Windows Hello protected key first " \
        "(a .ppk with a .hello file beside it)."

/* kittygen: saving a key */
#define KT_KGEN_DECRYPT_FAILED                       "Unable to decrypt the in-memory private key"
#define KT_KGEN_HELLO_NEEDS_PPK                      "Windows Hello protection needs the " \
        "PuTTY PPK format (SSH-2). Save or export " \
        "without it, or untick the box."
#define KT_KGEN_RANDOM_FAILED                        "The system random generator " \
        "failed."
#define KT_KGEN_HELLO_CANCELLED_NOT_SAVED            "The Windows Hello prompt was " \
        "cancelled - the key was NOT saved."
#define KT_KGEN_HELLO_FAILED_NOT_SAVED               "Windows Hello protection failed - " \
        "the key was NOT saved."
#define KT_KGEN_PPK_PARAMS_INVALID                   "PPK parameters invalid: "

/* Key file policies (kitty_keypolicy.c): kittygen, kittygen-cli, kageant */
#define KT_KPOL_LAST_HELLO_FMT                       "Not removed: last Windows Hello entry. Policy KeyRequireHello (%s): enabled."
#define KT_KGEN_PPK_POLICY_NOTE                      "Greyed values: set by your administrator."
#define KT_KPOL_ROOT_HKLM                            "computer policy"
#define KT_KPOL_ROOT_HKCU                            "user policy"
#define KT_KPOL_ROOT_REC_HKLM                        "computer policy, Recommended"
#define KT_KPOL_ROOT_REC_HKCU                        "user policy, Recommended"
#define KT_KPOL_RULE_MINIMUM                         "minimum"
#define KT_KPOL_RULE_EXACT                           "exact"
#define KT_KPOL_ENABLED                              "enabled"
#define KT_KPOL_INVALID_FMT                          "Policy %s (%s): value " \
        "\"%s\" invalid."
#define KT_KPOL_V2_ARGON2_FMT                        "Policy conflict: PpkVersion 2 " \
        "and %s set. PPK version 2: no Argon2."
#define KT_KPOL_PASSES_AND_TIME                      "Policy conflict: PpkPasses and " \
        "PpkTime both set."
#define KT_KPOL_HELLOONLY_NEEDS_HELLO                "Policy conflict: KeyHelloOnly " \
        "set without KeyRequireHello."
#define KT_KPOL_HELLOONLY_AND_CODE                   "Policy conflict: KeyHelloOnly " \
        "and KeyRequireRecoveryCode both set."
#define KT_KPOL_NOT_SAVED_PREFIX                     "Key file not saved."
#define KT_KPOL_INVALID_REFUSED_FMT                  "Key file not saved. %s"
#define KT_KPOL_REFUSED_FMT                          "Key file not saved. Policy %s " \
        "(%s): %s. Key file: %s."
#define KT_KPOL_WHAT_EXPORT                          "format other than PPK"
#define KT_KPOL_WHAT_NO_PASSPHRASE                   "no passphrase"
#define KT_KPOL_WHAT_NO_HELLO                        "no Windows Hello protection"
#define KT_KPOL_WHAT_RECOVERY                        "recovery passphrase, recovery " \
        "code or printout"
#define KT_KPOL_WHAT_PRINTOUT                        "printout of the key file " \
        "passphrase"
#define KT_KPOL_WHAT_V2_NO_ARGON2                    "PPK version 2, no Argon2"
#define KT_KPOL_WHAT_VERSION_FMT                     "PPK version %u"
#define KT_KPOL_WHAT_ARGON2_FMT                      "%s"
#define KT_KPOL_WHAT_MEMORY_FMT                      "Argon2 memory %s"
#define KT_KPOL_WHAT_PASSES_FMT                      "%u passes"
#define KT_KPOL_WHAT_TIME_FMT                        "%u ms"
#define KT_KPOL_WHAT_PARALLELISM_FMT                 "parallelism %u"
#define KT_KPOL_WHAT_UNIT_MS                         "Argon2 time in " \
        "milliseconds"
#define KT_KPOL_GEN_REFUSED_FMT                      "Key not generated. Policy %s " \
        "(%s): %s. Key: %s."
#define KT_KPOL_WHAT_SK_NO_PIN                       "security key without PIN"
#define KT_KPOL_WHAT_UNIT_PASSES                     "Argon2 time in passes"
/* Argon2 memory (KiB) above what a 32-bit KiTTY++ program allocates as one
 * block. Measured: the 32-bit kittygen-cli saves with 1536 MiB on 32-bit
 * and 64-bit Windows. It stops with "Out of memory" at 1792 MiB or 2048
 * MiB. Limit: 1.5 GiB. */
#define KITTY_PPK_ARGON2_MEM_32BIT_MAX               1572864u
#define KT_KGEN_ARGON2_MEM_32BIT_WARN_FMT            "Memory for passphrase hash: " \
        "%s, above 1.5G, the limit for 32-bit KiTTY++ " \
        "programs. They can run out of memory when they open this key." \
        "\n\nSave anyway?"
#define KT_KGEN_ARGON2_MEM_32BIT_REFUSED_FMT         "Memory for passphrase hash: " \
        "%s, above 1.5G, the limit of 32-bit KiTTY++ " \
        "programs. Lower it in PPK Parameters."
#define KT_KGEN_ARGON2_MEM_32BIT_POLICY_FMT          "Key file not saved. Policy " \
        "PpkMemory (%s): %s. Limit of 32-bit KiTTY++ programs: 1.5G."
#define KT_KGENCLI_ARGON2_MEM_32BIT_POLICY_FMT       "Key file not saved. Policy " \
        "PpkMemory (%s): %s. Limit of 32-bit KiTTY++ programs: 1.5G.\n"
#define KT_KGENCLI_ARGON2_MEM_32BIT_WARN_FMT         "warning: Argon2 memory %s " \
        "is above 1.5G, the limit for 32-bit KiTTY++ " \
        "programs: they can run out of memory when they open this key\n"
#define KT_KGENCLI_ARGON2_MEM_32BIT_REFUSED_FMT      "Argon2 memory %s is " \
        "above 1.5G, the limit of 32-bit KiTTY++ programs: " \
        "use --ppk-param memory=1.5G or less\n"
#define KT_KGENCLI_PPK_MEM_BAD_FMT                   "value '%s' for PPK parameter " \
        "'%s': expected KiB, or a number with K, M or G (64M, 1.5G)\n"
#define KT_KGEN_NOT_SAVED_FMT                        "Not saved: %s\n\n%s"
#define KT_KGEN_SIDECAR_WRITE_FAILED_FMT             "Could not write the .hello sidecar " \
        "beside\n%s\n%s.\n\nThe key file was removed: without its " \
        "sidecar it is not protected."
#define KT_KGEN_SIDECAR_KEY_LEFT_FMT                 "Could not write the .hello sidecar " \
        "beside\n%s\n%s.\n\nThe key file could NOT be removed either: " \
        "%s. Delete it by hand - without its sidecar it is not protected."
#define KT_KGEN_SIDECAR_STALE_FMT                    "The key was saved without Windows Hello, " \
        "but the old .hello sidecar beside it could not be removed:\n%s\n%s.\n\n" \
        "Delete it by hand: it no longer matches the key."
#define KT_KGEN_STILL_PROTECTED_FMT                  "Note: this key is still Windows Hello " \
        "protected at\n\n    %s\n\nThe agent keeps " \
        "asking Windows Hello for that file (its " \
        ".hello sidecar still exists). Delete it, " \
        "or save over it without protection, to " \
        "disarm it there too."

/* ---- terminal window, command line, terminal core, dialogs ---- */

/* windows/window.c: notices, confirmations and Event Log lines */
#define KT_TWIN_OLDSESS_TITLE                        "KiTTY++ is also showing your old sessions"
#define KT_TWIN_OLDSESS_TEXT                         "This KiTTY++ had no saved sessions of its own, so its session " \
        "list also holds the ones an older KiTTY or PuTTY left in the " \
        "registry - they can be opened, edited and deleted from it. " \
        "That answer is now recorded and will not change on its own. " \
        "Click here to see it, or to switch the old sessions off."
#define KT_CAP_CONNECTION_FAILED                     "Connection failed"
#define KT_TWIN_WORKPLACE_FAILED_Q                   "%s\n\n" \
        "Workplace proxy mode is on, so this connection was made " \
        "through the proxy \"%s\" rather than through this session's " \
        "own settings.\n\n" \
        "Switch workplace proxy mode off? Connections would then use " \
        "each session's own proxy settings again."
#define KT_TWIN_WORKPLACE_NOTICE_TITLE               "Workplace proxy mode is on"
#define KT_TWIN_WORKPLACE_NOTICE_TEXT                "This connection went through \"%s\" because workplace proxy " \
        "mode is on, and it did not come up. If you have left the place " \
        "that proxy belongs to, click here to switch the mode off."
#define KT_TWIN_CLOSED_BY_HOST_INLINE                "\r\n\x1b[1;33m%s:\x1b[0m Connection closed by remote host\r\n"
/* hknet/KiTTY#84, a Local session (conpty.c): the program ended, or did
 * not start */
#define KT_TWIN_PROCESS_EXITED_INLINE                "\r\n\x1b[1;33m%s:\x1b[0m Process exited with code %d\r\n"
#define KT_TWIN_PROCESS_EXITED_FMT                   "Process exited with code %d"
#define KT_TWIN_LOCAL_START_FAILED_FMT               "Unable to start\n%s\n%s"
#define KT_CAP_BLOCK_CLIP_WRITES                     "KiTTY++ - block this server's clipboard writes?"
#define KT_TWIN_BLOCK_CLIP_WRITES_Q                  "A server has been changing your clipboard " \
        "repeatedly.\n\n" \
        "Stop it changing your clipboard at all for the " \
        "rest of this session?\n\n" \
        "You can turn it back on under " \
        "Window > Copy & Paste > Remote clipboard, \"Remote clipboard writes\"."
#define KT_TWIN_SCRIPT_DISABLED                      "The script engine is off: Application > " \
        "KiTTY++ Settings > Automation (scriptmode=no)."
#define KT_TWIN_SCRIPT_FILE_TITLE                    "Run script file"
#define KT_TWIN_SCRIPT_FILE_FILTER                   "Script files (*.ksh,*.sh)|*.ksh;*.sh|All files (*.*)|*.*|"
#define KT_CAP_PASTE                                 "KiTTY++ paste"
#define KT_TWIN_PASTE_LIMIT_Q                        "The clipboard holds %lu characters, more than" \
        " the configured pastesize limit of %d.\n\n" \
        "Paste it anyway?"
/* Event Log lines (window.c) */
#define KT_TWIN_LOG_CONNECT_FAILED_RECONNECT         "Unable to connect, trying to reconnect..."
#define KT_TWIN_LOG_LOST_RECONNECT                   "Lost connection, trying to reconnect..."
#define KT_TWIN_LOG_NO_BACKEND_RECONNECT             "No backend connection, reconnecting..."
#define KT_TWIN_LOG_WAKEUP_RECONNECT                 "Woken up from suspend, trying to reconnect..."
#define KT_TWIN_LOG_SUSPEND_DISCONNECT               "Suspend detected, disconnecting cleanly..."
#define KT_TWIN_LOG_KEY_RECONNECT                    "No connection on key pressed, trying to reconnect..."
#define KT_TWIN_LOG_SESSION_RESTARTED                "----- Session restarted -----"
/* The Event Log window's title; ": " and the terminal window's title follow
 * when it has one (windows/dialog.c, logbox_set_title). %s = the product */
#define KT_LOGBOX_TITLE_FMT                          "%s terminal Event Log"
#define KT_TWIN_LOG_ENDED_LOG_OPEN                   "Session ended; window kept open while " \
        "the Event Log is open (it closes when you close the " \
        "log)"
#define KT_TWIN_LOG_CLOSED_LOG_OPEN                  "Connection closed; window kept open while the " \
        "Event Log is open (it closes when you close the log)"
#define KT_TWIN_LOG_RUTTY_WAITING                    "Rutty script (Session > Scripting) is waiting for " \
        "the login script (Connection > Login) to finish"
#define KT_TWIN_LOG_RUTTY_STARTING                   "Login script (Connection > Login) has not finished; starting " \
        "the rutty script (Session > Scripting) anyway - if the " \
        "automation misbehaves, that is why"
#define KT_TWIN_LOG_SCRIPT_STOPPED                   "script stopped"
#define KT_TWIN_LOG_BC_REFUSED_NOGROUP               "broadcast refused: sender did not identify " \
        "its group (pre-0.85 format)"
#define KT_TWIN_LOG_BC_REFUSED_DISABLED              "broadcast refused: disabled on this " \
        "install ([KiTTY] sendcmdmode=no in kitty.ini)"
#define KT_TWIN_LOG_BC_REFUSED_OTHER_INSTALL         "broadcast refused: from another KiTTY++ " \
        "install (group '%s', ours is '%s')"
#define KT_TWIN_LOG_BC_REFUSED_SESSION               "broadcast refused: this session does not " \
        "accept broadcasts (Session > Broadcast, or the " \
        "Tools > Accept broadcast toggle)"
#define KT_TWIN_LOG_BC_ACCEPTED                      "broadcast accepted (%d bytes), typing it " \
        "into this session"
#define KT_TWIN_LOG_BC_WINDOW_ON                     "broadcasts accepted for this window"
#define KT_TWIN_LOG_BC_WINDOW_OFF                    "broadcasts refused for this window"
#define KT_TWIN_LOG_CLIP_WRITES_BLOCKED              "Remote clipboard writes blocked for " \
        "this session at the user's request"

/* Terminal window title: state suffixes and markers (window.c, dialog.c) */
#define KT_TITLE_DISCONNECTED                        "\xe2\x9a\xa0 %s (disconnected)"
#define KT_TITLE_LOCAL_FAILED                        "\xe2\x9a\xa0 %s (failed)"   /* a Local session's error close */
#define KT_TITLE_INACTIVE                            "%s (inactive)"
#define KT_TITLE_SIZE                                " [%dx%d]"
#define KT_TITLE_PROTECTED                           " (PROTECTED)"
#define KT_TITLE_ONTOP                               " (ONTOP)"
#define KT_TITLE_RESTRICTED                          " (RESTRICTED)"
/* The window actually receives broadcasts: the session accepts them AND the
 * installation's master switch is on. Ticked but globally off shows nothing. */
#define KT_TITLE_BROADCAST                           " (BROADCAST)"
/* "Print dynamic ports in window title": the listening ports of the
 * dynamic (SOCKS) forwardings, " (SOCKS: 1080, 1081)" */
#define KT_TITLE_SOCKS_OPEN                          " (SOCKS: "
#define KT_TITLE_SOCKS_SEP                           ", "
#define KT_TITLE_SOCKS_CLOSE                         ")"
/* What a program on the host reports (OSC 7501, kitty_progstatus.c): the
 * window's most urgent state; working with a percentage shows the number. */
#define KT_TITLE_PS_PERCENT                          " (%d%%)"
#define KT_TITLE_PS_WORKING                          " (working)"
#define KT_TITLE_PS_BLOCKED                          " (blocked)"
#define KT_TITLE_PS_FAILED                           " (failed)"
#define KT_TITLE_PS_DONE                             " (done)"
#define KT_TITLE_WORKPLACE_LEAD                      L"⇄ workplace proxy"
#define KT_TITLE_QUICK_CONNECT                       "%s - quick connect"
#define KT_TITLE_QUICK_CONNECT_STAMPED               "%.*s - quick connect%s"

/* The KiTTY system menu (window.c) */
#define KT_SYSMENU_INHERIT_NEW_SESSION               "&Inherit New Session..."
#define KT_SYSMENU_CLOSE_RESTART                     "Close+&Restart"
#define KT_SYSMENU_TRANSPARENCY_UP                   "Transparency &+"
#define KT_SYSMENU_TRANSPARENCY_DOWN                 "Transparency &-"
#define KT_SYSMENU_FONT_UP                           "Font &Up"
#define KT_SYSMENU_FONT_DOWN                         "Font &Down"
#define KT_SYSMENU_FONT_RESET                        "Font &Reset"
#define KT_SYSMENU_INVERT_COLOURS                    "Invert co&lours"
#define KT_SYSMENU_BLACK_ON_WHITE                    "&Black on white"
#define KT_SYSMENU_ALWAYS_ON_TOP                     "Always On &Top"
#define KT_SYSMENU_ROLLUP                            "Roll-u&p"
#define KT_SYSMENU_SEND_TO_TRAY                      "Send to tra&y"
#define KT_SYSMENU_PROTECT                           "Prote&ct"
#define KT_SYSMENU_NAME_WINDOW                       "Terminal &Name..."
#define KT_SYSMENU_FULL_SCREEN                       "&Full Screen"
#define KT_KEYTEXT_ALTENTER                          "Alt+Enter"
#define KT_SYSMENU_SAVE_AS_NEW                       "Save &as New Session..."
#define KT_SYSMENU_WINDOW                            "&Window"
#define KT_SYSMENU_PORT_FORWARDINGS                  "Port forwar&dings"
#define KT_SYSMENU_START_WINSCP                      "Start Win&SCP"
#define KT_SYSMENU_SEND_FILE_PSCP                    "Send File (&kscp)"
#define KT_SYSMENU_GET_FILE                          "&Get File (kscp)..."
#define KT_SYSMENU_START_FILEZILLA                   "Start File&Zilla"
#define KT_SYSMENU_OPEN_MNOTEPAD                     "Open &mNotepad"
#define KT_SYSMENU_OPEN_MNOTEPAD_CLIP                "Open mNotepad with clip&board"
#define KT_SYSMENU_RUN_SCRIPT_FILE                   "&Run script file..."
#define KT_SYSMENU_STOP_SCRIPT                       "S&top script"
#define KT_SYSMENU_TYPE_TEXT_FILE                    "T&ype text file..."
#define KT_SYSMENU_ZMODEM_RECEIVE                    "&ZModem Receive"
#define KT_SYSMENU_ZMODEM_UPLOAD                     "ZModem &Upload"
#define KT_SYSMENU_ZMODEM_ABORT                      "ZModem &Abort"
#define KT_SYSMENU_PRINT_CLIPBOARD                   "Print clip&board"
#define KT_SYSMENU_OPEN_LOG_FILE                     "&Open Logfile"
#define KT_SYSMENU_FIND                              "&Find..."
/* the find bar of the scrollback search (kitty_searchbar.c) */
#define KT_SEARCH_UP                                 "Up"
#define KT_SEARCH_DOWN                               "Down"
#define KT_SEARCH_CUE                                "Search the scrollback"
/* the counter: each %s a number in the user's locale (kitty_searchbar.c) */
#define KT_SEARCH_OF                                 "%s of %s"
#define KT_SEARCH_FOUND                              "%s found"
#define KT_SEARCH_SEARCHING                          "searching... %s"
#define KT_SEARCH_NO_MATCH                           "no match"
#define KT_SEARCH_NOT_AVAILABLE                      "Not available while a full-screen program runs"
/* the box right of the counter: on, the case always counts; off, smart
 * case (a capital letter in the text makes the case count) */
#define KT_SEARCH_CASE                               "&Case sensitive"
/* the line the bar slides open while there are hits */
#define KT_SEARCH_HINT                               "Enter: previous   Shift+Enter: next   " \
        "Ctrl+Enter: jump to top   Ctrl+Shift+Enter: jump to bottom"
#define KT_SYSMENU_CLEAR_LOG_FILE                    "Clear Logfil&e"
#define KT_SYSMENU_NEW_LOG_FILE                      "Start a new Logfile &now"
#define KT_SYSMENU_EXPORT_SETTINGS                   "Export &current settings"
#define KT_SYSMENU_SHORTCUTS                         "Shortcut&s"
#define KT_SYSMENU_HYPERLINKS                        "Hyper&links"
#define KT_SYSMENU_ACCEPT_BROADCAST                  "Accept &broadcast (Session > Broadcast)"
#define KT_SYSMENU_TOOLS                             "&Tools"
#define KT_SYSMENU_CHECK_UPDATES                     "Check for &updates..."
#define KT_SYSMENU_NO_SESSIONS                       "(No sessions)"

/* Key names for the shortcut shown after a menu item (kitty_shortcuts.c
 * ShortcutKeyText): modifiers are joined with "+", e.g. "Ctrl+Alt+T". */
#define KT_KEYTEXT_CTRL                              "Ctrl"
#define KT_KEYTEXT_SHIFT                             "Shift"
#define KT_KEYTEXT_ALT                               "Alt"
#define KT_KEYTEXT_ALTGR                             "AltGr"
#define KT_KEYTEXT_WIN                               "Win"
#define KT_KEYTEXT_FKEY                              "F%d"
#define KT_KEYTEXT_NUMPAD                            "Num %d"
#define KT_KEYTEXT_ENTER                             "Enter"
#define KT_KEYTEXT_ESC                               "Esc"
#define KT_KEYTEXT_SPACE                             "Space"
#define KT_KEYTEXT_PRINTSCREEN                       "PrtSc"
#define KT_KEYTEXT_PAUSE                             "Pause"
#define KT_KEYTEXT_BREAK                             "Break"
#define KT_KEYTEXT_PAGEUP                            "PgUp"
#define KT_KEYTEXT_PAGEDOWN                          "PgDn"
#define KT_KEYTEXT_LEFT                              "Left"
#define KT_KEYTEXT_RIGHT                             "Right"
#define KT_KEYTEXT_UP                                "Up"
#define KT_KEYTEXT_DOWN                              "Down"
#define KT_KEYTEXT_HOME                              "Home"
#define KT_KEYTEXT_END                               "End"
#define KT_KEYTEXT_BACKSPACE                         "Backspace"
#define KT_KEYTEXT_TAB                               "Tab"
#define KT_KEYTEXT_INSERT                            "Ins"
#define KT_KEYTEXT_DELETE                            "Del"
#define KT_KEYTEXT_ATTN                              "Attn"
#define KT_KEYTEXT_NUMLOCK                           "NumLock"
#define KT_KEYTEXT_SCROLLLOCK                        "ScrollLock"
#define KT_KEYTEXT_NUM_ADD                           "Num +"
#define KT_KEYTEXT_NUM_SUBTRACT                      "Num -"
#define KT_KEYTEXT_NUM_MULTIPLY                      "Num *"
#define KT_KEYTEXT_NUM_DIVIDE                        "Num /"
#define KT_KEYTEXT_NUM_DECIMAL                       "Num ."
#define KT_KEYTEXT_OEM_PLUS                          "+"
#define KT_KEYTEXT_OEM_COMMA                         ","
#define KT_KEYTEXT_OEM_MINUS                         "-"
#define KT_KEYTEXT_OEM_PERIOD                        "."

/* windows/putty.c: command-line diagnostics and the do-and-exit switches */
#define KT_CLI_BAD_ARG                               "bad argument \"%s\" to option \"%s\""
#define KT_CLI_OPTION_NEEDS_DIR                      "option \"%s\" requires a directory argument"
#define KT_CLI_OPTION_NEEDS_FILE                     "option \"%s\" requires a file argument"
#define KT_CLI_CONFMAP_INVALID                       "Serialised configuration data " \
        "was invalid"
#define KT_CLI_BUNDLEPW_OPEN_FAILED                  "unable to open bundle-password file '%s'"
#define KT_CLI_BUNDLEPW_READ_FAILED                  "unable to read a password from file '%s'"
#define KT_CLI_EDIT_FILE_NOT_FOUND                   "Unable to find requested file"
/* kitty.exe -winscp / -filezilla without a session to open (%s: the switch) */
#define KT_CLI_XFER_NEEDS_SESSION                    "option \"%s\" requires a saved session with a host name: -load <session>"
#define KT_CAP_CLI                                   "KiTTY++ command line"
#define KT_CAP_CLI_HELP                              "KiTTY++ command line options"
#define KT_CLI_HELP_FMT                              "%s %s\r\n" \
        "\r\nUsage: kitty.exe [options] [user@]host[:port]" \
        "\r\n       kitty.exe [options] -load <saved session>" \
        "\r\n       kitty.exe ssh://[user@]host[:port]" \
        "\r\n       kitty.exe kitty://<saved session>" \
        "\r\n%s"
#define KT_CLI_EXPORT_NEEDS_PROTECTION               "Say how the exported sessions should be protected:\n\n" \
        "  -bundlepwfile <file>   password (first line of the file);\n" \
        "                         the bundle then imports on any PC\n" \
        "  -bundlethispc          no password; the bundle imports only\n" \
        "                         with this Windows account on this PC\n\n" \
        "Nothing was exported."
#define KT_CLI_EXPORT_DONE                           "Exported %d session(s), %d failed, to:\n%s%s"
#define KT_CLI_EXPORT_THISPC_NOTE                    "\n\nThese sessions can only be imported with this Windows " \
        "account on this PC."
/* kitty_secretstore.c: a password whose export wrap failed is left out of the
 * bundle (never DPAPI in its place); the export's summary lists it */
#define KT_BUNDLE_SKIPPED_HEAD_FMT                   "\n\n%d password(s) left out:"
#define KT_BUNDLE_SKIPPED_PW_FMT                     "\nPassword of session '%s' not exported: %s"
#define KT_BUNDLE_SKIPPED_PXPW_FMT                   "\nProxy password of session '%s' not exported: %s"
#define KT_BUNDLE_SKIPPED_PROXY_FMT                  "\nPassword of named proxy '%s' not exported: %s"
#define KT_BUNDLE_SKIPPED_MORE_FMT                   "\n... and %d more"
/* kitty_proxy.c: the export's proxy definitions not loadable, not written */
#define KT_BUNDLE_PROXY_SKIPPED_HEAD_FMT             "\n\n%d proxy definition(s) not exported:"
#define KT_BUNDLE_PROXY_SKIPPED_FMT                  "\nProxy definition '%s' not loaded: %s"
#define KT_BUNDLE_WRAP_NOCRYPTO                      "this program has no master-password encryption"
#define KT_BUNDLE_WRAP_FAILED                        "the encryption failed"
#define KT_BUNDLE_WRAP_DPAPI_FMT                     "DPAPI failed: %s"
#define KT_CLI_IMPORT_NEEDS_PASSWORD                 "These exported sessions are password-protected. Supply the " \
        "import password with:\n\n" \
        "  -bundlepwfile <file>   (the password on the first line)\n\n" \
        "Nothing was imported."
#define KT_IMPORT_FOLDER_UNREADABLE_FMT              "Nothing was imported. The folder cannot be read:\n%s\n\n%s"
#define KT_CLI_IMPORT_DONE                           "Imported %d session(s), %d prox(ies), %d failed, from:\n%s"
/* appended to KT_CLI_IMPORT_DONE; the run then exits 1 */
#define KT_CLI_IMPORT_KEPT_FMT                       "\n%d password(s) not saved: the master password is locked."
#define KT_CAP_BACKUP                                "KiTTY++ backup"
#define KT_CLI_BACKUP_DONE                           "Backup written beside:\n%s"
#define KT_CLI_BACKUP_FAILED_FMT                     "No backup was written:\n%s"
/* the backup before a delete, a move or an overwrite (kitty_backup_before) */
#define KT_BACKUP_BEFORE_Q_FMT                       "No backup could be written before this change:\n%s\n\n" \
        "Go on without a backup?"
#define KT_BACKUP_BEFORE_NOT_DONE_FMT                "Not done: no backup could be written before this change:\n%s"
/* a question nobody can answer here (kitty_reach_confirm) */
#define KT_REACH_GIVE_YES                            "To go on regardless, add -yes to the command line."
#define KT_CLI_BACKUP_NO_TARGET                      "(no backup target)"
#define KT_CAP_PORTABLE_COPY                         KT_INIMIG_OUT_GROUP  /* the panel's group box carries the same words */
#define KT_CLI_PORTABLECOPY_NEEDS_PROTECTION         "Say how the copy's passwords should be protected:\n\n" \
        "  -bundlepwfile <file>   its master password (first line of " \
        "the file)\n" \
        "  -bundlethispc          no password; readable by this Windows " \
        "account on this PC only\n\n" \
        "Nothing was copied."
#define KT_CAP_TAKE_FOLDER                           KT_INIMIG_IN_GROUP   /* likewise */
#define KT_CLI_TAKEFOLDER_NEEDS_PASSWORD             "This folder store has a master password. Supply it with:\n\n" \
        "  -bundlepwfile <file>   (the password on the first line)\n\n" \
        "Nothing was taken."

/* ssh/userauth2-client.c, ssh/login1.c: the agent's Event Log / -v lines
 * (upstream's "Pageant ..." texts, with our agent's name). SIZEu is defined where
 * these are used (putty.h), so the formats expand there. */
#define KT_AGENT_LOG_RUNNING                         "kageant is running. Requesting keys."
#define KT_AGENT_LOG_TRUNCATED                       "kageant's response was truncated"
#define KT_AGENT_LOG_NKEYS2                          "kageant has %"SIZEu" SSH-2 keys"
#define KT_AGENT_LOG_NKEYS1                          "kageant has %"SIZEu" SSH-1 keys"
#define KT_AGENT_LOG_KEY_MATCHES                     "kageant key #%"SIZEu" matches configured key file"
#define KT_AGENT_LOG_KEYFILE_MISSING                 "Configured key file not in kageant"
/* a key file that gave no signature (a FIDO key without a device to sign
 * with): %s = the reason (crypto/sk-keys.c sk_sign_error) */
#define KT_KEYFILE_NO_SIGNATURE                      "Cannot sign with this private key (%s)"
#define KT_AGENT_LOG_NO_REPLY                        "Failed to get reply from kageant"
#define KT_AGENT_LOG_TRYING                          "Trying kageant key #%"SIZEu
#define KT_AGENT_LOG_SENDING                         "Sending kageant's response"
#define KT_AGENT_LOG_REFUSED                         "kageant refused signing request"
#define KT_AGENT_MSG_NO_SIGNATURE                    "kageant failed to provide a signature\r\n"
#define KT_AGENT_LOG_NO_SIGN_REPLY                   "kageant failed to respond to signing request"
#define KT_AGENT_MSG_NO_SIGN_REPLY                   "kageant failed to respond to signing request\r\n"
#define KT_AGENT_LOG_ACCEPTED                        "kageant's response accepted"
#define KT_AGENT_LOG_NOT_ACCEPTED                    "kageant's response not accepted"
#define KT_AGENT_LOG_NO_CHALLENGE_ANSWER             "kageant failed to answer challenge"
#define KT_AGENT_LOG_NO_REPLY_RECEIVED               "No reply received from kageant"
/* ssh/userauth2-client.c, ssh/connection2-client.c, ssh/portfwd.c:
 * session-bind@openssh.com (kitty/kitty_agentbind.h). The Terminal
 * Window's Event Log and -v lines: %s = the server's host key (type,
 * bits, SHA256), %d = the type of the agent's answer. The last one ends
 * a forwarded agent channel. */
#define KT_AGENT_LOG_BOUND                           "Agent connection bound to host key %s"
#define KT_AGENT_LOG_BIND_REFUSED                    "Agent connection not bound: the agent answered session-bind@openssh.com with message type %d. The login goes on unbound."
#define KT_AGENT_LOG_BIND_NO_REPLY                   "Agent connection not bound: no answer to session-bind@openssh.com. The login goes on unbound."
#define KT_AGENT_LOG_BIND_FWD                        "Forwarded agent connection: session-bind@openssh.com sent for host key %s"
/* ssh/connection2-client.c, connection1-client.c: one line per run of
 * refusals, the next after an agent channel closed */
#define KT_AGENT_LOG_FWD_LIMIT                       "Forwarded agent connection refused: %u agent channels open (limit). Further refusals are not logged until one closes."
#define KT_AGENT_FWD_BIND_BAD                        "the agent's answer to session-bind@openssh.com is malformed"
/* ssh/userauth2-client.c: kageant left keys out of the list of a bound
 * login because of their destination rules (withheld-keys-v00@kapper.net).
 * In the terminal / on stderr before the next authentication method, and
 * the same line (without the line end) in the Terminal Window's Event Log
 * (kitty_agentbind_withheld_text). */
#define KT_AGENT_MSG_WITHHELD1                       "kageant: 1 key restricted to other servers was not offered."
#define KT_AGENT_MSG_WITHHELD_FMT                    "kageant: %lu keys restricted to other servers were not offered."
/* KiTTY: kageant did not use its known_hosts file for the key list of a
 * bound login: a NUL byte in it (withheld-keys-v01@kapper.net, record 143).
 * In the terminal / on stderr at once, the same line (without the line
 * end) in the Terminal Window's Event Log, NOTABLE there
 * (kitty_agentbind_kh_damaged_text). */
#define KT_AGENT_MSG_KH_DAMAGED_FMT                  "kageant: known_hosts not used: NUL byte in line %lu (%s)"
/* windows/plink.c, pscp.c, psftp.c: the -agent / -noagent help lines */
#define KT_CLI_USAGE_NOAGENT                         "  -noagent  disable use of kageant\n"
#define KT_CLI_USAGE_AGENT                           "  -agent    enable use of kageant\n"
/* the -accept-new help line (after -hostkey), and its record: ssh/common.c
 * writes it to the Event Log, klink/kscp/ksftp to standard error too */
#define KT_CLI_USAGE_ACCEPTNEW                       "  -accept-new\n            store an unknown host key without a prompt\n"
#define KT_HOSTKEY_ACCEPTNEW_STORED                  "Host key stored (accept-new): %s, %s port %d"
/* the -migrate-hostkey help line (after -accept-new): kitty_hkverify.h */
#define KT_CLI_USAGE_MIGRATEHOSTKEY                  "  -migrate-hostkey\n            connect with the stored host key, verify the server against\n            it, store the server's new host key after the login\n"
/* the jump host switches (cmdline.c, kitty/kitty_jumphost.h): the help
 * lines after -accept-new, and the -J and -proxyhostkey refusals */
#define KT_CLI_USAGE_JUMP                            "  -J [user@]host[:port]\n            SSH jump host, one host (-proxytype ssh)\n"
#define KT_CLI_USAGE_PROXYHOSTKEY                    "  -proxyhostkey keyid\n            the jump host's host key (may be repeated)\n"
#define KT_CLI_USAGE_PROXYACCEPTNEW                  "  -proxy-accept-new\n            store the jump host's unknown key without a prompt\n"
#define KT_CLI_JUMP_CHAIN                            "-J '%s': one jump host only. A chain (a,b) is not supported."
#define KT_CLI_JUMP_BAD                              "-J '%s': not [user@]host[:port]"
#define KT_CLI_PROXYHOSTKEY_BAD                      "'%s' is not a valid format for a jump host key"
/* klink -scan's help: with a jump host the scan reports the target */
#define KT_CLI_USAGE_SCAN_JUMP                       "            -J or -proxy*: through the jump host, the target's keys\n"
/* proxy/sshproxy.c: a fatal error of the jump host's connection carries
 * its host and port, so a refusal shows which -proxyhostkey it needs */
#define KT_PROXY_HOP_FATAL                           "jump host %s port %d: %s"
/* accept-new stores nothing: the host and port have a key of another type
 * (the types, comma-separated); the question follows */
#define KT_HOSTKEY_ACCEPTNEW_OTHER                   "Host key not stored (accept-new): a key of another type (%s) is stored for %s port %d"
/* the unknown-key question: the types already stored for this host and port */
#define KT_HOSTKEY_OTHER_TYPES_STORED                "A key of another type is stored for this server: %s."
/* weakcrypto=refuse: stored host keys of types below the "warn below here"
 * entry are left out of the offer (%s: their fingerprints, comma-separated).
 * New-host-key prompt and Event Log. */
#define KT_WEAKCRYPTO_STORED_NOT_OFFERED             "Stored host key below \"warn below here\", not offered (weakcrypto=refuse): %s."
/* weakcrypto=refuse: the first KEXINIT has no entry above the "warn below
 * here" entry in a list (%s: "cipher", "MAC", ...). The connection ends. */
#define KT_WEAKCRYPTO_NONE_ABOVE                     "No %s above \"warn below here\" (weakcrypto=refuse)"
/* weakcrypto=refuse: every manual host key of the session is of a type
 * below the "warn below here" entry. The connection ends. */
#define KT_WEAKCRYPTO_PINNED_BELOW                   "Pinned host key type %s: below \"warn below here\" (weakcrypto=refuse)"
/* Host key migration from stored keys below the "warn below here" entry
 * (kitty_hkverify.h). kitty.exe's "Migrate host key" message box: host and
 * port, L_STORED with one stored key per line, L_SERVER with the server's
 * key, PLAN (%s: the server's type), QUESTION. */
#define KT_HKMIG_TITLE                               "Migrate host key"
#define KT_HKMIG_L_STORED                            "Stored host keys, all below \"warn below here\":"
#define KT_HKMIG_L_SERVER                            "Server host key above \"warn below here\", not stored:"
#define KT_HKMIG_PLAN                                "Host key migration: connection checked against every stored key listed above, login, %s key stored, stored keys listed above removed."
#define KT_HKMIG_QUESTION                            "Migrate host key?"
/* klink, kscp, ksftp without -migrate-hostkey: the notice before the host
 * key question */
#define KT_HKMIG_CONSOLE_NOTICE                      "Host key migration with the stored key: option -migrate-hostkey"
/* the migration's Event Log lines (also on standard error in the console
 * tools). START: %s the stored types offered. RESTART: kitty.exe's Yes. OK:
 * %s the new type, %s the stored type of the first key exchange.
 * FAIL: %s the server's type. */
#define KT_HKMIG_START                               "Host key migration: first key exchange with the stored host key types %s"
#define KT_HKMIG_RESTART                             "Host key migration: the session restarts"
#define KT_HKMIG_OK                                  "Host key migration: %s stored, server verified with the stored %s key"
#define KT_HKMIG_FAIL                                "Host key migration: the server's %s key does not match the stored key. Nothing stored, nothing removed."
/* the migration ends before the login: the server lists none of the stored
 * types, or no host key type above the "warn below here" entry */
#define KT_HKMIG_NOT_POSSIBLE                        "Host key migration not possible: the server has no host key of a stored type"
#define KT_HKMIG_NO_NEW                              "Host key migration not possible: the server has no host key type above the \"warn below here\" entry"
/* the pinned host key migration (kitty/kitty_hkverify.h) */
#define KT_HKMIG_PIN_TITLE                           "Migrate pinned host key"
#define KT_HKMIG_PIN_L_SESSION                       "Session"
#define KT_HKMIG_PIN_L_PINNED                        "Pinned host keys, all below \"warn below here\":"
#define KT_HKMIG_PIN_L_SERVER                        "Server host keys above \"warn below here\": not known before the connection"
#define KT_HKMIG_PIN_PLAN                            "Host key migration: connection checked against every pinned key listed above, login, the server's keys above the \"warn below here\" entry pinned in the session, pinned keys listed above removed."
#define KT_HKMIG_PIN_QUESTION                        "Migrate pinned host key?"
#define KT_HKMIG_PIN_START                           "Host key migration: first key exchange with the pinned host key types %s"
#define KT_HKMIG_PIN_OK                              "Host key migration: %s pinned, server verified with the pinned %s key"
#define KT_HKMIG_PIN_FAIL                            "Host key migration: the server's %s key does not match the pinned key. Session unchanged."
#define KT_HKMIG_PIN_REMOVED                         "Host key migration: pinned %s key removed"
#define KT_HKMIG_PIN_SAVED                           "Host key migration: session %s saved"
#define KT_HKMIG_PIN_NOT_SAVED                       "Host key migration: session %s not saved: %s"
#define KT_HKMIG_PIN_GONE                            "no session file"
#define KT_HKMIG_PIN_OPTION                          "Host key migration of the pinned keys: option -migrate-hostkey with -load %s"
#define KT_HKMIG_PIN_HINT                            "Pinned host key type %s: below \"warn below here\". Change: Connection > SSH > Host keys, Host keys or fingerprints to accept."
/* each stored key of a weak type, removed after the new key is stored: %s
 * the key type */
#define KT_HKMIG_REMOVED                             "Host key migration: %s key removed"
/* -migrate-hostkey with hostkeymigration=no: the connection ends */
#define KT_HKMIG_DISABLED                            "Host key migration disabled (hostkeymigration=no)"
/* weakcrypto=refuse, Change Settings: the new lists leave no common
 * algorithm with the server above the "warn below here" entry. %s: the list
 * kind. */
#define KT_WEAKCRYPTO_REKEY_TITLE                    "Apply settings"
#define KT_WEAKCRYPTO_REKEY_CONFIRM                  "No common %s with the server above the \"warn below here\" entry (weakcrypto=refuse).\n\nYes: apply the settings.\nNo: back to the settings."
#define KT_HKSCAN_STORED_BELOW                       "stored, below \"warn below here\""
#define KT_WEAKCRYPTO_REKEY_WARN                     "The key exchange after Apply ends the session."
/* readonly=yes: accept-new uses the key for this connection only */
#define KT_HOSTKEY_ACCEPTNEW_RO                      "Host key not stored (readonly=yes): %s, %s port %d"
/* readonly=yes: the host-key question (the box, the terminal's and the
 * console's) offers this connection only */
#define KT_HOSTKEY_RO_NOT_STORED                     "The host key store is read-only (readonly=yes): the key is not stored."
#define KT_HOSTKEY_RO_CONNECT_ONCE_Q                 "Connect once? (y/n, Return cancels)"
/* the host key update (kitty_hostkeys00_ssh.c, OpenSSH's hostkeys-00): one
 * Event Log line per outcome; klink, kscp and ksftp write it to standard
 * error too. %s = type and fingerprint as accept-new's record shows them */
#define KT_HOSTKEY_UPDATE_STORED                     "Host key stored (proven by the server): %s, %s port %d"
/* hostkeys-00: an offered key that is not taken, %s the key type, then host and port */
#define KT_HOSTKEY_UPDATE_SKIP_DSA                   "Host key not taken from the server's offer: %s proves itself with SHA-1 only (%s port %d)"
#define KT_HOSTKEY_UPDATE_SKIP_WARN                  "Host key not taken from the server's offer: %s is below the warn line of this session's host-key list (%s port %d)"
#define KT_HOSTKEY_UPDATE_REPLACED                   "Host key replaced (proven by the server): %s, was %s, %s port %d"
#define KT_HOSTKEY_UPDATE_REMOVED                    "Host key removed (no longer offered by the server): %s, %s port %d"
#define KT_HOSTKEY_UPDATE_FAILED                     "Host key not stored (the server's proof failed): %s, %s port %d"
#define KT_HOSTKEY_UPDATE_REFUSED                    "Host keys not updated (the server refused the proof request): %s port %d"
/* hostkeys-00 received, the update does not run: why (host, port) */
#define KT_HOSTKEY_UPDATE_OFF                        "Host keys not updated (updatehostkeys=no): %s port %d"
#define KT_HOSTKEY_UPDATE_READONLY                   "Host keys not updated (readonly=yes): %s port %d"
#define KT_HOSTKEY_UPDATE_MANUAL                     "Host keys not updated (the host key is configured manually): %s port %d"
#define KT_HOSTKEY_UPDATE_ONCE                       "Host keys not updated (the host key was accepted for this connection only): %s port %d"
#define KT_HOSTKEY_UPDATE_CERT                       "Host keys not updated (the host was verified by a certificate): %s port %d"
#define KT_HOSTKEY_UPDATE_MIGRATION                  "Host keys not updated (host key migration in this connection): %s port %d"
#define KT_HOSTKEY_UPDATE_UNREADABLE                 "Host keys not updated (the server's key list could not be read): %s port %d"
/* hostkeyspertype 2 or more: a proven key stored beside the stored key(s) of
 * its type (the key number, the new key, key 1 of its type). Key 2 moved to
 * key 1's value once key 1 was removed. */
#define KT_HOSTKEY_UPDATE_ADDED                      "Host key stored as key %d of its type (proven by the server): %s, beside %s, %s port %d"
#define KT_HOSTKEY_UPDATE_PRIMARY                    "Host key made primary (the old key is no longer offered): %s, %s port %d"
/* the limit hostkeyspertype blocks a change of one type: the server lists
 * more keys of the type than it allows, or the key that verified the
 * connection takes the place a new key needs. The host, the port, the
 * limit, the type. Then one line per stored key and per offered key of the
 * type (a fingerprint each). */
#define KT_HOSTKEY_UPDATE_OVERLIMIT                  "Host keys not updated for %s port %d: the limit \"Keys per type and host\" (%d) blocks the change of the %s keys."
#define KT_HOSTKEY_UPDATE_OVERLIMIT_STORED           "  Stored: %s"
#define KT_HOSTKEY_UPDATE_OVERLIMIT_OFFERED          "  Offered: %s"
/* updatehostkeys=ask: no answer (a key to store, a key to remove), or the
 * answer "Change nothing" */
#define KT_HOSTKEY_UPDATE_UNANSWERED                 "Host key not stored (updatehostkeys=ask, not answered): %s, %s port %d"
#define KT_HOSTKEY_UPDATE_KEPT_UNANSWERED            "Host key kept (updatehostkeys=ask, not answered): %s, %s port %d"
#define KT_HOSTKEY_UPDATE_KEPT_UNANSWERED_RM         "Host key kept (updatehostkeys=askremove, not answered): %s, %s port %d"
#define KT_HOSTKEY_UPDATE_DECLINED                   "Host key not stored (declined): %s, %s port %d"
#define KT_HOSTKEY_UPDATE_KEPT                       "Host key kept (declined): %s, %s port %d"
/* updatehostkeys=yes, kitty.exe: the notice for every key the update stores
 * (a key beside a stored key of its type, or the first key of a type) */
#define KT_HK00_NOTICE_TITLE                         "New host key stored"
#define KT_HK00_NOTICE_TEXT                          "%s port %d\nNew:    %s\nBeside: %s"
#define KT_HK00_NOTICE_TEXT_TYPE                     "%s port %d\nNew: %s"
/* hostkeyspertype=1: the new key replaced the stored one */
#define KT_HK00_NOTICE_TEXT_REPLACED                 "%s port %d\nNew: %s\nReplaced: %s\n\"Keys per type and host\" is 1: the new key replaces the stored one."
/* updatehostkeys=ask: the facts, one line per change - klink's console and
 * kitty.exe's terminal ("Prompt in the terminal") */
#define KT_HK00_Q_HEAD                               "The server %s port %d offers changes to its host keys:"
#define KT_HK00_Q_NEW                                "  New key (proven by the server): %s"
#define KT_HK00_Q_BESIDE                             "  Stored key of this type:        %s"
#define KT_HK00_Q_GONE                               "  No longer offered, to remove:   %s"
/* ... the console's question and the terminal's hint to the notice */
#define KT_HK00_Q_CONSOLE                            "Apply these changes? (y/n, Return changes nothing) "
#define KT_HK00_T_HINT                               "Apply or change nothing on the notice near the clock."
/* ... and that notice (kitty.exe) */
#define KT_HK00_ASK_TITLE                            "Host key changes offered"
#define KT_HK00_ASK_HEAD                             "%s port %d"
#define KT_HK00_ASK_NEW                              "New:    %s"
#define KT_HK00_ASK_BESIDE                           "Beside: %s"
#define KT_HK00_ASK_GONE                             "Remove: %s"
#define KT_HK00_ASK_APPLY                            "Apply"
#define KT_HK00_ASK_NOTHING                          "Change nothing"
/* ssh/common.c: a changed key with two or more stored keys of its type (the
 * count, the type, the product name). One line per stored key. The line
 * before the batch-mode stop, so the terminal shows it too. */
#define KT_HOSTKEY_MISMATCH_N                        "The host key does not match any of the %d %s keys %s has stored for this server:"
#define KT_HOSTKEY_MISMATCH_N_KEY                    "Stored key %d: %s, first seen %s"
#define KT_HOSTKEY_REPLACES_ALL                      "Accepting the new key replaces all %d stored %s keys."
/* crypto/openssh-certs.c: a host certificate without names is valid for no
 * host (OpenSSH 10.3) - the reason in the Terminal Window's Event Log
 * ("Rejected host key certificate: ..."), and the certificate's info text
 * (kittygen's "Certificate info...", kittygen-cli cert-info, the host key
 * box) where its names would be */
#define KT_CERT_NO_HOST_NAMES_REFUSED                "Certificate holds no host names: KiTTY++, like OpenSSH 10.3 and later, " \
        "accepts it for no host (\"Accept certificates without names\" is off for its CA)"
#define KT_CERT_INFO_WARNING_KEY                     "Warning"
/* ssh/common.c, the host key prompt: a host certificate from a TRUSTED CA
 * refused only because it holds no server name (PuTTY's text for this case
 * reads "signed by a different certification authority") */
#define KT_CERT_PROMPT_NAMELESS_FMT                  "which was signed by \"%s\", a certification authority %s " \
        "trusts for this server, but holds no server name. %s refuses such certificates, as " \
        "OpenSSH 10.3 and later do, unless the authority's entry allows them: Application > Security > " \
        "Certificate Authorities, \"Accept certificates without names (any host in Valid " \
        "hosts)\"."
#define KT_CERT_PROMPT_NAMELESS_MEANS                "This means that either the server's administrator " \
        "issued a certificate without the server's name, or you have actually connected to " \
        "another computer pretending to be the server."
#define KT_CERT_INFO_NO_HOST_NAMES                   "No host names: KiTTY++, like OpenSSH 10.3 and later, accepts this certificate " \
        "for no host. A stolen copy would let a server pose as any host."
#define KT_CERT_INFO_NO_USER_NAMES                   "No user names: OpenSSH 10.3 and later accept this certificate for no user."
/* ssh/ca-config.c: a CA record's exception, off by default, the warning
 * line under it */
#define KT_CA_NAMELESS_CHECKBOX                      "Accept certificates without names (any host in Valid hosts)"
#define KT_CA_NAMELESS_WARNING                       "Not recommended: a stolen certificate without names lets one server " \
        "pose as any host."
/* ssh/ca-config.c: a CA record's exception for DSA host certificates, off
 * by default. crypto/openssh-certs.c: the refusal without it */
#define KT_CA_DSA_CHECKBOX                           "Accept DSA host certificates (ssh-dss-cert, SHA-1)"
#define KT_CERT_DSA_REFUSED                          "DSA host certificate refused: \"Accept DSA host certificates\" is " \
        "off for this CA"
/* a host certificate of any type signed by a DSA CA key */
#define KT_CERT_DSA_CA_REFUSED                       "DSA CA signature refused: \"Accept DSA host certificates\" is " \
        "off for this CA"
/* ssh/kex2-client.c: a trusted CA's key type below the "warn below here"
 * entry of the session's Host keys list */
#define KT_CERT_CA_BELOW_REFUSED                     "CA key type %s below the \"warn below here\" entry " \
        "(weakcrypto=refuse)"
/* kitty/kitty_hostkey_verify.c: a stored host name klink cannot take */
#define KT_HKV_BAD_HOST                              "Host name with a space, a quote or a leading \"-\": not " \
        "passed to klink"
/* windows/dialog.c: the host key box - an unknown key, a changed key, a
 * certificate no trusted authority signed, the changes of
 * updatehostkeys=ask. The detail field is label TAB value. */
#define KT_HKD_UNKNOWN_CAP                           "Unknown host key"
#define KT_HKD_UNKNOWN_TEXT                          "The key %s port %d presents is not stored. Check its fingerprint before you store it."
#define KT_HKD_CHANGED_CAP                           "Host key CHANGED"
#define KT_HKD_CHANGED_TEXT                          "The key of %s port %d differs from the stored key."
#define KT_HKD_CHANGED_TEXT_N                        "The key of %s port %d matches none of the %d stored %s keys. Replace key replaces them all."
#define KT_HKD_CHANGED_WARN                          "Someone may be intercepting this connection. Cancel is the only safe choice."
#define KT_HKD_CERT_TEXT                             "The certified key of %s port %d is not signed by a trusted authority."
#define KT_HKD_NEW_CAP                               "Host key changes offered"
#define KT_HKD_NEW_TEXT                              "%s port %d offers changes to its host keys. The server proved each new key."
#define KT_HKD_L_HOST                                "Host"
#define KT_HKD_L_PORT                                "Port"
#define KT_HKD_L_TYPE                                "Key type"
#define KT_HKD_L_SHA256                              "SHA256"
#define KT_HKD_L_MD5                                 "MD5"
#define KT_HKD_L_STORED                              "Stored"
#define KT_HKD_L_FULLKEY                             "Full key"
#define KT_HKD_L_PRESENTED                           "Presented"
#define KT_HKD_L_STOREDN                             "Stored key %d"
#define KT_HKD_L_FIRSTSEEN                           "First seen"
#define KT_HKD_L_LASTWRITTEN                         "Last written"
#define KT_HKD_L_FULLKEY_P                           "Full key (presented)"
#define KT_HKD_L_NEWKEY                              "New key"
#define KT_HKD_L_STOREDTYPE                          "Stored key, type"
#define KT_HKD_L_AFTER                               "After this"
#define KT_HKD_L_AFTER_FMT                           "%d keys of type %s"
#define KT_HKD_L_REMOVE                              "To remove"
#define KT_HKD_L_FULLKEY_N                           "Full key (new)"
/* values and sub-labels of the detail field, as the approved mock-ups show
 * them: the type and its bits, an MD5 under a SHA256, a stored key of
 * another type, the first seen of one of two stored keys */
#define KT_HKD_V_TYPE                                "%s, %d bits"
#define KT_HKD_V_MD5                                 "MD5 %s"
#define KT_HKD_V_STORED_OTHER                        "%s, first seen %s"
#define KT_HKD_L_FIRSTSEEN_SUB                       "  first seen"
#define KT_HKD_HELP                                  "Help"
#define KT_HKD_ONCE                                  "Connect once"
#define KT_HKD_STORE                                 "Store key"
#define KT_HKD_REPLACE                               "Replace key"
#define KT_HKD_CANCEL                                "Cancel"
#define KT_HKD_APPLY                                 "Apply"
#define KT_HKD_NOTHING                               "Change nothing"

/* cmdline.c: -masterpwfile */
#define KT_CLI_MPWFILE_CONFLICT                      "-masterpwfile conflicts with PortablePasswordProtection=dpapi" \
        " in kitty.ini: that store protects passwords with Windows" \
        " DPAPI and has no master password. Remove one of the two."
#define KT_CLI_MPWFILE_OPEN_FAILED                   "unable to open master-password file '%s'"
#define KT_CLI_MPWFILE_READ_FAILED                   "unable to read a master password from file '%s'"
#define KT_CLI_MPWFILE_STDIN_EMPTY                   "-masterpwfile -: no master password on standard input" \
        " (the first line is taken)"
#define KT_CLI_MPWFILE_STDIN_TOO_LONG                "-masterpwfile -: the first line of standard input is longer than" \
        " %d characters - no master password is that long. Nothing of it was used."
/* the file's permissions (kitty_fileperm.c): as Windows OpenSSH checks a key */
#define KT_CLI_MPWFILE_PERM_READABLE                 "master-password file '%s' is readable by %s - refused." \
        " Make it readable by you alone:\n  icacls \"%s\" /inheritance:r /grant:r \"%%USERNAME%%\":R"
#define KT_CLI_MPWFILE_PERM_OWNER                    "master-password file '%s' is owned by %s - refused." \
        " It must be owned by you (or Administrators):\n  takeown /f \"%s\""
#define KT_CLI_MPWFILE_PERM_NOACL                    "master-password file '%s' is on a drive without" \
        " file permissions (FAT or exFAT, e.g. a USB stick), so anyone can read it - refused." \
        " Keep it on an NTFS drive, or pipe it in: -masterpwfile -"
#define KT_CLI_MPWFILE_PERM_NULLDACL                 "master-password file '%s' has no permission list," \
        " so everyone has full access - refused. Make it readable by you alone:\n" \
        "  icacls \"%s\" /inheritance:r /grant:r \"%%USERNAME%%\":R"
#define KT_CLI_MPWFILE_PERM_UNKNOWN                  "master-password file '%s': its permissions could not" \
        " be read (%s) - refused"
/* klink, kscp, ksftp: the master-password prompt (kitty_console_mpw.c) */
#define KT_CLI_MPW_PROMPT                            "Master password for the KiTTY++ settings: "
#define KT_CLI_MPW_WRONG_FINAL                       "Wrong master password - giving up.\n"
#define KT_CLI_MPW_STORE_FAILED_FMT                  "The master password could not be set up: its check value " \
        "could not be stored: %s. The password was not saved.\n"
#define KT_CLI_MPW_WRONG_SUPPLIED                    "The master password from -masterpwfile is wrong.\n"
#define KT_CLI_MPW_NEEDED_BATCH                      "A stored password is protected by the KiTTY++ master" \
        " password, and -batch allows no prompt. Hand it over using -masterpwfile <file>" \
        " or -masterpwfile - (first line of standard input).\n"
#define KT_CLI_MPW_NEEDED_NOCONSOLE                  "A stored password is protected by the KiTTY++ master" \
        " password, and standard input is not a console for a prompt. Hand it over using" \
        " -masterpwfile <file> or -masterpwfile - (first line of standard input).\n"

/* logging.c: Event Log lines */
#define KT_LOG_FOLDER_CREATED                        "Created the missing log folder %s"
/* the session log could not be opened (dialog.c win_gui_logging_error): a
 * notice; the Event Log line is logging.c's own */
#define KT_CAP_LOG_OPEN_FAILED                       "KiTTY++ session log"
#define KT_LOG_OPEN_FAILED_FMT                       "%s\nThe session goes on without a log."
/* log rotation (hknet/KiTTY#92), one line when it is set up: the name
 * cannot change (notable), or the real interval (routine) */
#define KT_LOG_ROTATION_OFF                          "Log rotation off: the log file name contains no date " \
        "or time (&Y, &M, &D, &T) - each rotation would overwrite " \
        "the log"
#define KT_LOG_ROTATION_EVERY_UNIT                   "Log rotation: a new log file every %s (the time " \
        "fields in its name)"
#define KT_LOG_ROTATION_EVERY_SECS                   "Log rotation: a new log file every %d s (the " \
        "rotation delay)"
#define KT_LOG_ROTATION_UNIT_SECOND                  "second"
#define KT_LOG_ROTATION_UNIT_MINUTE                  "minute"
#define KT_LOG_ROTATION_UNIT_HOUR                    "hour"
#define KT_LOG_ROTATION_UNIT_DAY                     "day"
#define KT_LOG_ROTATION_UNIT_MONTH                   "month"
#define KT_LOG_ROTATION_UNIT_YEAR                    "year"
#define KT_LOG_TIMESTAMP_EMPTY                       "Log timestamp: that strftime pattern produces nothing, " \
        "so lines are not being stamped - check the format in " \
        "Session > Logging"

/* kitty/kitty_logkeep.c: log retention (cyd01/KiTTY#439). One line per run
 * that deleted anything, in the Application event log and the session's own
 * Event Log. %d = files deleted, %lu = kilobytes freed, first %s = the rule
 * or rules that deleted them (the two RULE texts below, joined by ", "),
 * second %s = the file pattern searched, folder included. */
#define KT_LOGKEEP_DELETED                           "Log retention: deleted %d log file(s), %lu KB, %s - pattern %s"
#define KT_LOGKEEP_RULE_DAYS                         "older than %d days"
#define KT_LOGKEEP_RULE_MB                           "total over %d MB"

/* terminal/kitty_clipboard.c, terminal.c: remote clipboard (OSC 52, OSC 5522, far2l) */
#define KT_CLIP_WHAT_FAR2L                           "A far2l clipboard payload"
#define KT_CLIP_WHAT_OSC52                           "A remote clipboard write (OSC 52)"
#define KT_CLIP_WHAT_OSC5522                         "A clipboard request (OSC 5522)"
/* far2l: the modeless permission box (kitty/kitty_far2l.c,
 * caption KT_CAP_KITTYPP), and the Event Log lines of the read gate (%d =
 * bytes handed out). */
#define KT_CLIP_FAR2L_ALLOW_Q                        "far2l wants to read/write the Windows clipboard."
#define KT_CLIP_FAR2L_ALLOW                          "Allow"
#define KT_CLIP_FAR2L_DENY                           "Deny"
#define KT_CLIP_FAR2L_ALWAYS                         "Always allow this far2l"
#define KT_CLIP_FAR2L_LOG_READ                       "far2l read the clipboard (%d bytes)."
#define KT_CLIP_FAR2L_LOG_REFUSED                    "far2l clipboard read refused: no paste sent in the last 5 seconds."
#define KT_CLIP_FAR2L_LOG_DATAID                     "far2l checked the clipboard by its data ID."
/* the Terminal Window's Event Log, terminal.c (term_update): a program in the
 * terminal takes the mouse (DECSET 1000/1002/1003) or the mouse comes back.
 * %d = the mode, %s = the sequence or event that changed it ("CSI ?1002 h",
 * "Reset terminal in the menu" ...), then the coordinates (taken only).
 * _SHIFT while "Shift overrides application's use of mouse" is on. */
#define KT_TERM_LOG_MOUSE_TAKEN_SHIFT                "The program in the terminal now gets the mouse (mode %d by %s, %s). Selecting and pasting with the mouse need Shift."
#define KT_TERM_LOG_MOUSE_TAKEN                      "The program in the terminal now gets the mouse (mode %d by %s, %s). Selecting and pasting with the mouse go to the program."
#define KT_TERM_LOG_MOUSE_RELEASED                   "The mouse is back with the terminal (%s). Selecting and pasting with the mouse work as usual."
#define KT_TERM_LOG_MOUSE_SGR                        "SGR coordinates"
#define KT_TERM_LOG_MOUSE_URXVT                      "urxvt coordinates"
#define KT_TERM_LOG_MOUSE_CLASSIC                    "classic coordinates"
/* far2l key events: the title suffix while they are on (window.c, wide: it
 * goes on after the codepage conversion) and the notices when they turn on
 * and off (kitty/kitty_hostnotify.c, titled with the session name). */
#define KT_FAR2L_TITLE_KEYS                          L" [far2l keys]"
#define KT_FAR2L_KEYS_NOTICE_ON                      "Keyboard: all keys go to far2l on the host. " \
        "KiTTY++ shortcuts are off until far2l ends."
#define KT_FAR2L_KEYS_NOTICE_OFF                     "Keyboard: far2l ended. KiTTY++ shortcuts are back."
/* Shared by OSC 52 and OSC 5522 writes: the modeless Yes/No box (No is the
 * default); its field identifies the session (KT_OSC52_WHERE_*). */
#define KT_CLIP_WRITE_ALLOW_Q                        "The remote host wants to set the clipboard.\n" \
        "Allow it?\n\n" \
        "Yes allows it for the rest of the session.\n" \
        "No refuses it for the rest of the session."
/* balloon notices */
#define KT_CLIP_NOTICE_TOO_MUCH                      "Too much data arrived for the clipboard in one go, so it " \
        "was not copied. Nothing was pasted in part.\n" \
        "Click here for the Terminal Window's Event Log, which lists every one of " \
        "these (this notice is rate-limited)."
#define KT_CLIP_NOTICE_READ_NOTITLE                  "A server has read your clipboard.\n" \
        "Shown here because this window has no title bar to mark."
#define KT_CLIP_NOTICE_WRITE_NOTITLE                 "A server has changed your clipboard.\n" \
        "Shown here because this window has no title bar to mark."
#define KT_CLIP_NOTICE_WRITE_REPEATED                "A server is repeatedly changing your clipboard. The extra " \
        "changes are being ignored.\n" \
        "Click here to stop this server changing it at all."
#define KT_CLIP_NOTICE_READ_EXPIRED                  "Permission to read the clipboard has expired."
#define KT_CLIP_NOTICE_READ_REFUSED                  "A server asked to read your clipboard. " \
        "It was refused.\n" \
        "Click here for the Terminal Window's Event Log (this notice is " \
        "rate-limited)."
#define KT_CLIP_NOTICE_READ_GRANTED                  "This server may now read your clipboard. " \
        "The title bar shows it while that lasts."
/* Event Log lines */
#define KT_CLIP_LOG_DROPPED_MORE                     "%s was too large and was dropped; %d further " \
        "payload%s also dropped"
#define KT_CLIP_LOG_DROPPED                          "%s was too large and was dropped"
#define KT_CLIP_LOG_WRITE_RATE_MORE                  "Remote clipboard write ignored: more than the " \
        "permitted number in one second; %d further write%s " \
        "also ignored"
#define KT_CLIP_LOG_WRITE_RATE                       "Remote clipboard write ignored: more than the " \
        "permitted number in one second"
#define KT_CLIP_LOG_WRITE_EMPTY                      "Remote clipboard write ignored: empty payload"
#define KT_CLIP_LOG_WRITE_NO_FOCUS                   "Remote clipboard write ignored: " \
        "the window does not have focus"
/* OSC 5522 writes. Phrasing follows kitty's own log lines ("Malformed OSC
 * 5522 ...", "... aborting the write request"); the protocol status code sent
 * to the application is appended in brackets. */
#define KT_CLIP_LOG_WRITE_5522_INVALID               "Malformed OSC 5522 write request, aborting (EINVAL)"
#define KT_CLIP_LOG_WRITE_5522_TOO_BIG               "Clipboard write request exceeds the size limit (%d MB), " \
        "aborting (EFBIG)"
#define KT_CLIP_LOG_WRITE_5522_TOO_BIG_TYPES         "Clipboard write request has too many MIME types or " \
        "aliases, aborting (EFBIG)"
#define KT_CLIP_LOG_WRITE_5522_FAILED                "Clipboard write failed: could not open the clipboard (EIO)"
#define KT_CLIP_LOG_WRITE_5522_SET                   "Clipboard set by OSC 5522 write request: %s, %lu bytes"
#define KT_CLIP_LOG_READ_REFUSED_MORE                "Clipboard read refused (%s); %d further " \
        "request%s also refused"
#define KT_CLIP_LOG_READ_REFUSED                     "Clipboard read refused (%s)"
#define KT_CLIP_LOG_READ_SENT                        "Clipboard sent to the server on request " \
        "(%d character%s; %d read%s served in this window)"
#define KT_CLIP_LOG_READ_SENT_5522                   "Clipboard sent to the server on request over OSC 5522 " \
        "(%d character%s%s%s; %d read%s served in this window)"
#define KT_CLIP_LOG_READ_SENT_5522_IMAGE             "Clipboard image sent to the server on request over OSC 5522 " \
        "(PNG, %lu bytes%s%s; %d read%s served in this window)"
#define KT_CLIP_LOG_PROGRAM_CALLS_ITSELF             ", program calls itself "
/* the read dialog's preview line when the clipboard holds an image, not text */
#define KT_CLIP_PREVIEW_IMAGE                        "[PNG image, %lu bytes]"
/* OSC 5522 paste events (private mode 5522) */
#define KT_CLIP_LOG_PASTE_EVENTS_ON                  "OSC 5522 paste events enabled by the application, " \
        "tokens for %d minutes"
#define KT_CLIP_LOG_PASTE_EVENTS_ON_NOLIMIT          "OSC 5522 paste events enabled by the application"
#define KT_CLIP_LOG_PASTE_EVENTS_OFF                 "OSC 5522 paste events disabled by the application"
#define KT_CLIP_LOG_PASTE_TOKENS_EXPIRED             "OSC 5522 paste events: token privilege expired after " \
        "%d minutes, reads now ask"
#define KT_CLIP_LOG_PASTE_EVENT_SENT                 "Paste event sent to the application: %s"
#define KT_CLIP_LOG_PASTE_EVENT_EMPTY                "clipboard empty"
#define KT_CLIP_LOG_PASTE_EVENT_DENIED               "Paste event not sent: clipboard reads set to Deny, " \
        "pasted as text"
#define KT_CLIP_LOG_APPROVAL_WITHDRAWN               "Clipboard approval withdrawn: the limit on " \
        "reads served in this window was reached"
#define KT_CLIP_LOG_PERMISSION_WITHDRAWN             "Clipboard permission withdrawn: the limit on " \
        "reads served in this window was reached"
#define KT_CLIP_LOG_DENY_SAVED                       "Clipboard reads set to Deny for this " \
        "host, and saved in the session"
#define KT_CLIP_LOG_DENY_UNSAVED                     "Clipboard reads refused for the rest of " \
        "this session; no saved session to store it in"
/* the "(why)" of a refused read, as logged */
#define KT_CLIP_WHY_DENY_SETTING                     "reads are set to Deny"
#define KT_CLIP_WHY_NO_FOCUS                         "window not focused"
#define KT_CLIP_WHY_REFUSED_EARLIER                  "refused earlier, and that still applies"
#define KT_CLIP_WHY_PROGRAM_TOO_SOON                 "approved program asked again sooner than " \
        "the minimum gap allows"
#define KT_CLIP_WHY_PROGRAM_LIMIT                    "approved program reached the read limit"
/* reads set to Allow: "Most reads per window" reached */
#define KT_CLIP_WHY_ALLOW_LIMIT                      "reads set to Allow reached the read limit of this window"
#define KT_CLIP_WHY_TOO_SOON                         "asked again sooner than the minimum gap " \
        "allows"
#define KT_CLIP_WHY_DIALOG_OPEN                      "a clipboard dialog is already open"
#define KT_CLIP_WHY_ASKING_REPEATEDLY                "asking repeatedly; not prompting again yet"
#define KT_CLIP_WHY_UNAVAILABLE                      "the clipboard was not available (another " \
        "program has it open); not asking this time"
#define KT_CLIP_WHY_USER_NO                          "the user said no"

/* windows/dialog.c: the configuration box, the About box, inline confirmations */
#define KT_DLG_UNNAMED_SETTING                       "(unnamed setting)"
#define KT_DLG_INVALID_SETTINGS                      "Session \"%s\" contains %d setting%s this version cannot " \
        "represent:\n\n%s%s\n\nThe default%s been used instead. Saving " \
        "the session will store the corrected value%s."
#define KT_DLG_LOADED_SESSION                        "Currently loaded session: %s"
#define KT_DLG_QUICK_CONNECT_ACTIVE                  "Quick Connect Mode active"
#define KT_DLG_TAB_SESSION                           "Session"
#define KT_DLG_TAB_APPLICATION                       "Application"
/* About box. KT_DLG_ABOUT_TESTBUILD expands KITTY_TEST_BUILD_LABEL (a build
 * define, used only under #ifdef KITTY_TEST_BUILD_LABEL) and KT_DLG_ABOUT_PUTTY
 * and KT_DLG_ABOUT_PORT expand PUTTY_COPYRIGHT_DETAILS and
 * SHORT_COPYRIGHT_DETAILS (licence.h): all are resolved where the
 * macro is used, not here. */
#define KT_DLG_ABOUT_NETDEBUG                        "\r\n*** NETDEBUG BUILD - the Terminal Window's Event Log is teed to " \
        "%USERPROFILE%\\kitty_netdebug.log ***"
#define KT_DLG_ABOUT_TESTBUILD                       "\r\n*** TEST BUILD: " KITTY_TEST_BUILD_LABEL " ***"
#define KT_DLG_ABOUT_RESTRICTED                      "\r\n\r\nRunning with a restricted process ACL: other programs " \
        "under your account cannot open this process."
#define KT_DLG_ABOUT_FMT                             "%s\r\n\r\n%s%s%s%s\r\n\r\n%s\r\n\r\n%s\r\n\r\n%s\r\n\r\n%s\r\n\r\n%s" \
        "\r\n\r\n%s"
#define KT_DLG_ABOUT_PORT                            "KiTTY++ \xc2\xa9 " SHORT_COPYRIGHT_DETAILS " " \
        "\xe2\x80\x94 https://github.com/hknet/KiTTY"
#define KT_DLG_ABOUT_KITTY                           "KiTTY \xc2\xa9 2007-2013 Cyril Dupont \xe2\x80\x94 https://www.9bis.net/kitty/"
#define KT_DLG_ABOUT_PUTTY                           "Based on PuTTY \xc2\xa9 " PUTTY_COPYRIGHT_DETAILS ". All rights reserved."
#define KT_DLG_ABOUT_FAR2L                           "far2l terminal extensions from putty4far2l " \
        "(Ivan Sorokin, unxed, Ivan Shatsky); far2l \xe2\x80\x94 elfmz."
#define KT_DLG_ABOUT_RUTTY                           "Session scripting from the RuTTY patch \xc2\xa9 2013-2014 " \
        "Ernst Dijk."
/* Inline (typed) SSH confirmations, written into the terminal */
#define KT_DLG_CONNECT_ONCE                          "Connecting once; the key was not cached.\r\n"
#define KT_DLG_ABANDONED                             "Connection abandoned.\r\n"
#define KT_DLG_ABANDONED_NL                          "\r\nConnection abandoned.\r\n"
/* the server closed while the host-key (or weak-algorithm) question was open:
 * the session's closing error, and the line for an SSH layer already gone */
#define KT_DLG_PEER_CLOSED_MSG                       "Server closed the connection before the question was " \
        "answered: nothing was stored"
#define KT_DLG_PEER_CLOSED                           "\r\n" KT_DLG_PEER_CLOSED_MSG ".\r\n"
#define KT_DLG_KEY_REPLACED                          "\r\nStored host key replaced. Continuing.\r\n"
#define KT_DLG_KEY_KEPT_ONCE                         "\nKeeping the previously stored key; continuing this once " \
        "(you will be asked again next time).\n"
#define KT_DLG_HOSTKEY_LIVE_ABANDONED                "Host key confirmation cannot be shown during an active " \
        "session. Connection abandoned.\r\n"
#define KT_DLG_HOSTKEY_NEW_PROMPT                    "Are you sure you want to continue connecting " \
        "(type \"yes\" to accept and cache the key, \"once\" to connect " \
        "without caching, anything else to cancel)? "
#define KT_DLG_WEAKALG_LIVE_ABANDONED                "Weak-algorithm confirmation cannot be shown during an active " \
        "session. Connection abandoned.\r\n"
#define KT_DLG_WEAKKEY_LIVE_ABANDONED                "Weak-key confirmation cannot be shown during an active " \
        "session. Connection abandoned.\r\n"
#define KT_DLG_WEAK_ACCEPT_PROMPT                    "To accept the risk and continue, type \"yes\" " \
        "(anything else cancels): "
/* Changed host key, the two-step flow. KCH_HL / KCH_RST are the bold-red
 * SGR escapes dialog.c defines just above its use of these; they expand there. */
#define KT_DLG_CHANGED_ACK_INTRO                     "\nThe host key for this server has " KCH_HL "CHANGED" KCH_RST " since it was " \
        "last cached. This can mean the server was legitimately rebuilt - or that the " \
        "connection is being intercepted (a man-in-the-middle attack).\n"
#define KT_DLG_CHANGED_ACK_PROMPT                    "Type \"yes\" to accept the new key for THIS connection, or anything else " \
        "to abandon: "
#define KT_DLG_CHANGED_REPLACE_INTRO                 "\nReplace the stored host key with this new one for future connections?\n" \
        KCH_HL "SECURITY WARNING" KCH_RST ": KiTTY++ cannot confirm that this new key " \
        "genuinely belongs to the server. A plain SSH host key is trusted on first " \
        "use, with no authority to verify it against. Replace the stored key ONLY if " \
        "you are certain, by some independent means (e.g. a fingerprint obtained " \
        "out-of-band), that the new key is genuine.\n"
#define KT_DLG_CHANGED_REPLACE_PROMPT                "Type \"confirmed\" to replace the stored key, \"no\" or Enter to keep the " \
        "old key, or Ctrl-C to abandon: "
#define KT_DLG_CHANGED_RETRY_INTRO                   "\nPlease answer with a whole word: \"confirmed\" to replace the stored key, " \
        "or \"no\" (or Enter) to keep the old key and connect once. A plain \"yes\" " \
        "is intentionally not enough to replace a changed key.\n"

/* ---- configuration box, settings, store moves ---- */

/* Shared by the Proxy panel (kitty_config.c) and Named Proxies (kitty_proxy_gui.c) */
#define KT_PROXY_TYPE_SOCKS4                         "SOCKS 4"
#define KT_PROXY_TYPE_SOCKS5                         "SOCKS 5"

/* kitty_config.c: Session panel */
#define KT_SESSION_PROXY_LABEL_IDLE                  KT_SESSION_PROXY_OVERRIDE_OPTIONS  /* the droplist's caption while no override is armed */
#define KT_CFG_SESSION_TITLE_FMT                     "Basic options for your %s session"
#define KT_CFG_SESSION_SAVE_CURRENT                  "Save the current session settings"
#define KT_CFG_SESSION_LOAD_SAVE_DELETE              "Load, save or delete a stored session"
#define KT_CFG_BTN_APPLY                             "Apply"
#define KT_CFG_BTN_OPEN                              "Open"
#define KT_CFG_BTN_SAVE_SESSION                      "Save Session"
#define KT_CFG_PROTO_OTHER                           "Other:"
#define KT_CFG_SERIAL_LINE                           "Serial line"
#define KT_CFG_SPEED                                 "Speed"
/* hknet/KiTTY#84, the Local type (windows/conpty.c): its name in the
 * "Other:" list, the host and port boxes relabelled for it. Each
 * label carries its box's shortcut letter (n, p). */
#define KT_CFG_PROTO_LOCAL                           "Local"
#define KT_CFG_PROTO_LOCAL_LC                        "local"
#define KT_CFG_LOCAL_COMMAND                         "Command line"
#define KT_CFG_LOCAL_FOLDER                          "Start folder"
#define KT_CONPTY_FOLDER_FAILED_FMT                  "Start folder %s: %s"
/* Special Command submenu of a Local session: the key each entry sends */
#define KT_CONPTY_SPECIAL_BREAK                      "Break (Ctrl+Break)"
#define KT_CONPTY_SPECIAL_SIGINT                     "SIGINT (Ctrl+C)"
#define KT_CONPTY_SPECIAL_SIGQUIT                    "SIGQUIT (Ctrl+\\)"
#define KT_CONPTY_SPECIAL_SUSP                       "Suspend Process (Ctrl+Z)"
#define KT_CONPTY_SPECIAL_SIGHUP                     "SIGHUP (ends the session)"
#define KT_CONPTY_SPECIAL_EOF                        "End Of File (Ctrl+D)"
#define KT_CONPTY_SPECIAL_EC                         "Erase Character"
#define KT_CONPTY_SPECIAL_EL                         "Erase Line (Ctrl+U)"
/* Terminal Window's Event Log */
#define KT_CONPTY_HANGUP_LOG                         "SIGHUP: pseudo-console closed"
/* Copy All to Clipboard refused (window.c): the first refusal, then the
 * summaries (count, time word, interval such as "30 s" or "5 min") */
#define KT_COPYALL_REFUSED_SESSION_LOG               "Copy All to Clipboard refused: turned off in Window > Behaviour"
#define KT_COPYALL_REFUSED_REMOTE_LOG                "Copy All to Clipboard refused: sent by another program (Application > Security)"
#define KT_COPYALL_REFUSED_SESSION_REPEAT_FMT        "Copy All to Clipboard refused %u %s in the last %s: turned off in Window > Behaviour"
#define KT_COPYALL_REFUSED_REMOTE_REPEAT_FMT         "Copy All to Clipboard refused %u %s in the last %s: sent by another program"
#define KT_COPYALL_TIME                              "time"
#define KT_COPYALL_TIMES                             "times"
#define KT_CONPTY_BREAK_REFUSED_LOG                  "Break not sent: the program file changed since the start (event 900)"
/* hknet/KiTTY#86, serial lines: the port lists (kitty_serialports.c), the
 * terminal window's Serial submenu and Find speed (kitty_serialmenu.c), a
 * setting the port refused (windows/serial.c), Quick Connect Serial
 * (kitty_launcher.c, the Launcher panel) */
#define KT_SERIAL_PORT_LABEL_FMT                     "%s - %s"
#define KT_WINFEAT_SERIAL_NAMES                      "serial port descriptions in the port lists"
#define KT_SYSMENU_SERIAL                            "&Serial"
#define KT_SERIAL_MENU_SPEED_FMT                     "%d baud"
#define KT_SERIAL_MENU_FIND_SPEED                    "&Find speed"
#define KT_SERIAL_MENU_NO_PORTS                      "(no port detected)"
#define KT_SERIAL_FIND_CHOSEN_FMT                    "Find speed: %d baud chosen."
#define KT_SERIAL_FIND_NO_DATA_FMT                   "Find speed: no data received, speed stays at %d baud."
#define KT_SERIAL_FIND_UNREADABLE_FMT                "Find speed: no speed gave readable data, speed stays at %d baud."
#define KT_SERIAL_FIND_START_FMT                     "Find speed: listening at %d speeds, 1 s each"
#define KT_SERIAL_FIND_STEP_FMT                      "Find speed: %d baud: %d bytes, %d%% readable, %d framing/parity errors"
#define KT_SERIAL_FIND_REFUSED_FMT                   "Find speed: %d baud refused by the port: %s"
#define KT_SERIAL_FIND_CLOSED                        "Find speed: stopped, serial line closed"
#define KT_SERIAL_REFUSED_FMT                        "Serial settings not applied, previous settings stay in force: %s"
#define KT_MENU_QUICK_CONNECT_SERIAL                 "&Quick Connect Serial"
#define KT_KSET_LA_DBL_QUICKSERIAL                   "Quick Connect Serial"
#define KT_KSET_LA_TRAY_QUICKSERIAL                  "Quick Connect Serial in the tray menu"
#define KT_CFG_RENAME                                "Rename"
#define KT_CFG_COMMENT_SELECT                        "Select a session to see its comment"
#define KT_CFG_COMMENT_NONE                          "(no comment stored for this session)"
/* kitty_commentview.c: the comment box's right-click menu; a failed open
 * reuses KT_URL_OPEN_FAILED_FMT */
#define KT_CFG_COMMENT_M_COPY_LINK                   "Copy link"
#define KT_CFG_COMMENT_M_COPY_ALL                    "Copy comment"
#define KT_CFG_COMMENT_COPY_FAILED                   "The text could not be copied to the clipboard: %s"
#define KT_CFG_ROOT_FOLDER_CANT_DELETE               "root folder can't be deleted"
#define KT_CFG_SESSION_UPDATE_FAILED                 "Could not update session \"%s\":\n%s"
#define KT_CFG_FOLDER_NAME_RESERVED_ROOT             "That name is reserved for the root session list."
#define KT_CFG_FOLDER_NAME_RESERVED                  "That name is reserved."
#define KT_CFG_FOLDER_EXISTS                         "A folder of that name already exists."
#define KT_CFG_DEFAULT_CANT_DELETE_NOSAVE            "\"%s\" cannot be deleted - it is the template every new " \
        "session starts from.\n\n" \
        "It can normally be hidden from this list, but %s, so that " \
        "setting cannot be saved right now."
#define KT_CFG_DEFAULT_READONLY                      "KiTTY++ is running read-only"
#define KT_CFG_DEFAULT_NO_CONF                       "this KiTTY++ is running without a " \
        "configuration file"
#define KT_CFG_DEFAULT_HIDE_Q                        "\"%s\" cannot be deleted - it is the template every new session " \
        "starts from.\n\n" \
        "It can be hidden from this list instead. The template keeps " \
        "working. It only stops taking up a row.\n\n" \
        "It is also the way into quick connect: selecting it puts the " \
        "cursor in Host Name to type an address. With the row hidden, " \
        "quick connect is the box \"Load last used Session\" " \
        "switched off, in Application > Config Window > Session Panel.\n\n" \
        "Hide it?\n\n" \
        "To show it again: Application > Config Window > Session Panel, " \
        "Show \"Default Settings\": always."
#define KT_CFG_DEFAULT_WRITE_FAILED                  "Could not store the setting in:\n%s\n\n" \
        "\"%s\" is still shown."
#define KT_KSET_WRITE_FAILED_FMT                     "Setting not stored: [%s] %s\n\nStore: %s\n%s\n\n" \
        "The setting keeps its stored value."
#define KT_CAP_OVERWRITE_SESSION                     "Overwrite saved session?"
#define KT_CFG_OVERWRITE_HIGHLIGHT_Q                 "Replace the saved session \"%s\"?\n\n" \
        "The name box is empty, so the highlighted entry in " \
        "the session list is the target. Its settings are " \
        "about to be overwritten with the ones currently in " \
        "this dialog - host name, port, protocol and " \
        "everything else.\n\n" \
        "Type a name in the box to save under a different " \
        "one."
#define KT_CFG_OVERWRITE_UNLOADED_Q                  "Replace the saved session \"%s\"?\n\n" \
        "You did not load it, so its settings are about to " \
        "be overwritten with the ones currently in this " \
        "dialog - host name, port, protocol and everything " \
        "else.\n\n" \
        "Clicking a name in the session list only fills in " \
        "the name; it does not load that session. Use Load " \
        "first if you meant to edit it."
/* Save: the name is free in OUR store but a shown old store has it - the new
 * session hides the old one (loading is first-hive-wins); nothing is replaced. */
#define KT_CAP_HIDE_FOREIGN_SESSION                  "Save session?"
#define KT_CFG_HIDE_FOREIGN_OLDKITTY                 "old KiTTY"
#define KT_CFG_HIDE_FOREIGN_PUTTY                    "PuTTY"
#define KT_CFG_HIDE_FOREIGN_Q                        "Save \"%s\"?\n\n" \
        "Not in this KiTTY++ store; the %s store has one " \
        "(shown in the list). The new session hides the old. " \
        "The old one is not changed."

/* kitty_config.c: Session/Startup - the launcher hotkey */
#define KT_CFG_HOTKEY_ENTER                          "Enter a hotkey such as Ctrl+Alt+K or Ctrl+Shift+F12."
#define KT_CFG_HOTKEY_FREE_BUT_SAVED                 "This hotkey is currently available system-wide, but it is " \
        "already assigned to the saved session%s: %s.\n\n" \
        "A hotkey works for only one session; the launcher gives " \
        "it to the first one it finds."
#define KT_CFG_HOTKEY_FREE                           "This hotkey is currently available.\n\nNote: it is only registered while KiTTY++ Launcher is running."
#define KT_CFG_HOTKEY_IN_USE_SAVED                   "This hotkey is already in use - it is assigned to the saved " \
        "session%s: %s.\n\n" \
        "A hotkey works for only one session; the launcher gives it " \
        "to the first one it finds."
#define KT_CFG_HOTKEY_IN_USE_SYSTEM                  "This hotkey is already in use or reserved by Windows/another app.\n\nWindows does not expose which application owns a global hotkey."
#define KT_CFG_HOTKEY_SLOTS_FULL                     "All %d launcher hotkey slots are already in " \
        "use, so the hotkey of this session has been " \
        "switched off.\n\nDisable another session's " \
        "hotkey first, then enable this one again."
#define KT_CFG_HOTKEY_ALSO_ASSIGNED                  "The hotkey \"%s\" is also assigned to: %s.\n\n" \
        "A hotkey works for only one session; the " \
        "launcher gives it to the first one it finds. " \
        "Edit the others to resolve this."
/* ... and where the launcher's own global hotkey (Application > KiTTY++
 * Settings > Launcher) is involved; the last line is added to either Check
 * for a combination with a single modifier */
#define KT_CFG_HOTKEY_GLOBAL_ALSO_SAVED              "\n\nAlso assigned to the saved session%s: %s. " \
        "The launcher gives it to the global hotkey, not to the session%s."
#define KT_CFG_HOTKEY_FREE_BUT_GLOBAL                "This hotkey is currently available system-wide, but it is " \
        "the launcher global hotkey (Application > KiTTY++ Settings > " \
        "Launcher).\n\nThe launcher gives it to the global hotkey, " \
        "not to this session."
#define KT_CFG_HOTKEY_HELD_BY_LAUNCHER_GLOBAL        "This hotkey is held by the KiTTY++ launcher as its global " \
        "hotkey (Application > KiTTY++ Settings > Launcher).\n\n" \
        "This session does not get it."
#define KT_CFG_HOTKEY_HELD_BY_LAUNCHER_SELF          "This hotkey is held by the KiTTY++ launcher (this session)."
#define KT_CFG_HOTKEY_ONE_MODIFIER                   "\n\nOne modifier only: while the launcher runs, no other " \
        "program on this PC receives this combination (for example " \
        "nano or emacs in a session, or a browser)."
/* kitty_config_session.c: the launcher global hotkey's Apply (Application >
 * KiTTY++ Settings > Launcher) - stored, removed, or why not */
#define KT_CFG_HOTKEY_GLOBAL_STORED                  "Stored: %s.\n\nA running launcher registers it at " \
        "once, otherwise the launcher does at its next start."
#define KT_CFG_HOTKEY_GLOBAL_REMOVED                 "Global hotkey removed."
#define KT_CFG_HOTKEY_GLOBAL_NOT_STORED_SAVED        "Not stored: this hotkey is assigned to the saved " \
        "session%s: %s.\n\nChange the hotkey there first, or choose " \
        "another combination."
#define KT_CFG_HOTKEY_GLOBAL_NOT_STORED_SESSION      "Not stored: the KiTTY++ launcher holds this hotkey " \
        "for a saved session."
#define KT_CFG_HOTKEY_GLOBAL_NOT_STORED_SYSTEM       "Not stored: this hotkey is already in use or reserved " \
        "by Windows/another app.\n\nWindows does not expose which " \
        "application owns a global hotkey."

/* kitty_config.c: Session/Logging, Scripting, Broadcast */
#define KT_CFG_LOG_CLEAR_TIMESTAMP                   "Clear the timestamp"
#define KT_CFG_LOG_SSH_PACKETS                       "SSH packets"
#define KT_CFG_LOG_SSH_PACKETS_RAW                   "SSH packets and raw data"
#define KT_CFG_SCRIPT_NOLF                           "no LF"
#define KT_CFG_SCRIPT_CR                             "CR"
#define KT_CFG_SCRIPT_REC                            "Rec"
#define KT_CFG_BROADCAST_KEY_CUSTOM                  "Custom key for this session - Clear restores the default."
#define KT_CFG_BROADCAST_KEY_INI                     "Default key, set as sendcmdgroup for this installation."

/* kitty_config.c: panel titles built with the application name */
#define KT_CFG_WINDOW_TITLE_FMT                      "Options controlling %s's window"
#define KT_CFG_APPEARANCE_TITLE_FMT                  "Configure the appearance of %s's window"
#define KT_CFG_BEHAVIOUR_TITLE_FMT                   "Configure the behaviour of %s's window"
#define KT_CFG_LINEDRAW_TITLE_FMT                    "Adjust how %s handles line drawing characters"
#define KT_CFG_PRECISE_COLOURS_TITLE_FMT             "Adjust the precise colours %s displays"

/* kitty_config.c: Window/Hyperlinks, Window/Copy & Paste */
#define KT_CAP_RESET_URL_REGEX                       "Reset the URL regular expression?"
#define KT_CFG_RESET_URL_REGEX_Q                     "The custom regular expression is REPLACED by " \
        "KiTTY++'s default pattern.\n\n" \
        "Whatever the field holds now is lost."
#define KT_CFG_AUTOCOPY_SELECTED_TEXT_TO             "Auto-copy selected text to "   /* the clipboard name follows */
#define KT_CFG_MOUSE_PASTE_ACTION                    "Mouse paste action:"
#define KT_CFG_CTRL_SHIFT_INS                        "{Ctrl,Shift} + Ins:"
#define KT_CFG_CTRL_SHIFT_CV                         "Ctrl + Shift + {C,V}:"
#define KT_CFG_CLIP_NO_ACTION                        "No action"

/* kitty_config.c: Connection, Connection/Data */
#define KT_CFG_LOGHOST_SSH                           "Logical name of remote host (e.g. for SSH key lookup):"
#define KT_CFG_LOGHOST                               "Logical name of remote host:"
#define KT_CFG_USE_SYSTEM_USERNAME                   "Use system username (%s)"

/* kitty_config.c: Connection/Proxy - the session's own proxy and the pre-set loader */
#define KT_CFG_PROXY_TYPE_HTTP_CONNECT               "HTTP CONNECT"
#define KT_CFG_PROXY_TYPE_SSH_TCPIP                  "SSH to proxy and use port forwarding"
#define KT_CFG_PROXY_TYPE_SSH_EXEC                   "SSH to proxy and execute a command"
#define KT_CFG_PROXY_TYPE_SSH_SUBSYSTEM              "SSH to proxy and invoke a subsystem"
#define KT_CFG_PROXY_TYPE_LOCAL                      "Local (run a subprogram to connect)"
#define KT_CFG_PROXY_TYPE_TELNET                     "'Telnet' (send an ad-hoc command)"
#define KT_CAP_LOAD_NAMED_PROXY                      "Load named proxy settings?"
#define KT_CFG_PXLOAD_Q                              "Load the named proxy \"%s\" into this configuration window?\n\n" \
        "It REPLACES this session's own proxy settings - type, host, port, " \
        "exclude list, DNS setting, and the proxy USERNAME AND PASSWORD. " \
        "If \"%s\" has no password stored, the one this session currently " \
        "holds is cleared.\n\n" \
        "Nothing is written to the saved session until you press Save."
#define KT_CFG_PXLOAD_SAVEONEXIT_WARN                "This session has \"Save settings on exit\" enabled, so this WILL be " \
        "saved over your stored proxy settings when the session ends, even if " \
        "you never press Save."

/* kitty_config.c: Application/Workplace Proxy */
#define KT_CFG_WPMODE_1H                             "1 hour"
#define KT_CFG_WPMODE_2H                             "2 hours"
#define KT_CFG_WPMODE_4H                             "4 hours"
#define KT_CFG_WPMODE_8H                             "8 hours"
#define KT_CFG_WPMODE_12H                            "12 hours"
#define KT_CFG_WPMODE_LAUNCHER_EXIT                  "Only when the launcher exits"
#define KT_CFG_WPMODE_SWITCH_OFF_LEFT                "Switch off now (%s left)"
#define KT_CFG_WPMODE_SWITCH_OFF                     "Switch off now"
#define KT_CFG_WPMODE_TAG_IN_USE                     "  (in use)"
#define KT_CFG_WPMODE_TAG_LAST_USED                  "  (last used)"
#define KT_CFG_WPMODE_OFF_FAILED                     "The launcher did not switch workplace proxy mode " \
        "off. Closing the launcher also switches it off."
#define KT_CFG_WPMODE_ON_FAILED                      "Could not switch workplace proxy mode on: the " \
        "launcher, which holds the mode, did not start."

/* kitty_config.c: Connection/SSH sub-panels (bug droplists, TTY modes, tunnels, host keys, credentials) */
#define KT_CFG_SSHBUG_ON                             "On"
#define KT_CFG_TTYMODE_AUTO                          "(auto)"
#define KT_CFG_TTYMODE_DONT_SEND                     "(don't send)"
#define KT_CFG_PORTFWD_NEED_SOURCE                   "You need to specify a source port number"
#define KT_CFG_PORTFWD_NEED_DEST                     "You need to specify a destination address\n" \
        "in the form \"host.name:port\""
#define KT_CFG_PORTFWD_EXISTS                        "Specified forwarding already exists"
#define KT_CFG_HOSTKEY_NEED_KEY                      "You need to specify a host key or " \
        "fingerprint"
#define KT_CFG_HOSTKEY_INVALID                       "Host key is not in a valid format"
#define KT_CFG_HOSTKEY_LISTED                        "Specified host key is already listed"
#define KT_CAP_KEY_FINGERPRINT_PIN                   "KiTTY++ key fingerprint pin"
/* Auth > Credentials, "Create new Key...": kageant's kittygen texts, for
 * kitty.exe */
#define KT_CAP_CFG_KEYGEN                            "KiTTY++ key generator"
#define KT_CAP_CFG_KEYGEN_BLOCKED                    "KiTTY++ - key generator blocked"
#define KT_CAP_CFG_KEYGEN_UNVERIFIED                 "KiTTY++ - key generator of another version"
#define KT_CFG_KITTYGEN_MISSING                      "KiTTY++ Key Generator (kittygen.exe) not found " \
        "next to KiTTY++."
#define KT_CFG_KITTYGEN_BLOCKED                      "Key generator not started: the kittygen.exe next to " \
        "KiTTY++ is not signed by the publisher of KiTTY++.\n\n" \
        "A new private key and its passphrase pass through the key generator."
#define KT_CFG_KITTYGEN_UNVERIFIED_Q                 "The kittygen.exe next to KiTTY++ has another version " \
        "than KiTTY++. Cause: an update of one of the two, or a portable " \
        "copy mixed with an installed one.\n\n" \
        "Start it?"
#define KT_CFG_PIN_CHOOSE_KEY_FIRST                  "Choose a private key file first - the pin records THAT " \
        "file's fingerprint."
#define KT_CFG_PIN_READ_FAILED                       "Unable to read the key file's public half:\n\n%s"
#define KT_CFG_PIN_RECORDED                          "Recorded for this session:\n\n%s\n\n" \
        "Connections will now refuse the key file if its " \
        "fingerprint changes. Clear the field to switch the check " \
        "off - and remember to SAVE the session."
#define KT_CFG_LOGINSCRIPT_NO_BOX                    "The login script box is not available."
#define KT_CFG_LOGINSCRIPT_SELECT                    "Select a login script file"
/* ReadInitScript (kitty/kitty.c): %s = the file, %d = the limit in MiB */
#define KT_LOGINSCRIPT_TOO_BIG_FMT                   "Login script file not read: %s is larger than %d MiB"
#define KT_CFG_LOGINSCRIPT_OPEN_FAILED               "That file could not be opened."

/* kitty_config.c: Connection/Serial */
#define KT_CFG_PARITY_ODD                            "Odd"
#define KT_CFG_PARITY_EVEN                           "Even"
#define KT_CFG_PARITY_MARK                           "Mark"
#define KT_CFG_PARITY_SPACE                          "Space"
#define KT_CFG_FLOW_XONXOFF                          "XON/XOFF"
#define KT_CFG_FLOW_RTSCTS                           "RTS/CTS"
#define KT_CFG_FLOW_DSRDTR                           "DSR/DTR"

/* kitty_config.c: Application/Config Window droplists */
#define KT_CFG_THEME_FOLLOW_WINDOWS                  "Follow Windows"
#define KT_CFG_THEME_LIGHT                           "Light"
#define KT_CFG_THEME_DARK                            "Dark"
#define KT_CFG_PROXYCHOOSER_ONCE_DEFINED             "Only once a named proxy exists"
#define KT_CFG_TREE_EVERYTHING                       "Everything"
#define KT_CFG_TREE_TOP_ONLY                         "Top categories only"
#define KT_CFG_TREE_TWO_LEVELS                       "Two levels"
#define KT_CFG_TREE_THREE_LEVELS                     "Three levels"
#define KT_CFG_DBLCLICK_OPEN_CLOSE                   "Open Terminal and close Config"
#define KT_CFG_DBLCLICK_START_NEW                    "Start Terminal in new window"

/* kitty_proxy_gui.c: Application/Named Proxies */
#define KT_CAP_NAMED_PROXY                           "KiTTY++ named proxy"
/* kitty_proxy_gui.c: a proxy definition LoadProxyInfo could not load (the
 * name, the reason); kitty_proxy.c: the reason for a file without one */
#define KT_PROXY_LOAD_FAILED_FMT                     "Proxy definition '%s' not loaded, fields unchanged:\n%s"
#define KT_PROXY_LOAD_EMPTY                          "the definition file holds no proxy"
#define KT_PROXYGUI_TYPE_HTTP                        "HTTP"
#define KT_PROXYGUI_TYPE_TELNET                      "Telnet"
#define KT_PROXYGUI_TYPE_LOCAL                       "Local (command)"
#define KT_PROXYGUI_TYPE_SSH_TCPIP                   "SSH jump host (port forwarding)"
#define KT_PROXYGUI_TYPE_SSH_EXEC                    "SSH jump host (execute a command)"
#define KT_PROXYGUI_TYPE_SSH_SUBSYSTEM               "SSH jump host (invoke a subsystem)"
#define KT_PROXYGUI_DNS_AUTO                         "auto"
#define KT_PROXYGUI_DNS_LOCAL                        "local"
#define KT_PROXYGUI_DNS_PROXY                        "proxy"
#define KT_PROXYGUI_LOG_NEVER                        "never"
#define KT_PROXYGUI_LOG_ALWAYS                       "always"
#define KT_PROXYGUI_LOG_CONNECT_ONLY                 "connect only"
#define KT_PROXYGUI_HOSTIS_GLOBAL                    "as globally configured (see Defaults)"
#define KT_PROXYGUI_HOSTIS_HOSTNAME                  "a hostname or IP-address"
#define KT_PROXYGUI_HOSTIS_SESSION                   "possibly the name of a saved session (PuTTY's old rule)"
#define KT_PROXYGUI_EDITING                          "Editing this definition. Nothing is stored until Save."
#define KT_PROXYGUI_NAME_FIRST                       "Give the proxy a name first."
#define KT_PROXYGUI_DEFINED                          "Proxy defined.\r\n\r\nThe proxy-override droplist appears in the " \
        "Session panel the next time a configuration window is opened."
#define KT_PROXYGUI_SAVED                            "Saved."
#define KT_PROXYGUI_DELETE_Q                         "Delete the named proxy \"%s\"?"
#define KT_PROXYGUI_LAST_REMOVED                     "The last named proxy was removed.\r\n\r\nThe proxy-override " \
        "droplist disappears from the Session panel the next time a " \
        "configuration window is opened."
#define KT_PROXYGUI_DELETED                          "Deleted."
#define KT_PROXYGUI_UNSAVED_Q                        "This named proxy has changes that have not been saved.\r\n\r\n" \
        "Leave the panel and discard them?"

/* kitty_mpw_gui.c: the master-password dialog */
#define KT_MPW_PROMPT_SET                            "Set a master password. It encrypts the passwords saved in your " \
        "portable session files, and they stay usable when you copy the " \
        "files to another PC.\r\n\r\n" \
        "If you lose the master password, the protected passwords CANNOT " \
        "be recovered.\r\n\r\n" \
        "If you cancel, the password is not saved; a password stored " \
        "before stays as it was.\r\n\r\n" \
        "Use DPAPI: passwords saved here open only for this Windows " \
        "account on this PC. Another PC that shares the session folder " \
        "makes its own choice and cannot read them. Kept in this PC's " \
        "kitty.ini (PortablePasswordProtection=dpapi).\r\n\r\n" \
        "For unattended setups: -masterpwfile <file> supplies the master " \
        "password without a prompt."
/* the setup's third button (kitty_mpw_gui.c, made at run time) */
#define KT_MPW_USE_DPAPI                             "Use &DPAPI (this PC only)"
#define KT_MPW_PROMPT_UNLOCK                         "Enter your master password to unlock the saved session password."
#define KT_MPW_EMPTY                                 "Please enter a master password."
#define KT_MPW_MISMATCH                              "The two master passwords do not match."
#define KT_MPW_STORE_FAILED_FMT                      "The master password could not be set up: its check value " \
        "could not be stored: %s.\n\n" \
        "The password was not saved; a password stored before stays as it " \
        "was. Setting up the master password is offered again at the next " \
        "start."
/* the red line of the unlock dialog after a wrong master password */
#define KT_MPW_WRONG_TRY_FMT                         "Wrong master password (try %d of %d)."
/* Argon2 refused before the master password was checked (kitty_secretstore.c
 * mpw_report_refused): never a wrong try. Once per run. */
#define KT_MPW_NOMEM_FMT                             "Master password: not enough memory for the passphrase hash: " \
        "Argon2 memory %u KiB.\n\nStored passwords locked. Store not changed."
#define KT_MPW_RANGE                                 "Master password: Argon2 values out of range.\n\n" \
        "Stored passwords locked. Store not changed."
#define KT_MPW_SETUP_NOMEM_FMT                       "Master password not set up: not enough memory for the " \
        "passphrase hash: Argon2 memory %u KiB.\n\nPassword not saved. " \
        "Setting: Application > Security > Master Password."
#define KT_MPW_MOVE_NOMEM_FMT                        "Master password hash not changed: not enough memory for " \
        "Argon2 memory %u KiB.\n\nStore kept at %u KiB. " \
        "Setting: Application > Security > Master Password."
/* a save under the master-password policy while it is locked (its unlock
 * cancelled or wrong): the stored password is kept, never DPAPI instead */
#define KT_MPW_LOCKED_SAVE_CAP                       "KiTTY++ master password"
#define KT_MPW_LOCKED_SAVE_FMT                       "The master password is locked: the password of session '%s' was not saved."
#define KT_MPW_LOCKED_PROXY_FMT                      "The master password is locked: the password of named proxy '%s' was not saved."
#define KT_MPW_LOCKED_SCRIPT_FMT                     "The master password is locked: the login script of session '%s' was not saved."
#define KT_MPW_LOCKED_EXPORT_FMT                     "The master password is locked: no password was written to '%s'."
/* the same after the first-time setup was cancelled: there is no master
 * password, nothing is locked (ksec_report_locked_save) */
#define KT_MPW_NOSETUP_SAVE_FMT                      "No master password was set up: the password of session '%s' was not saved."
#define KT_MPW_NOSETUP_PROXY_FMT                     "No master password was set up: the password of named proxy '%s' was not saved."
#define KT_MPW_NOSETUP_SCRIPT_FMT                    "No master password was set up: the login script of session '%s' was not saved."
#define KT_MPW_NOSETUP_EXPORT_FMT                    "No master password was set up: no password was written to '%s'."
/* a save whose DPAPI wrap failed (CryptProtectData): the stored value is
 * kept, never the plaintext instead (ksec_report_locked_save). The first %s
 * is Windows' reason, its text and error number (kitty_win_reason) */
#define KT_DPAPI_KEPT_CAP                            "KiTTY++ password encryption"
#define KT_DPAPI_KEPT_SAVE_FMT                       "Windows could not encrypt the password (DPAPI: %s): the password of session '%s' was not saved."
#define KT_DPAPI_KEPT_PROXY_FMT                      "Windows could not encrypt the password (DPAPI: %s): the password of named proxy '%s' was not saved."
#define KT_DPAPI_KEPT_SCRIPT_FMT                     "Windows could not encrypt the login script (DPAPI: %s): the login script of session '%s' was not saved."
#define KT_DPAPI_KEPT_EXPORT_FMT                     "Windows could not encrypt the password (DPAPI: %s): no password was written to '%s'."
/* -importdir's result, in place of KT_CLI_IMPORT_KEPT_FMT when every kept
 * password is one of those (windows/putty.c); the run then exits 1 */
#define KT_CLI_IMPORT_NOSETUP_FMT                    "\n%d password(s) not saved: no master password was set up."
/* the same when every kept password is a DPAPI failure (KT_DPAPI_KEPT_*) */
#define KT_CLI_IMPORT_DPAPI_FMT                      "\n%d password(s) not saved: Windows could not encrypt them."

/* kitty_inputbox.c: the text-input / command console box */
#define KT_INPUTBOX_TITLE_PORTABLE                   "Text input (portable mode) - /help = KiTTY++ commands"
#define KT_INPUTBOX_TITLE                            "Text input - /help = KiTTY++ commands"
#define KT_INPUTBOX_TITLE_SUFFIX                     " - Text input"
/* The same box for "Terminal Name..." (system menu): the name goes in
 * front of the window title and into the launcher's Open Sessions list. */
#define KT_WINNAME_CAPTION                           "Terminal Name"
#define KT_WINNAME_PROMPT                            "Window name (empty = no name):"

/* kitty_storemove.c: portable copy out, folder store in (captions = the panel's group titles) */
#define KT_STOREMOVE_TITLE_OUT                       KT_INIMIG_OUT_GROUP
#define KT_STOREMOVE_TITLE_IN                        KT_INIMIG_IN_GROUP
#define KT_STOREMOVE_COPY_DONE                       "Everything is in\n%s\n\n" \
        "Run kitty.exe from there: that copy uses the files in this " \
        "folder and not the registry. This KiTTY++ and its settings are " \
        "unchanged.\n\n" \
        "%d session%s, %d prox%s, %d host key%s, %d setting%s and " \
        "%d program file%s copied."
#define KT_STOREMOVE_COPY_MPW                        "\n\nThe copy unlocks with the master password " \
        "you just entered."
#define KT_STOREMOVE_COPY_DPAPI                      "\n\nIts passwords are readable by this Windows " \
        "account on this PC only."
#define KT_STOREMOVE_COPY_FAILED                     "\n\n%d item%s could not be written."
/* a policy key's savemode other than dir: it holds on this computer */
#define KT_STOREMOVE_COPY_POLICY_MODE                "\n\nOn this computer the copy uses savemode=%s: " \
        "set by your administrator."
#define KT_STOREMOVE_COPY_BLOCKED                    "Nothing was written to\n%s\n\n%s"
#define KT_STOREMOVE_COPY_NO_FOLDER_FMT              "Folder not created: %s"
#define KT_STOREMOVE_NO_TEMP                         "No temporary folder could be created. Nothing " \
        "was taken."
#define KT_STOREMOVE_TAKEN                           "Taken from\n%s\n\n" \
        "%d session%s, %d prox%s, %d host key%s, %d setting%s."
#define KT_STOREMOVE_TAKEN_KEPT                      "\n%d kept as already present."
#define KT_STOREMOVE_TAKEN_FAILED                    "\n%d item%s could not be taken."
#define KT_STOREMOVE_TAKEN_DUPS                      "\n\nNot taken, another file gives the same session:\n%s"
#define KT_STOREMOVE_TAKEN_REPROTECTED               "\n\nSaved passwords were re-protected for the store " \
        "in use. Settings apply after a restart."
/* kitty -cleanup: the question before anything is deleted */
#define KT_CLEANUP_Q_REGISTRY                        "-cleanup deletes:\n" \
    "- all saved sessions, host keys, proxies and settings of %s in\n" \
    "  HKEY_CURRENT_USER\\%s\n" \
    "- the random seed file\n" \
    "- the jump list entries\n" \
    "Kept: the .sav backups of the Registry entries.\n\n" \
    "ALL SAVED SESSIONS WILL BE DELETED.\n" \
    "Continue?"
#define KT_CLEANUP_Q_FOLDER                          "-cleanup deletes from the folder store\n%s:\n" \
    "- all saved sessions, host keys, proxies and the master password check\n" \
    "- the remembered state, window positions and menus\n" \
    "- the random seed file\n" \
    "Also deleted: the random seed file in the profile folder, the jump list " \
    "entries.\n" \
    "Kept: kitty.ini, the program files, the Backups folder.\n\n" \
    "ALL SAVED SESSIONS WILL BE DELETED.\n" \
    "Continue?"
#define KT_STOREMOVE_NOT_WRITABLE                    "Nothing can be written to\n%s\n\nChoose another folder."
#define KT_STOREMOVE_ALREADY_STORE_Q                 "%s\n\nalready holds a KiTTY or KiTTY++ store. Files of the same name " \
        "are overwritten, others stay.\n\nContinue?"
/* prefix only: the caller appends the ini file name and the full stop */
#define KT_STOREMOVE_NO_STORE_PREFIX                 "%s\n\nholds no KiTTY or KiTTY++ folder store: neither a Sessions " \
        "folder nor a "
#define KT_STOREMOVE_TAKE_Q                          "Sessions, named proxies, host keys and settings of the folder " \
        "are taken into the registry. The folder stays as it is.\n" \
        "Whatever the folder does not hold stays in the registry as it " \
        "is.\n\n" \
        "Yes  -  entries of the same name are overwritten\n" \
        "No  -  entries of the same name are kept\n" \
        "Cancel  -  do nothing"

/* kitty_settings_load.c */
#define KT_CAP_KTX_ENCRYPTED_DEPRECATED              "KiTTY++ - encrypted configuration files are deprecated"
#define KT_SETTINGS_KTX_ENCRYPTED_DEPRECATED         "This file was written by an older KiTTY with \"encrypted configuration " \
        "files\" switched on. It has been read normally.\n\n" \
        "That option is gone. It scrambled the file with a key built into every " \
        "copy of KiTTY, so anyone with KiTTY could unscramble it - it protected " \
        "nothing. KiTTY++ still READS these files, but no longer writes them, and " \
        "anything you export from now on will be plain.\n\n" \
        "Saved passwords are unaffected: those are protected properly, with " \
        "Windows DPAPI or your master password."
/* A .ktx file opened to connect, with entries that run a program or write a
 * file, from a zone Windows' policy asks about or refuses
 * (kitty_settings_load.c kitty_ktx_gate). %s = the file, %s = the entries. */
#define KT_CAP_KTX_ZONE                              "Connection file from an untrusted place"
#define KT_KTX_ZONE_ASK_FMT                          "%s\n\nWindows rates this file as coming " \
        "from the internet or another untrusted place. Opening it runs a program " \
        "or writes a file on this computer:\n\n%s\nConnect with the whole file?"
#define KT_KTX_ZONE_ASK_WARN                         "Connect only if you know who made this file."
#define KT_KTX_ZONE_REFUSED_FMT                      "%s\n\nNot opened: Windows places this file " \
        "in a restricted zone. Opening it would run a program or write a file " \
        "on this computer:\n\n%s\nIf you trust the file: Properties, General, " \
        "Unblock, then open it again."
#define KT_KTX_ZONE_REFUSED_ADMIN_FMT                "%s\n\nNot opened: Windows places this file " \
        "in a restricted zone. Opening it would run a program or write a file " \
        "on this computer:\n\n%s\nYour administrator controls which files may do this."
#define KT_SETTINGS_FILE_NOT_FOUND                   "File %s not found !"
/* an encrypted .ktx: its decoded copy could not be written to %TEMP% */
#define KT_SETTINGS_FILE_NO_TEMP                     "The encrypted file %s could not be read: no temporary copy could be written to the temporary folder (%%TEMP%%)."

/* kitty_store.c: the folder store's error boxes */
/* savemode=dir: the program folder (the folder store's base) cannot be read */
#define KT_STORE_NO_EXE_DIR                          "The folder of this program cannot be read, so the session folders cannot be found. KiTTY++ stops: move it to a folder with a shorter path."
#define KT_STORE_ERR_PREFIX                          "Error: "
#define KT_STORE_ERR_DIRECTORY                       "Directory: "
#define KT_STORE_ERR_CODE                            "Error code: "
/* kitty_store.c: the folder store's Sessions\ folder and Windows' reason */
#define KT_STORE_SESSDIR_FAILED_FMT                  "KiTTY++ could not create the sessions folder\n" \
        "    %s\n" \
        "(%s). Sessions cannot be saved there."
#define KT_STORE_EXPAND_ENV_FAILED                   "Unable to ExpandEnvironmentStrings for session path"
#define KT_STORE_CONF_READ_FAILED                    "Unable to read configuration file, falling back to defaults"

/* Session folders as a path (hknet/KiTTY#55) and the session file suffix
 * (hknet/KiTTY#56): kitty_sessionpath.c, kitty_storage.c, the session list. */
#define KT_SP_LOAD_AMBIGUOUS                         "Session \"%s\" exists in more than one folder:\n%s\n\n" \
        "Load it by its full path, for example -load \"%s\"."
#define KT_SP_JUMP_AMBIGUOUS                         "Session \"%s\" exists in more than one folder:\n%s"
#define KT_SP_SAVE_CLASH                             "Another session already uses the file \"%s\".\n\n" \
        "Choose another name for this session."
#define KT_SP_SUFFIX_RENAME_Q                        "Rename %d session files from \"%s\" to \"%s\"?\n\n" \
        "A file whose new name already exists is left as it is and listed afterwards."
#define KT_SP_SUFFIX_NONE                            "(none)"
#define KT_SP_SUFFIX_RENAMED                         "%d session files renamed."
#define KT_SP_SUFFIX_LEFT                            "%d left as they are. A name alone: a file with the new name exists already. Otherwise the reason follows the name:"
#define KT_SP_JUMP_REWRITTEN                         "Jump host updated in these sessions:\n%s"
#define KT_SP_MOVE_CLASH                             "Nothing was moved. These sessions already exist in \"%s\":\n%s"
/* Application > KiTTY++ Settings > Storage & Backup (kitty_config_app.c):
 * the host-key folder, the host-key file ending and the session file ending. */
#define KT_SP_SUFFIX_LABEL                           "Session File Extension"
#define KT_SP_SUFFIX_APPLY                           "Apply"
#define KT_SP_KEYEXT_LABEL                           "Host Key File Extension"
#define KT_SP_KEYEXT_RENAMED                         "%d host-key files renamed."
#define KT_SP_STORAGE_THIS_KITTYPP                   "This KiTTY++"
/* hknet/KiTTY#61: Session > Comment & Lock, Session Lockdown */
#define KT_SESSION_LOCK_GROUP                        "Session Lock"
#define KT_SESSION_LOCKDOWN                          "Session Lockdown"
#define KT_SESSION_LOCKDOWN_NOTE                     "Session Lockdown blocks every write to this session's settings - Save, saving from a running window, remembered answers - so a session that leaves settings out keeps inheriting them. Rename and move still work, and window positions and tags are still stored. This box itself is written into the stored session at once - no Save needed, and is greyed out while no stored session is loaded."
#define KT_SESSION_LOCKED_FMT                        "The session \"%s\" is locked (Session Lockdown): its settings are not saved. Untick Session Lockdown under Session > Comment & Lock to save it."
/* hknet/KiTTY#61: Storage & Backup, the switch, its line and its question */
#define KT_SP_INHERIT_LABEL                          "Inherit Default Settings"
#define KT_SP_INHERIT_HELP                           "A session that leaves a setting out takes it from Default Settings instead of the built-in default."
#define KT_SP_INHERIT_Q_FMT                          "Every session that leaves a setting out will take it from Default Settings, also a session opened from a %s file.\n\nA user name and password stored in Default Settings are then sent to whatever host such a session names.\n\nTurn it on?"
#define KT_SP_NONDEFAULT_LABEL                       "Save only non-default settings"
#define KT_SP_COMMENT_DEFAULTS                       "Comment out defaults"
#define KT_SP_COMMENT_DEFAULTS_Q_FMT                 "%d stored sessions hold settings equal to Default Settings. Each such setting is commented out. Locked sessions stay as they are.\n\nGo on?"
#define KT_SP_COMMENT_DEFAULTS_REG_Q_FMT             "%d stored sessions hold settings equal to Default Settings. Each such setting is deleted. Locked sessions stay as they are.\n\nGo on?"
#define KT_SP_COMMENT_DEFAULTS_NONE                  "No stored session holds a setting equal to Default Settings. Nothing changed."
#define KT_SP_COMMENT_DEFAULTS_DONE                  "%d sessions changed."
#define KT_SP_COMMENT_DEFAULTS_FAILED                "%d sessions changed, %d could not be written."
#define KT_SP_INHERIT_Q_NOEXT                        "Every session that leaves a setting out will take it from Default Settings, also a session file opened directly.\n\nA user name and password stored in Default Settings are then sent to whatever host such a session names.\n\nTurn it on?"
#define KT_SP_HOSTKEYS_FOLDER                        "Host Keys Folder"
#define KT_SP_HOSTKEYS_BROWSE                        "Browse..."
#define KT_SP_HOSTKEYS_REGISTRY                      "HKCU\\%s (registry)"
/* The startup question when kitty.ini's endings were edited by hand. */
#define KT_SP_ENDINGS_Q                              "kitty.ini sets new file-name endings. Rename the files now?"
#define KT_SP_ENDINGS_Q_SESS                         "Session files: %d, from \"%s\" to \"%s\""
#define KT_SP_ENDINGS_Q_KEYS                         "Host-key files: %d, from \"%s\" to \"%s\""
#define KT_SP_ENDINGS_Q_LEFT                         "A file whose new name already exists is left as it is and listed afterwards."
#define KT_SP_ENDINGS_Q_OLDKEYS                      "After No, host keys under the old ending \"%s\" are not read."
#define KT_SP_ENDINGS_YES                            "Yes"
#define KT_SP_ENDINGS_NO                             "No"
#define KT_SP_ENDINGS_GOTO                           "Storage && Backup..."   /* a button: && shows one & */
#define KT_SP_ENDINGS_OK                             "OK"

/* The saved-session list (kitty_config_session.c): a session file named
 * outside the ANSI code page (red), and the list's right-click menu. */
#define KT_SP_BAD_TIP                                "This session file needs to be renamed to ANSI characters before KiTTY++ can use it."
#define KT_SP_BAD_TIP_FOLDER                         "This folder needs to be renamed to ANSI characters before KiTTY++ can use the sessions in it."
/* the other red row: a file another file of the same session name hides
 * (srv%20web.ktx beside srv web.ktx), its Rename... prompt, and the refusal
 * of a name that is taken */
#define KT_SP_TWIN_TIP                               "Two files for one session name: this one cannot be opened until it is renamed."
#define KT_SP_TWIN_RENAME_PROMPT                     "New session name:"
#define KT_SP_TWIN_NAME_TAKEN                        "A session \"%s\" already exists."
#define KT_SP_BAD_RENAME_CAP                         "Rename session file"
#define KT_SP_BAD_RENAME_FOLDER_CAP                  "Rename folder"
#define KT_SP_DEL_SESSION_Q                          "Delete the session \"%s\"?"
#define KT_SP_DEL_SESSION_OLD_Q                      "Delete the session \"%s\"?\n\nIts copy in the old KiTTY or PuTTY settings is deleted too."
#define KT_SP_DEL_SESSION_CANCEL                     "Cancel"
#define KT_SP_BAD_RENAME_PROMPT                      "New name (ANSI characters):"
#define KT_SP_MENU_LOAD                              "Load"
#define KT_SP_MENU_OPEN                              "Open"
#define KT_SP_MENU_RENAME                            "Rename..."
#define KT_SP_MENU_DELETE                            "Delete"
#define KT_SP_MENU_EXPLORER                          "Show in Explorer"

/* Moving sessions safely (kitty_sessionrename.c, windows/storage.c). */
#define KT_SP_PATH_BLOCKED                           "A session and a folder would both be \"%s\" in the session folder.\n\n" \
        "Choose another name, or set a session file suffix."
#define KT_SESSRENAME_COPY_FAILED                    "the copy of its registry key did not match the original; nothing was changed"
#define KT_SESSRENAME_LEFTOVER                       "the old registry key could not be removed completely; the session's settings are kept under the key %s"
#define KT_SESSRENAME_NOT_WRITTEN_BACK               "the session could not be written back under its name; its settings are kept under the key %s"
#define KT_SESSRENAME_REFUSED                        "Nothing was moved:\n%s"
#define KT_SESSRENAME_PARTIAL                        "Moved before the failure:\n%s"
#define KT_SESSRENAME_MOVED_PAIR                     "%s -> %s"

/* Manage Sessions (kitty_sessorg.c), Arrange and the folder-delete box. */
#define KT_SP_ORG_BUTTON                             "Manage..."
#define KT_SP_ORG_MIGRATION                          "Manage Sessions..."
#define KT_SP_ORG_MIGRATION_GROUP                    "Session folders"
/* Application > Migration: Arrange, which left Manage Sessions */
#define KT_SP_ORG_ALIGN                              "Session Folder Alignment..."
#define KT_SP_ORG_TITLE                              "Manage Sessions"
/* its right-click menus, the copy box and the empty list */
#define KT_SP_ORG_M_START                            "Start Sessions"
#define KT_SP_ORG_M_MOVE                             "Move to..."
#define KT_SP_ORG_M_COPY                             "Copy to..."
#define KT_SP_ORG_M_RENAME                           "Rename..."
#define KT_SP_ORG_M_CLONE                            "Clone"
#define KT_SP_ORG_M_DELETE                           "Delete"
#define KT_SP_ORG_M_SELALL                           "Select All"
#define KT_SP_ORG_M_NEWFOLDER                        "New folder..."
#define KT_SP_ORG_M_EDIT                             "Edit..."
/* the manual order (a drop between rows): the folder menu's entry, and the
 * status line after a drop or a reset */
#define KT_SP_ORG_M_RESET_ORDER                      "Reset Order"
#define KT_SP_ORG_ORDER_STORED                       "Order stored: %s after %s"
#define KT_SP_ORG_ORDER_STORED_TOP                   "Order stored: %s at the top"
#define KT_SP_ORG_ORDER_RESET                        "Order reset: %s"
#define KT_SP_ORG_ORDER_NOT_STORED                   "Order not stored: %s"
#define KT_SP_ORG_COPY_Q                             "Copy %d sessions to:"
#define KT_SP_ORG_COPY_ONE_Q                         "Copy one session to:"
#define KT_SP_ORG_COPY_BTN                           "Copy"
#define KT_SP_ORG_DEL_Q                              "Delete %d sessions?"
#define KT_SP_ORG_DEL_OLD_Q                          "Delete %d sessions?\n\nTheir copies in the old KiTTY or PuTTY settings are deleted too."
#define KT_SP_ORG_EMPTY                              "No sessions in this folder"
#define KT_SP_ORG_COPY_FAILED                        "%s could not be copied: %s"
#define KT_SP_ORG_FOLDER_DROP_Q                      "Move the folder \"%s\" with everything in it into \"%s\"?"
#define KT_SP_ORG_FOLDER_DROP_BTN                    "Move"
#define KT_SP_ORG_ROOT                               "Folder root"
/* the New folder box's caption; the configuration window's Exit while
 * -manage's Edit... has it open */
#define KT_SP_ORG_NEW_FOLDER                         "New folder"
#define KT_SP_ORG_CLOSE                              "Close"
/* the button on the count row that shows or hides the tag pane */
#define KT_SP_ORG_BTN_TAGS                           "Tag &Editor..."
#define KT_SP_ORG_MOVE_Q                             "Move %d sessions to:"
#define KT_SP_ORG_MOVE_ONE_Q                         "Move one session to:"
#define KT_SP_ORG_MOVE_BTN                           "Move"
#define KT_SP_ORG_CANCEL                             "Cancel"
#define KT_SP_ORG_OK                                 "OK"
#define KT_SP_ORG_NAME_LABEL                         "Name:"
#define KT_SP_ORG_RENAME_SESSION_CAP                 "Rename session"
#define KT_SP_ORG_RENAME_FOLDER_CAP                  "Rename folder"
#define KT_SP_ORG_NAME_BAD                           "A name cannot be empty or contain \\ (the folder separator)."
#define KT_SP_ORG_FOLDER_EXISTS                      "A folder \"%s\" already exists."
#define KT_SP_ORG_NOT_EMPTY_INTO_SELF                "A folder cannot move into itself."
#define KT_SP_ORG_COUNT                              "%d sessions"
#define KT_SP_ORG_COUNT_ONE                          "1 session"
#define KT_SP_ORG_LIST_MORE                          "\n(+%d)"
#define KT_SP_ARRANGE_Q                              "%d sessions are in folders by their Folder value only.\n\n" \
        "Align them now? Each session moves to its folder path, for example Linux\\web\\srv01. " \
        "Its saved password, jump list entry and launcher entries move with it."
#define KT_SP_ARRANGE_Q_ONE                          "1 session is in a folder by its Folder value only.\n\n" \
        "Align it now? It moves to its folder path, for example Linux\\web\\srv01. " \
        "Its saved password, jump list entry and launcher entries move with it."
#define KT_SP_ARRANGE_REG                            "The registry sessions are backed up first."
#define KT_SP_ARRANGE_DIR                            "The session files move into subfolders of Sessions."
#define KT_SP_ARRANGE_NOW                            "Align now"
#define KT_SP_ARRANGE_LATER                          "Later"
#define KT_SP_ARRANGE_LATER_NOTE                     "Session Folder Alignment is in Application > Migration."
#define KT_SP_ARRANGE_NONE                           "No session is in a folder by its Folder value only."
#define KT_SP_ARRANGE_DONE                           "%d sessions aligned."
#define KT_SP_ARRANGE_DONE_ONE                       "1 session aligned."
#define KT_SP_ARRANGE_CLASH                          "Nothing was moved. These folder paths are already taken:\n%s"
/* Follows KT_SP_ARRANGE_DONE / _DONE_ONE when some paths were taken. */
#define KT_SP_ARRANGE_LEFT                           " These were left as they are because the folder path is already taken:\n%s"
#define KT_SP_DEL_HEAD_ONE                           "\"%s\" contains one session."
#define KT_SP_DEL_HEAD_MANY                          "\"%s\" contains %d sessions."
#define KT_SP_DEL_HEAD_SUB                           "\"%s\" contains %d sessions in %d folders."
#define KT_SP_DEL_DEST_ONE                           "Delete the folder and move the session to:"
#define KT_SP_DEL_DEST_MANY                          "Delete the folder and move the sessions to:"
#define KT_SP_DEL_KEPT_ONE                           "The session itself is kept."
#define KT_SP_DEL_KEPT_MANY                          "The sessions themselves are kept."
#define KT_SP_DEL_BTN                                "Delete"
#define KT_SP_DEL_CLASH                              "Nothing was moved. These sessions already exist in \"%s\":\n%s\n\n" \
        "Choose another folder or rename them first."
/* Manage Sessions' tag pane (kitty_sessorg.c, hknet/KiTTY#60) */
#define KT_SP_ORG_TAG_LABEL                          "&Tag:"
#define KT_SP_ORG_BTN_LAUNCH                         "&Launch"
#define KT_SP_ORG_M_UNTAG                            "Remove from Tag"
#define KT_SP_ORG_UNTAG_Q                            "Remove the tag \"%s\" from %d sessions?"
#define KT_SP_ORG_UNTAG_ONE_Q                        "Remove the tag \"%s\" from one session?"
#define KT_SP_ORG_UNTAG_BTN                          "Remove"
#define KT_SP_ORG_LAUNCH_Q                           "Start %d sessions?"
#define KT_SP_ORG_LAUNCH_BTN                         "Start"
#define KT_SP_ORG_TAG_EMPTY                          "No session carries this tag"
#define KT_SP_ORG_TAG_NONE                           "Pick a tag, or drag sessions here to tag them"
/* Application > Migration > (old) KiTTY Folders: the suffix of the old store. */
#define KT_MIGF_SUFFIX                               "Suffix to remove from file names"

/* ---- resource scripts ---- */
/* Dialog templates in windows/kitty.rc, pageant.rc, puttygen.rc and
 * putty-common.rc2 read their text from here. windres runs the C preprocessor
 * over the .rc, so a macro stands in for the literal - but ONLY a macro whose
 * value is ONE string token: the resource compiler does not concatenate
 * adjacent literals, so nothing in this section may be split across lines.
 * Names: KT_RC_<dialog>_<what> after the IDD_ (or the numeric id's role). */

/* kitty.rc: IDD_KITTYABOUT */
#define KT_RC_KITTYABOUT_CAPTION                     "About KiTTY++"
#define KT_RC_KITTYABOUT_BLURB                       "KiTTY++ by kapper.net.\nBased on PuTTY by Simon Tatham and KiTTY by Cyril Dupont (9bis.com) - thanks to all contributors."
#define KT_RC_KITTYABOUT_WEBPAGE                     "Visit github.com/hknet/KiTTY"

/* kitty.rc: IDD_MASTERPW (the caption is IDD_MPWMOVED's too) */
#define KT_RC_MASTERPW_CAPTION                       "KiTTY++ master password"
#define KT_RC_MASTERPW_LABEL                         "Master password:"
#define KT_RC_MASTERPW_CONFIRM_LABEL                 "Confirm master password:"

/* kitty.rc: IDD_EXPORTPW (MODEDPAPI is IDD_STOREMOVEPW's too) */
#define KT_RC_EXPORTPW_CAPTION                       "Export sessions"
#define KT_RC_EXPORTPW_INTRO                         "Choose how the exported session files are protected. This password belongs to the exported files only: it is not your master password, and nothing about the sessions saved here is changed."
#define KT_RC_EXPORTPW_MODEPW                        "Protect with a &password (can be imported on any PC)"
#define KT_RC_EXPORTPW_PASS_LABEL                    "Password (at least 5 characters):"
#define KT_RC_EXPORTPW_MODEDPAPI                     "Protect for &this PC only (no password)"
#define KT_RC_EXPORTPW_DPAPIWARN                     "The exported files can then only be imported with THIS Windows account on THIS PC. Copying them to another PC will not work."
#define KT_RC_EXPORTPW_EXPORT                        "&Export"

/* kitty.rc: IDD_STOREMOVEPW (caption = KT_INIMIG_OUT_GROUP) */
#define KT_RC_STOREMOVEPW_INTRO                      "Choose how the passwords saved in the copy are protected. Nothing about this KiTTY++ changes."
#define KT_RC_STOREMOVEPW_MODEPW                     "Protect with a &master password (the copy asks for it once per start, works on any PC)"
#define KT_RC_STOREMOVEPW_PASS_LABEL                 "Master password (at least 5 characters):"
#define KT_RC_STOREMOVEPW_DPAPIWARN                  "The copy can then read its passwords only under THIS Windows account on THIS PC. A moved or synced copy cannot."

/* kitty.rc: IDD_EXPORTDONE (caption = KT_CAP_SESSION_EXPORT) */
#define KT_RC_EXPORTDONE_PW_LABEL                    "Export password:"

/* kitty.rc: IDD_IMPORTPW */
#define KT_RC_IMPORTPW_CAPTION                       "Import sessions"
#define KT_RC_IMPORTPW_PASS_LABEL                    "Import password:"
#define KT_RC_IMPORTPW_IMPORT                        "&Import"

/* kitty.rc: IDD_MPWMOVED (OPEN_FOLDER is pageant.rc IDD_HELLOPROTECT's too) */
#define KT_RC_MPWMOVED_COPY_PATH                     "&Copy path"
#define KT_RC_MPWMOVED_OPEN_FOLDER                   "&Open folder"

/* kitty.rc: IDD_UPDATEBOX (caption = KT_CAP_UPDATE) */
#define KT_RC_UPDATEBOX_NOTES                        "&Release notes"
#define KT_RC_UPDATEBOX_UPDATE                       "&Update now"
#define KT_RC_UPDATEBOX_LATER                        "&Later"

/* kitty.rc: IDD_INPUTBOX, IDD_INPUTBOXMULTI, IDD_INPUTBOXPW (one caption) */
#define KT_RC_INPUTBOX_CAPTION                       "KiTTY++ text input"
#define KT_RC_INPUTBOX_PROMPT                        "Text to send to the terminal:"
#define KT_RC_INPUTBOXMULTI_PROMPT                   "Text to send (Shift+Return):"
#define KT_RC_INPUTBOXPW_PROMPT                      "Password to send to the terminal:"

/* kitty.rc: IDD_TITLEVARS */
#define KT_RC_TITLEVARS_CAPTION                      "Window title placeholders"
#define KT_RC_TITLEVARS_INTRO                        "Double-click a placeholder (or select one and press Copy) to put it on the clipboard, then paste it into the Window title field."

/* kitty.rc: IDD_OSC52READ (Deny = KT_REMOTE_CLIPBOARD_DENY) */
#define KT_RC_OSC52READ_CAPTION                      "KiTTY++ - a server wants to read your clipboard"
#define KT_RC_OSC52READ_VIEW                         "&View..."
#define KT_RC_OSC52READ_APPLY_LABEL                  "Apply this decision to:"
#define KT_RC_OSC52READ_ONCE                         "just this &request"
#define KT_RC_OSC52READ_SESSION                      "the rest of this terminal &session"
#define KT_RC_OSC52READ_ALWAYSDENY                   "Always &deny for this host (saved in the session)"

/* kitty.rc: IDD_HELPBOX */
#define KT_RC_HELPBOX_CAPTION                        "KiTTY++ internal commands"

/* pageant.rc: IDD_LOAD_PASSPHRASE */
#define KT_RC_LOAD_PASSPHRASE_CAPTION                "kageant: Loading Encrypted Key"
#define KT_RC_LOAD_PASSPHRASE_PROMPT                 "Enter passphrase to load key"

/* pageant.rc: IDD_ONDEMAND_PASSPHRASE (three static lines) */
#define KT_RC_ONDEMAND_PASSPHRASE_CAPTION            "kageant: Decrypting Stored Key"
#define KT_RC_ONDEMAND_PASSPHRASE_LINE1              "A client of kageant wants to use the following encrypted key:"
#define KT_RC_ONDEMAND_PASSPHRASE_LINE2              "If you intended this, click in this box to make sure it has"
#define KT_RC_ONDEMAND_PASSPHRASE_LINE3              "input focus, then enter the passphrase to decrypt the key."

/* pageant.rc: IDD_KEYLIST (caption = KT_CAP_KA_KEY_LIST) */
#define KT_RC_KEYLIST_ADDKEY_ENC                     "Add Key (&encrypted)"
#define KT_RC_KEYLIST_MOVEUP                         "Move &Up"
#define KT_RC_KEYLIST_MOVEDOWN                       "Move D&own"
#define KT_RC_KEYLIST_CONFIRM_LABEL                  "Confirm key use:"
#define KT_RC_KEYLIST_CONFIRM_YES                    "Ever&y use"
#define KT_RC_KEYLIST_CONFIRM_AUTO                   "By key co&mment"
#define KT_RC_KEYLIST_RESUMECONFIRM                  "Stop rejec&ting keys"
#define KT_RC_KEYLIST_NEWKEY                         "Ne&w key..."
#define KT_RC_KEYLIST_STOPAGENT                      "Stop a&gent"
#define KT_RC_KEYLIST_FPTYPE_LABEL                   "&Fingerprint type:"
#define KT_RC_KEYLIST_SHOWUNAVAIL                    "Show unavailable keys"
#define KT_RC_KEYLIST_RETRY                          "Retry unavailable &keys"

/* pageant.rc: IDD_KEYDETAILS (caption = KT_CAP_KA_KEY_DETAILS) */
#define KT_RC_KEYDETAILS_KEY                         "Key:"
#define KT_RC_KEYDETAILS_STATE                       "State:"
#define KT_RC_KEYDETAILS_FINGERPRINTS                "Fingerprints:"
#define KT_RC_KEYDETAILS_COMMENT                     "Comment:"
#define KT_RC_KEYDETAILS_LOADED_FROM                 "Loaded from:"
#define KT_RC_KEYDETAILS_LOCATE                      "&Locate..."
#define KT_RC_KEYDETAILS_LIFETIME                    "Lifetime:"
#define KT_RC_KEYDETAILS_DEFER                       "Load this key &deferred at startup (passphrase at first use)"
#define KT_RC_KEYDETAILS_CONFIRM_LABEL               "Confir&m each use:"
#define KT_RC_KEYDETAILS_AUTOENC_LABEL               "Re-encr&ypt after idle:"
#define KT_RC_KEYDETAILS_ACCEPT                      "&Accept this key"
#define KT_RC_KEYDETAILS_PROTECT                     "&Protect with Windows Hello..."
#define KT_RC_KEYDETAILS_FORGET                      "For&get a path..."
#define KT_RC_KEYDETAILS_DEST                        "Destinations:"
#define KT_RC_KEYDETAILS_RESTRICT                    "&Restrict..."
#define KT_RC_KEYDETAILS_CERTS                       "Certificates:"
/* pageant.rc: IDD_KEYRULES (caption = KT_CAP_KA_KEY_RULES) */
#define KT_RC_KEYRULES_TREE                          "Keys and destinations:"
#define KT_RC_KEYRULES_ADD                           "&Add destination"
#define KT_RC_KEYRULES_REMOVE                        "Re&move"
#define KT_RC_KEYRULES_HOST                          "&Host:"
#define KT_RC_KEYRULES_MATCH                         "&Pattern:"
#define KT_RC_KEYRULES_USER                          "&User:"
#define KT_RC_KEYRULES_VIA                           "&Via host:"
#define KT_RC_KEYRULES_FORWARD                       "Allow agent &forwarding to the other destinations"
#define KT_RC_KEYRULES_LOOKUP                        "&Look up host keys"
#define KT_RC_KEYRULES_KEYS                          "Host keys:"
#define KT_RC_KEYRULES_CA                            "CA:"
/* under the CA, shown while its Valid hosts has a port condition */
#define KT_RC_KEYRULES_CA_IGNORE_PORT                "Ignore the port for clients that send none (OpenSSH's ssh.exe)"

/* pageant.rc: IDD_KEYSETTINGS (caption = KT_CAP_KA_SETTINGS) */
#define KT_RC_KEYSETTINGS_NOTICE_LABEL               "Notification &display time (seconds):"
#define KT_RC_KEYSETTINGS_NOTICE_HINT                "blank = each notification's own default"
#define KT_RC_KEYSETTINGS_THEME_LABEL                "&Colour theme:"
#define KT_RC_KEYSETTINGS_THEME_HINT                 "Dark needs Windows 10 1809 or newer; anything older stays light."
#define KT_RC_KEYSETTINGS_BLOCKADD                   "Block keys &added by client programs"
#define KT_RC_KEYSETTINGS_BLOCKREMOVE                "Block key re&moval by client programs"
/* No accelerator on the next two: the letters are unique per DIALOG (free:
 * j q x). Only the first holds one of them, the x of "-x". */
#define KT_RC_KEYSETTINGS_ALLOWIPCLOCK               "Allow client programs to lock the agent (ssh-add -x / -X)"
/* the Agent page, under "Register as Windows OpenSSH agent": [Agent]
 * readknownhosts. KiTTY++ never writes the file. */
#define KT_RC_KEYSETTINGS_KNOWNHOSTS                 "Read the OpenSSH known_hosts file"
#define KT_RC_KEYSETTINGS_BLOCKFWD                   "&Block changes through agent forwarding (add, remove, lock)"
#define KT_RC_KEYSETTINGS_ALLOWWMCD                  "Allow requests by window messages (PuTTY before 0.75)"
/* [Agent] leavepageantwindow: kageant creates no Pageant window. Greys the
 * row above (no window, no window messages). */
#define KT_RC_KEYSETTINGS_LEAVEWINDOW                "Leave the Pageant window to another program (KeeAgent, gpg-agent)"
/* the Clients page: no accelerators, the letters are taken on this dialog */
#define KT_RC_KEYSETTINGS_PIPECLIENTS_LABEL          "Pipe clients:"
#define KT_RC_KEYSETTINGS_PIPECLIENTS_CHANGE         "Change..."
#define KT_RC_KEYSETTINGS_REFUSED_LABEL              "Refused since kageant started:"
#define KT_RC_KEYSETTINGS_TRUSTCLIENT                "Trust..."
/* the Clients page: opens kitty.exe on Application > Security > Trusted Agents */
#define KT_RC_KEYSETTINGS_TAPANEL                    "Trusted Agents..."
#define KT_RC_KEYSETTINGS_CLIENTS_NOTE               "The list of trusted programs: KiTTY++ settings, Application > Security > " \
        "Trusted Agents. Requests by window messages follow their own setting on the Security page."
/* the Forwarding page: no accelerators, the letters are taken on this dialog */
#define KT_RC_KEYSETTINGS_FWD_LABEL                  "Forward to other agents"
#define KT_RC_KEYSETTINGS_FWD_ADDPIPE                "Add pipe..."
#define KT_RC_KEYSETTINGS_FWD_ADDWIN                 "Add window"
#define KT_RC_KEYSETTINGS_FWD_REMOVE                 "Remove"
#define KT_RC_KEYSETTINGS_FWD_UP                     "Up"
#define KT_RC_KEYSETTINGS_FWD_DOWN                   "Down"
#define KT_RC_KEYSETTINGS_FWD_HOLDERS_LABEL          "Targets:"
#define KT_RC_KEYSETTINGS_FWD_TRUSTED                "Trusted agents only"
#define KT_RC_KEYSETTINGS_FWD_ANY                    "Any program holding the pipe or window"
#define KT_RC_KEYSETTINGS_FWD_LISTWAIT               "Key list wait per target:"
#define KT_RC_KEYSETTINGS_FWD_LISTHINT               "s (1-30)"
#define KT_RC_KEYSETTINGS_FWD_SIGNWAIT               "Sign wait:"
#define KT_RC_KEYSETTINGS_FWD_SIGNHINT               "s (5-300)"
#define KT_RC_KEYSETTINGS_FWD_NOTE                   "Clients decides which programs may send requests to kageant. " \
        "Forwarding decides which programs may sign them."
#define KT_RC_FWDPIPE_CAPTION                        "Add pipe"
#define KT_RC_FWDPIPE_PREFIX                         "\\\\.\\pipe\\"
#define KT_RC_FWDPIPE_HINT                           "KeeAgent, gpg-agent, Bitwarden and the Windows OpenSSH agent: " \
        "openssh-ssh-agent"
#define KT_RC_KEYSETTINGS_OPENSSHPIPE                "Serve the &Windows OpenSSH agent pipe (ssh.exe, ssh-add, KeePassXC)"
#define KT_RC_KEYSETTINGS_OSSHSERVICE                "Windows OpenSSH service..."
#define KT_RC_KEYSETTINGS_EXTRAPIPE                  "Additional named pipe \\\\.\\pipe\\"
#define KT_RC_KEYSETTINGS_SSHAUTHSOCK                "Set SSH_AUTH_SOCK to the additional named pipe"
/* kageant -h and a startup entry's destinations (kitty_kageant_dest.c) */
#define KT_KA_DEST_REFUSED_FMT                       "Destination '%s': %s."
#define KT_KA_DEST_NO_KEY_FMT                        "No host key found for %s in the KiTTY++ host-key store."
#define KT_KA_DEST_NO_KEY_KH_FMT                     "No host key found for %s in the KiTTY++ host-key store or in OpenSSH's known_hosts."
#define KT_RC_KEYSETTINGS_WINLOCK_LABEL              "Action when Windows is locked:"
#define KT_RC_KEYSETTINGS_HELLO                      "Confirm key use with Windows &Hello"
#define KT_RC_KEYSETTINGS_TTL_LABEL                  "&Passphrase cache time (seconds):"
#define KT_RC_KEYSETTINGS_TTL_HINT                   "0 = do not cache; blank = the default 60; maximum 300 (5 min). Keys that share a passphrase then load with one prompt."
#define KT_RC_KEYSETTINGS_HELLOTTL_LABEL             "Windows Hello cach&e time (seconds):"
#define KT_RC_KEYSETTINGS_HELLOTTL_HINT              "One Hello covers a batch; 0 = every unlock asks; blank = the default 60. Maximum 300."
#define KT_RC_KEYSETTINGS_AUTOENC_LABEL              "Re-encr&ypt idle keys:"
#define KT_RC_KEYSETTINGS_AUTOENC_HINT               "immediately = re-encrypt right after each use; otherwise 30 s to 7 d"
#define KT_RC_KEYSETTINGS_RETRY_LABEL                "Load startup keys f&rom newly attached drives:"
#define KT_RC_KEYSETTINGS_UNLOAD                     "&Unload keys when their drive is removed"
#define KT_RC_KEYSETTINGS_QUIET                      "Suppress notifications for missin&g startup keys"
#define KT_RC_KEYSETTINGS_ARRIVAL                    "Notify when startup keys become available"
#define KT_RC_KEYSETTINGS_AGENTLOG                   "Enable the agent &log"
#define KT_RC_KEYSETTINGS_LOGPATH_LABEL              "Agent log &file path (blank = default):"
#define KT_RC_KEYSETTINGS_LOGKB_LABEL                "Maximum log file si&ze (KB):"
#define KT_RC_KEYSETTINGS_LOGKEEP_LABEL              "Number of ro&tated files to keep:"
#define KT_RC_KEYSETTINGS_LOGDAYS_LABEL              "Rotated f&ile retention (days, 0 = never deleted):"
#define KT_RC_KEYSETTINGS_LOGNOTE                    "The log is evidence, not proof - see the manual."
#define KT_RC_KEYSETTINGS_LOGSINK_LABEL              "Agent log destination:"
#define KT_RC_KEYSETTINGS_LOGSINK_FILE               "File"
#define KT_RC_KEYSETTINGS_LOGSINK_EVENTLOG           "Windows Event Log"
#define KT_RC_KEYSETTINGS_LOGSINK_BOTH               "File and Windows Event Log"
#define KT_RC_KEYSETTINGS_LOGSINK_HINT               "Windows Event Log: Applications and Services Logs > KiTTY++_Agent when installed for all users, else the Application log. Source KiTTY++_agent."
#define KT_RC_KEYSETTINGS_EVENTVIEWER                "Event &Viewer"
/* Under the log's settings: what switching the log on also writes. */
#define KT_RC_KEYSETTINGS_LOGCHAIN_HINT              "Log check: kageant signs anchor records (event 171) and writes them to the Windows Event Log, also with the file as the only destination."

/* pageant.rc: IDD_AUDITVIEW (caption = KT_CAP_KA_AGENT_LOG), IDD_AUDITDETAIL */
#define KT_RC_AUDITVIEW_FILTER_LABEL                 "&Filter:"
#define KT_RC_AUDITVIEW_APP_LABEL                    "&App:"
#define KT_RC_AUDITVIEW_ENABLE                       "&Logging"
#define KT_RC_AUDITVIEW_EVENTVIEWER                  KT_RC_KEYSETTINGS_EVENTVIEWER
#define KT_RC_AUDITVIEW_VERIFY                       "Verif&y"
#define KT_RC_AUDITDETAIL_CAPTION                    "kageant - agent log record"

/* pageant.rc: IDD_ABOUT (the two buttons are puttygen.rc's About box's too) */
#define KT_RC_ABOUT_CAPTION                          "About kageant"
#define KT_RC_ABOUT_LICENCE                          "View &Licence"
#define KT_RC_ABOUT_WEBSITE                          "Visit &Web Site"

/* pageant.rc IDD_LICENCE, puttygen.rc 214, putty-common.rc2 IDD_LICENCEBOX */
#define KT_RC_LICENCE_CAPTION                        "KiTTY++ Licence"

/* pageant.rc: IDD_HELLOPROTECT (KEYFILE is puttygen.rc IDD_KGHELLODOORS' too) */
#define KT_RC_HELLOPROTECT_CAPTION                   "kageant - protect a key with Windows Hello"
#define KT_RC_HELLOPROTECT_KEYFILE                   "Key file:"
#define KT_RC_HELLOPROTECT_DEST                      "Protected copy:"
#define KT_RC_HELLOPROTECT_BROWSE                    "&Browse..."
#define KT_RC_HELLOPROTECT_SRCPASS                   "Current passphrase:"
#define KT_RC_HELLOPROTECT_USESRCPASS                "&Use the current passphrase as the recovery passphrase"
#define KT_RC_HELLOPROTECT_RECPASS                   "Recovery passphrase:"
#define KT_RC_HELLOPROTECT_RECPASS2                  "Confirm:"
#define KT_RC_HELLOPROTECT_HELLOONLY                 "&No recovery passphrase - Windows Hello and the printed secret only"
#define KT_RC_HELLOPROTECT_HELLOONLY_POLICY          "&No recovery passphrase - Windows Hello only"
#define KT_RC_HELLOPROTECT_REPLACE                   "&Replace this key's startup entry with the protected copy"
#define KT_RC_HELLOPROTECT_SIDEBOUND                 "Printout is a recover&y code bound to the .hello file (not"
#define KT_RC_HELLOPROTECT_SIDEBOUND2                "the key's passphrase - it opens nothing without the file)"

/* puttygen.rc: 210 = passphrase prompt (KGPASS), 213 = About (KGABOUT),
 * 215 = private key file parameters (KGPPKPARAMS), 216 = certificate info
 * (KGCERTINFO); 201's caption = KT_CAP_KGEN_TITLE */
#define KT_RC_KGPASS_CAPTION                         "KiTTY++ Key Generator: Enter Passphrase"
#define KT_RC_KGPASS_PROMPT                          "Enter passphrase for key"
#define KT_RC_KGABOUT_CAPTION                        "About KiTTY++ Key Generator"
#define KT_RC_KGCERTINFO_CAPTION                     "KiTTY++ Key Generator: certificate information"

/* puttygen.rc: IDD_KGHELLODOORS */
#define KT_RC_KGHELLODOORS_CAPTION                   "KiTTY++ Key Generator - Windows Hello doors"
#define KT_RC_KGHELLODOORS_INTRO                     "Everything that opens this key:"
#define KT_RC_KGHELLODOORS_REMOVE                    "&Remove selected entry"
#define KT_RC_KGHELLODOORS_ADD                       "&Add this computer..."
#define KT_RC_KGHELLODOORS_NOTE1                     "Removing needs no unlock; adding asks for the recovery"
#define KT_RC_KGHELLODOORS_NOTE2                     "passphrase or the printed secret, then Windows Hello."

/* ---- the startup guards (kitty/kitty_renameguard.c) ---- */

/* Both are shown once and then the program exits: a message box for the
 * windowed programs, one line on stderr for the command-line ones. */
#define KT_RENAME_GUARD_TITLE                        KT_CAP_KITTYPP

/* The file name does not begin with the program's own name. First %s is that
 * name, second is the file name found. */
#define KT_RENAME_GUARD_MSG                          "Renamed executable: this program runs only as %s*.exe. Found: %s"

/* A release build no longer carries our signature. %s is the short technical
 * reason - "bad digest", "not signed", "signer: <CN>". */
#define KT_SIGNATURE_GUARD_MSG                       "Signature check failed: this program is not signed by its publisher. Found: %s"

/* A release file no longer matches what was released (kitty/kitty_selfcheck.c).
 * %s is the short technical reason - "modified", "bad stamp", "no stamp",
 * "truncated", "cannot check". */
#define KT_SELFCHECK_GUARD_MSG                       "Integrity check failed: this program file was changed after its release. Found: %s"

#endif /* KITTY_TEXT_H */
