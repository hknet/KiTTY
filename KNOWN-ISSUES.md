# KiTTY++ 0.85.1.24: Known issues and limitations

Known limitations of this release:

## After the update to 0.85.1.25

- **Installer upgrade: `.ppk` file type and PATH entry added.** Default:
  on, also on an upgrade. `.ppk` open: kageant loads the key file. "Edit
  with KiTTY++ Key Generator": KiTTY++ Key Generator opens it. A choice in
  Windows' "Open with" stays in force. Install folder: machine PATH (system
  MSI), user's PATH (per-user MSI). Leave out: `msiexec /i <msi>
  PPKASSOC=0 ADDTOPATH=0`.
- **Folder store master password above 256 MiB of Argon2 memory: not
  readable by KiTTY++ 0.85.1.24 and older.** Default for a new store:
  1 GiB, 1 s per unlock (64-bit programs). Existing store: keeps its
  value. Setting: Application > Security > Master Password, "Master
  password hash (Argon2id):". A save in 0.85.1.24 sets a new master
  password for the store.

## After the update to 0.85.1.24

- **Old SSH servers can get a weak-crypto confirmation they did not get
  before.** The SHA-1 key exchanges, `ssh-rsa` host keys and AES-CBC are
  list entries of their own now, below the "warn below here" entry, in saved
  sessions too. Servers that offer nothing better: OpenSSH before 7.2 with only
  an RSA host key (CentOS 6 and older), Dropbear before 2020.79 with an RSA
  host key, network devices with `diffie-hellman-group14-sha1` or
  `diffie-hellman-group-exchange-sha1` only, or AES-CBC only. The same holds
  for servers with only `hmac-md5` or `hmac-sha1-96` among their MACs (the new
  MAC list on the Cipher panel).
  - kitty.exe shows the confirmation. Yes connects, once per connection.
  - klink, kscp and ksftp prompt on the console. With `-batch` they end with
    "Cannot confirm a weak crypto primitive in batch mode".
  - The Terminal Window's Event Log (and standard error of klink, kscp and
    ksftp) shows the entry, for example `'ssh-rsa' is below the "warn below
    here" entry since KiTTY++ 0.85.1.24: entry "RSA (SHA-1, ssh-rsa)" on the
    Host keys panel`.
  - Fix for one server: in its saved session, move that entry above
    `-- warn below here --` on the panel shown in the log line and save.
    Every other session keeps its lists. Scripts use that session
    (`klink -batch -load <session>`).
- **Key exchange: group 14 (SHA-256) and RSA-based (2048-bit) below the
  "warn below here" entry.** Saved sessions with the unchanged default list
  of an earlier release get the new order. A changed list keeps its order.
  A server that offers only one of these: the weak-crypto confirmation as
  above. A Diffie-Hellman group exchange group of 2048 to 3071 bits counts
  as "Diffie-Hellman group 14 (2048-bit, SHA-256)", a smaller one as
  "Diffie-Hellman group 1 (1024-bit)". Fix: as above, or for all sessions
  Application > Security > Algorithms, "Apply the algorithm baseline to
  all sessions".
- **Portable store with a master password: migrated at the first master
  password prompt.** The passwords are written again at the new cost
  (Argon2id, 64 MiB). KiTTY++ 0.85.1.23 and older report a wrong master
  password for the migrated store and change nothing in it. `.ktx` exports
  keep the old cost.
- **Copy All to Clipboard sent by another program: refused.** A program
  that sent the window message gets no terminal text. On: Application >
  Security, "Allow Copy All to Clipboard sent by another program"
  (`[KiTTY] copyallremote`, also a Group Policy). The window menu, the
  context menu and the Copy All shortcut are not affected.
- **DSA host certificates: refused by default**, also for CA records
  stored before 0.85.1.24. On per CA record: Connection > SSH > Host keys >
  Configure host CAs, **Accept DSA host certificates (ssh-dss-cert,
  SHA-1)**.

## Functional limitations

- **Workplace proxy mode lasts as long as the launcher holds it.** Logging
  off, a reboot or ending the launcher ends it, by design. It is per
  installation: a portable and an installed copy each have their own. Open
  connections keep the proxy they connected through. The green frame needs
  Windows 11. On Windows 10 the title marker `⇄ workplace proxy` shows it.
  The arming is protected against other users, not against programs
  running as the same user.
- **A named proxy stores a user name and password, but no key or agent
  settings.** An SSH jump host that needs a specific key still needs a saved
  session for it, with the proxy pointing at that session.
- **The update check looks at the newest release only**, a beta included. A
  release published since the last start is noticed one start later.
  *Check for updates* in the system menu queries the server at once.
- **far2l shared clipboard:** text travels both ways, pictures are untested.
  far2l gets the Windows clipboard only within 5 seconds of a paste from this
  window. While far2l's key events are on, KiTTY++'s own shortcuts are off
  (the title ends in `[far2l keys]`). far2l images need Vista and sit over the
  text, not scrolling with it.
- **Shift+Enter in a Local (ConPTY) session reaches some programs as Enter.**
  Windows' pseudo-console answers `CSI c` itself, before KiTTY++'s answer to
  `CSI ? u`. A program that sends that query but never switches the kitty
  keyboard protocol on gets Shift+Enter as Enter. The pi agent sends the same
  query, switches the protocol on and gets Shift+Enter. Measured with
  conhost.exe 10.0.26100. PowerShell shows a PC's version with
  `(Get-Item "$env:SystemRoot\System32\conhost.exe").VersionInfo.ProductVersion`.
  A session over SSH to the WSL distribution has no pseudo-console in between.
- **The clipboard and workplace frame tints need Windows 11** (build 22000).
  The title icon works everywhere.
- **Login script and rutty scripting both react to the server's output.**
  With both configured, the login script runs first. Use one per session.
- **adb backend and rutty scripting** are verified against test fixtures, not
  yet against a real Android device or a live remote shell.
- **Encrypted `.ktx` files are read, not written.**
- **Background image:** the thin margin outside the cell grid stays solid. A
  second monitor is verified in code only.
- **The Direct2D renderer** (the default, Windows 8.1 or newer): a
  transparency change applies to the next window. DirectWrite text looks
  slightly different from GDI's. Right-to-left text is not reordered.
- **A maximised GDI window under steady output** reaches 38-54 frames/s, not
  the display's rate.
- **Font fallback draws colour glyphs in monochrome**, on both renderers.
  Supplementary-plane emoji may need an `override=` range in `[FontFallback]`
  (under GDI, plain Latin text never uses it). A raster primary font switches
  the fallback off. `active=no` does not switch off Windows' own fallback.
- **The restricted process ACL cannot be undone in a running process.**
  `restrictacl=yes` also blocks screen readers. It also keeps an in-place
  upgrade from reopening the open windows. kittygen needs `-restrict-acl`
  itself.
- **A key on removable media is dropped when the media returns on a different
  drive letter.** Keep keys in memory (a kageant setting) and add the key
  again from the new letter.
- **First run copies PuTTY's sessions once** (registry mode, no KiTTY++
  sessions yet). PuTTY is not changed.
- **A bare session name held by several folders does not load**: `-load`
  ends with an error that lists them (exit code 1). A jump host fails.
- **A `%` in a session name is written `%25` in a `kitty://` link.**
- **The folder store lists only session files** (a `HostName` or `Protocol`
  setting) and never looks at dot-files and dot-folders.
- **Folder store: classic KiTTY's putty.conf is taken over once** into
  kitty.ini, only from beside kitty.exe. Later edits to it have no effect.
- **Session Lockdown does not stop a delete.** A locked session can still be
  deleted, renamed and moved. The lock blocks saving its settings only.
- **Host-key files are renamed when `hostkeyextension` is set or changed.**
  An older KiTTY on the same folder prompts once for each host key.
- **A folder store is not shared with a classic KiTTY.** KiTTY++ reads a
  classic store, but a classic KiTTY cannot read the sessions KiTTY++
  writes. One that saves such a session loses its password and every
  setting it does not know.
- **Session list limits:** the launcher lists up to 4096 sessions, kageant's
  Saved Sessions menu up to 3584.
- **OSC 8 `file://` links to a host other than the session's server are not
  downloaded.** They show Open, Copy path and Close. A path outside ASCII
  can only be copied. Web addresses with a numeric or encoded host are not
  opened.
- **kscp and ksftp expand `~` over SFTP only with the server's
  `expand-path@openssh.com`.** Without it, `host:~/x` is `x` in the login
  folder.
- **Protocol SCP hands the remote path to the server's shell unquoted.**
  A download whose path holds a character other than letters, digits and
  `/ . _ - ~ % * ?` goes over SFTP instead.
- **Transfer helpers get the password in memory only.** A kscp, ksftp or
  klink of an earlier release and PuTTY's pscp and psftp get no password.
  The transfer window shows why. A login by key or through the agent works.
- **WinSCP before 6.0 gets the passwords in a private temporary file**,
  deleted once WinSCP has read it. Where neither a named pipe nor a file can
  be made, WinSCP prompts for the password.
- **FileZilla starts on a temporary site entry in every mode.** The former
  command-line password mode is gone. Without the site entry, FileZilla
  prompts for the password.
- **Files a kitten transfer brings carry no Mark of the Web**, as files
  copied with scp do not.
- **Port knocking:** a UDP knock is not sent through a proxy or an SSH jump
  host. The session then connects without knocks. A sequence with an entry
  that is not valid or with more than 64 entries stops the connection. A
  dash gives no port range: `2001-2005` is refused.
- **`-J` gives one jump host.**
- **A `.ktx` file with entries that run a program or write a file**
  (PreConnectCommand, a local proxy command, ZModem commands, a log path)
  loads as Windows' zone policy allows for its Mark of the Web. A prompt
  takes all entries of the file or none.
- **The mid-session Change Settings list does not navigate folders.**
- **Inline SSH security prompts are not available during a rekey**: the
  connection is closed instead.
- **Search keeps the first 1,000,000 hits.** The counter counts on. Hits
  after those are not marked. Up and Down do not reach them. The
  last-hit key (Ctrl+Shift+Enter, Ctrl+Shift+F3) goes to the last hit kept.
- **Re-wrap on resize is untested with fish.** That the prompt is not drawn
  twice after a resize is measured with bash 5.3 and zsh only.
- **Short session files need Inherit Default Settings to read back.** A
  file saved with "Save only non-default settings" opened by an old KiTTY,
  PuTTY or a KiTTY++ with Inherit off gets built-in defaults for the
  missing keys, not Default Settings.
- **Under `readonly=yes` no host key is stored**: a new host key is
  accepted for one connection. The prompt comes back on the next.
- **The script bridge is not RuTTY's AutoHotkey interface.** Scripts written
  for RuTTY or classic KiTTY need changes. The messages have other `dwData`
  values (5 to 8). Each one starts with the script bridge key. A program
  binds its window by handle, never by title. The terminal sends the matched
  prompt pattern only: the session's output (RuTTY's `_transmit` and
  `_received`) is not sent. How to write a program for it:
  [docs/SCRIPTING.md](docs/SCRIPTING.md).
- **KiTTY++ cannot record a script yet.** RuTTY and classic KiTTY could
  record a session into a script file. That recorder is planned for a
  future release. Scripts recorded with them play back with Session >
  Scripting > CR/LF translation **Rec**:
  [docs/SCRIPTING.md](docs/SCRIPTING.md).

## Windows Event Log

- **The record texts are English only.** A Windows Event Forwarding
  collector with another display language needs
  `<Locale Language="en-US"/>` in its subscription. Without it the records
  arrive with their fields but no text.
- **Without the system MSI the records go to the Application log, without
  their text**: no source is registered. Fields and the writer's account
  arrive.
- **After uninstalling the system MSI, restart Windows.** Until then the
  Event Log service sends KiTTY++ records to the removed logs, not to the
  Application log. Restarting only the Event Log service is no substitute.
- **Forwarding in a workgroup is collector-initiated Pull only.** It needs
  WinRM's compatibility listener on port 80 on the source. Push needs a
  domain. Source-initiated forwarding in a domain is untested. Source and
  collector must be two machines.
- **KiTTY++ sends no syslog.** Forward the records with Windows Event
  Forwarding or a log shipper that reads the Event Log.

## Connectivity tips

- **Slow first connect (2-5 s) without Kerberos:** GSSAPI lookups time out
  first. Untick Connection > SSH > Auth > GSSAPI > "Attempt GSSAPI
  authentication" (and key exchange) in Default Settings.
- **klink requests no terminal when its input is not a console**, as ssh
  does. Use `-t` to force one.

## Security

- **A Windows Hello protected key opens only with Windows Hello or its
  recovery door.** Keep the printed secret or the recovery code away from the
  machine. Back up the `.hello` file together with the `.ppk`. pscp,
  psftp and WinSCP cannot open such a key: load it in kageant once.
- **The agent-identity check works only in signed builds.** A self-built,
  unsigned KiTTY skips it.
- **Stored passwords are DPAPI-encrypted**: safe against offline and
  cross-user theft, not against malware running as the same user. They do
  not move to another PC. A portable master-password store moves with its
  `Security` folder. One set to "Use DPAPI (this PC only)"
  (`PortablePasswordProtection=dpapi`) does not: another PC that shares the
  session folder cannot read those passwords. **A forgotten master password
  cannot be recovered.**
- **SSH-1 keys are held in plain memory**, in kageant and in kittygen. SSH-2
  keys are `CryptProtectMemory`-encrypted except while in use.
- **Helper programs without the KiTTY++ signature need a confirmation the
  first time** (`[TrustedHelpers]`). A file with a broken signature is not
  started.
- **kageant lock:** `ssh-add -x` does not survive a restart of kageant.
- **kageant's key-file check stops a swapped file, not a program running as
  the same user**: the stored fingerprint is plain text.
- **A damaged `kageant-rules.dat` refuses every key** until new destination
  rules are saved.
- **A session-bind signed with SHA-1 is refused** (`ssh-rsa` from an RSA
  host key, every `ssh-dss` signature). The login goes on without a
  destination, so a key restricted to destinations is not used on it.
- **Hashed `known_hosts` entries never match a destination pattern.**
  kageant reads `known_hosts` only with "Read the OpenSSH known_hosts
  file" on.
- **Host keys a server offers after login (hostkeys-00) are not stored for
  DSA** or for a type below the warn line of the session's host-key list.
- **kageant refuses requests by window messages by default** (programs
  built on PuTTY before 0.75). "Allow requests by window messages (PuTTY
  before 0.75)" serves them as from an unknown program, never with a key
  unlocked for another program. A session-bind by window messages is
  always refused.
- **`kageant -h` restricts keys to destinations**, as `ssh-add -h` does. It
  is no longer short for `-help`.
- **Certificate validity is checked after each key change, once a day and
  after a resume from sleep**, not continuously.
- **The AI agent pages are experimental**
  ([docs/AGENTIC-USE.md](docs/AGENTIC-USE.md),
  [docs/AGENTS-GUIDE.md](docs/AGENTS-GUIDE.md)) and will change.
- **PPK version 1 key files still log in**, with a notice. A coming release
  refuses them. Convert with kittygen.

## Packaging / cosmetic

- **Dark mode needs Windows 10 1809 or newer.** Session colours are per
  session and stay as set.
- **Antivirus and UPX:** the standard ZIP holds plain signed executables. The
  `-upx.zip` and the installers carry UPX-compressed ones, which some
  antivirus tools object to. Take the standard ZIP then.
- **Version string:** binaries report `0.85.1.24-beta @ 2026-12-16`.
- **The configuration box's Exit button has no Alt key.** Esc works.
- **Script with `kittygen-cli.exe`, not `kittygen.exe`**: the window version
  reports an unknown switch in a dialog and waits for OK.
- **Embedded in mRemoteNG**, dragging the pane's height can make the terminal
  wobble a few pixels until released.
- **Silent (`/qn`) installs close and reopen the user's windows.** Under a
  machine account they close without reopening (`MSIDISABLERMRESTART=1`
  forces that).
- **Registry backups are UTF-16 `.reg` files** an older KiTTY cannot load.
  `reg import <file>.sav` restores them.
