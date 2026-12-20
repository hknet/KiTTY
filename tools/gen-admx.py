#!/usr/bin/env python3
r"""Generate the Group Policy template windows/policy/kittypp.admx and its
en-US language file windows/policy/en-US/kittypp.adml.

Every policy is one add() line below: the value name the programs read under
Software\Policies\kapper.net\KiTTY++, its kind, its category, the text gpedit
shows. A policy marked recommended appears a second time under "KiTTY++ -
Default Settings (users can override)", written to the Recommended subkey.

It also writes the table of every policy into docs/GROUP-POLICY.md, between
its two "gen-admx" marker lines, so the guide cannot list other settings than
the template holds. Above it, between two more marker lines, the changes since
the release of docs/policy-baseline.txt: each policy and registry value added,
removed or changed, so an administrator finds the new settings without
comparing templates.

Re-run after editing this file:  python3 tools/gen-admx.py
With --check it writes nothing and fails when a file differs (the build runs
it so).

The release baseline, docs/policy-baseline.txt: every policy of the last
release with its registry key and each registry value it writes. An
administrator's GPO stores the policy's name and the values it wrote, so
--check fails when one of them would no longer work:
  - a policy of the release is gone or renamed, or writes another key;
  - one of its values is gone, renamed or of another type;
  - an on/off pair changed, a list lost a value, a number range or a text
    length became narrower.
A policy removed on purpose is listed in RETIRED below with its reason (the
CHANGELOG names it too). Any other change to that set, an added policy too,
needs REVISION raised above the baseline's revision, so the Central Store
takes the new template. A self-test plants each violation before the tree
is checked.
  python3 tools/gen-admx.py --write-baseline <release> [--admx <kittypp.admx>]
writes the file from an ADMX (default: the one in the tree); release.ps1
-NextBaseline runs it on the release tag's ADMX.
"""
import pathlib
import sys
import xml.etree.ElementTree as ET
from xml.sax.saxutils import escape

ROOT = pathlib.Path(__file__).resolve().parents[1]
OUT = ROOT / "windows" / "policy"
DOC = ROOT / "docs" / "GROUP-POLICY.md"
BASELINE = ROOT / "docs" / "policy-baseline.txt"
# The revision of kittypp.admx and kittypp.adml. Raise it with every change
# to the policy set (--check compares it with the baseline's).
REVISION = "1.3"
# Policies removed on purpose: name -> the release and the reason.
RETIRED: dict[str, str] = {}
# The release a policy came with when it is not 0.85.1.22: its "Supported on".
# --check fails while a policy the baseline lacks has no entry newer than the
# baseline's release, or a policy of the baseline has a later release there.
SINCE = {"PipeClients": "0.85.1.23", "TrustedAgents": "0.85.1.23",
         "AgentPipeWait": "0.85.1.23", "LeavePageantWindow": "0.85.1.24",
         "AgentWmCopyData": "0.85.1.24", "WeakCrypto": "0.85.1.24",
         "ForwardTargets": "0.85.1.24", "ForwardHolders": "0.85.1.24",
         "ForwardListWait": "0.85.1.24", "ForwardSignWait": "0.85.1.24",
         "HostKeyMigration": "0.85.1.24", "CryptoBaseline": "0.85.1.24",
         "BaselineCipher": "0.85.1.24", "BaselineMac": "0.85.1.24",
         "BaselineKex": "0.85.1.24", "BaselineHostKey": "0.85.1.24",
         "CopyAllRemote": "0.85.1.24",
         "PpkVersion": "0.85.1.25", "PpkArgon2": "0.85.1.25",
         "PpkMemory": "0.85.1.25", "PpkPasses": "0.85.1.25",
         "PpkTime": "0.85.1.25", "PpkParallelism": "0.85.1.25",
         "KeyRequirePassphrase": "0.85.1.25",
         "KeyRequireHello": "0.85.1.25",
         "KeyRequireRecoveryCode": "0.85.1.25",
         "KeyHelloOnly": "0.85.1.25", "KeyTypes": "0.85.1.25",
         "KeyRequireSecurityKeyPin": "0.85.1.25"}
FIRST = "0.85.1.22"
def sup_id(ver): return "SUPPORTED_KiTTYpp_" + ver.replace(".", "_")
DOC_BEGIN = "<!-- gen-admx: the table below is written by tools/gen-admx.py -->"
DOC_END = "<!-- gen-admx: end of the table -->"
CH_BEGIN = "<!-- gen-admx: the changes since the last release, written by tools/gen-admx.py -->"
CH_END = "<!-- gen-admx: end of the changes -->"
KEY = r"Software\Policies\kapper.net\KiTTY++"
REC = KEY + r"\Recommended"

# id, valueName, category, kind, params, display, help, recommended
P = []
# The most entries a list policy takes (kageant reads target1..target8).
LIST_MAX = {"target": 8}

def add(*a): P.append(a)

# --- the settings store (no Recommended: they decide where settings live)
add("SaveMode", "savemode", "Store", "enum_str",
    [("registry", "registry"), ("dir", "dir"), ("file", "file")],
    "Settings store type",
    "Specifies where KiTTY++ stores its sessions and settings.\n\n"
    "registry: the Windows registry (the default for kitty.exe).\n"
    "dir: one file per session in the program folder, the portable store (the default for kitty_portable.exe).\n"
    "file: the registry, with a .sav file imported at startup if the registry key is missing. Legacy mode.\n\n"
    "All KiTTY++ programs apply this policy setting, including kitty_portable.exe. The /savemode command and the store buttons are rejected.\n\n"
    "Registry value: savemode (REG_SZ).", False)
add("ReadOnly", "readonly", "Store", "boolstr", None,
    "Make the settings store read-only",
    "If you enable this policy setting, no KiTTY++ program writes to the settings store. Changes apply to the running process only. Saving a session and the store commands are rejected with \"Set by your administrator\".\n\n"
    "If you disable this policy setting, the store is writable. A readonly=yes entry in kitty.ini is ignored.\n\n"
    "Registry value: readonly (REG_SZ yes or no).", False)
add("KiClassName", "KiClassName", "Store", "text", 64,
    "Window class name and registry key",
    "PuTTY: KiTTY++ registers the PuTTY window class and stores its sessions under the PuTTY registry key (Software\\SimonTatham\\PuTTY), shared with an installed PuTTY.\n\n"
    "If you do not configure this policy setting, KiTTY++ uses its own window class and registry key (Software\\kapper.net\\KiTTY).\n\n"
    "Registry value: KiClassName (REG_SZ).", False)

# --- hardening
add("RestrictAcl", "restrictacl", "Hardening", "boolstr", None,
    "Restrict access to KiTTY++ processes",
    "If you enable this policy setting, kitty.exe and kageant restrict the access rights that other processes of the same user have to them (the process ACL), like the -restrict-acl command-line option.\n\n"
    "This policy setting takes precedence over the machine-wide lock an administrator sets in the program (Application > Security > Hardening).\n\n"
    "Registry value: restrictacl (REG_SZ yes or no).", True)
add("HideApplicationTab", "applicationsettings", "Hardening", "boolstr_inv", None,
    "Hide the Application tab",
    "If you enable this policy setting, the configuration window has no Application tab. None of its panels is created. -cfgpanel Application/... and the buttons that link to it open the Session tab.\n\n"
    "If you disable this policy setting, the tab is shown.\n\n"
    "Registry value: applicationsettings (REG_SZ no to hide, yes to show).", True)

# --- kageant: keys and notifications
B = "bool"
add("ConfirmKeyUse", "ConfirmKeyUse", "AgentKeys", "enum_dword",
    [("ConfirmAuto", 0), ("ConfirmEvery", 1), ("ConfirmNever", 2)],
    "Require confirmation for key use",
    "Specifies which key uses require confirmation before the key signs.\n\n"
    "Keys that request it: only keys whose comment contains \"confirmation\" (the default).\n"
    "Every key use: confirmation for each signature.\n"
    "Never: no confirmation. Requests in key comments are ignored as well. A key set to confirm with Windows Hello still requires confirmation.\n\n"
    "Registry value: ConfirmKeyUse (REG_DWORD 0, 1 or 2).", True)
add("HelloConfirm", "HelloConfirm", "AgentKeys", B, None,
    "Confirm key use with Windows Hello",
    "If you enable this policy setting, every key-use confirmation requires Windows Hello verification (biometrics or the device PIN) instead of a Yes button. If Windows Hello is not available, the request is rejected.\n\n"
    "Registry value: HelloConfirm (REG_DWORD).", True)
add("NotifyOnKeyUse", "NotifyOnKeyUse", "AgentKeys", B, None,
    "Notify on key use",
    "If you enable this policy setting, a notification shows the key after each signature. A key that another program adds or removes triggers a notification that names that program.\n\n"
    "Registry value: NotifyOnKeyUse (REG_DWORD).", True)
add("NotifyOnKeyArrival", "NotifyOnKeyArrival", "AgentKeys", B, None,
    "Notify when startup keys become available",
    "If you enable this policy setting (the default), a notification appears when missing startup keys become available on a drive. The agent log records them in either case.\n\n"
    "Registry value: NotifyOnKeyArrival (REG_DWORD).", True)
add("NoticeTimeout", "NoticeTimeout", "AgentKeys", "dec", (2, 120, 8),
    "Notification display time",
    "The number of seconds kageant's notifications are displayed (2 to 120). If you do not configure this policy setting, each notification uses its own default.\n\n"
    "Registry value: NoticeTimeout (REG_DWORD).", True)
add("LoadKeysOnStartup", "LoadKeysOnStartup", "AgentKeys", B, None,
    "Load remembered keys at startup",
    "If you enable this policy setting, kageant loads the remembered key files at startup in encrypted form. The passphrase is required at first use. Only the file paths are stored.\n\n"
    "Registry value: LoadKeysOnStartup (REG_DWORD).", True)
add("RetryKeys", "RetryKeys", "AgentKeys", "enum_dword",
    [("RetryNever", 0), ("RetryPath", 1), ("RetryAnyDrive", 2)],
    "Load startup keys from newly attached drives",
    "Specifies what kageant does with startup keys that were missing at startup when a drive is attached.\n\n"
    "Never: the keys remain missing.\n"
    "From the stored path: the keys are loaded from their stored drive and path (the default).\n"
    "From any drive letter: the keys are also searched for at their stored path on the newly attached drive. A key is loaded only if its fingerprint matches the stored one.\n\n"
    "Registry value: RetryKeys (REG_DWORD 0, 1 or 2).", True)
add("UnloadOnRemove", "UnloadOnRemove", "AgentKeys", B, None,
    "Unload keys when their drive is removed",
    "If you enable this policy setting, a key whose drive is removed is unloaded from the agent until the drive is attached again. Disabled by default, so removing a USB drive does not interrupt a login in progress.\n\n"
    "Registry value: UnloadOnRemove (REG_DWORD).", True)
add("QuietMissingKeys", "QuietMissingKeys", "AgentKeys", B, None,
    "Suppress notifications for missing startup keys",
    "If you enable this policy setting, no notification appears at startup for startup keys whose drive is not present. A key file that exists but fails to load is still reported.\n\n"
    "Registry value: QuietMissingKeys (REG_DWORD).", True)
add("PassphraseCacheSeconds", "PassphraseCacheSeconds", "AgentKeys", "dec", (0, 300, 60),
    "Passphrase cache time",
    "The number of seconds an entered passphrase is kept, encrypted in memory, to unlock further keys of the same batch (0 to 300, 0 = not cached). Default: 60.\n\n"
    "Registry value: PassphraseCacheSeconds (REG_DWORD).", True)
add("HelloCacheSeconds", "HelloCacheSeconds", "AgentKeys", "dec", (0, 300, 60),
    "Windows Hello cache time",
    "The number of seconds one Windows Hello verification also unlocks further protected keys (0 to 300, 0 = verification each time). Default: 60.\n\n"
    "Registry value: HelloCacheSeconds (REG_DWORD).", True)
add("AutoEncryptMode", "AutoEncryptMode", "AgentKeys", "enum_dword",
    [("AutoEncOff", 0), ("AutoEncDefault", 1), ("AutoEncEnforce", 2)],
    "Re-encrypt idle keys",
    "Passphrase-protected keys are re-encrypted after the timeout of \"Re-encryption timeout\".\n\n"
    "Off: no timeout (the default).\n"
    "Keys without their own timeout: the timeout applies to keys that set none.\n"
    "All keys: the timeout applies to every key.\n\n"
    "Registry value: AutoEncryptMode (REG_DWORD 0, 1 or 2).", True)
add("AutoEncryptSeconds", "AutoEncryptSeconds", "AgentKeys", "dec", (1, 604800, 600),
    "Re-encryption timeout",
    "The number of seconds after a key was decrypted or last used for a signature before it is encrypted again: 1 = immediately after each signature, otherwise 30 to 604800 (7 days). Values from 2 to 29 are treated as 30. Default: 600.\n\n"
    "Registry value: AutoEncryptSeconds (REG_DWORD).", True)
add("LockWithWindows", "LockWithWindows", "AgentKeys", "enum_dword",
    [("WinLockKeep", 0), ("WinLockLock", 1), ("WinLockReencrypt", 2)],
    "Action when Windows is locked",
    "Specifies what happens to the agent when Windows is locked.\n\n"
    "No action (the default).\n"
    "Lock the agent.\n"
    "Re-encrypt the keys.\n\n"
    "Registry value: LockWithWindows (REG_DWORD 0, 1 or 2).", True)
add("ReadKnownHosts", "ReadKnownHosts", "AgentKeys", B, None,
    "Read the OpenSSH known_hosts file",
    "If you enable this policy setting, %USERPROFILE%\\.ssh\\known_hosts is a source of host names for the agent log, the confirmation dialog and the rule editor. It is also the source of host keys for destinations \"Checked at each login\". A key on a @revoked line is never taken (agent log event 142). If you disable this policy setting (the default), kageant never opens the file. KiTTY++ never writes to it.\n\n"
    "Registry value: ReadKnownHosts (REG_DWORD).", True)

# --- kageant: requests from other programs
add("BlockIpcAdd", "BlockIpcAdd", "AgentAccess", B, None,
    "Block keys added by client programs",
    "If you enable this policy setting, a key that another program adds is rejected. Together with \"Block key removal by client programs\", no program can change the loaded keys. kageant's own buttons are not affected.\n\n"
    "Registry value: BlockIpcAdd (REG_DWORD).", True)
add("BlockIpcRemove", "BlockIpcRemove", "AgentAccess", B, None,
    "Block key removal by client programs",
    "If you enable this policy setting, a remove or remove-all request from another program is rejected. Signing and listing keys are not affected.\n\n"
    "Registry value: BlockIpcRemove (REG_DWORD).", True)
add("AllowIpcLock", "AllowIpcLock", "AgentAccess", B, None,
    "Allow client programs to lock the agent",
    "If you enable this policy setting, programs can lock and unlock the agent (ssh-add -x and -X). If you disable this policy setting (the default), only the tray menu locks and unlocks it.\n\n"
    "Registry value: AllowIpcLock (REG_DWORD).", True)
add("BlockForwardedChanges", "BlockForwardedChanges", "AgentAccess", B, None,
    "Block changes through agent forwarding",
    "If you enable this policy setting (the default), add, remove, lock and unlock requests from a program on a server the agent is forwarded to are rejected. Listing and signing are not affected. A connection counts as forwarded only if its client sends session-bind marked for forwarding.\n\n"
    "Registry value: BlockForwardedChanges (REG_DWORD).", True)
add("AllowWmCopyData", "AllowWmCopyData", "AgentAccess", B, None,
    "Allow requests by window messages",
    "If you enable this policy setting, requests by window messages (WM_COPYDATA) are accepted. Programs built on PuTTY before 0.75 connect to the agent this way. kageant cannot identify the program that sends such a request. If you disable this policy setting (the default), they are rejected.\n\n"
    "Registry value: AllowWmCopyData (REG_DWORD).", True)
add("LeavePageantWindow", "LeavePageantWindow", "AgentAccess", B, None,
    "Leave the Pageant window to another program",
    "If you enable this policy setting, kageant creates no Pageant window, so another program started later takes it (KeePass with KeeAgent, Gpg4win's gpg-agent). Programs built on PuTTY before 0.75 then reach that program, not kageant. kageant's agent log does not record them. \"Allow requests by window messages\" has no effect then. If you disable this policy setting (the default), kageant holds the window. Windows Vista and later.\n\n"
    "Registry value: LeavePageantWindow (REG_DWORD).", True)
add("OpenSSHPipe", "OpenSSHPipe", "AgentAccess", B, None,
    "Serve the Windows OpenSSH agent pipe",
    "If you enable this policy setting, kageant also serves \\\\.\\pipe\\openssh-ssh-agent for ssh.exe, ssh-add and other OpenSSH clients. If another program already owns that pipe, kageant serves only its own pipe.\n\n"
    "Registry value: OpenSSHPipe (REG_DWORD).", True)
add("ExtraPipe", "ExtraPipe", "AgentAccess", "text", 200,
    "Additional named pipe",
    "An additional pipe name that kageant serves as \\\\.\\pipe\\<name>. The name persists across restarts. Allowed characters: letters, digits, '.', '_' and '-', up to 200.\n\n"
    "Registry value: ExtraPipe (REG_SZ).", True)
add("SetSshAuthSock", "SetSshAuthSock", "AgentAccess", B, None,
    "Set SSH_AUTH_SOCK",
    "If you enable this policy setting, the user's SSH_AUTH_SOCK environment variable points to the additional named pipe. Programs started afterwards use it. A value set by someone else is not overwritten.\n\n"
    "Registry value: SetSshAuthSock (REG_DWORD).", True)
# strdel: Enabled writes the text, Disabled deletes the value
add("PipeClients", "pipeclients", "AgentAccess", "strdel", "trusted",
    "Serve only KiTTY++ programs and trusted programs",
    "If you enable this policy setting, kageant serves on its pipes only KiTTY++'s own programs and the programs listed with the role client in \"Trusted agents and pipe clients\". Every other program is refused, and the agent log records it (event 163). If you disable or do not configure this policy setting, every program of the user is served. Windows XP cannot report the program of a pipe client: kageant there serves every program.\n\n"
    "Registry value: pipeclients (REG_SZ trusted).", False)
# list: one REG_SZ value per entry in the subkey valueName, named entry1,
# entry2, ... (the prefix), or with the prefix None named by the admin
# (explicitValue: the name a label KiTTY++ shows)
add("TrustedAgents", "TrustedAgents", "AgentAccess", "list", None,
    "Trusted agents and pipe clients",
    "Lists foreign programs that KiTTY++ trusts. One entry per row: the value name is a label, which Application > Security > Trusted Agents shows (the program's path, for example, as kitty.exe -trustagent stores it: agent: C:\\Program Files\\GnuPG\\bin\\gpg-agent.exe). The value is roles|signer|issuer|program.\n\n"
    "roles: agent (the terminal, klink, kscp and ksftp accept the program as the SSH agent without the \"not verified\" warning), client (kageant serves it under \"Serve only KiTTY++ programs and trusted programs\"), or both, separated by a comma.\n"
    "signer, issuer: the CN of the Authenticode signer and the CN of the CA that issued the signing certificate.\n"
    "program: original:<name> (the OriginalFilename of the version resource), file:<name> (the file name on disk), sha256:<hex> (an unsigned program, signer and issuer empty), or empty for every program of that signer.\n\n"
    "Registry key: TrustedAgents (one REG_SZ value per entry, any name).", False)
# --- kageant: forwarding to other agents
add("ForwardTargets", "ForwardTargets", "AgentAccess", "list", "target",
    "Forwarding targets",
    "Lists the SSH agents kageant forwards to, in order. One entry per line: a pipe as \\\\.\\pipe\\<name> (KeeAgent's OpenSSH pipe: \\\\.\\pipe\\openssh-ssh-agent), or window for the Pageant window of another program (used only while \"Leave the Pageant window to another program\" is on). kageant lists the targets' keys after its own. A signature or a removal for a key kageant does not hold goes to the first target that lists it. 8 targets at most: entries after the 8th are ignored. A target is served only while a trusted program holds it (\"Forwarding targets: any program\"). The users' own list is not used while this policy setting is enabled. Windows Vista and later.\n\n"
    "Registry key: ForwardTargets (one REG_SZ value per entry, target1, target2, ...).", False)
add("ForwardHolders", "forwardholders", "AgentAccess", "strdel", "any",
    "Forwarding targets: any program",
    "If you enable this policy setting, kageant forwards to any program holding a forwarding target. Each request to a program that is neither a KiTTY++ program nor listed with the role agent in \"Trusted agents and pipe clients\" writes a warning to the agent log (event 164). If you disable or do not configure this policy setting, kageant forwards only to KiTTY++ programs and trusted agents.\n\n"
    "Registry value: forwardholders (REG_SZ any).", False)
add("ForwardListWait", "ForwardListWait", "AgentAccess", "dec", (1, 30, 2),
    "Forwarding: key list wait per target (seconds)",
    "The number of seconds a key list waits for each forwarding target (1 to 30). A target without an answer in time is left out of that list, the agent log records it once per run (event 164). Default: 2.\n\n"
    "Registry value: ForwardListWait (REG_DWORD).", True)
add("ForwardSignWait", "ForwardSignWait", "AgentAccess", "dec", (5, 300, 60),
    "Forwarding: sign wait (seconds)",
    "The number of seconds a forwarded signature or removal waits for its target (5 to 300). Without an answer in time the request fails, the agent log records the target and the key (event 164). Default: 60.\n\n"
    "Registry value: ForwardSignWait (REG_DWORD).", True)

# --- the terminal and the console tools as agent clients
add("AgentPipeWait", "agentpipewait", "KiTTYpp", "dec", (0, 60, 5),
    "Busy agent pipe: maximum wait (seconds)",
    "The number of seconds KiTTY++, klink, kscp and ksftp wait for the SSH agent's pipe when all its instances are busy (0 to 60, 0 = no wait). Then the agent request fails with the line \"SSH agent pipe busy: no answer within N s\". A request to an agent with a pipe never falls back to window messages. If you do not configure this policy setting, the user's setting applies (default 5).\n\n"
    "Registry value: agentpipewait (REG_DWORD).", True)

# --- kageant: the agent log
add("AgentWmCopyData", "agentwmcopydata", "KiTTYpp", "boolstr", None,
    "Use window messages when no agent pipe exists (Pageant before 0.75)",
    "If you enable this policy setting, or do not configure it, the terminal, klink, kscp and ksftp send agent requests by window messages to the program holding the \"Pageant\" window when no agent pipe exists (Pageant before 0.75, KeeAgent in its window mode): for logins and for agent forwarding. If you disable this policy setting, they use agent pipes only: a program that holds only the Pageant window counts as no agent. kageant's forwarding to other agents is not affected.\n\n"
    "Registry value: agentwmcopydata (REG_SZ).", True)
add("CopyAllRemote", "copyallremote", "KiTTYpp", "boolstr", None,
    "Copy All to Clipboard sent by another program",
    "If you enable this policy setting, a terminal window carries out Copy All to Clipboard sent by another program (a window message): the other program gets the terminal text with the scrollback in the clipboard. If you disable this policy setting, the command is refused. Refusals write notable lines in the Terminal Window's Event Log: the first one at once, later ones as a count at 10 s, 30 s, 1 min, 5 min, 15 min and 1 h after the first, then every hour. The window menu, the context menu and the Copy All shortcut are not affected. If you do not configure this policy setting, the user's setting applies (default off).\n\n"
    "Registry value: copyallremote (REG_SZ).", True)
add("WeakCrypto", "weakcrypto", "KiTTYpp", "enum_str",
    [("WeakCryptoPrompt", "prompt"), ("WeakCryptoRefuse", "refuse")],
    "Algorithms below \"warn below here\"",
    "Refuse: the terminal, klink, kscp and ksftp do not offer the algorithms below the \"warn below here\" entry of the session's lists. No common algorithm above the line: the connection ends instead of prompting. It covers the Terrapin confirmation as well. The lists of each session decide which algorithms are above the line, with the algorithm baseline applied also the baseline's lists. If you do not configure this policy setting, the user's setting applies (default Prompt).\n\n"
    "Registry value: weakcrypto (REG_SZ).", True)
add("HostKeyMigration", "hostkeymigration", "KiTTYpp", "boolstr", None,
    "Host key migration from weak stored keys",
    "If you enable this policy setting, or do not configure it, a server known only by stored host keys below the \"warn below here\" entry can be migrated: kitty.exe shows the message box \"Migrate host key\", klink, kscp and ksftp take the option -migrate-hostkey. The migration checks the server against every stored key, stores the server's new keys (every type above the \"warn below here\" entry) after the login and removes the stored keys below the line. The same for the pinned host keys of a saved session, all below the \"warn below here\" entry (message box \"Migrate pinned host key\"): the saved session is written, the host key store is not changed. If you disable this policy setting, there is no message box and no notice. -migrate-hostkey then ends the connection. No weak host key ever: Algorithms below \"warn below here\" set to Refuse plus this policy setting disabled, both enforced.\n\n"
    "Registry value: hostkeymigration (REG_SZ).", True)
add("CryptoBaseline", "cryptobaseline", "KiTTYpp", "boolstr", None,
    "Apply the algorithm baseline to all sessions",
    "If you enable this policy setting, in every session of the terminal, klink, kscp and ksftp an algorithm below the \"warn below here\" entry of the algorithm baseline's list is below the session's \"warn below here\" entry, in saved sessions too. The order above the line stays the session's. Saved session files are not changed. The baseline's lists: the policy settings Algorithm baseline: Cipher, MAC, Key exchange and Host key, else the user's lists, else KiTTY++'s default lists. If you disable this policy setting, the session's own lists apply. If you do not configure it, the user's setting applies (default off). No weak algorithm ever: Algorithms below \"warn below here\" set to Refuse, this policy setting enabled and Host key migration from weak stored keys disabled, all enforced.\n\n"
    "Registry value: cryptobaseline (REG_SZ).", True)
add("BaselineCipher", "baselinecipher", "KiTTYpp", "text", 1024,
    "Algorithm baseline: Cipher",
    "The algorithm baseline's Cipher list, in the format of the session value (comma-separated names, WARN is the \"warn below here\" entry). Example: aesgcm,aes,chacha20,WARN,aes-cbc,3des,des,blowfish,arcfour. An algorithm left out is added as in a session's list. It counts only while Apply the algorithm baseline to all sessions is on. If you do not configure this policy setting, the user's list applies, else KiTTY++'s default list.\n\n"
    "Registry value: baselinecipher (REG_SZ).", True)
add("BaselineMac", "baselinemac", "KiTTYpp", "text", 1024,
    "Algorithm baseline: MAC",
    "The algorithm baseline's MAC list, in the format of the session value (comma-separated names, WARN is the \"warn below here\" entry). Example: hmac-sha2-256,hmac-sha2-512,hmac-sha1,WARN,hmac-sha1-96,hmac-md5. An algorithm left out is added as in a session's list. It counts only while Apply the algorithm baseline to all sessions is on. If you do not configure this policy setting, the user's list applies, else KiTTY++'s default list.\n\n"
    "Registry value: baselinemac (REG_SZ).", True)
add("BaselineKex", "baselinekex", "KiTTYpp", "text", 1024,
    "Algorithm baseline: Key exchange",
    "The algorithm baseline's Key exchange list, in the format of the session value (comma-separated names, WARN is the \"warn below here\" entry). Example: ecdh,dh-gex-sha1,WARN,dh-group14-sha1,rsa,dh-group1-sha1. An algorithm left out is added as in a session's list. It counts only while Apply the algorithm baseline to all sessions is on. If you do not configure this policy setting, the user's list applies, else KiTTY++'s default list.\n\n"
    "Registry value: baselinekex (REG_SZ).", True)
add("BaselineHostKey", "baselinehostkey", "KiTTYpp", "text", 1024,
    "Algorithm baseline: Host key",
    "The algorithm baseline's Host key list, in the format of the session value (comma-separated names, WARN is the \"warn below here\" entry). Example: ed25519,ecdsa,rsa,WARN,dsa. An algorithm left out is added as in a session's list. It counts only while Apply the algorithm baseline to all sessions is on. If you do not configure this policy setting, the user's list applies, else KiTTY++'s default list.\n\n"
    "Registry value: baselinehostkey (REG_SZ).", True)
add("AgentLog", "AgentLog", "AgentLog", B, None,
    "Enable the agent log",
    "If you enable this policy setting (the default), kageant records what it does with keys, as signed and chained entries, at the destination set by \"Agent log destination\".\n\n"
    "Registry value: AgentLog (REG_DWORD).", True)
add("AgentLogPath", "AgentLogPath", "AgentLog", "text", 260,
    "Agent log file path",
    "The full path of the log file. If you do not configure this policy setting: next to kitty.ini for a portable copy, otherwise %LOCALAPPDATA%\\kapper.net\\KiTTY\\kageant.log. Environment variables are not expanded.\n\n"
    "Registry value: AgentLogPath (REG_SZ).", True)
add("AgentLogSink", "AgentLogSink", "AgentLog", "enum_str",
    [("SinkFile", "file"), ("SinkEventLog", "eventlog"), ("SinkBoth", "both")],
    "Agent log destination",
    "File, Windows Event Log, or both. If you do not configure this policy setting: both if the KiTTY++_Agent event log exists (an all-users installation), otherwise the file.\n\n"
    "Registry value: AgentLogSink (REG_SZ).", True)
add("AgentLogMaxKB", "AgentLogMaxKB", "AgentLog", "dec", (16, 1048576, 5120),
    "Maximum log file size",
    "The size in KB at which the log file is rotated (16 to 1048576). Default: 5120.\n\n"
    "Registry value: AgentLogMaxKB (REG_DWORD).", True)
add("AgentLogKeep", "AgentLogKeep", "AgentLog", "dec", (1, 99, 3),
    "Number of rotated files to keep",
    "The number of rotated log files to keep (1 to 99). Default: 3.\n\n"
    "Registry value: AgentLogKeep (REG_DWORD).", True)
add("AgentLogExpireDays", "AgentLogExpireDays", "AgentLog", "dec", (0, 3650, 90),
    "Rotated file retention",
    "The number of days after which rotated log files are deleted at the next rotation (0 to 3650, 0 = never deleted). Default: 90.\n\n"
    "Registry value: AgentLogExpireDays (REG_DWORD).", True)

# --- the key generator: key files saved by kittygen, kittygen-cli and
# kageant ("Protect with Windows Hello"). dec_rule: a number plus its rule
# value <valueName>Rule (minimum or exact), the rule not in Recommended.
KP_ALL = ("\n\nKey file policies: key file load not affected. Save against "
          "a key file policy: not saved (kittygen: message box, "
          "kittygen-cli: error line, exit code 1). Invalid value or policy "
          "conflict: every key file save refused, also without passphrase. "
          "Each policy read as one unit: value and rule from the computer "
          "policy, else from the user policy. No kitty.ini entry, no "
          "program setting.")
add("PpkVersion", "PpkVersion", "KeyGen", "enum_dword",
    [("PpkV2", 2), ("PpkV3", 3)],
    "PPK file version",
    "Specifies the PPK file version of a saved private key. Exact value: "
    "field in kittygen greyed out. PPK version 2: no Argon2. Version 2 "
    "with PpkArgon2, PpkMemory, PpkPasses, PpkTime or PpkParallelism: "
    "policy conflict."
    + KP_ALL + "\n\nRegistry value: PpkVersion (REG_DWORD 2 or 3).", True)
add("PpkArgon2", "PpkArgon2", "KeyGen", "enum_str",
    [("Argon2id", "Argon2id"), ("Argon2i", "Argon2i"),
     ("Argon2d", "Argon2d")],
    "Argon2 type",
    "Specifies the Argon2 type of the passphrase hash of a PPK version 3 "
    "file. Exact value: field in kittygen greyed out. Recovery passphrase "
    "entry of a .hello file: Argon2id, not affected."
    + KP_ALL + "\n\nRegistry value: PpkArgon2 (REG_SZ).", True)
add("PpkMemory", "PpkMemory", "KeyGen", "dec_rule", (8, 2097152, 8192),
    "Argon2 memory (KiB)",
    "Specifies the Argon2 memory in KiB of the passphrase hash of a PPK "
    "version 3 file (8 to 2097152, 2 GiB). Also applies to: recovery "
    "passphrase entry of a .hello file. REG_SZ value with K, M or G (64M, "
    "1G): read too.\n\n"
    "Rule minimum: the value or more. Rule exact: the value only, field in "
    "kittygen greyed out. Default rule: minimum.\n\n"
    "Above 1572864 (1.5 GiB): every save refused by the 32-bit KiTTY++ "
    "programs, these keys not openable there.\n\n"
    "Key without passphrase: no Argon2, saved. Refused only under "
    "KeyRequirePassphrase."
    + KP_ALL + "\n\nRegistry values: PpkMemory (REG_DWORD), PpkMemoryRule "
    "(REG_SZ minimum or exact).", True)
add("PpkPasses", "PpkPasses", "KeyGen", "dec_rule", (1, 16, 3),
    "Argon2 passes",
    "Specifies the Argon2 passes of the passphrase hash of a PPK version 3 "
    "file (1 to 16). Also applies to: recovery passphrase entry of a "
    ".hello file. Unit in kittygen: passes, fixed. Passes stored in the "
    "key file: readable by an audit.\n\n"
    "Rule minimum: the value or more. Rule exact: the value only, field in "
    "kittygen greyed out. Default rule: minimum.\n\n"
    "PpkPasses and PpkTime both set: policy conflict."
    + KP_ALL + "\n\nRegistry values: PpkPasses (REG_DWORD), PpkPassesRule "
    "(REG_SZ minimum or exact).", True)
add("PpkTime", "PpkTime", "KeyGen", "dec_rule", (1, 60000, 100),
    "Argon2 time (milliseconds)",
    "Specifies the Argon2 time in milliseconds of the passphrase hash of a "
    "PPK version 3 file (1 to 60000). Passes measured at save. Also "
    "applies to: recovery passphrase entry of a .hello file, at most 16 "
    "passes. Unit in kittygen: milliseconds, fixed. Key file stores the "
    "measured passes only: time not readable by an audit.\n\n"
    "Rule minimum: the value or more. Rule exact: the value only, field in "
    "kittygen greyed out. Default rule: minimum.\n\n"
    "PpkPasses and PpkTime both set: policy conflict."
    + KP_ALL + "\n\nRegistry values: PpkTime (REG_DWORD), PpkTimeRule "
    "(REG_SZ minimum or exact).", True)
add("PpkParallelism", "PpkParallelism", "KeyGen", "dec", (1, 16, 1),
    "Argon2 parallelism",
    "Specifies the Argon2 parallelism of the passphrase hash of a PPK "
    "version 3 file (1 to 16). Also applies to: recovery passphrase entry "
    "of a .hello file. Exact value: field in kittygen greyed out."
    + KP_ALL + "\n\nRegistry value: PpkParallelism (REG_DWORD).", True)
add("KeyRequirePassphrase", "KeyRequirePassphrase", "KeyGen", B, None,
    "Require a passphrase for private key files",
    "If you enable this policy setting, a private key file is saved only "
    "with a passphrase or with Windows Hello protection. Security keys "
    "included. kittygen-cli -O text: refused. kittygen: no question for a "
    "save without passphrase, save refused."
    + KP_ALL + "\n\nRegistry value: KeyRequirePassphrase (REG_DWORD).",
    False)
add("KeyRequireHello", "KeyRequireHello", "KeyGen", B, None,
    "Require Windows Hello protection for private key files",
    "If you enable this policy setting, a private key file is saved only "
    "as a PPK file with a Windows Hello entry in its .hello file. Security "
    "keys included. Private key export (OpenSSH, ssh.com, kittygen-cli -O "
    "text, SSH-1): refused. kittygen: \"Protect with Windows Hello\" "
    "checked and greyed out. Key menu \"Windows Hello doors...\": last "
    "Windows Hello entry not removable. kittygen-cli: --hello required."
    + KP_ALL + "\n\nRegistry value: KeyRequireHello (REG_DWORD).", False)
add("KeyRequireRecoveryCode", "KeyRequireRecoveryCode", "KeyGen", B, None,
    "Require a recovery code as the printout",
    "If you enable this policy setting, the printout of a Windows Hello "
    "protected key is a recovery code bound to the .hello file, never the "
    "key file passphrase. kittygen and kageant: \"Printout is a recovery "
    "code bound to the .hello file\" checked and greyed out. kittygen-cli: "
    "--hello requires --hello-code. KeyRequireRecoveryCode and "
    "KeyHelloOnly both set: policy conflict."
    + KP_ALL + "\n\nRegistry value: KeyRequireRecoveryCode (REG_DWORD).",
    False)
add("KeyHelloOnly", "KeyHelloOnly", "KeyGen", B, None,
    "Windows Hello entry only, no recovery",
    "If you enable this policy setting, the .hello file of a new Windows "
    "Hello protected key holds the Windows Hello entry only: no recovery "
    "passphrase, no recovery code, no printout. Windows Hello lost (new "
    "PC, re-enrolment, TPM reset): key not openable. Requires "
    "KeyRequireHello. KeyHelloOnly without KeyRequireHello or with "
    "KeyRequireRecoveryCode: policy conflict."
    + KP_ALL + "\n\nRegistry value: KeyHelloOnly (REG_DWORD).", False)
KP_GEN = ("\n\nApplies to new keys only: kittygen \"Generate\", "
          "kittygen-cli -t. Load and save of existing keys: not affected. "
          "Generation against the policy: no key (kittygen: message box, "
          "kittygen-cli: error line, exit code 1).")
add("KeyTypes", "KeyTypes", "KeyGen", "text", 200,
    "Allowed key types",
    "Specifies the key types kittygen and kittygen-cli generate. Entries "
    "separated by commas: the kittygen-cli -t names, a minimum length as "
    ":<bits>. Example: ed25519, ecdsa:384, rsa:3072, ed25519-sk, "
    "ecdsa-sk.\n\n"
    "Names: rsa (rsa2), rsa1, dsa (dss), ecdsa, eddsa, ed25519, ed448, "
    "mldsa44-ed25519, mldsa87-p384, ed25519-sk, ecdsa-sk (ecdsa256-sk), "
    "ecdsa384-sk. Length: rsa, rsa1, dsa 512 to 16384, ecdsa 256, 384 or "
    "521, eddsa 255 or 448. ed25519 allows ed448, ecdsa-sk allows "
    "ecdsa384-sk. Unknown name or length: invalid value, every key file "
    "save refused.\n\n"
    "kittygen: radio buttons and Key menu items of other types greyed "
    "out. Curve entries below the minimum: removed. Number of bits: "
    "raised to the minimum."
    + KP_GEN + "\n\nRegistry value: KeyTypes (REG_SZ).", False)
add("KeyRequireSecurityKeyPin", "KeyRequireSecurityKeyPin", "KeyGen", B,
    None, "Require a PIN for security keys",
    "If you enable this policy setting, a new security key (FIDO) is "
    "generated with \"PIN required\" (verify-required): the PIN at every "
    "use. kittygen: \"PIN required (verify-required)\" checked and greyed "
    "out. kittygen-cli: -t ...-sk requires --verify-required."
    + KP_GEN + "\n\nRegistry value: KeyRequireSecurityKeyPin "
    "(REG_DWORD).", False)

ENUM_TEXT = {
    "registry": "registry", "dir": "dir (portable)", "file": "file (legacy)",
    "ConfirmAuto": "Keys that request it", "ConfirmEvery": "Every key use", "ConfirmNever": "Never",
    "RetryNever": "Never", "RetryPath": "From the stored path", "RetryAnyDrive": "From any drive letter",
    "AutoEncOff": "Off", "AutoEncDefault": "Keys without their own timeout", "AutoEncEnforce": "All keys",
    "WinLockKeep": "No action", "WinLockLock": "Lock the agent", "WinLockReencrypt": "Re-encrypt the keys",
    "SinkFile": "File", "SinkEventLog": "Windows Event Log", "SinkBoth": "File and Windows Event Log",
    "WeakCryptoPrompt": "Prompt", "WeakCryptoRefuse": "Refuse",
    "PpkV2": "PPK version 2", "PpkV3": "PPK version 3",
    "Argon2id": "Argon2id", "Argon2i": "Argon2i", "Argon2d": "Argon2d",
}
# the rule of a dec_rule policy (<valueName>Rule)
RULE_ITEMS = [("RuleMinimum", "minimum"), ("RuleExact", "exact")]
RULE_TEXT = {"RuleMinimum": "Minimum (this value or more)",
             "RuleExact": "Exact (this value)"}
CATS = [
    ("KiTTYpp", None, "KiTTY++"),
    ("Store", "KiTTYpp", "Settings store"),
    ("Hardening", "KiTTYpp", "Hardening"),
    ("Agent", "KiTTYpp", "kageant (SSH agent)"),
    ("AgentKeys", "Agent", "Keys and notifications"),
    ("AgentAccess", "Agent", "Requests from client programs"),
    ("AgentLog", "Agent", "Agent log"),
    ("KeyGen", "KiTTYpp", "Key generator"),
    ("KiTTYpp_Rec", None, "KiTTY++ - Default Settings (users can override)"),
    ("Hardening_Rec", "KiTTYpp_Rec", "Hardening"),
    ("Agent_Rec", "KiTTYpp_Rec", "kageant (SSH agent)"),
    ("AgentKeys_Rec", "Agent_Rec", "Keys and notifications"),
    ("AgentAccess_Rec", "Agent_Rec", "Requests from client programs"),
    ("AgentLog_Rec", "Agent_Rec", "Agent log"),
    ("KeyGen_Rec", "KiTTYpp_Rec", "Key generator"),
]
REC_NOTE = ("\n\nRecommended policy: applies while the user has no value of their own. "
            "The mandatory policy of the same name under \"KiTTY++\" overrides it.")

def esc(s): return escape(s, {'"': "&quot;"})

def policy_xml(pid, vname, cat, kind, prm, rec):
    name = pid + ("_Recommended" if rec else "")
    key = REC if rec else KEY
    sid = name
    head = (f'    <policy name="{name}" class="Both" displayName="$(string.{sid})" '
            f'explainText="$(string.{sid}_Help)" key="{esc(key)}"')
    parent = (f'      <parentCategory ref="{cat}{"_Rec" if rec else ""}" />\n'
              f'      <supportedOn ref="{sup_id(SINCE.get(pid, FIRST))}" />\n')
    if kind in ("bool", "boolstr", "boolstr_inv", "strdel"):
        if kind == "strdel":
            on, off = f'<string>{esc(prm)}</string>', '<delete />'
        elif kind == "bool":
            on, off = '<decimal value="1" />', '<decimal value="0" />'
        elif kind == "boolstr":
            on, off = '<string>yes</string>', '<string>no</string>'
        else:
            on, off = '<string>no</string>', '<string>yes</string>'
        return (head + f' valueName="{vname}">\n' + parent +
                f'      <enabledValue>{on}</enabledValue>\n'
                f'      <disabledValue>{off}</disabledValue>\n    </policy>\n')
    head += f' presentation="$(presentation.{sid})">\n'
    el = "      <elements>\n"
    if kind in ("dec", "dec_rule"):
        lo, hi, _ = prm
        el += f'        <decimal id="{pid}_Value" valueName="{vname}" minValue="{lo}" maxValue="{hi}" required="true" />\n'
        if kind == "dec_rule" and not rec:
            el += f'        <enum id="{pid}_Rule" valueName="{vname}Rule" required="true">\n'
            for iid, v in RULE_ITEMS:
                el += f'          <item displayName="$(string.{pid}_{iid})"><value><string>{v}</string></value></item>\n'
            el += '        </enum>\n'
    elif kind == "text":
        el += f'        <text id="{pid}_Value" valueName="{vname}" maxLength="{prm}" required="true" />\n'
    elif kind == "list" and prm is None:
        el += f'        <list id="{pid}_Value" key="{esc(key + chr(92) + vname)}" explicitValue="true" />\n'
    elif kind == "list":
        el += f'        <list id="{pid}_Value" key="{esc(key + chr(92) + vname)}" valuePrefix="{prm}" />\n'
    else:
        el += f'        <enum id="{pid}_Value" valueName="{vname}" required="true">\n'
        for iid, v in prm:
            val = f'<decimal value="{v}" />' if kind == "enum_dword" else f'<string>{v}</string>'
            el += f'          <item displayName="$(string.{pid}_{iid})"><value>{val}</value></item>\n'
        el += '        </enum>\n'
    el += "      </elements>\n"
    return head + parent + el + "    </policy>\n"

def presentation_xml(pid, kind, prm, rec, display):
    sid = pid + ("_Recommended" if rec else "")
    if kind in ("bool", "boolstr", "boolstr_inv", "strdel"):
        return ""
    s = f'      <presentation id="{sid}">\n'
    label = esc(display)
    if kind == "list":
        s += f'        <listBox refId="{pid}_Value">{label}</listBox>\n'
    elif kind in ("dec", "dec_rule"):
        s += f'        <decimalTextBox refId="{pid}_Value" defaultValue="{prm[2]}">{label}</decimalTextBox>\n'
        if kind == "dec_rule" and not rec:
            s += f'        <dropdownList refId="{pid}_Rule" noSort="true" defaultItem="0">Rule</dropdownList>\n'
    elif kind == "text":
        s += f'        <textBox refId="{pid}_Value"><label>{label}</label></textBox>\n'
    else:
        s += f'        <dropdownList refId="{pid}_Value" noSort="true" defaultItem="0">{label}</dropdownList>\n'
    return s + "      </presentation>\n"

admx = ['<?xml version="1.0" encoding="utf-8"?>\n',
        '<!-- KiTTY++ Group Policy template. Copy kittypp.admx to %SystemRoot%\\PolicyDefinitions\n'
        '     and en-US\\kittypp.adml to %SystemRoot%\\PolicyDefinitions\\en-US (or to the\n'
        '     domain\'s Central Store). Values are written to Software\\Policies\\kapper.net\\KiTTY++\n'
        '     under HKLM (Computer Configuration) or HKCU (User Configuration). HKLM takes precedence. -->\n',
        '<policyDefinitions xmlns:xsd="http://www.w3.org/2001/XMLSchema" '
        f'xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" revision="{REVISION}" schemaVersion="1.0" '
        'xmlns="http://schemas.microsoft.com/GroupPolicy/2006/07/PolicyDefinitions">\n',
        '  <policyNamespaces>\n    <target prefix="kittypp" namespace="kapper.net.Policies.KiTTYpp" />\n  </policyNamespaces>\n',
        '  <resources minRequiredRevision="1.0" />\n',
        '  <supportedOn>\n    <definitions>\n']
VERSIONS = sorted({FIRST, *SINCE.values()}, key=lambda v: tuple(int(x) for x in v.split(".")))
for ver in VERSIONS:
    admx.append(f'      <definition name="{sup_id(ver)}" displayName="$(string.{sup_id(ver)})" />\n')
admx += ['    </definitions>\n  </supportedOn>\n', '  <categories>\n']
for cid, parent, _ in CATS:
    admx.append(f'    <category name="{cid}" displayName="$(string.Cat_{cid})">\n')
    if parent:
        admx.append(f'      <parentCategory ref="{parent}" />\n')
    admx.append('    </category>\n')
admx.append('  </categories>\n  <policies>\n')
for p in P:
    admx.append(policy_xml(p[0], p[1], p[2], p[3], p[4], False))
for p in P:
    if p[7]:
        admx.append(policy_xml(p[0], p[1], p[2], p[3], p[4], True))
admx.append('  </policies>\n</policyDefinitions>\n')

strings = [(sup_id(ver), f"KiTTY++ {ver} and later") for ver in VERSIONS]
for cid, _, text in CATS:
    strings.append((f"Cat_{cid}", text))
pres = []
for p in P:
    pid, vname, cat, kind, prm, display, help_, rec = p
    strings.append((pid, display))
    strings.append((pid + "_Help", help_))
    if kind in ("enum_str", "enum_dword"):
        for iid, _ in prm:
            strings.append((f"{pid}_{iid}", ENUM_TEXT[iid]))
    if kind == "dec_rule":
        for iid, _ in RULE_ITEMS:
            strings.append((f"{pid}_{iid}", RULE_TEXT[iid]))
    pres.append(presentation_xml(pid, kind, prm, False, display))
    if rec:
        strings.append((pid + "_Recommended", display))
        strings.append((pid + "_Recommended_Help", help_ + REC_NOTE))
        pres.append(presentation_xml(pid, kind, prm, True, display))

adml = ['<?xml version="1.0" encoding="utf-8"?>\n',
        '<policyDefinitionResources xmlns:xsd="http://www.w3.org/2001/XMLSchema" '
        f'xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance" revision="{REVISION}" schemaVersion="1.0" '
        'xmlns="http://schemas.microsoft.com/GroupPolicy/2006/07/PolicyDefinitions">\n',
        '  <displayName>KiTTY++</displayName>\n',
        '  <description>Group Policy settings of KiTTY++ and its SSH agent kageant.</description>\n',
        '  <resources>\n    <stringTable>\n']
for sid, text in strings:
    adml.append(f'      <string id="{sid}">{esc(text)}</string>\n')
adml.append('    </stringTable>\n    <presentationTable>\n')
adml.extend(x for x in pres if x)
adml.append('    </presentationTable>\n  </resources>\n</policyDefinitionResources>\n')

# --- the table of docs/GROUP-POLICY.md
def folder(cat):
    names = {cid: (parent, text) for cid, parent, text in CATS}
    chain = []
    while cat:
        parent, text = names[cat]
        chain.append(text)
        cat = parent
    return " > ".join(reversed(chain))

def values(kind, prm):
    if kind == "bool":
        return "REG_DWORD: 1 on, 0 off"
    if kind == "boolstr":
        return "REG_SZ: yes, no"
    if kind == "boolstr_inv":
        return "REG_SZ: no (Enabled), yes (Disabled)"
    if kind == "strdel":
        return f"REG_SZ: {prm} (Enabled), the value deleted (Disabled)"
    if kind == "list" and prm is None:
        return "a subkey: one REG_SZ value per entry, any name (a label)"
    if kind == "list":
        most = f", {LIST_MAX[prm]} at most" if prm in LIST_MAX else ""
        return f"a subkey: one REG_SZ value per entry, named {prm}1, {prm}2, ...{most}"
    if kind == "dec":
        return f"REG_DWORD: {prm[0]} to {prm[1]}, default {prm[2]}"
    if kind == "dec_rule":
        return (f"REG_DWORD: {prm[0]} to {prm[1]}, default {prm[2]}. Rule: "
                f"REG_SZ minimum, exact")
    if kind == "text":
        return f"REG_SZ: up to {prm} characters"
    if kind == "enum_dword":
        return "REG_DWORD: " + ", ".join(f"{v} {ENUM_TEXT[i]}" for i, v in prm)
    return "REG_SZ: " + ", ".join(f"{v}" for _, v in prm)

def cell(s): return s.replace("|", "\\|")

rows = ["", "| Policy | Folder | Value name | Type and values | Recommended |",
        "|---|---|---|---|---|"]
for pid, vname, cat, kind, prm, display, help_, rec in P:
    rows.append(f"| {cell(display)} | {cell(folder(cat))} | `{vname}` | {cell(values(kind, prm))} | {'yes' if rec else 'no'} |")
rows.append("")
outputs = {
    OUT / "kittypp.admx": "".join(admx).replace("\n", "\r\n").encode("utf-8"),
    OUT / "en-US" / "kittypp.adml": "".join(adml).replace("\n", "\r\n").encode("utf-8"),
}
# --- the release baseline (docs/policy-baseline.txt)
NS = "{http://schemas.microsoft.com/GroupPolicy/2006/07/PolicyDefinitions}"

def _val(el):
    """<decimal value="1"/> -> d1, <string>yes</string> -> syes, <delete/> -> x."""
    d = el.find(NS + "decimal")
    if d is not None:
        return "d" + d.get("value")
    if el.find(NS + "delete") is not None:
        return "x"
    s = el.find(NS + "string")
    return "s" + (s.text or "")

def contract(admx_bytes):
    """(revision, {policy: (key, {valueName: descriptor})}) of an ADMX.
    Descriptors: bool=<on>/<off>, dec=<lo>..<hi>, text=<maxLength>,
    enum=<v>,<v>,... (each value d<number> or s<string>), list=<subkey>
    (under the name <valuePrefix>*). A deleted value is x."""
    root = ET.fromstring(admx_bytes)
    pols = {}
    for p in root.iter(NS + "policy"):
        vals = {}
        if p.get("valueName"):
            on, off = p.find(NS + "enabledValue"), p.find(NS + "disabledValue")
            vals[p.get("valueName")] = "bool=%s/%s" % (_val(on), _val(off))
        els = p.find(NS + "elements")
        for e in (list(els) if els is not None else []):
            tag = e.tag[len(NS):]
            if tag == "decimal":
                vals[e.get("valueName")] = "dec=%s..%s" % (e.get("minValue"), e.get("maxValue"))
            elif tag == "text":
                vals[e.get("valueName")] = "text=%s" % e.get("maxLength")
            elif tag == "list" and e.get("explicitValue") == "true":
                # the values of a subkey, any name: the subkey holds the GPO
                vals["*"] = "list=" + e.get("key")
            elif tag == "list":
                # the values of a subkey: its name and their prefix hold the GPO
                vals[e.get("valuePrefix") + "*"] = "list=" + e.get("key")
            elif tag == "enum":
                vals[e.get("valueName")] = "enum=" + ",".join(
                    _val(i.find(NS + "value")) for i in e.findall(NS + "item"))
            else:
                raise SystemExit(f"gen-admx.py: element <{tag}> of policy {p.get('name')} has no baseline rule")
        pols[p.get("name")] = (p.get("key"), vals)
    return root.get("revision"), pols

def baseline_lines(pols):
    return [f"{n} {k} {v} {d}" for n, (k, vals) in sorted(pols.items())
            for v, d in sorted(vals.items())]

def read_baseline(path):
    """(release, revision, {policy: (key, {valueName: descriptor})})."""
    if not path.exists():
        return None, None, {}
    rel = rev = None
    pols = {}
    for ln in path.read_text(encoding="ascii").replace("\r\n", "\n").split("\n"):
        if not ln.strip() or ln.startswith("#"):
            continue
        p = ln.split(" ")
        if p[0] == "release" and len(p) == 2:
            rel = p[1]
        elif p[0] == "revision" and len(p) == 2:
            rev = p[1]
        elif len(p) == 4:
            pols.setdefault(p[0], (p[1], {}))[1][p[2]] = p[3]
        else:
            raise SystemExit(f"gen-admx.py: {path}: cannot read the line {ln!r}")
    return rel, rev, pols

def _rev(s): return tuple(int(x) for x in s.split("."))

def value_ok(old, new):
    """Does a GPO written under the old descriptor still work under the new?"""
    ko, _, vo = old.partition("=")
    kn, _, vn = new.partition("=")
    if ko != kn:
        return False
    if ko == "bool":
        return vo == vn
    if ko == "dec":
        (lo, hi), (nlo, nhi) = (int(x) for x in vo.split("..")), (int(x) for x in vn.split(".."))
        return nlo <= lo and nhi >= hi
    if ko == "text":
        return int(vn) >= int(vo)
    if ko == "enum":
        return set(vo.split(",")) <= set(vn.split(","))
    return vo == vn

def check_baseline(base, cur_rev, cur, retired):
    """The problems a release baseline finds in the current contract."""
    rel, rev, pols = base
    bad = []
    if rel is None or rev is None:
        return ["docs/policy-baseline.txt is missing or names no release/revision "
                "(python3 tools/gen-admx.py --write-baseline <release>)"]
    for name, (key, vals) in sorted(pols.items()):
        if name in retired:
            continue
        if name not in cur:
            bad.append(f"policy {name} of release {rel} is gone: a GPO that set it stops "
                       "working (list it in RETIRED with its reason if that is intended)")
            continue
        ckey, cvals = cur[name]
        if ckey != key:
            bad.append(f"policy {name} writes {ckey}, release {rel} wrote {key}")
        for v, d in sorted(vals.items()):
            if v not in cvals and v.endswith("*") and cvals.get("*") == d:
                # prefix list -> named list on the same subkey: the walker
                # reads every value of it, a GPO's <prefix>N included
                continue
            if v not in cvals:
                bad.append(f"policy {name}: value {v} of release {rel} is gone")
            elif not value_ok(d, cvals[v]):
                bad.append(f"policy {name}: value {v} was {d} in release {rel}, is {cvals[v]} "
                           "now - a value a GPO holds would no longer be valid")
    if baseline_lines(cur) != baseline_lines({n: p for n, p in pols.items() if n not in retired}) \
            and _rev(cur_rev) <= _rev(rev):
        bad.append(f"the policy set differs from release {rel} but the revision is still "
                   f"{cur_rev} (baseline {rev}): raise REVISION in tools/gen-admx.py")
    return bad

def check_since(base, cur, since, first):
    """The "Supported on" release of each policy against the baseline: a
    policy new since the baseline's release needs a SINCE entry after that
    release, a policy of the baseline one not after it."""
    rel, _, pols = base
    if rel is None:
        return []
    bad = []
    for name in sorted(cur):
        pid = name[:-len("_Recommended")] if name.endswith("_Recommended") else name
        ver = since.get(pid, first)
        if name in pols and _rev(ver) > _rev(rel):
            bad.append(f"policy {name} is in release {rel}, but its SINCE entry is {ver}")
        elif name not in pols and _rev(ver) <= _rev(rel):
            bad.append(f"policy {name} is new since release {rel}: SINCE in tools/gen-admx.py "
                       f"needs an entry for {pid} with the coming release (now: {ver})")
    return bad

# --- the changes since the last release (top of docs/GROUP-POLICY.md)
def describe(d):
    """A baseline descriptor in the words of the policy table."""
    k, _, v = d.partition("=")
    def one(x): return "the value deleted" if x == "x" else x[1:]
    if k == "bool":
        on, off = v.split("/")
        reg = "REG_DWORD" if on.startswith("d") else "REG_SZ"
        return f"{reg}: {one(on)} (Enabled), {one(off)} (Disabled)"
    if k == "dec":
        lo, hi = v.split("..")
        return f"REG_DWORD: {lo} to {hi}"
    if k == "text":
        return f"REG_SZ: up to {v} characters"
    if k == "enum":
        items = v.split(",")
        reg = "REG_DWORD" if items[0].startswith("d") else "REG_SZ"
        return f"{reg}: " + ", ".join(one(i) for i in items)
    if k == "list":
        return f"a subkey: {v}"
    return d

def policy_names():
    """Policy id -> (display name, folder), the Recommended twins too."""
    names = {}
    for pid, vname, cat, kind, prm, display, help_, rec in P:
        names[pid] = (display, folder(cat))
        if rec:
            names[pid + "_Recommended"] = (display, folder(cat + "_Rec"))
    return names

def changes(base, cur, retired, names):
    """Rows (change, policy, folder, value name, was, now): the current
    contract against the release baseline."""
    out = []
    for name in sorted(set(base) | set(cur), key=lambda n: (names.get(n, (n,))[0].lower(), n)):
        disp, fold = names.get(name, (name, "-"))
        if name not in base:
            for v, d in sorted(cur[name][1].items()):
                out.append(("added", disp, fold, v, "-", describe(d)))
            continue
        if name not in cur:
            for v, d in sorted(base[name][1].items()):
                out.append(("removed", disp, fold, v, describe(d), retired.get(name, "-")))
            continue
        (okey, ovals), (ckey, cvals) = base[name], cur[name]
        if okey != ckey:
            out.append(("key changed", disp, fold, "-", okey, ckey))
        for v in sorted(set(ovals) | set(cvals)):
            if v not in ovals:
                out.append(("value added", disp, fold, v, "-", describe(cvals[v])))
            elif v not in cvals:
                out.append(("value removed", disp, fold, v, describe(ovals[v]), "-"))
            elif ovals[v] != cvals[v]:
                out.append(("values changed", disp, fold, v, describe(ovals[v]), describe(cvals[v])))
    return out

def changes_section(base, cur_rev, cur, retired, names):
    rel, rev, pols = base
    if rel is None:
        raise SystemExit("gen-admx.py: docs/policy-baseline.txt is missing: the changes "
                         "since the last release need it (--write-baseline <release>)")
    w = ["", f"## Changed since {rel}", ""]
    rows = changes(pols, cur, retired, names)
    if not rows:
        w.append(f"No policy added, removed or changed. The template is the one of {rel} "
                 f"(revision {rev}).")
    else:
        w += [f"Template revision {cur_rev} ({rel}: {rev}). Replace kittypp.admx and "
              "kittypp.adml where they are stored: [The template files](#the-template-files).",
              "", "| Change | Policy | Folder | Value name | Was | Now |", "|---|---|---|---|---|---|"]
        for c, p, f, v, a, b in rows:
            vn = "-" if v == "-" else f"`{v}`"
            w.append(f"| {c} | {cell(p)} | {cell(f)} | {vn} | {cell(a)} | {cell(b)} |")
    w.append("")
    return "\n".join(w)

def self_test():
    """Each rule of check_baseline must fire on a planted violation."""
    base = ("1", "1.0", {"A": ("K", {"a": "bool=d1/d0"}), "B": ("K", {"b": "dec=0..10"}),
                         "C": ("K", {"c": "enum=d0,d1"}), "D": ("K", {"d": "text=20"}),
                         "F": ("K", {"f*": "list=K\\F"})})
    good = {n: (k, dict(v)) for n, (k, v) in base[2].items()}
    cases = {
        "removed": ({n: p for n, p in good.items() if n != "A"}, "1.1"),
        "key": ({**good, "A": ("K2", {"a": "bool=d1/d0"})}, "1.1"),
        "value renamed": ({**good, "A": ("K", {"a2": "bool=d1/d0"})}, "1.1"),
        "on/off": ({**good, "A": ("K", {"a": "bool=syes/sno"})}, "1.1"),
        "range": ({**good, "B": ("K", {"b": "dec=1..10"})}, "1.1"),
        "list": ({**good, "C": ("K", {"c": "enum=d0"})}, "1.1"),
        "length": ({**good, "D": ("K", {"d": "text=10"})}, "1.1"),
        "subkey": ({**good, "F": ("K", {"f*": "list=K\\G"})}, "1.1"),
        "prefix": ({**good, "F": ("K", {"g*": "list=K\\F"})}, "1.1"),
        "revision": ({**good, "E": ("K", {"e": "bool=d1/d0"})}, "1.0"),
    }
    failed = [c for c, (cur, rev) in cases.items() if not check_baseline(base, rev, cur, {})]
    clean = [("same", good, "1.0"), ("added + raised", {**good, "E": ("K", {"e": "bool=d1/d0"})}, "1.1"),
             ("widened + raised", {**good, "B": ("K", {"b": "dec=0..20"})}, "1.1"),
             ("prefix list named + raised", {**good, "F": ("K", {"*": "list=K\\F"})}, "1.1")]
    failed += [c for c, cur, rev in clean if check_baseline(base, rev, cur, {})]
    if check_baseline(base, "1.1", {n: p for n, p in good.items() if n != "A"}, {"A": "test"}):
        failed.append("retired")
    # the changes section: each kind of change gives its row, no change none
    names = {"A": ("Policy A", "F")}
    want = {
        "same": (good, []),
        "added": ({**good, "E": ("K", {"e": "bool=d1/d0"})},
                  [("added", "E", "-", "e", "-", "REG_DWORD: 1 (Enabled), 0 (Disabled)")]),
        "removed": ({n: p for n, p in good.items() if n != "A"},
                    [("removed", "Policy A", "F", "a", "REG_DWORD: 1 (Enabled), 0 (Disabled)", "why")]),
        "widened": ({**good, "B": ("K", {"b": "dec=0..20"})},
                    [("values changed", "B", "-", "b", "REG_DWORD: 0 to 10", "REG_DWORD: 0 to 20")]),
        "key": ({**good, "D": ("K2", {"d": "text=20"})}, [("key changed", "D", "-", "-", "K", "K2")]),
        "value added": ({**good, "C": ("K", {"c": "enum=d0,d1", "c2": "text=5"})},
                        [("value added", "C", "-", "c2", "-", "REG_SZ: up to 5 characters")]),
    }
    for c, (cur, rows) in want.items():
        if changes(base[2], cur, {"A": "why"}, names) != rows:
            failed.append("changes " + c)
    # the "Supported on" release: new policies need a later one, old ones not
    plus = {**good, "E": ("K", {"e": "bool=d1/d0"}), "E_Recommended": ("R", {"e": "bool=d1/d0"})}
    if not check_since(base, plus, {}, "0"):
        failed.append("since missing")
    if check_since(base, plus, {"E": "2"}, "0"):
        failed.append("since given")
    if not check_since(base, good, {"A": "2"}, "0"):
        failed.append("since too late")
    if failed:
        print("gen-admx.py: the baseline self-test failed for:", ", ".join(failed))
        sys.exit(1)

def arg(name):
    a = sys.argv[1:]
    return a[a.index(name) + 1] if name in a and a.index(name) + 1 < len(a) else None

if "--write-baseline" in sys.argv[1:]:
    release = arg("--write-baseline")
    src = pathlib.Path(arg("--admx")) if arg("--admx") else OUT / "kittypp.admx"
    if not release:
        raise SystemExit("gen-admx.py: --write-baseline <release> [--admx <kittypp.admx>]")
    rev, pols = contract(src.read_bytes())
    text = ["# The Group Policy contract of release %s: each policy, its key and every" % release,
            "# registry value it writes. tools/gen-admx.py --check fails when a GPO written",
            "# for this release would stop working. It also fails when the set changed",
            "# without a raised revision. Written by gen-admx.py --write-baseline from the",
            "# release tag's kittypp.admx. release.ps1 -NextBaseline refreshes it.",
            "release " + release, "revision " + rev] + baseline_lines(pols)
    BASELINE.write_bytes(("\n".join(text) + "\n").encode("ascii"))
    print(f"{BASELINE.relative_to(ROOT)}: release {release}, revision {rev}, {len(pols)} policies")
    sys.exit(0)

# docs/GROUP-POLICY.md: the changes since the last release, the policy table
doc = DOC.read_text(encoding="utf-8")
for b, e in ((CH_BEGIN, CH_END), (DOC_BEGIN, DOC_END)):
    if doc.count(b) != 1 or doc.count(e) != 1 or doc.index(b) > doc.index(e):
        raise SystemExit(f"{DOC}: the gen-admx marker lines are missing or out of order: {b}")
if doc.index(CH_END) > doc.index(DOC_BEGIN):
    raise SystemExit(f"{DOC}: the changes must come before the policy table")
cur_rev, cur_pols = contract(outputs[OUT / "kittypp.admx"])
section = changes_section(read_baseline(BASELINE), cur_rev, cur_pols, RETIRED, policy_names())
head, rest = doc.split(CH_BEGIN, 1)
_, rest = rest.split(CH_END, 1)
mid, rest = rest.split(DOC_BEGIN, 1)
_, tail = rest.split(DOC_END, 1)
outputs[DOC] = (head + CH_BEGIN + section + CH_END + mid +
                DOC_BEGIN + "\n".join(rows) + DOC_END + tail).encode("utf-8")

if "--check" in sys.argv[1:]:
    # the build's check (CMakeLists.txt): the files as this script writes them
    stale = [str(f.relative_to(ROOT)) for f, b in outputs.items()
             if not f.exists() or f.read_bytes() != b]
    if stale:
        print("gen-admx.py: not as tools/gen-admx.py writes them:", ", ".join(stale))
        print("  -> run: python3 tools/gen-admx.py")
        sys.exit(1)
    # every value name still a name the programs read: a setting renamed in
    # the code leaves its policy writing a value nothing reads
    code = "".join(p.read_text(encoding="utf-8", errors="ignore")
                   for d in ("kitty", "windows") for p in (ROOT / d).glob("*.[ch]"))
    unread = [p[1] for p in P if f'"{p[1]}"' not in code]
    if unread:
        print("gen-admx.py: value names no source file in kitty/ or windows/ names:", ", ".join(unread))
        sys.exit(1)
    # the release baseline: GPOs written for the last release keep working
    self_test()
    rev, cur = contract(outputs[OUT / "kittypp.admx"])
    bad = check_baseline(read_baseline(BASELINE), rev, cur, RETIRED)
    bad += check_since(read_baseline(BASELINE), cur, SINCE, FIRST)
    if bad:
        print("gen-admx.py: against docs/policy-baseline.txt:")
        for b in bad:
            print("  " + b)
        sys.exit(1)
    sys.exit(0)
(OUT / "en-US").mkdir(parents=True, exist_ok=True)
for f, b in outputs.items():
    f.write_bytes(b)
print(len(P), "settings,", sum(1 for p in P if p[7]), "recommended,", len(P) + sum(1 for p in P if p[7]), "policies")
