# kitty.ini: the KiTTY++ settings file

`kitty.ini` is the optional plain-text configuration file of KiTTY++. It holds
the KiTTY++-specific settings: most feature switches are in its `[KiTTY]`
section. It also configures the companion tools: kageant (the `[Agent]`
section), the launcher, printing, the configuration box and keyboard
shortcuts.

The file is optional. Without a `kitty.ini`, KiTTY++ runs with built-in
defaults and stores sessions in the Windows registry.

Each line is `key = value` under a `[Section]` heading. Whitespace around a
value is ignored: `configdir = C:\somewhere` finds the right folder. **A value
in one pair of quotes keeps everything between them exactly as written, spaces
at either end included.** The quotes are not part of the value.

## The complete settings reference

Every supported key is documented, with its default and allowed values, in
the annotated **[`kitty.ini.example`](examples/kitty.ini.example)** that ships
with every release. That file is **inert** by design: every line is commented
out, so it changes no behaviour by itself. To use it, copy it to `kitty.ini`
beside the executable and uncomment only the settings needed. A release-time
drift check keeps the example in sync with the source. It is the
authoritative key list.

The features behind the switches (what they do and how to use them) are
described in **[`FEATURES.md`](../FEATURES.md)**. The internal `/commands` for
the send-text box are documented in **[`COMMANDS.md`](COMMANDS.md)**.

## How KiTTY++ finds the file

The first match wins:

1. the file in the **`KITTY_INI_FILE`** environment variable, if it exists
2. **`kitty.ini` beside the executable**
3. `%APPDATA%\KiTTY\kitty.ini`: registry mode only (created at the first run)

A `putty.ini` is not read. If a `putty.ini` with a `[KiTTY]` section is beside
kitty.exe and no `kitty.ini` is, the next start of kitty.exe copies it to
`kitty.ini` and reports the copy. The `putty.ini` itself stays unchanged. The
settings are always read from the `[KiTTY]` section.

A **portable** install (`savemode=dir`) uses only the locations beside the
executable. It never falls back to `%APPDATA%`. The companion programs
(kageant, the launcher) find the ini in the same order, from the folder of
*their own* executable. A portable stick thus stays self-contained, even when
autostart starts them with another working directory.

## savemode: where the sessions are stored

The `[KiTTY]` key `savemode` selects the session store:

| Value | Store |
|---|---|
| `registry` *(default for `kitty.exe`)* | Windows registry, as in stock PuTTY/KiTTY. |
| `dir` *(default for `kitty_portable.exe`)* | One file per session under the install folder, at its folder path (`Sessions\Linux\web\srv01`). This is the **portable** mode. |
| `file` | **Not a file store, despite the name.** Sessions stay in the registry exactly as in `registry` mode. The only addition: a `.sav` registry dump is imported at startup when the hive is missing. Abandoned upstream and not maintained. For sessions in files, use `dir`. |

When kitty.ini sets `savemode=file` or `savemode=dir`, the ini is the
**authoritative store** for the companion tools too. kageant's tray toggles
write back to the ini. The registry is never touched. A portable folder counts
even without the savemode line: with `savemode` absent, a `Sessions` folder or
a `KiTTYState` file beside the ini also makes the ini authoritative. In all
other cases (`savemode=registry`, or no `savemode` and no portable layout) the
registry stays authoritative. The ini keys then act as first-run defaults
only.

A mandatory Group Policy for `savemode`, `readonly` or `KiClassName`
takes precedence over `kitty.ini`: see [GROUP-POLICY.md](GROUP-POLICY.md).

The command-line tools (`klink`/`kscp`/`ksftp`) follow the same rule. With
`savemode=dir`, or with no `savemode` and a `Sessions` folder or `KiTTYState`
file beside the ini, they load the sessions and check the host keys of that
folder store. Otherwise they read the registry. Tools that write session files
themselves: [SESSION-FOLDERS.md](SESSION-FOLDERS.md).

## When an edited kitty.ini appears to do nothing

Outside portable mode, a global `[KiTTY]` switch is looked up **in the
registry first**. It is read from `kitty.ini` only when the registry has no
value of that name. If a value was ever written to
`HKCU\Software\kapper.net\KiTTY`, an edit of the same key in `kitty.ini` has
no effect: the file is never read for that key. Delete the registry value. The
ini line then takes over.

Portable mode is the exception and is registry-independent by design. With
`savemode=dir`, global parameters are read from `kitty.ini` only. A stale
registry value left by an installed copy has no effect.

Three other reasons a line can look dead:

- **A Group Policy sets it.** A mandatory policy under
  `Software\Policies\kapper.net\KiTTY++` (HKLM or HKCU) takes precedence
  over the registry and `kitty.ini` in every mode. Its control in the
  configuration window is greyed out, with a note that the administrator
  set it. A recommended policy (the `Recommended` subkey) applies only
  while neither the registry nor `kitty.ini` has a value. See
  [GROUP-POLICY.md](GROUP-POLICY.md).
- **The key is misspelt.** Keys are matched exactly. An unknown key is
  ignored without a report.
- **The value is not one the key accepts.** Several switches act only on one
  of `yes`/`no` and ignore the other.
  [`kitty.ini.example`](examples/kitty.ini.example) marks each such key.

## kageant and the store: the `(kitty.ini mode)` and `(portable)` markers

kageant (the SSH agent) follows the *same* store decision as the sessions.
That decision governs three things at once: kageant's settings, its
**startup key list** and the **offer order** of those keys. There are three
cases. kageant's window title and tray tooltip show which one applies.

| Mode | Where settings + the key list + key order are stored | Markers shown |
|---|---|---|
| **Registry** *(default)* | `HKCU\...\kapper.net\KiTTY`: settings, plus the `StartupKeys` and `KeyOrder` values | *(none)* |
| **kitty.ini** | the ini file: settings, plus `[Agent] startupkeyN` and `keyorderN` | `(kitty.ini mode)` |
| **Portable** | the ini and its store, **beside the exe** so they move with it | `(kitty.ini mode)` **and** `(portable)` |

Meaning of the markers:

- **No marker**: registry mode, the default. A `kitty.ini` can still be
  present, but it is not the authoritative store. Its keys act as first-run
  defaults only. Nothing kageant holds is written to the ini.
- **`(kitty.ini mode)`**: the ini is authoritative (`savemode=file`/`dir`, or
  a portable layout was found). kageant's settings, the keys it loads again at
  startup and their order are all read from and written to the ini, at the
  path the ini resolved to. The registry is not touched.
- **`(portable)`**: a stricter case of kitty.ini mode. kageant found a store
  **beside the executable** (a `Sessions\` folder or a `KiTTYState` file),
  which forces ini/dir mode. The store moves with the exe, so a portable stick
  stays self-contained. **Portable always implies kitty.ini mode.** The
  reverse is not true: a `savemode=file` install is in kitty.ini mode without
  being portable. It shows only the first marker.

The two markers are levels, not duplicates: `(kitty.ini mode)` means *the ini
is the store*. The extra `(portable)` means *that store is beside the exe*.

## Sections at a glance

| Section | What it configures |
|---|---|
| `[KiTTY]` | The main section. Feature switches (hyperlinks, transparency, icons, background image, …) and `savemode`. Security options: `readonly` (the whole settings store read-only: registry, folder store and kitty.ini, for every program. A new host key is accepted for one connection only), `restrictacl`, `autostoresshkey` (an unknown SSH host key is stored without a question, a changed one never), `updatehostkeys` (`yes`/`ask`/`no`, default `yes`: OpenSSH's host key update, see Host key update in FEATURES.md) and `hostkeyspertype` (1-32, default 2: the number of keys of one type stored per host and port, so a server can rotate its key). These last three settings are on Application > Security > Host Keys > Settings. `PortablePasswordProtection`: `master` (the default) for a master password. `dpapi` for this Windows account on this PC only. The "Use DPAPI (this PC only)" button of the master password setup also writes it, into the kitty.ini in use (a choice of this PC, not of a session folder other PCs share). `legacy` for no protection. While the master password is locked, a typed password is not saved and the stored one stays. `masterpasswordmemory` (KiB) and `masterpasswordtime` (ms): the master password hash (Argon2id) of the folder store, see Master password hash in FEATURES.md. Application > Security > Master Password. Window/title behaviour. Scripting: `scriptbridge` (`no`/`inbound`/`prompt`, default `no`: other programs drive the script engine) with `scriptbridgekey` (the key their messages carry, derived when unset), see Script bridge in FEATURES.md. `theme` (`system`/`light`/`dark`): the colours every KiTTY++ window paints in, kageant and kittygen included. Dark needs Windows 10 1809 or newer. `checkupdate`: look for a new release at startup. `showforeignsessions` (`auto`/`yes`/`no`, default `auto`): also list the saved sessions of an older KiTTY or of PuTTY. The locations of the helper programs on this PC: `WinSCPPath`, `FileZillaPath`, `rzcommand` and `szcommand`, `PSCPPath` and `pscpport` (the file-copy helper kscp and the port it transfers on). `downloaddir` (where received files land) and `uploaddir` (the local folder files are sent from). `transfernotification`: a system notification when a transfer finishes. `transfermaxmb` and `transferfullpath`: the global defaults for transfers over the session (kitten transfer), the per-file size limit for arriving files and whether the far end can request a file by full local path. `pscpdir` and `winscpdir`: legacy fallback folders. `warnmissingfeatures`: report in the terminal what this Windows version is too old to provide. `sessioneventlog`, `clieventlog` and `kittygeneventlog` (`yes`/`no`, default `no`): kitty.exe's sessions, klink/kscp/ksftp and kittygen/kittygen-cli write records to the Windows Event Log (KiTTY++_Session or Application log, sources KiTTY++_kitty, KiTTY++_cli, KiTTY++_kittygen), event IDs 200-241, 300-331 and 400-403. `renderer` (`gdi`, `d2d` or `d2dcomp`): how the terminal window is painted, see Terminal renderer in FEATURES.md. With it `d2dgdifont` (`yes`/`no`, default `no`: Direct2D draws with the font face GDI selects) and `d2ddisplayrepair` (`no`/`move`/`resize`/`hide`, default `no`: what a Direct2D window does after a display mode or work area change, see Terminal renderer in FEATURES.md). `framepace` (`auto`, a number of milliseconds, or 0): how often the window can repaint while output streams in, see Frame pacing in FEATURES.md. `traymode` (`auto`, `own` or `launcher`): whether a window sent to the tray gets its own tray icon or hides into the launcher, see Send to tray in FEATURES.md. `sendtermenv` (default `yes`): each new SSH or Telnet connection also sends `COLORTERM=truecolor` and `TERM_PROGRAM=KiTTY++` unless the session sets them, see Terminal environment in FEATURES.md. `notes` with `notesonce`: the application notification. The first window of every KiTTY++ process shows one note near the clock until it is clicked. `notesonce` sets whether a click silences it while the launcher runs. The paths and file-name endings of the folder store: `sessions` (session folder), `fileextension` (session file ending, also the registered file type), `sshhostkeys` (host-key folder) and `hostkeyextension` (host-key file ending). A hand edit of either ending is offered as a rename at the next start of the configuration window. `fileextensionapplied` / `hostkeyextensionapplied` record the ending last applied (written by KiTTY++). `fileextension` and `hostkeyextension` are old KiTTY's own key names, copied once from classic KiTTY's putty.conf (recorded by `puttyconfmigrated=yes`) and from the `sessionsuffix` / `keysuffix` of 0.85.1.13, which are removed after the copy. The reconnect rules: `reconnectmaxdelay` (the longest wait between attempts), `reconnectbackoff` (the factor per retry, 1 = fixed) and, per failure condition, `reconnectdns`, `reconnecttcp`, `reconnectprelogin`, `reconnectagentlocked`, `reconnectprompt`, `reconnectnokey`, `reconnectloginclosed`, `reconnectrefused`, `reconnectother` (`retry`/`3`/`1`/`stop`/`wait`), see Reconnect by failure condition in FEATURES.md. The program status (OSC 7501): `psoverlay` (the overlay at the top right while two or more jobs report) and `PsTitleHintShown` (written once the notice has offered to show the status in the title bar), see Program status in FEATURES.md. `noticeseconds` (1-600, default 15): how long a notice of kitty.exe stays on screen. `agentpipewait` (0-60, default 5): the seconds a terminal window and klink/kscp/ksftp wait for a busy SSH agent pipe before the request fails, see Busy agent pipe in FEATURES.md. `agentwmcopydata` (`no` = agent pipes only): no window messages to a "Pageant" window, for logins and agent forwarding. `copyallremote` (`yes`/`no`, default `no`): Copy All to Clipboard sent to a terminal window by another program. `no`: refused, notable lines in the Terminal Window's Event Log (the first refusal at once, later ones as a count at 10 s, 30 s, 1 min, 5 min, 15 min, 1 h, then every hour). The window menu, the context menu and the Copy All shortcut are not affected. `weakcrypto` (`prompt`/`refuse`, default `prompt`): `refuse`: entries below the "warn below here" entry of the session's lists are not offered. No common entry above the line, or open to the Terrapin attack: the connection ends instead of the confirmation. `hostkeymigration` (`yes`/`no`, default `yes`): a server known only by stored host keys below the "warn below here" entry is offered the host key migration (kitty.exe: the message box "Migrate host key". klink, kscp, ksftp: the option `-migrate-hostkey`): the server checked against every stored key, its new keys (every type above the line) stored after the login, the stored keys below the line removed. Pinned host keys of a saved session, all below the line: the same against the pins, the saved session written ("Migrate pinned host key"). `no`: no message box, no notice, `-migrate-hostkey` ends the connection. Application > Security > Host Keys > Settings. `cryptobaseline` (`yes`/`no`, default `no`) with `baselinecipher`, `baselinemac`, `baselinekex` and `baselinehostkey` (the session list format, unset: KiTTY++'s default lists): the algorithm baseline. `yes`: in every session an algorithm below the baseline's "warn below here" entry is below the session's "warn below here" entry. Saved session files are not changed. Application > Security > Algorithms. `urlsessions` (`no`/`yes`): an `ssh://` or `telnet://` link opens a saved session it matches, see SSH handler in FEATURES.md. `offernewsessioncreation` (`yes`/`no`): after the first login to a new host, offer to keep the connection as a session. `inheritdefaultsettings` (`yes`/`no`): a setting a session leaves out comes from Default Settings instead of the built-in default, see Inherit Default Settings in FEATURES.md. With it `saveonlynondefaultsettings` (`yes`/`no`): a session save writes only what differs from Default Settings. `ctxtint` (`subtle`/`medium`/`strong`): how far the OSC 3008 background tint goes, 10, 20 or 30 percent, see Contexts (OSC 3008) in FEATURES.md. `ctxbreadcrumbopacity` (40-100, default 70): the opacity of the OSC 3008 breadcrumb, in percent. With it `ctxbreadcrumbplace`: `title` (the default) over the right end of the title bar, `window` at the top right of the terminal area. `osc3008ctxnotice` and `osc7501notice` (0-10 s, default 2, 0 = never): the notice on an OSC 3008 switch to root or another user (`osc3008ctxnotice`) and on an OSC 7501 status switch to blocked, failed or finished or OSC 9;4 progress to error or paused (`osc7501notice`). `eventlognotice` (a number: seconds, 1-3600, default 5. `open`: until the Event Log is opened. `0`: never): the badge at the top right of the terminal for a notable line of the Terminal Window's Event Log. A click opens the Event Log. `sessionicons` (`yes`/`no`, default `no`): each session's icon in front of its name in the launcher's session menu and in Manage Sessions, see Session icons in FEATURES.md. |
| `[Agent]` | kageant (the SSH agent). `askconfirmation` (`yes`/`auto`/`no`. A key set to confirm with Windows Hello still prompts with `no`). `helloconfirm` (`yes`: every confirmation demands a Windows Hello gesture instead of a Yes button. Refused when Hello cannot run). `messageonkeyusage` (notify on key use). `messageonkeyarrival` (notify when startup keys become available. `yes`, the default: a notification when startup keys come back on a drive and can sign again). `loadonstartup` + the `startupkeyN` list. `retrykeys` (load startup keys from newly attached drives). The `agentlog*` settings (`agentlogsink`: `file`, `eventlog` or `both`). `hellocacheseconds` (the Windows Hello cache time: how long one Windows Hello unlock keeps covering further protected keys. `0` requires a gesture every time). `autoencryptmode` + `autoencryptseconds` (encrypt idle keys again: `off`, `default` for keys without their own timeout, `enforce` for all keys. The time: seconds, `10m`, `2h`, `1d`, or `use` / `immediately` for right after each signature). `lockwithwindows` (action when Windows is locked: `keep` = no action, `lock` the agent, or `reencrypt` the keys too). `allowipclock` (`yes` allows client programs to lock and unlock the agent with `ssh-add -x` / `-X`. Default `no`). `blockforwardedchanges` (`yes`, the default, blocks changes through agent forwarding: an add, a removal, a lock or an unlock from a program behind a forwarded agent is refused. Only a connection whose forwarding client sends session-bind marked for forwarding is recognised as one). `allowwmcopydata` (`no`, the default: requests by window messages, the agent connection of programs built on PuTTY before 0.75, are refused. `yes` serves them as a legacy option: kageant does not identify the program that sends such a request. A notification appears once per run). `leavepageantwindow` (`yes`: kageant creates no Pageant window, so a program started later takes it, e.g. KeePass with KeeAgent or Gpg4win's gpg-agent. Programs that use window messages then reach that program. kageant does not record them. Default `no`). `forwardtargetN` (`forwardtarget1`, `forwardtarget2`, ...: the pipes of other SSH agents kageant forwards to, in order, as `\\.\pipe\<name>`, or `window` for the "Pageant" window of another program while `leavepageantwindow` is `yes`. Their keys follow kageant's own in a key list. A signature or a removal for a key kageant does not hold goes to the first target that lists the key). `forwardlistwait` (seconds a key list waits for each target, 1 to 30, default 2). `forwardsignwait` (seconds a forwarded signature or removal waits, 5 to 300, default 60). `forwardlistcolumns` (written by kageant: the column widths of the list on the settings page "Forwarding", after a column drag). `opensshpipe` (`yes`: kageant serves the Windows OpenSSH agent pipe `\\.\pipe\openssh-ssh-agent` too, for ssh.exe, ssh-add and KeePassXC's "Use OpenSSH". Default `no`). `opensshservicestart` (written by kageant: `auto` or `manual`, the start type the Windows service OpenSSH Authentication Agent had before kageant's service box disabled it). `extrapipe` (an additional named pipe kageant serves, `\\.\pipe\<name>`: a name that stays, for clients that take SSH_AUTH_SOCK. Empty = none). `setsshauthsock` (`yes`: SSH_AUTH_SOCK of the Windows user points at that pipe. Programs started afterwards see it. Programs already running need a restart. The value stays when kageant exits. A value someone else set stays. Git for Windows' own ssh cannot use a pipe there. Default `no`). `sshauthsockvalue` (written by kageant: the SSH_AUTH_SOCK value it set, so it changes or removes only its own). `readknownhosts` (`yes`: read the OpenSSH known_hosts file `%USERPROFILE%\.ssh\known_hosts` as a host-key source: host names in the agent log and the confirmation, marked `(known_hosts)`, the rule editor's look-up, "Checked at each login" destinations. Default `no`: the file is then never opened. KiTTY++ never writes it). |
| `[ConfigBox]` | Configuration-box behaviour: `dblclick` (double-click or Enter on a saved session = Open or Start. The default button follows it), `defaultsettings` visibility, `supdup` and `rlogin` (`no` = that protocol's Connection leaf left out of the tree unless the session uses it), `loadlastsession` (off = quick connect: open on Default Settings with the caret in Host Name), `quickserialspeed` (the speed of the last quick connect to a serial line, 9600 before the first. Quick Connect Serial fills it in), `foldernavigation` (session folders as ROWS of the saved-session list instead of a drop-down), `confirmdelete` (`no` = deleting a session from the list needs no confirmation. Default `yes`), box height, `windowheight` and `windowwidth` (the size of the configuration window itself), `fixedsizewindow` (lock that size: no resize frame, size fields read-only), `applicationsettings` (`no` = no Application tab at all. kitty.ini only), `applicationpanel` (the Application tab's leaf, remembered between configuration windows), `switchpaint` (`erase` = paint a panel switch the old way, erase then repaint on screen, instead of the freeze frame. A diagnostic), `animate` (`yes` = the panel area scrolls animated, 200 ms, per wheel notch or scroll-bar click. Default: off, one jump) and `collapsed` (the Category-tree folds the user changed by hand, by path. Written by the window itself. They take precedence over the categoryexpand default in both directions). |
| `[Shortcuts]` | Keyboard shortcuts for KiTTY++ menu actions (e.g. `duplicate={CONTROL}N`) and the `list` of key combinations that type a text. Both are edited on KiTTY++ Settings > Keys & Mouse > Shortcuts (the shortcut editor), which writes the same syntax. The Tools menu's file-transfer entries are `winscp` (Start WinSCP, default Shift+F3), `sendfile` (Send File (kscp), Ctrl+F3), `getfile` (Get File (kscp), Ctrl+F4) and `filezilla` (Start FileZilla, Shift+F4. Works while the Tools menu offers it). `search` opens the find bar of the scrollback search (Find... in the window menu, default Ctrl+Shift+F). The keys that used to be fixed are actions too: `transparencyup` (Ctrl+Up), `transparencydown` (Ctrl+Down), `fontup` (Ctrl+Num+), `fontdown` (Ctrl+Num-) and `fontreset` (Ctrl+Num 0). The shell's prompt marks (OSC 133) have `promptprev` (Alt+PgUp), `promptnext` (Alt+PgDn), `failedprev` (Alt+Shift+PgUp), `failednext` (Alt+Shift+PgDn), `selectoutput` (Alt+End) and `selectcommand` (Alt+Home). The Tools menu's script commands are `typetextfile` (Type text file, Ctrl+F2), `runscriptfile` (Run script file) and `stopscript` (Stop script). `typetextfile` was `script` until 0.85.1.19-beta and is renamed at the first start. The other commands of the window menu, no key by default: `paste`, `reconnect` (Restart Session), `savenewsession`, `updatecheck` (Check for updates), `winname` (Terminal Name), `exportsettings`, `shortcutstoggle` (its key also works while the shortcuts are off), `hyperlinktoggle`, `broadcasttoggle`, `scriptbridgetoggle`, `zmodemreceive`, `zmodemupload` and `zmodemabort`. |
| `[Print]` | Text printing: character size, lines per page, characters per line. |
| `[Launcher]` | The tray launcher. `reload=no`: for a launcher menu edited by hand (the `Launcher` key or folder, never written). With the default `reload=yes` the menu comes from the saved sessions in memory and nothing is written. `unhideafter=3`: the seconds after which windows hidden from the launcher's menu show themselves again when the launcher ends (`0` = never: they stay hidden until a launcher is started again). `traydblclick=manage`: a double click on the tray icon opens Manage Sessions instead of a configuration window (`quickconnect` and `quickconnectserial`: Quick Connect, Quick Connect Serial). `trayquickserial=yes`: Quick Connect Serial in the tray menu. `globalhotkey=Ctrl+Alt+K`: a key combination, from any program, that does what the double click does. `proxynoticeseconds`: how long the workplace proxy mode notice stays on screen. `traydblclick` and `proxynoticeseconds` were `dblclick` and `noticeseconds` until 0.85.1.19-beta and are renamed at the first start. |
| `[FontFallback]` | Missing-glyph font fallback: `active` master switch (default yes), `fallback` font list, `override` Unicode-range pinning, `log`/`logfile` troubleshooting. |

KiTTY++ also writes a `[TrustedHelpers]` section that the example file does
not carry. It lists the helper programs (another kscp, PuTTY's pscp, rz, sz)
allowed with Yes in the box that shows the file and its signer the first
time: one line per file, its lower-case full path = its SHA-256. Folder store
(`savemode=dir`) only. The registry store keeps the same list in the
`TrustedHelpers` key. Programs that carry the KiTTY++ signature and Windows'
own programs listed in a Windows catalog start at once and are not listed. A
file with a broken signature is not started.

## Old PuTTY and KiTTY sessions: `[KiTTY] showforeignsessions`

A machine that has run stock PuTTY or an older 9bis KiTTY keeps those saved
sessions in registry hives of their own. `showforeignsessions` decides whether
KiTTY++ lists them beside its own sessions, where they can be opened, edited
and deleted. It applies to registry save modes only. A portable store has no
foreign hive to read.

* `auto`: the default, the same as an unset key. Decided once, at the first
  start of kitty.exe: listed while this KiTTY++ has no sessions of its own. An
  upgrade thus never opens on an apparently empty list. With old sessions
  present, the answer is stored: they stay listed after the first session of
  KiTTY++'s own. Was (0.85.1.23): `auto` decided again at every start. The
  old sessions dropped out of the list after the first session of KiTTY++'s
  own.
* `yes`: always list them.
* `no`: never list them.

The switch is in the configuration box under **Application > Migration**. That
panel appears only on a machine that has such a hive with sessions in it.
Ticking the switch records an explicit choice. That choice then takes
precedence over this key.

The key does not change the default behaviour. It exists so the answer can be
pinned. `yes` suits a machine that keeps using both programs. `no` suits one
where the old hive is history and its sessions are noise.

## Update check: `[KiTTY] checkupdate`

`checkupdate=yes` (the default) makes KiTTY++ look for a newer release when a
session starts. If there is one, a one-line notice is printed at the top of
the terminal. The fetch is asynchronous. The terminal is touched once, at the
clean top of the session, so a full-screen program is never corrupted by it.

It is one switch for the whole suite. The launcher checks at its start and
again every 24 hours in the tray. It announces a newer release with a balloon,
in its tooltip and with an "Update available" menu entry. kageant never
queries the network, because it holds the private keys. Shortly after its
start and then once a day, kageant reads the answer the terminal or the
launcher stored. Its "Update available" entry starts the `kitty.exe` beside it
with `-update`, which opens the updater and exits. With `checkupdate=no` none
of the three checks. None announces an answer stored earlier either. "Check for
updates now" in the configuration box works either way.

It is an **application** setting. In earlier versions the answer was stored
in every saved session as `CheckUpdateStartup`: the session opened first
decided whether KiTTY++ checked. A session save now deletes that key. The old
values drain out of the store as sessions are saved. Nothing is migrated:
each session carried its own answer, so there was no single value to migrate.

The switch is in the configuration box under **Application > Updates**, beside
**Check for updates now**. That button runs the check on demand, whatever this
switch is set to.

## Quick connect: `[ConfigBox] loadlastsession`

By default the configuration box opens with the session used last. For
connections made by **typing an address**, that is the wrong starting point:
the settings that arrive belong to the host visited last.

```ini
[ConfigBox]
loadlastsession=no
```

With this setting, every start opens on **Default Settings** with the cursor in
*Host Name (or IP address)* and its contents selected. Type the address and
press Enter: the connection uses the same known configuration every time.

Occasional use needs no setting: **load "Default Settings" once**. KiTTY++
remembers it like any other session and opens in quick connect from then on,
until a different session is loaded. Typing an address into an unsaved session
records nothing, so the mode survives connecting. Loading a session ends the
mode. No setting has to be switched back.

## The size of the configuration window: `[ConfigBox] windowheight`, `windowwidth`

The configuration window can be dragged to any size. It opens at that size the
next time. The two keys hold that size, in pixels:

```ini
[ConfigBox]
windowheight=800
windowwidth=520
```

They are the same setting as the two fields on **Application > Config
window**. Dragging the window fills in those fields. A number typed into them
resizes the open window. With a key left out (or set to 0), that dimension
follows the window's own layout.

The numbers are *logical* pixels: the same file gives the same apparent size
on a display scaled to 150% as on one at 100%. Neither value can make the
window smaller than its own minimum.

`fixedsizewindow=yes` locks the size: the window loses its resize frame. The
two fields on **Application > Config Window** refuse edits until the **Lock
window size** box there is cleared again. With no size set, the window keeps
the size its own layout gives it.

`[ConfigBox] height` is a different setting: the length of the saved-session
list in ROWS. That list is built into the Session panel, so the value takes
effect in the next configuration window, not in the open one.

## No Application tab: `[ConfigBox] applicationsettings`

```ini
[ConfigBox]
applicationsettings=no
```

Removes the **Application** tab from the configuration window. None of its
panels is built. `-cfgpanel Application/...` and the buttons that lead there
("Edit named proxies", the workplace-proxy notice) open the Session tab
instead. There is no checkbox for it, by design: a switch that keeps users out
of the application settings cannot be among them. It is set here. An
administrator who also denies write access to kitty.ini closes that path
completely. `[KiTTY] readonly=yes` is not a substitute: it stops every write
to the settings store by every program, but the tab still shows. A change made
there is not stored. Default `yes`. The policy "Hide the Application tab"
enforces it for a computer or a user ([GROUP-POLICY.md](GROUP-POLICY.md)).

## SUPDUP and Rlogin in the tree: `[ConfigBox] supdup`, `rlogin`

```ini
[ConfigBox]
supdup=no
rlogin=no
```

Leaves the **Connection/SUPDUP** and **Connection/Rlogin** panels out of the
Session tree. A leaf still shows while the session in the box uses that
protocol, so a saved SUPDUP or Rlogin session stays editable. The protocol
buttons on the Session panel are unchanged. Application > Config Window > Tree
Navigation offers both as **Display SUPDUP** / **Display Rlogin**. A change
there shows the next time the Session tab is opened. Default `yes`.

## Helper programs: `WinSCPPath`, `FileZillaPath`, `rzcommand`, `szcommand`, `PSCPPath`

These keys hold the paths of WinSCP, FileZilla, the file-copy helper kscp and
the ZModem helpers (`rz.exe` / `sz.exe` from lrzsz):

```ini
[KiTTY]
WinSCPPath=C:\Program Files\WinSCP\WinSCP.exe
FileZillaPath=C:\Program Files\FileZilla FTP Client\filezilla.exe
rzcommand=C:\Tools\lrzsz\rz.exe
szcommand=C:\Tools\lrzsz\sz.exe
PSCPPath=
```

With WSL, lrzsz installed in the distribution serves both: `rzcommand` and
`szcommand` set to `C:\Windows\System32\wsl.exe`, the session's rz/sz options
set to `-e rz` and `-e sz` (manual: "ZModem with WSL").

These are properties of the machine, not of a connection. They are stored here
and shared by every session. Set them on **Application > KiTTY++ Settings >
Transfers & Tools**, which has a leaf per tool. The Tools menu of a terminal
offers WinSCP and FileZilla only while the file each path points to exists.

`WinSCPPath`, `FileZillaPath`, `PSCPPath`, `rzcommand`, `szcommand`,
`downloaddir`, `uploaddir` and `sav` expand Windows environment variables:
`%OneDrive%\Kitty-Logs`, `%USERPROFILE%\Tools\WinSCP.exe`. The variable is
resolved when the file is used. The setting keeps it as typed. An unknown
`%name%` stays as it is.

`PSCPPath` is normally empty: KiTTY++ looks for `kscp.exe` beside itself at
every start (then in `pscpdir`, then for PuTTY's `pscp.exe`) and writes nothing
back. Set it only to force a particular binary. The key names keep their
historical `pscp` spelling. The program is kscp. Further keys on the same
panel:

| key | meaning |
|---|---|
| `pscpport` | the port kscp transfers on. Unset or `*` = the session's port |
| `downloaddir` | where received files land (Get File (kscp), ZModem and transfers over the session), unless the session sets its own folder on *Connection > File-Transfer-Settings*. Unset = the user's Downloads folder |
| `uploaddir` | the local folder files are sent from: the Send File (kscp) picker opens in it. A file the far end requests over the session (kitten transfer) is looked up in it. A session can set its own folder on *Connection > File-Transfer-Settings*. Unset = the user's Documents folder |
| `transfernotification` | `yes` (default) / `no`: a system notification (tray balloon) when a transfer finishes: kscp Send File, Get File and drag-and-drop, ZModem receive and upload, transfers over the session (kitten transfer) in both directions |
| `transfermaxmb` | the global default of *Max transfer size (MB)* for files arriving over the session (kitten transfer), per file. `0` = no limit. Default `1024`. A session can set its own on *Connection > File-Transfer-Settings* |
| `transferfullpath` | the global default of *Allow full path Upload-Requests*: whether the far end can request a file by full local path (`/C:/...`). `no` (default) = only names inside the upload folder are resolved, a full path is refused per file. A session can set its own on *Connection > File-Transfer-Settings* |
| `notes` | the application notification: one note this installation shows to every user who starts KiTTY++. The first window every KiTTY++ process opens (terminal, launcher or configuration window) shows it in the notice window near the clock, with no timeout, until it is clicked. Only one copy is on the desktop at a time. Another notice from the same process borrows the screen and hands it back, so the note is not lost. ONE line here, with `\n` for a line break (`\r`, `\t` and `\\` likewise, no other escapes). Leading and trailing spaces are kept when the value is in double quotes. Empty (the default) shows nothing. Editable at *Application > Security > Application Notification*. Outside portable mode it is the registry value `Notes` under KiTTY++'s own key, where older versions kept the note they showed in a message box at every start |
| `notesonce` | `no` (default) / `yes`: the effect of a click on the application notification. `no` removes it from this desktop. The next KiTTY++ started shows it again. `yes` records that the note has been READ: the process that clicked remembers this, as does the session launcher when one is running. Nothing shows that note again while either of them runs. An edited note is a different note and shows again. The checkbox is *"Show once while the launcher runs"* on the same panel |
| `pscpdir` | legacy: a folder to search for `kscp.exe` / `pscp.exe`. Use `PSCPPath` instead |
| `winscpdir` | legacy: a folder to search for `WinSCP.exe`. Use `WinSCPPath` instead |

Everything else about those tools is per session, because it describes the
remote side, not this PC:

- *Connection > SSH > KSCP*: the transfer protocol
- *Connection > SSH > WinSCP*: WinSCP's SFTP connect string and extra options
- *Connection > SSH > FileZilla*: FileZilla's options and password hand-over
- *Connection > ZModem*: the ZModem options
- *Connection > File-Transfer-Settings*: the download and upload folders, the
  kitten transfer limits and the Tools menu entries

`rzcommand` and `szcommand` were per-session settings in earlier versions
(`rzCommand` / `szCommand` in a saved session). Those values are no longer
read: set the path once here.

## A minimal example

```ini
[KiTTY]
savemode=dir
hyperlink=yes

[Agent]
askconfirmation=auto
```

## Retired keys

Classic-KiTTY keys that were documented but never had an effect (or no longer
had one) were removed, not accepted without effect. The list is in
[FEATURES.md](../FEATURES.md) under *retired kitty.ini settings*. For a retired
key that a workflow needs, open an issue. Where feasible the wiring is
restored, as already done for `noexit`, `scriptmode`, `size`, `wintitle` and
`dblclick`.
