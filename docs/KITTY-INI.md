# kitty.ini — the KiTTY++ settings file

`kitty.ini` is KiTTY++'s optional plain-text configuration file. It holds the
KiTTY++-specific settings — most feature switches live in its `[KiTTY]` section —
and configures the companion tools (the `[Agent]` section for kageant, the
launcher, printing, the configuration box, keyboard shortcuts).

Nothing requires the file: without a `kitty.ini`, KiTTY++ runs with built-in
defaults and stores sessions in the Windows registry.

Lines are `key = value` under a `[Section]` heading, and whitespace around a
value is ignored — so `configdir = C:\somewhere` finds the right folder. **A
value wrapped in one pair of quotes keeps everything between them exactly as
written, spaces at either end included**; the quotes themselves are not part
of the value.

## The complete settings reference

Every supported key is documented — with its default and allowed values — in
the annotated **[`kitty.ini.example`](examples/kitty.ini.example)** that ships
with every release. That file is deliberately **inert**: every line is
commented out, so it never changes behaviour by itself. To use it, copy it to
`kitty.ini` next to the executable and uncomment only the settings you want.
A release-time drift check keeps the example in sync with the source, so it is
the authoritative key list.

For the features *behind* the switches — what they do and how to use them —
see **[`FEATURES.md`](../FEATURES.md)**. The internal `/commands` you can type
into the send-text box are documented in **[`COMMANDS.md`](COMMANDS.md)**.

## How KiTTY++ finds the file

The first match wins:

1. the file given by the **`KITTY_INI_FILE`** environment variable, if it exists;
2. **`kitty.ini` next to the executable**;
3. `%APPDATA%\KiTTY\kitty.ini` — registry mode only (auto-created on first run).

A `putty.ini` is not read. One beside kitty.exe that has a `[KiTTY]` section,
with no `kitty.ini` next to it, is copied to `kitty.ini` at the next start of
kitty.exe, which reports it; the `putty.ini` itself is left as it is. The
settings are always read from the `[KiTTY]` section.

A **portable** install (`savemode=dir`) uses only the locations next to the
executable — it never falls back to `%APPDATA%`. The companion binaries
(kageant, the launcher) resolve the ini with the same order, keyed off *their*
executable's folder — so a portable stick stays self-contained even when
autostart launches them with a different working directory.

## savemode — where your sessions live

The `[KiTTY]` key `savemode` selects the session store:

| Value | Store |
|---|---|
| `registry` *(default for `kitty.exe`)* | Windows registry, like stock PuTTY/KiTTY. |
| `dir` *(default for `kitty_portable.exe`)* | One file per session under the install folder, at its folder path (`Sessions\Linux\web\srv01`) — the **portable** mode. |
| `file` | **Not a file store, despite the name** — sessions stay in the registry exactly as in `registry` mode; all it adds is importing a `.sav` registry dump at startup when the hive is missing. Abandoned upstream and unmaintained; use `dir` if you want sessions in files. |

When kitty.ini sets `savemode=file` or `savemode=dir`, the ini is the
**authoritative store** for the companion tools too: kageant's tray toggles
write back to the ini and the registry is never touched. A portable folder
counts even without the savemode line — with `savemode` absent, a `Sessions`
folder or `KiTTYState` file next to the ini also makes it authoritative.
Otherwise (`savemode=registry`, or absent with no portable layout) the
registry stays authoritative and the ini keys act as first-run defaults only.

A mandatory Group Policy for `savemode`, `readonly` or `KiClassName`
takes precedence over `kitty.ini`: see [GROUP-POLICY.md](GROUP-POLICY.md).

The command-line tools (`klink`/`kscp`/`ksftp`) follow the same rule: with
`savemode=dir`, or with `savemode` absent and a `Sessions` folder or
`KiTTYState` file next to the ini, they load the sessions and check the host
keys of that folder store; otherwise they read the registry. Tools that write
session files themselves: [SESSION-FOLDERS.md](SESSION-FOLDERS.md).

## When an edited kitty.ini appears to do nothing

Outside portable mode, a global `[KiTTY]` switch is looked up **in the registry
first**, and read from `kitty.ini` only when the registry has no value of that
name. So if a value was ever written to
`HKCU\Software\kapper.net\KiTTY`, editing the same key in `kitty.ini` has no
effect at all — the file is never consulted for it. Delete the registry value
and the ini line takes over.

Portable mode is the exception and is deliberately registry-independent: with
`savemode=dir`, global parameters are read from `kitty.ini` only, so a stale
registry value left behind by an installed copy cannot reach in.

Three other reasons a line can look dead:

- **A Group Policy sets it.** A mandatory policy under
  `Software\Policies\kapper.net\KiTTY++` (HKLM or HKCU) takes precedence
  over the registry and `kitty.ini` in every mode. Its control in the
  configuration window is greyed out, with a note that the administrator
  set it. A recommended policy (the `Recommended` subkey) applies only
  while neither the registry nor `kitty.ini` has a value. See
  [GROUP-POLICY.md](GROUP-POLICY.md).

- **The key is misspelt.** Keys are matched exactly; an unrecognised key is
  silently ignored rather than reported.
- **The value is not one the key accepts.** Several switches only act on one
  of `yes`/`no` and ignore the other — each such key is marked in
  [`kitty.ini.example`](examples/kitty.ini.example).

## kageant and the store — the `(kitty.ini mode)` and `(portable)` markers

kageant (the SSH agent) follows the *same* store decision as the sessions,
and the same decision governs three things at once: kageant's settings, its
remembered **startup key list**, and the **offer order** of those keys. There
are three cases, and kageant's window title and tray tooltip show which
one applies.

| Mode | Where settings + the key list + key order live | Markers shown |
|---|---|---|
| **Registry** *(default)* | `HKCU\...\kapper.net\KiTTY` — settings, plus the `StartupKeys` and `KeyOrder` values | *(none)* |
| **kitty.ini** | the ini file — settings, plus `[Agent] startupkeyN` and `keyorderN` | `(kitty.ini mode)` |
| **Portable** | the ini and its store, sitting **next to the exe** so they travel | `(kitty.ini mode)` **and** `(portable)` |

Reading the markers:

- **No marker** — registry mode, the default. A `kitty.ini` may still be
  present, but it is not the authoritative store; its keys act as first-run
  defaults only. Nothing kageant holds is written to the ini.
- **`(kitty.ini mode)`** — the ini is authoritative (`savemode=file`/`dir`, or
  a portable layout was found). kageant's settings, the keys it re-loads at
  startup, and their order are all read from and written to the ini, at
  whatever path the ini resolved to. The registry is not touched.
- **`(portable)`** — a stricter case of kitty.ini mode: kageant found a store
  **beside the executable** (a `Sessions\` folder or a `KiTTYState` file), which
  forces ini/dir mode. Because the store travels with the exe, a portable stick
  stays self-contained. **Portable always implies kitty.ini mode**; the reverse
  is not true — a `savemode=file` install is kitty.ini mode without being
  portable, and shows only the first marker.

So the two markers are levels, not duplicates: `(kitty.ini mode)` means *the ini
is the store*, and the extra `(portable)` means *and that store lives next to the
exe*.

## Sections at a glance

| Section | What it configures |
|---|---|
| `[KiTTY]` | The main section: feature switches (hyperlinks, transparency, icons, background image, …), `savemode`, security options (`readonly` (the whole settings store read-only: registry, folder store and kitty.ini, for every program; a new host key is accepted for one connection only), `restrictacl`, `autostoresshkey` (an unknown SSH host key stored without a question, a changed one never), `updatehostkeys` (`yes`/`ask`/`no`, default `yes`: OpenSSH's host key update - see Host key update in FEATURES.md) and `hostkeyspertype` (1-32, default 2: keys of one type stored per host and port, so a server can rotate its key) - all three settings on Application > Security > Host Keys > Settings), and `PortablePasswordProtection`: `master`, the default, a master password; `dpapi`, this Windows account on this PC only - also written by the "Use DPAPI (this PC only)" button of the master password setup, into the kitty.ini in use (a choice of this PC, not of a session folder other PCs share); `legacy`, unprotected; while the master password is locked a password typed is not saved and the stored one stays), window/title behaviour, scripting (`scriptbridge`: `no`/`inbound`/`prompt`, default `no` - other programs drive the script engine, with `scriptbridgekey`, the key their messages carry, derived when unset - see Script bridge in FEATURES.md), `theme` (`system`/`light`/`dark` - the colours every KiTTY++ window paints in, kageant and kittygen included; dark needs Windows 10 1809 or newer), and `checkupdate` (look for a new release at startup), and `showforeignsessions` (also list an older KiTTY's or PuTTY's own saved sessions - `auto`/`yes`/`no`, default `auto`), and where the helper programs live on this PC: `WinSCPPath`, `FileZillaPath`, `rzcommand` and `szcommand`, `PSCPPath` and `pscpport` (the file-copy helper kscp and the port it transfers on), `downloaddir` and `uploaddir` (where received files land, and the local folder files are sent from), `transfernotification` (a system notification when a transfer finishes), `transfermaxmb` and `transferfullpath` (the global defaults for transfers over the session, kitten transfer: per-file size limit for arriving files, and whether the far end may request a file by full local path), `pscpdir` and `winscpdir` (legacy fallback folders), and `warnmissingfeatures` (report in the terminal what this version of Windows is too old to provide), and `sessioneventlog`, `clieventlog` and `kittygeneventlog` (`yes`/`no`, default `no`: kitty.exe's sessions, klink/kscp/ksftp, and kittygen/kittygen-cli write records to the Windows Event Log (KiTTY++_Session or Application log, sources KiTTY++_kitty, KiTTY++_cli, KiTTY++_kittygen) - event IDs 200-241, 300-331 and 400-403), and `renderer` (`gdi`, `d2d` or `d2dcomp`: how the terminal window is painted - see Terminal renderer in FEATURES.md) with `d2dgdifont` (`yes`/`no`, default `no`: Direct2D draws with the font face GDI selects) and `d2ddisplayrepair` (`no`/`move`/`resize`/`hide`, default `no`: what a Direct2D window does after a display mode or work area change - see Terminal renderer in FEATURES.md), and `framepace` (`auto`, a number of milliseconds, or 0: how often the window may repaint while output streams in - see Frame pacing in FEATURES.md), and `traymode` (`auto`, `own` or `launcher`: whether a window sent to the tray gets its own tray icon or hides into the launcher - see Send to tray in FEATURES.md), and `sendtermenv` (each new SSH or Telnet connection also sends `COLORTERM=truecolor` and `TERM_PROGRAM=KiTTY++` unless the session sets them; default `yes` - see Terminal environment in FEATURES.md), and `notes` with `notesonce` (the application notification: one note the first window of every KiTTY++ process shows near the clock until it is clicked, and whether a click silences it while the launcher runs), and the folder store's paths and file-name endings: `sessions` (session folder), `fileextension` (session file ending, also the registered file type), `sshhostkeys` (host-key folder) and `hostkeyextension` (host-key file ending); a hand edit of either ending is offered as a rename at the next start of the configuration window, and `fileextensionapplied` / `hostkeyextensionapplied` record the ending last applied - old KiTTY's own key names, copied once from classic KiTTY's putty.conf (recorded by `puttyconfmigrated=yes`) and from 0.85.1.13's `sessionsuffix` / `keysuffix`, which are removed after the copy; and the reconnect rules: `reconnectmaxdelay` (the longest wait between attempts), `reconnectbackoff` (the factor per retry, 1 = fixed) and, per failure condition, `reconnectdns`, `reconnecttcp`, `reconnectprelogin`, `reconnectagentlocked`, `reconnectprompt`, `reconnectnokey`, `reconnectloginclosed`, `reconnectrefused`, `reconnectother` (`retry`/`3`/`1`/`stop`/`wait` - see Reconnect by failure condition in FEATURES.md); and the program status (OSC 7501): `psoverlay` (the overlay at the top right while two or more jobs report) and `PsTitleHintShown` (written once the notice has offered to show the status in the title bar - see Program status in FEATURES.md); and `noticeseconds` (how long a notice of kitty.exe stays on screen, 1-600, default 15) and `agentpipewait` (0-60, default 5: the seconds a terminal window and klink/kscp/ksftp wait for a busy SSH agent pipe before the request fails - see Busy agent pipe in FEATURES.md) and `agentwmcopydata` (`no` = agent pipes only: no window messages to a "Pageant" window, for logins and agent forwarding) and `weakcrypto` (`prompt`/`refuse`, default `prompt`: `refuse` ends a connection that would use an algorithm below the warning line of the session's lists, or is open to the Terrapin attack, instead of the confirmation); and `urlsessions` (`no`/`yes`: an `ssh://` or `telnet://` link opens a saved session it matches - see SSH handler in FEATURES.md); and `offernewsessioncreation` (`yes`/`no`: after the first login to a new host, offer to keep the connection as a session); and `inheritdefaultsettings` (`yes`/`no`: a setting a session leaves out comes from Default Settings instead of the built-in default - see Inherit Default Settings in FEATURES.md) with `saveonlynondefaultsettings` (`yes`/`no`: with it, a session save writes only what differs from Default Settings); and `ctxtint` (`subtle`/`medium`/`strong`: how far the OSC 3008 background tint goes, 10, 20 or 30 percent - see Contexts (OSC 3008) in FEATURES.md); and `ctxbreadcrumbopacity` (40-100, default 70: how opaque the OSC 3008 breadcrumb is, in percent) with `ctxbreadcrumbplace` (`title`, the default: over the right end of the title bar; `window`: at the top right of the terminal area); and `osc3008ctxnotice`, `osc7501notice` (0-10 s, default 2, 0 = never: the notice on an OSC 3008 switch to root or another user, and on an OSC 7501 status switch to blocked, failed or finished and OSC 9;4 progress to error or paused), `eventlognotice` (a number: seconds, 1-3600, default 5, `open`: until the Event Log is opened, `0`: never - the badge at the top right of the terminal for a notable line of the Terminal Window's Event Log, a click opens the Event Log). `sessionicons` (`yes`/`no`, default `no`): each session's icon in front of its name in the launcher's session menu and in Manage Sessions, see Session icons in FEATURES.md. |
| `[Agent]` | kageant (the SSH agent): `askconfirmation` (`yes`/`auto`/`no`; a key set to confirm with Windows Hello asks with `no` too), `helloconfirm` (`yes`: every confirmation demands a Windows Hello gesture instead of a Yes button, refused when Hello cannot run), `messageonkeyusage` (notify on key use), `messageonkeyarrival` (notify when startup keys become available - `yes`, the default: a notification when startup keys come back on a drive and can sign again), `loadonstartup` + the `startupkeyN` list, `retrykeys` (load startup keys from newly attached drives), the `agentlog*` settings (`agentlogsink`: `file`, `eventlog` or `both`), `hellocacheseconds` (the Windows Hello cache time: how long one Windows Hello unlock keeps covering further protected keys; `0` requires a gesture every time), `autoencryptmode` + `autoencryptseconds` (re-encrypt idle keys: `off` / `default` for keys without their own timeout / `enforce` for all keys, and the time - seconds, `10m`, `2h`, `1d`, or `use` / `immediately` for right after each signature), `lockwithwindows` (action when Windows is locked: `keep` = no action, `lock` the agent, or `reencrypt` the keys too), `allowipclock` (`yes` allows client programs to lock and unlock the agent with `ssh-add -x` / `-X`; default `no`), `blockforwardedchanges` (`yes`, the default, blocks changes through agent forwarding: an add, a removal, a lock or an unlock from a program behind a forwarded agent is refused - only a connection whose forwarding client sends session-bind marked for forwarding is known as one), `allowwmcopydata` (`no`, the default: requests by window messages, the agent connection of programs built on PuTTY before 0.75, are refused. `yes` serves them as a legacy option: kageant does not identify the program that sends such a request, a notification appears once per run), `leavepageantwindow` (`yes`: kageant creates no Pageant window, so a program started later takes it, e.g. KeePass with KeeAgent or Gpg4win's gpg-agent. Programs that use window messages then reach that program, kageant does not record them. Default `no`), `forwardtargetN` (`forwardtarget1`, `forwardtarget2`, ...: the pipes of other SSH agents kageant forwards to, in order, as `\\.\pipe\<name>`, or `window` for the "Pageant" window of another program while `leavepageantwindow` is `yes`. Their keys follow kageant's own in a key list. A signature or a removal for a key kageant does not hold goes to the first target that lists it), `forwardlistwait` (seconds a key list waits for each target, 1 to 30, default 2), `forwardsignwait` (seconds a forwarded signature or removal waits, 5 to 300, default 60), `opensshpipe` (`yes`: kageant serves the Windows OpenSSH agent pipe `\\.\pipe\openssh-ssh-agent` too, for ssh.exe, ssh-add and KeePassXC's "Use OpenSSH". Default `no`), `opensshservicestart` (written by kageant: `auto` or `manual`, the start type the Windows service OpenSSH Authentication Agent had before kageant's service box disabled it), `extrapipe` (an additional named pipe kageant serves, `\\.\pipe\<name>`: a name that stays, for clients that take SSH_AUTH_SOCK. Empty = none), `setsshauthsock` (`yes`: SSH_AUTH_SOCK of the Windows user points at that pipe. Programs started afterwards see it, programs already running need a restart. The value stays when kageant exits. A value someone else set stays. Git for Windows' own ssh cannot use a pipe there. Default `no`), `sshauthsockvalue` (written by kageant: the SSH_AUTH_SOCK value it set, so it changes or removes only its own), `readknownhosts` (`yes`: read the OpenSSH known_hosts file `%USERPROFILE%\.ssh\known_hosts` as a host-key source - host names in the agent log and the confirmation, marked `(known_hosts)`, the rule editor's look-up, "Checked at each login" destinations; default `no`, the file is then never opened; KiTTY++ never writes it). |
| `[ConfigBox]` | Configuration-box behaviour: `dblclick` (double-click on a saved session = Open or Start), `defaultsettings` visibility, `supdup` and `rlogin` (`no` = that protocol's Connection leaf left out of the tree unless the session uses it), `loadlastsession` (off = quick connect: open on Default Settings with the caret in Host Name), `quickserialspeed` (the speed of the last quick connect to a serial line, 9600 before the first: Quick Connect Serial fills it in), `foldernavigation` (session folders as ROWS of the saved-session list rather than a drop-down), `confirmdelete` (`no` = deleting a session from the list needs no confirmation; default `yes`), box height, `windowheight` and `windowwidth` (the size of the configuration window itself), `fixedsizewindow` (lock that size: no resize frame, size fields read-only), `applicationsettings` (`no` = no Application tab at all; kitty.ini only), `applicationpanel` (the Application tab's leaf, remembered between configuration windows), `switchpaint` (`erase` = paint a panel switch the old way, erase then repaint on screen, instead of the freeze frame; a diagnostic), and `collapsed` (the Category-tree folds the user changed by hand, by path - written by the window itself; they beat the categoryexpand default in both directions). |
| `[Shortcuts]` | Keyboard shortcuts for KiTTY++ menu actions, e.g. `duplicate={CONTROL}N`, and the `list` of key combinations that type a text; both are edited on KiTTY++ Settings > Keys & Mouse > Shortcuts (the shortcut editor), which writes the same syntax. The Tools menu's file-transfer entries are `winscp` (Start WinSCP, default Shift+F3), `sendfile` (Send File (kscp), Ctrl+F3), `getfile` (Get File (kscp), Ctrl+F4) and `filezilla` (Start FileZilla, Shift+F4; works while the Tools menu offers it); `search` opens the scrollback search's find bar (Find... in the window menu, default Ctrl+Shift+F); the keys that used to be fixed are actions too: `transparencyup` (Ctrl+Up), `transparencydown` (Ctrl+Down), `fontup` (Ctrl+Num+), `fontdown` (Ctrl+Num-) and `fontreset` (Ctrl+Num 0). The shell's prompt marks (OSC 133) have `promptprev` (Alt+PgUp), `promptnext` (Alt+PgDn), `failedprev` (Alt+Shift+PgUp), `failednext` (Alt+Shift+PgDn) `selectoutput` (Alt+End) and `selectcommand` (Alt+Home). The Tools menu's script commands are `typetextfile` (Type text file, Ctrl+F2), `runscriptfile` (Run script file) and `stopscript` (Stop script). `typetextfile` was `script` until 0.85.1.19-beta and is renamed at the first start. The window menu's other commands, no key by default: `paste`, `reconnect` (Restart Session), `savenewsession`, `updatecheck` (Check for updates), `winname` (Terminal Name), `exportsettings`, `shortcutstoggle` (its key also works while the shortcuts are off), `hyperlinktoggle`, `broadcasttoggle`, `scriptbridgetoggle`, `zmodemreceive`, `zmodemupload` and `zmodemabort`. |
| `[Print]` | Text printing: character size, lines per page, characters per line. |
| `[Launcher]` | The tray launcher, e.g. `reload=no` for a launcher menu edited by hand (the `Launcher` key or folder, never written - with the default `reload=yes` the menu comes from the saved sessions in memory and nothing is written), and `unhideafter=3`: the seconds after which windows hidden from the launcher's menu show themselves again when the launcher ends (`0` = never - they stay hidden until a launcher is started again), and `traydblclick=manage`: a double click on the tray icon opens Manage Sessions instead of a configuration window (`quickconnect` and `quickconnectserial`: Quick Connect, Quick Connect Serial), and `trayquickserial=yes`: Quick Connect Serial in the tray menu, and `globalhotkey=Ctrl+Alt+K`: a key combination from any program that does what the double click does, and `proxynoticeseconds`: how long the workplace proxy mode notice stays on screen. `traydblclick` and `proxynoticeseconds` were `dblclick` and `noticeseconds` until 0.85.1.19-beta and are renamed at the first start. |
| `[FontFallback]` | Missing-glyph font fallback: `active` master switch (default yes), `fallback` font list, `override` Unicode-range pinning, `log`/`logfile` troubleshooting. |

KiTTY++ also writes a `[TrustedHelpers]` section that the example file does
not carry: helper programs (another kscp, PuTTY's pscp, rz, sz) allowed with
Yes in the box that shows the file and its signer the first time, one line
per file, its lower-case full path = its SHA-256. Folder store
(`savemode=dir`) only; the registry store keeps the same list in the
`TrustedHelpers` key. Programs that carry the KiTTY++ signature, and Windows'
own programs listed in a Windows catalog, start at once and are not listed; a
file with a broken signature is not started.

## Old PuTTY and KiTTY sessions — `[KiTTY] showforeignsessions`

A machine that has run stock PuTTY, or an older 9bis KiTTY, keeps those saved
sessions in registry hives of their own. `showforeignsessions` decides whether
KiTTY++ lists them alongside its own, where they can be opened, edited and
deleted. It applies to registry save modes only; a portable store has no
foreign hive to read.

* `auto` — the default. List them only while this KiTTY++ has no sessions of
  its own, so an upgrade never opens onto an apparently empty list and the old
  sessions retire themselves once you have your own. This is what KiTTY++ did
  before the key existed.
* `yes` — always list them.
* `no` — never list them.

The switch is in the configuration box under **Application > Migration**, which
appears only on a machine that actually has such a hive with sessions in it.
Ticking it records an explicit choice, and that choice then wins over this key.

The key does not change what happens by default - it exists so the answer can
be pinned. `yes` suits a machine that will go on using both; `no` suits one
where the old hive is history and its sessions are noise.

## Update check — `[KiTTY] checkupdate`

`checkupdate=yes` (the default) makes KiTTY++ look for a newer release when a
session starts and print a one-line notice at the top of the terminal if there
is one. The fetch is asynchronous and the terminal is touched once, at the
clean top of the session, so a full-screen program is never corrupted by it.

It is one switch for the whole suite. The launcher looks at its start and again
after every 24 hours in the tray, and announces a newer release with a balloon,
in its tooltip and with an "Update available" menu entry. kageant never queries the
network - it holds the private keys - and reads, shortly after its start and then
once a day, the answer the terminal or the launcher stored; its "Update
available" entry starts the `kitty.exe` beside it with `-update`, which opens
the updater and exits. With `checkupdate=no` none of the three looks, and none
announces an answer stored earlier. "Check for updates now" in the configuration
box works either way.

It is an **application** setting, and it did not use to be: the answer lived in
every saved session as `CheckUpdateStartup`, so which session you opened first
decided whether KiTTY++ checked. Saving a session now deletes that key, and the
old values drain out of the store as sessions are touched. Nothing is migrated,
because there was nothing sensible to migrate from - each session carried its
own answer.

The switch is in the configuration box under **Application > Updates**, beside
**Check for updates now**, which runs the check on demand whatever this is set
to.

## Quick connect — `[ConfigBox] loadlastsession`

By default the configuration box opens pre-filled with the session you used
last. If you mostly connect by **typing an address**, that is the wrong starting
point: the settings that arrive belong to whichever host you visited last.

```ini
[ConfigBox]
loadlastsession=no
```

With this, every start opens on **Default Settings** with the cursor already in
*Host Name (or IP address)* and its contents selected — type, press Enter, and
the connection uses the same known configuration every time.

You do not have to set anything to get this occasionally: **load "Default
Settings" once**. KiTTY++ remembers it like any other session and comes up in
quick connect from then on, until you load a different session. Typing an
address into an unsaved session records nothing, so the mode survives
connecting — it is left by loading a session, not by switching a setting back.

## The size of the configuration window — `[ConfigBox] windowheight`, `windowwidth`

The configuration window can be dragged to whatever size suits you, and it
opens at that size next time. The two keys are where that size is kept, in
pixels:

```ini
[ConfigBox]
windowheight=800
windowwidth=520
```

They are the same setting as the two fields on **Application > Config
window** — dragging the window fills those fields in, and typing a number into
them resizes the window you are looking at. Leave a key out (or set it to 0)
and that dimension is whatever the window's own layout requires.

The numbers are *logical* pixels, so the same file gives the same apparent size
on a display scaled to 150% as on one at 100%. Neither can make the window
smaller than its own minimum.

`fixedsizewindow=yes` locks the size: the window loses its resize frame, and
the two fields on **Application > Config Window** refuse
edits until the **Lock window size** box there is cleared again. With no size
set, the window keeps the size its own layout gives it.

`[ConfigBox] height` is a different thing: it is the saved-session list's
length in ROWS, and because that list is built into the Session panel it takes
effect in the next configuration window rather than the open one.

## No Application tab — `[ConfigBox] applicationsettings`

```ini
[ConfigBox]
applicationsettings=no
```

Removes the **Application** tab from the configuration window: none of its
panels is built, `-cfgpanel Application/...` and the buttons that jump there
("Edit named proxies", the workplace-proxy notice) open the Session tab
instead. There is deliberately no checkbox for it - a switch that keeps users
out of the application settings cannot live among them - so it is set here,
and an administrator who also denies write access to kitty.ini has closed the
door. `[KiTTY] readonly=yes` is not a substitute: it stops every write to
the settings store, by every program, but the tab still shows, and a change
made there is not stored. Default `yes`. The policy "Hide the
Application tab" enforces it for a computer or a user
([GROUP-POLICY.md](GROUP-POLICY.md)).

## SUPDUP and Rlogin in the tree — `[ConfigBox] supdup`, `rlogin`

```ini
[ConfigBox]
supdup=no
rlogin=no
```

Leaves the **Connection/SUPDUP** and **Connection/Rlogin** panels out of the
Session tree. A leaf still shows while the session in the box uses that
protocol, so a saved SUPDUP or Rlogin session stays editable; the protocol
buttons on the Session panel are unchanged. Application > Config Window > Tree
Navigation offers both as **Display SUPDUP** / **Display Rlogin**, and a change
there shows the next time the Session tab is opened. Default `yes`.

## Helper programs — `WinSCPPath`, `FileZillaPath`, `rzcommand`, `szcommand`, `PSCPPath`

Where WinSCP, FileZilla, the file-copy helper kscp and the ZModem helpers
(`rz.exe` / `sz.exe` from lrzsz) are installed:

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
`-e rz` and `-e sz` (manual: "ZModem with WSL").

These are properties of the machine, not of a connection, so they live here
and every session shares them. Set them on **Application > KiTTY++ Settings >
Transfers & Tools**, which has a leaf per tool. The Tools menu of a terminal
offers WinSCP and FileZilla only while the file each path points to exists.

`WinSCPPath`, `FileZillaPath`, `PSCPPath`, `rzcommand`, `szcommand`,
`downloaddir`, `uploaddir` and `sav` expand Windows environment variables -
`%OneDrive%\Kitty-Logs`, `%USERPROFILE%\Tools\WinSCP.exe`. The variable is
resolved when the file is used; the setting keeps it as typed. An unknown
`%name%` stays as it is.

`PSCPPath` is normally left empty: KiTTY++ looks for `kscp.exe` beside itself at
every start (then in `pscpdir`, then for PuTTY's `pscp.exe`) and writes nothing
back. Set it only to force a particular binary. The key names keep their
historical `pscp` spelling; the program is kscp. Beside it on the same panel:

| key | meaning |
|---|---|
| `pscpport` | the port kscp transfers on; unset or `*` = the session's port |
| `downloaddir` | where received files land - Get File (kscp), ZModem and transfers over the session - unless the session sets its own folder on *Connection > File-Transfer-Settings*; unset = your Downloads folder |
| `uploaddir` | the local folder files are sent from: the Send File (kscp) picker opens in it, and a file the far end requests over the session (kitten transfer) is looked up in it - unless the session sets its own folder on *Connection > File-Transfer-Settings*; unset = your Documents folder |
| `transfernotification` | `yes` (default) / `no`: a system notification (tray balloon) when a transfer finishes - kscp Send File, Get File and drag-and-drop, ZModem receive and upload, and transfers over the session (kitten transfer) in both directions |
| `transfermaxmb` | the global default of *Max transfer size (MB)* for files arriving over the session (kitten transfer), per file; `0` = no limit; default `1024`; a session can set its own on *Connection > File-Transfer-Settings* |
| `transferfullpath` | the global default of *Allow full path Upload-Requests*: may the far end request a file by full local path (`/C:/...`)? `no` (default) = only names inside the upload folder are resolved, a full path is refused per file; a session can set its own on *Connection > File-Transfer-Settings* |
| `notes` | the application notification: one note this installation shows to whoever starts KiTTY++. The first window every KiTTY++ process opens - terminal, launcher or configuration window - raises it in the notice window near the clock, with no timeout, until it is clicked; only one copy is on the desktop at a time. Another notice from the same process borrows the screen and hands it back, so the note is not lost. ONE line here, with `\n` for a line break (`\r`, `\t` and `\\` likewise, and no other escapes); leading and trailing spaces are kept by wrapping the value in double quotes; empty (the default) displays nothing. Editable at *Application > Security > Application Notification*. Outside portable mode it is the registry value `Notes` under KiTTY++'s own key, where older versions kept the note they showed in a message box at every start |
| `notesonce` | `no` (default) / `yes`: what clicking the application notification away means. `no` takes it off this desktop and the next KiTTY++ started shows it again; `yes` records that the note has been READ - the process that clicked remembers, and so does the session launcher when one is running, so nothing shows that note again for as long as either is there. Editing the note makes it a different note, shown again. The checkbox is *"Show once while the launcher runs"* on the same panel |
| `pscpdir` | legacy: a folder to search for `kscp.exe` / `pscp.exe`; prefer `PSCPPath` |
| `winscpdir` | legacy: a folder to search for `WinSCP.exe`; prefer `WinSCPPath` |

Everything else about those tools stays per session, because it describes the
remote rather than this PC: the transfer protocol on *Connection > SSH > KSCP*,
WinSCP's SFTP connect string and extra options on *Connection > SSH > WinSCP*,
FileZilla's options and password hand-over on *Connection > SSH > FileZilla*,
the ZModem options on *Connection > ZModem*, and the download and upload
folders, the kitten transfer limits and the Tools menu entries on
*Connection > File-Transfer-Settings*.

⚠️ `rzcommand` and `szcommand` used to be per-session settings
(`rzCommand` / `szCommand` in a saved session). Those values are no longer
read: set the path once here instead.

## A minimal example

```ini
[KiTTY]
savemode=dir
hyperlink=yes

[Agent]
askconfirmation=auto
```

## Retired keys

Classic-KiTTY keys that were documented but never (or no longer) had an
effect were removed rather than silently accepted; the list is in
[FEATURES.md](../FEATURES.md) under *retired kitty.ini settings*. If a retired
key mattered to your workflow, please open an issue — where feasible the
wiring gets restored, as already done for `noexit`, `scriptmode`, `size`,
`wintitle` and `dblclick`.
