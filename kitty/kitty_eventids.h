/*
 * kitty_eventids.h - every Windows Event Log event ID of the suite, in one
 * table: its block, the source it is reported under, the kind of record
 * (insertion string %1) and the fields that follow it (%2 onwards, in this
 * order). windows/kitty_events.mc carries one message per ID, written
 * "%1%nfield: %2%n...%0" from this table, and the manual's appendix
 * doc/eventids.but one row per ID; tools/check-kitty-events.py compares
 * both with this table, test/test_eventids.c checks the blocks.
 * docs/EVENT-IDS.md is generated from this table and kept in sync by the
 * same check (--write-appendix rewrites it).
 *
 * The blocks:
 *   0        text only (source KiTTY++): no longer written, kept for the records of earlier versions
 *   100-199  kageant's agent log (KiTTY++_agent, log KiTTY++_Agent)
 *   200-299  kitty.exe sessions (KiTTY++_kitty, log KiTTY++_Session)
 *   300-399  klink, kscp, ksftp (KiTTY++_cli, log KiTTY++_Session)
 *   400-499  kittygen, kittygen-cli (KiTTY++_kittygen, log KiTTY++_Session)
 *   900-999  the suite (KiTTY++, Application log, always written)
 * Without the system-wide installation a source is unknown to Windows and
 * its events land in the Application log, with the same event ID and the
 * same event data.
 *
 * Every record written has an ID of its own with its fields: nothing
 * writes ID 0 any more. tools/check-kitty-events.py fails the build on a
 * ReportEvent call with the literal ID 0, on an agent log kind that has no
 * ID (kitty_auditlog.c, audit_kinds) and on a kitty_wev_suite ID that has
 * no row here.
 *
 * In 2xx and 3xx the same offset is the same kind with the same fields:
 * kitty.exe and the command-line tools share the SSH code that reports
 * them, and only the block differs. The order of an existing field list
 * never changes; a new field is appended at its end, here and in the .mc.
 *
 * No Win32 here. The table itself is compiled only where
 * KITTY_EVENTIDS_TABLE is defined (kitty_winevent.c, kitty_auditchain.c,
 * the unit tests).
 */
#ifndef KITTY_EVENTIDS_H
#define KITTY_EVENTIDS_H

/* Sources, and the log the system-wide installation registers 2xx-4xx in */
#define KITTY_EVSRC_SUITE      "KiTTY++"
#define KITTY_EVSRC_AGENT      "KiTTY++_agent"
#define KITTY_EVSRC_KITTY      "KiTTY++_kitty"
#define KITTY_EVSRC_CLI        "KiTTY++_cli"
#define KITTY_EVSRC_KITTYGEN   "KiTTY++_kittygen"
#define KITTY_EVLOG_SESSION    "KiTTY++_Session"

/* Block bases */
#define KITTY_EVB_TEXT         0
#define KITTY_EVB_AGENT        100
#define KITTY_EVB_KITTY        200
#define KITTY_EVB_CLI          300
#define KITTY_EVB_KITTYGEN     400
#define KITTY_EVB_SUITE        900

/* Offsets in the session blocks (kitty.exe 2xx, klink/kscp/ksftp 3xx) */
#define KITTY_EVO_SESSION_OPEN      0
#define KITTY_EVO_SESSION_CLOSE     1
#define KITTY_EVO_HOSTKEY_KNOWN     10
#define KITTY_EVO_HOSTKEY_NEW       11
#define KITTY_EVO_HOSTKEY_MISMATCH  12
#define KITTY_EVO_HOSTKEY_UPDATE    13   /* the host key update (hostkeys-00) */
#define KITTY_EVO_AUTH_OK           20
#define KITTY_EVO_AUTH_FAILED       21
#define KITTY_EVO_PROXY_USED        25
#define KITTY_EVO_AGENT_UNVERIFIED  26   /* [KiTTY] verifyagent */
#define KITTY_EVO_AGENT_UNINSPECTED 27
#define KITTY_EVO_AGENT_TRUSTED     28   /* the trusted agents list */
#define KITTY_EVO_FAREND_REFUSED    30   /* kitty.exe only */
#define KITTY_EVO_TRANSFER_DONE     30   /* command-line tools only */
#define KITTY_EVO_TRANSFER_FAILED   31   /* command-line tools only */
#define KITTY_EVO_TERM_TRANSFER_DONE   40   /* kitty.exe only: in-terminal */
#define KITTY_EVO_TERM_TRANSFER_FAILED 41   /* kitty.exe only: in-terminal */
/* The offsets below this one are shared by 2xx and 3xx. */
#define KITTY_EVO_SHARED_END        30

/* Offsets in the kittygen block */
#define KITTY_EVO_KEY_GENERATED     0
#define KITTY_EVO_PRIVATE_SAVED     1
#define KITTY_EVO_PUBLIC_SAVED      2
#define KITTY_EVO_PASSPHRASE_CHANGED 3

/* The suite's IDs */
#define KITTY_EV_PROGRAM_REFUSED    900
#define KITTY_EV_LOG_RETENTION      901
#define KITTY_EV_MISSING_FEATURES   902
#define KITTY_EV_SESSION_SAVE_FAILED 903
#define KITTY_EV_STORE_ACL_NOT_SET  904
#define KITTY_EV_APP_FILE_WARNING   905
#define KITTY_EV_HELPER_PROGRAM     906
#define KITTY_EV_SESSION_LOG_NOT_WRITTEN 907
#define KITTY_EV_BACKUP_REFUSED      908
#define KITTY_EV_KEY_POLICY_REFUSED  909

struct kitty_eventid {
    unsigned id;
    unsigned block;
    const char *source;
    const char *kind;       /* %1; NULL for ID 0, whose %1 is the text */
    const char *fields;     /* %2 on, space separated */
    const char *level;      /* the level, as the manual's appendix gives it
                             * (doc/eventids.but, kitty-eventids) */
};

#ifdef KITTY_EVENTIDS_TABLE
static const struct kitty_eventid kitty_eventids[] = {
    /* no longer written: kept so the records of earlier versions still
     * show their text */
    {   0, KITTY_EVB_TEXT,  KITTY_EVSRC_SUITE, NULL, "",
      "no longer written (records of earlier versions)" },

    /* kageant: kitty/kitty_auditlog.c, audit_kinds */
    { 100, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "sign",
      "fp comment result reason req reqpath pid dest fwd seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 101, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "confirm",
      "fp comment result reason req reqpath pid dest fwd seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 102, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "session-bind",
      "result dest forwarding req reqpath pid seq sig ts prev",
      "Information" },
    { 103, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "request",
      "result reason req reqpath pid dest fwd seq sig ts prev",
      "Warning" },
    { 104, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "restricted",
      "fp comment result reason req reqpath pid dest fwd rule seq sig ts prev",
      "Warning; Information for keys-added" },
    { 110, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "add",
      "fp comment result reason req reqpath pid path restrict seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 111, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "loadkey", "path result enc seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 112, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "forget-path", "path result seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 113, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "retry",
      "trigger loaded refused absent broken seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 114, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "remove",
      "fp comment result reason req reqpath pid seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 115, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "remove-all",
      "fp comment result reason req reqpath pid seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 116, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "rules",
      "fp comment result reason req reqpath pid restrict seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    /* a startup key back in the agent: its file turned up on a drive
     * (kageant_retry_pending_pass), one record per key */
    { 117, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "key-arrival",
      "fp comment path trigger seq sig ts prev",
      "Information" },
    { 120, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "lock",
      "fp comment result reason req reqpath pid seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 121, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "unlock",
      "fp comment result reason req reqpath pid seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 130, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "hello-enrol",
      "path result detail seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 131, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "hello-protect",
      "path dest result detail err seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 132, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "hello-unlock",
      "path result detail seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 140, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "keyfile-warning",
      "path warning seq sig ts prev",
      "Warning" },
    { 141, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "certificate",
      "fp comment result valid seq sig ts prev",
      "Information; Warning for expired and not-yet-valid" },
    { 142, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "knownhosts-revoked",
      "host fp path seq sig ts prev",
      "Warning" },
    { 143, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "knownhosts-damaged",
      "path line seq sig ts prev",
      "Warning" },
    { 150, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "reencrypt-all",
      "fp comment result reason req reqpath pid seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 151, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "reencrypt",
      "fp comment result reason req reqpath pid seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 152, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "decrypt",
      "fp comment result trigger req reqpath pid seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 160, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "agent", "result seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 161, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "foreign-window",
      "program ownerpid state seq sig ts prev",
      "Warning" },
    { 162, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "agent-pipe",
      "pipe program state seq sig ts prev",
      "Information (Warning for held)" },
    /* a pipe client refused under "Pipe clients: KiTTY++ programs and
     * trusted programs only": once per program per run; on Windows XP,
     * which reports no pipe client, "served" once per run */
    { 163, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "pipe-client",
      "pipe program pid result reason seq sig ts prev",
      "Warning" },
    /* a forwarding target refused, absent, not answering in time, or served
     * while not trusted (kitty/kitty_agentfwd.c) */
    { 164, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "forward-target",
      "target program pid fp result reason seq sig ts prev",
      "Warning" },
    /* 100 and 101 for a key another agent holds (pageant.c, the
     * forwarded request): its target and the program serving it */
    { 165, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "forward-sign",
      "fp comment result reason req reqpath pid dest fwd target program seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 166, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "forward-confirm",
      "fp comment result reason req reqpath pid dest fwd target program seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    { 170, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "logrotate", "result seq sig ts prev",
      "Information; Warning for a refusal or failure" },
    /* the chain's anchors (kitty/kitty_auditchain.h): written whatever the
     * sinks are. Every agent row ends with seq sig ts prev: the event
     * alone gives back the signed line (kitty_auditchain_event_line) */
    { 171, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "logchain",
      "result run logkey file fragment value rotation keep expired seq sig "
      "ts prev",
      "Information" },
    /* the summary of a record's repeats (kitty_auditchain_repeat) */
    { 172, KITTY_EVB_AGENT, KITTY_EVSRC_AGENT, "repeated",
      "count first last of seq sig ts prev",
      "Information" },

    /* kitty.exe */
    { 200, KITTY_EVB_KITTY, KITTY_EVSRC_KITTY, "session-open",
      "session host port proto addr from pid",
      "Information" },
    { 201, KITTY_EVB_KITTY, KITTY_EVSRC_KITTY, "session-close",
      "session host port result reason exitcode pid",
      "Information; Warning when fatal" },
    { 210, KITTY_EVB_KITTY, KITTY_EVSRC_KITTY, "hostkey-known",
      "host port keytype fp basis pid proxy",
      "Information" },
    { 211, KITTY_EVB_KITTY, KITTY_EVSRC_KITTY, "hostkey-new",
      "host port keytype fp result pid proxy",
      "Information; Warning when refused" },
    { 212, KITTY_EVB_KITTY, KITTY_EVSRC_KITTY, "hostkey-mismatch",
      "host port keytype fp result pid proxy",
      "Warning" },
    { 213, KITTY_EVB_KITTY, KITTY_EVSRC_KITTY, "hostkey-update",
      "host port keytype fp result oldfp pid proxy",
      "Information; Warning when proof-failed, refused or over-limit" },
    { 220, KITTY_EVB_KITTY, KITTY_EVSRC_KITTY, "auth-ok",
      "host port user method fp pid proxy for",
      "Information" },
    { 221, KITTY_EVB_KITTY, KITTY_EVSRC_KITTY, "auth-failed",
      "host port user method reason methods pid proxy for",
      "Warning" },
    { 225, KITTY_EVB_KITTY, KITTY_EVSRC_KITTY, "proxy-used",
      "proxy host port user credentials pid for",
      "Information" },
    { 226, KITTY_EVB_KITTY, KITTY_EVSRC_KITTY, "agent-unverified",
      "agent transport pid",
      "Warning" },
    { 227, KITTY_EVB_KITTY, KITTY_EVSRC_KITTY, "agent-uninspected",
      "agentpid err transport pid",
      "Warning" },
    { 228, KITTY_EVB_KITTY, KITTY_EVSRC_KITTY, "agent-trusted",
      "agent transport trustentry trustsource pid",
      "Information" },
    { 230, KITTY_EVB_KITTY, KITTY_EVSRC_KITTY, "farend-refused",
      "session host request reason detail pid",
      "Warning" },
    { 240, KITTY_EVB_KITTY, KITTY_EVSRC_KITTY, "transfer-done",
      "session host port user method direction local remote bytes pid",
      "Information" },
    { 241, KITTY_EVB_KITTY, KITTY_EVSRC_KITTY, "transfer-failed",
      "session host port user method direction local remote bytes pid "
      "reason",
      "Warning" },

    /* klink, kscp, ksftp */
    { 300, KITTY_EVB_CLI, KITTY_EVSRC_CLI, "session-open",
      "session host port proto addr from pid",
      "Information" },
    { 301, KITTY_EVB_CLI, KITTY_EVSRC_CLI, "session-close",
      "session host port result reason exitcode pid",
      "Information; Warning when fatal" },
    { 310, KITTY_EVB_CLI, KITTY_EVSRC_CLI, "hostkey-known",
      "host port keytype fp basis pid proxy",
      "Information" },
    { 311, KITTY_EVB_CLI, KITTY_EVSRC_CLI, "hostkey-new",
      "host port keytype fp result pid proxy",
      "Information; Warning when refused" },
    { 312, KITTY_EVB_CLI, KITTY_EVSRC_CLI, "hostkey-mismatch",
      "host port keytype fp result pid proxy",
      "Warning" },
    { 313, KITTY_EVB_CLI, KITTY_EVSRC_CLI, "hostkey-update",
      "host port keytype fp result oldfp pid proxy",
      "Information; Warning when proof-failed, refused or over-limit" },
    { 320, KITTY_EVB_CLI, KITTY_EVSRC_CLI, "auth-ok",
      "host port user method fp pid proxy for",
      "Information" },
    { 321, KITTY_EVB_CLI, KITTY_EVSRC_CLI, "auth-failed",
      "host port user method reason methods pid proxy for",
      "Warning" },
    { 325, KITTY_EVB_CLI, KITTY_EVSRC_CLI, "proxy-used",
      "proxy host port user credentials pid for",
      "Information" },
    { 326, KITTY_EVB_CLI, KITTY_EVSRC_CLI, "agent-unverified",
      "agent transport pid",
      "Warning" },
    { 327, KITTY_EVB_CLI, KITTY_EVSRC_CLI, "agent-uninspected",
      "agentpid err transport pid",
      "Warning" },
    { 328, KITTY_EVB_CLI, KITTY_EVSRC_CLI, "agent-trusted",
      "agent transport trustentry trustsource pid",
      "Information" },
    { 330, KITTY_EVB_CLI, KITTY_EVSRC_CLI, "transfer-done",
      "session host user direction local remote bytes pid",
      "Information" },
    { 331, KITTY_EVB_CLI, KITTY_EVSRC_CLI, "transfer-failed",
      "session host user direction local remote bytes pid reason",
      "Warning" },

    /* kittygen, kittygen-cli */
    { 400, KITTY_EVB_KITTYGEN, KITTY_EVSRC_KITTYGEN, "key-generated",
      "tool keytype bits fp comment pid",
      "Information" },
    { 401, KITTY_EVB_KITTYGEN, KITTY_EVSRC_KITTYGEN, "private-saved",
      "tool fp comment path format protection result reason pid",
      "Information; Warning when failed" },
    { 402, KITTY_EVB_KITTYGEN, KITTY_EVSRC_KITTYGEN, "public-saved",
      "tool fp path format result reason pid",
      "Information; Warning when failed" },
    { 403, KITTY_EVB_KITTYGEN, KITTY_EVSRC_KITTYGEN, "passphrase-changed",
      "tool fp path protection pid",
      "Information" },

    /* the suite, always written */
    { 900, KITTY_EVB_SUITE, KITTY_EVSRC_SUITE, "program-refused",
      "check found program",
      "Error" },
    { 901, KITTY_EVB_SUITE, KITTY_EVSRC_SUITE, "log-retention",
      "files kb days mb pattern",
      "Information" },
    { 902, KITTY_EVB_SUITE, KITTY_EVSRC_SUITE, "missing-features",
      "features missing",
      "Information" },
    { 903, KITTY_EVB_SUITE, KITTY_EVSRC_SUITE, "session-save-failed",
      "session path reason",
      "Warning" },
    { 904, KITTY_EVB_SUITE, KITTY_EVSRC_SUITE, "store-rights-not-set",
      "path reason",
      "Warning" },
    { 905, KITTY_EVB_SUITE, KITTY_EVSRC_SUITE, "app-file-warning",
      "path reason",
      "Warning" },
    { 906, KITTY_EVB_SUITE, KITTY_EVSRC_SUITE, "helper-program",
      "result path reason",
      "Information; Warning when refused or declined" },
    { 907, KITTY_EVB_SUITE, KITTY_EVSRC_SUITE, "session-log-not-written",
      "path",
      "Warning" },
    { 908, KITTY_EVB_SUITE, KITTY_EVSRC_SUITE, "backup-refused",
      "path reason",
      "Warning" },
    { 909, KITTY_EVB_SUITE, KITTY_EVSRC_SUITE, "key-policy-refused",
      "program path reason",
      "Warning" },
};
#endif /* KITTY_EVENTIDS_TABLE */

/*
 * The field glossary: every field name the IDs above use, once, in name
 * order, with its meaning and its fixed values - the manual's appendix
 * (doc/eventids.but) carries it as written here. Plain text: no quotes,
 * backslashes or braces (Halibut). tools/check-kitty-events.py and
 * test/test_eventids.c check it against the table. Compiled only where
 * KITTY_EVENTFIELDS_TABLE is defined (the unit test).
 */
struct kitty_eventfield {
    const char *name;
    const char *text;
};

#ifdef KITTY_EVENTFIELDS_TABLE
static const struct kitty_eventfield kitty_eventfields[] = {
    { "absent",
      "113: startup keys whose file was not there" },
    { "addr",
      "200, 300: the address connected to (a proxy's when one is used); a "
      "serial line's name; a Local session's program" },
    { "agent",
      "226, 326: the full path of the program that answers the SSH agent "
      "requests, not signed by KiTTY++'s publisher ([KiTTY] verifyagent); "
      "228, 328: the same program, trusted by an entry of the trusted "
      "agents list" },
    { "agentpid",
      "227, 327: the process id of the program that answers the SSH agent "
      "requests, which could not be inspected" },
    { "basis",
      "210, 310: how the host key was known; values: cache, manual,"
      " ca" },
    { "bits",
      "400: the key size in bits (255 for Ed25519, the curve size "
      "for ECDSA)" },
    { "broken",
      "113: startup keys whose file could not be read" },
    { "bytes",
      "240, 241, 330, 331: the file's bytes moved; empty when not known" },
    { "check",
      "900: the check that refused the program file; values: "
      "rename, signature, integrity, self-start" },
    { "comment",
      "100-170: the comment of the key concerned; 400, 401: of the "
      "key generated or saved" },
    { "count",
      "172: how often the record of seq of was repeated after it was "
      "written in full or after the last 172 for it: every field the same, "
      "the time aside" },
    { "credentials",
      "225, 325: yes when a user name or password went to the proxy, "
      "else no" },
    { "days",
      "901: LogKeepDays as set, 0 = off" },
    { "dest",
      "100, 101, 165, 166: the server the key is used for, from the client's "
      "verified session-bind: the hash of its host key (SHA256:...), then "
      "its host names - the one the client sent after the binding first, "
      "marked (client), then the ones found in the host-key store and "
      "known_hosts, five in all, +N for more; empty without a session-bind; "
      "102: the server the client bound to, written the same way without "
      "the client's name; 103, 104: "
      "the server of the connection's verified session-bind, written the "
      "same way, empty without one; 131: the protected copy written" },
    { "detail",
      "130, 132: the detail Windows Hello reported; 230: the "
      "refusals the rate limit merged into this record (a number), "
      "open (a far2l clipboard open), the transfer id or the file "
      "name" },
    { "direction",
      "240, 241, 330, 331: put (upload, to the server) or get (download, "
      "from it)" },
    { "enc",
      "111: whether the key file has a passphrase; values: "
      "password, blank" },
    { "err",
      "131: the error text when the protection failed; 227, 327: the "
      "Windows error number that refused inspecting the agent's process" },
    { "exitcode",
      "201: the remote command's exit code; 301: the tool's own "
      "exit code; empty when there is none" },
    { "expired",
      "171 rotate: the rotated generations the age rule (agentlogexpiredays) "
      "deleted at this rotation, empty for none" },
    { "features",
      "902: the features this Windows lacks, comma-separated" },
    { "file",
      "171: the agent log file the chain is written to, its full path" },
    { "files",
      "901: the log files deleted" },
    { "first",
      "172: the time of the first repeat counted (UTC, as ts in the file)" },
    { "for",
      "220, 221, 225, 320, 321, 325: what the connection served; empty "
      "for the connection's own login; session for a jump host's login "
      "and for a proxy the session went through; forward for a port "
      "forwarding's connection, x11 for an X11 forwarding's" },
    { "format",
      "401: ppk3, ppk2, openssh, ssh.com or ssh1; 402: rfc4716, "
      "openssh or ssh1" },
    { "forwarding",
      "102: yes when the client bound the connection for agent "
      "forwarding, else no" },
    { "found",
      "900: what the check found; rename: the program's file name; "
      "signature: bad digest, not signed, or signer: followed by "
      "the signer name; integrity: no stamp, truncated, bad stamp, "
      "modified or cannot check. Self-start (kitty.exe starting "
      "kitty.exe, kageant.exe starting kageant.exe as administrator): "
      "changed since the start, not signed by the publisher, "
      "or open for writing by another program" },
    { "fp",
      "the key fingerprint; 100-170: as the agent shows it (ssh-ed25519 "
      "255 SHA256:...; an SSH-1 key's bits and MD5 hash, 2048 aa:bb:...); "
      "210-221, 310-321, 400-403: the hash alone (SHA256:...; an SSH-1 "
      "key's MD5 hash, aa:bb:...), empty for a proxy's login; 164: "
      "empty but for result timeout with reason sign" },
    { "fragment",
      "171 resumed: the bytes of the incomplete record a crash left at the "
      "end of the file, closed with CRLF before this record" },
    { "from",
      "200, 300: the local end of the connection, address and port" },
    { "fwd",
      "100, 101, 103, 104, 165, 166: the agent forwarding hops of the client's verified "
      "session-binds, in the order bound, each as in dest, separated by a "
      "comma; empty when there is none" },
    { "host",
      "the host name as given for the connection; a serial line's name "
      "(COM3); a Local session's program (wsl.exe); with proxy set and in 225, 325: the proxy's; 225, 325 "
      "local-command: the program's file name; 142: the destination "
      "looked up in known_hosts, with :port when not 22" },
    { "kb",
      "901: the kilobytes freed" },
    { "keep",
      "171 rotate: agentlogkeep at this rotation, the rotated generations "
      "kept on disk" },
    { "keytype",
      "210-213, 310-313: the host key's type as its fingerprint "
      "names it (ssh-ed25519, ssh-rsa, ...), rsa1 for an SSH-1 key, "
      "empty in a 213, 313 refused; 400: the key's SSH type" },
    { "last",
      "172: the time of the last repeat counted (UTC, as ts in the file)" },
    { "line",
      "143: the first line of the known_hosts file with a NUL byte, "
      "counted from 1" },
    { "loaded",
      "113: startup keys loaded" },
    { "local",
      "240, 241, 330, 331: the file's full local path; a 331 for a run "
      "that failed before any file: the local path as given" },
    { "logkey",
      "171: the public Ed25519 key of this kageant run (base64), made at "
      "its start and held in its memory only. It signs every record of the "
      "run" },
    { "mb",
      "901: LogKeepMB as set, 0 = off" },
    { "method",
      "220, 221, 320, 321: the authentication method; for 221 and 321 the "
      "one refused, or the last one tried when no method was left; "
      "values: none, publickey, password, keyboard-interactive, "
      "gssapi-with-mic, over SSH-1 also tis and cryptocard; for a proxy's "
      "login: password, chap, none, ident; 240, 241: zmodem or "
      "kitten-osc5113" },
    { "methods",
      "221, 321: the methods the server still offered, comma-separated "
      "(over SSH-1 from its authentication mask: publickey, password, "
      "tis, cryptocard); empty for a proxy's login" },
    { "missing",
      "902: each missing entry point with its DLL and the feature "
      "it powers, separated by semicolons" },
    { "of",
      "172: the seq of the record repeated, empty when the file is not "
      "written" },
    { "oldfp",
      "213, 313: the hash of the stored key a replaced key took the "
      "place of, for added the hash of key 1 of its type (SHA256:...), "
      "empty for every other result" },
    { "ownerpid",
      "161: the process id of the program that holds the Pageant "
      "window" },
    { "path",
      "100-141, 150-170: the key file; 142, 143: the known_hosts file; 401-403: the file written; 903: the "
      "session file; 904: the folder or file created without the "
      "access rights; 905: the program file the Applications panel "
      "marked red; 906: the helper program's file; 907: the session log "
      "file; 908: the backup file refused; 909: the key file, empty "
      "before a file is chosen" },
    { "pattern",
      "901: the folder and the log file name pattern searched" },
    { "pid",
      "100-170 except 164: the process that sent the request, empty when "
      "none did; 164: the process holding the target pipe or window, "
      "empty when it could not be read; 200-403: the process writing the "
      "record" },
    { "pipe",
      "162: the further pipe kageant serves: openssh-ssh-agent, or the "
      "name of [Agent] extrapipe; 163: the full name of the pipe the "
      "program connected to, or the path of the -unix socket" },
    { "port",
      "the port connected to; a serial line's speed; empty for a Local "
      "session; with proxy set and "
      "in 225, 325: the proxy's; 225, 325 local-command: empty" },
    { "prev",
      "100-172: the SHA-256 of the line before this record in the file "
      "(base64), none for the first line of a file, empty when the file is "
      "not written; 171: the head the anchor pins" },
    { "program",
      "900: the refused program file's path. 161: the program that "
      "holds the Pageant window. 162 held: the program that serves the "
      "pipe, empty for a service or another user. 163: the refused "
      "program's path, empty when it could not be read. 164: the program "
      "holding the target pipe or window, empty when it could not be "
      "read. 165, 166: the agent holding the key: the program serving "
      "the target, empty when it could not be read. 909: kittygen, "
      "kittygen-cli or kageant" },
    { "protection",
      "401, 403: none, passphrase or hello" },
    { "proto",
      "200, 300: the protocol; values: ssh, telnet, raw, rlogin, supdup, "
      "serial, conpty (a Local session)" },
    { "proxy",
      "210-221, 310-321: empty for the connection's own host key and "
      "login; for a proxy's its type: ssh (a jump host), http, socks5, "
      "socks4; 225, 325: the proxy's type: http, socks4, socks5, "
      "telnet, local-command" },
    { "reason",
      "100-170 except 103, 104, 163 and 164: a token - gui, cmdline, ipc, "
      "ipc-policy, forwarded (a key change or a lock over a connection "
      "bound for agent forwarding, refused by blockforwardedchanges), tray, "
      "cli (116: kageant -R), "
      "lifetime, device-removal, idle, windows-lock, windows-unlock, "
      "click-allow, click-deny, click-cancel-latch, pileup, "
      "suppress-latch, hello-verified, hello-denied, hello-unavailable, "
      "hello-error, known_hosts (100, 165: a destination rule permitted the "
      "signature only through a host name read from OpenSSH's "
      "known_hosts); 104: a token - unbound (no session-bind), "
      "bind-failed, not-userauth (the data to sign is no login for the "
      "key), destination (no rule permits the server), forwarding-hop, "
      "session-id, hostkey, store-damaged, no-port (a CA destination's "
      "Valid hosts has a port condition, the client sent no port), "
      "known_hosts (result "
      "keys-added); for result no-key-offered one of destination, "
      "forwarding-hop (the last session-bind is for forwarding), "
      "bind-failed, store-damaged; for result store-damaged the "
      "file and why it cannot be read, as text; 103: the agent's reason "
      "as text (key not found, "
      "window-messages - a request by window messages refused by "
      "allowwmcopydata, "
      "unrecognised message, key usage not confirmed by user, ...); 201, "
      "301: the fatal error's text; 221, 321: access denied, public-key "
      "signature refused, no supported authentication methods available, "
      "the server's message when it ended the connection instead of "
      "answering, or a proxy's refusal as text; 230, 241, 331, 401, 402, "
      "903: the reason as text; 904: share (a network share without "
      "access lists), fat (a "
      "volume without access lists) or the reason setting them failed, "
      "as text; 905: the reason for the red verdict, as the panel shows "
      "it; 906: why the file was not started (refused), or the signature "
      "line the question showed (allowed, declined); 908: the first key "
      "of the file outside the KiTTY++ hive, as text; 909: the refusal "
      "as the program shows it, as text; 163: not-trusted "
      "(no entry with the role client matches the program), "
      "unknown-program (its process id or path could not be read), "
      "not-on-xp (result served: Windows XP reports no pipe client, "
      "every program is served); 164: not-trusted (no entry with the "
      "role agent matches the program: result refused, or result served "
      "under forwardholders=any), unknown-program (its process id or "
      "path could not be read), loop (kageant holds the target), "
      "list (the key list wait passed), sign (the sign wait passed, for "
      "a signature or a removal), busy (result refused, no target: "
      "every forwarding worker in use and the queue full, the request "
      "answered without the targets, one record per run of refusals), "
      "no-such-pipe (result absent: the target pipe does not exist)" },
    { "refused",
      "113: startup keys refused" },
    { "remote",
      "240, 241, 330, 331: the file's remote path - in full where the "
      "protocol names it (sftp), else as the server sent it (scp "
      "protocol: the name; ZModem download: the name rz announced, or "
      "empty; kitten: the far end's name)" },
    { "req",
      "100-170: the file name of the program that sent the request" },
    { "reqpath",
      "100-170: that program's full path" },
    { "request",
      "230: what the far end requested; values: osc52-read, "
      "osc5522-read, far2l-clipboard, file-read, file-write" },
    { "restrict",
      "110, 116: the key's destination rules, written as in rule; empty "
      "for a key without rules (116: every rule of the key removed)" },
    { "result",
      "the outcome; 100, 101, 165, 166: allowed, denied; 102: accepted; 103: "
      "refused; 104: sign-refused, remove-refused, store-damaged (the "
      "rule file cannot be read: every key is refused over the pipe), "
      "keys-added (known_hosts turned on as a host-key source: host keys "
      "found there added to the key's 'fixed list' destinations), "
      "no-key-offered (the key list a program received was empty: the "
      "destination rules left out every key kageant holds, the record "
      "without fp, comment and rule); "
      "110, 114, "
      "115: done, "
      "blocked; 111: loaded, failed, fp-refused, not-verified; 116: changed "
      "(the rule editor's OK changed the key's destination rules), removed, "
      "refused (kageant -R: every rule of the key removed after the "
      "confirmation, or kept - No, Windows Hello refused, no interactive "
      "desktop); 112: "
      "forgotten; 120, 121: done, refused, waiting, unlock-shut, shut, "
      "blocked; 130: added, denied, failed; 131: protected, denied, "
      "failed, startup-entry-replaced; 132: hello, hello-cached, "
      "recovery-passphrase, printed-secret, denied, no-door-here, failed; "
      "141: expiring (a certificate of a key expires within 14 days), "
      "expired, not-yet-valid; "
      "150, 151: done, failed; 152: done, failed (a wrong passphrase), "
      "cancelled; 160: start, stop; 163: refused, served (once per run "
      "on Windows XP); 164: refused (once per target and program per "
      "run), served (each request to a program not trusted), timeout "
      "(reason list: once per target and program per run, reason sign: "
      "each time), absent (once per target per run); 170: failed; "
      "171: start, resumed "
      "(after a crash fragment), rotate, head (every 15 minutes with "
      "new records), stop, config (before a change of agentlog, "
      "agentlogpath or agentlogsink); 201, 301: closed, "
      "remote-closed, fatal, user; 211, 212, 311, 312: accept-new, "
      "accepted, refused; 213, 313: stored, added (beside a stored key "
      "of its type), replaced, made-primary, removed, proof-failed, "
      "refused (the server refused the proof request), over-limit (more "
      "keys of one type than hostkeyspertype), declined (Change nothing, "
      "or no, with updatehostkeys=ask), unanswered (no answer with "
      "updatehostkeys=ask); "
      "401, 402: saved, failed; 906: refused (not started), allowed "
      "(Yes in the question), declined (No, or the question closed)" },
    { "rotation",
      "171 rotate: the number of this rotation of the log, counted from "
      "its first file" },
    { "rule",
      "104: the key's destination rules: each as host name, then the hash "
      "of its first host key (SHA256:..., CA SHA256:... for a CA key) and "
      "+N for more keys, user@ in front for a user, from-host > in front "
      "for use through a forwarded agent, separated by a comma; empty when "
      "the rule file cannot be read" },
    { "run",
      "171: the id of this kageant run, 32 hex digits" },
    { "seq",
      "100-172: the record's line in the chain of the agent log file, "
      "counted over every file and every run, empty when the file is not "
      "written" },
    { "session",
      "the saved session's name, empty when none was loaded" },
    { "sig",
      "100-172: the Ed25519 signature (base64) of the record's line up to "
      "its sig field, under the run's logkey, empty when the file is not "
      "written. The signed line is rebuilt from the event alone: ts=, the "
      "kind as ev=, the fields in the order of this table when not empty, "
      "then seq and prev" },
    { "state",
      "161: started-beside (kageant runs beside it on its own pipe) "
      "or not-started (Windows XP, which cannot read a pipe's server). "
      "162: opened, closed, held (another program serves the pipe), "
      "service-off (the Windows service stopped through kageant's box), "
      "service-on (turned back on there), sshauthsock-set, "
      "sshauthsock-removed, sshauthsock-kept (a value someone else set)" },
    { "target",
      "164-166: the forwarding target as [Agent] forwardtargetN holds it: "
      "the full pipe name, or window for the Pageant window" },
    { "tool",
      "400-403: kittygen or kittygen-cli" },
    { "transport",
      "226, 227, 228, 326, 327, 328: how the agent is reached, pipe (its named "
      "pipe), window (the window messages of PuTTY before 0.75) or "
      "pipe-windowowner (the pipe on Windows XP, which cannot read the "
      "pipe's server: the owner of the Pageant window is judged)" },
    { "trigger",
      "113: what started the retry; values: button, device-arrival; 117: "
      "what brought the key back, the same values; 152: "
      "what asked for the passphrase; values: first-use (a signature), "
      "gui (the key list's Decrypt)" },
    { "trustentry",
      "228, 328: the trusted agents entry that matched: roles, signer, "
      "issuer and program, split by a vertical bar (program as "
      "original:<OriginalFilename>, file:<file name>, sha256:<hash> or "
      "empty for every program of the signer)" },
    { "trustsource",
      "228, 328: where the entry is stored; values: machine-policy, "
      "user-policy (the TrustedAgents subkey of the policy key under HKLM "
      "or HKCU), machine-key (the TrustedAgents subkey of KiTTY++'s machine "
      "key under HKLM, written by an administrator from Application > "
      "Security > Trusted Agents)" },
    { "ts",
      "100-172: the time of the record as its file line carries it (UTC), "
      "empty when the file is not written. With prev it lets the signature "
      "be checked from the event alone" },
    { "user",
      "220, 221, 320, 321, 240, 241, 330, 331: the user name of the login "
      "(a proxy's: the name sent to it); 225, 325: the user name sent to "
      "the proxy, empty when none" },
    { "valid",
      "141: the certificate's validity in UTC, YYYY-MM-DD HH:MM:SS to "
      "YYYY-MM-DD HH:MM:SS; from ... or until ... for an open end, always "
      "for none" },
    { "value",
      "171 config: the setting about to change and its new value: "
      "agentlog=no, agentlog=yes, agentlogpath= the new path (empty for "
      "the default) or agentlogsink= file, eventlog or both" },
    { "warning",
      "140: weak-protection or old-format" },
};
#endif /* KITTY_EVENTFIELDS_TABLE */

#endif /* KITTY_EVENTIDS_H */
