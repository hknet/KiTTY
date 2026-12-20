; KiTTY++ event log messages (kitty.exe resource). The system MSI registers
; kitty.exe as the EventMessageFile of every KiTTY++ source.
;
; Event ID blocks (kitty/kitty_eventids.h is the table of every ID; extend
; both when a block is taken):
;   0        plain text: the one insertion string is the whole message. No
;            longer written. Kept so the records of earlier versions still
;            show their text
;   100-199  kageant's agent log (source "KiTTY++_agent")
;   200-299  kitty.exe's sessions (source "KiTTY++_kitty")
;   300-399  klink, kscp, ksftp (source "KiTTY++_cli")
;   400-499  kittygen, kittygen-cli (source "KiTTY++_kittygen")
;   900-999  the suite (source "KiTTY++"): refused program files, log
;            retention, missing Windows features, failed session saves,
;            store access rights not set, program files marked red,
;            helper programs, session logs not written - always written
;   other    reserved, not used yet
MessageIdTypedef=DWORD
LanguageNames=(English=0x409:MSG00409)

MessageId=0
SymbolicName=KITTY_EVENT_TEXT
Language=English
%1%0
.

; kageant's agent log, source "KiTTY++_agent" (kitty/kitty_auditlog.c,
; audit_kinds): one event ID per kind of record. %1 is the kind (the ev
; value of the file log), %2 onwards the fields in the fixed order of that
; table, an absent field as an empty string. The lists below name them in
; that order; keep the two in step. No Severity= line: the IDs are the
; plain numbers ReportEvent is given. A kind the table does not list goes
; to the file only (tools/check-kitty-events.py fails the build on one).

MessageId=100
SymbolicName=KITTY_AGENT_SIGN
Language=English
%1%nfp: %2%ncomment: %3%nresult: %4%nreason: %5%nreq: %6%nreqpath: %7%npid: %8%ndest: %9%nfwd: %10%nseq: %11%nsig: %12%nts: %13%nprev: %14%0
.

MessageId=101
SymbolicName=KITTY_AGENT_CONFIRM
Language=English
%1%nfp: %2%ncomment: %3%nresult: %4%nreason: %5%nreq: %6%nreqpath: %7%npid: %8%ndest: %9%nfwd: %10%nseq: %11%nsig: %12%nts: %13%nprev: %14%0
.

MessageId=102
SymbolicName=KITTY_AGENT_BIND
Language=English
%1%nresult: %2%ndest: %3%nforwarding: %4%nreq: %5%nreqpath: %6%npid: %7%nseq: %8%nsig: %9%nts: %10%nprev: %11%0
.

MessageId=103
SymbolicName=KITTY_AGENT_REQUEST
Language=English
%1%nresult: %2%nreason: %3%nreq: %4%nreqpath: %5%npid: %6%ndest: %7%nfwd: %8%nseq: %9%nsig: %10%nts: %11%nprev: %12%0
.

MessageId=104
SymbolicName=KITTY_AGENT_RESTRICTED
Language=English
%1%nfp: %2%ncomment: %3%nresult: %4%nreason: %5%nreq: %6%nreqpath: %7%npid: %8%ndest: %9%nfwd: %10%nrule: %11%nseq: %12%nsig: %13%nts: %14%nprev: %15%0
.

MessageId=110
SymbolicName=KITTY_AGENT_ADD
Language=English
%1%nfp: %2%ncomment: %3%nresult: %4%nreason: %5%nreq: %6%nreqpath: %7%npid: %8%npath: %9%nrestrict: %10%nseq: %11%nsig: %12%nts: %13%nprev: %14%0
.

MessageId=111
SymbolicName=KITTY_AGENT_LOADKEY
Language=English
%1%npath: %2%nresult: %3%nenc: %4%nseq: %5%nsig: %6%nts: %7%nprev: %8%0
.

MessageId=112
SymbolicName=KITTY_AGENT_FORGET_PATH
Language=English
%1%npath: %2%nresult: %3%nseq: %4%nsig: %5%nts: %6%nprev: %7%0
.

MessageId=113
SymbolicName=KITTY_AGENT_RETRY
Language=English
%1%ntrigger: %2%nloaded: %3%nrefused: %4%nabsent: %5%nbroken: %6%nseq: %7%nsig: %8%nts: %9%nprev: %10%0
.

MessageId=114
SymbolicName=KITTY_AGENT_REMOVE
Language=English
%1%nfp: %2%ncomment: %3%nresult: %4%nreason: %5%nreq: %6%nreqpath: %7%npid: %8%nseq: %9%nsig: %10%nts: %11%nprev: %12%0
.

MessageId=115
SymbolicName=KITTY_AGENT_REMOVE_ALL
Language=English
%1%nfp: %2%ncomment: %3%nresult: %4%nreason: %5%nreq: %6%nreqpath: %7%npid: %8%nseq: %9%nsig: %10%nts: %11%nprev: %12%0
.

MessageId=116
SymbolicName=KITTY_AGENT_RULES
Language=English
%1%nfp: %2%ncomment: %3%nresult: %4%nreason: %5%nreq: %6%nreqpath: %7%npid: %8%nrestrict: %9%nseq: %10%nsig: %11%nts: %12%nprev: %13%0
.

MessageId=117
SymbolicName=KITTY_AGENT_KEY_ARRIVAL
Language=English
%1%nfp: %2%ncomment: %3%npath: %4%ntrigger: %5%nseq: %6%nsig: %7%nts: %8%nprev: %9%0
.

MessageId=120
SymbolicName=KITTY_AGENT_LOCK
Language=English
%1%nfp: %2%ncomment: %3%nresult: %4%nreason: %5%nreq: %6%nreqpath: %7%npid: %8%nseq: %9%nsig: %10%nts: %11%nprev: %12%0
.

MessageId=121
SymbolicName=KITTY_AGENT_UNLOCK
Language=English
%1%nfp: %2%ncomment: %3%nresult: %4%nreason: %5%nreq: %6%nreqpath: %7%npid: %8%nseq: %9%nsig: %10%nts: %11%nprev: %12%0
.

MessageId=130
SymbolicName=KITTY_AGENT_HELLO_ENROL
Language=English
%1%npath: %2%nresult: %3%ndetail: %4%nseq: %5%nsig: %6%nts: %7%nprev: %8%0
.

MessageId=131
SymbolicName=KITTY_AGENT_HELLO_PROTECT
Language=English
%1%npath: %2%ndest: %3%nresult: %4%ndetail: %5%nerr: %6%nseq: %7%nsig: %8%nts: %9%nprev: %10%0
.

MessageId=132
SymbolicName=KITTY_AGENT_HELLO_UNLOCK
Language=English
%1%npath: %2%nresult: %3%ndetail: %4%nseq: %5%nsig: %6%nts: %7%nprev: %8%0
.

MessageId=140
SymbolicName=KITTY_AGENT_KEYFILE_WARNING
Language=English
%1%npath: %2%nwarning: %3%nseq: %4%nsig: %5%nts: %6%nprev: %7%0
.

MessageId=141
SymbolicName=KITTY_AGENT_CERTIFICATE
Language=English
%1%nfp: %2%ncomment: %3%nresult: %4%nvalid: %5%nseq: %6%nsig: %7%nts: %8%nprev: %9%0
.

MessageId=142
SymbolicName=KITTY_AGENT_KNOWNHOSTS_REVOKED
Language=English
%1%nhost: %2%nfp: %3%npath: %4%nseq: %5%nsig: %6%nts: %7%nprev: %8%0
.

MessageId=143
SymbolicName=KITTY_AGENT_KNOWNHOSTS_DAMAGED
Language=English
%1%npath: %2%nline: %3%nseq: %4%nsig: %5%nts: %6%nprev: %7%0
.

MessageId=150
SymbolicName=KITTY_AGENT_REENCRYPT_ALL
Language=English
%1%nfp: %2%ncomment: %3%nresult: %4%nreason: %5%nreq: %6%nreqpath: %7%npid: %8%nseq: %9%nsig: %10%nts: %11%nprev: %12%0
.

MessageId=151
SymbolicName=KITTY_AGENT_REENCRYPT
Language=English
%1%nfp: %2%ncomment: %3%nresult: %4%nreason: %5%nreq: %6%nreqpath: %7%npid: %8%nseq: %9%nsig: %10%nts: %11%nprev: %12%0
.

MessageId=152
SymbolicName=KITTY_AGENT_DECRYPT
Language=English
%1%nfp: %2%ncomment: %3%nresult: %4%ntrigger: %5%nreq: %6%nreqpath: %7%npid: %8%nseq: %9%nsig: %10%nts: %11%nprev: %12%0
.

MessageId=160
SymbolicName=KITTY_AGENT_START_STOP
Language=English
%1%nresult: %2%nseq: %3%nsig: %4%nts: %5%nprev: %6%0
.

MessageId=161
SymbolicName=KITTY_AGENT_FOREIGN_WINDOW
Language=English
%1%nprogram: %2%nownerpid: %3%nstate: %4%nseq: %5%nsig: %6%nts: %7%nprev: %8%0
.

MessageId=162
SymbolicName=KITTY_AGENT_PIPE
Language=English
%1%npipe: %2%nprogram: %3%nstate: %4%nseq: %5%nsig: %6%nts: %7%nprev: %8%0
.

MessageId=163
SymbolicName=KITTY_AGENT_PIPE_CLIENT
Language=English
%1%npipe: %2%nprogram: %3%npid: %4%nresult: %5%nreason: %6%nseq: %7%nsig: %8%nts: %9%nprev: %10%0
.

MessageId=164
SymbolicName=KITTY_AGENT_FORWARD_TARGET
Language=English
%1%ntarget: %2%nprogram: %3%npid: %4%nfp: %5%nresult: %6%nreason: %7%nseq: %8%nsig: %9%nts: %10%nprev: %11%0
.

MessageId=165
SymbolicName=KITTY_AGENT_FORWARD_SIGN
Language=English
%1%nfp: %2%ncomment: %3%nresult: %4%nreason: %5%nreq: %6%nreqpath: %7%npid: %8%ndest: %9%nfwd: %10%ntarget: %11%nprogram: %12%nseq: %13%nsig: %14%nts: %15%nprev: %16%0
.

MessageId=166
SymbolicName=KITTY_AGENT_FORWARD_CONFIRM
Language=English
%1%nfp: %2%ncomment: %3%nresult: %4%nreason: %5%nreq: %6%nreqpath: %7%npid: %8%ndest: %9%nfwd: %10%ntarget: %11%nprogram: %12%nseq: %13%nsig: %14%nts: %15%nprev: %16%0
.

MessageId=170
SymbolicName=KITTY_AGENT_LOGROTATE
Language=English
%1%nresult: %2%nseq: %3%nsig: %4%nts: %5%nprev: %6%0
.


MessageId=171
SymbolicName=KITTY_AGENT_LOGCHAIN
Language=English
%1%nresult: %2%nrun: %3%nlogkey: %4%nfile: %5%nfragment: %6%nvalue: %7%nrotation: %8%nkeep: %9%nexpired: %10%nseq: %11%nsig: %12%nts: %13%nprev: %14%0
.

MessageId=172
SymbolicName=KITTY_AGENT_REPEATED
Language=English
%1%ncount: %2%nfirst: %3%nlast: %4%nof: %5%nseq: %6%nsig: %7%nts: %8%nprev: %9%0
.
; kitty.exe's sessions, source "KiTTY++_kitty" (kitty/kitty_winevent.c, the
; table in kitty/kitty_eventids.h), written with [KiTTY] sessioneventlog=yes.
; %1 is the kind, %2 onwards the fields in the table's order, an absent
; field as an empty string; keep the two in step (tools/check-kitty-events.py).

MessageId=200
SymbolicName=KITTY_SESSION_SESSION_OPEN
Language=English
%1%nsession: %2%nhost: %3%nport: %4%nproto: %5%naddr: %6%nfrom: %7%npid: %8%0
.

MessageId=201
SymbolicName=KITTY_SESSION_SESSION_CLOSE
Language=English
%1%nsession: %2%nhost: %3%nport: %4%nresult: %5%nreason: %6%nexitcode: %7%npid: %8%0
.

MessageId=210
SymbolicName=KITTY_SESSION_HOSTKEY_KNOWN
Language=English
%1%nhost: %2%nport: %3%nkeytype: %4%nfp: %5%nbasis: %6%npid: %7%nproxy: %8%0
.

MessageId=211
SymbolicName=KITTY_SESSION_HOSTKEY_NEW
Language=English
%1%nhost: %2%nport: %3%nkeytype: %4%nfp: %5%nresult: %6%npid: %7%nproxy: %8%0
.

MessageId=212
SymbolicName=KITTY_SESSION_HOSTKEY_MISMATCH
Language=English
%1%nhost: %2%nport: %3%nkeytype: %4%nfp: %5%nresult: %6%npid: %7%nproxy: %8%0
.

MessageId=213
SymbolicName=KITTY_SESSION_HOSTKEY_UPDATE
Language=English
%1%nhost: %2%nport: %3%nkeytype: %4%nfp: %5%nresult: %6%noldfp: %7%npid: %8%nproxy: %9%0
.

MessageId=220
SymbolicName=KITTY_SESSION_AUTH_OK
Language=English
%1%nhost: %2%nport: %3%nuser: %4%nmethod: %5%nfp: %6%npid: %7%nproxy: %8%nfor: %9%0
.

MessageId=221
SymbolicName=KITTY_SESSION_AUTH_FAILED
Language=English
%1%nhost: %2%nport: %3%nuser: %4%nmethod: %5%nreason: %6%nmethods: %7%npid: %8%nproxy: %9%nfor: %10%0
.

MessageId=225
SymbolicName=KITTY_SESSION_PROXY_USED
Language=English
%1%nproxy: %2%nhost: %3%nport: %4%nuser: %5%ncredentials: %6%npid: %7%nfor: %8%0
.

MessageId=226
SymbolicName=KITTY_SESSION_AGENT_UNVERIFIED
Language=English
%1%nagent: %2%ntransport: %3%npid: %4%0
.

MessageId=227
SymbolicName=KITTY_SESSION_AGENT_UNINSPECTED
Language=English
%1%nagentpid: %2%nerr: %3%ntransport: %4%npid: %5%0
.

MessageId=228
SymbolicName=KITTY_SESSION_AGENT_TRUSTED
Language=English
%1%nagent: %2%ntransport: %3%ntrustentry: %4%ntrustsource: %5%npid: %6%0
.

MessageId=230
SymbolicName=KITTY_SESSION_FAREND_REFUSED
Language=English
%1%nsession: %2%nhost: %3%nrequest: %4%nreason: %5%ndetail: %6%npid: %7%0
.

MessageId=240
SymbolicName=KITTY_KITTY_TRANSFER_DONE
Language=English
%1%nsession: %2%nhost: %3%nport: %4%nuser: %5%nmethod: %6%ndirection: %7%nlocal: %8%nremote: %9%nbytes: %10%npid: %11%0
.

MessageId=241
SymbolicName=KITTY_KITTY_TRANSFER_FAILED
Language=English
%1%nsession: %2%nhost: %3%nport: %4%nuser: %5%nmethod: %6%ndirection: %7%nlocal: %8%nremote: %9%nbytes: %10%npid: %11%nreason: %12%0
.

; klink, kscp and ksftp, source "KiTTY++_cli", with [KiTTY] clieventlog=yes:
; 300-321 are 200-221 (the SSH code reporting them is shared), 330/331 one
; per transfer job.

MessageId=300
SymbolicName=KITTY_CLI_SESSION_OPEN
Language=English
%1%nsession: %2%nhost: %3%nport: %4%nproto: %5%naddr: %6%nfrom: %7%npid: %8%0
.

MessageId=301
SymbolicName=KITTY_CLI_SESSION_CLOSE
Language=English
%1%nsession: %2%nhost: %3%nport: %4%nresult: %5%nreason: %6%nexitcode: %7%npid: %8%0
.

MessageId=310
SymbolicName=KITTY_CLI_HOSTKEY_KNOWN
Language=English
%1%nhost: %2%nport: %3%nkeytype: %4%nfp: %5%nbasis: %6%npid: %7%nproxy: %8%0
.

MessageId=311
SymbolicName=KITTY_CLI_HOSTKEY_NEW
Language=English
%1%nhost: %2%nport: %3%nkeytype: %4%nfp: %5%nresult: %6%npid: %7%nproxy: %8%0
.

MessageId=312
SymbolicName=KITTY_CLI_HOSTKEY_MISMATCH
Language=English
%1%nhost: %2%nport: %3%nkeytype: %4%nfp: %5%nresult: %6%npid: %7%nproxy: %8%0
.

MessageId=313
SymbolicName=KITTY_CLI_HOSTKEY_UPDATE
Language=English
%1%nhost: %2%nport: %3%nkeytype: %4%nfp: %5%nresult: %6%noldfp: %7%npid: %8%nproxy: %9%0
.

MessageId=320
SymbolicName=KITTY_CLI_AUTH_OK
Language=English
%1%nhost: %2%nport: %3%nuser: %4%nmethod: %5%nfp: %6%npid: %7%nproxy: %8%nfor: %9%0
.

MessageId=321
SymbolicName=KITTY_CLI_AUTH_FAILED
Language=English
%1%nhost: %2%nport: %3%nuser: %4%nmethod: %5%nreason: %6%nmethods: %7%npid: %8%nproxy: %9%nfor: %10%0
.

MessageId=325
SymbolicName=KITTY_CLI_PROXY_USED
Language=English
%1%nproxy: %2%nhost: %3%nport: %4%nuser: %5%ncredentials: %6%npid: %7%nfor: %8%0
.

MessageId=326
SymbolicName=KITTY_CLI_AGENT_UNVERIFIED
Language=English
%1%nagent: %2%ntransport: %3%npid: %4%0
.

MessageId=327
SymbolicName=KITTY_CLI_AGENT_UNINSPECTED
Language=English
%1%nagentpid: %2%nerr: %3%ntransport: %4%npid: %5%0
.

MessageId=328
SymbolicName=KITTY_CLI_AGENT_TRUSTED
Language=English
%1%nagent: %2%ntransport: %3%ntrustentry: %4%ntrustsource: %5%npid: %6%0
.

MessageId=330
SymbolicName=KITTY_CLI_TRANSFER_DONE
Language=English
%1%nsession: %2%nhost: %3%nuser: %4%ndirection: %5%nlocal: %6%nremote: %7%nbytes: %8%npid: %9%0
.

MessageId=331
SymbolicName=KITTY_CLI_TRANSFER_FAILED
Language=English
%1%nsession: %2%nhost: %3%nuser: %4%ndirection: %5%nlocal: %6%nremote: %7%nbytes: %8%npid: %9%nreason: %10%0
.

; kittygen and kittygen-cli, source "KiTTY++_kittygen", with [KiTTY]
; kittygeneventlog=yes.

MessageId=400
SymbolicName=KITTY_KGEN_KEY_GENERATED
Language=English
%1%ntool: %2%nkeytype: %3%nbits: %4%nfp: %5%ncomment: %6%npid: %7%0
.

MessageId=401
SymbolicName=KITTY_KGEN_PRIVATE_SAVED
Language=English
%1%ntool: %2%nfp: %3%ncomment: %4%npath: %5%nformat: %6%nprotection: %7%nresult: %8%nreason: %9%npid: %10%0
.

MessageId=402
SymbolicName=KITTY_KGEN_PUBLIC_SAVED
Language=English
%1%ntool: %2%nfp: %3%npath: %4%nformat: %5%nresult: %6%nreason: %7%npid: %8%0
.

MessageId=403
SymbolicName=KITTY_KGEN_PASSPHRASE_CHANGED
Language=English
%1%ntool: %2%nfp: %3%npath: %4%nprotection: %5%npid: %6%0
.

; The suite, source "KiTTY++", always written, in the Application log: a
; program file refused at start (rename, signature, integrity), log
; retention, missing Windows features, failed session saves, folder-store
; access rights not set, a program file the Applications panel marks red,
; a helper program refused, allowed or declined, a session log not written
; for want of a desktop.

MessageId=900
SymbolicName=KITTY_SUITE_PROGRAM_REFUSED
Language=English
%1%ncheck: %2%nfound: %3%nprogram: %4%0
.

MessageId=901
SymbolicName=KITTY_SUITE_LOG_RETENTION
Language=English
%1%nfiles: %2%nkb: %3%ndays: %4%nmb: %5%npattern: %6%0
.

MessageId=902
SymbolicName=KITTY_SUITE_MISSING_FEATURES
Language=English
%1%nfeatures: %2%nmissing: %3%0
.

MessageId=903
SymbolicName=KITTY_SUITE_SESSION_SAVE_FAILED
Language=English
%1%nsession: %2%npath: %3%nreason: %4%0
.

MessageId=904
SymbolicName=KITTY_SUITE_STORE_ACL_NOT_SET
Language=English
%1%npath: %2%nreason: %3%0
.

MessageId=905
SymbolicName=KITTY_SUITE_APP_FILE_WARNING
Language=English
%1%npath: %2%nreason: %3%0
.

MessageId=906
SymbolicName=KITTY_SUITE_HELPER_PROGRAM
Language=English
%1%nresult: %2%npath: %3%nreason: %4%0
.

MessageId=907
SymbolicName=KITTY_SUITE_SESSION_LOG_NOT_WRITTEN
Language=English
%1%npath: %2%0
.

MessageId=908
SymbolicName=KITTY_SUITE_BACKUP_REFUSED
Language=English
%1%npath: %2%nreason: %3%0
.

MessageId=909
SymbolicName=KITTY_SUITE_KEY_POLICY_REFUSED
Language=English
%1%nprogram: %2%npath: %3%nreason: %4%0
.
