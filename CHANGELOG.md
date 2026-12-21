# KiTTY changelog

KiTTY++ is the new old KiTTY plus serious (speed) enhancements and a lot
more features based on a modern, security-patched **PuTTY 0.85** core
with more current fixes cherry-picked to our codebase.
Versions below are this port's own `0.85.1.x` line.
For current known limitations see [KNOWN-ISSUES.md](KNOWN-ISSUES.md);
for the full feature list see [FEATURES.md](FEATURES.md) and the docs-folder.

## 0.85.1.25-beta — 2026-12-21

### Added

- **kitty.exe, klink, kscp, ksftp: FIDO security key files without
  kageant.** Session > Connection > SSH > Auth > Credentials > "Private key
  file for authentication", or `-i`: a security key's PPK or OpenSSH key
  file (`id_ed25519_sk`). Signature through Windows' security-key prompt
  (touch, PIN for verify-required). The session keeps running during the
  wait. Line "Security key: waiting for the touch (Windows Security
  window)": terminal and Terminal Window's Event Log of kitty.exe, standard
  error of klink, kscp, ksftp. No device, cancelled prompt, no touch within
  60 seconds: "Cannot sign with this private key (<reason>)", next
  authentication method. Was: "security keys not supported by this program",
  security keys through kageant only.
- **Installers: `.ppk` file type, PATH entry, "KiTTY++ Manual".** Both
  MSIs. `.ppk` open (double-click): kageant loads the key file. "Edit with
  KiTTY++ Key Generator": KiTTY++ Key Generator opens it. Install folder on
  the PATH: machine PATH (system MSI), user's PATH (per-user MSI). Start
  menu > KiTTY++ > "KiTTY++ Manual": kitty.chm. Default: on. `msiexec ...
  PPKASSOC=0`, `ADDTOPATH=0`: left out. Uninstall removes them. Was: none
  of the three.
- **Application > KiTTY++ Settings > System: machine PATH detected.** Folder
  on the machine PATH: "Add this folder to the user PATH (klink, kscp,
  ksftp)" checked and greyed out, line "On the machine PATH (KiTTY++
  installer)." Was: unchecked, a second entry in the user's PATH possible.
- **klink, kscp, ksftp: Windows Hello protected key files.** `-i` or the
  session's key file with a Windows Hello sidecar: Windows Hello prompt,
  card with the program and the key file name. Also kitty.exe: line "Windows
  Hello: waiting for the confirmation (Windows Security window)" in the
  terminal and the Terminal Window's Event Log, on standard error of klink,
  kscp, ksftp. "Decrypting the key..." also in the Terminal Window's Event
  Log. Cancelled or denied: the passphrase prompt, recovery passphrase,
  recovery code and printed secret accepted. Was: the passphrase prompt
  only, through kageant otherwise.

- **kittygen, kittygen-cli, kageant, kitty.exe, klink, kscp, ksftp: ML-DSA
  key files of PuTTY's development line read.** Key type line
  `ssh-mldsa44-ed25519` or `ssh-mldsa87-p384`, private part string(ML-DSA
  seed) followed by string(Ed25519 or ECDSA private part). Written: the
  KiTTY++ layout, `ssh-mldsa44-ed25519-v1@kapper.net` and
  `ssh-mldsa87-p384-v1@kapper.net`, unchanged. Was: "unknown key type".
- **Group Policy: key file policies, ADMX category "Key generator"
  (template revision 1.3).** kittygen, kittygen-cli and the kageant window
  "kageant - protect a key with Windows Hello". PpkVersion, PpkArgon2,
  PpkParallelism: exact value. PpkMemory, PpkPasses, PpkTime: value plus
  rule (minimum or exact). KeyRequirePassphrase, KeyRequireHello,
  KeyRequireRecoveryCode, KeyHelloOnly. A save against a policy: not
  saved, message with the policy, the key and the value. Invalid value or
  policy conflict: every key file save refused. kittygen: fields of
  an exact policy greyed out, "Protect with Windows Hello" held checked by
  KeyRequireHello. The recovery passphrase entry of a .hello file: Argon2
  memory, passes or time, parallelism of the policies. Was: fixed 64 MiB, 3
  passes, parallelism 4. Load: never restricted. KeyTypes (kittygen-cli -t
  names, minimum length as :<bits>) and KeyRequireSecurityKeyPin: new keys
  only. kageant, protection refused by a policy: question "Yes = load it
  UNPROTECTED", "No = do not add it at all". KeyHelloOnly: kageant check box
  "No recovery passphrase - Windows Hello only". Each refusal: Windows Event
  Log record 909 key-policy-refused (Application log, source KiTTY++, always
  written). docs/GROUP-POLICY.md "Key files: kittygen, kittygen-cli,
  kageant".
- **kittygen-cli: --hello and --hello-code, Windows Hello protection as in
  kittygen.** --hello: Windows Hello prompt, Windows Hello entry in the
  .hello file, printed secret on stdout. Recovery passphrase from
  --hello-recovery or from the prompt (empty: none). --hello-code: printout
  = recovery code. Cancelled or failed prompt: no file. Was: recovery
  passphrase entry only (--hello-recovery). Also: an existing key file
  converted with -o only. Without -o: refused, the original unchanged.
- **Terminal > Keyboard: "Shift+Enter sends LF".** Session setting
  ShiftEnterSendsLF. On: Shift+Enter sends LF (as Ctrl+J), only while no
  keyboard protocol is active. Unchanged: Enter, Ctrl+Enter,
  Ctrl+Shift+Enter, Alt+Enter, keypad Enter. Default: off.
- **Local sessions: the session environment for the program.**
  Connection > Login > Environment: a value sets the variable, an empty
  value removes it. COLORTERM=truecolor, TERM_PROGRAM=KiTTY++ as for SSH
  ([KiTTY] sendtermenv). Each variable set: added to WSLENV with /u, for
  wsl.exe. TERM unchanged. Was: the environment of kitty.exe unchanged.
  Also: the panel title "Environment variables". Was: "Environment
  variables sent to the server". Also: the switch "Send COLORTERM and
  TERM_PROGRAM" in Application > KiTTY++ Settings > Terminal. Was: "Send
  COLORTERM and TERM_PROGRAM to the server".
- **docs/CLAUDE-CODE-WSL.md: Claude Code in a WSL 2 Local session.** Session,
  TERM_PROGRAM=WezTerm in the session environment, keys for new lines,
  keyboard, status, clipboard, scrollback, limits of ConPTY, checks. Linked
  from FEATURES.md (Local programs) and docs/KEYBOARD.md. Was: FEATURES.md
  pointed to an SSH session into the WSL distribution.
- **Start menu: "KiTTY++ Key Generator".** Installers and Application >
  KiTTY++ Settings > System > Shortcuts. Was: "KiTTYgen (key generator)".
  Also: "Create in Start menu" writes the installer's set: "KiTTY++ Key
  Generator", "Kageant (SSH agent)", "KSFTP (sftp)" for the programs beside
  kitty.exe. Was: the four kitty.exe shortcuts only.
- **kittygen: file names in the save dialogs.** "Save private key": the
  loaded or saved PPK file. Key from an OpenSSH, PEM or ssh.com file: same
  folder and name, extension .ppk. Conversions exports: the name without
  .ppk. "Save public key": the name with extension .pub. Generated key: the
  key comment (ed25519-key-20261219.ppk). Key from the clipboard: empty.
  Was: empty.
- **kittygen: program name "KiTTY++ Key Generator" in the window titles,
  the message box titles ("KiTTY++ Key Generator Error", "... Warning",
  "... Fatal Error", "... Notice"), the dialog captions, the About text and
  the manifest.** Also: the texts of kitty and kageant that point to it.
  Was: KiTTYgen. File name: kittygen.exe, unchanged.
- **kittygen: message boxes "KiTTY++ Key File Warning" (old PPK file
  version) and the notice after an import of a foreign key: KiTTY++.** Was:
  PuTTY.
- **kittygen: PPK Parameters at each load: the higher of the standard
  values and the loaded file's.** Old or weak PPK file: load, Save private
  key, saved at the standard. Line "Loaded file": "(raised to standard on
  save)". Was: the fields kept the raise of earlier loaded files. A file
  with fewer passes than an earlier one showed the earlier count and
  counted as not saved. Also: Save private key with values below the
  loaded file: warning message box with the weaker values, Yes saves, No
  (default) saves nothing. Was: saved without a question.
- **kittygen: "Save public key" with list "Save as type": "OpenSSH public
  key (*.pub)" (one line) or "RFC 4716 public key (*.pub)".** Default:
  OpenSSH. Was: RFC 4716 only.
- **kageant: settings read order.** Registry in charge (installed copy):
  the lists startupkeyN, keyorderN and forwardtargetN in [Agent] of
  kitty.ini are read when the registry holds no list. Was: ignored.
  kitty.ini in charge (savemode=file, savemode=dir, portable copy): the
  user's registry values are not read. Was: read for a setting absent from
  kitty.ini. Group Policy values: unchanged.
- **kageant: key list column "Protection"**, before "Confirm": the
  protection of the key file. "Windows Hello" (the row on a blue tint),
  "passphrase", "UNPROTECTED". FIDO security key: "security key", "security
  key, passphrase". A key with several files: the weakest. "-": no file
  known. Also: key details window, "Loaded from:": FIDO security keys,
  encrypted OpenSSH and SSH-1 key files detected. Was: "UNPROTECTED - no
  passphrase" for them.
- **kageant: key list column widths kept.** A width set by a column drag or
  stored in the settings stays. The last column takes the space left, at
  least 60 pixels. A list wider than the window: horizontal scroll bar.
  Stored after each column drag. Was: the fit of the last column shrank the
  widest other column at each resize and open. Also: columns resize live
  during a drag. Was: a black tracking line, left behind after a repaint
  during the drag. Also: column "Held by" added after "Comment": "Comment"
  at its stored width. Was: "Comment" kept the space left before "Held by"
  existed, "Held by" past the right edge, a horizontal scroll bar after
  each open.
- **kageant: settings, page "Forwarding": list column widths.** Each column
  fits its longest text, the last one fills the list. A width set by a
  column drag stays (live drag), stored in [Agent] forwardlistcolumns.
  Was: fixed widths, a long pipe name cut off.
- **kittygen: File > "Load private key from clipboard"** (Ctrl+V outside a
  writable text field). OpenSSH, PEM, ssh.com, PPK or SSH-1 text, read in
  memory, no file written. Loaded: clipboard cleared, message box "Private
  key loaded. Clipboard cleared.", line "Loaded file: clipboard". The key
  counts as unsaved. No key: "The clipboard holds no private key." Public
  key only: "The clipboard holds a public key only. Load needs a private
  key."
- **kittygen: wrong passphrase for an encrypted OpenSSH key (new format):
  the passphrase prompt again.** File load and clipboard load. Was: message
  box "Couldn't load private key (decryption check failed)", load ended.
- **kittygen: access keys without conflicts.** Alt+F, Alt+V and Alt+H open
  the menus File, Conversions and Help. Was: Alt+F selected the key type
  "FIDO", Alt+V the curve list, Alt+H "Protect with Windows Hello". New
  keys:
  - "FIDO": Alt+O. "Confirm passphrase:": none, Tab from "Key passphrase:".
  - "Curve to use for generating this key:": Alt+N.
  - "Protect with Windows Hello": Alt+W.
  - Key menu "Windows Hello doors...": H. Was: D, also "SSH-2 DSA key".
  - Conversions menu "Export OpenSSH key (force new file format)": N. Was:
    O, also "Export OpenSSH key".
- **kittygen: "Save public key" and "Save private key" as wide as their
  captions.** Was: a quarter of the Actions box each, the text on the button
  border at 200 %.
- **kittygen, kittygen-cli: Argon2 memory with K, M or G** (binary,
  1M = 1024 KiB, also `1.5G`). A number alone: KiB. kittygen: field
  "Memory:", shown as 64M or 2G, otherwise in K. "Loaded file:" line and
  32-bit limit messages in the same form (limit 1.5G). Was: "Memory
  (KiB):", KiB only. The PPK file stores KiB, unchanged.
- **kittygen: PPK Parameters, first line** "Key file protection. Applied on
  "Save private key"." on two lines. Also: Esc closes kittygen, as the
  Close button. Help "PPK file version": Key derivation, Memory, Time and
  Parallelism apply to version 3 only.
- **kitty.exe, klink, kscp, ksftp: spinner beside "Decrypting the key..."**
  while a PPK 3 key file decrypts. Terminal window: Braille frames every
  80 ms, ASCII `|/-\` without UTF-8. Console: ASCII `|/-\`. Standard
  error to a file or pipe: no spinner, the line as before. After the
  decryption: "Decrypting the key..." without a frame.
- **kageant: Forwarding > Add pipe**: name field pre-filled with
  `openssh-ssh-agent` while no target is that pipe. A pipe that does not
  exist now: message box "No such pipe now: ... Add anyway?", default No.
  Refs hknet/KiTTY#103
- **kageant: record `forward-target` (event 164) result `absent`**, reason
  `no-such-pipe`: a target pipe that does not exist, once per target per
  run. Was: no record, the target skipped without a trace.
- **kittygen: PPK Parameters in the main window** (left of Actions and
  Parameters). PPK file version, key derivation, memory (KiB), time
  (ms or passes), parallelism. Was: Key > "Parameters for saving key
  files...".
  - No passphrase: the four Argon2 fields greyed.
  - "Loaded file:" line: format and values of the loaded key file.
  - Load of a PPK 3 file with a passphrase: values below the file's
    raised to it, never lowered. A value lowered by hand: "(weaker on
    save)".
- **kittygen: key file by drag and drop** onto the window. One file at a
  time.
- **kittygen: unsaved key check.** Load, drop, Generate, File > New and
  close (also Esc): "The current key is not saved. Save it before ...?"
  Yes: the Save private key dialog first. No: "The current key data is
  lost. ...?" with OK/Cancel.
- **Auth > Credentials: "Create new Key..."** (kitty.exe configuration
  window, below the private key file). Starts kittygen. Checks: as
  kageant's "New key...": a kittygen not signed by the KiTTY++ publisher
  is refused, a kittygen of another version needs a Yes (default No).
  `-restrict-acl`: passed on to kittygen.
- **Master password hash: memory and time per unlock** (Application >
  Security > Master Password, `[KiTTY] masterpasswordmemory` in KiB,
  `masterpasswordtime` in ms). Folder store with a master password only.
  - Presets: 64 MiB 0.5 s, 256 MiB 1 s, 1 GiB 1 s, 1.5 GiB 2 s, 2 GiB 2 s
    (64-bit). Custom: 64 MiB to 64 GiB on 64-bit, to 1.5 GiB on 32-bit,
    100 to 10000 ms.
  - Default for a new store: 1 GiB, 1 s on 64-bit. 64 MiB, 0.5 s on
    32-bit. Was: 64 MiB, 0.5 s.
  - Existing store: keeps its value. Changed value: stored passwords
    re-encrypted at the next unlock.
  - Passes: measured to the time per unlock. At least 3 up to 64 MiB, at
    least 1 above (RFC 9106).
  - Above 1.5 GiB: every PC that opens the store needs the memory at
    every unlock.
  - Export bundles: 64 MiB, independent of the setting.

### Fixed

- **Raw, Telnet, Rlogin, SUPDUP: crash after the connection closed.**
  Output still in the terminal buffer drained after the close: kitty.exe
  ended with an access violation. Was: the backend used the closed socket.
- **Windows Hello key files: unlock secret cleared in webauthn.dll's
  buffer.** The unlock secret from Windows Hello: cleared before the
  answer buffer is freed. Was: cleared in the KiTTY++ copy only.
- **SSH: Diffie-Hellman group exchange: the server's group checked before
  use.** Group above 8192 bits, below 1024 bits or an even number in place
  of the prime: connection closed, "Diffie-Hellman group exchange returned
  a ...". Also: GSSAPI key exchange with group exchange. Was: an even
  number ended the program (assertion), a group of any size used.
- **SSH, kageant: RSA public key limits.** Modulus above 16384 bits,
  exponent above 64 bits with a modulus above 3072 bits, even modulus:
  key refused before any arithmetic. Also: DSA with an even p or q. Applies
  to host keys, kageant session bindings, key files. Was: an even modulus
  or prime ended the program (assertion), the other keys verified.
- **SSH: host key type "null" outside GSSAPI key exchange.** Server
  offering only "null": connection closed, "Couldn't agree a host key
  algorithm (available: null)". Was: the program ended.
- **SSH: server disconnect text and kscp server error line without control
  characters.** Escape sequences, BEL and CR removed before the message
  box, the console or the Terminal Window's Event Log. Was: shown as
  sent, a server could rewrite the window title or clear the console.
- **kageant: known_hosts with a NUL byte not used.** No host name, no key,
  no revocation read from it. Windows Event Log record 143
  `knownhosts-damaged` (Warning, fields path, line), once per file state.
  kitty.exe: NOTABLE line in the Terminal Window's Event Log "kageant:
  known_hosts not used: NUL byte in line <n> (<path>)". klink, kscp,
  ksftp: the same line on standard error. Rule editor "Look up host keys":
  the same text. Agent extension `withheld-keys-v01@kapper.net` (count,
  flags, line, path). Older kageant: v00 used. Was: the line cut at the
  NUL byte, the rest read as the next line, a @revoked line could lose
  its key.
- **kageant: "Checked at each login: any matching host": a key on a
  @revoked line of known_hosts gives no host name.** Windows Event Log
  record 142 `knownhosts-revoked`. Was: the plain line of the revoked key
  matched at login.
- **kageant: connection frozen above 256 KiB of unsent answers or 32
  unanswered requests.** Read again once the client reads its answers.
  Was: every request answered, the answers queued in memory without
  limit.
- **ksftp, kscp: directory listings limited to 256 MiB, all listings held
  at once.** Above it: "<path>: too many directory entries", that
  directory not listed or not transferred, the program continues. Was:
  a server sending names without end filled the memory.
- **kscp: name strings of a transferred directory freed.** Was: kept until
  the program ended (recursive copy of many directories).
- **SSH: Connection > SSH > Kex "Max data before rekey" in Change
  Settings applied at once.** Was: applied one Change Settings later.
- **SSH: a server's guessed first key exchange packet taken as right only
  when client and server list the chosen key exchange method first.**
  Was: one of the two lists was enough, a wrong guess processed.
- **SSH: Terrapin warning: the check for a usable cipher other than
  ChaCha20-Poly1305 used a list with ChaCha20-Poly1305 twice and one
  cipher missing.**
- **Terminal: DECSLPP `ESC [ <rows> t` with 24 rows or more set the height
  to 24.** Height: `<rows>`. Without a number: 24.
- **kittygen-cli `--dump` of an Ed25519 or Ed448 private key:
  `private_seed` (the 32 or 57 bytes of the key file) and
  `private_exponent` (the exponent derived from it).** Was: the seed shown
  as `private_exponent`.
- **Unicode normalisation: U+11A7 is no trailing consonant.** A Hangul
  syllable followed by U+11A7 stays two characters (Unicode 18.0.0,
  section 3.12). Was: composed.
- **kageant: message boxes of the offer "Protect it with Windows Hello
  now?" over the key list, in front.** Key added with "Add Key" or by drag
  and drop: message boxes themed, centred over the key list, in front. Was:
  plain Windows message boxes, centred on the screen, behind the drag
  source. Also: retry question answered "Cancel = do not add it at all": no
  further message box. Was: message box "kageant - not added".
- **kittygen: security key saved without passphrase: question "Are you sure
  you want to save this key without a passphrase to protect it?".** Was: no
  question (the key handle in the file treated as no secret).
- **kittygen-cli: --hello-recovery with an SSH-1 key or a format other than
  PPK refused.** Was: key saved without encryption, no error.
- **kittygen: "Protect with Windows Hello" for security keys.** Security
  key (FIDO): checkbox available, key handle in the PPK encrypted. Was:
  checkbox greyed out. Also: kittygen-cli --hello-recovery for security
  keys. Was: refused. Also: kageant key list, Protection "security key,
  Windows Hello", row on the Windows Hello tint. Was: "security key,
  passphrase". Also: kageant, security key PPK file without passphrase
  added: offer "Protect it with Windows Hello now?". Was: no offer.
- **kittygen: notice "still Windows Hello protected" for the key in the
  window only.** Key generated, loaded or pasted after a Windows Hello save
  or after a key file with a .hello file, then saved without Windows Hello:
  no notice. Was: notice with the file of the key before.
- **kageant: startup keys kept after a key file on the command line.** First
  kageant started with a key file as argument: startup keys loaded first,
  the key file added after them, the stored startup list kept in its order.
  Was: stored startup list replaced with the command-line key file alone.
- **kitty: Event Log rows on a screen with other scaling** (two screens,
  for example 150 % and 100 %). Event Log moved to the other screen: row
  height measured again for the rescaled font. Was: old row height kept,
  rows overlapping or with gaps.
- **kittygen, kittygen-cli: a failed save kept the old key file** (disk
  full, network share lost, file held open by another program). New file
  written beside the old one, then put in its place: the old file's
  permissions, attributes and creation time kept. Failure: "Not saved:
  <file>" with the reason, old file unchanged. Covers private key, public
  key, exports, every kittygen-cli `-o` file. Was: the old file truncated
  or half written. Also: the reason in "Not saved" was the reason of the
  window thread, not of the save.
- **kageant: notice "forwarding target refused"**: text "... Click:
  Settings > Forwarding, Trust... on its row." Was: "Click here to trust
  it.", the click opened the Forwarding page only, no trust added.
- **kageant: notice "pipe client refused"**: text "... Click: Settings >
  Clients, Trust... on its row." Was: "Click here to trust it.", the click
  opened the Clients page only, no trust added.
- **kageant: notice "forwarding target refused"**: at each request to the
  refused target, at most once per target every 60 s. Was: once per target
  and program per kageant run. Record 164: unchanged, once per run.
- **Change Settings after a configuration window with the Application
  tab**: no message box "This named proxy has changes that have not been
  saved." at a panel switch, no crash at OK. Was: the message box from the
  freed named proxy panel of the closed configuration window. Answer
  Discard: freed memory written, kitty.exe ended at OK (access violation,
  kitty_crash.log).
- **kitty.exe, klink, kscp, ksftp: decryption of a costly PPK 3 key file**
  (Argon2 memory or passes high) at the login. kitty.exe: decryption in the
  background, the terminal window answers, closing it ends kitty.exe at
  once. Decryption longer than 250 ms: the line "Decrypting the key..." in
  the terminal window, on standard error for klink, kscp and ksftp. Also:
  the Windows Hello unlock of such a key file. Was: kitty.exe "(Not
  Responding)" until the decryption ended, no line.
- **kageant: decryption of an encrypted key at its first use** (Add Key
  (encrypted), `--encrypted`): in the background after the passphrase
  prompt. Other programs: served meanwhile. Requests for this key: wait
  until the end. Decryption longer than 250 ms: the notice "kageant:
  decrypting key" until the end. Was: kageant answered no program until
  the decryption ended.
- **kageant: decryption of a key file added** (Add Key, Key List >
  Decrypt, the startup keys, a key file on the command line): in the
  background, PPK 3 with a passphrase. Other programs: served meanwhile.
  Decryption longer than 250 ms: the notice "<file name>: decryption of
  the PPK 3 key file running. The key is added at the end." until the
  end. Was: kageant answered no program until the decryption ended.
- **kageant and kittygen: windows usable during a key file job**
  (kageant: decryption of a key file. kittygen: load or save of a PPK
  file). Window: moved, minimised, painted. Close button, Alt+F4:
  window hidden, closed at the end of the job. Buttons, menus, keys,
  dropped files, the kageant tray icon: refused with a beep. Was: the
  kageant Key List window not answering, the kittygen window disabled.
- **kageant: Forwarding > Add pipe refused `openssh-ssh-agent`** (the
  Windows OpenSSH agent, the window's own example) and `pageant.*` names
  with "Not a pipe name". Forwarding target: any name of letters, digits,
  `.`, `_` and `-`, up to 200. A pipe held by kageant itself or by another
  kageant receives nothing. Agent > Additional named pipe: unchanged.
  Refs hknet/KiTTY#103
- **kittygen: load and save of a costly .ppk file** (Argon2 memory or
  passes high). Window: "Please wait while the key file is loaded..." or
  "...saved..." with a moving bar, input blocked until done, no "(Not
  Responding)". Was: window frozen, no indication.
- **kittygen: passphrase window and message boxes** centred over the
  kittygen window. Passphrase window: modal to kittygen, no second Load
  meanwhile. Was: centred on the screen, kittygen open to more clicks.

- **.ppk passphrase protection: Argon2 memory not available** (every
  KiTTY++ program that loads or saves a .ppk file). Not enough memory for
  the Argon2 memory size: load or save stops, memory freed. Message: "not
  enough memory for the passphrase hash: Argon2 memory <n> KiB". Save: no
  file written. kittygen: shown in the "Not saved" message box. Was:
  "FATAL ERROR: Out of memory", program ended. kittygen-cli left an empty
  key file.
  - Windows Hello recovery key: not enough memory for the Argon2 memory
    size: the recovery key is refused. Was: program ended.
- **Master password: not enough memory for the passphrase hash** (folder
  store). Unlock: message box "not enough memory for the passphrase hash",
  stored passwords locked, no wrong-password count, store not changed.
  Set-up or store move: nothing written, message box. Was: "FATAL ERROR:
  Out of memory", program ended.
- **Folder that does not exist: made with its parents** (kitty.exe,
  kageant). Was: nothing written, or "items could not be written".
  - `-portablecopy <dir>`, `-exportall <dir>`. A file in the folder's
    place: "Nothing was written to <dir>", "Folder not created: <reason>",
    exit code 1.
  - `[KiTTY] sshhostkeys=`: host keys not stored. Was: every host key
    question again at the next connection.
  - `[KiTTY] sav=`: store backups, `-backupnow`, `/savesessions`.
  - `[Agent] agentlogpath=`: kageant audit log. Was: every record of the
    file lost, no message.
  - Download folder (Connection > File-Transfer-Settings, Transfers &
    Tools): Get File, ZModem receive, kitten transfer. Not made (no rights,
    drive missing): the next folder in order. Was: the next folder at once.
  - Session folder, `Proxies` folder: the exact path. Was: spaces before
    and after each backslash removed, another folder made.
  - Random seed file (KITTY.RND) of klink, kscp, ksftp in the folder store.
    Was: not written, no message.
- **Session folder name with blanks before the first backslash** (for
  example ` \x`: folder create and rename in the configuration box, Import
  target folder, launcher menu, session list of the terminal window's
  menu). Blanks removed inside the name only. Was: a read before the start
  of the name, a write there if that byte was a blank.
- **Store backup (.sav) loaded: text values exact** (first-start restore,
  `savemode=file` start, `/loadreg`). A UNC path keeps both leading
  backslashes. A double quote keeps no backslash. Was: `\\srv\share`
  loaded as `\srv\share`.
- **"Type text file": a file of 2 GiB or more, an unreadable file**
  refused: "<file>: not read (too large or not readable)". Was: kitty.exe
  crash (2 GiB or more), nothing typed with no message (unreadable).
- **Application > KiTTY++ Settings > Storage & Backup: "Host Keys Folder",
  relative path** (folder store). In force at once against the store root.
  Was: against the current folder until the next start.
- **Master password state not readable** (Argon2 values out of range,
  folder store). Stored passwords locked, message box "Argon2 values out of
  range". Was: set-up prompt for a new master password, the store's master
  password replaced.
- **Configuration window: folder navigation checkbox** (Application >
  Config Window > Session Panel). Label: "Foldernavigation in the
  Session-List (applies at next start)". Click: takes effect at the
  next start. The open window keeps its folder view. Was: label
  "Foldernavigation in the List". The open window mixed both views: folder
  rows beside the folder drop-down, or no folder access at all.

- **Certificate details: odd values shown quoted** (kitty.exe "More info"
  of a host certificate, kageant certificate details). A principal, key ID
  or critical option value with a `,`, a `"` or a control character: shown
  as a quoted C string, e.g. `"web1.example.com,web2.example.com"`,
  `"x\ny"`. Was: shown as it is: a `,` made one principal read as two, a
  line feed added a fake line, a NUL byte cut the rest. Host name check:
  unchanged.
- **Configuration window: "Save Session" button, Ctrl+S** (bottom row,
  between Help and Start). Writes the loaded session back in place from
  any panel. Active only with a session loaded and its name and folder
  unchanged since the load. Mid-session window: left of Apply. Also: the
  bottom row buttons 1/6 narrower.
- **Load last used Session: Save without the overwrite question**
  (configuration window). The session loaded at the start of the window
  counts as loaded, as with Load: Save writes it back without the question
  "replace a session not loaded". Also: the remembered window position and
  the proxy override as after Load. Was: a confirmation before Save.

- **Background image placement "Stretch+": image fills the client area.**
  Window > Appearance > Background > Image placement "Stretch+": image at
  the window's place on the screen, size of the client area. Reloaded
  after a move, a resize, maximise and restore. Image larger than the
  window (`shrinkbitmap=yes`): drawn into the background bitmap. Was:
  window frame size at desktop position 0,0, image only where the window
  overlapped that rectangle. Image larger than the window: drawn into
  the window's device context in place of the background bitmap.
- **Connection sharing: channel messages checked against the channels of
  the sending downstream.** Channel number of another downstream: sending
  downstream disconnected, "Channel message (type <n>) cited unknown
  channel <id>". Was: passed to the server, the other downstream's channel
  closed or written to, the server then dropped the shared connection.
- **SSH, kageant: ECDSA public key at the identity point refused.** Point
  format byte 0 (P-256, P-384, P-521, ECDSA half of `ssh-mldsa87-p384`):
  host key, CA key, key file, kageant session binding refused. Was:
  loaded, a signature computed without a private key verified under it.
- **ML-DSA: signing after 814 rejected attempts.** False return of the
  signing loop (FIPS 204, appendix C, probability at most 2^-256): signed
  again with a new random value. Was: the program ended (assertion).

### Changed

- **Unicode 18.0.0** (was 16.0.0): character widths, combining
  characters, bidirectional classes and mirroring, normalisation.
- **ML-DSA: ExpandA, ExpandS and SampleInBall in constant time** except
  with a probability below 2^-256. Was: one branch per rejected
  candidate, as in FIPS 204. Keys and signatures unchanged.
- **Windows Hello key protection: credential names "KiTTY++" and "KiTTY++
  key protection".** New credentials only. Credential created before: name
  unchanged, still in use. Was: "kitty++", "kitty++ key protection".
- **Application > Config Window > Session Panel: "Load last used
  Session"**. Was: "Open on the last used session". Setting:
  `[ConfigBox] loadlastsession`, unchanged.

- **Folder store master password: read limit 64 GiB** of Argon2 memory.
  Was: 256 MiB. A store above 256 MiB: not readable by KiTTY++ 0.85.1.24.
  A save in 0.85.1.24 sets a new master password for the store.

- **Random seed file: `KITTY.RND`** (kitty.exe, klink, kittygen, kageant).
  Locations: unchanged (`%LOCALAPPDATA%`, a folder store's root). Folder
  store: `PUTTY.RND` renamed to `KITTY.RND` on the first read.
  `readonly=yes`: read under its old name. Registry mode: `PUTTY.RND` read
  as extra entropy while no `KITTY.RND` exists, never written or deleted.
  `-cleanup`: `KITTY.RND` deleted, also `PUTTY.RND` of a folder store. Was:
  `PUTTY.RND`, in registry mode the file of an installed PuTTY, overwritten
  by both programs and deleted by `kitty.exe -cleanup`.

- **.ppk passphrase protection: limit for 32-bit KiTTY++ programs**
  (kittygen, kittygen-cli). Limit: 1572864 KiB (1.5 GiB) of Argon2
  memory. Above it: 32-bit programs refuse to save. 64-bit programs warn.
  Manual: measured time per memory size on Windows XP to Windows 11. Was:
  1048576 KiB (1 GiB).
  - Argon2 memory: allocated in pieces of 16 MiB (every KiTTY++ program,
    .ppk files and master password). Result unchanged. Was: one block.
    The 32-bit kitty.exe and kittygen had no free block above 1.3 GiB.

## 0.85.1.24-beta — 2026-12-16

### New

- **Copy All to Clipboard: option, refused when sent by another program**
  (Window > Behaviour, "Enable the "Copy All to Clipboard" menu item",
  `CopyAllEnabled`. Application > Security, "Allow Copy All to Clipboard
  sent by another program", `[KiTTY] copyallremote`, also a Group Policy).
  Menu entry disabled: greyed, the command ignored. Sent by another program
  (a window message): refused. Was: carried out, the terminal text with the
  scrollback in the clipboard for the sending program. Not affected: the
  window menu, the context menu, the Copy All shortcut. Refusals: notable
  lines in the Terminal Window's Event Log, the first one at once, later
  ones as a count at 10 s, 30 s, 1 min, 5 min, 15 min, 1 h, then every hour.
  Default: menu entry on, another program refused. The menu entry option is
  from upstream PuTTY.
- **Local session: Special Command menu** (terminal window menu > Special
  Command): Break, SIGINT, SIGQUIT, Suspend Process, SIGHUP, End Of File,
  Erase Character, Erase Line. Break: Ctrl+Break to the program's console
  through the helper process `kitty.exe -conpty-break`, Windows 10 included.
  SIGHUP: pseudo-console closed, program ended. Other entries: the control
  character (`Ctrl+C`, `Ctrl+\`, `Ctrl+Z`, `Ctrl+D`, DEL, `Ctrl+U`). Was:
  menu empty.
- **Port forwarding not opened: notice** (Connection > SSH > Tunnels,
  "Notice for a forwarding not opened", `PortForwardFailNotice`). Local or
  dynamic port in use or not allowed, remote forwarding refused by the
  server: a notable line in the Terminal Window's Event Log. Notice in the
  terminal window: "Port forwarding failed: 2 of 5" with the first line,
  one for all failures of a connection start. Click: Change Settings on the
  Tunnels panel. The session goes on. Default: on. Was: one routine Event
  Log line per failure.
- **kageant: leave the Pageant window to another program** (kageant
  Settings > Security, `[Agent] leavepageantwindow`, Group Policy): kageant
  creates no Pageant window. KeePass with KeeAgent serves its keys whether
  KeePass starts before or after kageant. Programs built on PuTTY before
  0.75 reach that program, not our kageant. Default: off (`no`).
- **kageant: forwarding to other SSH agents** (kageant Settings >
  Forwarding, `[Agent] forwardtargetN`, Group Policy). Targets: KeePass with
  KeeAgent, Bitwarden, gpg-agent, another program's Pageant window.
  8 targets at most. Default: no targets.
  - Key List: the targets' keys after kageant's own. Column **Held by**
    shows the program. Key details and Remove work for these keys.
  - A sign or remove request for a key kageant does not hold goes to the
    first target that lists the key, after kageant's confirmation and
    destination rules.
  - A target is used only while a KiTTY++ program or a trusted program
    with the role `agent` holds its pipe or window. `forwardholders=any`:
    every program, with a warning per request.
  - Pipe targets receive the client's session binds first (not after an
    RSA host key). KeeAgent's destination constraints apply to forwarded
    requests.
  - Agent log: use and confirmation of a forwarded key (event IDs 165,
    166), a refused or silent target (164).
  - Windows Vista and later.
  - Setup per agent: [docs/AGENT-FORWARDING.md](docs/AGENT-FORWARDING.md).
    KeePassXC adds its keys to kageant instead:
    [docs/AGENT-INTEROP.md](docs/AGENT-INTEROP.md).
- **Agent over window messages (Pageant before 0.75)** (Application >
  Security > SSH key authentication, `[KiTTY] agentwmcopydata`, Group
  Policy): off = the terminal, klink, kscp and ksftp send no agent requests
  by window messages, for logins or agent forwarding. An agent with only a
  "Pageant" window and no agent pipe is not used. The Terminal Window's
  Event Log (klink, kscp, ksftp: `-v`) shows "Agent: a "Pageant" window
  exists, but window messages are off". Default: on.
- **Refuse algorithms below the "warn below here" entry** (Application >
  Security > Algorithms, `[KiTTY] weakcrypto`, Group Policy): `refuse` ends a
  connection that would use an algorithm below the "warn below here" entry of
  the session's lists or that is open to the Terrapin attack. No confirmation.
  Applies to the terminal, klink, kscp and ksftp. Default: `prompt`
  (confirmation).
- **ML-DSA user keys (post-quantum signatures)**: composite key types
  `ssh-mldsa44-ed25519` (OpenSSH 10.6) and `ssh-mldsa87-p384`.
  - kittygen: key type **ML-DSA**. kittygen-cli: `-t mldsa44-ed25519`,
    `-t mldsa87-p384`. Import from and export to OpenSSH's format.
  - Login: the terminal, klink, kscp and ksftp.
  - .ppk header: `PuTTY-User-Key-File-3: ssh-mldsa44-ed25519-v1@kapper.net`.
    PuTTY has no format for these keys. It refuses such a file instead of
    misreading it.
  - ML-DSA implementation: KiTTY++'s own, tested against NIST's test
    vectors and OpenSSH: [docs/MLDSA.md](docs/MLDSA.md).
- **ML-DSA host keys** (Connection > SSH > Host keys), three new entries:
  - **ML-DSA-44 + Ed25519** and **ML-DSA-87 + ECDSA P-384**: after RSA,
    above the "warn below here" entry, as in OpenSSH 10.6.
  - **ML-DSA-44 + Ed25519 (OpenSSH 10.4/10.5)**: the name of those two
    releases for the same signature, after the other two entries.
  - Saved sessions get the entries at the same places. A server with a
    stored classical host key keeps using that key. A server with only an
    ML-DSA host key connects after the new-key prompt.
  - `klink -scan -t mldsa44-ed25519` and the Host Keys panel list such
    keys.
- **Certificates for ML-DSA and Ed448 keys**: host certificates, user
  certificates and CA keys.
  - ML-DSA: `ssh-mldsa44-ed25519-cert` and `ssh-mldsa87-p384-cert`
    (OpenSSH 10.6 names). Host certificates and CA keys of OpenSSH 10.4 and
    10.5 (`ssh-mldsa44-ed25519-cert-v01@openssh.com`,
    `ssh-mldsa44-ed25519@openssh.com`), probably kept by long-term-support
    releases of some distributions.
  - Ed448 (`ssh-ed448`, RFC 8709, not in OpenSSH): both certificate names
    accepted, `ssh-ed448-cert` (IETF draft draft-ietf-sshm-cert,
    CycloneSSH) and `ssh-ed448-cert-v01@openssh.com` (AsyncSSH, Python).
    Tested against AsyncSSH.
  - .ppk header of a certified ML-DSA key:
    `PuTTY-User-Key-File-3: ssh-mldsa44-ed25519-cert-v1@kapper.net` (reason
    as above). [docs/SSH-CERTIFICATES.md](docs/SSH-CERTIFICATES.md).
- **FIDO security keys on NIST P-384** (`sk-ecdsa-sha2-nistp384@openssh.com`):
  kittygen type **FIDO**, **NIST p384**. kittygen-cli `-t ecdsa384-sk`.
  kageant holds the key and signs through the device. Requirements: a
  device with ES384, a server with an OpenSSH later than 10.6p2 (10.6p2,
  the current release, refuses the key). kittygen-cli also accepts
  `-t ecdsa256-sk` as an alias of `-t ecdsa-sk`.
  Check your FIDO key firmware if ES384 is supported!
- **Certificates of FIDO security keys** (user certificates):
  `sk-ssh-ed25519-cert-v01@openssh.com`,
  `sk-ecdsa-sha2-nistp256-cert-v01@openssh.com`,
  `sk-ecdsa-sha2-nistp384-cert-v01@openssh.com`. `ssh-add` adds the
  certificate with the key. kittygen (Key > Add certificate to key) and
  kittygen-cli (`--certificate`) add it to a .ppk file, which kageant
  loads. kageant signs through the device. Login:
  kitty.exe, klink, kscp and ksftp. [docs/FIDO-KEYS.md](docs/FIDO-KEYS.md).
- **kageant Key List: column Re-encrypt in**: the time left until an
  unlocked key re-encrypts ("Re-encrypt keys after idle", a key's own
  value), counting down each second. "after use": the key re-encrypts after
  its next signature. Empty: the key is encrypted or has no idle time.
- **Host key migration from weak stored keys**: the store holds only keys of
  weak types (no algorithm of the key type above the "warn below here" entry),
  the server also offers a type above the line. One connection: key exchange
  with the stored types only, the server's key equal to the stored key, login,
  one key exchange per further stored type the server lists (each key compared
  with the store), then one key exchange per type above the line the server
  lists stores its key (as "Cache new host key type") and every stored key of a
  weak type is removed. Any mismatch: the connection ends, nothing stored,
  nothing removed. kitty.exe: message box "Migrate host key"
  (`weakcrypto=refuse`, with `prompt` before the weak cached host key
  confirmation), Yes restarts the session for the migration. klink, kscp, ksftp
  under `refuse`: notice "Host key migration with the stored key: option
  -migrate-hostkey". `-migrate-hostkey` (klink, kscp, ksftp, also with
  `-batch`): the migration without a question. Off: Application > Security >
  Host Keys > Settings, "Host key migration from weak stored keys"
  (`hostkeymigration`, also a Group Policy). `weakcrypto=refuse` from an
  enforced Group Policy behaves as the user setting.
- **Pinned host key migration** (Connection > SSH > Host keys, "Host keys
  or fingerprints to accept"): a saved session whose pins of known type are
  all below the "warn below here" entry (a full key, or a fingerprint of a
  stored key). kitty.exe: message box "Migrate pinned host key", Yes restarts
  the session as the migration connection. klink, kscp, ksftp:
  `-migrate-hostkey` with `-load <session>`. The server's keys are checked
  against the pins, then the saved session pins the server's keys above the
  line, its pins below the line are removed. Pins of unknown type (a
  fingerprint without a stored key) stay. The host key store is not changed.
  Pins from `-hostkey`, a session without a saved file, `hostkeymigration=no`:
  the line "Pinned host key type <type>: below "warn below here". Change:
  Connection > SSH > Host keys, Host keys or fingerprints to accept.". Was: no
  host key migration for pinned keys.
- **Host key rows** (Connection > SSH > Host keys): "Host keys or
  fingerprints to accept" shows each entry as
  "<key type>  SHA256:<fingerprint>". A fingerprint entry: the type of the
  stored key it matches, else "type unknown". "(not stored)" after the key
  type: no stored key matches. The saved session keeps the entry as
  entered. "This host's keys": one row per stored key, "(pinned)" after the
  key type of a key an entry of the session matches. Both lists share the
  free height of the panel in a taller configuration window: each gets the
  rows it needs up to an equal share, the rest goes to the other list, 2
  rows each at least. Was: the entry as entered, 2 rows. "This host's
  keys": one line with the stored key types.
- **Algorithm baseline** (Application > Security > Algorithms):
  "Apply the algorithm baseline to all sessions" (`cryptobaseline`,
  default `no`) with four lists Cipher, MAC, Key exchange and Host key
  (`baselinecipher`, `baselinemac`, `baselinekex`, `baselinehostkey`,
  default KiTTY++'s default lists) and "Reset to KiTTY++ defaults". On:
  in every session an algorithm below the baseline's "warn below here" entry is
  below the session's "warn below here" entry, in saved sessions too. It cannot
  move above the line. The order above the line stays the session's. Saved
  session files are not changed. All five are also Group Policies.

### Changed

- **Self-start check**: kitty.exe starting kitty.exe (launcher, New Session,
  Duplicate Session, `-cfgpanel`, configuration box restart, starts as
  administrator, Break helper of a Local session) and kageant.exe starting
  kageant.exe as administrator (Settings > Clients, Settings > Forwarding).
  File at the program path: the running file or a file signed by the
  publisher. Other file, or file open for writing by another program: no
  start, Windows Event Log 900 with check `self-start`. Break refused:
  notable line in the Terminal Window's Event Log. kageant: message box
  "Nothing changed: elevated start refused by the self-start check (event
  900)". Windows XP: an updated file starts after a restart of the running
  program. Was: the file at the program path started unchecked.
- **kageant: one rule for kitty.exe and kittygen.exe next to it** (tray
  session launch, Key List "New key"). Not signed by the publisher of a
  signed kageant: refused, message box without "start anyway". Was:
  kittygen.exe a warning with "start anyway". Another version only (an
  update of one of the two, a portable copy mixed with an installed one):
  a warning, default No. Was: a tray session launch refused. Test builds
  are unsigned: the version check only.
- **kageant: known_hosts keys on a `@revoked` line never taken**
  (destination rules with "Read the OpenSSH known_hosts file" on): a key on
  a `@revoked` line is left out for every host, plain entries and
  `@cert-authority` entries alike. Each key left out: agent log event 142
  `knownhosts-revoked` (Warning) with the host, the fingerprint and the
  file. Was: `@revoked` lines skipped, the same key on a plain line for the
  host taken.
- **Agent connections: limits** (the terminal, klink, kscp, ksftp,
  kageant): at most 1024 agent channels a server opens per process
  (`auth-agent@openssh.com`, `agent-connect`). kageant: at most 4096 open
  connections from all clients, the packet buffer sized by the message.
  Above a limit: connection or channel refused, one Event Log line per run
  of refusals. Was: no limits, 256 KB per kageant connection.
- **Overlays drawn with ClearType** (program status, context breadcrumb,
  switch notice): text with ClearType natural quality. Was: grey edges,
  soft at 100 % scaling. ClearType off in Windows: grey smoothing.

- **`weakcrypto=refuse`: entries below the "warn below here" entry not
  offered** (Application > Security > Algorithms, Group Policy): kex, host key,
  cipher and MAC entries below the line are left out of the offer. The server
  uses a common entry above the line. Was: offered, then the connection ended
  after the negotiation, also with a better common entry (a stored DSA host key
  offered first). No common entry: "Refused: no common ... above "warn below
  here"". Event Log: the entries not offered. A stored host key type left out:
  the new-host-key prompt shows it. A list with no entry above the line, or
  manual host keys only of types below it: no connection attempt. The MAC list
  also when every cipher above the line is AEAD (AES-GCM, ChaCha20-Poly1305).
  Change Settings with new lists that leave no common entry above the line:
  message box "Apply settings" before Apply.
- **`klink -scan`: key types below the "warn below here" entry marked**: a
  stored key of such a type reads "stored, below "warn below here"". `-json`:
  field `below_warning_line` (`true`/`false`) in every row. The entry: the host
  key list of the `-load` session, else Default Settings, with the algorithm
  baseline's entry. Was: "stored" only.
- **Host key type names** (Connection > SSH > Host keys, Scan/Edit,
  Application > Security > Host Keys, host key migration messages): the
  names of the session's host key list, for example "RSA", "ECDSA P-256",
  "ML-DSA-44 + Ed25519". Was: "ssh-rsa", "ecdsa-sha2-nistp256", in the
  migration messages also "rsa-sha2-512". The store, `-json`, `-hostkey`
  and the key exchange lines of the Event Log keep the protocol names.
- **Scan/Edit status** (Connection > SSH > Host keys, Scan/Edit): "stored,
  pinned", "pinned, not stored", ", weak" after the status of a key type
  with every signature below "warn below here". Was: "stored" or "new".
- **Session "Accept new host keys" under the global setting**
  (Connection > SSH > Host keys): with "Accept new host keys in every
  session" on, the checkbox is shown checked and greyed. Was: unchecked
  and changeable, without effect.
- **Configuration window: animated panel scroll**: mouse wheel and
  scroll-bar arrow or page clicks scroll the panel area over 200 ms
  (ease-out). Was: one jump per notch or click. Thumb drag, panel switch
  and resize: one jump as before. On: `[ConfigBox] animate=yes`.
  Default: off.
- **FIDO: security key only**: kageant and kittygen request a security key
  (USB, NFC, Bluetooth) from Windows. Windows skips its choice between
  security key, phone and other device and shows the PIN and touch prompt
  directly. Key creation skips the choice only with WebAuthn API version 8
  or later. Older Windows versions still show the choice there.
- **ML-KEM-1024 key exchange** (Connection > SSH > Kex): "ML-KEM / NIST
  ECDH" is split into ML-KEM-1024 / NIST P-384 (first in the list) and
  ML-KEM-768 / NIST P-256. A server with ML-KEM-1024 uses it. Current OpenSSH
  has no ML-KEM-1024 and keeps ML-KEM-768 / Curve25519. Saved sessions get the
  new entry at the top.
- **Secrets wiped after use**, cleared before the memory is released:
  - Ed25519 and Ed448: the hash of the private seed and the nonce hash, at
    every signature (all programs, kageant included).
  - OpenSSH key files: the AES key and IV derived from the passphrase.
  - kageant: the request with a key sent by `kageant file.ppk`.
  - kittygen: an SSH-1 key replaced by a new Generate.
  - kittygen-cli: the `--old-passphrase` file content.
  - kitty, klink, kscp, ksftp: the login password of a session closed
    during the password exchange, an SSH-1 key the server refused.
  - kitty.exe: the `-bundlepwfile` password after its last use.
- **ML-KEM and ML-DSA hardening**: ML-KEM decapsulation: the mask from the
  ciphertext compare is volatile, no branch on the compare result.
  ML-DSA signing and ML-KEM encryption: temporary values cleared after use.
- **kitty.ini `showforeignsessions=auto`**: the same rule as an unset key.
  Decided once, at the first start of kitty.exe. With old sessions present,
  the answer is stored: the old sessions stay listed after the first session
  of KiTTY++'s own. Was: decided again at every start, the old sessions
  hidden after the first session of KiTTY++'s own.
- **Default order of ciphers, ECDH and host keys**: stronger before weaker,
  as OpenSSH's development version.
  - Ciphers, new sessions: AES-GCM (256-bit first), AES-CTR, ChaCha20. Was:
    AES-CTR, ChaCha20, AES-GCM.
  - ECDH key exchange: one entry per curve, as OpenSSH lists them.
    Order: Curve448, P-384, P-521, Curve25519, P-256. Was: one entry ECDH,
    Curve448, Curve25519, P-256, P-384, P-521. `KEX` words: `ecdh`
    (Curve448 only), `ecdh-p384`, `ecdh-p521`, `ecdh-curve25519`,
    `ecdh-p256`. A saved session gets the four new words directly after
    `ecdh`.
  - Host keys, new sessions: Ed448, the three ML-DSA entries, ECDSA P-384,
    ECDSA P-521, Ed25519, ECDSA P-256, RSA (SHA-512), RSA (SHA-256). Was:
    Ed448, Ed25519, ECDSA (P-384, P-521, P-256), RSA, the three ML-DSA
    entries.
  - One host key entry per ECDSA curve and per RSA SHA-2 signature.
    `HostKey` words: `ecdsa` (P-384 only), `ecdsa-p521`, `ecdsa-p256`, `rsa`
    (`rsa-sha2-512` only), `rsa-sha256`. A saved session gets each new word
    directly after `ecdsa` or `rsa`.

  Reasons: docs/SSH-SECURITY.md, "Why this order above the line".
- **kittygen defaults**: start type ECDSA P-384 (was: EdDSA Ed25519), as in
  OpenSSH's current development version. RSA 3072 bits (was: 2048). ECDSA P-384
  (was: P-256 in the window). Key size warning below 3072 bits (was: 2048).
  DSA marked deprecated, SSH-1 insecure. Help page "Selecting the type of
  key": which type to use, which types are deprecated.
- **Strict key exchange** (Terrapin protection): the terminal, klink, kscp
  and ksftp also offer and recognise the standard names `kex-strict-c` /
  `kex-strict-s` (draft-ietf-sshm-strict-kex) next to OpenSSH's
  `kex-strict-c-v00@openssh.com` / `kex-strict-s-v00@openssh.com`. A server
  with only the standard names now gets strict key exchange instead of the
  Terrapin warning.
- **Post-quantum warning** (Connection > SSH > Kex): the three lines of
  OpenSSH 10.1 and later, with the link https://openssh.com/pq.html.
  - klink, kscp and ksftp write it without colour codes (a redirected
    standard error held the escape bytes).
  - A rekey that falls back from a post-quantum to a classical key
    exchange writes OpenSSH's one-line warning to the Terminal Window's
    Event Log only.
  - That line and the Terrapin warning line raise the badge on the
    terminal.
  - Manual, Kex panel: both warnings and every difference from OpenSSH.
- **Key exchange list in Change Settings**: Apply starts a key exchange
  immediately, as for the cipher list. Was: the new list applied at the
  next rekey only, up to an hour later.
- **Key exchange: group 14 (SHA-256) and RSA-based (2048-bit) below the
  "warn below here" entry** (Connection > SSH > Kex): "Diffie-Hellman group
  14 (2048-bit, SHA-256)", "RSA-based key exchange (2048-bit)". Strength:
  112 bits. BSI TR-02102-4 (2026-01): security level 120 bits, no 2048-bit
  method recommended. A server that offers only one of these gets the
  weak-crypto confirmation. klink, kscp and ksftp with `-batch` end the
  connection. Was: both above the line.
  - Saved sessions with the unchanged default list of an earlier release
    (PuTTY 0.68 to 0.85, KiTTY++ to 0.85.1.23): the new order.
  - A changed list keeps its order. Connection with one of the two above
    its line: Event Log line "Key exchange <name>: above the "warn below
    here" entry in this session, below it in the KiTTY++ default list".
  - All sessions, changed lists included: "Apply the algorithm baseline to
    all sessions" (Application > Security > Algorithm baseline, Group
    Policy).
- **Diffie-Hellman group exchange: the server's group checked against the
  "warn below here" entry** (Connection > SSH > Kex): a group below 3072 bits
  counts as the fixed group of its size. 2048 to 3071 bits: "Diffie-Hellman
  group 14 (2048-bit, SHA-256)". Below 2048 bits: "Diffie-Hellman group 1
  (1024-bit)". That entry below the line: weak-crypto confirmation, refused
  with `weakcrypto=refuse`, klink, kscp and ksftp with `-batch` end the
  connection. Event Log: the group size and the entry. Request to the
  server: minimum 1024 bits, preferred at least 3072 bits. Was: every group
  size accepted without a confirmation, preferred size 1024 bits with a
  128-bit cipher.
- **SHA-1 and CBC below the "warn below here" entry** (Connection > SSH > Kex,
  Host keys, Cipher): five entries held a SHA-1 or CBC algorithm next to a
  stronger one. These algorithms are now separate entries below the "warn below
  here" entry, also in saved sessions:
  - "Diffie-Hellman group exchange (SHA-1)"
  - "Diffie-Hellman group 14 (2048-bit, SHA-1)"
  - "RSA-based key exchange (1024-bit, SHA-1)"
  - "RSA (SHA-1, ssh-rsa)"
  - "AES-CBC (SSH-2 only)"

  A saved session with the stronger entry already below the line gets the
  new entry directly after it. A server that offers only such an algorithm
  gets the weak-crypto confirmation. klink, kscp and ksftp with `-batch`
  end the connection. With `weakcrypto=refuse`, a server that offers only
  such an algorithm is refused. Was: connected without a confirmation. The
  Terminal Window's Event Log shows the entry to move above the line in
  that server's session. New sessions: ML-KEM / Curve25519 first
  (as with OpenSSH), DSA and 3DES below the line.
  KNOWN-ISSUES.md: "After the update to 0.85.1.24".
- **MAC list (message authentication code, the integrity check of each
  packet)** (Connection > SSH > Cipher, "Integrity check (MAC) selection
  policy:", session key `MAC`): the HMAC algorithms in order of preference,
  with a "warn below here" entry. Not used with AES-GCM or ChaCha20-Poly1305
  (these ciphers carry their own check). Default: HMAC-SHA1-96 and HMAC-MD5
  below the line, `-etm@openssh.com` forms first, as in OpenSSH. Was: a fixed
  list, MD5 included, `-etm` forms last.
- **Agent forwarding names of RFC 9987** (the terminal, klink, kscp,
  ksftp): a server that announces `agent-forward` in its EXT_INFO (OpenSSH
  since v10.6) receives the request as `agent-req` and may open agent channels
  as `agent-connect`. Other servers receive OpenSSH's older names.
- **Remember window position and size** (Window > Appearance > Position):
  new checkbox label. The setting always stored the size in columns x rows
  too. Refs hknet/KiTTY#99
- **Trusted Agents** (Application > Security):
  - An entry trusted by its SHA-256 shows its program. Trust this agent...
    and kageant's Trust... store the program path as the registry value
    name (`agent: C:\Program Files\GnuPG\bin\gpg-agent.exe`).
  - The line under the list shows path and full hash of the selected
    entry. Entries stored by older versions show "unknown file".
  - Group Policy list "Trusted agents and pipe clients": each entry has a name
    chosen by the administrator. [docs/GROUP-POLICY.md, "Trusted
    agents"](docs/GROUP-POLICY.md#trusted-agents).
- **.ppk passphrase protection** (kittygen, kittygen-cli): Argon2id with
  64 MiB of memory and about 500 ms (was: 8 MiB, about 100 ms). 64 MiB is
  the second recommended setting of RFC 9106. The first (2 GiB) cannot be
  allocated in a 32-bit process and costs 2 GiB at each key unlock.
  - Limit for 32-bit KiTTY++ programs: 1048576 KiB (1 GiB). Above it, the
    32-bit kittygen and kittygen-cli refuse to save. The 64-bit kittygen
    shows a Yes/No confirmation first. The 64-bit kittygen-cli saves with a
    warning.
    Was: the 32-bit programs stopped with "Out of memory", kittygen-cli
    left a broken key file.
  - Each passphrase guess on a stolen file costs about 40 times as much.
    Saving takes about 2 s.
  - Existing files keep their parameters. PuTTY reads the new files.
  - Keys protected by Windows Hello keep 8 MiB and about 100 ms: their
    passphrase is a random secret.
  - Slow machines: lower the values in kittygen, **Key > Parameters for
    saving key files...**.
- **Master password**: key derivation with Argon2id at 64 MiB of memory and
  about 500 ms (was: 8 MiB, 13 passes). Every stored value carries its cost
  (`MPW2:`, 25-byte tag).
  - A portable store of an older version is migrated when the
    configuration window or the launcher prompts for the master password
    at start: its passwords are written again at the new cost.
  - The old salt stays (`Security\MasterPwSaltV1`) for passwords in a
    backup.
  - KiTTY++ 0.85.1.23 and older report a wrong master password for a
    migrated store and change nothing in it.
  - `.ktx` exports keep the old cost. Export again to raise it.
- **DSA host certificates refused by default**: kitty.exe, klink, kscp,
  ksftp and kageant's destination rules accept a DSA host certificate
  (`ssh-dss-cert-v01@openssh.com`, SHA-1, 1024 bits) only from a CA record
  with **Accept DSA host certificates (ssh-dss-cert, SHA-1)** enabled
  (draft-ietf-sshm-cert, section 6). Default: off, also for existing CA
  records. With the setting off, the clients do not offer the type. A
  server with a plain DSA host key is verified by that key. The same setting
  applies to a host certificate of any type signed by a DSA CA key.

### Fixed

- **kageant: restricted keys after a failed session-bind**: a connection
  with a failed `session-bind` gets no signature from a key restricted to
  destinations for the rest of the connection, also after a later binding
  that succeeds. A session id of 0 or more than 64 bytes: binding refused.
  Was: a failed binding after a successful one left the earlier binding in
  use.
- **Old RSA host key value** (registry store, the value under the bare host
  name): converted only in its valid form, two groups of hex digits, each a
  non-zero multiple of 4 long. Was: a malformed value read up to 4 bytes
  before or 3 bytes past the value. A malformed value: not converted, the
  host counts as unknown.
- **Command-line import: a "this PC only" bundle of another account refused**
  (`kitty.exe -importdir`): a bundle exported with "this PC only" protection
  by another Windows account or on another PC: nothing imported, the message
  of the Import button, exit code 1. Was: its sessions imported with empty
  passwords, exit code 0.
- **Named Proxies: a new name typed without a message box**: in the Name box
  of Application > Named Proxies a name not in the list starts a new
  definition. The fields stay for Save. Was: each typed character put up
  "Proxy definition '<name>' not loaded, fields unchanged" (error 2).
- **Proxy chain: at most 100 links, refused within about 1 s**
  (`[KiTTY] proxychainmax`): a value over 100 in kitty.ini counts as 100, the
  maximum of the settings panel. Each proxy diagnostic line of a link reaches
  the first connection once. The error message carries "unable to open SSH
  proxy connection:" once. Was: any value accepted. `2147483647` voided the
  limit for a proxy setup that leads back into itself. Each diagnostic line
  went up twice per link, also at the default of "Print proxy diagnostics in
  the terminal window": limit 20 took 21 s to the refusal, limit 100 no
  refusal within 90 s. The error message box repeated the prefix once per
  link.
- **kitty.ini clean-up at start: a concurrent write kept**: kitty.ini
  changed by another program (kageant, kittygen, a running kitty.exe)
  between the read and the swap: no merge this time, its `.bak` file
  removed, the next start merges. Was: the merged file written over that
  change.
- **kitty.ini clean-up at start: files over 1 MB skipped**: no merge of
  duplicate sections or keys. The first occurrence of a key counts, as
  Windows reads the file. Was: every start merged the file, each key line
  compared with every later one.
- **kitty.ini clean-up at start: read-only files untouched** (`[KiTTY]
  readonly`): no merge of duplicate sections or keys when read-only is on by
  Group Policy, by the registry or by the first `readonly` line (quotes
  dropped). Was: only the last `readonly` line counted. `readonly=yes`
  followed by `readonly=no` was rewritten to `readonly=no`.
- **Registry backup cleanup: KiTTY++ backups only** (`[KiTTY] sav`,
  `savbackupcount`): deleted only `<name>-YYYYMMDD-HHMMSS<extension>` files
  with a key of the hive in use. Was: every `<name>-*<extension>` beside
  the `sav=` file without a registry key line deleted, for example
  `report-*.docx` with `sav=...\report.docx`. Also: backups of the retired
  encrypted format no longer deleted.
- **kitty.ini: no new lines from a line break in a value** (savemode=dir):
  a section, key or value with CR or LF: not written, the kitty.ini write
  error message box. Session folder name with a control character: no
  folder, the session listed without one. Was: a session file with
  `Folder=a%0D%0AWinSCPPath=...` wrote its own kitty.ini keys or sections at
  the next folder action in the configuration window.
- **WinSCP and FileZilla: helper signature check, remembered by signer**
  (`WinSCPPath`, `FileZillaPath`): first start of a signed program:
  confirmation message box with the file and its signer. Yes: the signer
  remembered for this path (`[TrustedHelpers]`, `signer:<name>`). An update
  at the same path with a valid signature of the same signer: started
  without a confirmation. Unsigned program: confirmation, remembered by
  SHA-256. Broken signature: refused. Was: any program at that path started
  without a check, with the session's login and password (pipe or file).
- **Anti-idle string and auto-command: typed as text only** (Connection >
  Anti-idle string, `[KiTTY] antiidle`, Connection > Login > Auto-command
  after login, the lines of Type text file): the path of a local file is typed as text.
  Was: the content of that file typed into the session, the anti-idle string
  at each interval, for example a private key from a prepared session. Also:
  a text starting with `C:\` typed as it is. Was: dropped without a notice.
- **Backup file with a key outside the KiTTY++ hive: refused** (`kitty.sav`,
  `[KiTTY] sav`, savemode=file start, first-run restore, `/loadreg`): no
  key imported, the reason in the error message, Windows Event Log record
  908 `backup-refused`. Was: every key of the file imported, any key under
  `HKEY_CURRENT_USER` (for example `...\Run`) writable through a prepared
  file.
- **"Print dynamic ports in window title" without effect** (Connection >
  SSH > Tunnels, `SSHTunnelInTitle`): the title shows the listening ports
  of the dynamic (SOCKS) forwardings, `(SOCKS: 1080)`. Was: the setting was
  stored, nothing read it.
- **Tunnels panel: forwarded-ports list 3 rows in any window height**: the
  panel's free height goes into the list, 3 rows at least.
- **Lists that fill their panel: gap under the list** (11 panels, among
  them Session, Connection > SSH > Kex, Application > Security > Trusted
  Agents): the list ends at the controls below it. The last row can show
  in part. Was: list height rounded down to whole rows, a gap of up to one
  row (17 px at 100%, 34 px at 200%).
- **Application > Security > Algorithms: Cipher, Kex and Host key lists 6
  rows in any window height**: the panel's free height goes into the three
  lists in equal parts. MAC list: 6 rows.
- **Enter in the session list ran Start while Open was the default button**
  (hknet/KiTTY#101): Enter in the session list or in the name field above it
  started the session in a new window. The configuration window stayed open.
  Fix: Enter follows Application > Config Window > Session Panel, "Double-click
  a session to". Default button: Open (`dblclick=open`, default) or Start
  (`dblclick=start`). Also: Start button access key Alt+A. About button:
  no access key. Was: Alt+A for About, none for Start. Alt+O and
  Alt+A: same as a click on the button. Was: Alt+O ran the Enter handling
  (search text: match loaded only, otherwise a new window).
- **Open or Start on another panel launched the row selected in the session
  list** (hknet/KiTTY#102): a session selected in the list, then a switch to
  another panel. Open or Start launched the selected session, not the loaded
  session shown on the panels. Fix: the selected row counts only while the
  Session panel is on screen. Also: Enter in the name field above the list
  launches the selected row the field shows. Was: the loaded session.
- **Configuration window: Alt+O and Alt+A without effect about 10 s after
  opening**: all panels built in the background, about 1300 hidden controls
  in one window. Windows' access key search failed with a beep. Fix: one
  container window per panel, hidden while the panel is not on screen.
- **Configuration window: access keys on every panel**: Alt+letter on
  602 of 639 controls. Was: 210, none on most KiTTY++ panels. Letters:
  one table for every control, kitty/kitty_config_accels.h. Rule for a
  new letter: first letter of a word in the label, otherwise any letter
  of the label, never twice on one panel. Reserved on every panel: O
  (Open), A (Start), H (Help), C (Cancel in a session). Also: Session >
  Logging, "None": Alt+N. Was: no access key (letter T, not in the
  label).
- **Manual host key of a type offered later refused the login**
  (Connection > SSH > Host keys, "Host keys or fingerprints to accept",
  `-hostkey`): the offer to the server ignored the manual list. The server
  then presented a key of another type. Login refused: "Host key not in
  manually configured list". Fix: the types of the manual host keys come
  first in the offer, in the session's host key order. A full key carries
  its type. A fingerprint takes the type of the stored key it matches.
- **Host certificate from a CA key below the warning line**
  (`weakcrypto=refuse`): a trusted CA's key type was not checked against the
  session's Host keys list. Fix: CA key type below the "warn below here"
  entry: certificate rejected, Terminal Window's Event Log "CA key type
  <type> below the "warn below here" entry (weakcrypto=refuse)". An RSA CA
  key counts as RSA (SHA-2). SHA-1 signatures: the CA's own setting.
- **Connection > SSH > Kex and TTY**: the lists "Algorithm selection
  policy" and "Terminal modes to send" take the panel's free height in a
  taller configuration window, 6 and 8 rows at least. Was: 6 and 8 rows.
- **Host keys > Verify with a stored host name containing a space**
  (Application > Security > Host Keys): the host name reached klink's
  command line without quotes. The rest of the name became klink options.
  Fix: a host name with a space, a quote or a leading "-" is not passed to
  klink. Status: "bad host name".
- **FIDO key file without kageant**: kitty.exe, klink, kscp and ksftp sent
  an empty signature for a FIDO key file (.ppk of an sk type). The server
  refused the key without a reason. Fix: such a key file is skipped. The
  Terminal Window's Event Log shows "Cannot sign with this private key"
  with the reason. FIDO key files sign through kageant.
- **Host key update removed a stored key the server still offered**
  (since 0.85.1.20): a stored key of a type below the session's "warn below
  here" entry, or a DSA key, was not taken from the server's list. The update
  then removed it as "no longer offered". Fix: such a key stays stored. An
  update that does not run (`updatehostkeys=no`, `readonly=yes`, a manual host
  key, Connect Once, a certificate) logs its reason in the Terminal Window's
  Event Log.
- **Font size reset** (Ctrl+Num 0, `[Shortcuts] fontreset`): the terminal
  window crashed. Fix: the reset restores the font size from before the
  first Font Up or Font Down. New menu item: Window > Font Reset.
  Refs hknet/KiTTY#98
- **Trusted Agents** (Application > Security): Remove... with several
  entries selected removed nothing ("Select an entry first."). Fix: it
  removes every selected entry after one Windows prompt.
- **Session panel with Serial selected** (since 0.85.1.21): on Windows 11
  build 26300 the Serial line and Speed lists were taller than the Host
  Name and Port fields they replace. Fix: same height as those fields.
- **Notification title** (tray balloons, toasts on Windows 11): without a
  KiTTY++ Start-menu shortcut (for example a copied kitty.exe), Windows
  showed the bare app ID kappernet.KiTTY as the title. Fix: in registry
  mode kitty.exe registers the display name "kapper.net KiTTY++". The
  uninstaller removes it.
- **FIDO security key with an application other than "ssh:"** (kitty.exe,
  klink, kscp, ksftp, kageant, kittygen, kittygen-cli): a key file (.ppk or
  OpenSSH format) or a key added to kageant with a web site's application
  string loaded and signed. Such a signature is valid as a WebAuthn
  assertion for that web site. Fix: such a key is refused.
- **Key file of an unknown key type** (kitty.exe, klink, kscp, ksftp,
  kageant, kittygen, kittygen-cli): error "file format error". Fix: error
  "unknown key type: <type>", the type as printable ASCII, at most 64
  characters.
- **Host key after "Cache new host key type"** (window menu > Special
  Command > Cache new host key type): every later rekey in the same
  connection stored the server's key without comparison. Fix: one rekey
  stores the key of the new type. Later rekeys compare the key with the
  stored one. Different key: connection aborted, "Host key was different".

## 0.85.1.23-beta — 2026-11-30

### New

- **Trusted Agents** (Application > Security > Trusted Agents): a list of
  SSH agents from other vendors that the terminal, klink, kscp and ksftp
  accept without the warning "SSH agent not verified". An entry identifies
  a signed program by the signer and the issuing CA of its Authenticode
  signature and the OriginalFilename of its version resource, an unsigned
  program by its SHA-256. **Trust this agent...** adds the agent that
  answers at that moment, for all users of the PC (administrator rights).
  Group Policy sets the list in the subkey `TrustedAgents` of the policy
  key. For a trusted agent the terminal writes Event Log record 228 (the
  console tools: 328) instead of the warning. A click on the warning opens
  this panel. Refs hknet/KiTTY#28
- **kageant pipe clients** (kageant Settings > Clients, **Pipe clients:**
  "KiTTY++ programs and trusted programs only", default "All programs"):
  kageant serves on its pipes only KiTTY++'s own programs and the programs
  on the trusted list with the role `client`. Any other program is refused
  before its first request. The page lists the programs refused since
  kageant started; **Trust...** adds the selected one to the trusted list.
  The setting `pipeclients` and the list are stored in the machine key or a
  policy key (administrator rights). Each refusal writes Event Log record
  163 and shows a notice once per program and run. Windows XP does not
  report the program of a pipe client: there the setting is not offered
  and kageant serves every program. Group Policy template revision 1.1 adds
  the policy "Serve only KiTTY++ programs and trusted programs" and the
  list "Trusted agents and pipe clients". Refs hknet/KiTTY#29
- **Busy agent pipe** (Application > Security, group SSH key
  authentication, **Busy agent pipe: wait up to, in seconds (0 = no
  wait)**, `[KiTTY] agentpipewait`, default 5): when every instance of the
  SSH agent's pipe is taken, the terminal, klink, kscp and ksftp wait up to
  that time for one, then fail the request with "SSH agent pipe busy: no
  answer within N s" in the Terminal Window's Event Log (the window shows
  it) or on standard error. A login waits once: after that it sends the
  agent no further request. A request to an agent with a pipe no longer
  falls back to window messages. Those are used only where no pipe
  exists (Pageant before 0.75). The Group Policy template has the setting
  as "Busy agent pipe: maximum wait (seconds)".
- **Clipboard reads: Allow** (Window > Copy & Paste > Remote clipboard,
  reads, `OSC52ClipboardRead=2`):
  the clipboard is sent without a dialog, for sessions whose programs the
  user trusts, such as a local WSL shell. "Only while the terminal window
  has focus" and the read limits still apply. A note on the panel states
  the risk: once the terminal window has the focus, a program in it reads
  whatever the clipboard holds. Ask stays the recommendation, Deny the
  default. Releases before this one read a session saved with Allow as Deny.

### Changed

- `kitty++.icl`, the session icons, holds only its icons and version
  information now, without start-up code. It is signed like the programs.
  Several virus scanners flagged the unsigned file of 0.85.1.22-beta.
- The checkbox "Only while this window has focus" (Remote clipboard) reads
  "Only while the terminal window has focus".
- The Application panels no longer end with the line "Settings here are
  saved as you change them." When the configuration window was made taller
  by dragging its bottom edge, the line moved with the edge and was not
  drawn again, which left an empty frame above the buttons.

### Fixed

- **Remember window position** (Window > Appearance): on a monitor with
  another scale setting than the main monitor, the window opened too high
  and too far left. It could also open with fewer rows. A window at a
  screen edge, for example snapped to the left half, opened a few pixels
  away from that edge. **Open the window at a fixed position** and
  `-xpos`/`-ypos` ignored a negative Top or Left. A monitor left of or
  above the main monitor has negative coordinates. Refs hknet/KiTTY#97
- A Local session window closed without a trace when its program ended
  with an error, for example when WSL was stopped under it: "Only on clean
  exit" counted any exit code as clean. For a Local session it now closes
  only on exit code 0. Any other code leaves the window open with "Process
  exited with code N" in the terminal and in the Terminal Window's Event Log.
- kageant: a program that connected to one of its pipes and closed the
  connection at once could stop kageant listening on that pipe. Every
  later client then waited for a free pipe instance and ssh-add did not
  return. The terminal's pipe for a shared SSH connection uses the same
  code and is fixed as well.
- kageant answered no request, on its pipe or by window messages, while
  one of its windows with a loop of its own was open: the settings, a
  message box, a file dialog, the tray menu. A terminal that sent its
  request by window message stopped until that window was closed. kageant
  now answers while such a window is open.
- The folder list beside **New folder** on the Session panel is sorted by
  name regardless of case, each subfolder right under its parent. It
  listed the folders in the order they were made.
- When KiTTY++ could not create its sessions folder or kitty.ini, the box
  read "Unable to create sessions directory !" or "Unable to create
  configuration file !", with no path and no reason. Both boxes now show
  the path and the Windows error.
- A setting or session that could not be saved always got the hint
  "Another program may have the file open.", also when the user had no
  write rights. The hint now follows the error: "This user may not write
  to the file or its folder." or "Another program has the file open."

## 0.85.1.22-beta — 2026-11-25

### New

- kageant can serve the Windows OpenSSH agent pipe beside its own pipe(s)
  (Settings > Agent, `[Agent] opensshpipe`, off by default): ssh.exe,
  ssh-add and KeePassXC's "Use OpenSSH" reach kageant with nothing else
  set. When the Windows service OpenSSH Authentication Agent holds the
  pipe, kageant's service box stops it, disables it when kageant starts at
  login, or turns it back on, with Windows' administrator prompt, or shows
  the commands to copy. kageant also serves an additional named pipe of a
  fixed name (`[Agent] extrapipe`) and can set SSH_AUTH_SOCK of the Windows
  user to it (`[Agent] setsshauthsock`). Programs started afterwards use it.
  Refs hknet/KiTTY#29
- Session icons: with **Show session icons in KiTTY++** on Application >
  KiTTY++ Settings > Appearance (off by default) the launcher's session menu,
  Manage Sessions and the Session panel's list show each session's icon in
  front of its name, the default icon when the session sets none.
  In dark mode a file `<name>.dark.ico` beside the session's icon file is
  shown instead, when it exists. In Manage Sessions the pin of a session
  with a place of its own then follows its name, as in the folder tree
  (hknet/KiTTY#62).
- The Terminal Window's Event Log shows when a program in the terminal takes
  the mouse and when the mouse comes back, with the sequence or event that
  did it (hknet/KiTTY#93).
- Group Policy: the settings store, the hardening options and kageant's
  agent settings can be managed for a computer or a user under
  `Software\Policies\kapper.net\KiTTY++`, with the Administrative Template
  `windows/policy/kittypp.admx` and its en-US language file. A mandatory
  policy greys out its control in the configuration window and in kageant
  with "Set by your administrator". The category "KiTTY++ - Default
  Settings (users can override)" holds the same settings as recommended
  policies: a user's own value takes precedence over them, the built-in
  default comes last. Deployment (the editors, a domain, Intune, `reg add`):
  [docs/GROUP-POLICY.md](docs/GROUP-POLICY.md). The template is a separate
  download next to the installers, `kittypp-policy-templates-<version>.zip`.

- A Direct2D window can redraw its picture again after a display change
  (Application > KiTTY++ Settings > Terminal > Renderer, group Bugs,
  `[KiTTY] d2ddisplayrepair`, off by default). On some (few) systems the
  compositor keeps the picture up and left of its place after the display
  woke or changed mode (seen on Windows 10 with Intel HD 530 graphics). The
  window can move one pixel and back, get one pixel wider and back, or hide
  and show without Windows' animation, right after each display mode or
  work area change. Each repair writes a line to the Terminal Window's Event
  Log. Refs hknet/KiTTY#88

- Renderer "Direct2D composition (new)" (Application > KiTTY++ Settings >
  Terminal > Renderer, `[KiTTY] renderer=d2dcomp`): Direct2D draws as
  before, but the window has no redirection surface and shows its picture
  through a composition visual of its own, for a system whose compositor
  places the Direct2D picture wrong. The window draws its own scroll bar,
  light or dark with the Appearance, with the failed-command and search
  marks inside it. If the composition mode cannot be used, the window uses
  Direct2D, with a line in the Terminal Window's Event Log. Refs
  hknet/KiTTY#88
  
- Application > Security: the group Hardening with **Restrict access to
  KiTTY++ processes (restrictacl)**. **Lock for all users...** or
  `kitty.exe -machinelock restrictacl=yes` sets it for all users of the
  computer, with administrator rights. `[Print]` and `[FontFallback]` have
  registry subkeys of their own, so the registry store and the Group Policy
  template hold them too.

### Changed

- The SSH agent check (`[KiTTY] verifyagent`) runs before the first
  request leaves, on the named pipe and through the old Pageant window message.
  It runs again for each other program that answers later (agent forwarding
  included). It also warns when it cannot check the program that answers.
  klink, kscp and ksftp check the same and report one line on standard error.
  On Windows XP the integrity stamp of the release decides, as XP cannot
  verify the Authenticode signature. Refs hknet/KiTTY#29
- A new folder store (its session folder created at the first start of
  `kitty_portable.exe`) gets `.ktx` as session file extension. It gets `.khk`
  as host-key file extension when its host-key folder holds no file yet.
  An existing store gets both keys empty (none) without a file renamed. From
  then on kitty.ini alone decides (hknet/KiTTY#56).
- New icons for every program of the suite: one blue tile with two
  computers and the green `++`, a badge for Manage Sessions, Quick
  Connect, kageant, kittygen, kscp/ksftp and the lost connection. kageant's
  tray icon comes in one form for a light and one for a dark taskbar.
  16 to 24 px are drawn pixel by pixel.
- The numbered session icons (Window > Title & Icon) are drawn anew and
  come in `kitty++.icl` beside `kitty.exe`: symbols on coloured tiles,
  drawn from Microsoft's Fluent UI System Icons (MIT). The classic
  characters of old KiTTY are gone: a session set to 2, 10-19, 21-35
  or 39 shows a new picture (server, database, cloud, firewall, console,
  git and more). The other numbers keep their meaning: computers in their
  colours, the warning sign, the balls, the printer and the digits. 51
  and 52 are two earlier designs of the program icon.
  Without `kitty++.icl` a numbered icon shows the default icon. Classic
  KiTTY's `kitty.dll` no longer loads by itself: `iconfile` in `kitty.ini`
  set to its full path takes its icons. Renaming `kitty.dll` to
  `kitty++.icl` works too, until an update replaces it. An icon library is
  read as data: no code of it runs.
- Window > Title & Icon: **Choose...** beside the icon number shows the
  icons with their numbers. The external icon file also takes an icon
  library (`.dll`, `.icl`, `.exe`): the number picks the icon in it.
  **Choose...** then shows that file's available icons.

- FEATURES.md lists what the pseudo-console (ConPTY) of a Local session
  does to images and titles, measured: iTerm2 inline images pass, Sixel,
  kitty graphics and far2l's extensions are dropped, OSC 1 and OSC 2 arrive
  as OSC 0. For far2l: SSH into the WSL distribution while it is kept
  running, or `far2l --tty --nodetect=f` in a Local session.
- The Terminal Window's Event Log shows the time of each line with
  milliseconds, so the lines of one second keep apart.
- A blinking cursor costs far less CPU. With Direct2D the cursor blinks, plain
  or eased, on a layer of its own that Windows animates: an idle window
  draws no frames for it (Ease blinking took 23 ms of CPU a second). With
  GDI, Ease blinking takes 15 steps a second instead of 30 and redraws only
  the cursor's cell. Plain blinking text redraws only the rows that show it.
- Find bar: a capital letter typed ticks the **Case sensitive** box. Taking
  the last capital out unticks it again, unless you ticked it yourself.
  Unticked, the search ignores the case also for a text with capitals
  (hknet/KiTTY#76).
- Manage Sessions has no buttons along its foot any more. Its actions are
  on the right-click menus: F2 renames and Del deletes the selected folder
  or sessions as in Explorer, Esc closes the window. **Edit...** on the
  session menu loads a session into the configuration window it was opened
  from. **Tag Editor...** shows the tag pane, the window widens by it and
  remembers it. The tree's top row reads **Folder root**. Arrange moved to
  Application > Migration as **Session Folder Alignment...**. The folder
  tree looks like the configuration window's, in dark mode too. The pin of
  a folder with a place of its own stands after its name, in a quieter red
  in dark mode. The window remembers which folders are open. Its session
  lists keep the configuration window's selection colour, also while the
  window is not in front.
- A change made in Manage Sessions or in a configuration window shows at
  once in the configuration windows and Manage Sessions of every other
  running KiTTY++, as it already did in the launcher.
- kageant's lockdown checkbox is gone: it did no more than "Block keys
  added by client programs" and "Block key removal by client programs" on
  Settings > Security. A stored `lockdownmode=yes` turns both on once at
  kageant's start. While the tray's "Lock agent" holds, the Key List's
  title shows "(LOCKED)".

- The renderer, "Direct2D: use GDI font selection" and the frame pacing
  moved from Application > KiTTY++ Settings > Terminal to its new leaf
  Renderer.
- The confirmation before a paste longer than `pastesize` now has Yes as
  its default button: Enter alone pastes.
- Storage & Backup: **Comment out defaults** shows a Yes/No question first,
  with the number of sessions it would change, No as the default
  (hknet/KiTTY#61).
- With `conf=no` KiTTY++ creates and writes no kitty.ini. A folder store
  (`savemode=dir`) is the exception: there kitty.ini holds the settings and
  is still written, only `readonly=yes` stops that. The backups follow
  `savbackupcount` alone: an installation with `conf=no` gets
  `savbackupcount=0` once.
- LICENSE holds the plain MIT text, the full credits moved to NOTICE. The
  About boxes and the file properties name KiTTY++ and its copyright holder.

### Fixed

- kageant no longer ends silently when another program (KeePass with
  KeeAgent, Pageant before 0.75) holds the Pageant window. It starts
  beside it on its own pipe and shows that program in a notice. Keys on its
  command line went to that program before. On Windows XP it shows the
  program and does not start. WinSCP, FileZilla and kscp started from
  KiTTY++ get the agent check first. Refs hknet/KiTTY#29
- Application > Config Window: ticking or clearing **Lock window size** left
  a second copy of the panel's "Settings here are saved as you change them."
  line on the screen and laid the panels out again. The box now changes its
  frame in one step.
- Moving or resizing the Terminal Window's Event Log stopped the terminal
  until the drag ended, as did moving the terminal itself in a Local
  session. The terminal now keeps showing output during the drag. The Event
  Log has the terminal's icon and remembers its place and size. It can be
  sized much smaller than before.
- A minimised terminal kept its cursor blinking, one frame a second that
  nobody saw. The blink now stops while the window is minimised.
- Scrolling the Terminal Window's Event Log stopped the terminal: while its
  scroll bar was held and for every click on an arrow or the track and
  every turn of the wheel. The terminal now keeps showing output. The Event
  Log's list moves at once, without Windows' smooth scrolling (for now).
- With `savemode=file`, KiTTY++ stopped at its start with "could not set
  your registry sessions aside" when a session name had 255 characters
  (the registry's limit). Value names of the longest length (16383
  characters) failed the same way. Both are now copied. `/copytoputty` also
  copies such sessions to PuTTY now.
- Port knocking through a proxy: a knock the proxy never answered was logged
  as failed ("Connection attempt timed out") instead of "no answer within
  5 s - next knock".
- A refused port knock or a serial port that would not open closed the
  window at once instead of showing the failure.

## 0.85.1.21-beta — 2026-11-14

### New

- kageant can now hold FIDO security keys (`sk-ssh-ed25519@openssh.com`,
  `sk-ecdsa-sha2-nistp256@openssh.com`, a YubiKey for example) that
  `ssh-add` adds. kageant also loads the key file `ssh-keygen` writes for
  such a key: through Add Key, on its command line and as a startup key,
  so the key comes back after a restart. A signature goes to the device
  through Windows (webauthn.dll, Windows 10 1903 or later). Windows
  prompts for the touch. A key created with `-O verify-required` also
  requires the PIN on each signature.
  kitty.exe, klink, kscp and ksftp log in with such a key from the agent.
  Without a device the agent refuses with the reason in its log.
- kittygen generates FIDO security keys on the device: type **FIDO**, Ed25519
  or NIST p256, optionally **PIN required (verify-required)**. Windows
  prompts for the touch and the PIN. Save private key writes a PPK.
  Conversions > Export OpenSSH key writes the file for `ssh-add` and
  OpenSSH. kittygen-cli creates these with `-t ed25519-sk` or `-t ecdsa-sk`,
  plus `--verify-required` for the PIN.
- Window > Appearance: **Ease blinking** (`BlinkEase`) fades the blinking
  cursor and blinking text out and in instead of switching plain off and on.
- Direct2D: use GDI font selection (`[KiTTY] d2dgdifont=yes`, Application >
  KiTTY++ Settings > Terminal): Direct2D draws with the font face GDI
  selects. Aligns behaviour for text with a font family that puts more than
  four weights under one legacy name. Refs hknet/KiTTY#85.
- The Terminal Window's Event Log shows the window's font at the start and
  after each font change: the font, its size, the cell, the face GDI
  selects with its weight, and under Direct2D the font file and weight it
  draws with.
- Serial lines: a **Serial** submenu in the terminal window's menu on a
  serial session. Speeds and detected COM ports with check marks. Speed-change
  applies to the open port, a port change restarts the session. **Find
  speed** listens at each speed for a second, 115200 and 9600 first and
  stops at the first one with readable data. Refs hknet/KiTTY#86.
- Connection > Serial: serial line and speed are editable drop-downs, the
  line list holds the detected ports with their descriptions. The Session
  panel shows the same two drop-downs in place of Host Name and Port while
  Serial is selected.
- Quick Connect Serial: `kitty.exe -quickconnectserial`, the launcher's
  tray menu (`[Launcher] trayquickserial=yes`) or the tray double-click.
  Serial, the first detected port, the last quick serial speed
  (`[ConfigBox] quickserialspeed`, default 9600).
- A serial setting the port refuses is reported in the Terminal Window's
  Event Log and inline of the terminal. The previous setting stays in force.
- WSL local shell support using the new Connection type **Local**
  (Session panel, Other:): a saved session starts a local program of your
  choosing through the Windows pseudo-console (ConPTY), e.g.
  `wsl.exe -d Ubuntu --cd ~`, with every setting a session has. Command
  line and start folder in place of Host Name and Port, `kitty.exe -conpty`
  and `kitty.exe -e <program line>` from the command line. Windows 10 1809
  or later. Refs hknet/KiTTY#84.

### Changed

- `kitty_pterm.exe` is no longer shipped: use a Local session.
- `kitty_tel.exe` is no longer shipped: kitty.exe does telnet
  (`kitty.exe -telnet <host>`).
- Session > Logging: log rotation follows the log file name. A new file
  starts when the name changes, at most every N seconds (**New log file
  at most every**). A name with a date only now switches at midnight. The
  "Log rotation skipped" warning at every tick is gone. A name without
  date or time switches rotation off, with one line in the Terminal
  Window's Event Log. Refs hknet/KiTTY#92.

### Fixed

- From upstream PuTTY after 0.85:
  - remote port forwarding: two crashes
  - dynamic forwarding (SOCKS): a request that arrives in pieces
  - Telnet proxy: the login in klink
  - proxy credentials kept after a pre-connect command
  - rich-text copy: combining characters take their base character's attributes
  - memory leaks in the proxy, SSH, rlogin and terminal code

## 0.85.1.20-beta — 2026-11-11

### New

- Find bar (Ctrl+Shift+F): a **Case sensitive** box right of the counter
  (Alt+C) makes the case count always. Off, the search stays smart case.
  The hint line now also shows Enter and Shift+Enter. (hknet/KiTTY#76)
- The Event Log badge: a notable line of the Terminal Window's Event Log
  shows a small badge at the top right of the terminal, "Event Log: 1 new",
  with the latest line in its tooltip. A click opens the Event Log, which
  shows notable lines in bold behind an amber bar. Routine lines never
  show. Application > KiTTY++ Settings > Appearance sets how long it stays
  (`[KiTTY] eventlognotice`: never, 5 to 60 seconds, or until the Event Log
  is opened. Default 5 seconds).
- Direct2D renderer: each device writes the graphics adapter's name, vendor
  ID and device ID to the Terminal Window's Event Log, with "software
  rendering" for WARP or another software adapter.
- Script bridge: another program hands a terminal a script over
  `WM_COPYDATA`, played by the script engine with the session's settings
  (RuTTY's AutoHotkey interface, rebuilt). At `[KiTTY] scriptbridge=prompt`
  a window of that program also gets a message each time the prompt pattern
  appears, the pattern only. Off by default and per session (Session >
  Scripting). Every refusal is in the Terminal Window's Event Log. How to
  write such a program, with examples in PowerShell and AutoHotkey v2:
  [docs/SCRIPTING.md](docs/SCRIPTING.md).
- The shortcut editor has an action for every command of the terminal
  window's menus except About, Help and Exit. New, no key by default:
  "Run script file" (`[Shortcuts] runscriptfile`), "Stop script"
  (`stopscript`), "Paste" (`paste`), "Restart session" (`reconnect`),
  "Save as new session" (`savenewsession`), "Check for updates"
  (`updatecheck`), "Terminal name" (`winname`), "Export current
  settings" (`exportsettings`), "Shortcuts on/off" (`shortcutstoggle`),
  "Hyperlinks on/off" (`hyperlinktoggle`), "Accept broadcast on/off"
  (`broadcasttoggle`), "Accept script bridge on/off"
  (`scriptbridgetoggle`), "ZModem receive", "ZModem upload" and "ZModem
  abort" (`zmodemreceive`, `zmodemupload`, `zmodemabort`). The key of
  Shortcuts on/off also works while the shortcuts are off. The menu
  shows it then. The Restart session key restarts a closed connection.
  On a live one it goes on to the server. A ZModem key
  works only while the menu offers its entry. The menus show the key of
  each after a tab, also of Type text file, Open mNotepad and Open
  mNotepad with clipboard.
- Manage Sessions: folders and sessions get a place of their own by drag
  and drop between rows. A pin marks a row with a stored place. Reset Order
  in a folder's menu forgets the places of that level. The configuration
  box, the terminal's Saved Sessions menu, the launcher and kageant show
  the same order. The folder store keeps it in a `.kittyorder` file per
  folder, a documented text format a tool can write. Manage Sessions edits
  such a file in place. The registry keeps it below `SessionOrder`.
  Migration's "Take a folder store" and the portable copy carry it.
- Folders whose names differ only in case are one folder in every list.
- Links in a session comment open with a click: the box under the session
  list underlines web addresses, `file://` links and UNC paths and opens
  them in the program Windows has registered for them. A path with blanks
  goes in double quotes or angle brackets. Enter opens the first link. The
  right-click menu copies a link or the comment in full. A long comment
  scrolls.
- Launcher: a right-click on a saved session offers Open in WinSCP and Open
  in FileZilla, each when it is installed. The same from the command line:
  `kitty.exe -load <session> -winscp` or `-filezilla`. (cyd01/KiTTY#501)
- Start FileZilla and the launcher's Open in FileZilla hand the session's
  key file to FileZilla, through a temporary site entry deleted once
  FileZilla has read it, at the latest after a minute. FileZilla prompts
  for the key's passphrase itself.
- Host keys: a server can rotate its key. Up to "Keys per type and host"
  keys of one type are stored per host and port (Application > Security >
  Host Keys > Settings, `hostkeyspertype`, 1 to 32, default 2). The host key
  update stores a proven new key beside the old one. When the server no
  longer offers the old key, it is removed. A key the limit has no room
  for is proven all the same, so the Event Log line of the limit lists
  only keys the server proved. "Keys the server proves
  (hostkeys-00)" has a third choice, "Confirm each change"
  (`updatehostkeys=ask`). kitty.exe shows a notice for each key the update
  stores. Unknown key, changed key and the changes offered share one host
  key box, with the fingerprints and First seen in its detail field. The
  Host Keys leaf has a Filter and follows the store by itself.
- klink, kscp, ksftp and kitty.exe: the jump host's host key from the
  command line. `-proxyhostkey <fp>` pins it. `-proxy-accept-new` stores
  an unknown one. A changed key always ends the connection. `-J
  [user@]host[:port]` gives one jump host. `klink -scan` goes through it
  and reports the keys of the host behind it. A refusal on the jump host
  shows its host and port.
- kageant: OpenSSH's session-bind (the Windows `ssh.exe` and every OpenSSH
  client from 8.9 on). kageant verifies the server's signature and shows the
  server a key is used for: in the key-use confirmation (Destination,
  Forwarded via) and in the agent log (`dest=`, `fwd=`, a `session-bind`
  record). Events 100 and 101 end with the fields dest and fwd. Event 102
  records the session-bind.
- klink, kscp, ksftp and kitty.exe send OpenSSH's session-bind: kageant
  shows and records the destination of their logins too. A login holds one
  agent connection for the binding, the key list and the signatures. With
  agent forwarding each forwarded agent connection is bound for
  forwarding. An agent without session-bind answers a failure. The login
  then goes on unbound. The Terminal Window's Event Log shows the outcome.
  They also send the name they connected to
  (session-bind-host-v00@kapper.net): kageant shows it first in `dest=`,
  `fwd=` and the confirmation, marked "(client)", with up to five names
  before "+N".
- kageant: keys restricted to destinations - OpenSSH's `ssh-add -h`
  (restrict-destination-v00@openssh.com) and a rule editor in Key details
  (Restrict...). A restricted key signs a login only on a connection bound
  to one of its servers. A connection bound elsewhere does not see it. The
  rules follow the key by fingerprint in one DPAPI-encrypted file,
  kageant-rules.dat. A refusal is event 104. Event 110 carries a key's
  rules. When kageant held keys back for a server
  (withheld-keys-v00@kapper.net), klink, kscp, ksftp and kitty.exe show
  "kageant: 1 key restricted to other servers was not offered." before the
  next authentication method. In the rule editor a host may be a pattern
  (`*.customer.com`): matched by a fixed list of the host keys known now,
  or checked at each login against every known host key. "Add
  destination" also offers "All servers of a host CA": a CA of the CA
  store, read with its Valid hosts at each login. A port condition in
  Valid hosts is checked against the port a KiTTY++ client sends or, with
  "Ignore the port for clients that send none", dropped for OpenSSH's
  ssh.exe. Each rule shows its origin: the program that set it and when,
  or the rule editor.
  kageant reads OpenSSH's known_hosts only with "Use OpenSSH's known_hosts
  as a host-key source" on (Settings > Agent, `readknownhosts`, default
  off). Turning it on checks the file at once, counts its hashed entries
  (a pattern never matches them) and offers to look up the "fixed list"
  destinations again. Registering as the Windows OpenSSH agent with it off
  adds a hint. On a bound connection the keys restricted to that server come
  first in the key list. When the rules leave every key out of the list a
  program receives, kageant shows a notice with the program, the server and
  the reason, once per agent connection. Event 104 records it (result
  `no-key-offered`).
- kageant: a key and its OpenSSH certificates are one row of the key list,
  with a Certificate column. A certificate expiring within 14 days shows
  in amber, an expired or not yet valid one in red. Key details lists each
  certificate with its CA, principals, validity, status and critical
  options. A fingerprint form that includes the certificate is listed only
  where it differs from the plain form. The Key details window is shorter.
  Remove, Move and dragging act on every identity of the private key.
  kageant checks its certificates after each key change, once a day and
  after a resume from sleep: one notice per certificate and state, event
  ID 141.
- kageant: when startup keys that were not there come back on a drive and
  load, one notice reports that they can sign again. A click opens the key
  list. The agent log records each key that comes back with its
  fingerprint, comment, file and trigger (event ID 117). Settings > Agent >
  "Notify when startup keys arrive" (on by default,
  `[Agent] messageonkeyarrival`) silences only the notice.
- kageant: the agent log is a chain. Every line carries `seq`, `prev`
  (the hash of the line before it) and `sig`, its signature with a key
  kageant holds in its memory only. The anchor records (event ID 171) go to
  the Windows Event Log with every destination. `kageant -verifylog <file>`
  and the agent log window's Verify button check the file and its
  generations against those anchors (exit 0 intact, 1 broken, 2 cannot
  verify). Every agent event 100-172 gains the fields `seq`, `sig`, `ts`
  and `prev` at its end, so each event can be checked from the Windows
  Event Log alone. A record repeating the one before it is counted, not
  written: one record (event ID 172) holds the count.
- kittygen and kittygen-cli warn when a certificate has no host or user
  names, which OpenSSH 10.3 accepts for no one: in Certificate info...,
  `-O cert-info` and Add certificate to key.
- docs/AGENTIC-USE.md: KiTTY++ for AI agentic use cases, for the human in
  control: the text that points any AI agent at its guide, the job with its
  hosts, host-key layers and stop points. The page keeps the SSH keys in
  human hands: a key of its own, Windows Hello, a confirmation per use,
  destination limits, the IPC policy, the records. docs/AGENTS-GUIDE.md is
  the AI agent's page, with one block per task for klink, kscp, ksftp and
  the keys in kageant: the command, the result, the failure and what an AI
  agent must never do. llms.txt at the top of the source tree points to it.
  The build checks every switch on both pages against the usage text of
  its tool. This is a first take how to instruct AI agents to use the
  KiTTY++ suite and its binaries for remote access and/or filetransfers, etc.

### Changed

- Launcher: with `[Launcher] reload=yes`, the default, the tray menu is
  built from the saved sessions in memory. No `Launcher` key or folder is
  written any more. One an earlier build wrote stays as it is and is not
  read. `reload=no` reads the hand-edited `Launcher` key or folder as
  before and never writes it. `/initlauncher` makes the running launchers
  rebuild their menus.
- The shortcut editor's action "Send a script file" is now "Type text
  file" (it runs Tools > Type text file), with the kitty.ini key
  `[Shortcuts] typetextfile`. The first start renames `script` to
  `typetextfile`. An empty `script=` stays an action without a key.
  Nothing is renamed under `readonly=yes`.
- The terminal window's menu > Tools: **Send recorded script** is now
  **Run script file...** (the script engine: it waits for the prompt as set
  on Session > Scripting). **Send script file** is now **Type text
  file...** (the file typed as it is, with the auto-command's escapes,
  never waiting for the host). Each file picker has its command's title.
- Session > Scripting: with "Wait for a prompt before each line" a script ends
  right after its last line, instead of waiting for one more prompt and
  stopping with the timeout notice when none came. A condition line after
  the last line keeps that wait. Until the prompt after the last line
  arrives, the next script waits for it before its first line, also with
  "Except for first command".
- Typed keystrokes are paced by a timer: the pauses of `\p`, `\sNN` and the
  character delay no longer stop the window while a long text is typed.
  The multiline input box is modeless, one at a time. It reads the
  clipboard text when it opens and sends its own copy of the text with OK.
- Remote clipboard > Limits: the read-grant numbers are greyed while
  clipboard reads are Deny. Remote clipboard > Notifications: the marker
  seconds are greyed while the marker is off.
- Help: Security > Host Keys > Settings has a page of its own.
- Host certificates without names (signed without `ssh-keygen -n`) are
  valid for no host, as in OpenSSH 10.3: in kitty.exe, klink, kscp, ksftp
  and kageant's rules. A server with such a certificate gets the host key
  prompt until its host key is signed with names, or until its CA's record
  has "Accept certificates without names" ticked (not recommended). The
  Terminal Window's Event Log gives the reason.
- Port knocking ("Port knocking sequence:") no longer freezes the window
  during its pauses. klink, kscp and ksftp knock too, with the new option
  `-knock`. Every address of the host is knocked, IPv4 and IPv6.
  With a proxy or jump host the TCP knocks go through it. The proxy's
  answer decides whether a knock counts as sent, failed or unknown. A UDP
  knock through a proxy is not sent: the connection goes on without
  knocks. An entry that is not valid or more than 64 entries stop the
  connection before the first knock. kitty.exe shows the reason in the
  terminal, the command-line tools exit with code 1. A dash no longer
  separates entries: "2001-2005" is refused. Each knock and each failure
  is a line in the Event Log.
- `kitty.exe -kload` of a .ktx file with entries that run a program or
  write a file (PreConnectCommand, a local proxy command, ZModem commands,
  a session log) follows Windows' zone policy for the file's Mark of the
  Web. An allowed file connects as before. The prompt "Connection file
  from an untrusted place" lists the entries and takes all of them or
  none. A refusal points to Unblock or the administrator.
- Get File with Protocol SCP (Connection > SSH > KSCP): kitty.exe starts
  kscp in SFTP mode also when the remote file name holds a character other
  than letters, digits and / . _ - ~ % * ?. Before, only the folder was
  checked.
- kscp and ksftp over SFTP: a remote path that starts with `~` or `~user`
  is that home folder, as with OpenSSH's scp and sftp
  (`expand-path@openssh.com`). Before, `host:~/x` failed.
- kscp, ksftp and klink get the session and proxy passwords in memory only
  (`-pwhandle`, `-proxypwhandle`), never from a file. A helper without
  that, such as an older kscp or PuTTY's pscp, gets no password: the
  transfer window states why. WinSCP before 6.0 reads a temporary file
  with a random name, deleted once WinSCP has read it. FileZilla starts on
  a site entry in a private folder with every choice of "How the session
  password reaches FileZilla:". A session saved with the former choice
  "Command line (readable by other processes)" gets "Temporary
  configuration file".
- Start WinSCP and the launcher's Open in WinSCP: WinSCP 6.0 and later get
  the session, proxy and tunnel passwords through a named pipe instead of
  a temporary file. Only the WinSCP just started can read it, once. No file
  with the password is written. While a WinSCP is already running, the
  pipe also opens for that WinSCP (the same program file), which takes the
  session as a tab. An older WinSCP still gets the temporary file.
  `kitty.exe -winscp`
  ends once WinSCP has read the password. Refs cyd01/KiTTY#419.
- Transfer window of an OSC 8 `file://` download: Open and Open File
  Location (Folder) close it.
- A failed ZModem transfer writes one line "ZModem helper error:" to the
  Terminal Window's Event Log, with the exit code and the helper's last
  line. A cancel writes none.
- kageant: requests by window messages (WM_COPYDATA, programs built on
  PuTTY before 0.75) are refused by default. kageant cannot identify
  the program that sends one: the sender passes a window of its choice. "Accept
  requests by window messages" (`[Agent] allowwmcopydata=yes`) serves them
  as a legacy option, for an unknown program: never with a key unlocked for
  another program, and no program shown in the notice or the agent log.
- kageant: a session-bind signed with SHA-1 is refused (`ssh-rsa` from an
  RSA host key, every `ssh-dss` signature). The login goes on without a
  destination, so a key restricted to destinations is not used on it.
- kageant: the confirm mode in force for a key is the strictest one of all
  its identities, a certificate included. Before, a certificate of a key
  set to confirm signed without a confirmation. The destination rules of a
  certificate are filed under its base key's fingerprint.
- kageant serves PuTTY's list-extended, reencrypt and reencrypt-all to its
  own window only. A program over the pipe gets the answer for an unknown
  extension. `query` no longer lists them. A remote host behind a
  forwarded agent can no longer re-encrypt the keys. Programs read a key's
  state with key-state-v00@kapper.net. kitty.exe's reconnect wait uses it
  (list-extended with an older kageant).
- kageant command line as ssh-add: `-h <destination>` restricts the key
  files of the call (host, user@host, via>host, host:port, a pattern), the
  host keys looked up as the rule editor does. A host without one adds
  nothing. A running kageant gets them as `ssh-add -h` sends them. `-d`
  removes a key (file or SHA256 fingerprint), `-D` every key. Reports go
  to the console, with an exit code. `-h` is no longer short for `-help`.
  `-l` lists every key with its destination rules. `-R` removes a key's
  rules after a confirmation at the desktop. Each key the command line
  adds is reported with its stored rules. The notices of adds and removals
  show the rules that apply or stay stored. The rule editor keeps a typed
  port. Each change of a key's rules is recorded (event 116). Settings >
  Security: "Refuse key changes from a forwarded agent" (default on: add,
  remove, lock refused, reason `forwarded`) and "Accept requests by window
  messages" (PuTTY before 0.75, off by default, see above). A program
  using window messages gets a notice once per run.
- kageant Settings > Log > Destination: "Windows Event Log" and "file and
  Windows Event Log". Shortcuts: "Event Log" is now "Show the Terminal
  Window's Event Log".
- Windows Event Log: every record has an event ID of its own with its
  fields, also without the system MSI. New: 103 a request kageant refused,
  905 a KiTTY++ program file that failed its integrity check (a red row on
  the Applications panel), 906 a helper program refused, allowed or
  declined, 907 a session log not written without a desktop. Event ID 0
  (one line of text) is no longer written. A custom URL regex that does
  not compile and the Direct2D fallback to WARP go to the Terminal
  Window's Event Log. A failed `kitty.exe -edit` shows its box only.
- The Terminal Window's Event Log shows that window's title in its own
  title bar: "KiTTY++ terminal Event Log: <window title>".
- Application > Security: "Extra tracing in the Event Log" is now "Extra
  tracing in the Terminal Window's Event Log", the Event Log it writes to.
- A bell sound file that does not play and an OSC 8 folder link without a
  program for folders write an Event Log line instead of a notice.
- Diagnostic switches read from environment variables (trace files
  such as `KITTY_WINPOS_DEBUG`, test doors) are in test builds only.
  A release build has none of their code.

### Fixed

- `/screenshot` in an installed KiTTY++ wrote into the program folder
  when the Pictures folder was 255 characters long. It goes to
  `Pictures\KiTTY++` at any length now, or the result line gives the
  folder in full and why. Without a Pictures folder no file is written.
- Run clipboard command (Ctrl+F5): a command Windows does not start
  writes an Event Log line with the reason.
- Enter restarts a disconnected session also when it never logged in,
  for example a window Windows brought back after a restart whose first
  login failed because the agent had no key loaded yet. Other keys
  restart only a session that had logged in, as before.
- Session > Scripting > CR/LF translation **Rec** plays a script
  recorded by RuTTY or classic KiTTY again. Their recorder stored a typed
  CR as CR LF, an LF as LF LF and CR LF as CR LF LF LF. Rec sent the file
  as it was. Each line carried the recorder's extra line feed. A typed LF
  or CR LF added empty lines. KiTTY++ itself does not record yet.
- Login script: the match read past the bytes the server sent and could
  match early. The next reply, often a password, then went out before the
  server's prompt.
- The `\k` and `\x` escapes of typed text take their operand only with two
  hex digits. A text ending in `\k`, `\kA`, `\x` or `\xA` read past its
  end. The backslash is now typed as it is.
- The port forwarding list (session menu) shows every rule. It stopped at
  2000 characters.
- A window restored from minimised with Direct2D and transparency allowed
  (the default) shrank to one row: the rows below the cursor stayed black
  and the SSH server got the one-row size. (hknet/KiTTY#88)
- A terminal made shorter than the rows below its cursor keeps those rows
  while the main screen is in front. Growing back returns them before any
  blank row. Output, a reset, a cleared scrollback, a width change or the
  alternate screen drops them.
- GDI: a redrawn run keeps the ClearType fringe of the next cell's glyph,
  so the window matches a complete repaint.
- The mark strip at the right edge of the terminal draws the background
  image under its ticks. It was a dark bar beside the scroll bar.
- A long value written after other text could lose its end: the
  "-sshhandler" report cut another program's long command line and ran
  the next line into it. The text formatter took a cut piece as
  complete whenever it was shorter than the whole buffer. Upstream PuTTY
  has the same test. Its appends are short.
- Start at login (the launcher's tray menu, "Start Launcher at Login" on
  Application > KiTTY++ Settings > Launcher): a change Windows refused
  showed the new state while nothing changed. A message box now
  gives the reason. The tick shows what is in force.
- `[Launcher] dblclick` is now `traydblclick` and `[Launcher] noticeseconds`
  is now `proxynoticeseconds`. In registry mode the old names were one
  registry value with `[ConfigBox] dblclick` and `[KiTTY] noticeseconds`.
  The tray double click and the session list double click reset each
  other. The first start renames both keys in kitty.ini and in the
  registry. A registry `noticeseconds` is copied: both notices keep their
  time. "Take a folder store..." takes the old names under the new ones.
- The broadcast console (KiTTY++ Settings > Automation > Broadcast) keeps
  the selected groups after Send, so the next commands go to the same
  groups. A window closed in the meantime drops out. Its sessions list is
  a view only: no row can be selected there, Send goes to the groups.
- The broadcast's `\kXX` keys, `\c` and the login script no longer press
  keys through Windows: a key with a modifier, Escape, Home and End are
  translated in the terminal itself, `\c` sends the break to the server.
  The window need not have the focus, no other window can receive a key,
  and a modifier left on no longer carries into the next send. The Win key
  is not sent any more.
- Broadcast: a window that does not answer within two seconds is skipped
  and logged with its process id. One hung window stopped the send to it
  and to every window after it. `-sendcmd` and `-sendcmdfile` exit with
  code 2 when a window was skipped.
- `[Shortcuts]` key remaps have no fixed limit. A list longer than 512
  entries wrote past the table. The AutoText editor lists every remap and
  keeps all of them when it saves. An `antiidle=` text longer than 127
  characters is reported once in the Event Log.
- Extra tracing: a `[Shortcuts]` remap and the automatic command log the
  length of their text only, since both can hold a password. A `%` in the
  automatic command no longer garbles its line.
- kscp, WinSCP (and its `/privatekey`), the editor for a dropped
  `kitty.ini` and every start from the launcher use the program's full
  path in quotes instead of its 8.3 short name. Windows can switch short
  names off for a drive.
- WinSCP: a password that gets neither a named pipe nor a temporary file
  is not handed over. It went on WinSCP's command line before, where
  `/passwordsfromfiles` took it for a file path.
- Start FileZilla: when no temporary site entry can be written, an Event
  Log line reports it. FileZilla then prompts for the password.
- Closing a transfer window no longer leaves the terminal behind another
  program: the terminal that started the transfer comes to the front.
- OSC 5113 refuses every file name Windows reserves for a device:
  `COM0`, `LPT0`, `COM¹`-`COM³`, `LPT¹`-`LPT³`, `CONIN$`, `CONOUT$` and
  names with spaces before the extension were missing.
- `KiTTY.ses.updt`: a saved session with a name of 255 characters was
  left out of `KiTTY.ses.updt.reg`. It gets its section now.
- Settings files are written complete or not at all. A full disk left a
  named proxy without its password and counted it as saved. A named proxy
  that cannot be written is listed with the reason among the skipped
  ones. The start-up `.ses.updt` file is deleted only once its `.reg` is
  written.
- Copying a registry installation into a folder store puts each
  `[ConfigBox]` and `[Launcher]` setting into its own section of the
  copy's kitty.ini. They landed in `[KiTTY]`, where nothing reads them,
  and the copy started with their defaults.
- "Take a folder store..." carries `[KiTTY] restrictacl` into the
  kitty.ini in use. It never overwrites a value there.
- "Take a folder store..." reports a missing temporary folder.
- `[KiTTY] fileextension` is read from kitty.ini only, as the panel
  writes it. "Take a folder store..." no longer copies the kitty.ini only
  keys into the registry. It takes `[Launcher]` into the registry.
- `[ConfigBox] applicationsettings=no` is read from kitty.ini only. In
  registry mode a user's own registry value brought the Application tab
  back past a locked kitty.ini.
- Hiding "Default Settings" (Delete on its row, then Yes) lasts in
  registry mode. The choice went to kitty.ini, which the registry value
  overrides. The row came back at the next start. The question now points
  to Application > Config Window > Session Panel to show it again.
- AutoText (Keys & Mouse > Shortcuts) is kept in kitty.ini only. In
  registry mode an AutoText list an older build left in the registry won
  over the one the editor saved. It could not be changed or deleted. At
  the first start that list and its texts are copied into kitty.ini once.
- With `[KiTTY] KiClassName=PuTTY`, kageant and kittygen read the theme
  and kageant reads `checkupdate` and the stored update answer from
  PuTTY's registry key, where kitty.exe writes them.
- klink, kscp and ksftp use PuTTY's registry hive when kitty.ini has
  `[KiTTY] KiClassName=PuTTY`, as kitty.exe does. Before, `-load` did not
  find a session kitty.exe had saved. A transfer kitty.exe starts checked
  the host key in a store kitty.exe never wrote.
- Folder store: when KiTTY++ cannot read its own program folder, it stops
  with the reason. Before, it used the working folder, wherever that was.
- Session import (`-importdir` and the import button): a .ktx that
  cannot be read is skipped and counted as failed. It ended the import
  with an access violation, the rest of the folder not imported. A
  folder that cannot be read is reported with Windows' reason (exit 1).
  It counted as "0 imported" and ended with exit 0.
- An encrypted .ktx file whose temporary copy cannot be written reports
  the temporary folder instead of a missing file.
- An ed25519 public key of the wrong length ended the program that
  decoded it: a server's host key in kitty.exe, klink, kscp and ksftp, a
  session-bind or an `ssh-add -h` host key in kageant. Such a key is now
  refused.
- The host key prompt for a host certificate without a server name from
  a trusted certification authority names that authority and the
  missing name, with the CA store's checkbox that allows such
  certificates. It read "signed by a different certification
  authority" before.
- Host keys a server offers after login (hostkeys-00) are not stored for
  DSA (its proof is SHA-1 only) or for a type below the warn line of the
  session's host-key list. One Event Log line reports each.
- `-masterpwfile -` reads the whole first line of standard input. A line
  longer than 4096 characters is refused. It was cut at 1023, and the
  rest reached the server as typed text in klink and ksftp.
- `KITTY_PWDEBUG` works in test builds only and writes no characters and
  no checksum of a password.
- Decrypted passwords and keys are cleared before their memory is freed.
  A wipe the compiler could drop, three secrets without a wipe and the two
  plain copies of each saved password a session load left behind are
  fixed. The build checks the rule.
- A program start that failed twice put its command line in clear into
  the notice and the Terminal Window's Event Log. Every session secret is
  masked there now, in every form a command line carries it.
- Workplace proxy mode checks and uses one copy of its arming record, so
  the record cannot change between the check and the use.
- kageant: `kageant key.ppk` beside a running kageant no longer ends with
  an access violation (0xC0000005) when "Load remembered keys at startup"
  is on. The key always reached the running agent. The second kageant
  then crashed while it saved a startup list of its own. It leaves the
  startup list alone now: a key added this way is not remembered for the
  next start.
- kageant: at startup the notice "kageant: key file changed" (a startup
  key refused because its file holds another key) stays on screen. With a
  missing startup key beside it, the notice "kageant: startup keys" came
  right after and replaced it. The refused key's notice now comes last,
  after the notices for missing and unverified keys.
- kageant: a key set to confirm with Windows Hello goes through Windows
  Hello in every confirmation mode. `askconfirmation=no`, which any
  program of the same user can write, skipped it.
- kageant rule editor: "Ignore the port for clients that send none" is
  dropped from a CA destination opened while the CA's Valid hosts has no
  port condition. Key details and the rule editor show "port ignored for
  clients that send none" only while it applies.
- kageant refuses `session-bind@openssh.com` over window messages
  (WM_COPYDATA). Every such request reaches the agent as one client, so a
  binding applied to the later requests of other programs.
- kageant: the host name a client sends with its session-bind
  (`session-bind-host-v00`) must be a host name (RFC 1123) or an IP
  address. A look-alike or right-to-left character can no longer make the
  confirmation or the Windows Hello prompt read as another server.
  kitty.exe and klink send such a name only when it is one.
- kageant: `rules-list-v00` (`kageant -l`) answers only kageant's own
  program. Behind PuTTY, WinSCP or an older KiTTY, which forward the agent
  without a session-bind, a program on the server could read the servers
  listed in the destination rules.
- kageant: a repeat of an identical session-bind is answered with
  success, as OpenSSH's agent does. It was refused and logged as a failed
  bind.
- docs/KITTY-INI.md listed `askconfirmation=hello`, which kageant never
  read. Windows Hello for every confirmation is `helloconfirm=yes`.

## 0.85.1.19-beta — 2026-10-28

### New

- Window > Title & Icon > Combine Host-Title and Window-Title: both in one
  title, Configured first or Host first. A separate Icon-Title for minimised
  windows. (hknet/KiTTY#80)
- Terminal > Keyboard > The Home and End keys: urxvt, xterm and FreeBSD
  besides Standard and rxvt, as in classic KiTTY. Classic sessions keep
  their choice. FreeBSD's End sends ESC [F, where classic KiTTY sent Home's
  code.
- OSC 7: a refused folder writes one line with the reason to the terminal
  window's Event Log.
- OSC 7: Start FileZilla opens the tracked folder too.
- Get File: a key file with a passphrase counts as a login without a prompt
  only while an agent may hold the key. Otherwise Get File reports what to
  change instead of kscp's batch-mode error.
- OSC 8 `file://` links from the session's server (`ls --hyperlink`): a
  click downloads the file through Get File. The transfer window then offers
  Open and Open File Location (Folder), Open not for programs and scripts.
  The file goes through Windows' Attachment Services (zone mark, antivirus
  scan). A folder opens in WinSCP or FileZilla.
  A link to another host shows Open, Copy path and Close.
- Host key update (OpenSSH's UpdateHostKeys): after the login an OpenSSH
  server lists its host keys. A key it proves is stored, or replaces a
  rotated key of its type. A type it no longer offers is removed. A failed
  proof leaves the store unchanged. Only on a connection whose key was
  verified against the store. `updatehostkeys=no`
  in kitty.ini switches it off.
- Folder store: a folder or file KiTTY++ creates there gets owner-only
  access rights (the user, SYSTEM, Administrators). Existing stores keep
  theirs. On FAT or a network share without access rights a notice and
  event 904 report that the rights are not set.

### Changed

- Direct2D is now the default renderer. To keep GDI, choose it on
  Application > KiTTY++ Settings > Terminal (`renderer=gdi`). Windows older
  than 8.1 use GDI as before.
- kageant stores "re-encrypt right after each signature" as `immediately`
  instead of `use`. Both words still work. kageant 0.85.1.14 and older read
  `immediately` as not set.
- Response to remote title query: "Window title" is now "Host-Title". New
  choice "Full Display-Title".
- `-title` and `/title` set the Window-Title of this window only and are not
  saved. `/title` with no text returns to the saved Window-Title.
- The launcher labels a window minimised to it by its Icon-Title, with the
  session name when it is missing. Windows of one session that look the same
  get their Host-Title added, or a number when that is the same too.
- Session > Connection > SSH > Auth > Credentials: the key file label now
  points out that a public key file selects the agent's key. Its Browse
  dialog lists *.pub files.
- Deleting a session that also exists in the old KiTTY or PuTTY settings
  (with Show old sessions on): the confirmation now states that this copy is
  deleted too. Manage Sessions marks such sessions "(old KiTTY)" or
  "(PuTTY)", as the session list does. Move and Rename are greyed for
  them: Copy and Clone take them over into this store.
- The installers' Start menu folder is now KiTTY++. An upgrade removes the
  old KiTTY folder. A Start menu pin to an old entry has to be pinned again.
- OSC 7 takes every folder name without control characters, spaces,
  quotes and shell characters included. They stay data and are never run.
- kscp with Protocol SCP switches to SFTP when the remote folder holds a
  character other than letters, digits and / . _ - ~ %. SCP would hand
  such a folder to the server's shell.
- Accept new host keys (session, `-accept-new`, `autostoresshkey`): a new key
  is not stored without confirmation when the host already has a key of
  another type. The confirmation then lists the stored types.

### Fixed

- A click on the transfer balloon brings the Explorer window to the front.
- Save settings on exit, Save in Change Settings, /save and the clipboard
  "always" answers no longer store the Host-Title or the expanded
  placeholders as the session's Window-Title.
- `/title` and the image viewer keys no longer end KiTTY++.
- Event Viewer: entries of the system MSI showed "description not found"
  instead of their text. They now show it, also on Windows in other
  languages than English.
- kageant and the Event Log: long paths and long setting values (such as
  the agent log path) are no longer cut or overflow memory.
- Settings storage: long folder names, kitty.ini and registry values no
  longer overflow memory or get cut, also when a store is moved or backed up.
- File transfer, ZModem, launcher and proxy settings: long remote paths,
  file lists and session values no longer overflow memory or get cut.
- Transfer window: Ctrl+C, Ctrl+Insert and Ctrl+A work, and marked text
  stays marked while the transfer runs.
- Saving a session whose character classes (Window > Copy & Paste) hold
  very large numbers no longer overflows memory, nor does a stored
  session with very large colour values.
- kscp's Event Log transfer records, the local proxy's Event Log entries
  and kageant's Saved Sessions menu keep long paths and folder names in
  full.
- Saving a session from classic KiTTY now always stores its password,
  proxy password and login script in the protected form. The question
  before that save is gone.
- Passwords of sessions taken over from classic KiTTY's 9bis.com registry
  key are read correctly. Before, the old format was used as the password.
- A session save to the folder store that fails is retried for a second,
  then reported in a box and in the Event Log. Before, it was lost without
  a word.
- Folder store: a session, KiTTYState, named proxy, CA or Jumplist file is
  replaced whole on save. A crash or a full disk while saving no longer leaves
  a cut file.
- OSC 7: a folder longer than 2047 bytes was cut and the cut folder became
  the upload folder. Folders up to the Linux maximum of 4095 bytes are now
  taken whole. A longer one is refused.
- Colour queries (OSC 4, 10, 11, 12) and prompt marks (OSC 133) longer than
  2048 bytes are refused whole. Before, a cut query got a wrong answer.
- Session > Scripting: the script's start, end, halt and timeout lines reach
  the window's Event Log. A missing or unreadable script file and a timeout
  also show a notice beside the session. A refused start (scriptmode=no,
  another script running) writes an Event Log line.
- `kitty.exe -edit <file>`: an editor that does not start shows a box and
  writes a line to the Windows Application log. Before, the process ended
  without a word.
- A named proxy that cannot be loaded shows a notice with its name and the
  reason in the configuration box. The fields stay as they were. The export
  leaves it out, counts it as failed and lists it in the result.
- Event 902 (Windows features missing) is written at the start of every
  program of the suite. Before, only when a terminal opened.
- klink, kscp and ksftp show kageant's refusals and failures and "host key
  not stored" (readonly=yes) on stderr also without -v.
- kageant writes every refused request with its reason to the agent log.

## 0.85.1.18-beta — 2026-10-23

### New

- **KiTTY++ Event Viewer** button on Application > Security. With the
  system MSI installed, entries show their text instead of a Windows
  placeholder. (hknet/KiTTY#81)
- **Accept new host keys** (-accept-new, [KiTTY] autostoresshkey, per
  session): unknown new host keys are accepted and stored, changed keys are
  blocked. (yes we got this setting back from the dead for some scripts)
- **Save only non-default settings** (with Inherit Default Settings):
  session files only carry non-default settings in their active config,
  other settings are inherited from "Default Settings".
  This should be cool for people doing git-diff or similar, please do
  not enable this if you don't exactly know what you are doing.
- **[docs/SESSION-FILES.md](docs/SESSION-FILES.md)**: every session key with type, values and
  default, generated at build time, with the changes since the previous
  release.
- **[docs/SESSION-FOLDERS.md](docs/SESSION-FOLDERS.md)** for tools that
  generate a session folder themselves: where it is, the layout, the name
  escaping, which files count as sessions, the file format with the keys that
  matter, and the same session in the registry store.
- **[docs/WINDOWS-EVENT-LOG.md](docs/WINDOWS-EVENT-LOG.md)**: the Windows
  Event Log records, the logs, read access and forwarding (Windows Event
  Forwarding, tested in a workgroup); every event ID with its fields in
  [docs/EVENT-IDS.md](docs/EVENT-IDS.md).
- **Context breadcrumb (OSC 3008).** One line at the right end of the
  title bar shows where the shell is - `alice@web01 › root › nginx-test` -
  while something has switched: root or another user through `run0`, a
  container, a VM, `ssh` onward. Root is marked dark red, a switched user
  dark yellow. Clicks pass through it to the title bar. On by default
  (Terminal > Notifications, `ContextBreadcrumb`); its opacity and
  place are on Application > KiTTY++ Settings > Appearance
  (`ctxbreadcrumbopacity`, 70% by default; `ctxbreadcrumbplace`). Place
  "Terminal area, top right" puts it there instead, where it can be
  dragged; the program status panel (OSC 7501) then opens below it.
- **Scrollback search: first and last hit, and the last search kept.** In
  the find bar, Ctrl+Enter or Ctrl+F3 goes to the first hit and
  Ctrl+Shift+Enter or Ctrl+Shift+F3 to the last; while there are hits a
  second line extends the bar and shows them. Opened again in the same
  window, the bar shows the last text and the hit it was closed on
  (hknet/KiTTY#76).
- **Global hotkey for the launcher.** A key combination that does what a
  double click on the launcher's tray icon does - a configuration box,
  Manage Sessions or Quick Connect - from any program. Set on
  Application > KiTTY++ Settings > Launcher under the double-click choice
  (`[Launcher] globalhotkey`, empty by default), with an **Apply**
  button beside it: typing stores nothing, and Apply stores the
  combination only when it is free or the running launcher holds it as
  this hotkey already - otherwise its box reports why (another program,
  or a saved session's launcher hotkey). Empty + Apply removes it. A
  session hotkey with the same combination loses it to the global one,
  and the launcher's conflict balloon lists that session.
  Combine this with Quick-Connect-Mode and you got a One-Hotkey-Launch
  into the address-field of KiTTY++.
- **Old and weakly protected key files are reported.** A session's PPK
  key file in the old version 1 format, or an encrypted version 2 file
  (its passphrase protected by SHA-1, not Argon2 as in version 3), is
  reported in a notice and in the Event Log before the connection, once
  per file, and the login is not blocked. kageant shows the notice for an
  encrypted version 2 key loaded at start or added by hand.
- **"Use DPAPI (this PC only)" in the master password setup box.** The
  third button keeps saved passwords for this Windows account on this PC and
  stores the choice in the kitty.ini this KiTTY++ uses
  (`PortablePasswordProtection=dpapi`). Another PC that shares the session
  folder makes its own choice and cannot read those passwords.
- **A one-line notice shows why the window turned red or yellow (OSC
  3008)**, and reports a program's switch to blocked, failed or finished
  (OSC 7501) or an OSC 9;4 progress error or pause. Seconds on
  Application > KiTTY++ Settings > Appearance (`osc3008ctxnotice`,
  `osc7501notice`; 0 = never).
- **kageant's agent log can go to the Windows Event Log**: its own log
  KiTTY++_Agent when installed for all users, one event ID per kind of
  record, every field filterable and forwardable, each record with the
  Windows account kageant runs as. Every change to the agent's keys is
  recorded - over the pipe, from kageant's own windows and command line,
  by key lifetimes, idle re-encryption and removed drives - and every
  decryption of a key. Settings > Log > Destination (agentlogsink).
- **Sessions, console tools and kittygen can report to the Windows Event
  Log**: session opened and closed (serial lines and kitty_tel too), host
  key, login and each refused login attempt (jump hosts and proxies
  included), the proxy a connection went through, every file of a
  ZModem, kitten or console-tool transfer, keys generated, saved and
  their passphrase changed — one event ID per kind of record, every
  field filterable and forwardable, each record with the Windows
  account that wrote it, in the log KiTTY++_Session when installed for
  all users. Off by default: Application > Security > Windows Event Log
  (`sessioneventlog`, `clieventlog`, `kittygeneventlog`).

### Changed

- **readonly=yes makes the whole settings store read-only**: no program
  writes sessions, settings, host keys, backups or window positions.
  Storing actions are greyed out, and a new host key is accepted for one
  connection only.
- **KiTTY++ wherever a text means this program.** Window titles ("KiTTY++
  Error", "KiTTY++ Security Alert", "KiTTY++ Update", ...), the About menu
  item, messages, the command-line help, the comments of a generated
  kitty.ini and the programs' version descriptions read KiTTY++. "KiTTY"
  stays where it means the original program (an old or classic KiTTY), and
  where a text means either ("a KiTTY or KiTTY++").
- **The installers' shortcuts and the Apps & features entry read KiTTY++.**
  The Start menu entries are KiTTY++, KiTTY++ pterm and KiTTY++ Telnet; an
  upgrade removes the old ones, and a Start menu pin to an old shortcut has
  to be pinned again. Autostarts are unaffected. A copy from the ZIP
  creates its Desktop shortcut as "KiTTY++ (portable)" and offers to remove
  the "KiTTY++" one an older KiTTY++ made.
- **The installers put a shortcut on the Desktop only on request.**
  `msiexec /i <msi> DESKTOPSHORTCUT=1` adds it. An upgrade keeps the one an
  earlier version installed, as KiTTY++, unless it was deleted.
- **A .ktx file shows as "KiTTY++ session file" in Explorer, and KiTTY++
  is offered under "Open with".** The file type carried a reference that
  pointed at nothing (Explorer fell back to "connection manager"), and the
  "Open with" entry was written in a form Windows ignores; registering the
  association again cleans up what an older KiTTY left.
- **Application > Migration > "KiTTY storage" is now "KiTTY++ Storage"**,
  in the tree and as the panel title. `-cfgpanel
  "Application/Migration/KiTTY storage"` still opens it.
- **`-cfgpanel` takes the panel names the configuration window shows.**
  `Window/Copy & Paste`, `Window/Copy & Paste/Character classes`,
  `Window/Title & Icon`, `Connection/File-Transfer-Settings`,
  `Terminal/Keyboard/App Keypad & Cursor` and `Application/Migration/(old)
  KiTTY Folders`; the old paths (`Window/Selection`, `Connection/Transfers`,
  ...) still open the same panels. The tree item "App Keypad/Cursor" is now
  "App Keypad & Cursor".
- **The Delete button beside the saved-session list requires a
  confirmation first.** The question "Delete the session ...?" comes first,
  as with the list's Delete menu item and the Del key; before, the button
  deleted the marked session at once. All three now share one path, and
  Application > Config Window > Session Panel > "Require confirmation before
  deleting a session" (`[ConfigBox] confirmdelete`, on by default) turns the
  question off.
- **The log file's question where there is no desktop.** A session started
  where nobody can see a box (a service, a scheduled task that runs whether
  a user is logged on or not) and whose log file already exists logs
  nothing instead of waiting on a question nobody sees, and the reason goes
  to the Application event log (source KiTTY++). Session > Logging > "What
  to do if the log file already exists", `-logoverwrite` or `-logappend`
  set the choice beforehand.
- **`/init`, `/session`, `/urlregex`, `/switchcrypt`, `/copytoputty`,
  `/loadinitscript` and `/initlauncher` report on the command box's result
  line** instead of a
  box of their own. The line grows with a longer result (`/init`'s six
  values) up to ten lines, then scrolls, and goes back to two for a short
  one. `/urlregex` shows why a custom expression does not compile.
- **`/message` is removed.** It could only show the text just typed; a
  typed `/message ...` now goes to the host like any other unknown command.
- **PuTTY mode (`-putty`) is removed**: it could no longer be started. It
  also never worked.
- **A password Windows cannot encrypt (DPAPI) is no longer saved in plain
  text.** The stored one stays and the save is reported; the same for the
  login script, a named proxy and a .ktx export.
- **The login script stays encrypted in memory** while it waits to run,
  and every plain copy is wiped after use.
- **kageant no longer loads a startup key with no fingerprint on record.**
  The key list shows it as "unverified"; "Accept this key" loads it and
  records its fingerprint. A key loaded once since 0.84.1.74 already has one.

### Fixed

- **ssh:// links opened another program listed in Windows' Default apps**
  although KiTTY++ was registered for them. Registering now adds KiTTY++ to
  Default apps, names the programs that claim ssh://, telnet:// or kitty://
  there, and opens Settings > Default apps to choose.
- **mNotepad opened read-only no longer writes the file** on Ctrl+S or Save as.
- **A master password setup that cannot store its salt reports it once**:
  later saves in the same run report "No master password was set up"
  instead of "locked".
- **klink exits with 1 when a question before login is cancelled.**
- **klink, kscp and ksftp no longer hang at a question when stdin is at
  end of input.**
- **Refused starts in the event log show the program's path.**
- **Named proxies in the folder store are read in both line forms.** A proxy
  file written as `Key=value` loaded empty. A file with only the "normal" file
  attribute was missing from the proxy list. An escape in lower-case hex
  (`%2f`) decoded to a wrong character. With `sessions=` pointing away from
  the configuration directory, the master password check also missed
  passwords in named proxies.
- **kageant reports a newer release in every folder store layout.** It
  reads the update check's answer stored by kitty.exe, but looked for it
  beside kitty.ini: with `sessions=` pointing elsewhere it found nothing, and
  with `savemode=file` it read a file that is never written.
- **`readonly=yes` also stops the folder store backup.** `-backupnow` wrote
  `Backups\kitty-portable-*` into a store set read-only.
- **A renamed session keeps its own commands and Launcher entries.** With
  `sessions=` pointing away from the configuration directory, a rename
  looked for `Sessions_Commands` and the Launcher tree beside the session
  folder instead of in the configuration directory: the Commands menu lost
  the session's commands, and its Launcher entries kept the old name.
- **A portable store switched to DPAPI no longer puts up the master password
  prompt at every start.** A master password set up before
  `PortablePasswordProtection=dpapi` kept the prompt at startup, even with
  every password protected with DPAPI. A password still protected with the
  master password brings up the prompt when it is used.
- **An upgrade no longer turns the launcher's autostart back on.** The
  installers wrote the Startup shortcut on every upgrade, also where "Start
  at login" was turned off; now an upgrade keeps it only where it is there.
- **A cancelled master password prompt stops only the prompts KiTTY++
  opens by itself.** For the rest of the run a connection or a load no
  longer brings it up again, but a save, `/save`, `/savenew`, Export, Export
  All, a portable copy, a session copy, a reset of Default Settings and New
  session with these settings, started by hand, show the prompt again.
- **The master key is held protected in memory.** The key unlocked by the
  master password, and a `-masterpwfile` passphrase, are kept encrypted in
  the program's memory with Windows' memory protection where Windows offers
  it.
- **mNotepad follows the dark mode.** Its window, text area, scroll bar and
  title bar now take the colour theme like every other KiTTY++ window, also
  when the Appearance setting changes while it is open.
- **The master password setup box shows its whole text.** The explanation
  of "Use DPAPI" and of -masterpwfile was cut off.
- **A cancelled master password setup in -importdir no longer leaves a box
  behind other windows.** The run reports "No master password was set up"
  in its result instead, and exits 1.
- **The "Global hotkey:" field on the Launcher panel lines up with the
  lists above it.**
- **With `modalerrors=yes` a connection that cannot be opened no longer
  closes the window.** After the box the window stays with the reason in
  it, as without the setting; a failed Restart Session or auto-reconnect
  closed a window that was open. The workplace proxy question after a
  failed connection leaves the window open the same way.
- **An old (version 1) PPK key file no longer stops the login with a
  box.** The notice and the Event Log line above report it instead.
  But we will in the near future refuse v1 PPK key files as too insecure!
- **A session file saved by KiTTY++ changes only where a value changed.** In
  the folder store each save reversed the line order, dropped comments and
  blank lines, and wrapped an unchanged password afresh, so a Git diff showed
  the whole file. Line order, comments, blank lines and a tool's own lines
  and keys now survive; a changed value stays on its line, new keys go to the
  end, and an unchanged password keeps its stored line. A file of comments
  only keeps them, and each line keeps its ending (LF or CRLF). A named
  proxy's file keeps its layout the same way.
- **Connecting no longer creates the Proxies folder.** Each connection made
  an empty Proxies folder in the session store, and on a read-only store
  showed an error box; reading the named proxies now writes nothing. A named
  proxy that cannot be saved is reported with the reason.
- **A portable copy writes its session files as the folder store does.**
  "Make a portable copy..." wrote them in the `.ktx` exchange form
  (`Key\value\`), so the first save of each session rewrote every line.
  Export and Export All keep the `.ktx` form.
- **A portable copy uses its own kscp.** "Make a portable copy..." took
  the kscp path over as it was, so a copy made from an installed KiTTY++
  started `C:\Program Files\...\kscp.exe`. A path to the kscp.exe of the
  folder the copy is made from is now left out: the copy uses the
  kscp.exe beside its kitty.exe. A kscp kept elsewhere, and the WinSCP,
  FileZilla and ZModem paths, are copied over with no change.
- **The `/commands` console no longer stops the session.** `/delreg`'s
  question and `/savektx`'s Save-As box run beside the session, and their
  outcome gets to the result line once answered; the other commands that
  opened a message box report on the result line. Each box held output,
  keepalives and a server's close until it was closed.
- **`/loadreg` no longer ends the session.** A cancelled or wrong password
  for an old encrypted backup, or a value type it cannot read, closed the
  whole window with its session. In a running session an old encrypted
  backup is no longer prompted for at all: the result line reports the file
  and the reason, as for a value type it cannot read, and the session goes
  on.
- **Sessions imported from an "Export all" folder through Application >
  Migration > (old) KiTTY Folders no longer keep `.ktx` in their names.**
  When the scanned folder sets no suffix of its own and every session file
  ends in `.ktx`, the scan fills in `.ktx` as the suffix to remove.
- **The search's marks beside the scrollbar show as soon as the search
  ends** (hknet/KiTTY#72). They appeared only after the view was scrolled.
- **A server that closes while the host-key question is open ends it.** The
  box closes, or the question typed in the terminal ends, nothing is stored,
  the terminal shows why, and Enter connects again. A late answer used to
  store the key of a connection that was already gone, and the window then
  sat there doing nothing. The host-key box no longer stops the session
  while it is open.
- **The log file's "overwrite or append?" question, the weak-algorithm
  warnings and the exit confirmation no longer stop the session** while
  they are open: output keeps arriving, keepalives are answered, and a
  server that closes ends a weak-algorithm question as it does the host-key
  one. The log keeps what arrives meanwhile and writes it once answered.
- **The folder and file pickers of a kitten transfer no longer stop the
  session** ("Always open Save Dialog", Change folder... and Locate...):
  they run beside it, so keepalives and the rest of the connection carry on
  while you pick.
- **Quick errors no longer stop the session.** A bell sound file that
  cannot be played, Send File, Get File or a file drop on a session that is
  not SSH, kscp not started, and ZModem's rz or
  sz not found or not started are reported in the notice window near the
  clock. Tools > Port forwardings and the updater's failures (with their
  error sound) are modeless boxes, and "Start WinSCP anyway?" / "Start
  FileZilla anyway?" (a Windows Hello key the agent does not hold) a
  modeless question. Each was a modal box: output, keepalives and a
  server's close waited until it was closed.
- **WinSCP, FileZilla or kscp that cannot be found is reported, and its
  stored path is kept.** Each is a notice and an Event Log line; Send File
  checks for kscp before its file picker opens. A stored path whose file is
  missing was deleted from the settings: it now stays, and a copy found
  elsewhere is used for that run only, without changing the settings.
- **A program that cannot be started no longer stops the session.**
  WinSCP, FileZilla, the editor and the launcher's starts report a failure
  in a notice and an Event Log line with Windows' reason. Windows' own
  "Unsupported 16-Bit Application" box no longer appears, and the session no
  longer waits for the started program to be ready. Windows' error texts
  read "the file" where they showed "%1".
- **Tools > Open Logfile and a session log that cannot be opened no longer
  stop the session.** With no program to show the log, Open Logfile reports
  it in a notice and an Event Log line; a session log that cannot be opened
  is a notice, and the session goes on without a log.
- **Duplicate Session, New Session, a saved session from the menu and
  `-cfgpanel` report a start that fails.** They did nothing before; a notice
  and an Event Log line now report the reason.
- **About > Licence, the host key's "More info" and non-fatal errors no
  longer stop the session.** The licence opens beside the About box, which
  stays usable; "More info" (the key's fingerprints) runs beside the
  host-key question in the KiTTY++ theme; with `modalerrors=yes` a non-fatal
  error is a modeless box.
- **Unlocking a key file with Windows Hello no longer stops the session.**
  The Hello prompt during the login runs beside it: a server that gives up
  meanwhile is seen at once, and closing the window does not wait for the
  prompt.
- **A custom URL regex that does not compile no longer stops the session
  at start-up.** The session finds links with the default pattern instead
  of none, and a notice and a warning in the Windows Application event log
  report the error; before, a modal box held the window until it was
  answered and links stayed off. In Window > Hyperlinks the "Custom regex:"
  field shows the compile error in red right under it while you type.
- **Boxes opened from inside Change Settings no longer stop the session.**
  A confirmation (such as Reset to KiTTY default in Window > Hyperlinks), a
  message, a Browse... file or folder picker, Change... for the font and
  Modify for a colour now wait beside the session as Change Settings itself
  does: output, keepalives and a server's close go on while they are open.
  Closing the terminal with one of them open cancels it and closes both.
- **The master password boxes no longer stop the session.** The unlock and
  setup prompts of a running session, and inside Change Settings also the
  old-password warning, run beside it: output, keepalives and a server's
  close go on, one prompt is open at a time, and closing the session closes
  it. A wrong password shows in red in the prompt with the try count
  ("Wrong master password (try 2 of 3).") instead of a box of its own.
- **A locked master password no longer stores a password with DPAPI
  instead.** With the master password in use but locked (cancelled, wrong or
  not set up), saving a session, a named proxy or a login script protected
  its password for this PC only, without a word. The stored password is now
  kept as it was, and a notice and an Event Log line report it; `-importdir`
  lists the passwords not saved and exits with 1.
- **An export whose password encryption fails leaves the password out.**
  Export and Export All wrote such a password with DPAPI instead, and under
  "Protect for this PC only" in plain text. The export's summary now lists each
  password left out with the reason.
  A `.ktx` exported by an older version is affected if a `Password` or
  `ProxyPassword` line in it does not start with `MPW2` or `DPAPI1`; export
  it again and delete the old file.
- **The launcher reports a hotkey refused after a settings change.** A
  hotkey that another program holds when the launcher registers its keys
  again shows in the balloon once, and a second launcher reports the running
  KiTTY++ launcher as the holder instead of "another application". A long
  balloon is cut at whole lines.
- **Pickers and questions started from the terminal no longer stop the
  session.** The file pickers of Send File (kscp), Get File (kscp) (its
  Save-As, its folder picker and its "files already exist" question),
  ZModem Upload, Send recorded script and Send script file, the Save-As of
  Export current settings and Print clipboard's print dialog run beside the
  session; so do the question before a paste longer than `pastesize`, the
  clipboard balloon's "block this server's clipboard writes?" and OSC 52's
  "allow for the whole session?". Each was modal: output, keepalives and a
  server's close waited until it was closed. The "files already exist"
  question now has Cancel as its default button.
- **The modeless questions mark their default button.** Return answers the
  default (No, unless the question has Yes as its default) and the button
  shows the default frame; only the focus was set before.
- **Application panels no longer scroll over empty space after the
  configuration window is made shorter.** A panel laid out in a tall window
  kept that window's height, so made shorter again it scrolled, its top cut
  off, although everything fit.
- The agent log no longer doubles the backslashes in file paths.

## 0.85.1.17-beta — 2026-10-17

### New

- **OSC 3008 contexts** (UAPI.15, sent by systemd 257 and later: `run0`,
  `systemd-nspawn`, `systemd-vmspawn`). The terminal keeps the contexts the
  host opens, and a command whose context ends as failed or crashed can
  raise a notice with its command line and exit status: Terminal >
  Notifications > "Notice for failed commands (OSC 3008)"
  (`ContextFailNotice=1`, off by default), and the window's title bar and
  border can turn dark red while the host reports a context running as
  root: Terminal > Shell Integration > "Red frame while the host reports
  root (OSC 3008)"
  (`ContextRootFrame=1`, on by default, Windows 11). The quieter sign is
  a slight shift of the background, red as root and yellow as a user
  switched to with `run0 -u`: "Tinted background as root or as a switched
  user (OSC 3008)" (`ContextRootTint=1`, on by default). The Application
  Appearance Setting can change the color intensity.
- **Search the scrollback** with **Ctrl+Shift+F** (or Find... in the
  window menu, cyd01/KiTTY#509): a find bar at the top, hits in amber in the
  text and beside the scrollbar, a counter, Up (Enter, F3) to older output and
  Down towards newer, smart case. The rows in view are searched first, and
  the searchfield turns red when nothing is found. The view stays put while the
  bar is open; Esc closes it and selects nothing. The bar can be dragged
  and a stored session keeps its place.
- **Lines re-wrap when the width changes**, as in Windows Terminal: a
  narrower or wider window joins the rows of a wrapped line and cuts them
  again, in the scrollback and on the screen. The cursor, pictures, search
  hits and command marks move with their text; full-screen programs are
  left alone, and so is the prompt while the shell sends the prompt marks
  (OSC 133), so the shell's own redraw does not double it. Window >
  "Re-wrap lines when the width changes" (`RewrapOnResize`, on by
  default).
- **Get File (kscp) checks the path on the clipboard** before the
  Save-As opens (hknet/KiTTY#71): a file found on the server raises a
  notice and the Save-As opens as before; anything else opens a box that
  shows why and holds the path to correct or type. A URL, a text with
  control characters or a name too long for a path opens the box at
  once, and `user@host:/path` of the session's own host is fetched by its
  path. A session that shares its SSH connection lets kscp ride on it,
  without a second login.

### Changed

- **`COLORTERM=truecolor` is sent only while the terminal draws 24-bit
  colour.** With "Allow terminal to specify ANSI colours" or "Allow terminal
  to use 24-bit colours" (Window > Appearance > Colours) unticked, a session
  no longer tells the host it has true colour. A `COLORTERM` the session
  sets itself is sent anyways.
- **The terminal type reports without `-256color` while 256 colours are off.**
  With "Allow terminal to use xterm 256-colour mode" or ANSI colours
  disabled, `xterm-256color` is sent as `xterm` (SSH, Telnet, rlogin, ...)
  so the host does not paint colours the window displays in the default colour.
  A name with a dot (`screen.xterm-256color`) stays unchanged.
  The stored terminal type stays and is not modified.
- **The notification settings sit under Notifications, the shell's under
  Shell Integration.** Terminal > Desktop Notifications is now Terminal >
  Notifications, and the remote clipboard's Notices leaf is now
  Notifications. "Mark failed commands (OSC 133)" moved from Terminal >
  Features to the new Terminal > Shell Integration leaf. Stored settings are
  unchanged.

### Fixed

- **Tools > Open Logfile works with a variable in the log name**
  (hknet/KiTTY#70). A log file name such as
  `%USERPROFILE%\logs\kitty &H.log` was written correctly, but opening it
  from the menu failed with "Can not find specified file (error 2)".
- **A Windows variable such as `%USERPROFILE%` now works in every file
  setting.** The session icon file, the URL browser, the background image's
  Next/Previous and slideshow, the key file for Send File and Get File, and
  a custom GSSAPI library each passed the path to Windows as typed.
- **A transfer whose login requires a one-time passcode no longer waits
  forever unseen.** kscp had no visible place for the prompt, so Send and Get
  waited until Cancel. Now the transfer ends with the reason, and its window
  shows the possible cure:
  Connection > SSH > "Share SSH connections if possible",
  so transfers can ride on the open connection without a second login.
- **A transfer on a shared connection that the server refuses another
  channel** (OpenSSH `MaxSessions`) starts once more on its own login
  instead of failing.
- **Manage Sessions opened with the Manage... button follows a theme switch
  at once.** It kept its old light or dark look until it was clicked,
  while Manage Sessions started with `kitty.exe -manage` followed at once.
- **Help (F1) on a setting opens the section of its own panel.** 73
  settings opened another panel's text, a whole chapter or nothing.
  Line spacing has a help text now, and Storage & Backup shows the legacy
  password salt as 0, the value in use, when none is set.

## 0.85.1.16-beta — 2026-10-15

### New

- **Session Lockdown** (hknet/KiTTY#61). Session > Comment & Lock > "Session
  Lockdown" (`SessionLockdown=1`, off by default) blocks every write to that
  session's settings - Save, saving from a running window, `/save`, the
  remembered answers that save a session - so a stub that inherits Default
  Settings stays a stub. Rename and move still work, and window positions
  and tags are still stored. The Comment panel is now "Comment & Lock".
  This way one can also protect a session config from accidential saves.
- **Sessions can inherit Default Settings** (hknet/KiTTY#61). With
  Application > KiTTY++ Settings > Storage & Backup > "Inherit Default
  Settings" (`inheritdefaultsettings=yes`), a session that leaves a setting
  out takes it from Default Settings instead of the built-in default, so a
  session file setting only a host and a user is enough. It covers stored
  sessions, session files opened directly and klink, kscp and ksftp. Ticking
  it notifies the user: a user name and password kept in Default Settings then
  go into every such session as this might or might not be intended.
- **An `ssh://` or `telnet://` link can open a saved session**
  (cyd01/KiTTY#540): **Application > KiTTY++ Settings > System > Session
  Integration**, `urlsessions`, default off. A session matches by Host Name
  or session name, protocol, port and user. Several matches show a list
  to choose. The link's user and password apply to the session found
  for that connection only. The password is removed from the visible tasklist.
- **Save as New Session...** in the terminal-window menu saves the current
  connection as a new session, keeping the login it used. It opens Change
  Settings with the host in the session name field. A window that had no
  saved session belongs to the one saved from Change Settings from then on.
  A window that has one keeps it.
- **After the first login to a new host, a notice offers to keep the
  connection as a session**: Save Session, Not Now, Don't ask again
  (`offernewsessioncreation`, on the Session Integration panel).
  The trigger is if we already have a hostkey or not.

### Changed

- **kageant, kittygen and klink/kscp/ksftp no longer read
  `%APPDATA%\PuTTY\putty.ini`**, which kitty.exe never read. They now find
  kitty.ini where kitty.exe does.
- **Send File and Get File hand kscp/ksftp the session's password in memory**,
  not in a file: a block only that helper inherits, the password encrypted
  for your logon. Older helpers and stock pscp/psftp keep the private file.
- **The terminal window's menu shows the keyboard shortcuts** beside its
  entries while the shortcuts are on. **Full Screen** moved into the
  **Window** submenu.
- **`/save` and `/savenew` report on the command box's result line** instead
  of in a box that stopped the terminal-session-flow until it was closed.
- **A program's status notice follows the session.** OSC 7501 raises a
  notice when the session's **Terminal > Desktop Notifications** allows it,
  as OSC 9, 777 and 99 do. Its default "When not focused" is the old
  behaviour. The global switch "Notify when a program in a background window
  needs attention" (`psnotify`) is gone: `psnotify=no` no longer applies. Off
  on a session now also mutes OSC 9, 777 and 99. Always shows the notices in
  front as well.
- **How long a notice stays is a setting:** **Notices stay on screen,
  seconds** (Application > KiTTY++ Settings > Terminal, group **Title bar &
  Notifications**, `noticeseconds`, default 15). A time the program on the
  host set keeps its own value, as does a notice that waits for an answer.
- **Session > Terminal has two new panels**, **Desktop Notifications** and
  **Image Protocols**, taken out of **Features**. The settings stay as they
  were.
- **`browsedirectory` is retired.** A folder store keeps every session at
  its folder path whatever its value, so `browsedirectory=yes` changes
  nothing any more. The key is read and ignored and will be removed in the
  future.
- **The portable build writes `savemode=dir` into kitty.ini on its first
  start** when the line is missing, and creates kitty.ini from the template
  when there is none (the ZIP ships only kitty.ini.example). kageant, klink,
  kscp and ksftp beside it then find the same store from this key. A
  `savemode` already there is kept, and nothing is written with `readonly=yes`
  or `conf=no`.
- **Classic KiTTY's putty.conf is read beside the exe only**, no longer from
  the working directory, where a shortcut with another "Start in" or a script
  run from another folder could feed it a stranger's paths. Once its keys are
  in kitty.ini (`puttyconfmigrated=yes`) it is not read at all, and
  kitty.exe reports when the switch is done, at the prompt it was started from
  or in a messagebox.
- **putty.ini is no longer read, by any program.** kitty.exe only ever read
  its `[KiTTY]` section, so a classic KiTTY putty.ini (`[PuTTY]`) did nothing
  there, while kageant and the console tools read its `[PuTTY]` section. A
  putty.ini beside kitty.exe with a `[KiTTY]` section and no kitty.ini next
  to it is copied into kitty.ini at the next start, and kitty.exe Also
  reports it at the prompt it was started from, or in a messagebox.
  putty.ini itself is left as it is (in case you need it still there).

### Fixed

- **kitty.exe saves kitty.ini line by line, and a save that fails says so.**
  It rewrote the whole file for every setting, which dropped the template's
  comments at the first save and was refused while anything held the file
  open - its own read included (error 1175) - so a setting could be lost
  without a word. It now writes through the same Windows ini functions as
  kageant and the console tools, and the first save of a run that fails is
  reported with the file and Windows' reason.
- **A kitty.ini with a section or a setting written twice or more is merged
  once at start**, keeping the values KiTTY++ was using, with a copy of the
  file as it was beside it (`kitty.ini.<date>.bak`) and a notice.
- **A red row in the session list can be right-clicked.** Its
  tooltip was laid over the row, hid it and took the click, so Show in
  Explorer and Rename... were reachable by keyboard only. The tooltip now
  opens below the pointer and wraps.
- **An exported `.ktx` saves all settings, and opening one reads every
  setting.** The export left out 59 of them (the background image, the
  transfer and Tools-menu settings, line spacing, the reconnect rules and
  more), and a double-clicked or `-kload`ed `.ktx` took 33 from Default
  Settings whatever the file said. Both now go through the same loader and
  saver as a stored session.
- **A relative `configdir` is taken as from the exe's folder**, as kageant and
  the console tools already did. kitty.exe tested it against the working
  directory, so a shortcut with another "Start in" found another folder. A
  `configdir` that is not there now sends kageant and the console tools to
  the default folder, as kitty.exe does once its question is answered.
- **The folder store's backup copies session files and folders named
  outside the Windows code page** (a Cyrillic name on a Western system).
  It failed on them, so a delete, move or overwrite of sessions asked
  whether to go on without a backup, and an older backup left them out.
  Deleting a backup folder that holds such names removes them too.
- **The launcher no longer lists Default Settings, or shows `.ktx` on its
  entries, with `browsedirectory=yes` and a session file ending** in a
  portable store (hknet/KiTTY#53). It compared the file names with their
  ending still on.
- **A stock PuTTY or old KiTTY window no longer counts as a KiTTY++ window**
  when KiTTY++ starts in `savemode=file`. A PuTTY configuration box open on
  the desktop made it skip the backup of the registry sessions and the offer
  to restore parked ones, as if it were not the first window of its family.
- **Writes that fail are reported and leave nothing half done.** Every
  write KiTTY++ makes to a file, the registry or another program now
  reports its outcome with Windows' reason, instead of going on as if it
  had worked:
  - kitty.ini, the built-in editor, the portable store files and
    `~/.ssh/config` (kageant's OpenSSH integration) are written to a
    temporary file and swapped in, so a file held open by an editor or a
    scanner stays as it was. The new file keeps the old one's permissions
    and attributes: a `~/.ssh/config` tightened by hand stays tightened.
    A kitty.ini that exists but cannot be read is no longer rewritten from
    nothing.
  - Registry copies (the old-hive migration, renames, `/copytoputty`) delete
    the source only after a complete copy is done. A partial copy is removed.
  - Start-up: a store that cannot be set aside or restored stops with a
    message instead of starting on the wrong one. A master password whose
    salt or verifier was not stored is not taken as set.
  - `/savereg`, `/loadreg`, `/savemode`, `/delreg`, `/copytoputty`,
    `/savektx` and `/initlauncher` report the real outcome on the result line.
    A backup that failed no longer prunes the older ones.
  - The backup taken before a session is deleted, moved, renamed, copied or
    overwritten: when it cannot be written, a question comes up first (go
    on without one?), with No as the default. It used to go on regardless.
    Beside a running session, or on a command line with nobody there to
    answer, the change is not made and the reason is reported. `-yes` answers
    in advance. `-backupnow` reports a backup that was not written and exits
    with 1.
  - `-exportall`, `-importdir`, `-backupnow`, `-portablecopy`, `-takefolder`,
    `-sshhandler`, `-fileassoc` and `-mungestr` report their result where the
	caller can read it: on redirected output (a failure on stderr),
	else at the prompt they were typed at,
	else in a box when someone can see the desktop.
    A scheduled run no longer hangs on a box nobody clicks. The exit code
    carries the result.
  - A program that could not be started is reported: Duplicate Session,
    Open log file, Start in the session organiser, kageant's links and menu
    items. So is a URL that does not open.
  - A setting on the Application tab, or in kageant's Settings, that could
    not be saved brings up a message box. It no longer looks stored until
    the next start: the panel shows the stored value again, and KiTTY++ goes
    on with it.
- **kageant stores its settings in the store in charge only:** kitty.ini when
  it is authoritative, the registry otherwise. They used to be written to
  both, so a portable install wrote the registry. The Windows OpenSSH
  integration flag stays in the registry: it describes this machine's
  `~/.ssh/config`.
- **The sshd NOTE shows only the variable the server refused**
  (`TERM_PROGRAM` or `COLORTERM`), not both and as before only once per host.
- **A running launcher follows "Keep my hand-edited launcher menu" at
  once** when it is changed, without a restart.
- **The password in an `ssh://user:password@host` link logs in.** It used to
  be thrown away, so a link carrying one prompted anyway. It is used like
  `-pw`'s and overwritten in the command line once read, so a task list
  shows `ssh://user:****@host`. `-pw` was already blanked there. User and
  password are percent-decoded (`%40` for `@`). klink now reads `ssh://`
  links too.
- **The portable master password is entered once.** Sessions started from
  Manage Sessions (also `-manage`), the launcher's Quick Connect and Manage,
  and a launcher started from the configuration box take over the unlocked
  master password instead of prompting again. The key reaches only the
  program started, no other program started at the same moment.
- **kittygen leaves a Windows Hello protected key's files alone when the key
  cannot be decrypted for Save.** It reported the error and then went on as
  if the file had been written, and with Windows Hello off it removed the
  `.hello` files of the other key files of that name.
- **An exported `.ktx` no longer carries the proxy password in plain text.**
  It goes into the same protected form as the session password. `.ktx` files
  written before still open.

## 0.85.1.15-beta — 2026-10-11

### New

- **kitty graphics: Unicode placeholders.** A virtual placement (`U=1`)
  shows where the text holds the placeholder character U+10EEEE, its
  image id in the foreground colour, its placement id in the underline
  colour, row and column as combining marks (left out ones carried on
  from the cell to the left). The picture is part of the text: it
  scrolls with it and survives tmux, screen and full-screen redraws.
  The placeholder characters themselves are not drawn. Before, `U=1` was
  refused.
- **Animated GIFs play.** An iTerm2 picture (`OSC 1337 File=`) that is an
  animated GIF plays, looping, with its frames' delays and disposal, as in
  iTerm2; before, only its first frame was shown. Its frames count against
  the picture memory; when they do not fit, only the first frame is shown.
- **kitty graphics: animation.** Frames (`a=f`, on a base frame or a
  background colour, edited with `r`), the terminal playing them with
  their gaps or the program choosing one (`a=a`: `s`, `v`, `c`, `z`),
  composing (`a=c`) and deleting frames (`d=f` / `d=F`). Before, they were
  refused. Frames count against the picture memory (at most 1000 a picture);
  a minimised window, or one in the tray, stops the animation
  a restored window continues the animation.
- **kitty graphics: relative placements.** A placement given `P` and `Q`
  (the parent's image and placement id) and `H` / `V` (cells right and
  down) is anchored to that parent: it moves with it, drops with it, and
  leaves the cursor where it is. A missing parent is answered
  `ENOPARENT`, a loop `ECYCLE`, a chain over 8 links `ETOODEEP`. Before,
  they were refused.
- **iTerm2's `ReportCellSize` is answered.** `OSC 1337 ; ReportCellSize`
  gets the cell height and width in points and the scale (DPI / 96), as
  iTerm2's own tools query it instead of `CSI 16 t`.
- **Curly, dotted, dashed and double underlines, in their own colour.**
  `4:0`..`4:5` choose the style (none, single, double, curly, dotted,
  dashed) and `58` the underline colour (`58:2::r:g:b`, `58:5:n` and the
  `;` forms; `59` gives the text's colour back), as neovim sends them for
  diagnostics and spell checking. `21` is now a double underline, as in
  xterm. Both renderers draw the same lines, the styles survive the
  scrollback, and XTGETTCAP answers `Smulx` and `Setulc`.
- **The title bar shows what a program reports.** A program's status
  (OSC 7501) appears in the window title as `(45%)`, `(working)`,
  `(blocked)`, `(failed)` or `(done)`, beside the size and the other
  markers. The setting is now "Show status information in the title bar"
  (Application > KiTTY++ Settings > Terminal, `wintitle`), with a line
  below that lists what it shows.
- **A notice when a program in a background window needs attention.**
  Blocked, failed and done raise the notice near the clock only for a
  window that is not in front, with a "Go to the window" button, under
  the new setting "Notify when a program in a background window needs
  attention" (Application > KiTTY++ Settings > Terminal, `psnotify`, on).
  The session's "Desktop notifications" setting no longer applies to
  them and is now labelled "(OSC 9, 777, 99)". While the title bar shows
  no status, the first such notice also offers "Show it in the title",
  once per installation. Each change is a line in the Event Log.
- **The program status overlay.** While two or more jobs report, a panel
  at the top right of the terminal lists them with their state, percentage
  or busy bar and message, the blocked one highlighted and done ones
  faded. It can be dragged by its header, keeps its place per session, and
  the x hides it until a new job starts ("Show the program status
  overlay", `psoverlay`, on). This reads complicated, but once you see this
  being done (see `docs/examples/kittypp-demo.sh`) it gets visible and clear :).

- **klink, kscp and ksftp log in with the session's stored password.**
  With a session loaded (`-load`, `@name`, or a host argument that is a saved
  session's name), its stored password answers the server's password prompt once, as
  in kitty.exe - after key and agent, and only when no `-pw` / `-pwfile` is
  given. A wrong one is followed by the console prompt (under `-batch`: the
  tool stops). Default Settings never lends its password to a host typed on
  the command line. Scripts that relied on the password prompt no longer get it
  for a session with a stored password.
- **klink, kscp and ksftp unlock the master password.** A stored password
  (session or proxy), or a `-pwfile` / `-proxypwfile` line, that the
  master password protects is now usable from the command-line tools. They
  prompt on the console - no echo, before connecting, three tries - only when
  such a password is met. Scripts hand it over with `-masterpwfile <file>` or
  `-masterpwfile -` (the first line of standard input; klink sends the rest
  on to the server). The file must be readable by its user alone, as
  Windows OpenSSH requires of a private key: another account or group that
  can read it, or a FAT/exFAT drive, is refused, and the message shows the fix.
  Under `-batch` or without a console for the prompt, a missing or wrong master
  password stops the tool instead of going on without the password.

### Changed

- **`-masterpwfile` checks the file's permissions, in kitty.exe and
  kitty_portable.exe too, and its place on the command line no longer
  matters.** The master-password file must be readable by its user alone
  (owner the user, Administrators or SYSTEM; no other account or group
  with read access). A file others can read, or one on a FAT/exFAT drive
  such as a USB stick, is refused with the reason and the `icacls` fix.
  **This might break a setup that keeps the file on the stick beside a portable
  KiTTY++** - keep it on an NTFS drive of the PC, or type the master
  password. The option is read before any other, so `-load s
  -masterpwfile f` now works as `-masterpwfile f -load s` always did.

- **klink requests no pseudo-terminal when standard input is not a
  console, as ssh does.** A session's remote command that reads its input
  hung in a script with redirected stdin (`klink -load s < file`, or an
  empty file): the session's default requested a pty, and sshd does not
  pass the end of input on to a program reading a pty. `-t` still requests
  one, and `-v` reports the decision. **A session that needs a terminal
  when started from such a script now needs `-t`.**

- **kageant: the re-encrypt time is a combo box.** Settings > Security
  "Re-encrypt keys after idle" and a key's own value in its details list
  `immediately`, `10m`, `2h` and `1d`; any other time can still be typed.
  `immediately` is the new word for `use` (re-encrypt right after each
  signature), which stays valid and is still what is stored, so a
  kitty.ini shared with an older kageant keeps its meaning.
  The `use` value in the config will move to `immediately` in the future.

- **The launcher's shortcut is called "KiTTY++ Launcher".** The installers'
  Start menu and Startup entries and "Start at login" create it under the
  new name; an upgrade replaces the installed "KiTTY Launcher" ones. A
  "KiTTY Launcher" shortcut that an earlier version put in the Startup
  folder still counts as this launcher's: "Start at login" shows it ticked,
  and unticking removes it. Message boxes and the hotkey texts read
  "KiTTY++ Launcher" too.

- **New sessions log to `%APPDATA%\KiTTY++\logs\&H\&Y-&M-&D.log`** once
  logging is switched on: one folder per host, one file per day, instead of
  `putty.log` in whatever the current folder happened to be. Logging itself
  stays off by default. Sessions that already store a log file name keep it.

- **klink, kscp and ksftp use the store kitty.exe uses.** With
  `savemode=dir` in the `kitty.ini` they find (or a portable layout beside
  it), they load sessions and check host keys in that folder store instead
  of the registry. A script that relied on the registry from such a folder
  points `KITTY_INI_FILE` at an ini without `savemode=dir`. A master password
  protecting a password there is unlocked too (see New).

- **`KITTYPP_DIR`: every program sets it to its own folder at start**, so
  `%KITTYPP_DIR%\...` in a file or folder setting follows a USB stick to
  another drive letter. Where the settings travel with the program (a folder
  store, `savemode=file`, the portable build) the log default is
  `%KITTYPP_DIR%\logs\&H\&Y-&M-&D.log`, beside it.

- **Connection > SSH > Auth: "Attempt authentication using kageant"**, without
  the "(Pageant)" it carried. The setting and its key (`TryAgent`) are
  unchanged. The help of klink, kscp and ksftp (`-agent` / `-noagent`) and
  the agent lines of the Event Log and of `-v` ("kageant is running.
  Requesting keys.", "Trying kageant key 0", ...) show kageant too.

### Fixed

- **`/screenshot` saves where it can, and shows where.** An (MSI) installed
  KiTTY++ wrote the picture next to kitty.exe, into the program folder a
  user may not write to, so no file came to be and nothing reported it. It
  now saves to `Pictures\KiTTY++` (a portable copy keeps its own folder),
  named by date and time.
- **`/savereg`, `/loadreg` and `/savesessions` do what they claim.**
  `/savereg` went through the routine backup, which writes only when the
  store changed, so it often wrote nothing; it now always writes and shows
  the file. `/loadreg` read only a fixed file name that no backup carries
  any more, so it loaded an old file or nothing; it now loads the newest
  backup, as start-up does, and shows which. `/savesessions` wrote
  `kitty.ses` into the program folder; it now writes beside the backups.
- **A backup is restored only into the hive it was taken from.** A copy that
  uses PuTTY's hive (`KiClassName=PuTTY`) keeps its backups in the same
  folder as a normal one. A first start, and `/loadreg`, restored the
  newest of them even when it was the other copy's: that filled the hive
  not in use and left the one in use empty. Only backups of the hive in
  use are restored now, and only those count toward `savbackupcount` and
  are pruned.
- **The command box shows what a command did.** A line under the input
  field (Ctrl+F8) shows the result of the last `/command`: a setting's new
  state, a file with its full path, why something failed, or that a `/line`
  was no command and went to the host. The box and the `/help` window switch
  to the dark theme from their first frame, not only once they had the
  focus. `/help` now shows the extension `/fileassoc` registers, the
  session file extension in force (`.ktx` unless set otherwise).
- **A picture placed on the bottom line of a scroll region shows as a whole.**
  An inline image (kitty, iTerm2, Sixel) placed on a scroll region's
  bottom margin stayed hanging below the region while its own line feeds
  scrolled the text above it, so its lower part covered the lines below
  the region. It now climbs into the region with its text, as it does at
  the bottom of the screen. Other pictures that reach below the margin
  stay where they are, as in the other kitty terminal.
- **`58;5;n` and `58;2;r;g;b` no longer switch on blink or dim.** The
  underline colour in its `;` form was read as separate codes: `58;5;196`
  made the text blink, `58;2;255;0;0` made it dim and then reset every
  attribute.

- **Auto-reconnect no longer hammers a server with failed logins**
  (hknet/KiTTY#66). A session that had been logged in reconnected after
  every error not mentioning "authentication", every 5 s, without end -
  including attempts that reached sshd and waited for a key locked in
  kageant, one failed login each, until fail2ban banned the user. A failed
  attempt is now classified by how far it got, and each condition has its
  own action, set in Application > KiTTY++ Settings > Reconnect & Prompts:
  The defaults: DNS and TCP failures keep retrying,
  closed before login try for 3 times, a locked agent key waits locally
  for its unlock and then tries once, an unanswered prompt, no key and
  a refused login stop, closed during login retries once.
  One can adopt those: every condition offers every action.
  Retries back off from the configured wait, times "Backoff factor"
  per retry (1 = fixed, default 2), up to "Max retry timer" (300 s).
  The per session, "Retries after a failed login: never" stops every
  retry the server would see as a login. Retry decisions are in the Event Log.

- **A log folder that does not exist yet is created** (hknet/KiTTY#65).
  The missing folders of the session's log path are created when the log
  opens, and the Event Log records which.
  A variable the machine does not have creates nothing, so a mistyped
  `%NAME%` cannot plant a folder of that name. The log messages show the
  path with `%VAR%` expanded, so an error shows the folder it actually tried.

## 0.85.1.14-beta — 2026-10-09

### Security

- **kageant: guessing the unlock passphrase of `ssh-add -x` is limited.**
  After each wrong passphrase the next unlock is refused for 0.1 s per
  wrong passphrase so far, at most 10 s. After the tenth wrong passphrase
  programs can no longer unlock the agent, the right passphrase included,
  until Unlock agent in the tray menu; a notice shows the program. The
  keys stay loaded. Only with `allowipclock=yes`.
- **The bundled JPEG library is gone.** A JPEG background image is now
  read by Windows' own imaging component, which Windows Update keeps
  patched, instead of a libjpeg of unknown age that could not be updated.

### New

- **The saved-session list has a right-click menu and keys.** A session
  row offers Load, Rename... and Delete; a folder row Open, Rename... and
  Delete (that folder, not the one shown); `..` Open. F2 renames and Del
  deletes the selected row, as the buttons and Manage Sessions do; a
  session's Delete requests confirmation first, as in Explorer. With folders
  as rows Backspace goes up one level (hknet/KiTTY#26).
- **Session files KiTTY++ cannot use are marked red.** A folder-store file
  named outside the Windows code page (in Cyrillic, for example, on a Western
  Windows) was missing from the list without a word. It is now a red row that
  shows on hover that it needs renaming, with Show in Explorer and Rename...,
  which renames the file in place to a name in ANSI characters. A folder
  named that way gets a red row of its own, as its sessions cannot be
  reached until it is renamed.
- **Session tags start groups of sessions together.** A session can carry
  any number of tags, set on Session > Startup > Session Tags. Manage
  Sessions has a tag pane beside its list: it shows every session of the
  tag chosen, whatever its folder, and Launch starts them all. Sessions
  dragged onto it take the tag; Del removes it after a confirmation
  (Refs hknet/KiTTY#60).
- **Start menu entries for Quick-Connect and Manage Sessions.** The
  installers add "KiTTY++ Quick-Connect" (`-quickconnect`) and "KiTTY++
  Sessions" (`-manage`), each with its own icon. A copy from the ZIP gets the
  same entry points from Application > KiTTY++ Settings > System > Shortcuts:
  "Create in Start menu" (a folder of its own, "KiTTY++ (portable)") and
  "Create on Desktop". A shortcut of the same name that points to another
  kitty.exe is replaced only after a question.
- **"Default Settings" can show only at the top of the session list, and
  can be reset.** Application > Config Window > Session Panel: "Show
  "Default Settings":" offers never, always and only in root, where the
  entry is not repeated inside folders. "Reset Default Settings" rewrites
  it with the KiTTY++ defaults after a confirmation that advises saving it
  under another name first; saved sessions do not change.
- **The launcher's tray icon double-click can open Quick Connect.**
  Application > KiTTY++ Settings > Launcher, "Tray icon double-click
  opens:", has Quick Connect beside Configuration and Manage Sessions. A
  running launcher follows the choice at its next double click.
- **Program status from the host (OSC 7501).** A program reports working,
  blocked, done, failed or idle. The taskbar button shows the most urgent
  state as a small icon, the percentage on its bar, and flashes when a
  program becomes blocked in the background. Blocked, done and failed raise
  a notice under the desktop notification setting.
- **Prompt marks (OSC 133).** With the shell integration on the host, every
  prompt, command output and failed command is marked on its line, and the
  marks move into the scrollback. Alt+PgUp / Alt+PgDn jump to the previous /
  next prompt, Alt+Shift+PgUp / Alt+Shift+PgDn to the previous / next failed
  command, Alt+End selects a command's output and Alt+Home the command line
  itself (the last two copy it). The keys are actions on the Keyboard
  Shortcuts panel and go to the host in a window without marks or under a
  full-screen program. A failed command gets a thin red line on its prompt
  line and a red tick in a strip beside the scrollbar (Terminal > Features >
  Mark failed commands, on by default; the window is 4 px wider for the same
  columns while it is on). The shell's next prompt also ends a running
  program status.
- **docs/OSC-INTEGRATION.md** lists what each OSC feature needs on the host,
  with shell snippets for bash, zsh and fish (OSC 7 and OSC 133). It shows
  what tmux, screen, zellij and dtach let through, the tmux settings, and a
  `kpp-osc` helper that wraps a script's own notices for tmux and screen.
- **Modified keys for programs that request them (xterm modifyOtherKeys).** A program
  that sends `CSI > 4 ; 2 m` gets keys with modifiers as `CSI 27 ; mod ;
  key ~`: Shift+Enter, Alt+Enter, Ctrl+- and the like arrive as themselves
  instead of as Enter, Esc+Enter or nothing. Level 1 and the query `CSI ? 4
  m` too. Without the request every key is sent as before.
- **The kitty keyboard protocol.** A program that pushes enhancement flags
  (`CSI > flags u`) gets keys the way the protocol defines them: `CSI code ;
  modifiers u` with Shift, Alt, Ctrl, Super and the lock keys told apart,
  Escape and Ctrl+key unambiguous, repeat and release events, the shifted
  and base-layout key, every key as an escape code, the text a key types.
  Push, pop, set and query (`CSI ? u`), one stack per screen, cleared by a
  reset. The pi coding agent requests it, and KiTTY++'s own shortcuts and
  scroll keys keep priority. Without flags every key is sent as before.
- **Light or dark, reported (mode 2031).** A program that sets mode 2031 is
  told `CSI ? 997 ; 1 n` (dark) or `; 2 n` (light) when the terminal's
  background turns from one to the other, and answered the same on `CSI ?
  996 n`.
- **The host learns the terminal draws true colour.** Each new SSH or
  Telnet connection also sends `COLORTERM=truecolor` and
  `TERM_PROGRAM=KiTTY++`; the pi coding agent and other programs read
  `COLORTERM` for 24-bit colour. A session's own value (Connection > Login >
  Environment) wins, an empty one means the variable is not sent.
  Application > KiTTY++ Settings > Terminal turns it off (`[KiTTY]
  sendtermenv`). The SSH server needs `AcceptEnv COLORTERM TERM_PROGRAM`;
  without it the variables are dropped, and a NOTE line in the terminal reports this
  once per host, with the line its sshd_config needs.
- **Refused environment variables are listed, with the fix.** When an SSH
  server refuses variables set in Connection > Login > Environment, a NOTE
  line in the terminal lists them and the `AcceptEnv` line its sshd_config
  needs, on every connection; the Event Log records the fix for every
  refused variable. klink, kscp and ksftp print the same NOTE in place of
  "Server refused to set environment variables": yellow on a console,
  plain text when their output is redirected.
- **A drop upload can type the remote path.** After files dropped on the
  terminal are uploaded, their remote paths are typed at the cursor, quoted
  for the shell, without an Enter; a failed upload types nothing. It goes in
  as a paste, bracketed when the program requested it, so pi and other
  agents can read a dropped picture on the server. Connection > SSH > KSCP >
  Type the remote path after a drop upload (`KscpDropTypePath`, off by
  default); Shift held while dropping does it for that drop.
- **Inline images (kitty graphics protocol).** pi, `kitten icat` and other
  programs can show PNG and raw RGB/RGBA pictures in the window, sent in the
  data stream. A picture sits on the cells it was placed on, scrolls with the
  text into the scrollback and is drawn by both renderers, over the text or
  under it (z < 0) with the text readable on top. Files or shared memory the host
  points to are never read. Terminal > Features > Images > Show inline images
  (`KittyGraphics`, on by default). `CSI 16 t` (cell size in pixels) is now
  answered.
- **Inline images (iTerm2 OSC 1337).** `imgcat`, `chafa -f iterm` and other
  programs can show PNG, JPEG, GIF, TIFF and BMP pictures, and WebP and
  HEIF/AVIF where Microsoft's extensions for them are installed (no other
  installed codec is used), with `OSC 1337 File=`, also in
  parts (`MultipartFile=`), at their own size or at a width and height in
  cells, pixels or percent. They share the kitty pictures' limits but
  belong to their cells, as in iTerm2: text written over a picture
  replaces that part of it, and a new picture replaces the older ones it
  covers. A download (`inline=0`) is never written to this PC.
  Terminal > Features > Images > Show inline images (iTerm2 OSC 1337)
  (`ItermImages`, on by default). A picture placed near the bottom scrolls
  the screen so it shows whole, for both protocols.
- **Inline images (Sixel).** img2sixel, `chafa -f sixels`, timg, lsix,
  gnuplot and other programs that draw Sixel pictures show them in the
  window. Like iTerm2 pictures they belong to their cells, so a video
  that timg draws frame by frame plays on without filling the picture
  store. RGB and HLS colours, 256 registers, transparent background,
  XTSMGRAPHICS. The cursor after a picture follows xterm (chafa) until a
  program sets mintty's mode 7730 (timg), then mintty's rules; DECSDM and
  mintty's 7780 (no scrolling, also for iTerm2 pictures) too.
  Terminal > Features > Images > Show inline images (Sixel) (`SixelImages`,
  on by default).
- **Synchronized output in its DCS form.** `ESC P = 1 s` / `ESC P = 2 s`
  hold and release the screen like mode 2026 (tmux sends this form under
  `TERM=xterm-kitty`), and `ESC P = 1 ; N s` holds for at most N ms, as in
  mintty. The session's hold limit applies to both.
- **The terminal reports what it is (XTVERSION).** `CSI > q` is answered with
  `KiTTY++` and its version.
- **Programs can set the cursor shape (DECSCUSR).** `CSI Ps SP q` with Ps
  1-6 picks a blinking or steady block, underline or bar - vim and neovim
  switch to a bar in insert mode this way. `CSI 0 SP q` and a terminal
  reset bring back the session's own cursor (Window > Appearance).
- **True colour in the colon form.** `38:2::r:g:b`, `38:2:r:g:b`,
  `38:5:n` and the same for 48 (ITU T.416, as neovim and others send them)
  now set the colour.
- **Programs can query what this session supports.** XTGETTCAP (`DCS + q`)
  answers terminfo capabilities from the session - true colour, the OSC 52
  clipboard (only while it may be written), synchronized output, bracketed
  paste, focus reports; iTerm2's `OSC 1337 ; Capabilities` answers its
  feature tags (Sixel, inline images, hyperlinks, notifications ... as
  switched on); DECRQM (`CSI ? Ps $ p`, and `CSI Ps $ p`) answers every
  mode KiTTY++ implements; a mode that a session setting has switched off
  is reported as "permanently reset", so a program knows that switching it
  on will not work. Neovim and tmux use these over SSH whatever `TERM` is set to.

### Changed

- **^E gets no answer by default.** The answerback string (Terminal >
  Answerback to ^E) is empty by default, as in xterm and Windows Terminal:
  a stray ^E, from a binary file shown in the terminal, no longer types
  text into the shell. Sessions with a stored value keep it.
- **A colour-theme change reaches every open KiTTY++ window at once.**
  Switching Application > KiTTY++ Settings > Appearance (light, dark,
  follow the system) recolours the open Manage Sessions, the other
  configuration windows, the launcher, kageant, kittygen and the frame and
  menus of open terminals right away - before, other windows changed only
  when activated again, or not at all until reopened. A portable copy and
  an installed one keep the setting apart.
- **The device-attributes answer (DA1) reports what the session can do.**
  `CSI c` is now answered as a VT220 (`ESC [ ? 62 ; ... c`) instead of a
  VT102 (`ESC [ ? 6 c`), listing only what this session really has: 1 (132
  columns), 2 (a printer is set), 4 (Sixel), 22 (ANSI colour), 52 (the
  remote clipboard may be written) - so programs find Sixel by themselves.
  Terminal > Features > Report as a VT220 with this session's features
  (`ReportVT220`, on by default) brings the old `ESC [ ? 6 c` back. An
  answer set with DECSCL 50 (`CSI 50 ; ... " p`) still wins.
- **"Show far2l images" moved to Terminal > Features > Images,** beside the
  new switch for inline images (it was on Window > Copy & Paste > Remote
  clipboard). The setting itself is unchanged.
- **The default terminal type is now `xterm-256color`** (was `xterm`), as
  Windows Terminal and most terminals send, so programs use 256 colours. A
  session saved before keeps the type it was saved with, and so do new
  sessions made from a saved Default Settings. An old server that reports
  "Unknown terminal type" works with `xterm` again (Connection > Login >
  Terminal details > Terminal-type string).
- **A ZIP copy beside an installed KiTTY++ no longer offers the installer
  update.** The updater checked whether a KiTTY++ installer package was on the
  machine at all; it now checks whether this kitty.exe is the one it installed.
  A copy from the ZIP is offered the download, as anywhere else.
- **Application > Launcher reads more clearly.** The panel title is "The
  Launcher", the group "Launcher Tray Menu", and the delay before hidden
  windows come back fits on its row ("ends: [ 3 ] s").

- **The session name field shows the end of a long path.** A session deep
  in folders, such as `Linux\web\eu\srv01`, used to show its folders and
  hide the session's own name. When the field is filled by Load, a click
  in the list or a search, it now shows the end of the path. What it holds
  and what Save writes are unchanged.
- **Organize sessions is now Manage Sessions, and works like Explorer.** The
  window and its button are now called Manage Sessions / Manage.... While
  dragging, the pointer carries the session (or "3 sessions"), the target
  folder is highlighted, a closed folder opens after a short hover and the
  tree scrolls at its edges. Folders can be dragged into other folders, after
  a confirmation. A right click on the sessions offers Start Sessions, Move
  to..., Copy to..., Rename..., Clone (`name-1`, `name-2`, ...), Delete and
  Select All; on the tree New folder..., Rename... and Delete. Tab into the
  session list shows the focus at once, and an empty folder's list reads
  "No sessions in this folder". Enter starts the selected sessions, a double
  click the one clicked; Enter in the tree goes to the folder's first session.
- **`kitty.exe -manage` opens Manage Sessions alone**, without a
  configuration window behind it. Its Edit opens the configuration window in
  the same process on the selected session or folder; Open there starts the
  session in a new window and Close returns to Manage Sessions. The
  launcher's tray icon can open it on a double click (Application > KiTTY++
  Settings > Launcher, `[Launcher] dblclick=manage`).
- **kageant answers the agent protocol's `query` extension as RFC 9987
  defines it** (`SSH_AGENT_EXTENSION_RESPONSE`, the name `query`, then the
  supported extensions), as OpenSSH's agent does.
- **The background image can also be a PNG.** JPEG and PNG need Windows'
  imaging component: built into Vista and later, on XP installed with the
  Microsoft .NET Framework 3.0. BMP works on every Windows.
- **`/screenshot` saves a PNG** (`screenshot-<pid>-<time>.png`) instead of a
  JPEG: sharper for terminal text. On XP it needs the .NET Framework 3.0 as
  above.
- **The folder store's file-name endings use old KiTTY's own keys again:
  `fileextension` and `hostkeyextension`.** An old KiTTY's `kitty.ini` with
  `fileextension=.ktx` and `hostkeyextension=.khk` now works as it did
  there; 0.85.1.13's `sessionsuffix` / `keysuffix` are copied into them once
  and removed. A host-key file without the ending is renamed when its host
  is first used (hknet/KiTTY#56).
- **Both file-name endings are set in Application > KiTTY++ Settings >
  Storage & Backup**, below the host-key folder: Host Key File Extension
  (new; its Apply renames the host-key files at once and reports how many)
  and Session File Extension (moved there from the Session Panel). Neither
  has a default, as in old KiTTY. Either ending changed in `kitty.ini` by
  hand is offered as a rename at the next start of the configuration
  window, one question for both: Yes renames, No keeps the names and the
  question does not come back, Storage & Backup... opens that panel.
- **The suite's windows keep their place for each monitor layout, and
  always open fully on a screen.** The configuration window (it remembered
  one place for every layout), Manage Sessions (it remembered nothing),
  kageant's key list and agent log (one geometry for every layout) and the
  About boxes now share one memory; the resizable ones keep their size too.
  The old stored places are carried over once. A portable copy keeps them
  in `kitty_windowpos.ini` beside the exe instead of the registry.
- **kittygen copies the public key in one click.** A Copy button beside
  the public-key box puts the key on the clipboard, ready for an
  `authorized_keys` file. A click into the box selects the whole key.
- **kageant's key list shows the kitty.ini path on its own line** under
  the list, where it has room for the full path.

### Fixed

- **A background image stays in place when the window moves.** The image
  lies in screen coordinates, but a moved window kept its old pixels: the
  image travelled with the window, and every line written afterwards showed
  a seam against the rest until the whole window was repainted. A move now
  repaints the window. Older versions had it as well.
- **A display scaling change no longer shrinks the terminal.** Changing
  Windows' scaling while a window was open (100 % to 150 % and back) could
  leave it at 22 x 78 instead of 24 x 80: Windows sometimes resized the
  window before telling it the new scaling, and the grid was recomputed
  with the old font. Such a resize now waits for the new fonts. Seen
  mostly with the Direct2D renderer, possible with GDI too; 0.85.1.13 had
  it as well.
- **A colour or attribute with a colon no longer swallows its neighbours.**
  An SGR sequence holding any `:` (`ESC [ 1 ; 38:2::10:20:30 ; 4 m`) was
  dropped whole, so bold and underline beside it were lost too. Unknown
  colon forms (curly underline `4:3`, underline colour `58:...`) are now
  skipped on their own.
- **Two session files for one name no longer get mixed up** (follow-up of
  hknet/KiTTY#59). When two files decode to the same session name - old
  KiTTY's `srv%20(web).ktx` beside `srv (web).ktx` - the list, opening and
  kageant's menu could each pick a different one. One rule now decides
  which file a name means; the other file is a red row under its real
  file name, with Show in Explorer and Rename..., until it is renamed.
  Opening such a session reports this in the new terminal (a NOTE line) and in
  the Event Log.
  Looking up a session name that has no file no longer scans the whole
  session folder: only files written with another escape are looked at.
- **"Disable focus reporting" works again, as in old KiTTY.** The box
  (Terminal > Features, `NoFocusReporting`) did nothing: 0.85.1.13 sent
  focus reports (`ESC [ I` / `ESC [ O`) to every program that requested them,
  ticked or not. Ticked, it now stops them. New sessions have it unticked,
  so vim, tmux `focus-events` and far2l get the reports; a stored value is
  honoured - sessions saved by 0.85.1.12/13 stored it ticked, so untick it
  there to get the reports.
- **A selection that ends over a link no longer opens it.** A link opened
  whenever the mouse button was released over it, so selecting text by
  dragging onto a URL launched the browser. It now opens only for a click:
  the button pressed and released on the same cell.
- **A key with no key code no longer fires unassigned shortcut actions.**
  Injected input can carry virtual key 0, which every action without a key
  matched (Full screen, for one). Real keyboards never send it.
- **A session file written by old KiTTY or PuTTY with an escape in its
  name opens again.** `myserver.example.com%20(web).ktx` was listed as
  `myserver.example.com (web)` but could not be opened under that name;
  the same held for `%E4` and other `%xx` escapes, folders named that way
  and a `%` written by hand. Such a file is now opened and saved in place
  under its old name (hknet/KiTTY#59).
- **A named proxy file without a final line break keeps its last value.**
  In the folder store the last line was read as empty, so a hand-written
  `ProxyPort\22\` came out as port 0.
- **The help for ZModem through WSL describes every field and the right
  options.** It said to set the session's rz/sz options to `-e rz` and
  `-e sz`, which dropped rz's and sz's own `-e -v`. Put `-e rz` and `-e sz`
  in front of the existing options instead: `-e rz -e -v` and `-e sz -e -v`
  with the defaults.

## 0.85.1.13-beta — 2026-10-05

### New

- **OSC 8 hyperlinks are clickable.** A program on the remote host
  can mark text as a link to a target. Such a link opens at once only when its
  text is also its target and is a http, https, ftp or mailto address; any
  other link displays its target and requests a confirmation. Window > Hyperlinks switches
  OSC 8 hyperlinks (`HyperlinkOSC8`) and the URL detection by regular
  expression (`HyperlinkScan`) per session; both are on
  (cyd01/KiTTY#441).
- **Hovering an OSC 8 hyperlink shows its target. Look-alike links are
  caught.** The target of an OSC 8 link appears in a tip under the pointer
  (`HyperlinkPreview`, on). A short web target the tip has shown opens
  without confirmation. The confirmation shows the host on a line of
  its own and marks in red a text reporting another host and a punycode host.
  A web address with a host written as a number or encoded is not opened.
  One that logs in with a user name before the host gets a red line showing
  host and the user, with the password shown as `****`. A target whose query
  carries an address of another owner (a redirect) gets a red line displaying
  that host. Links the regex finds follow the same number and user rules.
  Window > Hyperlinks > "Confirmation before opening a link" chooses Always,
  When the link looks risky (the default) or Only for non-web links (`HyperlinkConfirm`).
  Refused targets stay refused in every mode.
- **A right click or a Ctrl+click on the minimize button sends a window to
  the tray, and the tray can be the launcher.** Application > KiTTY++ Settings > Terminal
  chooses where a window sent to the tray goes: into the launcher while one
  runs (the default), always its own tray icon, or always into the launcher,
  where it is listed in Open Sessions instead of holding an icon of its own
  (`[KiTTY] traymode`) (hknet/KiTTY#54, cyd01/KiTTY#467).
- **The launcher's Open Sessions stays readable with many windows, and a
  window can have a name.** Each entry shows the saved session (or
  `user@host`) first and the live title after it; hidden windows come first
  with a bullet, visible ones later with a tick, alphabetical within
  each group, and the title counts them - `Open Sessions (12, 7 hidden)`.
  Above 25 windows the sessions of a folder share a submenu, and a unique
  first letter is the entry's keyboard key. Choosing a window that sits
  behind its own tray icon brings it back. A window whose connection closed
  or dropped is marked "(disconnected)" and stays choosable. **Terminal
  Name...** in the system menu's Window submenu - or a right click on the
  window's entry in Open Sessions, for a hidden window - puts a name in
  front of the window title and of its launcher entry; it is only live with the
  current window and is not saved (hknet/KiTTY#54).
- **A window's name reaches the far end, to re-attach tmux or screen.**
  `%KITTY_WINDOW%` (the window's name, else the session name, from the
  second window on with a number: `db`, `db-2`), `%KITTY_SESSION%`, `%KITTY_USER%`, `%KITTY_HOST%`,
  `%KITTY_PORT%` and `%KITTY_HWND%` are replaced on every connect in the
  environment-variable values (the server needs `AcceptEnv KITTY_*`), the
  SSH remote command and the auto-command. The number is the lowest free
  one, never shared by two open windows, and survives a Windows restart
  (`-winslot <n>`); the session's "Terminal Name base" (Connection > Login
  > Environment) replaces the session name (`mon`, `mon-2`) and expands
  Windows variables (`%USERNAME%-mon`). A
  window named with `-winname <name>` or "Terminal Name..." sends its name
  instead, and the Restart Manager brings it back under that name. The
  setup, server side included, is in
  [docs/TERMINAL-REATTACH.md](docs/TERMINAL-REATTACH.md) (cyd01/KiTTY#473).
- **The configuration window is titled "KiTTY++ Configuration" (Change
  Settings: "KiTTY++ Reconfiguration"), and the
  SUPDUP and Rlogin panels can be hidden.** Application > Config Window >
  Tree Navigation has "Display SUPDUP" and "Display Rlogin"; a cleared box
  drops that panel from the Session tree unless the session in the box uses
  the protocol (`[ConfigBox] supdup`, `rlogin`). A renamed class
  (`KiClassName`) keeps its own name in the title.
- **Start the launcher from the configuration box.** Application > KiTTY++
  Settings > Launcher ends with "Start Launcher at Login" - the same
  setting as the launcher menu's "Start at login" - and a "Start Launcher
  Now" button, greyed while a launcher runs (hknet/KiTTY#54).
- **One exit confirmation for windows closed together.** The taskbar's
  "Close all windows" used to raise one "Are you sure...?" per KiTTY++
  window; now one box covers them all - "Are you sure you want to close
  these 12 sessions?" - and its answer closes or keeps every one of them.
  A window closed alone keeps its usual confirmation.
- **"Show next window on close" in the launcher.** With "Show one window at
  a time" ticked, a second entry under it brings the next window up by
  itself when the shown one is closed: the one shown before it, else the
  first entry of Open Sessions. Ticking "Show one window at a time" now
  applies at once: the topmost visible window stays and the others are
  hidden, where before it waited for the next choice from the list.
- **File and folder settings expand Windows environment variables.** A log
  file name, a key file, the background image, the bell sound, the download
  and upload folders and the helper-program paths can use `%OneDrive%`,
  `%USERPROFILE%` and the like - `%OneDrive%\Kitty-Logs\Kitty.log`, for
  instance. The variable is resolved when the file is used; the setting keeps
  it as typed. An unknown `%name%` stays as it is, so nothing that worked
  before changes (cyd01/KiTTY#472).
- **Windows hidden from the launcher show themselves again at launcher-end.** A
  window hidden from the launcher's menu has no taskbar button and no tray
  icon; when the launcher is killed or crashes, it now shows itself again
  after 3 seconds. Application > KiTTY++ Settings > Launcher sets the delay;
  0 keeps hidden windows hidden until a launcher is started again
  (`[Launcher] unhideafter`).
- **The remote command can name an SSH subsystem.** A checkbox under Remote
  command on Connection > SSH sends it as a subsystem request instead of a
  command line; it is saved with the session, and the pty still follows the
  TTY panel. klink's `-s` already did this; its help and the manual now
  state that `-t` adds a pty to it (cyd01/KiTTY#493).
- **Old session logs can be deleted automatically.** Session > Logging has
  two new settings under the rotation row, "Delete logs after [ ] days" and
  "Keep logsize below [ ] MB", both off by default. They delete only files
  this session's log name could have produced, in the log's own folder,
  oldest first - never the open log or a file another program has open - and
  run before the session starts and after it ends; each deletion is noted in
  the Windows Application event log (cyd01/KiTTY#439).
- **Synchronized output (private mode 2026).** A program that wraps a redraw
  in `CSI ? 2026 h` ... `CSI ? 2026 l` gets it on screen as one frame, never
  half-drawn. The hold ends at the reset, on a resize, on a terminal reset
  and at a per-session limit, Terminal > Features "Synchronized output (mode
  2026) max hold, ms" (200 by default, 0 turns the mode off);
  `CSI ? 2026 $ p` (DECRQM) reports the mode.
- **Hyperlinks can be underlined only under the mouse.** Window > Hyperlinks
  "Underline hyperlinks" is now Always, On hover or Never
  (`HyperlinkUnderline` 1, 2, 0). On hover underlines the whole link under the
  pointer, including every piece of an OSC 8 link that shares its `id=`.
- **kageant can be locked.** The tray menu's Lock agent keeps the keys loaded
  but neither offers nor uses them until Unlock agent. Settings > Security,
  "When Windows locks": keep the agent working (the default), lock the agent,
  or re-encrypt the keys. A disconnected remote desktop counts as locked.
  Re-encrypted keys that have a key file require their passphrase when Windows
  unlocks, the others on first use.
- **`ssh-add -x` / `-X` lock and unlock kageant**, when Settings > Security
  "Allow locking the agent over IPC" is ticked (off by default). A notice
  names the program that locked, and the tray's Unlock agent clears its lock.
  The lock does not survive a restart of kageant.
- **Session folders are folder paths, in both stores.** A session's name is
  its folder path plus its name, `Linux\web\srv01`. The folder store keeps it
  as the file `Sessions\Linux\web\srv01` (a session folder that can live in
  Git), the registry as one key. The same name can exist in two folders. The
  session list nests: inside a folder its subfolders are rows, `..` goes up
  one level, and New folder inside `network` creates `network\test`. Renaming
  or deleting a folder moves its subfolders with it; a session that moves
  keeps its saved password, jump list entry and launcher entry, and sessions
  that name it as SSH jump host are updated and listed. `-load
  Linux\web\srv01` works in both stores, and in klink, kscp and ksftp for the
  registry store, and so does the path in an SSH jump host field and in a `kitty://` link. A bare
  name loads the one session of that name; when several folders hold one,
  `-load` ends with an error naming them (exit code 1) and a jump host fails
  the connection rather than look the name up as a host. Sessions filed by
  their Folder value only keep working by their bare name (hknet/KiTTY#55).
  `kitty://` links take the path with `/` (`kitty://Linux/web/srv01`) and
  are percent-decoded: a `%` in a session name is written `%25` in a link.
- **Only session files are listed, and session files can carry a suffix.**
  The folder store lists a file only when it holds a `HostName` or
  `Protocol` setting, in either file format; dot-files and dot-folders
  (`.git`, `.gitignore`) are never looked at, so a README or a log beside the
  sessions stays out of the list. `[KiTTY] sessionsuffix` (Application >
  Config Window > Session Panel, "Session file suffix") adds an ending such
  as `.ktx` to every session file name; the list shows the names without it.
  A session file without the suffix is still listed and gets it on its next
  save, a save whose file name is already another session's is refused, and
  changing the suffix offers to rename the existing files (hknet/KiTTY#56).
- **Folder store: the host-key folder can be set, and classic KiTTY's
  putty.conf is taken over.** Storage & Backup, group "This KiTTY++", has a
  "Host keys folder" field with a folder picker (`[KiTTY] sshhostkeys`; in
  the registry store it shows the registry key, read-only); `keysuffix` adds
  an ending to host-key file names. A putty.conf's `Sessions`,
  `sessionsuffix`, `SshHostKeys` and `keysuffix` are copied into kitty.ini
  once and kitty.ini rules from then on; putty.conf itself is left as it is
  (hknet/KiTTY#56).
- **Organize sessions: move many sessions between folders at once.** A
  window with the folder tree on the left and the selected folder's sessions
  on the right (Ctrl+click, Shift+click, Ctrl+A): Move to..., drag and drop
  onto a folder, Rename (a session or a folder), New folder, Delete folder and
  Arrange.... Each move carries the saved password, the jump list and
  launcher entries and the jump-host references along; a name already taken
  at the destination moves nothing and is named. Opened with "Organize..."
  under the session list's Del folder, or Application > Migration
  "Organize sessions..." (hknet/KiTTY#55).
- **Arrange: sessions filed by their Folder value move to their folder
  path.** Available in Organize sessions. Offered once when the
  configuration window opens, only on a store (registry or folder store)
  where such a session's folder path is already taken by another session.
  A session whose path is taken stays as it is and is named in the result;
  the others move. The registry is backed up first (hknet/KiTTY#55).
- **Deleting a folder that holds sessions puts up the question where they go.** The box
  offers the root (preselected) or any other folder; subfolders keep their
  place below the destination, and a name already taken there stops the
  delete before anything moves. Session list and Organize sessions alike
  (hknet/KiTTY#55).
- **Migration copes with nested session folders.** Make portable copy writes
  the copy's sessions into folders, Take folder store reads every subfolder
  (and the store's own `sessions`/`sshhostkeys` location and suffixes), and
  Export all writes a session named like a Windows device (`CON`) under an
  escaped file name. Import of old KiTTY Folders lists only real session
  files inside Sessions too, and a "Suffix to remove from file names" field,
  filled in from the old store's putty.conf, shows the names as they will be
  imported (hknet/KiTTY#55, hknet/KiTTY#56).
- **Desktop notifications from the host (OSC 9, OSC 777, OSC 99).** A
  program on the host can show a notice near the clock, titled with the
  session's name. Terminal > Features, "Desktop notifications (OSC 9, 777,
  99)": Off, When not focused (the default) or Always (`HostNotify`); a
  program can request less, never more. OSC 99 ids, chunks, base64,
  urgency, display time, `p=close`, `p=alive`, `p=?` and the click and close
  reports are supported. At most one notice every 2 seconds per window.
- **Taskbar progress (OSC 9;4).** A program on the host can show progress
  on the window's taskbar button, as in Windows Terminal; it is cleared when
  the session ends. Terminal > Features, "Show progress on the taskbar button
  (OSC 9;4)", on by default (`TaskbarProgress`).
- **far2l gets its keys and the mouse as far2l events again**, as in classic
  KiTTY. While far2l has its terminal extensions on, every key press and
  release goes to it with left/right Ctrl and Alt, Shift, the lock states,
  virtual key, scan code and the character the layout gives, so
  Ctrl+Shift+arrows and similar combinations work. Mouse buttons, wheel and
  moves follow where far2l requested the mouse; Shift+mouse still selects
  locally. While far2l's key events are on, KiTTY's own shortcuts are off.
  The title then ends in `[far2l keys]`, and a notice shows when they turn
  on and off.
  A terminal reset ends the extensions (hknet/KiTTY#57).
- **far2l shows images in the window**: far2l's image viewer and anything
  else that places pictures through the far2l extensions. Raw RGB/RGBA, and
  PNG/JPEG on Vista and later; moved, rotated, mirrored and deleted by far2l;
  over the text, not scrolling with it, in both renderers. Per session:
  Window > Copy & Paste > Remote clipboard "Show far2l images", on by
  default (hknet/KiTTY#57).

### Changed

- **The configuration box's Cancel button reads Exit before a session.**
  It ends the program there; the Application settings are already saved as
  they change. Mid-session (Change Settings) it still reads Cancel. Exit has
  no Alt key, since its letters are taken on the panels; Cancel keeps Alt+C.
  Esc works for both.
- **A registry session whose name contains `\` is now a session in a
  folder.** `DOMAIN\user` or `prod\db01` saved by an earlier version is read
  as the session `user` in folder `DOMAIN` (`db01` in `prod`): it lists
  inside that folder, its `Folder=` value is ignored and corrected on the
  next save. `-load DOMAIN\user` still loads it (hknet/KiTTY#55).
- **The session list's messages no longer block the configuration
  window.** They used to lock it until they were closed; now they open as
  windows of their own and the configuration window stays usable while they
  are open. That holds for a save refused because the name is taken, a move
  refused because the name already exists at the destination, and the list
  of updated jump hosts, and for the question whether to rename sessions to
  the new suffix, whose default answer is now No (hknet/KiTTY#55,
  hknet/KiTTY#56).
- **kageant's Saved Sessions menu shows the session folders and the folder
  store's sessions.** One submenu per folder, nested as the folder tree,
  sorted by name with numbers in order. With `savemode=dir` it lists the
  session folder (`sessions=`, `sessionsuffix=`) instead of the registry, and
  a session is started by its full path. It lists up to 3584 sessions, not
  256 (hknet/KiTTY#55).

- **Scrolling output costs less.** Rows that only moved up are shifted on
  screen instead of drawn again, so only the new lines are painted. A
  maximised window taking 200 lines per second paints each frame in a fifth
  of the time with GDI and uses a third of the CPU; Direct2D gains less.
- **Output reaches the screen several times faster.** Plain text is now
  written a run at a time instead of one character at a time, and lines that
  scroll into the scrollback are compressed once output goes quiet, so a
  burst larger than the scrollback no longer compresses lines only to drop
  them again. 40 000 lines scroll through in about a quarter of the time with
  Direct2D and a sixth with GDI; plain ASCII is about 60 % and Unicode about
  30 % faster in the other kitty's throughput benchmark.
- **Non-ASCII text costs less to draw.** Both renderers now keep the width
  of each character per font instead of measuring it again on every frame. A
  maximised GDI window taking 200 lines per second of non-ASCII text updates
  each frame in about a third less time.
- **Updates that change part of the screen cost less.** Each update now
  compares only the rows the terminal wrote since the last frame instead of
  every cell of the screen. Plain text marks only the columns it wrote. At 200
  lines per second this takes about a third off the update time outside
  drawing. A cursor blink or a progress line no longer compares the whole
  screen. Direct2D copies only the changed area to the back buffer, GDI sets
  only the text style that changed, and a Direct2D window no longer waits for
  frames while it is resized.
- **Helper programs are checked before they receive the session's login.**
  `kscp.exe` and `klink.exe` beside `kitty.exe` start only as the KiTTY++
  programs of this release. Another kscp, PuTTY's pscp, rz and sz start at
  once when they carry the KiTTY++ signature. Windows' own programs (such as
  `wsl.exe` for ZModem through WSL) start at once when a Windows catalog lists
  them. Otherwise a box shows the file and its signer the first time. Yes
  remembers that exact file (`[TrustedHelpers]`). A file with a broken
  signature is not started.
- **The Ctrl+F5 confirmation no longer holds up the terminal.** Output keeps
  arriving while the box for the clipboard command is open.
- **Change Settings keeps the session running.** Output, transfers and
  keepalives go on while the box is open. Cancel leaves the session's
  settings untouched. Closing the window closes the box with it.
- **The clipboard write confirmation no longer holds up the terminal.** With
  remote clipboard writes set to Ask, the box is now a Yes/No box on the
  session's window with No as the default, so an Enter typed as it appears no
  longer allows every write. The write waits for the answer while output keeps
  arriving. An OSC 5522 program gets DONE after Yes and EPERM after No.
- **The clipboard read box no longer holds up the terminal.** Output keeps
  arriving while it is open. Allow sends the clipboard as the box showed it,
  even if something else was copied meanwhile.
- **Detected links cost less while output scrolls.** The search for web
  addresses now runs only over the lines that changed and reuses what it found
  in lines it saw before. A link that only scrolled keeps its underline
  instead of being drawn again. With a screen full of links at 200 lines per
  second the search takes about a fifth of the time.
- **Send to tray goes into the launcher while one runs.** Until now it always
  gave the window a tray icon of its own; with a launcher running, the window
  is now hidden into it and listed in its Open Sessions. Application > KiTTY++
  Settings > Terminal > "Tray icon per window" (`[KiTTY] traymode=own`)
  keeps the old behaviour (hknet/KiTTY#54).
- **Settings that have no effect are greyed in the configuration box.** On
  Session > Logging everything below the logging type is greyed while it is
  None, and the rotation and retention rows while the log file name has no
  time code. In KiTTY++ Settings the script file types, the fallback font
  list, the slideshow interval and the reconnect wait are greyed while their
  switch is off. A greyed field keeps its value.
- **"System menu (off hides all buttons)" is now "System menu",** and
  "Allow closing", "Minimize button" and "Maximize button" are greyed while
  it is off - Windows draws no caption button without a system menu.
- **The Terminal & Printing leaf is now "Terminal", with Font Fallback and
  Printing as leaves of their own.** Under Application > KiTTY++ Settings,
  Terminal holds the title bar settings and the terminal features, and the
  title bar and font fallback groups left Appearance for it. The stored keys
  are unchanged; the manual's Font Fallback page now describes what GDI and
  Direct2D each do with a character the terminal font lacks.
- **A left click on the launcher's tray icon opens its menu at once.** It
  used to wait half a second in case a double click followed. A double click
  still opens a new configuration box, and a click on the icon while its
  menu is open now closes the menu.
- **The launcher's tray menus open at the tray icon.** They opened at the
  mouse pointer, so a menu opened from the keyboard appeared wherever the
  pointer happened to be. Both menus now open beside the icon,
  away from the taskbar edge; without a visible icon they still open at the
  pointer.
- **kageant's tray menu is shorter.** "New Session" is now "Quick Connect"
  and opens the configuration box on Default Settings, ready for a host
  (`kitty -quickconnect`). "View Keys" is now "Agent Keys & Configuration".
  Adding keys and Help are in the key window already. Remove All Keys and
  Re-encrypt All Keys moved to a right-click menu on its key list.
- **far2l reads the clipboard only right after a paste.** A far2l session
  gets the Windows clipboard only within 5 seconds of a paste sent from
  this window (Ctrl+V, Shift+Ins, a menu or mouse paste), as far2l's own
  terminal does. Any other read gets an empty clipboard and an Event Log
  line; every served read is in the Event Log and marked in the title bar.
- **The far2l clipboard question is a box of its own, with "Always allow
  this far2l".** It no longer holds up the window and names reading as well
  as writing. A far2l allowed always opens the clipboard without the
  question in that session (`Far2lClientIds`); Window > Copy & Paste >
  Remote clipboard can clear the list.
- **far2l: more of its terminal extensions.** A far2l copy keeps all its
  formats on the clipboard together (the vertical-block mark, HTML as the
  Windows HTML format). Large copies arrive in parts, and far2l can detect an
  unchanged clipboard without reading it again. Alt+F9 in far2l maximises
  and restores the window, from the real largest size on its monitor.
  Focus reports (`ESC [ ? 1004 h`) are answered.
  far2l's notifications show as the desktop notifications from the host
  do, under the same setting.
- **Ctrl+Tab switches only between windows that have "Switch Terminal
  Windows using Ctrl+TAB" on.**
- **Session lists sort by the name they display, numbers in natural order**
  (`a8` before `a78`): the launcher's menu, the configuration box and
  Organize sessions.

### Fixed

- **A screen of links scrolls at the display's rate with Direct2D.** The
  rows whose link underline changed were painted again in a frame of their
  own after each frame, which Direct2D held for the next refresh: a screen
  of links scrolled at half the rate. Those rows now go into the next
  regular frame.
- **Steady output shows a frame every refresh.** Frame pacing (`framepace`
  auto) drew a frame every 18 ms on a 60 Hz display and lost 4-5 refreshes
  a second. It now aims each frame at the middle of the refresh period
  Windows reports: 59-60 frames/s on both renderers at 200 lines/s, at the
  same CPU. A frame that takes a third of the period and more to paint (a
  maximised GDI window) starts just after the refresh instead: 38-54
  frames/s there, up from 31-34.
- **far2l gets the clipboard after you allow it.** With the far2l clipboard
  set to Ask, the default, an OK in the box was sent back to far2l as a
  refusal. far2l then used its own clipboard for the rest of its run.
- **far2l requests follow the protocol more closely.** A request with ID 0
  gets no reply, a request before far2l announces itself is ignored, and
  an unknown request is answered with an empty reply.
- **far2l no longer hangs on a request over the size limit.** A far2l
  request larger than the clipboard size ceiling (ClipboardMaxMB) was
  dropped without an answer, and far2l waited forever. It is still
  dropped, but answered as failed (hknet/KiTTY#57).
- **A window closed maximised opens maximised again.** With "Save settings
  on exit" it kept its old position but the maximised size, so it opened
  too large for the screen. It now keeps the size from before the maximise.
  "Remember window position" now remembers the maximised state too, and
  un-maximising returns the window to its place.
- **Get File's Save-As box opens in the download folder.** For one named
  file it opened in the folder last used with KiTTY++, or in Documents,
  whatever the download folder was set to.
- **Get File's debug log no longer shows the password.** When no private
  password file could be made, the password went on kscp's command line, and
  Get File logged that line unblanked; Send File always blanked it.
- **Send File no longer fails now and then with "no such file".** The chosen
  file's path could reach kscp with stray characters after it, depending on
  leftover memory, so the same upload sometimes worked and sometimes did not.
- **A portable copy no longer deletes settings from the registry.** When a
  portable copy (`savemode=dir`) retired old settings, it also deleted them
  from the registry, where an installed KiTTY++ keeps its settings.
- **URLs on newer top-level domains are found whole.** The default
  expression took a fixed list of domains or two letters, so
  `https://pi.dev/changelog` was found as `https://pi.de`. It now takes any
  domain of two or more letters. A session whose custom expression is an
  old KiTTY default gets the new one when it is loaded.
- **Non-ASCII text printed to the "Windows clipboard" printer is no longer
  mangled.** The printed bytes were put on the clipboard as ANSI text, so
  UTF-8 such as "£500" or "€100" pasted as "Â£500" / "â‚¬100". They are
  converted from the session's character set now (cyd01/KiTTY#494).
- **A window chosen in the launcher's Open Sessions list comes to the
  front.** With "Show one window at a time" on, the chosen window could stay
  behind other windows. The launcher now brings it forward itself, and
  restores it if it was minimised.
- **The launcher shows the windows it hid when it closes after the
  workplace notice.** Its other ways of exiting already did.
- **Choosing Direct2D no longer switches window transparency off.** The
  renderer setting still stored `transparency=no` while the checkbox stayed
  ticked, although a translucent window has been painted with Direct2D for
  some time.
- **The "saved as you change them" footer of the KiTTY++ Settings panels no
  longer disappears on a resize.** On a scrolled panel, such as Appearance, a
  resize put it below the visible area. In dark mode its frame now fits the
  sentence as it does in light mode.
- **The Session panel's Save button is greyed while the session name is
  empty, and the Broadcast console's Send button outside the Live view.**
  Both were meant to be greyed and never were.
- **`[FontFallback] override=` now works with the Direct2D renderer too, and
  `active=no` now turns it off there as well.** Windows' own font
  substitution still keeps drawing under both renderers regardless of the
  switch.
- **kageant's tray menu follows a display theme change made while it runs.**
  Its key list did, but the menu kept the theme kageant started with until a
  restart.
- **A session named `CON`, `NUL`, `COM1` or another Windows device name, or
  one ending in a dot or a space, can be saved in the folder store.** Such a
  name could not be a file name, so the session could not be saved.
- **The launcher lists up to 4096 sessions and reports how many it left out.**
  It stopped at 1024 without a word; past 4096 the menu now ends with
  "(N more sessions not shown)" (hknet/KiTTY#55).
- **A Direct2D window recovers from a graphics driver update or a GPU
  reset.** It re-creates its drawing device at the next frame and repaints
  the whole window. After three failures in a row, each within five seconds of the
  last, it moves to
  Windows' software renderer (WARP) for good and writes one line to the
  event log.
- **Direct2D no longer draws text at the old size after a font, zoom or DPI
  change,** and no longer stops drawing text when its font cache is full.
- **A session that ends while the system menu is open or the window is
  being moved now closes its window** with "Close window on exit"; the
  window used to stay open.
- **Dimming a Direct2D window no longer freezes it on its last frame.** A
  Direct2D window that may be transparent is layered from its creation; one
  opened opaque stays opaque, and a transparency change applies to the next
  window. `/transparency` acts on the terminal window instead of the console.
- **An old session keeps its "Response to remote title query" setting.**
  A session saved before that setting existed carries it in the old
  `NoRemoteQTitle` key, which the loader dropped; it reads it again.
- **The generated kitty.ini describes the `savemode` default correctly:**
  the registry for `kitty.exe`, the folder store for `kitty_portable.exe`.

## 0.85.1.12-beta — 2026-09-23

### New

- **A cut list entry shows its whole text on mouse-over.** In
  the configuration box's lists with columns - Applications, Host keys, the
  shortcut editor, Broadcast, the old-folder import - that is the one cell
  under the mouse; in a plain one-column list, such as the pinned host keys
  on Connection > SSH > Host keys, it is the row. The text appears over the
  entry itself, as it does in Explorer, and follows the dark theme.
- **The launcher opens a whole folder of sessions.** A right click on a
  session folder in the tray menu offers "Open all sessions in this folder";
  it opens the sessions directly in that folder, one after the other, after
  a confirmation when there are more than eight. It works on a folder inside
  a folder too.
- **Folders inside folders show as nested submenus in Saved Sessions.** A
  folder name with a backslash in it - `work\customers` - was one flat entry
  with the whole name in the terminal's Saved Sessions menu, while the
  launcher already showed a submenu inside a submenu. Both menus have the
  same shape now, subfolders before sessions.
- **The programs follow a Windows light/dark switch while they run.** With
  the colour theme on "follow the system", an open dialog of any program, the
  terminal's menus and the launcher's tray menu change with Windows at once;
  they used to keep the theme they started with until the next activation
  or restart. A fixed dark or light theme stays as it is. The launcher also
  follows a theme change made in the configuration box without a restart.
- **The launcher and kageant tell of a new release while they run.** Both sit
  in the tray for days, and the launcher looked for an update only when it
  started. It now looks again after every 24 hours and announces a newer
  release as it does at its start - balloon, tooltip, menu entry - once per
  release. kageant holds the private keys and does no networking: shortly after
  its start and then once a day it reads the answer the terminal or the
  launcher stored, and shows a notice, a tooltip line and an "Update
  available" entry in its tray menu. That entry starts the `kitty.exe` beside
  it with the new switch **`-update`**, which opens the updater and exits; a
  `kitty.exe` that is not one the agent can verify requires confirmation to start.

- **A proxy for the run, on the command line: `-proxytype`, `-proxyhost`,
  `-proxyport`, `-proxylocalhost`, `-proxyuser`, `-proxypwfile`.** kitty,
  klink, kscp and ksftp take them; `-proxycmd` was the one proxy option the
  tools had. The type is `socks4`, `socks5`, `http`, `telnet`, `cmd` or `ssh`
  (a jump host); the password is read from the first line of the file, as
  `-pwfile` reads the session's, and a line KiTTY++ wrote in one of its
  protected forms is read through the same reader - in `kitty.exe` a
  master-password wrapped one included; klink, kscp and ksftp read the plain
  and the DPAPI form and refuse a master-password wrapped line ("unable to
  read a password from file"), since they have no way to be given the master
  password. A jumphost/proxy that has no stored password can so be passed
  from a script without a prompt.
- **Send File and Get File go through the connection's proxy.** The `kscp`
  the terminal starts was given the host, the port and the login and nothing
  about the way there, so behind an SSH jump host, a SOCKS or HTTP proxy, a
  named proxy or workplace proxy mode it dialled the host directly and failed
  wherever only the proxy reaches it. It is handed the terminal's own
  connection now, with the options above, the proxy password in a private
  file like the session's. An older `kscp` set as the helper is given the
  line it always was.

### Changed

- **`kitty.exe -h` without a console opens a window that scrolls.** The
  option list has grown to some eighty lines, and the message box that showed
  it when there was no prompt to print to grew with it, beyond a small screen.
  It comes in the window of the `/help` command list now - resizable, with a
  scroll bar, its place remembered - and that window is titled "KiTTY++
  internal commands".
- **The columns of the configuration box's lists fit their text.** The
  columns had fixed shares of the list's width, which cut a short value
  while the column beside it had room to spare: on Application > Security >
  Applications the version number ran into the Signature column. A column
  whose text is cut now takes the width it lacks from the columns that have
  some left, and a list that was never cut looks as it did. Where the texts
  do not all fit, the short columns stay whole and the long ones - a host
  name, a fingerprint - are cut.
- **Session > Connection > Transfers is now "File-Transfer-Settings",** and
  its panel is titled "File-Transfer Settings for this Session". The notes
  on other panels that point to it, the manual and the documents follow. The
  panel's internal path is unchanged, so `-cfgpanel "Connection/Transfers"`
  and a remembered panel keep working.
- **"Enable ZModem transfers in every session" moved to Application >
  KiTTY++ Settings > Transfers & Tools > ZModem.** It is a setting of the
  application and sat on the session's ZModem panel. With ZModem switched
  off, that panel states so beside an "Open App Settings" button that leads
  to the switch; its Download folder note gained an "Open
  File-Transfer-Settings" button.
- **The launcher's Refresh no longer closes the menu.** The session list is
  rebuilt behind the open tray menu, with a small spinner beside "Refresh"
  while it runs, and the menu then shows the new list in place. It used to
  close the menu and open it again.
- **"Rebuild the session list each time the menu opens" is now "Keep my
  hand-edited launcher menu".** The old text promised something the launcher
  never did. The switch decides whether the launcher may rebuild its menu
  from the saved sessions - at its start, on Refresh, and when KiTTY++ saves,
  deletes or imports a session - and the box now names the one reason to
  switch that off. The key is still `[Launcher] reload`; a ticked box is
  `reload=no`. The manual gained "Where the launcher's menu comes from", with
  the menu's place in the registry and in a `savemode=dir` folder and its
  format.
- **"Check for updates when KiTTY starts" is now "Check for updates of
  KiTTY++",** because it is one switch for the terminal, the launcher and
  kageant. "Check for updates now" works with the switch off anyways.
- **The tray tooltips read KiTTY++.** The launcher's reads "KiTTY++
  Launcher", kageant's "kageant (KiTTY++ authentication agent)".
- **"Opened sessions" in the launcher's menu is now "Open Sessions".**
- **The manual's "host name section" explains ADB and what "Bare
  ssh-connection" is.** ADB (a shell on an Android device through the
  local Android Debug Bridge server, the device chosen by the Host Name
  box) had no manual page; "Bare ssh-connection" is described by its use -
  a session into a WSL distribution, a container or a VM on this computer
  through a local command that runs `psusan` there, with no sshd and no
  keys - and by its limit: no encryption, no login, never over a network.
- **"Window unique" in the launcher's menu is now "Show one window at a
  time".** The manual explains what it does: choosing a session in the list
  of open windows hides all the others.

### Fixed

- **"Default Settings" no longer appears in the launcher's menu when it
  carries a folder.** The launcher's copy of the sessions filed Default
  Settings under its folder like any session, and the menu left it out at
  the top level only, so a Default Settings saved with a folder came back
  inside that folder's submenu - and a rebuild put it there again. It is
  left out of the copy altogether now, and a copy an older version wrote is
  filtered at every level (hknet/KiTTY#53).
- **The configuration box no longer flickers white when it opens in dark
  mode.** It was put on the screen before its category tree and its first
  panel were built, so a dark box began with an unpainted light frame. It is
  themed while still hidden and shown once, complete.
- **The launcher's tray icon no longer ignores clicks for seconds after a
  start or a Refresh with many sessions.** Registering the sessions' global
  hotkeys loaded every session's whole configuration; it reads the two hotkey
  settings alone now. With 200 sessions that took close to twelve seconds
  and takes a fraction of one.
- **The launcher respects "Check for updates".** With the switch off it
  still asked for the latest release at every start and announced it. It
  asks nothing and announces nothing now, and a change of the switch takes
  effect without restarting the launcher.
- **A running launcher gets delete notifications.** Deleting in the
  configuration box did not tell the launcher: its
  tray menu kept the entry until Refresh, and the deleted session's global
  hotkey stayed registered. Both deletes tell it now, as saving and importing
  already did, and so do the `-importdir` and `-takefolder` command-line
  runs.
- **A session's stored password is no longer sent to an SSH jump host.**
  With a jump host that has no stored password of its own, the jump host's
  password prompt was the first of the connection, and the automatic login
  answered it with the session's stored password: the target's password went
  to the jump host, was refused there, and the target's own prompt was then
  left to be typed. The jump host's prompt is shown to be typed now and the
  stored password goes to the session's host alone. The same holds for a
  password given with `-pw`. A jump host that happened to share the session's
  password is asked for once; store it as the proxy's password to avoid that.
- **A first start beside an old KiTTY that never saved a session takes the
  PuTTY sessions or the backup after all.** The settings of the old KiTTY
  are copied on the first start, and its empty session list counted as
  "sessions are there", so neither the newest backup was restored nor
  PuTTY's sessions adopted. The sessions are counted now. With such old
  settings present only PuTTY's sessions are taken, so the old host key
  cache stays as it was.
- **A theme previewed in kageant's settings stays while the dialog is
  open.** The droplist shows the choice before OK stores it; a Windows
  light/dark switch, or simply clicking away and back, put the stored theme
  back over it.
- **kageant's own check for a Windows light/dark switch works.** In its
  settings dialog it compared the switch's name in the wrong character set
  and never matched; the tray icon's check was written the same way. Both use
  one shared check now.

## 0.85.1.11-beta — 2026-09-19

### New

- **Every shipped program carries the release integrity stamp now, both
  widths.** The stamp is an Ed25519-signed SHA-256 of the file, checked
  against a public key compiled into that release, and it decides whether a
  program is genuine where Windows cannot judge the Authenticode signature -
  an old Windows without the publisher's root, or a machine with a broken
  trust store. Until now only the 32-bit release carried it, because the
  64-bit `kitty.exe` is UPX-compressed and the section holding the stamp does
  not survive packing; the block is appended to the PE overlay instead, which
  UPX keeps and the signature seals. Application > Security > Applications
  therefore stops showing grey `unverified` rows on a 64-bit install.

### Changed

- **The terminal window's title bar and border follow the Appearance
  setting.** Dark gives them the theme's dark caption like the dialogs; light
  leaves them to Windows. The terminal's own colours are untouched, and the
  workplace-mode green and the clipboard tints still take the frame for their
  moment and return to the theme's frame.

### Fixed

- **Workplace proxy mode read as off by a terminal started through a short
  path.** A terminal started as `C:\PROGRA~1\KiTTY\kitty.exe` did not find the
  arming a launcher started as `C:\Program Files\KiTTY\kitty.exe` held, and
  offered to switch the mode on. Both spellings are the same folder now.
- **The message boxes of a portable start from a read-only medium follow the
  theme.** "Cannot create kitty.ini" and "Unable to create sessions
  directory" were created before the dialog theming was in place and came
  up light on a dark setting.
- **The terminal window's scroll bar follows the dark theme.** It stayed light
  under a dark title bar and border.
- **A dark title bar is redrawn on Windows 10 after theming and after a frame
  change.** Windows 10 recolours a caption only when a window's activation
  changes, so a window themed or reframed at another moment could show a light
  title bar over dark contents.

## 0.85.1.10-beta — 2026-09-17

### New

- **Application > Security > Applications** lists the KiTTY++ programs beside
  the running one and checks each against what it carries - the release stamp
  where this build carries the release's public key, the Authenticode
  signature where Windows can
  verify it - by the rule the programs already apply when starting each
  other: what this KiTTY++ carries, every file beside it must carry too. A
  changed, re-signed, unstamped or other-version file is a red row and an
  event-log line; programs that are not KiTTY++'s are counted, not judged.

### Changed

- **Every program of the 32-bit package carries the release stamp.** Before,
  five did (the terminal, the portable terminal, klink, kscp, ksftp) and the
  new Applications panel read the other five - kageant among them - as a
  WARNING on every 32-bit install. Now all ten are stamped; kageant,
  kittygen and kittygen-cli also verify their stamp at startup like the
  first five, and kitty_pterm and kitty_tel carry it for the panel and the
  release check to verify.
- **Application > Security > Passwords is now "Interactive Login".** The leaf
  holds the one switch about a login typed at the SSH prompts; the old name
  read like the place where stored passwords live. Help links and the
  `userpasssshnosave` key are unchanged.
- **The Clipboard panel's paste-size row fits at the smallest window.** It
  reads "Warn before pasting more than [ ] characters", and the note under it
  says that 0 never warns.
- **The startup clean-up of an orphan master password is gone.** Exporting on
  0.84.1.48-0.84.1.65 created a master password as a side effect, and every
  start since checked for that leftover pair and removed it when nothing was
  wrapped with it. Every install that could have carried the leftover has by
  now been started under a build that cleaned it, so the check no longer runs.
  A pair an earlier build archived in the registry is still read when a
  portable store turns out to depend on it.

### Fixed

- **The two one-shot registry repairs no longer touch a hive that is not in
  use.** The repair of the persisted ShiftedArrowKeys default and the
  SCPAutoPwd migration address the kapper.net hive by name and left their
  done-markers there even when KiClassName pointed the store at PuTTY's hive,
  creating the KiTTY key as a side effect. They now run only when kapper.net
  is the hive in use.
- **A stored session password works again through an SSH jump host**
  (hknet/KiTTY#51). 0.85.1.9 handed the login the jump host accepted to the
  session as the password that worked, so the target then received the
  jump host's password and refused it. The hand-over now knows which
  connection a login belongs to; a proxy's own login never reaches the
  session.
- **"Show old sessions" off again hides them from loading by name.** With the
  switch off, loading an older KiTTY or PuTTY session by name (and from the
  command-line tools) is refused as intended; a recent change had made the
  setting read from the wrong place so the name still loaded.
- **A shown old session is no longer copied into your store just by opening
  it.** Opening a session from an older KiTTY or PuTTY and closing it used to
  leave a copy of its name behind, which then loaded even after the old
  sessions were hidden again.

## 0.85.1.9-beta — 2026-09-15

### New

- **The 32-bit release files check their own integrity at startup.**
  `kitty.exe`, `kitty_portable.exe`, `klink.exe`, `kscp.exe` and `ksftp.exe`
  of the 32-bit package carry an Ed25519-signed SHA-256 stamp of the file as
  it was released, checked with KiTTY++'s own crypto right after the name and
  signature guards - offline, on every Windows the programs run on, Windows
  XP included, where the Authenticode signature cannot be judged. A file
  changed after its release refuses to start with one message reporting the
  finding (`modified`, `bad stamp`, `no stamp`, `truncated`) and one
  Application event-log line. A fresh key pair is generated for every release and
  the private half is destroyed after stamping. Builds you compile yourself
  carry no stamp and no check.
- **Broadcast leaf and send console.** KiTTY++ Settings > Automation >
  Broadcast holds the master switch (`sendcmdmode`), the installation's
  group key as an editable field (`sendcmdgroup`, with Copy and Clear back
  to the derived key), and a send console: the saved sessions that accept
  broadcasts or the open terminals that accept right now, grouped by key,
  a box of commands sent one line at a time to the chosen groups with the
  auto-command pause between lines, and a button that loads the commands
  from a file. `-sendcmdfile <file>` is the command-line twin, one command
  per line, `-sendcmdkey` applies. Session > Broadcast got a note and an
  `open global Settings` button that jumps to the leaf. A terminal that
  actually receives broadcasts carries `(BROADCAST)` in its title.
- **Application Notification.** Application > Security > Application
  Notification holds a text ("Notification:") that every KiTTY++ process
  shows in a notice window at its first window - terminal, launcher or
  configuration window - until you click it; empty = nothing displayed.
  Only one is on the desktop at a time: a second start while one is up
  shows none. It is `notes` in `[KiTTY]` (one line, `\n` for a line
  break); an installed KiTTY's old registry `Notes` value is the same
  setting, so an existing note keeps working. The modal box that used to
  show that value at every start is gone.
- **Verify the download with one pasted line.** README-BETA in every ZIP and
  on the ISO carries the command for Windows 10 and 11 and one for Windows 7
  to 8.1; Windows XP has no native checksum tool, so the README points XP users to
  verifying on a newer Windows first. The 32-bit package also ships
  `SHA1SUMS` for tools that know SHA-1 only (Refs hknet/KiTTY#49).
- **The shortcut editor.** KiTTY++ Settings > Keys & Mouse > Shortcuts lists
  every `[Shortcuts]` action with its key ("Shortcuts for KiTTY++ actions");
  its AutoText leaf lists the key combinations that type a text ("AutoText
  Shortcuts") and states the send rule: the text is followed by Enter unless
  it ends in `\n`, a trailing backslash sends it without the Enter. Click a
  row, press the new combination in the Key field, Save - or Default, Delete,
  New. A combination already in use is refused with the holder named; an
  empty key disables the action; every save is live in the open windows and
  lands in kitty.ini in the `{CONTROL}{F4}` syntax. The five keys that were
  fixed in code are actions with those keys as defaults: `transparencyup`
  (Ctrl+Up), `transparencydown` (Ctrl+Down), `fontup` (Ctrl+Num+), `fontdown`
  (Ctrl+Num-) and `fontreset` (Ctrl+Num 0).
- **One local upload folder, for kscp and kitten transfer.** The `[KiTTY]`
  key `uploaddir` was read and never used, and its panel label, help and ini
  comment called it a remote directory; its code had always checked a local
  folder. It is now "Default Upload Folder:" on KiTTY++ Settings > Transfers &
  Tools (with Locate...; empty = your Documents folder), and Connection >
  Transfers has "Upload folder:" beside the download folder (`zUploadDir`,
  empty = the global one, shown beneath as "Global: ..."). Tools > Send File
  (kscp) opens its file window there, and a plain name a
  `kitten transfer --direction=upload` asks for is looked up there. The
  remote target of an upload is unchanged (OSC 7 directory, fixed remote
  directory, home).
- **Connection > Transfers regrouped, one help topic per group.** "Local
  folders", "Remote directory for uploads", "OSC 5113 (kitten transfer)" -
  the permission choice and "Always open Save Dialog" moved into it, joined
  by "Max transfer size (MB):" (per arriving file, default 1024, 0 = no limit,
  `TransferMaxMB`) and "Allow full path Upload-Requests" (off: a `/C:/...`
  request is refused per file before any dialog, the others continue;
  `TransferFullPath`) - and "Terminal Windows Tools Menu". The
  global defaults of the two live on the new leaf KiTTY++ Settings >
  Transfers & Tools > OSC 5113 (kitten) (`transfermaxmb`, `transferfullpath`);
  a "Global: ... MB" line beneath the session field shows the global value.
  The OSC 7 checkbox carries the note "OSC 7 needs serverside shell support -
  see help for more details", and the help has the bash and zsh lines. The
  KSCP panel opens with two lines that name Send File (kscp, Ctrl+F3) and
  Get File (kscp, Ctrl+F4).
- **"Terminal Windows Tools Menu" per session**: four checkboxes on
  Window > Behaviour - Send File (kscp), Get File (kscp), Start WinSCP,
  Start FileZilla, all on by default. Unchecked, the Tools menu entry is not
  shown for that session and its `[Shortcuts]` key does nothing
  (`ToolsMenuSendFile`, `ToolsMenuGetFile`, `ToolsMenuWinSCP`,
  `ToolsMenuFileZilla`). F1 on Get File opens its walk-through.
- **A dialog for files leaving over the session**: "KiTTY++ File
  Upload request" replaces the general confirm box when the host asks to read
  files. One line per file with its full local path and a checkbox (all
  checked at open), a requested folder walked before the dialog opens so its
  files are listed, a count and total-size line, "Allow selected" / "Deny".
  An unticked file stays listed and is refused when the host asks for it
  (`Permission denied` for that file); Deny refuses all. Resizable, the list
  grows with the window. The dialog for files arriving, "KiTTY++ File
  Download request", is a dialog of its own too: the request text with the
  folder, the red warning line, and "Allow" (the default) / "Change
  folder..." / "Deny"; "Change folder..." opens the folder picker on the
  folder shown and a pick is an Allow into that folder for this transfer
  (with "Always open Save Dialog" on, the picker then does not open a second
  time); Esc and closing mean Deny. The kscp transfer window is titled
  "KiTTY++ transfer - ..." and its failure line names kscp.
- **System notification on finished up-/download** (`transfernotification`
  in `[KiTTY]`, default on, KiTTY++ Settings > Transfers & Tools): the tray
  balloon after a kscp transfer now also follows a ZModem receive or upload
  and a kitten transfer in either direction, which had none; the switch
  gates all of them. The balloon is clickable: for files arriving it names
  where they landed ("1 file saved to D:\Downloads", "3 files saved to
  D:\Downloads\photos") and a click opens that - one file selected in
  Explorer, several files their folder; after an upload the click opens the
  local upload folder.
- **The ZModem leaf under Transfers & Tools** shows where the options and
  the received files are: "Options for rz/sz are session-specific: Session >
  Connection > ZModem." and "Received Files are saved to the download folder:
  Session > Connection > Transfers".
- **The Tools menu shows the keyboard shortcut next to "Start WinSCP", "Send
  File (kscp)", "Get File (kscp)" and "Start FileZilla"** (Shift+F3, Ctrl+F3,
  Ctrl+F4, Shift+F4), the way Windows menus do. The key shown is the one set
  in the `[Shortcuts]` section of `kitty.ini`, and it disappears while
  Shortcuts is switched off on that menu. "Start FileZilla" has a key of its
  own now, Shift+F4 (`filezilla` in `[Shortcuts]`), that works only while the
  menu entry exists. The two file entries were "Send file (pscp)" and "Get
  file (kscp)..." before.
- **The terminal answers the xterm colour queries OSC 10, 11 and 12
  (foreground, background, cursor colour).** vim and neovim use the background
  reply to pick a light or dark colour scheme. Setting a colour over these
  sequences is not accepted. The OSC 4 palette reply, and these three, go to
  the host directly rather than through the local line editor, which could
  hold the answer back until Return. Refs cyd01/KiTTY#488
- **Connection > Transfers: one panel for filehandling.** The session's
  local download folder (empty = the global Download folder, shown beneath the
  field as "Global: ..."; "Locate..." opens the folder picker), "Always open
  Save Dialog", and the permission for transfers the far
  end starts ("Ask every time" / "Ask once per session" / "Never ask"). The
  OSC 7 remote-directory tracking and the fixed remote upload directory moved
  here from the KSCP panel, the download folder from the ZModem panel (same
  key, sessions keep their value). ZModem, Get file and kitten transfer all
  read it. A session without a folder now saves into the global Download
  folder, or your Downloads folder, instead of `C:\`.
- **Tools > "Get File (kscp)" is a menu entry now** (Ctrl+F4 did this
  silently before). The remote path comes from the clipboard: an absolute path
  is used as it is, a bare name is joined to the OSC 7 tracked directory when
  tracking is on, several lines are several files. A folder window opens on
  the download folder, then kscp fetches into the folder you chose. A Windows
  path on the clipboard is refused with a message. The help walks through it
  with examples (The Transfers panel).
- **Get File never overwrites a local file silently.** One file goes through
  a Save-As dialog, with Windows' own replace prompt when the name is taken.
  Several named files whose targets already exist raise one box - Overwrite /
  Keep both / Cancel - before anything is fetched; Keep both saves the new
  copy as "name (1)". A wildcard or folder download lands in a visible
  "KiTTY++ download in progress" folder inside the download folder, held by a
  lock file while kscp runs; each file is then moved out, a clash is saved as
  "name (1)", and the transfer window and the completion balloon say so. A
  staging folder left behind by a crash is removed at the next start and
  before the next wildcard download, unless a download still holds it.
- **The Tools menu greys "Start WinSCP", "Send File" and "Get File" while the
  program behind them cannot be found,** instead of offering a click that ends
  nowhere.
- **FileZilla integration besides WinSCP** (Refs cyd01/KiTTY#501): Tools >
  "Start FileZilla" opens FileZilla on the session's host, user and port, with
  the shared protocol setting (sftp, ftp, ftps, ftpes). The path lives on
  KiTTY++ Settings > Transfers & Tools > FileZilla (`FileZillaPath`); the menu
  entry exists only while that file does. The session's Connection > SSH >
  FileZilla panel holds the additional options and an explicit choice of how
  the session password reaches FileZilla, each option stating its consequence:
  "Ask in FileZilla" (default, no secret leaves KiTTY++), "Temporary
  configuration" (a private predefined-site file FileZilla reads at start,
  deleted a minute later; your own sites are untouched), or "Command line"
  (readable by other processes while FileZilla runs). The panel and the help
  name the preferred way: an SSH key served by the agent, which needs no
  password at all - such a session is started with `--logontype=interactive`,
  so FileZilla connects at once without a password prompt.
- **File transfers over the session (kitty's OSC 5113, `kitten transfer`).**
  With `kitten` installed on the host - and only there; no KITTY_WINDOW_ID,
  no kitty - `kitten transfer report.pdf ~/` saves the file in the session's
  download folder, `kitten transfer --direction=upload ~/report.pdf .` fetches
  one from it. Works through jump hosts, nested ssh, telnet and serial lines,
  because the bytes travel in the terminal stream itself. Whole folders,
  zlib-compressed files, modification times and the read-only bit come
  along; links, the password bypass and rsync deltas are refused.
- **A dialog gates every transfer the far end starts.** "KiTTY file transfer"
  names the folder files will land in, or lists the paths the host wants to
  read; Allow / Deny. How often the dialog appears for arriving files follows
  Connection > Transfers (every time / once per session / never); a request
  to read files from this PC always shows the dialog. Names from the host are taken as a
  file name only: `..`, drive letters, backslashes, reserved device names and
  characters Windows forbids are refused, an existing name gets " (2)"
  appended, and a transfer that stops leaves no half file behind.
- **Every file transfer is in the Event Log**: the request, each file with
  its final path and size, refusals with the reason, and the end or the
  cancellation of the session.
- **The session's WinSCP panel tells where the executable path went** ("The
  path to the WinSCP executable is a global setting.") and its "Open App
  Settings" button jumps to KiTTY++ Settings > Transfers & Tools > WinSCP.
  The session's KSCP panel does the same for the file-copy helper ("The path
  to the File-Copy Helper is a global setting.", "Open App Settings").
- **"Port for file transfers" shows `*` when nothing is set,** which is what
  an empty field always meant: the session's port.
- **"Locate..." beside the download folder** on KiTTY++ Settings > Transfers &
  Tools opens the Explorer folder picker and fills the field.

### Security

- **Passwords are kept encrypted in memory.** The auto-login password, the
  proxy password and a named proxy's password are held in the running
  configuration wrapped with `CryptProtectMemory`, scoped to the process, and
  decrypted only into a buffer that is wiped as soon as the value has been
  used - at SSH login, at proxy authentication and in the configuration box.
  The settings a new window inherits from Duplicate Session or the launcher
  carry the passwords wrapped for the logon instead of in the clear, and the
  new window re-wraps them for itself. Send/Get file hands `kscp`/`ksftp` the
  password in a private temporary file, deleted after the start, instead of
  putting `-pw` on the command line. A helper that declares in its version
  resource that it reads a protected password gets the value in the same
  at-rest form a stored password has; every older one - an installed `kscp`
  from an earlier release, or a stock PuTTY `pscp`/`psftp` - gets the plain
  line its `-pwfile` has always expected. The password is off the command line
  either way, and it is the binary that is asked, not its file name. Where no
  private file can be created at all the password falls back to the command
  line as before, and a capable helper is handed the protected form there too:
  `-pw` now accepts that form as well as a plain password. The transfer window
  reports in one line how the password travelled and prints nothing for a login
  by key or through the agent. An old Windows Version
  without `CryptProtectMemory` keeps the passwords as before and names the
  missing feature in the session's one-line report.
- **The programs refuse to start under a foreign file name.** Every KiTTY
  program checks its own file name and exits unless it begins with its own
  program name - `kitty`/`putty`, `klink`/`plink`, `kscp`/`pscp`,
  `ksftp`/`psftp`, `kageant`/`pageant`, `kittygen`/`puttygen`. The PuTTY name
  is accepted for each, because a tool that expects `putty.exe` or `plink.exe`
  is routinely pointed at a renamed KiTTY. Only the beginning is checked
  and case is ignored, so `kitty (1).exe`, `kitty-0.85.exe` and the portable
  build still run; a copy under a throwaway name shows one message box on an
  interactive desktop, writes one Application event-log line where there is
  nobody to click it, and exits 1. This removes the
  renamed-signed-tool use that detection heuristics score as malicious.
  `kitty_pterm.exe` and `kitty_tel.exe` are the unchanged PuTTY programs and
  are not checked. A release build also verifies its own Authenticode
  signature at startup and refuses when the file was modified, the signature
  was stripped, or it was re-signed by somebody else - never when the machine
  cannot judge one, so Windows XP and an offline Windows 7 start as before.

- **A password no longer travels on WinSCP's command line.** "Start WinSCP"
  used to put the session password into the URL and a proxy or tunnel password
  into the raw settings, readable by every process of the same user while
  WinSCP ran. Each password now goes into a private temporary file that WinSCP
  reads (`/passwordsfromfiles`); KiTTY++ deletes the files a minute after the
  start and sweeps leftovers at the next one. Key files and the agent are
  untouched: without a password nothing changes.

### Changed

- **The window position is remembered per session and per monitor layout,
  size included.** "Remember window position" used to keep one position for
  all sessions: the window closed last decided where every session opened.
  It now keeps, for each session and each arrangement of monitors, the
  window's top-left and its size in columns x rows, and opens the session
  there again; a position that is on no current monitor is moved onto the
  nearest one and a size that does not fit is reduced. The checkbox moved
  from Window > Behaviour to Window > Appearance > Position, beside the
  fixed position it combines with; Top/Left and Columns/Rows show the
  session's entry for the current layout. Windows without a session of
  their own (an unnamed session, "Default Settings") share one position per
  layout, which a session without an entry of its own uses once; it is shown
  with a Reset on KiTTY++ Settings > Appearance. Default Settings is never
  written by a closing window. Stored as `TermPos_<layout>` in the session.
- **"Extra tracing in the Event Log" moved to Application > Security**, in a
  Diagnostics group at the bottom: it traces session lookups, the automatic
  command, key remaps and the helper command lines, not the automation
  alone. Same `debug` key in `[KiTTY]`. The Automation panel keeps pacing
  and scripts; its Broadcast group became the Broadcast leaf.
- **Loading a session by name follows "Show / edit / delete old PuTTY or
  KiTTY sessions".** Until now the saved-session list obeyed that switch
  (Application > Migration, `showforeignsessions` in `[KiTTY]`) while
  `-load`, `@name`, the launcher and the console tools still opened a name
  from the old 9bis-KiTTY or PuTTY hive whatever it said. One switch has one
  meaning now: hidden there means not found by name either, in kitty.exe and
  in klink, kscp and ksftp, which read the same kitty.ini line. With the
  default `auto` the old stores therefore retire themselves for loading too
  once this KiTTY has sessions of its own - import the ones still in use, or
  set `showforeignsessions=yes` to keep loading them. The importer always
  sees both hives. The Migration panel informs the user under the switch.
- **Dark mode reaches the popup menus and the transfer windows.** The colour
  theme now also applies to every popup menu - the terminal's right-click and
  Alt+Space menus, the launcher's and kageant's tray menus, kittygen's menus -
  and to the kscp transfer window and the host key dialog, which stayed light
  before. *Always light* keeps the menus light on a dark Windows; high contrast
  keeps the system's menus. Needs Windows 10 1903 for *Always dark* and
  *Always light* on menus; 1809 follows the system.
- **A protocol and a port per transfer tool.** The single "Protocol for file
  transfers (kscp and WinSCP)" setting is replaced by a "Protocol:" on each
  tool's own panel: Connection > SSH > KSCP offers SFTP (the default) and SCP
  (`KscpProtocol`); Connection > SSH > WinSCP the list WinSCP takes - SFTP,
  SCP, FTP, FTPS (explicit TLS), FTPS (implicit TLS, legacy), HTTP, HTTPS
  (`WinSCPProtocol`, unchanged, so saved sessions keep their value); and
  Connection > SSH > FileZilla the four FileZilla takes - SFTP, FTP, FTPS
  (explicit TLS), FTPS (implicit TLS, legacy) (`FileZillaProtocol`). A session
  that carries only the old value is migrated the first time it is loaded:
  kscp gets SCP where the old value was scp and SFTP otherwise, WinSCP keeps
  the old value, FileZilla keeps it where FileZilla has that protocol and gets
  SFTP otherwise. Beside each is a "Port:" (`KscpPort`, `WinSCPPort`,
  `FileZillaPort`), empty by default and then showing in grey the port
  actually in use - for SFTP and SCP the session's own port when the session
  is SSH and 22 otherwise, and for kscp the global kscp port before that; 21
  for FTP and explicit FTPS, 990 for implicit FTPS, 80 HTTP, 443 HTTPS - while a
  number typed there is used as it is. The fields take digits only, at most
  five, so what they show is always what the transfer starts with. WinSCP and
  FileZilla starts in the FTP family used to carry the SSH session's port in
  the URL; an empty field now yields the protocol's standard port instead.
  Windows before Vista cannot show the grey hint, and the port applies there
  as everywhere. The target override, "SFTP connect" on the WinSCP panel, is
  now "Target override ([user@]hostname[:port]):" in the new "Remote target"
  group at the top of Connection > Transfers, because WinSCP and FileZilla
  both read it (`SFTPConnect`, unchanged); a port written into it wins over
  either tool's Port field, and without one that field and its standard-port
  rule apply. The KSCP panel
  also gains "Upload Drag & Dropped Files on the Terminal Window"
  (`KscpDragDrop`, on by default): off, the terminal window is not registered
  for drops at all, so the mouse cursor refuses the file before it is let go;
  the Tools menu entries have their own switches. Those four switches, the
  "Terminal Windows Tools Menu" group, move from Connection > Transfers to
  Window > Behaviour: they decide what the menu holds, not how a file moves.
- **The panel titles name KiTTY++.** "Basic options for your KiTTY++ session"
  and the five other titles that print the program name - Window, Appearance,
  Behaviour, line drawing and precise colours - said KiTTY where the rest of
  the configuration window says KiTTY++. The stock build and `-putty` mode are
  unchanged.
- **The session comment prints before the connection starts.** With
  "Notify the user at login" on (Session > Comment, on by default), the
  comment is printed into the terminal once, at the top, before KiTTY++
  connects - so it is there even when the connection fails. It used to be
  printed after the SSH login. An old per-session `Notes` value, written by
  the send-text box of earlier KiTTY versions, is moved into the comment
  the first time the session is loaded or imported (appended after a blank
  line when a comment exists), the checkbox is switched on, and the old
  value is removed when the session is next saved.

### Fixed

- **The launcher hides and shows terminal windows again.** Hide all, Unhide
  all, a click on an entry under Opened sessions and Window unique did
  nothing. A window sent to the tray is left alone, and a window shown again
  keeps its maximised or minimised state. The entries under Opened sessions
  now carry the Windows check mark, which follows the dark and light menu
  theme, instead of a light check box.
- **A login you type is passed on like a stored one.** The user name and
  password typed at the SSH prompts now go into the running session's
  settings, so "Duplicate session" logs in without asking and WinSCP,
  FileZilla and kscp are started with them - until now only credentials
  held in the session were passed on, and the code that was meant to keep
  a typed one had no caller. Only a login the server accepted is kept: a
  refused password is discarded, and so is the answer to a one-time code
  or any other challenge asked on top of the password. Nothing reaches
  the settings store unless the session is saved, and Security >
  Passwords (`userpasssshnosave=yes`) still switches the whole thing off
  (Refs hknet/KiTTY#50), the claim there was wrong until now (sorry).
- **Windows raised by a session wear that session's icon.** The two kitten
  transfer requests had none at all - a generic caption icon and a blank in
  the taskbar - and the /help window and the title-placeholder list took the
  application's icon rather than the one the session is running under. All
  four now take the terminal's own, in both the caption and the taskbar size.
- **Resizing the window keeps the scroll position.** The view used to jump
  to the bottom on every resize even while you were reading further up; it
  now stays on the lines you were looking at, and only a view that was at
  the bottom follows the bottom. The redraw a remote program sends after a
  resize does not reset the view either; output arriving later than a
  second after the resize does, when "Reset scrollback on display
  activity" is on (Refs cyd01/KiTTY#547).
- **Esc closes the kscp transfer window.** The window kept the keyboard
  focus on its frame, so Esc reached nothing; it now closes a finished
  transfer and cancels a running one, as the Close and Cancel buttons do.
- **"Record fingerprint of the key file" redrew the whole configuration panel.**
  The button refreshed every control after storing the fingerprint, which
  looked like the window reloading. It now refreshes the fingerprint box alone.
- **The Logging panel's note on log file names now points to the help,** which
  carries the `&H`, `&P`, `&Y&M&D` and `&T` substitutions with examples.
- **F1 on the Appearance panel's title-bar group opened "The Terminal &
  Printing panel".** The group had moved and kept its old help topic; the icon
  library field had the same fault. The KiTTY++ Settings > Transfers & Tools >
  WinSCP leaf and the session's "SFTP connect" field pointed at the KSCP topic
  instead of their own. All four now open the right page.
- **Every KiTTY++ Settings leaf's help now names the `kitty.ini` keys it
  writes,** section included; the tree's own note reads "Each leaf's help also
  refers to the relevant kitty.ini settings."

### Removed

- **Shift+F2 / Shift+F3 in the send-text box.** They loaded and saved the
  per-session `Notes` registry value, which is now part of the Comment.
- **The `/copytokitty` console command.** It copied stock PuTTY's whole
  registry tree over KiTTY's, overwriting same-named entries; the Migration
  panel imports PuTTY sessions with a proper preview and no overwrite. Its
  twin `/copytoputty` stays for now.

## 0.85.1.8-beta — 2026-09-07

### New

- **The other kitty's clipboard protocol (OSC 5522) now in this KiTTY++ writes as well as reads, and carries images both ways.**
  A program on the far end can put text, an image or any other content type on
  your clipboard in one transaction; text arrives as ordinary clipboard text,
  a PNG as the "PNG" format image editors and browsers paste, everything else
  under its own type name.
  A program can also read an image off your clipboard:
  a PNG placed there by a browser or editor goes out as it is, a screenshot
  is encoded to PNG first, and the clipboard's type list names image/png when
  one is there.
  Reads and writes use the OSC 52 permissions (Deny, Ask, Allow,
  the focus rule, the read dialog), refusals are answered with the
  protocol's error codes instead of silence, and a write may be up to 64 MB,
  the least the specification allows, whatever the clipboard size limit is
  set to for OSC 52. Base64 in OSC 5522 is checked strictly, as the updated
  specification requires:
  requests with invalid characters or missing padding are refused (a write
  with EINVAL, a read without a reply) rather than decoded with holes in it.
  OSC 52 is unchanged. Verified end to end against (other) kitty's own `kitten
  clipboard` client.
- **Paste events for the kitty clipboard protocol (private mode 5522).** An
  application that sets the mode is told, on every Paste, what is on your
  clipboard, together with a one-time token it can read the content with,
  without a dialog. That is how an image pastes into a program on the far
  end. The token is single use and lives ten seconds, and the title bar
  shows the mode with a diamond after the clipboard glyph. A new setting
  under Remote clipboard > Limits, "Paste events are read without a dialog
  for this many minutes" (default 30, 0 = always), puts a clock on the dialog-free
  reads: after it the mode stays set, a paste still tells the application
  what is on the clipboard, but the application's read meets the ordinary
  permission dialog, and the diamond turns hollow. "Paste token valid for,
  in seconds" (default 10) sets the token's own lifetime. Paste events are sent
  only while clipboard reads are set to Ask; under Deny a paste pastes text
  as before. The detection query the specification prescribes, DECRQM for
  mode 5522, is answered. The manual's "Paste events" section walks through
  a timeline.

### Changed

- **The Cygwin helper (cthelper) has left the building.** Its sources were
  never part of this port's build, nothing launched it and the
  "Cygwin helper" path in Application > KiTTY++ Settings > Transfers & Tools
  set a value nothing read.
  The setting, its kitty.ini entry and the sources are removed.
- **The Window settings are regrouped.** "Close window on exit" and "Save
  settings on exit" moved from the Session panel to Window > Behaviour, in
  the groups "Closing the window" and "Remembering". Selection is now
  "Copy & Paste", directly under Behaviour, and carries the RTF option;
  the character-class list has its own "Character classes" leaf. Colours
  and the new "Background" leaf (transparency and background image
  together) live under Appearance, and Title and Icon are one leaf,
  "Title & Icon", at the end of the list.
- **The stored host keys, listed and verified.** Application > Security >
  Host keys shows every accepted SSH host key with host, type and bits,
  SHA256 fingerprint, and two new stamps, first seen and last written,
  which the store keeps beside each key from now on. A click on the
  header sorts by that column; the selected key's full details, both
  fingerprints included, sit under the list, behind a bar that can be
  dragged to give the details more room. Copy, Delete, and Verify:
  the host is asked for its current key, in the background and without
  any login, and the row reads OK, MISMATCH (in red), not offered or
  unreachable. The "Configure host CAs" button on a session's Host keys
  panel now jumps to Security > Certificate Authorities, where that
  installation-wide setting lives. That panel also lists which keys are
  stored for the session's host, their types, and has "Scan/Edit": every key type
  the host presents, against the store, with Accept (a new key is stored;
  a changed one only after a second question naming both fingerprints)
  and Delete stored (the selected keys leave the store, one question for
  the lot); Pin puts the presented fingerprints into the session's manual
  host keys instead.
- **klink scans host keys.** `klink -scan [-t type,..] host[:port]` fetches
  a host's keys without logging in and compares them with the store
  (stored / new / MISMATCH, exit code 2 on a mismatch); `klink -knownhosts
  [host[:port]]` lists the stored keys; `-json` gives scripts one JSON
  array.
- **The tools on your PATH.** Application > System has a checkbox that
  puts this KiTTY++'s folder on the user's PATH, so klink, kscp and ksftp
  are found by name in any newly opened shell.
- **Import a KiTTY folder store, old or current.** Migration > (old) KiTTY
  Folders scans a folder and its subfolders for session files, lists them with path and
  state, and imports the selected ones into a folder of your naming
  (KiTTYimport by default). Nothing is overwritten: a taken name becomes
  "name (folder)". A password this KiTTY cannot decode is left out and
  reported; the session still arrives.
- **A KiTTY.ini leaf under Storage & Backup.** The configuration file,
  read-only and following the file on disk, with the shipped
  kitty.ini.example one dropdown away for copying settings across; Edit
  opens it in your editor after a warning that changes take effect in the
  next KiTTY. Values of password-like keys are masked in the view.
- **No Application tab, for administrators.** `[ConfigBox]
  applicationsettings=no` in kitty.ini removes the tab and its panels from
  the configuration window; jumps to them open the Session tab. There is no
  checkbox for it, on purpose.
- **Lock window size.** A box on Application > Config Window (`[ConfigBox]
  fixedsizewindow`) keeps the configuration window at the size it has: no
  resize frame, and the two size fields refuse edits while it is ticked.
- **Application panels reworded.** Config Window: "Tree Navigation",
  "Levels of the trees to open", "Terminal Window on Exit"; Session Panel:
  "The List-View settings", "Least length, in rows" (the list grows past
  it), "Foldernavigation in the List", "Load Last Session /
  Quick-Connect-Mode".
- **The saved-session list fills the window.** It grows into whatever height
  the configuration window has, so the Session panel no longer ends in a
  blank band; the row count in `[ConfigBox] height` is now its least
  height. The window's minimum came down with the two controls that left
  the Session panel.

### Fixed

- **Check-box labels were unreadable in dark mode on Windows 10.** The
  label ink of a check box was left to the Windows dark theme, which paints
  it light on Windows 11 and in the standard black on Windows 10. Check
  boxes are now drawn by KiTTY itself, glyph and label, the way radio
  buttons already were, so they look the same on every Windows dark mode
  runs on. Progress bars are drawn in the dark colours too. Refs
  hknet/KiTTY#45.
- **Saving a session under a new name could warn about replacing one.** The
  warning used the same reader that loads sessions, and that reader falls
  back to the old KiTTY and PuTTY stores, so a name that was free in the
  list still counted as taken when an old store had it. The check now looks
  at the KiTTY++ store only. When the old stores are shown in the list, Save
  puts up a different question instead: hide the old session of that name
  behind the new one?
- **The size suffix in the window title (`[KiTTY] size=yes`) stayed off
  while the window was maximised, and printed rows before columns.** Both
  habits came from classic KiTTY. A maximised terminal has a size like any
  other and now shows it, and the order is `[cols x rows]` - 80x24, the
  way PuTTY's own resize tip, xterm and everyone else write it.

## 0.85.1.7-beta — 2026-09-04

### New

- **Direct2D and window transparency go together now.** A translucent
  window, or one that is dimmed from the menu later, runs the Direct2D
  renderer on a blit-model swap chain, which the window's layered alpha
  applies to; the flip model stays with opaque windows. The Terminal &
  Printing leaf no longer greys the transparency switch when Direct2D is
  chosen, and choosing transparency no longer hands a Direct2D window back
  to GDI.
- **A renderer badge.** A Direct2D window shows a small "D2D" pill in its
  top-right corner for the first three seconds and fades it out, so an
  opt-in that silently fell back to GDI is visible at a glance: no badge, no
  GPU.
- **The configuration window follows a Windows scaling change while it is
  open.** Its minimum size, anchors and every cached panel are rescaled with
  the display; before, the contents grew or shrank and the window kept the
  old size limits.
- **Category switches in the configuration window no longer flash.** The new
  panel is rendered off screen and shown in one step; only the scroll-bar
  gutter is repainted on screen. Measured over 49 switches: the blank frames
  went from 8 to 0 and a switch got faster (median 112 to 77 ms).
  `switchpaint=erase` in the `[ConfigBox]` section of kitty.ini restores the
  old way, for diagnosis.
- **Windows XP, verified.** Every program of the 32-bit build - kitty,
  kitty_portable, kitty_tel, klink, kscp, ksftp, kageant, kittygen,
  kittygen-cli, kitty_pterm - was started on a Windows XP SP3 machine by an
  automated smoke run: all load and run, the configuration windows render,
  klink and kitty completed a Telnet session and an SSH session with
  public-key authentication, and the session shows the note naming what this
  Windows cannot do. kitty_pterm reports the missing pseudo-console API and
  exits cleanly, which is the expected answer there.

### Fixed

- **A Direct2D window could go black after a resize.** The fresh canvas
  started black and only the newly exposed strip was repainted; the buffer
  resize could be refused while a reference was still held, unnoticed; and a
  resize arriving mid-frame was dropped. The old picture is now carried into
  the new canvas, the whole client area repainted, the buffer resize checked
  and retried, and a mid-frame resize applied when the frame ends.
- **Demo screenshots on a system without DWM (Windows XP) were empty.** The
  fallback took the window size from the desktop's device context, which
  answers 0 by 0 there; the window's own rectangle is used now.

## 0.85.1.6-beta — 2026-09-04

### New

- **A Direct2D renderer for the terminal window, opt-in.** `renderer=d2d` in
  the `[KiTTY]` section of kitty.ini, or the new Renderer choice on
  Application > KiTTY++ Settings > **Terminal & Printing**, paints the
  terminal with Direct2D and DirectWrite on the graphics card instead of GDI.
  A full repaint of a maximised window costs a fifth of what it did, so paging
  through output keeps up with the display. It needs Windows 8.1 or newer and
  a window without transparency; anywhere else the window silently stays on
  GDI, which remains the default. Characters the font lacks come from the
  fallback fonts on both paths, the background image and the trust sigil are
  drawn natively, and switching transparency on hands a Direct2D window back
  to GDI. Text is rasterised by DirectWrite there, so it looks slightly
  different from GDI's (but see for yourself).

- **Frame pacing that follows the display.** While output streams in, the
  window now repaints on a pace instead of after a fixed pause. A Direct2D
  window takes the compositor's own ready signal, one frame per refresh of
  whatever display it is on; a GDI window paces on an exact timer at the
  refresh period. `framepace` in kitty.ini, or Frame pacing on the same
  panel, is `auto` (the default), a cap in milliseconds, or `0` for the fixed
  20 ms cooldown PuTTY always had. With Energy Saver on, every second refresh;
  a minimised window paints at most once a second and is current the moment
  it is restored. Underneath, every timer of the program runs on a
  high-resolution timer on a millisecond clock where Windows has one
  (Windows 10 1803 and later), instead of the 15.6 ms steps that decided the
  frame rate before.

- **Output keeps reaching the screen while a window is moved or a menu is
  open.** Windows runs its own loop during those and the terminal used to
  stand still until the mouse button was released; the pending work is now
  pumped meanwhile.

- **Terminal & Printing panel.** The Features & Printing leaf is renamed and
  carries the Renderer and Frame pacing choices at the top of its Terminal
  Features section. Choosing Direct2D clears and greys the window
  transparency switch; on a Windows below 8.1 the Direct2D entry says so and
  cannot be chosen.

### Changed

- **The programs are smaller.** The application icon is embedded once per
  executable instead of once per size, and dead code that no build used is
  gone: kitty.exe lost about a fifth of its size.
- **Less work on the hot paths.** The hyperlink scan is skipped when the text
  did not change, the signature check of an SSH agent runs off the paint
  path with a cache, the configuration window reads the store far less often
  while its session list refreshes, and the timer that kageant kept ticking
  is armed only when something is waiting on it.
- **The background image covers the whole virtual desktop**, every monitor,
  not only the primary display: a window on a second screen or straddling
  the primary's edge showed the image only partly.
- Every user-facing string of the suite lives in one header now, the
  groundwork for translations.

### Fixed

- **kageant could crash while a sign request waited for its passphrase.**
  With re-encrypt-after-idle set to `use`, the idle tick could re-encrypt a
  key between the passphrase dialog decrypting it and the sign operation
  resuming, which then signed with nothing. The re-encrypt now waits for a
  key with sign requests pending, and a sign operation that finds its key
  gone answers the client with a message instead.

## 0.85.1.5-beta — 2026-09-03

### New

- **Every setting of the program has a panel now.** Application > **KiTTY++
  Settings** holds one leaf per concern - Storage & Backup, Appearance, Keys &
  Mouse (with a Shortcuts leaf), Automation, Features & Printing, Reconnect &
  Prompts, Transfers & Tools (WinSCP, ZModem), Launcher, System - and the
  Security branch gained Passwords, Client Identity and Clipboard. Each leaf
  says where its values are kept, and a change is saved as you make it; the
  footer of every panel says so. Before this, most of these values could only
  be changed by editing `kitty.ini` or the registry by hand.

- **A portable copy from the configuration window.** Application > Migration
  > **KiTTY storage** writes `kitty.exe` with its companion programs, a
  `kitty.ini` holding every setting plus `savemode=dir`, and the sessions,
  named proxies and host keys into a folder you pick, with the saved passwords
  re-protected for the copy under a master password you choose or for this PC
  only. Run `kitty.exe` from that folder and it never touches the registry.
  The reverse, **Take a folder store into this registry**, merges a folder
  store back. Both also run from the command line (`-portablecopy`,
  `-takefolder`).

- **Windows integration from the configuration window.** KiTTY++ Settings >
  **System** shows which program opens `telnet://`, `ssh://`, `kitty://` and
  `putty://` links and `.ktx` session files, and offers three buttons that each
  ask before writing: register this program, register and take over entries
  other programs own (backed up first), and unregister.

- **kageant re-encrypts keys after idle.** A decrypted key goes back to its
  encrypted state a set time after it was decrypted or last signed; the next
  use asks for the passphrase again. Settings > Security carries the mode -
  off, a default for keys without their own setting, or enforced for every key
  - and the time; a key's own time lives in its key details and travels with
  its startup entry. `use` re-encrypts right after each signature.

- **A session note at login.** A session's Comment is printed into the
  terminal, framed, once the login has succeeded; the new checkbox on the
  Comment panel (on by default) switches it off per session.

- **The KiTTY++ icon set.** Every delivered program carries its own icon:
  the main icon for kitty, kitty_portable, the launcher and klink, a transfer
  badge for kscp and ksftp, a key for kittygen, an agent badge for kageant,
  whose tray glyph follows the taskbar's colour.

- **`-backupnow`** writes the store backup on demand; **Ctrl+A** selects all in
  every edit box of the suite, the public-key box of kittygen included.

### Changed

- The client version string set on Security > Client Identity is now the whole
  SSH banner token instead of being appended to "PuTTY", and a preview under
  the field shows what the server is told.
- A new session's function-key mode defaults to Xterm 216+.
- The file-copy helper path is no longer written back to the store by the
  startup search: a cleared field stays cleared and the helper is found afresh
  each start.
- kageant's settings pages and kittygen's window use the configuration
  window's row spacing, kittygen's window fits its layout, and the settings
  dialog has F1 help and a manual section of its own.
- README states the Windows floor: XP through the 32-bit ZIP, Vista / Server
  2008 for the 64-bit builds, Windows 10 and 11 tested.

### Fixed

- A registry backup (`kitty*.sav`) lost every value that spans lines - a
  two-line session Comment vanished from the backup and a restore deleted it.
  Such values are written as `hex(1)` now, which `reg import` restores
  exactly.
- The tray icon of kageant no longer stays the light glyph on a dark taskbar.

## 0.85.1.4-beta — 2026-09-01

### New

- **The configuration window is redesigned.** It draws in Segoe UI 9 instead
  of the 8pt shell font of 2006, it is resizable - drag an edge and the
  category tree, the panel area and the buttons follow, and the size is
  remembered - and a panel taller than the window scrolls instead of
  clipping. A **Session | Application** tab strip above the category tree
  separates the settings of the connection in front of you from the settings
  of the program: updates, migration, security, the named proxies and the
  configuration window's own behaviour now have panels of their own instead
  of hiding on session pages. The tree remembers which categories you keep
  folded, each tab reopens on the panel it was left on, Ctrl+Home/End walk
  the tree, double-clicking a tab header jumps to that tab's home panel, and
  the title row always says which saved session is currently loaded. Every
  panel carries a title line, and every panel's Help button opens the manual
  at the section that explains it - KiTTY's own settings are documented
  there panel by panel now, not only the inherited PuTTY ones.

- **Sessions can be imported from an old KiTTY or PuTTY.** The new
  Application > Migration panel lists the sessions found in the old registry
  hives and imports the ones you pick; the old stores are read, never
  touched. An import loads and re-saves rather than copying registry keys,
  so an old KiTTY's password format is decoded by the one code path that
  knows it, and settings that changed their name since are still found under
  the old one. Values that cannot be carried over are reported by name. A
  first start that finds an old hive also shows those sessions in the
  saved-session list once, says so, and leaves the choice as a setting.

- **The Certificate Authorities editor is a panel now.** CA records were
  always store-wide, but the only way to reach them was a button on a
  session's SSH panel; they now live under Application > Security together
  with the unverified-agent warning, and the panel lists which features of
  this Windows version KiTTY can and cannot use.

- **KiTTY runs on old Windows again, and says what it cannot do there.**
  Windows APIs newer than a system are looked up at runtime instead of being
  imported statically - a static import the OS lacks used to make the loader
  refuse the whole binary. Each missing API has a fallback, every lookup is
  recorded with the feature it powers, and a session on such a system prints
  one line naming what this Windows cannot do, with the details in the Event
  Log. Switched off with `[KiTTY] warnmissingfeatures=no` or the checkbox on
  Application > Security. kageant serves its agent pipe on such a system
  too - a pipe flag the OS does not know is dropped on exactly the error
  that names it, while the access control that actually protects the pipe
  stays - and where in-memory key protection does not exist at all, its
  warning says so instead of suspecting interference. Modern conveniences
  (Windows Hello, dark mode, per-monitor DPI) were always resolved
  dynamically and simply sit out.

- **A crash leaves a note - attach it to your issue report.** Every
  program in the suite writes `kitty_crash.log` beside its executable
  when it dies: which program and version, which Windows, the exception
  code, and where it happened as module plus offset, with a scan of the
  stack for return addresses. That is exactly what a useful bug report
  needs, so if you file an issue about a crash, please attach the file.
  It is safe to share: it contains no session content, no key or password
  material and no paths - module names are recorded as bare file names so
  not even your Windows user name appears. Runs from read-only media
  write the log to the temp directory instead. Diagnostic only; nothing
  changes while the program is healthy.

- **A 32-bit build.** Every program in the suite also builds for 32-bit
  Windows, shipped as its own download (ZIP only) for systems a 64-bit
  binary cannot reach; an ISO is also provided for easy VM mounting.

- **KiTTY has a dark mode.** The configuration box and the dialogs around it,
  every kittygen window, and all of kageant's - the key list, key details,
  the agent log and its record view, settings, About and the message boxes -
  follow one setting: *Follow the system* (the default, which changes with
  the Windows app-colour setting while a window is open), *Always light* or
  *Always dark*. One setting for the whole suite, not one per program. On
  Windows 11 the title bar takes the window's own colour instead of the
  system's. It colours the windows: a terminal's own colours are a session
  setting and are left alone. Needs Windows 10 1809 or newer; older Windows
  stays light and the setting is greyed rather than offered. Configuration:
  kageant key list > Settings... > Agent > **Colour theme**, or
  `[KiTTY] theme=` in kitty.ini.

- **KiTTY ships its manual, and Help works.** F1, the config box's Help
  buttons and the system menu's Help entry now open the user manual when
  a `kitty.chm` sits beside the executable (a `putty.chm` is accepted
  too). Nothing is embedded - the binaries stay as small as before; the
  installer and the portable ZIP both ship the file, and a portable copy
  simply carries it along. The manual is PuTTY's,
  extended with a generated "KiTTY additions" chapter covering this
  port's features, kept in step with FEATURES.md automatically.

- **A session can pin its key file's fingerprint.** On Connection > SSH >
  Auth > Credentials, "Record fingerprint of the key file" stores the
  key's SHA256; from then on a connection refuses the file - before any
  passphrase prompt - if its fingerprint no longer matches, so a swapped
  or wrong key file is caught instead of interacted with. Empty field =
  no check. The pin is always over the key itself, never over a detached
  certificate, so CA-issued certificate renewals do not disturb it. The
  command-line tools honour the pin of a loaded session too.

- **The Event Log names the key file the fall-back used.** Authenticating
  from the configured key file (rather than the agent) now logs
  `Offered public key from file "<path>"` with the key's SHA256
  fingerprint, matching the agent branch, which already named its key.

- **Conflicting session hotkeys are reported instead of silently
  resolved.** A launcher hotkey is machine-wide, so when two sessions
  claim the same one only the first gets it. The launcher now says so at
  startup in a tray balloon naming who won and who lost - clicking it
  opens the winning session's settings on Window > Behaviour. Saving or
  importing a session whose hotkey another session already holds warns
  and names the other holders, "Check hotkey availability" names them
  too, and enabling a hotkey beyond the launcher's 32 slots is refused
  with an explanation instead of silently never firing.

### Changed

- **Every message box in the suite is KiTTY's own.** The stock white
  MessageBox is replaced by themed info and confirm boxes in Segoe UI 9
  across the terminal, the config box, kittygen and kageant, so dark mode
  reaches the last dialogs that used to flash light. The one exception is
  deliberate: the box reporting a fatal error stays a raw system-modal
  MessageBox, so the last message can always be delivered. Security alerts
  read better too - single-spaced paragraphs with the host and fingerprint
  lines kept set off, buttons in visual order, and the host-key alert's
  initial focus rests on Cancel.

- **The panels are reorganised.** Bugs and More bugs are one panel again, as
  are ZModem and its rz/sz children; Connection > Data is renamed
  Connection > Login and its subtree is reordered; Comment leads the Session
  subtree; and crowded pages gave rise to new leaves - Session > Broadcast,
  Window > Colours > Precise colours, Connection > Login > Terminal details
  and > Environment, Terminal > Keyboard > Application keypad,
  Window > Appearance > Position. The named-proxy editor stops being a
  pop-up: the same definitions are an ordinary panel under Application, so
  they inherit the theme, the font and the scrolling, and "Edit named
  proxies..." jumps there carrying the selected definition. Nothing is
  written until Save, and leaving with an unsaved edit asks first.

- **Rows sit closer together, drop-downs open wide enough to read.** The row
  and gap geometry carried over from the old 8pt font added its increase
  twice under the taller one; the gaps are re-measured for Segoe UI 9,
  in the config box and in the template dialogs alike. A combo box's list
  now opens as wide as its longest entry instead of cutting it off at the
  control's width.

- **The About box states what KiTTY is.** A fork of PuTTY, continued by
  kapper.net, inspired by the KiTTY by Cyril Dupont (9bis.com) - and its
  button leads to this project's own repository rather than upstream's
  page.

- **kageant's windows use the system font and a tabbed settings dialog.**
  Segoe UI 9 replaces the 8pt shell font, which maps to Tahoma and stopped
  being Windows' system font in 2006. The settings dialog is four tabbed
  pages - Agent, Security, Removable media, Log - instead of one column tall
  enough to run off a 1080p laptop screen at 150% scaling, and it reopens on
  the page you left it on. The agent-log record window now resizes its
  contents, which its resizable frame had always implied it would.
  Remembered column widths in the key list and the agent log are pixel counts
  measured against the old font, so they reset once and the columns size
  themselves to the new one; a downgrade still finds the old widths.

- **Three settings found new homes in the config tree.** The window-title
  group moved from Window > Behaviour to its own **Window > Title** panel;
  the launcher global hotkey moved to **Session > Startup** (starting a
  session from outside its window is a startup concern - the hotkey
  balloon's click lands there now too); and workplace proxy mode got its
  own **Connection > Proxy > Workplace** leaf, since it is an
  application-wide switch, not a setting of the session in front of you.
  Behaviour and Proxy are correspondingly less crowded.

### Fixed

- **Three kageant settings always read back as 1.** The passphrase cache,
  the Windows Hello cache and the notice-display timeout were stored
  correctly and then read back through the registry helper that only
  handles on/off values, so any value above 1 came back as 1 - a 45-second
  passphrase cache became a 1-second one. Present since these settings were
  added.

- **Clearing a number in kageant's settings did nothing.** The fields say
  what an empty box means, but emptying one and pressing OK left the stored
  value where it was and the old number came straight back on reopen. An
  empty box now stores that field's documented default; a box holding
  something that is not a number still leaves the setting alone, since
  there is no way to know what was meant.

- **Config-box panels no longer overflow into the dialog buttons.** The
  combined "KSCP and WinSCP" page is now two panels (Connection > SSH >
  KSCP and > WinSCP), and the window-icon settings moved from Appearance
  to their own Window > Icon panel - each of the crowded pages had grown
  past the panel area and its last controls sat on top of Start/Open/
  Cancel. Two clipped labels (the AltGr switch on Terminal > Keyboard,
  the custom hyperlink regex) are shortened to fit.

- **Saving a session no longer loses its numbers, and loaded secrets show
  up.** The panel rework had left several code paths addressing a panel's
  controls on the window that no longer held them, silently finding
  nothing: edit boxes read back empty - which dropped every numeric value
  when a session was saved - the algorithm-order Up and Down buttons moved
  nothing, and a stored auto-login password and the file-selector fields
  stayed blank after a load. Every path resolves the owning window first
  now.

- **A wrong value in a saved session no longer takes the application
  down.** A session file can hold a number no radio group offers, and the
  configuration box asserted on it. A loaded session is now checked
  against the full panel description; each unrepresentable value is
  replaced by its default and reported once by name, and saving writes the
  corrected value so the file heals.

- **The configuration window's own settings are read from where they are
  written.** Eight of its settings existed only as kitty.ini keys, and on
  an installed copy they were saved into the registry and then looked for
  in the file - stored and never seen again. They are panel settings now
  (Application > Config window), read the way they are written.

- **A configuration box holding a loaded session says so consistently.**
  Opened at startup with a session already loaded - the last-session
  start, or a click on the hotkey balloon - the saved-session name box
  sat empty while the label above said a session was loaded, and Save
  warned about overwriting the very session in force. The box now shows
  the loaded name, the list highlights it, and saving back to it stops
  asking.

- **The category tree's selected row stays visible.** Windows paints an
  unfocused tree selection as a faint grey band, and after any
  programmatic jump - a balloon click, a tab double-click - the tree is
  exactly that. The selected row keeps its full highlight colour whether
  or not the tree has focus, in both themes.

- **kitty_tel and kitty_pterm no longer offer an empty Application tab.**
  Their configuration boxes are built from the stock panel set, which has
  no application-wide panels; the tab strip only offers Application where
  such panels exist.

## 0.85.1.3-beta — 2026-08-25

### New

- **KiTTY itself opens a Windows Hello protected key.** A session whose
  key file has a `.hello` sidecar now asks for the Hello gesture when the
  server accepts the key - the card names the terminal that is asking, so
  with several windows open it is clear which one wants the
  authorization. Cancelling, or a machine without Hello, falls back to
  the prompt, which accepts the recovery passphrase, the recovery code or
  the printed secret.

- **File transfers understand Hello-protected keys.** pscp, psftp and
  WinSCP cannot open a protected key file - only the never-shown secret
  would, and that is exactly what must not be typed into another program.
  KiTTY no longer hands them the path; the agent serves such a key
  instead. If the agent does not hold it yet, the transfer window says so
  before the transfer runs, and the WinSCP hand-off asks first.

- **A protected key's printout can be a recovery code bound to the
  .hello file** (KRC1-... format) instead of the key's passphrase;
  prompts name every door, and kittygen gains File > New and a doors
  editor polish.

- **kittygen shows and edits a protected key's Windows Hello doors**:
  remove a machine's entry, add this computer.

- **kittygen can generate keys born Windows Hello protected and open,
  arm and disarm protected keys**; kittygen-cli `--hello-recovery`
  covers scripts (recovery door only, printed secret on stdout once).

- **One Windows Hello gesture unlocks a whole batch of protected
  keys**, and a configurable cache (agent settings, default 60 s)
  covers quick successive unlocks; Hello prompts get a proper anchor
  window where the app has none on screen.

- **kageant can protect keys with Windows Hello.** A protected copy of
  the key opens via Hello on this machine, via a recovery passphrase
  anywhere, or via a printed secret that doubles as the key's passphrase
  in any PuTTY-compatible tool. The original key file is never rewritten.

- **kageant can find a startup key again when its media comes back on a
  different drive letter.** Windows hands a returning USB stick whichever
  letter is free, and a key recorded as `E:\...` then read as "still absent"
  forever. The retry setting is now three-valued — never / from the stored
  drive and path / from the stored path on any drive (`[Agent]
  retrykeys=ignoredriveletter`, off unless chosen). The new mode tries each
  waiting key's stored path on exactly the letter that just arrived (drives
  are never scanned), loads a key only if its recorded fingerprint matches,
  and only then rewrites the stored path so the next start needs no retry. A
  file with no recorded fingerprint to check against, or with the wrong one,
  is refused and reported.

- **kageant keeps an agent log: what signed, what was refused and why,
  what was added or removed and by which process.** One line per event in
  a capped, rotated local file (`[Agent] agentlog`, on by default; size,
  generations and age-expunge configurable; `agentlogpath` overrides the
  location). The "Agent log..." window - tray menu or the key list's
  button - views it: newest first, colour-coded by outcome, events that
  happened together banded as one flow, a text filter plus a per-app
  slice, click for the raw record and double-click for it unfolded. Sign
  events name the requesting program with its full path and pid. Called
  the AGENT log deliberately: a local file is evidence, not proof;
  tamper-evident and off-box sinks build on this format later.

- **kageant can demand Windows Hello for key-use confirmations.** A
  confirmation box can be answered by any program running as you — a
  synthetic click is enough. With `[Agent] helloconfirm` on (or per key,
  via the new three-way "Confirm each use" setting in key details: no /
  ask / ask with Windows Hello), the approval is a Windows Hello presence
  check — biometrics or the device PIN in Windows' own protected UI —
  which another program cannot answer. Fail-closed by design: when Hello
  cannot run (no Hello credential, policy, a remote-desktop session) the
  key use is refused and reported, never downgraded to a plain click.
  Accepting a changed key file is gated the same way when the global
  switch is on.

- **Key details: a "Locate..." button re-points a not-loaded startup entry at
  the file you browse to.** Offered only when the recorded file is absent or
  will not parse — never on a fingerprint mismatch, where "Accept this key"
  stays the one place a changed file can be ratified. The entry keeps its
  place in the offer order and its confirm-on-use marker, which removing and
  re-adding the key would lose; an entry with a recorded fingerprint accepts
  only a file holding that key.

### Fixed

- **The configuration box no longer drops behind the window behind it.**
  Clicking the session list in the first seconds could send the box to the
  background: while its panel cache built itself, and around every category
  switch, the box briefly stopped accepting mouse input at all, so the click
  went through to whatever was underneath - which then came to the front.
  (hknet/KiTTY#38)

- **The configuration box no longer flickers the mouse cursor while it
  opens.** Its background panel build created each control visible for an
  instant before hiding it, and Windows re-points the cursor whenever a
  window appears under the pointer.

## 0.85.1.2-beta — 2026-08-21

### New

- **KiTTYgen: an "Add confirmation" button beside the key comment.** kageant
  asks before each use of a key whose comment carries the word
  "confirmation" — a feature that was invisible unless you knew the magic
  word. The button appends it (and does nothing if a confirm marker is
  already there), so a key can be made confirm-on-use the moment it is
  created. Also fixed there: after generating a key, no control had the
  keyboard focus — Tab went nowhere and only beeped; the passphrase field
  takes the focus now.

### Fixed

- **kageant never blocks itself with a message box you didn't ask for.** A
  modal dialog stops the agent from answering requests while it is up, so
  every ssh/git/scp call waits on it. The old-key-format warning could
  appear during the automatic key load at login — it is a self-dismissing
  notice there now. And a second kageant started with no arguments exits
  quietly instead of complaining "already running": upgrades and Windows'
  restart-apps machinery legitimately start one beside the autostart, and
  keys passed on the command line were always handed to the running agent
  silently.

- **kageant and KiTTYgen say so when in-memory key protection is not
  working.** SSH-2 private keys are normally held `CryptProtectMemory`-
  encrypted; when that API fails — which on a normal Windows it never does —
  the tools silently fell back to holding keys in plain memory. Now kageant
  shows a one-time warning at startup and carries a permanent "keys
  UNPROTECTED in memory" line in its tray tooltip, KiTTYgen warns once in
  the window, and kittygen-cli prints a warning to stderr. The check is a
  real protect/unprotect round trip, not just "does the DLL load", so a
  hooked or stripped crypt API is caught too.

- **The auto-command runs on every connect too.** 0.85.1.1 made the
  Session → Scripting script and the login script run again on reconnect,
  but *Auto-command after login* (Connection → Data) was the third sender
  with the same fault and was missed: it ran on the first connection and
  never again. It now re-runs on every connection, from its first line, like
  the other two. (hknet/KiTTY#36)

### Faster

- **The configuration window pre-builds its panels in the background.** Panels
  are cached since 0.85.1.1; now the box quietly builds the not-yet-visited
  ones while it sits open, one every 120 ms, so by the time you click a
  category its panel already exists. Every switch — first visit or revisit —
  now costs about 40 ms (from 94 ms two releases ago).

## 0.85.1.1-beta — 2026-08-21

### Faster

- **Switching category in the configuration window no longer rebuilds the
  panel.** Every switch used to destroy the panel's controls and create the new
  panel's set from scratch — most of the switch time was window creation. Each
  panel is now built the first time you visit it and simply shown or hidden
  after that. A typical switch drops from 85 ms to about 51 ms, and the slowest
  from 245 ms to 134 ms; values shown always follow the loaded session, and
  saving after browsing every panel stores exactly what was loaded.

### Fixed

- **Installer: shortcut bookkeeping moved to `Software\kapper.net\KiTTY-installer`,
  and the system-wide installer tracks its Startup shortcut machine-wide.**
  The old bookkeeping key carried this project's internal porting name
  (`Software\KiTTY-0.84-port`); upgrading removes it. In the system-wide MSI
  the autostart shortcut for the launcher was additionally tracked in the
  *installing user's* registry although it applies to every account — the
  cause of "Warning 1946" during installation on some machines, and of an
  uninstall run by a different administrator leaving the shortcut behind. It
  is now tracked machine-wide, like the other shortcuts.

- **A session's script starts on every connect (again), not just once.**
  With *Run the script on connect* ticked under **Session → Scripting**, the
  script ran when the session first connected and never again - a session
  that lost its connection and came back logged in and didn't do the script.
  It now starts on every connection, including auto-reconnect and Close+Restart.
  A script interrupted by the disconnect no longer blocks the next one either. (hknet/KiTTY#36)

- **A script that starts by waiting for the login prompt now works on fast
  connections.** With *Wait for a prompt before each line* on and *Except for
  first command* off,
  an on-connect script's first wait could only see output that arrived after
  the scripting engine started — and the engine started on a timer, one and a
  half seconds after connecting. On a fast link the prompt had already been
  printed by then, so the script silently timed out without typing anything,
  while the same session worked against a distant server. The engine now
  starts before the connection's first byte can arrive — and when a login
  script (Connection → Data) runs first, the scripting engine takes over the
  moment that script finishes, instead of up to one and a half seconds
  later. (hknet/KiTTY#36)

- **A login script read from a file survives without password protection.**
  In a portable install with `PortablePasswordProtection=legacy`, a login
  script given as a file (Connection → Data) worked on its first connect and
  then silently never again: KiTTY inlines the file into the session, and the
  unprotected stored form was misread as old-style scrambled content on the
  way back. Installs using the default protection were not affected.

- **Correcting a Ctrl+G search no longer ends it.** In folder-navigation mode,
  Ctrl+G searches across every folder — but deleting a mistyped letter back to
  an empty box silently dropped the search back to the current folder, so the
  corrected text searched the wrong scope. Editing the search text, even
  clearing it entirely, now keeps the cross-folder search armed. It ends when
  you step into or out of a folder, or when you come back to the search box
  after leaving it for other controls — browsing and picking results in the
  session list does not count as leaving.

- **Merely visiting the Translation page no longer pins the character set.**
  A session with no character set of its own follows the default, and the
  Translation page shows the name of that default. Opening the page wrote the
  shown name back into the session, so the next save stored it pinned — the
  session stopped following the default without anyone choosing that. The
  value is now only stored when a genuinely different character set is picked.

- **`antiidledelay` is limited at both ends.** The keepalive interval was held
  at a minimum of 5 seconds, but had no upper limit - and the value is turned
  into milliseconds in 32 bits, so an absurdly large one wrapped and produced a
  keepalive several times a second instead of once every few days. It is now
  capped at a day. If you have never set `antiidledelay` in `kitty.ini`,
  nothing changes.

## 0.85.1.0-beta — 2026-08-20

### The Harder, Better, Faster, Stronger Release

- **This release is built on PuTTY 0.85**, which is mostly security work. What it
  brings: a buffer overflow in ETM-mode packet decode, a limit on the length of a
  remote SSH greeting, rejection of a zero maximum packet size when opening a
  channel, rejection of RSA public keys with exponent 1, Argon2 parameter
  validation when both loading and saving key files, two memory leaks, and a
  use-after-free when a key is deleted while its decryption prompt is open.
- **The version scheme is now `0.85.x.y`**, starting at `0.85.1.0`.
- **The shipped binaries credit all three copyright holders** — PuTTY, the
  original KiTTY features, and this port — rather than upstream alone.

### Faster and less Flicker

- **Bulk output is about nine times faster.** Printing text asked Windows how
  fast the cursor blinks once per character — a system call — and the scrollback
  compressor grew its buffer a byte at a time. Testresults on our end: 3.55 MB
  output took 5.61 s and now takes 0.63 s to render.
  Both problems are inherited from upstream PuTTY and will be reported.
- **The configuration window repaints only what changed.** Switching category
  repainted the whole dialog, including the category tree and the buttons, and
  the panel visibly blinked once as the background erase caught up with the new
  controls. 94 ms per switch is now 74 ms, and the flicker is gone (hopefully).

### Broadcasting to other windows

- **`-sendcmd` and `/command` work again, and are now gated.** The receiving half
  was lost, but were advertised in `-help` and did nothing, in all our 0.84 releases.
  They are back, and a broadcast is only accepted when: (a) the sender identifies
  its target-group, (b) `[KiTTY] sendcmdmode` is on (default off), (c) the
  broadcast key matches, and (d) the session accepts broadcasts. Every refusal says
  which it was in the Event Log.
- **Session → Scripting** carries the per-session switch and the broadcast key,
  with Copy and Clear; an empty key means the session follows the installation.
  `-sendcmdkey <key>` aims a broadcast at the sessions carrying one key, and the
  terminal's Tools menu still toggles the current window.
- **Safety First**  is the name of the game here: a sequence sent to any terminal
  from an unconfirmed sender is a serious risk, therefore we have four gates now.
  You can easily switch these on and you got the massconfig-tool at hand.
  Keep in mind a rogue process sending commands might enter your commandline.
  The sendcmdkey exists to prevent accidential sends into terminals it is not security!
  User discretion is advised.

### Fixed

- **A clipboard read request could vanish silently.** When another program held
  the clipboard, KiTTY read that as "the clipboard is empty" and refused the
  request without asking and without a word in the Event Log. It now retries, and
  says so when the clipboard could not be read.
- **Copy did nothing when the clipboard held anything other than text** — an
  image, or nothing at all since login. Writing to the clipboard was guarded by a
  test that belongs to reading it.
- **`/delreg` deleted the wrong hive, and asked nothing first.** It now deletes
  the hive this KiTTY is actually using, and asks before doing it. But hey,
  don't delete us.
- **Settings written to one hive and read from another.** Under
  `KiClassName=PuTTY` the compile-time hive and the hive in use disagreed, so a
  global setting could be saved and then keep returning its old value. Named
  proxies, the `.sav` backup and the file-mode park had the same fault, and
  `/copytoputty` would have deleted the sessions it was copying from — it refuses
  that case now. kageant's session menu was empty under the same setting.
- **An imported session lost its folder.** and we don't want you to have to re-sort
  your folders after an import.
- **A connection that fails at the start is reported in the terminal**, this was
  a prior gap when the user opted to have no modal errors, but rather get those
  in the terminal window (which incidentially closed immediately). Now we keep
  the window open and Restart Session available, but we don't block the process
  anymore with a modal messagebox (if you want this).
- **ZModem menu entries are hidden when no helper is configured**, instead of
  offering actions that reported the error "unable to find ZModem program".
- **`-masterpwfile` is applied when it is parsed**, not later. The fix-translation
  would be: previously we missed to load the masterpassword and unlock failed.

## 0.84.1.75-beta — 2026-08-14

### Session folders

- **Folders can be browsed as rows of the saved-session list.** Opt-in with
  `foldernavigation=yes` in kitty.ini's `[ConfigBox]` section; off by default,
  and switching it off restores the folder dropdown exactly as before. Folders
  are drawn as rows (`work/`), Enter or a double-click steps inside, `..` steps
  back out, and the root lists the sessions that are in no folder. **New folder**
  takes its name from the session-name box, and selecting a folder row relabels
  **Save** to **Rename**, so a folder is renamed where it is shown — every
  session in it moves with it. **Ctrl+G** searches every folder and says which
  one each result came from. Storage is unchanged: a folder is still an
  attribute of a session.
- **The terminal's Saved Sessions menu groups by folder**, one submenu per
  folder, with the sessions that are in no folder below them, matching what the
  tray launcher has always done. Independent of the setting above.

### Fixed

- **Changing settings mid-session could move the session to another folder.**
  The saved-session list in *Change Settings* showed whichever folder was last
  browsed — possibly in an earlier run — and saving re-filed the session there,
  so a session started from a shortcut and saved after a tweak could end up
  somewhere unrelated. Searching with Ctrl+G could move one to the root the same
  way. The folder is now read from the store, so a mid-session save keeps the
  session where it is, and the list opens on the session's own folder.
- **A folder recorded on Default Settings is ignored.** It is invisible, because
  that entry is listed at every level, yet it was inherited by everything
  created from the defaults — including quick connect — and it kept deleted
  folders alive in the folder list.
- **Portable installs showed no folders.** Saving to a directory switched on the
  `browsedirectory` layout by itself, which looks for folders held as
  subdirectories that this version never creates, so the folder list stayed
  empty and the tray menu could not group them. `browsedirectory` is now off
  unless it is asked for.

## 0.84.1.74-beta — 2026-08-13

### Security

- **kageant checks that a remembered key is still the key it remembers.** A key
  loaded automatically at startup, when the drive holding it appears, or after
  being unloaded because that drive was removed, is now compared against the
  fingerprint recorded for that path — and the comparison
  is made on the key the agent actually ended up holding, not on a separate look
  at the file beforehand, so a file that changes between the two cannot slip
  through. A key that does not match is taken back out of the agent instead of
  being offered to servers. Nothing is asked while you are logging in or
  plugging a device in: the key list shows such a key as a *mismatch*, the tray
  tooltip says how many are being held back, and if a program asks the agent for
  its keys while one is, a notice says so and names the program. A changed key
  is accepted in one place only — open it in the key list and use *Accept this
  key*, which shows the fingerprint recorded beside the one the file holds now.
  Keys remembered by an earlier version have no fingerprint on record: those
  load once, are recorded then, and are checked from that point on.
- **Keys whose file was not there can be retried without restarting.** *Retry
  unavailable keys* in the key list loads the ones whose file has since turned
  up — a share that came back, or a stick that was already plugged in when
  kageant started, neither of which produces a device event.
- **Confirmation before key use now covers every route to a key.** Keys added
  through the agent's add-key extension, and SSH-1 challenge signatures, did not
  consult the per-key *ask before use* flag, so a key that should have prompted
  could be used without one. A malformed agent message with a zero-length body
  could also read past the end of its buffer and stop the agent.
- **A key that will not load no longer takes the agent off the air.** kageant
  reported it with a message box while loading its remembered keys, and a modal
  blocks the agent's message loop: until someone clicked it, the agent answered
  nothing at all, so every `ssh`, `git` or `scp` call that wanted a key simply
  hung. It is a tray notice now. The offer that box carried is not lost — the
  key stays in the key list, where *Remove* drops it for good, and clicking the
  notice opens that window.
- **kageant no longer blames an agent that is not there.** A key it could not
  add was reported as *"The already running agent refused to add the key"* even
  when kageant was the only agent running and had refused its own key; it now
  says which case it is.
- **"Ask confirmation before key use" remembers *Never*.** The three-state
  setting was stored as a plain on/off in the registry, so *Never* came back as
  *by key comment* on the next start — silently restoring prompts that had been
  switched off.

### Added

- **Open this session's log file from the window menu.** *Tools > Open log
  file* hands the log the session is writing to whatever opens `.log` files on
  your machine, so there is no hunting for it — which matters most with a
  rotating file name, where "the current one" changes through the day. It
  flushes first, so the newest lines are there even with *Flush log file
  frequently* switched off. A key can be bound to it with `openlogfile` in the
  `[Shortcuts]` section of `kitty.ini`. Refs hknet/KiTTY#31

### Fixed

- **"Clear log file" does what it says, and says what it does.** It closed and
  reopened the log through the same path a session start uses, which asks the
  *"what to do if the log file already exists"* question again — so with
  *append* selected an explicit clear silently did nothing. It now empties the
  file regardless of that setting. It also renames itself to *Start a new log
  file now* when the log file name contains a time, because there a
  close-and-reopen writes a new file and keeps the old one rather than clearing
  anything. Both log items are greyed out when the session is not logging.

- **Session logs carry timestamps again.** `Session > Logging > Timestamp
  (strftime format)` has been present in the dialog all along, and the value
  was saved with the session, but nothing ever wrote it to the log — so the
  field looked like it worked and did nothing. Setting a pattern now stamps
  every logged line, as it did before the move to the 0.84 core. `%f` gives
  milliseconds; an empty pattern, the default, leaves logs exactly as they
  were. Packet and SSH raw-data logs are unchanged: they already carry their
  own timestamps. A button beside the field fills in a working pattern, or
  clears it, so the feature can be tried without knowing strftime. A pattern
  the system cannot make sense of is ignored rather than acted on, and says so
  once in the Event Log, so it is clear that the format is the problem.
  Refs hknet/KiTTY#30

- **Log rotation works.** `Session > Logging > Log rotation delay` was the
  same kind of dead setting: stored, shown, never acted on. It now starts a
  new log file at the interval you set. Rotation is declined, with a note in
  the Event Log, when the log file name has no time-varying `&`-code in it —
  reopening the same name would overwrite the log rather than rotate it, so
  a rotation delay on a fixed name would have destroyed the log every few
  seconds. Put `&T` (or `&Y&M&D`) in the name to use it.

### Changed

- **A `kitty.ini` now says which KiTTY wrote it, and the shipped
  `kitty.ini.example` says which release it came from.** Neither file carried
  a version, so a copy of one - pasted into a support thread, or found in an
  install folder years later - could not be traced back to a release. The
  `kitty.ini` KiTTY creates on first run now opens with the build version and
  date, and the sample shipped in the installers and ZIPs opens with the
  release it was packaged for plus a link to that version of the file. The
  copy in the repository is deliberately left unstamped: there, the branch or
  tag you are reading already says which version it is.

## 0.84.1.73-beta — 2026-08-11

### Fixed

- **No `{CONTROL}{SHIFT}<letter>` shortcut could ever fire.** Ctrl+Shift+A..Z
  was claimed for the User Command menu whether or not a command existed
  behind that letter, so a binding in `[Shortcuts]` was shadowed by an
  accelerator that led nowhere. The letters are claimed only where there is a
  command behind them.
- **Ctrl+Tab window switching could not be enabled.** The per-session checkbox
  it reads had gone missing in the port, leaving the feature with no way in.
  It is back in *Window > Behaviour*, with `-noctrltab` to override it from
  the command line.
- **`debug=yes` logged the session password.** The pscp and WinSCP command
  lines were written to the Event Log verbatim, credentials included; the
  logged copy is now redacted. The command actually executed is unchanged.
- **kageant: enabling "load remembered keys at startup" with nothing loaded
  overwrote the remembered list with an empty one.** The snapshot is taken
  only when there is something to snapshot.
- **The Event Log dialog is keyboard-usable**: its buttons are in tab order
  and the list itself is reachable with Tab.
- **kageant's key list lost every colour it set.** The custom-draw handler
  returned `CDRF_DODEFAULT` after choosing its colours, which also explains
  the grey that never appeared on not-loaded rows; and a selected row ignored
  them until `CDIS_SELECTED` is cleared for the paint.
- **A new kageant menu id aliased an existing command**, because the handler
  masks the low nibble of `wParam` — ids there must be multiples of `0x10`.

### kitty.ini: the shipped file is generated, and it is the documentation

- **`kitty/kitty_ini.h` is generated from `docs/examples/kitty.ini.example`.**
  The two were maintained separately and the shipped template had drifted 36
  options behind the sample, so a KiTTY that wrote its own kitty.ini never
  mentioned the `[Agent]` block, `restrictacl`, `verifyagent` or `namedproxy`.
  Every line is emitted commented out, so the generated file sets nothing and
  the compiled-in defaults continue to rule.
- **Every one of the 134 documented options was read against the code that
  consumes it**, and the descriptions that were wrong or empty were rewritten.
  Among the corrections: `savemode=file` is not a file-based session store
  (sessions stay in the registry; the mode only adds the `.sav` import, and it
  was abandoned upstream); `[Print] height` is the line pitch, not a character
  size; `bgimage`'s text named a key KiTTY does not read; `Folders` is the
  live folder list, not a legacy cache; `mouseshortcuts` named neither of the
  two chords it governs; `shrinkbitmap` applies to the *Stretch+* placement
  only; and fifteen `[Shortcuts]` actions ship with no default key, which
  nothing said.
- **The drift check covers all seven sections in both directions** and now
  also reports a key that is read into a variable nothing consults. It runs
  from the build (`check_kitty_ini`) and again as a release guard.

### Changed

- **`[KiTTY] antiidledelay` is now a plain interval in seconds.** It was
  divided by ten to count ticks of a fixed 30-second timer, so the value meant
  roughly three times what it said (60 gave 180 seconds) with 30-second
  granularity. The timer period is now the interval itself. Divide a
  carried-over value by three to keep the interval you had; values below 5 are
  treated as 5.
- **`[KiTTY] transparency=no` switches the feature off, not only its
  controls.** A session with a level saved used to open translucent while the
  configuration panel and menu entries were hidden. A session set to `-1` is
  now a real lock as well: the window menu does not offer the Transparency
  entries, the keyboard refuses, and `/transparency` declines. The ini answer
  is kept separately from the live state, so the console command cannot
  re-enable what the file disabled.
- **A paste of more than 5120 characters asks for confirmation**, matching
  Windows Terminal, and `pastesize=0` disables the warning — the reader
  previously ignored any value not greater than zero, so it could not be
  turned off.
- **ZModem is enabled by default.** The flag was 0 in the code while the
  shipped template said `yes`, so whether you had ZModem depended on whether a
  kitty.ini existed.
- **The saved-session list sorts naturally**, so `2` precedes `10`.
- **kageant's single startup toggle became two.** One tray item installed the
  login autostart *and* remembered the loaded keys; they are now separate
  items and separate checkboxes. `[Agent] loadonstartup` is renamed
  `loadkeysonstartup` and migrated on first read. Whether kageant starts at
  login is read from the autostart artifact, and the portable path verifies
  the Startup shortcut points at *this* kageant.
- **kageant tints the row of a key that has just been used** — blue when it
  signed, amber when the request was refused — reported from the agent core
  and identified by the stored key's fingerprint.
- **The multiple-icon feature is removed**: one flag, a key that could only
  switch it on, and a cycling path no caller reached. The 50 embedded icons
  and the per-session icon choice are unaffected, and the icon file selector
  now filters on `*.ico`.
- **`config.c` is back to upstream.** `kitty/kitty_config.c` replaces it for
  kitty.exe, so the KiTTY edits that sat in `config.c` were compiled into
  nothing.
- `licence.pl` moved to `cmake/`, beside the file that runs it.

## 0.84.1.72-beta — 2026-08-10

### Fixed

- **Ghost keys in the agent's list — cleaned up automatically.** 0.84.1.71's
  registry parser stripped a startup entry's `,plain`/`,encrypted`/
  `,SHA256:…` markers in place inside the stored list, so its walk re-entered
  the record and read each marker as one more entry — and the next save
  persisted those fragments as startup keys. The result: phantom entries
  named `plain`, `encrypted` or `SHA256:…` in the key list and an inflated
  "keys not loaded" count. The parser is fixed, and the first start of this
  release removes the phantoms .71 wrote. Only entries whose "path" is
  exactly such a fragment *and* names no existing file are touched — real
  keys, including ones waiting for an absent USB drive, keep their entry and
  their place in the offer order.

- **Generating a key of one type over a key of another could crash
  kittygen.** Generate an Ed25519 key, then generate an RSA key in the same
  window, and freeing the first key's remains could free a stray pointer.
  Pre-existing; found while building the in-memory protection below.

- **The licence text can be scrolled at last.** The licence boxes of KiTTY,
  kageant and kittygen had no scrollbar, and our licence text is longer than
  upstream's, so its tail — including the actual MIT licence — could not be
  reached at all.

- **Removing a key over IPC while the key list was open could trip an
  assertion.** The list now survives the key set changing under it.

### kageant: a real key-list window

The keys window was a fixed-size listbox with three buttons. It is now the
place the agent is actually operated from.

- **A real list.** Columns for a key's type, size, state, confirmation and
  remaining lifetime, with draggable widths; the window resizes and remembers
  its geometry. Double-clicking a key opens a details dialog whose fields can
  be copied — every fingerprint form, the comment, and each file the key was
  loaded from, with a *Load key now* for deferred keys.

- **The list is the offer order, so you can arrange it.** Drag rows to
  reorder; the order is what servers are offered, and every refused key
  spends one of the attempts a server allows.

- **Drop a key file on the window to add it.** And each key chooses for
  itself whether it loads decrypted or deferred (passphrase on first use);
  one state-aware button decrypts or re-encrypts whatever is selected.

- **New key, Stop agent, Settings.** *New key* starts the key generator —
  after verifying its signature, with an explicit override if you know why it
  is unsigned. *Settings* collects the `[Agent]` options that used to live
  only in kitty.ini or scattered tray toggles, including the notice timeout
  and the IPC controls below. The window opens by itself when kageant starts
  with nothing loaded and nothing pending — an empty tray icon told nobody
  anything.

### kageant: the agent protocol's security features now work

- **`ssh-add -t` (key lifetime) is honoured.** The agent used to read a
  constrained add, drop the constraint bytes unread, and answer *success* —
  stock PuTTY behaviour, but it meant a client asking for a one-hour key was
  told it got one and did not. Lifetimes now count down in their own column
  and the key unloads when its time is up.

- **`ssh-add -c` (confirm each use) is honoured per key.** The confirm flag
  is a real per-key property — set by `-c`, by the comment convention, or by
  a checkbox in the key's details — and the global setting is three-state
  (always / per-key / never) everywhere it appears.

- **You are told when a program changes the key set.** Any process running as
  you may add or remove keys over the agent protocol — that is the protocol —
  but it now happens in the open: a notice names the key and, where it can be
  established, the requesting program. A notice, deliberately not a prompt:
  an agent that blocks on a dialog breaks every scripted `ssh-add`.

- **And you can refuse it.** `[Agent] lockdownmode` refuses all key
  management over IPC; `blockipcadd` / `blockipcremove` refuse just one
  direction. The window's own buttons are never affected, and signing is
  never blocked — this locks the key *set*, not the agent.

- **Notices are kageant's own windows now, not tray balloons.** Windows focus
  assist swallowed balloons silently, which for security notices is the worst
  possible failure. The new notices stay up for a configurable time
  (`[Agent] noticetimeout`), hold while the pointer is over them, and open
  the key list when clicked.

- **Denied confirmations cannot wedge the agent quietly.** A denied
  confirm-storm can be stopped with one click ("stop asking"), and resuming
  is offered three ways — the tray, a button in the key list, and the notice
  itself — instead of being buried.

### kittygen: a fresh key no longer sits in memory in the clear

- **The generated (or loaded) private key is held encrypted in memory** and
  decrypted only for the moment it is saved, exported or has a certificate
  attached. The window is typically open for minutes while a comment,
  passphrase and filename are chosen; a crash dump, the pagefile or the
  hibernation file taken in that window used to contain the key in the
  clear — a clean close wiped it, but a crash never runs the wipe. kageant
  has protected its held keys this way since 0.84.1.44; the key generator
  now does the same, in both the window and the command-line tool.

- **kittygen states its circumstances.** Its title now carries the same
  `(portable)` / `(RESTRICTED)` markers as the other windows — this window
  holds a fresh private key, so "am I restricted?" matters here too — and a
  restricted kageant launches it restricted instead of unrestricted.

### kitty.exe: knowing which agent answered

- **A signed KiTTY now checks who is answering its agent requests.** Any
  process may own the agent name and pipe, and whoever does receives every
  key request. When the answering process is not our own signed kageant,
  KiTTY says so — once, quietly — instead of letting stock Pageant, an old
  KiTTY agent or something pretending to be one collect requests while you
  believe your keys sit behind kageant's protections. (Inactive in unsigned
  local builds, which cannot vouch for anyone.) Running another agent on
  purpose is a fine reason to switch the warning off: a checkbox under
  *Connection → SSH → Auth* — marked as the application-wide setting it is —
  or `[KiTTY] verifyagent=no`.

### Changed

- **kageant answers `-h`, `-help` and `--help`** with its actual options
  instead of silently starting. The PGP-fingerprints box now presents
  upstream PuTTY's master keys as the historic information they are, rather
  than implying they vouch for these binaries.

- **`kageant -noload`** starts the agent with the startup keys left alone —
  for a test run, or a machine where the sticks are elsewhere.

- **The tray menu can start terminal sessions again.** The classic-KiTTY
  session launcher in kageant's tray menu is back, launching the kitty.exe
  found beside the agent — and hard-gated: it appears only when that binary
  verifies.

- **The update-available box gained a "View release notes" button**, so what
  changed can be read before agreeing to it.

- **kitty.ini.example documents eight keys that had escaped it**, including
  the removable-media `[Agent]` settings from 0.84.1.71 and the
  `[KiTTY] funkeys` / `namedproxy` globals; the drift checker is clean again.

## 0.84.1.71-beta — 2026-08-08

### kageant: keys that live on removable media

A key kept on a USB stick or a network share is not there when you log in, and
is there later. kageant skipped it, said so, and left you to add it by hand every
time.

- **It waits for the drive instead.** A startup key whose file is not reachable
  is kept, and loaded the moment the drive appears — Windows says when that
  happens, so there is no polling. `[Agent] retrykeys` (on by default) turns it
  off; it does nothing at all unless a startup key is actually missing.

- **Optionally, the key goes when its media does.** `[Agent] unloadonremove`
  (off by default) drops keys whose drive has been removed, and brings them back
  when it returns. Off by default deliberately: pulling a stick should not break
  the session you are authenticating right then, and a loaded key is already
  protected in memory. **Nothing is ever deleted from disk.** A key that is also
  loaded from a file still present is left alone — the agent holds one key
  however many files it came from.

- **Keys keep their place.** The list is the order keys are offered to a server,
  and every key offered that the server does not want spends one of the attempts
  it allows before locking the account out. A key that comes back returns to its
  own position rather than the end.

- **A key you asked for is no longer lost.** The startup list was rebuilt from
  the keys currently loaded, so an entry whose drive was absent was dropped
  permanently: start with the stick unplugged, add any other key, and the entry
  was gone with nothing said.

### kageant: knowing which key is which

- **Each startup entry now remembers its key's fingerprint.** If a key file has
  been replaced — swapped on a stick, overwritten by an old backup, a copy that
  is not yours — kageant says so before loading it and shows both fingerprints.
  Accepting is permanent, because a key you rotated yourself looks exactly the
  same as one that was tampered with, and a warning you can only dismiss is one
  people learn to click through.

- **A failing key names its file**, and if it is in the startup list, offers to
  stop trying it. "Couldn't load this key (unable to open file)" at every login,
  naming nothing, was not something you could act on. (cyd01/KiTTY#522)

- **Removing a key removes it properly.** It used to come back at the next
  start: the startup list was only written when a key was *added*. Removal now
  drops every file that provided that key, including ones whose media is absent,
  and takes the key out of the saved offer order so it cannot reclaim its old
  position later. Remove also asks first now.

- **The key list shows the state in its own column**, so "(encrypted)" is no
  longer pushed off the edge by a long comment — that is the field saying
  whether a key is usable now or will ask for a passphrase first.
  Double-clicking a key shows its full fingerprint, its comment, and every file
  it was loaded from.

### Fixed

- **An empty remote clipboard write no longer clears your clipboard.** A
  multiplexer sends one whenever a selection gesture selects nothing — a
  double-click below the prompt, a drag that did not move — and an accidental
  click threw away whatever you had copied. (cyd01/KiTTY#495)

- **Three settings that were shown but did nothing, or lied.** "Lines scrolled
  per wheel turn" (*Window → Scrollback*) had never been read by anything; it
  works now, and the panel explains its two negative values. The kscp flags
  default to `-r`, so dropping a **folder** on a terminal uploads it, which the
  panel had always claimed. The "Alternate host name (HostAlt)" field is gone —
  nothing ever read it.

- **Importing a `.ktx` session file could silently weaken it.** Its loader kept
  its own copy of every default, and two had drifted: remote clipboard writes
  came back as *Allow* where the setting says *Ask*, at a 64 MB limit rather
  than 16. The fallbacks all come from one place now.

### Changed

- **Passphrases typed while adding keys are kept encrypted** and scrubbed after
  a minute even if the add is abandoned half-way. They were held in the clear
  until the add finished, and an add that never finished held them until kageant
  exited. `[Agent] passphrasecacheseconds` adjusts it.

- **File transfers default to SFTP** rather than the legacy SCP protocol, which
  OpenSSH deprecated and which many hardened servers no longer offer. SCP stays
  selectable per session for equipment that has nothing else.

- **The WinSCP executable says it is not a setting of this session** — it sits
  among per-session options but is shared by all of them.

## 0.84.1.70-beta — 2026-08-08

### Fixed

- **"Inherit New Session…" inherited nothing.** It opens a new window at the
  configuration box carrying the current session's settings — except it did not:
  the settings were handed over through a temporary saved session that the
  original window deleted before the new one could read it, so the box came up
  blank. Everything now travels through memory shared between the two windows,
  which cannot race. As a consequence a session's stored password no longer takes
  a trip through the settings store on its way to a new window, a box opened from
  a restricted window is itself restricted, and one opened from a window whose
  master password is unlocked no longer asks for it again.

- **`kitty.ini` no longer eats its own values.** A value was taken verbatim from
  after the `=` to the end of the line, so `configdir = C:\somewhere` carried the
  space into the path and the directory was never found — and quoting the path,
  the obvious next move, made it worse by keeping the quotes. Values are now
  trimmed of surrounding whitespace and of one pair of matching quotes.
  (cyd01/KiTTY#549)

- **A `configdir` that is not there says so.** It used to be ignored in silence,
  and KiTTY started on a different set of sessions with nothing to explain why.
  You are now told what was not found — whether the drive is missing, or the path
  under an existing parent — and asked whether to start anyway.

- **The `opennewcurrent` shortcut opened a connection, not a configuration box.**
  It duplicated the session instead, which is what the `duplicate` shortcut is
  for.

### Line spacing

- **Rows can be given more air** — *Window → Appearance*, "Line spacing", a
  percentage of the font's own line height from 100 to 300. The extra is shared
  above and below the text, so the glyphs stay centred rather than hanging from
  the top of a taller row. Above 100 % the line-drawing characters stop joining
  up between rows: the gap between cells is real and the terminal cannot paint
  across it, which is why the default is 100. (cyd01/KiTTY#524)

### Quick connect

- **The host comes with you.** In quick connect, "Inherit New Session…" now
  carries the current host name into the new configuration box, selected — so the
  next machine in a cluster is reached by editing one character and pressing
  Enter, with every other setting already in place. Bind
  `[Shortcuts] opennewcurrent` to a key and that is one keystroke per machine.
  Outside quick connect the box opens without a host, exactly as before.
  (cyd01/KiTTY#519)

- **The configuration box says when quick connect is on**, in its title. Until
  now the only sign was where the caret happened to be.

- **Loading "Default Settings" arms quick connect immediately.** It used to take
  effect only at the next start, so the documented way of switching into that
  mode appeared not to work at all. Loading any other session switches it off
  again.

### Changed

- **The "Alternate host name (HostAlt)" field is gone** from *Connection → Data*.
  Nothing ever read it: it held the host that "Inherit New Session…" had just
  cleared, for a feature that was never finished. Saved sessions that carry the
  value still load.

- **The SSH certificates guide** explains why someone arriving from an older
  KiTTY thinks certificate support is missing, and how to revoke a certificate.

## 0.84.1.69-beta — 2026-08-07

### Workplace proxy mode

Some days the proxy is not a property of any session — it is a fact about where
you are sitting. At a customer site, on a VPN, in a hotel, everything has to go
through one local proxy, and editing every session to say so (and remembering to
undo it) is the wrong shape of work.

- **One proxy for every connection, until you switch it off.** Pick a named proxy
  in *Connection → Proxy*, say how long for, and every connection KiTTY makes
  goes through it — from the configuration box, the launcher, a desktop shortcut,
  an `ssh://` link or an auto-reconnect — whatever each session stores. The
  launcher's tray menu does the same in one click, using the proxy and the
  duration you chose last. **No session is modified**, so there is nothing to
  undo afterwards.

- **It cannot be left on by accident.** The mode is held by the session launcher:
  switch it off, let the time run out, or stop the launcher — logging off,
  shutting down or killing it all end it, with nothing left behind. A launcher
  that KiTTY started only to hold the mode closes again when the mode ends
  (`[Launcher] exitwithworkplace=no` keeps it); one you started yourself always
  stays, and switching the mode off from its own menu never closes it under you.

- **A window says whether *this connection* went through the proxy** — a dark
  green frame and `⇄ workplace proxy` in the title, for as long as that
  connection lives. A window that was already open when you switched the mode on
  is left alone, because it is not going through it; one that is keeps saying so
  after the mode ends, because an established connection cannot be re-routed.

- **You are told when it matters, once.** A notice near the clock says when the
  mode goes on, when it goes off and when it times out — and once, on the next
  start of any kind, if it ended because the launcher went away. Only the timeout
  notice offers to switch it back on; if you switched it off yourself, KiTTY
  assumes you meant it. The notice stays up while the pointer rests on it.

- **If the proxy stops answering** — usually because you have left the place it
  belongs to — the failed connection offers to take you to *Connection → Proxy*.
  It does not switch anything off on your behalf.

### Named proxies

- **A named proxy can say whether its Name/IP is a machine or a saved session.**
  PuTTY always tries a proxy name as the title of a saved session first, which is
  how a jump host that happens to share a name with one of your sessions quietly
  pulls that session's entire configuration — its user name, its key, its own
  proxy — into the connection. Here KiTTY parts company with PuTTY deliberately,
  because a setting whose meaning depends on what your session list contains is
  neither clear nor safe: each proxy now states which it is. Nothing changes
  unless you want it to — proxies that say nothing keep PuTTY's behaviour, and
  `[KiTTY] namedproxy=hostname` switches the default for all of them.

- **The Event Log says which reading was used.** The two can reach the same
  machine by the same route and differ in everything else, so a connection that
  worked was never evidence of which one ran.

- **Choosing a named proxy for a connection no longer overwrites the session.**
  The droplist on the Session panel is an override that lasts for that connection
  only, and its caption says so while it is armed. Adopting a preset permanently
  is now a separate, deliberate act — *Load named proxy pre-sets…* on the Proxy
  panel — with a confirmation naming everything it replaces, including the user
  name and password.

- **The editor fills in the usual port, and asks before saving without one.** A
  definition with no port reached the connection as port 0 and surfaced as
  "Cannot assign requested address", which reads as a network fault rather than
  an empty field.

- **Proxy chains are bounded at five links** (`[KiTTY] proxychainmax`), with every
  link written to the Event Log in order. Refusing an over-long chain used to
  crash instead of reporting it.

### Fixed

- **Save could save over the wrong session.** With the session-name box empty,
  Save used the position of the highlighted row against the *unfiltered* list, so
  after typing in the search box it could write your settings over a different
  session entirely. Save is now greyed out until the box has a name in it.

- **A fresh configuration box treated the restored session as "loaded"** and
  could save over it without being asked to.

### Changed

- **A host that writes your clipboard is asked about first.** For new sessions,
  remote clipboard writes default to **Ask** rather than Allow, and the largest
  payload a host may write is 16 MB rather than 64. Existing sessions keep the
  settings they have.

- **KNOWN-ISSUES.md carries limitations, not five betas of history.** The
  release-by-release changelog it had accumulated is on the releases page, pinned
  per tag; four live limitations that were buried in it moved up to where they
  belong.

## 0.84.1.68-beta — 2026-08-03

### The remote clipboard

A terminal can be asked by the machine at the other end to put something on your
clipboard, or to hand over what is already there. KiTTY now does both, and the
second one asks first.

- **A remote host can set your clipboard (OSC 52).** Programs that copy for you —
  `tmux`, `neovim`, a script that wants to hand you a URL — work over the
  connection instead of needing a mouse selection. *Window → Selection → Remote
  clipboard* controls it, and it defaults to **Allow**, matching every comparable
  terminal: this direction changes what you paste next, but it cannot disclose
  anything to the host. Set it to **Deny**, or **Ask** to be prompted.

- **A remote host can ask to READ your clipboard — and you are asked every
  time.** This is the direction that can leak, because a clipboard holds a
  password for half a minute at a time and the host chooses when it asks. It
  defaults to **Deny** and there is deliberately **no Allow setting**: a
  permission to read can only be granted from the prompt, with the request on
  screen, and it always expires. The prompt shows how much text would be sent and
  the first few characters of it, and offers to allow the one request, the next
  few minutes, a number of requests, or the rest of the session — with the
  narrowest option pre-selected. **Deny** is the default button.

- **Nothing leaves the window while you are working somewhere else.** A granted
  permission is suspended when the window loses focus and resumes when you come
  back, without asking again. Covers all three clipboard protocols. Switch it off
  in *Remote clipboard* if a background job needs to copy its own output.

- **A host that asks too often gets refused, not rewarded.** There are limits on
  how many reads a grant is worth, how close together they may come, and how
  often you can be prompted at all. Exceeding the pacing limit refuses that one
  request and leaves your grant alone — the settings are in *Remote clipboard →
  Limits*, along with a ceiling on payload size (64 MB) and a cap on how often a
  server may overwrite your clipboard (10/second).

- **You can see when the clipboard is being used.** The title bar shows a
  clipboard icon with an arrow — up when data left you, down when the host put
  something in — and on Windows 11 the window frame is tinted, amber for a read
  and blue for a write. A standing permission is shown at the end of the title in
  brackets, greyed with a pause mark while it is suspended. Tray notifications
  cover refusals and oversized payloads. All of it is in *Remote clipboard →
  Notices*.

- **KiTTY answers the kitty terminal's clipboard protocol (OSC 5522) as well.**
  Unlike OSC 52 it can say who is asking, so a program you have approved once is
  not asked about again while that lasts, and it has real error codes instead of
  silence. Reads are served; writes answer "not implemented" so an application
  falls back to OSC 52.

- **far2l clipboard payloads over about 2 KB no longer vanish.** Anything larger
  was silently truncated and then dropped, with no error at either end. Verified
  to 80 KB.

- **The clipboard settings have their own panels.** They had outgrown *Window →
  Selection*, which was showing labels cut off at the edge. They are now under
  *Window → Selection → Remote clipboard*, split into permissions, *Limits* and
  *Notices*.

### Fixes

- **The login script never ran.** A session's login script — the stored
  expect/send pairs that answer a login prompt for you — has not executed at any
  point in the 0.84 line. The settings saved, the interface was present, and
  nothing about it looked wrong; what the port had lost was the step that arms it
  before a connection. It now runs on connect, on **Restart Session** and on every
  automatic reconnect. Inherited from classic KiTTY.

- **The login script is readable and editable again.** *Connection → Data* showed
  its raw stored form in a single-line box, where it could not be read and where
  typing produced a value nothing could open. It is now a multiline editor with
  one entry per line, plus a **Load from file** button. A file picker beside it
  was writing to the *rutty* setting instead, silently changing a different
  feature; it is gone.

- **A saved login script is protected at rest**, the same way the password stored
  beside it is.

- **Save no longer replaces a session you never opened.** Clicking a name in the
  session list only fills in the name — it does not load that session — so
  pressing **Save** afterwards overwrote it with whatever was in the dialog:
  host, port, protocol and all. KiTTY now asks first, defaulting to **No**, and
  only when the session exists and was not the one you loaded.

- **Long settings are no longer truncated**, and the buffer they are read back
  into grew to match.

- **The restricted-ACL option says when it is on** — and is now applied in the
  places it was being skipped.

- **"Save settings on exit" and the AltGr option do what they say.**

- **Title placeholders and a fixed window position behave.** The pinned position
  is stored the way Windows actually applies it.

- **The launcher's update notice does something when clicked.**

### Removed

- **KiTTY no longer writes encrypted `.ktx` configuration files.** They were
  encrypted under a key compiled into every copy of KiTTY, so anyone with the
  program could read them — the protection was apparent rather than real. Reading
  them still works, so existing files and imports are unaffected, and anyone who
  used the feature is told once, with a dialog, what to do instead. The
  **Shift+F12 / Shift+F11** scramble shortcuts are gone for the same reason.

- **Five bookkeeping values are no longer written to the registry.** Nothing ever
  read them.

- **An installer action that never worked has been removed.** It was meant to
  stop Windows reopening your KiTTY windows after a background upgrade, but it
  ran too late in the install to have any effect. Deployers who want that can
  pass `MSIDISABLERMRESTART=1` on the `msiexec` command line, where it does work.

### Other

- **A session can hide its own window buttons** — system menu, Close, Minimize,
  Maximize — for kiosk and embedded use.

- **KiTTY explains why it still asks for the master password** after you switch
  the feature off.

## 0.84.1.67-beta — 2026-08-01

- **A disconnected window still says which connection it was.** When a session
  ended, the title was replaced with `KiTTY (inactive)` — so a screenful of dead
  windows all read the same thing and none could be told apart. The window now
  keeps the title the session gave it and adds the state at the end:
  `user@host: ~ (inactive)`, or `⚠ user@host: ~ (disconnected)` when the
  connection was lost. The name stays in the first few characters, where it
  survives the taskbar cutting the title short. Fixes hknet/KiTTY#22.

- **A lost connection is marked as lost.** The warning marker in the title was
  unreachable whenever auto-reconnect was enabled — which is the default, and
  precisely the case that leaves a screenful of dead windows. It is now set when
  the link drops, and cleared when the session comes back.

- **A session set not to reconnect reports its errors again.** With the global
  auto-reconnect switch on and *Attempt to reconnect on connection failure* off
  for a session, a dropped connection produced neither a retry nor a message:
  the error was swallowed and the window simply went quiet. The per-session
  setting is now part of the decision, so such a session falls through to the
  normal error report. Inherited from classic KiTTY.

- **Quick connect: start from Default Settings and type a host.** The
  configuration box opens with the session used last, which is the wrong
  starting point if you connect by typing an address — the settings that arrive
  belong to whichever host you visited last. Load **Default Settings** once and
  KiTTY remembers that, opening on the defaults with the cursor already in
  *Host Name (or IP address)* and its contents selected, until you load another
  session. Typing an address into an unsaved session does not change that, so
  the mode survives connecting. `loadlastsession=no` in the `[ConfigBox]`
  section of `kitty.ini` makes it permanent. Fixes hknet/KiTTY#23.

- **`ssh://` links work on the command line and from the browser.** KiTTY
  registers itself as the handler for `ssh://` URLs but could not read one:
  every link its own handler delivered arrived as a hostname that could not be
  resolved. `ssh://[user@]host[:port]` is understood again, as is
  `kitty://session-name` for a saved session. A password in the URL is parsed
  only so that it cannot be taken for part of the address, and is then
  discarded.

- **A URL without a port connects to the right port.** `ssh://host` and
  `telnet://host` set the port to "unspecified", and nothing turned that back
  into 22 or 23, so the connection attempt read `port -1` and failed. Both now
  take the protocol's own default.

- **Registering KiTTY for URLs and for `.ktx` files works without administrator
  rights, and stops taking over other programs' settings.** `-sshhandler` and
  `-fileassoc` wrote to a machine-wide part of the registry, so from an ordinary
  prompt they registered nothing at all — while reporting success. They now
  register for the machine when run as administrator (the machine-wide
  installation asks for the rights itself) and for your account otherwise; a
  protocol or extension another program opens is reported and left alone unless
  `-force` is given, in which case the previous setting is exported to a `.reg`
  file and the report names the command that restores it. `-uninstall` removes
  what KiTTY registered, and a portable KiTTY asks before writing to the
  registry at all. The URL scheme for opening a saved session is now `kitty://`;
  `putty://` is registered only with `-puttyurl`, and read either way.

- **`-help` prints the command-line options.** KiTTY had no way to ask: the list
  existed in the program but nothing ever displayed it, and it had gone stale —
  it documented seventeen options this port does not have. It has been checked
  against the real command line and now covers the current ones, including quick
  connect and the registration switches above.

- **The Event Log has a Clear button**, and no longer disappears from under you.
  A device that sends a channel message for a channel that has just closed — a
  Cisco does this on every logout — could make the window and its Event Log
  vanish at the moment you clicked something, because that path quit the program
  without honouring the rule that an open Event Log defers the close.

## 0.84.1.66-beta — 2026-07-29

- **The configuration box no longer crashes when you start a session from
  another page.** Changing a session name, switching to any other page of the
  dialog — *Connection > SSH > Bugs*, say — and pressing **Start** ended KiTTY
  with an assertion failure instead of opening the session. The saved-session
  list exists only while the *Session* page is on screen, while **Start** and
  **Open** sit at the bottom of the window and can be pressed from anywhere;
  with the list not displayed there is nothing highlighted to prefer, so those
  buttons now simply launch the settings in front of you. The same fault could
  be triggered with **Ctrl+G** from another page, and is fixed too.

- **Clicking a saved session no longer jumps the highlight to the first one.**
  With session names that sort before "Default Settings" — anything starting
  with a digit, so IP addresses in particular — clicking a session moved the
  highlight to the first stored session while the name box showed the one you
  clicked; typing such a name did the same. The list is found with a binary
  search, which needs a sorted list, and "Default Settings" is pinned to the top
  without sorting with the rest, so the search always ran off the near end; it
  is now confined to the sorted part. Picking a session with the mouse also no
  longer re-runs the type-ahead search at all. Reported as hknet/KiTTY#19.

- **kittygen no longer crashes when a certificate is added to a key you have
  just generated.** *Key > Add certificate to key* (and *Remove certificate from
  key*) ended the program outright if the key had been generated in that session
  rather than loaded from a file. The fault is inherited from upstream PuTTY,
  and it survived because the natural way to try the feature is on a key you
  loaded, which was never affected.

- **kittygen clears a generated private key out of memory.** A key you generated
  stayed in the program's memory in the clear until the process ended — not
  wiped when the window closed, and a second **Generate** left the first key
  behind as well. Keys are now cleared when they are replaced and when the
  window closes, along with the mouse-movement entropy collected to make them.
  Passphrases were already handled correctly. `kittygen-cli` gets the same
  treatment on one error path: failing to open the output file skipped the
  cleanup that wipes the key and both passphrases.

- **How to use SSH certificates is now documented.** KiTTY has long been able to
  attach a certificate to your key, take one on the command line, and trust a
  certification authority that signs host keys — none of which was written down
  anywhere. **[docs/SSH-CERTIFICATES.md](docs/SSH-CERTIFICATES.md)** covers both
  halves end to end, including the OpenSSH server side (`TrustedUserCAKeys`,
  `AuthorizedPrincipalsFile`, host certificates) and a throwaway local lab for
  trying it out without touching a production server.

- **Binaries no longer carry the build machine's directory names.** Assertion
  messages embedded the full path of the source tree as built; they now read
  `/kitty/...`, which also makes builds reproducible across machines. From
  upstream PuTTY, together with a fix to three SSH-1 error paths that blamed the
  server for a protocol violation it had not been told about.

## 0.84.1.65-beta — 2026-07-28

- **"Send to tray on startup" is back, and works again.** The setting was still
  saved with every session, but there was no way left to see or change it, no
  way to switch it on for a single launch, and a session that had it set simply
  opened as a normal window — so sessions kept for SSH tunnels no longer tucked
  themselves away. The checkbox is back in **Window > Behaviour**, together with
  **Maximize on startup** and **Full screen on startup**, which had disappeared
  the same way; `-send-to-tray` works on the command line again (this is what
  the launcher writes into the shortcuts it creates); and a session set to start
  in the tray now goes there once it is connected, so a host-key or password
  prompt is never hidden behind the tray icon. Sessions that had the option set
  all along need no change — they simply behave as configured again.
  Refs hknet/KiTTY#20

- **The kageant passphrase prompt no longer opens off-screen.** When the
  terminal asking for the key was minimised — a shortcut set to "Run:
  minimized", for instance — the prompt was positioned relative to that
  minimised window and ended up far outside the visible desktop: listed in the
  taskbar, impossible to bring into view, with the session waiting for a
  passphrase that could not be typed. The prompt now ignores a minimised window
  and always opens inside the visible area of a monitor.
  Refs hknet/KiTTY#21

- **Portable KiTTY no longer depends on the PC it was set up on.** A portable
  install used to keep its master password in the Windows registry of that one
  machine, so the same folder copied to another PC could not open its saved
  passwords — and a newly created portable install inherited that leftover,
  could never set up a master password of its own, and silently protected its
  passwords in a way that only worked on the machine that wrote them. Portable
  installs now keep this next to their sessions, in a `Security` folder. If
  yours relied on the registry, it is moved there once, at startup, and KiTTY
  tells you where the folder is — copy it into your other portable installs if
  they share the same master password.

- **A master password that protects nothing is now cleaned up.** Exporting
  sessions on 0.84.1.48–0.84.1.65 quietly turned the password you typed into a
  master password for your own sessions. Where nothing is actually protected
  with it, it is now removed at startup, silently. Anything still protected with
  it is left exactly as it is.

- **Exporting sessions no longer creates a master password.** "Export all" now
  asks how the exported files should be protected: with a password of your
  choosing, which lets them be imported on any PC, or for this Windows account
  on this PC only. The password belongs to the exported files alone — it is
  shown once when the export finishes, with a Copy button, and nothing about
  the sessions saved on your machine is changed. Previously exporting quietly
  set up (and permanently stored) a master password for your own session store
  as a side effect, one you may never have been told about.

- **Importing asks for the import password.** If the files were exported with a
  password, KiTTY asks for it once for the whole import; a wrong password can
  be retyped three times and then leaves your sessions untouched rather than
  half-imported. Files exported for one PC and account import with no prompt at
  all, and say so plainly if they are opened on a different PC or account
  instead of importing sessions with blank passwords. Imported passwords are
  always re-protected by the store they land in.

- **A portable install can now be told to protect passwords with Windows,
  permanently.** `[KiTTY] PortablePasswordProtection` accepts a new value,
  `dpapi`: saved passwords are protected for this Windows account on this PC,
  no master password is created, and KiTTY never asks you to set one. This was
  previously reachable only by cancelling the master-password dialog by hand,
  so an unattended install or import that wanted it had no way to say so and
  the only scriptable alternative was storing passwords in the clear.
  Passwords protected this way do not travel: copied to another PC or Windows
  account they cannot be decrypted. `-masterpwfile` is refused in this mode
  rather than one of the two quietly winning. The default (`master`) is
  unchanged.

- **Session files can now carry a password in the clear, on purpose.** If you
  roll sessions out with a script, write the password as
  `Password\PLAIN:yourpassword\` and KiTTY will take it exactly as given, then
  protect it properly the first time that session is saved. Previously any
  password without one of KiTTY's own protection markers was assumed to be
  encrypted by a very old KiTTY and was decoded on that assumption — so a
  password written in the clear was silently turned into garbage, and you only
  found out when the login failed. Unmarked passwords are now decoded only when
  the value really carries the old format's signature, and are otherwise taken
  literally. Genuine old session files still import exactly as before. Note
  that a file containing `PLAIN:` is a cleartext secret until it is imported —
  treat it accordingly and delete it afterwards.

- **The diagnostic dump has been removed.** `/savedump` and the `kitty.exe
  -savedump` command-line switch are gone, along with the `kitty.dmp` file they
  produced. The dump was meant to be sent in with a bug report, but it was
  written encrypted under a key compiled into the program and KiTTY shipped no
  way to read one back — so neither you nor anyone helping you could open the
  file the instructions told you to send. Alongside that it carried a standing
  risk of leaking configuration secrets into a file people were encouraged to
  share, and it could hang partway through writing. For troubleshooting, use
  the **Event Log** (right-click the title bar → *Event Log*) and session
  logging (**Session → Logging**) and attach those instead. A `kitty.dmp` left
  over from an earlier version is not read or updated by KiTTY and can be
  deleted.

## 0.84.1.64-beta — 2026-07-26

- **`restrictacl=yes` hardens every KiTTY process from one setting.** KiTTY
  inherits PuTTY's `-restrict-acl` option, which locks the Windows process down
  so other programs running as you cannot read its memory — where a session
  password sits while you are connected. It previously had to be added to each
  shortcut target one by one, and anything you overlooked stayed unprotected.
  `restrictacl=yes` in the `[KiTTY]` section of `kitty.ini` now applies it to
  the terminal windows, to sessions opened for you from the configuration box,
  to the tray launcher, and to **kageant**, the process that actually holds
  your loaded private keys. Off by default. `kittygen` does not read it and
  still takes `-restrict-acl` on its command line.

- **…and that setting is read from `kitty.ini` only, never the registry.**
  Global settings are normally looked up in the registry first and in
  `kitty.ini` only as a fallback. For a hardening switch that order fails in
  the dangerous direction: a leftover registry value would silently discard the
  `restrictacl=yes` written in the file, with nothing to say the hardening had
  been skipped.

- **Silent installs have defined behaviour for open windows.** A silent (`/qn`)
  upgrade — also how package managers drive the installer — closes open KiTTY
  windows and reopens them afterwards with their sessions reconnected, as the
  interactive upgrade does. An unattended installation run by a management
  system under the machine account closes them without reopening, because
  there is no desktop to reopen onto; `MSIDISABLERMRESTART=1` selects that
  behaviour explicitly.

## 0.84.1.63-beta — 2026-07-26

- **The configuration backup is now taken *before* something is overwritten or
  deleted.** KiTTY keeps timestamped copies of its configuration, but it only
  ever wrote one *after* a change — the wrong moment for the case a backup
  exists for. A copy is now written immediately before a saved session is
  overwritten, a session is deleted, or a folder is deleted, so the newest
  backup still contains whatever just disappeared. Saving a session under a
  name that does not exist yet writes none: there is nothing to preserve yet.

- **…and no longer on every session you open.** Opening a session went through
  the same path and wrote a copy each time, so a handful of opens pushed every
  earlier backup out of the retention window. A copy is now written only when
  something has actually been changed, and the export runs in the background
  instead of holding up the configuration window.

- **The backup file no longer loses part of what it stores.** The registry
  backup is produced by Windows' own registry exporter rather than written by
  KiTTY. The previous writer stored no binary values at all and turned
  multi-value entries into plain text, so window positions and sizes, and
  kageant's startup key list, came back missing or unusable after a restore.
  Everything is now preserved exactly, and the file is a genuine `.reg` that
  can be inspected or imported by hand. Backups written by earlier versions are
  still restored as before.

- **The configuration password has been retired.** `/configpassword` and
  `/-configpassword` are gone and backups are no longer encrypted. The
  mechanism protected a copy of data the registry already protects — saved
  passwords are held there with Windows DPAPI — while keeping its own key in
  plain text in that same registry, and the copy in `kitty.ini` was scrambled
  only with a value built into every KiTTY. Existing encrypted backups remain
  readable: KiTTY asks for the password when loading one.

- **Portable installs: backups were incomplete and were never tidied up.** The
  launcher configuration was never included in a portable backup although the
  documentation described the backup as a complete copy, so restoring one
  silently lost the launcher entries; and the clean-up meant to keep the newest
  `portablebackupcount` folders never ran at all, whatever that setting said. A
  portable backup now contains everything in the configuration folder except
  the programs, the `Backups` folder and log or dump files, so future additions
  are included automatically. **On upgrading, the first backup written will trim
  accumulated folders to `portablebackupcount` (5 by default)** — raise it, or
  copy them aside, to keep more.

- **New registry backups are named `kittynew-*.sav`.** The intended name never
  took effect, so they were written as `kitty-*.sav` — the same name an older
  KiTTY installed alongside uses for its own backup, which was exactly what the
  name change was meant to avoid. Existing `kitty-*.sav` files are left alone
  and are still read if a restore is needed.

- **The Kex, Host keys and Cipher lists show every algorithm.** The lists were
  shorter than their contents, so the last entries — and the
  `-- warn below here --` marker that separates the algorithms KiTTY considers
  weak — could only be reached by scrolling. They now show everything at once
  and grow by themselves if an algorithm is added.

- **Two configuration-window fixes.** *Delete* on "Default Settings" used to
  beep, which reads as a broken button; it now explains that this is the
  template new sessions start from and offers what is actually available —
  hiding it from the list. And **Ctrl+G** jumps to the session search after
  clearing the folder filter, so it searches every folder, where Ctrl+F
  searches only the one being viewed.

- **Documented:** what a restored backup does and does not bring back. Restoring
  a **registry** backup on another computer or user account returns the sessions
  but not their saved passwords, because Windows ties those to the account that
  saved them. Portable stores are unaffected — there passwords are protected
  with the master password and are made to travel with the store.

## 0.84.1.62-beta — 2026-07-25

- **SSH security confirmations can now appear inline in the terminal.** The
  confirmations for an unknown host key, a changed host key, or a weak/legacy
  algorithm can be shown OpenSSH-style in the session window — the details are
  printed and you answer by typing — instead of a modal dialog box that grabs
  focus. Turn them on per prompt in `kitty.ini` under `[KiTTY]` (default `yes` =
  classic dialog, `no` = inline); every choice the dialog offers is available
  inline, so nothing is lost by going inline:
  - `modalnewhostkeyconfirmation` — unknown (first-seen) host key: `yes` accepts
    and caches it, `once` connects without caching.
  - `modalchangedhostkeyconfirmation` — changed host key: a deliberate two-step
    confirmation — `yes` accepts the new key for this connection, then
    `confirmed` replaces the stored key. A bare `yes` is re-asked, `no` or Enter
    keeps the old key and connects once, Ctrl-C abandons.
  - `modalweakkeyconfirmation` — weak or legacy algorithm, including the key
    exchange used by older servers.

  Each setting is independent, so some prompts can stay dialogs while others go
  inline. During an already-authenticated session (a rekey) the running program
  owns the terminal, so these abort the connection rather than prompting.

- **Session folders can be renamed, and deleted without losing sessions.**
  Renaming a folder was previously impossible, and deleting one that still held
  sessions quietly did nothing at all — the folder was back the next time KiTTY
  started. Both now work properly, in the registry and in portable mode:
  - **Rename** by selecting the folder, typing the new name over it and pressing
    the button, which relabels itself to *Rename* so the action is visible. The
    sessions in the folder move with it.
  - **Deleting** a folder that still contains sessions asks first, and moves
    those sessions to the root list rather than deleting them.
  - **Creating** a folder is now an explicit choice — pick `<new folder...>` at
    the top of the folder list, type the name, press *New folder*. Previously a
    name typed while something else was selected could create a folder nobody
    asked for, including one whose name was no longer visible anywhere.
  - The **root list** shows every session, so each one that lives in a folder is
    marked with it in brackets. The root's own label can be renamed too — it is
    only a label, no session is moved or changed by it, and typing the built-in
    name back restores it.
  - Fixed: saving a session no longer re-files it based on which folder happened
    to be **viewed**. Loading a session now follows it into its folder, and only
    a folder that is deliberately changed is applied — so moving a session
    between folders still works, but can no longer happen by accident.

- **Application-wide settings are now grouped** in the configuration window:
  *Check for updates* and *show / edit / delete old putty/kitty sessions* sit in
  their own **Application** box instead of among the settings of the session
  being edited.

- **Documented:** the `-restrict-acl` command-line switch, which starts KiTTY
  with a restricted process access control list so that other programs running
  as the same user cannot open or tamper with the process, is now described in
  the feature documentation. The switch itself is long-standing; 0.84.1.61-beta
  fixed it being applied unconditionally to sessions started from the
  configuration window.

## 0.84.1.61-beta — 2026-07-23

- **Sessions started from the configuration box no longer run with an
  unintended restricted process ACL.** Since the 0.84 port began, every session
  window spawned from the configuration box (Start, Enter, Duplicate Session,
  "open new with current settings" — including every password-authenticated
  session) was unintentionally launched in the `-restrict-acl` hardening mode,
  regardless of how KiTTY was started. That mode locks the process down so
  tightly that the Windows **Restart Manager cannot inspect it**: during an
  in-place upgrade it reports *"a critical application holds files in use — a
  reboot will be necessary"*, shows no files-in-use dialog, and closes nothing
  gracefully — which is why windows never restarted after an upgrade, and the
  root cause behind the 0.84.1.58 upgrade rollbacks. It can also interfere with
  accessibility and automation tools. The restricted ACL now applies only when
  explicitly requested via `-restrict-acl`. The improved upgrade behaviour
  takes effect for upgrades **from** this version to a future one: the
  installer's files-in-use handling can then offer to close and restart the
  open KiTTY windows.

## 0.84.1.60-beta — 2026-07-22

- **Session picking in the configuration box is predictable now — the buttons act
  on what you see.** The **Start** button starts the session you just selected in
  the list with a single click; previously it silently started the configuration
  loaded earlier (usually the auto-loaded last session) while the name box
  already showed your selection (hknet/KiTTY#18). While the live search is
  filtering, **Open** and **Start** both act on the highlighted match. The two
  buttons also differ in where the session opens now: **clicking Open** opens it
  in the current window — classic behaviour, the configuration box closes —
  while **Start**, like pressing **Enter**, starts it in a new window and keeps
  the box open for launching the next one. Loading a session, tweaking its
  settings and test-driving them with Start works unchanged.
- **Ctrl+F jumps to the session search from anywhere in the configuration
  window.** From any settings panel — or right after starting a session with
  Enter — Ctrl+F returns to the Session panel with the search field focused and
  its content selected, so just typing starts a new search. No more clicking
  back to the Session panel and tabbing to the field.
- **Tray icons are easier to hit.** kageant's tray icon now opens its menu on a
  plain left click too (previously right-click or double-click only), and
  double-clicking the launcher's tray icon opens a new KiTTY configuration
  window.

## 0.84.1.59-beta — 2026-07-22

- **In-place upgrades are reliable again — they no longer stall or roll back when
  KiTTY windows are open.** Installing a newer version over a running KiTTY could
  silently fail and leave the old one in place: the Windows Restart Manager
  reported *"a critical application holds files in use — a reboot will be
  necessary"* and rolled the whole upgrade back. It struck when a session started
  from the configuration box's **Start/Open** was running — which includes **every
  password-authenticated session**, plus *Duplicate Session* and *open new with
  current settings* — because those sessions were launched by an internal path
  that never registered with the Restart Manager, so it refused to shut them down.
  Two changes fix it: the installer now **closes any running KiTTY before it
  upgrades**, so an in-place upgrade always completes no matter what is open; and
  those config-box / password sessions now register with the Restart Manager like
  every other window. This also gives a clean way off the affected 0.84.1.57 and
  0.84.1.58 — install 0.84.1.59 once and updates work normally from then on. Note
  that the installer now closes your open sessions during an upgrade; reconnect
  afterwards. **0.84.1.58-beta was withdrawn shortly after release because of this
  upgrade bug; 0.84.1.59 supersedes it** (it also carries 0.84.1.58's Ctrl+arrow
  fix, below).
- **Ctrl+arrow word navigation (and other modified arrow keys) work again inside
  full-screen terminal apps such as Midnight Commander.** In the default
  *xterm-style bitmap* arrow mode, a modified cursor key — Ctrl+Left/Right for
  word jumping, Shift+arrow for selection, Alt+arrow — lost its modifier whenever
  the running program had switched the terminal into *application cursor keys*
  mode, which `mc`/`mcedit` and most ncurses apps do on startup. KiTTY sent a
  bare `ESC O x`, indistinguishable from an unmodified arrow, so `mcedit` never
  saw the Ctrl and word-jump did nothing — while the same keys kept working at
  the shell prompt, which does not enable application cursor mode. KiTTY now
  always sends the `CSI 1;<mod> x` form for a *modified* cursor key regardless of
  application-cursor mode — matching xterm and pre-0.84 KiTTY — while unmodified
  arrows still honour the application/normal distinction. If Ctrl+arrow still does
  not jump words, check that **Terminal → Keyboard → "Shift/Ctrl/Alt with the
  arrow keys"** is set to **xterm-style bitmap** (the default), not "Ctrl toggles
  app mode." (hknet/KiTTY#16)

## 0.84.1.57-beta — 2026-07-21

- **Directory-aware file uploads (OSC 7 shell integration).** Turn on **Track
  remote directory (OSC 7 shell integration)** in **Connection → SSH → KSCP and
  WinSCP**, and drag-and-drop uploads — and *Start WinSCP* — land in your remote
  shell's **current working directory** instead of always in your home
  directory. KiTTY learns the directory from the standard **OSC 7** sequence
  (`ESC ] 7 ; file://host/path BEL`) that shells emit on every prompt; the path
  is validated as data only (absolute, strict character whitelist, %-decoded —
  anything with a space or a shell metacharacter is rejected and the upload
  falls back to your home directory) and is **never executed**. It is opt-in per
  session (off by default) and honoured live. Two lines in your `.bashrc` /
  `.zshrc` set it up — see
  [docs/examples/osc7-shell-integration.md](docs/examples/osc7-shell-integration.md).
  This replaces KiTTY's old **"Send file in current directory"** option, which
  drove uploads off the removed `__pw` title-scan mechanism (retired as the
  remote-code-execution hole CVE-2024-23749) and no longer captured anything: it
  is removed from the UI and the code, and sessions that had it enabled are
  migrated to OSC 7 tracking automatically. A **Fixed remote upload directory**
  field (mutually exclusive with tracking) covers the "always upload here" case.
- **The transfer window is high-DPI aware and easier to live with.** The
  progress/output window shown during a drag-drop or WinSCP transfer now scales
  its font and layout to the display DPI (it used to render tiny on high-DPI
  screens), shows the exact upload target (`user@host:directory`) at the top,
  closes with **Esc**, and has a per-session option to **stay open after a
  successful transfer** instead of auto-closing. The configuration panel is now
  titled **KSCP and WinSCP** (KiTTY ships pscp as `kscp`), with inline help.
- **Terminal and configuration windows come back after an in-place MSI upgrade.**
  Previously an in-place upgrade relaunched only the tray apps (kageant, the
  launcher) while the terminal and the configuration window silently vanished.
  KiTTY now registers the running window with the Windows Restart Manager from
  the loaded session, so a saved session reconnects and the configuration window
  reopens after the upgrade, and it shuts down cleanly on the upgrade/logoff
  rather than being force-terminated.

## 0.84.1.56-beta — 2026-07-20

- **`/help` no longer blocks the box you type commands into.** The internal-
  command list (`/help` in the Ctrl+F8 send-text box) used to be a modal
  message box that had to be dismissed before you could type anything — so you
  could not read a command and use it at the same time. It now opens in a
  separate resizable window that stays open while you keep issuing commands:
  a second `/help` brings it to the front, Esc or Close dismisses it, the text
  can be selected and copied (Ctrl+A, Ctrl+C), and its position is remembered
  like the other pop-up windows.
- **The Ctrl+F8 send-text box is now modeless.** It no longer freezes the
  terminal window while open, so you can scroll or click the terminal with the
  box up, and it coexists with the `/help` window (Esc works in either).
  Sending a line still clears the box and keeps it open for the next one, as
  before; Esc, Close or the X dismiss it. The Shift+F8 multiline box and the
  password prompt are unchanged.

## 0.84.1.55-beta — 2026-07-19

- **Missing-glyph font fallback (ported from upstream PR cyd01/KiTTY#555, by
  blreay — thanks!).** When the terminal font is missing a character — Nerd
  Font / Powerline icons, box drawing, CJK, symbols — KiTTY now probes a list
  of fallback fonts and draws that character from the first font that has it.
  Cell widths are unchanged; only the glyph's source font differs. This covers
  what Windows' own font linking cannot, notably private-use-area icons.
  Configured in a new kitty.ini **`[FontFallback]`** section (see
  [docs/KITTY-INI.md](docs/KITTY-INI.md)): `active` master switch (default
  yes), `fallback=` comma-separated font list tried before the built-in
  defaults (leading `!` replaces them), `override=U+range:Font` pinning, and
  `log`/`logfile` for troubleshooting. The built-in fallback list leads with
  Cascadia Mono/Code and the Segoe UI symbol fonts, then the major CJK UI
  fonts. Rendering is plain GDI, so emoji drawn via fallback come out
  monochrome; with a raster primary font (Terminal/Fixedsys) the feature
  disables itself. The port also fixes two issues in the original module: a
  raster primary font no longer sends *all* text to the first fallback font,
  and very long mixed-font lines are no longer truncated at 64 runs.
- **Internals:** the configuration self-test (`test_conf`) now expects
  KiTTY's own defaults for `ProxyLogToTerm` and `ShiftedArrowKeys` — the two
  remaining failures dating from the 0.84 baseline import — so the suite runs
  green and serves as a regression gate for future upstream rebases.

## 0.84.1.54-beta — 2026-07-19

- **Ctrl-Tab and Ctrl-Shift-Tab reach the host again (hknet/KiTTY#15).** Tab
  with Ctrl held produces no character message on Windows, so the keystroke
  was silently swallowed — classic KiTTY mapped the pair to the xterm
  sequences `ESC[27;5;9~` / `ESC[27;6;9~`, and that mapping had not been
  carried over into the 0.84 port. It is restored with exactly the classic
  sequences, so tmux/vim bindings that worked with 0.76 work unchanged. The
  mapping is skipped in putty-compatibility mode, and KiTTY's own Ctrl-Tab
  window-switching option, when enabled, still takes precedence.
- **Diagnostic dumps: inline script content is now redacted everywhere.**
  The visible `/savedump` text has redacted the stored inline login/RuTTY
  script since 0.84.1.37, but the embedded `current.ktx` copy of the session
  still carried it. The embedded copy now redacts it like the other secret
  fields, and the long-standing "script-content path under review" caveat is
  retired from KNOWN-ISSUES.
- **A settings-file guide: [docs/KITTY-INI.md](docs/KITTY-INI.md).** One page
  explaining kitty.ini — how KiTTY finds the file, the `savemode` values and
  the portable-layout rule, and what each section configures — with the fully
  annotated `kitty.ini.example` as the complete key reference. The release
  pipeline cross-checks the guide against the example, so it cannot drift.
- **README refresh:** the download notes describe the two ZIP flavours
  correctly, the stored-passwords summary reflects the portable master
  password (shipped in 0.84.1.48), the feature digest gained the command
  console, named proxies/jump hosts, the security set and the kageant
  capabilities, and the credits link the original PuTTY author's GitHub page.

## 0.84.1.53-beta — 2026-07-18

- **kageant honours kitty.ini (hknet/KiTTY#14).** The SSH agent now reads an
  `[Agent]` section from kitty.ini: `askconfirmation` with the classic three
  states — `yes` (confirm every key use), `auto` (only keys whose comment
  contains the word `confirmation`; the default) and `no` (never ask, for
  automation) — and `messageonkeyusage=yes/no` for the key-used tray balloon.
  When kitty.ini says `savemode=file` or `dir` — or, with no savemode line,
  when a portable layout (a `Sessions` folder or `KiTTYState` file) sits
  beside the ini — the ini is the **authoritative store**: the tray toggles
  write back to it and a portable kageant never touches the registry. The
  key-list window shows a *kitty.ini mode* status line and new three-state
  *Confirm key use* radio buttons (they collapse in registry mode, where
  behaviour is unchanged).
- **The startup-key list travels.** With kitty.ini authoritative, the
  remembered keys live in the ini (`startupkey1=…`, with an `,encrypted`
  marker) instead of the registry: keys inside the install folder are stored
  as relative paths (surviving a drive-letter change), a key added from
  elsewhere asks whether to copy it into the portable folder or reference it
  in place, a key missing at login produces one tray notice and is skipped —
  not dropped from the list — and gaps in the numbering are tolerated.
- **Registry-free autostart.** A portable kageant installs its start-at-login
  entry as a **Startup-folder shortcut** (no registry write); an
  installed/registry-mode kageant keeps the classic `HKCU\…\Run` entry, and
  the tray launcher has the same one-click *Start at login* toggle. Enabling
  autostart now checks for conflicts *before* creating anything — another
  agent already autostarting from elsewhere, or a same-named entry from
  another install — and asks first. Both programs identify their own entries
  strictly by target path, so toggling autostart in one install can no longer
  remove another install's entry. (Prompt wording corrected along the way:
  Windows *Settings → Apps → Startup* disables an autostart entry, it does
  not delete it.)
- **Tray-menu polish:** the launcher's *Quit* entries are named **Exit**
  everywhere, the Opened-sessions submenu no longer duplicates About/Exit,
  kageant's tray checkmarks re-sync from the live settings each time the menu
  opens, and the portable launcher's tooltip identifies itself with a second
  line "(portable)".
- **Send-text commands: a real reference, and /help that cannot drift.** The
  internal command dispatch is table-driven now and `/help` is generated from
  the same table, so the in-app list can no longer miss a command (the old
  hand-written text had drifted: seven live commands were absent). A
  long-standing `/zmodem` quirk is fixed — it toggled its flag but also sent
  the literal text `/zmodem` on to the host. All 46 commands are documented
  in [docs/COMMANDS.md](docs/COMMANDS.md), linked from FEATURES.md, and the
  release pipeline cross-checks the command table against that document so
  future commands arrive documented.
- **Upstream fix:** plugged a memory leak in the console tools' weak-hostkey
  confirmation prompt (cherry-picked from PuTTY upstream).

## 0.84.1.52-beta — 2026-07-17

- **Invert colours actually inverts now — and no longer crashes.** *Window →
  Invert colours* could abort the whole session with an assertion failure (a
  colour-count left over from classic KiTTY's 34-colour palette; this port has
  25), and even when it ran, pure black stayed black so a dark scheme merely got
  darker. It is now a true photographic negative across all colours and returns
  to the original scheme when used twice. The same colour-count fix applies to
  `.ktx` session files: loading no longer plants stray colour entries, and
  saving no longer silently drops the underline/selection colours.
- **The Event Log is resizable.** Drag any edge or maximize it; it also opens
  noticeably larger, the log list grows with the window, **Ctrl+A** selects
  every line and **Ctrl+C** copies (with nothing selected, Copy still grabs the
  whole log).
- **Esc closes the About box again** (lost when the box became non-modal), and
  Tab cycles its buttons — from a terminal window or from the configuration box.
- **The "up to date" reply of *Check for updates* is visible now:** the title
  bar turns green for five seconds with the notice text (Windows 11; older
  Windows just shows the text as before).
- **System menu cleanup:** *New Session* is removed (starting kitty.exe gives
  the same box); *New duplicated session* is renamed **Inherit New Session** —
  it opens a configuration box pre-loaded with the current window's settings and
  an empty hostname, for "connect somewhere else with exactly this setup";
  *Always visible* is renamed **Always On Top**.
- **kitty.ini housekeeping.** Sixteen-plus documented-but-dead kitty.ini keys
  were retired (the list is in FEATURES.md under *retired kitty.ini settings*),
  and four wanted ones were revived as working features: `noexit` (closing a
  window that ran a connected session reopens the configuration box),
  `scriptmode` (master off-switch for RuTTY scripting), `size` (live
  `[rows x cols]` window-title suffix) and `wintitle` (title decorations,
  including the `(PROTECTED)`/`(ONTOP)` markers — strictly display-only; the
  old title-parsing remote-command channel stays removed). New:
  `[ConfigBox] dblclick=start` makes double-clicking a saved session act like
  the Start button (new window, box stays open).
- **RuTTY scripting is documented:** FEATURES.md explains the script-file
  format (line-by-line send, `::` comments, wait-for/halt-on, per-line `:`
  conditions) and `docs/examples/logon-script.ksh` ships as a commented starter.
- **The send-text box got discoverable:** typing **`/help`** in the one-line box
  (Ctrl+F8) lists all KiTTY internal commands, and the box title says so.
  `/size` now re-enables the title decorations when they were switched off with
  `/wintitle` (it looked dead before). Note that `/size` and `/wintitle` are
  app-global *runtime* toggles: they are not part of the per-session settings
  `/save` stores — make them permanent with `size=yes` / `wintitle=no` in the
  kitty.ini `[KiTTY]` section. **Ctrl+Shift+F8** always opens the multiline box
  as an alias next to Shift+F8.
- **Save your runtime tweaks as a session:** `/save` now writes the window's
  live settings back to its saved session, and the new **`/savenew <name>`**
  saves them as a new session and switches the window's identity to it (so
  later `/save` calls and save-on-exit land there). The classic `/save`
  behaviour — exporting a `.ktx` connection file — moved to `/savektx`.
- **Two ZIP flavours instead of one mixed archive (hknet/KiTTY#13).** Some antivirus
  engines block any download containing UPX-packed executables, which made the
  old ZIP (UPX-packed `kitty.exe` next to `_nocompress` twins) undownloadable
  for affected users. `kitty-<version>.zip` now contains only plain,
  uncompressed signed executables (recommended), and the new
  `kitty-<version>-upx.zip` carries the UPX-packed `kitty.exe` /
  `kitty_portable.exe` for the smallest download. The `_nocompress` duplicates
  inside the archive are gone.
- **Large internal restructuring, no intended behaviour change:** the KiTTY
  additions were carved out of the biggest source files into focused modules
  (kitty.c shrank from ~6100 to ~3900 lines; storage.c and pageant.c were
  split; the configuration dialog is built one panel per function; kitty.ini
  parsing is table-driven). Every code move was verified byte-identical, the
  configuration box was verified panel-by-panel, and a new storage round-trip
  regression test covers the settings/crypto layer.

## 0.84.1.51-beta — 2026-07-12

- **A named proxy can now be an SSH jump host.** The named-proxy editor gains three
  SSH types, so a bastion/jump host can be defined once and picked per session from
  the Proxy choice dropdown instead of being set up by hand each time: *SSH jump host
  (port forwarding)* opens a standard forwarded connection through the jump host (the
  equivalent of OpenSSH's `ProxyJump` / `ssh -J`, and the usual choice); *(execute a
  command)* and *(invoke a subsystem)* cover jump hosts where forwarding is disabled
  but you can run a program or start an SSH subsystem. With no password stored the
  jump connection authenticates like any SSH session, so keys in kageant are used
  automatically. FEATURES.md documents each type, where the jump host's settings come
  from, and how to chain multiple hops.
- **The named-proxy editor is easier to read**, with its fields grouped into
  Definition / Proxy-jump host / Options sections.
- **The SSH-auth agent checkbox now names kageant.** *Connection → SSH → Auth* reads
  "Attempt authentication using kageant (Pageant)" to match the tray agent KiTTY
  actually ships.

## 0.84.1.50-beta — 2026-07-12

- **The send-text input boxes are back.** The classic Ctrl+F8 (single line) and
  Shift+F8 (multiline, pre-filled from the clipboard) pop-up boxes — compose
  text locally, then send it to the terminal in one go with OK or Shift+Return —
  did nothing in this port: their dialog resources were never forward-ported,
  and the old dialog id is nowadays taken by PuTTY's certificate-authority
  panel. The dialogs are restored under fresh ids, with two age-old bugs fixed
  on the way: the multiline box's caption no longer shows the raw window-title
  template (`%%h|%%s|…`), and its layout no longer overlaps on high-DPI
  displays. The masked password variant and the small progress banner some
  registry operations show were revived by the same fix.
- **The `keyexchange` shortcut really repeats the key exchange now.** The
  configurable `[Shortcuts] keyexchange` binding fired a fixed menu position
  that no longer holds "Repeat key exchange" in PuTTY 0.84's dynamically built
  specials menu — so it could do nothing or hit a different special. It now
  looks the rekey command up by its type, and is a clean no-op for non-SSH
  sessions.
- **kageant can ask before any key is used.** A new tray-menu toggle, *Ask
  confirmation before key use* (persisted, default off), pops an allow/deny
  prompt naming the key on every signing request — an agent-side guard against
  a compromised or careless client silently using your loaded keys. The classic
  per-key opt-in (key comment containing `confirmation`) still works on its own.
- **Paste size guard.** `pastesize=<N>` in the kitty.ini `[KiTTY]` section now
  works: pasting a clipboard larger than N characters asks for confirmation
  first, so a mis-aimed paste cannot flood the shell (default 0 = unlimited).
- **`initdelay` is honored again.** The delay before the auto-command /
  auto-password is first sent after connecting follows `initdelay` (seconds,
  default 2.0) instead of a hard-coded 1.5 s — raise it for hosts that are slow
  to present their prompt.
- **`[ConfigBox] filter=no` disables the live session search.** Typing in the
  Saved Sessions box narrows the list as you type by default; the classic
  switch to turn that off is honored again for those who prefer typing a name
  without the list moving underneath.
- FEATURES.md documents the send-text boxes and their `[Shortcuts]` key names
  (`input`, `inputm` — an earlier revision showed a key name that never
  existed), the paste size guard, and the new kageant toggle.

## 0.84.1.49-beta — 2026-07-12

- **Press a key to reconnect a finished session.** When the window outlives its
  session — *Close window on exit* set to *Never*, or a dropped connection — an
  ordinary keypress (Enter, or any other typing key) in the dead terminal now
  restarts the session in the same window, as classic KiTTY did (reported in
  hknet/KiTTY#12). Chords with Ctrl or Alt held, Tab, the arrow keys and F-keys
  are ignored, so Ctrl+D (close the dead window), Ctrl+Tab and the configurable
  keyboard shortcuts keep working; a session that never got past login is not
  re-dialed (no hammering a host that rejected the password), and
  `autoreconnect=no` in kitty.ini turns the whole behaviour off. Classic KiTTY
  also reconnected on a mouse click; that is deliberately not revived, so you
  can still select and copy scrollback text from a finished session.

## 0.84.1.48-beta — 2026-07-11

- **Named proxies are back — with a built-in editor and encrypted passwords.**
  KiTTY's classic *Proxy choice* is restored and modernised: define a set of
  reusable named proxies once, then pick one from a dropdown in the Session panel,
  and the choice is remembered per session. A built-in editor — reachable from an
  *Edit* button beside the dropdown and on the Connection/Proxy panel — creates,
  edits and deletes definitions with the full set of proxy settings (type, host,
  port, credentials, the command for Telnet/Local types, excluded hosts,
  DNS-at-proxy and diagnostics). Each proxy password is now **encrypted at rest**
  exactly like a session password — Windows DPAPI in the registry, or your master
  password in a portable install — and is decrypted only when a session that uses
  the proxy actually connects. Proxies from a classic-KiTTY (9bis) registry hive
  are migrated across automatically and encrypted on the way, and they travel with
  the whole-store export/import. The dropdown appears automatically once any proxy
  is defined; `[ConfigBox] proxyselection = auto|no|yes` forces it on or off.
- **Master-password protection for saved passwords in portable mode.** Which
  protection guards a stored password is now chosen by *where* it is stored: the
  registry always uses Windows DPAPI (bound to your account, no prompt), while a
  portable install can protect its session and proxy passwords with a **master
  password**, so a portable tree is safe to carry on a USB stick or sync between
  machines. Reading classic-KiTTY password formats still works — one-way: KiTTY
  reads the old form but never writes it back — and re-encrypting an old portable
  file to the new form only happens after an explicit confirmation. For automation,
  `-masterpwfile` supplies the master password non-interactively and
  `[KiTTY] PortablePasswordProtection=legacy` keeps the classic plaintext form.
- **Export and import your whole set of sessions.** New *Export all sessions…* and
  *Import sessions…* menu entries (and the `-exportall` / `-importdir` command-line
  flags) move every saved session — each password re-wrapped so it works on the
  destination machine — as a bundle of files, so setting KiTTY up on a new PC is a
  copy-and-import away.
- **Proxy connections show their handshake by default.** Proxy diagnostics now
  default to *"only until session starts"* instead of off, so when a proxied
  connection fails you see the proxy's response in the terminal rather than a bare
  error; it goes quiet once the session is up.
- **Config box: a resizable session list and export/import buttons.** The Session
  panel gained *Export all* / *Import* buttons, and the saved-session list and the
  whole window can be resized via `[ConfigBox] height` and `windowheight`. The
  KiTTY-added exit options are grouped below the stock "Close window on exit", and
  the "show old putty/kitty sessions" checkbox is hidden when there is no old hive.
- **Enter the master password once per running KiTTY (portable).** After you unlock
  the master password, it is shared with every session window KiTTY opens — a session
  from the config box, *New Session*, *Duplicate Session*, or the tray launcher — so
  you are no longer prompted again for each window. The key travels only to KiTTY's
  own child processes through an inherited handle, wrapped in memory with Windows
  CryptProtectMemory (same-logon); the saved files stay master-password-encrypted at
  rest. It is only ever requested when a master password is actually configured.
- **"Update available" popup reimplemented as a standard dialog.** The non-modal
  update popup is now a real dialog, so it uses the system font at the correct DPI (a
  hugely oversized font on high-DPI displays is fixed), sizes itself to its wrapped
  text, and — when an update is available — stays open until you choose *Update now*
  or *Later* instead of auto-dismissing. Only the "you're already up to date" box
  still closes itself.
- **Named-proxy fixes.** A selected named proxy is now reliably applied when the
  session actually connects, and the proxy editor opens with blank fields for a new
  proxy instead of pre-filling the Default Settings proxy.
- **Config box: `defaultsettings = no` now hides "Default Settings".** The flag
  previously only stopped auto-creating the pseudo-session; it now also removes it
  from the saved-session list (it still works as the new-session template, loaded by
  name). The saved-session list also defaults to 16 rows.
- **Registry backup: timestamped copies named `kittynew.sav`.** The registry backup
  is renamed from `kitty.sav` to `kittynew.sav` so it never clashes with an older
  KiTTY's file, and each save now writes a fresh `kittynew-YYYYMMDD-HHMMSS.sav` whose
  filename matches when it was written, keeping the newest `savbackupcount` copies.
- **Whole-store import is more robust and interactive.** Importing a session bundle
  no longer crashes on a partial `.ktx` file. Both *Export all* and *Import all* now
  use a modern folder chooser with an address bar you can paste a path into (instead
  of the tree-only picker), and *Import all* — when the folder contains sessions or
  proxies that already exist — lets you choose once to overwrite them or import only
  the new ones (applied to both sessions and proxies), then reports how many sessions
  and proxies were imported, kept, or failed. Export no longer includes the "Default
  Settings" template or creates an empty proxies folder.
- **Config box: fully expanded Category tree, and a selection fix.** The Category tree
  now opens fully expanded by default (`[ConfigBox] categoryexpand` sets the depth: 1 =
  top categories only, N = N levels), and clicking a saved session with "Default
  Settings" hidden no longer jumps the highlight to the next row.

## 0.84.1.47-beta — 2026-07-09

- **Clean-logout error suppression narrowed (hardening).** The 0.84.1.45 clean-logout
  fix suppressed *any* connection error arriving after the session's exit status was
  known — for the entire remaining life of the connection. That was broader than
  intended: with a port forwarding, X11/agent channel or connection-sharing
  downstream still active, a genuine network failure (or even evidence of tampering
  with the connection) would have been reported as a quiet clean exit. The
  suppression now applies only when nothing else is using the connection — that is,
  when KiTTY was already about to close it of its own accord and the server merely
  got there first. Ordinary logouts (including the Cisco case) behave exactly as in
  0.84.1.45; a connection error while forwardings are live is once again a visible
  error. The same narrowing has been applied to the version of this change
  submitted upstream to PuTTY.
- **Config dialog: "Default Settings" no longer loses its selection.** Loading
  Default Settings cleared the session-name box, and any later refresh of the
  saved-sessions list (typically switching to another settings panel and back)
  yanked the highlight back to the previously loaded session — irritating when
  you were editing the defaults. The name box now keeps showing "Default
  Settings" after Load, and the list keeps the session you actually have loaded
  selected across panel switches. The remembered last session is still used to
  pre-select the list when the dialog opens.

## 0.84.1.46-beta — 2026-07-08

- **Ctrl + ←/→ word navigation restored as the default.** KiTTY's historical
  default for *Shift/Ctrl/Alt with the arrow keys* is the **xterm-style bitmap**
  encoding, which sends a distinguishable modifier sequence (e.g. `ESC [ 1 ; 5 C`
  for Ctrl + →) that shells bind to *backward-word* / *forward-word*. The PuTTY 0.84
  port had silently inherited PuTTY's *"Ctrl toggles application mode"* default
  instead, which encodes no modifier — so on a freshly-created or hive-migrated
  session, **Ctrl + ←/→ stopped performing word navigation**, and the *Word
  navigation (Alt/Ctrl/Both)* option (which only acts in bitmap mode) was itself
  inert. The default is once again the xterm-style bitmap. Sessions that had already
  persisted the wrong value through a save are corrected automatically on first run
  — but only where KiTTY can prove the value was the erroneous default and not a
  deliberate choice (it cross-checks the untouched legacy hive as reference); any
  setting you chose yourself is left untouched. Reported by **m-hume**, with thanks
  for a clear and concise bug report.
- **Quieter, non-modal "Check for updates".** The result no longer opens a modal
  box that grabs focus and plays a sound. When you are already up to date it is
  unobtrusive: a brief title-bar notice in a terminal window (no box at all), or a
  small self-dismissing box from the configuration dialog. When an update *is*
  available the popup appears over the active window and also dismisses itself after
  a few seconds. Only genuine errors stay modal and keep the alert sound, so a real
  failure cannot be missed. The pop-up now renders correctly on high-DPI displays.
- **About boxes are non-modal and DPI / multi-monitor aware.** Across KiTTY, kageant
  and kittygen the About window opens in a sensible place — centred over the window
  it was launched from, or beside the notification area for the tray tools — no
  longer blocks the window behind it, and remembers where you last moved it (per
  monitor layout, and only when that spot is still on a connected screen). Portable
  mode places these windows correctly but stores nothing in the registry.

## 0.84.1.45-beta — 2026-07-07

- **Spurious auto-reconnect on clean logout fixed (Cisco and similar).** When a
  device sent its command exit status and closed the channel, then tore down the
  network connection in the same burst — before KiTTY had finished its own half of
  the close handshake — the session was misreported as an *unexpected* drop and
  auto-reconnect re-dialled it, so an ordinary `exit`/logout could bounce straight
  back into a new session. KiTTY now treats a socket close, or a late
  channel-referencing message, that arrives **after** the session's exit status is
  already known as the clean end it is (consistent with RFC 4254 §6.10, where the
  exit-status message is unacknowledged and may be ignored). Genuine mid-session
  network drops still auto-reconnect as before. Observed with Cisco IOS SSH; the
  root-cause fix is in the SSH layer and has also been submitted upstream to PuTTY.
- **Hyperlink-underline flicker on live output fixed.** With the URL-hyperlink
  underline enabled, a continuously-updating screen (e.g. a switch's `show` output,
  full of IP/hostname strings the URL detector matches) flickered, because every
  frame forced a full-window repaint just to refresh the underlines. KiTTY now
  repaints only the rows whose underline state actually changed, so busy sessions
  no longer flicker while underlined hyperlinks keep working and updating.
- **Non-blocking connection errors.** A dropped or remotely-closed connection,
  and non-fatal server errors, are now shown **inline in the terminal** instead of
  a modal pop-up that trapped the window until dismissed — the window stays usable
  and closable, and the message stays in the scrollback. A **fatal** disconnect
  also badges the window title with a `⚠ … (disconnected)` marker that clears on
  the next connect. Host-key / weak-crypto confirmation prompts are unchanged.
  Prefer the classic modal error boxes? Set `modalerrors=yes` under `[KiTTY]` in
  `kitty.ini`. (upstream cyd01/KiTTY #548)
- **"Run clipboard as a command" safeguards.** The Ctrl+F5 shortcut that runs the
  clipboard contents as a local command now, by default, shows a confirmation
  prompt (with the command) and a tray notification after launch. Both are
  per-session and can be toggled in **Window → Selection**.
- **Security hardening.**
  - `/savedump` no longer embeds a recoverable auto-login / proxy password (in the
    bundled `current.ktx`) nor the `autocommand` login string — both are redacted
    like the visible dump.
  - *Check for updates* now enforces whole-chain certificate-revocation checking
    before running a downloaded installer.
  - Hardened the `kitty.ini` reader against a startup buffer overflow from an
    over-long value and a 1-byte over-read on malformed lines, and fixed a benign
    1-byte over-read in the far2l base64 decoder.

## 0.84.1.44-beta — 2026-07-06

- **kageant private-key memory protection.** SSH-2 private keys now settle into a
  Windows `CryptProtectMemory`-protected private blob instead of remaining as
  long-lived decrypted `ssh_key` objects. kageant temporarily unprotects and
  deserializes the key for signing, then frees the temporary key and re-protects
  the blob. The add-key receive path also wipes clear private-key request bytes
  as they are consumed.
- **kageant encrypted/deferred flow preserved.** `Add key (encrypted)`, startup
  keys, `-encrypted`/`-nodecrypt`, key ordering, Windows/OpenSSH agent clients,
  and explicit **Re-encrypt** continue to work; re-encrypt returns eligible keys
  to encrypted-PPK-only state so the next use prompts again.

- **PuTTY upstream fix:** cherry-picked PuTTY `ac7919db`, fixing a small memory
  leak when PuTTY inserts CBC-mode `SSH_MSG_IGNORE` packets to randomise the IV.
- **PuTTY upstream cleanup:** cherry-picked PuTTY `aaa5fc51`, removing a
  misleading timer-scheduling guard that no longer worked as intended with the
  unsigned tick type.
- **RuTTY script timeout hardening:** negative imported/configured
  `ScriptTimeout` values are clamped to the default instead of wrapping into a
  huge timer interval; overly large values are capped before tick conversion.

## 0.84.1.43-beta — 2026-07-06

- **Launcher update visibility improved.** When `kitty.exe -launcher` detects a
  newer KiTTY release, the update is no longer only a transient Windows tray
  balloon: the launcher tray tooltip also mentions the available version, and
  the launcher menu shows a disabled `Update available: KiTTY ...` line until
  the user upgrades.
- **Saved-session search/filter polish.** Typing in the Saved Sessions field now
  narrows the visible saved-session list within the active folder filter, ranking
  prefix/token matches before substring matches and showing folder names in
  brackets while searching. Focus starts in that field; Up/Down moves into the
  filtered list; Enter loads or starts the highlighted visible session instead of
  a hidden previous selection. The root-folder delete message is clearer and
  auto-dismisses.
- **Session comment display fixed.** Empty comments in the primary KiTTY hive no
  longer get overwritten in the config dialog by stale comments from older
  fallback registry hives with the same session name.
- **Normal logout no longer auto-reconnects.** A clean remote logout/`exit` that
  has already closed the session is no longer treated as a reconnect-worthy
  connection failure.

## 0.84.1.42-beta — 2026-07-05

- **Savedump crash fixed.** `kitty.exe -savedump` now has a valid configuration
  context during command-line processing, so it produces encrypted `kitty.dmp`
  output in both registry and portable directory modes instead of crashing before
  any terminal window exists.
- **Updater hardening.** The in-app MSI updater already verified KAPPER-signed
  installers and held a read-only lock across launch; it now also downloads to a
  unique temporary `.msi` path with `CREATE_NEW` and deletes the verified download
  if launching `msiexec` fails or is cancelled.
- **Portable mode is more registry-free.** In `kitty_portable.exe` / `savemode=dir`,
  SSH host keys, SSH host CAs, the random seed, recent-session state, last-session
  state, and the update-check cache now live in the portable config directory
  instead of normal HKCU registry/profile locations.
- **Session folder UI fixed.** The config dialog now uses an editable folder
  selector with a New folder action, labels the root/all-sessions view clearly,
  maps filtered session selections correctly, saves sessions into the currently
  selected folder, refreshes folder filters reliably, and gives the session list
  more vertical room with aligned action buttons.

## 0.84.1.41-beta — 2026-07-04

- **Launcher global hotkeys.** Individual saved sessions can now have a global
  launcher hotkey under **Window → Behaviour**. The hotkey is registered only while
  `kitty.exe -launcher` is running; saving a session notifies a running launcher to
  refresh its session list and re-register hotkeys automatically. The config dialog
  can probe whether the combination is currently available or already reserved by
  Windows/another app.
- **Launcher update balloon is no longer one launch behind.** The launcher now
  re-checks after the async GitHub update query finishes, so a newly available
  update can show a tray balloon on the first launcher run.
- **mNotepad high-DPI polish.** The built-in editor now scales its default font for
  the current display DPI, and the feature docs explain how Send/F12/Ctrl+Enter
  sends text to the parent KiTTY session.
- **Hyperlink polish.** URL underline repainting is improved for freshly typed
  links, and the hand cursor on hyperlink hover is now a separate opt-in setting
  under **Window → Hyperlinks**.
- **Test-build labels.** Ad-hoc builds can define `KITTY_TEST_BUILD_LABEL` so About
  boxes visibly distinguish test/debug EXEs from normal beta releases without
  source edits.
- **`kitty.ini.example`.** Releases now include a commented, inert sample
  configuration file plus a drift-check helper so source-level `kitty.ini` option
  changes are less likely to go undocumented.
- **Portable backup.** In portable directory mode, applying settings refreshes
  `Backups\kitty-portable-latest` and keeps timestamped backups with `kitty.ini`
  and the portable config folders (`Sessions`, `SshHostKeys`, commands/folders/
  proxies) for simple manual restore. `[KiTTY] portablebackupcount=` controls
  retention; default 5, 0 disables.
- **Paste menu restored.** The terminal system menu and right-click context menu
  again include **Paste**, so users using Windows mouse-button mode can paste from
  the menu instead of relying on right-click paste.
- **Branding polish.** kageant error dialogs now use kageant naming instead of
  upstream Pageant titles, KiTTYgen About includes the kapper.net port branding,
  and terminal Tools menus expose mNotepad directly. mNotepad shortcuts are also
  fixed: Shift+F2 opens the editor and Ctrl+Shift+F2 opens it with clipboard
  contents.

## 0.84.1.40-beta — 2026-07-03

- **Window title placeholders.** The **Window Title** setting now expands dynamic
  placeholders so the title can reflect the active connection: `%%h` (hostname),
  `%%s` (saved session name), `%%u` (username), `%%p` (port), `%%P` (protocol),
  `%%f` (folder), `%%l` (local forwarded ports), and `%%d` (dynamic/SOCKS
  forwarded ports). See [`docs/window-title-placeholders.md`](docs/window-title-placeholders.md).
  Contributed by m-hume.
- **WinSCP launch detection improved.** KiTTY now finds 32-bit WinSCP installs under
  `Program Files (x86)`, per-user installs under `%LOCALAPPDATA%\Programs`, and
  `WinSCP.exe` on `PATH`; stale configured paths are re-probed. The config dialog
  now uses a file picker for the WinSCP executable instead of a plain text field.
- **Launcher tray Refresh is easier to use.** Refresh rebuilds and reopens the tray
  menu at the original menu position, so you can keep navigating from the same spot
  after reloading sessions.
- **Cleanup / migration hardening.** RuTTY scripting, hyperlink settings, savedump,
  and KTX import/export no longer depend on stale historical `MOD_*` guards. The
  hyperlink backend source is normalized to `kitty/url/urlhack.c`, and dead old
  `MOD_STARTBUTTON` / `MOD_TUTTY` fragments were retired.

## 0.84.1.39-beta — 2026-06-30

- **Data-integrity fix: legacy (old-KiTTY) passwords now decrypt correctly.**
  0.84.1.38's "auto-decrypt old 9bis-hive passwords on load" applied an extra
  MASKPASS step that **corrupted** them — a migrated session got a wrong password,
  and re-saving it persisted the mangled value. The decrypt now matches the real
  cyd01 format (`bcrypt(plaintext)`, verified against genuine cyd01 0.76 registry
  *and* portable session files); the MASKPASS layer is applied only when a session
  actually used it. **Update before opening old-KiTTY sessions** so their passwords
  migrate intact.
- **Saved-session list selection fixed** (PR #3, thanks @m-hume). Type-ahead in
  the saved-session list no longer jumps the highlight to "Default Settings" when
  you type a name that sorts before it, and **Save** now keeps the just-saved
  session selected even when a folder filter is active.
- **Portable mode now reads existing cyd01-KiTTY session files.** A portable
  (`savemode=dir`) session saved by an older cyd01 KiTTY used a `key\value\` line
  format that 0.84.1.38 couldn't parse, so sessions loaded with an **empty host**
  (the list showed names, but loading gave a blank IP). The reader now accepts
  both that legacy format and our `key=value` format; on the next Save the session
  is rewritten in our format. (Reported on issue #1 by Kyogre.)

## 0.84.1.38-beta — 2026-06-28
- **Stored session passwords are now encrypted at rest with Windows DPAPI**
  (`CryptProtectData`, tied to the Windows account; stored as a `DPAPI1:` blob).
  Existing plaintext/legacy values still load (old ≤0.76 KiTTY passwords are
  auto-decrypted) and re-store encrypted on the next save. DPAPI is machine-bound
  (defeats offline/cross-user theft, not same-user malware; does not move PCs).
- **Auto-login password reliable on every launch path** (normal / Duplicate /
  open-new-with-current); an internal masking step could garble it on the
  serialise-launch paths even for ASCII. Passwords are stored/sent as UTF-8 now,
  matching the SSH prompt, so non-ASCII passwords work without re-entry.
- **Portable mode now stores sessions as files** under `Sessions\` next to the
  exe (`kitty_portable.exe` / `savemode=dir`) instead of falling back to the
  registry; passwords in those files are DPAPI-encrypted too.
- **"Show password" checkbox** in Connection → Data to reveal the stored
  auto-login password.
- **Window size is remembered** alongside position (same monitor layout restores
  the previous terminal dimensions).
- **Fixed a crash** opening Terminal → Keyboard (duplicate Alt-shortcut assertion).
- **Launcher tray menu:** Refresh no longer re-opens the menu at the cursor; it
  refreshes the list and dismisses.
- **Portable polish:** the read-only Comment box no longer shows a stale registry
  comment, and the registry-only "show / edit / delete old sessions" control is
  hidden in file mode.

## 0.84.1.37-beta — 2026-06-27
- **Saved session passwords now work for auto-login and WinSCP.** When a session
  was launched, KiTTY passed the stored password from the launcher to the terminal
  (and to WinSCP) in an internal **obfuscated (masked)** form, but the connecting
  process sent it **verbatim** — so SSH auto-login and WinSCP launches failed for
  *every* saved password (regardless of its characters; it just looked like a
  "wrong password"). The hand-off now passes the password correctly, so a stored
  password authenticates as typed. (This also makes the auto-login try the stored
  password **once** and then fall back to an interactive prompt, rather than
  retrying it — see below.)
- **Event Log: "Copy" with nothing selected now copies the whole log** instead of
  just beeping (selecting specific lines still copies only those).
- **No more credential-hammering that gets your IP banned.** Two related fixes:
  - **Auto-login sends a stored password only once per connection.** Previously KiTTY
    re-answered the server's password prompt from the saved password on *every*
    re-prompt, so a wrong/rejected password was resent until the server's
    `MaxAuthTries` tripped ("Too many authentication failures") — exactly what gets an
    IP banned (fail2ban etc.). Now the stored password is offered once; if rejected,
    KiTTY falls through to the interactive prompt instead of resending. (This also
    stops the password being mis-sent into a second prompt such as a 2FA/OTP round.)
  - **Auto-reconnect no longer retries on an authentication failure.** Reconnect is now
    gated **per session** (only a session that actually authenticated is eligible) and
    **never** fires when the disconnect reason is an authentication failure.
    Network-drop reconnect of an established session is unchanged.
- **Security fix (remote): far2l clipboard parser out-of-bounds read.** A malicious
  SSH server could send a short, crafted `far2l` clipboard APC sequence that made the
  parser read a 4-byte length **before** its decode buffer (a heap under-read), and the
  *register-format* / *is-available* sub-commands ran with **no user consent**. The
  parser now requires the full header before reading, and register-format / is-available
  now also require the same per-session clipboard consent as get/set. Impact is a
  crash/denial-of-service (no code execution, no data disclosure), but it is reachable
  from the network, so **recommended for anyone connecting to untrusted hosts.**
  *Behaviour change:* far2l clipboard register/availability now wait for the one-time
  clipboard-consent prompt — if you use a far2l server, answer **OK** (Window → Selection)
  once per session.
- **Security hardening pass over the whole codebase + the PuTTY base.** A full security
  sweep audited every KiTTY-added source file, the upstream files KiTTY modifies, the
  remote SSH/terminal parsers, and the diagnostic dumps, then adversarially re-verified
  each finding. Besides the far2l fix above, this release closes a batch of confirmed
  **local-input** overflows — every place a session/`.ini`/registry value, an
  autocommand line, a port-knock sequence, a proxy list, a rutty script, or an exported
  password was copied into a fixed-size buffer is now length-bounded, and config-line
  parsers are guarded against malformed/blank lines. Defence-in-depth for crafted or
  shared config files.
- **Removed dead remote-command dispatcher.** The old `__xy` escape-metacommand handler
  (`ManageLocalCmd`: `__cm` run-command, `__pl` plink, etc.) was unreachable in the 0.84
  base but carried a latent remote-code-execution surface if ever re-wired; it has been
  deleted outright.
- **Config dialog fixes.** The configuration window now **remembers its position**
  (and re-centres if it was on a monitor that has since been removed); **Save** keeps the
  saved session selected; you can **delete sessions imported from older PuTTY/KiTTY
  hives** (a new *"show / edit / delete old sessions"* checkbox under the session list
  governs whether those foreign sessions are shown — and, when shown, are tagged
  `(old KiTTY)` / `(PuTTY)` so you always know which hive you're acting on); and the
  **last-loaded session is remembered**, auto-selected and auto-loaded when the dialog
  re-opens. When your own hive has no sessions of its own, the old-sessions view turns
  on automatically so your existing sessions still appear.
- **WinSCP launch: credentials are now URL-encoded.** A `@`, `/` or `:` in the
  username/password is percent-encoded in the WinSCP connection URL; previously such
  a character could break the URL and, worst case, point the transfer at the wrong
  host. (Addresses upstream cyd01/KiTTY #535.)
- **`.ini` settings load: out-of-bounds read/write fixed.** A blank or CR/LF-only
  line in a hand-edited `.ini` could trigger a wild memory access while the line was
  trimmed. (Addresses upstream cyd01/KiTTY #541.)
- **Diagnostic dumps no longer leak secrets.** `/savedump` is a support diagnostic that
  writes a plaintext dump; it previously included the session password, proxy password,
  **SSH key passphrase**, the **private key file** itself, the password-store protection
  password, the current **clipboard** contents, and login/rutty **script content**
  (both encrypted and decrypted). All of these are now redacted, so a dump is safe to
  share for support.
- **`__ti` title handler hardened** against an overflow on a near-maximum-length
  window title. (Addresses upstream cyd01/KiTTY #405.)
- **kageant: About box now shows the KiTTY/kapper.net copyright** instead of only
  the upstream PuTTY notice.
- **Verified (no change needed):** upstream **#531** (CVE-2024-31497, P-521 ECDSA
  nonce) and **#520** (Terrapin, CVE-2023-48795) are already fixed by the PuTTY 0.84
  base (RFC 6979 deterministic nonces; strict key-exchange).
- *Note:* from this release KiTTY is a **public beta** — older beta builds are kept
  available on GitHub. *Known limitation:* an optionally-saved session password is
  still stored reversibly (DPAPI protection planned) — prefer key auth (kageant).

## 0.84.1.36-beta — 2026-06-25
- **Security fix (CVE-2024-25003 / CVE-2024-25004): stack buffer overflow via a
  malicious server.** The `__dt` (duplicate-session) and `__wt` (WinSCP)
  metacommands — triggered by an ANSI escape sequence carrying a `host:user:path`
  payload — copied that remote-controlled data into fixed-size stack buffers
  without bounds checking, so a hostile or compromised SSH host could crash KiTTY
  or potentially execute code. The payload is now parsed with length-capped
  copies. **Recommended update for anyone connecting to untrusted hosts.**
  (Addresses upstream cyd01/KiTTY #525.)
- **Launcher: Ctrl+Shift+letter session shortcuts now work.** They were shown in
  the tray menu but only produced a beep (a Win32 popup menu displays accelerator
  text but never acts on it). While the launcher menu is open, the shortcut now
  launches the matching session/command. (Addresses upstream cyd01/KiTTY #544.)
- **Verified (no change needed):** upstream cyd01/KiTTY **#526** (command
  injection via the file-get escape command) does not affect this port — the
  pscp/scp builders run without a shell and with bounded, quoted arguments; and
  **#523** (UTF-8 window titles) already renders correctly here.

## 0.84.1.35-beta — 2026-06-25
- **Embed KiTTY in connection managers (mRemoteNG, Remote4Support).** KiTTY's
  terminal now hosts correctly inside their connection tabs. Embedding is
  auto-detected (the host reparents our window), the font DPI is corrected for the
  host's monitor (no more oversized startup font), the terminal fills the pane and
  **reflows** on resize (a font-size change reflows rows/cols instead of resizing
  the pane). Also adds an explicit `-hwndparent <handle>` switch for hosts that
  pass it. Addresses upstream
  [cyd01/KiTTY #554](https://github.com/cyd01/KiTTY/issues/554).
  *Known limitation:* a minor window wobble can occur while dragging the pane's
  height in mRemoteNG (host-side caption-offset behaviour); cosmetic.
- **Verified (no change needed): upstream cyd01/KiTTY #549 does not affect this
  port.** A `savemode=dir` `configdir` path containing **spaces** loads saved
  sessions correctly here (the ini parser preserves spaces in the value; paths are
  built/opened space-safely). Live-tested.

## 0.84.1.34-beta — 2026-06-24
- **Fix: window position now saved when a session ends by Ctrl+D / remote logout.**
  The position memory (0.84.1.32/.33) only saved on WM_DESTROY (the X button /
  close prompt). A session closed by the remote side exits via PostQuitMessage,
  which never sends WM_DESTROY, so a window closed with Ctrl+D wasn't remembered —
  it reopened at the default spot. Now saved on the remote-exit and fatal-error
  close paths too.
- **Launcher: "Refresh" reopens the menu.** Clicking Refresh reloaded the session
  list but dismissed the popup, forcing a second trip to the tray icon. The menu
  now reopens after a refresh so a just-reloaded session can be picked immediately.
- **Verified (no change needed): upstream cyd01/KiTTY #545 and #546 do not affect
  this port.** #545 (reconnect fails with a password > 126 chars) was an upstream
  keyboard-injection / fixed-buffer bug; this port re-authenticates on reconnect
  through the standard SSH userpass path with the full password, so the limit
  doesn't exist. #546 (klink always exits 0) does not reproduce: klink returns a
  non-zero exit code on authentication failure in batch mode (and the remote
  command's real exit code on success).

## 0.84.1.33-beta — 2026-06-24
- **Fix: multi-second delay before every new window.** Each new KiTTY process
  paused for seconds (≈10s on some machines) before its window appeared — a fresh
  config window, a connecting session, or Duplicate Session — because the Windows
  taskbar Jump List was rebuilt **synchronously** on the startup path (via the
  per-launch `do_defaults` load). The Jump List COM rebuild now runs on a
  background thread, and the "Default Settings" load no longer touches it, so
  windows open immediately. Recent-sessions Jump List still works.
- **Fix: window position not restored on multi-monitor / mixed-DPI setups.** The
  per-monitor position memory (0.84.1.32) used `WINDOWPLACEMENT`, whose
  coordinates are not reinterpreted for a target monitor's DPI under
  Per-Monitor-V2, so on mixed-DPI multi-monitor layouts the window opened at a
  default position. It now saves/restores physical screen coordinates
  (`GetWindowRect`/`SetWindowPos`), uses an order-independent monitor-layout key,
  and applies the restore after the startup sizing pass.
- **`-noconfirm` command-line flag.** Closes the terminal window without the
  "Are you sure?" prompt (forces CONF_warn_on_close off for that launch); for
  scripts/automation/testing. Does not affect SSH host-key / weak-crypto
  security confirmations. (Addresses part of upstream cyd01/KiTTY #548.)

## 0.84.1.32-beta — 2026-06-24
- **Remember window position (per monitor layout).** New windows and Duplicate
  Session reopen at the last-closed window position, remembered per monitor-setup
  signature and restored via SetWindowPlacement (clamps off-screen back onto a
  visible monitor). Position only; size stays per-session. On by default (Session
  panel toggle). An explicit per-session X/Y still wins.

## 0.84.1.31-beta — 2026-06-24
- **Launcher update balloon.** The tray launcher shows a balloon on startup when a
  newer build is known (backstop to the terminal-start notice).
- **kageant "key used" balloon.** kageant pops a short tray balloon naming the key
  when it signs an authentication request; tray-menu toggle "Notify when a key is
  used" (default on, persisted).

## 0.84.1.30-beta — 2026-06-24
- **Fix: beta-channel self-detection in the updater.** The binary's version string
  has no `-beta` marker, so every build was treated as stable — causing a spurious
  "you are installing a beta" warning in *Check for updates* and suppressing the
  startup update notice for beta users. The channel is now derived from the version
  scheme (stable `x.y.M.0` vs beta `x.y.M.P`). Beta users get the notice and no
  bogus warning.

## 0.84.1.29-beta — 2026-06-24
- **About boxes render proper Unicode.** Launcher + main Help->About now use the
  wide Windows APIs (MessageBoxW / SetDlgItemTextW / term_data_wide) so ©, em-dash
  and the update-notice arrow display correctly on any system codepage, replacing
  the earlier ASCII/CP1252 mojibake work-arounds.
- **Main About box credits the port author** — KAPPER NETWORK-COMMUNICATIONS GmbH
  for the PuTTY 0.84 port, next to the KiTTY (Cyril Dupont) and PuTTY (Simon
  Tatham) attributions.

## 0.84.1.28-beta — 2026-06-24
- **"Update available" notice at session start (opt-in, on by default).** A worker
  thread refreshes a cached latest-version; at the clean top of a session KiTTY
  prints a one-line notice if a newer version is available (channel rule applies —
  stable builds ignore betas). Display is synchronous at session top, so a
  full-screen TUI is never corrupted; the trade-off is the notice can be one launch
  behind for a brand-new release. Toggle: **Session → "Check for updates on
  startup."**
- **Updater channel detection** now uses GitHub's `prerelease` flag instead of the
  tag text.

## 0.84.1.27-beta — 2026-06-24
- **In-app updater respects your release channel.** A stable build no longer
  silently installs a beta via *Check for updates*: if the newest available build
  is a beta, KiTTY warns and asks first (proceed with caution). Beta builds track
  the newest beta as before.
- **Docs:** FEATURES.md now documents the in-app updater and kageant key reorder
  (and lists the kageant sections in its contents).

## 0.84.1.26-beta — 2026-06-23
- **Faster failover on a dead address (capped connect timeout).** A pending
  connect that gets no response now fails over to the next candidate address after
  ~5 s instead of hanging ~21 s on Windows' SYN timeout — removing the long freeze
  on auto-reconnect / first connect to a multi-address host. Only ever triggers on
  a silently-dropped connection; normal connects are unaffected. Groundwork toward
  a fuller Happy-Eyeballs parallel connect (planned).

## 0.84.1.25-beta — 2026-06-23
- **Fix: config dialog crash (regression in 0.84.1.24).** The new Word-navigation
  radio-button control was built with a malformed argument list (`NO_SHORTCUT`
  without per-button shortcuts), corrupting the dialog varargs and crashing KiTTY
  whenever the configuration box was built (Change Settings / opening Settings).
  Fixed; the 0.84.1.24 font-zoom and word-navigation options are now usable.

## 0.84.1.24-beta — 2026-06-23
- **Ctrl + mouse wheel zooms the terminal font.** Hold Ctrl and scroll the wheel
  up/down to grow/shrink the font on the fly (clamped).
- **Configurable word-navigation modifier.** New Terminal → Keyboard option
  "Word navigation (Left/Right arrows)": **Alt** (default), **Ctrl**, or **Both** —
  picks which modifier sends the xterm word-nav sequence (`ESC[1;3 D/C`) that shells
  bind to back/forward-word. Bitmap arrow mode only.
- **Security hardening (cont.): WinSCP command builder fully bounded.** The remaining
  FTP/options/proxy append paths now use bounded appends; no change for SSH launches.

## 0.84.1.23-beta — 2026-06-23
- **kageant: the passphrase prompt opens over the requesting terminal.** When a
  terminal asks kageant to use an encrypted key, the "enter passphrase" dialog now
  appears centred over that terminal window (the active window at request time)
  instead of the middle of the screen.
- **Security hardening (cont.): WinSCP launcher command bounded.** The WinSCP
  launch command builder now appends with length bounds (no fixed-buffer
  overflow); its scp:// URL format is unchanged, so launches behave identically.

## 0.84.1.22-beta — 2026-06-22
- **MSI upgrade now relaunches the tray apps it closes.** During an in-place
  upgrade, Windows' Restart Manager closes apps that lock the files being
  replaced; it only restarts ones that asked to be restarted. KiTTY now asks:
  **kageant** and the **tray launcher** are relaunched after the upgrade, and a
  **terminal opened from a saved session** (`-load NAME` / `@NAME`) is relaunched
  with the same session so it reconnects. (Ad-hoc/host-typed terminals are left
  closed on purpose — a blank reopen would be noise and the live session can't be
  restored regardless.)

## 0.84.1.21-beta — 2026-06-22
- **Security hardening — transfer command builders quote + bound their inputs.**
  The pscp/plink command builders (upload, download, plink, clipboard-get) now
  wrap each session-derived value (password, key path, source/target paths,
  remote command) as a single, properly **argv-quoted** argument and append with
  **length bounds**. An unusual character (e.g. a quote) in a session field can no
  longer inject an extra command-line switch, and over-long fields truncate
  instead of overflowing a fixed buffer. (Raw user "extra options" fields stay
  unquoted by design.) Completes the command-builder hardening begun in 0.84.1.19.

## 0.84.1.20-beta — 2026-06-22
- **Fixed file upload (pscp), which was broken across the 0.84 series.** Dropping a
  file on the terminal — or the Send-file menu — now works again. Three distinct
  faults were fixed: a crash (assertion) because `username`/`remote command`
  became "ambiguous" string types in PuTTY 0.84 and KiTTY used the old accessor;
  a stray byte appended to a dropped file's path (so pscp couldn't find it); and
  the terminal window no longer registering for dropped files (the "forbidden"
  cursor). Combined with the 0.84.1.19 no-shell change, uploads run safely again.
- Note: a follow-up will add argument quoting + length bounding to the transfer
  command builders (so an unusual character in a session field can't inject an
  extra command-line switch).

## 0.84.1.19-beta — 2026-06-21
- **Security hardening (cont.):** external file-transfer (pscp) and plink commands
  are now launched directly via CreateProcess instead of through the Windows
  command shell (`system()`), so characters in session fields (password, host,
  username, remote command, etc.) can no longer be interpreted as shell commands.
  Each transfer/command opens in its own console window. (A follow-up will add
  buffer-length bounding and argument quoting.)

## 0.84.1.18-beta — 2026-06-21
- **Security hardening (from an internal review):**
  - In-app updater: the downloaded installer is now locked against modification
    (deny-write) from signature verification through launch, closing a
    time-of-check/time-of-use window, and the installer is only fetched over HTTPS.
  - Fixed a buffer-size mismatch when reading a stored password from the registry,
    and made the registry string reader NUL-terminate and bounds-check its results.

## 0.84.1.17-beta — 2026-06-21
- **In-app updater — fix install-type detection.** A system (or per-user) install
  could be misreported as "portable" (so auto-install was refused). Detection now
  asks Windows Installer whether KiTTY is installed, by its stable product
  UpgradeCode, instead of guessing from the executable's path — robust to
  non-default install locations and localized systems. Path-sniffing remains only
  as a fallback.

## 0.84.1.16-beta — 2026-06-21
- **kageant — reorder loaded keys:** the key-list window has **Move Up** / **Move
  Down** buttons. The list order is the order keys are *offered* to servers, so
  you can put your most-used key first. The order is saved (by key fingerprint)
  and restored on the next start, including when "Load keys on startup" is on.
- **kageant — passphrase prompt focus:** when a terminal asks kageant to use an
  encrypted key, the passphrase prompt now comes to the foreground with focus
  instead of opening behind the terminal window.

## 0.84.1.15-beta — 2026-06-21
- **In-app updater:** *Check for updates* now downloads and installs the correct
  asset for the detected install type — per-user MSI, system MSI (elevated), or
  portable ZIP (download-only). The installer runs only after an Authenticode
  gate confirms it is a genuine KAPPER-signed artifact (valid chain **and**
  matching publisher CN); a file that fails verification is deleted and never run.
- **Duplicate Session / New Session:** the new window now takes the foreground and
  focus instead of opening behind the current window.
- **Launcher About box:** no longer plays the Windows "asterisk" sound when opened.
- **Transparency:** off by default (sessions start opaque) and still configurable
  per session via *Window → Transparency*; `kitty.ini` `transparency=no` is now a
  complete master switch (hides the config panel **and** the system-menu adjust
  items).
- **Saved-session comment box:** the read-only comment display no longer blanks
  after pressing Load.

## 0.84.1.14-beta — 2026-06-20
- **Saved-session list:** single-clicking a session now copies its name into the
  "Saved Sessions" box, so Save/Load act on it without retyping — e.g. select
  **Default Settings** and Save to update it directly.
- **Windows file-info rebranding:** kageant's file description no longer reads
  "PuTTY SSH authentication agent" (it showed up that way in Task Manager's Startup
  list); `kitty_pterm` no longer says "PuTTY-style"; and the renamed CLI tools now
  carry their shipped names (klink/kscp/ksftp/kageant/kitty_pterm) instead of the
  old PuTTY tool names. (The version string still notes the "PuTTY 0.84 base"
  lineage and the copyright still credits Simon Tatham — deliberate attribution.)

## 0.84.1.13-beta — 2026-06-20
- **kageant — "Load keys on startup"** (opt-in, off by default): kageant remembers
  the file paths of the keys you load and re-adds them at the next login, added
  **encrypted/deferred** (passphrase only on first use). Enabling it also installs
  an autostart entry, replacing a manual kageant Startup shortcut. Only key-file
  paths are stored, never secrets.
- **Hide a session from the launcher:** new per-session option that keeps a session
  out of the `kitty -launcher` menu while leaving it in the normal session list.

## 0.84.1.12-beta — 2026-06-20
- **Fixed the blank taskbar icon:** the terminal window declared the AppUserModelID
  `SimonTatham.PuTTY`, which didn't match the installer's pinned shortcuts; it now
  declares `kappernet.KiTTY`, so the taskbar button shows the proper KiTTY icon.

## 0.84.1.11-beta — 2026-06-20
- **Reconnect restores the window icon** (it used to stay on the broken-connection
  icon after a successful reconnect).
- **Session comments show for pre-existing sessions:** the read-only comment box now
  reads "Comment" across all registry hives, so comments authored by an older KiTTY
  appear without needing to re-save the session.
- **Launcher About-box** character artifacts (mojibake) fixed.
- **TCP keepalives default to on** for newly-created sessions.

## 0.84.1.10-beta — 2026-06-19
- **kageant — optional Windows OpenSSH agent integration** (off by default): lets
  kageant serve as the agent for the Windows `ssh.exe` (writes `~/.ssh/kageant.conf`
  + a managed `Include` block in `~/.ssh/config`, byte-safe with a one-time backup).

## 0.84.1.9-beta — 2026-06-18
- **Config dialog:** a "WinSCP executable path" field; the session **Comment** field
  is now multiline; and a read-only **"Comment of selected session"** box in the
  Session panel that follows the saved-session selection.

## 0.84.1.8-beta — 2026-06-18
- **Registry namespace consolidated** to `Software\kapper.net\KiTTY` with automatic,
  non-destructive migration from the old hive; kageant passphrase/About dialogs
  rebranded.

## 0.84.1.1 – 0.84.1.7-beta — 2026-06-17/18
- **kittygen-cli**: a console (command-line) SSH key generator.
- Launcher fixes (saved-session list reads KiTTY's own hive; new sessions take
  focus).
- Suite-wide KiTTY rebranding (icons, window/About text, file metadata); the GUI key
  generator defaults to EdDSA/Ed25519.

## 0.84.1.0 — 2026-06-16 — first stable of the 0.84 port
- **Post-quantum key-exchange warning** (OpenSSH-style; on by default): warns at
  connection time when the SSH key exchange is not post-quantum-secure.
- The complete KiTTY feature set forward-ported onto PuTTY 0.84 (≈1,200 upstream
  commits newer than KiTTY's original 0.76b base).
